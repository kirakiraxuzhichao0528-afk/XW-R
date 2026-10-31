# -*- coding: utf-8 -*-
"""
数值增强挂到星、国策、教义以后（L9c 后续计划第 10 行，C0-20：先模型、差不多了再长跑）。读 chains.db 里一局的 [XW.Econ] 与覆盖表、ProgressTree.json。

    py -3 Scripts/econ/model.py --run b50r --boost
    py -3 Scripts/econ/model.py --run b50r --boost --hang condense_turns=Star.SkyEye,condense_pieces=Star.Godcheat,stored=Star.TempleFire,fallen=Star.Stargazer
    py -3 Scripts/econ/model.py --run b50r --boost --share condense_pieces=0.5      挂到国策 / 教义：只有这么多国拿得到

模型（故意简单，差不多就进长跑）
    点亮的回合：星河的点数 = 这一局 [XW.Econ] 各国每 50 回合的科技 / 文化 / 神性产出（秘仪按神性），线性插值累加；
      早 = 这颗星连同前置在本星河的花费，晚 = 本星河比它浅的层全点完再点它（抽三选一大致按层往下走）；取晚的。
      国建得晚的从第一行诊断算起；关系好的国已点亮的打折没算（偏晚，保守）。
    凝固理性：每国整局交付次数（覆盖表 ProjectDelivered.CondenseReason）按它的「信徒及以上」每 50 回合的增量摊到各段；
      星点亮前那几段：没「加快」就交付次数 ÷ 2，没「凝两件」就一次 1 件。少了的件数 = 现在的件数 − 挂上去以后的件数。
    落叶之地：探索办成（覆盖表 ExploreDone，当作都是落叶之地，偏多）按各国人口摊到各段；星点亮前一处开 base 件。
    理性：星点亮前造出来的件只凝一半理性；报这样的件数（主教要吃的无暇件在第 150 回合后才多）。
    掉多少：少了的件数先扣首都库第 400 回合剩下的（扣得完 = 不卡），扣不完的每 2 件少一次晋升、活着的 = 晋升 × 存活比；
      另报「全都算卡」的上限。
    信不过的：AI 拿到的件少了会少打造、少交易（这层不算）；星点亮的回合是估的，下一局诊断补上各国点亮的回合再校。
"""
import io
import json
import os
import re
import sys

ROOT = os.path.abspath(os.path.join(os.path.dirname(__file__), '..', '..'))
COL = {'Technology': 'Science', 'Civic': 'Culture', 'Extraordinary': 'Divinity'}
DEFAULT_HANG = 'condense_turns=Star.GroveWhisper,condense_pieces=Star.SkyEye,stored=Star.TempleFire,fallen=Star.Stargazer'   # 2026-10-31 用户定的挂法
NOW = {'condense_turns': 3, 'base_turns': 6, 'condense_pieces': 2, 'fallen': 5, 'fallen_base': 2}


def _arg(argv, name, default):
	vals = [argv[i + 1] for i, a in enumerate(argv) if a == name and i + 1 < len(argv)]
	return vals[-1] if vals else default


def _tree():
	t = json.load(open(os.path.join(ROOT, 'Content', 'XW', 'Data', 'ProgressTree.json'), encoding='utf-8-sig'))
	return {n['id']: n for n in t['nodes']}


def _need(nodes, star):
	"""这颗星要攒多少点才点得到：{星河: (早, 晚)}。早 = 连同前置在那片星河的花费；晚 = 那片星河比前置里最深的那颗浅的层全点完再点它。
	跨星河的前置也算（b50s 查出林中秘语卡在贤者星河的驯兽者上）"""
	n = nodes[star]
	seen, todo = set(), [star]
	while todo:
		i = todo.pop()
		if i in seen:
			continue
		seen.add(i)
		todo += nodes[i].get('prerequisites', [])
	out = {}
	for tree in set(nodes[i]['tree'] for i in seen if nodes[i]['layer'] > 0):
		mine = [i for i in seen if nodes[i]['tree'] == tree and nodes[i]['layer'] > 0]
		deep = max(nodes[i]['layer'] for i in mine)
		early = sum(nodes[i]['cost'] for i in mine)
		late = sum(x['cost'] for x in nodes.values() if x['tree'] == tree and 0 < x['layer'] < deep) + sum(nodes[i]['cost'] for i in mine if nodes[i]['layer'] == deep)
		out[tree] = (early, late)
	return out


def _econ(m):
	"""每国每 50 回合：三种产出、人口、信徒及以上、首都库的安抚物"""
	civ = {}
	for t, line in m.cur.execute('SELECT turn, line FROM m_econ WHERE run = ? ORDER BY turn', (m.run,)):
		q = re.match(r'(\S+): cities \d+ \| people (\d+).*Science (\d+) Culture (\d+) Faith \d+ Divinity (\d+).*ranks: (.*)', line)
		if q:
			ranks = sum(int(x) for x in re.findall(r'(\d+)', q.group(6)))
			d = civ.setdefault(q.group(1), {}).setdefault(t, {})
			d.update(people=int(q.group(2)), Science=int(q.group(3)), Culture=int(q.group(4)), Divinity=int(q.group(5)), ranked=ranks)
		q = re.match(r'(\S+) stars: technology (\d+), civic (\d+), extraordinary (\d+) \| boosts: condense turns ([-+\d]+), condense pieces ([-+\d]+), fallen leaf pieces ([-+\d]+)', line)
		if q:
			d = civ.setdefault(q.group(1), {}).setdefault(t, {})
			d.update(boost={'condense_turns': int(q.group(5)) != 0, 'condense_pieces': int(q.group(6)) != 0, 'fallen': int(q.group(7)) != 0})
		q = re.match(r'(\S+) appeasements where \(common fine higher\): capital (\d+) (\d+) (\d+)', line)
		if q:
			civ.setdefault(q.group(1), {}).setdefault(t, {})['stock'] = sum(int(q.group(i)) for i in (2, 3, 4))
	return civ


def _lit(rows, col, need):
	"""累加到 need 的回合（从第一行诊断起，按 0 起线性插值）"""
	pts = sorted(rows.items())
	start = pts[0][0] - 50
	acc, prev_t, prev_v = 0.0, start, 0.0
	for t, d in pts:
		v = d.get(col, 0)
		add = (prev_v + v) / 2.0 * (t - prev_t)
		if acc + add >= need:
			# 段内按梯形近似成线性
			return int(prev_t + (need - acc) / max(add, 1e-9) * (t - prev_t))
		acc += add
		prev_t, prev_v = t, v
	return None


def _spread(rows, key, total):
	"""把 total 按 key 的每段增量（或人口）摊到各 50 回合段：{段末回合: 份}"""
	pts = sorted(rows.items())
	w = {}
	prev = 0
	for t, d in pts:
		v = d.get(key, 0)
		w[t] = max(0, v - prev) if key == 'ranked' else v
		prev = v
	s = sum(w.values()) or 1
	return {t: total * x / s for t, x in w.items()}


def _before(share, lit):
	"""段末回合 → 份；星在 lit 点亮：这一段之前的份（段内按比例）"""
	if lit is None:
		return sum(share.values())
	out = 0.0
	for t, x in share.items():
		lo = t - 50
		if lit >= t:
			out += x
		elif lit > lo:
			out += x * (lit - lo) / 50.0
	return out


def boost_report(m, argv):
	if sys.stdout.encoding.lower() != 'utf-8':
		sys.stdout = io.TextIOWrapper(sys.stdout.buffer, encoding='utf-8')
	nodes = _tree()
	hang = dict(kv.split('=') for kv in _arg(argv, '--hang', DEFAULT_HANG).split(','))
	share = {k: float(v) for k, v in (kv.split('=') for kv in _arg(argv, '--share', '').split(',') if kv)}
	econ = _econ(m)
	# 各国的交付、探索次数在覆盖表的明细行里（read_diag 只存总数）：从日志明细读
	log = os.path.join(ROOT, 'Saved', 'tools', 'sim', 'sim_%s.log' % m.run)
	per = {'CondenseReason': {}, 'ExploreDone': {}}
	if os.path.exists(log):
		for line in open(log, encoding='utf-8', errors='replace'):
			for key in per:
				q = re.search(r'\[XW\.Coverage\]\s+%s (\d+) \([^)]*\) \| (.*)' % key, line)
				if q and not per[key]:
					for part in q.group(2).split(', '):
						p = part.rsplit(' ', 1)
						if len(p) == 2 and p[1].isdigit():
							per[key][p[0]] = int(p[1])
	total_ranked = sum(d[max(d)]['ranked'] for d in econ.values())
	people = sum(d[max(d)]['people'] for d in econ.values())
	print('run %s: people at 400 %d, ranked %d (%.1f%%); condense deliveries %s, explore done %s'
		% (m.run, people, total_ranked, 100.0 * total_ranked / max(people, 1), sum(per['CondenseReason'].values()), sum(per['ExploreDone'].values())))
	print()
	print('star lit turn (late estimate; early in brackets):')
	lit = {}
	def latest(xs):
		return None if any(x is None for x in xs) else max(xs)
	for k, star in hang.items():
		need = _need(nodes, star)
		row = []
		for c, rows in econ.items():
			a = latest([_lit(rows, COL[t], e) for t, (e, l) in need.items()])
			b = latest([_lit(rows, COL[t], l) for t, (e, l) in need.items()])
			lit[(k, c)] = b
			row.append('%s %s(%s)' % (c[:4], b, a))
		print('  %-15s %-20s L%d need %s | %s' % (k, star, nodes[star]['layer'], ' '.join('%s %d..%d' % (t[:4], e, l) for t, (e, l) in need.items()), ' '.join(row)))
	measured = [(c, k, min((t for t, d in rows.items() if d.get('boost', {}).get(k)), default=None)) for c, rows in econ.items() for k in ('fallen', 'condense_turns', 'condense_pieces') if any('boost' in d for d in rows.values())]
	if measured:
		print('measured: first 50-turn snapshot with the boost (diag [XW.Econ] stars line):')
		for c, k, t in measured:
			print('  %-12s %-15s %s' % (c[:12], k, t))
	print()
	print('%-12s %8s %8s %8s %8s %8s %8s' % ('civ', 'deliver', 'lost(c)', 'explore', 'lost(f)', 'stock400', 'bind'))
	lost_all, bind_all, half_reason = 0.0, 0.0, 0.0
	for c, rows in econ.items():
		d = per['CondenseReason'].get(c, 0)
		sh = _spread(rows, 'ranked', d)
		# 现在：d 次 × 2 件。挂上去：加快之前交付次数减半，凝两件之前一次 1 件
		before_fast = _before(sh, lit[('condense_turns', c)])
		before_two = _before(sh, lit[('condense_pieces', c)])
		p_fast = share.get('condense_turns', 1.0)
		p_two = share.get('condense_pieces', 1.0)
		deliveries_after = d - before_fast * 0.5 - (d - before_fast) * (1 - p_fast) * 0.5
		pieces_after = deliveries_after * 2 - (before_two + (d - before_two) * (1 - p_two)) * (deliveries_after / max(d, 1))
		lost_c = d * 2 - pieces_after
		e = per['ExploreDone'].get(c, 0)
		she = _spread(rows, 'people', e)
		bf = _before(she, lit[('fallen', c)])
		p_f = share.get('fallen', 1.0)
		lost_f = (bf + (e - bf) * (1 - p_f)) * (NOW['fallen'] - NOW['fallen_base'])
		stock = rows[max(rows)].get('stock', 0)
		lost = lost_c + lost_f
		bind = max(0.0, lost - stock)
		lost_all += lost
		bind_all += bind
		half_reason += _before(sh, lit[('stored', c)]) * 2 + bf * NOW['fallen']
		print('%-12s %8d %8.0f %8d %8.0f %8d %8.0f' % (c[:12], d, lost_c, e, lost_f, stock, bind))
	m_prom = m.cur.execute("SELECT count FROM m_coverage WHERE run = ? AND item = 'Promoted'", (m.run,)).fetchone()
	prom = m_prom[0] if m_prom else 773
	survive = total_ranked / max(prom, 1)
	drop_bind = bind_all / 2 * survive
	drop_all = lost_all / 2 * survive
	print()
	print('pieces lost %.0f, of which not covered by capital stock %.0f' % (lost_all, bind_all))
	print('ranked share at 400: now %.1f%% | model %.1f%% (stock absorbs) | worst %.1f%% (every lost piece blocks a promotion)'
		% (100.0 * total_ranked / people, 100.0 * (total_ranked - drop_bind) / people, 100.0 * (total_ranked - drop_all) / people))
	print('pieces made before the reason star (half stored reason): about %.0f' % half_reason)
