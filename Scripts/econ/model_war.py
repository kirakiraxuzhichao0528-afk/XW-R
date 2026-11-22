# -*- coding: utf-8 -*-
"""相遇与打仗的数值模型（第一版落地 L9c 第二组，Q-125、Q-128；C0-20）。

    py -3 Scripts/econ/model_war.py                     各做法对照（默认 400 回合、每种做法 200 局取平均）
    py -3 Scripts/econ/model_war.py --variant V3 --seeds 500 --set PWarYear=0.3
    py -3 Scripts/econ/model_war.py --calibrate         只跑现状，和 b50k 的态度、关系值、宣战对照
    py -3 Scripts/econ/model_war.py --variant L         定案（2026-10-30 用户定的九题）
    py -3 Scripts/econ/model_war.py --read Saved/tools/sim/sim_xxx.log   读长跑的诊断：认识、每场仗、厌战、逐对态度

照 b50k（80 × 52、6 国）的读数拼一个「国 → 国」的年度模拟，规则照代码抄：
    关系值 = 记账（商路会馆好感、交易、宣战、占城……每回合留 OpinionRetain）+ 现状（边境摩擦、在打仗、宿敌……）
    敌意 = 边境摩擦 + 0.5 × 王之间的仇 + 神谕要打击 − 关系值（AICourt.cpp GenerateApproach）
    态度 = 五种里取权最高的（Options.csv King.Approach 的底权 × 考量连乘，现任 × InertiaBonus）
    宣战 = 敌对 + 实力比 ≥ WarPowerRatio ÷ 进攻倾向 + 一条理由，每年有 PWarYear 的机会挑中这道敕令
拿不到逐对数据的几项（谁和谁有商路会馆、几对城挨着、王的性格）按 b50k 的汇总读数反推成分布，见 Model.pair()。
模型故意简单：只为比较几种做法的量级，最后回 400 回合验；长跑加了逐对诊断以后再校准。
"""
import math
import random
import sys

# --- b50k 读数（Saved/tools/sim/sim_b50k.log）----------------------------------
POP = [60, 280, 140, 284, 243, 112]          # 第 400 回合各国人数，实力的代理（实力 = 神性上限之和 + 每城 30）
MET_CURVE = {0: 0, 50: 0, 100: 4, 150: 8, 200: 12, 250: 12, 300: 16, 350: 18, 400: 18}   # 认识的有向对数
OPINION_MEAN = {100: 2, 150: -2, 200: 14, 250: 36, 300: 37, 350: 39, 400: 36}            # 认识的各对关系值平均
GODS = ['Torpor', 'Deep', 'Ember', 'Slumber', 'Wind', 'Yellow']   # 恩盖伊 撒托古亚 · 伊哈 达贡 · 福马尔哈特 克图格亚 · 拉莱耶 克苏鲁 · 波瑞亚 伊塔库亚 · 卡尔克萨 哈斯塔
FEUD = {frozenset(('Yellow', 'Slumber')), frozenset(('Ember', 'Torpor'))}                 # PantheonRelations.csv Near = 0
KIN = {frozenset(('Slumber', 'Deep')), frozenset(('Yellow', 'Wind'))}                      # Near = 1
DOCTRINE_LEAN = [0.2, 0, 0, 0, 0, 0]          # 恩盖伊国教 Metamorphosis +0.2，其余 Stargazing 0
POLITY_LEAN = 0.2                             # 六国都是 Polity.Feudal

TURNS_PER_YEAR = 4

BASE = {
	# 外交（Params.csv）
	'OpinionRetain': 0.97, 'OpinionAtWar': -20, 'BorderPerPair': -4, 'BorderMax': -20,
	'WarOnUs': -30, 'WarOnOthers': -6, 'CityTaken': -15, 'PeaceMade': 10, 'TruceTurns': 10,
	'GuildHallGoodwill': 5,                    # 会馆每年每条外国商路 +（BuildingPosts.cpp）
	# 规则兜底（AIRules.csv / Options.csv）
	'InertiaBonus': 1.3, 'WarPowerRatio': 1.3, 'AggressionWarReason': 1.3, 'ApproachWarBoost': 2.0,
	'WNeutral': 0.6, 'WFriendly': 1.4, 'WGuarded': 1.2, 'WHostile': 1.6, 'WAfraid': 1.0,
	'EnmityKingGrudge': 0.5, 'EnmityOracleStrike': 20,
	'PMilitary': 0.3,                          # 一年里方针有军事的国的比例（b50k King.Direction.Military 123 / 486）
	'POracleStrike': 0.05,                     # 一年里手上的神谕要打击这一国的机会
	'PWarYear': 0.5,                           # 宣战进了候选，一年里挑中的机会（敕令每回合按权抽，四回合）
	# 打多久、议和（Rules.cpp DecideDiplomacy；Params.csv 厌战几项）：宣战方厌战 = 本国的人悲痛 + 绝望的平均，到 WearyLine 提议和，对方不是宣战方就答应
	'W0': 15.0,                                # 平时的厌战底数（老死、病死的悲痛等；b50k 第 400 回合悲痛 1297 条平均 20.6、绝望 610 条平均 2.7，摊到约 1100 个活人估 10 ~ 25，没有直接读数）
	'WearyLine': 12.0, 'DeclareDespair': 10.0, 'PerTurn': 1.0,
	'DespairRetainTurn': 0.8 ** 0.25,          # 绝望每年回落 20%（RelationKinds.csv），一年 4 回合
	'WarGrief': 0.3,                           # 打仗时阵亡带来的悲痛，每回合摊到全国约多少（没有读数，粗估）
	'BaselineSubtract': 0,                     # 厌战只算这场仗带来的（减掉开战时的底数）
	'PeaceMinTurns': 0,                        # 开战后至少几回合才提议和
	'GuardTurns': 5, 'SiegeTurns': 4, 'SiegeRatio': 1.0,
	# 同盟（Pacts.csv / Params.csv Pacts 段）
	'AllianceOpinion': 40, 'AllyCallOpinion': 30, 'BetrayalOpinion': -30, 'PAllyYear': 0.15,
	# 做法开关
	'EnmityOpinionShare': 1.0,                 # 敌意里关系值算几成（Q-128 甲：0.5）
	'Compensate': 0,                           # 态度打分的考量连乘加补偿（IAUS，Dave Mark）
	'GodFeud': 0, 'GodKin': 0, 'GodOther': 0,  # 神谱宿怨 / 亲近 / 别的神，关系值现状
	'Rival': 0,                                # EU4 式宿敌国：每国至多 1 个
	'RivalOpinion': -20, 'RivalHostileBoost': 2.0, 'RivalWarRatio': 1.0, 'RivalPowerMin': 0.5, 'RivalPowerMax': 2.0,
	'Hearsay': 0, 'HearYears': 5,              # 听闻：我认识的国认识的国，过几年我也认识
	'BorderMeet': 0,                           # 领土挨着就认识（探到对方的领土格）
	'MeetAllTurn': 10 ** 9,                    # 到这一回合全都认识（试「开局就互相认识」用）
}

VARIANTS = {
	'V0': ('现状', {}),
	'V1': ('甲：Q-128 原三条（敌意里关系值算一半、边境摩擦每对 −6 最多 −30）', {'EnmityOpinionShare': 0.5, 'BorderPerPair': -6, 'BorderMax': -30}),
	'V2': ('乙：甲 + 态度打分加补偿 + 神谱宿怨 −15 / 别的神 −5 + 会馆好感 5 → 2',
		{'EnmityOpinionShare': 0.5, 'BorderPerPair': -6, 'BorderMax': -30, 'Compensate': 1, 'GodFeud': -15, 'GodOther': -5, 'GuildHallGoodwill': 2}),
	'V3': ('丙：EU4 式宿敌国（每国至多 1 个，实力 0.5 ~ 2 倍、挑挨得最近的）', {'Rival': 1}),
	'V4': ('丙 + 乙的神谱与会馆', {'Rival': 1, 'GodFeud': -15, 'GodOther': -5, 'GuildHallGoodwill': 2}),
	'V5': ('丙 + 乙 + 听闻 5 年 + 领土挨着就认识', {'Rival': 1, 'GodFeud': -15, 'GodOther': -5, 'GuildHallGoodwill': 2, 'Hearsay': 1, 'BorderMeet': 1}),
	'L': ('定案（2026-10-30 用户定）：甲 + 补偿 + 听闻 10 年 + 神谱宿怨 −15 + 开战至少 8 回合才议和 + 停战 20',
		{'EnmityOpinionShare': 0.5, 'BorderPerPair': -6, 'BorderMax': -30, 'Compensate': 1, 'Hearsay': 1, 'HearYears': 10, 'GodFeud': -15, 'PeaceMinTurns': 8, 'TruceTurns': 20}),
}


def clamp(x, a, b):
	return a if x < a else b if x > b else x


def interp(curve, t):
	ks = sorted(curve)
	for a, b in zip(ks, ks[1:]):
		if t <= b:
			return curve[a] + (curve[b] - curve[a]) * (t - a) / (b - a)
	return curve[ks[-1]]


def comp(vs, on):
	"""IAUS 补偿：n 项连乘时每项 v + (1 − v) × (1 − 1/n) × v，免得一项小就整体归零"""
	if not on or not vs:
		return vs
	m = 1.0 - 1.0 / len(vs)
	return [v + (1 - v) * m * v for v in vs]


class Sim:
	def __init__(self, p, seed):
		self.p = p
		self.r = random.Random(seed)
		r = self.r
		n = len(POP)
		self.n = n
		self.agg = []
		self.tend = []
		for c in range(n):
			t = {k: clamp(r.gauss(50, 15), 0, 100) for k in ('Bold', 'Veng', 'Amb', 'Rat', 'Comp', 'Warm')}
			self.tend.append(t)
			a = 1 + POLITY_LEAN + DOCTRINE_LEAN[c] + 0.3 * ((t['Bold'] - 50) + (t['Veng'] - 50) + (t['Amb'] - 50) - (t['Rat'] - 50) - (t['Comp'] - 50)) / 250
			self.agg.append(clamp(a, 0.5, 1.5))
		pairs = [(a, b) for a in range(n) for b in range(n) if a != b]
		und = [(a, b) for a in range(n) for b in range(n) if a < b]
		r.shuffle(und)
		# 认识的先后：照 b50k 的曲线，一对两个方向同一年认识
		self.meet_turn = {}
		order = und[:]
		for i, (a, b) in enumerate(order):
			k = 2 * (i + 1)
			t = next((tt for tt in sorted(MET_CURVE) if MET_CURVE[tt] >= k), None)
			if t is None:
				t = 10 ** 9   # 400 回合都没认识
			else:
				prev = max([tt for tt in MET_CURVE if tt < t] or [0])
				t = r.uniform(prev, t)
			self.meet_turn[(a, b)] = self.meet_turn[(b, a)] = t
		# 挨着：几对城相距 ≤ 6 格（只在两国疆域长到一定程度后）
		self.border = {}
		for a, b in und:
			bp = r.choice([1, 1, 2, 3]) if r.random() < 0.3 else 0
			self.border[(a, b)] = self.border[(b, a)] = bp
		# 有商路会馆的一对：照关系值平均反推（会馆好感长期 ≈ 每条 每年好感 ÷ (1 − 留存^4)）
		self.link_u = {}
		for a, b in und:
			u = r.random()
			self.link_u[(a, b)] = self.link_u[(b, a)] = u
		self.routes = {pr: r.choice([1, 1, 2, 2, 3]) for pr in pairs}
		self.grudge = {pr: (r.uniform(20, 70) if r.random() < 0.08 else 0.0) for pr in pairs}
		self.records = {pr: 0.0 for pr in pairs}          # 记账（会馆好感之外的：宣战、占城、议和）
		self.goodwill = {pr: 0.0 for pr in pairs}         # 会馆好感
		self.approach = {}
		self.war_until = {}
		self.truce_until = {}
		self.rival = {}
		self.wars = 0
		self.cities_taken = 0
		self.despair = {}
		self.allies = set()
		self.joins = self.betrayals = self.peaces = self.war_turns = 0
		self.durations = []
		self.pair_wars = {}

	def power(self, c):
		return POP[c]

	def known(self, a, b, turn):
		if turn >= self.meet_turn[(a, b)] or turn >= self.p['MeetAllTurn']:
			return True
		p = self.p
		if p['BorderMeet'] and self.border[(a, b)] > 0 and turn >= 150:   # 疆域挨着：第 150 回合起两国疆域基本长到边
			return True
		if p['Hearsay']:
			for c in range(self.n):
				if c in (a, b):
					continue
				t1, t2 = self.meet_turn[(a, c)], self.meet_turn[(c, b)]
				if max(t1, t2) + p['HearYears'] * TURNS_PER_YEAR <= turn:
					return True
		return False

	def linked(self, a, b, turn):
		# 某一刻有会馆商路的对数占认识的对数：把实测平均关系值拆成「连着的约 70、没连着的约 0」
		m = interp(OPINION_MEAN, turn)
		share = clamp((m + 3) / 73.0, 0.0, 1.0)
		return self.link_u[(a, b)] < share

	def god_term(self, a, b):
		p = self.p
		k = frozenset((GODS[a], GODS[b]))
		if k in FEUD:
			return p['GodFeud']
		if k in KIN:
			return p['GodKin']
		return p['GodOther']

	def opinion_parts(self, a, b, turn):
		"""a 对 b 的关系值：(总数, 边境摩擦那一项)"""
		p = self.p
		border = max(p['BorderMax'], p['BorderPerPair'] * self.border[(a, b)]) if turn >= 100 else 0.0
		cur = border + self.god_term(a, b)
		if self.at_war(a, b, turn):
			cur += p['OpinionAtWar']
		if self.rival.get(a) == b:
			cur += p['RivalOpinion']
		small = 3.0   # 代表团、商路条数那几点（实测没连着的各对平均约 0 ~ 5）
		total = self.records[(a, b)] + self.goodwill[(a, b)] + small + cur
		return clamp(total, -100, 100), border

	def at_war(self, a, b, turn):
		return self.war_until.get(frozenset((a, b)), -1) > turn

	def year(self, turn):
		p = self.p
		yr = p['OpinionRetain'] ** TURNS_PER_YEAR
		n = self.n
		# 记账回落、会馆好感
		for (a, b) in self.records:
			if not self.at_war(a, b, turn):
				self.records[(a, b)] *= yr
			self.goodwill[(a, b)] *= yr
			if self.known(a, b, turn) and self.linked(a, b, turn):
				# 会馆好感：base 下 5 × 条数，长期 ≈ 5 × 条数 ÷ 0.115；按 link_u 摊开到 40 ~ 100 的样子
				self.goodwill[(a, b)] = min(100.0, self.goodwill[(a, b)] + p['GuildHallGoodwill'] * self.routes[(a, b)] * (1.3 - self.link_u[(a, b)]))
		# 宿敌国（EU4）：年头每国挑一个
		if p['Rival']:
			for a in range(n):
				cur = self.rival.get(a)
				best, key = None, None
				for b in range(n):
					if b == a or not self.known(a, b, turn):
						continue
					ratio = self.power(a) / self.power(b)
					if not (p['RivalPowerMin'] <= ratio <= p['RivalPowerMax']):
						continue
					k = (self.border[(a, b)], -abs(math.log(ratio)))
					if key is None or k > key:
						best, key = b, k
				if cur is not None and cur == best:
					continue
				if cur is not None and best is not None and self.r.random() < 0.8:   # 换宿敌要 5 年（EU4）：粗算成每年 20% 换
					valid = self.known(a, cur, turn) and p['RivalPowerMin'] <= self.power(a) / self.power(cur) <= p['RivalPowerMax']
					if valid:
						continue
				if best is None:
					self.rival.pop(a, None)
				else:
					self.rival[a] = best
		# 态度与宣战
		for a in range(n):
			ta = self.tend[a]
			bold = 0.5 + ta['Bold'] / 200
			veng = 0.5 + ta['Veng'] / 200
			timid = 1 - ta['Bold'] / 200
			warm = 0.5 + ta['Warm'] / 200
			agg = self.agg[a]
			military = self.r.random() < p['PMilitary']
			for b in range(n):
				if b == a or not self.known(a, b, turn):
					continue
				op, border = self.opinion_parts(a, b, turn)
				oracle = self.r.random() < p['POracleStrike']
				g = self.grudge[(a, b)]
				enmity = -border + p['EnmityKingGrudge'] * g + (p['EnmityOracleStrike'] if oracle else 0) - p['EnmityOpinionShare'] * op
				dislike = clamp(enmity / 60.0, 0, 1)
				like = clamp(op / 60.0, 0, 1)
				ratio = self.power(a) / self.power(b)
				notweaker = clamp((ratio - 0.6) / 0.8, 0, 1)
				weaker = 1 - clamp((ratio - 0.3) / 0.5, 0, 1)
				war = self.at_war(a, b, turn)
				cand = {
					'Neutral': p['WNeutral'],
					'Friendly': p['WFriendly'] * math.prod(comp([like, warm], p['Compensate'])),
					'Guarded': p['WGuarded'] * max(0.0, 2 - agg) * math.prod(comp([dislike, timid], p['Compensate'])),
					'Hostile': p['WHostile'] * agg * math.prod(comp([dislike, notweaker, bold, veng], p['Compensate'])),
					'Afraid': p['WAfraid'] * math.prod(comp([weaker, timid], p['Compensate'])),
				}
				if war:
					cand['Hostile'] *= p['ApproachWarBoost']
					cand['Afraid'] *= p['ApproachWarBoost']
				if self.rival.get(a) == b:
					cand['Hostile'] *= p['RivalHostileBoost']
				curA = self.approach.get((a, b))
				if curA:
					cand[curA] *= p['InertiaBonus']
				pick = max(cand, key=lambda k: cand[k])
				self.approach[(a, b)] = pick
				if pick != 'Hostile' or war or self.truce_until.get(frozenset((a, b)), -1) > turn:
					continue
				rival = self.rival.get(a) == b
				need = (p['RivalWarRatio'] if rival else p['WarPowerRatio']) / agg
				if ratio < need:
					continue
				reason = military or g >= 50 or oracle or agg >= p['AggressionWarReason'] or rival
				if not reason or self.r.random() >= p['PWarYear']:
					continue
				self.declare(a, b, turn)

	def despair_now(self, c, turn):
		r = self.p['DespairRetainTurn']
		d, t0 = self.despair.get(c, (0.0, turn))
		return d * r ** max(0, turn - t0)

	def war_length(self, a, turn):
		"""a 宣战以后打几回合：a 的厌战（底数 + 这几场仗的绝望 + 阵亡带来的悲痛）到线，a 提议和，对方当回合答应（Rules.cpp DecideDiplomacy）"""
		p = self.p
		r = p['DespairRetainTurn']
		d = self.despair_now(a, turn) + p['DeclareDespair']
		base = p['W0'] * (1.0 - p['BaselineSubtract'])
		k = 0
		while True:
			k += 1
			d = d * r + p['PerTurn'] + p['WarGrief']
			if k >= p['PeaceMinTurns'] and base + d >= p['WearyLine']:
				break
			if k > 400:
				break
		self.despair[a] = (d, turn + k)
		return k + 1

	def start_war(self, x, y, start, end):
		key = frozenset((x, y))
		self.war_until[key] = end
		self.truce_until[key] = end + self.p['TruceTurns']
		self.peaces += 1
		self.war_turns += end - start

	def declare(self, a, b, turn):
		p = self.p
		start = turn + p['GuardTurns']   # 先下「戒备」满 5 回合（正式宣战）
		self.wars += 1
		self.pair_wars[frozenset((a, b))] = self.pair_wars.get(frozenset((a, b)), 0) + 1
		dur = self.war_length(a, start)
		end = start + dur
		self.start_war(a, b, start, end)
		self.durations.append(dur)
		self.records[(b, a)] = clamp(self.records[(b, a)] + p['WarOnUs'], -100, 100)
		for c in range(self.n):
			if c not in (a, b) and self.known(c, a, turn):
				self.records[(c, a)] = clamp(self.records[(c, a)] + p['WarOnOthers'], -100, 100)
		# 盟友（Pacts.cpp OnWarDeclared）：被宣战一方的盟友，对它关系值 ≥ AllyCallOpinion 就参战，不然背盟
		for c in range(self.n):
			if c in (a, b) or frozenset((c, b)) not in self.allies or frozenset((c, a)) in self.allies:
				continue
			if self.opinion_parts(c, b, turn)[0] >= p['AllyCallOpinion']:
				self.joins += 1
				self.start_war(c, a, start, end)   # 宣战方厌战过线时对每个交战国提议和，盟友不是宣战方、当场答应
			else:
				self.betrayals += 1
				self.allies.discard(frozenset((c, b)))
				self.records[(b, c)] = clamp(self.records[(b, c)] + p['BetrayalOpinion'], -100, 100)
		# 易手的城：打得过的一方，围城每 SiegeTurns 回合拿下一座（最多 3）
		strong, weak = (a, b) if self.power(a) >= self.power(b) else (b, a)
		taken = min(3, max(0, dur - p['SiegeTurns']) // max(1, int(p['SiegeTurns']))) if self.power(strong) >= self.power(weak) * p['SiegeRatio'] else 0
		self.cities_taken += taken
		self.records[(weak, strong)] = clamp(self.records[(weak, strong)] + p['CityTaken'] * taken, -100, 100)
		self.records[(a, b)] = clamp(self.records[(a, b)] + p['PeaceMade'], -100, 100)
		self.records[(b, a)] = clamp(self.records[(b, a)] + p['PeaceMade'], -100, 100)

	def alliances(self, turn):
		p = self.p
		for a in range(self.n):
			for b in range(a + 1, self.n):
				k = frozenset((a, b))
				if k in self.allies or not self.known(a, b, turn) or self.at_war(a, b, turn):
					continue
				if self.approach.get((a, b)) != 'Friendly' or self.approach.get((b, a)) != 'Friendly':
					continue
				if min(self.opinion_parts(a, b, turn)[0], self.opinion_parts(b, a, turn)[0]) < p['AllianceOpinion']:
					continue
				if self.r.random() < p['PAllyYear']:
					self.allies.add(k)

	def run(self, turns=400):
		snaps = {}
		for turn in range(TURNS_PER_YEAR, turns + 1, TURNS_PER_YEAR):
			self.year(turn)
			self.alliances(turn)
			if turn % 50 == 0:
				known = [(a, b) for a in range(self.n) for b in range(self.n) if a != b and self.known(a, b, turn)]
				ops = [self.opinion_parts(a, b, turn)[0] for a, b in known]
				counts = {}
				for k in known:
					counts[self.approach.get(k, '-')] = counts.get(self.approach.get(k, '-'), 0) + 1
				snaps[turn] = (len(known), sum(ops) / len(ops) if ops else 0.0, min(ops) if ops else 0.0, counts, self.wars)
		return snaps


def arg(name, default=None, many=False):
	out = []
	for i, a in enumerate(sys.argv):
		if a == name and i + 1 < len(sys.argv):
			out.append(sys.argv[i + 1])
	if many:
		return out
	return out[-1] if out else default


def read_log(path):
	"""长跑日志里相遇与打仗的诊断（[XW.Diplo] 与 [XW.Econ] 的 pair / weariness 行）：校准上面的模拟用"""
	import re
	met, wars, peaces, cities, joins = [], [], [], [], []
	pairs, weary = {}, {}
	for line in open(path, encoding='utf-8', errors='replace'):
		if '[XW.Diplo]' in line:
			q = re.search(r'turn (\d+) met (.+?) > (.+?) \((\w+)\)', line)
			if q: met.append((int(q.group(1)), q.group(2), q.group(3), q.group(4))); continue
			q = re.search(r'turn (\d+) war (.+?) > (.+?) \((\w+)\)', line)
			if q: wars.append((int(q.group(1)), q.group(2), q.group(3), q.group(4))); continue
			q = re.search(r'turn (\d+) peace (.+?) ~ (.+?) after (\d+) turns \| declared by (.+?) \| proposed by (.+?) \| weariness ([\d.]+) / ([\d.]+)', line)
			if q: peaces.append((int(q.group(1)), q.group(2), q.group(3), int(q.group(4)), q.group(5), q.group(6), float(q.group(7)), float(q.group(8)))); continue
			q = re.search(r'turn (\d+) city (.+?) < (.+)$', line.strip())
			if q: cities.append((int(q.group(1)), q.group(2), q.group(3))); continue
		elif 'joins the war against' in line:
			joins.append(re.split(r'\[XW(?:\.\w+)?\] ', line.strip(), maxsplit=1)[-1])
		elif '[XW.Econ]' in line and ' pair ' in line:
			q = re.search(r'turn (\d+) pair (.+?) > (.+?): opinion (-?\d+) .*\| (\w+) \| (\w+)$', line.strip())
			if q: pairs.setdefault(int(q.group(1)), []).append((q.group(2), q.group(3), int(q.group(4)), q.group(5), q.group(6), line.strip()))
		elif '[XW.Econ]' in line and ' weariness ' in line:
			q = re.search(r'turn (\d+) (.+?) weariness ([\d.]+) \(grief ([\d.]+), despair ([\d.]+)\)', line)
			if q: weary.setdefault(int(q.group(1)), []).append((q.group(2), float(q.group(3)), float(q.group(4)), float(q.group(5))))
	print('认识 %d 次（事由：%s）；第一次在第 %s 回合' % (len(met), ', '.join('%s %d' % (r, sum(1 for m in met if m[3] == r)) for r in sorted({m[3] for m in met})), met[0][0] if met else '-'))
	print('宣战 %d 次、议和 %d 次（含盟友那几对）、易手的城 %d 座、盟友参战 %d 次' % (len(wars), len(peaces), len(cities), len(joins)))
	for p in peaces:
		taken = sum(1 for c in cities if p[0] - p[3] <= c[0] <= p[0] and {c[1], c[2]} == {p[1], p[2]})
		print('  第 %d 回合 %s ~ %s：打了 %d 回合、%s 宣的、%s 提的和、易手 %d 座、厌战 %.1f / %.1f' % (p[0], p[1], p[2], p[3], p[4], p[5], taken, p[6], p[7]))
	for t in sorted(weary):
		print('  第 %d 回合厌战：%s' % (t, '  '.join('%s %.1f（悲痛 %.1f 绝望 %.1f）' % w for w in weary[t])))
	for t in sorted(pairs):
		c = {}
		for x in pairs[t]:
			c[x[3]] = c.get(x[3], 0) + 1
		print('  第 %d 回合 %d 对：%s；关系值平均 %.1f' % (t, len(pairs[t]), ' '.join('%s %d' % kv for kv in sorted(c.items())), sum(x[2] for x in pairs[t]) / len(pairs[t])))


def main():
	if arg('--read'):
		read_log(arg('--read'))
		return
	seeds = int(arg('--seeds', '200'))
	sets = {}
	for s in arg('--set', many=True):
		k, v = s.split('=', 1)
		sets[k] = float(v)
	only = arg('--variant')
	names = ['V0'] if '--calibrate' in sys.argv else ([only] if only else list(VARIANTS))
	for name in names:
		desc, over = VARIANTS[name]
		p = dict(BASE)
		p.update(over)
		p.update(sets)
		agg = {}
		wars, cities, wars0 = [], [], 0
		joins = betr = peaces = wturns = 0
		durs = []
		maxpair = []
		for s in range(seeds):
			sim = Sim(p, s)
			snaps = sim.run()
			wars.append(sim.wars)
			cities.append(sim.cities_taken)
			wars0 += sim.wars == 0
			joins += sim.joins; betr += sim.betrayals; peaces += sim.peaces; wturns += sim.war_turns
			durs += sim.durations
			maxpair.append(max(sim.pair_wars.values()) if sim.pair_wars else 0)
			for t, (k, avg, mn, counts, w) in snaps.items():
				a = agg.setdefault(t, [0, 0.0, 0.0, {}, 0])
				a[0] += k; a[1] += avg; a[2] += mn; a[4] += w
				for kk, v in counts.items():
					a[3][kk] = a[3].get(kk, 0) + v
		wars.sort()
		print('%s  %s' % (name, desc))
		print('  第 400 回合宣战：平均 %.1f 次（中位 %d，10%% ~ 90%%：%d ~ %d），一次没打的局 %.0f%%；易手的城平均 %.1f' % (
			sum(wars) / seeds, wars[seeds // 2], wars[seeds // 10], wars[seeds * 9 // 10], 100.0 * wars0 / seeds, sum(cities) / seeds))
		durs.sort()
		print('  一场仗打几回合：中位 %s（10%% ~ 90%%：%s ~ %s）；盟友参战 %.1f 次、背盟 %.1f 次、议和（含盟友那几对）%.1f 次；同一对国家打得最多的平均 %.1f 次' % (
			durs[len(durs) // 2] if durs else '-', durs[len(durs) // 10] if durs else '-', durs[len(durs) * 9 // 10] if durs else '-',
			joins / seeds, betr / seeds, peaces / seeds, sum(maxpair) / seeds))
		for t in sorted(agg):
			k, avg, mn, counts, w = agg[t]
			c = ' '.join('%s %.1f' % (kk, counts.get(kk, 0) / seeds) for kk in ('Neutral', 'Friendly', 'Guarded', 'Hostile', 'Afraid'))
			print('  第 %3d 回合  认识 %4.1f 对  关系值平均 %5.1f  最低平均 %6.1f  | %s | 累计宣战 %.1f' % (t, k / seeds, avg / seeds, mn / seeds, c, w / seeds))
		print()


if __name__ == '__main__':
	main()
