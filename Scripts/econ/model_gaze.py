# -*- coding: utf-8 -*-
"""
两层注视的权（数值统一调第一组 A4，用户 11-13 定）：读长跑日志里 [XW.Gaze] 的每人每年读数，定日常一层的权。

    py -3 Scripts/econ/model_gaze.py Saved/tools/sim/sim_a4m_s*.log --group priests --cap 20
    --years 30 --line 80        中位几年到线（默认 30 年、线 80）
    --group adults|priests|have 对谁取中位：本国成年人（含一年到头为 0 的）/ 本国司祭（同）/ 有过这几种变化的成年人
    --cap 20                    日常一次最多给多少注视（别让一件事就到线；大事一层一次 40）
    --set Path.X:Change.Y=w     用给定的权算一遍（可多次），不二分

读数（Gaze.cpp DescribeStats，11-13 加）：
    「Path.X raw per year since turn T Change.Y | adults n N … | priests n M …」之后跟这一种变化每个有量的人一行
    「raw row Path.X <兴趣号> <人> <年龄> <阶> <每年原始量>」（原始量 = 乘权以前的变化量；阶 2 = 司祭）
模型（故意简单）：
    每人每种日常变化按 Poisson 来，一次的量 = 典型值 SIZE（结婚、生孩子、侍奉一年 1；悲痛一笔约 35……），
    一年加完再回落两成（关系网络每年淡忘），到线就算被注视；跑 60 年，取到线年数的中位（到不了记 999）。
    日常两种时各占一半（按各自平均量反比配），整体乘一个系数二分到中位 = 目标；超过 --cap 的那一种截在 cap。
    大事一层不进中位：一次给 40（权 = 40 ÷ 一次的典型量），报它每人每年发生几次。
"""
import math, random, re, statistics, sys

DAILY = {
	'Path.Deep': ['Change.Spouse', 'Change.Parent'],
	'Path.Scale': ['Change.Gratitude'],
	'Path.Ember': ['Change.Anger'],
	'Path.Slumber': ['Change.Served', 'Change.Faith'],
	'Path.Yellow': ['Change.Served', 'Change.Respect'],
	'Path.Wind': ['Change.Grief'],
}
BIG = {
	'Path.Deep': [],
	'Path.Scale': ['Change.TiesCut'],
	'Path.Ember': ['Change.Offered'],
	'Path.Slumber': ['Change.Terror'],
	'Path.Yellow': ['Change.RivalHatred'],
	'Path.Wind': ['Change.OwnDespair', 'Change.FearForeign', 'Change.GriefForeign'],
}
# 一次（一笔写入）的典型量：关系事件表 RelationEvents.csv 里的数；身份、计数一次 1
SIZE = {
	'Change.Spouse': 1, 'Change.Parent': 1, 'Change.TiesCut': 1, 'Change.Served': 1,
	'Change.Gratitude': 10, 'Change.Anger': 15, 'Change.Respect': 6, 'Change.Grief': 35, 'Change.Faith': 10,
	'Change.Terror': 18, 'Change.RivalHatred': 20, 'Change.OwnDespair': 15, 'Change.Offered': 40,
	'Change.FearForeign': 15, 'Change.GriefForeign': 35,
}
BIG_PER_EVENT = 40.0
FADE = 0.2   # RelationKinds.csv Gaze 的每年淡忘（20%）；--fade 试别的
RE_SUM = re.compile(r'\[XW\.Gaze\] (Path\.\w+) raw per year since turn \d+ (\S+) \| adults n (\d+).*\| priests n (\d+)')
RE_ROW = re.compile(r'\[XW\.Gaze\] raw row (Path\.\w+) \d+ (\d+) (\d+) (\d+) ([\d.]+)')


def read(paths):
	"""rows[(神, 变化)][(局, 人)] = 每年；counts[(局, 神)] = (成年人, 司祭)；rank[(局, 人)]"""
	rows, counts, rank = {}, {}, {}
	for p in paths:
		cur = None
		tag = re.sub(r'^.*sim_|\.log$', '', p.replace('\\', '/'))
		for line in open(p, encoding='utf-8', errors='replace'):
			if '[XW.Gaze]' not in line:
				continue
			m = RE_SUM.search(line)
			if m:
				cur = (m.group(1), m.group(2))
				counts[(tag, m.group(1))] = (int(m.group(3)), int(m.group(4)))
				rows.setdefault(cur, {})
				continue
			m = RE_ROW.search(line)
			if m and cur and cur[0] == m.group(1):
				key = (tag, int(m.group(2)))
				rows[cur][key] = float(m.group(5))
				rank[key] = int(m.group(4))
	return rows, counts, rank


def people_of(god, changes, rows, counts, rank, group):
	keys = set()
	for c in changes:
		keys |= set(rows.get((god, c), {}).keys())
	if group == 'priests':
		keys = {k for k in keys if rank.get(k) == 2}
	out = [{c: rows.get((god, c), {}).get(k, 0.0) for c in changes} for k in sorted(keys)]
	if group == 'have':
		return out
	n_all = sum(v[1 if group == 'priests' else 0] for (t, g), v in counts.items() if g == god)
	return out + [{c: 0.0 for c in changes} for _ in range(max(0, n_all - len(out)))]


def poisson(rng, lam):
	k, L, p = 0, math.exp(-lam), 1.0
	while True:
		p *= rng.random()
		if p <= L:
			return k
		k += 1


def years_to_line(person, weights, rng, line, cap=60):
	g = 0.0
	for y in range(1, cap + 1):
		for c, w in weights.items():
			lam = person.get(c, 0.0) / SIZE[c]
			if lam > 0:
				g += poisson(rng, lam) * SIZE[c] * w
		if g >= line:
			return y
		g *= 1.0 - FADE
	return 999


def years_all(people, weights, line, seed=1):
	rng = random.Random(seed)
	return sorted(years_to_line(p, weights, rng, line) for p in people)


def arg(argv, name, default):
	return next((argv[i + 1] for i, a in enumerate(argv) if a == name and i + 1 < len(argv)), default)


def main(argv):
	paths = [a for a in argv if a.endswith('.log')]
	target = float(arg(argv, '--years', 30))
	line = float(arg(argv, '--line', 80))
	group = arg(argv, '--group', 'adults')
	cap = float(arg(argv, '--cap', 1e9))
	global FADE
	FADE = float(arg(argv, '--fade', FADE))
	fixed = {}
	for i, a in enumerate(argv):
		if a == '--set' and i + 1 < len(argv):
			k, v = argv[i + 1].split('=')
			g, c = k.split(':')
			fixed.setdefault(g, {})[c] = float(v)
	rows, counts, rank = read(paths)
	print('logs %d; group %s; median reaches %g in %g years; one daily event at most %g; fade %g a year' % (len(paths), group, line, target, cap, FADE))
	for god in DAILY:
		changes = DAILY[god]
		people = people_of(god, changes, rows, counts, rank, group)
		n = len(people)
		print('\n%s: %d %s' % (god, n, group))
		if n == 0:
			continue
		for c in changes + BIG[god]:
			vals = [p for p in (rows.get((god, c), {}).items()) if group != 'priests' or rank.get(p[0]) == 2]
			v = sorted(x for _, x in vals)
			print('   %-20s per person-year %8.3f   have it %4.0f%%   p50 of those %8.3f' % (c, sum(v) / n, 100 * len(v) / n, v[len(v) // 2] if v else 0.0))
		live = [c for c in changes if sum(p[c] for p in people) > 0]
		if god in fixed:
			w = {c: fixed[god].get(c, 0.0) for c in changes}
			capped = []
		elif not live:
			print('   no daily change happened in this group: cannot set weights')
			continue
		else:
			means = {c: statistics.mean(p[c] for p in people) for c in live}
			base = {c: FADE / (len(live) * means[c]) for c in live}
			lo, hi = 1e-3, 1e5
			for _ in range(40):
				k = math.sqrt(lo * hi)
				ys = years_all(people, {c: min(base[c] * k, cap / SIZE[c]) for c in live}, line)
				if ys[n // 2] > target:
					lo = k
				else:
					hi = k
			w = {c: min(base[c] * hi, cap / SIZE[c]) for c in live}
			capped = [c for c in live if base[c] * hi > cap / SIZE[c]]
		ys = years_all(people, w, line)
		reach = sum(1 for y in ys if y < 999) / n
		print('   daily weights: %s -> median %s, p25 %s, p75 %s, reach within 60 years %.0f%%%s' % (
			', '.join('%s %.3g' % (c, x) for c, x in w.items()), ys[n // 2], ys[n // 4], ys[3 * n // 4], 100 * reach,
			('  (capped: %s)' % ', '.join(capped)) if capped else ''))
		for c in BIG[god]:
			per = sum(rows.get((god, c), {}).values()) / n / SIZE[c]
			print('   big %-17s weight %.3g (one event %g); events per person-year %.4f' % (c, BIG_PER_EVENT / SIZE[c], BIG_PER_EVENT, per))


if __name__ == '__main__':
	main(sys.argv[1:])
