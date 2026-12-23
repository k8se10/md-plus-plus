"""Finds how long the real app's window stops answering, step by step, with files of many sizes.

Usage: freeze_test.py path/to/mdpp.exe [megabytes ...]
Not part of the suites: the figures depend on the PC. For before and after a change.
"""
import ctypes
import pathlib
import sys
import tempfile
import threading
import time

import app_test as t

PARAGRAPH = "Some *words* and `code`, [a link](b.md) and **more** of them, line {}.\n\n"


class Watch:
    """Asks the window for an answer all the time, and keeps the longest it took in each step."""

    def __init__(self, window):
        self.window, self.longest, self.done = window, 0, False
        threading.Thread(target=self.run, daemon=True).start()

    def run(self):
        answer = ctypes.c_size_t()
        while not self.done:
            began = time.perf_counter()
            t.user32.SendMessageTimeoutW(self.window, 0, 0, 0, 0, 120000, ctypes.byref(answer))
            self.longest = max(self.longest, time.perf_counter() - began)
            time.sleep(0.001)

    def step(self, work):
        time.sleep(0.05)
        self.longest = 0
        began = time.perf_counter()
        work()
        time.sleep(0.05)
        return self.longest * 1000, (time.perf_counter() - began) * 1000


def text_of(size):
    out, length = [], 0
    while length < size:
        out.append(PARAGRAPH.format(len(out)))
        length += len(out[-1])
    return "".join(out).encode()


def measure(exe, root, name, data):
    path, small = root / name, root / "small.txt"
    small.write_bytes(b"small\n")
    path.write_bytes(data)
    app = t.App(exe, root / ("data-" + name), [small])
    t.wait(lambda: app.loaded("small.txt", 6))
    watch, rows = Watch(app.window), []
    quiet = lambda message, w=0: t.user32.PostMessageW(app.window, message, w, 0)
    answer = lambda message, w=0: t.user32.SendMessageW(app.window, message, w, 0)

    def step(what, work):
        rows.append((what, *watch.step(work)))

    def opened():
        quiet(t.WM_COMMAND, 101)  # Open.
        app.pick_file(path)
        t.wait(lambda: name in app.title(), 60)
        t.wait(lambda: t.user32.SendMessageW(app.editor, t.SCI_GETLENGTH, 0, 0) >= len(data), 60)
        t.wait(lambda: not t.user32.SendMessageW(app.editor, t.SCI_GETREADONLY, 0, 0) or answer(t.VIEW_STATE), 120)

    step("open", opened)
    if answer(t.VIEW_STATE):
        step("to the editor", lambda: answer(t.WM_COMMAND, t.TOGGLE_VIEW))
    length = t.user32.SendMessageW(app.editor, t.SCI_GETLENGTH, 0, 0)
    t.user32.SendMessageW(app.editor, t.SCI_GOTOPOS, length // 2, 0)

    def typing():
        for letter in "typing some words":
            t.user32.SendMessageW(app.editor, t.WM_CHAR, ord(letter), 0)
            time.sleep(0.03)
        time.sleep(2.5)  # The history is written meanwhile.

    step("type, and wait", typing)
    step("save", lambda: answer(t.WM_COMMAND, t.SAVE))
    if len(data) <= 20 << 20 and name.endswith(".bbcode"):
        before = answer(t.VIEW_STATE)

        def view_other():
            quiet(t.WM_COMMAND, t.TOGGLE_VIEW)
            t.wait(lambda: answer(t.VIEW_STATE) > before, 120)

        def bring_in():
            quiet(t.WM_COMMAND, t.IMPORT)
            app.pick_file(path)
            t.wait(lambda: ".mdp" in app.title() and answer(t.VIEW_STATE) > before, 120)

        step("to View", view_other)
        before = answer(t.VIEW_STATE)
        step("import", bring_in)
    elif len(data) <= 20 << 20 and not name.endswith(".txt"):
        before = answer(t.VIEW_STATE)

        def view():
            quiet(t.WM_COMMAND, t.TOGGLE_VIEW)
            t.wait(lambda: answer(t.VIEW_STATE) > before, 120)

        step("to View", view)
        target = root / (name + ".html")

        def export():
            quiet(t.WM_COMMAND, t.EXPORT)
            app.pick_file(target)
            t.wait(target.exists, 120)

        step("export to HTML", export)
        answer(t.WM_COMMAND, t.TOGGLE_VIEW)
    watch.done = True
    began = time.perf_counter()
    quiet(t.WM_CLOSE)
    if name.endswith(".bbcode") and len(data) <= 20 << 20:  # The imported document was never saved.
        app.answer(7)  # No.
    try:
        app.process.wait(60)
    except Exception:
        app.process.kill()
        rows.append(("close HUNG", 0, 0))
    rows.append(("close", 0, (time.perf_counter() - began) * 1000))
    print(f"\n{name}, {len(data) / (1 << 20):.0f} MB{'':20}longest silence   whole step")
    for what, silence, whole in rows:
        print(f"  {what:32}{silence:9.0f} ms {whole:9.0f} ms", flush=True)


if __name__ == "__main__":
    sizes = [float(each) for each in sys.argv[2:]] or [1, 15, 100]
    with tempfile.TemporaryDirectory(ignore_cleanup_errors=True) as folder:
        for size in sizes:
            data = text_of(int(size * (1 << 20)))
            for ending in ("txt",) if size > 20 else ("mdp", "md", "bbcode"):
                measure(str(pathlib.Path(sys.argv[1]).resolve()), pathlib.Path(folder), f"file{size:g}.{ending}", data)
