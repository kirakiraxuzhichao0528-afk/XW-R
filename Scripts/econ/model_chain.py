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
import os
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import model_market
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
	seeds = defaultdict(lambda: dict(bishops=defaultdict(dict), angels=defaultdict(dict), stars=defaultdict(dict), wonders=[], elder={}, myth={}, legend={}, perfect={}, bpath=defaultdict(lambda: defaultdict(dict))))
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
			m = re.search(r'\[XW\.Chain\] turn (\d+) (\S+) paths \| civ \S+ \| bishops by path (.*?) \|', line)
			if m and m.group(2) in PATH_OF:   # 主教按途径（第 158 问叛逃：信别国神的主教）
				for pp, n in re.findall(r'(Path\.\w+) (\d+)', m.group(3)):
					S['bpath'][m.group(2)][pp][int(m.group(1))] = int(n)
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


CIV_OF_PATH = {p: c for c, p in PATH_OF.items()}


def angels_defect(S, slot, horizon, delay, allow_defect=True):
	"""第 158 问乙：主教按自己的途径算。本国有本途径没人绑的神迹就在本国升；没有就（delay 年后）投奔信的那位神的国，
	在那里用本途径的空神迹。每国每 slot 年升一人（本国的与投奔来的一起排），每条途径天使最多 3，一座神迹一位天使。
	allow_defect=False 就是现状（按途径算、不许走）。返回 {升天使的国: [年份]}"""
	walls = defaultdict(list)   # (国, 途径) → 神迹建成的年份
	for (y, city, w, p) in S['wonders']:
		c = civ_of(city)
		if c and p:
			walls[(c, p)].append(y)
	used = defaultdict(int)      # (国, 途径) → 已绑的天使
	path_n = defaultdict(int)    # 途径 → 天使数
	took = defaultdict(int)      # (主教所在国, 途径) → 已经升走的
	last = defaultdict(lambda: -999)
	out = defaultdict(list)
	for t in range(0, horizon + 1):
		cands = defaultdict(list)   # 在哪国升 → [(主教所在国, 途径)]
		for c, by in S['bpath'].items():
			for p, series in by.items():
				ready = int(step(series, t - 20) * 0.45 + 1e-9) - took[(c, p)]
				if ready <= 0 or path_n[p] >= 3:
					continue
				own_free = sum(1 for y in walls[(c, p)] if y <= t) - used[(c, p)]
				if own_free > 0:
					cands[c].append((c, p))
				elif allow_defect and c != CIV_OF_PATH.get(p) and CIV_OF_PATH.get(p):
					g = CIV_OF_PATH[p]
					free_g = sum(1 for y in walls[(g, p)] if y <= t - delay) - used[(g, p)]
					if free_g > 0:
						cands[g].append((c, p))
		for host, lst in cands.items():
			if t - last[host] < slot:
				continue
			c, p = lst[0]
			if path_n[p] >= 3:
				continue
			used[(host, p)] += 1
			path_n[p] += 1
			took[(c, p)] += 1
			last[host] = t
			out[host].append(t)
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
		delay = int(next((argv[i + 1] for i, a in enumerate(argv) if a == '--defect-delay'), 5))
		for mode in ('status', 'move', 'bypath', 'defect'):
			if mode == 'bypath' or mode == 'defect':
				if not S['bpath']:
					continue
				ang = angels_defect(S, slot, horizon, delay, allow_defect=(mode == 'defect'))
			else:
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


if __name__ == '__main__' and '--fruit-price' not in sys.argv and '--gates' not in sys.argv and '--wonder-rules' not in sys.argv and '--defect-pool' not in sys.argv:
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


# ---- 第 51 问（用户 11-15 甲）：补走路、按关口算天使，校准到 aql 三局，再分众神三处卡点、算改法 ----
#   py -3 Scripts/econ/model_chain.py --gates Saved/tools/sim/sim_aql_s*.log
#   天使第 k 位：本国结了天使果实（实测：Bishop>Angel 不再报「果实没结」的那一格）· 本途径第 k 座神迹已造（实测）
#     · 当了 20 年主教、够格的（理性容量 + 2 件完美的凝固理性 ≥ 1500、神性 ≥ 1500）≥ k 人：主教数 × Q
#     · 2 件合途径的完美叶子：全世界完美及以上存量 × SHARE ≥ 2（一位天使用掉 2 件）
#     · 走路：够格的不在神迹城里，就要搬过去；搬一次连没走成再派算 MOVE 年
#     · 一国一年升一人（王挑），两位天使至少隔 SLOT 年
#   准神：本途径第一位天使（神挑注视最深的那位；代码不要求古神，古神年份只列出来对照） · 准神果实（星 ≥ 70，实测）· 2 件神话叶子（自然 / 保底等 10 年 + 挖 4 年）
#   众神：第三条途径的准神；犹格理性池跌破理智线那一年（实测曲线，没跌破的按最后 100 年斜率外推）先到就没有众神
BIG = ('瓦卢西亚', '卡尔克萨', '福马尔哈特', '伊哈·恩斯雷', '拉莱耶', '波瑞亚')


def read_gates(paths):
	seeds = read(paths)
	for p in paths:
		seed = re.search(r'_s(\d+)\.log$', p).group(1)
		S = seeds[seed]
		S.update(angel_years=defaultdict(list), quasi={}, rite=defaultdict(dict), pool={}, godr=defaultdict(dict), chosen={}, contain_fruit={}, fitperf=defaultdict(dict), reason_stuck=defaultdict(dict))
		year = 0
		for line in open(p, encoding='utf-8', errors='replace'):
			m = re.search(r'\[XW\] Year (\d+)', line)
			if m:
				year = int(m.group(1))
			m = re.search(r'\[XW\] (\S+) promoted at (\S+) to 天使', line)
			if m and civ_of(m.group(2)):
				S['angel_years'][civ_of(m.group(2))].append(year)
			m = re.search(r'\[XW\] (\S+) chose (\S+) ', line)
			if m:
				S['chosen'][m.group(2)] = m.group(1)
			m = re.search(r'\[XW\] (\S+) contained the trait', line)
			if m:
				god = S['chosen'].get(m.group(1))
				civ = next((c for c, pth in PATH_OF.items() if GOD_OF[pth] == god), None)
				if civ and civ not in S['quasi']:
					S['quasi'][civ] = year
			m = re.search(r'\[XW\.Econ\] turn (\d+) (\S+) promotion: .*', line)
			if m and m.group(2) in PATH_OF:
				r = re.search(r'Bishop>Angel 本国还没结这一阶的果实[^ ]* (\d+)', line)
				S['rite'][m.group(2)][int(m.group(1))] = int(r.group(1)) if r else 0
			m = re.search(r'Rule AI (\S+) angel wonder:.*?Contain\.本国还没结这一阶的果实[^ ]* (\d+)', line)
			if m:
				S['contain_fruit'][m.group(1)] = int(m.group(2))
			m = re.search(r'\[XW\.Chain\] turn (\d+) (\S+) \|.*capital fitting leaves by tier (\d+)/(\d+)/(\d+)/(\d+)/', line)
			if m:
				S['fitperf'][m.group(2)][int(m.group(1))] = int(m.group(6))   # 完美（品级 3）
			m = re.search(r'\[XW\.Econ\] turn (\d+) (\S+) promotion: .*Bishop>Angel 理性不够 (\d+)', line)
			if m:
				S['reason_stuck'][m.group(2)][int(m.group(1))] = int(m.group(3))
			m = re.search(r'\[XW\.Reason\] turn (\d+) pool (\d+) .*?\| gods \d+ \((.*?)\)', line)
			if m:
				t = int(m.group(1))
				S['pool'][t] = int(m.group(2))
				for g in m.group(3).split(', '):
					k = g.split(' ')
					if len(k) >= 2 and k[1].isdigit():
						S['godr'][k[0]][t] = int(k[1])
	return seeds


def cross_year(series, line, horizon=900):
	"""曲线越过 line 的那一年（升的找 ≥，降的找 <）；没越过的按最后 100 年斜率外推"""
	ts = sorted(series)
	if len(ts) < 2:
		return None
	up = series[ts[-1]] >= series[ts[0]]
	if (up and series[ts[0]] >= line) or (not up and series[ts[0]] < line):
		return float(ts[0])
	for a, b in zip(ts, ts[1:]):
		va, vb = series[a], series[b]
		if (up and va < line <= vb) or (not up and va >= line > vb):
			return a + (b - a) * (line - va) / (vb - va)
	back = [t for t in ts if t <= ts[-1] - 100]
	t0 = back[-1] if back else ts[0]
	slope = (series[ts[-1]] - series[t0]) / max(1, ts[-1] - t0)
	if slope == 0 or (up and slope < 0) or (not up and slope > 0):
		return None
	y = ts[-1] + (line - series[ts[-1]]) / slope
	return y if y <= horizon else None


def angel_gates(S, civ, q, share, move, slot=5, horizon=700, wonder_extra=0):
	"""一国天使出现的年份（关口模型）"""
	path = PATH_OF[civ]
	bs = S['bishops'].get(civ, {})
	if not bs or max(bs.values()) == 0:
		return []
	rite = S['rite'].get(civ, {})
	fruit = next((t for t in sorted(rite) if rite[t] == 0 and step(bs, t) > 0), None)
	got = S['angel_years'].get(civ, [])
	if got:
		fruit = min(fruit if fruit is not None else 999, got[0])
	if fruit is None:
		return []
	walls = sorted(y for (y, c, w, p) in S['wonders'] if p == path)
	years, last = [], -999
	for t in range(fruit, horizon + 1):
		k = len(years) + 1
		n_w = min(3, sum(1 for y in walls if y <= t) + (wonder_extra if walls else 0))
		qq = q.get(civ, q.get('*', 0.25)) if isinstance(q, dict) else q   # 按国分理性（用户 11-16 第 64 问甲）：dict = 每国够格的比例
		ready = int(step(bs, t - 20) * qq + 0.5)   # 四舍五入：主教少的国（1 ~ 2 位）也可能有一位够格
		fit = S.get('fitperf', {}).get(civ)
		if share == 'market' and S.get('mkt'):   # 供需模型给的：本国首都合途径的 + 全世界挂出来、合途径的（用户 11-16 第 70 问甲，model_market.py）
			D, P, ff = S['mkt']
			leaves = int(model_market.availability(D, civ, t, 3, P, ff) / 2 + 1e-9) + len(years)
		elif share == 'path' and fit:   # 按途径分叶子：本国首都合本途径的完美叶子（[XW.Chain] 实测）
			leaves = int(step(fit, t) / 2 + 1e-9) + len(years)
		else:
			leaves = int(step(S['perfect'], t) * (1.0 if share == 'path' else share) / 2 + 1e-9) + len(years)
		if n_w >= k and ready >= k and leaves >= k and t - last >= slot:
			y = t + move
			if y <= horizon:
				years.append(y)
				last = y
	return years


def gods_of(S, q, share, move, line=100000, fruit_scale=1.0, leaf_wait=10, yog_line=None, wonder_extra=0, horizon=700, myth_mult=3.0):
	"""每条途径准神的四个关口与年份、犹格失智、众神"""
	yog = cross_year(S['pool'], yog_line or line)
	quasi_fruit = {c: first_year(S['stars'].get(c, {}), lambda v: v >= 70) for c in BIG}
	natural = mythic_year(S, 2, 'myth', 0.05 * myth_mult)
	rows = {}
	for civ in BIG:
		if share == 'market' and S.get('mkt'):   # 神话叶子也按供需模型：合本途径、拿得到 ≥ 2 件的那一年
			D, P, ff = S['mkt']
			natural = next((t for t in range(0, horizon + 1, 10) if model_market.availability(D, civ, t, 5, P, ff) * myth_mult / 3.0 >= 2), None)
		god = GOD_OF[PATH_OF[civ]]
		elder = cross_year(S['godr'].get(god, {}), line)
		ang = angel_gates(S, civ, q, share, move, wonder_extra=wonder_extra, horizon=horizon)
		a1 = ang[0] if ang else None
		fr = quasi_fruit.get(civ)
		if fr is not None and fruit_scale != 1.0:
			fr = fr - (1 - fruit_scale) * S['contain_fruit'].get(civ, 0)   # 被挑中后等果实的年数按价钱缩（问 38 的读法）
		g = dict(angel=a1, fruit=fr)   # 古神不是关口：代码里神挑天使（TickGodPick）与容纳（CanContain）都不看神到没到理智线（卡上写要古神，对不上）
		if None in g.values():
			g['elder'] = elder
			rows[civ] = (g, None, None)
			continue
		chosen = max(g.values())
		leaf = min(x for x in (natural, chosen + leaf_wait + 4) if x is not None)
		g['elder'] = elder
		rows[civ] = (g, leaf, max(chosen, leaf))
	qs = sorted(v[2] for v in rows.values() if v[2])
	third = qs[2] if len(qs) >= 3 else None
	gods = third if third and (yog is None or third < yog) else None
	return rows, yog, third, gods


def steam_of(S, q, share, move, **kw):
	ys = sorted(y for c in BIG for y in angel_gates(S, c, q, share, move, **kw))
	return ys[2] + 1 if len(ys) >= 3 else None


def fmt(v):
	return '%d' % round(v) if v is not None else '—'


def gates(argv):
	sys.stdout.reconfigure(encoding='utf-8')
	load_wonders()
	paths = [a for a in argv if a.endswith('.log')]
	seeds = read_gates(paths)
	if '--market' in argv:   # 接供需模型（第 70 问甲 M4）：叶子那两关改用 model_market 的「拿得到几件」
		ff = model_market.fit_fraction()
		for p in paths:
			sd = re.search(r'_s(\d+)\.log$', p).group(1)
			seeds[sd]['mkt'] = (model_market.read(p), dict(model_market.PARAMS), ff)
	# 校准：Q、SHARE、MOVE —— 对 aql 每国实测天使年份（每国前 3 位；没出的按 650 算）
	fixed = next((argv[i + 1] for i, a in enumerate(argv) if a == '--params'), None)   # 不校准、直接用给定的 Q,SHARE,MOVE（拿别的几局校好的值来预测这一局）
	if fixed:
		Q, SHARE, MOVE = (float(x) for x in fixed.split(','))
		print('fixed params: Q %.2f  SHARE %.3f  MOVE %d years' % (Q, SHARE, MOVE))
	# 先对蒸汽年份（没进的按 650），同分再对每国天使年份（权 0.2）
	best = None
	for q in (() if fixed else (0.1, 0.15, 0.2, 0.25, 0.3, 0.4, 0.5, 0.6)):
		for share in (0.01, 0.02, 0.03, 0.04, 0.05, 0.07, 0.1, 0.15, 0.2):
			for mv in range(0, 101, 5):
				e_steam, e_ang = 0, 0
				for S in seeds.values():
					real_all = sorted(y for c in BIG for y in S['angel_years'].get(c, []))
					real_steam = real_all[2] + 1 if len(real_all) >= 3 else 650
					st = steam_of(S, q, share, mv)
					e_steam += abs(min(st if st else 650, 650) - min(real_steam, 650))
					for civ in BIG:
						model = angel_gates(S, civ, q, share, mv)[:3]
						real = [y for y in S['angel_years'].get(civ, []) if y <= 600][:3]
						for i in range(max(len(model), len(real))):
							a = min(model[i], 650) if i < len(model) else 650
							b = real[i] if i < len(real) else 650
							e_ang += abs(a - b)
				err = e_steam + 0.2 * e_ang
				if best is None or err < best[0]:
					best = (err, q, share, mv, e_steam, e_ang)
	if not fixed:
		err, Q, SHARE, MOVE, E_STEAM, E_ANG = best
	if not fixed:
		print('calibrated on %d runs: Q %.2f  SHARE %.3f  MOVE %d years  (steam error %d years over the runs, angel-year error %d)' % (len(seeds), Q, SHARE, MOVE, E_STEAM, E_ANG))
	for seed, S in sorted(seeds.items()):
		print('\n=== seed %s' % seed)
		real_all = sorted(y for c in BIG for y in S['angel_years'].get(c, []))
		print('  angels real   %s | steam real %s' % (', '.join('%s %s' % (c[:2], S['angel_years'][c]) for c in BIG if S['angel_years'].get(c)), real_all[2] + 1 if len(real_all) >= 3 else '—'))
		print('  angels model  %s | steam model %s' % (', '.join('%s %s' % (c[:2], angel_gates(S, c, Q, SHARE, MOVE)) for c in BIG if angel_gates(S, c, Q, SHARE, MOVE)), fmt(steam_of(S, Q, SHARE, MOVE))))
		print('  steam, one gate at a time on the old model (move, Q 0.45, leaves free, no walking): old %s | Q only %s | leaves only %s | walking only %s | all %s'
			% tuple(fmt(x) for x in (steam_of(S, 0.45, 1.0, 0), steam_of(S, Q, 1.0, 0), steam_of(S, 0.45, SHARE, 0), steam_of(S, 0.45, 1.0, MOVE), steam_of(S, Q, SHARE, MOVE))))
		rows, yog, third, gods = gods_of(S, Q, SHARE, MOVE)
		for civ in BIG:
			g, leaf, qy = rows[civ]
			if any(v for v in g.values()):
				print('  %s: elder %s · first angel %s · quasi fruit %s · mythic leaves %s -> quasi %s (real %s)' % (civ, fmt(g['elder']), fmt(g['angel']), fmt(g['fruit']), fmt(leaf), fmt(qy), S['quasi'].get(civ, '—')))
		print('  Yog loses reason %s | third quasi %s | gods era %s' % (fmt(yog), fmt(third), fmt(gods)))
	# 改法（模型）：每样单独、再几样合起来；三局的蒸汽、众神
	print('\n=== what-if (steam / gods per run: 20260920, 20261112, 20261113)')
	cases = [
		('now', {}, {}),
		('angel leaves free (perfect guarantee)', dict(share=1.0), {}),
		('all bishops qualify (angel reason line lower)', dict(q=0.45), {}),
		('walking instant', dict(move=0), {}),
		('one more wonder per path (cap 3)', dict(wonder_extra=1), {}),
		('quasi fruit price x0.5', {}, dict(fruit_scale=0.5)),
		('mythic guarantee wait 10 -> 0', {}, dict(leaf_wait=0)),
		('sanity line 150k -> 100k (gods and Yog)', {}, dict(line=100000)),
		('Yog line only 150k -> 100k', {}, dict(yog_line=100000)),
		('leaves free + all qualify', dict(share=1.0, q=0.45), {}),
		('leaves free + all qualify + line 100k', dict(share=1.0, q=0.45), dict(line=100000)),
		('leaves free + all qualify + wonder + line 100k', dict(share=1.0, q=0.45, wonder_extra=1), dict(line=100000)),
		('Q52+53: no moving, guarantee 5y, line 100k', dict(move=0), dict(leaf_wait=5, line=100000)),
		('  + leaves output x1.5', dict(move=0, share_mult=1.5), dict(leaf_wait=5, line=100000, myth_mult=4.5)),
		('  + leaves output x2', dict(move=0, share_mult=2.0), dict(leaf_wait=5, line=100000, myth_mult=6.0)),
		('  + leaves output x3', dict(move=0, share_mult=3.0), dict(leaf_wait=5, line=100000, myth_mult=9.0)),
	]
	for name, ak, gk in cases:
		out = []
		for seed, S in sorted(seeds.items()):
			q, share, mv = ak.get('q', Q), ak.get('share', SHARE) * ak.get('share_mult', 1.0), ak.get('move', MOVE)
			we = ak.get('wonder_extra', 0)
			st = steam_of(S, q, share, mv, wonder_extra=we)
			rows, yog, third, gods = gods_of(S, q, share, mv, wonder_extra=we, **gk)
			out.append('%s / %s (Yog %s)' % (fmt(st), fmt(gods), fmt(yog)))
		print('  %-48s %s' % (name, ' | '.join(out)))


if __name__ == '__main__' and '--gates' in sys.argv:
	gates(sys.argv[1:])



# ---- 第 158 问：主教缺神迹的几种修法（叛逃 乙 / 本国任一神迹 甲 / 准神让出神迹 丁），读长跑里的事件算蒸汽 ----
#   py -3 Scripts/econ/model_chain.py --wonder-rules Saved/tools/sim/sim_q157_s*.log
#   读：天使、准神的真实年份；各国每 50 年「只差神迹」的主教数（promotion 行 Bishop>Angel 没有本途径未绑的神迹）；
#       各国神迹的状态（XW.Chain 行 free / bound）与主教按途径（XW.Chain paths 行）；各国天使果实结成的年份。
#   算：现状 = 第三位天使；每种修法给出「本来卡在神迹上的主教」能升的年份，和真实的天使合起来取第三位（同一途径最多 3 位）。
#   精度：卡住的主教只在 50 年一格的统计里看得到，开始卡的年份取 max(本国天使果实, 上一格)；准神让出神迹那一年 + 1
def wonder_rules(argv):
	sys.stdout.reconfigure(encoding='utf-8')
	ids = {}
	for line in open('Content/XW/Data/Wonders.csv', encoding='utf-8-sig'):
		q = line.strip().split(',')
		if len(q) > 1 and q[1].startswith('Path.'):
			ids[q[0]] = q[1]
	for path in [a for a in argv if a.endswith('.log')]:
		seed = re.search(r'_s(\d+)\.log$', path).group(1)
		year = 0
		angels, quasi, fruit = [], [], {}
		blocked = defaultdict(dict)     # 国 → {格: 只差神迹的主教数}
		free = defaultdict(dict)        # 国 → {格: [空着的神迹的途径]}
		bpath = defaultdict(dict)       # 国 → {格: 人数最多的主教途径}
		angel_civ = {}
		for line in open(path, encoding='utf-8', errors='replace'):
			m = re.search(r'\[XW\] Year (\d+)', line)
			if m:
				year = int(m.group(1))
			m = re.search(r'\[XW\] (\S+) promoted at (\S+) to 天使', line)
			if m and civ_of(m.group(2)):
				angels.append((year, civ_of(m.group(2))))
				angel_civ[m.group(1)] = civ_of(m.group(2))
			m = re.search(r'\[XW\] (\S+) contained the trait and became a quasi-god', line)
			if m:
				quasi.append((year, angel_civ.get(m.group(1))))
			m = re.search(r'year (\d+) (\S+) fruit Angel', line)
			if m and m.group(2) in PATH_OF:
				fruit.setdefault(m.group(2), int(m.group(1)))
			m = re.search(r'turn (\d+) (\S+) promotion:.*?Bishop>Angel 本国没有本途径中未被绑定的构筑神迹[^ ]* (\d+)', line)
			if m and m.group(2) in PATH_OF:
				blocked[m.group(2)][int(m.group(1))] = int(m.group(3))
			m = re.search(r'\[XW\.Chain\] turn (\d+) (\S+) \| fruits .*?\| wonders (.*?) \|', line)
			if m and m.group(2) in PATH_OF:
				free[m.group(2)][int(m.group(1))] = [ids.get(w.split(':')[0]) for w in m.group(3).split() if w.endswith(':free')]
			m = re.search(r'\[XW\.Chain\] turn (\d+) (\S+) paths \| civ \S+ \| bishops by path (.*?) \|', line)
			if m and m.group(2) in PATH_OF:
				by = re.findall(r'(Path\.\w+) (\d+)', m.group(3))
				if by:
					bpath[m.group(2)][int(m.group(1))] = max(by, key=lambda x: int(x[1]))[0]
		real = sorted(y for y, c in angels)
		def steam(extra):
			allv = sorted(real + extra)
			return allv[2] if len(allv) >= 3 else None
		def first_block(c, ok):
			"""第一个格：本国有只差神迹的主教，且 ok(格) 成立；返回估的年份"""
			for T in sorted(blocked[c]):
				if blocked[c][T] > 0 and ok(T):
					return max(fruit.get(c, 0), T - 49)
			return None
		res = {}
		# 甲：天使可用本国任一空的构筑神迹（不论途径）
		res['甲 本国任一空神迹'] = [y for y in (first_block(c, lambda T, c=c: bool(free[c].get(T))) for c in blocked) if y]
		# 乙：叛逃到信的那位神的国，用那里本途径的空神迹（那国要结了天使果实）
		ext = []
		for c in blocked:
			def ok(T, c=c):
				p = bpath[c].get(T)
				g = next((x for x, pp in PATH_OF.items() if pp == p), None)
				return p and g and g != c and p in (free[g].get(T) or []) and fruit.get(g, 9999) <= T
			y = first_block(c, ok)
			if y:
				ext.append(y)
		res['乙 叛逃到神的国'] = ext
		# 丁：升准神时让出天使绑的神迹（本国或投奔来的、卡在神迹上的主教接着用）
		ext = []
		for q, c in quasi:
			if not c:
				continue
			T = min([x for x in blocked[c] if x >= q] or [None]) if any(x >= q for x in blocked[c]) else None
			if T is not None and blocked[c][T] > 0:
				ext.append(q + 1)
		res['丁 准神让出神迹'] = ext
		res['乙 + 丁'] = res['乙 叛逃到神的国'] + res['丁 准神让出神迹']
		print('=== seed %s | 天使果实 %s | 真实天使 %s | 准神 %s' % (seed, fruit, real, [q for q, c in quasi]))
		print('  现状          蒸汽 %s' % steam([]))
		for k, ext in res.items():
			s = steam(ext)
			print('  %-14s 蒸汽 %s（%s）| 多出来的天使 %s' % (k, s, ('%+d 年' % (s - steam([]))) if s and steam([]) else '-', sorted(ext)))


if __name__ == '__main__' and '--wonder-rules' in sys.argv:
	wonder_rules(sys.argv[1:])



# ---- 第 168 问乙：改信别国之神的人都可能叛逃——估每局有多少人够得上（不跑长跑，读长跑日志） ----
#   py -3 Scripts/econ/model_chain.py --defect-pool Saved/tools/sim/sim_q157_s*.log
#   读：XW.Chain 行「believers+ by path」里不是本国途径的人数（改信别国之神的信徒及以上；凡人不在统计里）；
#       驻守行「(N leaning)」= 对外国认同 > 本国、对王忠诚 < 30 的人（倒戈卡「一个人倒向 X」，与叛逃的条件只差信仰那一项）
def defect_pool(argv):
	sys.stdout.reconfigure(encoding='utf-8')
	for path in [a for a in argv if a.endswith('.log')]:
		seed = re.search(r'_s(\d+)\.log$', path).group(1)
		stock = defaultdict(dict)
		lean = defaultdict(dict)
		year = 0
		for line in open(path, encoding='utf-8', errors='replace'):
			m = re.search(r'\[XW\] Year (\d+)', line)
			if m:
				year = int(m.group(1))
			m = re.search(r'\[XW\.Chain\] turn (\d+) (\S+) paths \| civ (\S+) \| bishops by path ?(.*?) ?\| believers\+ by path ?(.*)$', line)
			if m:
				by = re.findall(r'(Path\.\w+) (\d+)', m.group(5))
				stock[m.group(2)][int(m.group(1))] = sum(int(n) for q, n in by if q != m.group(3))
			m = re.search(r'Garrison: (\S+) needs .*\((\d+) leaning\)', line)
			if m:
				lean[civ_of(m.group(1)) or m.group(1)][year] = max(lean[civ_of(m.group(1)) or m.group(1)].get(year, 0), int(m.group(2)))
		print('=== seed %s' % seed)
		for c in stock:
			if any(stock[c].values()):
				print('  改信别国之神的信徒及以上 %-6s %s' % (c, ' '.join('%d:%d' % (k, v) for k, v in sorted(stock[c].items()) if k % 50 == 0)))
		for c in lean:
			ys = sorted(lean[c])
			print('  倒向别国（城的驻守行，最多）%-6s %d 人，第 %d ~ %d 年出现 %d 次' % (c, max(lean[c].values()), ys[0], ys[-1], len(ys)))
		if not any(any(v.values()) for v in stock.values()) and not lean:
			print('  没有改信别国之神的信徒，也没有倒向别国的城')


if __name__ == '__main__' and '--defect-pool' in sys.argv:
	defect_pool(sys.argv[1:])
