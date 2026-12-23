"""Puts the npm package together in build/npm. Does not publish it.

Usage: make_npm_package.py [folder]
"""
import json
import pathlib
import shutil
import sys

root = pathlib.Path(__file__).resolve().parent.parent
source = root / "src/library/npm"
target = pathlib.Path(sys.argv[1]) if len(sys.argv) > 1 else root / "build/npm"
target.mkdir(parents=True, exist_ok=True)
for name in ("package.json", "README.md", "index.d.ts"):
    shutil.copy(source / name, target)
for name in json.loads((source / "package.json").read_text())["files"]:
    if name != "index.d.ts":
        shutil.copy(root / "docs" / name, target)
shutil.copy(root / "LICENSE-MIT", target / "LICENSE")
print("Wrote", target)
