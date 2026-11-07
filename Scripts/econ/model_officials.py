# -*- coding: utf-8 -*-
"""
官俸与爵的供需（2.0 D7-2b，C0-20）：官俸从国库发、爵从封地分成，金币和神性要加多少产出才平衡。读 chains.db 的一局实测。

    py -3 Scripts/econ/model_officials.py --run b50s [--scale 1.0] [--div 0.4] [--fief 0.33] [--merge 1] [--share 0.15]

--scale  俸禄整体乘这么多（表里是现在的十倍）；--div 神性俸 = 金币俸 × 这个，梯度一样；--fief 首都以外的城封出去的比例；--share 爵从封地分成的平均比例

算法（故意简单，回长跑验）
    国库收入 = 上交 + 首都产出，首都产出 = 全部产出 − 上交 ÷ 上交比例（0.2）。
    国库结余 = 这一局国库存量每回合的变化；城库结余 = 公共结余 − 国库结余（公共 = 进城的 − 出城的）。
    官俸按机构阶梯（一阶约 32 回合）的官职表算平均一国；现在的俸禄是城库发的，改走国库后城库省下这一笔。
    要加的产出 k：国库结余 + (k − 1) × 国库收入 − 官俸 ≥ 0，城库结余 + 现俸禄 + (k − 1) × 分城留存 − 爵分成 ≥ 0，取大的。
    会改 AI 行为的（多了钱花在哪）算不到。
"""
import argparse, io, os, re, sqlite3, sys

if (sys.stdout.encoding or '').lower() != 'utf-8':
	sys.stdout = io.TextIOWrapper(sys.stdout.buffer, encoding='utf-8')

ROOT = os.path.abspath(os.path.join(os.path.dirname(__file__), '..', '..'))
DB = os.path.join(ROOT, 'Saved', 'econ', 'chains.db')
TAX = 0.2

# 品级 → 每回合金币（占位，相邻比值 ≤ 1.3；品级来自《明史》）
PAY = {'1': 7.0, '2': 5.5, '3': 4.5, '4': 3.5, '5': 3.0, '6': 2.5, '0': 2.0}
# 阶 → 这一阶立起来多的官（品级 × 人数），和方案 D7-2b 第三节一致；被接替的在 GONE 里减
ROSTER = {
	0: [('1', 1), ('2', 1)],                       # 开局武官：都督、佥事
	1: [('4', 1), ('4', 1)],                       # 司礼监：掌印、秉笔
	2: [('0', 1)],                                 # 户房：书吏
	3: [('3', 1), ('4', 1)],                       # 太常寺：卿、少卿
	4: [('1', 2), ('1', 1)],                       # 廷议：三公两人、三孤一人
	5: [('6', 2)],                                 # 中书省：舍人
	6: [('6', 3)],                                 # 门下省：都给事中、给事中
	7: [('2', 4), ('3', 4), ('5', 4)],             # 吏户礼兵：尚书、侍郎、郎中
	8: [('2', 1), ('3', 1), ('5', 1)],             # 工部
	9: [('2', 1), ('3', 1), ('5', 1)],             # 刑部
	10: [('2', 1), ('3', 1), ('4', 1), ('6', 1)],  # 都察院
	11: [('3', 2), ('4', 1)],                      # 锦衣卫
	12: [('5', 3)],                                # 内阁
}
GONE = {7: [('0', 1), ('3', 1), ('4', 1)], 12: [('1', 3), ('6', 2)]}   # 四部接替户房、太常寺；内阁接替廷议、中书省


def payroll(step, governors):
	people = 0
	gold = 0.0
	for s in range(0, step + 1):
		for g, n in ROSTER.get(s, []):
			people += n
			gold += PAY[g] * n
		for g, n in GONE.get(s, []):
			people -= n
			gold -= PAY[g] * n
	return people + governors, gold + governors * PAY['4']


def main():
	ap = argparse.ArgumentParser()
	ap.add_argument('--run', default='b50s')
	ap.add_argument('--scale', type=float, default=1.0)
	ap.add_argument('--div', type=float, default=0.4)
	ap.add_argument('--fief', type=float, default=0.33)
	ap.add_argument('--merge', type=float, default=1.0, help='兼任省下的比例留口子，1 = 不省')
	ap.add_argument('--share', type=float, default=0.15)
	a = ap.parse_args()
	c = sqlite3.connect(DB)
	led = {}
	for t, y, r, i, o in c.execute('SELECT turn, yield, reason, total_in, total_out FROM m_ledger WHERE run = ?', (a.run,)):
		led.setdefault(t, {})[(y, r)] = (i, o)
	snap = {}
	for t, line in c.execute('SELECT turn, line FROM m_econ WHERE run = ?', (a.run,)):
		q = re.search(r': cities (\d+) \|.*?Gold (\d+).*?Divinity (\d+) \| treasury gold (-?\d+)', line)
		if q:
			s = snap.setdefault(t, [0, 0, 0, 0, 0])
			for k in range(4):
				s[k] += int(q.group(k + 1))
			s[4] += 1
	turns = sorted(set(led) & set(snap))
	def get(t, y, r, side=0):
		return led.get(t, {}).get((y, r), (0.0, 0.0))[side]
	print('run %s scale %.2f divinity ratio %.2f fief share of non-capital cities %.2f, lord share of fief output %.2f (per average civ, per turn)' % (a.run, a.scale, a.div, a.fief, a.share))
	print('turns    | civs cities | treasury in  net | city net | step people payroll | gold need k | divinity yield condense | div pay')
	prev = 0
	prevstock = 0
	totals = [0.0, 0.0]
	need_all = []
	for t in turns:
		dt = float(t - prev)
		cities, gold, div, stock, civs = snap[t]
		civs = max(1, civs)
		def rate(y, r, side=0):
			return (get(t, y, r, side) - get(prev, y, r, side)) / dt / civs if prev else get(t, y, r, side) / dt / civs
		yield_ = rate('Gold', 'CityYield'); tax = rate('Gold', 'Tax'); trade = rate('Gold', 'TradeRoute')
		nc = tax / TAX; cap = max(0.0, yield_ - nc); tin = tax + cap
		tnet = (stock - prevstock) / dt / civs
		public = yield_ + trade - rate('Gold', 'Maintenance', 1) - rate('Gold', 'Upkeep', 1)
		outs = sum((get(t, 'Gold', r, 1) - get(prev, 'Gold', r, 1)) for r in ['Salary', 'Reward', 'Subsidy', 'Graft']) / dt / civs if prev else 0.0
		public -= outs
		cnet = public - tnet
		sal = rate('Gold', 'Salary')
		step = min(12, int(((t + prev) / 2.0) / 32))
		noncap = max(0.0, cities / float(civs) - 1)
		govs = noncap * (1 - a.fief)
		people, pay = payroll(step, govs)
		pay *= a.scale * a.merge
		lord = nc * a.fief * a.share
		k1 = 1 + max(0.0, pay - tnet) / tin if tin > 0 else 1
		keep = nc * (1 - TAX)
		k2 = 1 + max(0.0, lord - cnet - sal) / keep if keep > 0 else 1
		k = max(k1, k2)
		need_all.append((t, k))
		dy = rate('Divinity', 'CityYield'); dc = rate('Divinity', 'Condense', 1); dp = pay * a.div
		print('%4d-%-4d| %4d %6.1f | %8.0f %5.0f | %8.0f | %4d %6.1f %7.0f | %5.2f (%4.2f/%4.2f) | %7.0f %8.0f | %6.0f' % (prev, t, civs, cities / float(civs), tin, tnet, cnet, step, people, pay, k, k1, k2, dy, dc, dp))
		totals[0] += pay * dt * civs; totals[1] += tin * dt * civs
		prev = t; prevstock = stock
	print('run total payroll %.0f, treasury income %.0f (%.0f%%); gold ledger salary now %.0f' % (totals[0], totals[1], 100 * totals[0] / max(1.0, totals[1]), get(turns[-1], 'Gold', 'Salary')))


main()
