"""找冗余（2026-10-18 用户定：每做完「重做落地」的一个大步跑一次，见 AGENTS.md 第五节）。

列两类：
  1. 头文件里导出（XWCORE_API / XW_API）的函数，整个 Source 里除了声明和定义再没出现过
  2. 中文文字表里的键，代码、数据、剧情里都找不到（动态拼的键按前缀算用到）

要预留的函数：在声明的上一行写 `// 保留：<用在哪一步>`，就不报。
用法：py -3 Scripts/find_unused.py          列出来
      py -3 Scripts/find_unused.py --count  只打数字（写日志用）
"""
import pathlib
import re
import sys

ROOT = pathlib.Path(__file__).resolve().parent.parent
KEEP = '保留：'


def read(p, enc='utf-8'):
    return p.read_text(encoding=enc, errors='replace')


def unused_functions():
    files = [p for p in (ROOT / 'Source').rglob('*') if p.suffix in ('.cpp', '.h')]
    texts = {p: read(p) for p in files}
    alltext = '\n'.join(texts.values())
    decl = re.compile(r'(?:XWCORE_API|XW_API)\s+[\w:<>,\s\*&]+?\b(\w+)\s*\(')
    seen, out = set(), []
    for p, t in texts.items():
        if p.suffix != '.h':
            continue
        lines = t.split('\n')
        for i, line in enumerate(lines):
            m = decl.search(line)
            if not m:
                continue
            name = m.group(1)
            if name in seen or name == 'operator':
                continue
            seen.add(name)
            # 保留标记可以写在声明那一行，或紧挨着它上面的注释块里任一行
            j, marked = i - 1, KEEP in line
            while j >= 0 and not marked and lines[j].strip().startswith(('//', '/*', '*')):
                marked = KEEP in lines[j]
                j -= 1
            if marked:
                continue
            if len(re.findall(r'\b' + re.escape(name) + r'\b', alltext)) <= 2:
                out.append((p.relative_to(ROOT).as_posix(), i + 1, name))
    return sorted(out)


def unused_text_keys():
    # 代码、数据、剧情里出现过的「点分词」一次收成集合（逐键查子串太慢）
    token = re.compile(r'[A-Za-z_][\w.]*')
    seen = set()
    for p in (ROOT / 'Source').rglob('*'):
        if p.suffix in ('.cpp', '.h'):
            seen.update(token.findall(read(p)))
    for p in (ROOT / 'Content/XW/Data').rglob('*'):
        if p.suffix in ('.csv', '.json'):
            seen.update(token.findall(read(p, 'utf-8-sig')))
    for p in (ROOT / 'Content/XW/Text').rglob('*.json'):
        seen.update(token.findall(read(p, 'utf-8-sig')))
    out = []
    for p in sorted((ROOT / 'Content/XW/Text/zh-Hans').glob('*.csv')):
        for line in read(p, 'utf-8-sig').splitlines():
            if not line or line.startswith('#') or ',' not in line or line.startswith('Key,'):
                continue
            key = line.split(',', 1)[0]
            if key in seen:
                continue
            parts = key.split('.')
            # 动态拼的键：前缀（带不带结尾的点）在代码里出现过就算用到
            if any(('.'.join(parts[:n]) + '.') in seen or '.'.join(parts[:n]) in seen for n in range(len(parts) - 1, 0, -1)):
                continue
            out.append((p.name, key))
    return out


def main():
    funcs = unused_functions()
    keys = unused_text_keys()
    if '--count' in sys.argv:
        print(f'find_unused: functions {len(funcs)} · text keys {len(keys)}')
        return
    print(f'Unused exported functions: {len(funcs)}')
    for f, n, name in funcs:
        print(f'  {f}:{n}  {name}')
    print(f'Unreferenced text keys: {len(keys)}')
    for f, k in keys:
        print(f'  {f}  {k}')


if __name__ == '__main__':
    main()
