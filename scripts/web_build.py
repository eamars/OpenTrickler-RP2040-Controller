"""
The web pages from their sources (ADR-008): each page's markup, its stylesheet and its script joined into one file,
gzipped, as the unit would serve it, with each one's size printed. The styles are plain CSS of our own (ADR-008,
gate 1: chosen by the owner over Tailwind with daisyUI, whose trimmed CSS was about nine times larger gzipped). The
stylesheet and the script both lose their comments and indents (ADR-020, gate 2): the sources keep them for whoever
reads them, the unit serves the page without them.

    venv\\Scripts\\python scripts\\web_build.py [--out build_web]

Only the Python standard library is used.
"""
import argparse
import gzip
import re
from pathlib import Path

REPO = Path(__file__).resolve().parents[1]
SOURCES = REPO / "src" / "web" / "api" / "portal"
# The script's parts, joined in this order: the shared part first, the start last
SCRIPTS = ["common.js", "stream.js", "trickler.js", "form.js", "settings.js", "powders.js", "loads.js", "unit.js", "update.js",
           "setup.js", "main.js"]


def minify_css(css):
    """
    Plain CSS made smaller as a minifier would: comments and runs of white space out.

    Args:
        css: the stylesheet's text.

    Returns:
        The text, smaller.
    """
    css = re.sub(r"/\*.*?\*/", "", css, flags=re.S)
    css = re.sub(r"\s+", " ", css)
    css = re.sub(r"\s*([{};:,>])\s*", r"\1", css)
    return css.replace(";}", "}").strip()


# A "/" after one of these, or at the start, begins a regular expression; after anything else it divides
REGEX_AFTER = set("(,=:[!&|?{};+-*%<>~^")
REGEX_AFTER_WORDS = {"return", "typeof", "case", "do", "else", "in", "of", "new", "delete", "void", "throw",
                     "instanceof", "yield", "await"}


class _Script:
    """The script read once, its comments and the space that only indents left out (minify_js)."""

    def __init__(self, text):
        self.text = text
        self.at = 0
        self.out = []

    def emit(self, part):
        self.out.append(part)

    def last_code(self):
        """The last character written that is not white space, and the word it ends, if any."""
        written = "".join(self.out[-40:]).rstrip()
        if not written:
            return "", ""
        word = re.search(r"[A-Za-z_$][\w$]*$", written)
        return written[-1], word.group(0) if word else ""

    def newline(self):
        """A line's end in code: its trailing space out, and never two in a row (an empty line is gone)."""
        while self.out and self.out[-1] in (" ", "\t"):
            self.out.pop()
        if self.out and self.out[-1] != "\n":
            self.emit("\n")
        self.at += 1
        while self.at < len(self.text) and self.text[self.at] in " \t":
            self.at += 1                # the next line's indent

    def quoted(self, quote):
        """A string, copied as it is."""
        start = self.at
        self.at += 1
        while self.text[self.at] != quote:
            if self.text[self.at] == "\n":
                raise ValueError(f"a string not closed on its line, at {start}")
            self.at += 2 if self.text[self.at] == "\\" else 1
        self.at += 1
        self.emit(self.text[start:self.at])

    def regex(self):
        """A regular expression, copied as it is: its classes may hold a "/"."""
        start = self.at
        self.at += 1
        in_class = False
        while in_class or self.text[self.at] != "/":
            char = self.text[self.at]
            if char == "\n":
                raise ValueError(f"a regular expression not closed on its line, at {start}")
            if char == "\\":
                self.at += 1
            elif char == "[":
                in_class = True
            elif char == "]":
                in_class = False
            self.at += 1
        self.at += 1
        while self.at < len(self.text) and self.text[self.at].isalpha():
            self.at += 1                # its flags
        self.emit(self.text[start:self.at])

    def template(self):
        """A template literal, its text copied as it is, its ${...} read as code."""
        self.emit("`")
        self.at += 1
        while self.text[self.at] != "`":
            if self.text.startswith("${", self.at):
                self.emit("${")
                self.at += 2
                self.code(stop_at_brace=True)
                self.emit("}")
                self.at += 1
            else:
                step = 2 if self.text[self.at] == "\\" else 1
                self.emit(self.text[self.at:self.at + step])
                self.at += step
        self.emit("`")
        self.at += 1

    def code(self, stop_at_brace=False):
        """Code, up to its end or, in a template's ${...}, to the brace that closes it."""
        depth = 0
        text = self.text
        while self.at < len(text):
            char = text[self.at]
            if text.startswith("//", self.at):
                end = text.find("\n", self.at)
                self.at = len(text) if end < 0 else end
            elif text.startswith("/*", self.at):
                end = text.index("*/", self.at) + 2
                spans = "\n" in text[self.at:end]
                self.at = end
                if spans:
                    self.at -= 1        # read as a line's end, so what the comment parted stays parted
                    self.newline()
                elif self.out and self.out[-1] not in (" ", "\n"):
                    self.emit(" ")
            elif char == "\n":
                self.newline()
            elif char in "'\"":
                self.quoted(char)
            elif char == "`":
                self.template()
            elif char == "/":
                last, word = self.last_code()
                if last == "" or last in REGEX_AFTER or word in REGEX_AFTER_WORDS:
                    self.regex()
                else:
                    self.emit(char)
                    self.at += 1
            else:
                if stop_at_brace:
                    if char == "{":
                        depth += 1
                    elif char == "}":
                        if depth == 0:
                            return
                        depth -= 1
                self.emit(char)
                self.at += 1


def minify_js(script):
    """
    The script made smaller, its meaning unchanged: comments, indents, trailing space and empty lines out. Every
    string, template literal and regular expression is copied as it is, and every line's end in code is kept, so no
    statement's end the language finds by a line changes.

    Args:
        script: the script's text.

    Returns:
        The text, smaller.
    """
    reader = _Script(script)
    reader.code()
    return "".join(reader.out).strip() + "\n"


def join(css, script):
    """
    The portal's page with its stylesheet and script inside it.

    Args:
        css: the stylesheet.
        script: the script.

    Returns:
        The page's text.
    """
    page = (SOURCES / "index.html").read_text(encoding="utf-8")
    return page.replace("/*STYLE*/", css).replace("/*SCRIPT*/", script)


def write(out, name, page):
    """
    A page and its gzipped copy into the output folder, and a line of their sizes.

    Args:
        out: the output folder.
        name: the page's file name.
        page: its text.
    """
    raw = page.encode("utf-8")
    packed = gzip.compress(raw, compresslevel=9, mtime=0)
    (out / name).write_bytes(raw)
    (out / (name + ".gz")).write_bytes(packed)
    print(f"{name:<22} {len(raw):>8,} bytes  {len(packed):>7,} gzipped")


def write_header(path, page):
    """
    The page gzipped, as a C header the firmware serves it from (ADR-008, gate 3): `web_portal_gz`, its length beside
    it. Written only when it changes, so the build compiles it again only then.

    Args:
        path: the header's path.
        page: the page's text.
    """
    packed = gzip.compress(page.encode("utf-8"), compresslevel=9, mtime=0)
    rows = [", ".join(f"0x{byte:02x}" for byte in packed[at:at + 16]) for at in range(0, len(packed), 16)]
    text = ("// Made by scripts/web_build.py from src/web/api/portal (ADR-008, gate 3): the portal, gzipped. Do not edit\n"
            "#ifndef WEB_PORTAL_GZ_H_\n#define WEB_PORTAL_GZ_H_\n\n#include <stddef.h>\n#include <stdint.h>\n\n"
            f"static const uint8_t web_portal_gz[{len(packed)}] = {{\n    " + ",\n    ".join(rows) + "\n};\n"
            f"static const size_t web_portal_gz_len = {len(packed)};\n\n#endif  // WEB_PORTAL_GZ_H_\n")
    target = Path(path)
    if not target.exists() or target.read_text(encoding="utf-8") != text:
        target.parent.mkdir(parents=True, exist_ok=True)
        target.write_text(text, encoding="utf-8")
    print(f"{target.name:<22} {len(packed):>8,} bytes gzipped, into the firmware")


def main():
    """Build the pages into the output folder, and the firmware's header when asked."""
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument("--out", default=str(REPO / "build_web"))
    parser.add_argument("--header", help="also the portal gzipped as a C header, for the firmware's build")
    args = parser.parse_args()
    out = Path(args.out)
    out.mkdir(parents=True, exist_ok=True)
    script = minify_js("\n".join((SOURCES / name).read_text(encoding="utf-8") for name in SCRIPTS))
    plain = minify_css((SOURCES / "plain.css").read_text(encoding="utf-8"))
    print(f"{'the script':<22} {len(script.encode()):>8,} bytes  {len(gzip.compress(script.encode(), 9)):>7,} gzipped")
    print(f"{'plain CSS':<22} {len(plain.encode()):>8,} bytes  {len(gzip.compress(plain.encode(), 9)):>7,} gzipped")
    page = join(plain, script)
    write(out, "index.html", page)
    if args.header:
        write_header(args.header, page)


if __name__ == "__main__":
    main()
