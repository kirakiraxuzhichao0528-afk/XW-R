# -*- coding: utf-8 -*-
"""
人口与粮的模型（L9c-M3；C0-20：改数先在这里算完再进长跑）。从 model.py 分派：

    py -3 Scripts/econ/model.py --run m3d --pop [--set FoodPerCitizen=1 --set FoodPerPopStep=1.5] [--sites 7] [--believers 0.5]

拿 b50b（80 × 52）校准每个市民的粮 g(n) 与离开率 d，先推 --run 那一局（对实测），再推改了数以后每 50 回合的城数、每城人口、首都。
--set 写 Params.csv 的 CityGrowth / CityFounding 或 AIRules.csv 的 Threshold 里的键；TileFood = 地块加粮摊到每个市民多出的粮
"""
import csv, os, re

from model import ROOT, arg


# --- 人口与粮（L9c-M3；C0-20：改数先在这里算完再进长跑）
# 长跑日志里没有参数，校准用的几局当时的数照 Saved/tools/sim/runs.md 记在这里；没列的项照现在的 Params.csv / AIRules.csv
PRE_M3_FOOD = {'TileFood': 0.0, 'CenterFood': 3.0, 'CapitalFood': 0.0, 'CapitalHousing': 0.0}   # 0a716812 以前：地块与产粮来源没 +1、王座没加粮和住房
POP_RUNS = {
	'm3a': dict(PRE_M3_FOOD, FoodPerCitizen=1.5, FoodPerPopStep=3),
	'm3b': dict(PRE_M3_FOOD, FoodPerCitizen=1.5, FoodPerPopStep=1, AssignFoodSurplus=8),
	'm3d': dict(PRE_M3_FOOD, FoodPerCitizen=1.25, FoodPerPopStep=2, TileFood=0.1),
	'b50b': dict(PRE_M3_FOOD, FoodPerCitizen=1, FoodPerPopStep=1.5),   # 80 × 52 新图（M2）、信徒寿命 160；规则兜底余粮够 2 就挑别的，吃粮降了 g 也跟着降
}
POP_CALIBRATE = ['b50b']   # 80 × 52 的图；60 × 40 那几局（m3a、m3d）g 掉得慢，用 --calib m3a,m3d


def read_table_numbers(path, key_col, val_col, prefix):
	out = {}
	for row in csv.reader(open(path, encoding='utf-8-sig')):
		if len(row) > val_col and row[0] == prefix:
			try:
				out[row[key_col]] = float(row[val_col])
			except ValueError:
				pass
	return out


def pop_params(overrides):
	data = os.path.join(ROOT, 'Content', 'XW', 'Data')
	params = os.path.join(data, 'Params.csv')
	p = {}
	for sec in ('CityGrowth', 'CityFounding'):
		p.update(read_table_numbers(params, 1, 2, sec))
	p.update(read_table_numbers(os.path.join(data, 'AIRules.csv'), 1, 2, 'Threshold'))
	p['TurnsPerYear'] = read_table_numbers(params, 1, 2, 'Aging').get('TurnsPerYear', 4.0)
	# 下面四项是模型的量、表里没有：照现在的表（L9c-M3 0a716812）；以前的局在 POP_RUNS 里写回 PRE_M3_FOOD
	p.setdefault('CapitalFood', 8.0)      # 首都另加的粮（王座）
	p.setdefault('CapitalHousing', 8.0)   # 首都另加的住房（王座，在 1 之外）
	p.setdefault('CenterFood', 4.0)       # 城中心那一格的粮
	p.setdefault('TileFood', 1.0)   # 地块与产粮来源加粮，摊到每个市民多出的粮（相对 PRE_M3_FOOD；m3d 那一版实测约 +0.1，麦田少）
	for k, v in overrides.items():
		p[k] = float(v)
	return p


def pop_series(cur, run):
	"""每 50 回合：国数、城数、市民、城中心以外每个市民的粮 g、全世界的人"""
	out = {}
	for t, line in cur.execute('SELECT turn, line FROM m_econ WHERE run = ? ORDER BY turn', (run,)):
		s = out.setdefault(t, {'civs': 0, 'cities': 0, 'citizens': 0, 'food': 0, 'world': 0})
		q = re.search(r': cities (\d+) \| people \d+ \(citizens (\d+)\) \| food yield (\d+)', line)
		if q and int(q.group(1)) > 0:
			s['civs'] += 1
			s['cities'] += int(q.group(1))
			s['citizens'] += int(q.group(2))
			s['food'] += int(q.group(3))
		w = re.search(r'world: people (\d+)', line)
		if w:
			s['world'] = int(w.group(1))
	for s in out.values():
		s['n'] = s['citizens'] / max(1, s['cities'])
		s['g'] = (s['food'] - 3.0 * s['cities']) / max(1, s['citizens'])
	return out


def grow_cost(n, p):
	return p['BaseFoodToGrow'] + p['FoodPerPopStep'] * max(0.0, n - 1) ** p['FoodGrowthExponent']


def pop_calibrate(cur):
	"""
	g(n) = a − b·n：城中心以外每个市民的粮随城变大往下走（好地先种完、孩子与专家不种地，规则兜底余粮够 2 就按综合分挑）；用第 200 ~ 400 回合的点拟合，扣掉乙那一版的地块加粮。
	d：每人每回合离开城的率（老死为主，含饿死、战死、出城），由第 300 → 400 回合「长出来的 − 实际涨的」反推：d = (S ÷ C(n) − dn/dt) ÷ n
	"""
	pts, ds = [], []
	for run in (arg('--calib').split(',') if arg('--calib') else POP_CALIBRATE):
		rp = dict(pop_params({}), **POP_RUNS[run])
		s = pop_series(cur, run)
		if 400 not in s:
			continue
		for t in (200, 300, 400):
			if t in s:
				pts.append((s[t]['n'], s[t]['g'] - rp['TileFood']))
		n0, n1 = s[300]['n'], s[400]['n']
		n = (n0 + n1) / 2
		g = (s[300]['g'] + s[400]['g']) / 2
		S = 3.0 + (g - rp['FoodPerCitizen']) * n
		ds.append((S / grow_cost(n, rp) - (n1 - n0) / 100.0) / n)
	if len(pts) < 2:
		raise SystemExit('calibration runs %s not in chains.db: read_diag.py them first' % POP_CALIBRATE)
	mx = sum(x for x, _ in pts) / len(pts)
	my = sum(y for _, y in pts) / len(pts)
	b = -sum((x - mx) * (y - my) for x, y in pts) / max(1e-9, sum((x - mx) ** 2 for x, _ in pts))
	return {'a': my + b * mx, 'b': b, 'd': sum(ds) / len(ds), 'ds': ds}


CITY_QUALITY = [0.5, 0.25, -0.25, 0.0, -0.5, 0.15, -0.15]
FOUND_TURN = 30


def pop_simulate(p, cal, turns=400, sites=None, civ_births=None, believer_share=0.0):
	"""
	一个文明一个文明地推：首都 1 人起；每座城每回合 粮 S = 3 + (g(n) + 地块加粮 − 每人吃粮) × n，长人 S ÷ C(n)（住房差 1 格 ×0.5、满了停），离开 d × n；
	人口 ≥ 建城门槛、在外的建城人不到上限、城数没到城址上限，就派 1 人出去，10 回合后建一座 1 人的新城。
	城址有好坏：首都 g +0.5，之后的城按 CITY_QUALITY 轮着加减（好城先到门槛、先派人；平均到不了门槛也会建城）；文明诞生要走一段，首都在第 FOUND_TURN 回合建成
	信徒寿命 160 年、凡人 60 年：d 按信徒比例 × (1 − 60/160) 往下打
	"""
	housing = p['BaseHousing'] + 0.6 * p['FreshWaterHousingBonus'] + 0.2 * p['CoastalHousingBonus'] + 4.0   # 六成城临淡水、两成临海、谷仓 4（照 m3 几局的城址）
	d = cal['d'] * (1 - believer_share * (1 - 60.0 / 160.0))
	births = civ_births or [0] * 6
	sites = sites or 6
	rows = {}
	civs = []
	for t in range(1, turns + 1):
		for bt in births:
			if bt + FOUND_TURN == t - 1:
				civs.append({'cities': [1.0], 'settlers': []})
		for c in civs:
			for i, n in enumerate(c['cities']):
				g = cal['a'] - cal['b'] * n + p['TileFood'] + CITY_QUALITY[i % len(CITY_QUALITY)]
				S = p['CenterFood'] + (g - p['FoodPerCitizen']) * n + (p['CapitalFood'] if i == 0 else 0.0)
				room = housing + (p['CapitalHousing'] if i == 0 else 0.0) - n
				hs = 0.0 if room <= 0 else 0.5 if room <= 1 else 1.0
				grow = max(0.0, S) / grow_cost(n, p) * hs
				starve = -S / max(1.0, n) if S < 0 else 0.0
				c['cities'][i] = max(1.0, n + grow - d * n - starve)
			c['settlers'] = [x - 1 for x in c['settlers']]
			for _ in [x for x in c['settlers'] if x <= 0]:
				c['cities'].append(1.0)
			c['settlers'] = [x for x in c['settlers'] if x > 0]
			if len(c['cities']) + len(c['settlers']) < sites and len(c['settlers']) < p['MaxSettlers']:
				big = max(range(len(c['cities'])), key=lambda i: c['cities'][i])
				if c['cities'][big] >= p['SettleMinPopulation']:
					c['cities'][big] -= 1
					c['settlers'].append(10)
		if t % 50 == 0:
			cities = sum(len(c['cities']) for c in civs)
			cit = sum(sum(c['cities']) for c in civs)
			rows[t] = {'civs': len(civs), 'cities': cities, 'n': cit / max(1, cities), 'citizens': cit,
				'capital': sum(c['cities'][0] for c in civs) / max(1, len(civs)), 'housing': housing}
	return rows


def pop_report(m, overrides):
	cal = pop_calibrate(m.cur)
	print('calibration (%s): g(n) = %.2f - %.3f n per citizen outside the center; leave rate d = %.4f per person per turn (%s)' % (
		arg('--calib') or ', '.join(POP_CALIBRATE), cal['a'], cal['b'], cal['d'], ', '.join('%.4f' % x for x in cal['ds'])))
	s = pop_series(m.cur, m.run)
	last = s[max(s)]
	run_p = dict(pop_params({}), **POP_RUNS.get(m.run, {}))
	# 这一局的城址上限与文明诞生：照实测（第 400 回合每国城数、每 50 回合国数）
	sites = round(last['cities'] / max(1, last['civs']) + 0.49)
	births = []
	for t in sorted(s):
		while len(births) < s[t]['civs']:
			births.append(0 if not births or t <= 50 else t - 50)
	sites = int(float(arg('--sites', sites)))
	share = float(arg('--believers', 0))
	base = pop_simulate(run_p, cal, sites=sites, civ_births=births, believer_share=share)
	print('\nrun %s as it was (%s; sites %d per civ, civs born at %s, believers %.0f%%): model vs measured' % (
		m.run, ', '.join('%s %g' % kv for kv in POP_RUNS.get(m.run, {}).items()) or 'current tables', sites, births, 100 * share))
	print('  turn | cities  model | citizens/city  model | citizens  model | g measured  model')
	for t in sorted(base):
		ms = s.get(t)
		if not ms:
			continue
		mb = base[t]
		print('  %4d | %6d %6d | %13.1f %6.1f | %8d %6.0f | %10.2f %6.2f' % (t, ms['cities'], mb['cities'], ms['n'], mb['n'], ms['citizens'], mb['citizens'], ms['g'], cal['a'] - cal['b'] * ms['n'] + run_p['TileFood']))
	if overrides:
		p = pop_params(overrides)
		pred = pop_simulate(p, cal, sites=sites, civ_births=births, believer_share=share)
		print('\nwith %s (rest from the current tables; housing about %.1f):' % (', '.join('%s=%s' % kv for kv in overrides.items()), pred[400]['housing']))
		print('  turn | cities | citizens/city | capital | citizens')
		for t in sorted(pred):
			r = pred[t]
			print('  %4d | %6d | %13.1f | %7.1f | %8.0f' % (t, r['cities'], r['n'], r['capital'], r['citizens']))
	print('\nnot modelled: starvation spikes (disasters, plague), people outside cities, wars; housing uses fixed shares of river / coast sites')
