"""Average, 1 % and 0.1 % low of frame times, one time in ms on each line: the script behind the tables of the pull request.

    py -3 k2xlows.py FILE.txt [FILE.txt ...]

The 1 % low is the frame rate of the frame time that 99 of 100 frames stay under (0.1 %: 999 of 1,000); longest: the longest frame in ms; change: by how much a frame differs from the one before, 99 of 100 stay under it.
Nothing is left out or smoothed. Needs only Python.
"""
import sys


def at(v, q):                                   # as numpy.percentile
    v = sorted(v)
    k = (len(v) - 1) * q
    i = int(k)
    return v[i] + (v[min(i + 1, len(v) - 1)] - v[i]) * (k - i)


if len(sys.argv) < 2:
    sys.exit(__doc__)
print('%-44s %6s %5s %5s %6s %8s %7s' % ('', 'frames', 'avg', '1 %', '0.1 %', 'longest', 'change'))
for name in sys.argv[1:]:
    ms = [float(x) for x in open(name) if x.strip() and x[0] != '#']
    step = [abs(b - a) for a, b in zip(ms, ms[1:])]
    print('%-44s %6d %5.0f %5.0f %6.0f %8.1f %7.2f' % (name.replace('\\', '/').split('/')[-1], len(ms), 1000 * len(ms) / sum(ms), 1000 / at(ms, .99), 1000 / at(ms, .999), max(ms), at(step, .99)))
