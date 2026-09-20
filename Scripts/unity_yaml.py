"""Minimal reader for Unity's YAML dialect. No third-party dependencies.

Unity serialises prefabs, scenes, .asset and .anim files as a stream of YAML
documents, each headed by `--- !u!<classId> &<fileId>`. The body is a small,
very regular subset of YAML: nested mappings, block sequences, and inline flow
mappings like `{fileID: 123, guid: abc, type: 3}`. No anchors, no aliases, no
multi-line scalars in the files this project touches.

Parsed rather than pulled from PyYAML because the rest of Scripts/ has no
third-party dependencies, and because the `!u!` tags would need custom handling
anyway.

Usage:
    docs = load_documents(path)          # [Document(class_id, file_id, data)]
    for d in docs:
        if d.class_id == 1: ...          # 1=GameObject, 4=Transform, 212=SpriteRenderer
"""
import re

DOC_HEADER = re.compile(r'^--- !u!(\d+) &(-?\d+)')
# A guid is hex and can be all digits, which must not become an int.
STRING_KEYS = frozenset(('guid', 'm_Name', 'displayName', 'm_TagString'))


class Document(object):
    __slots__ = ('class_id', 'file_id', 'data')

    def __init__(self, class_id, file_id, data):
        self.class_id = class_id
        self.file_id = file_id
        self.data = data

    def __repr__(self):
        keys = list(self.data)[:3] if isinstance(self.data, dict) else []
        return 'Document(class=%d, id=%s, %s)' % (self.class_id, self.file_id, keys)


def _scalar(text, key=None):
    """Convert a scalar token, leaving anything ambiguous as a string."""
    t = text.strip()
    if t == '':
        return None
    if key in STRING_KEYS:
        return t
    if t == '[]':
        return []
    if t == '{}':
        return {}
    if t.startswith('{'):
        return _flow(t)
    if t in ('true', 'True'):
        return True
    if t in ('false', 'False'):
        return False
    # Any run of digits is an int, never a float. Unity fileIDs are 64-bit and
    # run to 19 digits; letting one reach the float branch silently rounds it
    # and every parent/child link built from it points at nothing.
    # Python ints are arbitrary precision, so there is no width to guard here.
    if re.fullmatch(r'-?\d+', t):
        return int(t)
    if re.fullmatch(r'-?(\d+\.\d*|\.\d+|\d+)([eE][-+]?\d+)?', t):
        try:
            return float(t)
        except ValueError:
            return t
    return t


def _flow(text):
    """Parse an inline mapping: {fileID: 123, guid: abc, type: 3}."""
    t = text.strip()
    if not (t.startswith('{') and t.endswith('}')):
        return t
    inner = t[1:-1].strip()
    if not inner:
        return {}
    out = {}
    for part in inner.split(','):
        if ':' not in part:
            continue
        k, v = part.split(':', 1)
        k = k.strip()
        out[k] = _scalar(v, k)
    return out


def _indent_of(line):
    return len(line) - len(line.lstrip(' '))


def _parse_block(lines, i, indent):
    """Parse one block at the given indent. Returns (value, next_index).

    Unity writes sequence dashes at the same indent as their parent key, which
    is legal YAML and the main thing this has to get right.
    """
    # Sequence?
    if i < len(lines):
        ind = _indent_of(lines[i])
        if ind == indent and lines[i].lstrip(' ').startswith('- '):
            items = []
            while i < len(lines):
                line = lines[i]
                if _indent_of(line) != indent or not line.lstrip(' ').startswith('- '):
                    break
                rest = line.lstrip(' ')[2:]
                child_indent = indent + 2
                if rest.strip().startswith('{') or ':' not in rest:
                    # `- {fileID: 1}` or a bare scalar item.
                    items.append(_scalar(rest))
                    i += 1
                else:
                    # `- key: value`, with any siblings indented two further.
                    item = {}
                    key, val = rest.split(':', 1)
                    key = key.strip()
                    i += 1
                    if val.strip() == '':
                        # Use the NEXT line's actual indent, not indent+2. A clip
                        # curve nests deeper than its siblings:
                        #     - curve:
                        #         m_Curve:      <- 6
                        #         - ...
                        #       path: Body      <- 4, a sibling of `curve`
                        # Parsing the child block at indent+2 swallows `path`
                        # into `curve`, and every track silently loses its path.
                        nxt_ind = _indent_of(lines[i]) if i < len(lines) else child_indent
                        block_indent = nxt_ind if nxt_ind > child_indent else child_indent
                        sub, i = _parse_block(lines, i, block_indent)
                        item[key] = sub
                    else:
                        item[key] = _scalar(val, key)
                    sub, i = _parse_mapping(lines, i, child_indent)
                    item.update(sub)
                    items.append(item)
            return items, i

    return _parse_mapping(lines, i, indent)


def _parse_mapping(lines, i, indent):
    out = {}
    while i < len(lines):
        line = lines[i]
        if not line.strip():
            i += 1
            continue
        ind = _indent_of(line)
        if ind < indent:
            break
        stripped = line.lstrip(' ')
        if ind == indent and stripped.startswith('- '):
            break
        if ind > indent:
            # Shouldn't happen on well-formed input; skip rather than loop.
            i += 1
            continue
        if ':' not in stripped:
            i += 1
            continue
        key, val = stripped.split(':', 1)
        key = key.strip()
        i += 1
        if val.strip() == '':
            # Either a nested mapping (deeper) or a sequence (same indent).
            if i < len(lines):
                nxt_ind = _indent_of(lines[i])
                nxt = lines[i].lstrip(' ')
                if nxt_ind > indent or (nxt_ind == indent and nxt.startswith('- ')):
                    sub, i = _parse_block(lines, i, nxt_ind if nxt_ind > indent else indent)
                    out[key] = sub
                    continue
            out[key] = None
        else:
            out[key] = _scalar(val, key)
    return out, i


def load_documents(path):
    """Read a Unity YAML file into a list of Document."""
    with open(path, 'r', encoding='utf-8', errors='replace') as fh:
        raw = fh.read().splitlines()

    docs = []
    current = None
    body = []
    for line in raw:
        m = DOC_HEADER.match(line)
        if m:
            if current is not None:
                docs.append((current, body))
            current = (int(m.group(1)), m.group(2))
            body = []
        elif current is not None:
            body.append(line)
    if current is not None:
        docs.append((current, body))

    out = []
    for (cls, fid), lines in docs:
        # Each document is a single top-level key (the type name) whose value is
        # the object; unwrap it so callers get the fields directly.
        data, _ = _parse_block(lines, 0, 0)
        if isinstance(data, dict) and len(data) == 1:
            only = next(iter(data.values()))
            if isinstance(only, dict):
                data = only
        out.append(Document(cls, fid, data))
    return out


def find(docs, class_id):
    return [d for d in docs if d.class_id == class_id]
