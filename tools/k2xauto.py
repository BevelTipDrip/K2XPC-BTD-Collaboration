"""Runs the game by itself: into the level of the save, one view, turned by 180 degrees the other, out again. For comparisons.

    py -3.14 kb/tools/k2xauto.py run NAME [--set KZ_A=1,KZ_B=2] [--seconds 30] [--views smoky,light] [--jobs] [--shots 1]
    py -3.14 kb/tools/k2xauto.py ab NAME --a "KZ_ASIDE=2" --b "KZ_ASIDE=1" [--rounds 1] [--common "..."] [--seconds 30]
    py -3.14 kb/tools/k2xauto.py ab NAME --arm base= --arm split=KZ_RAY_SPLIT=32 --arm "both=KZ_A=1,KZ_B=2" [--common ...]    (more than two)
    py -3.14 kb/tools/k2xauto.py report NAME [NAME ...]

**It starts the game: only with the user's go, and only while the PC is free** (AGENTS.md). ab takes turns, a b b a a b ..., so that
warmth and what else goes on hits both alike. The steps are the user's (2026-12-23): Escape in the film, then Space until the level
loads; the heavy and the light view lie 180 degrees apart. Keys go in through the runtime (KZ_KBM_LIVE, as upstream's
tools/bench/sands.py does), the steps follow the game's log, which comes through a pipe and never touches the disk while frames run.

The player build, with its window and the settings of <package>/userdata, but on copies: <captures>/auto/userdata holds a copy of
the save, made anew for each run, so nothing the game writes reaches the user's. Muted. Results: <captures>/auto/NAME.json (the
stretches, on the clock of the waits), .log, waits/auto-NAME.waits. Do not touch mouse or keyboard meanwhile.
Written 2026-12-23. Needs numpy; Windows.
"""
import argparse
import struct
import ctypes
import json
import math
import os
import random
import re
import shutil
import subprocess
import sys
import threading
import time

HERE = os.path.dirname(os.path.abspath(__file__))
WORK = os.path.normpath(os.path.join(HERE, '..', '..'))
CODE = os.path.join(WORK, 'K2XPC-BTD-Collaboration')
PACKAGE = os.path.join(CODE, 'build', 'package', 'K2XPC')
NOW = os.path.join(WORK, 'K2XPC-upstream', 'build', 'package', 'play-names')   # the version we play now (k2xplay.py)
EXE = os.environ.get('K2X_EXE') or (NOW if os.path.isdir(NOW) else PACKAGE)   # another package to run, such as one of plain upstream code; the save and the settings are still PACKAGE's
PIPE = r'\\.\pipe\k2xauto-frames'          # upstream's KZ_FRAMES, the time of every flip: into a pipe, so that nothing is written to the disk meanwhile
DISC = os.path.join(WORK, 'Game Files', 'BCUS98116-[Killzone2]')
OUT = os.path.join(os.environ.get('K2X_CAPTURES') or os.path.join(WORK, 'captures'), 'auto')
WAITS = os.path.join(os.path.dirname(OUT), 'waits')
sys.path.insert(0, HERE)
sys.dont_write_bytecode = True


class Stuck(Exception):
    pass


def settings(text):
    out = {}
    for item in filter(None, (x.strip() for x in (text or '').split(','))):
        if not re.fullmatch(r'KZ_[A-Z0-9_]+=.*', item):
            sys.exit('not KZ_NAME=value: ' + item)
        k, v = item.replace(';', ',').split('=', 1)      # KZ_GPU_PASSES=42;4;FILE: a switch with commas of its own
        out[k] = v
    return out


def running():
    """K2XPC as a game. The player of SPU jobs (k2xtapes.py) has the same name, as the game code asks for it, and does not count."""
    t = subprocess.run(['tasklist', '/FO', 'CSV', '/NH'], capture_output=True, text=True, errors='replace').stdout.lower()
    names = [n for n in ('k2xpc.exe', 'kz2.exe') if '"%s"' % n in t]
    if not names:
        return []
    q = "Get-CimInstance Win32_Process -Filter \"Name='K2XPC.exe' or Name='kz2.exe'\" | ForEach-Object { $_.Name + ' ' + $_.CommandLine }"
    o = subprocess.run(['powershell', '-NoProfile', '-Command', q], capture_output=True, text=True, errors='replace').stdout
    return [x.split()[0].lower() for x in o.split('\n') if x.strip() and '--play-tapes' not in x]


def fresh_userdata():
    """The save and the settings as they are now; the caches stay from run to run."""
    src, dst = os.path.join(PACKAGE, 'userdata'), os.path.join(OUT, 'userdata')
    os.makedirs(dst, exist_ok=True)
    for name in ('dev_hdd1', 'gpu'):
        if not os.path.isdir(os.path.join(dst, name)) and os.path.isdir(os.path.join(src, name)):
            shutil.copytree(os.path.join(src, name), os.path.join(dst, name))
    old = os.path.join(dst, 'dev_hdd0')
    if os.path.isdir(old):
        shutil.rmtree(old)
    keep = os.environ.get('K2X_SAVE')                              # K2X_SAVE=heavy-level2 or corinth-sands: a save kept in <captures>/saves, else the user's own as it is now
    shutil.copytree(os.path.join(os.path.dirname(OUT), 'saves', keep, 'dev_hdd0') if keep else os.path.join(src, 'dev_hdd0'), old)
    for name in ('port_settings.txt', 'controls.txt'):
        if os.path.isfile(os.path.join(src, name)):
            shutil.copy(os.path.join(src, name), dst)
    want = dict(x.split('=') for x in os.environ.get('K2X_SETTINGS', '').split(',') if x)      # K2X_SETTINGS=lod=100,msaa=4: PC SETTINGS of this run, in the copy only
    if want:
        f = os.path.join(dst, 'port_settings.txt')
        lines = [x.split() for x in open(f, encoding='utf-8') if x.strip()]
        lines = [[k, want.pop(k, v)] for k, v in lines] + [[k, v] for k, v in want.items()]
        with open(f, 'w', encoding='utf-8', newline='\n') as o:
            o.write(''.join('%s %s\n' % (k, v) for k, v in lines))
    return dst


def window_of(pid):
    u = ctypes.windll.user32
    found = []

    @ctypes.WINFUNCTYPE(ctypes.c_bool, ctypes.c_void_p, ctypes.c_void_p)
    def each(h, _):
        p = ctypes.c_ulong()
        u.GetWindowThreadProcessId(ctypes.c_void_p(h), ctypes.byref(p))
        if p.value == pid and u.IsWindowVisible(ctypes.c_void_p(h)):
            found.append(h)
        return True
    u.EnumWindows(each, None)
    return found[0] if found else None


def close_screen_saver():
    """A screen saver runs on a desktop of its own, which input from this one does not reach. Closed as Microsoft describes it
    (KB140723): WM_CLOSE to its windows; a thread of its own, because only one without windows may change desktops."""
    def work():
        u = ctypes.windll.user32
        u.OpenDesktopW.restype = ctypes.c_void_p
        d = u.OpenDesktopW('Screen-saver', 0, False, 0x0001 | 0x0040 | 0x0080 | 0x0100)  # read, enumerate, write, switch
        if not d:
            return

        @ctypes.WINFUNCTYPE(ctypes.c_bool, ctypes.c_void_p, ctypes.c_void_p)
        def each(h, _):
            if u.IsWindowVisible(ctypes.c_void_p(h)):
                u.PostMessageW(ctypes.c_void_p(h), 0x0010, 0, 0)
            return True
        u.EnumDesktopWindows(ctypes.c_void_p(d), each, None)
        u.CloseDesktop(ctypes.c_void_p(d))
    t = threading.Thread(target=work)
    t.start()
    t.join(5)


# Who touched the PC last: a person or this program? The user, 2026-12-23, to "start the game automatically [...] when nobody has touched the PC for 10 minutes": yes.
AWAY = float(os.environ.get('K2X_AWAY', 600))                 # K2X_AWAY=5: when the user has just said that runs may start


def last_input():
    class Last(ctypes.Structure):
        _fields_ = [('size', ctypes.c_uint), ('tick', ctypes.c_uint)]
    x = Last(ctypes.sizeof(Last), 0)
    ctypes.windll.user32.GetLastInputInfo(ctypes.byref(x))
    return x.tick


def known():
    try:
        with open(os.path.join(OUT, 'own_input.json')) as f:
            return json.load(f)
    except (OSError, ValueError):
        return {'own': -1, 'person': None}


def person():
    """The tick of a person's last input: the last of all, unless that was ours."""
    k, x = known(), last_input()
    return k['person'] if x == k['own'] and k['person'] is not None else x


def away():
    return ((ctypes.windll.kernel32.GetTickCount() - person()) & 0xFFFFFFFF) / 1000


def by_us(send):
    p = person()
    send()
    time.sleep(0.05)
    os.makedirs(OUT, exist_ok=True)
    with open(os.path.join(OUT, 'own_input.json'), 'w') as f:
        json.dump({'own': last_input(), 'person': p}, f)


def wait_until_away():
    said = False
    while away() < AWAY:
        if not said:
            print('somebody was here %.0f s ago: waiting until it is %d' % (away(), AWAY), flush=True)
            said = True
        time.sleep(5)


def still_here():
    """F24, a key no program listens to: the screen saver and the monitor's sleep count from the last input."""
    def key():
        ctypes.windll.user32.keybd_event(0x87, 0, 0, 0)
        ctypes.windll.user32.keybd_event(0x87, 0, 2, 0)
    by_us(key)


def wake_screen():
    """The screen has to be on: Windows treats a window that nobody sees differently (the user, 2026-12-23)."""
    ctypes.windll.kernel32.SetThreadExecutionState(0x80000000 | 0x2 | 0x1)  # until this program ends: display and system needed
    for k in range(40):
        if k % 8 == 0:
            close_screen_saver()
            time.sleep(0.5)
            by_us(lambda: [ctypes.windll.user32.mouse_event(0x0001, dx, 0, 0, 0) for dx in (40, -40)])
            still_here()
        if screen_on():
            time.sleep(2)
            return True
        time.sleep(0.5)
    return False


def screen_on():
    try:
        from PIL import ImageGrab
        ImageGrab.grab((0, 0, 64, 64))
        return True
    except Exception:
        return False


def in_front(pid):
    p = ctypes.c_ulong()
    u = ctypes.windll.user32
    u.GetForegroundWindow.restype = ctypes.c_void_p
    u.GetWindowThreadProcessId(ctypes.c_void_p(u.GetForegroundWindow()), ctypes.byref(p))
    return p.value == pid


def picture(path):
    try:
        from PIL import ImageGrab
        im = ImageGrab.grab()
        im.thumbnail((1280, 720))
        im.convert('RGB').save(path, quality=80)
    except Exception as e:  # a picture is only for looking
        print('  no picture:', e)


def listen(into):
    """The other end of KZ_FRAMES."""
    k = ctypes.WinDLL('kernel32', use_last_error=True)
    k.CreateNamedPipeW.restype = ctypes.c_void_p
    h = ctypes.c_void_p(k.CreateNamedPipeW(PIPE, 1, 0, 1, 0, 1 << 20, 0, None))   # inbound, bytes, blocking

    def take():
        k.ConnectNamedPipe(h, None)
        buf, got, rest = ctypes.create_string_buffer(1 << 16), ctypes.c_ulong(), b''
        while k.ReadFile(h, buf, len(buf), ctypes.byref(got), None) and got.value:
            rest += buf.raw[:got.value]
            whole = len(rest) & ~7
            into.extend(struct.unpack('<%dQ' % (whole // 8), rest[:whole]))
            rest = rest[whole:]
        k.CloseHandle(h)
    threading.Thread(target=take, daemon=True).start()


CDB = r'C:\Program Files (x86)\Windows Kits\10\Debuggers\x64\cdb.exe'


def stacks(pid, to):
    """Where every thread stands, of a game that no longer answers: read only, it goes on afterwards."""
    if os.path.exists(CDB):
        try:
            with open(to, 'w') as f:
                subprocess.run([CDB, '-pv', '-p', str(pid), '-lines', '-c', '~*k 40; qd'], stdout=f, stderr=subprocess.STDOUT, timeout=90)
        except (OSError, subprocess.TimeoutExpired):
            pass


ROUTES = {'blast': 'route-canisters', 'balcony': 'route-balcony', 'spikes': 'route-spikes', 'blood-fight': 'route-blood-fight', 'stress': 'route-stress'}      # the known good ones and the save each begins from: docs/test-scenes.md


def right_route(views):  # before the game is started: the others there are recordings as they came, or steps on the way
    for v in views:
        if v.startswith('route/') and not os.environ.get('K2X_ANY_ROUTE'):       # K2X_ANY_ROUTE=1: a new one is tried
            if v[6:] not in ROUTES:
                raise SystemExit('%s is not a known good route (%s): docs/test-scenes.md' % (v, ', '.join(sorted(ROUTES))))
            if os.environ.get('K2X_SAVE') != ROUTES[v[6:]]:
                raise SystemExit('%s begins from the save %s, not %s' % (v, ROUTES[v[6:]], os.environ.get('K2X_SAVE')))


def run(name, env_set, seconds=30, views=('smoky', 'light'), jobs=False, shots=0):
    busy = running()
    if busy:
        sys.exit('%s is running: close it first' % ', '.join(busy))
    wait_until_away()
    while running():                                       # started meanwhile, and left alone
        time.sleep(20)
        wait_until_away()
    if not wake_screen():
        sys.exit('the screen does not wake (locked?): not started')
    os.makedirs(OUT, exist_ok=True)
    os.makedirs(WAITS, exist_ok=True)
    right_route(views)
    user = fresh_userdata()
    live = os.path.join(OUT, 'keys.txt')
    open(live, 'w').close()
    waits = os.path.join(WAITS, 'auto-%s.waits' % name)
    env = dict(os.environ, KZ_DISC=DISC, KZ_PROGRAMS=os.path.join(EXE, 'game', 'shaders', 'programs.bin'), KZ_GPU_CACHE=os.path.join(user, 'gpu'),
               KZ_KBM_LIVE=live, KZ_KBM_LOG='1', KZ_LOG_TIME='1', KZ_MUTE='1', KZ_WAITS=waits, KZ_WAITS_JOBS='1' if jobs else '0', KZ_WAITS_HASH='0', KZ_TRANSFERS=os.path.join(OUT, name + '.csv'))
    env.update(env_set)
    exe, flips = os.path.join(EXE, os.environ.get('K2X_PROGRAM', 'K2XPC.exe')), []      # K2X_PROGRAM=kz2.exe: a development build, with function names
    for v in views:
        if v.startswith('route/'):
            env['KZ_ROUTE'] = os.path.join(os.path.dirname(OUT), 'routes', v[6:] + '.route')
    if EXE != PACKAGE:
        env['KZ_FRAMES'] = PIPE
        if os.environ.get('K2X_COUNTS'):
            env['KZ_PGO_OUT'] = os.environ['K2X_COUNTS']
        env.setdefault('KZ_BUGS', os.path.join(OUT, 'bugs'))   # as the launcher has it for a player: the registers are followed for a recording with F9
        for k in ('KZ_WAITS', 'KZ_WAITS_JOBS', 'KZ_WAITS_HASH', 'KZ_TRANSFERS') if not os.environ.get('K2X_RECORD') else ():   # nothing of ours records (K2X_RECORD=1: a test version of our build does)
            env.pop(k, None)
        listen(flips)
    for k in [k for k, v in env.items() if k.startswith('KZ_') and v == '-']:      # --set KZ_BUGS=-: without it
        del env[k]
    lines, lock, here = [], threading.Lock(), [time.time()]
    refresh = subprocess.Popen([sys.executable, '-B', os.path.join(os.path.dirname(os.path.abspath(__file__)), 'k2xrefresh.py'), os.path.join(OUT, name + '.refresh.npy')], stdin=subprocess.PIPE) if os.environ.get('K2X_REFRESH') else None      # K2X_REFRESH=1: every refresh of the monitor, noted from outside of the game
    command, traced = [exe, os.path.join(DISC, 'BCUS98116', 'USRDIR', 'EBOOT.elf'), user], os.environ.get('K2X_NGFX')
    if traced:                                              # K2X_NGFX="--start-after-ms 100000 --limit-to-frames 5 ..": under Nsight Graphics' GPU Trace; what it finds goes to captures/ngfx/NAME
        import shutil
        flat, err = os.path.join(os.environ['LOCALAPPDATA'], 'Temp', 'k2xngfx'), os.path.join(OUT, name + '.err')
        os.makedirs(flat, exist_ok=True)
        shutil.copy(os.path.join(os.path.dirname(os.path.abspath(__file__)), 'k2xngfx_launch.py'), os.path.join(flat, 'launch.py'))
        with open(os.path.join(flat, 'spec.json'), 'w', encoding='utf-8') as f:
            json.dump({'run': command, 'cwd': EXE, 'err': err}, f)
        open(err, 'wb').close(); os.makedirs(os.path.join(flat, name), exist_ok=True)
        ngfx = r'C:\Program Files\NVIDIA Corporation\Nsight Graphics 2026.3.1\host\windows-desktop-nomad-x64\ngfx.exe'
        p = subprocess.Popen([ngfx, '--activity', 'GPU Trace Profiler', '--exe', sys.executable, '--args', os.path.join(flat, 'launch.py'), '--output-dir', os.path.join(flat, name)] + traced.split(),
                             env=env, stdout=open(os.path.join(OUT, name + '.ngfx.txt'), 'wb'), stderr=subprocess.STDOUT)
    else:
        p = subprocess.Popen(command, cwd=EXE, env=env, stdout=subprocess.DEVNULL, stderr=subprocess.PIPE)

    def tail(path):
        with open(path, 'rb') as f:
            rest = b''
            while True:
                b = f.read()
                rest += b
                *whole, rest = rest.split(b'\n')
                yield from whole
                if not b:
                    if p.poll() is not None and not running():
                        return
                    time.sleep(0.05)

    def reader():
        for raw in tail(err) if traced else p.stderr:
            with lock:
                lines.append((time.perf_counter_ns(), raw.decode('utf-8', 'replace').rstrip()))
    th = threading.Thread(target=reader, daemon=True)
    th.start()
    began, who = time.time(), person()
    result = {'name': name, 'set': env_set, 'code': subprocess.run(['git', '-C', CODE, 'rev-parse', '--short', 'HEAD'], capture_output=True, text=True).stdout.strip(),
              'at': time.strftime('%Y-%m-%d %H:%M:%S'), 'stretches': [], 'waits': waits, 'screen': True}

    def find(pattern, since=0):
        with lock:
            for k in range(since, len(lines)):
                m = re.search(pattern, lines[k][1])
                if m:
                    return k, m
        return None

    def last(pattern):
        with lock:
            for t, s in reversed(lines):
                m = re.search(pattern, s)
                if m:
                    return m
        return None

    def alive(what):
        if p.poll() is not None:
            f = find('FATAL')
            raise Stuck('the game ended while %s%s' % (what, ': ' + lines[f[0]][1][:300] if f else ''))
        if person() != who and not os.environ.get('K2X_OTHER_INPUT'):      # K2X_OTHER_INPUT=1: another script of ours moves the mouse meanwhile
            raise Stuck('somebody is at the PC: stopped while %s' % what)

    def wait(pattern, limit, what, since=0):
        t = time.time()
        while time.time() - t < limit:
            f = find(pattern, since)
            if f:
                return f
            alive(what)
            time.sleep(0.05)
        raise Stuck('nothing for %d s while %s' % (limit, what))

    def put(words):
        for _ in range(200):
            try:
                with open(live, 'w') as f:
                    f.write(words)
                return
            except OSError:
                time.sleep(0.005)

    def tap(key, after):
        put(key)
        time.sleep(0.15)
        put('')
        time.sleep(after)

    def nap(s, what):
        end = time.time() + s
        while time.time() < end:
            alive(what)
            if time.time() - here[0] > 20:
                here[0] = time.time()
                still_here()
            time.sleep(min(0.25, max(0.0, end - time.time())))
    try:
        wait('lets the film be skipped', 90, 'starting')
        time.sleep(1.0)
        tap('escape', 1.5)
        since = 0
        if os.environ.get('K2X_MISSION'):                      # K2X_MISSION=0/6: MISSION SELECT, that mission and section, both counted from 0 (needs KZ_TEST_UNLOCK=1); a picture of each menu
            mission, section = map(int, os.environ['K2X_MISSION'].split('/'))
            keys = ['space', 'space', 'space', 'down', 'space'] + ['down'] * mission + ['space'] + ['down'] * section + ['space', 'space']
            for n, k in enumerate(keys):
                tap(k, 0.6 if k == 'down' else 2.6)
                if k == 'space':
                    picture(os.path.join(OUT, '%s-menu%d.jpg' % (name, n)))
            for _ in range(60):                                # loading; a scene at the start is skipped
                alive('loading the section')
                if last(r'me (?!0\.00 0\.00 0\.00)') and not find('a cut scene', max(0, len(lines) - 400)):
                    break
                tap('enter', 1.5)
        for _ in range(0 if os.environ.get('K2X_MISSION') else 25):                                    # title, main menu, CAMPAIGN, CONTINUE
            alive('in the menus')
            if find(r'CHECKPNT\.DAT, [0-9]{6,} bytes', since):
                break
            tap('space', 2.0)
        else:
            if not os.environ.get('K2X_MISSION'):
                raise Stuck('the menus: the level never loaded')
        k = 0 if os.environ.get('K2X_MISSION') else wait(r'CHECKPNT\.DAT, [0-9]{6,} bytes', 5, 'loading')[0]
        wait(r'\] me (?!0\.00 0\.00 0\.00)', 120, 'loading the level', k)      # the player stands somewhere
        for _ in range(8 if os.path.basename(os.environ.get('K2X_SAVE') or '') in ('blood-meridian', 'route-blood-fight') else 0):      # the same scene, from the save kept of it
            tap('enter', 2.0)
        if os.environ.get('K2X_MISSION'):                      # a mission begins with a scene (Blood Meridian's lasts over a minute): skipped until the frame rate is no longer that of one
            for _ in range(20):
                m = last(r'frame rate: .*')
                if not m or 'for a cut scene' not in m[0]:
                    break
                tap('enter', 2.0)
        nap(20, 'settling')
        h = window_of(p.pid)
        if h and not in_front(p.pid):
            ctypes.windll.user32.SetForegroundWindow(ctypes.c_void_p(h))
            time.sleep(1)
        result['front'] = in_front(p.pid)
        for n, view in enumerate(views):
            if n and view not in ('swing', 'slow', 'walk', 'fire', 'flick', 'pause') and not view.startswith(('at/', 'hold', 'route/', 'pan/')):
                m = last(r'me (-?[\d.]+) (-?[\d.]+) (-?[\d.]+) looking (-?\d+)')
                if not m:
                    raise Stuck('the log has no place to turn from')
                x, y, way = float(m[1]), float(m[2]), math.radians(float(m[4]) + 180)
                put('face/%.2f/%.2f' % (x + 200 * math.sin(way), y + 200 * math.cos(way)))
                nap(4, 'turning')
                put('')
                nap(4, 'settling')
            m = last(r'me .* looking (-?\d+)')
            if os.environ.get('K2X_WINDOW') and h:                 # everything that makes the swapchain new: a window and back (F11) twice, minimised and back
                for vk in (0x7A, 0x7A, 0x7A, 0x7A):
                    for msg in (0x100, 0x101):
                        ctypes.windll.user32.PostMessageW(ctypes.c_void_p(h), msg, vk, 0x00570001 if msg == 0x100 else 0xC0570001)
                    nap(2, 'changing the window')
                ctypes.windll.user32.ShowWindow(ctypes.c_void_p(h), 6)
                time.sleep(2)
                ctypes.windll.user32.ShowWindow(ctypes.c_void_p(h), 9)
                ctypes.windll.user32.SetForegroundWindow(ctypes.c_void_p(h))
                nap(3, 'coming back')
            for _ in range(int(os.environ.get('K2X_F9', 0)) if h else 0):     # so many recordings of two frames (game data: never into git)
                for msg in (0x100, 0x101):
                    ctypes.windll.user32.PostMessageW(ctypes.c_void_p(h), msg, 0x78, 0x00430001 if msg == 0x100 else 0xC0430001)
                    time.sleep(0.1)
                nap(3, 'recording')
            if shots:
                for i in range(shots):                         # before the measuring; one a second
                    picture(os.path.join(OUT, '%s-%s%s.jpg' % (name, view, i or '')))
                    nap(1 if i + 1 < shots else 2, 'settling')
            a = time.perf_counter_ns()
            if n == 0 and os.environ.get('K2X_COUNTS'):       # K2X_COUNTS=FILE: a build that counts how often each path runs (KZ_PGO_RT=gen) does so in the views alone
                open(os.environ['K2X_COUNTS'] + '.start', 'w').close()
            if view in ('swing', 'slow', 'walk', 'fire') and m:        # fire: turns like walk and shoots, 2.5 of 3 s (hits make and delete particle systems). walk: also a second and a half to one side and as long to the other: things come out from behind corners. the view goes 70 degrees to each side and back in 8 s: what is on the screen changes all the time, as in play
                f = last(r'me (-?[\d.]+) (-?[\d.]+) (-?[\d.]+) looking (-?\d+)')
                x, y, mid = float(f[1]), float(f[2]), float(f[4])
                while time.perf_counter_ns() - a < seconds * 1e9:
                    turned = (time.perf_counter_ns() - a) / 1e9
                    way = math.radians(mid + (70 if view in ('swing', 'slow') else 40) * math.sin((time.perf_counter_ns() - a) / (36e9 if view == 'slow' else 9e9) * 2 * math.pi))   # at most 49 degrees a second, slow: 12. Not a multiple of the four seconds of a test switch: with 8 s it was on only while the view came back
                    put('face/%.2f/%.2f' % (x + 200 * math.sin(way), y + 200 * math.cos(way)) + ('' if view in ('swing', 'slow') else (' mouse1' if turned % 3 < 2.5 else ' r' if turned % 12 > 11 else '') if view == 'fire' else ' a' if turned % 3 < 1.5 else ' d'))
                    nap(0.03, 'measuring')
                put('')
            elif view == 'flick':                             # stands and turns a little to and fro, at gaps of 0.5 to 0.9 s: from the movement to the picture (k2xlatency.py)
                k = 0
                while time.perf_counter_ns() - a < seconds * 1e9:
                    put('look/%d/0' % (2500 if k % 2 == 0 else -2500))
                    nap(0.06, 'measuring')
                    put('')
                    nap(0.44 + random.random() * 0.4, 'measuring')
                    k += 1
            elif view == 'pause':                             # four seconds of play, four of the pause menu, and so on (tools/k2xmenus.py)
                while time.perf_counter_ns() - a < seconds * 1e9:
                    nap(4, 'measuring')
                    tap('escape', 0)
                    nap(4, 'measuring')
                    tap('escape', 0)
                nap(2, 'measuring')
            elif view.startswith('pan/'):                     # pan/COUNTS/REPORTS: a steady pan through Windows, as a mouse sends it (k2xpan.py), for the seconds; pan/clicks: the buttons and the wheel
                w = view.split('/')[1:]
                by_us(lambda: print('  ' + (subprocess.run([sys.executable, '-B', os.path.join(os.path.dirname(os.path.abspath(__file__)), 'k2xpan.py')] + ([w[0], w[1] if len(w) > 1 else '1000', str(seconds)] if w[0] != 'clicks' else ['clicks']), capture_output=True, text=True).stdout.strip() or 'clicked'), flush=True))
            elif view.startswith('route/'):                   # route/NAME: what somebody played (k2xroute.py), then still for the seconds; only what comes after the route is measured
                k = len(lines)
                put('route')
                if shots:                                     # before its end: with the keys that are still held
                    wait(r'route: \d+ places', 60, 'starting the route', k)
                    began, long = time.time(), float(re.search(r'route: \d+ places, .* ([\d.]+) s', ' '.join(str(x) for x in lines[k:])).group(1))
                    for i in range(shots):                    # one a second, the last just before its end, or from K2X_SHOT_AT seconds on
                        time.sleep(max(0.0, began + float(os.environ.get('K2X_SHOT_AT') or max(0.0, long - shots)) + i - time.time()))
                        picture(os.path.join(OUT, '%s-route-%d.jpg' % (name, i)))
                wait(r'route: done', 60 + os.path.getsize(env['KZ_ROUTE']) / 4000, 'playing the route', k)
                m = last(r'me .* looking (-?\d+)')
                if shots:
                    picture(os.path.join(OUT, '%s-route.jpg' % name))
                a = time.perf_counter_ns()
                nap(seconds, 'measuring')
                put('')
            elif view == 'hold':                              # finds a way: does what captures/auto/hold.txt says (lines "words|seconds"), takes a picture, waits for the next; "end" ends it
                todo, step = os.path.join(OUT, 'hold.txt'), 0
                while time.perf_counter_ns() - a < seconds * 1e9:
                    nap(0.2, 'held')
                    if not os.path.exists(todo):
                        continue
                    text = open(todo, encoding='utf-8').read()
                    os.remove(todo)
                    if text.strip() == 'end':
                        break
                    for line in text.split('\n'):
                        if '|' in line:
                            put(line.split('|')[0])
                            nap(float(line.split('|')[1]), 'steered')
                    put('')
                    nap(0.4, 'settling')
                    step += 1
                    picture(os.path.join(OUT, '%s-hold-%02d.jpg' % (name, step)))
                    here_now = last(r'me (-?[\d.]+) (-?[\d.]+) (-?[\d.]+) looking (-?\d+)')
                    open(os.path.join(OUT, 'hold.done'), 'w').write('%d: %s' % (step, here_now[0] if here_now else '?'))
            elif view.startswith('at/'):                      # at/X/Y/X/Y..: shoots at these places of the map one after the other, up and down over them, for half of the time; then looks at the first one and stands still
                spots = [float(v) for v in view.split('/')[1:]]
                spots = list(zip(spots[::2], spots[1::2]))
                for i in range(shots):                         # what stands there, before the first shot
                    put('face/%.2f/%.2f' % spots[i % len(spots)])
                    nap(3, 'turning')
                    picture(os.path.join(OUT, '%s-at-%d.jpg' % (name, i)))
                while time.perf_counter_ns() - a < seconds * 5e8:
                    t = (time.perf_counter_ns() - a) / 1e9
                    x, y = spots[int(t / 3) % len(spots)]
                    put('face/%.2f/%.2f look/0/%d' % (x, y, 60 if t % 6 < 3 else -60) + (' mouse1' if t % 1.5 < 1.1 and t > 2 else ' r' if t % 12 > 11.6 else ''))
                    nap(0.03, 'shooting')
                put('face/%.2f/%.2f' % spots[0])
                if shots:
                    nap(2, 'turning')
                    picture(os.path.join(OUT, '%s-at-after.jpg' % name))
                nap(seconds / 2, 'measuring')
                put('')
            else:
                if os.environ.get('K2X_F8') and n == len(views) - 1:         # K2X_F8=1: the recorder's key is pressed in the middle of the last view (KZ_WAITS_LAST)
                    nap(seconds / 2, 'measuring')
                    by_us(lambda: (ctypes.windll.user32.keybd_event(0x77, 0x42, 0, 0), time.sleep(0.12), ctypes.windll.user32.keybd_event(0x77, 0x42, 2, 0)))
                    nap(seconds / 2, 'measuring')
                else:
                    nap(seconds, 'measuring')
            result['stretches'].append({'view': view, 'from': a, 'to': time.perf_counter_ns(), 'looking': int(m[1]) if m else None})
        result['front_at_end'] = in_front(p.pid)
        if os.environ.get('K2X_COUNTS'):
            open(os.environ['K2X_COUNTS'] + '.stop', 'w').close()
            wait(r'pgo: written', 30, 'writing the counts')
        put('quit')
        try:
            p.wait(60)
        except subprocess.TimeoutExpired:
            raise Stuck('it did not quit')
        result['ok'] = True
    except Stuck as e:
        result['ok'], result['why'] = False, str(e)
        if p.poll() is None:
            picture(os.path.join(OUT, name + '-stuck.jpg'))
            stacks(p.pid, os.path.join(OUT, name + '-stuck.txt'))
            with lock, open(os.path.join(OUT, name + '-stuck.log'), 'w', encoding='utf-8') as f:
                f.write('\n'.join('%.3f %s' % ((t - time.perf_counter_ns()) / 1e9, x) for t, x in lines))
            put('quit')
            try:
                p.wait(15)
            except subprocess.TimeoutExpired:
                p.kill()                                       # our own process
    finally:
        if p.poll() is None and not isinstance(sys.exc_info()[1], Stuck):       # an error of this script must not leave our game open (2026-12-26: it stood there for ten minutes)
            put('quit')
            try:
                p.wait(20)
            except subprocess.TimeoutExpired:
                p.kill()                                       # our own process
        put('')
    if refresh:
        refresh.communicate(b'\n', 15)
    th.join(10)
    result['screen_at_end'] = screen_on()
    result['took'] = round(time.time() - began, 1)
    result['exit'] = p.returncode
    if EXE != PACKAGE:
        time.sleep(0.5)
        result['exe'], result['flips'] = os.path.basename(EXE), os.path.join(OUT, name + '.flips')
        with open(result['flips'], 'wb') as f:
            f.write(struct.pack('<%dQ' % len(flips), *flips))
    with open(os.path.join(OUT, name + '.log'), 'w', encoding='utf-8') as f:
        f.write('\n'.join(s for _, s in lines))
    with open(os.path.join(OUT, name + '.json'), 'w', encoding='utf-8') as f:
        json.dump(result, f, indent=1)
    print('%s: %s, %.0f s%s' % (name, 'ok' if result['ok'] else 'STUCK: ' + result['why'], result['took'], ('' if result['screen_at_end'] else ', THE SCREEN WAS OFF AT THE END') + ('' if result.get('front', True) else ', its window was not in front')))
    return result


def measure(name):
    import numpy as np
    import k2xjobs as K
    with open(os.path.join(OUT, name + '.json'), encoding='utf-8') as f:
        r = json.load(f)
    if r['ok'] and r.get('flips'):                                 # a package without our recorder: flips only, nothing about the presents or the card
        t = np.fromfile(r['flips'], '<u8').astype(np.int64)
        out = []
        for s in r['stretches']:
            d = np.diff(t[(t >= s['from']) & (t < s['to'])]) / 1e6
            low = lambda p: 1000 / float(np.percentile(d, p))
            none = float('nan')
            out.append({'view': s['view'], 'frames': len(d), 'p50': float(np.median(d)), 'p99': float(np.percentile(d, 99)), 'low1': low(99), 'low01': low(99.9), 'change99': float(np.percentile(np.abs(np.diff(d)), 99)),
                        'sd': float(d.std()), 'longest': float(d.max()), 'after_low1': none, 'after_change99': none, 'gpu': none, 'main_tasks': none, 'main_card': none, 'queue_jobs': none, 'held': none})
        return r, out
    if not r['ok'] or not os.path.isfile(r['waits']):
        return r, []
    k = K.KIND
    _, e = K.load(r['waits'])
    e = e[np.isin(e['kind'], [k['PRESENT'], k['MAIN_WAIT'], k['GPU_DRAWS'], k['QUEUE_JOB']])]
    out = []
    for s in r['stretches']:
        z = e[(e['t0'] >= s['from']) & (e['t0'] < s['to'])]
        ms = lambda q: (q['t1'].astype(np.int64) - q['t0'].astype(np.int64)) / 1e6
        pr = z[z['kind'] == k['PRESENT']]
        d = np.diff(np.sort(pr['t0'].astype(np.int64))) / 1e6      # where the game asks for the present: before RTSS's limiter holds it, as RTSS's own graph
        after = np.diff(np.sort(pr['t1'].astype(np.int64))) / 1e6  # where the call returns: after the limiter, nearer to what the screen gets
        n = len(d)
        q = lambda p: float(np.percentile(d, p))
        g = z[z['kind'] == k['GPU_DRAWS']]
        a, b = g['t0'].astype(np.int64), np.maximum.accumulate(g['t1'].astype(np.int64)) if len(g) else g['t1']
        busy = float((np.minimum(g['t1'].astype(np.int64), 1 << 62) - np.maximum(a, np.r_[0, b[:-1]])).clip(0).sum() / 1e6 / n) if len(g) else 0.0
        mw = z[z['kind'] == k['MAIN_WAIT']]
        out.append({'view': s['view'], 'frames': n, 'p50': q(50), 'p99': q(99), 'low1': 1000 / q(99), 'low01': 1000 / q(99.9), 'change99': float(np.percentile(np.abs(np.diff(d)), 99)), 'sd': float(d.std()), 'longest': float(d.max()), 'after_low1': 1000 / float(np.percentile(after, 99)), 'after_change99': float(np.percentile(np.abs(np.diff(after)), 99)),
                    'gpu': busy, 'main_tasks': float(ms(mw[mw['a'] == 0x627CC]).sum() / n), 'main_card': float(ms(mw[mw['a'] == 0x48B18]).sum() / n), 'queue_jobs': float(ms(z[z['kind'] == k['QUEUE_JOB']]).sum() / n), 'held': float(np.median(ms(pr)))})
    return r, out


HEAD = '%-18s %-6s %6s %6s %6s | %6s %6s | %6s %5s | %6s %6s | %5s | %6s %6s %6s %6s' % ('run', 'view', 'frames', 'p50', 'p99', '1% low', '0.1%', 'change', 'sd', 'after:', 'change', 'card', 'main:t', 'main:c', 'queue', 'held')


def line(name, m):  # all but "after:" (1 % low and change) before the limiter
    return '%-18s %-6s %6d %6.2f %6.2f | %6.1f %6.1f | %6.2f %5.2f | %6.1f %6.2f | %5.2f | %6.2f %6.2f %6.2f %6.2f' % (name, m['view'], m['frames'], m['p50'], m['p99'], m['low1'], m['low01'], m['change99'], m['sd'], m['after_low1'], m['after_change99'], m['gpu'], m['main_tasks'], m['main_card'], m['queue_jobs'], m['held'])


def report(names):
    print(HEAD)
    all_ = {}
    for n in names:
        r, ms = measure(n)
        if not r['ok']:
            print('%-18s STUCK: %s' % (n, r.get('why')))
        for m in ms:
            print(line(n, m))
            all_[(n, m['view'])] = m
    return all_


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument('what', choices=['run', 'ab', 'report'])
    ap.add_argument('names', nargs='+')
    ap.add_argument('--set', default='')
    ap.add_argument('--common', default='')
    ap.add_argument('--a', default='')
    ap.add_argument('--b', default='')
    ap.add_argument('--arm', action='append', default=[])
    ap.add_argument('--rounds', type=int, default=1)
    ap.add_argument('--seconds', type=float, default=35.0)
    ap.add_argument('--views', default='smoky,light', help='each one after the first is the other way round; swing: the view of before, swaying from side to side (up to 49 degrees a second); slow: the same at a quarter of the speed; walk: the same less far, and sidestepping')
    ap.add_argument('--jobs', action='store_true')
    ap.add_argument('--shots', type=int, default=0, help='pictures of each view, one a second, before it is measured')
    o = ap.parse_args()
    views = o.views.split(',')
    if o.what == 'report':
        report(o.names)
        return
    if o.what == 'run':
        for n in o.names:
            run(n, settings(o.set), o.seconds, views, o.jobs, o.shots)
        report(o.names)
        return
    import numpy as np
    arms = dict(x.split('=', 1) for x in o.arm) if o.arm else {'a': o.a, 'b': o.b}
    name, done, bad, order = o.names[0], {k: [] for k in arms}, 0, list(arms)
    for i in range(o.rounds):                                  # each round begins with another one, every second round backwards
        turn = order[i % len(order):] + order[:i % len(order)]
        for w in turn if i % 2 == 0 else turn[::-1]:
            n = '%s-%s%d' % (name, w, i + 1)
            r = run(n, dict(settings(o.common), **settings(arms[w])), o.seconds, views, o.jobs, o.shots)
            if r['ok']:
                done[w].append(n)
            else:
                bad += 1
                if bad > 1:
                    sys.exit('two runs stuck: stopped')
    compare(name, arms, done, views, report([n for w in arms for n in done[w]]))


def compare(name, arms, done, views, m):
    import numpy as np
    first = next(iter(arms))
    print()
    for w, e in arms.items():
        print('%s: %s' % (w, e or '(nothing)'))
    print('each number is a run; the last column: the middle one against %s, and whether every run is on one side of all of its' % first)
    for v in views:
        for key, label, up in (('low1', '1 % low, fps', 1), ('low01', '0.1 % low, fps', 1), ('change99', 'frame to frame p99, ms', 0), ('p50', 'frame p50, ms', 0), ('gpu', 'card, ms', 0)):
            base = [m[(n, v)][key] for n in done[first] if (n, v) in m]
            for w in arms:
                x = [m[(n, v)][key] for n in done[w] if (n, v) in m]
                if not x:
                    continue
                note = ''
                if w != first and base:
                    d = np.median(x) - np.median(base)
                    note = '%+7.2f%s' % (d, '  all %s' % ('better' if (d > 0) == bool(up) else 'worse') if min(x) > max(base) or max(x) < min(base) else '')
                print('  %-6s %-23s %-10s %s %s' % (v if w == first else '', label if w == first else '', w, ' '.join('%7.2f' % q for q in x), note))

if __name__ == '__main__':
    main()
