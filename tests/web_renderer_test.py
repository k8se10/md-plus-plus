"""Runs web_renderer_test.html in headless Edge, served from this machine only."""
import functools
import html
import http.server
import os
import pathlib
import re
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


class Handler(http.server.SimpleHTTPRequestHandler):
    extensions_map = {**http.server.SimpleHTTPRequestHandler.extensions_map, ".js": "text/javascript"}

    def log_message(self, *args):
        pass


server = http.server.ThreadingHTTPServer(("127.0.0.1", 0), functools.partial(Handler, directory=root))
threading.Thread(target=server.serve_forever, daemon=True).start()
with tempfile.TemporaryDirectory(ignore_cleanup_errors=True) as profile:
    page = subprocess.run(
        [edge, "--headless", "--disable-gpu", "--no-first-run", f"--user-data-dir={profile}", "--virtual-time-budget=20000",
         "--dump-dom", f"http://127.0.0.1:{server.server_port}/tests/web_renderer_test.html"],
        capture_output=True, text=True, encoding="utf-8", timeout=90).stdout
server.shutdown()
found = re.search(r'<pre id="log">(.*?)</pre>', page, re.S)
result = html.unescape(found.group(1)) if found else "no result from the page"
print(result)
sys.exit(0 if result == "WEB TESTS PASSED" else 1)
