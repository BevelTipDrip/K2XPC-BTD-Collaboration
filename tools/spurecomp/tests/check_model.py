"""The reference model must agree with every hand-derived case before it is trusted for anything else."""
from cases import C, words
from model import alu, jw, W
from spu_isa import Insn, ALL
bad = 0
for n, ra, rb, rc, rt, imm, exp in C:
    i = Insn(0, 0, n, ALL[n], 13, 10, 11, 12, imm)
    a, b, c, t = (jw(words(x)) for x in (ra, rb, rc, rt))
    r = alu(i, a, b, c, t)
    if r != jw(words(exp)):
        bad += 1; print(n, imm, 'expected', exp, 'model', ' '.join(f'{x:08x}' for x in W(r)))
print(len(C), 'cases,', len({c[0] for c in C}), 'instructions,', bad, 'disagree')
