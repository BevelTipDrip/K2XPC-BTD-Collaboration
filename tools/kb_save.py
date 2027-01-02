"""Commit and push the knowledge base in one go, and say plainly whether it went through.

  py -3.14 kb/tools/kb_save.py MESSAGE_FILE            the commit message as it is to be (subject, `Card: <id>`, trailers)
  py -3.14 kb/tools/kb_save.py --dry MESSAGE_FILE      everything but the commit and the push

In this order, and it stops at the first thing wrong, before anything is committed: one save at a time; the message (subject at most
72 characters); kb.py index and kb.py check; nothing private in what goes up (the patterns are in private.txt in the state folder
under %LOCALAPPDATA%, one regular expression a line: not here, as this file is public). Then commit, push, and a look at the fork.
The last line is `SAVED <hash> <subject>` or `NOT SAVED: <why>`, and the exit code 0 or 1. Some 10 s (made 2027-01-02: the check
took 5 minutes before, and three refused commits went unseen)."""
import os
import re
import subprocess
import sys
import time

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import kbindex  # noqa: E402

KB, CFG = kbindex.kb_dir(), kbindex.config()
LOCK = os.path.join(kbindex.state_dir(), 'save.lock')


def git(*args):
    out = subprocess.run(['git', '-C', KB] + list(args), capture_output=True, text=True, encoding='utf-8', errors='replace')
    return out.returncode, (out.stdout + out.stderr).strip()


def stop(why):
    print('NOT SAVED: ' + why)
    raise SystemExit(1)


def save(path, dry):
    with open(path, encoding='utf-8') as f:
        message = f.read()
    subject = message.split('\n', 1)[0]
    if not subject.strip() or len(subject) > 72:
        stop('the subject has %d characters (1 to 72)' % len(subject))
    names = os.path.join(kbindex.state_dir(), 'private.txt')
    if not os.path.exists(names):
        stop('no list of private words: %s (one regular expression a line)' % names)
    with open(names, encoding='utf-8') as f:
        private = re.compile('|'.join('(?:%s)' % x.strip() for x in f if x.strip() and not x.startswith('#')), re.I)
    if git('rev-parse', '--abbrev-ref', 'HEAD')[1] != CFG['kb_branch']:
        stop('%s is not on branch %s' % (KB, CFG['kb_branch']))
    for step in ('index', 'check'):
        out = subprocess.run([sys.executable, os.path.join(KB, 'tools', 'kb.py'), step], capture_output=True, text=True, encoding='utf-8')
        if out.returncode:
            stop('kb.py %s:\n  %s' % (step, '\n  '.join([x for x in out.stdout.split('\n') if x.startswith('ERROR')] or [out.stderr[-600:]])))
    git('add', '-A')
    if not git('diff', '--cached', '--name-only')[1]:
        stop('nothing has changed')
    where, hits = '', []
    for x in git('diff', '--cached', '--unified=0')[1].split('\n') + ['+++ b/(the message)'] + ['+' + x for x in message.split('\n')]:
        if x.startswith('+++ '):
            where = x[6:]
        elif x.startswith('+') and private.search(x):
            hits.append(where)
    if hits:
        stop('something private in ' + ', '.join(sorted(set(hits))))
    print(git('diff', '--cached', '--shortstat')[1])
    if dry:
        print('DRY: would be saved')
        return
    rc, out = git('commit', '-q', '-F', os.path.abspath(path))
    if rc:
        stop('git commit: ' + out[-800:])
    rc, out = git('-c', 'credential.helper=', '-c', 'credential.helper=!gh auth git-credential', 'push', 'origin', CFG['kb_branch'])
    here, there = git('rev-parse', 'HEAD')[1], git('ls-remote', 'origin', 'refs/heads/' + CFG['kb_branch'])[1].split('\t')[0]
    if rc or here != there:
        stop('committed here as %s, but the fork does not have it: %s' % (here[:9], out[-400:]))
    print('SAVED %s %s' % (here[:9], subject))


def main(argv):
    dry = '--dry' in argv
    rest = [a for a in argv if a != '--dry']
    if len(rest) != 1:
        print(__doc__)
        return 2
    os.makedirs(os.path.dirname(LOCK), exist_ok=True)
    try:
        if os.path.exists(LOCK) and time.time() - os.path.getmtime(LOCK) > 900:
            os.remove(LOCK)  # left by a save that was killed
        os.close(os.open(LOCK, os.O_CREAT | os.O_EXCL))
    except FileExistsError:
        stop('another save is running (%s)' % LOCK)
    try:
        save(rest[0], dry)
    finally:
        os.remove(LOCK)
    return 0


if __name__ == '__main__':
    sys.exit(main(sys.argv[1:]))
