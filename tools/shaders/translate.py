#!/usr/bin/env python3
"""Translate the collected RSX programs to GLSL and compile them to SPIR-V.

  translate.py PACK.pkl all OUTDIR [--jobs 4] [--glslc PATH] [--val]   translate and compile everything, print statistics
  translate.py PACK.pkl show SHA1PREFIX [asm|glsl]                     print one program
  translate.py PACK.pkl find TEXT                                      programs used by a core file / parameter name
"""
import collections, json, multiprocessing.pool, os, pickle, re, subprocess, sys
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import rsx_fp, rsx_vp
from sho import Sho

GLSLC = r'C:\VulkanSDK\1.4.363.0\Bin\glslc.exe'


def load(pack):
    d = pickle.load(open(pack, 'rb'))
    names = {int(k, 16): v for k, v in json.load(open(os.path.splitext(pack)[0] + '.names.json')).items()}
    return d, names


def guess_dims(s, names):
    """Sampler dimensions are render state on RSX. Offline, go by the name; the runtime must use the bound texture."""
    out = {}
    for n, unit in s.samplers:
        t = names.get(n, '')
        out[unit] = 'Cube' if 'cube' in t.lower() else '2DShadow' if 'shadowmapsampler' in t.lower() else '2D'
    return out


def translate(b, names):
    s = Sho(b)
    if s.kind == 0:
        return (*rsx_vp.glsl(s.code), 'vert')
    return (*rsx_fp.glsl(s.code, s.control, s.patched(), guess_dims(s, names)), 'frag')


def batch(args):
    glslc, out, val, items = args
    files, res = [], {}
    for h, text, stage in items:
        p = os.path.join(out, '%s.%s' % (h, stage))
        open(p, 'w', newline='\n').write(text)
        files.append(p)
    r = subprocess.run([glslc, '--target-env=vulkan1.3', '-c'] + [os.path.basename(f) for f in files], cwd=out,
                       capture_output=True, text=True)
    for (h, _, _), f in zip(items, files):
        spv = f + '.spv'
        if os.path.exists(spv):
            res[h] = ''
            if val:
                v = subprocess.run([os.path.join(os.path.dirname(glslc), 'spirv-val.exe'), '--target-env', 'vulkan1.3',
                                    spv], capture_output=True, text=True)
                if v.returncode:
                    res[h] = 'spirv-val: ' + (v.stdout + v.stderr).strip().splitlines()[0]
        else:
            e = [x for x in r.stderr.splitlines() if h in x]
            res[h] = e[0] if e else 'glslc: no output'
    return res


def run_all(pack, out, jobs, glslc, val):
    d, names = load(pack)
    out = os.path.abspath(out)
    os.makedirs(out, exist_ok=True)
    for f in os.listdir(out):
        if f.endswith(('.spv', '.vert', '.frag')):
            os.remove(os.path.join(out, f))
    total, good = collections.Counter(), collections.Counter()
    why, notes, items, kind = collections.Counter(), collections.Counter(), [], {}
    for h, b in d['blobs'].items():
        kind[h] = 'FP' if b[7] else 'VP'
        total[kind[h]] += 1
        try:
            text, info, stage = translate(b, names)
        except (rsx_fp.Unhandled, rsx_vp.Unhandled) as e:
            why['translate: %s' % e] += 1
            continue
        for n in info.get('notes', ()):
            notes[n] += 1
        items.append((h, text, stage))
    work = [(glslc, out, val, items[i:i + 48]) for i in range(0, len(items), 48)]
    with multiprocessing.pool.ThreadPool(jobs) as pool:
        for res in pool.imap_unordered(batch, work):
            for h, e in res.items():
                if e:
                    why[re.sub(r'^.*?error: ', 'compile: ', e)[:160]] += 1
                    total['failed'] += 1
                    print(h, e)
                else:
                    good[kind[h]] += 1
    for k in ('VP', 'FP'):
        print('%s: %d of %d compile to SPIR-V (%.2f%%)' % (k, good[k], total[k], 100 * good[k] / max(1, total[k])))
    print('failures:', dict(why) or 'none')
    print('features used (programs):', dict(notes))


def main():
    pack, cmd, arg = sys.argv[1:4]
    opt = lambda n, v: sys.argv[sys.argv.index(n) + 1] if n in sys.argv else v
    if cmd == 'all':
        return run_all(pack, arg, int(opt('--jobs', 4)), opt('--glslc', GLSLC), '--val' in sys.argv)
    d, names = load(pack)
    label = lambda n: names.get(n, '%08x' % n).replace('inVU.m', '')
    if cmd == 'find':
        for h, b in d['blobs'].items():
            s = Sho(b)
            n = [label(p['name']) for p in s.params] + [label(x) for x, _ in s.samplers]
            if any(arg.lower() in u[0].lower() for u in d['uses'].get(h, ())) or arg in n:
                print(h[:12], 'FP' if s.kind else 'VP', len(s.code) // 16, n)
        return
    for h, b in d['blobs'].items():
        if h.startswith(arg):
            s = Sho(b)
            print('//', h, 'FP control %08x' % s.control if s.kind else 'VP', d['uses'][h][:2])
            for p in s.params:
                print('//   ', label(p['name']), 'x%d' % p['regs'], '' if s.kind else 'c[%d]' % p['reg'])
            for n, u in s.samplers:
                print('//   ', label(n), 'unit', u)
            if len(sys.argv) > 4 and sys.argv[4] == 'glsl':
                print(translate(b, names)[0])
            else:
                print(rsx_fp.disasm(s.code, s.patched(), label) if s.kind else rsx_vp.disasm(s.code))


if __name__ == '__main__':
    main()
