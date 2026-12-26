"""What the other programs take of the processor while the game runs: every two seconds, all processes in one call (NtQuerySystemInformation; 8 ms with the names).
    watch = Watch('K2XPC.exe'); ... ; watch.stop(); watch.report(); watch.save(path)
Alone: py -3.14 kb/tools/k2xcpu.py [seconds]"""
import ctypes, sys, threading, time

nt = ctypes.windll.ntdll


def processes():
    """{pid: (name, seconds of processor time)}; the idle time is that of pid 0"""
    size = 1 << 20
    while True:
        b, need = ctypes.create_string_buffer(size), ctypes.c_ulong()
        r = nt.NtQuerySystemInformation(5, b, size, ctypes.byref(need)) & 0xFFFFFFFF
        if r == 0xC0000004:
            size = need.value + 65536
            continue
        if r:
            return {}
        break
    out, at, base = {}, 0, ctypes.addressof(b)
    u32 = lambda o: int.from_bytes(b[at + o:at + o + 4], 'little')
    u64 = lambda o: int.from_bytes(b[at + o:at + o + 8], 'little')
    while True:
        n, p = int.from_bytes(b[at + 56:at + 58], 'little'), u64(64)
        name = ctypes.string_at(p, n).decode('utf-16-le', 'replace') if n and p else 'idle' if not u64(80) else 'system'
        out[u64(80)] = (name, (u64(40) + u64(48)) / 1e7)
        if not u32(0):
            return out
        at += u32(0)


class Watch:
    def __init__(self, game, every=2.0):
        self.game, self.every, self.rows, self.end = game.lower(), every, [], threading.Event()
        self.t0 = time.perf_counter()
        self.thread = threading.Thread(target=self.run, daemon=True)
        self.thread.start()

    def run(self):
        last, t = processes(), time.perf_counter()
        while not self.end.wait(self.every):
            now, u = processes(), time.perf_counter()
            used = [((c - last.get(p, (n, c))[1]) / (u - t), n) for p, (n, c) in now.items() if p and n == last.get(p, (n,))[0]]
            ours = sum(x for x, n in used if n.lower() == self.game)
            rest = {}
            for x, n in used:
                if n.lower() != self.game and x > .005:
                    rest[n] = rest.get(n, 0) + x
            self.rows.append((u - self.t0, ours, sum(rest.values()), sorted(((x, n) for n, x in rest.items()), reverse=True)[:4]))
            last, t = now, u

    def stop(self):
        self.end.set()
        self.thread.join(3)

    def report(self, least=1.0):
        """when others took more than `least` threads, in stretches"""
        busy = [r for r in self.rows if r[2] > least]
        print('  other programs: %.2f threads on average, over %.1f in %d of %d looks%s' % (sum(r[2] for r in self.rows) / max(len(self.rows), 1), least, len(busy), len(self.rows), ':' if busy else ''))
        shown = 0
        for i, r in enumerate(busy):
            if i and r[0] - busy[i - 1][0] < 5 or shown >= 12:
                continue
            shown += 1
            print('    %3d:%02d  %.1f threads: %s' % (r[0] // 60, r[0] % 60, r[2], ', '.join('%s %.1f' % (n, x) for x, n in r[3])))

    def save(self, path):
        with open(path, 'w', encoding='utf-8') as f:
            f.write('second,game,others,names\n' + ''.join('%.1f,%.2f,%.2f,%s\n' % (a, b, c, ' '.join('%s:%.2f' % (n.replace(' ', '_'), x) for x, n in d)) for a, b, c, d in self.rows))


if __name__ == '__main__':
    w = Watch('K2XPC.exe')
    time.sleep(float(sys.argv[1]) if len(sys.argv) > 1 else 5)
    w.stop()
    w.report(.3)
    t = time.perf_counter()
    processes()
    print('  one look takes %.1f ms' % ((time.perf_counter() - t) * 1e3))
