"""Compare two Pico builds' images byte for byte: what a user's unit runs, not only its symbols' sizes (ADR-007).

The owner, 2026-11-29: until ADR-007's last sign-off no Pico is run, and the Pico W's and Pico 2 W's images are to stay
binary identical to what they were, but for a bug's fix or a dependency's update with its reason. Two builds of the
same code from two commits differ in three places only, each found here, not guessed:
- the version's text (`version_string`), when the two commits' versions differ: build both at the same count of commits
  since the tag, so the text is the same length and nothing after it moves (an empty commit or two on a branch of the
  base, made by `git commit-tree`);
- the commit's text (`vcs_hash`), 8 characters;
- the image's seal: the SHA-256 the build writes into the image's last block (32 bytes near its end).
Each other file of a build (the Pico W's bootloader, the Pico 2 W's partition table) must not differ at all.

Usage:
    python tools/image_compare.py build_adr007/cmp_base_w build_adr007/cmp_g2_w

Each folder is a build's (app.elf and app.bin beside it). Ends with VERDICT PASS or VERDICT FAIL and exits 0 or 1.
"""

import argparse
import pathlib
import struct
import sys

SEAL_BYTES = 32
SEAL_WITHIN = 128           # the seal lies in the image's last block, within this many bytes of its end
OTHER_FILES = ("bootloader.bin", "partition_table.bin")


def load_segments(elf):
    """
    The ELF's loaded segments, with the address its binary starts at.

    Returns:
        (start, segments): the lowest address a loaded segment with bytes is put at (in flash), and a list of
        (virtual address, file bytes) for reading what a pointer points to.
    """
    data = elf.read_bytes()
    phoff, = struct.unpack_from("<I", data, 0x1C)
    phentsize, phnum = struct.unpack_from("<HH", data, 0x2A)
    starts, segments = [], []
    for idx in range(phnum):
        p_type, p_offset, p_vaddr, p_paddr, p_filesz = struct.unpack_from("<5I", data, phoff + idx * phentsize)
        if p_type == 1 and p_filesz > 0:     # PT_LOAD with bytes in the file
            starts.append(p_paddr)
            segments.append((p_vaddr, p_paddr, data[p_offset:p_offset + p_filesz]))
    return min(starts), segments


def symbol_value(elf, name):
    """A symbol's address, from the ELF's symbol table (pyelftools)."""
    from elftools.elf.elffile import ELFFile
    with open(elf, "rb") as file:
        symbols = ELFFile(file).get_section_by_name(".symtab").get_symbol_by_name(name)
        if not symbols:
            raise ValueError(f"{elf} has no symbol {name}")
        return symbols[0]["st_value"]


def text_range(elf, name):
    """
    Where a text a pointer symbol points to lies in the binary: `version_string` and `vcs_hash` are each a pointer to
    their text (gen_version.py).

    Returns:
        (first byte's offset in the binary, its length).
    """
    start, segments = load_segments(elf)
    pointer_at = symbol_value(elf, name)

    def read(address, size, physical=False):
        for vaddr, paddr, data in segments:
            base = paddr if physical else vaddr
            if base <= address < base + len(data):
                return data[address - base:address - base + size], paddr + (address - base)
        raise ValueError(f"{elf}: nothing loaded at {address:#x}")

    pointer, _ = read(pointer_at, 4)
    target, = struct.unpack("<I", pointer)
    text, load_address = read(target, 64)
    length = text.index(b"\0")
    return load_address - start, length


def differing_runs(before, after):
    """The runs of bytes that differ, as (first, past the last) offsets."""
    runs, first = [], None
    for idx in range(max(len(before), len(after))):
        differs = idx >= len(before) or idx >= len(after) or before[idx] != after[idx]
        if differs and first is None:
            first = idx
        elif not differs and first is not None:
            runs.append((first, idx))
            first = None
    if first is not None:
        runs.append((first, max(len(before), len(after))))
    return runs


def compare_image(before_dir, after_dir):
    """
    The two builds' app.bin, every differing byte placed in the version's text, the commit's or the seal.

    Returns:
        A list of failures, empty when every difference is one of the three.
    """
    failures = []
    before = (before_dir / "app.bin").read_bytes()
    after = (after_dir / "app.bin").read_bytes()
    if len(before) != len(after):
        return [f"app.bin is {len(before)} bytes before and {len(after)} after"]
    allowed = []
    for name in ("version_string", "vcs_hash"):
        first_before, length_before = text_range(before_dir / "app.elf", name)
        first_after, length_after = text_range(after_dir / "app.elf", name)
        if (first_before, length_before) != (first_after, length_after):
            failures.append(f"{name}: {length_before} bytes at {first_before:#x} before, {length_after} at "
                            f"{first_after:#x} after: build both at the same count of commits")
        allowed.append((name, first_after, first_after + length_after))
    runs = differing_runs(before, after)
    seal = [run for run in runs if run[0] >= len(after) - SEAL_WITHIN]
    if seal and seal[-1][1] - seal[0][0] > SEAL_BYTES:
        failures.append(f"bytes {seal[0][0]:#x} to {seal[-1][1]:#x} differ near the end: more than the "
                        f"{SEAL_BYTES}-byte seal")
    if seal:
        allowed.append(("the seal", seal[0][0], seal[0][0] + SEAL_BYTES))
    counted = {name: 0 for name, _, _ in allowed}
    for first, past in runs:
        place = next((name for name, low, high in allowed if low <= first and past <= high), None)
        if place is None:
            failures.append(f"app.bin bytes {first:#x} to {past:#x} differ, in none of the version's text, the "
                            f"commit's or the seal")
        else:
            counted[place] += past - first
    print(f"app.bin: {len(after)} bytes, {sum(past - first for first, past in runs)} differ: "
          + ", ".join(f"{count} in {name}" for name, count in counted.items()))
    return failures


def main():
    parser = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    parser.add_argument("before", type=pathlib.Path, help="the base's build folder")
    parser.add_argument("after", type=pathlib.Path, help="the change's build folder")
    args = parser.parse_args()

    failures = compare_image(args.before, args.after)
    for name in OTHER_FILES:
        before, after = args.before / name, args.after / name
        if not before.exists() and not after.exists():
            continue
        if not before.exists() or not after.exists():
            failures.append(f"{name} is in one build only")
            continue
        same = before.read_bytes() == after.read_bytes()
        print(f"{name}: {after.stat().st_size} bytes, {'the same' if same else 'DIFFERENT'}")
        if not same:
            failures.append(f"{name} differs")
    if failures:
        print("VERDICT FAIL " + "; ".join(failures))
        return 1
    print("VERDICT PASS")
    return 0


if __name__ == "__main__":
    sys.exit(main())
