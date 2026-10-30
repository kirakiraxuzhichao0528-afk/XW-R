# -*- coding: utf-8 -*-
"""
晋升信心的模型（L9c 交回安抚物「对自己晋升有信心就留着」，2026-10-30 用户定看关系网络；C0-20：先用模型算个差不多的数，再进长跑）。

    py -3 Scripts/econ/model_confidence.py [--run b50d] [--turn 400] [--line 40] [--office 20] [--peer 15] [--rise 20] [--faith 10] [--joy-boost 23.5]

只有长跑的汇总（read_diag.py 读进 m_net：每种关系的条数、平均、≥ 40、≥ 60 的条数；身份的条数），没有逐人的数，
所以按「各项彼此独立」抽样估：每人
    信心 = 喜悦 − max(绝望, 恐惧)            （情绪：自我效能的第四个来源）
         + office  有职位 / 宠臣 / 近臣       （言语劝说：被王看重）
         + peer    朋友或师父里有人已高他一阶   （替代经验：身边的人升上去了）
         + rise    个人目标「往上爬」           （目标）
         + faith   个人目标「敬神」
    ≥ line 算有信心
报：有信心的比例，和只用其中一项的方案（乙：只看目标；丙：只看心境）比。参考：Bandura 自我效能四个来源（1977）。
"""
import io, os, random, sqlite3, sys

sys.stdout = io.TextIOWrapper(sys.stdout.buffer, encoding='utf-8')
ROOT = os.path.abspath(os.path.join(os.path.dirname(__file__), '..', '..'))
OFFICES = ['Counselor', 'Steward', 'Senator', 'Censor', 'Governs', 'Elder', 'Serves', 'Warlord', 'Aedile', 'Judge', 'Treasurer', 'Legate', 'Guard', 'Favorite', 'Intimate', 'FiefLord', 'Rules']


def arg(name, default):
	return sys.argv[sys.argv.index(name) + 1] if name in sys.argv else default


def sampler(row, people):
	"""一种数值关系：有这条的人里 ≥ 60、40~60、< 40 三段，各段内均匀；没有这条的人是 0"""
	if not row:
		return lambda r: 0.0
	n, avg, o40, o60 = row
	n = min(n, people)
	hi, mid = o60 / float(n), (o40 - o60) / float(n)
	lo = max(0.0, 1.0 - hi - mid)
	rest = max(0.0, (avg * n - o60 * 75 - (o40 - o60) * 50) / max(1.0, n - o40))   # 低段的平均，夹在 0~40
	rest = min(39.0, rest)
	has = n / float(people)
	def f(r):
		if r.random() > has:
			return 0.0
		x = r.random()
		if x < hi:
			return r.uniform(60, 100)
		if x < hi + mid:
			return r.uniform(40, 60)
		return r.uniform(0, 2 * rest) if rest < 20 else r.uniform(2 * rest - 40, 40)
	return f


def main():
	run, turn = arg('--run', 'b50d'), int(arg('--turn', '400'))
	line = float(arg('--line', '40'))
	w = {k: float(arg('--' + k, d)) for k, d in [('office', '20'), ('peer', '15'), ('rise', '20'), ('faith', '10')]}
	# 判信心的人不是普通市民（b50h 对模型时查出）：第一次判多在刚升上信徒后的第一个年头，升阶给喜悦 + 30（关系事件 PromotedJoy），喜悦每年回落 40%，
	# 升阶落在一年里哪一回合都可能，到年头平均还剩 30 × ∫₀¹ 0.6^t dt ≈ 23.5；--joy-boost 0 = 按全体市民
	boost = float(arg('--joy-boost', '0'))
	con = sqlite3.connect(os.path.join(ROOT, 'Saved', 'econ', 'chains.db'))
	val = {k: (n, a, o4, o6) for k, n, a, o4, o6 in con.execute("SELECT kind, n, avg, over40, over60 FROM m_net WHERE run = ? AND turn = ? AND type = 'value'", (run, turn))}
	lab = {k: n for k, n in con.execute("SELECT kind, n FROM m_net WHERE run = ? AND turn = ? AND type = 'label'", (run, turn))}
	people = lab.get('Citizen', 0) or 1
	gear = con.execute('SELECT people FROM m_gear WHERE run = ? AND turn = ?', (run, turn)).fetchone()
	ranked = None
	for t, in con.execute("SELECT count FROM m_coverage WHERE run = ? AND grp = 'PromotedTo'", (run,)):
		ranked = (ranked or 0) + t
	high_share = float(arg('--high', '0.17'))   # 信徒及以上占比（信徒过半会话报的 b50d 第 400 回合 17%）
	office_share = min(1.0, sum(lab.get(k, 0) for k in OFFICES) / float(people))
	links = (lab.get('Friend', 0) + lab.get('Mentor', 0) / 2.0) / float(people)   # 每人几个朋友、师父（朋友两边各一条）
	peer_share = 1.0 - (1.0 - high_share) ** links
	rise_share, faith_share = lab.get('AimRise', 0) / float(people), lab.get('AimFaith', 0) / float(people)
	joy, despair, terror = sampler(val.get('Joy'), people), sampler(val.get('Despair'), people), sampler(val.get('Terror'), people)
	print('run %s turn %d: citizens %d (people with gear line %s), promotions in run %s' % (run, turn, people, gear[0] if gear else '-', ranked))
	print('shares: office/favorite %.0f%%, a friend or mentor one rank up %.0f%%, aim rise %.0f%%, aim faith %.0f%%' % (office_share * 100, peer_share * 100, rise_share * 100, faith_share * 100))
	r = random.Random(7)
	N = 20000
	cnt = {'a': 0, 'b': 0, 'c': 0}
	dist = [0] * 6
	for _ in range(N):
		mood = min(100.0, joy(r) + boost) - max(despair(r), terror(r))
		office = r.random() < office_share
		peer = r.random() < peer_share
		aim = r.random()
		rise = aim < rise_share
		faith = rise_share <= aim < rise_share + faith_share
		score = mood + w['office'] * office + w['peer'] * peer + w['rise'] * rise + w['faith'] * faith
		cnt['a'] += score >= line
		cnt['b'] += rise or faith
		cnt['c'] += mood >= 40
		dist[min(5, max(0, int(score // 20) + 1))] += 1
	print('\nconfidence = joy - max(despair, terror) + %.0f office + %.0f peer + %.0f aim rise + %.0f aim faith; confident at >= %.0f' % (w['office'], w['peer'], w['rise'], w['faith'], line))
	print('score  <0 %.0f%% | 0-20 %.0f%% | 20-40 %.0f%% | 40-60 %.0f%% | 60-80 %.0f%% | 80+ %.0f%%' % tuple(d * 100.0 / N for d in dist))
	print('A (four sources, line %.0f): %.0f%% keep | B (aim rise or faith only): %.0f%% | C (joy >= 40 only, minus fear): %.0f%%' % (line, cnt['a'] * 100.0 / N, cnt['b'] * 100.0 / N, cnt['c'] * 100.0 / N))
	# 对实测（b50f 对模型时查出）：[XW.Trade] 的 confident / unsure 是「件 × 年」的开局累计——有信心的人卡着不升，每年年头都留、每年都记一次；
	# 没信心的挂出去一次就没了。按人算的比例 p 换成按件年算：p·Y ÷ (p·Y + 1 − p)，Y = 有信心的人平均卡几年
	pa = cnt['a'] / float(N)
	print('as item-years (each confident holder counted once a year while stuck, unsure ones once): ' + ', '.join('stuck %d yr %.0f%%' % (y, 100.0 * pa * y / (pa * y + 1 - pa)) for y in [1, 3, 5, 7, 10]))
	if 'm_confidence' in [r[0] for r in con.execute("SELECT name FROM sqlite_master WHERE type = 'table'")]:   # 按人的诊断（L9c 晋升信心，b50h 起）
		pc = con.execute('SELECT confident, unsure, ended, ended_years, open, open_years FROM m_confidence WHERE run = ? AND turn = ?', (run, turn)).fetchone()
		if pc and pc[0] + pc[1] > 0:
			print('measured per person: confident %d / unsure %d = %.0f%% (model %.0f%%); ended %d, %.1f years each; still holding %d' % (pc[0], pc[1], 100.0 * pc[0] / (pc[0] + pc[1]), 100.0 * pa, pc[2], pc[3] / max(1, pc[2]), pc[4]))
	row = con.execute('SELECT app_confident, app_unsure FROM m_trade WHERE run = ? AND turn = ?', (run, turn)).fetchone() if 'app_confident' in [r[1] for r in con.execute('PRAGMA table_info(m_trade)')] else None
	if row and row[0] is not None and (row[0] + row[1]) > 0:
		share = row[0] / float(row[0] + row[1])
		y = share * (1 - pa) / max(1e-6, (1 - share) * pa)
		print('measured confident / (confident + unsure) = %.1f%% -> matches if a confident holder stays stuck about %.1f years (or the holders are not like the average citizen)' % (share * 100, y))


if __name__ == '__main__':
	main()
