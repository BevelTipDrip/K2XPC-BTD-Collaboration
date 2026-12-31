"""Gives one thread of the running game a processor core of its own, from outside: all its other threads are kept off both halves of that core. To see what sharing a core costs, without a change in the game.

    py -3.14 kb/tools/k2xpin.py [--thread "gpu queue"] [--core 5] [--seconds 300] [--turns S]

It waits for a K2XPC.exe that starts after it, looks for new threads once a second, and ends with the game. --turns S: S seconds with, S seconds without, and so on; when it changed stands in the output (QueryPerformanceCounter in ns, the game's clock).
Only the game that starts after this script; an older one is left alone. Written 2026-12-31 (drawing-thread). Windows only.
"""
import argparse
import ctypes as C
import ctypes.wintypes as W
import subprocess
import time

k = C.WinDLL('kernel32', use_last_error=True)
k.OpenThread.restype = W.HANDLE
k.SetThreadAffinityMask.argtypes, k.SetThreadAffinityMask.restype = [W.HANDLE, C.c_size_t], C.c_size_t
k.GetThreadDescription.argtypes = [W.HANDLE, C.POINTER(C.c_wchar_p)]
k.CreateToolhelp32Snapshot.restype = W.HANDLE
k.CloseHandle.argtypes = [W.HANDLE]
k.LocalFree.argtypes = [C.c_void_p]


class Entry(C.Structure):
    _fields_ = [('size', W.DWORD), ('usage', W.DWORD), ('id', W.DWORD), ('owner', W.DWORD), ('base', W.LONG), ('delta', W.LONG), ('flags', W.DWORD)]


def games():
    out = subprocess.run(['tasklist', '/FI', 'IMAGENAME eq K2XPC.exe', '/NH', '/FO', 'CSV'], capture_output=True, text=True).stdout
    return {int(l.split('","')[1]) for l in out.splitlines() if l.startswith('"K2XPC')}


def threads(pid):
    snap, e = k.CreateToolhelp32Snapshot(4, 0), Entry()
    e.size = C.sizeof(e)
    ok = k.Thread32First(W.HANDLE(snap), C.byref(e))
    while ok:
        if e.owner == pid:
            yield e.id
        ok = k.Thread32Next(W.HANDLE(snap), C.byref(e))
    k.CloseHandle(snap)


def place(pid, name, core, on, cpus):
    all_, own = (1 << cpus) - 1, 3 << core * 2
    found = other = 0
    for t in threads(pid):
        h = k.OpenThread(0x0060 | 0x0800, False, t)            # set and query information; the name needs only the limited right
        if not h:
            continue
        p = C.c_wchar_p()
        k.GetThreadDescription(h, C.byref(p))
        mine = p.value == name
        k.SetThreadAffinityMask(h, all_ if not on else (1 << core * 2) if mine else all_ & ~own)
        found, other = found + mine, other + (not mine)
        k.LocalFree(C.cast(p, C.c_void_p))
        k.CloseHandle(h)
    return found, other


def main():
    p = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    p.add_argument('--thread', default='gpu queue')
    p.add_argument('--core', type=int, default=5)
    p.add_argument('--seconds', type=float, default=300)
    p.add_argument('--turns', type=float, default=0)
    a = p.parse_args()
    before, end, pid, cpus = games(), time.time() + a.seconds, None, __import__('os').cpu_count()
    while time.time() < end and not pid:
        new = games() - before
        pid = min(new) if new else None
        time.sleep(0.5)
    was, since, on = None, time.time(), True
    while time.time() < end and pid in games():
        if a.turns:
            on = int((time.time() - since) / a.turns) % 2 == 0
        f, o = place(pid, a.thread, a.core, on, cpus)
        if (f, on) != was:
            print('%d %s: the thread "%s" found %d times, %d others kept away' % (time.perf_counter_ns(), 'on' if on else 'off', a.thread, f, o), flush=True)
            was = (f, on)
        time.sleep(0.5)


if __name__ == '__main__':
    main()
