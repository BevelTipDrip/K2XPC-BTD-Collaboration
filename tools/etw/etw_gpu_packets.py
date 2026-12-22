"""GPU queue packets around a frame from a WPR JitterGpu export (tools/capture/wpr-jitter.wprp!JitterGpu, from MediEvil, copied 2026-12-22;
etw_export.py CSV): which process's work the graphics kernel queued and ran, by context, in a time window.

    py -3.14 etw_gpu_packets.py <export.csv> <from_s> <to_s> [--list]

Per context (hContext): its owner process (from QueuePacket/Start), packet types, packets queued, and the time its DMA
packets ran (DmaPacket Start -> Stop) inside the window; with --list every packet event in time order. With
hardware-accelerated GPU scheduling most of a game's work is tracked per hardware queue (DmaPacket/Info hHwQueue +
ProgressFenceValue, counted per queue here); DmaPacket Start/Stop then mostly covers OS-scheduled contexts (paging,
presents, other processes). Times are ETW seconds (from the ETL start), as the other etw_* tools.
"""
import collections
import sys


def split(line):
    return [x.strip() for x in line.split(',')]


def main():
    path, t0, t1 = sys.argv[1], float(sys.argv[2]), float(sys.argv[3])
    show = '--list' in sys.argv
    owner, types, queued = {}, collections.defaultdict(collections.Counter), collections.Counter()
    running, busy = {}, collections.defaultdict(float)
    hwq = collections.Counter()
    events = []
    with open(path, encoding='utf-8', errors='replace') as f:
        for line in f:
            if not line.startswith('Microsoft-Windows-DxgKrnl/'):
                continue
            p = split(line)
            name = p[0][len('Microsoft-Windows-DxgKrnl/'):]
            if len(p) < 3 or not p[1].isdigit():
                continue  # a header line
            t = int(p[1]) / 1e6
            proc = p[2]
            if name == 'QueuePacket/win:Start' and len(p) >= 17:
                ctx, ptype, size, present = p[9], p[10], p[12], p[15]
                if present not in ('true', 'false'):  # a wait / signal packet: p[10] is its SubmitSequence
                    ptype, size, present = 'sync', '-', '-'
                owner.setdefault(ctx, proc)
                if t0 <= t <= t1:
                    queued[ctx] += 1
                    types[ctx][ptype] += 1
                    events.append((t, f'queue   {ctx[-6:]} type {ptype} size {size} present {present}  {proc}'))
            elif name == 'DmaPacket/win:Start' and len(p) >= 12:
                ctx, ptype = p[9], p[11]
                running[ctx] = (t, ptype)
                if t0 <= t <= t1:
                    events.append((t, f'start   {ctx[-6:]} type {ptype}  ({owner.get(ctx, "?")})'))
            elif name == 'DmaPacket/win:Stop' and len(p) >= 11:
                ctx, ptype = p[9], p[10]
                if ctx in running:
                    s, _ = running.pop(ctx)
                    a, b = max(s, t0), min(t, t1)
                    if b > a:
                        busy[ctx] += b - a
                if t0 <= t <= t1:
                    events.append((t, f'stop    {ctx[-6:]} type {ptype}'))
            elif name == 'DmaPacket/win:Info' and len(p) >= 11 and t0 <= t <= t1 and p[9].startswith('0x'):
                hwq[p[9]] += 1
    print(f'window {t0:.4f}-{t1:.4f} s ({(t1 - t0) * 1e3:.1f} ms)')
    print('contexts (OS-scheduled DMA packets): owner, packets queued, packet types, time running in the window')
    for ctx in sorted(set(queued) | set(busy), key=lambda c: -busy.get(c, 0)):
        print(f'  {ctx}  {owner.get(ctx, "?")[:40]:40s} queued {queued[ctx]:4d}  types {dict(types[ctx])}  '
              f'running {busy.get(ctx, 0) * 1e3:7.2f} ms')
    print('hardware queues (DmaPacket/Info progress events in the window):', dict(hwq.most_common(8)))
    if show:
        for t, text in sorted(events):
            print(f'  {t:9.5f}  {text}')


if __name__ == '__main__':
    main()
