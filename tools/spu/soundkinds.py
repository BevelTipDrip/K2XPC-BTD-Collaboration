"""soundkinds.py MUSIC A B [SECONDS] [NAME]: one kind of sound (KZ_SOUND_ONLY, test/sound-kinds) recorded with our code (A) and with the engine's own way (B), both held against a recording of the same place with no such sound (MUSIC).
The music is taken away from both (sounddiff.py says how). What the battle does differs from run to run, so what is compared is how it is spread: how much of the time something is heard, how loud it gets (by 5 ms), how long the pieces are, how bright,
and short loud pieces (pops). Marks what differs by more than chance usually gives. Reads <captures>/snd/NAME.f32. Recordings are the game's: never into git. From kb/. Made 2027-01-02."""
import sys
import numpy as np
R = 48000; M, A, B = sys.argv[1:4]; G = int(sys.argv[4]) if len(sys.argv) > 4 else 37; what = sys.argv[5] if len(sys.argv) > 5 else A
def whole(n): x = np.fromfile('../captures/snd/%s.f32' % n, '<f4'); return np.nan_to_num(x[:len(x) // 8 * 8].reshape(-1, 8))[:, :2]
mu = whole(M); mm = mu.mean(1)
def rest(n): # the recording without the music: laid over it piece by piece (4 s), as a piece of music may begin at another moment
    x = whole(n); x = x[len(x) - (G + 2) * R:len(x) - 2 * R]; out = []; bad = 0; shift = None
    for a in range(0, len(x) - 4 * R + 1, 4 * R):
        p = x[a:a + 4 * R]; q = p.mean(1); q = q - q.mean(); best = (0, None)
        if shift is not None and 0 <= a + shift <= len(mm) - 4 * R: w = mm[a + shift:a + shift + 4 * R]; best = (float((q * w).sum() / np.sqrt((q ** 2).sum() * (w ** 2).sum() + 1e-12)), shift)
        if best[0] < .9:
            N = 1 << int(np.ceil(np.log2(len(mm) + len(q)))); c = np.fft.irfft(np.fft.rfft(mm, N) * np.conj(np.fft.rfft(q, N)), N)[:len(mm) - len(q)]; s = int(np.argmax(c)); r = c[s] / np.sqrt((q ** 2).sum() * (mm[s:s + len(q)] ** 2).sum() + 1e-12)
            if r > best[0]: best = (r, s - a)
        y = p - mu[a + best[1]:a + best[1] + 4 * R] if best[1] is not None and best[0] > .05 else p; ok = (y ** 2).sum() < (p ** 2).sum(); shift = best[1] if ok else shift; bad += not ok; out.append(y if ok else p)
    return np.concatenate(out), bad, len(out)
def tell(n):
    y, bad, k = rest(n); m = y.mean(1); e = np.sqrt((m[:len(m) // 240 * 240].reshape(-1, 240) ** 2).mean(1)); L = 20 * np.log10(e + 1e-6); on = L > -55; pops = pieces = 0; lens = []; i = 0
    while i < len(L) - 4:
        if L[i] > -45 and L[i] >= L[max(0, i - 8):i + 20].max() - .01:
            j = i
            while j < len(L) and L[j] > L[i] - 20: j += 1
            k0 = i
            while k0 > 0 and L[k0] > L[i] - 20: k0 -= 1
            pieces += 1; lens.append((j - k0) * 5); pops += L[i] > -33 and (j - k0) * 5 <= 60; i = max(j, i + 8)
        else: i += 1
    S = np.abs(np.fft.rfft(m[:len(m) // 2048 * 2048].reshape(-1, 2048) * np.hanning(2048), axis=1)) ** 2; f = np.fft.rfftfreq(2048, 1 / R); P = S[S.sum(1) > np.median(S.sum(1))].sum(0) + 1e-12
    return dict(heard=100 * on.mean(), loud=np.percentile(L[on], (50, 90, 99)) if on.any() else np.zeros(3), most=L.max(), pieces=60 * pieces / G, length=np.median(lens) if lens else 0, pops=60 * pops / G, bright=float((P * f).sum() / P.sum()), bad=bad, of=k)
a, b = tell(A), tell(B); marks = []
if abs(a['heard'] - b['heard']) > 12: marks.append('heard %.0f / %.0f %% of the time' % (a['heard'], b['heard']))
if np.abs(a['loud'][1:] - b['loud'][1:]).max() > 4: marks.append('loudness')
if a['pops'] > b['pops'] + 6: marks.append('POPS')
if b['bright'] and abs(np.log2(a['bright'] / b['bright'])) > .5: marks.append('brightness')
for n, d in (('ours', a), ('original', b)):
    print('%-12s %-9s heard %3.0f %% of the time; loudness 50/90/99 %% and most: %.0f %.0f %.0f %.0f dB; pieces %3.0f a minute, %4.0f ms; pops %3.0f a minute; brightness %4.0f Hz; music not taken away in %d of %d' % (what, n, d['heard'], *d['loud'], d['most'], d['pieces'], d['length'], d['pops'], d['bright'], d['bad'], d['of']))
print('%-12s %s' % (what, 'DIFFERS: ' + ', '.join(marks) if marks else 'alike'))
