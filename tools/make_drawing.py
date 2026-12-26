"""Makes docs/mathjax.js and docs/mermaid.js from the npm packages, unpacked.

Usage: make_drawing.py folder/of/mathjax folder/of/mathjax-newcm-font folder/of/mathjax-mhchem-font-extension folder/of/mermaid

The versions and checksums are in vendor/README.md. MathJax's own bundle asks its website for
rarer commands and alphabets when they are used. Ours has them inside, as nothing here may load anything.
"""
import json
import pathlib
import sys

# One that needs another comes after it: a mistake here loses every one behind it.
EXTENSIONS = ("amscd bbox boldsymbol braket enclose cancel empheq cases centernot color extpfeil gensymb mathtools mhchem textcomp unicode units upgreek verb").split()
# The parts of the font that formulas use. The rest, such as Cyrillic and Greek with accents, is
# five times as large; letters from it are written with the PC's own fonts.
FONT = "arrows calligraphic double-struck fraktur latin math monospace sans-serif script shapes".split()
root = pathlib.Path(__file__).resolve().parent.parent
mathjax, font, arrows, mermaid = (pathlib.Path(each) for each in sys.argv[1:5])


def version(package):
    return json.loads((package / "package.json").read_text(encoding="utf-8"))["version"]


parts = [mathjax / "tex-svg.js", *(mathjax / "input" / "tex" / "extensions" / f"{name}.js" for name in EXTENSIONS),
         *(font / "svg" / "dynamic" / f"{name}.js" for name in FONT), arrows / "svg.js"]
if {version(font), version(arrows)} != {version(mathjax)}:
    sys.exit("The fonts must have the same version as MathJax")
made = {
    "mathjax.js": (f"/*! MathJax {version(mathjax)}, https://www.mathjax.org, Apache License 2.0, see LICENSES.txt. Made by tools/make_drawing.py. */\n", parts),
    "mermaid.js": (f"/*! Mermaid {version(mermaid)}, https://mermaid.js.org, MIT License, see LICENSES.txt. Made by tools/make_drawing.py. */\n", [mermaid / "dist" / "mermaid.min.js"]),
}
for name, (head, files) in made.items():
    text = head + "\n;\n".join(file.read_text(encoding="utf-8").strip() for file in files) + "\n"
    (root / "docs" / name).write_bytes(text.encode("utf-8"))
    print(name, len(text.encode("utf-8")))
