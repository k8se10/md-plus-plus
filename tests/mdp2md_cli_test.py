"""Runs the real mdp2md.exe against real files."""
import base64
import hashlib
import pathlib
import subprocess
import sys
import tempfile

exe = sys.argv[1]


def run(*args):
    return subprocess.run([exe, *map(str, args)], capture_output=True, text=True, encoding="utf-8")


def attachment(path, data):
    return (f'file path="{path}" size={len(data)} sha256={hashlib.sha256(data).hexdigest()} encoding=base64\n'
            f"{base64.encodebytes(data).decode()}end\n")


with tempfile.TemporaryDirectory() as folder:
    root = pathlib.Path(folder) / "döc folder"
    root.mkdir()
    image = bytes(range(256)) * 300
    source = root / "nöte.mdp"
    text = ("# T\r\n<!--mdp color=red-->r<!--/mdp-->\r\n![i](mdp:img/ü.png)\r\n"
            "\r\n<!--mdp-data 1\n" + attachment("img/ü.png", image) + "-->\n")
    source.write_bytes(text.encode())
    before = source.read_bytes()

    result = run(source)
    assert result.returncode == 0, result
    assert "Simplified" in result.stdout, result
    output = root / "nöte.md"
    expected = "# T\r\nr\r\n![i](n%C3%B6te.assets/img/%C3%BC.png)\r\n\r\n"
    assert output.read_bytes() == expected.encode(), output.read_bytes()
    assert (root / "nöte.assets" / "img" / "ü.png").read_bytes() == image
    assert source.read_bytes() == before

    output.write_text("mine")
    assert run(source).returncode == 1
    assert output.read_text() == "mine", "must not overwrite without --force"
    assert run(source, "--force").returncode == 0
    assert output.read_bytes() == expected.encode()
    assert not list(root.rglob("*.tmp"))

    double = root / "x.mdp.md"
    double.write_text("hi")
    assert run(double).returncode == 0 and (root / "x.md").read_text() == "hi"
    assert run(double, "-o", double, "--force").returncode == 1 and double.read_text() == "hi"

    utf16 = root / "u.mdp"
    utf16.write_bytes("hello".encode("utf-16"))
    assert run(utf16).returncode == 1 and not (root / "u.md").exists()
    empty = root / "e.mdp"
    empty.write_bytes(b"")
    assert run(empty).returncode == 0 and (root / "e.md").read_bytes() == b""
    assert run(root / "missing.mdp").returncode == 1
    assert run().returncode == 1
print("ok")
