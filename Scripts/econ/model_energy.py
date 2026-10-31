# -*- coding: utf-8 -*-
"""王的精力模型（L9c 派遣树 P5，2026-10-31）：各国的王每回合四类精力要用多少、够不够。

需求从一局长跑的覆盖表反推（400 回合的总数 ÷ 国数 ÷ 回合）：
  - 敕令：EdictIssued 各道 × EnergyCosts.csv 那一行
  - 王下的别的指令：Command（成功的动词）× EnergyCosts.csv 的 Verb 行
  - 派遣里原来不花精力的首都那一份（P5）：Rule AI 每国的 sent out 减去差遣敕令成功的次数，按派人树叶子的比例分给各道派遣
  - 没满足的：SendEdict.*.NoEnergy（派人时精力不够）
需求随时代涨：按人口比例把平均摊到前中后期（第 100 / 200 / 400 回合的人口取自 [XW.Econ] world 行）。

供给：每类上限 = 序列底数（Sequences.csv Energy）+ min(四维 ÷ AttributeStep, AttributeBonusMax) + 主导功能 1。

  py -3 Scripts/econ/model_energy.py --log Saved/tools/sim/sim_b50o.log
  py -3 Scripts/econ/model_energy.py --log ... --step 20 --bonusmax 4 --base 3,4,4,5   # 试一组新数
"""
import argparse, csv, io, os, re
from collections import defaultdict

ROOT = os.path.abspath(os.path.join(os.path.dirname(__file__), '..', '..'))
DATA = os.path.join(ROOT, 'Content', 'XW', 'Data')
KINDS = ['Admin', 'Diplomacy', 'Military', 'Divine']


def read_csv(name):
    with open(os.path.join(DATA, name), encoding='utf-8-sig') as f:
        rows = [l for l in f if not l.startswith('#')]
    return list(csv.DictReader(io.StringIO(''.join(rows))))


def costs():
    edict, verb = {}, {}
    for r in read_csv('EnergyCosts.csv'):
        k, a = r['Kind'], float(r['Amount'] or 1)
        if r['Verb'] == 'IssueEdict': edict[r['Edict']] = (k, a)
        else: verb[r['Verb']] = (k, a)
    return edict, verb


def coverage(lines, cat):
    """覆盖表一类：{Id: 次数}"""
    out, on = {}, False
    for l in lines:
        if '[XW.Coverage] ' + cat + ' (' in l: on = True; continue
        if on:
            m = re.search(r'\[XW\.Coverage\]   (\S+) (\d+) \(', l)
            if m: out[m.group(1)] = int(m.group(2)); continue
            if '[XW.Coverage]   never' in l: continue
            break
    return out


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument('--log', required=True)
    ap.add_argument('--turns', type=int, default=400)
    ap.add_argument('--step', type=float, default=25)
    ap.add_argument('--bonusmax', type=float, default=2)
    ap.add_argument('--base', default='2,3,3,4', help='凡人,信徒,司祭,主教 的序列底数')
    ap.add_argument('--attr', default='35,50,65', help='王那一项四维：前期,中期,后期')
    a = ap.parse_args()
    lines = open(a.log, encoding='utf-8', errors='replace').read().split('\n')
    civs = len({m.group(1) for l in lines for m in [re.search(r'Rule AI (\S+): orders', l)] if m})
    edict_cost, verb_cost = costs()
    need = defaultdict(float)
    for eid, n in coverage(lines, 'EdictIssued').items():
        if eid in edict_cost: k, c = edict_cost[eid]; need[k] += n * c
    for v, n in coverage(lines, 'Command').items():
        if v in verb_cost: k, c = verb_cost[v]; need[k] += n * c
    # 派人：首都那一份（P5 要补的）与精力不够的（没满足的）
    sent = sum(int(m.group(1)) for l in lines for m in [re.search(r'\| sent out (\d+),', l)] if m)
    send = defaultdict(lambda: defaultdict(int))
    for l in lines:
        m = re.search(r'SendEdict (\w+)\.(\w+) (\d+)', l)
        if m: send[m.group(1)][m.group(2)] = max(send[m.group(1)][m.group(2)], int(m.group(3)))
    ok = sum(d['Ok'] for d in send.values())
    unmet = defaultdict(float)
    for e, d in send.items():
        k, c = edict_cost.get(e, ('Admin', 1)); unmet[k] += d.get('NoEnergy', 0) * c
    capital = max(0, sent - ok)
    extra = defaultdict(float)
    tot_ok = max(1, ok)
    for e, d in send.items():
        k, c = edict_cost.get(e, ('Admin', 1)); extra[k] += capital * d['Ok'] / tot_ok * c
    ct = civs * a.turns
    pops = {}
    for l in lines:
        m = re.search(r'\[XW\.Econ\] turn (\d+) world: people (\d+)', l)
        if m: pops[int(m.group(1))] = int(m.group(2))
    avg_pop = sum(pops.values()) / max(1, len(pops))
    print(f'{civs} 国 × {a.turns} 回合；派出 {sent} 人次，差遣敕令成功 {ok}，首都那一份约 {capital}')
    print(f"{'类':10}{'现在用的':>10}{'没满足':>10}{'P5 首都':>10}{'合计':>10}   （每国每回合，全局平均）")
    tot = {}
    for k in KINDS:
        n, u, x = need[k] / ct, unmet[k] / ct, extra[k] / ct
        tot[k] = n + u + x
        print(f'{k:10}{n:10.2f}{u:10.2f}{x:10.2f}{tot[k]:10.2f}')
    base = [float(x) for x in a.base.split(',')]
    attr = [float(x) for x in a.attr.split(',')]
    print()
    print('按人口摊到前中后期的需求，对照供给（王是凡人 / 信徒 / 司祭 / 主教，主导功能那一类 +1）：')
    for turn, rank_i, at in [(100, 0, attr[0]), (200, 1, attr[1]), (300, 2, attr[1]), (400, 3, attr[2])]:
        scale = pops.get(turn, avg_pop) / avg_pop
        sup = base[rank_i] + min(at / a.step, a.bonusmax)
        row = '  '.join(f'{k} 需 {tot[k] * scale:4.1f} / 给 {sup:3.0f}(+1)' for k in KINDS)
        print(f'第 {turn} 回合（人口 × {scale:.2f}）：{row}')


if __name__ == '__main__':
    main()
