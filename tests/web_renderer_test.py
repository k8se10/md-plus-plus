"""Runs web_renderer_test.html in headless Edge, served from this machine only."""
import functools
import http.server
import os
import pathlib
import socket
import subprocess
import sys
import tempfile
import threading

root = pathlib.Path(__file__).resolve().parent.parent
candidates = [pathlib.Path(os.environ[name]) / "Microsoft/Edge/Application/msedge.exe"
              for name in ("ProgramFiles(x86)", "ProgramFiles") if name in os.environ]
edge = next((path for path in candidates if path.exists()), None)
if edge is None:
    print("Microsoft Edge not found; skipped")
    sys.exit(77)


result, finished = [], threading.Event()
leaks = []  # Requests that a sealed document managed to make.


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
    browser = subprocess.Popen([edge, "--headless", "--disable-gpu", "--no-first-run", "--disable-features=msImplicitSignin", "--disable-sync", f"--user-data-dir={profile}", "--remote-debugging-port=0",
                                f"http://127.0.0.1:{server.server_port}/tests/web_renderer_test.html?{udp.getsockname()[1]}&{tcp.getsockname()[1]}"], stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
    finished.wait(60)
    subprocess.run(["taskkill", "/T", "/F", "/PID", str(browser.pid)], stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
    browser.wait()
server.shutdown()
result = result[0] if result else "no result from the page"
print(result)
sys.exit(0 if result == "WEB TESTS PASSED" else 1)
