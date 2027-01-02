"""soundstarts.py NAME..: how sounds begin, all beginnings laid over each other (KZ_SOUND_KINDS=file says when each began, KZ_AUDIO_DUMP=file what was heard, file.times when each block of 256 samples was made; branch test/sound-kinds).
For kinds so dense that a single fault cannot be seen (soundkinds.py is blind there: made-up pops were not found). A sound that is heard unmuffled until its rays are answered stands out in its first 33 ms against what follows.
For each NAME: loudness above 1.5 kHz against what was there before, by 10 ms from the beginning, and how much louder the first 40 ms are than 80 to 250 ms after; by what is played. ALWAYS WITH A RECORDING THAT HAS THE FAULT (KZ_SOUND_RAYS_NEW=0),
or the result says nothing. <captures>/snd. Recordings are the game's: never into git. From kb/. Made 2027-01-02."""
import collections, json, sys
import numpy as np
R = 48000; res = {}
for n in sys.argv[1:]:
    x = np.fromfile('../captures/snd/%s.f32' % n, '<f4'); x = np.nan_to_num(x[:len(x) // 2048 * 2048].reshape(-1, 8))[:, :2].mean(1); when = np.fromfile('../captures/snd/%s.f32.times' % n, '<u8').astype(np.int64)
    z = json.load(open('../captures/auto/%s.json' % n))['stretches'][-1]; b0, b1 = np.searchsorted(when, (z['from'], z['to'])); x = x[b0 * 256:b1 * 256]; when = when[b0:b1]
    F = np.fft.rfft(x); f = np.fft.rfftfreq(len(x), 1 / R); F[f < 1500] = 0; x = np.fft.irfft(F, len(x)); e = (x[:len(x) // 48 * 48].reshape(-1, 48) ** 2).mean(1) + 1e-11; L = 10 * np.log10(e)
    K = [l.split() for l in open('../captures/snd/%s.kinds' % n)]; K = [k for k in K if len(k) == 4]; t = np.array([int(k[0]) for k in K], np.int64); what = np.array([k[2] for k in K]); ok = (t > when[0]) & (t < when[-1]); t, what = t[ok], what[ok]
    b = np.clip(np.searchsorted(when, t) - 1, 0, len(when) - 2); at = (b * 256 + np.clip((t - when[b]) / 1e9 * R, 0, 256)) / 48; i = at.astype(int); ok = (i > 120) & (i < len(L) - 420); i, what = i[ok], what[ok]
    A = np.array([L[k - 100:k + 400] - np.median(L[k - 80:k - 2]) for k in i]); mean = A.mean(0); lag = int(np.argmax(np.convolve(mean[90:190], np.ones(10) / 10, 'valid'))) # the way from the beginning to the ear
    early = np.array([10 * np.log10(e[k:k + 50].mean() / e[k + 90:k + 260].mean()) for k in i]); res[n] = (early, what)
    print('%-8s %4d beginnings in %.0f s; mean dB above before, by 10 ms from 20 ms before the beginning on: %s' % (n, len(i), (when[-1] - when[0]) / 1e9, ' '.join('%.1f' % v for v in mean[80:280].reshape(-1, 10).mean(1))))
    print('         first 50 ms against 90 to 260 ms after: middle %.1f dB, mean %.1f, 90 %% %.1f; louder by over 6 dB: %.0f %%, over 10: %.0f %%' % (np.median(early), early.mean(), np.percentile(early, 90), 100 * (early > 6).mean(), 100 * (early > 10).mean()))
top = [k for k, _ in collections.Counter(np.concatenate([r[1] for r in res.values()]).tolist()).most_common(14)]
print('by what is played, mean dB of the first 50 ms against what follows (how many):'); print('   %-9s %s' % ('', ' '.join('%14s' % n for n in res)))
for k in top: print('   %-9s %s' % (k, ' '.join('%8.1f (%3d)' % (r[0][r[1] == k].mean() if (r[1] == k).any() else 0, (r[1] == k).sum()) for r in res.values())))
