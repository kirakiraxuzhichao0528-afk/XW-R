# -*- coding: utf-8 -*-
"""
信徒及以上的占比（L9c 信徒过半，C0-20：先模型、差不多了再长跑）。读 chains.db 里一局的 [XW.Econ] 与覆盖表。

    py -3 Scripts/econ/model.py --run b50b --rank                                 实测与模型（照这一局的数）
    py -3 Scripts/econ/model.py --run b50b --rank --condense 6 --craft-share 0.3  假设凝固理性在跑：6 回合一件，三成给打造

模型（故意简单，差不多就进长跑）
    供给：这一局晋升吃掉的 + 剩下的 = 实测进来的件数（落叶之地 + 奖池）；凝固理性另加：
          圣地数 ≈ 圣地专家数 ÷ 每个圣地的专家位（--holy-slots，默认 3），按城数随回合涨；
          每个圣地空着（没挂秘藏神启）的回合占 --idle（默认照这一局秘藏神启占用推），每 --condense 回合交一件；
          只在有人只差安抚物时凝（这一局后半程一直如此，前 100 回合不算）。
    晋升：每 2 件换一次晋升，扣掉打造拿走的（--craft-share）；活着的 = 晋升次数 × 存活比（这一局 信徒及以上 ÷ 晋升次数）。
    上限：信徒及以上 + 只差安抚物的人（安抚物再多也升不上去的部分卡在神性、信仰、理性、侍奉）。
    信不过的：凝了以后首都库有货，打造、赐物、交易会跟着变（--craft-share 是猜的）；人口照这一局，不随寿命变。
"""
import re


def _arg(argv, name, default):
	vals = [argv[i + 1] for i, a in enumerate(argv) if a == name and i + 1 < len(argv)]
	return float(vals[-1]) if vals else default


def _turns(m):
	"""每 50 回合：人、城、信徒及以上、只差安抚物、圣地专家、剩下的安抚物"""
	out = {}
	for t, line in m.cur.execute('SELECT turn, line FROM m_econ WHERE run = ? ORDER BY turn', (m.run,)):
		d = out.setdefault(t, {'people': 0, 'cities': 0, 'ranked': 0, 'ready': 0, 'mortal_wait': 0, 'holy_spec': 0, 'stock': 0})
		q = re.search(r'world: people (\d+)', line)
		if q:
			d['people'] = int(q.group(1))
		q = re.search(r': cities (\d+) \|', line)
		if q:
			d['cities'] += int(q.group(1))
		q = re.search(r'ranks: (.*)$', line)
		if q and q.group(1) != 'none':
			d['ranked'] += sum(int(x) for x in re.findall(r'\b[A-Za-z]+ (\d+)', q.group(1)))
		q = re.search(r'ready except appeasements (\d+)', line)
		if q:
			d['ready'] += int(q.group(1))
		if 'Mortal>Believer 安抚物件数不对' in line:
			d['mortal_wait'] += int(re.search(r'Mortal>Believer 安抚物件数不对 (\d+)', line).group(1))
		q = re.search(r'holy-site specialists: believers (\d+), others (\d+)', line)
		if q:
			d['holy_spec'] += int(q.group(1)) + int(q.group(2))
		q = re.search(r'appeasements by tier 0\.\.5: ([\d ]+)$', line)
		if q:
			d['stock'] = sum(int(x) for x in q.group(1).split())
	return out


def rank_projection(m, argv):
	cov = dict(m.cur.execute("SELECT grp || '.' || item, count FROM m_coverage WHERE run = ?", (m.run,)).fetchall())
	promoted = cov.get('WorldEvent.Promoted', 0)
	oracles = cov.get('ProjectDelivered.HiddenOracle', 0)
	crafts = cov.get('ProjectDelivered.Craft', 0)
	rows = _turns(m)
	turns = sorted(t for t in rows if rows[t]['people'])
	if not turns or not promoted:
		raise SystemExit('no [XW.Econ] lines or no promotions for %s' % m.run)
	end = rows[turns[-1]]
	survive = end['ranked'] / promoted
	supply = 2 * promoted + end['stock'] + 2 * crafts
	slots = _arg(argv, '--holy-slots', 3.0)
	holy_end = end['holy_spec'] / slots
	holy_per_city = holy_end / max(1, end['cities'])
	# 圣地空着的比例：秘藏神启每次占 5 回合；圣地的回合数按城数随回合摊
	holy_turns = 0.0
	prev_t, prev_c = 0, 0
	for t in turns:
		c = rows[t]['cities']
		holy_turns += (t - prev_t) * (prev_c + c) / 2.0 * holy_per_city
		prev_t, prev_c = t, c
	idle = _arg(argv, '--idle', max(0.0, 1.0 - oracles * 5.0 / max(1.0, holy_turns)))
	condense = _arg(argv, '--condense', 0.0)
	craft = _arg(argv, '--craft-share', 0.3 if condense else 0.0)
	start = _arg(argv, '--condense-from', 100.0)
	faith = _arg(argv, '--faith', 40.0)

	print('run %s: promotions %d, ranked alive at %d = %d (survive %.2f), appeasements in %d (promotions x2 + left %d + crafts %d x2)' % (
		m.run, promoted, turns[-1], end['ranked'], survive, supply, end['stock'], crafts))
	print('holy sites at %d ~ %.0f (specialists %d / %g), per city %.2f; hidden-oracle deliveries %d -> idle share %.2f' % (
		turns[-1], holy_end, end['holy_spec'], slots, holy_per_city, oracles, idle))
	if condense:
		print('condense: one piece every %g turns per idle holy site from turn %g, %.0f%% of it to crafting, %g faith each' % (condense, start, craft * 100, faith))
	print('\n turn  people  ranked  share | cap(ranked+ready)  cap-share | condensed  model-ranked  model-share')
	cum = 0.0
	prev_t, prev_c = 0, 0
	for t in turns:
		d = rows[t]
		c = d['cities']
		if condense and t > start:
			lo = max(prev_t, start)
			frac = (t - lo) / max(1.0, t - prev_t)
			cum += (t - lo) * (prev_c + c) / 2.0 * holy_per_city * idle / condense * (1.0 if frac else 0.0)
		prev_t, prev_c = t, c
		cap = d['ranked'] + d['ready']
		extra = cum * (1.0 - craft) / 2.0 * survive
		model = min(cap, d['ranked'] + extra)
		print('%5d %7d %7d %5.1f%% | %17d %9.1f%% | %9.0f %13.0f %11.1f%%' % (
			t, d['people'], d['ranked'], 100.0 * d['ranked'] / max(1, d['people']), cap, 100.0 * cap / max(1, d['people']), cum, model, 100.0 * model / max(1, d['people'])))
	extra = _arg(argv, '--extra', 0.0)   # 另外多进来的件数（加新来路、提高现有来路，L9c 多加安抚物获取）：先补只差安抚物的人，剩下的给打造
	if extra:
		promo_pieces = min(extra, 2.0 * end['ready'] / max(0.01, survive))
		ranked = min(end['ranked'] + end['ready'], end['ranked'] + promo_pieces / 2.0 * survive)
		gear = (extra - promo_pieces) / 2.0
		print('\nextra %.0f pieces at %d: %.0f to promotion -> ranked %.0f (%.1f%%), %.0f left for crafting -> about %.0f more equipment (crafting needs a free smithy, 2 luxury units and gold each)' % (
			extra, turns[-1], promo_pieces, ranked, 100.0 * ranked / max(1, end['people']), extra - promo_pieces, gear))
	need = 0.5 * end['people'] - end['ranked']
	print('\nto reach 50%% at %d: %.0f more alive ranked -> %.0f more promotions -> %.0f more appeasements for promotion (%.0f with crafting share %.0f%%)' % (
		turns[-1], need, need / survive, 2 * need / survive, 2 * need / survive / max(0.01, 1.0 - craft), craft * 100))
	if condense:
		print('faith for condensing: %.0f over the run' % (cum * faith))
		r = m.cur.execute("SELECT total_in, total_out FROM m_ledger WHERE run = ? AND yield = 'Faith' AND reason = 'CityYield' ORDER BY turn DESC LIMIT 1", (m.run,)).fetchone()
		p = m.cur.execute("SELECT total_in, total_out FROM m_ledger WHERE run = ? AND yield = 'Faith' AND reason = 'Project' ORDER BY turn DESC LIMIT 1", (m.run,)).fetchone()
		if r:
			print('faith produced %.0f, projects spent %.0f -> unspent %.0f' % (r[0], p[1] if p else 0, r[0] - (p[1] if p else 0)))
