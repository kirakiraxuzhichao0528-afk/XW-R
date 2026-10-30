# -*- coding: utf-8 -*-
"""
交易与个人金钱的模型（第一版落地 L9c 交易与拍卖、交易第二轮；C0-20）。由 model.py 分派：

    py -3 Scripts/econ/model.py --run d400xxx --trade      交易与拍卖的实测读数
    py -3 Scripts/econ/model.py --run d400xxx --money [--set money.wage=0.07 ...]   个人金钱与国库

2026-10-30 主线约定：三个会话各写各的模型文件（model_trade / model_pop / model_rank），model.py 只加分派。
"""
import re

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
	# 这一局已经有工钱（交易第二轮之后的局）就是按翻倍的俸禄跑的：先折回原来的再算「多出来的」（b50d 对模型时查出的重复计算）
	measured_wage = led('Wage')
	if measured_wage > 0 and p['salary_mult'] > 1.0:
		salary /= p['salary_mult']
	base_personal = salary + led('Reward') + led('Graft') + led('LootGift')   # 原来从外面进个人的
	gold_rate = [at(t, 3) for t in range(1, m.turns + 1)]
	gold_sum = sum(gold_rate) or 1.0
	cit = [at(t, 2) * p['adult_share'] for t in range(1, m.turns + 1)]
	cities = [at(t, 0) for t in range(1, m.turns + 1)]
	spec = cur.execute('SELECT turn, specialists, cities FROM (SELECT t.turn, t.specialists, 0 AS cities FROM m_trade t WHERE t.run = ?) ORDER BY turn', (m.run,)).fetchall()
	if spec and any(s for _, s, _ in spec) and 'money.specialists_per_city' not in overrides:   # 有实测的专家数就用实测（交易第二轮的诊断）：每 50 回合的专家数 ÷ 城数取平均（只用第 400 回合会高估前期）
		ratios = [sp / max(1.0, at(t, 0)) for t, sp, _ in spec if at(t, 0) > 0]
		p['specialists_per_city'] = sum(ratios) / len(ratios) if ratios else p['specialists_per_city']
		print('specialists measured: avg %.2f per city over %d snapshots' % (p['specialists_per_city'], len(ratios)))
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
