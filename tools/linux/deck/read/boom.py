"""Was the explosion in the run? Ray jobs (wws04) a second over the route: the canisters give 25 and more a frame for some two seconds.  py -3.14 boom.py RUN [RUN ..]"""
import json, struct, sys
import numpy as np
T = np.dtype([('t0', '<u8'), ('t1', '<u8'), ('bytes', '<u8'), ('kind', '<u4'), ('a', '<u4'), ('b', '<u4'), ('name', '<u4'), ('thread', '<u4'), ('frame', '<u4')])
for n in sys.argv[1:]:
    try: h = open('../captures/deck/%s.waits' % n, 'rb')
    except OSError: print(n, 'no recording'); continue
    h.read(8); _, nn = struct.unpack('<II', h.read(8)); h.read(8); names = []
    for _ in range(nn): k, = struct.unpack('<I', h.read(4)); names.append(h.read(k).decode('utf-8', 'replace'))
    e = np.memmap(h.name, T, 'r', offset=h.tell()); s = json.load(open('../captures/deck/%s.json' % n))['stretches'][0]; j = np.flatnonzero(e['kind'] == 25); j = j[np.array(e['name'][j]) == names.index('wws04')]; t = (np.array(e['t0'][j]).astype(np.int64) - s['from']) / 1e9
    c = np.histogram(t, np.arange(0, 38))[0]; top = c[20:36].max() / 60 if len(t) else 0; print('%-8s ray jobs a frame by second: %s | %s' % (n, ' '.join('%d' % round(x / 60) for x in c), 'EXPLOSION at %d s' % (20 + c[20:36].argmax()) if top > 18 else 'NO explosion (at most %.0f)' % top if len(t) and t.min() < 20 else 'not recorded'))
