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
    py -3 Scripts/econ/model.py --run m3d --pop [--set FoodPerCitizen=1] 人口与粮（L9c-M3）：见 Scripts/econ/model_pop.py
    py -3 Scripts/econ/model.py --run d400xxx --trade               交易与拍卖（L9c T6）：各渠道成交几次、拍卖会每场与各类拍品的成交价 ÷ 估价、供需系数与图纸抄本的走势
    py -3 Scripts/econ/model.py --run aqt_s20261112 --martial [--share 0.5] [--from-farm 1]
                                                                    国策开武学给骑士团馆 +1 岗（冗余审计第 139 问）：见 Scripts/econ/model_martial.py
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

if (sys.stdout.encoding or '').lower() != 'utf-8':   # 子模块 import model 时别再包一层（旧的那层被回收会把输出关掉）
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
	"""targets.csv 的量：era:<时代>（进这个时代的回合）· end:turn（一局结束的回合）· coverage:<组>:<项> · net:<种类>:<avg|share40|share60> · ratio:<组>:<项>/<项> · econ:era · econ:ranked:<回合> · econ:ranked_share:<回合>
	· city:<回合>:<cities_per_civ|citizens_per_city|max_citizens>（各国 [XW.Econ] 那一行；max = 人最多的那一国的每城平均，首都另无读数） · reason:pool_min
	· head:<respect|fear|trust>:<回合>（各国的头被几个人到线，各国平均）；Op 写 info 的只报数不判"""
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
	if p[0] in ('era', 'end'):   # era:<Classical|Steam|Gods> 进这个时代的回合；end:turn 一局结束的回合（犹格失智等）；没走到记 9999（数值统一调 11-13：直接读这一局的日志）
		r = cur.execute('SELECT log FROM m_runs WHERE run = ?', (m.run,)).fetchone()
		if not r or not os.path.exists(r[0]):
			return 9999
		found = 9999
		year, told = 0, 9999
		for line in open(r[0], encoding='utf-8', errors='replace'):
			if p[0] == 'era':
				q = re.search(r'\[XW(?:\.\w+)?\] Year (\d+)', line)
				if q:
					year = int(q.group(1))
				if told == 9999 and 'The world enters the %s era' % p[1] in line:
					told = year + 1   # 被守卫停了的局没有 [XW.Era] 那几行：照进时代那句前面的年份（[XW.Era] 记的回合比它大 1）
				q = re.search(r'\[XW\.Era\] %s entered turn (-?\d+)' % p[1], line)
				if q and int(q.group(1)) >= 0:
					found = int(q.group(1))
			else:
				q = re.search(r'\[XW\.End\] turn (\d+) .*\| ending (\S+)', line)
				if q and q.group(2) != '-':
					found = min(found, int(q.group(1)))
		if p[0] == 'era' and found == 9999:
			found = told
		return found
	if p[0] == 'reason' and p[1] == 'pool_min':
		r = cur.execute('SELECT MIN(pool) FROM m_reason WHERE run = ?', (m.run,)).fetchone()
		return r[0] if r and r[0] is not None else 0
	if p[0] == 'head':   # head:<respect|fear|trust>:<回合>：各国的头被几个人尊敬 / 恐惧 / 信任到线，各国平均（L9c 相遇与打仗，[XW.Econ] 的 toward king 一行）
		rows = cur.execute("SELECT line FROM m_econ WHERE run = ? AND turn = ? AND line LIKE '%toward king%'", (m.run, int(p[2]))).fetchall()
		vals = []
		for (line,) in rows:
			q = re.search(r'%s>=\d+ (\d+)' % p[1], line)
			if q:
				vals.append(int(q.group(1)))
		return sum(vals) / len(vals) if vals else 0.0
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
			if t['Op'] == 'info':   # 只报数、线还没定
				return True
			if isinstance(x, str):
				return (x != target) if t['Op'] == '!=' else (x == target)
			tv = float(target)
			return {'>=': x >= tv, '<=': x <= tv, '>': x > tv, '<': x < tv, '==': x == tv, '!=': x != tv}[t['Op']]
		good = cmp(judge)
		ok_all &= good
		fmt = lambda x: ('%.3f' % x) if isinstance(x, float) else str(x)
		print('%-44s %-4s %10s %10s %10s  %s  %s' % (t['Metric'], t['Op'], target, fmt(v), fmt(model) if model != '' else '-', 'INFO' if t['Op'] == 'info' else 'PASS' if good else 'FAIL', t.get('Note', '')))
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
		from model_trade import trade_report   # 交易与拍卖（L9c，Scripts/econ/model_trade.py）
		trade_report(m)
	elif '--pop' in sys.argv:
		from model_pop import pop_report   # 人口与粮（L9c-M3，Scripts/econ/model_pop.py）
		pop_report(m, overrides)
	elif '--rank' in sys.argv:
		from model_rank import rank_projection   # 信徒及以上的占比（L9c 信徒过半，Scripts/econ/model_rank.py）
		rank_projection(m, sys.argv)
	elif '--relweights' in sys.argv:
		from model_bishop import relweights_report   # 神看他在关系网络里造成的变化（L9c 神性与理性）
		relweights_report(m, sys.argv)
	elif '--routes' in sys.argv:
		from model_bishop import routes_report   # 求注视的路（L9c 神性与理性）
		routes_report(m, sys.argv)
	elif '--bishop' in sys.argv:
		from model_bishop import bishop_report   # 主教这一关（L9c 神性与理性，Scripts/econ/model_bishop.py）
		bishop_report(m, sys.argv)
	elif '--boost' in sys.argv:
		from model_boost import boost_report   # 数值增强挂到星、国策、教义（L9c 后续计划第 10 行，Scripts/econ/model_boost.py）
		boost_report(m, sys.argv)
	elif '--martial' in sys.argv:
		from model_martial import martial_report   # 国策开武学接上骑士团馆 +1 岗（冗余审计第 139 问，Scripts/econ/model_martial.py）
		martial_report(m, sys.argv)
	elif '--money' in sys.argv:
		from model_trade import money_model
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
