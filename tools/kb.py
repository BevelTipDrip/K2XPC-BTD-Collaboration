#!/usr/bin/env python3
"""The knowledge base's command line: look up cards, check them against the code, rebuild the generated lists.

  py -3.14 tools/kb.py file <path>              cards on a file (with invariants), and its commits without a card
  py -3.14 tools/kb.py at <file>:<line|symbol>  what the Claude hook shows before an edit there; <file> alone: on a read
  py -3.14 tools/kb.py why <file>:<line>        git blame -> the commit -> the card its Card: line names
  py -3.14 tools/kb.py show <id>                print a card or an issue record
  py -3.14 tools/kb.py find <text>              search cards, issue records and docs
  py -3.14 tools/kb.py log <id>                 the commits that name a card (found by their Card: lines)
  py -3.14 tools/kb.py commit <hash>            the card(s) a commit names
  py -3.14 tools/kb.py new card <area> <id>     a new card from templates/card.md
  py -3.14 tools/kb.py new issue <id>           a new issue record from templates/issue.md
  py -3.14 tools/kb.py check [--list]           validate everything; --list names the commits without a Card: line
  py -3.14 tools/kb.py index                    rebuild changes/INDEX.md, docs/queue.md and docs/PERFORMANCE.md (kb_save.py runs it)
  py -3.14 tools/kb.py drift                    cards whose files changed after their `checked:` date, by other commits
  py -3.14 tools/kb.py left                     what is in no commit of our current line (kb.json's code_line), by card
  py -3.14 tools/kb.py unconfirmed              what is on by itself and waits for the user's eye or ear (the cards' `confirm`)
  py -3.14 tools/kb.py incoming <ref>           cards on files that merging <ref> (an upstream release) would change

Cards never list commit hashes: code commits carry a `Card: <id>` line and the tool reads it from git, so a rebase,
cherry-pick or amend breaks nothing. Settings: kb.json. Card format: changes/README.md. Standard library only.
Copied from another of the user's knowledge bases on 2026-12-22 (which took it from MediEvil's); the project's own words
("upstream", the areas, the paths) come from kb.json.
"""
import os
import re
import subprocess
import sys
import time
from collections import defaultdict

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import kbfm  # noqa: E402
import kbindex  # noqa: E402
from kbindex import section  # noqa: E402

KB = kbindex.kb_dir()
CFG = kbindex.config()
CARDS, ISSUES, DOCS = (os.path.join(KB, d) for d in ('changes', 'issues', 'docs'))
DIGEST_MAX = 160
STATUS = ('active', 'diagnostic', 'rejected', 'superseded', 'reverted', 'chore')
DEFAULTS = ('on', 'off', 'n/a', 'mixed')
REQUIRED = ('id', 'title', 'area', 'status', 'default', 'origin', 'upstream')
SECTIONS = ('What it does', 'Invariants', 'Interactions', 'Evidence', 'History and pitfalls')
UPSTREAM_STATES = ('no', 'candidate', 'submitted', 'accepted')
ISSUE_STATES = ('in progress', 'open', 'queued', 'parked', 'done', 'dropped')
LIVE_STATES = ISSUE_STATES[:4]
PRIORITIES = ('high', 'medium', 'low')
ID_RE = re.compile(r'^[a-z0-9][a-z0-9.+_-]*$')
DATE_RE = re.compile(r'^\d{4}-\d{2}-\d{2}$')
LINK_RE = re.compile(r'(?<!!)\[[^\]]*\]\(([^)\s]+)\)')


def clean_env():
    return {k: v for k, v in os.environ.items() if k not in ('GIT_DIR', 'GIT_INDEX_FILE', 'GIT_WORK_TREE')}


def run_git(*args, root=None):
    """(returncode, stdout) of git in the code checkout (or `root`); never raises on a git error."""
    out = subprocess.run(['git', '-C', root or kbindex.code_root()] + list(args), capture_output=True, text=True,
                         encoding='utf-8', errors='replace', env=clean_env())  # git sets GIT_DIR when a hook calls this
    return out.returncode, out.stdout


def has_code():
    return os.path.isdir(kbindex.code_root()) and run_git('rev-parse', '--git-dir')[0] == 0


def our_commits(*extra):
    """git log arguments for this fork's own commits: every local branch but kb, without upstream's."""
    return ['--exclude=' + CFG['kb_branch'], '--branches', '--not', '--remotes=' + CFG['upstream_remote'], *extra]


def local_branches():
    rc, out = run_git('for-each-ref', '--sort=-committerdate', '--format=%(refname:short)', 'refs/heads')
    return [b for b in out.split() if b != CFG['kb_branch']] if rc == 0 else []


# ---------------------------------------------------------------- records

def read_record(path):
    with open(path, encoding='utf-8') as f:
        meta, body, errors, _ = kbfm.parse(f.read())
    rel = os.path.relpath(path, KB).replace(os.sep, '/')
    return dict(meta or {}, _path=path, _rel=rel, _ok=meta is not None), body, errors


def cards():
    return [read_record(p) for _area, p in kbindex.iter_card_files(CARDS)]


def issues():
    return [read_record(os.path.join(ISSUES, n)) for n in sorted(os.listdir(ISSUES))
            if n.endswith('.md')] if os.path.isdir(ISSUES) else []


def doc_files():
    out = []
    for d, dirs, names in os.walk(DOCS):
        dirs[:] = sorted(x for x in dirs if x != 'data')
        out += [os.path.join(d, n) for n in sorted(names) if n.endswith('.md')]
    return out


def commits_by_card():
    """{card id (lower case): [(hash, date, subject)]}, newest first, and [(hash, date, subject)] with no Card: line."""
    rc, out = run_git('log', '--no-merges', '--date=short', '--format=%x01%h%x02%ad%x02%s%x02%B', *our_commits())
    named, loose = defaultdict(list), []
    for block in out.split('\x01')[1:] if rc == 0 else []:
        h, date, subject, msg = block.split('\x02', 3)
        values = kbindex.card_lines(msg)
        if not values:
            loose.append((h, date, subject))
        for v in values:
            for i in kbindex.parse_card_value(v)[0]:
                named[i.lower()].append((h, date, subject))
    return named, loose


# ---------------------------------------------------------------- generated lists

def render_index():
    by_area = defaultdict(list)
    cs = [m for m, _, _ in cards()]
    for m in cs:
        by_area[m.get('area', '?')].append(m)
    out = ['# Card index (generated by `tools/kb.py index`; do not edit)', '',
           'One line per card. Look up without reading: `kb.py file <path>` / `find <text>` / `show <id>`.',
           'Format and statuses: [README.md](README.md).', '', '%d card(s).' % len(cs), '']
    for area in list(CFG['areas']) + sorted(a for a in by_area if a not in CFG['areas']):
        if not by_area.get(area):
            continue
        out += ['## %s' % area, '', '_%s_' % CFG['areas'].get(area, 'unknown area'), '',
                '| ID | Status | Default | To upstream | Title |', '|---|---|---|---|---|']
        for m in sorted(by_area[area], key=lambda r: r.get('id', '')):
            out.append('| [%s](%s) | %s | %s | %s | %s |' % (
                m.get('id', '?'), m['_rel'][len('changes/'):], m.get('status', '?'), m.get('default', '?'),
                m.get('upstream', '?').split(' ')[0], m.get('title', '').replace('|', '\\|')))
        out.append('')
    return '\n'.join(out).rstrip() + '\n'


def issue_key(m):
    """Queue order: the user's `order`, then priority (high, medium, none, low), then the newest `updated`."""
    o, upd = m.get('order'), m.get('updated') or ''
    return ((0, o) if isinstance(o, int) else (1, 0), {'high': 0, 'medium': 1, 'low': 3}.get(m.get('priority'), 2),
            -int(upd.replace('-', '')) if DATE_RE.match(upd) else 0, m.get('id', ''))


def render_queue():
    by_state = defaultdict(list)
    rows = [m for m, _, _ in issues()]
    for m in rows:
        by_state[m.get('state') if m.get('state') in ISSUE_STATES else '?'].append(m)
    out = ['# Work queue (generated by `tools/kb.py index`; do not edit)', '',
           'The live work items, one record each in `issues/`. Order: the user\'s (`order`), then priority, then the',
           'newest update. Change a record, not this page.', '',
           '%d record(s): %s.' % (len(rows), ', '.join('%d %s' % (len(by_state[s]), s) for s in ISSUE_STATES)), '']
    for state in LIVE_STATES + ('?',):
        group = sorted(by_state[state], key=issue_key)
        if not group:
            continue
        out += ['## %s (%d)' % ('Unknown state' if state == '?' else state.capitalize(), len(group)), '']
        for m in group:
            tags = (['order %d' % m['order']] if isinstance(m.get('order'), int) else []) + \
                   ([m['priority']] if m.get('priority') else [])
            out.append('- [%s](../%s)%s: %s (updated %s)' % (
                m.get('id', '?'), m['_rel'], ' [%s]' % ', '.join(tags) if tags else '', m.get('title', ''),
                m.get('updated', '?')))
        out.append('')
    return '\n'.join(out).rstrip() + '\n'


def code_line():
    """The branch that is our current line (kb.json), or the checkout's HEAD when it is not set or not there."""
    line = CFG.get('code_line')
    return line if line and run_git('rev-parse', '-q', '--verify', line + '^{commit}')[0] == 0 else 'HEAD'


def play_set():
    """{switch: value} of what is on by itself in our builds: the table in runtime/src/defaults.cpp of our current line. Where Windows and
    Linux differ both are named. Without that file: ALL in tools/k2xplay.py, the set of December 2026."""
    system, found = None, defaultdict(dict)
    for x in run_git('show', code_line() + ':runtime/src/defaults.cpp')[1].split('\n') if has_code() else []:
        mark = x.strip().split(' ')[0]
        system = ('Windows' if '_WIN32' in x else system) if mark == '#ifdef' else 'Linux' if mark == '#else' and system else None if mark == '#endif' else system
        for k, v in re.findall(r'\{ "(KZ_\w+)", "([^"]*)" \}', x.split('//')[0]):
            for s in [system] if system else ['Windows', 'Linux']:
                found[k][s] = v
    if found:
        return {k: next(iter(v.values())) if len(v) == 2 and len(set(v.values())) == 1 else ', '.join('%s on %s' % (x, s) for s, x in v.items())
                for k, v in found.items()}
    with open(os.path.join(KB, 'tools', 'k2xplay.py'), encoding='utf-8') as f:
        m = re.search(r'^ALL = \((.*?)\)', f.read(), re.S | re.M)
    return dict(x.split('=', 1) for x in ''.join(re.findall(r"'([^']*)'", m[1])).split(',') if x) if m else {}


def render_performance():
    """docs/PERFORMANCE.md: its text is written by hand; what stands between <!-- cards: NAME --> and <!-- end --> is made from the cards."""
    with open(os.path.join(KB, PERFORMANCE), encoding='utf-8') as f:
        text = f.read()
    cs = sorted((m for m, _, _ in cards() if m.get('status') != 'chore'), key=lambda r: r.get('id', ''))
    used = play_set()

    def switch(m):
        on = ['`%s=%s`' % (s, used[s]) for s in m.get('settings', []) if in_use(s, used)]
        return ', '.join(on) or {'on': 'always on', 'mixed': 'on one system'}.get(m.get('default'), '')

    def table(rows, last=None):
        if not rows:
            return 'None.'
        out = ['| Change | What was wrong, and what we did | Measured |' + (' Switch |' if last else ''), '|---|---|---|' + ('---|' if last else '')]
        for m in rows:
            cells = [m.get('plain', ''), m.get('gain', '')] + ([last(m)] if last else [])
            out.append('| [%s](../%s) | %s |' % (m['id'], m['_rel'], ' | '.join(c.replace('|', '\\|') for c in cells)))
        return '\n'.join(out)

    tried = [m for m in cs if m.get('status') in ('rejected', 'reverted')]
    replaced = [m for m in cs if m.get('status') == 'superseded']  # most of them worked, until something better came
    tools = [m for m in cs if m not in tried and m not in replaced and (m.get('chapter') == 'measure' or m.get('status') == 'diagnostic')]
    live = [m for m in cs if m not in tried and m not in replaced and m not in tools]
    unused = [m for m in live if not switch(m)]
    live = [m for m in live if switch(m)]

    def block(name):
        if name in CFG['chapters']:
            return table([m for m in live if m.get('chapter') == name], switch)
        if name == 'count':
            return '**%d changes in use**, %d built but not used, %d replaced by something better, %d tried and dropped, %d for measuring. Last card changed: %s.' % (
                len(live), len(unused), len(replaced), len(tried), len(tools), max((m.get('checked') or '' for m in cs), default='?'))
        if name == 'switches':
            return '```\n%s\n```' % '\n'.join('%s=%s' % kv for kv in used.items())
        return {'unused': lambda: table(unused), 'dropped': lambda: table(tried), 'replaced': lambda: table(replaced, lambda m: '[%s](../%s)' % (m['superseded_by'], next((x['_rel'] for x in cs if x['id'] == m['superseded_by']), ''))).replace(' Switch |', ' Replaced by |'), 'tools': lambda: table(tools)}[name]()

    # A block ends at its own end mark: the text may hold no other mark in between, or a missing one would swallow what follows.
    out, n = re.subn(r'(<!-- cards: ([a-z]+) -->\n)((?:(?!<!-- ).)*)(<!-- end -->)', lambda m: m[1] + block(m[2]) + '\n' + m[4], text, flags=re.S)
    if not n == text.count('<!-- cards: ') == text.count('<!-- end -->'):
        raise SystemExit('%s: %d of %d blocks have their end mark; nothing written' % (PERFORMANCE, n, text.count('<!-- cards: ')))
    return out


PERFORMANCE = 'docs/PERFORMANCE.md'
GENERATED = {'changes/INDEX.md': render_index, 'docs/queue.md': render_queue, PERFORMANCE: render_performance}


def cmd_index():
    for rel, render in GENERATED.items():
        text = render()  # before the file is opened: PERFORMANCE.md is read for it
        with open(os.path.join(KB, rel), 'w', encoding='utf-8', newline='\n') as f:
            f.write(text)
    print('index: rebuilt ' + ', '.join(GENERATED))


# ---------------------------------------------------------------- check

class CodeView:
    """The files and names of our current line (kb.json's code_line, else what the checkout has), and for what is not in it: which
    other local branch has it. Everything is asked in a few git calls: one process for each name and branch was 5 minutes with 267
    branches (2027-01-02)."""

    def __init__(self, records=()):
        self.branches, self.line, line = local_branches(), code_line(), CFG.get('code_line')
        self.lost = line if line and self.line != line else None
        files = sorted({p for m in records for p in m.get('files') or []})
        self.texts, self.where = self.read(files), {}
        gone = [p for p in files if self.texts[p] is None]
        names = sorted({(p, n) for m in records for s in m.get('symbols') or [] for n in [kbindex.short(s)]
                        if not self.has(m.get('files') or [], n) for p in m.get('files') or []})
        if gone:
            self.look(['-l', '-e', ''], gone, lambda b, rest: (b, rest, None))
        if names:
            flags = ['-o', '-w', '-F'] + [x for n in sorted({n for _, n in names}) for x in ('-e', n)]
            self.look(flags, sorted({p for p, _ in names}), lambda b, rest: (b, *rest.split(':', 1)))

    def read(self, paths):
        """{path: text or None} in the line, by one process."""
        if not paths:
            return {}
        out = subprocess.run(['git', '-C', kbindex.code_root(), 'cat-file', '--batch'], capture_output=True, env=clean_env(),
                             input=''.join('%s:%s\n' % (self.line, p) for p in paths).encode('utf-8')).stdout
        texts, at = {}, 0
        for p in paths:
            end = out.find(b'\n', at)
            head = out[at:end].split(b' ')
            at = end + 1
            if len(head) == 3 and head[1] == b'blob':
                texts[p] = out[at:at + int(head[2])].decode('utf-8', 'replace')
                at += int(head[2]) + 1
            else:
                texts[p] = None
        return texts

    def look(self, flags, paths, parts):
        """One `git grep` over all branches; `where` keeps the newest branch for each (path, name)."""
        order = {b: i for i, b in enumerate(self.branches)}
        for line in run_git('grep', *flags, *self.branches, '--', *paths)[1].split('\n'):
            b, _, rest = line.partition(':')
            if rest and b in order:
                b, p, n = parts(b, rest)
                if (p, n) not in self.where or order[b] < order[self.where[p, n]]:
                    self.where[p, n] = b

    def text(self, path):
        return self.texts.get(path)

    def has(self, files, name):
        return any(re.search(r'\b%s\b' % re.escape(name), self.texts.get(p) or '') for p in files)

    def branch_with(self, path, name=None):
        """The newest local branch that has `path` (and, in it, the word `name`), or None."""
        return self.where.get((path, name))

    def newer(self):
        """A branch that goes on from the line, so that kb.json is out of date; not a test."""
        if self.line == 'HEAD':
            return None
        out = run_git('for-each-ref', '--contains', self.line, '--sort=-committerdate', '--format=%(refname:short)', 'refs/heads')[1].split()
        return next((b for b in out if b not in (self.line, CFG['kb_branch']) and not b.startswith(('test/', 'tmp/'))), None)


def check_card(m, body, known, issue_ids, code):
    """(errors, notes) of one card."""
    errs, notes = [], []
    stem = os.path.splitext(os.path.basename(m['_rel']))[0]
    errs += ['missing %s' % k for k in REQUIRED if not m.get(k)]
    cid = m.get('id', '')
    if cid and (cid != stem or not ID_RE.match(cid)):
        errs.append('id %r must be the file name, in lower case (%s)' % (cid, stem))
    if m.get('area') and (m['area'] not in CFG['areas'] or m['_rel'].split('/')[1] != m['area']):
        errs.append('area %s is unknown or is not the folder the card is in' % m['area'])
    if m.get('status') and m['status'] not in STATUS:
        errs.append('status %s is not one of %s' % (m['status'], ' / '.join(STATUS)))
    if m.get('default') and m['default'] not in DEFAULTS:
        errs.append('default %s is not one of %s' % (m['default'], ' / '.join(DEFAULTS)))
    if m.get('upstream') and m['upstream'].split(' ')[0] not in UPSTREAM_STATES:
        errs.append('upstream %r must start with one of %s' % (m['upstream'], ' / '.join(UPSTREAM_STATES)))
    if m.get('status') == 'superseded' and not m.get('superseded_by'):
        errs.append('superseded needs superseded_by')
    digest = m.get('digest') or ''
    if len(digest) > DIGEST_MAX:
        errs.append('digest is %d characters (at most %d)' % (len(digest), DIGEST_MAX))
    if not digest and m.get('status') != 'chore':
        errs.append('missing digest')
    if m.get('status') != 'chore':  # what docs/PERFORMANCE.md is made of
        errs += ['missing %s (docs/PERFORMANCE.md needs it: changes/README.md)' % k for k in ('chapter', 'plain', 'gain') if not m.get(k)]
        if m.get('chapter') and m['chapter'] not in CFG['chapters']:
            errs.append('chapter %s is not one of %s (kb.json)' % (m['chapter'], ' / '.join(CFG['chapters'])))
    if m.get('checked') and not DATE_RE.match(m['checked']):
        errs.append('checked %r is not a YYYY-MM-DD date' % m['checked'])
    if m.get('status') != 'chore':
        errs += ['missing section "## %s"' % s for s in SECTIONS if not section(body, s)]
    for k in ('depends_on', 'conflicts_with', 'supersedes', 'related', 'superseded_by'):
        v = m.get(k) or []
        errs += ['%s: no card %s' % (k, x) for x in ([v] if isinstance(v, str) else v) if x not in known]
    errs += ['issues: no issue record %s' % x for x in m.get('issues', []) if x not in issue_ids]
    errs += ['docs: %s not found under docs/' % d for d in m.get('docs', [])
             if not os.path.exists(os.path.join(DOCS, d.partition('#')[0]))]
    if code is None or m.get('status') == 'reverted':
        return errs, notes
    files = m.get('files', [])
    if not files and m.get('status') in ('active', 'diagnostic'):
        errs.append('no files: the hooks cannot show this card')
    for p in files:
        if code.text(p) is None:
            b = code.branch_with(p)
            (notes if b else errs).append('file %s %s' % (p, 'only on branch ' + b if b else 'does not exist'))
    for s in m.get('symbols', []):
        name = kbindex.short(s)
        if code.has(files, name):
            continue
        b = next((x for x in (code.branch_with(p, name) for p in files) if x), None)
        (notes if b else errs).append('symbol %s %s' % (s, 'only on branch ' + b if b else 'is in none of its files'))
    return errs, notes


def check_issue(m, card_ids):
    errs = []
    stem = os.path.splitext(os.path.basename(m['_rel']))[0]
    iid = m.get('id', '')
    if iid != stem or not ID_RE.match(iid):
        errs.append('id %r must be the file name, in lower case (%s)' % (iid, stem))
    if iid in card_ids:
        errs.append('id %s is also a card id' % iid)
    if m.get('kind') != 'issue':
        errs.append('kind must be issue')
    if not m.get('title'):
        errs.append('missing title')
    if m.get('state') not in ISSUE_STATES:
        errs.append('state %r is not one of %s' % (m.get('state'), ' / '.join(ISSUE_STATES)))
    if m.get('priority') and m['priority'] not in PRIORITIES:
        errs.append('priority %r is not one of %s' % (m['priority'], ' / '.join(PRIORITIES)))
    if m.get('order') not in (None, '') and not isinstance(m['order'], int):
        errs.append('order %r is not an integer' % m['order'])
    errs += ['%s %r is not a YYYY-MM-DD date' % (k, m.get(k, '')) for k in ('opened', 'updated')
             if not DATE_RE.match(m.get(k) or '')]
    errs += ['cards: no card %s' % c for c in m.get('cards', []) if c not in card_ids]
    errs += ['docs: %s not found under docs/' % d for d in m.get('docs', [])
             if not os.path.exists(os.path.join(DOCS, d.partition('#')[0]))]
    return errs


def check_links():
    """Broken relative Markdown links in every page but the templates."""
    out, pages = [], doc_files() + [m['_path'] for m, _, _ in cards() + issues()]
    for d in (KB, CARDS, ISSUES):
        pages += [os.path.join(d, n) for n in sorted(os.listdir(d)) if n.endswith('.md')] if os.path.isdir(d) else []
    for p in sorted(set(pages)):
        with open(p, encoding='utf-8') as f:
            text = re.sub(r'```.*?```|`[^`\n]*`', '', f.read(), flags=re.S)
        for target in LINK_RE.findall(text):
            t = target.partition('#')[0].replace('%20', ' ')
            if t and '://' not in t and not t.startswith('mailto:') and \
                    not os.path.exists(os.path.join(os.path.dirname(p), t)):
                out.append((os.path.relpath(p, KB).replace(os.sep, '/'), 'broken link %s' % target))
    return out


def in_use(setting, table):
    """Its value when it makes a difference, else None: not in the table, 0, or a value that means "as before" (kb.json)."""
    v = table.get(setting, '0')
    return None if v in ('0', CFG.get('as_before', {}).get(setting)) else v


def default_errors(m, table):
    """`default` says what our builds do by themselves (changes/README.md): held against the table in defaults.cpp."""
    here = [table[s] for s in m.get('settings') or [] if in_use(s, table)] if m.get('status') == 'active' else []
    if not here:
        return []
    want = 'mixed' if all(' on ' in v and ', ' not in v for v in here) else 'on'  # "28 on Windows": one system only
    return [] if m.get('default') == want else ['default is %s, but defaults.cpp has it %s (%s)' % (
        m.get('default'), want, ', '.join('%s=%s' % (s, table[s]) for s in m['settings'] if in_use(s, table)))]


def cmd_check(list_all=False):
    errs, notes = [], []
    table = play_set() if has_code() and code_line() != 'HEAD' else {}
    cs, iss = cards(), issues()
    ids = [m.get('id', '') for m, _, _ in cs]
    known, issue_ids = set(ids), {m.get('id', '') for m, _, _ in iss}
    code = CodeView([m for m, _, _ in cs if m['_ok'] and m.get('status') != 'reverted']) if has_code() else None
    if code is None:
        notes.append(('', 'no code checkout at %s: files, symbols and commits not checked' % kbindex.code_root()))
    for m, body, perr in cs + iss:
        errs += [(m['_rel'], 'front matter: ' + x) for x in perr]
        if not m['_ok']:
            continue
        if m['_rel'].startswith('issues/'):
            errs += [(m['_rel'], x) for x in check_issue(m, known)]
        else:
            e, n = check_card(m, body, known, issue_ids, code)
            e += default_errors(m, table)
            errs += [(m['_rel'], x) for x in e]
            notes += [(m['_rel'], x) for x in n]
    errs += [('changes/', 'two cards have the id %s' % i) for i in sorted(known) if i and ids.count(i) > 1]
    errs += check_links()
    for rel, render in GENERATED.items():
        try:
            with open(os.path.join(KB, rel), encoding='utf-8') as f:
                current = f.read()
        except OSError:
            current = None
        if current != render():
            errs.append((rel, 'out of date: run kb.py index'))
    named, loose = commits_by_card() if code else ({}, [])
    lower = {i.lower() for i in known}
    for cid in sorted(set(named) - lower):
        errs.append(('commit ' + named[cid][0][0], 'its Card: line names %s, which is no card' % cid))
    if code and code.lost:
        errs.append(('kb.json', 'code_line %s is no branch here' % code.lost))
    if code and code.newer():
        notes.append(('kb.json', 'code_line is %s, and %s goes on from it: set it if that is the line now' % (code.line, code.newer())))
    for rel, x in notes:
        print('NOTE  %s%s' % (rel + ': ' if rel else '', x))
    if loose:
        print('WARN  %d of our commits have no Card: line%s' % (len(loose), ':' if list_all else ' (check --list)'))
        for h, date, subject in loose if list_all else []:
            print('      %s %s %s' % (h, date, subject[:90]))
    if unconfirmed():
        print('NOTE  %d changes are on and were never looked at or listened to: kb.py unconfirmed' % len(unconfirmed()))
    for rel, x in errs:  # last, next to the count: a long list of notes hid them (2027-01-01: three commits refused, unseen)
        print('ERROR %s: %s' % (rel, x))
    print('check: %d card(s), %d issue record(s), %d error(s)' % (len(cs), len(iss), len(errs)))
    return 1 if errs else 0


# ---------------------------------------------------------------- lookups

def brief(m, body, invariants=True):
    print('%s [%s, default %s] %s  (%s)' % (m.get('id'), m.get('status'), m.get('default'), m.get('title'), m['_rel']))
    if m.get('digest'):
        print('    digest: ' + m['digest'])
    for line in section(body, 'Invariants').splitlines()[:8] if invariants else []:
        print('    ' + line)


def by_id(cid):
    cid = cid.lower()
    return next(((m, b) for m, b, _ in cards() + issues() if m.get('id', '').lower() == cid), None)


def resolve(path):
    """(checkout, path in it, absolute path) of a code file given relative to the fork or absolute."""
    p = path.strip().strip('"').replace('\\', '/')
    absolute = os.path.normpath(p if os.path.isabs(p) else os.path.join(kbindex.code_root(), p))
    root = kbindex.find_root(absolute) or kbindex.code_root()
    try:
        return root, os.path.relpath(absolute, root).replace(os.sep, '/'), absolute
    except ValueError:  # another drive
        raise SystemExit('%s is not in the fork (%s)' % (path, root))


def split_spot(arg):
    m = re.match(r'^(.{2,}?):([^:/\\]+)$', arg.strip())
    return (m.group(1), m.group(2).strip()) if m else (arg.strip(), '')


def cmd_file(path):
    _root, rel, _abs = resolve(path)
    hits = [(m, b) for m, b, _ in cards() if rel.lower() in (f.lower() for f in m.get('files', []))]
    for m, b in hits:
        brief(m, b)
    _, out = run_git('log', '--no-merges', '--date=short', '--format=%x01%h %ad %s%x02%B', *our_commits('--', rel))
    rows = [r.split('\x02', 1) for r in out.split('\x01')[1:]]
    loose = [head for head, msg in rows if not kbindex.card_lines(msg)]
    print('%s: %d card(s); %d of our commits touch it, %d without a Card: line' % (rel, len(hits), len(rows), len(loose)))
    for head in loose[:15]:
        print('  ' + head[:110])


def cmd_at(arg):
    path, spot = split_spot(arg)
    _root, rel, absolute = resolve(path)
    if not os.path.isfile(absolute):
        raise SystemExit('no file %s' % absolute)
    idx = kbindex.card_index()
    file_ids = idx['file2cards'].get(rel.lower(), set())
    if not file_ids:
        print('[kb] %s: no card lists this file.' % rel)
        return
    if not spot:
        print(kbindex.read_summary(idx, rel, file_ids))
        return
    with open(absolute, encoding='utf-8', errors='replace') as f:
        src = f.read()
    fns, extra, old = kbindex.functions(absolute, src), (), ''
    if spot.isdigit():
        line, lines = int(spot), src.splitlines()
        old = lines[line - 1] if 0 < line <= len(lines) else ''
    else:
        sym = kbindex.short(spot)
        hit = [x for x in fns if x[0] == spot or kbindex.short(x[0]) == sym]
        m = re.search(r'\b%s\b' % re.escape(sym), src)
        line = hit[0][1] if hit else src.count('\n', 0, m.start()) + 1 if m else None
        extra = (sym,)
    line, fn, _key, text = kbindex.edit_notes(idx, rel, src, fns, file_ids, old=old, line=line, extra_keys=extra)
    print(text or '[kb] %s:%s%s: no card names this spot. Cards on the file: %s' % (
        rel, line or spot, ' in %s()' % fn if fn else '', ', '.join(kbindex.ordered(idx, file_ids))))


def cmd_why(arg):
    path, spot = split_spot(arg)
    if not spot.isdigit():
        raise SystemExit('usage: kb.py why <file>:<line>')
    root, rel, _abs = resolve(path)
    rc, out = run_git('blame', '-w', '--porcelain', '-L', '%s,%s' % (spot, spot), '--', rel, root=root)
    if rc != 0 or not out:
        raise SystemExit('git blame %s:%s failed (not tracked, or past the end?)' % (rel, spot))
    sha = out.split(' ', 1)[0]
    if set(sha) == {'0'}:
        print('%s:%s  not committed yet' % (rel, spot))
        return
    print('%s:%s' % (rel, spot))
    cmd_commit(sha, root)


def cmd_commit(rev, root=None):
    rc, out = run_git('log', '-1', '--date=short', '--format=%h %ad %an: %s%x02%B', rev, root=root)
    if rc != 0:
        raise SystemExit('no commit %s' % rev)
    head, msg = out.split('\x02', 1)
    print('  ' + head)
    if run_git('rev-list', '-1', rev, '--not', '--remotes=' + CFG['upstream_remote'], root=root)[1].strip() == '':
        print('  upstream\'s own commit')
        return
    values = kbindex.card_lines(msg)
    if not values:
        print('  no Card: line')
    for v in values:
        ids, none = kbindex.parse_card_value(v)
        if none is not None:
            print('  Card: none (%s)' % none)
        for i in ids:
            hit = by_id(i)
            brief(*hit) if hit else print('  Card: %s names no card' % i)


def cmd_show(cid):
    hit = by_id(cid)
    if not hit:
        raise SystemExit('no card or issue record %s; try: kb.py find %s' % (cid, cid))
    with open(hit[0]['_path'], encoding='utf-8') as f:
        print(f.read())


def cmd_log(cid):
    rows = commits_by_card()[0].get(cid.lower(), [])
    for h, date, subject in rows:
        print('%s %s %s' % (h, date, subject))
    print('%d commit(s) name %s' % (len(rows), cid))


def cmd_find(text):
    rx, n = re.compile(re.escape(text), re.I), 0
    for p in [m['_path'] for m, _, _ in cards() + issues()] + doc_files() + [os.path.join(CARDS, 'LANDMINES.md')]:
        rel = os.path.relpath(p, KB).replace(os.sep, '/')
        if rel in GENERATED or not os.path.exists(p):
            continue
        with open(p, encoding='utf-8') as f:
            hits = [(i, line.strip()) for i, line in enumerate(f, 1) if rx.search(line)]
        for i, line in hits[:3]:
            print('%s:%d  %s' % (rel, i, line[:150]))
        if len(hits) > 3:
            print('%s  +%d more' % (rel, len(hits) - 3))
        n += bool(hits)
    print('%d page(s) mention "%s"' % (n, text))


def cmd_drift():
    n = 0
    for m, _, _ in cards():
        if not m.get('files') or m.get('status') in kbindex.DEAD:
            continue
        since = m.get('checked') or '1970-01-01'
        _, out = run_git('log', '--no-merges', '--since=%s 23:59:59' % since, '--date=short',
                         '--format=%x01%h %ad %s%x02%B', code_line(), '--', *m['files'])
        rows = [r.split('\x02', 1) for r in out.split('\x01')[1:]]
        rows = [h for h, msg in rows if m['id'].lower() not in
                [i.lower() for v in kbindex.card_lines(msg) for i in kbindex.parse_card_value(v)[0]]]
        if rows:
            n += 1
            print('%s (checked %s): %d commit(s) on its files since' % (m['id'], since, len(rows)))
            for r in rows[:5]:
                print('  ' + r[:110])
    print('%d card(s) to look at again' % n)


def unconfirmed():
    """Active cards that are on by themselves and still ask for the user's eye or ear (`confirm`)."""
    return [m for m, _, _ in cards() if m.get('confirm') and m.get('status') == 'active' and m.get('default') in ('on', 'mixed')]


def cmd_unconfirmed():
    for m in sorted(unconfirmed(), key=lambda m: (m['confirm'].split(':')[0], m['id'])):
        print('%-20s %s' % (m['id'], m['confirm']))
    print('%d changes are on by themselves, and nobody has looked at or listened to this. To be answered before a release (docs/review.md)' % len(unconfirmed()))


def cmd_left():
    """What is not in our current line: active cards without a commit in it, then the commits that have no twin there (neither the same
    change nor the same subject), by card, newest first. Tests and the series for upstream (test/, tmp/, pr/, next/, series/, v110/,
    to-upstream/) are only counted, subjects that begin with TEST left out. A commit that is listed need not be missing: it may have been written anew. Read its card."""
    line, aside = code_line(), ('test/', 'tmp/', 'pr/', 'next/', 'series/', 'v110/', 'to-upstream/')
    fmt = '--format=%x01%h%x02%S%x02%ad%x02%s%x02%B'
    inside = run_git('log', '--no-merges', '--format=%x01%s%x02%B', line, '--not', '--remotes=' + CFG['upstream_remote'])[1].split('\x01')[1:]
    subjects, ids_in = {b.split('\x02', 1)[0] for b in inside}, set()
    for b in inside:
        ids_in |= {i.lower() for v in kbindex.card_lines(b.split('\x02', 1)[1]) for i in kbindex.parse_card_value(v)[0]}
    meta = {m['id'].lower(): m for m, _, _ in cards() if m.get('id')}
    table = play_set()
    gone = [i for i, m in meta.items() if m.get('status') == 'active' and i not in ids_in and any(f.startswith('runtime/') for f in m.get('files') or [])
            and not any(s in table for s in m.get('settings') or [])]
    gone = [i for i in gone if not meta[i].get('settings') or  # its switch is in the code all the same: it went in under another card
            run_git('grep', '-q', '-w', '-F', *[x for s in meta[i]['settings'] for x in ('-e', s)], line, '--', 'runtime')[0]]
    print('our line: %s' % line)
    for i in gone:
        print('ACTIVE, BUT NO COMMIT IN THE LINE: %s (default %s)' % (i, meta[i].get('default')))
    branches = [b for b in local_branches() if not b.startswith(aside)]
    out = run_git('log', '--no-merges', '--source', '--date=short', fmt, *branches, '--not', line, '--remotes=' + CFG['upstream_remote'])[1]
    left, n = defaultdict(list), 0
    for b in out.split('\x01')[1:]:
        h, src, date, subject, msg = b.split('\x02', 4)
        if subject in subjects or subject.startswith('TEST'):
            continue
        n += 1
        ids = [i.lower() for v in kbindex.card_lines(msg) for i in kbindex.parse_card_value(v)[0]] or ['(no card)']
        for i in ids:
            left[i].append('   %s %s %s  (%s)' % (h, date, subject[:84], src))
    order = {'active': 0, 'diagnostic': 1}
    for i in sorted(left, key=lambda i: (order.get(meta.get(i, {}).get('status'), 2), left[i][0].split()[1]), reverse=False):
        m = meta.get(i, {})
        print('%s [%s, default %s]: %s' % (i, m.get('status', 'no card'), m.get('default', '-'), (m.get('gain') or '')[:110]))
        for x in left[i][:4]:
            print(x)
        if len(left[i]) > 4:
            print('   and %d more' % (len(left[i]) - 4))
    print('%d commits outside the line without a twin in it; %d branches aside (tests and series for upstream)' % (n, len(local_branches()) - len(branches)))


def cmd_incoming(ref):
    rc, out = run_git('diff', '--name-only', code_line() + '...' + ref)
    if rc != 0:
        raise SystemExit('cannot compare HEAD with %s' % ref)
    changed, n = {p.lower() for p in out.splitlines()}, 0
    for m, b, _ in cards():
        hit = [f for f in m.get('files', []) if f.lower() in changed]
        if hit and m.get('status') not in kbindex.DEAD:
            n += 1
            brief(m, b)
            print('    changed by %s: %s' % (ref, ', '.join(hit)))
    print('%s changes %d file(s); %d card(s) to read before merging it' % (ref, len(changed), n))


def cmd_new(kind, *args):
    if kind == 'card' and len(args) == 2 and args[0] in CFG['areas']:
        path = os.path.join(CARDS, args[0], args[1] + '.md')
    elif kind == 'issue' and len(args) == 1:
        path = os.path.join(ISSUES, args[0] + '.md')
    else:
        raise SystemExit('usage: kb.py new card <area> <id> | new issue <id>   (areas: %s)' % ', '.join(CFG['areas']))
    if not ID_RE.match(args[-1]) or by_id(args[-1]):
        raise SystemExit('%s is taken, or not lower-case letters, digits and dashes' % args[-1])
    with open(os.path.join(KB, 'templates', kind + '.md'), encoding='utf-8') as f:
        text = f.read()
    text = text.replace('{{ID}}', args[-1]).replace('{{AREA}}', args[0]).replace('{{DATE}}', time.strftime('%Y-%m-%d'))
    os.makedirs(os.path.dirname(path), exist_ok=True)
    with open(path, 'w', encoding='utf-8', newline='\n') as f:
        f.write(text)
    print('wrote ' + path)


COMMANDS = {'index': (cmd_index, 0), 'file': (cmd_file, 1), 'at': (cmd_at, 1), 'why': (cmd_why, 1),
            'show': (cmd_show, 1), 'find': (cmd_find, 1), 'log': (cmd_log, 1), 'commit': (cmd_commit, 1),
            'drift': (cmd_drift, 0), 'left': (cmd_left, 0), 'unconfirmed': (cmd_unconfirmed, 0), 'incoming': (cmd_incoming, 1)}


def main(argv):
    if hasattr(sys.stdout, 'reconfigure'):
        sys.stdout.reconfigure(encoding='utf-8')
    if argv and argv[0] == 'check' and argv[1:] in ([], ['--list']):
        return cmd_check(bool(argv[1:]))
    if argv and argv[0] == 'new' and len(argv) > 1:
        return cmd_new(*argv[1:])
    if not argv or argv[0] not in COMMANDS or len(argv) - 1 != COMMANDS[argv[0]][1]:
        print(__doc__)
        return 0 if argv in ([], ['--help'], ['-h']) else 2
    return COMMANDS[argv[0]][0](*argv[1:])


if __name__ == '__main__':
    sys.exit(main(sys.argv[1:]))
