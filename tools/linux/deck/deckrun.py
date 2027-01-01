"""One automatic run on the Steam Deck. Runs there: the test app (AppRun-test) starts it in place of the game when ~/K2XPC-BTD/auto/next.json is there, so the game is Steam's child and gamescope shows it.
kb/tools/k2xdeck.py on the PC writes that file, starts the app through Steam and fetches what comes out. As k2xauto.py: through the menus to the last checkpoint of a kept save, on a copy; then the views.

next.json: {"name": .., "set": {"KZ_..": ".."}, "seconds": 20, "views": ["still", "swing", "fire"], "save": "heavy-level2", "settings": {"fps": "60"}, "gpu": "auto"}
Out: ~/K2XPC-BTD/auto/out/NAME.json, .log, .pace"""
import json
import math
import os
import re
import shutil
import subprocess
import sys
import threading
import time

ROOT = os.environ.get('KZ_SDK_ROOT', os.path.expanduser('~/K2XPC-BTD'))
AUTO, OUT = os.path.join(ROOT, 'auto'), os.path.join(ROOT, 'auto', 'out')


class Stuck(Exception):
    pass


def userdata(save, settings):
    """A copy for the run: the kept save, the user's settings with this run's changes. The user's own save is only read if none is named."""
    src, dst = os.path.join(ROOT, 'userdata'), os.path.join(AUTO, 'userdata')
    os.makedirs(dst, exist_ok=True)
    shutil.copytree(os.path.join(AUTO, 'saves', save, 'dev_hdd0') if save else os.path.join(src, 'dev_hdd0'), os.path.join(dst, 'dev_hdd0'), dirs_exist_ok=True)
    lines = [x.split() for x in open(os.path.join(src, 'port_settings.txt'), encoding='utf-8') if x.strip()]
    want = dict(settings)
    lines = [[k, want.pop(k, v)] for k, v in lines] + [[k, v] for k, v in want.items()]
    with open(os.path.join(dst, 'port_settings.txt'), 'w', encoding='utf-8') as f:
        f.write(''.join('%s %s\n' % (k, v) for k, v in lines))
    return dst


def screen():
    """The Deck's limit, the screen's rate and tearing as they are now: Steam keeps them per game, so without the game they read otherwise (90, where the game has 60)."""
    try: out = subprocess.run(['xprop', '-root'], env=dict(os.environ, DISPLAY=':0'), capture_output=True, text=True, timeout=5).stdout
    except (OSError, subprocess.SubprocessError): return {}
    want = {'GAMESCOPE_FPS_LIMIT': 'limit', 'GAMESCOPE_DISPLAY_REFRESH_RATE_FEEDBACK': 'hz', 'GAMESCOPE_ALLOW_TEARING': 'tearing'}; r = {}
    for line in out.splitlines():
        k = line.split('(')[0]
        if k in want and '=' in line: r[want[k]] = line.split('=')[1].strip()
    return r


def steamos(*what):
    r = subprocess.run(['steamosctl', *what], capture_output=True, text=True)
    return r.stdout.split(':')[-1].strip()


def gpu_as(how):
    """The graphics clock: 'auto' or MHz. Returns what it was, for the end of the run."""
    was = steamos('get-gpu-performance-level')
    was = steamos('get-manual-gpu-clock') if was == 'manual' else was
    if how == 'auto' or not how.isdigit():
        steamos('set-gpu-performance-level', how)
    else:
        steamos('set-gpu-performance-level', 'manual')
        steamos('set-manual-gpu-clock', how)
    return was


def threads_of(pid):
    """The processor time of each thread so far, s: {number: (name, time)}."""
    tick, out = os.sysconf('SC_CLK_TCK'), {}
    for t in os.listdir('/proc/%d/task' % pid):
        try:
            s = open('/proc/%d/task/%s/stat' % (pid, t)).read()
        except OSError:
            continue
        f = s[s.rindex(')') + 2:].split()
        out[t] = (s[s.index('(') + 1:s.rindex(')')], (int(f[11]) + int(f[12])) / tick)
    return out


PINS = {'main': {'main': {0}}, 'both': {'main': {0, 1}}, 'pair': {'main': {0}, 'gpu queue': {1}}}      # threads by name: their processors; all others keep off these cores (0 and 1 are the two halves of one)


def make_way(pid, cores, nice):
    """All threads of the game on these processors only, or with less of a claim (nice): does the compositor get its turn in time then? New threads take it over from the one that starts them."""
    for t in os.listdir('/proc/%d/task' % pid):
        try:
            if cores:
                os.sched_setaffinity(int(t), cores)
            if nice:
                os.setpriority(os.PRIO_PROCESS, int(t), nice)
        except OSError:
            pass                                                # it has just ended


def turns(pid, how, seconds, rows, stop):
    """Every so many seconds the threads are placed as PINS says, then free again, and so on. rows: when, placed or not, the processor time of each thread so far."""
    free, on = set(range(os.cpu_count())), False
    mine = PINS[how]
    rest = free - {c | 1 for v in mine.values() for c in v} - {c & ~1 for v in mine.values() for c in v}
    while True:
        for t, (name, _) in threads_of(pid).items():
            try:
                os.sched_setaffinity(int(t), (mine.get(name, rest) if on else free))
            except OSError:
                pass
        rows.append((time.monotonic_ns(), on, {k: v for k, v in threads_of(pid).items()}))
        if stop.wait(seconds):
            break
        on = not on


def watch_gpu(rows, stop):
    """Twice a second: when, the graphics clock in MHz, how busy (%), the power of the chip (W), the processor's clocks: the middle one and the highest (MHz)."""
    watts = next((os.path.join('/sys/class/hwmon', d, f) for d in os.listdir('/sys/class/hwmon') for f in ('power1_average', 'power1_input')
                  if os.path.exists(os.path.join('/sys/class/hwmon', d, f)) and open(os.path.join('/sys/class/hwmon', d, 'name')).read().strip() == 'amdgpu'), None)
    cores = ['/sys/devices/system/cpu/cpu%d/cpufreq/scaling_cur_freq' % i for i in range(os.cpu_count())]
    card = next(d for d in ('/sys/class/drm/card0/device', '/sys/class/drm/card1/device') if os.path.exists(d + '/pp_dpm_sclk'))
    while not stop.wait(0.5):
        try:
            m = re.search(r'(\d+)Mhz \*', open(card + '/pp_dpm_sclk').read())
            c = sorted(int(open(f).read()) // 1000 for f in cores)
            rows.append((time.monotonic_ns(), int(m[1]) if m else 0, int(open(card + '/gpu_busy_percent').read()), int(open(watts).read()) / 1e6 if watts else 0, c[len(c) // 2], c[-1]))
        except (OSError, ValueError):
            pass


def disc():
    top = next(x.split(None, 1)[1].strip() for x in open(os.path.join(ROOT, 'k2xpc.cfg'), encoding='utf-8') if x.startswith('scan_folder'))
    for d, dirs, files in os.walk(top):
        if os.path.isfile(os.path.join(d, 'BCUS98116', 'USRDIR', 'EBOOT.elf')):
            return d
        if d.count(os.sep) - top.count(os.sep) > 2:
            dirs[:] = []
    sys.exit('no game folder under ' + top)


def main(program):
    spec = os.path.join(AUTO, 'next.json')
    job = json.load(open(spec, encoding='utf-8'))
    program += '-player' if job.get('player') else '-' + job['program'] if job.get('program') else ''      # program: up, the author's version; prs, the pull requests. Both with the author's game code, and none of our switches
    rel = os.path.expanduser({'rel': '~/K2XPC-BTD-reltest', 'uprel': '~/K2XPC-up131'}[job['program']]) if job.get('program') in ('rel', 'uprel') else ''        # a release as others get it: its AppImage in a folder of its own, with its own game code and none of our switches
    program = os.path.join(rel, 'K2XPC-x86_64.AppImage' if job['program'] == 'uprel' else 'K2XPC-BTD-x86_64.AppImage') if rel else program
    here = os.path.dirname(program)
    os.replace(spec, os.path.join(AUTO, 'current.json'))        # one start only: the next one is the user's again
    os.makedirs(OUT, exist_ok=True)
    name, seconds = job['name'], float(job.get('seconds', 20))
    awake = subprocess.Popen(['systemd-inhibit', '--what=idle:sleep', '--who=k2xdeck', '--why=a test runs', 'sleep', '900'], stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
    user, game, live = userdata(job.get('save'), job.get('settings', {})), disc(), os.path.join(AUTO, 'keys.txt')
    open(live, 'w').close()
    env = dict(os.environ, KZ_DISC=game, KZ_PROGRAMS=os.path.join(ROOT, 'game', 'shaders', 'programs.bin'), KZ_GPU_CACHE=os.path.join(ROOT, 'userdata', 'gpu'), KZ_KBM_LIVE=live, KZ_KBM_LOG='1', KZ_LOG_TIME='1',
               KZ_MUTE='1', KZ_PACE_LOG=os.path.join(OUT, name + '.pace'))
    if job.get('jobs'):                                         # every job of the SPUs and every wait, the last KZ_WAITS_LAST seconds: k2xjobs.py and others read it
        env.update(KZ_WAITS=os.path.join(OUT, name + '.waits'), KZ_WAITS_JOBS='1', KZ_WAITS_HASH='0', KZ_WAITS_LAST='90')
    if job.get('program'):
        for k in [k for k in env if k.startswith('KZ_') and k not in ('KZ_SDK_ROOT', 'KZ_DISC', 'KZ_PROGRAMS', 'KZ_GPU_CACHE', 'KZ_KBM_LIVE', 'KZ_KBM_LOG', 'KZ_LOG_TIME', 'KZ_MUTE', 'KZ_PACE_LOG', 'KZ_WAITS', 'KZ_WAITS_JOBS', 'KZ_WAITS_HASH', 'KZ_WAITS_LAST')]:       # (without --jobs there are none of the last four)
            del env[k]
        env['KZ_GAME_MODULE'], env['KZ_BUGS'] = os.path.join(here, 'k2xpc_game-up.so'), os.path.join(AUTO, 'bugs')      # KZ_BUGS: as the launcher has it for a player
        env['KZ_GPU_CACHE'] = os.path.join(AUTO, 'gpu-' + job['program'])
        if not os.path.isdir(env['KZ_GPU_CACHE']):
            shutil.copytree(os.path.join(ROOT, 'userdata', 'gpu'), env['KZ_GPU_CACHE'])
    if rel:
        del env['KZ_GAME_MODULE']
        env.update(KZ_SDK_ROOT=rel, KZ_PROGRAMS=os.path.join(rel, 'game', 'shaders', 'programs.bin'), KZ_GPU_CACHE=os.path.join(rel, 'userdata', 'gpu'))
    if 'route' in job.get('views', []):
        env['KZ_ROUTE'] = os.path.join(AUTO, 'routes', job.get('route', 'blast.route'))
    env.update(job.get('set', {}))
    gpu_was, gpu, stop = gpu_as(job['gpu']) if job.get('gpu') else None, [], threading.Event()
    threading.Thread(target=watch_gpu, args=(gpu, stop), daemon=True).start()
    lines, lock = [], threading.Lock()
    p = subprocess.Popen([program, os.path.join(game, 'BCUS98116', 'USRDIR', 'EBOOT.elf'), user], env=env, stdout=subprocess.DEVNULL, stderr=subprocess.PIPE)
    result = {'name': name, 'set': job.get('set', {}), 'settings': job.get('settings', {}), 'at': time.strftime('%Y-%m-%d %H:%M:%S'), 'stretches': [], 'ok': False}

    def reader():
        for raw in p.stderr:
            with lock:
                lines.append(raw.decode('utf-8', 'replace').rstrip())
    th = threading.Thread(target=reader, daemon=True)
    th.start()

    def last(pattern):
        with lock:
            for s in reversed(lines):
                m = re.search(pattern, s)
                if m:
                    return m
        return None

    def alive(what):
        if p.poll() is not None:
            m = last('FATAL.*')
            raise Stuck('the game ended while %s%s' % (what, ': ' + m[0][:300] if m else ''))

    def wait(pattern, limit, what):
        end = time.time() + limit
        while time.time() < end:
            if last(pattern):
                return
            alive(what)
            time.sleep(0.1)
        raise Stuck('nothing for %d s while %s' % (limit, what))

    def put(words):
        with open(live, 'w') as f:
            f.write(words)

    def nap(s, what):
        end = time.time() + s
        while time.time() < end:
            alive(what)
            time.sleep(min(0.25, max(0.0, end - time.time())))

    def tap(key, after):
        put(key)
        time.sleep(0.15)
        put('')
        nap(after, 'in the menus')
    ME = r'me (-?[\d.]+) (-?[\d.]+) (-?[\d.]+) looking (-?\d+)'
    try:
        wait('lets the film be skipped', 120, 'starting')
        nap(1, 'starting')
        tap('escape', 1.5)
        for _ in range(30):                                     # title, main menu, CAMPAIGN, CONTINUE
            if last(r'CHECKPNT\.DAT, [0-9]{6,} bytes'):
                break
            tap('space', 2.5)
        else:
            raise Stuck('the menus: the level never loaded')
        wait(r'\] me (?!0\.00 0\.00 0\.00)', 180, 'loading the level')
        for _ in range(int(job.get('skip') or 0)):              # a save that begins with a scene: Enter skips it
            tap('enter', 2.0)
        nap(25, 'settling')
        for view in job.get('views', ['still']):
            m = last(ME)
            x, y, mid = float(m[1]), float(m[2]), float(m[4])
            if job.get('gpu'):                                  # again for each view: Steam puts the game's own profile in force once it has started (1,000 MHz fixed on the evening of 2026-12-28, with 'auto' asked for)
                gpu_as(job['gpu'])
                nap(2, 'the graphics clock')
            if job.get('cores') or job.get('nice'):
                make_way(p.pid, set(job.get('cores') or []), int(job.get('nice') or 0)); nap(2, 'making way')
            before, a = threads_of(p.pid), time.monotonic_ns()
            pins, halt = [], threading.Event()
            if job.get('pin'):
                pinner = threading.Thread(target=turns, args=(p.pid, job['pin'], float(job.get('turn', 9)), pins, halt))
                pinner.start()
            if view == 'still':
                nap(seconds, 'measuring')
            elif view in ('swing', 'fire'):
                while (time.monotonic_ns() - a) / 1e9 < seconds:
                    t = (time.monotonic_ns() - a) / 1e9
                    way = math.radians(mid + (70 if view == 'swing' else 40) * math.sin(t / 9 * 2 * math.pi))
                    put('face/%.2f/%.2f' % (x + 200 * math.sin(way), y + 200 * math.cos(way)) + (' mouse1' if view == 'fire' and t % 3 < 2.5 else ' r' if view == 'fire' and t % 12 > 11 else ''))
                    nap(0.04, 'measuring')
                put('')
            elif view.startswith('round'):                      # once around in the seconds, evenly; round/-60/20: from there to there and back, in degrees of the log. The way it looks at any time: from the stretch's start (result: 'round')
                w = [float(q) for q in view.split('/')[1:]]
                while (time.monotonic_ns() - a) / 1e9 < seconds:
                    q = (time.monotonic_ns() - a) / 1e9 / seconds
                    deg = mid + 360 * q if len(w) < 2 else w[0] + (w[1] - w[0]) * (1 - abs(2 * q - 1))
                    way = math.radians(deg)
                    put('face/%.2f/%.2f' % (x + 200 * math.sin(way), y + 200 * math.cos(way)))
                    result.setdefault('round', []).append((time.monotonic_ns(), round(deg, 1)))
                    nap(0.04, 'measuring')
                put('')
            elif view == 'route':                               # what somebody played on the PC (k2xroute.py), from its save: route-canisters and blast.route: an explosion
                put('route')
                wait(r'route: done', 150, 'playing the route')
                put('')
            else:
                raise Stuck('no such view: ' + view)
            b, after = time.monotonic_ns(), threads_of(p.pid)
            halt.set()
            if job.get('pin'):
                pinner.join()
            used = sorted(((n, round((t - before.get(k, (n, 0))[1]) / ((b - a) / 1e9), 3)) for k, (n, t) in after.items()), key=lambda x: -x[1])
            result['stretches'].append({'screen': screen(), 'gpu_level': steamos('get-gpu-performance-level'), 'pins': [(t, on, {k: [n, s] for k, (n, s) in th.items()}) for t, on, th in pins], 'view': view, 'from': a, 'to': b, 'threads': [u for u in used if u[1] >= .005]})      # of one processor thread, 1.0 is all of it
            nap(2, 'between two views')
        put('quit')
        p.wait(60)
        result['ok'] = True
    except (Stuck, subprocess.TimeoutExpired) as e:
        result['why'] = str(e)
    finally:
        if p.poll() is None:
            put('quit')
            try:
                p.wait(20)
            except subprocess.TimeoutExpired:
                p.kill()                                        # our own process
        awake.terminate()
        stop.set()
        if gpu_was:
            gpu_as(gpu_was)
        result['gpu'], result['gpu_was'] = gpu, gpu_was
    th.join(10)
    result['exit'] = p.returncode
    with open(os.path.join(OUT, name + '.log'), 'w', encoding='utf-8') as f:
        f.write('\n'.join(lines))
    with open(os.path.join(OUT, name + '.json'), 'w', encoding='utf-8') as f:
        json.dump(result, f)


main(sys.argv[1])
