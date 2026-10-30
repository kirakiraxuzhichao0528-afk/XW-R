# -*- coding: utf-8 -*-
"""
资源链与关系网络的数值模型（第一版落地 L9c-E5 ~ E7）。读 chains.db（build_db.py 建、read_diag.py 读进一局诊断）。

    py -3 Scripts/econ/model.py --run d400xxx                       校准表：每种关系、每种产出 模型 vs 实测
    py -3 Scripts/econ/model.py --run d400xxx --set Respect.decay=3 --set DemoteRespect=-3
                                                                    改参数后的预测（关系事件表一行的量、关系的年衰减 %、账上一个原因的倍数）
    py -3 Scripts/econ/model.py --run d400xxx --sweep DemoteRespect=-5:0:1 --show Respect
                                                                    扫一个参数
    py -3 Scripts/econ/model.py --run d400xxx --calibrate           校准：第 400 回合拟合、倒推中途，和中途实测比
    py -3 Scripts/econ/model.py --run d400xxx --check               照 targets.csv 报过不过（实测；关系的线另报模型值）
    py -3 Scripts/econ/model.py --run d400xxx --reason [--totals 100000,200000] [--shares 1,0.3] [--capacity 532]
                                                                    理性池（Q-131）：池子总额 × 灵魂上天时交给主信的神的比例，推每 50 回合的池余额、各神、古神
    py -3 Scripts/econ/model.py --run d400xxx --trade               交易与拍卖（L9c T6）：各渠道成交几次、拍卖会每场与各类拍品的成交价 ÷ 估价、供需系数与图纸抄本的走势
    py -3 Scripts/econ/model.py --run d400xxx --money [--set money.wage=0.1 ...]
                                                                    个人金钱与国库（L9c 交易第二轮，C0-20）：五项个人收入、个人花销、国库收支，解出金币产出要提多少

参数写法
    <关系事件表的 Id>=<量>            如 PromotedRespect=8
    <关系种类>.decay=<年衰减 %>       如 Respect.decay=3
    ledger:<产出>/<原因>=<倍数>        如 ledger:Gold/Tax=1.2

模型（第一版，故意简单，回游戏验）
    数值关系：每条关系每年 流入 I − 衰减 d × 值；长期值 = I ÷ d，第 T 年 = I ÷ d × (1 − (1 − d)^T)。
      I = 关系事件表的行（量 × 这一局实测发生次数）÷ 条数 ÷ 年数 + 残差（代码里直接写的、表外的流入；校准时按实测平均反推，改参数时不动）
      到线的比例：用实测 ≥ 40、≥ 60 的比例定分布的形状，平均变了按比例缩放
    产出：账上每个原因的净额 ÷ 回合数 = 每回合的净流量；改倍数后按比例加减
    会改 AI 行为的改动（赐给谁、交不交回、挑哪道敕令）这一层算不到，最后回 400 回合验
"""
import csv, io, math, os, re, sqlite3, sys

sys.stdout = io.TextIOWrapper(sys.stdout.buffer, encoding='utf-8')   # Windows 控制台按 UTF-8 输出中文

ROOT = os.path.abspath(os.path.join(os.path.dirname(__file__), '..', '..'))
DB = os.path.join(ROOT, 'Saved', 'econ', 'chains.db')
TARGETS = os.path.join(os.path.dirname(__file__), 'targets.csv')


def arg(name, default=None, many=False):
	vals = [sys.argv[i + 1] for i, a in enumerate(sys.argv) if a == name and i + 1 < len(sys.argv)]
	return vals if many else (vals[-1] if vals else default)


class Model:
	def __init__(self, con, run):
		self.cur = con.cursor()
		self.run = run
		r = self.cur.execute('SELECT turns FROM m_runs WHERE run = ?', (run,)).fetchone()
		if not r:
			raise SystemExit('no run %s in chains.db: read_diag.py first' % run)
		self.turns = r[0] or 400
		tpy = self.cur.execute("SELECT value FROM params WHERE section = 'Aging' AND key = 'TurnsPerYear'").fetchone()
		self.turns_per_year = float(tpy[0]) if tpy else 4.0
		self.years = self.turns / self.turns_per_year
		self.decay = {k: (d or 0.0) for k, d in self.cur.execute("SELECT id, decay_per_year FROM pools WHERE kind = 'relation'")}
		self.fired = {i: c for g, i, c in self.cur.execute('SELECT grp, item, count FROM m_coverage WHERE run = ? AND grp = ?', (run, 'RelationEvent'))}
		self.rows = [r for r in self.cur.execute("SELECT reason, pool, amount, event FROM flows WHERE origin = 'RelationEvents' AND amount IS NOT NULL")]
		last = self.cur.execute('SELECT MAX(turn) FROM m_net WHERE run = ?', (run,)).fetchone()[0]
		self.net = {k: (n, a, o40, o60) for k, n, a, o40, o60 in self.cur.execute("SELECT kind, n, avg, over40, over60 FROM m_net WHERE run = ? AND turn = ? AND type = 'value'", (run, last))}
		lt = self.cur.execute('SELECT MAX(turn) FROM m_ledger WHERE run = ?', (run,)).fetchone()[0]
		self.ledger = {(y, r): (i, o) for y, r, i, o in self.cur.execute('SELECT yield, reason, total_in, total_out FROM m_ledger WHERE run = ? AND turn = ?', (run, lt))} if lt else {}
		self.ledger_turn = lt

	# --- 关系
	def table_inflow(self, kind, overrides):
		total = 0.0
		for rid, pool, amount, event in self.rows:
			if pool != kind:
				continue
			a = float(overrides.get(rid, amount))
			total += a * self.fired.get(rid, 0)
		n = self.net.get(kind, (0,))[0]
		return total / max(1, n) / max(1e-9, self.years)

	def relation(self, kind, overrides):
		n, avg, o40, o60 = self.net.get(kind, (0, 0.0, 0, 0))
		d0 = self.decay.get(kind, 0.0) / 100.0
		d = float(overrides.get(kind + '.decay', self.decay.get(kind, 0.0))) / 100.0
		I0 = self.table_inflow(kind, {})
		resid = self.solve_resid(avg, I0, d0)
		I = self.table_inflow(kind, overrides) + resid
		pred = self.value_at(I, d)
		base = self.value_at(I0 + resid, d0)
		s40, s60 = (o40 / n, o60 / n) if n else (0.0, 0.0)
		k = pred / base if base > 1e-9 else 1.0
		return {'n': n, 'avg': avg, 'decay': d * 100, 'table_in': I0, 'resid_in': resid, 'pred': pred, 'share40': s40, 'share60': s60,
			'pred40': self.survive(40, k, s40, s60), 'pred60': self.survive(60, k, s40, s60)}

	def value_at(self, I, d):
		if d <= 0:
			return I * self.years
		return I / d * (1 - (1 - d) ** self.years)

	def solve_resid(self, avg, I0, d):
		# 实测平均 = value_at(I0 + 残差, d) → 残差
		if d <= 0:
			return avg / max(1e-9, self.years) - I0
		f = (1 - (1 - d) ** self.years) / d
		return avg / f - I0

	def survive(self, line, k, s40, s60):
		# 比例的形状：(0, 1) (40, s40) (60, s60) 之间按对数插值；平均 × k → 线 ÷ k 处的比例
		x = line / max(1e-9, k)
		pts = [(0.0, 1.0), (40.0, max(s40, 1e-6)), (60.0, max(s60, 1e-7))]
		if x <= 0:
			return 1.0
		for (x0, y0), (x1, y1) in zip(pts, pts[1:]):
			if x <= x1:
				t = (x - x0) / (x1 - x0)
				return math.exp(math.log(y0) + t * (math.log(y1) - math.log(y0)))
		slope = (math.log(pts[2][1]) - math.log(pts[1][1])) / 20.0
		return min(1.0, math.exp(math.log(pts[2][1]) + slope * (x - 60.0)))

	# --- 产出
	def yields(self, overrides):
		out = {}
		for (y, r), (i, o) in self.ledger.items():
			f = float(overrides.get('ledger:%s/%s' % (y, r), 1.0))
			v = out.setdefault(y, {'in': 0.0, 'out': 0.0, 'net': 0.0, 'top': []})
			v['in'] += i * f
			v['out'] += o * f
			v['net'] += (i - o) * f
			v['top'].append((abs(i - o) * f, r, (i - o) * f))
		for v in out.values():
			v['top'].sort(reverse=True)
		return out


def parse_overrides():
	o = {}
	for s in arg('--set', many=True):
		k, v = s.split('=', 1)
		o[k] = v
	return o


def report(m, overrides, show):
	print('run %s: %d turns (%.0f years)' % (m.run, m.turns, m.years))
	print('\n关系（第 %d 回合）' % m.turns)
	print('%-16s %6s %7s %6s %8s %8s %7s | %6s %6s %6s %6s' % ('kind', 'n', 'avg', 'decay', 'tableIn', 'residIn', 'model', '>=40', 'pred', '>=60', 'pred'))
	kinds = show or sorted(m.net)
	for k in kinds:
		if k not in m.net:
			continue
		r = m.relation(k, overrides)
		print('%-16s %6d %7.1f %5.1f%% %8.2f %8.2f %7.1f | %5.1f%% %5.1f%% %5.1f%% %5.1f%%' % (k, r['n'], r['avg'], r['decay'], r['table_in'], r['resid_in'], r['pred'],
			100 * r['share40'], 100 * r['pred40'], 100 * r['share60'], 100 * r['pred60']))
	if m.ledger:
		print('\n产出（账上从开局到第 %d 回合）' % m.ledger_turn)
		for y, v in sorted(m.yields(overrides).items()):
			top = ', '.join('%s %+.0f' % (r, n) for _, r, n in v['top'][:6])
			print('%-11s 进 %10.0f  出 %10.0f  净 %+10.0f  | %s' % (y, v['in'], v['out'], v['net'], top))
	else:
		print('\n产出：这一局没有 [XW.Ledger]（E4 之前的诊断）')


def calibrate(m):
	"""E6：用第 400 回合拟合的流入（表内 + 残差）倒推中途（第 200 回合）的平均，和中途的实测比；误差 > 30% 的列原因"""
	mid = m.turns // 2
	rows = {k: (n, a) for k, n, a in m.cur.execute("SELECT kind, n, avg FROM m_net WHERE run = ? AND turn = ? AND type = 'value'", (m.run, mid))}
	print('校准（衰减的种类：第 %d 回合的稳态 vs 第 %d 回合实测）' % (m.turns, mid))
	print('%-16s %8s %8s %8s  %s' % ('kind', 'measured', 'model', 'error', 'note'))
	bad = 0
	for k in sorted(m.net):
		if k not in rows:
			continue
		n, a = rows[k]
		d = m.decay.get(k, 0.0) / 100.0
		if d <= 0:   # 不衰减的种类：值是设定或一次性累积，人来人往，平均基本是平的；模型不推时间
			print('%-16s %8.1f %8s %8s  电平型（不衰减）：模型只算改参数后的相对变化' % (k, a, '-', '-'))
			continue
		pred = m.net[k][1]   # 衰减的种类几十年内到稳态：中途也按稳态比，误差 = 流入随时间变了多少
		err = (pred - a) / a if a > 1e-6 else 0.0
		note = ''
		if abs(err) > 0.3 and a >= 1:
			bad += 1
			note = '流入随时间变（人口、时代、打仗多了）：这一种的绝对值看 400 回合实测，模型只信相对变化'
		print('%-16s %8.1f %8.1f %+7.0f%%  %s' % (k, a, pred, 100 * err, note))
	print('\n误差超过 30%% 的 %d 种' % bad)


def sweep(m, spec, show):
	k, rng = spec.split('=', 1)
	a, b, step = [float(x) for x in rng.split(':')]
	n = int(round((b - a) / step)) + 1
	print('sweep %s: %s' % (k, ', '.join('%g' % (a + i * step) for i in range(n))))
	for kind in show:
		line = []
		for i in range(n):
			r = m.relation(kind, {k: a + i * step})
			line.append('%g→avg %.1f ≥40 %.1f%% ≥60 %.1f%%' % (a + i * step, r['pred'], 100 * r['pred40'], 100 * r['pred60']))
		print('%-12s %s' % (kind, ' | '.join(line)))


def measured(m, metric):
	"""targets.csv 的量：coverage:<组>:<项> · net:<种类>:<avg|share40|share60> · ratio:<组>:<项>/<项> · econ:era · econ:ranked:<回合> · econ:ranked_share:<回合>
	· city:<回合>:<cities_per_civ|citizens_per_city|max_citizens>（各国 [XW.Econ] 那一行；max = 人最多的那一国的每城平均，首都另无读数） · reason:pool_min"""
	p = metric.split(':')
	cur = m.cur
	if p[0] == 'coverage':
		r = cur.execute('SELECT count FROM m_coverage WHERE run = ? AND grp = ? AND item = ?', (m.run, p[1], p[2])).fetchone()
		return r[0] if r else 0
	if p[0] == 'ratio':
		a, b = p[2].split('/')
		va = cur.execute('SELECT count FROM m_coverage WHERE run = ? AND grp = ? AND item = ?', (m.run, p[1], a)).fetchone()
		vb = cur.execute('SELECT count FROM m_coverage WHERE run = ? AND grp = ? AND item = ?', (m.run, p[1], b)).fetchone()
		return (va[0] if va else 0) / max(1, vb[0] if vb else 0)
	if p[0] == 'net':
		n, avg, o40, o60 = m.net.get(p[1], (0, 0.0, 0, 0))
		return {'avg': avg, 'share40': o40 / max(1, n), 'share60': o60 / max(1, n), 'n': n}[p[2]]
	if p[0] == 'econ' and p[1] == 'era':
		for t, line in cur.execute('SELECT turn, line FROM m_econ WHERE run = ? ORDER BY turn DESC', (m.run,)):
			q = re.search(r'\| era (\w+)', line)
			if q:
				return q.group(1)
		return '?'
	if p[0] == 'econ' and p[1] == 'ranked':
		turn = int(p[2])
		total = 0
		for (line,) in cur.execute('SELECT line FROM m_econ WHERE run = ? AND turn = ?', (m.run, turn)):
			q = re.search(r'ranks: (.*)$', line)
			if q and q.group(1) != 'none':
				total += sum(int(x) for x in re.findall(r'\b[A-Za-z]+ (\d+)', q.group(1)))
		return total
	if p[0] == 'econ' and p[1] == 'ranked_share':   # 信徒及以上 ÷ 全世界的人（world: people 那一行，含无国籍）
		turn = int(p[2])
		ranked = measured(m, 'econ:ranked:%d' % turn)
		for (line,) in cur.execute('SELECT line FROM m_econ WHERE run = ? AND turn = ?', (m.run, turn)):
			q = re.search(r'world: people (\d+)', line)
			if q:
				return ranked / max(1, int(q.group(1)))
		return 0.0
	if p[0] == 'city':
		turn = int(p[1])
		civs, cities, citizens, best = 0, 0, 0, 0.0
		for (line,) in cur.execute('SELECT line FROM m_econ WHERE run = ? AND turn = ?', (m.run, turn)):
			q = re.search(r': cities (\d+) \| people \d+ \(citizens (\d+)\)', line)
			if q and int(q.group(1)) > 0:
				civs += 1
				cities += int(q.group(1))
				citizens += int(q.group(2))
				best = max(best, int(q.group(2)) / int(q.group(1)))
		return {'cities_per_civ': cities / max(1, civs), 'citizens_per_city': citizens / max(1, cities), 'max_citizens': best}[p[2]]
	if p[0] == 'reason' and p[1] == 'pool_min':
		r = cur.execute('SELECT MIN(pool) FROM m_reason WHERE run = ?', (m.run,)).fetchone()
		return r[0] if r and r[0] is not None else 0
	raise SystemExit('unknown metric ' + metric)


def check(m, overrides):
	ok_all = True
	print('%-44s %-4s %10s %10s %10s  %s' % ('metric', 'op', 'target', 'measured', 'model', 'result'))
	for t in csv.DictReader(open(TARGETS, encoding='utf-8-sig')):
		v = measured(m, t['Metric'])
		model = ''
		if t['Metric'].startswith('net:') and t['Metric'].split(':')[2] in ('avg', 'share40', 'share60'):
			r = m.relation(t['Metric'].split(':')[1], overrides)
			model = {'avg': r['pred'], 'share40': r['pred40'], 'share60': r['pred60']}[t['Metric'].split(':')[2]]
		target = t['Value']
		judge = model if (overrides and model != '') else v

		def cmp(x):
			if isinstance(x, str):
				return (x != target) if t['Op'] == '!=' else (x == target)
			tv = float(target)
			return {'>=': x >= tv, '<=': x <= tv, '>': x > tv, '<': x < tv, '==': x == tv, '!=': x != tv}[t['Op']]
		good = cmp(judge)
		ok_all &= good
		fmt = lambda x: ('%.3f' % x) if isinstance(x, float) else str(x)
		print('%-44s %-4s %10s %10s %10s  %s  %s' % (t['Metric'], t['Op'], target, fmt(v), fmt(model) if model != '' else '-', 'PASS' if good else 'FAIL', t.get('Note', '')))
	print('\n%s' % ('all pass' if ok_all else 'some fail'))


def reason_projection(m):
	"""
	理性池的账（Q-131）：池 = 总额 − 活人要的容量 − 各神吸收的 − 道具凝固的。
	活人数照实测；每人出生要的容量照出生池平均（Characters.json，--capacity）；
	神每回合吸收 = 灵魂上天的比例 × 实测「池子还够时」每人每回合进神的量 × 活人数（池子干了以后的实测被压低了，不能用）；
	灵魂上天没给神的那份回池。古神：最大的那位神的理性 ≥ 古神线（--elder，默认 10500，GodReasonToCap 的注释）
	"""
	rows = m.cur.execute('SELECT turn, pool, total, people, n, avg, gods, items, god_list FROM m_reason WHERE run = ? ORDER BY turn', (m.run,)).fetchall()
	if not rows:
		raise SystemExit('no [XW.Reason] lines for %s: rerun the 400-turn coverage with the Q-131 diagnostics' % m.run)
	cap = float(arg('--capacity', 532))
	elder = float(arg('--elder', 10500))
	print('measured (%s):' % m.run)
	print('  turn   pool   people(n, avg)        gods   items')
	for t, pool, total, people, n, avg, gods, items, _ in rows:
		print('  %4d %7.0f %7.0f (%3d, %4.0f) %8.0f %6.0f' % (t, pool, people, n, avg, gods, items))
	healthy = [r for r in rows if r[1] > 0]   # 池子还没干的几段
	if len(healthy) < 2:
		healthy = rows[:2]
	(t0, g0, n0), (t1, g1, n1) = (healthy[0][0], healthy[0][6], healthy[0][4]), (healthy[-1][0], healthy[-1][6], healthy[-1][4])
	if t1 == t0:
		t0, g0, n0 = 0, 0.0, n1
	rate = float(arg('--rate')) if arg('--rate') else (g1 - g0) / max(1.0, (t1 - t0) * (n0 + n1) / 2.0)
	top = max(float(x.rsplit(' ', 2)[1]) if x.endswith('elder') else float(x.rsplit(' ', 1)[1]) for x in rows[-1][8].split(', ')) / max(1.0, rows[-1][6]) if rows[-1][8] != 'none' else 0.25
	items = rows[-1][7]
	print('\nper person per turn into gods while the pool lasted (turn %d-%d): %.2f; biggest god holds %.0f%% of all gods\' reason' % (t0, t1, rate, top * 100))
	totals = [float(x) for x in arg('--totals', '100000,150000,200000,250000,300000').split(',')]
	shares = [float(x) for x in arg('--shares', '1,0.5,0.3,0.2').split(',')]
	print('\n  total  share | pool@150 pool@250 pool@400 | pool<9000 from | gods@400 biggest@400 elder?')
	for total in totals:
		for s in shares:
			gods = 0.0
			pools = {}
			first_low = None
			prev_t, prev_n = 0, rows[0][4]
			for t, _, _, _, n, _, _, _, _ in rows:
				gods += s * rate * (t - prev_t) * (prev_n + n) / 2.0
				pool = total - n * cap - gods - items * t / rows[-1][0]
				pools[t] = pool
				if first_low is None and pool < 9000:
					first_low = t
				prev_t, prev_n = t, n
			big = gods * top
			print('%7.0f %6.2f | %8.0f %8.0f %8.0f | %14s | %8.0f %11.0f %s' % (total, s, pools.get(150, 0), pools.get(250, 0), pools.get(400, 0), first_low if first_low is not None else '-', gods, big, 'yes' if big >= elder else 'no'))


# --- 人口与粮（L9c-M3；C0-20：改数先在这里算完再进长跑）
# 长跑日志里没有参数，校准用的几局当时的数照 Saved/tools/sim/runs.md 记在这里；没列的项照现在的 Params.csv / AIRules.csv
POP_RUNS = {
	'm3a': {'FoodPerCitizen': 1.5, 'FoodPerPopStep': 3},
	'm3b': {'FoodPerCitizen': 1.5, 'FoodPerPopStep': 1, 'AssignFoodSurplus': 8},
	'm3d': {'FoodPerCitizen': 1.25, 'FoodPerPopStep': 2, 'TileFood': 1},
}
POP_CALIBRATE = ['m3a', 'm3d']   # m3b 种地先留 8、饿死多一倍，死亡率不能代表照常的局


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
	p.setdefault('TileFood', 0.0)   # 乙（地块加粮）每个市民平均多出的粮；m3d 那一版实测约 +0.1（麦田少）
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
	for run in POP_CALIBRATE:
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


def pop_simulate(p, cal, turns=400, sites=None, civ_births=None, believer_share=0.0):
	"""
	一个文明一个文明地推：首都 1 人起；每座城每回合 粮 S = 3 + (g(n) + 地块加粮 − 每人吃粮) × n，长人 S ÷ C(n)（住房差 1 格 ×0.5、满了停），离开 d × n；
	人口 ≥ 建城门槛、在外的建城人不到上限、城数没到城址上限，就派 1 人出去，10 回合后建一座 1 人的新城。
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
			if bt == t - 1:
				civs.append({'cities': [1.0], 'settlers': []})
		for c in civs:
			for i, n in enumerate(c['cities']):
				g = cal['a'] - cal['b'] * n + p['TileFood']
				S = 3.0 + (g - p['FoodPerCitizen']) * n
				room = housing - n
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
		', '.join(POP_CALIBRATE), cal['a'], cal['b'], cal['d'], ', '.join('%.4f' % x for x in cal['ds'])))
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


def trade_report(m):
	"""交易与拍卖的读数（L9c T6）：实测，不推模型"""
	cur = m.cur
	cov = dict(cur.execute("SELECT grp || '.' || item, count FROM m_coverage WHERE run = ?", (m.run,)).fetchall())
	print('channels (whole run):')
	for k in ['WorldEvent.ItemBought', 'WorldEvent.ItemSold', 'WorldEvent.ItemTraded', 'WorldEvent.ItemAuctioned', 'Command.MarketBuy', 'Command.MarketSell', 'Command.AuctionSubmit', 'Command.AuctionBid', 'ProjectDelivered.CopyBlueprint', 'ProjectDelivered.SkillResearch', 'Chronicle.Auction']:
		print('  %-32s %s' % (k, cov.get(k, '-')))
	rows = cur.execute('SELECT auction, item, price, value, bids FROM m_auction WHERE run = ? ORDER BY auction, lot', (m.run,)).fetchall()
	print('\nauctions: %d lots sold' % len(rows))
	by_auction = {}
	for a, item, price, value, bids in rows:
		s = by_auction.setdefault(a, [0, 0.0, 0.0, 0])
		s[0] += 1; s[1] += price; s[2] += value; s[3] += bids
	for a in sorted(by_auction):
		n, p, v, b = by_auction[a]
		print('  #%-3d sold %3d  gold %7.0f  price/value %.2f  bids per lot %.1f' % (a, n, p, p / v if v else 0, b / n))
	kinds = {}
	for a, item, price, value, bids in rows:
		k = 'copy' if ('图纸抄本' in item or '図面の写し' in item) else 'luxury' if ('奇珍' in item) else 'original' if ('原件' in item or '原本' in item) else 'other item'
		s = kinds.setdefault(k, [0, 0.0, 0.0])
		s[0] += 1; s[1] += price; s[2] += value
	for k, (n, p, v) in sorted(kinds.items()):
		print('  %-10s %3d lots  avg price %6.1f  price/value %.2f' % (k, n, p / n, p / v if v else 0))
	print('\nper 50 turns: factors n / min / max / avg | copies stored held | blueprints from-copy unlocked | lots bids | auctions')
	for r in cur.execute('SELECT turn, factors, fmin, fmax, favg, copies_stored, copies_held, blueprints, from_copy, unlocked, lots, bids, auctions FROM m_trade WHERE run = ? ORDER BY turn', (m.run,)):
		print('  %3d  %3d %.2f %.2f %.2f | %3d %3d | %4d %4d %4d | %3d %3d | %d' % r)



MONEY_DEFAULTS = {
	# 个人收入（L9c 交易第二轮，用户定五项都要；数是方案的推荐）
	'wage': 0.07,                # 市民工钱：每个成年市民每回合（新钱）
	'adult_share': 0.85,         # 市民里成年的比例（估：诊断没有分年龄的市民数）
	'salary_mult': 2.0,          # 俸禄倍数（0.25 / 0.2 → 0.5 / 0.4）
	'merchant_share': 0.2,       # 商路收入分给跑商路的人
	'specialist_share': 0.1,     # 专家工钱：他那岗位产出折金币的这么多（新钱）
	'specialists_per_city': 1.0, # 估：每城平均专家数（诊断还没有，S7 补）
	'specialist_output': 2.0,    # 估：一个专家每回合的产出折金币
	'fee_to_governor': 1.0,      # 拍卖抽成给拍卖会所在城的城主（原来消失）
	# 个人花销（方案第三节：信徒过半时约 190 人）
	'gear_bought': 95, 'gear_price': 165,
	'appeasement_bought': 210, 'appeasement_price': 13,
	'other_spend': 5000,         # 送礼、敛财、拍卖
	'craft_fee_share': 0.25,     # 个人花的钱里不回城库的：打造的 40 金、人与人之间的寄卖（钱进另一个人）
	# 金币产出提升：地块与建筑的金币 ×(1 + boost)
	'boost': 0.12,               # 方案推荐；--set money.boost=-1 改成解出来
}


def money_model(m, overrides):
	"""个人金钱与国库（C0-20）：用这一局的人数、城数、金币产出与账，代进五项个人收入、个人花销，按每 50 回合推；解出金币产出要提多少才保住国库"""
	p = dict(MONEY_DEFAULTS)
	for k, v in overrides.items():
		if k.startswith('money.'):
			p[k[6:]] = float(v)
	cur = m.cur
	snaps = {}
	for t, line in cur.execute('SELECT turn, line FROM m_econ WHERE run = ?', (m.run,)):
		q = re.search(r': cities (\d+) \| people (\d+) \(citizens (\d+)\).*? Gold (\d+)', line)
		if q:
			s = snaps.setdefault(t, [0, 0, 0, 0])
			for i in range(4):
				s[i] += int(q.group(i + 1))
	if not snaps:
		raise SystemExit('no [XW.Econ] per-civ lines for %s' % m.run)
	turns = sorted(snaps)
	def at(t, i):   # 线性插值，第 0 回合按 0
		pts = [(0, 0)] + [(x, snaps[x][i]) for x in turns]
		for (a, va), (b, vb) in zip(pts, pts[1:]):
			if a <= t <= b:
				return va + (vb - va) * (t - a) / float(b - a) if b > a else vb
		return pts[-1][1]
	L = m.ledger
	def led(r, side=0):
		return L.get(('Gold', r), (0.0, 0.0))[side]
	city_yield = led('CityYield'); trade = led('TradeRoute'); salary = led('Salary'); fee = led('AuctionFee', 1)
	base_personal = salary + led('Reward') + led('Graft') + led('LootGift')   # 原来从外面进个人的
	gold_rate = [at(t, 3) for t in range(1, m.turns + 1)]
	gold_sum = sum(gold_rate) or 1.0
	cit = [at(t, 2) * p['adult_share'] for t in range(1, m.turns + 1)]
	cities = [at(t, 0) for t in range(1, m.turns + 1)]
	cit_sum = sum(cit) or 1.0
	demand = p['gear_bought'] * p['gear_price'] + p['appeasement_bought'] * p['appeasement_price'] + p['other_spend']
	rows = []
	cum = dict(base=0, wage=0, salary=0, merchant=0, specialist=0, fee=0, spend=0, ret=0, treasury_loss=0)
	money = 0.0
	for i in range(m.turns):
		w = p['wage'] * cit[i]
		sal = salary * (p['salary_mult'] - 1.0) * gold_rate[i] / gold_sum
		mer = trade * p['merchant_share'] * gold_rate[i] / gold_sum
		spe = cities[i] * p['specialists_per_city'] * p['specialist_output'] * p['specialist_share']
		fe = fee * p['fee_to_governor'] * gold_rate[i] / gold_sum
		base = base_personal * gold_rate[i] / gold_sum
		income = w + sal + mer + spe + fe + base
		money += income
		want = demand * cit[i] / cit_sum
		spend = min(money, want + max(0.0, money - want) * 0.0)
		money -= spend
		cum['base'] += base; cum['wage'] += w; cum['salary'] += sal; cum['merchant'] += mer; cum['specialist'] += spe; cum['fee'] += fe
		cum['spend'] += spend; cum['ret'] += spend * (1 - p['craft_fee_share'])
		cum['treasury_loss'] += sal + mer
		if (i + 1) % 50 == 0:
			rows.append((i + 1, cum['base'] + cum['wage'] + cum['salary'] + cum['merchant'] + cum['specialist'] + cum['fee'], cum['spend'], money, cum['treasury_loss'], cum['ret']))
	total_in = sum(cum[k] for k in ['base', 'wage', 'salary', 'merchant', 'specialist', 'fee'])
	print('inputs (run %s): city gold yield %.0f, trade routes %.0f, salary now %.0f, auction fee %.0f, personal income now %.0f; citizens at 400: %d' % (m.run, city_yield, trade, salary, fee, base_personal, snaps[turns[-1]][2]))
	print('settings: ' + ', '.join('%s=%s' % (k, p[k]) for k in MONEY_DEFAULTS))
	print('\
personal income over %d turns:' % m.turns)
	for k, name in [('base', 'now (salary, reward, graft, loot)'), ('wage', 'citizen wage'), ('salary', 'extra salary'), ('merchant', 'merchant share'), ('specialist', 'specialist wage'), ('fee', 'auction fee to governor')]:
		print('  %-36s %8.0f' % (name, cum[k]))
	print('  %-36s %8.0f   (demand %.0f)' % ('total', total_in, demand))
	print('\
turn | personal income so far | spent so far | money in hand | treasury lost so far | came back to treasuries')
	for r in rows:
		print('  %3d | %8.0f | %8.0f | %8.0f | %8.0f | %8.0f' % r)
	loss, ret = cum['treasury_loss'], cum['ret']
	need_no_return = loss / city_yield if city_yield else 0
	need_with_return = max(0.0, loss - ret) / city_yield if city_yield else 0
	print('\
treasuries: lose %.0f (extra salary + merchant share), get back %.0f from markets (%.0f%% of personal spending)' % (loss, ret, (1 - p['craft_fee_share']) * 100))
	print('gold boost needed on tiles and buildings: %.1f%% not counting market returns, %.1f%% counting them' % (need_no_return * 100, need_with_return * 100))
	if p['boost'] < 0:
		p['boost'] = None
	if p['boost'] is not None:
		print('with boost %.0f%%: treasuries %+.0f vs now' % (p['boost'] * 100, city_yield * p['boost'] - loss + ret))
	new_money = cum['wage'] + cum['specialist'] + (p['boost'] or need_no_return) * city_yield
	print('new money into the world: %.0f (%.1f%% of the run %.0f gold income)' % (new_money, new_money / (city_yield + trade) * 100, city_yield + trade))


def main():
	run = arg('--run')
	if not run:
		print(__doc__)
		return
	con = sqlite3.connect(DB)
	m = Model(con, run)
	overrides = parse_overrides()
	show = arg('--show', many=True)
	if '--reason' in sys.argv:
		reason_projection(m)
	elif '--trade' in sys.argv:
		trade_report(m)
	elif '--pop' in sys.argv:
		pop_report(m, overrides)
	elif '--money' in sys.argv:
		money_model(m, overrides)
	elif '--calibrate' in sys.argv:
		calibrate(m)
	elif '--check' in sys.argv:
		check(m, overrides)
	elif arg('--sweep'):
		sweep(m, arg('--sweep'), show or ['Respect'])
	else:
		report(m, overrides, show)


if __name__ == '__main__':
	main()
