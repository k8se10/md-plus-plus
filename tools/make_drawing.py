"""Makes docs/mathjax.js and docs/mermaid.js from the two npm packages, unpacked.

Usage: make_drawing.py folder/of/mathjax folder/of/mermaid

The versions and checksums are in vendor/README.md. MathJax's own bundle asks its website for
rarer commands when they are used. Ours has them inside, as nothing here may load anything.
"""
import json
import pathlib
import sys

EXTENSIONS = ("amscd bbox boldsymbol braket cancel cases centernot color enclose extpfeil gensymb mathtools mhchem textcomp unicode units upgreek verb").split()
root = pathlib.Path(__file__).resolve().parent.parent
mathjax, mermaid = (pathlib.Path(each) for each in sys.argv[1:3])


def version(package):
    return json.loads((package / "package.json").read_text(encoding="utf-8"))["version"]


parts = [mathjax / "tex-svg.js", *(mathjax / "input" / "tex" / "extensions" / f"{name}.js" for name in EXTENSIONS)]
made = {
    "mathjax.js": (f"/*! MathJax {version(mathjax)}, https://www.mathjax.org, Apache License 2.0, see LICENSES.txt. Made by tools/make_drawing.py. */\n", parts),
    "mermaid.js": (f"/*! Mermaid {version(mermaid)}, https://mermaid.js.org, MIT License, see LICENSES.txt. Made by tools/make_drawing.py. */\n", [mermaid / "dist" / "mermaid.min.js"]),
}
for name, (head, files) in made.items():
    text = head + "\n;\n".join(file.read_text(encoding="utf-8").strip() for file in files) + "\n"
    (root / "docs" / name).write_bytes(text.encode("utf-8"))
    print(name, len(text.encode("utf-8")))
