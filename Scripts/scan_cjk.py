"""Scan C++ sources for CJK characters outside comments (project rule: no Chinese in code; comments may be Chinese).

Usage:
  py -3 Scripts/scan_cjk.py                 # per-file counts (lines with CJK outside comments) and total
  py -3 Scripts/scan_cjk.py --list <path>   # list offending lines of one file (path relative to repo root or absolute)
  py -3 Scripts/scan_cjk.py --strict        # exit 1 if anything is found (use once the migration is finished)
"""
import os
import re
import sys

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
CJK = re.compile(r'[　-〿぀-ヿ㐀-鿿豈-﫿＀-￯]')


def strip_comments(text):
    """Return text with // and /* */ comments blanked out (string and char literals are kept)."""
    out = []
    i, n = 0, len(text)
    while i < n:
        c = text[i]
        nxt = text[i + 1] if i + 1 < n else ''
        if c == '/' and nxt == '/':
            j = text.find('\n', i)
            j = n if j < 0 else j
            i = j
        elif c == '/' and nxt == '*':
            j = text.find('*/', i + 2)
            j = n if j < 0 else j + 2
            out.append('\n' * text.count('\n', i, j))   # keep line numbers
            i = j
        elif c == 'R' and nxt == '"':                     # raw string R"delim( ... )delim"
            m = re.match(r'R"([^(\s]*)\(', text[i:])
            if m:
                end = text.find(')' + m.group(1) + '"', i + m.end())
                end = n if end < 0 else end + len(m.group(1)) + 2
                out.append(text[i:end]); i = end
            else:
                out.append(c); i += 1
        elif c in '"\'':
            j = i + 1
            while j < n and text[j] != c and text[j] != '\n':
                j += 2 if text[j] == '\\' else 1
            out.append(text[i:j + 1]); i = j + 1
        else:
            out.append(c); i += 1
    return ''.join(out)


# Editor-only metadata may stay Chinese (user decision 2026-10-13, Japanese edition T-4, 1-B):
# UMETA(...), Category = "...", DisplayName / ToolTip / ShortTooltip = "..." are not packaged.
EDITOR_META = re.compile(r'UMETA\([^)]*\)|\b(?:Category|DisplayName|ToolTip|ShortTooltip)\s*=\s*"(?:[^"\\]|\\.)*"')


def scan_file(path):
    text = open(path, encoding='utf-8-sig', errors='replace').read()
    code = strip_comments(text)
    return [(no, line) for no, line in enumerate(code.split('\n'), 1) if CJK.search(EDITOR_META.sub('', line))]


# The XWEditorTools module (behavior tree editor) only runs in the editor and is never packaged
# (user decision 2026-10-13, Japanese edition T-5, 5-A): the whole module is skipped.
EDITOR_ONLY_MODULES = ('XWEditorTools',)


def source_files():
    for base in ('Source',):
        for dp, _, fs in os.walk(os.path.join(ROOT, base)):
            rel = os.path.relpath(dp, os.path.join(ROOT, base)).replace('\\', '/')
            if rel.split('/')[0] in EDITOR_ONLY_MODULES:
                continue
            for f in fs:
                if f.endswith(('.h', '.cpp', '.inl')):
                    yield os.path.join(dp, f)


def main(argv):
    if '--list' in argv:
        p = argv[argv.index('--list') + 1]
        p = p if os.path.isabs(p) else os.path.join(ROOT, p)
        for no, line in scan_file(p):
            print(f'{no}: {line.strip()}')
        return 0
    rows = []
    for p in source_files():
        hits = scan_file(p)
        if hits:
            rows.append((len(hits), os.path.relpath(p, ROOT).replace('\\', '/')))
    rows.sort(key=lambda r: (-r[0], r[1]))
    for count, rel in rows:
        print(f'{count:6d}  {rel}')
    total = sum(r[0] for r in rows)
    print(f'total: {total} lines with CJK outside comments, in {len(rows)} files')
    return 1 if '--strict' in argv and total else 0


if __name__ == '__main__':
    sys.stdout.reconfigure(encoding='utf-8')
    sys.exit(main(sys.argv[1:]))
