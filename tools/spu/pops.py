"""pops.py FILE.f32 [FILE ..] [--from S --to S] [--wav FOLDER]: short pops in the game's finished sound (KZ_AUDIO_DUMP=file: eight channels of floats, 48 kHz).

A pop here: a few milliseconds that stand out above 2 kHz from what is around them (20 ms before and after), and are gone again. Real shots and impacts ring on for 50 ms and more: what rings on is counted apart. soundcheck.py finds only
jumps from one sample to the next. For each file: how many a minute, how strong, how long, in which channels, at which distance from each other (a steady distance speaks for a block or a frame); the strongest as wav for listening.
Recordings are the game's: never into git. From kb/. Made 2027-01-02, for "random small sounds, almost like a bullet impact but more poppy"."""
import argparse, os, wave
import numpy as np
ap = argparse.ArgumentParser(); ap.add_argument('files', nargs='+'); ap.add_argument('--from', dest='a', type=float, default=-32); ap.add_argument('--to', dest='b', type=float, default=-1); ap.add_argument('--wav', default='')
A = ap.parse_args(); R = 48000; H = 48                                       # steps of 1 ms
for p in A.files:
    x = np.fromfile(p, '<f4'); x = x[:len(x) // 8 * 8].reshape(-1, 8); n = len(x) / R
    a, b = (A.a if A.a >= 0 else max(0, n + A.a)), (A.b if A.b > 0 else n + A.b); x = np.nan_to_num(x[int(a * R):int(b * R)]); m = x[:, :6].sum(1) / 2; name = os.path.splitext(os.path.basename(p))[0]
    f = np.fft.rfftfreq(256, 1 / R); k = (len(m) - 256) // H; w = np.hanning(256)
    S = np.abs(np.fft.rfft(np.lib.stride_tricks.sliding_window_view(m, 256)[::H][:k] * w, axis=1)) ** 2; hi = S[:, f > 2000].sum(1); dB = 10 * np.log10(hi + 1e-9)
    pops = []; i = 25
    while i < k - 80:
        before, after = np.median(dB[i - 22:i - 4]), np.median(dB[i + 12:i + 30])
        if dB[i] > before + 12 and dB[i] == dB[i - 3:i + 12].max() and dB[i] > -25:
            long = (dB[i:i + 60] > dB[i] - 12).sum(); pops.append((i, dB[i], dB[i] - before, dB[i] - after, long)); i += 12
        else: i += 1
    P = np.array(pops) if pops else np.zeros((0, 5)); short = P[(P[:, 3] > 12) & (P[:, 4] <= 12)]; ring = len(P) - len(short); T = len(m) / R
    print('%-9s %.0f s (of %.0f), level %.1f dB | pops %d, %.0f a minute; things that ring on %.0f a minute' % (name, T, n, 20 * np.log10(np.sqrt((m ** 2).mean()) + 1e-9), len(short), 60 * len(short) / T, 60 * ring / T))
    if len(short):
        c = np.array([np.argmax([np.abs(x[int(i) * H:int(i) * H + 480, q]).max() for q in range(8)]) for i in short[:, 0]]); d = np.diff(short[:, 0])
        cen = [(f[1:] * S[int(i), 1:]).sum() / S[int(i), 1:].sum() for i in short[:, 0]]
        print('          above what is around: middle %.0f dB, strongest %.0f; length middle %.0f ms; centre of their spectrum %.0f Hz; loudest in channel %s; apart ms: %s' % (
            np.median(short[:, 2]), short[:, 2].max(), np.median(short[:, 4]), np.median(cen), ' '.join('%d:%d' % (q, (c == q).sum()) for q in range(8) if (c == q).any()), ' '.join('%.0f' % v for v in np.percentile(d, (10, 50, 90))) if len(d) else '-'))
        print('          at s: ' + ' '.join('%.2f' % (a + i / 1000) for i in short[:30, 0]))
    if A.wav and len(short):
        os.makedirs(A.wav, exist_ok=True); best = short[np.argsort(-short[:, 2])][:12]; st = np.stack([x[:, 0] + .7 * x[:, 2] + .7 * x[:, 4], x[:, 1] + .7 * x[:, 2] + .7 * x[:, 5]], 1)
        cut = np.concatenate([np.concatenate([st[max(0, int(i) * H - R // 4):int(i) * H + R // 4], np.zeros((R // 4, 2))]) for i in best[:, 0]])
        for what, v in (('pops', cut), ('all', st)):
            with wave.open(os.path.join(A.wav, '%s-%s.wav' % (name, what)), 'wb') as o: o.setnchannels(2); o.setsampwidth(2); o.setframerate(R); o.writeframes((np.clip(v / max(1, np.abs(v).max()), -1, 1) * 32767).astype('<i2').tobytes())
