# -*- coding: utf-8 -*-
"""
神代与犹格失智的节奏（数值统一调第二组，2026-11-13；C0-20：先模型）：照长跑的 [XW.Reason] 读数外推，试理智线、灵魂上天给神的比例、理性总量、内层撤去的年份。

    py -3 Scripts/econ/model_ending.py Saved/tools/sim/sim_a4v_s20260920.log Saved/tools/sim/sim_a4w_s20260920.log ...
    --lines 500000,300000,200000,150000   --shares 0.3,0.5   --totals 3300000,2500000,2000000   --barriers 1000,600,550

读数（[XW.Reason] 每 50 年一行）：犹格池、活人的理性容量合计、人数、各神的理性。同一种子的几份日志（从头跑的 + 续跑的）按回合拼起来。
模型（故意简单）：
    人数：最后 150 年按直线外推，封顶 --pop-cap（1100）
    活人容量 = 人数 × 最后一段的人均容量
    神的理性每年进 = 人数 × 实测「每人每年进神的量」（最后 150 年）× 新比例 ÷ 0.3（灵魂上天的比例照实测时是 0.3）；已经攒下的也按这个比例缩放
    最大、第二大的旧日各占神的理性总数的实测比例（最后一行）
    道具凝固的：按最后 150 年的速度直线走
    犹格池 = 总量 − 活人容量 − 神的理性 − 道具；犹格的理性就是池子，低于理智线 → 失智（一局结束）
    第一位、第二位旧日过理智线 → 古神，能出准神（还要有本途径的天使）；众神时代要 3 位活着的准神：主角要两位准神解禁制、亚当救出也算，
        这里粗算成「第二位旧日过线那一年」
    内层撤去以后外神约每 25 年进来一位，四位同时在地上就苏醒：一局最晚在撤去后约 75 年结束（--outer-years）
"""
import re, sys
from collections import defaultdict

RE = re.compile(r'\[XW\.Reason\] turn (\d+) pool (\d+) of (\d+) \| people (\d+) \(n (\d+), avg \d+.*?\) \| gods (\d+) \((.*?)\) \| items (\d+)')


def arg(argv, name, default):
	return next((argv[i + 1] for i, a in enumerate(argv) if a == name and i + 1 < len(argv)), default)


def read(paths):
	by_seed = defaultdict(dict)
	for p in paths:
		seed = re.search(r'_s(\d+)\.log$', p).group(1)
		for line in open(p, encoding='utf-8', errors='replace'):
			m = RE.search(line)
			if not m:
				continue
			t = int(m.group(1))
			gods = sorted((float(x.rsplit(' ', 1)[1]) for x in m.group(7).split(', ')), reverse=True)
			by_seed[seed][t] = dict(pool=int(m.group(2)), total=int(m.group(3)), cap=int(m.group(4)), n=int(m.group(5)),
				gods=int(m.group(6)), top=gods, items=int(m.group(8)))
	return by_seed


def fit(rows):
	ts = sorted(rows)
	last = ts[-1]
	first = max(t for t in ts if t <= last - 150) if any(t <= last - 150 for t in ts) else ts[0]
	r0, r1 = rows[first], rows[last]
	span = last - first
	pop_slope = (r1['n'] - r0['n']) / span
	inflow = (r1['gods'] - r0['gods']) / span / ((r0['n'] + r1['n']) / 2)   # 每人每年进神的量（比例 0.3 时）
	items_rate = (r1['items'] - r0['items']) / span
	return dict(t=last, n=r1['n'], cap_per=r1['cap'] / max(1, r1['n']), gods=r1['gods'], items=r1['items'],
		share1=r1['top'][0] / r1['gods'], share2=r1['top'][1] / r1['gods'], pop_slope=pop_slope, inflow=inflow, items_rate=items_rate,
		used0=r1['total'] - r1['pool'])


def project(f, line, share, total, barrier, pop_cap, outer_years, years=1400):
	n, gods, items = f['n'], f['gods'] * share / 0.3, f['items']   # 改比例也改到已经攒下的（神的理性几乎都是灵魂上天来的）
	first = second = mad = None
	g1, g2 = f['share1'] * gods, f['share2'] * gods
	for t in range(f['t'] + 1, years + 1):
		n = min(pop_cap, n + f['pop_slope'])
		gods += n * f['inflow'] * share / 0.3
		items += f['items_rate']
		g1, g2 = f['share1'] * gods, f['share2'] * gods
		if first is None and g1 >= line:
			first = t
		if second is None and g2 >= line:
			second = t
		pool = total - n * f['cap_per'] - gods - items
		if mad is None and pool < line:
			mad = t
	end = min(x for x in (mad, barrier + outer_years) if x is not None)
	return first, second, mad, end


def main(argv):
	paths = [a for a in argv if a.endswith('.log')]
	lines = [float(x) for x in arg(argv, '--lines', '500000,300000,200000,150000').split(',')]
	shares = [float(x) for x in arg(argv, '--shares', '0.3,0.5').split(',')]
	totals = [float(x) for x in arg(argv, '--totals', '3300000,2500000,2000000').split(',')]
	barriers = [int(x) for x in arg(argv, '--barriers', '1000,600,550').split(',')]
	pop_cap = float(arg(argv, '--pop-cap', 1100))
	outer_years = int(arg(argv, '--outer-years', 75))
	fits = {s: fit(r) for s, r in read(paths).items()}
	for s, f in sorted(fits.items()):
		print('seed %s: last turn %d, people %d (+%.2f/yr), capacity per person %.0f, into gods %.2f per person-year, biggest Old One %.0f%%, second %.0f%%, items +%.0f/yr, used %.0f'
			% (s, f['t'], f['n'], f['pop_slope'], f['cap_per'], f['inflow'], 100 * f['share1'], 100 * f['share2'], f['items_rate'], f['used0']))
	print('\nfirst / second Old One past the line (gods era ~ second), Yog mad, game ends (min of mad and barrier + %d); seeds %s' % (outer_years, ', '.join(sorted(fits))))
	print('%8s %5s %8s %7s | %s' % ('line', 'share', 'total', 'barrier', ' | '.join('%-30s' % s for s in sorted(fits))))
	for line in lines:
		for share in shares:
			for total in totals:
				for barrier in barriers:
					cells = []
					for s, f in sorted(fits.items()):
						a, b, mad, end = project(f, line, share, total, barrier, pop_cap, outer_years)
						fmt = lambda x: '-' if x is None else str(x)
						cells.append('%4s %4s mad %4s end %4s' % (fmt(a), fmt(b), fmt(mad), fmt(end)))
					print('%8.0f %5.2f %8.0f %7d | %s' % (line, share, total, barrier, ' | '.join('%-30s' % c for c in cells)))


if __name__ == '__main__':
	main(sys.argv[1:])
