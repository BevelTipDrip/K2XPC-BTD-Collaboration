"""Tests for the knowledge-base tools, in temporary folders: `py -3.14 tools/test_kb.py`. Standard library only.

Each test builds a small fork (a git repo with an `upstream` remote) and a knowledge base as a `kb` worktree of it,
the same layout as the real one, then runs the real scripts as Claude Code and git do.
"""
import json
import os
import re
import shutil
import stat
import subprocess
import sys
import tempfile
import unittest

TOOLS = os.path.dirname(os.path.abspath(__file__))
PY = sys.executable
with open(os.path.join(TOOLS, '..', 'kb.json'), encoding='utf-8') as _f:
    CFG = json.load(_f)
AREA = next(iter(CFG['areas']))  # any area of the project: the card below goes there
MARKER = CFG['root_marker'].split('/')  # the file that marks the top of a checkout
CPP = '''#include <foo.h>

void PAD_READER::ReadPad( const APAD6& aElem )
{
    if( aElem.rotation )
        rotate( aElem );
}


int unrelated()
{
    return 1;
}
'''
CARD = '''---
id: pad-rotation
title: Pad rotation is read in the footprint's frame
digest: Rotate after mirroring, never before.
chapter: renderer
plain: The pad was mirrored.
gain: none
area: %s
status: active
default: on
origin: ours
upstream: candidate
files:
  - runtime/src/gpu/surface.cpp
symbols:
  - PAD_READER::ReadPad
checked: 2026-01-01
---
## What it does

Reads the rotation.

## Invariants

- `ReadPad` rotates after the mirror step.

## Interactions

- None.

## Evidence

- None yet.

## History and pitfalls

- None yet.
''' % AREA
ISSUE = '''---
id: importer
kind: issue
title: Importer accuracy
state: open
opened: 2026-01-01
updated: 2026-01-01
---
## Now
'''


def force_rmtree(path):
    def on_error(fn, p, _exc):
        os.chmod(p, stat.S_IWRITE)
        fn(p)
    shutil.rmtree(path, onerror=on_error)


def write(path, text):
    os.makedirs(os.path.dirname(path), exist_ok=True)
    with open(path, 'w', encoding='utf-8', newline='\n') as f:
        f.write(text)


class Base(unittest.TestCase):
    def setUp(self):
        self.tmp = os.path.realpath(tempfile.mkdtemp(prefix='kb test '))  # a space, as in the real path
        self.addCleanup(force_rmtree, self.tmp)
        self.up, self.code, self.kb = (os.path.join(self.tmp, d) for d in ('up', 'code', 'kb'))
        self.env = {k: v for k, v in os.environ.items() if not k.startswith(('GIT_', 'KB_'))}
        self.env.update(KB_STATE_DIR=os.path.join(self.tmp, 'state'), KB_CODE_ROOT=self.code,
                        GIT_AUTHOR_NAME='t', GIT_AUTHOR_EMAIL='t@example.com', GIT_COMMITTER_NAME='t',
                        GIT_COMMITTER_EMAIL='t@example.com', GIT_CONFIG_GLOBAL=os.devnull)
        write(os.path.join(self.up, *MARKER), 'x\n')
        write(os.path.join(self.up, 'runtime', 'src', 'gpu', 'surface.cpp'), CPP)
        write(os.path.join(self.up, 'runtime', 'src', 'plain.cpp'), 'int f()\n{\n    return 0;\n}\n')
        self.git('init', '-q', '-b', 'master', cwd=self.up)
        self.git('add', '-A', cwd=self.up)
        self.git('commit', '-q', '-m', 'upstream', cwd=self.up)
        self.git('clone', '-q', '-o', 'upstream', self.up, self.code, cwd=self.tmp)
        self.git('switch', '-q', '-c', 'main')
        tree = self.git('hash-object', '-t', 'tree', '-w', os.devnull).stdout.strip()
        root = self.git('commit-tree', tree, '-m', 'kb').stdout.strip()
        self.git('branch', 'kb', root)
        self.git('worktree', 'add', '-q', self.kb, 'kb')
        shutil.copytree(TOOLS, os.path.join(self.kb, 'tools'), ignore=shutil.ignore_patterns('__pycache__'))
        with open(os.path.join(TOOLS, '..', 'kb.json'), encoding='utf-8') as f:
            write(os.path.join(self.kb, 'kb.json'), re.sub(r'"code_line": "[^"]*"', '"code_line": ""', f.read()))
        write(os.path.join(self.kb, '.gitignore'), '__pycache__/\n')
        self.card_path = os.path.join(self.kb, 'changes', AREA, 'pad-rotation.md')
        write(self.card_path, CARD)
        write(os.path.join(self.kb, 'issues', 'importer.md'), ISSUE)
        write(os.path.join(self.kb, 'changes', 'README.md'), '# Cards\n')
        os.makedirs(os.path.join(self.kb, 'docs'))
        write(os.path.join(self.kb, 'docs', 'PERFORMANCE.md'), '# Changes\n\n<!-- cards: unused -->\n<!-- end -->\n')
        self.cpp = os.path.join(self.code, 'runtime', 'src', 'gpu', 'surface.cpp')

    def run_(self, args, cwd, ok=True, **kw):
        out = subprocess.run(args, cwd=cwd, env=dict(self.env, **kw.pop('env', {})), capture_output=True, text=True,
                             encoding='utf-8', **kw)
        if ok:
            self.assertEqual(out.returncode, 0, '%s\n%s%s' % (args, out.stdout, out.stderr))
        return out

    def git(self, *args, cwd=None, ok=True, **kw):
        return self.run_(['git'] + list(args), cwd or self.code, ok, **kw)

    def tool(self, *args, ok=True):
        return self.run_([PY, os.path.join(self.kb, 'tools', 'kb.py')] + list(args), self.tmp, ok).stdout

    def commit_code(self, message, text='// change\n', path=None):
        with open(path or self.cpp, 'a', encoding='utf-8', newline='\n') as f:
            f.write(text)
        return self.git('commit', '-q', '-a', '-m', message)

    def hook(self, event, tool='', session='s1', **tool_input):
        """(decision, text) the hook returns for an event."""
        data = {'hook_event_name': event, 'tool_name': tool, 'tool_input': tool_input, 'session_id': session,
                'cwd': self.tmp, 'source': 'startup'}
        out = self.run_([PY, os.path.join(self.kb, 'tools', 'kb_hook.py')], self.tmp, input=json.dumps(data)).stdout
        log = os.path.join(self.env['KB_STATE_DIR'], 'hook.log')
        if os.path.exists(log):
            with open(log, encoding='utf-8') as f:
                self.assertNotIn('"error"', f.read())
        if not out:
            return None, ''
        o = json.loads(out)['hookSpecificOutput']
        return o.get('permissionDecision', 'context'), o.get('permissionDecisionReason') or o['additionalContext']


class Tool(Base):
    def test_check_is_clean_then_finds_errors(self):
        self.tool('index')
        self.assertIn('0 error(s)', self.tool('check'))
        write(self.card_path, CARD.replace('PAD_READER::ReadPad', 'NoSuchName').replace('Rotate after', 'x' * 170))
        out = self.run_([PY, os.path.join(self.kb, 'tools', 'kb.py'), 'check'], self.tmp, ok=False)
        self.assertEqual(out.returncode, 1)
        self.assertIn('symbol NoSuchName is in none of its files', out.stdout)
        self.assertIn('digest is', out.stdout)

    def test_code_on_another_branch_is_a_note(self):
        self.git('switch', '-q', '-c', 'feature')
        write(os.path.join(self.code, 'runtime', 'src', 'new.cpp'), 'int Fresh()\n{\n    return 1;\n}\n')
        self.git('add', '-A')
        self.git('commit', '-q', '-m', 'Add it\n\nCard: pad-rotation')
        self.git('switch', '-q', 'main')
        write(self.card_path, CARD.replace('symbols:', '  - runtime/src/new.cpp\nsymbols:\n  - Fresh'))
        self.tool('index')
        out = self.tool('check')
        self.assertIn('file runtime/src/new.cpp only on branch feature', out)
        self.assertIn('0 error(s)', out)

    def test_commits_are_found_by_their_card_line_after_a_rebase(self):
        self.commit_code('Rotate pads\n\nCard: pad-rotation')
        self.assertIn('1 commit(s) name pad-rotation', self.tool('log', 'pad-rotation'))
        before = self.git('rev-parse', 'HEAD').stdout
        write(os.path.join(self.up, 'runtime', 'src', 'plain.cpp'), 'int f()\n{\n    return 2;\n}\n')
        self.git('commit', '-q', '-a', '-m', 'upstream moves on', cwd=self.up)
        self.git('fetch', '-q', 'upstream')
        self.assertIn('1 file(s); 0 card(s)', self.tool('incoming', 'upstream/master'))
        self.git('rebase', '-q', 'upstream/master')
        self.assertNotEqual(before, self.git('rev-parse', 'HEAD').stdout)
        self.assertIn('1 commit(s) name pad-rotation', self.tool('log', 'pad-rotation'))
        last = CPP.count('\n') + 1
        self.assertIn('pad-rotation [active', self.tool('why', 'runtime/src/gpu/surface.cpp:%d' % last))
        self.assertIn("upstream's own commit", self.tool('why', 'runtime/src/gpu/surface.cpp:1'))

    def test_coverage_drift_and_incoming(self):
        self.commit_code('No card here')
        self.tool('index')
        self.assertIn('1 of our commits have no Card: line', self.tool('check'))
        self.assertIn('pad-rotation (checked 2026-01-01): ', self.tool('drift'))
        write(os.path.join(self.up, 'runtime', 'src', 'gpu', 'surface.cpp'), '// moved\n' + CPP)
        self.git('commit', '-q', '-a', '-m', 'upstream changes the renderer', cwd=self.up)
        self.git('fetch', '-q', 'upstream')
        self.assertIn('1 card(s) to read before merging', self.tool('incoming', 'upstream/master'))

    def test_default_is_held_against_the_code_and_left_names_what_is_outside(self):
        write(os.path.join(self.code, 'runtime', 'src', 'defaults.cpp'), 'x ALL[] = {\n    { "KZ_PAD", "1" },\n#ifdef _WIN32\n    { "KZ_WIN", "2" },\n#endif\n};\n')
        self.git('add', '-A')
        self.git('commit', '-q', '-m', 'Defaults\n\nCard: none (test)')
        conf = os.path.join(self.kb, 'kb.json')
        with open(conf, encoding='utf-8') as f:
            write(conf, f.read().replace('"code_line": ""', '"code_line": "main"'))
        check = lambda: (self.tool('index'), self.run_([PY, os.path.join(self.kb, 'tools', 'kb.py'), 'check'], self.tmp, ok=None).stdout)[1]
        card = lambda name, default: write(self.card_path, re.sub(r'^default:.*$', 'default: ' + default, re.sub(r'^status:', 'settings: [%s]\nstatus:' % name, CARD, flags=re.M), flags=re.M))
        card('KZ_PAD', 'off')
        self.assertIn('default is off, but defaults.cpp has it on (KZ_PAD=1)', check())
        card('KZ_PAD', 'on')
        self.assertNotIn('default is', check())
        card('KZ_WIN', 'on')
        self.assertIn('has it mixed (KZ_WIN=2 on Windows)', check())
        self.git('switch', '-q', '-c', 'feature/other')
        write(os.path.join(self.code, 'runtime', 'src', 'plain.cpp'), 'int g();\n')
        self.git('commit', '-q', '-a', '-m', 'Left behind\n\nCard: pad-rotation')
        out = self.tool('left')
        self.assertIn('Left behind  (feature/other)', out)
        self.assertIn('1 commits outside the line', out)

    def test_unknown_card_in_a_commit_is_an_error(self):
        self.commit_code('Typo\n\nCard: pad-rotatoin')
        self.tool('index')
        self.assertIn('names pad-rotatoin, which is no card', self.tool('check', ok=False))

    def test_at(self):
        self.assertIn('Rotate after mirroring', self.tool('at', 'runtime/src/gpu/surface.cpp:ReadPad'))
        self.assertIn('no card names this spot', self.tool('at', 'runtime/src/gpu/surface.cpp:12'))


class ClaudeHook(Base):
    def test_read_once(self):
        self.assertIn('pad-rotation', self.hook('PostToolUse', 'Read', file_path=self.cpp)[1])
        self.assertEqual(self.hook('PostToolUse', 'Read', file_path=self.cpp), (None, ''))
        self.hook('SessionStart')
        self.assertIn('pad-rotation', self.hook('PostToolUse', 'Read', file_path=self.cpp)[1])

    def test_first_edit_is_declined_once(self):
        edit = dict(file_path=self.cpp, old_string='rotate( aElem );', new_string='spin( aElem );')
        decision, text = self.hook('PreToolUse', 'Edit', **edit)
        self.assertEqual(decision, 'deny')
        self.assertIn('rotates after the mirror step', text)
        self.assertEqual(self.hook('PreToolUse', 'Edit', **edit), (None, ''))
        self.assertEqual(self.hook('PreToolUse', 'Edit', file_path=self.cpp, old_string='return 1;',
                                   new_string='return 2;'), (None, ''))

    def test_shell_reads(self):
        for i, cmd in enumerate(('sed -n 1,5p "%s"' % self.cpp.replace('\\', '/'),
                                 'cd "%s" && grep -n rot runtime/src/gpu/surface.cpp' % self.code.replace('\\', '/'),
                                 'Get-Content runtime\\src\\gpu\\surface.cpp')):
            decision, text = self.hook('PostToolUse', 'Bash', session='r%d' % i, command=cmd)
            self.assertEqual(decision, 'context', cmd)
            self.assertIn('pad-rotation', text)
        self.assertEqual(self.hook('PostToolUse', 'Bash', command='cat runtime/src/plain.cpp'), (None, ''))

    def test_shell_edits_are_declined_once(self):
        cmds = ("sed -i 's/rotate(/spin(/' runtime/src/gpu/surface.cpp",
                'echo x >> runtime/src/gpu/surface.cpp',
                'git apply <<EOF\n--- a/runtime/src/gpu/surface.cpp\n+++ b/runtime/src/gpu/surface.cpp\nEOF',
                "python - <<EOF\np='runtime/src/gpu/surface.cpp'\nopen(p,'w').write('')\nEOF",
                'Set-Content -Path runtime\\src\\gpu\\surface.cpp -Value x',
                'cp /tmp/a.cpp runtime/src/gpu/surface.cpp',
                "sed -i 's/;/,/' runtime/src/gpu/surface.cpp",
                'for f in runtime/src/gpu/surface.cpp x.cpp; do sed -i s/a/b/ $f; done',
                'F=runtime/src/gpu/surface.cpp; echo x > "$F"',
                'rm runtime/src/gpu/surface.cpp',
                'grep -n x a.txt && mv b.cpp runtime/src/gpu/surface.cpp')
        for i, cmd in enumerate(cmds):
            decision, text = self.hook('PreToolUse', 'Bash', session='e%d' % i, command=cmd)
            self.assertEqual(decision, 'deny', cmd)
            self.assertIn('Rotate after mirroring', text)
            self.assertEqual(self.hook('PreToolUse', 'Bash', session='e%d' % i, command=cmd), (None, ''), cmd)

    def test_shell_commands_that_only_read_are_not_declined(self):
        for cmd in ('sed -n 1,5p runtime/src/gpu/surface.cpp', 'grep -i rotate runtime/src/gpu/surface.cpp > out.log',
                    'git diff runtime/src/gpu/surface.cpp', 'ninja 2>&1 | tail -3', 'git log -- runtime/src/gpu/surface.cpp',
                    "sed -i 's/a/b/' notes.md; grep -n rotate runtime/src/gpu/surface.cpp", 'cp runtime/src/gpu/surface.cpp /tmp/x.cpp',
                    "grep -c x runtime/src/gpu/surface.cpp; python - <<'EOF'\nopen('notes.md','w').write('x')\nEOF\necho done",
                    "python - <<'EOF'\nopen('notes.md','w').write('x')\nEOF\ngrep -n rotate runtime/src/gpu/surface.cpp | head"):
            self.assertEqual(self.hook('PreToolUse', 'Bash', command=cmd), (None, ''), cmd)

    def test_a_script_that_edits_a_carded_file_is_caught_afterwards(self):
        self.hook('SessionStart')
        self.assertEqual(self.hook('PostToolUse', 'Bash', command='python fix.py'), (None, ''))
        with open(self.cpp, 'a', encoding='utf-8') as f:
            f.write('// x\n')
        os.utime(self.cpp, (1, 1))
        decision, text = self.hook('PostToolUse', 'Bash', command='python fix.py')
        self.assertEqual(decision, 'context')
        self.assertIn('This command changed runtime/src/gpu/surface.cpp', text)


class GitHooks(Base):
    def setUp(self):
        super().setUp()
        self.run_([PY, os.path.join(self.kb, 'tools', 'git_hooks.py'), 'install'], self.tmp)

    def test_commit_msg_warns_and_never_blocks(self):
        self.assertIn('no Card: line', self.commit_code('Change it').stderr)
        self.assertIn('names no card yet', self.commit_code('Change it\n\nCard: nope').stderr)
        self.assertIn('needs a reason', self.commit_code('Change it\n\nCard: none').stderr)
        self.assertIn('not in the last paragraph', self.commit_code('Change\n\nCard: pad-rotation\n\nMore.').stderr)
        self.assertIn('73 characters', self.commit_code('x' * 73 + '\n\nCard: pad-rotation').stderr)
        self.assertEqual(self.commit_code('Change it\n\nBody.\n\nCard: pad-rotation\nCo-Authored-By: a <b>').stderr, '')
        self.assertEqual(self.commit_code('Change it\n\nCard: none (build)').stderr, '')

    def test_pre_commit_rebuilds_the_lists_and_blocks_errors(self):
        self.git('add', '-A', cwd=self.kb)
        self.git('commit', '-q', '-m', 'First', cwd=self.kb)
        self.assertEqual(self.git('status', '--porcelain', cwd=self.kb).stdout, '')
        self.assertIn('pad-rotation', self.git('show', 'HEAD:changes/INDEX.md', cwd=self.kb).stdout)
        self.assertIn('importer', self.git('show', 'HEAD:docs/queue.md', cwd=self.kb).stdout)
        write(self.card_path, CARD.replace('status: active', 'status: great'))
        out = self.git('commit', '-q', '-a', '-m', 'Second', cwd=self.kb, ok=False)
        self.assertNotEqual(out.returncode, 0)
        self.assertIn('status great is not one of', out.stderr)
        self.git('commit', '-q', '-a', '-m', 'Second', cwd=self.kb, env={'KB_GIT_HOOKS_OFF': '1'})

    def test_install_leaves_other_hooks_alone(self):
        path = os.path.join(self.code, '.git', 'hooks', 'pre-commit')
        write(path, '#!/bin/sh\nexit 0\n')
        out = self.run_([PY, os.path.join(self.kb, 'tools', 'git_hooks.py'), 'install'], self.tmp, ok=False)
        self.assertIn('not ours', out.stdout)
        with open(path) as f:
            self.assertEqual(f.read(), '#!/bin/sh\nexit 0\n')


if __name__ == '__main__':
    unittest.main()
