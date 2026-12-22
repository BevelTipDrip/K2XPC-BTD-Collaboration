"""Front matter of knowledge-base records (cards, issues): read and write, standard library only.
(From the MediEvil knowledge base, 2026-12-19, by way of another of the user's, copied 2026-12-22.)

The stored form is the one Obsidian writes itself, so an edit in its Properties panel or a Bases view changes only
its own line: flat YAML, lists one item per line (`key:` then `  - item`), an empty list as `[]`, scalars quoted when
YAML would misread them (a `: ` or ` #` inside, a leading indicator character, a number-looking value), links to
other records as quoted wikilinks (`- "[[id]]"`). `on` / `off` stay plain (strings in YAML 1.2 / Obsidian).
Integer keys (`INT_KEYS`: an issue record's `order`) are written bare and read back as int.

`parse` also reads the old form (lists as `a, b, c` on one line) so tools keep working during a conversion; link
brackets are stripped, so callers always see plain ids.
"""
import re

LIST_KEYS = ('files', 'symbols', 'settings', 'tests', 'docs', 'depends_on', 'conflicts_with',
             'supersedes', 'related', 'cards', 'aliases', 'issues')
LINK_KEYS = ('depends_on', 'conflicts_with', 'supersedes', 'related', 'superseded_by', 'cards', 'issues')
INT_KEYS = ('order',)  # issue records: plain integers (an Obsidian number property), read back as int
YAML_WORDS = {'true', 'false', 'yes', 'no', 'null', '~', 'y', 'n'}
FM_RE = re.compile(r'^---\r?\n(.*?)\r?\n---\r?\n(.*)$', re.S)
LINK_RE = re.compile(r'^\[\[(.*?)(\|.*)?\]\]$')


def _unquote(s):
    s = s.strip()
    if len(s) >= 2 and s[0] == s[-1] == '"':
        return s[1:-1].replace('\\"', '"').replace('\\\\', '\\')
    if len(s) >= 2 and s[0] == s[-1] == "'":
        return s[1:-1].replace("''", "'")
    return s


def _flow_items(s):
    """`[a, "b, c", '[[d]]']` -> items (quotes respected)."""
    items, cur, quote = [], '', None
    for ch in s.strip()[1:-1]:
        if quote:
            cur += ch
            if ch == quote:
                quote = None
        elif ch in '"\'':
            quote = ch
            cur += ch
        elif ch == ',':
            items.append(cur)
            cur = ''
        else:
            cur += ch
    if cur.strip():
        items.append(cur)
    return [_unquote(x) for x in items if x.strip()]


def unlink(value):
    return LINK_RE.sub(r'\1', value.strip())


def parse(text):
    """(meta, body, errors, order). List keys are lists, link values plain ids; None if there is no front matter."""
    m = FM_RE.match(text)
    if not m:
        return None, text, ['no front matter'], []
    meta, order, errors, key = {}, [], [], None
    block_list = set()
    for n, line in enumerate(m.group(1).splitlines(), 2):
        if not line.strip() or line.lstrip().startswith('#'):
            continue
        if line[0] not in ' \t-':
            k, sep, v = line.partition(':')
            if not sep:
                errors.append('line %d: not "key: value"' % n)
                continue
            key, v = k.strip(), v.strip()
            order.append(key)
            if v.startswith('[') and v.endswith(']') and not v.startswith('[['):
                meta[key] = _flow_items(v)
            elif v == '':
                meta[key] = None  # a block list or an empty value follows
            elif key in INT_KEYS and re.match(r'^-?\d+$', v):
                meta[key] = int(v)
            else:
                meta[key] = _unquote(v)
        elif line.lstrip().startswith('- ') or line.strip() == '-':
            if key is None:
                errors.append('line %d: list item without a key' % n)
                continue
            if not isinstance(meta.get(key), list):
                meta[key] = []
            block_list.add(key)
            meta[key].append(_unquote(line.lstrip()[2:]))
        elif key is not None:  # a folded continuation of a plain scalar
            meta[key] = ((meta[key] or '') + ' ' + line.strip()).strip()
    for k in list(meta):
        v = meta[k]
        if k in LIST_KEYS:
            if v is None:
                v = []
            elif isinstance(v, str):  # the old form: "a, b, c" on one line
                v = [x.strip() for x in v.split(',') if x.strip()]
            meta[k] = [unlink(x) for x in v] if k in LINK_KEYS else v
        else:
            if v is None:
                v = ''
            if k in LINK_KEYS and isinstance(v, str):
                v = unlink(v)
            meta[k] = v
    return meta, m.group(2), errors, order


def _needs_quote(s):
    if s == '':
        return False
    if s.lower() in YAML_WORDS:
        return True
    if re.match(r'^[-?:,\[\]{}#&*!|>\'"%@`]', s) or ': ' in s or ' #' in s or s.endswith(':'):
        return True
    if re.match(r'^[0-9][0-9_.:e+-]*$', s) and not re.match(r'^\d{4}-\d{2}-\d{2}$', s):
        return True  # bare numbers and all-digit commit hashes
    return False


def _scalar(s):
    return '"%s"' % s.replace('\\', '\\\\').replace('"', '\\"') if _needs_quote(s) else s


def dump(meta, order=None):
    """The canonical front matter block (without the --- lines) for `meta`, keys in `order` then the rest."""
    keys = list(order or []) + [k for k in meta if k not in (order or []) and not k.startswith('_')]
    out = []
    for k in keys:
        if k.startswith('_') or k not in meta:
            continue
        v = meta[k]
        if k in LINK_KEYS:
            items = v if isinstance(v, list) else ([v] if v else [])
            if k == 'superseded_by' and not isinstance(v, list):
                out.append('%s: "[[%s]]"' % (k, v) if v else '%s:' % k)
                continue
            out.append('%s: []' % k if not items else '%s:' % k)
            out += ['  - "[[%s]]"' % x for x in items]
        elif isinstance(v, int) and not isinstance(v, bool):
            out.append('%s: %d' % (k, v))
        elif isinstance(v, list) or k in LIST_KEYS:
            items = v if isinstance(v, list) else ([v] if v else [])
            out.append('%s: []' % k if not items else '%s:' % k)
            out += ['  - %s' % _scalar(x) for x in items]
        else:
            out.append('%s: %s' % (k, _scalar(v)) if v else '%s:' % k)
    return '\n'.join(out)


def write(text_body, meta, order=None):
    """A whole record: front matter in the canonical form, then the body unchanged."""
    return '---\n%s\n---\n%s' % (dump(meta, order), text_body)
