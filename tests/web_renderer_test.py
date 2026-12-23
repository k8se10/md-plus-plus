"""Runs web_renderer_test.html in headless Edge, or Chrome on Linux, served from this machine only."""
import functools
import http.server
import json
import os
import pathlib
import shutil
import signal
import socket
import subprocess
import sys
import tempfile
import threading

root = pathlib.Path(__file__).resolve().parent.parent
converter = pathlib.Path(sys.argv[1]).resolve() if len(sys.argv) > 1 else None
candidates = [pathlib.Path(os.environ[name]) / "Microsoft/Edge/Application/msedge.exe"
              for name in ("ProgramFiles(x86)", "ProgramFiles") if name in os.environ]
candidates += [pathlib.Path(found) for found in map(shutil.which, ("google-chrome", "chromium", "microsoft-edge")) if found and os.name != "nt"]
edge = next((path for path in candidates if path.exists()), None)
if edge is None:
    print("Microsoft Edge (or Chrome on Linux) not found; skipped")
    sys.exit(77)


result, finished = [], threading.Event()
leaks = []  # Requests that a sealed document managed to make.


native = {}  # Name: source and what the native converter makes of it.


def convert_all(folder):
    """Every document we have, through mdp2md. The page then does the same with the web build."""
    documents = {path.name: path.read_bytes() for path in [*(root / "docs").glob("*.mdp"), *(root / "docs").glob("*.md"), root / "README.md", *(root / "tests/fixtures").glob("*")] if path.is_file()}
    block = b"\n<!--mdp-data 1\nfile path=\"a.txt\" size=5 sha256=2cf24dba5fb0a30e26e83b2ac5b9e29e1b161e5c1fa7425e73043362938b9824 encoding=base64\naGVsbG8=\nend\n-->\n"
    documents |= {
        "empty.mdp": b"", "text-after.mdp": b"[a](mdp:a.txt)\n" + block + b"Added.\n",
        "conflict.mdp": b"[a](mdp:a.txt)\n" + block.replace(b"file ", b"<<<<<<< HEAD\nfile ").replace(b"end\n", b"end\n=======\n>>>>>>> other\n"),
        "colour.mdp": f"a <!--mdp color=red size=2-->b\r\n\r\n- {chr(233)}{chr(0x1F600)}<!--/mdp-->\r\n".encode(), "newer.mdp": b"<!--mdp-type mdp=9-->\n\nHi",
        "drawing.mdp": b"```mdp-svg name=a width=5\n<svg/>\n```\n"}
    for name, source in documents.items():
        try:
            source.decode()
        except UnicodeDecodeError:
            continue
        name = name.replace(" ", "-")
        file, out = folder / "document.mdp", folder / "document.md"
        file.write_bytes(source)
        subprocess.run([converter, file, "-o", out, "--force"], check=True, stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
        native[name] = {"source": source, "result": out.read_bytes()}


if converter:
    with tempfile.TemporaryDirectory() as made:
        convert_all(pathlib.Path(made))


class Handler(http.server.SimpleHTTPRequestHandler):
    extensions_map = {**http.server.SimpleHTTPRequestHandler.extensions_map, ".js": "text/javascript"}

    def do_GET(self):
        if self.path.startswith("/leak?"):
            leaks.append(self.path)
        if self.path == "/leaks":
            body = "\n".join(leaks).encode()
            self.send_response(200)
            self.send_header("Content-Length", str(len(body)))
            self.end_headers()
            return self.wfile.write(body)
        if self.path.startswith("/native/"):
            kind, _, name = self.path[len("/native/"):].partition("/")
            body = native[name][kind] if name else json.dumps(list(native)).encode()
            self.send_response(200)
            self.send_header("Content-Type", "text/plain; charset=utf-8")
            self.send_header("Content-Length", str(len(body)))
            self.end_headers()
            return self.wfile.write(body)
        super().do_GET()

    def do_POST(self):
        if self.path == "/result":
            result.append(self.rfile.read(int(self.headers["Content-Length"])).decode())
            finished.set()
        else:
            leaks.append(self.path)
        self.send_response(204)
        self.end_headers()

    def log_message(self, *args):
        pass


def hear_packets():
    while True:
        leaks.append("WebRTC packet to port " + str(udp.getsockname()[1]) + " " + str(len(udp.recvfrom(2000)[0])))


def hear_connections():
    while True:
        tcp.accept()[0].close()
        leaks.append("connection hint")


tcp = socket.socket()
tcp.bind(("127.0.0.1", 0))
tcp.listen()
threading.Thread(target=hear_connections, daemon=True).start()
udp = socket.socket(socket.AF_INET, socket.SOCK_DGRAM)
udp.bind(("127.0.0.1", 0))
threading.Thread(target=hear_packets, daemon=True).start()
server = http.server.ThreadingHTTPServer(("127.0.0.1", 0), functools.partial(Handler, directory=root))
threading.Thread(target=server.serve_forever, daemon=True).start()
with tempfile.TemporaryDirectory(ignore_cleanup_errors=True) as profile:
    # msImplicitSignin off: Edge would sign the test's profile in with the user's Windows account. --guest does not stop that.
    # In real time: the sealed frames are other processes, which a virtual clock does not wait for.
    as_root = ["--no-sandbox"] if os.name != "nt" and os.geteuid() == 0 else []  # Chrome's own rule, as in a container.
    browser = subprocess.Popen([edge, *as_root, "--headless", "--disable-gpu", "--no-first-run", "--disable-features=msImplicitSignin", "--disable-sync", f"--user-data-dir={profile}", "--remote-debugging-port=0",
                                f"http://127.0.0.1:{server.server_port}/tests/web_renderer_test.html?{udp.getsockname()[1]}&{tcp.getsockname()[1]}"], stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL, start_new_session=os.name != "nt")
    finished.wait(100)
    if os.name == "nt":
        subprocess.run(["taskkill", "/T", "/F", "/PID", str(browser.pid)], stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
    else:
        os.killpg(browser.pid, signal.SIGKILL)
    browser.wait()
server.shutdown()
result = result[0] if result else "no result from the page"
print(result)
sys.exit(0 if result == "WEB TESTS PASSED" else 1)
