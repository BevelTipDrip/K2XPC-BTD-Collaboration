"""Shared helpers for the ETW (WPR / xperf dumper) analysis tools: export a time range, read an export, find the
game's PID, and the sampled stacks of a process.

From MediEvil's research/tools/etw_common.py (copied 2026-12-22), without its MediEvil-only parts: MediEvil's runtime
was DWARF, so it guessed the exe's load address and named frames with llvm-symbolizer, and it lined frames up with
MediEvil's flip trace. K2XPC's exe is linked with -DEBUG (a PDB, CMakeLists.txt), so xperf's `-symbols` should name
its frames itself [inferred: not run on a K2XPC capture yet]; the game code is native too, in k2xpc_game.dll.
Lining ETW time up with K2XPC's frames needs a frame trace with a wall-clock row: work item medievil-tooling.

Which process: K2X_ETW_PROCESS (one name or several, comma-separated); default the package's K2XPC.exe and the
development build's kz2.exe. Which images count as the game's own code: K2X_ETW_IMAGES, same form.
"""
import collections
import datetime
import os
import re
import subprocess

XPERF = r'C:\Program Files (x86)\Windows Kits\10\Windows Performance Toolkit\xperf.exe'


def _names(var, default):
    return tuple(x.strip() for x in (os.environ.get(var) or default).split(',') if x.strip())


PROCESSES = _names('K2X_ETW_PROCESS', 'K2XPC.exe,kz2.exe')
GAME_IMAGES = tuple(x.lower() for x in _names('K2X_ETW_IMAGES', 'K2XPC.exe,kz2.exe,k2xpc_game.dll'))


def export(etl, from_s, to_s, out_csv):
    """xperf dumper export of [from_s, to_s] (seconds from the trace start) with stacks; ~1 min for a 3 GB ETL.
    -tle -tti: tolerate lost events and time inversions (full CPU profiles report "corrupt" without them)."""
    subprocess.run([XPERF, '-tle', '-tti', '-i', etl, '-o', out_csv, '-symbols', '-a', 'dumper', '-stacktimeshifting',
                    '-range', str(int(from_s * 1e6)), str(int(to_s * 1e6))], check=True, capture_output=True)


def etl_span(etl):
    """(start, end) of the trace as local datetimes (xperf tracestats; 100 ns resolution)."""
    out = subprocess.run([XPERF, '-tle', '-tti', '-i', etl, '-a', 'tracestats'], capture_output=True, text=True).stdout
    get = lambda key: re.search(key + r'\s*:\s*(\d{4})/(\d\d)/(\d\d):(\d\d:\d\d:\d\d\.\d+)', out)
    def parse(m):
        return datetime.datetime.fromisoformat(f'{m.group(1)}-{m.group(2)}-{m.group(3)}T{m.group(4)[:15]}')
    return parse(get(r'Start time \(Local\)')), parse(get(r'End time \(Local\)'))


def rows(dump):
    """(kind, fields) for each event line after the header; fields stripped."""
    header = True
    with open(dump, errors='replace') as f:
        for line in f:
            if header:
                header = not line.startswith('EndHeader')
                continue
            k = line[:26].strip()
            if not k:
                continue
            yield k.split(',')[0], [x.strip() for x in line.split(',')]


def detect_pid(dump, names=PROCESSES):
    """The PID of the process (any of `names`) with the most samples among the first 2,000 of them."""
    c = collections.Counter()
    for kind, p in rows(dump):
        if kind == 'SampledProfile' and p[2].startswith(tuple(names)):
            c[re.search(r'\(\s*(\d+)\)', p[2]).group(1)] += 1
            if sum(c.values()) > 2000:
                break
    if not c:
        raise SystemExit('no samples of %s in %s (K2X_ETW_PROCESS names another process)' % (', '.join(names), dump))
    return c.most_common(1)[0][0]


def samples(dump, pid, tid=None):
    """[(ts_us, tid, [(address, 'image!function')] leaf first)] of the process's sampled stacks."""
    tag = f'({pid})'; out = []; cur = None
    for kind, p in rows(dump):
        if kind == 'SampledProfile':
            cur = None
            if p[2].replace(' ', '').endswith(tag) and (tid is None or p[3] == tid):
                cur = [int(p[1]), p[3], []]; out.append(cur)
        elif kind == 'Stack' and cur is not None and int(p[1]) == cur[0] and p[2] == cur[1]:
            cur[2].append((int(p[4], 16), p[5] if len(p) > 5 else ''))
    return out


def game_function(frames, depth=10):
    """The first of the top `depth` frames that is in the game's own images (GAME_IMAGES), as 'image!function'."""
    return next((n for _, n in frames[:depth] if n.split('!')[0].strip('"').lower() in GAME_IMAGES), None)
