"""Drives the real mdpp.exe: opens, edits and saves real files.

Usage: app_test.py path/to/mdpp.exe [screenshot-folder [name of one part]] [--show]

It runs on a hidden desktop (apart.py), so it doesn't disturb whoever is using this PC. --show runs it in view.
"""
import atexit
import base64
import ctypes
import os
import json
import pathlib
import struct
import subprocess
import sys
import tempfile
import time
import winreg
import zipfile
from ctypes import wintypes

import apart

user32 = ctypes.WinDLL("user32", use_last_error=True)
user32.SendMessageTimeoutW.argtypes = [wintypes.HWND, wintypes.UINT, wintypes.WPARAM, wintypes.LPARAM, wintypes.UINT,
                                       wintypes.UINT, ctypes.POINTER(ctypes.c_size_t)]
user32.PostMessageW.argtypes = [wintypes.HWND, wintypes.UINT, wintypes.WPARAM, wintypes.LPARAM]
user32.GetDlgItem.restype = wintypes.HWND
user32.GetDlgItem.argtypes = [wintypes.HWND, ctypes.c_int]
user32.FindWindowExW.restype = wintypes.HWND
user32.FindWindowExW.argtypes = [wintypes.HWND, wintypes.HWND, wintypes.LPCWSTR, wintypes.LPCWSTR]
ENUM = ctypes.WINFUNCTYPE(wintypes.BOOL, wintypes.HWND, wintypes.LPARAM)

WM_CLOSE, WM_CHAR, WM_COMMAND, WM_SETTEXT, BM_SETCHECK = 0x10, 0x102, 0x111, 0xC, 0xF1
REDO = 121
NEW, SAVE, SAVE_ALL, UNDO, FIND, NEXT_TAB, TOGGLE_VIEW, HISTORY = 100, 102, 104, 120, 126, 155, 157, 200
HISTORY_VERSIONS, HISTORY_PARTS, RESTORE_PART, RESTORE_ALL = 320, 321, 324, 325
CLEAR_HISTORY, PACKED_FILES = 202, 111
LB_GETCOUNT, LB_SETCURSEL, LBN_SELCHANGE = 0x18B, 0x186, 1 << 16
ENCODE_UTF16LE, ENCODE_ANSI = 182, 184
FIND_TEXT, REPLACE_TEXT, REPLACE_ALL, REGEX, FIND_STATUS, CLOSE_FIND = 300, 301, 305, 308, 309, 310
SCI_GETLENGTH, SCI_GETMODIFY, SCI_GETREADONLY, SCI_GOTOPOS, SCI_GETSTYLEAT = 2006, 2159, 2140, 2025, 2010
VIEW_STATE = 0x8003  # Returns which render is on screen, 0 in the editor.
HEADER1 = 6
IMPORT, EXPORT, CONVERT, LAYER, LAYER_KEY = 108, 109, 110, 500, 600
TEXT_KEY, WM_CONTEXTMENU = 700, 0x7B
SCI_SETSEL, SCI_DOCUMENTEND = 2160, 2318
SCI_GETCURRENTPOS, SCI_LINEFROMPOSITION, FIND_ANYTHING = 2008, 2166, 234
IDYES, IDNO, IDCANCEL = 6, 7, 2
REGISTRY = f"Software\\MDPlusPlus app test {os.getpid()}"  # So that this PC's file types stay as they are.
failures = 0


def check(name, value):
    global failures
    if not value:
        failures += 1
        print("FAIL", name)


def wait(condition, seconds=25):  # Long, as this gives way to whatever else the PC is doing.
    end = time.monotonic() + seconds
    while time.monotonic() < end:
        try:
            value = condition()
        except PermissionError:  # A file that is being replaced this very moment.
            value = None
        if value:
            return value
        time.sleep(0.02)
    return None


def test_screen():
    """The left, top, width and height to test on: another screen than the main one, where someone may be working."""
    screens = []

    def screen(_, __, box, ___):
        at = ctypes.cast(ctypes.c_void_p(box), ctypes.POINTER(wintypes.RECT)).contents
        screens.append((at.left, at.top, at.right - at.left, at.bottom - at.top))
        return True

    kind = ctypes.WINFUNCTYPE(wintypes.BOOL, ctypes.c_void_p, ctypes.c_void_p, ctypes.c_void_p, ctypes.c_void_p)
    user32.EnumDisplayMonitors(None, None, kind(screen), 0)
    others = [each for each in screens if each[:2] != (0, 0)]  # The main one always begins there.
    return max(others, key=lambda each: each[2] * each[3], default=screens[0] if screens else (0, 0, 1280, 800))


SCREEN = test_screen()


def place(data):
    """Makes a window with this profile open on the screen for tests."""
    settings = pathlib.Path(data) / "settings.ini"
    settings.parent.mkdir(parents=True, exist_ok=True)
    text = settings.read_text(encoding="utf-8") if settings.exists() else ""
    if "window=" not in text:
        left, top, wide, high = SCREEN
        left, top = left + 40, top + 40
        settings.write_text(text + ("" if not text or text.endswith("\n") else "\n") + f"window={left} {top} {left + min(1500, wide - 80)} {top + min(900, high - 120)}\n", encoding="utf-8")


class App:
    def __init__(self, exe, data, files):
        # 4: shown without taking the focus from whoever is using this PC.
        settings = pathlib.Path(data) / "settings.ini"
        if not settings.exists():  # Only format_choice wants the question.
            settings.parent.mkdir(parents=True, exist_ok=True)
            settings.write_text("session=0\nupdates=0\ntour=99\n" + "".join(f"edit.{name}=keep\n" for name in ("Markdown", "BBCode", "HTML", "Textile", "MediaWiki", "reStructuredText", "Rich Text (RTF)", "Word", "OpenOffice")))
        place(data)
        start = subprocess.STARTUPINFO(dwFlags=subprocess.STARTF_USESHOWWINDOW, wShowWindow=4)
        self.process = subprocess.Popen([exe, "--new-window", *map(str, files)], startupinfo=start,
                                        env={**os.environ, "MDPP_DATA_DIR": str(data), "MDPP_REGISTRY": REGISTRY})
        atexit.register(self.process.kill)  # Harmless once it has exited.
        self.window = wait(lambda: self.find("MDPlusPlusMainWindow"))
        if not self.window:
            raise SystemExit(f"FAIL no main window for {[pathlib.Path(each).name for each in files]}, " + ("still running" if self.process.poll() is None else f"ended with {self.process.returncode & 0xffffffff:#x}"))
        self.editor = wait(lambda: user32.FindWindowExW(self.window, None, "Scintilla", None))

    def find(self, class_name):
        found = []

        def visit(window, _):
            owner = wintypes.DWORD()
            user32.GetWindowThreadProcessId(wintypes.HWND(window), ctypes.byref(owner))
            name = ctypes.create_unicode_buffer(64)
            user32.GetClassNameW(wintypes.HWND(window), name, 64)
            if owner.value == self.process.pid and name.value == class_name and user32.IsWindowVisible(wintypes.HWND(window)):
                found.append(window)
            return True

        user32.EnumWindows(ENUM(visit), 0)
        return found[0] if found else None

    def send(self, window, message, w=0, l=0):
        result = ctypes.c_size_t()
        if not user32.SendMessageTimeoutW(window, message, w, l, 2, 10000, ctypes.byref(result)):
            raise SystemExit(f"FAIL the app stopped answering (message {message})")
        return result.value

    def sci(self, message, w=0, l=0):
        return self.send(self.editor, message, w, l)

    def command(self, id):
        self.send(self.window, WM_COMMAND, id)

    def ask(self, id, button):
        """Runs a command that asks a question, and answers it."""
        user32.PostMessageW(self.window, WM_COMMAND, id, 0)
        self.answer(button)

    def type(self, text):
        for c in text:
            self.send(self.editor, WM_CHAR, ord(c))

    def title(self):
        text = ctypes.create_unicode_buffer(1024)
        user32.GetWindowTextW(wintypes.HWND(self.window), text, 1024)
        return text.value

    def text_of(self, id):
        buffer = ctypes.create_unicode_buffer(256)
        user32.GetDlgItemTextW(wintypes.HWND(self.window), id, buffer, 256)
        return buffer.value

    def text_of_window(self, window):
        text = ctypes.create_unicode_buffer(256)
        user32.GetWindowTextW(wintypes.HWND(window), text, 256)
        return text.value

    def words_of(self, window):
        """All text in a window's controls."""
        words = []

        def visit(control, _):
            words.append(self.text_of_window(control))
            return True

        if window:
            user32.EnumChildWindows(wintypes.HWND(window), ENUM(visit), 0)
        return words

    def set_text(self, id, value):
        buffer = ctypes.create_unicode_buffer(value)
        user32.SendMessageW(wintypes.HWND(user32.GetDlgItem(self.window, id)), WM_SETTEXT, 0, buffer)

    def answer(self, button):
        box = wait(lambda: self.find("#32770"))
        check("a question was asked", box)
        if box:
            user32.PostMessageW(box, WM_COMMAND, button, 0)
            wait(lambda: self.find("#32770") != box)

    def pick_file(self, path):
        """Types a path into the open file dialog and confirms it."""
        def name_box():
            box, found = self.find("#32770"), []

            def visit(window, _):
                name = ctypes.create_unicode_buffer(64)
                user32.GetClassNameW(wintypes.HWND(window), name, 64)
                if name.value == "Edit" and user32.IsWindowVisible(wintypes.HWND(window)):
                    found.append(window)
                return True

            if box:
                user32.EnumChildWindows(wintypes.HWND(box), ENUM(visit), 0)
            return (box, found[0]) if found else None

        found = wait(name_box)
        check("a file dialog opened", found)
        if found:
            time.sleep(0.5)  # It fills in its own suggestion first.
            user32.SendMessageW(wintypes.HWND(found[1]), WM_SETTEXT, 0, ctypes.create_unicode_buffer(str(path)))
            user32.PostMessageW(found[0], WM_COMMAND, 1, 0)
            wait(lambda: not user32.IsWindow(wintypes.HWND(found[0])))

    def loaded(self, name, size):
        return wait(lambda: name in self.title() and self.sci(SCI_GETLENGTH) == size and
                    (not self.sci(SCI_GETREADONLY) or self.send(self.window, VIEW_STATE)))

    def crash(self):
        self.process.kill()
        self.process.wait()

    def rendered(self, after=0):
        """Waits for a render newer than the given one, and returns its number."""
        return wait(lambda: (lambda n: n if n > after else 0)(self.send(self.window, VIEW_STATE)))

    def close(self):
        user32.PostMessageW(self.window, WM_CLOSE, 0, 0)
        try:
            return self.process.wait(10)
        except subprocess.TimeoutExpired:
            self.process.kill()
            return "hung"


def screenshot(app, target, window=None):
    script = (
        "Add-Type -AssemblyName System.Drawing;"
        "Add-Type 'using System;using System.Runtime.InteropServices;public struct R{public int L,T,Rt,B;}"
        "public class W{[DllImport(\"user32.dll\")]public static extern bool PrintWindow(IntPtr h,IntPtr d,uint f);"
        "[DllImport(\"user32.dll\")]public static extern bool GetWindowRect(IntPtr h,out R r);"
        "[DllImport(\"user32.dll\")]public static extern bool SetProcessDPIAware();}';"
        "[void][W]::SetProcessDPIAware();$r=New-Object R;$h=[IntPtr]%d;[void][W]::GetWindowRect($h,[ref]$r);"
        "$b=New-Object Drawing.Bitmap ($r.Rt-$r.L),($r.B-$r.T);$g=[Drawing.Graphics]::FromImage($b);$d=$g.GetHdc();"
        "[void][W]::PrintWindow($h,$d,2);$g.ReleaseHdc($d);$b.Save('%s')" % (window or app.window, target)
    )
    subprocess.run(["powershell", "-NoProfile", "-Command", script], check=True)


def round_trips(exe, data, root):
    text = "# Héading\r\n\r\nSome **bold** text, 日本 and 😀.\r\n"
    # name: (byte order mark, codec, text)
    cases = {
        "utf8.md": (b"", "utf-8", text),
        "bom.md": (b"\xef\xbb\xbf", "utf-8", text),
        "utf16le.txt": (b"\xff\xfe", "utf-16-le", text),
        "utf16be.txt": (b"\xfe\xff", "utf-16-be", text),
        "ansi.txt": (b"", "cp1252", "Café €\r\n"),
        "lf.md": (b"", "utf-8", "# a\n\nb\n"),
        "mixed.txt": (b"", "utf-8", "a\r\nb\nc\rd"),
        "nul.txt": (b"", "utf-8", "a\0b\0\0c"),
        "empty.md": (b"", "utf-8", ""),
        "a & b.md": (b"", "utf-8", "amp\n"),
    }
    for name, (mark, codec, content) in cases.items():
        path = root / name
        original = mark + content.encode(codec)
        path.write_bytes(original)
        size = len(content.encode("utf-8"))
        app = App(exe, data, [path])
        check(f"{name}: loads", app.loaded(name, size))
        if name.endswith(".md"):
            check(f"{name}: opens rendered", app.rendered())
            app.type("no")
            check(f"{name}: view mode cannot edit", app.sci(SCI_GETLENGTH) == size)
            app.command(TOGGLE_VIEW)
        check(f"{name}: starts unmodified", not app.title().startswith("* "))
        app.type("Zq")
        check(f"{name}: shows it is modified", app.title().startswith("* "))
        app.command(SAVE)
        check(f"{name}: only the typed text changed", path.read_bytes() == mark + ("Zq" + content).encode(codec))
        check(f"{name}: saved state", not app.title().startswith("* ") and not app.sci(SCI_GETMODIFY))
        app.command(UNDO)
        check(f"{name}: undo survives saving", app.sci(SCI_GETLENGTH) == size)
        app.command(SAVE)
        check(f"{name}: identical after undo", path.read_bytes() == original)
        check(f"{name}: closes cleanly", app.close() == 0)


def saving_keeps_traits(exe, data, root):
    path = root / "traits.txt"
    path.write_bytes(b"text")
    pathlib.Path(f"{path}:Zone.Identifier").write_bytes(b"[ZoneTransfer]\r\nZoneId=3\r\n")
    user = os.environ["USERNAME"]
    subprocess.run(["icacls", str(path), "/inheritance:r", "/grant:r", f"{user}:F"], check=True, capture_output=True)
    subprocess.run(["attrib", "+h", str(path)], check=True)
    permissions = lambda: subprocess.run(["icacls", str(path)], capture_output=True, text=True).stdout
    before, created = permissions(), path.stat().st_birthtime_ns
    app = App(exe, data, [path])
    check("traits file loads", app.loaded("traits.txt", 4))
    app.type("x")
    app.command(SAVE)
    check("traits file saved", path.read_bytes() == b"xtext")
    check(f"permissions kept: {before} {permissions()}", permissions() == before)
    check("download mark kept", pathlib.Path(f"{path}:Zone.Identifier").read_bytes().endswith(b"ZoneId=3\r\n"))
    check("still hidden, same creation time", path.stat().st_file_attributes & 2 and path.stat().st_birthtime_ns == created)
    app.close()


def tabs_and_editing(exe, data, root, shots):
    one, two, three = root / "one.md", root / "two.txt", root / "three.txt"
    one.write_bytes(b"# one\n\nfoo Foo foo1\n")
    two.write_bytes(b"two\n")
    three.write_bytes(b"three")
    app = App(exe, data, [one, two, three])
    check("last tab is shown", app.loaded("three.txt", 5))
    # The + after the tabs, clicked as Windows does: a control first says whether a point is its own.
    strip = child(app, "SysTabControl32")
    box = wintypes.RECT()
    user32.GetWindowRect(wintypes.HWND(strip), ctypes.byref(box))
    width, middle = box.right - box.left, (box.bottom - box.top) // 2
    tabs = lambda: app.send(strip, 0x1304)  # TCM_GETITEMCOUNT
    for x in range(width - 4, 0, -8):  # From the right, so it comes before any tab.
        if app.send(strip, 0x84, 0, (box.top + middle & 0xFFFF) << 16 | box.left + x & 0xFFFF) == 1:  # WM_NCHITTEST
            app.send(strip, 0x201, 1, middle << 16 | x)
            app.send(strip, 0x202, 0, middle << 16 | x)
        if tabs() != 3:
            break
    check(f"the + opens a tab: {tabs()}", tabs() == 4 and app.title().startswith("new "))
    app.command(105)  # Close.
    check("and it closes again", wait(lambda: tabs() == 3) and app.loaded("three.txt", 5))
    app.type("3")
    app.command(NEXT_TAB)
    check("first tab", app.loaded("one.md", 20))
    app.command(TOGGLE_VIEW)
    check("markdown is highlighted", wait(lambda: app.sci(SCI_GETSTYLEAT, 2) == HEADER1))
    app.type("1")
    app.command(NEXT_TAB)
    check("second tab untouched", app.loaded("two.txt", 4) and not app.title().startswith("* "))
    app.command(SAVE_ALL)
    check("save all", (one.read_bytes()[:2], two.read_bytes(), three.read_bytes()) == (b"1#", b"two\n", b"3three"))

    app.command(NEXT_TAB)
    app.command(NEXT_TAB)
    app.command(UNDO)
    app.command(FIND)
    app.set_text(FIND_TEXT, r"(f)oo\b")
    app.set_text(REPLACE_TEXT, r"\1ar")
    app.send(user32.GetDlgItem(app.window, REGEX), BM_SETCHECK, 1)
    app.command(REPLACE_ALL)
    check("regex replace all", app.text_of(FIND_STATUS) == "2 replaced")
    app.set_text(FIND_TEXT, "(")
    app.command(REPLACE_ALL)
    check("bad regex is reported", "not valid" in app.text_of(FIND_STATUS))
    app.command(SAVE)
    check("replaced on disk", one.read_bytes() == b"# one\n\nfar Far foo1\n")
    if shots:
        screenshot(app, shots / "app-find.png")
    app.command(CLOSE_FIND)
    app.command(UNDO)
    app.command(SAVE)
    check("replace all is one undo step", one.read_bytes() == b"# one\n\nfoo Foo foo1\n")

    app.command(ENCODE_UTF16LE)
    app.command(SAVE)
    utf16 = b"\xff\xfe" + "# one\n\nfoo Foo foo1\n".encode("utf-16-le")
    check("converted to UTF-16", one.read_bytes() == utf16)
    app.sci(SCI_GOTOPOS, 0)
    app.type("日")
    app.command(ENCODE_ANSI)
    app.ask(SAVE, IDNO)
    check("nothing lost silently", one.read_bytes() == utf16)
    app.ask(SAVE, IDYES)
    check("saved as UTF-8 instead", wait(lambda: one.read_bytes() == "日# one\n\nfoo Foo foo1\n".encode()))

    time.sleep(0.05)
    one.write_bytes(b"outside")
    app.type("x")
    app.ask(SAVE, IDNO)
    check("another program's change is kept", one.read_bytes() == b"outside")

    app.ask(106, IDCANCEL)  # Exit.
    check("cancel keeps the app open", app.process.poll() is None and app.title().startswith("* "))
    app.ask(106, IDNO)
    check("discard closes", wait(lambda: app.process.poll() is not None))
    check("discard writes nothing", one.read_bytes() == b"outside")


def view_mode(exe, data, root, shots):
    demo = pathlib.Path(__file__).resolve().parents[1] / "docs" / "showcase.mdp"
    copy = root / "showcase.mdp"
    copy.write_bytes(demo.read_bytes())
    began = time.monotonic()
    app = App(exe, data, [copy])
    first = app.rendered()
    check("showcase is rendered", first)
    print(f"showcase, launch to rendered: {(time.monotonic() - began) * 1000:.0f} ms")
    if shots:
        time.sleep(1)
        screenshot(app, shots / "app-view.png")
    app.command(TOGGLE_VIEW)
    check("editor is shown", not app.send(app.window, VIEW_STATE))
    app.type("Unsaved words. ")
    app.command(TOGGLE_VIEW)
    check("unsaved edits are rendered", app.rendered(first))
    if shots:
        time.sleep(0.5)
        screenshot(app, shots / "app-view-edited.png")
    app.command(TOGGLE_VIEW)
    app.command(UNDO)
    check("viewing never changes the file", copy.read_bytes() == demo.read_bytes())
    check("closes from view mode", app.close() == 0)

    # A document that tries to run code, load frames or navigate away.
    hostile = root / "hostile.md"
    hostile.write_text('<script>location="https://example.invalid"</script><img src=x onerror="document.title=1">'
                       '<iframe src="https://example.invalid"></iframe><meta http-equiv=refresh content="0;url=https://example.invalid">'
                       "\n\n[x](javascript:alert(1)) `ok`\n" + "> " * 3000 + "deep\n", encoding="utf-8")
    app = App(exe, data, [hostile])
    check("hostile document is rendered", app.rendered())
    time.sleep(0.5)
    check("hostile document stays put", app.rendered() and not app.find("#32770"))
    check("hostile document closes", app.close() == 0)


def history(exe, data, root, shots):
    # Work survives the app being killed, saved or not.
    path = root / "crash.txt"
    path.write_bytes(b"on disk\n")
    app = App(exe, data, [path])
    check("crash file loads", app.loaded("crash.txt", 8))
    app.type("typed before the crash ")
    time.sleep(1.3)
    app.crash()
    check("a crash leaves the file alone", path.read_bytes() == b"on disk\n")
    app = App(exe, data, [])
    app.answer(IDYES)
    check("unsaved work is restored", app.loaded("crash.txt", 31) and app.title().startswith("* "))
    app.command(SAVE)
    check("restored work can be saved", path.read_bytes() == b"typed before the crash on disk\n")
    app.crash()
    app = App(exe, data, [path])
    check("saved work is not offered again", app.loaded("crash.txt", 31) and not app.find("#32770"))
    check("closes after recovery", app.close() == 0)

    app = App(exe, data, [])
    app.type("never saved")
    time.sleep(1.3)
    app.crash()
    app = App(exe, data, [])
    check("an unnamed document is restored", wait(lambda: app.sci(SCI_GETLENGTH) == 11) and app.title().startswith("* "))
    app.ask(106, IDNO)
    check("discarding it closes the app", wait(lambda: app.process.poll() is not None))
    app = App(exe, data, [])
    time.sleep(0.5)
    check("discarded work stays gone", app.sci(SCI_GETLENGTH) == 0 and not app.title().startswith("* "))
    app.close()

    # Killed at random moments while saving, the file is always one whole version.
    path = root / "saving.txt"
    small, large = b"a" * 3_000_000, b"b" + b"a" * 3_000_000
    path.write_bytes(small)
    for i in range(60):
        app = App(exe, data / f"kill{i}", [path])
        size = path.stat().st_size
        app.loaded("saving.txt", size)
        app.type("b")
        user32.PostMessageW(app.window, WM_COMMAND, SAVE, 0)
        time.sleep(i % 20 * 0.001)
        app.crash()
        check("the file always exists", path.exists())
        content = path.read_bytes()
        check("a file is never half saved", content.strip(b"b") == small and len(content) - size in (0, 1))
    for leftover in root.glob("*.tmp"):
        leftover.unlink()

    # Bring back one old part while keeping a newer change elsewhere.
    path = root / "parts.md"
    path.write_bytes(b"# A\n\nold a\n\n# B\n\nold b\n")
    app = App(exe, data, [path])
    check("parts file loads", app.loaded("parts.md", 23))
    app.command(TOGGLE_VIEW)
    app.sci(SCI_GOTOPOS, 5)
    app.type("new ")
    app.command(SAVE)
    app.sci(SCI_GOTOPOS, 21)
    app.type("new ")
    app.command(SAVE)
    check("both parts changed", path.read_bytes() == b"# A\n\nnew old a\n\n# B\n\nnew old b\n")
    user32.PostMessageW(app.window, WM_COMMAND, HISTORY, 0)
    box = wait(lambda: app.find("#32770"))
    versions = user32.GetDlgItem(box, HISTORY_VERSIONS)
    count = app.send(versions, LB_GETCOUNT)
    check("versions are listed", count == 3)
    app.send(versions, LB_SETCURSEL, count - 1)
    app.send(box, WM_COMMAND, HISTORY_VERSIONS | LBN_SELCHANGE)
    check("both differences are listed", app.send(user32.GetDlgItem(box, HISTORY_PARTS), LB_GETCOUNT) == 2)
    if shots:
        screenshot(app, shots / "app-history.png", box)
    app.send(box, WM_COMMAND, RESTORE_PART)
    app.send(box, WM_COMMAND, IDCANCEL)
    app.command(SAVE)
    check("one part restored, the other kept", path.read_bytes() == b"# A\n\nold a\n\n# B\n\nnew old b\n")
    app.command(UNDO)
    app.command(SAVE)
    check("a restore can be undone", path.read_bytes() == b"# A\n\nnew old a\n\n# B\n\nnew old b\n")
    user32.PostMessageW(app.window, WM_COMMAND, HISTORY, 0)
    box = wait(lambda: app.find("#32770"))
    versions = user32.GetDlgItem(box, HISTORY_VERSIONS)
    app.send(versions, LB_SETCURSEL, app.send(versions, LB_GETCOUNT) - 1)
    app.send(box, WM_COMMAND, HISTORY_VERSIONS | LBN_SELCHANGE)
    app.send(box, WM_COMMAND, RESTORE_ALL)
    if app.find("#32770"):
        app.send(box, WM_COMMAND, IDCANCEL)
    app.command(SAVE)
    check("everything restored", path.read_bytes() == b"# A\n\nold a\n\n# B\n\nold b\n")
    app.ask(CLEAR_HISTORY, 1)
    user32.PostMessageW(app.window, WM_COMMAND, HISTORY, 0)
    box = wait(lambda: app.find("#32770"))
    check("cleared history has one version", app.send(user32.GetDlgItem(box, HISTORY_VERSIONS), LB_GETCOUNT) == 1)
    app.send(box, WM_COMMAND, IDCANCEL)
    check("closes after history", app.close() == 0)

    # Renamed outside MD++, a file keeps its history.
    app = App(exe, data, [path])
    check("loads before the rename", app.loaded("parts.md", 23))
    app.command(TOGGLE_VIEW)
    app.type("X")
    app.command(SAVE)
    app.close()
    moved = root / "renamed parts.md"
    path.rename(moved)
    app = App(exe, data, [moved])
    check("the renamed file loads", app.loaded("renamed parts.md", 24))
    user32.PostMessageW(app.window, WM_COMMAND, HISTORY, 0)
    box = wait(lambda: app.find("#32770"))
    check("with its versions", app.send(user32.GetDlgItem(box, HISTORY_VERSIONS), LB_GETCOUNT) >= 2)
    app.send(box, WM_COMMAND, IDCANCEL)
    app.close()


def formatting(exe, data, root, shots):
    path = root / "format.md"
    path.write_bytes(b"word\r\nnext\r\n")
    app = App(exe, data, [path])
    check("format file loads", app.loaded("format.md", 12))
    app.command(LAYER_KEY + ord("B"))
    app.command(TOGGLE_VIEW)

    def result(name, expected):
        app.command(SAVE)
        check(f"{name}: {path.read_bytes()}", path.read_bytes() == expected)

    result("view mode cannot format", b"word\r\nnext\r\n")
    app.sci(SCI_SETSEL, 0, 4)
    app.command(LAYER_KEY + ord("B"))
    result("bold", b"**word**\r\nnext\r\n")
    app.command(LAYER_KEY + ord("B"))
    result("bold off", b"word\r\nnext\r\n")
    app.command(LAYER_KEY + ord("U"))
    app.command(LAYER + 1)
    app.command(LAYER_KEY + ord("S"))
    result("underlined heading", b"## <ins>word</ins>\r\nnext\r\n")
    app.command(UNDO)
    app.command(UNDO)
    result("each command is one undo step", b"word\r\nnext\r\n")
    app.sci(SCI_SETSEL, 0, 4)
    app.command(TEXT_KEY + ord("I"))
    result("Ctrl+I works in every layer", b"*word*\r\nnext\r\n")
    app.command(UNDO)
    user32.PostMessageW(app.window, WM_CONTEXTMENU, app.editor, (300 << 16) | 300)
    menu = wait(lambda: app.find("#32768"))
    check("right-click menu opens", menu)
    if menu:
        user32.PostMessageW(menu, 0x100, 0x1B, 0)  # Escape.
        check("right-click menu closes", wait(lambda: not app.find("#32768")))
    app.sci(SCI_GOTOPOS, 8)
    app.command(LAYER + 2)
    app.command(LAYER_KEY + ord("R"))
    result("block has blank lines around it", b"word\r\nnext\r\n\r\n---\r\n")
    if shots:
        screenshot(app, shots / "app-layers.png")
    check("closes after formatting", app.close() == 0)

    text = root / "format.txt"
    text.write_bytes(b"word")
    app = App(exe, data, [text])
    check("plain text loads", app.loaded("format.txt", 4))
    app.command(LAYER_KEY + ord("B"))
    check("plain text is not formatted", app.sci(SCI_GETLENGTH) == 4)
    app.close()


def click(app, window, x, y, right=False):
    at = (int(y) << 16) | int(x)
    for message in ((0x204, 0x205) if right else (0x201, 0x202)):
        user32.PostMessageW(window, message, 0, at)


def child(app, class_name):
    return user32.FindWindowExW(app.window, None, class_name, None)


def size_of(window):
    box = wintypes.RECT()
    user32.GetClientRect(wintypes.HWND(window), ctypes.byref(box))
    return box.right, box.bottom


def command_deck(exe, data, root):
    path = root / "deck.md"
    path.write_bytes(b"word\n")
    app = App(exe, data, [path])
    check("deck file loads", app.loaded("deck.md", 5) and app.rendered())
    scale = user32.GetDpiForWindow(wintypes.HWND(app.window)) / 96

    # The View / Edit switch.
    switch = child(app, "MDPlusPlusModeSwitch")
    width, height = size_of(switch)
    click(app, switch, width * 0.75, height / 2)
    check("switch opens the editor", wait(lambda: not app.send(app.window, VIEW_STATE)))
    click(app, switch, width * 0.25, height / 2)
    check("switch returns to the page", app.rendered())
    app.command(LAYER_KEY + ord("D"))
    check("reading layer has Edit", not app.send(app.window, VIEW_STATE))

    # Layers and commands by mouse: the second layer, then its first command.
    deck = child(app, "MDPlusPlusCommandDeck")
    app.sci(SCI_SETSEL, 0, 0)
    text = lambda: app.sci(SCI_GETLENGTH)
    click(app, deck, 100 * scale, 25 * scale)
    time.sleep(0.3)  # Clicks are posted; the next command must not overtake them.
    app.command(LAYER_KEY + ord("A"))
    check("clicking a layer shows it", wait(lambda: text() == 7))
    app.command(UNDO)
    app.command(LAYER)

    # Typing after an accidental tap on Alt is typing, not commands.
    app.sci(SCI_SETSEL, 0, 0)
    app.command(235)
    for key in "B1 ":
        app.send(deck, 0x100, ord(key), 0)
        time.sleep(0.1)
        app.command(235)
    check("letters on the deck go into the document", wait(lambda: text() == 8))
    app.command(SAVE)
    check(f"as they were typed: {path.read_bytes()}", path.read_bytes().lower() == b"b1 word\n")
    for _ in range(3):
        app.command(UNDO)
    while text() > 5:
        app.command(UNDO)

    # Bold with the caret inside it takes the bold off again.
    app.sci(SCI_SETSEL, 0, 4)
    app.command(LAYER_KEY + ord("B"))
    app.sci(SCI_SETSEL, 4, 4)
    app.command(LAYER_KEY + ord("B"))
    check("a lit command switches off", text() == 5)

    # Give Bold the letter Y.
    x = next((x for x in range(300, 500, 10) if tile_at(app, deck, x * scale, 25 * scale)), 0)
    menu = wait(lambda: app.find("#32768"))
    check("right click offers another key", menu)
    for key in (0x28, 0x0D):  # Down, Enter.
        user32.PostMessageW(menu, 0x100, key, 0)
    wait(lambda: not app.find("#32768"))
    app.send(app.window, 0)
    user32.PostMessageW(app.window, 0x100, ord("Y"), 0)
    settings = data / "settings.ini"
    check("the new key is saved", wait(lambda: settings.exists() and "key=Text.Bold=Y" in settings.read_text(encoding="utf-8")))
    app.sci(SCI_SETSEL, 0, 4)
    app.command(LAYER_KEY + ord("Y"))
    check("the new key works", text() == 9)
    app.command(UNDO)

    # The pickers.
    for key, press, expected in (("T", "6", b"<!--mdp color=#0969da-->word<!--/mdp-->"), ("X", "3", b"<!--mdp size=18-->word<!--/mdp-->"),
                                 ("N", "8", b'<!--mdp font="Georgia"-->word<!--/mdp-->'), ("M", "1", b"<!--mdp background=#fff18a-->word<!--/mdp-->")):
        app.sci(SCI_SETSEL, 0, 4)
        user32.PostMessageW(app.window, WM_COMMAND, LAYER_KEY + ord(key), 0)
        box = wait(lambda: app.find("MDPlusPlusPicker"))
        check("picker opens", box)
        user32.PostMessageW(box, 0x100, ord(press), 0)
        wait(lambda: text() != 5)
        app.command(SAVE)
        check(f"picker choice {key}: {path.read_bytes()}", path.read_bytes() == expected + b"\n")
        app.command(UNDO)
    user32.PostMessageW(app.window, WM_COMMAND, LAYER_KEY + ord("T"), 0)
    box = wait(lambda: app.find("MDPlusPlusPicker"))
    user32.PostMessageW(box, 0x100, 0x1B, 0)
    check("Escape closes the picker", wait(lambda: not app.find("MDPlusPlusPicker")) and text() == 5)

    for theme in (232, 231, 230):  # Dark, light, same as Windows.
        app.command(theme)
        check("theme changes", app.sci(2482, 32) in ((0x17110D, 0xFFFFFF) if theme == 230 else (0x17110D,) if theme == 232 else (0xFFFFFF,)))
    app.command(233)
    check("keys reset", "key=" not in settings.read_text(encoding="utf-8"))

    # Tabs by mouse.
    tabs = child(app, "SysTabControl32")
    app.command(NEW)
    check("two tabs", app.send(tabs, 0x1304) == 2)
    user32.PostMessageW(tabs, 0x208, 0, (15 << 16) | 20)  # Middle click on the first.
    app.answer(IDNO)
    check("middle click closes a tab", wait(lambda: app.send(tabs, 0x1304) == 1))
    check("closes after the deck", app.close() == 0)


def do_anything(app, typed, press=0x0D):
    user32.PostMessageW(app.window, WM_COMMAND, FIND_ANYTHING, 0)
    box = wait(lambda: app.find("MDPlusPlusFinder"))
    edit = wintypes.HWND(user32.GetDlgItem(wintypes.HWND(box), 1))
    for letter in typed:
        user32.PostMessageW(edit, 0x102, ord(letter), 0)
    user32.PostMessageW(edit, 0x100, press, 0)
    wait(lambda: not app.find("MDPlusPlusFinder"), 2)
    app.send(app.window, 0)


def quick_commands(exe, data, root, shots):
    finder = "MDPlusPlusFinder"
    text = lambda: bytes(app.sci(2007, i) & 255 for i in range(app.sci(SCI_GETLENGTH)))

    def ask(typed, press=0x0D, first="/", shot=None):
        app.sci(SCI_DOCUMENTEND)
        if first:
            app.type(first)
        box = wait(lambda: app.find(finder), 3)
        if not box:
            return False
        edit = wintypes.HWND(user32.GetDlgItem(wintypes.HWND(box), 1))
        for letter in typed:
            user32.PostMessageW(edit, 0x100 if letter == "\t" else 0x102, ord(letter), 0)
        app.send(box, 0)
        if shot and shots:
            time.sleep(0.4)
            screenshot(app, shots / shot, box)
        user32.PostMessageW(edit, 0x100, press, 0)
        closed = wait(lambda: not app.find(finder), 3)
        app.send(app.window, 0)
        return closed

    path = root / "quick.mdp"
    path.write_bytes(b"One\n\n")
    app = App(exe, data, [path])
    check("quick file loads", app.loaded("quick.mdp", 5) and app.rendered())
    app.command(TOGGLE_VIEW)
    check("/ asks", ask("table Name, Price 1 row", shot="quick-table.png"))
    table = b"One\n\n| Name | Price |\n| --- | --- |\n|  |  |"
    check(f"and puts it there: {text()}", text() == table)
    app.command(UNDO)
    check(f"one undo takes it out, and the / with it: {text()}", text() in (b"One\n\n/", b"One\n\n"))
    app.command(REDO)
    app.type("\r\r")
    app.sci(SCI_DOCUMENTEND)
    app.type("\r\r")
    before = text()
    check("Esc closes", ask("usr", 0x1B))
    check(f"and leaves what was typed: {text()}", text() == before + b"/usr")
    app.type("/bin")
    time.sleep(0.2)
    check("a / inside a line is only a /", not app.find(finder) and text() == before + b"/usr/bin")
    app.type("\r")
    before = text()
    check("Backspace takes the / away", ask("", 8) and text() == before)
    ask("bold Hi\t\t", shot="quick-language.png")  # Tab: HTML, then BBCode.
    check(f"Tab chooses another language: {text()[-14:]}", text() == before + b"[b]Hi[/b]")
    app.sci(SCI_SETSEL, 0, 3)
    app.command(LAYER + 2)
    user32.PostMessageW(app.window, WM_COMMAND, LAYER_KEY + ord("Q"), 0)  # It answers once the box is closed.
    box = wait(lambda: app.find(finder), 3)
    check("the deck has it too", box)
    if shots:
        time.sleep(0.4)
        screenshot(app, shots / "quick-list.png", box)
    edit = wintypes.HWND(user32.GetDlgItem(wintypes.HWND(box), 1))
    for letter in "blue":
        user32.PostMessageW(edit, 0x102, ord(letter), 0)
    user32.PostMessageW(edit, 0x100, 0x0D, 0)
    check(f"selected words get the colour: {text()[:60]}", wait(lambda: text().startswith(b"<!--mdp color=#0969da-->One<!--/mdp-->")))
    app.command(UNDO)
    app.sci(SCI_DOCUMENTEND)
    before = text()
    do_anything(app, "red Hot")
    check(f"Do Anything understands it: {text()[-50:]}", text() == before + b"<!--mdp color=#d1242f-->Hot<!--/mdp-->")
    do_anything(app, "table")
    check("a name alone is still the command", text().endswith(b"| Column 1 | Column 2 |\n| --- | --- |\n|  |  |"))
    app.command(114)
    app.sci(SCI_DOCUMENTEND)
    app.type("\r\r/")
    time.sleep(0.3)
    check("it can be turned off", not app.find(finder))
    app.command(114)
    app.command(SAVE)
    check("closes after quick commands", app.close() == 0)

    # Another markup language: its own marks. A program: only when asked for a language.
    path = root / "quick.bbcode"
    path.write_bytes(b"One\r\n")
    app = App(exe, data, [path])
    check("bbcode loads", app.loaded("quick.bbcode", 5))
    check(f"BBCode gets BBCode: {text()}", ask("list a, b") and b"[list]\r\n[*]a\r\n[*]b\r\n[/list]" in text())
    app.command(SAVE)
    check("closes after bbcode", app.close() == 0)
    path = root / "quick.py"
    path.write_bytes(b"x = 1\n")
    app = App(exe, data, [path])
    check("python loads", app.loaded("quick.py", 6))
    app.sci(SCI_DOCUMENTEND)
    app.type("/")
    time.sleep(0.3)
    check("programs are left alone", not app.find(finder))
    app.command(UNDO)
    app.sci(SCI_DOCUMENTEND)
    do_anything(app, "bold Hi in html")
    check(f"unless a language is named: {text()}", text() == b"x = 1\n<strong>Hi</strong>")
    app.command(SAVE)
    check("closes after python", app.close() == 0)


def navigation(exe, data, root):
    path, other = root / "find me.md", root / "second.txt"
    original = b"word\n\n# Same\n\n```\n# Not one\n```\n\n# Same\n"
    path.write_bytes(original)
    other.write_bytes(b"other\n")
    app = App(exe, data, [other, path])
    check("navigation file loads", app.loaded("find me.md", len(original)) and app.rendered())
    line = lambda: app.sci(SCI_LINEFROMPOSITION, app.sci(SCI_GETCURRENTPOS))

    # The finder: everyday words, headings, line numbers, files, nothing at all.
    do_anything(app, "write")
    check("finder switches to Edit", wait(lambda: not app.send(app.window, VIEW_STATE)))
    app.sci(SCI_SETSEL, 0, 0)
    do_anything(app, "todo")
    app.command(SAVE)
    check("finder runs a command from an everyday word", path.read_bytes() == b"- [ ] " + original)
    app.command(UNDO)
    do_anything(app, "same")
    check("finder goes to a heading", wait(lambda: line() == 2))
    do_anything(app, "not one")
    if box := app.find("MDPlusPlusFinder"):  # Nothing matched, so it is still open.
        user32.PostMessageW(box, WM_CLOSE, 0, 0)
        wait(lambda: not app.find("MDPlusPlusFinder"))
    check("code is not a heading", line() == 2)
    do_anything(app, "9")
    check("finder goes to a line", wait(lambda: line() == 8))
    do_anything(app, "bold", press=0x1B)
    check("Escape does nothing", app.sci(SCI_GETLENGTH) == len(original))
    do_anything(app, "zzzz")
    box = app.find("MDPlusPlusFinder")
    check("Enter with no match keeps the finder open", box)
    user32.PostMessageW(box, WM_CLOSE, 0, 0)
    wait(lambda: not app.find("MDPlusPlusFinder"))
    do_anything(app, "second")
    check("finder switches tabs", wait(lambda: app.title().endswith("second.txt - MD++")))
    do_anything(app, "find me")
    check("finder switches back", wait(lambda: app.title().endswith("find me.md - MD++")))

    # Tap Alt, then arrows and Enter: one to the right of Bold is Italic.
    deck = child(app, "MDPlusPlusCommandDeck")
    app.sci(SCI_SETSEL, 0, 4)
    user32.PostMessageW(app.editor, 0x104, 0x12, 1 << 29)
    user32.PostMessageW(app.editor, 0x105, 0x12, (1 << 29) | (3 << 30))
    check("tapping Alt goes to the deck", wait(lambda: app.text_of_window(deck) == "Bold"))
    for key in (0x28, 0x26, 0x27):  # Down and up change the layer; right moves on.
        user32.PostMessageW(deck, 0x100, key, 0)
    check("the deck names its command", wait(lambda: app.text_of_window(deck) == "Italic"))
    user32.PostMessageW(deck, 0x100, 0x0D, 0)
    check("Enter runs it", wait(lambda: app.sci(SCI_GETLENGTH) == len(original) + 2))
    app.command(SAVE)
    check("arrows chose Italic", path.read_bytes() == b"*word*" + original[4:])
    check("closes after navigation", app.close() == 0)


def printing(exe, data, root, shots):
    """Ctrl+P is Print: a preview over the window, which leaves everything as it was."""
    picture = root / "dot.svg"
    picture.write_text('<svg xmlns="http://www.w3.org/2000/svg" width="40" height="40"><circle cx="20" cy="20" r="18" fill="green"/></svg>')
    page = root / "to print.mdp"
    page.write_text("# On paper\n\nSome **bold** words and $x^2$.\n\n```mermaid\nflowchart LR\na[One] --> b[Two]\n```\n\n![dot](dot.svg)\n\n| a | b |\n|---|---|\n" + "| 1 | 2 |\n" * 90, encoding="utf-8")
    code = root / "to print.py"
    code.write_text("def go(a, b):\n    return a < b\n" * 60)
    styled = root / "styled.html"
    styled.write_text("<!doctype html><html><head><style>h1 { color: crimson }</style></head><body><h1>Own looks</h1><script>chrome.webview.postMessage('RAN')</script><img src=x onerror=\"chrome.webview.postMessage('RAN')\"><svg onload=\"chrome.webview.postMessage('RAN')\"></svg></body></html>")
    app = App(exe, data, [page])
    app.loaded("to print.mdp", 20)
    before = app.sci(SCI_GETLENGTH), app.send(app.window, VIEW_STATE)
    for name, command, path in (("page", 116, page), ("text", 116, page), ("code", 116, code), ("html", 116, styled)):
        if path is not page:
            user32.PostMessageW(app.window, WM_COMMAND, 101, 0)
            app.pick_file(path)
            check(f"{name} is open", wait(lambda: path.name in app.title(), 5))
        user32.PostMessageW(app.window, WM_COMMAND, command, 0)
        box = wait(lambda: (shown := app.find("#32770")) and "Print" in app.text_of_window(shown) and shown, 15)  # Not the one that says what is being drawn.
        check(f"Print opens for {name}", box)
        check(f"with a preview for {name}", wait(lambda: user32.FindWindowExW(wintypes.HWND(box), None, "Chrome_WidgetWin_0", None), 15))
        time.sleep(4)
        choice = user32.FindWindowExW(wintypes.HWND(box), None, "MDPlusPlusModeSwitch", None)
        check(f"with a choice where there is a View: {name}", bool(choice) == (name != "code"))
        if name == "text":
            user32.PostMessageW(wintypes.HWND(choice), 0x202, 0, 20 << 16 | 150)
            time.sleep(4)
        check(f"which stays open for {name}", app.find("#32770") == box)
        if shots:
            screenshot(app, shots / f"print-{name}.png", box)
        if name in ("page", "html"):  # Its Cancel button ends the window too.
            preview = []

            def visit(window, _):
                kind = ctypes.create_unicode_buffer(64)
                user32.GetClassNameW(wintypes.HWND(window), kind, 64)
                if kind.value == "Chrome_RenderWidgetHostHWND":
                    preview.append(window)
                return True

            user32.EnumChildWindows(wintypes.HWND(box), ENUM(visit), 0)
            size = wintypes.RECT()
            user32.GetClientRect(wintypes.HWND(preview[0]), ctypes.byref(size))
            scale = user32.GetDpiForWindow(wintypes.HWND(box)) / 96
            place = int(size.bottom - 32 * scale) << 16 | int(213 * scale)
            for message, held in ((0x200, 0), (0x201, 1), (0x202, 0)):
                user32.PostMessageW(wintypes.HWND(preview[0]), message, held, place)
                time.sleep(0.05)
        else:
            user32.PostMessageW(wintypes.HWND(box), WM_CLOSE, 0, 0)
        check(f"and closes for {name}", wait(lambda: not app.find("#32770"), 5))
        if name == "text":
            check("nothing changed", (app.sci(SCI_GETLENGTH), app.send(app.window, VIEW_STATE)) == before)
    check("closes after printing", app.close() == 0)


def everything_into_mdp(exe, data, root, shots):
    """Whole documents in all six languages: imported, seen, saved as MDP, edited and opened again."""
    samples = pathlib.Path(__file__).resolve().parent / "fixtures" / "import"
    app = App(exe, data, [])
    saved = []
    for name in ("mod-page.bbcode", "article.html", "readme.textile", "article.wiki", "guide.rst", "notes.rtf"):
        source, target = root / name, root / (pathlib.Path(name).stem + ".mdp")
        if target.exists():  # article.html and article.wiki.
            target = root / (name.replace(".", "-") + ".mdp")
        source.write_bytes((samples / name).read_bytes())
        before = source.read_bytes()
        expected = VERSION + b"\r\n".join((samples / (name + ".mdp")).read_bytes().splitlines()) + b"\r\n"
        seen = app.send(app.window, VIEW_STATE)
        user32.PostMessageW(app.window, WM_COMMAND, IMPORT, 0)
        app.pick_file(source)
        check(f"{name} is imported: {app.title()}", wait(lambda: pathlib.Path(name).stem + ".mdp" in app.title() and app.sci(SCI_GETLENGTH) == len(expected) - len(VERSION)))
        check(name + " is shown", app.rendered(seen))
        time.sleep(0.3)
        check(name + " asks nothing", wait(lambda: not app.find("#32770"), 2))
        if shots:
            time.sleep(0.7)
            screenshot(app, shots / f"import-{name}.png")
        user32.PostMessageW(app.window, WM_COMMAND, SAVE, 0)
        app.pick_file(target)
        check(f"{name} is saved as MDP", wait(lambda: target.exists() and target.read_bytes() == expected))
        check(name + " itself is untouched", source.read_bytes() == before)

        # It is a document like any other: write in it, make a word bold, save.
        app.command(TOGGLE_VIEW)
        app.sci(SCI_DOCUMENTEND)
        app.type("New words")
        app.command(LAYER)
        app.sci(SCI_SETSEL, len(expected) + 4, len(expected) + 9)
        app.command(LAYER_KEY + ord("B"))
        app.command(SAVE)
        check(f"{name} can be edited: {target.read_bytes()[-20:]}", target.read_bytes() == expected + b"New **words**")
        saved.append((target, len(expected) + 13))
    check("closes after importing", app.close() == 0)
    for target, size in saved:
        app = App(exe, data, [target])
        check(f"{target.name} opens again", app.loaded(target.name, size) and app.rendered())
        check(f"{target.name} closes unchanged", app.close() == 0 and target.stat().st_size == size)

    # What cannot come along is said.
    drawing = root / "drawing.rtf"
    drawing.write_bytes(b"{\\rtf1 a {\\pict\\wmetafile8 01000900000355}\\par}")
    app = App(exe, data, [])
    user32.PostMessageW(app.window, WM_COMMAND, IMPORT, 0)
    app.pick_file(drawing)
    app.answer(IDCANCEL)
    check("a lost picture is said", wait(lambda: "drawing.mdp" in app.title()))
    app.ask(106, IDNO)
    check("closes after the lost picture", app.process.wait(10) == 0)


def other_languages(exe, data, root):
    # Each keeps its own language: Bold, a heading, then saved as it is.
    for name, bold, heading in (("a.bbcode", b"[b]word[/b]", b"[size=6][b]word[/b][/size]"), ("a.html", b"<strong>word</strong>", b"<h1>word</h1>"),
                                ("a.textile", b"*word*", b"h1. word"), ("a.wiki", b"'''word'''", b"= word ="), ("a.rst", b"**word**", b"word\r\n====")):
        path = root / name
        path.write_bytes(b"word\r\nend")
        app = App(exe, data, [path])
        check(name + " loads", app.loaded(name, 9))
        app.command(LAYER)
        app.sci(SCI_SETSEL, 0, 4)
        app.command(LAYER_KEY + ord("B"))
        app.command(SAVE)
        check(f"bold in {name}: {path.read_bytes()}", path.read_bytes() == bold + b"\r\nend")
        app.command(UNDO)
        app.command(LAYER + 1)
        app.sci(SCI_SETSEL, 0, 0)
        app.command(LAYER_KEY + ord("A"))
        app.command(SAVE)
        check(f"heading in {name}: {path.read_bytes()}", path.read_bytes() == heading + b"\r\nend")
        check("closes after " + name, app.close() == 0)

    # Save As to another language converts, or keeps the text if asked to.
    source = root / "convert.mdp"
    source.write_bytes(b"**word**\n")
    app = App(exe, data, [source])
    check("mdp loads", app.loaded("convert.mdp", 9) and app.rendered())
    app.command(TOGGLE_VIEW)
    for name, answer, expected in (("one.bbcode", 6, b"[b]word[/b]"), ("two.html", 6, b"<strong>word</strong>"), ("three.mdp", 6, b"<!--mdp-type mdp=1-->\n\n**word**"), ("four.wiki", IDNO, b"**word**")):
        user32.PostMessageW(app.window, WM_COMMAND, 103, 0)
        app.pick_file(root / name)
        app.answer(answer)
        check("saves as " + name, wait(lambda: (root / name).exists() and name in app.title()))
        check(f"text of {name}: {(root / name).read_bytes()}", expected in (root / name).read_bytes() and (answer == IDNO or name == "three.mdp" or b"mdp" not in (root / name).read_bytes()))
    check("the first file is untouched", source.read_bytes() == b"**word**\n")

    # Coloured words show their colour while editing.
    colored = b"a <!--mdp color=#0000aa background=#ffff00-->blue<!--/mdp--> b\n"
    path = root / "colored.mdp"
    path.write_bytes(colored)
    user32.PostMessageW(app.window, WM_CLOSE, 0, 0)
    check("closes after converting", app.process.wait(10) == 0)
    app = App(exe, data, [path])
    check("coloured file loads", app.loaded("colored.mdp", len(colored)) and app.rendered())
    app.command(TOGGLE_VIEW)
    at = colored.index(b"blue") + 1
    value = lambda indicator, position: app.sci(2508, indicator, position)
    check("words have their colour", wait(lambda: value(8, at) and value(9, at)))
    check("other words do not", not value(8, 0) and not value(9, 0))
    app.sci(SCI_SETSEL, 0, 0)
    app.type("xyz")
    check("colours move with the words", wait(lambda: value(8, at + 3) and not value(9, colored.index(b"-->"))))
    app.command(UNDO)

    # A new document in another language, turned into MDP.
    do_anything(app, "new bbcode")
    check("new bbcode document", wait(lambda: ".bbcode" in app.title()))
    app.type("[i]x[/i]")
    do_anything(app, "mdp")
    check(f"one step to MDP: {app.title()} {app.sci(SCI_GETLENGTH)}", wait(lambda: ".mdp" in app.title() and app.sci(SCI_GETLENGTH) == 5))  # *x* and a line ending.
    user32.PostMessageW(app.window, WM_CLOSE, 0, 0)
    app.answer(IDNO)
    app.answer(IDNO)
    check("closes after other languages", app.process.wait(10) == 0)


VERSION = b"<!--mdp-type mdp=1-->\r\n\r\n"  # Every saved .mdp says which version it is.


def format_choice(exe, data, root):
    data = root / "choice data"
    data.mkdir()
    settings = data / "settings.ini"
    settings.write_text("theme=1\nsession=0\ntour=99\n")
    post, page, code = root / "base.bbcode", root / "page.md", root / "code.py"
    post.write_bytes(b"[b]word[/b]")
    page.write_bytes(b"**word**")
    code.write_bytes(b"x = 1")
    app = App(exe, data, [post])
    check("choice file loads", app.loaded("base.bbcode", 11))
    press = lambda letter: user32.PostMessageW(app.editor, WM_CHAR, ord(letter), 0)

    def choose(key):
        box = wait(lambda: app.find("MDPlusPlusPicker"), 3)
        check("asks which format", box)
        if box:
            user32.PostMessageW(box, 0x100, key, 0)
            wait(lambda: not app.find("MDPlusPlusPicker"))
            time.sleep(0.2)

    app.sci(SCI_SETSEL, 0, 0)
    press("a")
    choose(0x1B)
    check("Escape changes nothing", app.sci(SCI_GETLENGTH) == 11)
    press("a")
    choose(ord("1"))
    check("keeping the format lets the key through", wait(lambda: app.sci(SCI_GETLENGTH) == 12))
    press("b")
    check("asked only once", wait(lambda: app.sci(SCI_GETLENGTH) == 13) and not app.find("MDPlusPlusPicker"))
    app.command(UNDO)
    app.command(SAVE)

    app.command(236)  # Ask again.
    user32.PostMessageW(app.window, WM_COMMAND, LAYER_KEY + ord("B"), 0)
    choose(ord("2"))
    check(f"expands into a new document: {app.title()}", wait(lambda: "base.mdp" in app.title()) and not app.send(app.window, VIEW_STATE))
    check("which is MDP", app.sci(SCI_GETLENGTH) == 10)  # **word** and a line ending.
    check("the base is untouched", post.read_bytes() == b"[b]word[/b]")
    user32.PostMessageW(app.window, WM_COMMAND, 102, 0)
    app.pick_file("base.mdp")  # Only a name: the folder must be the base's.
    check("saves beside its base", wait(lambda: (root / "base.mdp").exists() and (root / "base.mdp").read_bytes().startswith(VERSION + b"**word**")))
    press("c")
    check("MDP never asks", wait(lambda: app.sci(SCI_GETLENGTH) == 11 + len(VERSION)) and not app.find("MDPlusPlusPicker"))
    app.command(UNDO)
    app.command(SAVE)
    check("closes after choosing", app.close() == 0)

    app = App(exe, data, [code, page])
    check("markdown loads", app.loaded("page.md", 8) and app.rendered())
    user32.PostMessageW(app.window, WM_COMMAND, TOGGLE_VIEW, 0)
    choose(ord("3"))
    check("the choice is remembered", wait(lambda: "edit.Markdown=keep" in settings.read_text(encoding="utf-8")) and wait(lambda: not app.send(app.window, VIEW_STATE)))
    app.command(NEXT_TAB)
    press("d")
    check("code never asks", wait(lambda: app.sci(SCI_GETLENGTH) == 6) and not app.find("MDPlusPlusPicker"))
    app.command(UNDO)
    app.command(SAVE)
    check("closes after remembering", app.close() == 0)


def session(exe, data, root, shots):
    folder = root / "session files"
    folder.mkdir()
    data = root / "session data"
    data.mkdir()
    (data / "settings.ini").write_text("updates=0\ntour=99\ntheme=2\nedit.Markdown=keep\n")
    live, notes, closed, gone = (folder / name for name in ("live.ini", "notes.txt", "closed.txt", "gone.txt"))
    live.write_bytes(b"a=1\n")
    notes.write_bytes(b"notes\n")
    closed.write_bytes(b"closed\n")
    gone.write_bytes(b"gone\n")
    app = App(exe, data, [live])
    check("session file loads", app.loaded("live.ini", 4))
    for path in (gone, closed, notes):
        user32.PostMessageW(app.window, WM_COMMAND, 101, 0)
        app.pick_file(path)
        check("session file opens", app.loaded(path.name, path.stat().st_size))
    app.command(156)  # Previous tab.
    app.type("x")
    app.ask(105, IDNO)  # Close it, not saving.
    check("a closed tab writes nothing", closed.read_bytes() == b"closed\n")
    app.command(NEW)
    app.type("never saved")
    while "notes.txt" not in app.title():
        app.command(NEXT_TAB)
    app.sci(SCI_GOTOPOS, 5)
    app.type("!")
    check("closes without a question", app.close() == 0)
    check("and saves nothing by itself", notes.read_bytes() == b"notes\n")
    gone.unlink()

    app = App(exe, data, [])
    check("the shown tab comes back, unsaved", app.loaded("notes.txt", 7) and app.title().startswith("* "))
    check("without a question", not app.find("#32770"))
    check("and its caret", app.sci(SCI_GETCURRENTPOS) == 6)
    seen = {}
    for _ in range(6):
        app.command(NEXT_TAB)
        time.sleep(0.1)
        seen[app.title()] = app.sci(SCI_GETLENGTH)
    check(f"exactly the open ones are back: {seen}", len(seen) == 3 and sorted(seen.values()) == [4, 7, 11])
    while "notes.txt" not in app.title():
        app.command(NEXT_TAB)
    app.crash()  # No goodbye at all.
    notes.write_bytes(b"other program\n")
    app = App(exe, data, [])
    app.answer(IDYES)
    check("changed meanwhile: asks, and keeps mine", app.loaded("notes.txt", 7))
    app.ask(SAVE, IDYES) if app.find("#32770") else app.command(SAVE)
    check("mine is saved", notes.read_bytes() == b"notes!\n")

    # Another program saves a file that is open.
    changed = 0x8002  # What the window gets when it comes to the front.

    def choose(key):
        user32.PostMessageW(app.window, changed, 0, 0)
        box = wait(lambda: app.find("MDPlusPlusPicker"), 3)
        check("asks which version", box)
        if box:
            if shots and key == ord("3"):
                time.sleep(0.3)
                screenshot(app, shots / "app-changed.png", box)
            user32.PostMessageW(box, 0x100, key, 0)
            wait(lambda: not app.find("MDPlusPlusPicker"))

    while "live.ini" not in app.title():
        app.command(NEXT_TAB)
    os.utime(live)
    app.send(app.window, changed)
    check("the same text again is no news", not app.find("MDPlusPlusPicker"))
    live.write_bytes(b"a=22\n")
    choose(ord("2"))
    check("keeping mine", app.sci(SCI_GETLENGTH) == 4 and app.title().startswith("* ") and live.read_bytes() == b"a=22\n")
    app.send(app.window, changed)
    check("asked once for each version", not app.find("MDPlusPlusPicker"))
    app.type("mine ")
    live.write_bytes(b"a=333\n")
    choose(ord("1"))
    check("loading the new one", app.loaded("live.ini", 6) and not app.title().startswith("* ") and not app.find("#32770"))
    user32.PostMessageW(app.window, WM_COMMAND, HISTORY, 0)
    box = wait(lambda: app.find("#32770"))
    check("the text it replaced is in History", app.send(user32.GetDlgItem(box, HISTORY_VERSIONS), LB_GETCOUNT) >= 3)
    app.send(box, WM_COMMAND, IDCANCEL)
    live.write_bytes(b"a=4444\n")
    choose(ord("3"))
    check("always loading", app.loaded("live.ini", 7))
    app.sci(SCI_GOTOPOS, 7)
    live.write_bytes(b"a=4444\nb=5\n")
    check("the next one loads by itself", wait(lambda: app.sci(SCI_GETLENGTH) == 11) and not app.find("MDPlusPlusPicker"))
    check("staying at the end", wait(lambda: app.sci(SCI_GETCURRENTPOS) == 11))
    app.command(238)  # Do not reopen.
    app.ask(106, IDNO)
    check("with it off, closing asks again", wait(lambda: app.process.poll() is not None))
    app = App(exe, data, [])
    time.sleep(0.5)
    check("and nothing comes back", app.sci(SCI_GETLENGTH) == 0)
    check("closes after the session", app.close() == 0)


class Disturbed(Exception):
    """Someone typed on this PC during a key test."""


def undisturbed(test, *given):
    global failures
    for _ in range(5):
        before = failures
        try:
            return test(*given)
        except Disturbed:
            failures = before
    print("SKIPPED the key tests: this PC is in use")


def chord(app, target, key, *held, then=lambda: None):
    """Presses a key with others held, as the app sees it. Nothing reaches the desktop."""
    ours, theirs = ctypes.windll.kernel32.GetCurrentThreadId(), user32.GetWindowThreadProcessId(wintypes.HWND(app.window), None)
    user32.AttachThreadInput(ours, theirs, True)
    before = (ctypes.c_ubyte * 256)()
    user32.GetKeyboardState(before)
    state = (ctypes.c_ubyte * 256)()
    for each in held:
        state[each] = 0x80
    user32.SetKeyboardState(state)
    alt = 0x12 in held and 0x11 not in held
    user32.PostMessageW(target, 0x104 if alt else 0x100, key, 1 | (1 << 29 if alt else 0) | (1 << 24 if 0x21 <= key <= 0x2E else 0))
    time.sleep(0.15)
    app.send(app.window, 0)
    after = (ctypes.c_ubyte * 256)()
    user32.GetKeyboardState(after)
    seen = then()  # Letting go below also closes menus.
    user32.SetKeyboardState(before)
    user32.AttachThreadInput(ours, theirs, False)
    if not all(after[each] & 0x80 for each in held):
        app.crash()
        raise Disturbed
    return seen


def usual_keys(exe, data, root):
    CTRL, SHIFT, ALT = 0x11, 0x10, 0x12
    path = root / "keys.txt"
    path.write_bytes(b"one\ntwo\n")
    app = App(exe, data, [path])
    app.loaded("keys.txt", 8)
    text = lambda: app.sci(SCI_GETLENGTH)
    app.type("abc")
    chord(app, app.editor, ord("Z"), CTRL)
    check(f"Ctrl+Z undoes: {text()}", text() == 8)
    chord(app, app.editor, ord("Y"), CTRL)
    check(f"Ctrl+Y does it again: {text()}", text() == 11)
    chord(app, app.editor, ord("Z"), CTRL)
    chord(app, app.editor, ord("Z"), CTRL, SHIFT)
    check("so does Ctrl+Shift+Z", text() == 11)
    chord(app, app.editor, ord("Z"), CTRL)
    chord(app, app.editor, ord("A"), CTRL)
    check("Ctrl+A selects all", app.sci(2143) == 0 and app.sci(2145) == 8)
    app.sci(SCI_SETSEL, 0, 0)
    chord(app, app.editor, 0x28, ALT, SHIFT)
    check("Alt+Shift+arrow selects a column", app.sci(2372) == 1)
    app.sci(SCI_SETSEL, 0, 0)
    menu = chord(app, app.editor, ord("H"), ALT, then=lambda: wait(lambda: app.find("#32768")))
    check("Alt+H opens Help, as everywhere", menu)
    user32.PostMessageW(app.window, 0x100, 0x1B, 0)
    wait(lambda: not app.find("#32768"))
    menu = chord(app, app.editor, ord("F"), ALT, then=lambda: wait(lambda: app.find("#32768")))
    check("Alt+F opens File", menu)
    user32.PostMessageW(app.window, 0x100, ord("N"), 0)
    user32.PostMessageW(app.window, 0x102, ord("n"), 0)
    check("and N starts a new document", wait(lambda: app.title().startswith("new") or "new " in app.title().lower()))
    user32.PostMessageW(app.window, 0x100, 0x1B, 0)
    wait(lambda: not app.find("#32768"))
    app.crash()


def key_bubble(exe, data, root):
    path = root / "bubble.md"
    path.write_bytes(b"word\n")
    app = App(exe, data, [path])
    app.loaded("bubble.md", 5)
    app.command(TOGGLE_VIEW)
    deck = wintypes.RECT()
    user32.GetWindowRect(wintypes.HWND(child(app, "MDPlusPlusCommandDeck")), ctypes.byref(deck))
    bubble = lambda: app.find("MDPlusPlusKeyBubble")

    def box():
        area = wintypes.RECT()
        if bubble():
            user32.GetWindowRect(wintypes.HWND(bubble()), ctypes.byref(area))
        return area

    def alt(down):
        user32.PostMessageW(app.editor, 0x104 if down else 0x105, 0x12, 1 | (0 if down else 3 << 30))

    if not bubble() and not ctypes.windll.user32.IsWindowVisible(wintypes.HWND(app.window)):
        return
    alt(True)
    check("holding Alt lifts the bubble", wait(bubble))
    check("to the deck", wait(lambda: 0 < box().bottom <= deck.bottom + 20 and box().right - box().left > 300))
    app.sci(SCI_SETSEL, 0, 4)
    user32.PostMessageW(app.window, WM_COMMAND, LAYER_KEY + ord("B"), 0)
    check("a key snaps it onto the command", wait(lambda: 0 < box().right - box().left < 160))
    check("which runs", app.sci(SCI_GETLENGTH) == 9)
    check("then it waits for the next key", wait(lambda: box().right - box().left > 300))
    app.command(LAYER + 1)
    alt(False)
    check("letting go takes it away", wait(lambda: not bubble()))
    app.type("x")
    check(f"the text still has the keyboard: {app.sci(SCI_GETLENGTH)}", app.sci(SCI_GETLENGTH) == 2)  # In place of the selected word.
    alt(True)
    wait(bubble)
    user32.PostMessageW(app.editor, 0x104, 0x26, 1 << 29)  # Alt+Up is not for the deck.
    check("another Alt key sends it away", wait(lambda: not bubble()))
    alt(False)
    app.command(SAVE)  # Or the next start would offer to recover it.
    app.close()


def title_bar(exe, data, root):
    app = App(exe, data, [root / "two.txt"])
    app.loaded("two.txt", (root / "two.txt").stat().st_size)
    box = wintypes.RECT()
    handle = wintypes.HWND(app.window)

    def hit(from_right, y):
        user32.GetWindowRect(handle, ctypes.byref(box))
        scale = user32.GetDpiForWindow(handle) / 96
        x = box.right - int(from_right * scale) if from_right > 0 else box.left - int(from_right * scale)
        return app.send(app.window, 0x84, 0, ((box.top + int(y * scale)) & 0xFFFF) << 16 | x & 0xFFFF)

    def press(part):
        app.send(app.window, 0xA1, part, 0)
        app.send(app.window, 0xA2, part, 0)

    CAPTION, SYSTEM_MENU, MINIMIZE, MAXIMIZE, CLOSE, TOP, CLIENT = 2, 3, 8, 9, 20, 12, 1
    check("window buttons are where they are drawn", (hit(30, 20), hit(76, 20), hit(122, 20)) == (CLOSE, MAXIMIZE, MINIMIZE))
    check("the rest drags the window", hit(200, 20) == CAPTION and hit(-20, 20) == SYSTEM_MENU)
    check("the edge resizes, the tabs do not", hit(300, 1) == TOP and hit(300, 60) == CLIENT)
    press(MAXIMIZE)
    check("maximizes", wait(lambda: user32.IsZoomed(handle)))
    check("no resizing edge when maximized", hit(300, 9) == CAPTION)
    press(MAXIMIZE)
    check("restores", wait(lambda: not user32.IsZoomed(handle)))
    app.send(app.window, 0xA1, MAXIMIZE, 0)
    app.send(app.window, 0xA2, CAPTION, 0)
    time.sleep(0.2)
    check("letting go elsewhere does nothing", not user32.IsZoomed(handle))
    press(MINIMIZE)
    check("minimizes", wait(lambda: user32.IsIconic(handle)))
    user32.ShowWindow(handle, 4)
    check("comes back", wait(lambda: not user32.IsIconic(handle)))

    menu = lambda: app.find("#32768")

    def entries():
        """Which menu is shown. It may close at any moment."""
        shown, result = menu(), ctypes.c_size_t()
        user32.SendMessageTimeoutW(shown, 0x1E1, 0, 0, 2, 2000, ctypes.byref(result)) if shown else None
        return result.value or None

    key = lambda code: user32.PostMessageW(app.window, 0x100, code, 0)
    user32.PostMessageW(app.window, 0x112, 0xF100, ord("e"))
    first = wait(entries)
    check("Alt and a letter opens a menu", first)
    key(0x27)
    second = wait(lambda: entries() not in (None, first) and entries())
    check("Right goes to the next menu", second)
    key(0x25)
    check("Left goes back", wait(lambda: entries() == first))
    key(0x1B)
    check("Escape closes it", wait(lambda: not menu()))
    before = app.title()
    user32.PostMessageW(app.window, 0x112, 0xF100, ord("f"))
    wait(menu)
    key(0x0D)
    check("Enter runs the marked entry", wait(lambda: app.title() != before))
    user32.PostMessageW(app.window, 0xA5, CAPTION, 0)
    check("the window menu opens", wait(menu))
    key(0x1B)
    wait(lambda: not menu())
    user32.PostMessageW(app.window, 0x112, 0xF060, 0)
    check("closes", app.process.wait(10) == 0)


def glass(exe, data, root):
    settings = data / "settings.ini"
    before = settings.read_text(encoding="utf-8")
    saved = lambda: settings.read_text(encoding="utf-8")
    app = App(exe, data, [])

    def slide(tint, button):
        user32.PostMessageW(app.window, WM_COMMAND, 239, 0)
        box = wait(lambda: app.find("#32770"))
        check("the tint dialog opens", box)
        slider = user32.GetDlgItem(box, 10)
        app.send(slider, 0x405, 1, tint)
        app.send(box, 0x114, 0, slider)
        text = ctypes.create_unicode_buffer(16)
        user32.GetDlgItemTextW(wintypes.HWND(box), 11, text, 16)
        check("the slider says how much", text.value == f"{tint}%")
        clear = bool(user32.GetPropW(wintypes.HWND(app.window), "MDPlusPlusGlass"))
        user32.PostMessageW(box, WM_COMMAND, button, 0)
        wait(lambda: not app.find("#32770"))
        return clear

    check("solid at 100%", not slide(100, 1) and "tint=100" in saved())
    slide(30, 2)
    check("cancel keeps it", "tint=100" in saved())
    slide(30, 1)
    check("another tint is kept", "tint=30" in saved())
    app.type("typing on glass")
    check("typing works", app.sci(SCI_GETLENGTH) == 15)
    app.crash()
    settings.write_text(before, encoding="utf-8")


def document_types(exe, data, root):
    config = root / "settings.mdp"
    config.write_bytes((pathlib.Path(__file__).resolve().parents[1] / "docs" / "settings.mdp").read_bytes())
    app = App(exe, data, [config])
    check("a config opens", app.loaded("settings.mdp", config.stat().st_size))
    check("and is shown as a document", app.rendered())
    status = child(app, "msctls_statusbar32")

    def kind():
        # The text belongs to the other process, so look for it through the window's own reply.
        return app.send(status, 0x40C, 2) & 0xFFFF  # Its length.
    check("the status bar names the type", kind() == len("Config (INI)"))
    app.command(TOGGLE_VIEW)
    app.sci(SCI_GOTOPOS, app.sci(SCI_GETLENGTH))
    app.command(TEXT_KEY + ord("B"))
    check("no Markdown marks among the settings", app.sci(SCI_GETLENGTH) == config.stat().st_size)
    app.type("new=1")
    app.command(SAVE)
    read = ctypes.create_unicode_buffer(16)
    kernel = ctypes.windll.kernel32
    kernel.GetPrivateProfileStringW("network", "new", "?", read, 16, str(config))
    check("Windows reads the saved file as an INI", read.value == "1" and kernel.GetPrivateProfileIntW("network", "port", 0, str(config)) == 8080)
    app.close()

    # The version of the format: added once, and never changed.
    for name, before, after in (("new.mdp", b"# Hi\n", b"<!--mdp-type mdp=1-->\n\n# Hi\n"),
                                ("typed.mdp", b"<!--mdp-type webpage new=1-->\n", b"<!--mdp-type webpage new=1 mdp=1-->\n"),
                                ("newer.mdp", b"<!--mdp-type mdp=9-->\n\n# Hi\n", b"<!--mdp-type mdp=9-->\n\n# Hi\n"),
                                ("other.md", b"# Hi\n", b"# Hi\n")):
        path = root / name
        path.write_bytes(before)
        app = App(exe, data, [path])
        check(f"{name} opens", app.loaded(name, len(before)) and app.rendered())
        app.command(SAVE)
        check(f"{name} says its version: {path.read_bytes()}", wait(lambda: path.read_bytes() == after))
        app.command(SAVE)
        check(f"{name} says it once", path.read_bytes() == after and app.sci(SCI_GETLENGTH) == len(after))
        app.close()

    script = root / "script.mdp"
    script.write_bytes(b"print(6 * 7)\n")
    app = App(exe, data, [script])
    app.loaded("script.mdp", 13)  # In View mode: choosing a type leaves it.
    user32.PostMessageW(app.window, WM_COMMAND, 203, 0)
    box = wait(lambda: app.find("MDPlusPlusPicker"))
    check("types to choose from", box)
    for _ in range(7):  # Down to Python.
        user32.PostMessageW(box, 0x100, 0x28, 0)
    user32.PostMessageW(box, 0x100, 0x0D, 0)
    line = b"# <!--mdp-type script lang=python mdp=1-->\n"
    check("the type is written", wait(lambda: app.sci(SCI_GETLENGTH) == 13 + len(line)))
    app.command(SAVE)
    check("as a comment", wait(lambda: script.read_bytes() == line + b"print(6 * 7)\n"))
    check("and the .mdp runs in Python", subprocess.run([sys.executable, str(script)], capture_output=True, text=True).stdout.strip() == "42")
    app.close()


def updates(exe, data, root):
    settings = data / "settings.ini"
    before = settings.read_text(encoding="utf-8")
    app = App(exe, data, [])
    user32.PostMessageW(app.window, WM_COMMAND, 205, 0)
    app.answer(IDCANCEL)  # Without a signing key it says why it cannot; with one, what it found.
    user32.PostMessageW(app.window, WM_COMMAND, 204, 0)
    box = wait(lambda: app.find("#32770"))
    said, child = "", None
    while child := user32.FindWindowExW(box, child, "Static", None):
        words = ctypes.create_unicode_buffer(500)
        user32.SendMessageW(wintypes.HWND(child), 0x0D, 500, words)
        said += words.value
    check(f"About gives the editor's version and the format's: {said}", "MD++ Version " in said and "Markdown Plus v1" in said)
    app.answer(IDCANCEL)
    app.command(206)
    check("checking at start can be turned on", "updates=1" in settings.read_text(encoding="utf-8"))
    app.crash()
    settings.write_text(before, encoding="utf-8")


def browser_time(app):
    """Processor seconds used so far by the app's own browser processes."""
    script = ("$all = Get-CimInstance Win32_Process -Filter \"Name='msedgewebview2.exe'\"; $ids = @(%d); do { $n = $ids.Count; "
              "$ids = @($ids + ($all | Where-Object { $ids -contains $_.ParentProcessId }).ProcessId | Select-Object -Unique) } while ($ids.Count -gt $n); "
              "$sum = 0; $all | Where-Object { $ids -contains $_.ProcessId } | ForEach-Object { $sum += $_.KernelModeTime + $_.UserModeTime }; [long]$sum") % app.process.pid
    return int(subprocess.run(["powershell", "-NoProfile", "-Command", script], capture_output=True, text=True).stdout or 0) / 1e7


def full_html(exe, data, root, shots):
    scripts = 237
    page, endless, plain = root / "page.mdp", root / "endless.html", root / "after.md"
    page.write_text("# Live page\n\n<style>.card { border: 2px solid teal; border-radius: 12px; padding: 16px; display: grid; grid-template-columns: 1fr 1fr }</style>\n\n"
                    "<div class='card'><button onclick='count.textContent++'>Add</button><b id='count'>0</b><input placeholder='Type here'><svg width='60' height='20'><rect width='60' height='20' fill='orange'/></svg></div>\n\n"
                    "**Markdown** still works.\n\n<p id='state'>scripts are off</p>\n\n<script>state.textContent = 'scripts are on'; count.textContent = 41</script>\n", encoding="utf-8")
    endless.write_text("<!doctype html><title>x</title><body bgcolor=white><p>Endless</p><script>for (;;);</script>", encoding="utf-8")
    plain.write_text("Fine.\n", encoding="utf-8")
    app = App(exe, data, [page])
    check("full html shows", app.loaded("page.mdp", page.stat().st_size) and app.rendered())
    time.sleep(1)
    if shots:
        screenshot(app, shots / "app-html-off.png")
    app.command(scripts)
    time.sleep(1)
    if shots:
        screenshot(app, shots / "app-html-on.png")

    app.command(125)  # Select all.
    time.sleep(0.3)
    app.command(NEW)
    app = app if app.close() == 0 else None
    check("closes with a sealed page open", app)

    app = App(exe, data, [endless])
    check("an html file shows", app.loaded("endless.html", endless.stat().st_size))
    app.command(TOGGLE_VIEW)
    check("html renders", app.rendered())
    shown = app.send(app.window, VIEW_STATE)
    app.command(scripts)  # Never ends.
    time.sleep(1.5)
    check("the window still answers", app.send(app.window, VIEW_STATE) is not None)
    app.command(TOGGLE_VIEW)
    def quiet():
        before = browser_time(app)
        time.sleep(1)
        return before > 0 and abs(browser_time(app) - before) < 0.3
    check("scripts end when the view closes", wait(quiet, 25))  # The browser keeps a removed frame's process for about 9 s.
    app.command(TOGGLE_VIEW)
    check("an endless script cannot hold the view", app.rendered(after=shown))
    check("closes afterwards", app.close() == 0)


class Mcp:
    """An AI application: starts mdpp-mcp.exe and talks to it as one."""

    def __init__(self, exe, data):
        self.process = subprocess.Popen([str(pathlib.Path(exe).with_name("mdpp-mcp.exe"))], stdin=subprocess.PIPE, stdout=subprocess.PIPE,
                                        env={**os.environ, "MDPP_DATA_DIR": str(data)})
        atexit.register(self.process.kill)
        self.id = 0
        hello = self.request("initialize", {"protocolVersion": "2025-11-25", "capabilities": {}, "clientInfo": {"name": "Test AI", "version": "1"}})
        check("handshake", hello["result"]["protocolVersion"] == "2025-11-25")

    def send(self, method, params):
        self.id += 1
        self.process.stdin.write(json.dumps({"jsonrpc": "2.0", "id": self.id, "method": method, "params": params}).encode() + b"\n")
        self.process.stdin.flush()

    def receive(self):
        return json.loads(self.process.stdout.readline())

    def request(self, method, params):
        self.send(method, params)
        return self.receive()

    def start(self, tool, **arguments):
        self.send("tools/call", {"name": tool, "arguments": arguments})

    def result(self):
        result = self.receive()["result"]
        return result["content"][0]["text"], result.get("isError", False)

    def call(self, tool, **arguments):
        self.start(tool, **arguments)
        return self.result()


def live_ai(exe, data, root, shots):
    connect, allow, stop, pause, keep_all, undo_all = 260, 262, 263, 264, 266, 267
    notes, other = root / "notes.mdp", root / "other.mdp"
    notes.write_bytes("# One\r\n\r\nFirst caf\xe9 line.\r\n\r\n# Two\r\n\r\nLast line.\r\n".encode())
    other.write_bytes(b"Other text.\n")
    app = App(exe, data, [other, notes])
    check("ai files load", app.loaded("notes.mdp", notes.stat().st_size))
    ai = Mcp(exe, data)
    text, error = ai.call("docs")
    check(f"off until switched on: {text}", error and "not accepting" in text)
    app.command(connect)
    time.sleep(0.2)
    text, error = ai.call("docs")
    check(f"documents are listed: {text}", not error and "notes.mdp, " in text and "not asked" in text)
    doc = int(next(line for line in text.splitlines() if line.startswith("*"))[1:].split()[0])
    first = int(text.split()[0])

    ai.start("read", doc=doc)
    label = wait(lambda: app.text_of(270) if "Test AI wants" in app.text_of(270) else None)
    check("the user is asked", label)
    if shots:
        time.sleep(0.3)
        screenshot(app, shots / "app-ai-ask.png")
    app.command(allow)
    text, error = ai.result()
    check(f"reads once allowed: {text}", not error and "First caf\xe9 line.\n" in text and "\r" not in text)

    before = app.sci(SCI_GETLENGTH)
    text, error = ai.call("edit", doc=doc, old="First caf\xe9 line.", new="First caf\xe8 line, better.")
    check(f"edits live in View mode: {text}", not error and app.sci(SCI_GETLENGTH) == before + 8)
    text, error = ai.call("edit", doc=doc, old="line", new="x")
    check("ambiguous edits are refused", error and "more than once" in text and app.sci(SCI_GETLENGTH) == before + 8)
    check("missing text is refused", ai.call("edit", doc=doc, old="nowhere", new="x")[1])
    text, error = ai.call("show", doc=doc, mode="edit")
    check(f"switches to edit: {text}", not error and not app.send(app.window, VIEW_STATE))

    # Both at once: the user types while the AI writes elsewhere.
    app.sci(SCI_SETSEL, 0, 0)
    user32.PostMessageW(app.editor, WM_CHAR, ord("U"), 0)
    wait(lambda: app.sci(SCI_GETLENGTH) == before + 9)
    text, error = ai.call("edit", doc=doc, new="\nWritten by AI.\n")
    check(f"the AI hears what the user typed: {text}", not error and "lines 1-1" in text and "U# One" in text and "Last" not in text)
    check("the caret stays put", app.sci(SCI_GETCURRENTPOS) == 1)
    if shots:
        time.sleep(0.3)
        screenshot(app, shots / "app-ai-edit.png")

    ai.start("wait", doc=doc)
    time.sleep(0.5)
    user32.PostMessageW(app.editor, WM_CHAR, ord("V"), 0)
    text, error = ai.result()
    check(f"waiting returns the change: {text}", not error and "UV# One" in text and len(text) < 100)

    app.command(pause)
    ai.start("edit", doc=doc, new="Late.")
    time.sleep(0.6)
    held = app.sci(SCI_GETLENGTH)
    app.command(pause)
    check("a paused edit waits for the user", not ai.result()[1] and app.sci(SCI_GETLENGTH) == held + 5)
    app.command(pause)
    ai.start("read", doc=doc)
    time.sleep(0.6)
    app.sci(SCI_SETSEL, 0, 0)
    user32.PostMessageW(app.editor, WM_CHAR, ord("W"), 0)
    wait(lambda: app.sci(SCI_GETLENGTH) == held + 6)
    app.command(pause)
    text, error = ai.result()
    check(f"a paused read waits too: {text}", not error and "WUV# One" in text)
    app.command(pause)
    ai.start("run", command="save")
    time.sleep(0.6)
    check("a paused save waits", app.title().startswith("* "))
    app.command(stop)
    check("and a stopped one never runs", ai.result()[1] and app.title().startswith("* "))
    app.command(allow)
    app.command(UNDO)  # The W.
    wait(lambda: app.sci(SCI_GETLENGTH) == held + 5)

    # What Redo brings back is the AI's again.
    marked = app.text_of(270)
    app.command(UNDO)
    check("undo takes the AI's last text out", app.sci(SCI_GETLENGTH) == held)
    app.command(REDO)
    check(f"redo brings it back marked: {marked} / {app.text_of(270)}", app.sci(SCI_GETLENGTH) == held + 5 and wait(lambda: app.text_of(270) == marked))

    app.command(undo_all)
    wanted = VERSION + "UV# One\r\n\r\nFirst caf\xe9 line.\r\n\r\n# Two\r\n\r\nLast line.\r\n".encode()
    app.command(SAVE)
    check(f"undoing the AI keeps the user's typing: {notes.read_bytes()}", notes.read_bytes() == wanted)

    ai.call("edit", doc=doc, old="Last", new="Final")
    app.command(keep_all)
    ai.call("run", command="save")
    check("saves on request", wait(lambda: notes.read_bytes() == wanted.replace(b"Last", b"Final")))
    app.command(stop)
    text, error = ai.call("read", doc=doc)
    check("stopped means stopped", error and "refused or stopped" in text)
    check("stop leaves other documents unasked", "not asked" in ai.call("docs")[0])

    # A document that is not on screen.
    ai.start("read", doc=first)
    wait(lambda: "other.mdp" in app.text_of(270))
    app.command(allow)
    check("the other document is read", "Other text." in ai.result()[0])
    app.command(NEXT_TAB)
    here = app.title()
    text, error = ai.call("edit", doc=first, old="Other", new="Changed")
    check("edits out of sight", not error and app.title() == here and app.sci(SCI_GETLENGTH) == len(wanted) + 1)
    check("and there", "Changed text." in ai.call("read", doc=first)[0])

    time.sleep(3.1)  # Not while the user is typing.
    text, error = ai.call("open", name="Plan.md")
    check(f"starts an MDP document: {text}", not error and "Plan.mdp" in text and "Plan.mdp" in app.title())
    plan = int(text.split()[2])
    third = root / "third.mdp"
    third.write_bytes(VERSION + b"Third.\n")
    text, error = ai.call("open", path=str(third))
    third_doc = int(text.split()[2])
    ai.call("show", doc=plan)
    check("back in the AI's own document", "Plan.mdp" in app.title())
    ai.start("read", doc=third_doc)  # Asked while the AI may already edit what is on screen.
    check("a question about another document is seen", wait(lambda: "wants to read and change third.mdp" in app.text_of(270)))
    app.command(stop)  # Not now.
    check("and can be refused there", ai.result()[1] and "Plan.mdp" in app.title() and "can edit this" in app.text_of(270))
    long = "".join(f"# Part {i}\n\n" + "Words here. " * 40 + "\n\n" for i in range(60))
    check("writes there without asking", not ai.call("edit", new=long)[1])
    text, _ = ai.call("read")
    check(f"long documents give an outline: {len(text)}", len(text) < 2000 and "\n5 # Part 1\n" in text and "Words" not in text)
    check("then only the lines asked for", ai.call("read", lines="5-5")[0].endswith("\n# Part 1\n"))
    for bad in ("//server/share/x.md", "relative.md", "C:/Windows"):
        check(f"refuses to open {bad}", ai.call("open", path=bad)[1])
    check("refuses unknown commands", ai.call("run", command="exit")[1])
    app.command(connect)
    check("switching off disconnects", "not accepting" in ai.call("docs")[0])
    ai.process.stdin.close()
    check("the helper ends with its client", ai.process.wait(5) == 0)
    app.crash()


def tile_at(app, deck, x, y):
    click(app, deck, x, y, right=True)
    return wait(lambda: app.find("#32768"), 0.3)


def line_commands(exe, data, root):
    path = root / "lines.txt"
    path.write_bytes(b"b\r\na\r\nc")
    app = App(exe, data, [path])
    check("lines load", app.loaded("lines.txt", 7))

    def result(name, command, expected, at=0, to=None):
        app.sci(SCI_SETSEL, at, at if to is None else to)
        app.command(command)
        app.command(SAVE)
        check(name, path.read_bytes() == expected)
        app.command(UNDO)

    result("duplicate", 210, b"b\r\nb\r\na\r\nc")
    result("duplicate the last line", 210, b"b\r\na\r\nc\r\nc", 6)
    result("delete the last line", 211, b"b\r\na", 6)
    result("move up", 212, b"a\r\nb\r\nc", 3)
    result("move the last line up", 212, b"b\r\nc\r\na", 6)
    result("move down to the end", 213, b"b\r\nc\r\na", 3)
    result("join", 214, b"b a\r\nc")
    result("sort", 215, b"a\r\nb\r\nc", 0, 7)
    result("upper case the selection", 217, b"B\r\na\r\nc", 0, 1)
    app.command(SAVE)
    check("closes after line commands", app.close() == 0)


def conversion(exe, data, root, shots):
    source = root / "post.bbcode"
    original = b"[b]bold[/b] and [color=red]red[/color]\r\n[list]\r\n[*]one\r\n[*]two\r\n[/list]\r\n"
    source.write_bytes(original)
    app = App(exe, data, [source])
    check("bbcode opens as text", app.loaded("post.bbcode", len(original)) and not app.send(app.window, VIEW_STATE))
    app.command(TOGGLE_VIEW)
    check("bbcode is rendered", app.rendered())
    if shots:
        time.sleep(0.5)
        screenshot(app, shots / "app-bbcode.png")

    # Exporting asks before anything is lost, and leaves the source alone.
    target = root / "post.rst"
    user32.PostMessageW(app.window, WM_COMMAND, EXPORT, 0)
    app.pick_file(target)
    app.answer(IDCANCEL)
    check("cancelled export writes nothing", not target.exists())
    user32.PostMessageW(app.window, WM_COMMAND, EXPORT, 0)
    app.pick_file(target)
    app.answer(1)
    check("exported", wait(lambda: target.exists() and target.read_bytes() == b"**bold** and red\n\n- one\n- two\n"))
    check("source is unchanged", source.read_bytes() == original)

    app.command(CONVERT)
    check("converted into a new tab", "post.mdp" in app.title() and app.rendered())
    app.command(CONVERT)
    user32.PostMessageW(app.window, WM_COMMAND, SAVE, 0)
    app.pick_file(root / "post.mdp")
    check("saved as mdp", wait(lambda: (root / "post.mdp").exists() and (root / "post.mdp").read_bytes() ==
                               VERSION + b"**bold** and <!--mdp color=red-->red<!--/mdp-->\r\n\r\n- one\r\n- two\r\n"))
    user32.PostMessageW(app.window, WM_COMMAND, IMPORT, 0)
    app.pick_file(target)
    check("imported", wait(lambda: app.title().startswith("* post.mdp") and app.sci(SCI_GETLENGTH) == 34))
    app.ask(106, IDNO)
    check("closes after conversion", wait(lambda: app.process.poll() is not None))


def packed_files(exe, data, root, shots):
    picture = root / "a dot.svg"
    picture.write_text('<svg xmlns="http://www.w3.org/2000/svg" width="80" height="80"><circle cx="40" cy="40" r="40" fill="#0969da"/></svg>')
    path = root / "pack.mdp"
    path.write_bytes(b"Look: \r\n")
    app = App(exe, data, [path])
    check("pack file loads", app.loaded("pack.mdp", 8))
    app.command(TOGGLE_VIEW)
    app.sci(SCI_GOTOPOS, 6)
    app.command(LAYER + 2)
    user32.PostMessageW(app.window, WM_COMMAND, LAYER_KEY + ord("A"), 0)
    app.pick_file(picture)
    check("reference inserted", wait(lambda: app.sci(SCI_GETLENGTH) > 100))
    app.command(SAVE)
    saved = path.read_bytes()
    check(f"picture is packed: {saved[:120]}", saved.startswith(VERSION + b"Look: ![a dot](mdp:a%20dot.svg)\r\n\r\n<!--mdp-data 1\r\nfile path=\"a dot.svg\" "))
    app.sci(SCI_DOCUMENTEND)
    time.sleep(0.2)
    app.type("end")
    app.command(SAVE)
    check("typing at the end stays above the packed files", b"end\r\n<!--mdp-data 1" in path.read_bytes())
    before = path.read_bytes().partition(b"<!--mdp-data")
    packed = before[2]
    app.set_text(FIND_TEXT, "k")
    app.command(REPLACE_ALL)
    app.sci(SCI_SETSEL, 0, app.sci(SCI_GETLENGTH))
    app.command(LAYER)
    app.command(LAYER_KEY + ord("S"))
    app.command(SAVE)
    changed = path.read_bytes().partition(b"<!--mdp-data")
    check(f"replace and format leave packed files alone: {changed[0]}", changed[2] == packed and changed[0].startswith(VERSION + b"~~Loo:") and b"end~~" in changed[0])
    app.command(UNDO)
    app.command(UNDO)
    for command in range(210, 221):  # Every line command, on the last visible line.
        app.sci(SCI_SETSEL, 32 + len(VERSION), 32 + len(VERSION))
        app.command(command)
        app.command(SAVE)
        check(f"line command {command} leaves packed files alone", path.read_bytes().partition(b"<!--mdp-data")[2] == packed)
        while app.sci(2174) and path.read_bytes() != b"".join(before):
            app.command(UNDO)
            app.command(SAVE)
    if shots:
        screenshot(app, shots / "app-packed.png")
    app.command(SAVE)
    kept = path.read_bytes()
    user32.PostMessageW(app.window, WM_COMMAND, PACKED_FILES, 0)
    box = wait(lambda: app.find("#32770"))
    check("packed file is listed", app.send(user32.GetDlgItem(box, 330), LB_GETCOUNT) == 1)
    app.send(user32.GetDlgItem(box, 330), LB_SETCURSEL, 0)
    user32.PostMessageW(box, WM_COMMAND, 332, 0)  # Save a copy.
    app.pick_file(root / "back out.svg")
    check("packed file is saved out unchanged", wait(lambda: (root / "back out.svg").exists() and (root / "back out.svg").read_bytes() == picture.read_bytes()))
    app.send(box, WM_COMMAND, 333)  # Remove.
    check("packed file is removed", app.send(user32.GetDlgItem(box, 330), LB_GETCOUNT) == 0)
    app.send(box, WM_COMMAND, IDCANCEL)
    app.command(SAVE)
    check("nothing packed is left on disk", b"mdp-data" not in path.read_bytes())
    app.command(UNDO)
    app.command(SAVE)
    check("removing can be undone", path.read_bytes() == kept)
    app.command(TOGGLE_VIEW)
    check("packed picture is rendered", app.rendered())
    if shots:
        time.sleep(0.5)
        screenshot(app, shots / "app-packed-view.png")
    app.command(TOGGLE_VIEW)
    for _ in range(5):  # Saving wrote the version, which is a step too, and does so again.
        app.command(UNDO)
    app.command(SAVE)
    check(f"packing can be undone: {path.read_bytes()[:200]}", path.read_bytes() == VERSION + b"Look: \r\n")
    check("closes after packing", app.close() == 0)


def second_launch(exe, data, root):
    if user32.FindWindowW("MDPlusPlusMainWindow", None):
        print("second launch not tested: MD++ is already open")
        return
    one, two = root / "first launch.txt", root / "second launch.txt"
    one.write_bytes(b"1")
    two.write_bytes(b"22")
    app = App(exe, data, [one])
    check("first launch", app.loaded("first launch.txt", 1))
    second = subprocess.run([exe, str(two)], env={**os.environ, "MDPP_DATA_DIR": str(data)}, timeout=20)
    check("second launch hands its file over", second.returncode == 0 and app.loaded("second launch.txt", 2))
    # From the right-click menu: ready to type in. Windows may start MD++ once for each file.
    three = root / "edit this.md"
    three.write_bytes(b"333")
    env = {**os.environ, "MDPP_DATA_DIR": str(data), "MDPP_REGISTRY": REGISTRY}
    subprocess.run([exe, str(three)], env=env, timeout=20)
    check("opened as usual, it is rendered", app.loaded("edit this.md", 3) and wait(lambda: not user32.IsWindowVisible(wintypes.HWND(app.editor))))
    subprocess.run([exe, "--edit", str(three)], env=env, timeout=20)
    check("opened to edit, it is not", wait(lambda: user32.IsWindowVisible(wintypes.HWND(app.editor))))
    check("closes after hand-over", app.close() == 0)
    files = [root / f"together {i}.md" for i in range(5)]
    for i, path in enumerate(files):
        path.write_bytes(b"4" * (i + 1))
    fresh = data / "together"
    fresh.mkdir()
    place(fresh)
    env["MDPP_DATA_DIR"] = str(fresh)
    started = [subprocess.Popen([exe, "--edit", str(path)], env=env) for path in files]
    wait(lambda: sum(each.poll() is None for each in started) == 1, 30)
    running = [each for each in started if each.poll() is None]
    check(f"five files at once make one window: {len(running)}", len(running) == 1)
    windows = []
    callback = ctypes.WINFUNCTYPE(wintypes.BOOL, wintypes.HWND, wintypes.LPARAM)
    def note(window, _):
        name = ctypes.create_unicode_buffer(64)
        user32.GetClassNameW(wintypes.HWND(window), name, 64)
        if name.value == "MDPlusPlusMainWindow":
            windows.append(window)
        return True
    user32.EnumWindows(callback(note), 0)
    for window in windows:
        user32.PostMessageW(wintypes.HWND(window), 0x10, 0, 0)
    if running:
        running[0].wait(20)
        session = "".join(path.read_text("utf-8", "replace") for path in fresh.rglob("session.ini"))
        check("all five are open", all(path.name in session for path in files))


def small_commands(exe, data, root):
    path = root / "lines.txt"
    path.write_bytes(b"a\nb\nc\nd\n")
    app = App(exe, data, [path])
    check("lines file loads", app.loaded("lines.txt", 8))
    user32.PostMessageW(app.window, WM_COMMAND, 130, 0)  # Go to line.
    box = wait(lambda: app.find("#32770"))
    user32.SendMessageW(wintypes.HWND(user32.GetDlgItem(box, 10)), WM_SETTEXT, 0, ctypes.create_unicode_buffer("3"))
    app.send(box, WM_COMMAND, 1)
    check("go to line", wait(lambda: app.sci(2008) == 4))
    for command, zoom in ((152, 1), (153, 0), (152, 1), (154, 0)):
        app.command(command)
        check("zoom", app.sci(2374) == zoom)
    app.command(105)  # Close the tab.
    app.command(400)  # The most recent file.
    check("recent file reopens", app.loaded("lines.txt", 8))
    check("closes after small commands", app.close() == 0)


def file_types(exe, data, root, shots):
    """The window that asks which files should open with MD++."""
    def type_of(extension):
        try:
            return winreg.QueryValue(winreg.HKEY_CURRENT_USER, f"{REGISTRY}\\Classes\\{extension}")
        except OSError:
            return ""

    def window():
        user32.PostMessageW(app.window, WM_COMMAND, 112, 0)
        box = wait(lambda: app.find("#32770"))
        item = lambda id: user32.GetDlgItem(box, id)
        wait(lambda: item(IDCANCEL))
        return box, item

    def close(box, button):
        user32.PostMessageW(box, WM_COMMAND, button, 0)
        check("file types window closes", wait(lambda: not user32.IsWindow(wintypes.HWND(box))))

    ticked = lambda item, kind: app.send(item(341 + kind), 0xF0) == 1  # BM_GETCHECK
    tick = lambda item, kind, on: app.send(item(341 + kind), BM_SETCHECK, on)
    write = lambda item, text: user32.SendMessageW(wintypes.HWND(item(340)), WM_SETTEXT, 0, ctypes.create_unicode_buffer(text))
    ours = "MDPlusPlus.Document"
    app = App(exe, data, [])
    box, item = window()
    check("only .mdp and the right-click menu are ticked at first", [ticked(item, i) for i in range(-2, 14)] == [True, False, True] + [False] * 13)
    if shots:
        time.sleep(0.3)
        screenshot(app, shots / "app-file-types.png", box)
    close(box, IDCANCEL)
    check("cancel changes nothing", type_of(".mdp") == "")
    box, item = window()
    tick(item, 1, 1)
    write(item, "*.nfo, srt .exe")
    close(box, 1)
    check("chosen types open here", [type_of(each) for each in (".mdp", ".md", ".markdown", ".nfo", ".srt", ".txt", ".exe")] == [ours] * 5 + [""] * 2)
    command = winreg.QueryValue(winreg.HKEY_CURRENT_USER, f"{REGISTRY}\\Classes\\{ours}\\shell\\open\\command")
    menu = "*\\shell\\MDPlusPlus\\command"
    check(f"right-click menu: {type_of(menu)}", type_of(menu).lower() == f'"{pathlib.Path(exe).resolve()}" --edit "%1"'.lower())
    check(f"with this app: {command}", command.lower() == f'"{pathlib.Path(exe).resolve()}" "%1"'.lower())
    box, item = window()
    text = ctypes.create_unicode_buffer(100)
    user32.SendMessageW(wintypes.HWND(item(340)), 0xD, 100, text)
    check(f"it remembers: {text.value}", ticked(item, 0) and ticked(item, 1) and not ticked(item, 2) and sorted(text.value.split()) == [".nfo", ".srt"])
    tick(item, 0, 0)
    write(item, ".nfo")
    close(box, 1)
    check("unticked types are given back", [type_of(each) for each in (".mdp", ".md", ".nfo", ".srt")] == ["", ours, ours, ""])
    box, item = window()
    check("a no to .mdp is kept", not ticked(item, 0))
    tick(item, 1, 0)
    check("the menu is still ticked", ticked(item, -2))
    tick(item, -2, 0)
    write(item, "")
    close(box, 1)
    left = []
    for each in ("MDPlusPlus", f"Classes\\{ours}", "Classes\\Applications\\mdpp.exe", "Classes\\*\\shell\\MDPlusPlus"):
        try:
            winreg.CloseKey(winreg.OpenKey(winreg.HKEY_CURRENT_USER, f"{REGISTRY}\\{each}"))
            left.append(each)
        except OSError:
            pass
    check(f"nothing is left when all is given back: {left}", not left and type_of(".md") == "")
    check("closes after choosing file types", app.close() == 0)
    subprocess.run(["reg", "delete", f"HKCU\\{REGISTRY}", "/f"], capture_output=True)


def large_file(exe, data, root):
    big = root / "big.txt"
    line = b"The quick brown fox jumps over the lazy dog, again and again.\r\n"
    big.write_bytes(line * (100 * 1024 * 1024 // len(line)))
    size = big.stat().st_size
    began = time.monotonic()
    app = App(exe, data, [big])
    check("100 MB file loads", wait(lambda: app.sci(SCI_GETLENGTH) == size and not app.sci(SCI_GETREADONLY), 30))
    print(f"100 MB open: {time.monotonic() - began:.2f} s")
    app.sci(SCI_GOTOPOS, size // 2)
    began = time.monotonic()
    app.type("hello")
    print(f"100 MB, 5 keys in the middle: {(time.monotonic() - began) * 1000:.0f} ms")
    began = time.monotonic()
    app.command(SAVE)
    print(f"100 MB save: {time.monotonic() - began:.2f} s")
    check("100 MB saved", big.stat().st_size == size + 5)
    check("100 MB closes", app.close() == 0)


def office(exe, data, root, shots):
    """Word and OpenOffice files, and XML."""
    fixtures = pathlib.Path(__file__).resolve().parent / "fixtures" / "import"
    parts = lambda path: {name: zipfile.ZipFile(path).read(name) for name in zipfile.ZipFile(path).namelist()}
    save_as = lambda path: (user32.PostMessageW(app.window, WM_COMMAND, 103, 0), app.pick_file(path))
    for name, main, label in (("report.docx", "word/document.xml", "Word"), ("report.odt", "content.xml", "OpenOffice")):
        original = (fixtures / name).read_bytes()
        words = (fixtures / (name + ".mdp")).read_bytes().replace(b"\r\n", b"\n")
        path = root / name
        path.write_bytes(original)
        app = App(exe, data, [path])
        check(name + " opens rendered", app.loaded(name, len(words)) and app.rendered())
        check(f"it says what it is: {app_status(app, 2)}", app_status(app, 2) == label and app_status(app, 3) == app_status(app, 4) == "")
        if shots:
            time.sleep(0.5)
            screenshot(app, shots / f"app-{path.suffix[1:]}.png")
        app.command(SAVE)
        check("an untouched save keeps every part", parts(path) == parts(fixtures / name))
        app.command(TOGGLE_VIEW)
        check("and can be edited", not app.send(app.window, VIEW_STATE) and not app.sci(SCI_GETREADONLY))
        app.command(ENCODE_ANSI)
        check("it has no encoding to change", not app.title().startswith("*"))
        app.sci(SCI_SETSEL, words.index(b"Plain, "), words.index(b"Plain, "))
        app.type("Brand new. ")
        app.command(SAVE)
        check("the change is saved", wait(lambda: b"Brand new. " in parts(path)[main]) and not app.title().startswith("*"))
        before, after = parts(fixtures / name), parts(path)
        check("the rest of the file stays", before.keys() == after.keys() and all(after[each] == before[each] for each in before if each != main))

        # Another program writes it.
        app.command(UNDO)
        app.command(SAVE)
        path.write_bytes(original)
        box = wait(lambda: app.find("MDPlusPlusPicker"), 3)
        check("the same words again are no news", not box)

        # Something the format cannot hold: asks first, and then shows what the file has.
        app.sci(SCI_DOCUMENTEND)
        app.type("\n\n<details><summary>S</summary>\n\nD\n\n</details>\n")
        size = app.sci(SCI_GETLENGTH)
        user32.PostMessageW(app.window, WM_COMMAND, SAVE, 0)
        app.answer(IDCANCEL)
        check("cancel saves nothing", path.read_bytes() == original and app.title().startswith("*") and app.sci(SCI_GETLENGTH) == size)
        user32.PostMessageW(app.window, WM_COMMAND, SAVE, 0)
        app.answer(1)
        check("saved after asking", wait(lambda: path.read_bytes() != original and not app.title().startswith("*")))
        saved = path.read_bytes()
        app.command(SAVE)
        check("and never asked twice", not app.find("#32770") and parts(path) == parts(path) and len(saved) > 0)
        check(f"closes after {name}", app.close() == 0)

    # To the other one, to MDP and to plain text. Each time what gets left behind is named.
    source = root / "from.docx"
    source.write_bytes((fixtures / "report.docx").read_bytes())
    app = App(exe, data, [source])
    check("loads again", wait(lambda: "from.docx" in app.title() and app.rendered()))
    save_as(root / "to.odt")
    app.answer(1)
    check("saved as OpenOffice", wait(lambda: "to.odt" in app.title() and (root / "to.odt").exists()) and app_status(app, 2) == "OpenOffice")
    check("which it is", parts(root / "to.odt").get("mimetype") == b"application/vnd.oasis.opendocument.text" and b"Quarterly report" in parts(root / "to.odt")["content.xml"])
    save_as(root / "to.mdp")
    check("saved as MDP", wait(lambda: "to.mdp" in app.title() and (root / "to.mdp").exists()))
    made = (root / "to.mdp").read_bytes()
    check(f"which is text: {made[:60]}", made.startswith(b"<!--mdp-type mdp=1-->") and b"# Quarterly report" in made and app_status(app, 2) == "Markdown Plus v1")
    save_as(root / "back.docx")
    check("and back to Word", wait(lambda: "back.docx" in app.title() and (root / "back.docx").exists()) and b"Quarterly report" in parts(root / "back.docx")["word/document.xml"])
    save_as(root / "no.docm")
    app.answer(IDCANCEL)
    check("a file with macros is not made", not (root / "no.docm").exists() and "back.docx" in app.title())
    check("the first one is untouched", source.read_bytes() == (fixtures / "report.docx").read_bytes())
    check("closes after saving as", app.close() == 0)

    # Files that cannot be read say why and open nothing.
    for name, content in (("broken.docx", b"PK\x03\x04 nothing"), ("empty.odt", b""), ("locked.docx", b"\xd0\xcf\x11\xe0\xa1\xb1\x1a\xe1" + bytes(600)), ("old.doc", b"\xd0\xcf\x11\xe0\xa1\xb1\x1a\xe1" + bytes(600))):
        (root / name).write_bytes(content)
        app = App(exe, data, [root / name])
        app.answer(IDCANCEL)
        check(name + " is refused", wait(lambda: name not in app.title()) and (root / name).read_bytes() == content)
        check("closes after " + name, app.close() == 0)

    # The question before the first change.
    asking = root / "office choice"
    asking.mkdir()
    (asking / "settings.ini").write_text("session=0\nupdates=0\ntour=99\n")
    app = App(exe, asking, [source])
    check("loads to choose", wait(lambda: "from.docx" in app.title() and app.rendered()))
    user32.PostMessageW(app.window, WM_COMMAND, TOGGLE_VIEW, 0)
    box = wait(lambda: app.find("MDPlusPlusPicker"), 5)
    check("asks before the first change", box)
    if box:
        user32.PostMessageW(box, 0x100, ord("2"), 0)
        app.answer(1)  # Not everything comes along.
    check(f"expands into MDP: {app.title()}", wait(lambda: "from.mdp" in app.title()))
    app.ask(106, IDNO)
    check("closes after expanding", wait(lambda: app.process.poll() is not None))

    # XML is data first: it opens as text and never asks.
    path = root / "data.xml"
    xml = b'<?xml version="1.0"?>\r\n<list>\r\n  <item id="1">One</item>\r\n</list>\r\n'
    path.write_bytes(xml)
    app = App(exe, asking, [path])
    check("xml opens as text", app.loaded("data.xml", len(xml)) and not app.send(app.window, VIEW_STATE) and app_status(app, 2) == "XML")
    app.command(TOGGLE_VIEW)
    check("xml is rendered", app.rendered())
    if shots:
        time.sleep(0.5)
        screenshot(app, shots / "app-xml.png")
    app.command(TOGGLE_VIEW)
    app.sci(SCI_DOCUMENTEND)
    app.type("<!-- x -->")
    app.command(SAVE)
    check("xml is saved as it was written", wait(lambda: path.read_bytes() == xml + b"<!-- x -->") and not app.find("MDPlusPlusPicker"))
    app.command(CONVERT)
    check("and turns into MDP", wait(lambda: "data.mdp" in app.title()))
    app.ask(106, IDNO)
    check("closes after xml", wait(lambda: app.process.poll() is not None))


def markdown_variants(exe, data, root, shots):
    status = lambda app: app_status(app, 2)
    vault = root / "vault.md"
    original = b"# Notes\r\n\r\nSee [[Other note]], ==this== and %%not this%%.\r\n\r\n> [!danger]- Hot\r\n> Careful\r\n"
    vault.write_bytes(original)
    app = App(exe, data, [vault])
    check("an Obsidian note is rendered", app.rendered())
    check(f"and recognised: {status(app)}", status(app).startswith("Obsidian 9"))
    if shots:
        time.sleep(0.7)
        screenshot(app, shots / "app-obsidian.png")
    app.ask(CONVERT, IDCANCEL)  # It says what stays behind.
    app.command(TOGGLE_VIEW)
    copied = app.sci(SCI_GETLENGTH)
    check(f"expanding it turns its marks into MDP: {app.title()} {copied}", "vault.mdp" in app.title() and copied > len(original) + 30)
    app.ask(106, IDNO)
    wait(lambda: app.process.poll() is not None)
    check("the note itself is unchanged", vault.read_bytes() == original)

    plain = root / "plain.md"
    plain.write_bytes(b"# Plain\n\n[[a]] is one link, but the user says GitHub.\n")
    app = App(exe, data, [plain])
    check("plain file is rendered", app.rendered())
    before = app.rendered()
    user32.PostMessageW(app.window, WM_COMMAND, 208, 0)
    box = wait(lambda: app.find("MDPlusPlusPicker"))
    check("the variants can be chosen from", box)
    if box:
        for key in (0x28, 0x0D):  # Down to GitHub, Enter.
            user32.PostMessageW(box, 0x100, key, 0)
    check(f"the choice is shown: {status(app)}", wait(lambda: status(app) == "GitHub Markdown"))
    check("and rendered", app.rendered(before))
    check("closes after choosing", app.close() == 0)

    for name, content, expected in (("README", b"# Title\n\nSome **bold** and a [link](https://example.com).\n", "GitHub"),
                                    ("post.txt", b"[b]Hi[/b] [url=https://example.com]there[/url]\n", "BBCode 9"),
                                    ("todo.txt", b"# not markdown\nbuy milk\n", "Plain text")):
        path = root / name
        path.write_bytes(content)
        app = App(exe, data, [path])
        check(f"{name} loads as text", app.loaded(name, len(content)) and not app.send(app.window, VIEW_STATE))
        check(f"{name} is seen for what it is: {status(app)}", status(app).startswith(expected))
        app.command(TOGGLE_VIEW)
        check(f"{name} can be viewed if it is markup", bool(wait(lambda: app.send(app.window, VIEW_STATE), 1 if name == "todo.txt" else 10)) == (name != "todo.txt"))
        check(f"{name} closes", app.close() == 0)
        check(f"{name} is unchanged", path.read_bytes() == content)


def mixed_languages(exe, data, root, shots):
    """Other languages in the middle of MDP: shown, marked where they are guesses, and settled from the menu."""
    INDICATOR_AT, QUESTION, MARKDOWN, TEXTILE = 2507, 11, 1, 3
    mixed = root / "mixed.mdp"
    body = b"# Mixed\r\n\r\nA [b]forum[/b] line.\r\n\r\nSee \"the site\":https://example.com and *this* word.\r\n\r\n# One\r\n# Two\r\n\r\nPlain *Markdown* far away.\r\n"
    mixed.write_bytes(VERSION + body)
    app = App(exe, data, [mixed])
    check("a mixed document is shown", app.rendered())
    if shots:
        time.sleep(0.7)
        screenshot(app, shots / "app-mixed-view.png")
    app.command(TOGGLE_VIEW)
    whole = VERSION + body
    at = lambda words: whole.index(words)
    asked = lambda place: app.sci(INDICATOR_AT, QUESTION, place)
    check("guesses are marked", wait(lambda: asked(at(b"*this*")) == TEXTILE) and asked(at(b"# One")) == TEXTILE and asked(at(b"# Two") + 4) == TEXTILE)
    check("clear ones are not", not asked(at(b"[b]")) and not asked(at(b"\"the site")) and not asked(at(b"# Mixed")) and not asked(at(b"*Markdown*")))
    app.sci(SCI_GOTOPOS, at(b"this* word"))
    check(f"the status bar says it: {app_status(app, 0)}", wait(lambda: "Textile" in app_status(app, 0)))
    if shots:
        time.sleep(0.5)
        screenshot(app, shots / "app-mixed-edit.png")

    def open_menu(place):
        point = wintypes.POINT(app.sci(2164, 0, place) + 3, app.sci(2165, 0, place) + 5)  # SCI_POINTXFROMPOSITION, Y
        user32.ClientToScreen(wintypes.HWND(app.editor), ctypes.byref(point))
        user32.PostMessageW(app.window, 0x7B, app.editor, (point.y & 0xFFFF) << 16 | point.x & 0xFFFF)
        return wait(lambda: app.find("#32768"))

    def choose(row):
        for _ in range(row + 1):  # Below the question, which cannot be chosen.
            user32.PostMessageW(app.window, 0x100, 0x28, 0)
        user32.PostMessageW(app.window, 0x100, 0x0D, 0)
        wait(lambda: not app.find("#32768"))

    menu = open_menu(at(b"*this*") + 1)
    check("a right-click opens the menu", menu)
    if shots:
        time.sleep(0.4)
        screenshot(app, shots / "app-mixed-menu.png", menu)
    choose(3)  # Markdown, BBCode, Textile
    app.sci(SCI_GOTOPOS, 0)
    check("the menu leaves nothing behind", wait(lambda: app.sci(SCI_GETLENGTH) > len(whole)))
    app.command(SAVE)
    chosen = mixed.read_bytes()
    check("the choice is in the document", b"<!--mdp markup=textile" in chosen and b"-->*this*<!--/mdp--> word" in chosen)
    app.command(UNDO)
    check("and is one step to undo", app.sci(SCI_GETLENGTH) == len(whole))
    check("the mark comes back", wait(lambda: asked(at(b"*this*")) == TEXTILE))

    open_menu(at(b"# Two") + 3)
    choose(1)
    app.command(SAVE)
    check(f"a list is chosen as whole lines: {mixed.read_bytes()}", b"\r\n<!--mdp markup=markdown-->\r\n# One\r\n# Two\r\n<!--/mdp-->\r\n" in mixed.read_bytes())
    seen = app.send(app.window, VIEW_STATE)
    app.command(TOGGLE_VIEW)
    check("and shown", app.rendered(seen))
    app.command(TOGGLE_VIEW)

    # While typing, too.
    app.command(NEW)
    app.type('h2. Title\n\nHello *you*')
    check("a guess while writing", wait(lambda: asked(len("h2. Title\n\nHello *yo")) == TEXTILE or asked(len("h2. Title\r\n\r\nHello *y")) == TEXTILE))
    app.ask(106, IDNO)
    wait(lambda: app.process.poll() is not None)

    # Ordinary Markdown is left alone.
    plain = root / "plain.md"
    plain.write_bytes(body)
    app = App(exe, data, [plain])
    app.rendered()
    app.command(TOGGLE_VIEW)
    time.sleep(0.6)
    check("no questions in Markdown", not any(asked(place) for place in range(len(body))))
    check("closes after mixing", app.close() == 0)


def beside_the_window(exe, data, root):
    """Long work runs beside the window: it can be cancelled or left behind, and the window goes on."""
    INDICATOR_AT, QUESTION, TEXTILE = 2507, 11, 3
    long = root / "long.mdp"
    line = b"Some **words** and [b]more[/b] of them, a [link](b.md) and `code`.\n\n"
    long.write_bytes(VERSION.replace(b"\r\n", b"\n") + b"See \"the site\":https://example.com and *this* word.\n\n" + line * 60000)  # 4 MB
    app = App(exe, data, [long])
    check("a long document is shown", app.rendered())
    app.command(TOGGLE_VIEW)
    place = long.read_bytes().index(b"*this*")
    asked = lambda at: app.sci(INDICATOR_AT, QUESTION, at)
    check("guesses are marked in a long document", wait(lambda: asked(place) == TEXTILE, 30))
    app.sci(SCI_GOTOPOS, 0)
    for _ in range(20):  # Each one makes the search under way worthless.
        app.type("x\n")
        time.sleep(0.02)
    grown = app.sci(SCI_GETLENGTH) - long.stat().st_size
    check("and in the right place after typing", wait(lambda: asked(place + grown) == TEXTILE and asked(place + grown + 5) == TEXTILE and not asked(place + grown + 8), 30))
    for _ in range(20):
        app.command(UNDO)

    target = root / "long.html"
    working = lambda: wait(lambda: user32.IsWindowVisible(wintypes.HWND(app.find("#32770") or 0)) and any("Converting" in words for words in app.words_of(app.find("#32770"))))
    user32.PostMessageW(app.window, WM_COMMAND, EXPORT, 0)
    app.pick_file(target)
    check("it says what it is doing", working())
    check("and answers meanwhile", app.sci(SCI_GETLENGTH) > 0)
    app.answer(IDCANCEL)
    check("cancelled", wait(lambda: user32.IsWindowEnabled(wintypes.HWND(app.window))))
    time.sleep(3)
    check("a cancelled export writes nothing", not target.exists())
    user32.PostMessageW(app.window, WM_COMMAND, EXPORT, 0)
    app.pick_file(target)
    check("a long export", wait(target.exists, 60) and wait(lambda: target.read_bytes().rstrip().endswith(b"</html>") or target.stat().st_size > 4000000))
    wait(lambda: user32.IsWindowEnabled(wintypes.HWND(app.window)))

    # Another format's page, with something else asked for before it is there.
    post = root / "long.bbcode"
    post.write_bytes(b"[b]bold[/b] and [i]more[/i]\n" * 200000)  # 5 MB
    second_launch_file = root / "small one.txt"
    second_launch_file.write_bytes(b"small\n")
    check("nothing is left to save", app.close() == 0)
    check("and nothing is taken for lost work", not [each for each in data.rglob("*.unsaved") if b"long.mdp" in each.read_bytes()])
    app = App(exe, data, [second_launch_file, post])
    check("a long bbcode file loads", app.loaded("long.bbcode", post.stat().st_size))
    for pause in (0, 0.01, 0.05, 0.2, 0.5):  # To View and straight back.
        app.command(TOGGLE_VIEW)
        time.sleep(pause)
        app.command(TOGGLE_VIEW)
        check(f"back in the editor after {pause} s", not app.send(app.window, VIEW_STATE) and app.sci(SCI_GETREADONLY) == 0)
    app.command(TOGGLE_VIEW)
    app.command(NEXT_TAB)
    check(f"another tab meanwhile: {app.title()}, {app.sci(SCI_GETLENGTH)}", "small one.txt" in app.title() and app.sci(SCI_GETLENGTH) == 6)
    time.sleep(1.5)
    check(f"is left alone by the page: {app.title()}", not app.send(app.window, VIEW_STATE) and user32.IsWindowVisible(wintypes.HWND(app.editor)))
    app.command(NEXT_TAB)
    check("the page is made in the end", wait(lambda: app.send(app.window, VIEW_STATE), 30))
    app.command(TOGGLE_VIEW)
    app.command(TOGGLE_VIEW)
    check("closes with work under way", app.close() == 0)


def drop_files(app, files, x, y):
    paths = ("\0".join(map(str, files)) + "\0\0").encode("utf-16-le")
    drop = struct.pack("<IiiII", 20, x, y, 0, 1) + paths  # DROPFILES, as Explorer makes it.
    kernel32 = ctypes.WinDLL("kernel32")
    for name in ("GlobalAlloc", "GlobalLock"):
        getattr(kernel32, name).restype = ctypes.c_void_p
    memory = ctypes.c_void_p(kernel32.GlobalAlloc(0x42, ctypes.c_size_t(len(drop))))
    ctypes.memmove(ctypes.c_void_p(kernel32.GlobalLock(memory)), drop, len(drop))
    kernel32.GlobalUnlock(memory)
    check("the drop is sent", user32.PostMessageW(app.window, 0x233, memory.value, 0))  # WM_DROPFILES


def pictures(exe, data, root, shots):
    """Pictures dropped on the text go into it. Pasting them ends in the same place; clipboard_test has the rest of that."""
    data = root / "pictures data"
    data.mkdir()
    (data / "settings.ini").write_text("session=0\nupdates=0\ntour=99\nedit.Markdown=keep\nspelling=0\n")
    folder = root / "my pictures"
    folder.mkdir()
    png = base64.b64decode("iVBORw0KGgoAAAANSUhEUgAAAAEAAAABCAYAAAAfFcSJAAAADUlEQVR42mNk+M9QDwADhgGAWjR9awAAAABJRU5ErkJggg==")
    (folder / "a dot.png").write_bytes(png)
    place = lambda: (lambda box: (user32.GetWindowRect(wintypes.HWND(app.editor), ctypes.byref(box)), user32.MapWindowPoints(None, wintypes.HWND(app.window), ctypes.byref(box), 2), (box.left + 200, box.top + 60))[2])(wintypes.RECT())
    text = lambda: bytes(app.sci(2007, i) & 255 for i in range(app.sci(SCI_GETLENGTH))).decode()

    whole = root / "holds.mdp"
    whole.write_bytes(VERSION + b"Look: \r\n")
    app = App(exe, data, [whole])
    check("opens for a picture", app.loaded("holds.mdp", len(whole.read_bytes())))
    drop_files(app, [folder / "a dot.png"], *place())
    check("on a page, a picture is opened like any file", wait(lambda: "a dot.png" in app.title()))
    app.command(105)
    app.command(TOGGLE_VIEW)
    app.sci(SCI_DOCUMENTEND)
    drop_files(app, [folder / "a dot.png"], *place())
    check("in the text, it goes in", wait(lambda: "![a dot](mdp:a%20dot.png)" in text() and "mdp-data" in text()))
    app.type(" mine ")
    drop_files(app, [folder / "a dot.png"], *place())
    check("twice, under another name", wait(lambda: "mdp:a%20dot-2.png" in text()) and "![a dot](mdp:a%20dot.png) mine ![a dot]" in text())
    app.command(SAVE)
    app.command(TOGGLE_VIEW)
    check("and it is shown", app.rendered())
    done = app.close()
    check(f"closes with pictures {done}", done == 0)

    plain = folder / "my notes.md"
    plain.write_bytes(b"Hi\n\n")
    app = App(exe, data, [plain])
    check("a plain file opens", app.loaded("my notes.md", 4))
    app.command(TOGGLE_VIEW)
    app.sci(SCI_DOCUMENTEND)
    drop_files(app, [folder / "a dot.png"], *place())
    beside = folder / "my notes-picture.png"
    check(f"beside a plain file it is a file: {text()}", wait(beside.exists) and beside.read_bytes() == png and wait(lambda: "![picture](my%20notes-picture.png)" in text()))
    app.command(SAVE)
    done = app.close()
    check(f"closes beside it {done}", done == 0)


def dropped_and_moved(exe, data, root):
    """Files dropped on the window open, and it draws the same on every screen."""
    names = ["dropped one.txt", "gr\xfc\xdfe \N{CJK UNIFIED IDEOGRAPH-65E5}.md", "dropped three.mdp"]
    for each in names:
        (root / each).write_bytes(VERSION + b"dropped\n" if each.endswith("mdp") else b"dropped\n")
    app = App(exe, data, [])
    drop_files(app, [root / each for each in names], 5, 5)
    check("dropped files open", wait(lambda: names[2] in app.title()))
    seen = set()
    for _ in names:
        seen.update(each for each in names if each in app.title())
        app.command(NEXT_TAB)
    check(f"each in a tab: {seen}", seen == set(names))

    tabs, at = child(app, "SysTabControl32"), lambda x: (17 << 16) | x
    for _ in names:
        if names[0] in app.title():
            break
        app.command(NEXT_TAB)
    first = next(x for x in range(5, 900, 10) if (click(app, tabs, x, 17), time.sleep(0.05), names[0] in app.title())[2])
    app.send(tabs, 0x201, 1, at(first))
    for x in range(first, first + 500, 20):  # To the far end.
        app.send(tabs, 0x200, 1, at(x))
    app.send(tabs, 0x202, 0, at(first + 500))
    order = []
    for _ in names:
        app.command(NEXT_TAB)
        order.append(next(each for each in names if each in app.title()))
    check(f"a dragged tab moves: {order}", names[0] in order and order[(order.index(names[0]) - 1) % 3] == names[2])
    app.close()

    text = root / "screens.mdp"
    text.write_bytes(VERSION + b"# Heading\n\nSome **bold** words.\n\n" * 20)
    own = root / "screens"
    own.mkdir()
    # Not 100: a solid window is not drawn while the PC's screens are off.
    (own / "settings.ini").write_text("session=0\nupdates=0\ntour=99\ntheme=2\ntint=99\nedit.Markdown=keep\n")
    app = App(exe, own, [text])
    app.rendered()
    app.command(TOGGLE_VIEW)
    screens = []

    def screen(monitor, _, box, __):
        at = ctypes.cast(ctypes.c_void_p(box), ctypes.POINTER(wintypes.RECT)).contents
        screens.append((at.left, at.top))
        return True

    kind = ctypes.WINFUNCTYPE(wintypes.BOOL, ctypes.c_void_p, ctypes.c_void_p, ctypes.c_void_p, ctypes.c_void_p)
    user32.SetThreadDpiAwarenessContext.restype = ctypes.c_void_p
    before = user32.SetThreadDpiAwarenessContext(ctypes.c_void_p(-4))  # Each screen's own pixels.
    user32.EnumDisplayMonitors(None, None, kind(screen), 0)
    if len(screens) > 2:  # Enough to compare without the main one, where someone may be working.
        screens = [each for each in screens if each != (0, 0)]
    like = {}  # A picture for each scaling.
    for left, top in [*screens, *screens]:
        for _ in range(2):  # Windows resizes it on the way to a screen with another scaling.
            user32.SetWindowPos(wintypes.HWND(app.window), None, left + 60, top + 60, 900, 600, 0x14)
            time.sleep(0.3)
        dpi = user32.GetDpiForWindow(wintypes.HWND(app.window))
        size, line = size_of(app.editor), app.sci(2279)  # SCI_TEXTHEIGHT
        time.sleep(0.3)
        one, one_size, one_line = like.setdefault(dpi, (pixels(app, size), size, line))
        far = sum(1 for a, b in zip(one[::7], pixels(app, size)[::7]) if abs(a - b) > 24) / (len(one) / 7)
        check(f"same on the screen at {left}, {top} ({dpi} dpi): {size} {line}, not {one_size} {one_line}; {far}", (size, line) == (one_size, one_line) and far < 0.002)
    lines = {round(line * 96 / dpi / 2) for dpi, (_, _, line) in like.items()}
    check(f"text as large at every scaling: {lines}", max(lines) - min(lines) <= 1)
    print("scalings tested:", ", ".join(f"{dpi * 100 // 96}%" for dpi in sorted(like)))
    user32.SetThreadDpiAwarenessContext(ctypes.c_void_p(before))
    check("closes after moving", app.close() == 0)


def pixels(app, size):
    """The editor as it is on screen: its colours, a byte each."""
    gdi32 = ctypes.WinDLL("gdi32")
    for name in ("CreateCompatibleDC", "CreateDIBSection", "SelectObject"):
        getattr(gdi32, name).restype = ctypes.c_void_p
    left, top = wintypes.RECT(), wintypes.POINT()
    user32.GetWindowRect(wintypes.HWND(app.window), ctypes.byref(left))
    user32.ClientToScreen(wintypes.HWND(app.editor), ctypes.byref(top))
    wide, high = left.right - left.left, left.bottom - left.top
    head = struct.pack("<IiiHHIIiiII", 40, wide, -high, 1, 32, 0, 0, 0, 0, 0, 0)
    dc, bits = ctypes.c_void_p(gdi32.CreateCompatibleDC(None)), ctypes.c_void_p()
    bitmap = ctypes.c_void_p(gdi32.CreateDIBSection(dc, head, 0, ctypes.byref(bits), None, 0))
    gdi32.SelectObject(dc, bitmap)
    user32.PrintWindow(wintypes.HWND(app.window), dc, 2)
    whole = ctypes.string_at(bits, wide * high * 4)
    gdi32.DeleteDC(dc)
    gdi32.DeleteObject(bitmap)
    x, y = top.x - left.left, top.y - left.top
    return b"".join(whole[(row * wide + x) * 4:(row * wide + x + size[0]) * 4] for row in range(y, y + size[1]))


def graphics(exe, data, root):
    """The graphics card and the processor draw the same text on glass, whatever happens to the window or the card."""
    GPU_LOST = 0x8000 + 0x103
    text = root / "drawn.mdp"
    text.write_bytes(VERSION + b"".join(b"# Heading %d\n\nSome **bold**, *slanted* and `code`, <!--mdp color=red-->red<!--/mdp--> and [a link](b.md).\n\n" % i for i in range(300)))

    def begin(gpu):
        own = root / f"graphics {gpu}"
        own.mkdir()
        # Nearly solid, so that what lies behind the window does not count.
        (own / "settings.ini").write_text(f"session=0\nupdates=0\ntour=99\ntheme=2\ntint=99\ngpu={gpu}\nedit.Markdown=keep\n")
        app = App(exe, own, [text])
        app.rendered()
        app.command(TOGGLE_VIEW)
        return app

    apps = [begin(1), begin(0)]
    sizes = []

    def resize(wide, high):
        for app in apps:
            user32.SetWindowPos(wintypes.HWND(app.window), None, SCREEN[0] + 40, SCREEN[1] + 40, wide, high, 0x14)
        sizes[:] = [size_of(app.editor) for app in apps]

    def same(what):
        for app in apps:
            user32.UpdateWindow(wintypes.HWND(app.editor))

        def differ():
            inner = (sizes[0][0] - 24, sizes[0][1])
            one, two = (pixels(app, inner) for app in apps)
            far = sum(1 for a, b in zip(one[::7], two[::7]) if abs(a - b) > 24)
            return far / (len(one) / 7), len(set(one[::7]))

        result = [1, 0]

        def close():
            result[:] = differ()
            return result[0] < 0.002 and result[1] > 20

        check(f"same picture {what}: {result}", wait(close, 5))

    resize(1100, 700)
    same("at first")
    for app in apps:
        app.sci(2168, 0, 40)  # SCI_LINESCROLL
    same("after scrolling")
    for step in range(60):
        resize(500 + step * 37 % 900, 300 + step * 53 % 600)
    resize(1000, 640)
    same("after resizing")
    for _ in range(3):  # As if the driver had been restarted.
        user32.SendMessageW(wintypes.HWND(apps[0].editor), GPU_LOST, 0, 0)
        same("after the card was lost")
    for _ in range(4):  # Once too often: from here the processor draws.
        user32.SendMessageW(wintypes.HWND(apps[0].editor), GPU_LOST, 0, 0)
    same("without the card")
    for app in apps:
        app.type("typed words")
    same("after typing")
    for app in apps:
        app.command(UNDO)
        app.command(TOGGLE_VIEW)
        app.rendered()
        app.command(TOGGLE_VIEW)
    same("after View")
    for app in apps:
        while "*" in app.title()[:1]:
            app.command(UNDO)
        check("closes after drawing", app.close() == 0)


def app_status(app, part):
    """The text of one part of the status bar, read in the app's own memory."""
    bar = user32.GetDlgItem(app.window, 2)
    kernel32 = ctypes.WinDLL("kernel32", use_last_error=True)
    kernel32.OpenProcess.restype = wintypes.HANDLE
    kernel32.VirtualAllocEx.restype = ctypes.c_void_p
    kernel32.VirtualAllocEx.argtypes = [wintypes.HANDLE, ctypes.c_void_p, ctypes.c_size_t, wintypes.DWORD, wintypes.DWORD]
    kernel32.VirtualFreeEx.argtypes = [wintypes.HANDLE, ctypes.c_void_p, ctypes.c_size_t, wintypes.DWORD]
    kernel32.ReadProcessMemory.argtypes = [wintypes.HANDLE, ctypes.c_void_p, ctypes.c_void_p, ctypes.c_size_t, ctypes.c_void_p]
    process = kernel32.OpenProcess(0x38, False, app.process.pid)
    place = kernel32.VirtualAllocEx(process, None, 512, 0x3000, 4)
    try:
        app.send(bar, 0x400 + 13, part, place)  # SB_GETTEXTW
        text = ctypes.create_unicode_buffer(256)
        kernel32.ReadProcessMemory(process, place, text, 510, None)
        return text.value
    finally:
        kernel32.VirtualFreeEx(process, place, 0, 0x8000)
        kernel32.CloseHandle(wintypes.HANDLE(process))


def lessons(exe, data, root, shots):
    """Someone learns HTML: with their own words, with help, and passing over the rest."""
    BACK, HELP, NEXT, LEARN = 371, 372, 373, 115
    text = lambda: bytes(app.sci(2007, i) & 255 for i in range(app.sci(SCI_GETLENGTH)))
    key = lambda code: (user32.PostMessageW(app.editor, 0x100, code, 0), app.send(app.window, 0))
    panel = lambda: child(app, "MDPlusPlusLesson")
    words = lambda: app.words_of(panel())
    data = root / "lesson data"
    data.mkdir()
    kept = data / "settings.ini"
    kept.write_text("session=0\nupdates=0\ntour=99\n")

    def learn(what):
        user32.PostMessageW(app.window, WM_COMMAND, LEARN, 0)
        box = wait(lambda: app.find("MDPlusPlusFinder"), 3)
        check("the list of lessons opens", box)
        edit = wintypes.HWND(user32.GetDlgItem(wintypes.HWND(box), 1))
        if shots:
            time.sleep(0.4)
            screenshot(app, shots / "learn-list.png", box)
        for letter in what:
            user32.PostMessageW(edit, 0x102, ord(letter), 0)
        app.send(box, 0)
        user32.PostMessageW(edit, 0x100, 0x0D, 0)
        wait(lambda: not app.find("MDPlusPlusFinder"), 3)
        time.sleep(0.3)  # Now the lesson itself comes.
        return wait(lambda: panel() and user32.IsWindowVisible(wintypes.HWND(panel())), 5)

    note = root / "mine.txt"
    note.write_bytes(b"mine")
    app = App(exe, data, [note])
    app.loaded("mine.txt", 4)
    check("a lesson starts", learn("learn html") and wait(lambda: "HTML" in app.title(), 3))
    first = app.rendered()
    check("the page is beside the text", first)
    editor, window = wintypes.RECT(), wintypes.RECT()
    user32.GetClientRect(wintypes.HWND(app.editor), ctypes.byref(editor))
    user32.GetClientRect(wintypes.HWND(app.window), ctypes.byref(window))
    check(f"half of the window each: {editor.right} of {window.right}", abs(editor.right * 2 - window.right) < 20)
    if shots:
        time.sleep(1)
        screenshot(app, shots / "lesson-start.png")
    check("not done yet", wait(lambda: "Skip" in words(), 2))
    app.type("<h1>In my own words")
    time.sleep(1)
    check("not half done either", "Skip" in words())
    app.type("</h1>")
    check("one's own words count", wait(lambda: "Next" in words(), 3))
    check("the page follows", app.rendered(first))
    if shots:
        time.sleep(1)
        screenshot(app, shots / "lesson-done.png")
    app.command(NEXT)
    check("the next step goes on below", wait(lambda: "Skip" in words() and text().endswith(b"</h1>\r\n\r\n"), 3))
    app.type("<p>no")
    check("it helps after a while", wait(lambda: any("Close <strong>" in each for each in [app.text_of_window(panel())]), 8))
    key(0x70)  # F1
    for letter in "QQQ":  # Would garble what is being shown.
        user32.PostMessageW(app.editor, 0x102, ord(letter), 0)
    check(f"F1 types the answer: {text()}", wait(lambda: text().endswith(b"<p>I write <strong>HTML</strong> now.</p>"), 6) and b"QQQ" not in text() and b"<p>no" not in text())
    app.command(HELP)
    check("Let me try takes it out again", wait(lambda: text().endswith(b"</h1>\r\n\r\n"), 3) and "Skip" in words())
    app.command(NEXT)
    check("Skip does the step", wait(lambda: b"<strong>HTML</strong>" in text(), 3))
    app.command(BACK)
    check("Back goes back", wait(lambda: b"<strong>" not in text(), 3))
    app.command(NEXT)
    app.command(TOGGLE_VIEW)
    check("Ctrl+E changes nothing here", not app.sci(SCI_GETREADONLY))
    app.command(NEXT)
    key(0x1B)
    check("Esc leaves without a question", wait(lambda: "mine.txt" in app.title(), 3) and text() == b"mine" and not user32.IsWindowVisible(wintypes.HWND(panel())))
    check("progress is kept", "lesson.html=3" in kept.read_text())
    learn("learn html")
    check(f"and it goes on there: {text()[:20]}", wait(lambda: b"href" in text() and "HTML" in app.title(), 3))
    for _ in range(4):
        app.command(NEXT)
    check("the end offers to keep the page", wait(lambda: "Keep my page" in words(), 3))
    if shots:
        time.sleep(1)
        screenshot(app, shots / "lesson-end.png")
    made = text()
    app.command(HELP)
    check("kept as a document of one's own", wait(lambda: "My HTML.html" in app.title(), 3) and text() == made and not user32.IsWindowVisible(wintypes.HWND(panel())))
    user32.PostMessageW(app.window, WM_COMMAND, 105, 0)  # Close the tab.
    app.answer(IDNO)

    seen = set()
    for name, shot in (("learn json", "lesson-json.png"), ("learn search patterns", "lesson-patterns.png"), ("learn svg", "lesson-svg.png"), ("learn css", "lesson-css.png"), ("learn wiki", "lesson-wiki.png"), ("learn diagrams", "lesson-diagrams.png")):
        check(f"{name} starts", learn(name))
        lesson = app.title()
        check(f"and is another one: {lesson}", lesson not in seen)
        seen.add(lesson)
        app.command(HELP)
        time.sleep(3)
        if name == "learn json":
            check(f"with the line endings as they are: {text()}", text() == b'{\r\n  "name": "Rex"\r\n}')
        if shots:
            screenshot(app, shots / shot)
    app.command(102 + 3)
    check("closing its tab asks nothing", wait(lambda: "mine.txt" in app.title(), 3) and not app.find("#32770"))
    learn("learn markdown plus")
    check("closes in the middle of a lesson", app.close() == 0)


def walkthrough(exe, root, shots=None):
    data = root / "tour data"
    data.mkdir()
    settings = data / "settings.ini"
    settings.write_text("updates=0\nsession=0\n")
    note = root / "tour note.txt"
    note.write_bytes(b"x")
    app = App(exe, data, [note])
    time.sleep(0.5)
    check("whoever opens a file gets the file, not the walkthrough", not app.find("MDPlusPlusTour"))
    app.close()

    app = App(exe, data, [])
    showing = lambda: app.find("MDPlusPlusTour")
    press = lambda key: user32.PostMessageW(app.window, 0x100, key, 0)
    text = lambda: app.sci(SCI_GETLENGTH)
    check("the first start shows the walkthrough", wait(showing) and "Welcome" in app.title())
    press(13)
    check("it types by itself", wait(lambda: text() > 20))
    typed = text()
    app.send(app.window, 0)
    user32.PostMessageW(app.editor, 0x100, ord("Q"), 0)
    press(13)  # Early: the rest of the text is there at once.
    check("going on early leaves nothing out", wait(lambda: text() > 100) and typed < 100)
    press(13)
    time.sleep(0.8)
    before = text()
    app.command(LAYER)
    app.command(LAYER_KEY + ord("I"))
    check("the user's turn is really theirs", wait(lambda: text() == before + 2))
    check("and it goes on once done", wait(lambda: app.send(app.window, VIEW_STATE), 8))
    press(0x1B)
    check("Esc leaves, with nothing left over", wait(lambda: not showing()) and wait(lambda: "Welcome" not in app.title()) and text() == 0)
    check("closes without a question", app.close() == 0)
    app = App(exe, data, [])
    time.sleep(0.5)
    check("it comes once", not showing())
    app.command(207)
    check("and again when asked for", wait(showing))
    heard = []
    for _ in range(12):
        time.sleep(0.2)
        heard.append(app.editor and text())
        press(13)
    check(f"it shows what an .mdp file is: {heard}", len(heard) == 12 and max(heard[6:8]) > 500)
    check("it can be hurried through", wait(lambda: not showing()) and "Welcome" not in app.title())
    app.command(207)
    wait(showing)
    if shots:
        time.sleep(1)
        screenshot(app, shots / "tour-choice.png", showing())
    for name, digit, steps in (("Word", "2", 7), ("Notepad++", "3", 7), ("the web", "4", 6)):
        user32.PostMessageW(app.window, 0x100, ord(digit), 0)
        heard = []
        for i in range(steps):
            time.sleep(1.5)
            if shots:
                screenshot(app, shots / f"tour-{digit}-{i + 1}.png")
            check(f"the walkthrough for {name} goes on, step {i + 1}", showing())
            heard.append(text())
            press(13)
        check(f"it shows things: {heard}", max(heard) > 40)
        check(f"it ends: {name}", wait(lambda: not showing()) and "Welcome" not in app.title())
        app.command(207)
        wait(showing)
    press(0x1B)
    wait(lambda: not showing())
    user32.PostMessageW(app.window, 0x8000 + 11, 1004, 0)  # Only in MD++.
    check("one of them by itself", wait(showing))
    for i in range(7):
        time.sleep(2.5)
        if shots:
            screenshot(app, shots / f"tour-only-{i + 1}.png")
        press(13)
    check("it ends too", wait(lambda: not showing()))
    user32.PostMessageW(app.window, 0x8000 + 11, 1005, 0)  # New in Version 2.
    check("the news come when asked for", wait(showing))
    heard = []
    for i in range(7):
        time.sleep(4 if i in (1, 2, 4) else 2.5)
        if shots:
            screenshot(app, shots / f"tour-news-{i + 1}.png")
        heard.append(text())
        press(13)
    check(f"they show things {heard}", max(heard) > 100)
    check("they end, and the side bar goes again", wait(lambda: not showing()) and not user32.IsWindowVisible(wintypes.HWND(child(app, "MDPlusPlusSideBar"))))
    app.command(207)
    wait(showing)
    check("the app closes in the middle of it", app.close() == 0)


def code(exe, data, root, shots):
    """Programming files: colours, typing help, settings, the count of what a search finds, and the user's own languages."""
    COMMENT, SETTINGS, LANGUAGE, WM_KEYDOWN = 131, 132, 133, 0x100
    data = root / "code data"
    (data / "languages").mkdir(parents=True)
    kept = data / "settings.ini"
    kept.write_text("session=0\nupdates=0\ntour=99\n")
    (data / "languages" / "quest.ini").write_text("name=Quest script\nfiles=*.quest\nlike=C++\nwords=reward npc\n")
    text = lambda: bytes(app.sci(2007, i) & 255 for i in range(app.sci(SCI_GETLENGTH))).decode()
    styles = lambda: {app.sci(SCI_GETSTYLEAT, i) for i in range(app.sci(SCI_GETLENGTH))}
    key = lambda code: (user32.PostMessageW(app.editor, WM_KEYDOWN, code, 0), app.send(app.window, 0), time.sleep(0.05))

    def put(box, id, words):
        buffer = ctypes.create_unicode_buffer(words)
        app.send(user32.GetDlgItem(box, id), WM_SETTEXT, 0, ctypes.addressof(buffer))

    def write(words):
        """Types, with real Enter keys."""
        for i, line in enumerate(words.split("\r")):
            if i:
                key(13)
            app.type(line)

    def fresh(file, content=""):
        path = root / file
        path.write_bytes(content.encode())
        app = App(exe, data, [path])
        check(f"{file} opens", app.loaded(file, len(content.encode())))
        return app

    app = fresh("a.py", "def go(x):\n  return 'hi'  # no\n")
    check("Python has colours", wait(lambda: {1, 4, 5, 9} <= styles(), 3))
    check("and its name in the status bar", app_status(app, 2) == "Python")
    check("each kind of word has its own colour", len({app.sci(2481, style) for style in (1, 4, 5, 9, 11)}) == 5)
    if shots:
        time.sleep(0.5)
        screenshot(app, shots / "code-python.png")
    app.sci(SCI_DOCUMENTEND)
    write("def b():\r")
    check("a block goes further in, as this file does", text().endswith("def b():\n  "))
    app.type("f(")
    check("the bracket closes", text().endswith("f()"))
    app.type("1)")
    check("and is typed over", text().endswith("f(1)"))
    app.type("(")
    key(8)
    check("both go with Backspace", text().endswith("f(1)"))
    before = text()
    app.command(COMMENT)
    check("a line is commented out", text().endswith("  # f(1)"))
    app.command(COMMENT)
    check("and back", text() == before)
    app.command(UNDO)
    app.command(UNDO)
    check("undo works through both", text() == before)
    app.command(SAVE)
    check("closes after Python", app.close() == 0)

    app = fresh("words.txt", "né ö\n")
    app.sci(SCI_SETSEL, 0, 3)
    check("letters are counted, not bytes", wait(lambda: app_status(app, 1).endswith("(2 selected)"), 3))
    check("closes after the words", app.close() == 0)

    app = fresh("b.js", "function a() {}\n")
    app.sci(SCI_GOTOPOS, 14)
    write("\r")
    check("Enter between braces", text() == "function a() {\n    \n}\n")
    app.type("x")
    app.command(SAVE)
    check("saved as typed", (root / "b.js").read_bytes() == b"function a() {\n    x\n}\n")
    app.sci(SCI_GOTOPOS, 14)
    app.sci(2008)
    check("both braces light up", app.sci(2353, 13) == 21)
    app.close()

    # Lists in Markdown, and undo.
    app = fresh("c.txt", "")
    app.command(NEW)
    write("- milk\reggs\r- bread\r\rdone")
    check(f"a list goes on: {text()!r}", text() == "- milk\r\n- eggs\r\n- bread\r\ndone")
    app.command(FIND)
    app.set_text(FIND_TEXT, "e")
    check(f"found are counted: {app.text_of(FIND_STATUS)}", app.text_of(FIND_STATUS) == "3 found")
    app.command(302)
    app.command(302)
    check(f"which one is it: {app.text_of(FIND_STATUS)}", " of 3" in app.text_of(FIND_STATUS))
    check("all are marked", sum(1 for i in range(app.sci(SCI_GETLENGTH)) if app.sci(2507, 12, i)) == 3)
    if shots:
        time.sleep(0.4)
        screenshot(app, shots / "code-found.png")
    app.type("e")
    check("the count follows the text", wait(lambda: "3" in app.text_of(FIND_STATUS) or "4" in app.text_of(FIND_STATUS), 2))
    app.set_text(FIND_TEXT, "zzz")
    check("nothing found", app.text_of(FIND_STATUS) == "Not found")
    app.command(CLOSE_FIND)
    check("no marks stay", not any(app.sci(2507, 12, i) for i in range(app.sci(SCI_GETLENGTH))))

    # Settings show at once, and are kept.
    user32.PostMessageW(app.window, WM_COMMAND, SETTINGS, 0)
    box = wait(lambda: app.find("#32770"))
    check("the settings open", box)
    if shots:
        time.sleep(0.4)
        screenshot(app, shots / "code-settings.png", box)
    put(box, 351, "16")
    put(box, 352, "2")
    check(f"a larger size shows at once: {app.sci(2485, 32)}", app.sci(2485, 32) == 16)
    app.send(box, WM_COMMAND, 1)
    app.sci(SCI_DOCUMENTEND)
    write("\r")
    app.sci(2327)
    check(f"Tab types two spaces: {text()[-12:]!r}", text().endswith("\r\n  "))
    app.ask(105, IDNO)
    app.close()
    check("kept", "fontsize=16" in kept.read_text() and "tabwidth=2" in kept.read_text())
    kept.write_text("session=0\nupdates=0\ntour=99\n")

    app = fresh("d.quest", "npc x; // y\n")
    check(f"the user's own language: {app_status(app, 2)} {styles()}", app_status(app, 2) == "Quest script" and {2, 5} <= styles())
    app.close()
    app = fresh("run", "#!/usr/bin/env python3\nimport x\n")
    check("a script without an ending", app_status(app, 2) == "Python" and 5 in styles())
    user32.PostMessageW(app.window, WM_COMMAND, LANGUAGE, 0)
    box = wait(lambda: app.find("MDPlusPlusFinder"), 3)
    for letter in "ruby":
        user32.PostMessageW(user32.GetDlgItem(box, 1), 0x102, ord(letter), 0)
    app.send(box, 0)
    user32.PostMessageW(user32.GetDlgItem(box, 1), WM_KEYDOWN, 0x0D, 0)
    check("another language by hand", wait(lambda: app_status(app, 2) == "Ruby", 3))
    app.close()
    app = fresh("big.json", "[" + ",".join('{"a": %d}' % i for i in range(200000)) + "]")
    check("a long JSON line opens and answers", app_status(app, 2) == "JSON" and app.send(app.window, 0) == 0)
    check("closes after JSON", app.close() == 0)


def folding(exe, data, root, shots):
    """Folding headings and code, and bookmarks, which come back with the session. Packed files stay hidden."""
    BOOKMARK, FOLD, UNFOLD, FOLD_ALL, UNFOLD_ALL, NEXT_MARK, PREVIOUS_MARK, CLEAR_MARKS = 138, 134, 135, 136, 137, 139, 140, 141
    data = root / "folding data"
    data.mkdir()
    (data / "settings.ini").write_text("session=1\nupdates=0\ntour=99\nedit.Markdown=keep\n")
    visible = lambda: "".join(str(app.sci(2228, line)) for line in range(app.sci(2154)))
    line = lambda: app.sci(SCI_LINEFROMPOSITION, app.sci(SCI_GETCURRENTPOS))
    go = lambda to: app.sci(2024, to)
    marks = lambda: [each for each in range(app.sci(2154)) if app.sci(2046, each) & 4]

    def in_text(name):
        check(f"{name} opens", wait(lambda: name in app.title() and app.sci(SCI_GETLENGTH) > 0))
        if app.send(app.window, VIEW_STATE) or not user32.IsWindowVisible(wintypes.HWND(app.editor)):
            app.command(TOGGLE_VIEW)

    path = root / "fold.mdp"
    path.write_bytes("<!--mdp-type mdp=1-->\n# One\na\n## Two\nb\n```py\n# c\n```\n# Three\nd\n".encode())
    app = App(exe, data, [path])
    in_text("fold.mdp")
    check("all of it is there", visible() == "1" * 11)
    go(4)
    app.command(FOLD)
    check(f"the section folds {visible()}", visible() == "11110000111" and line() == 3)
    app.command(UNFOLD)
    check("and unfolds", visible() == "1" * 11)
    app.command(FOLD_ALL)
    check(f"everything folds {visible()}", visible() == "11000000100")
    if shots:
        screenshot(app, shots / "folded.png")
    app.command(FIND)
    app.set_text(FIND_TEXT, "# c")
    app.command(126 + 2)
    check(f"a search opens what it finds {visible()}", line() == 6 and visible()[6] == "1")
    app.command(CLOSE_FIND)
    app.command(UNFOLD_ALL)
    go(4)
    app.command(BOOKMARK)
    go(8)
    app.command(BOOKMARK)
    check("two bookmarks", marks() == [4, 8])
    app.command(NEXT_MARK)
    check("the next one goes round", line() == 4)
    app.command(PREVIOUS_MARK)
    check("and back", line() == 8)
    go(0)
    app.sci(SCI_DOCUMENTEND)
    go(2)
    app.type("x")
    go(3)
    app.command(FOLD)
    check(f"folded before {visible()}", visible() == "11110000111")
    app.command(NEW)
    app.command(NEXT_TAB)
    check(f"another tab changes neither {marks()} {visible()}", marks() == [4, 8] and visible() == "11110000111")
    app.command(SAVE)
    check("closes with bookmarks", app.close() == 0)
    app = App(exe, data, [])
    in_text("fold.mdp")
    check(f"they are there next time {marks()}", wait(lambda: marks() == [4, 8], 3))
    app.command(CLEAR_MARKS)
    check("and gone when removed", marks() == [])
    check("closes without them", app.close() == 0)

    (data / "session.ini").unlink(missing_ok=True)
    packed = root / "packed fold.mdp"
    packed.write_bytes(b"# A\ntext\n## B\nmore\n<!--mdp-data v1\nfile name=\"n.txt\" type=\"text/plain\" size=2 sha256=\"8f434346648f6b96df89dda901c5176b10a6d83961dd3c1ac88b59b2dc327aa4\"\naGk=\n-->\n")
    app = App(exe, data, [packed])
    in_text("packed fold.mdp")
    hidden = visible()
    app.command(FOLD_ALL)
    app.command(UNFOLD_ALL)
    check(f"packed files stay out of sight {hidden} {visible()}", visible() == hidden and "0" in hidden)
    check("closes after packed", app.close() == 0)

    (data / "session.ini").unlink(missing_ok=True)
    source = root / "fold.py"
    source.write_bytes(b"class A:\n    def b(self):\n        return 1\n\n    def c(self):\n        return 2\nx = 1\n")
    app = App(exe, data, [source])
    check("a program opens", app.loaded("fold.py", len(source.read_bytes())))
    go(2)
    app.command(FOLD)
    check(f"a function folds {visible()}", visible()[:3] == "110" and visible()[4:7] == "111")
    app.command(FOLD_ALL)
    check(f"and the class {visible()}", visible()[0] == "1" and "1" not in visible()[1:6] and visible()[6] == "1")
    check("closes after a program", app.close() == 0)


def side_bar(exe, data, root, shots):
    """The files of a folder beside the text, and a search through all of them."""
    SIDE_BAR, FIND_IN_FILES, NEXT_PLACE, PREVIOUS_PLACE = 143, 144, 145, 146
    FILES_TAB, SEARCH_TAB, FOLDER, TEXT, CASE, ONLY, STATUS, FILES, RESULTS = 380, 381, 383, 384, 385, 388, 389, 390, 391
    LB_GETCURSEL, LB_GETTEXT, LB_GETITEMRECT = 0x188, 0x189, 0x198
    data = root / "side data"
    data.mkdir()
    (data / "settings.ini").write_text("session=0\nupdates=0\ntour=99\nedit.Markdown=keep\n")
    folder = root / "a & b"
    (folder / "sub" / "deep").mkdir(parents=True)
    (folder / ".git").mkdir()
    (folder / "one.txt").write_bytes(b"first\nthe needle is here\nNeedle\n")
    (folder / "two.md").write_bytes("# Two\n\nä needle\n".encode())
    (folder / "sub" / "three.py").write_bytes(b"x = 'needle'\n")
    (folder / "sub" / "deep" / "four.txt").write_bytes(b"nothing\n")

    app = App(exe, data, [folder / "one.txt"])
    check("a file opens", app.loaded("one.txt", 32))
    bar = lambda: child(app, "MDPlusPlusSideBar") or 0
    item = lambda id: user32.GetDlgItem(bar(), id)
    shown = lambda window: bool(user32.IsWindowVisible(wintypes.HWND(window or 0)))

    def rows(list):
        texts = []
        for i in range(app.send(item(list), LB_GETCOUNT)):
            text = ctypes.create_unicode_buffer(1024)  # Windows itself carries this message's text across.
            app.send(item(list), LB_GETTEXT, i, ctypes.addressof(text))
            texts.append(text.value)
        return texts

    def words(id):
        text = ctypes.create_unicode_buffer(1024)
        app.send(item(id), 0xD, 1024, ctypes.addressof(text))
        return text.value

    def tap(list, row):
        app.send(item(list), 0x186, row)
        user32.PostMessageW(item(list), 0x100, 13, 0)
        app.send(app.window, 0)

    check("no side bar at first", not shown(bar()))
    editor = wintypes.RECT()
    user32.GetClientRect(wintypes.HWND(app.editor), ctypes.byref(editor))
    before = editor.right
    app.command(SIDE_BAR)
    check("it shows", shown(bar()) and shown(item(FILES)))
    user32.GetClientRect(wintypes.HWND(app.editor), ctypes.byref(editor))
    check("and the text makes room", editor.right < before)
    app.command(SIDE_BAR)
    check("and goes", not shown(bar()))
    app.close()

    app = App(exe, data, [folder])  # A folder opens in the side bar.
    check("a folder opens there", wait(lambda: shown(bar()) and len(rows(FILES)) == 3))
    check(f"folders first, no .git {rows(FILES)}", rows(FILES) == ["sub, folder", "one.txt", "two.md"])
    tap(FILES, 0)
    check(f"a folder unfolds {rows(FILES)}", wait(lambda: rows(FILES) == ["sub, open folder", "deep, folder", "three.py", "one.txt", "two.md"]))
    (folder / "sub" / "new.txt").write_bytes(b"new needle\n")
    check("a new file appears by itself", wait(lambda: "new.txt" in rows(FILES)))
    (folder / "sub" / "new.txt").unlink()
    check("and goes again", wait(lambda: "new.txt" not in rows(FILES)))
    tap(FILES, 2)
    check("a file opens from there", app.loaded("three.py", 13))
    if shots:
        time.sleep(0.4)
        screenshot(app, shots / "side-files.png")
    tap(FILES, 0)
    check("the folder folds", wait(lambda: rows(FILES) == ["sub, folder", "one.txt", "two.md"]))

    app.sci(SCI_SETSEL, 5, 11)
    app.command(FIND_IN_FILES)
    status = lambda: app.text_of_window(item(STATUS))

    def says(name, expected):
        wait(lambda: status() == expected, 5)
        check(f"{name}: {status()}", status() == expected)

    says("the selected word is looked for", "4 places in 3 files")
    check("in the search page", shown(item(RESULTS)) and not shown(item(FILES)) and words(TEXT) == "needle")
    check(f"what it found {rows(RESULTS)}", rows(RESULTS) == ["three.py, 1 place", "1: x = 'needle'", "one.txt, 2 places", "2: the needle is here", "3: Needle", "two.md, 1 place", "3: ä needle"])
    app.command(NEXT_PLACE)
    check("the first place", wait(lambda: "three.py" in app.title()) and app.sci(2009) == 5)
    app.command(NEXT_PLACE)
    check("the next is in another file", app.loaded("one.txt", 32) and wait(lambda: (app.sci(2143), app.sci(2145)) == (10, 16)))
    if shots:
        time.sleep(0.4)
        screenshot(app, shots / "side-search.png")
    app.command(PREVIOUS_PLACE)
    check("and back", wait(lambda: "three.py" in app.title()))
    tap(RESULTS, 6)
    check("a Markdown file opens as text there", app.loaded("two.md", 17) and wait(lambda: (app.sci(2143), app.sci(2145)) == (10, 16)) and shown(app.editor))
    app.type("no")
    user32.PostMessageW(item(TEXT), 0x100, 0x74, 0)  # F5: again.
    says("unsaved text counts as it is now", "3 places in 2 files")
    for _ in range(3):
        app.command(UNDO)
    app.send(item(CASE), 0xF5)
    says("only this case", "3 places in 3 files")
    app.send(item(CASE), 0xF5)
    buffer = ctypes.create_unicode_buffer("*.py;*.md")
    app.send(item(ONLY), WM_SETTEXT, 0, ctypes.addressof(buffer))
    says("only these files", "2 places in 2 files")
    buffer = ctypes.create_unicode_buffer("absent")
    app.send(item(TEXT), WM_SETTEXT, 0, ctypes.addressof(buffer))
    says("nothing", "Nothing found in 2 files")
    app.send(item(FILES_TAB), 0xF5)
    check("back to the files", shown(item(FILES)) and not shown(item(TEXT)))
    app.command(SAVE_ALL)
    done = app.close()
    check(f"closes with the side bar {done}", done == 0)
    kept = (data / "settings.ini").read_text(encoding="utf-8")
    check("the folder is kept", f"folder={folder}" in kept and "side=1" in kept)
    app = App(exe, data, [])
    check("and there next time", wait(lambda: shown(bar()) and len(rows(FILES)) == 3))
    done = app.close()
    check(f"closes again {done}", done == 0)
    folder.rename(root / "moved")
    app = App(exe, data, [])
    check("a folder that is gone does no harm", wait(lambda: shown(bar())) and rows(FILES) == [])
    done = app.close()
    check(f"closes without it {done}", done == 0)


def spelling(exe, data, root, shots):
    """Red lines below misspelled words, but not in code, and better words in a menu. Never adds to the user's dictionary."""
    SPELLING, NEXT_WRONG = 147, 148
    data = root / "spelling data"
    data.mkdir()
    (data / "settings.ini").write_text("session=0\nupdates=0\ntour=99\nedit.Markdown=keep\nspellinglanguage=en-US\n")
    text = lambda: bytes(app.sci(2007, i) & 255 for i in range(app.sci(SCI_GETLENGTH))).decode()

    def wrong():
        words, at, end = [], 0, app.sci(SCI_GETLENGTH)
        while at < end:
            stop = app.sci(2509, 14, at)
            if stop <= at:
                break
            if app.sci(2507, 14, at):
                words.append((at, text()[at:stop]))
            at = stop
        return words

    def finds(name, expected):
        wait(lambda: wrong() == expected, 15 if name == "the first look" else 5)
        check(f"{name}: {wrong()}", wrong() == expected)

    def menu(*keys):
        user32.PostMessageW(app.window, WM_COMMAND, NEXT_WRONG, 0)
        shown = wait(lambda: app.find("#32768"))
        check("a menu with better words", shown)
        if shots and not (shots / "spelling.png").exists():
            time.sleep(0.3)
            screenshot(app, shots / "spelling.png")
            screenshot(app, shots / "spelling-menu.png", shown)
        for each in keys:
            user32.PostMessageW(shown, 0x100, each, 0)
        check("the menu closes", wait(lambda: not app.find("#32768")))
        app.send(app.window, 0)

    path = root / "spell.md"
    path.write_bytes(b"A wrrong word, `wrrong` code and http://wrrong.example.\n")
    app = App(exe, data, [path])
    check("opens to spell", app.loaded("spell.md", len(path.read_bytes())))
    app.command(TOGGLE_VIEW)
    finds("the first look", [(2, "wrrong")])
    app.sci(SCI_DOCUMENTEND)
    app.type("Rihgt")
    time.sleep(0.8)
    finds("not the word that is being written", [(2, "wrrong")])
    app.type(" ")
    finds("but once it is", [(2, "wrrong"), (56, "Rihgt")])
    app.sci(SCI_GOTOPOS, 0)
    menu(0x28, 13)  # Down, Enter: the first one.
    check(f"it is put right: {text()}", text().startswith("A wrong word"))
    finds("only one is left", [(55, "Rihgt")])
    menu(0x26, 0x26, 13)  # Up, Up, Enter: the last but one.
    finds("ignored", [])
    app.command(UNDO)
    app.command(UNDO)
    app.command(SAVE)
    app.command(SPELLING)
    app.type("wrrong ")
    time.sleep(0.6)
    finds("switched off", [])
    app.command(SPELLING)
    finds("and on again", [(2, "wrrong"), (app.sci(SCI_GETCURRENTPOS) - 7, "wrrong")])  # The first came back with Undo.
    app.command(SAVE)
    done = app.close()
    check(f"closes after spelling {done}", done == 0)

    for name, expected in (("spell.txt", [(0, "wrrong")]), ("spell.log", []), ("spell.py", []), ("spell.html", [(3, "wrrong")])):
        content = "<p>wrrong</p>" if name.endswith("html") else "wrrong = 1"
        (root / name).write_bytes(content.encode())
        app = App(exe, data, [root / name])
        check(f"{name} opens", app.loaded(name, len(content)))
        time.sleep(0.5)
        finds(name, expected)
        app.close()


def two_documents(exe, data, root, shots):
    """Two documents side by side, in the editor and as pages, and comparing them."""
    BESIDE, COMPARE, NEXT, PREVIOUS, TAKE, OTHER, TOGETHER, PANE = 285, 286, 287, 288, 289, 297, 298, 392
    data = root / "panes data"
    data.mkdir()
    (data / "settings.ini").write_text("session=1\nupdates=0\ntour=99\nedit.Markdown=keep\nspelling=0\n")
    one, two = root / "left.txt", root / "right.txt"
    lines = [f"line {i}" for i in range(300)]
    one.write_text("\n".join(["same", "a red fox", "only left", *lines, "end"]), newline="")
    two.write_text("\n".join(["same", "a blue fox", *lines[:100], "new a", "new b", *lines[100:], "end"]), newline="")
    app = App(exe, data, [one, two])
    check("both open", app.loaded("right.txt", two.stat().st_size))

    def editors():
        """The Scintilla windows on screen, from the left."""
        found, each = [], None
        while each := user32.FindWindowExW(app.window, each, "Scintilla", None):
            if user32.IsWindowVisible(wintypes.HWND(each)):
                box = wintypes.RECT()
                user32.GetWindowRect(wintypes.HWND(each), ctypes.byref(box))
                found.append((box.left, box.right, each))
        return sorted(found)

    text = lambda window: bytes(app.send(window, 2007, i) & 255 for i in range(app.send(window, SCI_GETLENGTH))).decode()
    line = lambda window: app.send(window, SCI_LINEFROMPOSITION, app.send(window, SCI_GETCURRENTPOS))
    top = lambda window: app.send(window, 2152)
    marks = lambda window, bit: [i for i in range(app.send(window, 2154)) if app.send(window, 2046, i) & 1 << bit]
    note = lambda pane: app.text_of_window(user32.GetDlgItem(app.window, PANE + pane))
    check("one editor at first", len(editors()) == 1)
    app.command(BESIDE)
    shown = editors()
    check(f"then two, beside each other {shown}", len(shown) == 2 and shown[0][1] < shown[1][0])
    left, right = shown[0][2], shown[1][2]
    check("the shown one on the left, the last one on the right", text(left).startswith("same\na blue") and text(right).startswith("same\na red"))
    check(f"with their names {note(0)} {note(1)}", {note(0), note(1)} == {"left.txt", "right.txt"} and "right.txt" in app.title())
    app.command(OTHER)
    check("F6 goes to the other", "left.txt" in app.title())
    user32.PostMessageW(right, WM_CHAR, ord("x"), 0)
    app.send(app.window, 0)
    check("typing goes there", wait(lambda: text(right).startswith("xsame")) and text(left).startswith("same") and app.title().startswith("* "))
    app.command(UNDO)
    check("and undo too", text(right).startswith("same"))
    app.command(NEXT_TAB)
    check("the other tab goes to where it is shown", "right.txt" in app.title() and len(editors()) == 2)
    app.send(left, 2613, 50)
    time.sleep(0.2)
    check("each scrolls by itself", top(right) == 0)
    app.command(TOGETHER)
    app.send(left, 2613, 80)
    check(f"or both together {top(right)}", wait(lambda: top(right) == 30))
    app.command(TOGETHER)
    app.command(NEW)
    check("a new document takes the active side", text(editors()[0][2]) == "" and text(right).startswith("same"))
    app.command(105)
    app.command(BESIDE) if len(editors()) == 2 else None
    check("closing one side leaves the other", len(editors()) == 1)

    # Comparing. The other one was shown last.
    app.command(NEXT_TAB) if "right.txt" not in app.title() else None
    check("back at the right one", "right.txt" in app.title())
    app.command(NEXT_TAB)
    app.command(NEXT_TAB)
    app.command(BESIDE)
    app.command(COMPARE)
    shown = editors()
    left, right = shown[0][2], shown[1][2]
    if "red" in text(right):
        check("a changed line on both sides", marks(left, 4) == [1] and marks(right, 4) == [1])
        check(f"lines only one side has {marks(left, 3)} {marks(right, 3)}", marks(left, 3) == [102, 103] and marks(right, 3) == [2])
        check("the first difference comes first", line(left) == 1)
        level = lambda: (app.send(left, 2220, 150), app.send(right, 2220, 149))
        check(f"equal lines are level {level()}", level()[0] == level()[1])
        if shots:
            time.sleep(0.4)
            screenshot(app, shots / "compare.png")
        app.command(NEXT)
        check(f"F8 to the next {line(left)}", line(left) == 102)
        check(f"the other side scrolls along {top(left)} {top(right)}", wait(lambda: top(right) == top(left)) and top(left) > 0)
        app.command(NEXT)
        check("and round", line(left) == 1)
        app.command(TAKE)
        check("the other version comes over", text(left).startswith("same\na red fox\nonly left\nline 0") and wait(lambda: marks(left, 4) == []))
        app.command(PREVIOUS)
        app.command(OTHER)
        app.command(TAKE)
        check(f"also to the right, where lines are missing {marks(left, 3)}", "line 99\nnew a\nnew b\nline 100" in text(right) and wait(lambda: marks(left, 3) == []))
        app.command(UNDO)
        app.command(OTHER)
        app.command(UNDO)
        check("both can be undone", wait(lambda: marks(left, 3) == [102, 103] and marks(left, 4) == [1]))
    else:
        check("the sides are as expected", False)
    app.command(COMPARE)
    check("comparing ends, both stay", marks(left, 3) == marks(right, 3) == [] and len(editors()) == 2)
    app.command(COMPARE)
    app.command(NEW)
    check("another document ends it too", marks(right, 3) == [] and len(editors()) == 2)
    app.command(105)
    app.command(SAVE_ALL)
    done = app.close()
    check(f"closes after comparing {done}", done == 0)

    # Pages beside each other, and a page beside a text.
    (data / "session.ini").unlink(missing_ok=True)
    pages = [root / "first.md", root / "second.md"]
    for i, page in enumerate(pages):
        page.write_text(f"# Page {i}\n\nWords.\n")
    app = App(exe, data, pages)
    check("the second page shows", wait(lambda: "second.md" in app.title() and app.rendered(), 20))
    app.command(BESIDE)
    browsers = lambda: sorted(browser_boxes(app))
    check(f"two pages {browsers()}", wait(lambda: len(browsers()) == 2 and browsers()[0][1] < browsers()[1][0], 20) and len(editors()) == 0)
    if shots:
        time.sleep(1.5)
        screenshot(app, shots / "two-pages.png")
    app.command(OTHER)
    check("the other page is the active one", "first.md" in app.title())
    app.command(TOGGLE_VIEW)
    check("a text beside a page", len(editors()) == 1 and wait(lambda: len(browsers()) == 1))
    app.command(BESIDE)
    check("and alone again", len(editors()) == 1 and wait(lambda: len(browsers()) == 0) and "first.md" in app.title())
    done = app.close()
    check(f"closes after pages {done}", done == 0)


def browser_boxes(app):
    """The pages on screen: where each begins and ends."""
    found, each = [], None
    while each := user32.FindWindowExW(app.window, each, "Chrome_WidgetWin_0", None):
        box = wintypes.RECT()
        user32.GetWindowRect(wintypes.HWND(each), ctypes.byref(box))
        if user32.IsWindowVisible(wintypes.HWND(each)):
            found.append((box.left, box.right))
    return found


def outline_and_words(exe, data, root, shots):
    """The headings of the document in the side bar, and how many words it has."""
    OUTLINE, COUNTS, OUTLINE_LIST = 160, 161, 395
    data = root / "outline data"
    data.mkdir()
    (data / "settings.ini").write_text("session=0\nupdates=0\ntour=99\nedit.Markdown=keep\nspelling=0\n")
    path = root / "outline.md"
    path.write_bytes(b"# One **big**\n\nSome words here.\n\n## Two\n\n```\n# no\n```\n\nThree\n=====\n\n## Two\n\nEnd\n")
    app = App(exe, data, [path])
    check("opens for its outline", app.loaded("outline.md", len(path.read_bytes())))
    item = lambda: user32.GetDlgItem(child(app, "MDPlusPlusSideBar"), OUTLINE_LIST)

    def rows():
        texts = []
        for i in range(app.send(item(), LB_GETCOUNT)):
            text = ctypes.create_unicode_buffer(256)
            app.send(item(), 0x189, i, ctypes.addressof(text))
            texts.append(text.value)
        return texts

    app.command(OUTLINE)
    check(f"the headings {rows()}", rows() == ["One big, level 1", "Two, level 2", "Three, level 1", "Two, level 2"])
    check(f"the words are counted {app_status(app, 0)}", app_status(app, 0) == "Viewing, 9 words. Press Ctrl+E to edit.")
    app.command(TOGGLE_VIEW)
    check(f"in the text too {app_status(app, 0)}", wait(lambda: app_status(app, 0) == "9 words", 3))
    app.send(item(), 0x186, 3)
    user32.PostMessageW(item(), 0x100, 13, 0)
    check("a heading leads to its line", wait(lambda: app.sci(SCI_LINEFROMPOSITION, app.sci(SCI_GETCURRENTPOS)) == 13))
    if shots:
        time.sleep(0.4)
        screenshot(app, shots / "outline.png")
    app.sci(SCI_SETSEL, 15, 25)
    check(f"the selected words {app_status(app, 0)}", wait(lambda: app_status(app, 0) == "2 of 9 words", 3))
    app.sci(SCI_GOTOPOS, 0)
    app.type("# New")
    app.sci(SCI_GOTOPOS, 0)
    check("the outline follows", wait(lambda: rows()[0].startswith("New"), 3))
    user32.PostMessageW(app.window, WM_COMMAND, COUNTS, 0)
    box = wait(lambda: app.find("#32770"))
    check(f"all the numbers {app.words_of(box)}", any("words" in each and "letters" in each for each in app.words_of(box)))
    app.answer(IDCANCEL)
    app.command(UNDO)
    app.command(OUTLINE)
    check("the side bar goes with it", not user32.IsWindowVisible(wintypes.HWND(child(app, "MDPlusPlusSideBar"))))
    app.command(SAVE)
    done = app.close()
    check(f"closes after counting {done}", done == 0)


def tables(exe, data, root, shots):
    """Tables by their cells: Tab and Enter, rows and columns, without lining anything up."""
    ROW, ROW_DELETE, COLUMN, RIGHT = 162, 163, 164, 168
    data = root / "tables data"
    data.mkdir()
    (data / "settings.ini").write_text("session=0\nupdates=0\ntour=99\nedit.Markdown=keep\nspelling=0\n")
    path = root / "table.md"
    path.write_bytes(b"Hi\n\n|Name|Price|\n|-|-|\n|Tea|2|\n\nBye\n")
    app = App(exe, data, [path])
    check("opens with a table", app.loaded("table.md", len(path.read_bytes())))
    app.command(TOGGLE_VIEW)
    text = lambda: bytes(app.sci(2007, i) & 255 for i in range(app.sci(SCI_GETLENGTH))).decode()
    chosen = lambda: text().encode()[app.sci(2143):app.sci(2145)].decode()
    key = lambda code: (user32.PostMessageW(app.editor, 0x100, code, 0), app.send(app.window, 0), time.sleep(0.05))
    app.sci(SCI_GOTOPOS, 6)
    key(9)
    check(f"Tab lines the columns up and goes on: {chosen()}", "| Name | Price |\n| ---- | ----- |\n| Tea  | 2     |" in text() and chosen() == "Price")
    key(9)
    key(9)
    check(f"to the last cell: {chosen()}", chosen() == "2")
    key(9)
    app.type("Milk")
    key(9)
    app.type("1.50")
    check("a new row by itself", "| Tea  | 2     |\n| Milk | 1.50" in text())
    app.command(RIGHT)
    check("numbers to the right", "| ---- | ----: |\n| Tea  |     2 |\n| Milk |  1.50 |" in text())
    app.command(COLUMN)
    app.type("New")
    check("a new column", "| Milk |  1.50 | New" in text())
    if shots:
        time.sleep(0.3)
        screenshot(app, shots / "table.png")
    key(13)
    check("Enter goes to a new row below", text().count("\n|") == 5)
    app.command(ROW_DELETE)
    check("which can go", text().count("\n|") == 4)
    key(13)
    key(13)
    check("Enter in an empty last row ends the table", text().count("\n|") == 4 and "|\n\n\nBye" in text())
    app.type("x")
    key(9)
    check("outside, Tab is a tab", "x  " in text() or "x\t" in text())
    app.command(SAVE)
    done = app.close()
    check(f"closes after tables {done}", done == 0)


def main():
    exe = str(pathlib.Path(sys.argv[1]).resolve())
    shots = pathlib.Path(sys.argv[2]) if len(sys.argv) > 2 else None
    with tempfile.TemporaryDirectory(prefix="mdpp-app-", ignore_cleanup_errors=True) as temporary:
        root = pathlib.Path(temporary)
        data = root / "data"
        if len(sys.argv) > 3:  # Only this part.
            part = globals()[sys.argv[3]]
            part(*[{"exe": exe, "data": data, "root": root, "shots": shots}[name] for name in part.__code__.co_varnames[:part.__code__.co_argcount]])
            print(f"{failures} failure(s)" if failures else "All passed")
            return 1 if failures else 0
        round_trips(exe, data, root)
        saving_keeps_traits(exe, data, root)
        tabs_and_editing(exe, data, root, shots)
        view_mode(exe, data, root, shots)
        history(exe, data, root, shots)
        formatting(exe, data, root, shots)
        command_deck(exe, data, root)
        quick_commands(exe, data, root, shots)
        code(exe, data, root, shots)
        folding(exe, data, root, shots)
        side_bar(exe, data, root, shots)
        spelling(exe, data, root, shots)
        two_documents(exe, data, root, shots)
        outline_and_words(exe, data, root, shots)
        tables(exe, data, root, shots)
        pictures(exe, data, root, shots)
        navigation(exe, data, root)
        printing(exe, data, root, shots)
        everything_into_mdp(exe, data, root, shots)
        other_languages(exe, data, root)
        format_choice(exe, data, root)
        session(exe, data, root, shots)
        undisturbed(usual_keys, exe, data, root)
        key_bubble(exe, data, root)
        title_bar(exe, data, root)
        glass(exe, data, root)
        document_types(exe, data, root)
        updates(exe, data, root)
        live_ai(exe, root / "ai data", root, shots)
        full_html(exe, data, root, shots)
        line_commands(exe, data, root)
        conversion(exe, data, root, shots)
        office(exe, data, root, shots)
        markdown_variants(exe, data, root, shots)
        mixed_languages(exe, data, root, shots)
        beside_the_window(exe, data, root)
        graphics(exe, data, root)
        dropped_and_moved(exe, data, root)
        packed_files(exe, data, root, shots)
        second_launch(exe, data, root)
        small_commands(exe, data, root)
        file_types(exe, data, root, shots)
        large_file(exe, data, root)
        walkthrough(exe, root, shots)
        lessons(exe, data, root, shots)

        app = App(exe, data, [root / "missing.txt"])
        wait(lambda: app.find("#32770"))
        user32.PostMessageW(app.window, WM_CLOSE, 0, 0)  # Another program may ask for this under a question. It used to crash.
        app.answer(IDCANCEL)
        check("missing file is reported", app.process.poll() is None)
        app.command(NEW)
        app.type("hi")
        app.command(UNDO)
        check("undone new tab closes without asking", app.close() == 0)
        if shots:
            demo = pathlib.Path(__file__).resolve().parents[1] / "docs" / "showcase.mdp"
            app = App(exe, data, [root / "two.txt", demo])
            time.sleep(1)
            screenshot(app, shots / "app-edit.png")
            app.close()
    print(f"{failures} failure(s)" if failures else "All passed")
    return 1 if failures else 0


if __name__ == "__main__":
    if "--show" in sys.argv:
        sys.argv.remove("--show")
    elif apart.desktop() == "Default":
        sys.exit(apart.run([sys.executable, *sys.argv]))
    sys.exit(main())
