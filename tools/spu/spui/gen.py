import sys; sys.path.insert(0, r'<workspace>/spu-work/sound/tools/spurecomp'); sys.dont_write_bytecode = True
import importlib.util
from spu_isa import *
src = open(r'<workspace>/spu-work/sound/tools/spurecomp/spurecomp.py').read()
import re
def grab(name): 
    m = re.search(name + r' = set\("""(.*?)"""\.split\(\)\)', src, re.S) or re.search(name + r' = set\("(.*?)"\.split\(\)\)', src, re.S); return set(m.group(1).split())
TWO, TWO_T, ONE, IMM = grab('TWO'), grab('TWO_T'), grab('ONE'), grab('IMM')
RENAME = {'and': 'and_', 'or': 'or_', 'xor': 'xor_'}
names = sorted(ALL); out = ['enum Op { ' + ', '.join('O_' + n for n in names) + ' };', 'static const char* const op_names[] = { ' + ', '.join('"%s"' % n for n in names) + ' };']
c = []
for n in names:
    fn = RENAME.get(n, n); t, a, b = 'r[i.rt]', 'r[i.ra]', 'r[i.rb]'
    if n in ('lnop', 'nop', 'hbr', 'hbra', 'hbrr', 'sync', 'dsync'): e = ''
    elif n in TWO or n in RENAME: e = f'{t} = {fn}({a}, {b});'
    elif n in TWO_T: e = f'{t} = {fn}({a}, {b}, {t});'
    elif n in ONE: e = f'{t} = {fn}({a});'
    elif n in IMM: e = f'{t} = {fn}({a}, i.imm);'
    elif n in ('mpya', 'fma', 'fms', 'fnms', 'selb', 'shufb'): e = f'{t} = {fn}({a}, {b}, r[i.rc]);'
    elif n in ('il', 'ilh'): e = f'{t} = {n}((int)(short)i.imm);'
    elif n in ('ilhu', 'fsmbi', 'ila'): e = f'{t} = {n}((uint32_t)i.imm);'
    elif n == 'iohl': e = f'{t} = iohl({t}, (uint32_t)i.imm);'
    elif n in ('cflts', 'cfltu', 'csflt', 'cuflt'):
        k = 173 if n[:3] == 'cfl' else 155
        e = 'switch (i.imm) { ' + ' '.join(f'case {v}: {t} = {n}<{k - v}>({a}); break;' for v in range(256) if 0 <= k - v <= 127) + ' }'
    elif n in ('lqd', 'stqd'): e = (f'{t} = ld(ls, w0({a}) + i.imm * 16);' if n[0] == 'l' else f'st(ls, w0({a}) + i.imm * 16, {t});')
    elif n in ('lqx', 'stqx'): e = (f'{t} = ld(ls, w0({a}) + w0({b}));' if n[0] == 'l' else f'st(ls, w0({a}) + w0({b}), {t});')
    elif n in ('lqa', 'stqa', 'lqr', 'stqr'): e = (f'{t} = ld(ls, i.tgt);' if n[0] == 'l' else f'st(ls, i.tgt, {t});')
    elif n in ('br', 'bra'): e = 'next = i.tgt;'
    elif n in ('brsl', 'brasl'): e = f'{t} = pref(next); next = i.tgt;'
    elif n in ('brz', 'brnz', 'brhz', 'brhnz'): e = f'if ((w0({t}){" & 0xffff" if "h" in n else ""}) {"!=" if "n" in n[2:] else "=="} 0) next = i.tgt;'
    elif n in ('biz', 'binz', 'bihz', 'bihnz'): e = f'if ((w0({t}){" & 0xffff" if "h" in n else ""}) {"!=" if "n" in n[2:] else "=="} 0) next = w0({a}) & 0x3fffc;'
    elif n == 'bi': e = f'next = w0({a}) & 0x3fffc;'
    elif n == 'bisl': e = f'{{ const uint32_t to = w0({a}) & 0x3fffc; {t} = pref(next); next = to; }}'
    elif n in ('rdch', 'rchcnt'): e = f'{t} = pref({n}_(c, i.ra));'
    elif n == 'wrch': e = f'wrch(c, i.ra, {t});'
    elif n in ('dfa', 'dfs', 'dfm'): e = f'{t} = {n}(c, {a}, {b});'
    elif n in ('dfma', 'dfms', 'dfnms', 'dfnma'): e = f'{t} = {n}(c, {a}, {b}, {t});'
    elif n in ('fesd', 'frds'): e = f'{t} = {n}(c, {a});'
    elif n == 'fscrrd': e = f'{t} = fscrrd(c);'
    elif n == 'fscrwr': e = f'fscrwr(c, {a});'
    elif n == 'iret': e = ''
    elif n in ('heq', 'hgt', 'hlgt', 'heqi', 'hgti', 'hlgti'): e = ''
    else: e = f'die(c, pc, "{n}");'
    c.append(f'case O_{n}: {e} break;')
out.append('#define EXEC ' + ' \\\n  '.join(c))
form = lambda T: ', '.join(f'{{{k}, O_{n}, {["rr","ri7","ri8","ri10","ri16","ri18","rrr"].index(f)}}}' for k, (n, f) in T.items())
for nm, T in (('T4', T4), ('T7', T7), ('T8', T8), ('T9', T9), ('T10', T10), ('T11', T11)): out.append(f'static const Dec {nm}[] = {{ {form(T)} }};')
open(sys.argv[1], 'w').write('\n'.join(out))
