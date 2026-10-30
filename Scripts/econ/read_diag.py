# -*- coding: utf-8 -*-
"""
把一局无头长跑的诊断读进链条库（第一版落地 L9c-E4）。

    py -3 Scripts/econ/read_diag.py Saved/tools/sim/sim_d400xxx.log [--tag d400xxx]

读进的表（每行带 run = 标签，同一标签重读会先删旧的）
    m_coverage   覆盖表：每个分组（WorldEvent、RelationEvent、EdictIssued……）里每一项发生的次数
    m_net        [XW.Net]：每 50 回合，每种数值关系的条数、平均、≥ 40、≥ 60；身份只有条数
    m_ledger     [XW.Ledger]：每 50 回合，从开局起按产出与原因的累计 进 / 出
    m_econ       [XW.Econ]：各国的产出、人口、晋升卡点、安抚物在哪（原文一行一条，另抽几个数）
    m_reason     [XW.Reason]：每 50 回合，理性池余额、活人的理性容量（人数、平均、不到 100 的）、各神吸收的、道具凝固的（Q-131）
    m_trade      [XW.Trade] turn：每 50 回合，供需系数（条数、最低、最高、平均）、图纸抄本、图纸、挂着的拍品与出价、开过几场（L9c T6）
    m_auction    [XW.Trade] auction … lot：拍卖会每件成交（第几场、拍品、成交价、估价、几个出价）
    m_market     [XW.Market]：每 50 回合每国，集市上挂着寄卖的安抚物（挂在首都 / 别的城 × 普通 · 优秀 · 更高）与装备件数（L9c 货不够）
    m_confidence [XW.Confidence]：每 50 回合，按人的晋升信心（每人每一阶第一次判定有信心 / 没信心几人；有信心卡着的结束了几段：升成、交出件、死了，一共几年；还卡着几人、到现在几年；L9c 晋升信心）
    m_gear       [XW.Gear]：每 50 回合，人数、定型了几人、最合身那类武器的档（S A B C 各几人）、穿着几件、合身（≥ A）几件、寄卖着几件装备（L9c 装备适性）
    m_runs       这一局：回合数、理性守恒误差
"""
import os, re, sqlite3, sys

ROOT = os.path.abspath(os.path.join(os.path.dirname(__file__), '..', '..'))
DB = os.path.join(ROOT, 'Saved', 'econ', 'chains.db')


def parse(path):
	cov, net, ledger, econ, reason, trade, auction, gear, conf, market = [], [], [], [], [], [], [], [], [], []
	group = None
	turns = 0
	conservation = None
	for raw in open(path, encoding='utf-8', errors='replace'):
		i = raw.find('[XW.')
		if i < 0:
			continue
		line = raw[i:].rstrip('\n')
		if line.startswith('[XW.Coverage]'):
			s = line[len('[XW.Coverage]'):]
			m = re.match(r'^ ([A-Za-z]+) \(.*\): (\d+) / (\d+) happened', s)
			if m:
				group = m.group(1)
				continue
			if group and s.startswith('   never:'):
				for k in s.split('never:')[1].split(','):
					if k.strip():
						cov.append((group, k.strip(), 0))
				continue
			m = re.match(r'^\s{3}([A-Za-z0-9.]+) (\d+) \(', s)
			if group and m:
				cov.append((group, m.group(1), int(m.group(2))))
			continue
		m = re.match(r'\[XW\.Net\] turn (\d+) values: (.*)', line)
		if m:
			t = int(m.group(1))
			for part in m.group(2).split(' | '):
				q = re.match(r'(\S+) n=(\d+) avg=([\d.]+) >=40:(\d+) >=60:(\d+)', part.strip())
				if q:
					net.append((t, q.group(1), 'value', int(q.group(2)), float(q.group(3)), int(q.group(4)), int(q.group(5))))
			continue
		m = re.match(r'\[XW\.Net\] turn (\d+) labels: (.*)', line)
		if m:
			t = int(m.group(1))
			for part in m.group(2).split(', '):
				q = re.match(r'(\S+) (\d+)$', part.strip())
				if q:
					net.append((t, q.group(1), 'label', int(q.group(2)), None, None, None))
			continue
		m = re.match(r'\[XW\.Ledger\] turn (\d+) (.*)', line)
		if m:
			t = int(m.group(1))
			for part in m.group(2).split(' | '):
				q = re.match(r'([A-Za-z]+)/(\S+) in=([-\d.]+) out=([-\d.]+)', part.strip())
				if q:
					ledger.append((t, q.group(1), q.group(2), float(q.group(3)), float(q.group(4))))
			continue
		m = re.match(r'\[XW\.Reason\] turn (\d+) pool ([\d.]+) of ([\d.]+) \| people ([\d.]+) \(n (\d+), avg ([\d.]+), under 100: (\d+)\) \| gods ([\d.]+) \((.*)\) \| items ([\d.]+)', line)
		if m:
			g = m.groups()
			reason.append((int(g[0]), float(g[1]), float(g[2]), float(g[3]), int(g[4]), float(g[5]), int(g[6]), float(g[7]), g[8], float(g[9])))
			continue
		m = re.match(r'\[XW\.Trade\] turn (\d+) factors n=(\d+) min=([\d.]+) max=([\d.]+) avg=([\d.]+) \| copies stored (\d+) held (\d+) \| blueprints (\d+) from copy (\d+) unlocked (\d+) \| lots (\d+) bids (\d+) \| auctions (\d+)(?: \| purses sum ([-\d.]+) median ([-\d.]+) rich (\d+) of (\d+) \| specialists (\d+) \| consigned (\d+) \| own luxury (\d+))?(?: \| appeasement kept ready (\d+) confident (\d+) consigned unsure (\d+) other (\d+))?(?: \| purses >= 40 (\d+) >= 80 (\d+))?', line)
		if m:
			g = [x if x is not None else '0' for x in m.groups()]   # 交易第二轮之前的日志没有后面几项
			trade.append(tuple(float(x) if '.' in x else int(x) for x in g))
			continue
		m = re.match(r'\[XW\.Trade\] auction (\d+) lot (\d+) (.*) sold (\d+) \(value (\d+), (\d+) bids\)', line)
		if m:
			g = m.groups()
			auction.append((int(g[0]), int(g[1]), g[2], float(g[3]), float(g[4]), int(g[5])))
			continue
		m = re.match(r'\[XW\.Confidence\] turn (\d+) judged confident (\d+) unsure (\d+) \| ended (\d+) promoted (\d+) gave up (\d+) died (\d+) years ([\d.]+) \| still holding (\d+) years ([\d.]+)(?: \| by rank \(mortal believer priest higher\) confident (\d+) (\d+) (\d+) (\d+) unsure (\d+) (\d+) (\d+) (\d+))?', line)
		if m:
			conf.append(tuple(float(x) if '.' in x else int(x) for x in [g if g is not None else '0' for g in m.groups()]))
			continue
		m = re.match(r'\[XW\.Market\] turn (\d+) (.+?) consigned appeasements \(common fine higher\): capital (\d+) (\d+) (\d+) \| other cities (\d+) (\d+) (\d+) \| gear (\d+)', line)
		if m:
			g = m.groups()
			market.append((int(g[0]), g[1]) + tuple(int(x) for x in g[2:]))
			continue
		m = re.match(r'\[XW\.Gear\] turn (\d+) people (\d+) frozen (\d+) \| best weapon S (\d+) A (\d+) B (\d+) C (\d+) \| worn (\d+) fit (\d+) \| consigned gear (\d+)', line)
		if m:
			gear.append(tuple(int(x) for x in m.groups()))
			continue
		m = re.match(r'\[XW\.Econ\] turn (\d+) (.*)', line)
		if m:
			econ.append((int(m.group(1)), m.group(2)))
			continue
		m = re.match(r'\[XW\.Sim\] Turn (\d+)', line)
		if m:
			turns = max(turns, int(m.group(1)))
		m = re.search(r'conservation holds: error ([\d.]+)', line)
		if m:
			conservation = float(m.group(1))
	return cov, net, ledger, econ, reason, trade, auction, gear, conf, market, turns, conservation


def main():
	if len(sys.argv) < 2:
		print(__doc__)
		return
	path = sys.argv[1]
	tag = sys.argv[sys.argv.index('--tag') + 1] if '--tag' in sys.argv else os.path.splitext(os.path.basename(path))[0].replace('sim_', '')
	cov, net, ledger, econ, reason, trade, auction, gear, conf, market, turns, cons = parse(path)
	con = sqlite3.connect(DB)
	cur = con.cursor()
	cur.execute('CREATE TABLE IF NOT EXISTS m_runs (run TEXT, log TEXT, turns INTEGER, conservation REAL)')
	cur.execute('CREATE TABLE IF NOT EXISTS m_coverage (run TEXT, grp TEXT, item TEXT, count INTEGER)')
	cur.execute('CREATE TABLE IF NOT EXISTS m_net (run TEXT, turn INTEGER, kind TEXT, type TEXT, n INTEGER, avg REAL, over40 INTEGER, over60 INTEGER)')
	cur.execute('CREATE TABLE IF NOT EXISTS m_ledger (run TEXT, turn INTEGER, yield TEXT, reason TEXT, total_in REAL, total_out REAL)')
	cur.execute('CREATE TABLE IF NOT EXISTS m_econ (run TEXT, turn INTEGER, line TEXT)')
	cur.execute('CREATE TABLE IF NOT EXISTS m_reason (run TEXT, turn INTEGER, pool REAL, total REAL, people REAL, n INTEGER, avg REAL, under100 INTEGER, gods REAL, god_list TEXT, items REAL)')
	cur.execute('CREATE TABLE IF NOT EXISTS m_trade (run TEXT, turn INTEGER, factors INTEGER, fmin REAL, fmax REAL, favg REAL, copies_stored INTEGER, copies_held INTEGER, blueprints INTEGER, from_copy INTEGER, unlocked INTEGER, lots INTEGER, bids INTEGER, auctions INTEGER, purses REAL, purse_median REAL, rich INTEGER, people INTEGER, specialists INTEGER, consigned INTEGER, own_luxury INTEGER, app_ready INTEGER, app_confident INTEGER, app_unsure INTEGER, app_consigned INTEGER, purse40 INTEGER, purse80 INTEGER)')
	if 'purses' not in [r[1] for r in cur.execute('PRAGMA table_info(m_trade)')]:   # 交易第二轮加的几栏：旧库补上
		for col, t in [('purses', 'REAL'), ('purse_median', 'REAL'), ('rich', 'INTEGER'), ('people', 'INTEGER'), ('specialists', 'INTEGER'), ('consigned', 'INTEGER'), ('own_luxury', 'INTEGER')]:
			cur.execute('ALTER TABLE m_trade ADD COLUMN %s %s' % (col, t))
	if 'app_ready' not in [r[1] for r in cur.execute('PRAGMA table_info(m_trade)')]:   # 晋升信心加的几栏（年头交回安抚物：留着、没信心挂出、用不上挂出）
		for col in ['app_ready', 'app_confident', 'app_unsure', 'app_consigned']:
			cur.execute('ALTER TABLE m_trade ADD COLUMN %s INTEGER' % col)
	if 'purse40' not in [r[1] for r in cur.execute('PRAGMA table_info(m_trade)')]:   # L9c 货不够：个人的钱 ≥ 40、≥ 80 各几人
		for col in ['purse40', 'purse80']:
			cur.execute('ALTER TABLE m_trade ADD COLUMN %s INTEGER' % col)
	cur.execute('CREATE TABLE IF NOT EXISTS m_auction (run TEXT, auction INTEGER, lot INTEGER, item TEXT, price REAL, value REAL, bids INTEGER)')
	cur.execute('CREATE TABLE IF NOT EXISTS m_confidence (run TEXT, turn INTEGER, confident INTEGER, unsure INTEGER, ended INTEGER, promoted INTEGER, gave_up INTEGER, died INTEGER, ended_years REAL, open INTEGER, open_years REAL, c_mortal INTEGER, c_believer INTEGER, c_priest INTEGER, c_higher INTEGER, u_mortal INTEGER, u_believer INTEGER, u_priest INTEGER, u_higher INTEGER)')
	if 'c_mortal' not in [r[1] for r in cur.execute('PRAGMA table_info(m_confidence)')]:   # L9c 货不够：信心按阶
		for col in ['c_mortal', 'c_believer', 'c_priest', 'c_higher', 'u_mortal', 'u_believer', 'u_priest', 'u_higher']:
			cur.execute('ALTER TABLE m_confidence ADD COLUMN %s INTEGER' % col)
	cur.execute('CREATE TABLE IF NOT EXISTS m_market (run TEXT, turn INTEGER, civ TEXT, cap_common INTEGER, cap_fine INTEGER, cap_higher INTEGER, other_common INTEGER, other_fine INTEGER, other_higher INTEGER, gear INTEGER)')
	cur.execute('CREATE TABLE IF NOT EXISTS m_gear (run TEXT, turn INTEGER, people INTEGER, frozen INTEGER, s INTEGER, a INTEGER, b INTEGER, c INTEGER, worn INTEGER, fit INTEGER, consigned INTEGER)')
	for t in ['m_runs', 'm_coverage', 'm_net', 'm_ledger', 'm_econ', 'm_reason', 'm_trade', 'm_auction', 'm_gear', 'm_confidence', 'm_market']:
		cur.execute('DELETE FROM %s WHERE run = ?' % t, (tag,))
	cur.execute('INSERT INTO m_runs VALUES (?, ?, ?, ?)', (tag, path, turns or 400, cons))
	cur.executemany('INSERT INTO m_coverage VALUES (?, ?, ?, ?)', [(tag,) + c for c in cov])
	cur.executemany('INSERT INTO m_net VALUES (?, ?, ?, ?, ?, ?, ?, ?)', [(tag,) + n for n in net])
	cur.executemany('INSERT INTO m_ledger VALUES (?, ?, ?, ?, ?, ?)', [(tag,) + l for l in ledger])
	cur.executemany('INSERT INTO m_econ VALUES (?, ?, ?)', [(tag,) + e for e in econ])
	cur.executemany('INSERT INTO m_reason VALUES (?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?)', [(tag,) + r for r in reason])
	cur.executemany('INSERT INTO m_trade VALUES (?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?)', [(tag,) + r for r in trade])
	cur.executemany('INSERT INTO m_auction VALUES (?, ?, ?, ?, ?, ?, ?)', [(tag,) + r for r in auction])
	cur.executemany('INSERT INTO m_confidence VALUES (?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?)', [(tag,) + r for r in conf])
	cur.executemany('INSERT INTO m_market VALUES (?, ?, ?, ?, ?, ?, ?, ?, ?, ?)', [(tag,) + r for r in market])
	cur.executemany('INSERT INTO m_gear VALUES (?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?)', [(tag,) + r for r in gear])
	con.commit()
	print('%s: coverage %d, net %d, ledger %d, econ %d, reason %d, trade %d, auction %d, turns %s, conservation %s' % (tag, len(cov), len(net), len(ledger), len(econ), len(reason), len(trade), len(auction), turns, cons))


if __name__ == '__main__':
	main()
