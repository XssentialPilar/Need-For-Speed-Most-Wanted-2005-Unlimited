"""Check includes, literal PowerShell source paths and local Markdown links without Git or a compiler."""

from pathlib import Path
import posixpath
import re
import stat
from urllib.parse import unquote

ROOT = Path(__file__).resolve().parents[1]
TREES = {"src", "artwork", "tests", "installer", "docs", "third-party"}
SOURCES = {".c", ".cc", ".cpp", ".cxx", ".h", ".hh", ".hpp", ".hxx", ".inc", ".hlsl", ".hlsli"}
INCLUDE = re.compile(r'^\s*#\s*include\s*"([^"]+)"')
# Only literal source inputs. Skip output directories and computed paths.
JOIN_PATH = re.compile(r"Join-Path\s+\$(PSScriptRoot|project)\s+'([^']+\.(?:ps1|py|iss|c|cpp|h|hpp|inc|hlsl|def|rc|tsv))'", re.I)
# Inline links, images and reference definitions. Ignore optional link titles.
LINK = re.compile(r'(?:\]\(\s*|^\s*\[[^]]+\]:\s*)(<[^>]+>|(?:[^\s()]|\([^()]*\))+)(?=\s|\)|$)')


def inventory(folder, files, directories):
    for path in folder.iterdir():
        info = path.lstat()
        attributes = getattr(info, "st_file_attributes", 0)
        if stat.S_ISLNK(info.st_mode) or attributes & stat.FILE_ATTRIBUTE_REPARSE_POINT:
            continue
        name = path.relative_to(ROOT).as_posix()
        if stat.S_ISDIR(info.st_mode):
            if folder == ROOT and name not in TREES:
                continue
            if path.name.lower() in {".git", "dist", "juego", "juegos"}:
                continue
            directories.add(name)
            inventory(path, files, directories)
        elif stat.S_ISREG(info.st_mode):
            files.add(name)


def references(path, kind):
    fence = None
    # A few vendor headers have non-UTF-8 copyright comments.
    text = path.read_text(encoding="utf-8-sig", errors="replace")
    for number, line in enumerate(text.splitlines(), 1):
        if kind == "script paths":
            for base, target in JOIN_PATH.findall(line):
                if base.lower() == "project":
                    target = posixpath.relpath(target, path.parent.relative_to(ROOT).as_posix())
                yield number, target
            continue
        if kind == "includes":
            if match := INCLUDE.match(line):
                yield number, match[1]
            continue
        marker = line.lstrip()[:3]
        if marker in {"```", "~~~"}:
            fence = None if marker == fence else fence or marker
        elif not fence:
            for match in LINK.finditer(line):
                target = re.split(r"[?#]", match[1].strip("<>"), 1)[0]
                if target and not re.match(r"(?i)^(?:[a-z][\w+.-]*://|//|mailto:)", target):
                    yield number, unquote(target)


def main():
    files, directories = set(), {"."}
    inventory(ROOT, files, directories)
    counts = {"includes": 0, "script paths": 0, "links": 0}
    errors = 0
    for name in sorted(files):
        path = ROOT / name
        suffix = path.suffix.lower()
        if suffix == ".md":
            kind = "links"
        elif suffix == ".ps1":
            kind = "script paths"
        elif suffix in SOURCES or name == "installer/Unlimited.iss" or (suffix == ".iss" and name.startswith("installer/include/")):
            kind = "includes"
        else:
            continue
        for number, target in references(path, kind):
            counts[kind] += 1
            # Match actual directory entries exactly, even on case-insensitive filesystems.
            # Never open a path supplied by a document or include directive.
            dest = posixpath.normpath(posixpath.join(posixpath.dirname(name), target.replace("\\", "/")))
            if dest not in files and not (kind == "links" and dest in directories):
                print(f"{name}:{number}: missing or incorrectly capitalized path: {target}")
                errors += 1
    print(f"Checked {counts['includes']} includes, {counts['script paths']} script paths and {counts['links']} local links. Errors: {errors}")
    return 1 if errors else 0


if __name__ == "__main__":
    raise SystemExit(main())
