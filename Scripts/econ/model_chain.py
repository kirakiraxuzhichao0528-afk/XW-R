# -*- coding: utf-8 -*-
"""
天使、准神、众神时代的条件链（数值统一调 2026-11-13，用户：先推演达成目标的条件链，再改代码验证；C0-20）。
读长跑日志里实测的每一环，按几种改法算蒸汽（全世界累计 3 位天使）、众神时代（同时活着 3 位算数的准神）落在第几年。

    py -3 Scripts/econ/model_chain.py Saved/tools/sim/sim_awg_s20260920.log Saved/tools/sim/sim_awh_s20260920.log ...

链（规则在哪 → 读的状态 → 谁去满足）：
  天使   Sequence.cpp CanPromote：本国结了天使果实（星位图）→ 是主教 → 住在一座有本途径、没人绑的构筑神迹的城（神迹）
         → 晋升表 2 件完美、种类不同、合途径（叶子，首都国库或身上）→ 理性容量 + 2 件凝固的 ≥ 1500 → 持有神性 ≥ 1500 → 途径名额 3
         谁去满足：规则兜底 PromoteOne 王每年最多升本国一人（按王想升的先后挑）；城主造神迹（Rules.cpp，A5）
  准神   Sequence.cpp TickGodPick / CanContain：旧日理性 ≥ 理智线（成古神）→ 挑本途径注视它最深的天使 → 他的国结了准神果实
         → 途径名额 1、一国一位 → 身上或首都有晋升表天使那一行的 2 件神话、种类不同、合途径
  众神   Era.cpp CountLiveQuasiGods：同时活着 3 位算数的准神；主角要解封（亚当救出 + 别国一位准神）才算，亚当要救出才算
         长跑里没人去闯亚当那一处（覆盖表 AdamFreed 从没发生），所以要别国 3 位准神 = 三条途径各一位
模型（故意简单，按实测外推，不重跑世界）：
  天使：每个大国，主教「当了 20 年（神性 800 → 1500）、理性够（出生容量 ≥ 1200，主教里约 45%）」的人数照实测的主教人数推；
        神迹按改法：status 照实测（只有住在神迹城的才行，用实测出的天使）；move = 本国有本途径没人绑的神迹就行（主教搬过去或条件放宽，结果一样）；
        build = move 之外，本途径不到 3 座时约 BUILD 年再造一座；每国约 SLOT 年轮到一次晋升（王一年升一人，主教排在别人后面）
  准神：古神年份照实测；要有本途径天使；准神果实照实测星数（≥ 70 颗算结了）；神话叶子按改法：
        status = 全世界神话库存的 1/20（--path-share）在这一国首都、合途径、种类凑得齐，到 2 件那一年；one = 只要 1 件；legend = 降到传说（品级 4 及以上）；perfect = 降到完美（品级 3 及以上）；
  众神：第三条途径出准神那一年（亚当这次不动，用户 11-13）
  神话叶子（用户 11-13 定：提高掉率 + 保底）：--mults 掉率倍数（自然来的按实测神话库存 × 倍数 × 份额）；--waits 保底：被挑中、果实也结了、只差叶子满几年就投（- = 不投）；
        --site-delay 投成落叶之地时多等的年数（派人 + 挖成的期望：派人约 2 年 + 1 / 一年挖成的几率；几率 0.9 → 3、0.5 → 4、0.36 → 5）
"""
import re, sys
from collections import defaultdict

PATH_OF = {'瓦卢西亚': 'Path.Scale', '卡尔克萨': 'Path.Yellow', '福马尔哈特': 'Path.Ember', '伊哈·恩斯雷': 'Path.Deep', '拉莱耶': 'Path.Slumber', '波瑞亚': 'Path.Wind'}
GOD_OF = {'Path.Scale': '伊格', 'Path.Yellow': '哈斯塔', 'Path.Ember': '克图格亚', 'Path.Deep': '达贡', 'Path.Slumber': '克苏鲁', 'Path.Wind': '伊塔库亚'}
WONDER_PATH = {}   # 显示名 → 途径（Wonders.csv + 文字表）


def load_wonders(root='.'):
	ids = {}
	for line in open(root + '/Content/XW/Data/Wonders.csv', encoding='utf-8-sig'):
		p = line.strip().split(',')
		if len(p) > 1 and p[1].startswith('Path.'):
			ids[p[0]] = p[1]
	for line in open(root + '/Content/XW/Text/zh-Hans/Data.csv', encoding='utf-8-sig'):
		m = re.match(r'Wonders\.(\w+)\.Name,(.+)$', line.strip())
		if m and m.group(1) in ids:
			WONDER_PATH[m.group(2)] = ids[m.group(1)]


def civ_of(city):
	for c in PATH_OF:
		if city.startswith(c):
			return c
	return None


def read(paths):
	seeds = defaultdict(lambda: dict(bishops=defaultdict(dict), angels=defaultdict(dict), stars=defaultdict(dict), wonders=[], elder={}, myth={}, legend={}, perfect={}))
	for p in paths:
		seed = re.search(r'_s(\d+)\.log$', p).group(1)
		S = seeds[seed]
		year = 0
		for line in open(p, encoding='utf-8', errors='replace'):
			m = re.search(r'\[XW\] Year (\d+)', line)
			if m:
				year = int(m.group(1))
			m = re.search(r'turn (\d+) ([^:]+): cities.*ranks: (.*)$', line)
			if m and m.group(2) in PATH_OF:
				t, r = int(m.group(1)), m.group(3)
				b, a = re.search(r'Bishop (\d+)', r), re.search(r'Angel (\d+)', r)
				S['bishops'][m.group(2)][t] = int(b.group(1)) if b else 0
				S['angels'][m.group(2)][t] = int(a.group(1)) if a else 0
			m = re.search(r'turn (\d+) ([^ ]+) stars: technology (\d+), civic (\d+)', line)
			if m and m.group(2) in PATH_OF:
				S['stars'][m.group(2)][int(m.group(1))] = int(m.group(3)) + int(m.group(4))
			m = re.search(r'\[XW\] (\S+) built wonder (\S+) ', line)
			if m and civ_of(m.group(1)):
				w = (year, m.group(1), m.group(2), WONDER_PATH.get(m.group(2)))
				if w not in S['wonders']:
					S['wonders'].append(w)
			m = re.search(r'\[XW\.Reason\] turn (\d+) .*gods \d+ \((.*?)\)', line)
			if m:
				for g in m.group(2).split(', '):
					if g.endswith(' elder'):
						S['elder'].setdefault(g.split(' ')[0], int(m.group(1)))
			m = re.search(r'turn (\d+) appeasements by tier 0\.\.5: (\d+) (\d+) (\d+) (\d+) (\d+) (\d+)', line)
			if m:
				S['myth'][int(m.group(1))] = int(m.group(7))
				S['legend'][int(m.group(1))] = int(m.group(6)) + int(m.group(7))
				S['perfect'][int(m.group(1))] = int(m.group(5)) + int(m.group(6)) + int(m.group(7))
	return seeds


def step(series, t):
	"""50 年一格的读数，取不晚于 t 的最近一格"""
	ks = [k for k in series if k <= t]
	return series[max(ks)] if ks else 0


def first_year(series, pred, horizon=1300):
	for t in sorted(series):
		if pred(series[t]):
			return t
	return None


def angels_timeline(S, mode, slot, build, horizon):
	"""每个大国（有主教的）天使出现的年份列表"""
	out = {}
	for civ, path in PATH_OF.items():
		bs = S['bishops'].get(civ, {})
		if not bs or max(bs.values()) == 0:
			continue
		if mode == 'status':   # 照实测
			out[civ] = []
			prev = 0
			for t in sorted(S['angels'].get(civ, {})):
				n = S['angels'][civ][t]
				out[civ] += [t] * max(0, n - prev)
				prev = max(prev, n)
			continue
		walls = sorted(y for (y, city, w, p) in S['wonders'] if p == path)
		years, last = [], -999
		for t in range(0, horizon + 1):
			ready = int(step(bs, t - 20) * 0.45 + 1e-9)   # 当了 20 年、理性够的主教
			n_w = sum(1 for y in walls if y <= t)
			if mode == 'build' and len(years) >= n_w and ready > len(years) and n_w < 3 and walls and t - max(walls) >= build:
				walls.append(t)   # 不够就再造一座（约 build 年）
				n_w += 1
			if mode == 'build' and not walls and ready > 0:
				walls.append(t + build)
			cap = min(3, n_w, ready)
			if len(years) < cap and t - last >= slot:
				years.append(t)
				last = t
		out[civ] = years
	return out


def mythic_year(S, need, tier, path_share):
	src = {'myth': S['myth'], 'legend': S['legend'], 'perfect': S['perfect']}[tier]
	return first_year(src, lambda v: v * path_share >= need)


def main(argv):
	sys.stdout.reconfigure(encoding='utf-8')
	load_wonders()
	paths = [a for a in argv if a.endswith('.log')]
	slot = int(next((argv[i + 1] for i, a in enumerate(argv) if a == '--slot'), 5))
	build = int(next((argv[i + 1] for i, a in enumerate(argv) if a == '--build'), 10))
	adam = int(next((argv[i + 1] for i, a in enumerate(argv) if a == '--adam'), 400))
	share = float(next((argv[i + 1] for i, a in enumerate(argv) if a == '--path-share'), 0.05))   # 全世界那一档的叶子里，在这一国首都、合途径、种类凑得齐的份额；awh：种子 20261113 第 250 年起有被挑中的天使、全世界神话 8 ~ 22 件，到第 500 年没容纳成，份额 < 2/22，取 1/20
	horizon = 700
	mults = [float(x) for x in next((argv[i + 1] for i, a in enumerate(argv) if a == '--mults'), '1,3').split(',')]
	waits = [None if x == '-' else int(x) for x in next((argv[i + 1] for i, a in enumerate(argv) if a == '--waits'), '-,10,20').split(',')]
	# 保底投到落叶之地（用户 11-13 定丙）：他那座城派人（等城里有空、有可派的人，约 1 ~ 3 年）+ 一年两判（找入口、挖），难度 4 每判 60% ~ 95%，一年成的几率约 0.36 ~ 0.9；没过图留着、下一年再挖
	site_delay = float(next((argv[i + 1] for i, a in enumerate(argv) if a == '--site-delay'), 0))
	seeds = read(paths)
	for seed, S in sorted(seeds.items()):
		print('\n=== seed %s' % seed)
		print('  bishops (by 50 years):', '; '.join('%s %s' % (c, ' '.join('%d' % S['bishops'][c][t] for t in sorted(S['bishops'][c]) if t % 100 == 0)) for c in PATH_OF if c in S['bishops']))
		print('  wonders (year, city, path):', ', '.join('%d %s %s' % (y, c, (p or '?').replace('Path.', '')) for y, c, w, p in S['wonders']))
		print('  elder:', S['elder'], '| mythic in the world by 50 years:', ' '.join('%d:%d' % (t, S['myth'][t]) for t in sorted(S['myth']) if t % 100 == 0),
			'| legendary+:', ' '.join('%d:%d' % (t, S['legend'][t]) for t in sorted(S['legend']) if t % 100 == 0))
		quasi_fruit = {c: first_year(S['stars'].get(c, {}), lambda v: v >= 70) for c in PATH_OF}
		print('  quasi fruit (stars >= 70):', {c: y for c, y in quasi_fruit.items() if y})
		for mode in ('status', 'move'):
			ang = angels_timeline(S, mode, slot, build, horizon)
			all_years = sorted(y for ys in ang.values() for y in ys)
			steam = all_years[2] if len(all_years) >= 3 else None
			for mult in mults:
				for wait in waits:
					natural = mythic_year(S, 2, 'myth', share * mult)
					quasi = {}
					for civ, ys in ang.items():
						god = GOD_OF[PATH_OF[civ]]
						ready = [S['elder'].get(god), ys[0] if ys else None, quasi_fruit.get(civ)]
						if None in ready:
							quasi[civ] = None
							continue
						chosen = max(ready)   # 古神挑中这位天使、果实也结了：只差叶子
						got = [x for x in (natural, chosen + wait + site_delay if wait is not None else None) if x is not None]
						quasi[civ] = max(chosen, min(got)) if got else None
					qs = sorted(y for y in quasi.values() if y)
					gods = qs[2] if len(qs) >= 3 else None
					print('  angels %-6s mythic x%-4g guarantee %-5s | steam %4s | quasi %s | gods %4s'
						% (mode, mult, ('-' if wait is None else '%dy' % wait), steam, ', '.join('%s %s' % (c, quasi[c]) for c in quasi if quasi[c] or c in ('瓦卢西亚', '卡尔克萨', '福马尔哈特')), gods))


if __name__ == '__main__' and '--fruit-price' not in sys.argv:
	main(sys.argv[1:])


# ---- 准神果实降价（用户 11-15 问 38 甲：那几颗星降价）：读长跑里每国「容纳卡在果实」的年数（Contain.* 计数）与准神出现的年份 ----
#   py -3 Scripts/econ/model_chain.py --fruit-price Saved/tools/sim/sim_aqh_s*.log --scales 1,0.7,0.5,0.3
#   模型：被挑中以后等果实的那几年，研究几乎都花在准神果实独有的 15 颗星上（星位图：现价合计 79100），等的年数 ≈ 现在 × 降价倍数；
#   准神出现的年份 = 原来 − (1 − 倍数) × 等果实的年数；众神 = 第三位准神（三条途径各一位，亚当不救）
def fruit_price(argv):
	sys.stdout.reconfigure(encoding='utf-8')
	scales = [float(x) for x in next((argv[i + 1] for i, a in enumerate(argv) if a == '--scales'), '1,0.7,0.5,0.3').split(',')]
	GOD_CIV = {'伊格': '瓦卢西亚', '哈斯塔': '卡尔克萨', '克图格亚': '福马尔哈特', '达贡': '伊哈·恩斯雷', '克苏鲁': '拉莱耶', '伊塔库亚': '波瑞亚'}
	for p in [a for a in argv if a.endswith('.log')]:
		year, wait, quasi, chosen_by = 0, {}, {}, {}
		for line in open(p, encoding='utf-8', errors='replace'):
			m = re.search(r'\[XW\] Year (\d+)', line)
			if m:
				year = int(m.group(1))
			m = re.search(r'\[XW\] (\S+) chose (\S+) ', line)
			if m and m.group(1) in GOD_CIV:
				chosen_by[m.group(2)] = GOD_CIV[m.group(1)]
			m = re.search(r'\[XW\] (\S+) contained the trait', line)
			if m and m.group(1) in chosen_by:
				quasi[chosen_by[m.group(1)]] = year
			m = re.search(r'Rule AI (\S+) angel wonder:.*?Contain\.本国还没结这一阶的果实[^ ]* (\d+)', line)
			if m:
				wait[m.group(1)] = int(m.group(2))
		print('%s: quasi-gods %s; years waiting for the fruit %s' % (re.sub(r'^.*sim_', '', p), quasi, wait))
		for k in scales:
			new = sorted(y - (1 - k) * wait.get(c, 0) for c, y in quasi.items())
			print('   price x%-4g quasi-gods %s -> gods era %s' % (k, ', '.join('%.0f' % y for y in new), ('%.0f' % new[2]) if len(new) >= 3 else '— (only %d paths get a quasi-god)' % len(new)))


if __name__ == '__main__' and '--fruit-price' in sys.argv:
	fruit_price(sys.argv[1:])
