"""List Japanese text keys that still copy the Chinese (C3 step 22, spec-22 22-8 A).

A key counts when Content/XW/Text/ja/<table>.csv has the same value as zh-Hans/<table>.csv and that value contains
Han characters. Keys whose Chinese and Japanese are legitimately identical go into the whitelist below.

Usage:
  py -3 Scripts/scan_ja_copy.py              # per table and per key prefix (first two dot parts), counts
  py -3 Scripts/scan_ja_copy.py --list UI    # list the copied keys of one table (UI, UI_Powers, Data ...)
"""
import csv
import os
import re
import sys
from collections import Counter

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
TEXT = os.path.join(ROOT, 'Content', 'XW', 'Text')
HAN = re.compile(r'[㐀-鿿]')
KANA = re.compile(r'[぀-ヿ]')

# Same in both languages on purpose (proper nouns, kanji words used as-is in Japanese): Scripts/ja_same_keys.txt, "table key" per line
WHITELIST = set()
_SAME = os.path.join(ROOT, 'Scripts', 'ja_same_keys.txt')
if os.path.isfile(_SAME):
    for _l in open(_SAME, encoding='utf-8'):
        _l = _l.strip()
        if _l and not _l.startswith('#'):
            WHITELIST.add(tuple(_l.split(' ', 1)))


def read(path):
    out = {}
    if not os.path.isfile(path):
        return out
    with open(path, encoding='utf-8-sig', newline='') as f:
        for row in csv.reader(f):
            if not row or row[0].startswith('#') or row[0] == 'Key' or len(row) < 2:
                continue
            out[row[0]] = row[1]
    return out


def copied(table):
    zh = read(os.path.join(TEXT, 'zh-Hans', table + '.csv'))
    ja = read(os.path.join(TEXT, 'ja', table + '.csv'))
    keys = []
    for k, v in zh.items():
        j = ja.get(k)
        if j is None or (table, k) in WHITELIST:
            continue
        if j == v and HAN.search(v) and not KANA.search(v):
            keys.append(k)
    return keys, len(zh)


def main():
    tables = sorted(f[:-4] for f in os.listdir(os.path.join(TEXT, 'zh-Hans')) if f.endswith('.csv'))
    if len(sys.argv) >= 3 and sys.argv[1] == '--list':
        keys, _ = copied(sys.argv[2])
        for k in keys:
            print(k)
        return
    total = 0
    for t in tables:
        keys, n = copied(t)
        if not keys:
            continue
        total += len(keys)
        prefixes = Counter('.'.join(k.split('.')[:2]) for k in keys)
        print('%-16s %5d / %5d  %s' % (t, len(keys), n, ' '.join('%s:%d' % p for p in prefixes.most_common(8))))
    print('total: %d keys in ja still copy the Chinese' % total)


if __name__ == '__main__':
    main()
