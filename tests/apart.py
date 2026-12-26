"""Runs a command, and all it starts, on a hidden desktop of its own, so that whoever is using this PC notices nothing.

Usage: apart.py command [arguments]

Its windows are real, but cannot be seen, take the focus or get the user's keys. It gives way to other
programs, uses half of the processors, and ends when this script does. The clipboard is still the user's
own: never run anything here that copies.
"""
import ctypes
import os
import subprocess
import sys
from ctypes import wintypes

user32 = ctypes.WinDLL("user32", use_last_error=True)
kernel32 = ctypes.WinDLL("kernel32", use_last_error=True)

GENERIC_ALL, UOI_NAME = 0x10000000, 2
CREATE_SUSPENDED, CREATE_NO_WINDOW, BELOW_NORMAL = 0x4, 0x08000000, 0x4000
LIMIT_AFFINITY, LIMIT_PRIORITY, LIMIT_KILL_ON_CLOSE = 0x10, 0x20, 0x2000
EXTENDED_LIMITS = 9


class Startup(ctypes.Structure):
    _fields_ = [("size", wintypes.DWORD), ("reserved", wintypes.LPWSTR), ("desktop", wintypes.LPWSTR), ("title", wintypes.LPWSTR),
                ("x", wintypes.DWORD), ("y", wintypes.DWORD), ("wide", wintypes.DWORD), ("high", wintypes.DWORD),
                ("columns", wintypes.DWORD), ("rows", wintypes.DWORD), ("fill", wintypes.DWORD), ("flags", wintypes.DWORD),
                ("show", wintypes.WORD), ("more", wintypes.WORD), ("reserved2", ctypes.c_void_p),
                ("input", wintypes.HANDLE), ("output", wintypes.HANDLE), ("error", wintypes.HANDLE)]


class Process(ctypes.Structure):
    _fields_ = [("process", wintypes.HANDLE), ("thread", wintypes.HANDLE), ("id", wintypes.DWORD), ("thread_id", wintypes.DWORD)]


class Limits(ctypes.Structure):
    _fields_ = [("process_time", ctypes.c_int64), ("job_time", ctypes.c_int64), ("flags", wintypes.DWORD),
                ("least", ctypes.c_size_t), ("most", ctypes.c_size_t), ("processes", wintypes.DWORD),
                ("affinity", ctypes.c_size_t), ("priority", wintypes.DWORD), ("scheduling", wintypes.DWORD),
                ("counters", ctypes.c_uint64 * 6), ("memory", ctypes.c_size_t * 4)]


user32.CreateDesktopW.restype = wintypes.HANDLE
user32.CreateDesktopW.argtypes = [wintypes.LPCWSTR, ctypes.c_void_p, ctypes.c_void_p, wintypes.DWORD, wintypes.DWORD, ctypes.c_void_p]
user32.GetThreadDesktop.restype = wintypes.HANDLE
user32.GetUserObjectInformationW.argtypes = [wintypes.HANDLE, ctypes.c_int, ctypes.c_void_p, wintypes.DWORD, ctypes.c_void_p]
kernel32.CreateJobObjectW.restype = wintypes.HANDLE
kernel32.CreateJobObjectW.argtypes = [ctypes.c_void_p, wintypes.LPCWSTR]
kernel32.SetInformationJobObject.argtypes = [wintypes.HANDLE, ctypes.c_int, ctypes.c_void_p, wintypes.DWORD]
kernel32.AssignProcessToJobObject.argtypes = [wintypes.HANDLE, wintypes.HANDLE]
kernel32.CreateProcessW.argtypes = [wintypes.LPCWSTR, wintypes.LPWSTR, ctypes.c_void_p, ctypes.c_void_p, wintypes.BOOL, wintypes.DWORD,
                                    ctypes.c_void_p, wintypes.LPCWSTR, ctypes.POINTER(Startup), ctypes.POINTER(Process)]
kernel32.ResumeThread.argtypes = [wintypes.HANDLE]
kernel32.TerminateProcess.argtypes = [wintypes.HANDLE, wintypes.UINT]
kernel32.WaitForSingleObject.argtypes = [wintypes.HANDLE, wintypes.DWORD]
kernel32.GetExitCodeProcess.argtypes = [wintypes.HANDLE, ctypes.POINTER(wintypes.DWORD)]
kernel32.GetStdHandle.restype = wintypes.HANDLE
kernel32.SetHandleInformation.argtypes = [wintypes.HANDLE, wintypes.DWORD, wintypes.DWORD]


def need(value):
    """Nothing may run where the user would see it, so whatever fails here ends the run."""
    if not value:
        raise ctypes.WinError(ctypes.get_last_error())
    return value


def desktop():
    """The name of the desktop this runs on. The user's is "Default"."""
    name = ctypes.create_unicode_buffer(256)
    need(user32.GetUserObjectInformationW(user32.GetThreadDesktop(kernel32.GetCurrentThreadId()), UOI_NAME, name, ctypes.sizeof(name), None))
    return name.value


def run(command):
    """Runs the command apart and returns its exit code."""
    name = f"MDPP tests {os.getpid()}"
    need(user32.CreateDesktopW(name, None, None, 0, GENERIC_ALL, None))  # Goes with this process.
    job = need(kernel32.CreateJobObjectW(None, None))
    half = max(1, (os.cpu_count() or 2) // 2)
    limits = Limits(flags=LIMIT_AFFINITY | LIMIT_PRIORITY | LIMIT_KILL_ON_CLOSE, affinity=(1 << half) - 1, priority=BELOW_NORMAL)
    need(kernel32.SetInformationJobObject(job, EXTENDED_LIMITS, ctypes.byref(limits), ctypes.sizeof(limits)))
    # No limits on the clipboard here: Edge sets such limits on itself, Windows allows no second ones, and nothing is rendered.

    start = Startup(size=ctypes.sizeof(Startup), desktop=f"WinSta0\\{name}", flags=0x100)  # 0x100: with these handles.
    for field, which in (("input", -10), ("output", -11), ("error", -12)):
        handle = kernel32.GetStdHandle(which)
        if handle:
            kernel32.SetHandleInformation(handle, 1, 1)
        setattr(start, field, handle)
    made = Process()
    program = os.path.abspath(command[0]) if os.path.exists(command[0]) else command[0]
    line = ctypes.create_unicode_buffer(subprocess.list2cmdline([program, *command[1:]]))
    need(kernel32.CreateProcessW(None, line, None, None, True, CREATE_SUSPENDED | CREATE_NO_WINDOW, None, None, ctypes.byref(start), ctypes.byref(made)))
    if not kernel32.AssignProcessToJobObject(job, made.process):
        error = ctypes.get_last_error()
        kernel32.TerminateProcess(made.process, 1)
        raise ctypes.WinError(error)
    kernel32.ResumeThread(made.thread)
    while kernel32.WaitForSingleObject(made.process, 200):  # In short waits, so that Ctrl+C works.
        pass
    code = wintypes.DWORD()
    kernel32.GetExitCodeProcess(made.process, ctypes.byref(code))
    return code.value


if __name__ == "__main__":
    if len(sys.argv) < 2:
        sys.exit(__doc__)
    sys.exit(run(sys.argv[1:]))
