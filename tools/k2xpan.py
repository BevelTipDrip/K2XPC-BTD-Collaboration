"""A steady pan as a real mouse would send it: SendInput, so many reports a second by the exact clock (after MediEvil's mouse_pan.py), for k2xauto.py's view pan/COUNTS/REPORTS and by hand.

    py -3.14 kb/tools/k2xpan.py COUNTS_A_SECOND [REPORTS_A_SECOND] [SECONDS] [clicks]      clicks: presses the left and the right button and turns the wheel both ways instead (KZ_RAW_TEST=1 logs them)
    py -3.14 kb/tools/k2xpan.py read LOG [LOG ..]                                           how evenly the view turned: "lat cam" of KZ_LATENCY=1, against the pan's own speed

Windows takes these for mouse reports (raw input, no device). It waits in a loop for each moment, on a high priority, and takes one processor thread while it runs."""
import ctypes, re, sys, time
import numpy as np


class MI(ctypes.Structure):
    _fields_ = [('dx', ctypes.c_long), ('dy', ctypes.c_long), ('data', ctypes.c_ulong), ('flags', ctypes.c_ulong), ('time', ctypes.c_ulong), ('extra', ctypes.c_size_t)]


class IN(ctypes.Structure):
    _fields_ = [('type', ctypes.c_ulong), ('mi', MI)]


def send(dx=0, flags=1, data=0):
    x = IN(0, MI(dx, 0, data & 0xFFFFFFFF, flags, 0, 0))
    ctypes.windll.user32.SendInput(1, ctypes.byref(x), ctypes.sizeof(IN))


def pan(counts, reports, seconds):
    k = ctypes.windll.kernel32
    k.SetPriorityClass(ctypes.c_void_p(-1), 0x80)
    send(0); t0, n, sent, late = time.perf_counter_ns(), 0, 0, 0
    while n < seconds * reports:
        n += 1
        at = t0 + int(n * 1e9 / reports)
        while (now := time.perf_counter_ns()) < at: pass
        late += now - at > 3e5
        whole = int(counts * n / reports)
        if whole != sent: send(whole - sent)
        sent = whole
    print('sent %d counts in %d reports, %d of them over 0.3 ms late' % (sent, n, late))


def nudge(seconds):
    """single reports of 200 counts to and fro at random gaps; when each was sent goes to the file K2X_NUDGE, in ns of QueryPerformanceCounter (k2xwatch.py)"""
    import os, random
    ctypes.windll.kernel32.SetPriorityClass(ctypes.c_void_p(-1), 0x80); send(0); T, end, n = [], time.perf_counter_ns() + seconds * 1e9, 0
    while True:
        at = time.perf_counter_ns() + int((.45 + random.random() * .3) * 1e9)
        if at > end: break
        time.sleep(.4)
        while (now := time.perf_counter_ns()) < at: pass
        send(200 if n % 2 == 0 else -200); T.append(now); n += 1
    open(os.environ['K2X_NUDGE'], 'w').write('\n'.join(map(str, T))); print('%d nudges' % n)


def read(path):
    s = open(path, encoding='utf-8', errors='replace').read(); L = [(int(a) / 1e4, float(b)) for a, b in re.findall(r'lat cam (\d+) (-?[\d.]+)', s)]
    a = np.array(L); d = (np.diff(a[:, 1]) + 540) % 360 - 180; t = a[1:, 0]
    w = np.convolve(np.abs(d), np.ones(237) / 237, 'same'); on = w > .5 * np.percentile(w, 97)                      # the pan: the longest stretch in which the view turns
    e = np.flatnonzero(np.diff(np.r_[0, on.astype(int), 0])); g = max(zip(e[::2], e[1::2]), key=lambda z: z[1] - z[0]); d, t = d[g[0] + 300:g[1] - 300], t[g[0] + 300:g[1] - 300]
    m = d.mean(); q = np.abs(d - m); ms = q / abs(m) * np.median(np.diff(t)); px = q * 3840 / 2 / np.tan(np.radians(45)) * np.pi / 180
    print('%-34s %5d pictures, %6.2f degrees a second, %.4f a picture | off: middle %.4f, worst 1 %% %.4f degrees = %.1f, %.1f pixels | by over 0.5 / 1 ms of movement %.1f / %.1f %%' % (path.replace('\\', '/').split('/')[-1], len(d), m * 1000 / np.median(np.diff(t)), m, np.median(q), np.percentile(q, 99), np.median(px), np.percentile(px, 99), 100 * (ms > .5).mean(), 100 * (ms > 1).mean()))


if __name__ == '__main__':
    if len(sys.argv) < 2 or sys.argv[1] in ('-h', '--help'): sys.exit(__doc__)
    if sys.argv[1] == 'read':
        for p in sys.argv[2:]: read(p)
    elif sys.argv[1] == 'nudge': nudge(float(sys.argv[3]))
    elif sys.argv[-1] == 'clicks':
        for f, d in ((2, 0), (4, 0), (8, 0), (16, 0), (0x800, 120), (0x800, -120)): send(0, f, d); time.sleep(.15)
    else: pan(float(sys.argv[1]), float(sys.argv[2]) if len(sys.argv) > 2 else 1000, float(sys.argv[3]) if len(sys.argv) > 3 else 12)
