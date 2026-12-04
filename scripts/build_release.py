"""
A release, built (ADR-004, gate 3; ADR-007, U3): every target's builds from one commit, then its folder
(scripts/release_manifest.py). One release train (ADR-007, U3): every release carries every target, all at one version,
and a unit takes its own image by its board's key. CI runs it on every build and drafts a release from its folder on a
version tag; a PC runs it the same way, after configure_env.ps1 or configure_env.sh. With --tag it makes a tag's
release, as CI does, and refuses one whose firmware does not report the tag's version, whose notes are missing, or
while docs/releases/next.md still holds items not carried into them (docs/releases/README.md).

The builds, each in build_release/<name>:
  pico2_w, pico_w             the Pico's full installs (the Pico W's slot A), not marked: they boot at once
  pico2_w_update              the Pico 2 W's update image: one binary for either slot
  pico_w_a_update, _b_update  the Pico W's, one linked for each slot
  esp32s3_pico                the ESP32-S3-Pico's (ADR-007), by ESP-IDF: its image, which is its update image too (any
                              image an update installs is tried first, by ESP-IDF's rollback), and its full install
                              (full_install.bin)

CI builds the Pico's and the ESP32's in jobs of their own (--only), each with its own tools, and makes the release
from both (--from-builds). The ESP32's build takes ESP-IDF's idf.py from the path; on Windows, from configure_idf.ps1 in
a shell of its own (--idf-tools as its -ToolsPath), so the Pico's builds never run with ESP-IDF's CMake and Ninja.

Each image must name its board as a unit reads it (board_on_a_word, esp_board), and carry this commit's block version,
or the release fails.
"""
import argparse
import os
import shutil
import struct
import subprocess
import sys
from pathlib import Path

from gen_version import block_text
from release_manifest import ESP_DESC_AT, ESP_DESC_MAGIC, ESP_IMAGE_MAGIC, block_version

REPO = Path(__file__).resolve().parents[1]
RELEASE_NOTES = REPO / "docs" / "releases"
NOTE_MAX_BYTES = 1023   # the offer's note, as the Open Weapon Mount Computer's
BUILDS = {
    "pico": [
        ("pico2_w", "pico2_w", []),
        ("pico_w", "pico_w", ["-DAPP_SLOT=A"]),
        ("pico2_w_update", "pico2_w", ["-DAPP_TRIAL_IMAGE=ON"]),
        ("pico_w_a_update", "pico_w", ["-DAPP_SLOT=A", "-DAPP_TRIAL_IMAGE=ON"]),
        ("pico_w_b_update", "pico_w", ["-DAPP_SLOT=B", "-DAPP_TRIAL_IMAGE=ON"]),
    ],
    "esp32": [
        ("esp32s3_pico", "esp32s3_pico", []),
    ],
}


def build(build_dir, board, flags, build_type):
    """
    One build, configured afresh so the image's block carries this commit's version (src/boards/common/flash_layout.cmake),
    its cache made anew (--fresh): a switch an earlier configure of the folder set (a test's) is not carried into it.

    Args:
        build_dir: its folder.
        board: PICO_BOARD.
        flags: CMake definitions beyond the board and the build type.
        build_type: CMAKE_BUILD_TYPE.
    """
    subprocess.run(["cmake", "--fresh", "-B", str(build_dir), "-G", "Ninja", f"-DCMAKE_BUILD_TYPE={build_type}",
                    f"-DPICO_BOARD={board}", *flags], cwd=REPO, check=True)
    subprocess.run(["cmake", "--build", str(build_dir)], cwd=REPO, check=True)


def idf(arguments, idf_tools):
    """
    idf.py, with ESP-IDF's environment: on Windows set up by configure_idf.ps1 in a shell of its own; elsewhere the
    path's, or IDF_PATH's export.sh.

    Args:
        arguments: idf.py's arguments.
        idf_tools: ESP-IDF's tools folder for configure_idf.ps1, or None for its own search.
    """
    if os.name == "nt":
        def quoted(text):
            return "'" + str(text).replace("'", "''") + "'"
        tools = f" -ToolsPath {quoted(idf_tools)}" if idf_tools else ""
        script = (f". {quoted(REPO / 'configure_idf.ps1')}{tools}; "
                  f"idf.py {' '.join(quoted(a) for a in arguments)}; exit $LASTEXITCODE")
        shell = shutil.which("pwsh") or "powershell"
        command = [shell, "-NoProfile", "-ExecutionPolicy", "Bypass", "-Command", script]
    elif shutil.which("idf.py"):
        command = ["idf.py", *arguments]
    elif os.environ.get("IDF_PATH"):
        command = ["bash", "-c", '. "$IDF_PATH/export.sh" > /dev/null && idf.py "$@"', "idf.py", *arguments]
    else:
        sys.exit("no ESP-IDF for the ESP32's build: source $IDF_PATH/export.sh first, or set IDF_PATH (ADR-007)")
    subprocess.run(command, cwd=REPO, check=True)


def build_esp32(build_dir, board, flags, build_type, idf_tools):
    """
    An ESP32 board's build by ESP-IDF, configured afresh as build_esp32s3_pico.ps1 does: its sdkconfig made again from
    the board's defaults, which ESP-IDF gives only to options the sdkconfig does not hold yet, and its CMake cache made
    anew, so a switch an earlier configure of the folder set (a test's) is not carried into it.

    Args:
        build_dir: its folder.
        board: OT_BOARD.
        flags: CMake definitions beyond the board and the build type.
        build_type: CMAKE_BUILD_TYPE.
        idf_tools: as idf() takes it.
    """
    (build_dir / "sdkconfig").unlink(missing_ok=True)
    (build_dir / "CMakeCache.txt").unlink(missing_ok=True)
    idf(["-B", str(build_dir), f"-DOT_BOARD={board}", f"-DCMAKE_BUILD_TYPE={build_type}", *flags,
         "reconfigure", "build"], idf_tools)


BINARY_INFO_MARKER_START = 0x7188EBF2
BINARY_INFO_MARKER_END = 0xE71AA390
BINARY_INFO_SEARCH_BYTES = 1024
BINARY_INFO_ID_AND_STRING_RP = (0x5052 << 16) | 6     # BINARY_INFO_TAG_RASPBERRY_PI, BINARY_INFO_TYPE_ID_AND_STRING
BINARY_INFO_ID_RP_PICO_BOARD = 0xB63CFFBB


def image_start(elf):
    """
    Where an image's binary runs: the lowest address a part of it is loaded at, from the ELF's program headers.

    Args:
        elf: the image's ELF file (Path).

    Returns:
        The address of the binary's first byte.
    """
    data = elf.read_bytes()
    phoff, = struct.unpack_from("<I", data, 0x1C)
    phentsize, phnum = struct.unpack_from("<HH", data, 0x2A)
    starts = []
    for idx in range(phnum):
        p_type, _, _, p_paddr, p_filesz = struct.unpack_from("<5I", data, phoff + idx * phentsize)
        if p_type == 1 and p_filesz > 0:     # PT_LOAD with bytes in the file
            starts.append(p_paddr)
    return min(starts)


def board_on_a_word(build_dir, board):
    """
    The image's board, read as a firmware before ADR-006's gate 10 reads it: the SDK's binary information found in
    the image's first 1 KB, and the board's item taken only on a word. Every unit on such a firmware refuses an image
    whose board it does not read so, as built for another board (the Pico 2 W's, 2026-11-27).

    Args:
        build_dir: the build's folder, holding app.bin and app.elf.
        board: the board the image must name.

    Returns:
        None when an older unit reads the board, else why not.
    """
    image = (build_dir / "app.bin").read_bytes()
    runs_at = image_start(build_dir / "app.elf")

    def word(address):
        offset = address - runs_at
        return struct.unpack_from("<I", image, offset)[0] if 0 <= offset <= len(image) - 4 else None

    for at in range(0, BINARY_INFO_SEARCH_BYTES - 16, 4):
        if word(runs_at + at) != BINARY_INFO_MARKER_START or word(runs_at + at + 16) != BINARY_INFO_MARKER_END:
            continue
        start, end = word(runs_at + at + 4), word(runs_at + at + 8)
        for entry in (word(table) for table in range(start, end, 4)):
            if entry is None or word(entry) != BINARY_INFO_ID_AND_STRING_RP or \
                    word(entry + 4) != BINARY_INFO_ID_RP_PICO_BOARD:
                continue
            if entry % 4 != 0:
                return f"its board's item lies at {entry:#x}, off a word: a unit on an earlier firmware refuses it"
            text = word(entry + 8) - runs_at
            named = image[text:image.index(b"\0", text)].decode("ascii", "replace")
            return None if named == board else f"it names the board {named!r}, not {board!r}"
        return "it names no board"
    return "no binary information in its first 1 KB"


def esp_board(build_dir, board):
    """
    An ESP32 image's board, as the unit reads it in the image's first 4 KB: its description of ours
    (src/platform/esp32s3/update_slots_esp32s3.c), after ESP-IDF's own. And its full install beside it.

    Args:
        build_dir: the build's folder, holding app.bin and full_install.bin.
        board: the board the image must name.

    Returns:
        None when a unit reads the board, else why not.
    """
    image = (build_dir / "app.bin").read_bytes()
    if image[:1] != bytes([ESP_IMAGE_MAGIC]) or image[ESP_DESC_AT:ESP_DESC_AT + 4] != ESP_DESC_MAGIC:
        return "no description of ours after ESP-IDF's: a unit refuses it as not an image"
    named = image[ESP_DESC_AT + 8:ESP_DESC_AT + 40].split(b"\0")[0].decode("ascii", "replace")
    if named != board:
        return f"it names the board {named!r}, not {board!r}"
    if not (build_dir / "full_install.bin").is_file():
        return "no full install beside it (full_install.bin)"
    return None


def checked(builds_dir, family, names, commit_block):
    """
    Each build of a family as a release takes it: there, naming its board as a unit reads it, and of this commit.

    Args:
        builds_dir: where the builds are.
        family: "pico" or "esp32".
        names: the builds' (name, board, flags), as BUILDS gives them.
        commit_block: this commit's block version, as text.
    """
    for name, board, _ in names:
        folder = builds_dir / name
        if not (folder / "app.bin").is_file():
            sys.exit(f"{name}: not built in {folder}")
        unread = (board_on_a_word if family == "pico" else esp_board)(folder, board)
        if unread is not None:
            sys.exit(f"{name}: {unread}")
        block = block_version((folder / "app.bin").read_bytes())
        if block != commit_block:
            sys.exit(f"{name}: of the block version {block}, not this commit's {commit_block}: every image of a "
                     "release is built from one commit (ADR-007, U3)")
        print(f"== {name}: names {board}, as a unit reads it, at {block}", flush=True)


def git_version(flag):
    # The version gen_version.py gives the firmware, of this commit
    return subprocess.run([sys.executable, str(REPO / "scripts" / "gen_version.py"), flag], cwd=REPO, check=True,
                          capture_output=True, text=True).stdout.strip()


def main():
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument("--out-dir", type=Path, default=REPO / "release", help="the release's folder")
    parser.add_argument("--builds", type=Path, default=REPO / "build_release", help="where the builds go")
    parser.add_argument("--build-type", default="Debug")
    parser.add_argument("--tag", help="a release's tag, vX.Y.Z: its notes and version are checked, its note taken "
                                      "from docs/releases/<tag>_note.txt, and its files given their addresses")
    parser.add_argument("--repository", default="eamars/OpenTrickler-RP2040-Controller",
                        help="the GitHub repository a tag's release is in (owner/name)")
    parser.add_argument("--only", choices=sorted(BUILDS),
                        help="that family's builds alone, checked, and no release folder: CI builds each in a job of "
                             "its own")
    parser.add_argument("--from-builds", action="store_true",
                        help="build nothing: the release folder from every family's builds already in --builds")
    parser.add_argument("--idf-tools", help="on Windows, ESP-IDF's tools folder for configure_idf.ps1 (-ToolsPath)")
    args = parser.parse_args()
    if args.only and args.from_builds:
        parser.error("--only builds, --from-builds does not: give one")

    first, _, second = git_version("--block-version").partition(";")
    if not second:
        sys.exit("git gives no version: a release needs one")
    commit_block = block_text(int(first), int(second))

    # A tag's notes and version, before anything is built
    note, url_base = None, None
    version = git_version("--version-string")
    if args.tag and not args.only:
        for needed in (RELEASE_NOTES / f"{args.tag}.md", RELEASE_NOTES / f"{args.tag}_note.txt"):
            if not needed.exists():
                sys.exit(f"{needed.relative_to(REPO)} is missing: a release's notes are written before its tag")
        if any(line.startswith("- ") for line in (RELEASE_NOTES / "next.md").read_text(encoding="utf-8").splitlines()):
            sys.exit("docs/releases/next.md still holds items: carry them into the notes and empty its list first")
        if f"v{version}" != args.tag:
            sys.exit(f"the firmware reports {version}, not the tag {args.tag}")
        note = (RELEASE_NOTES / f"{args.tag}_note.txt").read_text(encoding="utf-8").strip()
        if len(note.encode("utf-8")) > NOTE_MAX_BYTES:
            sys.exit(f"{args.tag}_note.txt is longer than {NOTE_MAX_BYTES} bytes")
        url_base = f"https://github.com/{args.repository}/releases/download/{args.tag}"

    families = [args.only] if args.only else sorted(BUILDS)
    if not args.from_builds:
        for family in families:
            for name, board, flags in BUILDS[family]:
                print(f"== {name}: {board} {' '.join(flags)}", flush=True)
                if family == "pico":
                    build(args.builds / name, board, flags, args.build_type)
                else:
                    build_esp32(args.builds / name, board, flags, args.build_type, args.idf_tools)
        for family in families:
            checked(args.builds, family, BUILDS[family], commit_block)
        if args.only:
            return 0
    else:
        for family in sorted(BUILDS):
            checked(args.builds, family, BUILDS[family], commit_block)

    b = args.builds
    subprocess.run([sys.executable, str(REPO / "scripts" / "release_manifest.py"), "--out-dir", str(args.out_dir),
                    "--version", version, "--note", note if note is not None else f"Build {version}.",
                    *(["--url-base", url_base] if url_base else []),
                    "--full-install", f"pico2_w={b / 'pico2_w' / 'full_install.uf2'}",
                    "--full-install", f"pico_w={b / 'pico_w' / 'full_install.uf2'}",
                    "--full-install", f"esp32s3_pico={b / 'esp32s3_pico' / 'full_install.bin'}",
                    "--image", f"pico2_w={b / 'pico2_w_update' / 'app.bin'}",
                    "--image", f"pico_w_a={b / 'pico_w_a_update' / 'app.bin'}",
                    "--image", f"pico_w_b={b / 'pico_w_b_update' / 'app.bin'}",
                    "--image", f"esp32s3_pico={b / 'esp32s3_pico' / 'app.bin'}"], check=True)


if __name__ == "__main__":
    sys.exit(main())
