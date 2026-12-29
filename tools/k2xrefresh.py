"""Every refresh of the main monitor, noted from outside of the game, so that any version can be measured unchanged.

    py -3.14 kb/tools/k2xrefresh.py FILE.npy        until its input is closed or gets a line; k2xauto.py starts it with K2X_REFRESH=1

Times in ns on the clock of time.perf_counter_ns (QueryPerformanceCounter), as the marks in the game's log (100 ns ticks) and KZ_PACE_LOG. With a variable refresh (G-Sync) an event ends a frame's way onto the panel, some 5 ms after
the call that presents it (docs/latency-test-plan.md). Kept in memory, written at the end. Written 2026-12-29 (input-latency)."""
import ctypes
import sys
import threading
import time
from ctypes import wintypes

import numpy as np


class Open(ctypes.Structure):
    _fields_ = [('dc', wintypes.HDC), ('adapter', wintypes.UINT), ('luid', wintypes.DWORD * 2), ('source', wintypes.UINT)]


class Wait(ctypes.Structure):
    _fields_ = [('adapter', wintypes.UINT), ('device', wintypes.UINT), ('source', wintypes.UINT)]


def main(to):
    gdi, kernel = ctypes.WinDLL('gdi32'), ctypes.WinDLL('kernel32')
    gdi.CreateDCW.restype, gdi.CreateDCW.argtypes = wintypes.HDC, [wintypes.LPCWSTR, wintypes.LPCWSTR, wintypes.LPCWSTR, ctypes.c_void_p]
    kernel.GetCurrentThread.restype, kernel.SetThreadPriority.argtypes = wintypes.HANDLE, [wintypes.HANDLE, ctypes.c_int]

    class Device(ctypes.Structure):
        _fields_ = [('cb', wintypes.DWORD), ('name', wintypes.WCHAR * 32), ('text', wintypes.WCHAR * 128), ('flags', wintypes.DWORD), ('id', wintypes.WCHAR * 128), ('key', wintypes.WCHAR * 128)]
    d, i, name = Device(), 0, None
    d.cb = ctypes.sizeof(d)
    while ctypes.WinDLL('user32').EnumDisplayDevicesW(None, i, ctypes.byref(d), 0):
        if d.flags & 4:                                         # the main one
            name = d.name
        i += 1
    o = Open(dc=gdi.CreateDCW(None, name, None, None))
    if not o.dc or gdi.D3DKMTOpenAdapterFromHdc(ctypes.byref(o)):
        sys.exit('no monitor to follow')
    at, stop, w, wait = np.zeros(240 * 3600, np.int64), [False], Wait(o.adapter, 0, o.source), gdi.D3DKMTWaitForVerticalBlankEvent
    n, bad = [0], [0, 0]

    def watch():
        kernel.SetThreadPriority(kernel.GetCurrentThread(), 15)     # time critical: it only waits
        clock, ref, k = time.perf_counter_ns, ctypes.byref(w), 0
        while not stop[0] and k < len(at):
            r = wait(ref)
            if r:
                bad[0], bad[1] = bad[0] + 1, r & 0xFFFFFFFF
                time.sleep(0.001)
                continue
            at[k] = clock()
            k += 1
            n[0] = k
    t = threading.Thread(target=watch, daemon=True)
    t.start()
    print('following %s' % name, flush=True)
    sys.stdin.readline()
    stop[0] = True
    t.join(1)
    np.save(to, at[:n[0]])
    print('%d refreshes%s' % (n[0], ', %d times none: %08X%s' % (*bad, ' (the screen is off)' if bad[1] == 0xC01E0006 else '') if bad[0] else ''), flush=True)


if __name__ == '__main__':
    if len(sys.argv) != 2 or sys.argv[1] in ('-h', '--help'):
        sys.exit(__doc__)
    main(sys.argv[1])
