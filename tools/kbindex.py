"""What the Claude hook and kb.py share: the settings (kb.json), the card index, the function indexer (C/C++ braces,
Python ast) and the notes shown for a file or a function. From the MediEvil knowledge base, 2026-12-19, by way of
another of the user's (copied 2026-12-22).

`kb.py at <file>:<line|symbol>` calls the same functions as tools/kb_hook.py, so it prints what the hook would show.
Caches live in %LOCALAPPDATA%/<state_dir>/. Standard library only.
"""
import ast
import hashlib
import json
import os
import pickle
import re
import sys

TOOLS = os.path.dirname(os.path.abspath(__file__))
if TOOLS not in sys.path:
    sys.path.insert(0, TOOLS)
import kbfm  # noqa: E402

INDEX_VERSION = 1  # bump when the card index's shape changes (old caches are then rebuilt)
PM = 'py -3.14 "%s"' % os.path.join(TOOLS, 'kb.py').replace('\\', '/')
STATUS_ORDER = {'active': 0, 'diagnostic': 1, 'rejected': 2, 'superseded': 3, 'reverted': 4, 'chore': 5}
DEAD = ('rejected', 'superseded', 'reverted')
EDIT_CAP, READ_CAP, DIGEST_BUDGET = 2400, 900, 1200  # characters; digests get their own budget


def kb_dir():
    """The knowledge base: KB_DIR when it holds kb.json, else the folder above tools/."""
    env = os.environ.get('KB_DIR')
    if env and os.path.isfile(os.path.join(env, 'kb.json')):
        return os.path.normpath(env)
    return os.path.normpath(os.path.join(TOOLS, '..'))


_CONFIG = {}


def config():
    """kb.json, read once."""
    if not _CONFIG:
        with open(os.path.join(kb_dir(), 'kb.json'), encoding='utf-8') as f:
            _CONFIG.update(json.load(f))
    return _CONFIG


def cards_dir():
    return os.path.join(kb_dir(), 'changes')


def code_root():
    """The code checkout: KB_CODE_ROOT, else kb.json's code_root; ~ and %VARS% expand, a relative path is taken from the
    kb folder (2026-12-22: no user name in kb.json, which may be published)."""
    p = os.path.expandvars(os.path.expanduser(os.environ.get('KB_CODE_ROOT') or config()['code_root']))
    return os.path.normpath(os.path.join(kb_dir(), p))


def state_dir():
    return os.environ.get('KB_STATE_DIR') or os.path.join(
        os.environ.get('LOCALAPPDATA') or os.path.expanduser('~'), config()['state_dir'])


def find_root(path):
    """The checkout of the fork holding `path` (the folder with root_marker), or None."""
    marker = config()['root_marker']
    d = os.path.dirname(os.path.abspath(path))
    while True:
        if os.path.isfile(os.path.join(d, marker)):
            return d
        parent = os.path.dirname(d)
        if parent == d:
            return None
        d = parent


def _key(text, n=10):
    return hashlib.md5(os.path.normcase(text).encode()).hexdigest()[:n]


def _load_pickle(path):
    try:
        with open(path, 'rb') as f:
            return pickle.load(f)
    except (OSError, pickle.PickleError, EOFError, AttributeError, ValueError, TypeError):
        return None


def _save_pickle(path, obj):
    try:
        os.makedirs(os.path.dirname(path), exist_ok=True)
        with open(path, 'wb') as f:
            pickle.dump(obj, f)
    except OSError:
        pass


# ---------------------------------------------------------------- cards

def section(body, title):
    m = re.search(r'^## %s\s*\n(.*?)(?=^## |\Z)' % re.escape(title), body, re.S | re.M)
    return m.group(1).strip() if m else ''


def first_sentence(text, cap):
    text = re.sub(r'\s+', ' ', text).strip()
    m = re.match(r'(.+?[.;])(\s|$)', text)
    if m and len(m.group(1)) > 40:
        text = m.group(1)
    return text if len(text) <= cap else text[:cap - 1] + '…'


def bullets(text):
    """`- ` bullets of a Markdown section, wrapped lines joined."""
    out, cur = [], None
    for line in text.splitlines():
        if line.startswith('- '):
            if cur is not None:
                out.append(cur)
            cur = line[2:]
        elif cur is not None and line.startswith('  '):
            cur += ' ' + line.strip()
        elif line.strip():
            if cur is not None:
                out.append(cur)
            cur = None
    if cur:
        out.append(cur)
    return out


def short(name):
    """Last component of a symbol or function name (`A::b()` / `A.b` -> `b`)."""
    return re.split(r'::|\.', name.strip().rstrip('()').strip())[-1]


# `Card:` lines in commit messages: `Card: <id>[, <id>]` or `Card: none (<reason>)`; `<area>/<id>`,
# `<id>.md` and `[[id]]` are read as <id>.
CARD_LINE_RE = re.compile(r'^[ \t]*card:[ \t]*(.*?)[ \t]*$', re.I | re.M)


def card_ref(item):
    """One item of a `Card:` value -> a card id candidate ('runtime/foo.md; x' -> 'foo'), '' if none."""
    tok = item.strip().strip('`"\'')
    tok = re.split(r'[\s;]', tok)[0] if tok else ''
    tok = kbfm.unlink(tok.rstrip('.,;:')).strip('`"\'')
    tok = tok.rsplit('/', 1)[-1]
    return tok[:-3] if tok.endswith('.md') else tok


def parse_card_value(value):
    """'a, b' -> (['a', 'b'], None); 'none (reason)' -> ([], 'reason'); 'none' -> ([], '')."""
    v = value.strip()
    m = re.match(r'^none\b\s*(?:\((.*)\))?\s*(.*)$', v, re.I)
    if m:
        return [], (m.group(1) or m.group(2) or '').strip()
    return [i for i in (card_ref(x) for x in v.split(',')) if i], None


def card_lines(message):
    """The values of every `Card:` line of a commit message (anywhere in it)."""
    return CARD_LINE_RE.findall(message or '')


def card_ids(folder=None):
    """Every card id, from the file names (file name = id since 2026-12-13): fast, no parsing."""
    return set(os.path.splitext(os.path.basename(p))[0] for _a, p in iter_card_files(folder or cards_dir()))


def iter_card_files(folder):
    for area in sorted(os.listdir(folder)) if os.path.isdir(folder) else []:
        d = os.path.join(folder, area)
        if area.startswith('_') or not os.path.isdir(d):
            continue
        for name in sorted(os.listdir(d)):
            if name.endswith('.md'):
                yield area, os.path.join(d, name)


def cards_stamp(folder):
    newest, count = 0.0, 0
    for _area, path in iter_card_files(folder):
        count += 1
        newest = max(newest, os.path.getmtime(path))
    lm = os.path.join(folder, 'LANDMINES.md')
    return INDEX_VERSION, newest, count, os.path.getmtime(lm) if os.path.exists(lm) else 0.0


def card_index(folder=None, state=None):
    """{'cards': {id: {...}}, 'file2cards': {lower path: {ids}}, 'sym2cards': {short symbol: {ids}}}, cached."""
    folder = folder or cards_dir()
    state = state or state_dir()
    stamp = cards_stamp(folder)
    cache = os.path.join(state, 'kbidx-%s.pkl' % _key(folder))
    idx = _load_pickle(cache)
    if isinstance(idx, dict) and idx.get('stamp') == stamp:
        return idx
    cards, file2cards, sym2cards = {}, {}, {}
    for area, path in iter_card_files(folder):
        with open(path, encoding='utf-8', errors='replace') as f:
            meta, body, _errors, _order = kbfm.parse(f.read())
        cid = (meta or {}).get('id')
        if not cid:
            continue
        sb = meta.get('superseded_by', '')
        cards[cid] = {
            'title': meta.get('title', ''), 'status': meta.get('status', '?'),
            'default': meta.get('default', '?'),
            'superseded_by': ', '.join(sb) if isinstance(sb, list) else sb,
            'rel': '%s/%s' % (area, os.path.basename(path)),
            'digest': re.sub(r'\s+', ' ', str(meta.get('digest') or '')).strip(),
            'what': first_sentence(section(body, 'What it does'), 170),
            'inv': bullets(section(body, 'Invariants')),
            'landmines': [],
        }
        for fp in meta.get('files', []):
            file2cards.setdefault(fp.strip().lower(), set()).add(cid)
        for s in meta.get('symbols', []):
            if s.strip():
                sym2cards.setdefault(short(s), set()).add(cid)
    lower = {c.lower(): c for c in cards}
    lm = os.path.join(folder, 'LANDMINES.md')
    if os.path.exists(lm):
        with open(lm, encoding='utf-8', errors='replace') as f:
            text = f.read()
        for m in re.finditer(r'^(\d+)\. \*\*(.+?)\*\*(.*?)(?=^\d+\. |\Z)', text, re.S | re.M):
            for ref in set(re.findall(r'\]\([\w-]+/([\w.+-]+)\.md\)', m.group(3)[:400] + m.group(2))):
                cid = lower.get(ref.lower())
                if cid:
                    cards[cid]['landmines'].append('%s: %s' % (m.group(1), first_sentence(m.group(2), 150)))
    idx = {'stamp': stamp, 'cards': cards, 'file2cards': file2cards, 'sym2cards': sym2cards}
    _save_pickle(cache, idx)
    return idx


# ---------------------------------------------------------------- functions in a file

KW = {'if', 'for', 'while', 'switch', 'return', 'sizeof', 'catch', 'else', 'do', 'case', 'new', 'delete',
      'static_assert', 'decltype', 'alignof', 'defined', 'co_return', 'throw'}


def strip_comments_strings(src):
    """`src` with comments and string / char literal contents blanked (same length, newlines kept)."""
    out, i, n = [], 0, len(src)
    while i < n:
        c = src[i]
        if src.startswith('//', i):
            j = src.find('\n', i)
            j = n if j < 0 else j
            out.append(' ' * (j - i))
            i = j
        elif src.startswith('/*', i):
            j = src.find('*/', i + 2)
            j = n if j < 0 else j + 2
            out.append(re.sub(r'[^\n]', ' ', src[i:j]))
            i = j
        elif c in '"\'':
            j = i + 1
            while j < n and src[j] != c and src[j] != '\n':
                j += 2 if src[j] == '\\' else 1
            j = min(j + 1, n)
            out.append(c + ' ' * max(0, j - i - 2) + (c if j - i >= 2 else ''))
            i = j
        else:
            out.append(c)
            i += 1
    return ''.join(out)


def c_functions(src):
    """[(name, first_line, last_line)] of outermost C/C++ function bodies (regex + brace matching); the first
    line is the line of the opening brace."""
    s = strip_comments_strings(src)
    line_starts = [0]
    for i, ch in enumerate(s):
        if ch == '\n':
            line_starts.append(i + 1)

    def line_of(pos):
        lo, hi = 0, len(line_starts) - 1
        while lo < hi:
            mid = (lo + hi + 1) // 2
            if line_starts[mid] <= pos:
                lo = mid
            else:
                hi = mid - 1
        return lo + 1

    tail_re = re.compile(r'\)\s*(?:const|noexcept(?:\([^)]*\))?|override|final|mutable|->\s*[\w:<>,\s\*&]+|\s)*'
                         r'(?::\s*[^{;]*?)?\s*$')
    name_re = re.compile(r'([A-Za-z_~][\w:~]*(?:<[^<>()]*>)?(?:::[A-Za-z_~]\w*)?|operator\s*\S+)\s*$')
    out, stack = [], []
    for i, ch in enumerate(s):
        if ch == '{':
            name = None
            if not any(nm for _, nm in stack):
                back = s[max(0, i - 2000):i]
                m = tail_re.search(back)
                if m:
                    depth, k = 0, m.start()
                    while k >= 0:
                        if back[k] == ')':
                            depth += 1
                        elif back[k] == '(':
                            depth -= 1
                            if depth == 0:
                                break
                        k -= 1
                    head = back[:max(k, 0)]
                    mm = name_re.search(head)
                    if mm and mm.group(1).split('::')[-1] not in KW and \
                            not head.rstrip().endswith(('=', 'return', ']')):
                        name = mm.group(1)
            stack.append((i, name))
        elif ch == '}' and stack:
            pos, name = stack.pop()
            if name and not any(nm for _, nm in stack):
                out.append((name, line_of(pos), line_of(i)))
    return out


def py_functions(src):
    """[(name, first_line, last_line)] of Python functions and classes, nested ones as `Class.method`."""
    out = []

    def walk(node, prefix):
        for ch in ast.iter_child_nodes(node):
            if isinstance(ch, (ast.FunctionDef, ast.AsyncFunctionDef, ast.ClassDef)):
                name = prefix + ch.name
                out.append((name, ch.lineno, getattr(ch, 'end_lineno', ch.lineno)))
                walk(ch, name + '.')
    try:
        walk(ast.parse(src), '')
    except (SyntaxError, ValueError):
        pass
    return out


def index_source(path, src):
    """The functions of `src`; `path` decides the language (.py: ast, else C/C++ braces)."""
    return py_functions(src) if path.endswith('.py') else c_functions(src)


def functions(path, src, state=None):
    """index_source with a cache keyed by the file's mtime and size."""
    state = state or state_dir()
    try:
        st = os.stat(path)
        stamp = (st.st_mtime, st.st_size)
    except OSError:
        return index_source(path, src)
    cache = os.path.join(state, 'fn2-%s.pkl' % _key(path, 12))
    data = _load_pickle(cache)
    if isinstance(data, dict) and data.get('stamp') == stamp:
        return data['fns']
    fns = index_source(path, src)
    _save_pickle(cache, {'stamp': stamp, 'fns': fns})
    return fns


def enclosing(fns, line):
    """The innermost function holding `line` (name, first, last), or None."""
    enc = [x for x in fns if line and x[1] <= line <= x[2]]
    return enc[-1] if enc else None


# ---------------------------------------------------------------- text

def head(idx, cid):
    c = idx['cards'][cid]
    title = c['title'] if len(c['title']) <= 95 else c['title'][:94] + '…'
    return '%s [%s, default %s] %s' % (cid, c['status'], c['default'], title)


def ordered(idx, ids):
    return sorted(ids, key=lambda c: (STATUS_ORDER.get(idx['cards'][c]['status'], 9), c.lower()))


def cap(text, limit):
    return text if len(text) <= limit else text[:limit - 40].rsplit('\n', 1)[0] + '\n  … (cut; kb.py show <id>)'


def _digest_lines(idx, ids, budget, indent, fmt):
    """Digest lines of `ids` (cards without one skipped) until `budget` characters; a '+N more' line after."""
    out, used, rest = [], 0, []
    for cid in ids:
        d = idx['cards'][cid].get('digest')
        if not d:
            continue
        line = indent + fmt(cid, d)
        if rest or used + len(line) > budget:
            rest.append(cid)
            continue
        out.append(line)
        used += len(line) + 1
    if rest:
        out.append('%s+%d more digest(s): %s' % (indent, len(rest), ', '.join(rest[:8])))
    return out


def read_summary(idx, rel, ids):
    """The note for reading a code file: its cards (live first), their digests, rejected ones, landmines."""
    ids = ordered(idx, ids)
    live = [c for c in ids if idx['cards'][c]['status'] not in DEAD]
    dead = [c for c in ids if c not in live]
    lines = ['[kb] %s: %d card(s), %d live: %s%s' % (rel, len(ids), len(live), ', '.join(live[:12]),
                                                     ' +%d more' % (len(live) - 12) if len(live) > 12 else '')]
    lines += _digest_lines(idx, live, DIGEST_BUDGET * 2 // 3, '  ', lambda c, d: '%s: %s' % (c, d))
    if dead:
        lines.append('  rejected / superseded / reverted here (read before retrying): ' + ', '.join(dead[:12]))
        lines += _digest_lines(idx, dead, DIGEST_BUDGET // 3, '  ',
                               lambda c, d: '%s [%s]: %s' % (c, idx['cards'][c]['status'], d))
    mines = [(c, m) for c in live for m in idx['cards'][c]['landmines']]
    for c, m in mines[:3]:
        lines.append('  landmine %s (%s)' % (m, c))
    lines.append('  The first edit of a function these cards cover shows its notes. Detail: ' +
                 PM + ' show <id> | file %s' % rel)
    return cap('\n'.join(lines), READ_CAP + DIGEST_BUDGET)


def edit_digest(idx, rel, line, fn, keys, hit, file_ids):
    """The note shown before the first edit of a carded function (the hook's deny reason; `kb.py at`)."""
    hit = ordered(idx, hit)
    live = [c for c in hit if idx['cards'][c]['status'] not in DEAD]
    dead = [c for c in hit if c not in live]
    where = '%s:%s%s' % (rel, line or '?', ' in %s()' % fn if fn else '')
    lines = ['[kb] Before this edit of %s: %d card(s) cover it. Shown once per function per session; if the edit '
             'still fits these notes, repeat the identical edit.' % (where, len(hit))]
    for cid in live[:6]:
        c = idx['cards'][cid]
        lines.append('* ' + head(idx, cid))
        if c.get('digest'):
            lines.append('    digest: ' + c['digest'])
        rel_inv = [b for b in c['inv'] if any(re.search(r'\b%s\b' % re.escape(k), b) for k in keys)]
        if not rel_inv and c['what'] and not c.get('digest'):
            lines.append('    what: ' + c['what'])
        for b in rel_inv[:2]:
            lines.append('    - ' + first_sentence(b, 230))
        for m in c['landmines'][:2]:
            lines.append('    !! landmine ' + m)
        if c['superseded_by']:
            lines.append('    superseded by ' + c['superseded_by'])
    if len(live) > 6:
        lines.append('  +%d more live: %s' % (len(live) - 6, ', '.join(live[6:])))
    if dead:
        lines.append('  tried here before and rejected / superseded / reverted (read before retrying): ' +
                     ', '.join(dead))
        lines += _digest_lines(idx, dead, 700, '    ', lambda c, d: '%s [%s]: %s' % (
            c, idx['cards'][c]['status'], d))
    rest = ordered(idx, set(file_ids) - set(hit))
    if rest:
        lines.append('  other cards on this file: %s%s' % (', '.join(rest[:10]),
                                                           ' +%d' % (len(rest) - 10) if len(rest) > 10 else ''))
    lines.append('  detail: ' + PM + ' show <id>')
    return cap('\n'.join(lines), EDIT_CAP)


def edit_notes(idx, rel, src, fns, file_ids, old='', new='', line=None, extra_keys=()):
    """What an edit replacing `old` with `new` in file `rel` (source `src`, functions `fns`) would show.

    Returns (line, fn, seen_key, text); seen_key and text are None when no card covers the spot. `line` may be
    given instead of `old` (kb.py at); `extra_keys` adds symbols to look up (a symbol named by `at`)."""
    if line is None:
        pos = src.find(old) if old else -1
        line = src.count('\n', 0, pos) + 1 if pos >= 0 else None
    enc = enclosing(fns, line)
    fn = enc[0] if enc else None
    keys = {short(fn)} if fn else set()
    keys |= set(k for k in extra_keys if k)
    for s in set(re.findall(r'[A-Za-z_]\w{2,}', old + '\n' + new)):
        owners = idx['sym2cards'].get(s, set()) & file_ids
        if owners and len(idx['sym2cards'].get(s, ())) <= 3:
            keys.add(s)
    hit = set()
    for k in keys:
        hit |= idx['sym2cards'].get(k, set()) & file_ids
    if not hit:
        return line, fn, None, None
    seen_key = 'edit:%s::%s' % (rel, fn or ','.join(sorted(hit)))
    return line, fn, seen_key, edit_digest(idx, rel, line, fn, keys, hit, file_ids)
