# -*- coding: utf-8 -*-
"""
神谕过期率的模型（L9c 后续计划第 5 步，2026-10-30；C0-20：先用模型算个差不多的数，再进长跑）。

    py -3 Scripts/econ/model_oracle.py [--runs b50f,b50g,b50h,b50i,b50j,b50k] [--speed 1.4] [--delay 2] [--sight 2] [--loss 0.85]

读 chains.db 的 m_coverage（长跑汇总里每个模板「接下」「办成」的次数，文明座与神选的座合在一起），
几局合起来得每个模板现在的办成率；再按几种做法给每个模板换一个办成率（或把它从牌池里拿掉），报整体过期率。

要走路的几种（探索、远行、寻人、越界）按「派人到走到」估：
    距离按模板的取法在区间里均匀；走一格 1 / speed 回合；看得见目标格就算到（sight 格）；
    派人晚 delay 回合；寻人要走去再回首都（来回）；能在期限里走到的比例 × loss（路上被拦、隔着水、目标挪走）。
其余各种的「做了以后」的办成率是估计，依据写在 ASSUME 旁边。
"""
import io, os, sqlite3, sys

sys.stdout = io.TextIOWrapper(sys.stdout.buffer, encoding='utf-8')
ROOT = os.path.abspath(os.path.join(os.path.dirname(__file__), '..', '..'))
TURNS = {1: 12, 2: 18, 3: 24, 4: 36}   # Oracle.TierTurns1~4


def arg(name, default):
	return sys.argv[sys.argv.index(name) + 1] if name in sys.argv else default


SPEED = float(arg('--speed', 1.4))   # MaxMovement 2，平地 1、丘陵森林 2：平均一回合约 1.4 格
DELAY = float(arg('--delay', 2))     # 接下到「办神谕」敕令下出去
SIGHT = float(arg('--sight', 2))
LOSS = float(arg('--loss', 0.85))
RUNS = arg('--runs', 'b50f,b50g,b50h,b50i,b50j,b50k').split(',')


def walk_share(lo, hi, deadline, round_trip=False):
	"""距离在 [lo, hi] 均匀：走得到的比例"""
	n, ok = 0, 0
	for d in range(lo, hi + 1):
		dist = max(0, d - SIGHT) if not round_trip else 2 * d
		n += 1
		ok += 1 if DELAY + dist / SPEED <= deadline else 0
	return LOSS * ok / max(1, n)


def explore(tier, scale=1.0):   # Prepare: (5+4t)*S ~ (9+4t)*S 格
	return walk_share(round((5 + 4 * tier) * scale), round((9 + 4 * tier) * scale), TURNS[tier])


def tier_mix(lo, hi, f):
	"""档位按接的人的序列：b50k 信徒及以上约六成，大多凡人 / 信徒 → 模板最低两档各半"""
	tiers = [t for t in (lo, lo + 1) if t <= hi]
	return sum(f(t) for t in tiers) / len(tiers)


def load():
	db = sqlite3.connect(os.path.join(ROOT, 'Saved', 'econ', 'chains.db'))
	acc, ful = {}, {}
	for r in RUNS:
		for g, i, n in db.execute("select grp,item,count from m_coverage where run=? and grp in ('OracleAccepted','OracleFulfilled')", (r,)):
			d = acc if g == 'OracleAccepted' else ful
			d[i] = d.get(i, 0) + n
	return acc, ful


# 做法：模板 → 新办成率（None = 不变；'gate' = 发牌前判不过就不下这一种，见 GATE_KEEP）
EXPLORE_T = tier_mix(1, 3, explore)
FAR_NOW = tier_mix(2, 3, lambda t: explore(t, 2.0))
FAR_15 = tier_mix(2, 3, lambda t: explore(t, 1.5))
SEEK_T = tier_mix(2, 3, lambda t: walk_share(3, 12, TURNS[t], round_trip=True))   # 离首都最近的无归属的人：多在 3~12 格
TRANS_T = tier_mix(1, 3, lambda t: walk_share(6, 10 + 4 * (t - 1), TURNS[t]))     # 进 t 个别国国境：最近的边境 6~10 格，多一国远 4 格

ASSUME = {
	# 乙「办神谕」= 小队按种类去办（外派工作 / 规划网）
	'B': {
		'Main.Explore': EXPLORE_T,
		'Extra.Wind.FarJourney': FAR_NOW,
		'Main.Seek': SEEK_T,
		'Side.Transgression': TRANS_T,
		'Main.Preach': 0.85,      # 小队到目标城传教：SendPreach 的差事 16 回合内、本国城不用越界
		'Main.Expand': 0.70,      # 小队当建城的人去（SendFoundCity）：有空地时 18 回合走到建好；没空地的交给甲判
		'Side.Pain': 0.40,        # 小队刺杀目标（刺杀的规划网已有）：打一场小仗，目标多是别国的王，赢面约四成
		'Side.Despair': 0.30,     # 杀目标在乎的人：同上再打折
		'Side.Abandon': 0.75,     # 离间（SowDiscord 规划网已有，6 回合）
	},
	# 甲「发牌前判办不办得到」：判得过的才进三选一；判过了的办成率
	'A': {
		'Main.Cultivate': 0.60,   # 目标改成「只差安抚物 / 只差侍奉」的人，晋升挨个试（L9a-15）先给他
		'Extra.Torpor.Tribute': 0.90,   # 首都库有档位以上的物才下
		'Extra.Deep.TideRite': 0.80,    # 有关着的囚 / 倒下的敌人才下
		'Main.Diplomacy': 0.70,   # 目标国要认识满几年、关系在涨
		'Main.Expand': 0.70,      # 有空地才下（和乙合用时取乙）
	},
	# 戊「静守」期间王自己守规矩（不下宣战、营建，规划照排但不开工）
	'E': {'Extra.Torpor.Still': 0.90},
	# 丁 痛苦、绝望的目标改挑够得着的（本国或邻国、不是别国的王），「倒下」就算：小队的刺杀只要打赢一场小仗
	'D': {'Side.Pain': 0.65, 'Side.Despair': 0.50},
}
# 甲：打仗、关系网络那几种，判不过就不下（长跑里几乎一直判不过：400 回合宣战 2 次）
WAR = ['Side.Rage', 'Side.Slaughter', 'Side.Destruction', 'Fake.Strike', 'Main.Strike', 'Extra.Ember.Purify', 'Side.Madness']
NET = ['Side.Worship', 'Side.Dread']
GATE_KEEP = 0.10      # 判得过、还留在牌池里的份额（打仗时、关系快到线时）
GATE_RATE = 0.60      # 留下的那些的办成率

# 阶梯（用户 2026-10-30 定：按文明的实际状态出这一阶，先让宣战、再让打仗）：一阶一条神谕，各阶的份额 × 办成率
LADDER = {
	# 打仗那一族：宣战（没和目标打）→ 出战（在打、还没交过手）→ 原条件（交过手）；没有打得过的国时杀戮、狂怒走剿怪
	# 宣战：只挑打得过、不是盟友的国，持有时对它敌意 + EnmityOracleStrike、算宣战理由、进志向档（现在打击的做法推广），「办神谕」就是下宣战
	'war': [(0.55, 0.70), (0.20, 0.75), (0.10, 0.60), (0.15, 0.75)],
	# 彻查后（用户 b：打不过也照神的倾向下）：备战（打不过 → 实力比到线）30% · 宣战 35% · 出战 15% · 原条件 10% · 剿怪 10%
	'war2': [(0.30, 0.50), (0.35, 0.70), (0.15, 0.75), (0.10, 0.60), (0.10, 0.75)],
	# 被膜拜彻查后：赏赐只加感激、不加尊敬 → 一阶改「显赫」（建成神迹、攻下城、办成别的神谕，都给王加尊敬；神选是晋升、探索突破）
	'worship': [(0.70, 0.70), (0.30, 0.60)],
	# 恐惧彻查后：一阶「立威」只算处决、献祭、扣人质（都加恐惧；囚禁不加，贬斥不算）
	'dread': [(0.70, 0.85), (0.30, 0.60)],
	# 被膜拜 / 恐惧：施恩 / 立威（下 档位 道赏赐、恩宠、减免 / 处决、贬斥、囚禁）→ 原条件（离线不到 10 的人够数才出）
	'net': [(0.70, 0.85), (0.30, 0.60)],
	# 栽培：备件（他能用的两件凑到他手上或首都库）→ 升阶
	'cult': [(0.50, 0.75), (0.50, 0.65)],
}


# 计数类（要做到几个）：杀戮、狂怒、毁灭、打击、被膜拜、恐惧、传教、越界（阶梯里出战、施恩、立威也是计数）
COUNTED = ['Side.Slaughter', 'Side.Rage', 'Side.Destruction', 'Fake.Strike', 'Main.Strike', 'Extra.Ember.Purify', 'Side.Worship', 'Side.Dread', 'Main.Preach', 'Side.Transgression']
PARTIAL = 0.4   # 没办成的里约四成到期时做到了一半以上（猜的，诊断 O1 记进度几成后校）


def run(acc, ful, opts, decline_side=False):
	n_tot, n_ok = 0.0, 0.0
	rows = []
	for t, a in acc.items():
		if a == 0:
			continue
		r = ful.get(t, 0) / a
		share = 1.0
		for o in opts:
			if o in ASSUME and t in ASSUME[o]:
				r = ASSUME[o][t] if o in ('B', 'D') else max(r, ASSUME[o][t])
		if 'Q' in opts and t == 'Side.Obsession':
			r = 0.65   # 彻查：执念读的是现状，多半一接就成；改成要期限里新生出的执念，小队下美人计（规划网已有）
		if 'Q' in opts and t == 'Extra.Deep.TideRite':
			r = 0.75   # 彻查：规则兜底从不俘获（CaptureFallen 0 次）；一阶「备祭」（俘获、或有心甘情愿的信徒）→ 二阶献上
		if 'X' in opts and t.startswith('Fake.'):
			continue   # 假神谕不计进过期率（用户 2026-10-30 定）
		if 'S' in opts and t in WAR + NET + ['Main.Cultivate']:
			if 'Q' in opts:
				lad = LADDER['war2' if t in WAR else 'worship' if t == 'Side.Worship' else 'dread' if t == 'Side.Dread' else 'cult']
			else:
				lad = LADDER['war' if t in WAR else 'net' if t in NET else 'cult']
			share, r = 1.0, sum(a_ * b_ for a_, b_ in lad)
		elif 'A' in opts and t in WAR + NET:
			share, r = GATE_KEEP, GATE_RATE
		if 'G' in opts and 'B' in opts and t in ('Main.Explore', 'Extra.Wind.FarJourney', 'Main.Seek', 'Side.Transgression'):
			r = LOSS   # 庚：要走路的期限 = 档位期限与「走过去（寻人来回）所需 × 1.5」取大，走得到就只剩路上折损
		elif 'F' in opts and t == 'Extra.Wind.FarJourney':
			r = FAR_15 if 'B' in opts else r
		if decline_side and t.startswith(('Side.', 'Fake.')) and r < 0.3:
			share *= 0.3   # 丙：三条都判不过就不接（约七成不接）
		if 'P' in opts and t in COUNTED:
			r = r + (1 - r) * PARTIAL   # 辛：计数类到期做到一半以上算办成（普通评价）
		w = a * share
		n_tot += w
		n_ok += w * r
		rows.append((t, a, ful.get(t, 0) / a, share, r))
	# 拿掉的份额由别的模板顶上：整体比例只看留下的
	return 1 - n_ok / n_tot, rows


def main():
	acc, ful = load()
	print(f'几局：{",".join(RUNS)}；接下 {sum(acc.values())} 条（文明座 + 神选），办成 {sum(ful.values())}')
	print(f'走路估算：探索 {EXPLORE_T:.2f} · 远行（Scale 2）{FAR_NOW:.2f} · 远行（Scale 1.5）{FAR_15:.2f} · 寻人 {SEEK_T:.2f} · 越界 {TRANS_T:.2f}'
		f'（速度 {SPEED}、派人晚 {DELAY}、视野 {SIGHT}、路上折损 {LOSS}）')
	plans = [
		('现状', [], False),
		('乙 小队按种类去办', ['B'], False),
		('甲 发牌前判办不办得到', ['A'], False),
		('乙 + 甲', ['B', 'A'], False),
		('乙 + 甲 + 戊 静守守规矩', ['B', 'A', 'E'], False),
		('乙 + 甲 + 戊 + 远行 Scale 1.5', ['B', 'A', 'E', 'F'], False),
		('乙 + 甲 + 戊 + 远行 + 丙 支线不接', ['B', 'A', 'E', 'F'], True),
		('乙 + 甲 + 戊 + 远行 + 丁 痛苦绝望挑够得着的', ['B', 'A', 'E', 'F', 'D'], False),
		('乙 + 甲 + 戊 + 丁 + 庚 期限按路程', ['B', 'A', 'E', 'F', 'D', 'G'], False),
		('定的：乙 + 甲 + 戊 + 远行 + 丁 + 阶梯（打仗、被膜拜恐惧、栽培）+ 假神谕不计', ['B', 'A', 'E', 'F', 'D', 'S', 'X'], False),
		('定的 + 庚', ['B', 'A', 'E', 'F', 'D', 'S', 'X', 'G'], False),
		('彻查后：定的 + 庚 + 执念改看变化 + 被膜拜改显赫 + 打不过先备战 + 潮汐祭备祭', ['B', 'A', 'E', 'F', 'D', 'S', 'X', 'G', 'Q'], False),
		('彻查后 + 辛 计数类做到一半算办成', ['B', 'A', 'E', 'F', 'D', 'S', 'X', 'G', 'Q', 'P'], False),
		('丙 支线不接（单用）', [], True),
	]
	print()
	print('| 做法 | 过期率 | 办成率 |')
	print('| --- | --- | --- |')
	detail = None
	for name, opts, dec in plans:
		x, rows = run(acc, ful, opts, dec)
		print(f'| {name} | {x:.1%} | {1 - x:.1%} |')
		if name.startswith('彻查后'):
			detail = rows
	print()
	print('按模板（定的组合）：| 模板 | 接下 | 现在 | 留在牌池 | 做了以后 |')
	for t, a, now, share, r in sorted(detail, key=lambda x: -x[1]):
		print(f'| {t} | {a} | {now:.2f} | {share:.2f} | {r:.2f} |')


if __name__ == '__main__':
	main()
