"""Claude Code hook: puts the cards that cover a piece of code in front of the agent when it reads or edits that code.

Events (configured in <workspace>/.claude/settings.json):
  SessionStart              a short note that the hooks are on; after a compaction or clear, notes are shown again.
  PostToolUse Read          a code file: once per session, a summary of its cards.
  PreToolUse Edit | Write   a function cards cover: the first edit in a session is declined once with their notes
                            (text added before an edit only reaches the model after the edit ran, so declining once
                            is how the notes arrive in time). The identical repeat goes through.
  PreToolUse Bash | PowerShell   a command that writes to a carded file by name: declined once, the same way.
  PostToolUse Bash | PowerShell  a command that names a carded file: its summary, as for Read. Also catches carded files
                            that changed on disk with no note shown (a script that edits files): notes afterwards.

The shell events came with an earlier copy (2026-12-19): in the MediEvil project the agent moved to shell commands
on 2026-12-14 and its Read / Edit hooks never fired again. Copied here on 2026-12-22. Fail-open: any error
lets the call through (logged to hook.log). Off switch: KB_HOOK_OFF=1, or a file named "off" in the state folder
(%LOCALAPPDATA%/<state_dir>/).
"""
import json
import os
import re
import sys
import time

T0 = time.perf_counter()
kbindex = None  # imported in main(), inside the fail-open guard
STATE = ''
SHELLS = ('Bash', 'PowerShell')
MAX_FILES = 4  # files with notes per shell command

# A shell command that may write files. `{p}` is the file's name as it appears in the command.
WRITES = re.compile(
    r'''\bsed\b[^|;&\n]*\s(?:-[a-zA-Z]*i|--in-place)|\bperl\b[^|;&\n]*\s-[a-zA-Z]*i|\bgit\s+(?:-C\s+\S+\s+)?apply\b|\bpatch\b\s|'''
    r'''\btee\b|\bclang-format\b[^|;&\n]*\s-i|\b(?:Set|Add|Clear)-Content\b|\bOut-File\b|\bWriteAll(?:Text|Lines|Bytes)\b|'''
    r'''\.write(?:_text|_bytes|lines)?\(|open\([^)\n]*,\s*(?:mode\s*=\s*)?['"][rwab+]*[wa+][rwab+]*['"]''', re.I)
MOVES = re.compile(r'\b(?:cp|mv|copy|move|Copy-Item|Move-Item|rm|del|Remove-Item)\b', re.I)


def log(**kw):
    try:
        os.makedirs(STATE, exist_ok=True)
        kw.update(t=time.strftime('%Y-%m-%d %H:%M:%S'), ms=round((time.perf_counter() - T0) * 1000, 1))
        with open(os.path.join(STATE, 'hook.log'), 'a', encoding='utf-8') as f:
            f.write(json.dumps(kw) + '\n')
    except OSError:
        pass


def emit(event, **fields):
    sys.stdout.write(json.dumps({'hookSpecificOutput': dict(hookEventName=event, **fields)}))
    sys.stdout.flush()


def deny(text):
    emit('PreToolUse', permissionDecision='deny', permissionDecisionReason=text)


def context(text):
    emit('PostToolUse', additionalContext=text)


# ---------------------------------------------------------------- session state

def state_path(data):
    sid = re.sub(r'[^\w-]', '', str(data.get('session_id', 'nosession')))[:64]
    aid = re.sub(r'[^\w-]', '', str(data.get('agent_id') or ''))[:40]
    return os.path.join(STATE, 'session-%s%s.json' % (sid, '-' + aid if aid else ''))


def load_state(data):
    """{'seen': [keys shown], 'mtimes': {carded file: mtime when last looked at}}"""
    try:
        with open(state_path(data), encoding='utf-8') as f:
            st = json.load(f)
        return {'seen': set(st['seen']), 'mtimes': dict(st['mtimes'])}
    except (OSError, ValueError, KeyError, TypeError):
        return {'seen': set(), 'mtimes': None}


def save_state(data, st):
    os.makedirs(STATE, exist_ok=True)
    with open(state_path(data), 'w', encoding='utf-8') as f:
        json.dump({'seen': sorted(st['seen']), 'mtimes': st['mtimes'] or {}}, f)


def reset_session(data):
    sid = re.sub(r'[^\w-]', '', str(data.get('session_id', '')))[:64]
    if not sid or not os.path.isdir(STATE):
        return
    for e in os.scandir(STATE):
        if e.name.startswith('session-') and (e.name.startswith('session-' + sid) or
                                              time.time() - e.stat().st_mtime > 7 * 86400):
            try:
                os.remove(e.path)
            except OSError:
                pass


def carded_mtimes(idx):
    """{path in the fork: mtime} of every file a card lists, in the main checkout."""
    root, out = kbindex.code_root(), {}
    for rel in idx['file2cards']:
        try:
            out[rel] = os.path.getmtime(os.path.join(root, rel))
        except OSError:
            pass
    return out


# ---------------------------------------------------------------- targets

def target(path):
    """(absolute path, path in the fork) of an existing code file in a checkout of the fork, or None."""
    if not path or not path.lower().endswith(tuple(kbindex.config()['code_ext'])) or not os.path.isfile(path):
        return None
    root = kbindex.find_root(path)
    return (path, os.path.relpath(path, root).replace(os.sep, '/')) if root else None


def native(path):
    """A Git Bash path (/h/dev/x) as a Windows one; others unchanged."""
    m = re.match(r'^/([a-zA-Z])(/.*|$)', path)
    return '%s:%s' % (m.group(1), m.group(2) or '/') if m else path


def shell_targets(command, cwd, idx):
    """[(absolute path, path in the fork, name in the command)] of the carded files a command names."""
    bases = [cwd or os.getcwd(), kbindex.code_root()]
    for m in re.finditer(r'''(?:\bcd|\bpushd|\bSet-Location|\bgit\s+-C)\s+(?:"([^"]+)"|'([^']+)'|([^\s;&|]+))''', command):
        p = native(next(g for g in m.groups() if g))
        bases.append(p if os.path.isabs(p) else os.path.join(bases[0], p))
    ext = '|'.join(re.escape(e) for e in sorted(kbindex.config()['code_ext'], key=len, reverse=True))
    names = [(m.start(), m.group(2)) for m in re.finditer(r'''(["'])([^"'\n]*(?:%s))\1''' % ext, command)]  # spaces allowed
    names += [(m.start(), m.group(0)) for m in re.finditer(r'''[\w./\\:~+-]*[\w+-](?:%s)(?![\w.])''' % ext, command)]
    out, seen = [], set()
    for start, name in names:
        in_patch = re.search(r'(?:\+\+\+|---) $', command[:start])
        p = native(re.sub(r'^[ab]/(?=\w)', '', name) if in_patch else name)
        for base in [''] if os.path.isabs(p) else bases:
            t = target(os.path.normpath(os.path.join(base, p)))
            if t and t[1].lower() in idx['file2cards']:
                if t[1] not in seen:
                    seen.add(t[1])
                    out.append(t + (name,))
                break
    return out


HEREDOC = re.compile(r"""<<-?[ \t]*(['"]?)(\w+)\1([^\n]*)\n(.*?)\n[ \t]*\2(?=\s|$)""", re.S)
COPIES = re.compile(r'\b(?:cp|copy|Copy-Item)\b', re.I)


def pieces(text):
    """A command line cut at ; | & and line ends, but not inside quotes."""
    out, start, quote = [], 0, ''
    for i, c in enumerate(text):
        if quote:
            quote = '' if c == quote else quote
        elif c in '"\'':
            quote = c
        elif c in ';|&\n':
            out.append(text[start:i])
            start = i + 1
    return out + [text[start:]]


def writes_to(command, name):
    """Whether the command looks like it changes the file it calls `name`: in the same piece of the command, in a script fed to it
    (heredoc), or through a variable. Until 2027-01-02 any writing anywhere in the command counted for every file it named: 483 times a
    command was declined, often for a `grep` beside an edit of something else. What slips through is named after the command."""
    for m in HEREDOC.finditer(command):
        taker = pieces(command[:m.start()])[-1]
        if name in m.group(4) and (WRITES.search(m.group(4)) or WRITES.search(taker)):
            return True
    shell = HEREDOC.sub(lambda m: m.group(3), command)
    if re.search(r'>>?\s*["\']?' + re.escape(name), shell):
        return True
    parts = pieces(shell)
    for part in parts:
        if name not in part:
            continue
        if WRITES.search(part):
            return True
        if MOVES.search(part) and not (COPIES.search(part) and name not in part.split()[-1]):  # of a copy only the last name is written
            return True
        for v in re.findall(r'\bfor\s+(\w+)\s+in\b|(?:^|\s)\$?(\w+)\s*=', part):
            used = re.compile(r'\$\{?%s\b' % re.escape(v[0] or v[1]))
            if any(used.search(p) and (WRITES.search(p) or MOVES.search(p)) for p in parts) or re.search(r'>>?\s*["\']?\$\{?%s\b' % re.escape(v[0] or v[1]), shell):
                return True
    return False


def read_text(path):
    with open(path, encoding='utf-8', errors='replace') as f:
        return f.read()


# ---------------------------------------------------------------- handlers

def on_session_start(data, idx):
    if data.get('source') in ('compact', 'clear', 'startup'):
        reset_session(data)
    st = load_state(data)
    st['mtimes'] = carded_mtimes(idx)
    save_state(data, st)
    emit('SessionStart', additionalContext=(
        '[kb] Knowledge-base hooks are on (%d card(s)). Reading a code file that cards cover, also from the shell, '
        'adds a summary of them; the first edit of a carded function is declined once with the cards\' notes '
        '(digest, invariants, landmines, rejected attempts): read them, then repeat the identical edit if it still '
        'fits. Lookups: %s show <id> | find <text> | file <path> | at <file>:<line> | why <file>:<line>.'
        % (len(idx['cards']), kbindex.PM)))
    log(ev='SessionStart', source=data.get('source', ''), cards=len(idx['cards']))


def read_note(idx, st, path, rel, first=None, last=None):
    """The note for reading a file (once per session), and for the functions in a line range; '' when all was shown."""
    ids = idx['file2cards'].get(rel.lower(), set())
    if not ids:
        return ''
    parts = []
    if 'file:' + rel not in st['seen']:
        st['seen'].add('file:' + rel)
        parts.append(kbindex.read_summary(idx, rel, ids))
    if first:
        for name, f0, f1 in kbindex.functions(path, read_text(path), STATE):
            hit = idx['sym2cards'].get(kbindex.short(name), set()) & ids
            key = 'fnread:%s::%s' % (rel, name)
            if hit and f1 >= first and f0 <= last and key not in st['seen']:
                st['seen'].add(key)
                parts.append('  %s() lines %d-%d: %s' % (name, f0, f1, ', '.join(kbindex.ordered(idx, hit))))
    return '\n'.join(parts)


def edit_note(idx, st, path, rel, old, new):
    """The note for an edit, or '' when no card covers the spot or it was shown."""
    ids = idx['file2cards'].get(rel.lower(), set())
    if not ids:
        return ''
    src = read_text(path)
    _line, _fn, key, text = kbindex.edit_notes(idx, rel, src, kbindex.functions(path, src, STATE), ids, old, new)
    if not key or key in st['seen']:
        return ''
    st['seen'].add(key)
    return text


def on_read(data, idx):
    ti = data.get('tool_input') or {}
    t = target(ti.get('file_path'))
    if not t:
        return
    st = load_state(data)
    first = int(ti.get('offset') or 1) if ti.get('offset') or ti.get('limit') else None
    text = read_note(idx, st, *t, first=first, last=(first or 1) + int(ti.get('limit') or 2000))
    if text:
        save_state(data, st)
        context(text)
    log(ev='Read', file=t[1], action='context' if text else 'none')


def on_edit(data, idx):
    ti, tool = data.get('tool_input') or {}, data.get('tool_name')
    t = target(ti.get('file_path'))
    if not t:
        return
    path, rel = t
    st = load_state(data)
    if tool == 'Write':
        ids, key, text = idx['file2cards'].get(rel.lower(), set()), 'write:' + rel, ''
        if ids and key not in st['seen']:
            st['seen'].add(key)
            text = '[kb] Before overwriting %s:\n%s\nIf the rewrite still fits, repeat the identical Write.' % (
                rel, kbindex.read_summary(idx, rel, ids))
    else:
        edits = ti.get('edits') if isinstance(ti.get('edits'), list) else [ti]
        text = '\n'.join(x for x in (edit_note(idx, st, path, rel, e.get('old_string') or '', e.get('new_string') or '')
                                     for e in edits) if x)
    if text:
        save_state(data, st)
        deny(kbindex.cap(text, kbindex.EDIT_CAP + 800))
    log(ev=tool, file=rel, action='deny' if text else 'allow')


def on_shell_before(data, idx):
    command = (data.get('tool_input') or {}).get('command') or ''
    hits = [t for t in shell_targets(command, data.get('cwd'), idx) if writes_to(command, t[2])]
    if not hits:
        return
    st, notes = load_state(data), []
    for path, rel, _name in hits[:MAX_FILES]:
        text = edit_note(idx, st, path, rel, command, '')  # the cards whose functions the command names
        if not text and 'shell:' + rel not in st['seen'] and not any(
                k.startswith(('edit:%s::' % rel, 'write:' + rel)) for k in st['seen']):
            text = '[kb] This command changes %s.\n%s' % (
                rel, kbindex.read_summary(idx, rel, idx['file2cards'][rel.lower()]))
        st['seen'].update(('shell:' + rel, 'file:' + rel))
        if text:
            notes.append(text)
    save_state(data, st)
    if notes:
        deny(kbindex.cap('\n'.join(notes), kbindex.EDIT_CAP + 800) +
             '\nShown once. If the command still fits these notes, repeat the identical command.')
    log(ev='shell-edit', files=[t[1] for t in hits], action='deny' if notes else 'allow')


def on_shell_after(data, idx):
    command = (data.get('tool_input') or {}).get('command') or ''
    st, parts, before = load_state(data), [], None
    now = carded_mtimes(idx)
    before, st['mtimes'] = st['mtimes'], now
    for path, rel, _name in shell_targets(command, data.get('cwd'), idx)[:MAX_FILES]:
        parts.append(read_note(idx, st, path, rel))
    changed = [r for r in now if before is not None and r in before and before[r] != now[r] and not any(
        k.lower().startswith(('shell:' + r, 'edit:%s::' % r, 'write:' + r, 'after:' + r)) for k in st['seen'])]
    if changed and len(changed) <= MAX_FILES:
        for rel in changed:
            st['seen'].add('after:' + rel)
            parts.append('[kb] This command changed %s, which cards cover. Check the change against them now.\n%s' % (
                rel, kbindex.read_summary(idx, rel, idx['file2cards'][rel])))
    elif changed:  # a branch switch or a merge
        ids = set().union(*(idx['file2cards'][r] for r in changed))
        parts.append('[kb] %d carded files changed on disk (a branch switch or a merge?). Cards: %s' % (
            len(changed), ', '.join(kbindex.ordered(idx, ids)[:20])))
    parts = [p for p in parts if p]
    save_state(data, st)
    if parts:
        context(kbindex.cap('\n'.join(parts), 2 * kbindex.EDIT_CAP))
        log(ev='shell-read', action='context', changed=changed[:8])


def main():
    global kbindex, STATE
    ev = tool = ''
    try:
        if os.environ.get('KB_HOOK_OFF') == '1':
            return
        raw = sys.stdin.buffer.read().decode('utf-8', errors='replace')
        data = json.loads(raw) if raw.strip() else {}
        ev, tool = data.get('hook_event_name', ''), data.get('tool_name', '')
        sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
        import kbindex as _kbindex
        kbindex = _kbindex
        STATE = kbindex.state_dir()
        if os.path.exists(os.path.join(STATE, 'off')):
            return
        idx = kbindex.card_index(state=STATE)
        if ev == 'SessionStart':
            on_session_start(data, idx)
        elif not idx['cards']:
            return
        elif ev == 'PostToolUse' and tool == 'Read':
            on_read(data, idx)
        elif ev == 'PreToolUse' and tool in ('Edit', 'Write', 'MultiEdit'):
            on_edit(data, idx)
        elif ev == 'PreToolUse' and tool in SHELLS:
            on_shell_before(data, idx)
        elif ev == 'PostToolUse' and tool in SHELLS:
            on_shell_after(data, idx)
    except Exception as exc:  # fail open: never block a tool call on a hook error
        log(ev=ev, tool=tool, action='error', error='%s: %s' % (type(exc).__name__, exc))


if __name__ == '__main__':
    main()
    sys.exit(0)
