"""
Make the parsed Kconfig of one CPU core: of each dir given, its Kconfig and what it sources
(rsource), into the dir given for it:
  --dir <src> <out>       as it is
  --yaml-dir <src> <out>  its templates filled from the core's YAML first (parse_kconfig.py)
Then every symbol TLK_<NAME> gets the core's prefix (a slave core of a multi-core chip):
TLK_GPIO -> TLK_N22_GPIO, not in a string ("TLK_UART_PARITY_NONE", a C name). master:TLK_<NAME>
is not the core's symbol (the master core's, the application's): it stays TLK_<NAME>. Without a prefix (the master core, a single-core chip) only master: is removed.
An out dir's Kconfig is touched when anything in the dir changed: it is the dir's output for CMake.

Usage: kconfig_tree_gen.py [--prefix TLK_<CPU>_] [--properties <pkl>]
                           [--dir <src> <out>] ... [--yaml-dir <src> <out>] ...
"""

import argparse
import glob
import os
import pickle
import re
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / "parsers"))
from parse_kconfig import is_template, parse  # noqa: E402

SOURCE_RE = re.compile(r'^\s*(source|rsource|osource|orsource)\s+"([^"]+)"')
SYMBOL_RE = re.compile(r"^[ \t]*(?:config|menuconfig|choice)[ \t]+(\w+)", re.M)
NAME_RE = re.compile(r'"[^"\n]*"|master:(TLK_[A-Z0-9_]+)\b|\bTLK_([A-Z0-9_]+)\b')  # A string stays


class Tree:
    def __init__(self, prefix, properties):
        self.prefix = prefix
        self.properties = properties
        self.files = {}  # output path -> text

    def add_dir(self, src: Path, out: Path, yaml):
        """The dir's Kconfig and what it sources, into out."""
        self.add(src / "Kconfig", src, out, yaml)

    def add(self, path: Path, src: Path, out: Path, yaml):
        target = out / path.relative_to(src)
        if target in self.files or not path.is_file():
            return
        text = path.read_text(encoding="utf-8")
        if is_template(text):
            if not yaml:
                raise SystemExit(f"kconfig_tree_gen.py: {path}: a template, its dir is not filled from the YAML")
            text = parse(text, self.properties) + "\n"
        self.files[target] = self.rename(path, text)

        for line in text.splitlines():
            m = SOURCE_RE.match(line)
            if not m:
                continue
            how, source = m.groups()
            if "$(" in source or how in ("source", "osource"):
                raise SystemExit(f"kconfig_tree_gen.py: {path}: '{source}': only rsource next to the file")
            found = glob.glob(str(path.parent / source))
            if not found and how == "rsource":
                raise SystemExit(f"kconfig_tree_gen.py: {path}: '{source}' not found")
            for found_path in sorted(found):
                self.add(Path(os.path.normpath(found_path)), src, out, yaml)

    def rename(self, path, text):
        """The core's prefix on its symbols, master: removed."""
        if self.prefix:
            for name in SYMBOL_RE.findall(text):
                if not name.startswith("TLK_"):
                    raise SystemExit(f"kconfig_tree_gen.py: {path}: {name}: a symbol must start with TLK_")
        def sub(m):
            if m.group(1):
                return m.group(1)
            if m.group(2) and self.prefix:
                return self.prefix + m.group(2)
            return m.group(0)

        return NAME_RE.sub(sub, text)


def write_files(files: dict, dirs):
    """Write the changed files, remove the old Kconfig files (of a removed module: modules/Kconfig sources
    */Kconfig), touch the Kconfig of a dir that changed."""
    changed = set()
    for path, text in files.items():
        if not (path.is_file() and path.read_text(encoding="utf-8") == text):
            path.parent.mkdir(parents=True, exist_ok=True)
            path.write_text(text, encoding="utf-8")
            changed.add(path)
    for d in dirs:
        if d.is_dir():
            for path in d.rglob("Kconfig*"):
                if path.is_file() and path not in files:
                    path.unlink()
                    changed.add(path)
    for d in dirs:
        if (d / "Kconfig").is_file() and any(d in path.parents for path in changed):
            (d / "Kconfig").touch()


def main():
    parser = argparse.ArgumentParser()
    parser.add_argument("--prefix", default="", help="The core's prefix of TLK_<NAME>: TLK_<CPU>_")
    parser.add_argument("--properties", help="The core's merged YAML, properties.pkl")
    parser.add_argument("--dir", nargs=2, type=Path, action="append", default=[], metavar=("SRC", "OUT"))
    parser.add_argument("--yaml-dir", nargs=2, type=Path, action="append", default=[], metavar=("SRC", "OUT"))
    args = parser.parse_args()

    properties = None
    if args.properties:
        with open(args.properties, "rb") as f:
            properties = pickle.load(f)
    elif args.yaml_dir:
        raise SystemExit("kconfig_tree_gen.py: --yaml-dir needs --properties")

    tree = Tree(args.prefix, properties)
    dirs = [(src, out, False) for src, out in args.dir] + [(src, out, True) for src, out in args.yaml_dir]
    for src, out, yaml in dirs:
        tree.add_dir(src.resolve(), out.resolve(), yaml)
    write_files(tree.files, [out.resolve() for _, out, _ in dirs])


if __name__ == "__main__":
    main()
