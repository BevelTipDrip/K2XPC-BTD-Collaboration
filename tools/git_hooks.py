"""The fork's git hooks, for both kinds of commit (one hooks folder serves every worktree of the repo):

  py -3.14 tools/git_hooks.py install | uninstall     put them in the code repo (never over a hook that is not ours)

  commit-msg   code branches: WARNS when the message has no `Card: <id>` / `Card: none (<reason>)` line in its last
               paragraph, names an unknown card, or has a subject over 72 characters. Never blocks.
  pre-commit   the kb branch: rebuilds changes/INDEX.md, docs/queue.md and docs/PERFORMANCE.md, adds them to the commit, then runs
               `kb.py check` and BLOCKS the commit on errors. Code branches: does nothing.

Off for one commit: KB_GIT_HOOKS_OFF=1 (or git commit --no-verify). Hooks that are not ours are never overwritten.
Standard library only. Copied from another of the user's knowledge bases on 2026-12-22; the marker that tells our hooks from
others comes from kb.json's state_dir, so each project recognises only its own.
"""
import os
import re
import subprocess
import sys

TOOLS = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, TOOLS)
import kbindex  # noqa: E402

HOOKS = ('commit-msg', 'pre-commit')
MARKER = '%s git hook' % kbindex.config()['state_dir']
SUBJECT_MAX = 72
TRAILER_RE = re.compile(r'^[A-Za-z0-9][A-Za-z0-9-]*:\s')
HINT = ('add to the last paragraph of the message:  Card: <id>   or   Card: none (<reason>)\n'
        '  then: git commit --amend')
SCRIPT = '''#!/bin/sh
# %s (installed by tools/git_hooks.py; edit that file, not this one).
[ "${KB_GIT_HOOKS_OFF:-0}" = 1 ] && exit 0
helper='%s'
[ -f "$helper" ] || exit 0
py -3.14 "$helper" %s "$@"
'''


def git(*args, cwd=None):
    out = subprocess.run(['git'] + (['-C', cwd] if cwd else []) + list(args), capture_output=True, text=True,
                         encoding='utf-8', errors='replace')
    return out.returncode, out.stdout.strip()


def on_kb_branch():
    """Whether the commit being made is in a worktree of the knowledge base."""
    _, top = git('rev-parse', '--show-toplevel')
    return bool(top) and os.path.isfile(os.path.join(top, 'kb.json'))


# ---------------------------------------------------------------- commit-msg

def clean_message(text):
    """The message as git stores it: comment lines dropped, everything below a scissors line cut."""
    out = []
    for line in text.replace('\r\n', '\n').split('\n'):
        if line.startswith('#'):
            if '>8' in line:
                break
            continue
        out.append(line.rstrip())
    return '\n'.join(out).strip('\n')


def trailers(message):
    """The last paragraph's `Key: value` lines, when that paragraph (not the subject) is all trailers."""
    paras = [p for p in re.split(r'\n\s*\n', message) if p.strip()]
    lines = paras[-1].split('\n') if len(paras) > 1 else []
    return lines if lines and all(TRAILER_RE.match(x) or x[:1].isspace() for x in lines) else []


def message_warnings(message, known_ids):
    subject = message.split('\n', 1)[0]
    if not message.strip() or subject.startswith(('fixup!', 'squash!', 'amend!')):
        return []
    out = []
    if len(subject) > SUBJECT_MAX:
        out.append('the subject is %d characters; the limit is %d' % (len(subject), SUBJECT_MAX))
    values = [x.split(':', 1)[1] for x in trailers(message) if x.lower().startswith('card:')]
    if not values:
        out.append(('the Card: line is not in the last paragraph, so git does not read it as a trailer; '
                    if kbindex.card_lines(message) else 'no Card: line; ') + HINT)
    lower = {i.lower() for i in known_ids}
    for v in values:
        ids, none = kbindex.parse_card_value(v)
        if none == '':
            out.append('Card: none needs a reason: Card: none (<why this commit has no card>)')
        if none is None and not ids:
            out.append('empty Card: line; ' + HINT)
        out += ['Card: %s names no card yet: write it (kb.py new card <area> %s)' % (i, i)
                for i in ids if i.lower() not in lower]
    return out


def commit_msg(path):
    rc, merge_head = git('rev-parse', '--git-path', 'MERGE_HEAD')
    if on_kb_branch() or (rc == 0 and os.path.exists(merge_head)):
        return 0
    with open(path, encoding='utf-8', errors='replace') as f:
        for w in message_warnings(clean_message(f.read()), kbindex.card_ids()):
            sys.stderr.write('WARNING (knowledge base): %s\n' % w)
    return 0


# ---------------------------------------------------------------- pre-commit

def pre_commit():
    if not on_kb_branch():
        return 0
    _, top = git('rev-parse', '--show-toplevel')
    env = {k: v for k, v in os.environ.items() if not k.startswith('GIT_')}  # kb.py reads the code checkout's git
    env['KB_DIR'] = top
    kb = [sys.executable, os.path.join(top, 'tools', 'kb.py')]
    if subprocess.run(kb + ['index'], env=env, stdout=subprocess.DEVNULL).returncode:
        sys.stderr.write('pre-commit (knowledge base): kb.py index failed\n')
        return 1
    git('add', '--', 'changes/INDEX.md', 'docs/queue.md', 'docs/PERFORMANCE.md', cwd=top)
    out = subprocess.run(kb + ['check'], env=env, capture_output=True, text=True, encoding='utf-8', errors='replace')
    if out.returncode:
        sys.stderr.write(out.stdout + out.stderr + 'pre-commit (knowledge base): commit stopped. Correct the errors '
                         'above, or set KB_GIT_HOOKS_OFF=1 for this commit.\n')
        return 1
    return 0


# ---------------------------------------------------------------- install

def hooks_dir(code_root):
    rc, common = git('rev-parse', '--path-format=absolute', '--git-common-dir', cwd=code_root)
    if rc != 0:
        raise SystemExit('not a git repo: %s' % code_root)
    if git('config', 'core.hooksPath', cwd=code_root)[1]:
        raise SystemExit('core.hooksPath is set in %s, so git would not run hooks from .git/hooks' % code_root)
    return os.path.join(common, 'hooks')


def is_ours(path):
    with open(path, encoding='utf-8', errors='replace') as f:
        return MARKER in f.read(400)


def install(folder, remove=False):
    os.makedirs(folder, exist_ok=True)
    status = 0
    for name in HOOKS:
        path = os.path.join(folder, name)
        if os.path.exists(path) and not is_ours(path):
            print('%s is not ours: left alone' % path)
            status = 1
        elif remove:
            if os.path.exists(path):
                os.remove(path)
                print('removed ' + path)
        else:
            with open(path, 'w', encoding='utf-8', newline='\n') as f:
                f.write(SCRIPT % (MARKER, os.path.abspath(__file__).replace('\\', '/'), name))
            os.chmod(path, 0o755)
            print('installed ' + path)
    return status


def main(argv):
    if argv[:1] == ['pre-commit']:
        return pre_commit()
    if argv[:1] == ['commit-msg'] and len(argv) > 1:
        try:
            return commit_msg(argv[1])
        except Exception as exc:  # a warning must never stop a commit
            sys.stderr.write('commit-msg check skipped (%s: %s)\n' % (type(exc).__name__, exc))
            return 0
    if argv in (['install'], ['uninstall']):
        return install(hooks_dir(kbindex.code_root()), remove=argv == ['uninstall'])
    print(__doc__)
    return 2


if __name__ == '__main__':
    sys.exit(main(sys.argv[1:]))
