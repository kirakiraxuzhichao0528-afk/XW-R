# -*- coding: utf-8 -*-
"""响动模型（2.0 总设计 D2，2026-11-05 第二版）：准神的权能动静多大、响动会不会越线。

用户定（第二版的依据）：
  - 响动每回合回落；短期内积累超过阈值，阿撒托斯立刻苏醒；不要征兆
  - 每月现身一次对响动没什么影响，准神用一下不造成响动
  - 大招范围锁定半径 3；用一次涨一大截，不能短时间用多次；用了以后别的能力要控制
  - 以后有五六位准神：大家一起用一次不苏醒，一起用两次左右才苏醒
  - 响动不随时代变大；前期准神少，主角能频繁使用能力
  - 世界自己走到苏醒，得是别的准神频繁用能力、准神数量过多等等
  - 响动的用途只是限制准神的能力；来源是准神和外神降临
  - 外神降临响动很大：落地 1 个筹备一下还能消灭，2 个可以，3 个很危险；在地球外消灭基本没响动

  水位 L：所有准神共用一个
  每月：L = L * (1 - decay) + 准神数 * quasi + 落地的外神数 * land_month，之后逐次加这个月的响动；L >= limit 立刻苏醒
  外神落地一次加 land_pulse，只要还活在地上每月加 land_month；在地球外消灭不响
  大招：big * mult ** k，k = 这位准神过去 window 个月（含本月）已经开过几次
  现身：small * (1 + 距离 / dist) * min(j, jcap)，j = 这位准神本月已经用过几次普通权能（第一次 0）
  小空间：同现身（距离取平均），再加 max(0, 动静 - room_theta)
  小空间的动静：0.5 + 每人的（序列分量 * (1 + 距离 / dist)），序列分量读 Sequences.csv 的 Clamor 列
  无所不知（2026-11-05 用户定，看心声改名归到这里）：看地方不响；看心声 small * min(j, jcap)，和现身共用 j，加价封顶

数都是占位，只用来看形状，不是定稿。脚本的「月」是一回合的旧写法；一回合一季的新时钟这样跑：

  py -3 Scripts/econ/model_clamor.py --set decay=0.386 --set quasi=0.64 --set window=4 --set land_month=12.9
  py -3 Scripts/econ/model_clamor.py --set big=12 --set mult=2.5
"""
import argparse, csv, io, os, sys

ROOT = os.path.abspath(os.path.join(os.path.dirname(__file__), '..', '..'))
DATA = os.path.join(ROOT, 'Content', 'XW', 'Data')

P = {
    'limit': 100.0,
    'decay': 0.15,    # 每月回落的比例
    'quasi': 0.25,    # 每位准神每月的背景
    'big': 14.0,      # 大招第一次
    'mult': 2.2,      # 同一位准神短期再开的倍数
    'window': 12.0,   # 多少个月内算「短期」
    'small': 0.5,     # 普通权能连用的基数
    'jcap': 2.0,      # 连用加价最多算到第几次（封顶）
    'dist': 40.0,     # 距离的尺度（格）
    'room_theta': 6.0,
    'land_pulse': 10.0,  # 一位外神落地那一下
    'land_month': 5.0,   # 一位活在地上的外神，每月
}


def ranks():
    with open(os.path.join(DATA, 'Sequences.csv'), encoding='utf-8-sig') as f:
        rows = [l for l in f if not l.startswith('#')]
    return {r['Rank']: float(r['Clamor']) for r in csv.DictReader(io.StringIO(''.join(rows)))}


W = ranks()


def room_scale(people):
    return 0.5 + sum(W[r] * (1 + d / P['dist']) for r, d in people)


class World:
    def __init__(self, quasi_count):
        self.n = quasi_count
        self.landed = 0
        self.level = quasi_count * P['quasi'] / P['decay']
        self.top = self.level
        self.woke = None
        self.big_log = {}
        self.month = 0

    def tick(self):
        self.level = self.level * (1 - P['decay']) + self.n * P['quasi'] + self.landed * P['land_month']
        self.small_used = {}
        self.add(0.0)  # 背景涨上去也要查越线

    def add(self, amount):
        self.level += amount
        self.top = max(self.top, self.level)
        if self.level >= P['limit'] and self.woke is None:
            self.woke = self.month

    def land(self):
        self.landed += 1
        self.add(P['land_pulse'])

    def kill_landed(self):
        self.landed -= 1

    def big(self, who=0):
        log = self.big_log.setdefault(who, [])
        k = sum(1 for m in log if self.month - m < P['window'])
        log.append(self.month)
        self.add(P['big'] * P['mult'] ** k)

    def tele(self, dist, who=0):
        j = self.small_used.get(who, 0)
        self.small_used[who] = j + 1
        self.add(P['small'] * (1 + dist / P['dist']) * min(j, P['jcap']))

    def listen(self, who=0):
        j = self.small_used.get(who, 0)
        self.small_used[who] = j + 1
        self.add(P['small'] * min(j, P['jcap']))

    def room(self, people, who=0):
        j = self.small_used.get(who, 0)
        self.small_used[who] = j + 1
        d = sum(x[1] for x in people) / max(1, len(people))
        self.add(P['small'] * (1 + d / P['dist']) * min(j, P['jcap']) + max(0.0, room_scale(people) - P['room_theta']))


def run(n, months, plan):
    w = World(n)
    for m in range(months):
        w.month = m
        w.tick()
        plan(w, m)
        if w.woke is not None:
            break
    return w


def result(w):
    return '苏醒（第 %d 月）' % (w.woke + 1) if w.woke is not None else '没事'


def show(title, head, rows):
    print('\n## ' + title)
    print('| ' + ' | '.join(head) + ' |')
    print('| ' + ' | '.join(['---'] * len(head)) + ' |')
    for r in rows:
        print('| ' + ' | '.join(str(x) for x in r) + ' |')


def main():
    if hasattr(sys.stdout, 'reconfigure'):
        sys.stdout.reconfigure(encoding='utf-8')
    ap = argparse.ArgumentParser()
    ap.add_argument('--set', action='append', default=[], help='name=value')
    a = ap.parse_args()
    for s in a.set:
        n, v = s.split('=')
        P[n] = float(v)

    rows = []
    for name, uses, dist in [
        ('每月现身 1 次，80 格', 1, 80), ('每月现身 3 次，40 格', 3, 40), ('每月现身 3 次，80 格', 3, 80),
        ('每月现身 5 次，40 格', 5, 40), ('每月现身 5 次，80 格', 5, 80), ('每月现身 8 次，40 格', 8, 40), ('每月现身 10 次，80 格', 10, 80),
    ]:
        def plan(w, m, uses=uses, dist=dist):
            for _ in range(uses):
                w.tele(dist)
        w = run(1, 400, plan)
        rows.append((name, round(w.top, 1), result(w)))
    for name, people, uses in [
        ('每月开 1 次小空间：8 凡人', [('Mortal', 30)] * 8, 1),
        ('每月开 1 次小空间：3 天使', [('Angel', 30)] * 3, 1),
        ('每月开 1 次小空间：3 准神', [('QuasiGod', 30)] * 3, 1),
        ('每月开 3 次小空间：1 天使 + 5 凡人', [('Angel', 30)] + [('Mortal', 30)] * 5, 3),
    ]:
        def plan(w, m, people=people, uses=uses):
            for _ in range(uses):
                w.room(people)
        w = run(1, 400, plan)
        rows.append((name, round(w.top, 1), result(w)))
    show('前期只有主角，普通权能长期这样用（400 个月）', ['用法', '最高水位', '结果'], rows)

    rows = []
    for n, big_too in ((3, 0), (6, 0), (10, 0), (20, 0), (30, 0), (50, 0), (100, 0), (6, 1), (20, 1), (6, 2), (20, 2)):
        def plan(w, m, n=n, big_too=big_too):
            if m % 4 == 0:  # 一朝一次，四回合
                for _ in range(n):
                    w.listen()
                if m == 40:
                    for _ in range(big_too):
                        w.big()
        w = run(1, 100, plan)
        rows.append(('每朝听 %d 人%s' % (n, '，第 40 回合同回合开 %d 次大招' % big_too if big_too else ''), round(w.top, 1), result(w)))
    show('看心声（jcap=%g）：主角一个准神，100 朝' % P['jcap'], ['用法', '最高水位', '结果'], rows)

    rows = []
    for k in (1, 2, 3, 4):
        def plan(w, m, k=k):
            if m == 12:
                for _ in range(k):
                    w.big()
        w = run(1, 60, plan)
        rows.append(('同一个月开 %d 次' % k, round(w.top, 1), result(w)))
    for gap in (1, 2, 3, 4, 6, 9, 12, 24):
        def plan(w, m, gap=gap):
            if m % gap == 0:
                w.big()
        w = run(1, 400, plan)
        rows.append(('一直每 %d 个月开 1 次（一年 %s 次）' % (gap, round(12 / gap, 1)), round(w.top, 1), result(w)))
    show('前期只有主角，大招', ['用法', '最高水位', '结果'], rows)

    rows = []
    for k, uses, dist in [(1, 5, 80), (2, 5, 80), (2, 8, 80), (2, 10, 80)]:
        def plan(w, m, k=k, uses=uses, dist=dist):
            if m == 12:
                for _ in range(k):
                    w.big()
                for _ in range(uses):
                    w.tele(dist)
        w = run(1, 40, plan)
        rows.append(('开 %d 次大招，同月再现身 %d 次（%d 格）' % (k, uses, dist), round(w.top, 1), result(w)))
    show('开完大招，别的权能要不要控制', ['用法', '最高水位', '结果'], rows)

    rows = []
    for n in (1, 2, 3, 5, 6, 7, 8, 9):
        def once(w, m, n=n):
            if m == 12:
                for who in range(n):
                    w.big(who)
        def twice(w, m, n=n):
            if m == 12:
                for _ in range(2):
                    for who in range(n):
                        w.big(who)
        def back(w, m, n=n):
            if m in (12, 18):
                for who in range(n):
                    w.big(who)
        a1, a2, a3 = run(n, 40, once), run(n, 40, twice), run(n, 40, back)
        rows.append((n, round(n * P['quasi'] / P['decay'], 1), round(a1.top, 1), result(a1), result(a2), result(a3)))
    show('几位准神一起开大招', ['准神数', '平时水位', '各开一次的水位', '各开一次', '同月各开两次', '隔半年再各开一次'], rows)

    rows = []
    for n in (3, 6, 8):
        for gap in (24, 12, 6, 4, 3, 2):
            def plan(w, m, n=n, gap=gap):
                for who in range(n):
                    if (m + who * gap // n) % gap == 0:
                        w.big(who)
            w = run(n, 400, plan)
            rows.append((n, '每人每 %d 个月 1 次，错开' % gap, round(w.top, 1), result(w)))
    show('别的准神长期用大招（排除异己），主角不动手', ['准神数', '频率', '最高水位', '结果'], rows)

    rows = []
    for n in (3, 6):
        for k in (1, 2, 3, 4):
            def plan(w, m, k=k):
                for i in range(k):
                    if m == 12 + i * 6:
                        w.land()
            w = run(n, 300, plan)
            ss = (n * P['quasi'] + k * P['land_month']) / P['decay']
            can = max(0, int((P['limit'] - ss) // P['big'])) if ss < P['limit'] else 0
            rows.append((n, k, round(ss, 1), round(w.top, 1), can, result(w)))
    show('外神落地不走（每隔 6 个月落一个）', ['准神数', '落地几个', '稳定水位', '最高水位', '这时还能几位一起开大招', '结果'], rows)

    rows = []
    for after in (1, 2, 3, 4, 5, 6, 8, 10, 12, 24):
        def plan(w, m, after=after):
            if m == 12:
                w.land()
            if m == 18:
                w.land()
            if m == 24:
                w.land()
            if m == 24 + after:
                w.kill_landed()
        w = run(6, 120, plan)
        rows.append(('第三个落地后 %d 个月消灭一个' % after, round(w.top, 1), result(w)))
    show('6 位准神，3 个外神落地，来不来得及', ['情况', '最高水位', '结果'], rows)

    rows = []
    for name, n, big_users in [('1 个落地，3 位准神各开一次大招打它', 3, 3), ('1 个落地，6 位准神各开一次', 6, 6), ('1 个落地，4 位准神各开一次', 6, 4), ('2 个落地，1 位开一次', 6, 1), ('2 个落地，2 位各开一次', 6, 2)]:
        k = 1 if name.startswith('1') else 2
        def plan(w, m, k=k, big_users=big_users):
            for i in range(k):
                if m == 12 + i * 6:
                    w.land()
            if m == 40:
                for who in range(big_users):
                    w.big(who)
        w = run(n, 60, plan)
        rows.append((name, round(w.top, 1), result(w)))
    show('外神落地以后还能不能开大招', ['情况', '最高水位', '结果'], rows)

    level, m = 1.0, 0
    while level > 0.5:
        level *= (1 - P['decay'])
        m += 1
    print('\n回落：每月 %d%%，约 %d 个月减半' % (round(P['decay'] * 100), m))


if __name__ == '__main__':
    main()
