"""由 Content/XW/Data/ProgressTree.json 生成星位图附表（DevDocs/2-Systems/GROWTH/星位图-附表-远古古典.md）。

用法：py -3 Scripts/gen_star_appendix.py            写附表
      py -3 Scripts/gen_star_appendix.py --check    只比对，不一致返回 1
附表以数据为准，不手改；改星位数据后重跑。2026-11-22 第一版（星位图附表照数据重生成）。
"""
import csv
import json
import pathlib
import sys

import os
ROOT = pathlib.Path(os.environ.get('XW_ROOT') or pathlib.Path(__file__).resolve().parent.parent)
OUT = ROOT / 'DevDocs/2-Systems/GROWTH/星位图-附表-远古古典.md'
ERAS = [('Ancient', '远古'), ('Classical', '古典')]
TREES = [('Technology', '科技树干（花科技）'), ('Civic', '文化树干（花文化）')]
KIND = {'Trunk': '树干', 'Leaf': '树叶', 'Fruit': '果实'}
RANK = {'Believer': '信徒', 'Priest': '司祭', 'Bishop': '主教', 'Angel': '天使', 'QuasiGod': '准神'}
TYPE_TABLE = {'Wonder': 'Wonders', 'Policy': 'Policies', 'Institution': 'Institutions', 'Equipment': 'Equipment', 'Project': 'Projects', 'Other': 'UnlockTexts'}
TYPE_WORD = {'Wonder': '构筑神迹', 'Policy': '国策', 'Institution': '机构', 'Equipment': '装备图纸', 'Project': '项目'}


def read(p):
    return p.read_bytes().decode('utf-8-sig')


def load_text():
    names = {}
    for line in read(ROOT / 'Content/XW/Text/zh-Hans/Data.csv').splitlines():
        if ',' in line and not line.startswith('#'):
            k, v = line.split(',', 1)
            names[k.strip()] = v.strip()
    return names


def tag_holders(tag, names):
    """哪几行数据带着这个解锁标签（楼、改良……），给出显示名"""
    out = []
    for p in sorted((ROOT / 'Content/XW/Data').glob('*.csv')):
        rows = [l for l in read(p).splitlines() if l and not l.startswith('#')]
        if not rows:
            continue
        for row in csv.reader(rows[1:]):
            if row and any(tag in [x.strip() for x in cell.split('|')] for cell in row[1:]):
                out.append(names.get(f'{p.stem}.{row[0]}.Name', row[0]))
    return out


def unlock_text(u, names):
    t, i = u['type'], u['id']
    if t == 'Tag':
        held = tag_holders(i, names)
        return '、'.join(held) if held else f'（标签 `{i}`，没有数据行带它）'
    if t == 'Institution':   # 解锁 Id 是机构表 Unlock 那一列（一颗星可以开几个机构，如四署）
        rows = [l for l in read(ROOT / 'Content/XW/Data/Institutions.csv').splitlines() if l and not l.startswith('#')]
        hdr = next(csv.reader([rows[0]])); col = hdr.index('Unlock')
        got = [names.get(f'Institutions.{r[0]}.Name', r[0]) for r in csv.reader(rows[1:]) if len(r) > col and r[col].strip() == i]
        if got:
            return '机构：' + '、'.join(got)
    if t == 'SkillGrade':
        return f'构筑术式 {i} 级可研究'
    n = names.get(f'{TYPE_TABLE.get(t, t)}.{i}.Name') or names.get(f'{TYPE_TABLE.get(t, t)}.Inst.{i}.Name', i)   # 机构的文字键是 Institutions.Inst.<Id>
    return f'{TYPE_WORD[t]}：{n}' if t in TYPE_WORD else n


def build():
    d = json.loads(read(ROOT / 'Content/XW/Data/ProgressTree.json'))
    names = load_text()
    star = lambda i: names.get(f'ProgressTree.{i}.Name', i)
    nodes = d['nodes']
    out = ['# 星位图 · 附表：远古与古典', '',
           '> 由 `Content/XW/Data/ProgressTree.json` 生成，以数据为准，别手改：改了星位数据就重跑 `py -3 Scripts/gen_star_appendix.py`（`--check` 只比对）。规则在[星位图卡](星位图.md)。名字取中文文字表。蒸汽、众神、禁忌之学的星还没有附表，见数据。', '']
    n = 1
    for tree, tname in TREES:
        out += [f'## {"一二三四"[n - 1]}、{tname}', '']
        n += 1
        for era, ename in ERAS:
            rows = [x for x in nodes if x.get('tree') == tree and x.get('era') == era]
            if not rows:
                continue
            out += [f'### {ename}', '', '| 星 | 种类 | 费用 | 前置 | 解锁 | 效果 |', '| --- | --- | --- | --- | --- | --- |']
            for x in rows:
                pre = '、'.join(star(p) for p in x.get('prerequisites', [])) or '—'
                unl = '；'.join(unlock_text(u, names) for u in x.get('unlocks', [])) or '—'
                eff = '`' + x['effects'].replace('|', '\\|') + '`' if x.get('effects') else '—'   # 表格里竖线要转义
                out.append(f"| {star(x['id'])} | {KIND.get(x.get('kind'), x.get('kind'))} | {x.get('cost', '')} | {pre} | {unl} | {eff} |")
            out.append('')
    out += [f'## {"一二三四"[n - 1]}、果实（各阶的晋升仪式要本国点完这些星）', '', '| 阶 | 要先有 | 果实树枝上的星 |', '| --- | --- | --- |']
    for f in d.get('fruits', []):
        req = '、'.join(RANK.get(r, r) for r in f.get('requires', [])) or '—'
        out.append(f"| {RANK.get(f.get('rank'), f.get('rank'))} | {req} | {'、'.join(star(b) for b in f.get('branches', []))} |")
    out.append('')
    return '\n'.join(out)


def main():
    sys.stdout.reconfigure(encoding='utf-8')
    text = build()
    if '--check' in sys.argv:
        same = OUT.exists() and read(OUT) == text
        print('star appendix: ' + ('up to date' if same else 'OUT OF DATE (run py -3 Scripts/gen_star_appendix.py)'))
        sys.exit(0 if same else 1)
    OUT.write_bytes(text.encode('utf-8'))
    print('wrote', OUT.relative_to(ROOT))


if __name__ == '__main__':
    main()
