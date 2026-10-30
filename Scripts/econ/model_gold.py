"""金币三头（国库、城、个人）的账（L9c 全局资源，2026-10-30）。读 chains.db 的 m_ledger（read_diag.py 读进一局诊断）。

用法：py -3 Scripts/econ/model_gold.py --run b50h [--city 1.6] [--trade 1.6] [--wage 1.5]

  --city   城市金币产出（地块、建筑、区域，CityYield）乘这么多
  --trade  商路金币（TradeRoute）乘这么多
  --wage   个人收入（工钱、专家工钱、商路分成、差事奖励）乘这么多

账本里「凭空进」的是产出，「凭空出」的是花掉；两头都有的（俸禄、税、拍卖、寄卖……）是在国库、城、个人之间转手，不改总量。
国库 + 城算一头（维护费、人的维护费都从城库出，城库不够从国库），个人算另一头。
没算的反馈：钱多了以后 AI 会多买地、多改良、多盖楼（维护费跟着涨），人多了维护费也涨——按实测的花法外推，是下限。
"""
import argparse, os, sqlite3

ROOT = os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
DB = os.path.join(ROOT, 'Saved', 'econ', 'chains.db')

PUBLIC_IN = {'CityYield': 'city', 'TradeRoute': 'trade', 'NestCleared': None, 'Start': None, 'WonderRefund': None}
PERSONAL_IN = {'Wage', 'SpecialistWage', 'MerchantShare', 'ErrandReward'}
PUBLIC_OUT = ['Maintenance', 'Upkeep', 'FieldRecruit', 'Improve', 'Project', 'BuyTile', 'ChangeEra', 'ErrandMethod', 'PrivatePlot']


def load(con, run):
	rows = con.execute("SELECT turn, reason, total_in, total_out FROM m_ledger WHERE run = ? AND yield = 'Gold'", (run,)).fetchall()
	if not rows:
		raise SystemExit('no Gold ledger for %s: read_diag.py first' % run)
	by = {}
	for turn, reason, tin, tout in rows:
		by.setdefault(turn, {})[reason] = (tin, tout)
	return dict(sorted(by.items()))


def main():
	ap = argparse.ArgumentParser()
	ap.add_argument('--run', required=True)
	ap.add_argument('--city', type=float, default=1.0)
	ap.add_argument('--trade', type=float, default=1.0)
	ap.add_argument('--wage', type=float, default=1.0)
	a = ap.parse_args()
	by = load(sqlite3.connect(DB), a.run)
	turns = list(by)
	print('run %s, multipliers city x%.2f trade x%.2f wage x%.2f (per turn, world total, each 50-turn window)' % (a.run, a.city, a.trade, a.wage))
	print(' turns    | city  trade |  maint upkeep  other | public net -> scaled | personal in -> scaled')
	prev = {}
	cum_now = cum_new = 0.0
	for t in turns:
		cur = by[t]
		def d(reason, side):
			v = cur.get(reason, (0.0, 0.0))[side] - prev.get(reason, (0.0, 0.0))[side]
			return v / 50.0
		city, trade = d('CityYield', 0), d('TradeRoute', 0)
		maint, upkeep = d('Maintenance', 1), d('Upkeep', 1)
		other = sum(d(r, 1) for r in PUBLIC_OUT if r not in ('Maintenance', 'Upkeep'))
		pub = city + trade - maint - upkeep - other
		pub_new = city * a.city + trade * a.trade - maint - upkeep - other
		pin = sum(d(r, 0) for r in PERSONAL_IN)
		cum_now += pub * 50; cum_new += pub_new * 50
		print('%4d-%-4d | %5.0f %5.0f | %6.0f %6.0f %6.0f | %8.0f -> %6.0f | %8.1f -> %6.1f' % (t - 50, t, city, trade, maint, upkeep, other, pub, pub_new, pin, pin * a.wage))
		prev = cur
	print('public (treasuries + cities) over the run: now %+.0f, scaled %+.0f' % (cum_now, cum_new))
	last = by[turns[-1]]
	pin_total = sum(last.get(r, (0.0, 0.0))[0] for r in PERSONAL_IN)
	print('personal income over the run: now %.0f, scaled %.0f' % (pin_total, pin_total * a.wage))


if __name__ == '__main__':
	main()
