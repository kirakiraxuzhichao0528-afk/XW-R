# -*- coding: utf-8 -*-
"""
主教这一关（L9c 神性与理性，C0-20：先模型、差不多了再长跑）。读 chains.db 里一局的 [XW.Econ]（各国的司祭人数、司祭 → 主教卡在哪）。

    py -3 Scripts/econ/model.py --run b50k --bishop                                  照这一局的数（应当 ≈ 0 个主教）
    py -3 Scripts/econ/model.py --run b50k --bishop --gaze serve:14 --gift 10        侍奉引来主神注视：在圣所的司祭 14 回合后被注视、注视后神每回合送 10 点上限
    py -3 Scripts/econ/model.py --run b50k --bishop --stored 100                     无暇一件凝固的理性 20 → 100
    py -3 Scripts/econ/model.py --run b50k --bishop --thr 600                        主教门槛 800 → 600
    py -3 Scripts/econ/model.py --run b50k --bishop --pick capacity                  司祭名额快满时先升理性容量够主教的信徒

模型（故意简单，差不多就进长跑）
    一个司祭升主教要四样都有（代码 XWSequence::CanPromote 的顺序：注视 → 安抚物 → 理性 → 神性 → 名额）：
      注视：被主信的神注视过（--gciv 「国名的一段=比例,…」按国给；--gshare 改 serve:k 里 k 回合内被注视的比例，默认 = 在岗的比例）。measured = 这一局第 400 回合每国司祭里过了注视那一关的比例；convert = 被任何一位神注视过就算（规则兜底帮他改信）；
            serve:k = 在圣所当专家的司祭（--fs + --fc）k 回合后被主神注视，其余照 measured
      理性：出生容量 + 已吃的凝固理性（普通 2 件 5、优秀 2 件 10 = 30；--tier-scale 各档一起乘）+ 这次 2 件无暇的凝固理性（--stored 每件）≥ 门槛（--thr）。出生分布照 PersonTemplates.json 的 Default
      神性：当上司祭时上限约 --c0（330），要凝到门槛；每回合 --base（祈祷 0.75 + 城的浓度约 0.3）、在圣所侍奉再 + 3、修行 + 6；被主神注视后神每回合另送 --gift
      安抚物：两件对得上途径的无暇，--app（拿得到的概率）、--wait（等几回合）
    司祭名额每条途径 27：这一局四国到第 300 回合就满了，之后只靠死了空出来（不算）；--pick capacity = 名额剩下的先给理性容量够主教的信徒（从攒够侍奉的信徒里挑）
    出几个主教：每 50 回合一批新司祭，逐批算到第 400 回合四样都齐的期望；世界 3 人进古典，按泊松算到第 400 回合进古典的概率
"""
import json, math, os, re

ROOT = os.path.abspath(os.path.join(os.path.dirname(__file__), '..', '..'))


def _arg(argv, name, default):
	vals = [argv[i + 1] for i, a in enumerate(argv) if a == name and i + 1 < len(argv)]
	if not vals:
		return default
	return vals[-1] if isinstance(default, str) else float(vals[-1])


def _phi(x):
	return 0.5 * (1.0 + math.erf(x / math.sqrt(2.0)))


def cap_share_at_least(x):
	"""出生理性容量 ≥ x 的比例（Default 模板：各档按权重；正态档按截断正态）"""
	with open(os.path.join(ROOT, 'Content', 'XW', 'Data', 'PersonTemplates.json'), encoding='utf-8-sig') as f:
		bands = next(t for t in json.load(f)['templates'] if t['id'] == 'Default')['reasonCapacity']
	total = sum(b['weight'] for b in bands)
	share = 0.0
	for b in bands:
		lo, hi = b['min'], b['max']
		if x <= lo:
			p = 1.0
		elif x >= hi:
			p = 0.0
		elif b['shape'] == 'Normal':
			c, d = b['center'], b['deviation']
			a, z = _phi((lo - c) / d), _phi((hi - c) / d)
			p = (z - _phi((x - c) / d)) / max(1e-9, z - a)
		else:
			p = (hi - x) / (hi - lo)
		share += b['weight'] / total * p
	return share


def _rows(m):
	"""每 50 回合每国：司祭人数、攒够侍奉的信徒；最后一回合每国司祭 → 主教卡在哪"""
	priests, served, blocks = {}, {}, {}
	for t, line in m.cur.execute('SELECT turn, line FROM m_econ WHERE run = ? ORDER BY turn', (m.run,)):
		q = re.match(r'(?:turn \d+ )?(.+?): cities \d+ \|.*ranks: (.*)$', line)   # 读进库的行没有「turn N」前缀
		if q:
			r = re.search(r'Priest (\d+)', q.group(2))
			priests.setdefault(q.group(1), {})[t] = int(r.group(1)) if r else 0
		q = re.match(r'(?:turn \d+ )?(.+?) appeasements where .*served 0/1-4/5-9/10\+: \d+ \d+ \d+ (\d+)', line)
		if q:
			served.setdefault(q.group(1), {})[t] = int(q.group(2))
		q = re.match(r'(?:turn \d+ )?(.+?) promotion: ', line)
		if q:
			b = {'gazed': 0, 'other': 0, 'none': 0, 'fruit': 0}
			for seg in line.split(' | ')[-1].split(', '):
				if not seg.startswith('Priest>Bishop '):
					continue
				n = int(seg.rsplit(' ', 1)[1])
				# 拒绝原因的文字 11 月改过（数值统一调第一组查出旧写法认不出，全算成「过了注视」）：新旧两种都认
				if '被别的神注视过' in seg or '曾被其他神注视' in seg:
					b['other'] += n
				elif '没有被主信的神注视过' in seg or '尚未被主信仰的神注视' in seg:
					b['none'] += n
				elif '还没结这一阶的果实' in seg:
					b['fruit'] += n   # 本国还没结主教果实，晋升仪式没开放（2.0 星位图）
				else:
					b['gazed'] += n   # 过了注视那一关、卡在后面（理性、神性、安抚物）
			blocks.setdefault(q.group(1), {})[t] = b
	return priests, served, blocks


def bishop_report(m, argv):
	thr = _arg(argv, '--thr', 800.0)
	scale = _arg(argv, '--tier-scale', 1.0)   # 各档凝固理性一起乘（普通 5 · 优秀 10 · 无暇 20 …）
	stored = _arg(argv, '--stored', 20.0 * scale)
	prior = 30.0 * scale   # 前两次晋升吃的：普通 2 件 + 优秀 2 件
	c0 = _arg(argv, '--c0', 330.0)
	base = _arg(argv, '--base', 1.05)
	fs = _arg(argv, '--fs', 0.3)
	fc = _arg(argv, '--fc', 0.0)
	gift = _arg(argv, '--gift', 0.0)
	app = _arg(argv, '--app', 0.6)
	wait = _arg(argv, '--wait', 10.0)
	gaze = _arg(argv, '--gaze', 'measured')
	pick = _arg(argv, '--pick', 'favor')
	quota = _arg(argv, '--quota', 27.0)
	end_turn = int(_arg(argv, '--end', 400.0))

	priests, served, blocks = _rows(m)
	need_birth = thr - prior - 2.0 * stored
	p_r = cap_share_at_least(need_birth)
	print('run %s: bishop threshold %g, flawless stored reason %g x2 -> birth capacity >= %g: %.1f%% of people' % (m.run, thr, stored, need_birth, 100 * p_r))
	print('divinity from %g: base %.2f/turn, serving %.0f%% (+3), cultivating %.0f%% (+6), own-god gift %g/turn; appeasements %.0f%% after %g turns; gaze %s; pick %s'
		% (c0, base, fs * 100, fc * 100, gift, app * 100, wait, gaze, pick))

	def div_turns(gazed_own):
		g = gift if gazed_own else 0.0
		need = max(0.0, thr - c0)
		return [(fs, need / (base + 3 + g)), (fc, need / (base + 6 + g)), (1 - fs - fc, need / (base + g))]

	print('\n%-14s %6s %6s %6s | %8s %8s | %8s' % ('civ', 'priest', 'gazeOK', 'other', 'g', 'hi-cap', 'bishops'))
	total = 0.0
	by_turn = {}
	for civ in sorted(priests):
		ts = sorted(priests[civ])
		if not ts or ts[-1] < end_turn:
			continue
		b = blocks.get(civ, {}).get(end_turn, {'gazed': 0, 'other': 0, 'none': 0})
		n_b = max(1, b['gazed'] + b['other'] + b['none'])
		g_meas = b['gazed'] / n_b
		g_conv = (b['gazed'] + b['other']) / n_b
		civ_e, hi_total = 0.0, 0.0
		prev_t, prev_n = 0, 0
		for t in ts:
			n = min(quota, priests[civ][t])
			new = max(0, n - prev_n)
			if new:
				if pick == 'capacity':   # 攒够侍奉的信徒里够主教的先升；已经挑走的不再数
					pool = served.get(civ, {}).get(t, 2 * new) + new
					hi = min(new, max(new * p_r, pool * p_r - hi_total))
				else:
					hi = new * p_r
				hi_total += hi
				mid = (prev_t + t) / 2.0
				left = end_turn - mid - wait   # 这一批平均还剩几回合
				if gaze.startswith('serve:'):
					k = float(gaze.split(':')[1])
					serve_share = _arg(argv, '--gshare', fs + fc)   # 求注视的司祭里 k 回合内被主神注视的比例
					for kv in _arg(argv, '--gciv', '').split(','):   # 按国覆盖：「国名的一段=比例」，各神的路强弱不同
						if '=' in kv and kv.split('=')[0] and kv.split('=')[0] in civ:
							serve_share = float(kv.split('=')[1])
					g_serve = serve_share if left >= k else 0.0
					p_g = g_meas + (1 - g_meas) * g_serve
					left_div = left
				elif gaze == 'convert':
					p_g, left_div = g_conv, left
				else:
					p_g, left_div = g_meas, left
				# 神性：照四种岗位各算凝到门槛要几回合（注视之后才有神送的那份）
				p_d = 0.0
				for share, need in div_turns(gift > 0):
					if share > 0 and need <= left_div:
						p_d += share
				e = hi * p_g * p_d * app
				civ_e += e
				by_turn[t] = by_turn.get(t, 0.0) + e
			prev_t, prev_n = t, n
		civ_e = min(civ_e, 9.0)
		total += civ_e
		print('%-14s %6d %6d %6d | %8.2f %8.2f | %8.2f' % (civ[:14], priests[civ][ts[-1]], b['gazed'], b['other'],
			(g_conv if gaze == 'convert' else g_meas), hi_total, civ_e))
	lam = total
	p3 = 1 - math.exp(-lam) * (1 + lam + lam * lam / 2)
	print('\nexpected bishops by turn %d: %.2f -> P(classical, >= 3 bishops) = %.0f%%' % (end_turn, total, 100 * p3))
	for line in ('  (by priest cohort: %s)' % ', '.join('t%d %.2f' % (t, by_turn[t]) for t in sorted(by_turn)),):
		print(line)
	for name, need in (('serving', div_turns(gift > 0)[0][1]), ('cultivating', div_turns(gift > 0)[1][1]), ('praying only', div_turns(gift > 0)[2][1])):
		print('  turns to condense %g -> %g while %s: %.0f' % (c0, thr, name, need))


# ---- 求注视的路（L9c 神性与理性第四、五轮）：只用现有来源，按频率模拟一个求注视的司祭几回合被本国主神注视到 80 ----
#   py -3 Scripts/econ/model.py --run b50k --routes [--p 名=值 ...]        改加的值或频率，如 --p own=1.3 --p kin_grief=40
#   用户定（第五轮）：基本上 30 回合左右被注视；代价大的（杀亲人）一次给得多、做得少，便宜的（出轨、砍伐森林、探索）一次给得少
#   频率都是猜的，回长跑验：每 P_<种类> 回合做成一次，第一次在那一回合

ROUTE_DEFAULTS = {
	'own': 1.4,          # 被本国主神注视的进度（基础 + 40%，第五轮按 30 回合调）
	'rate': 0.08,        # Gaze.Rate
	'madness': 30.0,     # Gaze.MadnessMoraleBelow
	'kin_grief': 40.0,   # 现有 DeathGrief：他是死者的亲人
	'kin_guilt': 30.0,   # 新加：杀了自己亲人的人悲痛 +
	'kin_despair': 60.0, # 新加：杀了自己亲人的人绝望 +
	'kin_kill': 30.0,    # 现有 Gaze.KinKill 40 → 30：杀近亲 杀戮再 + 、抛弃 +
	'kill': 10.0,        # 现有 Gaze.Kill
	'affair_grief': 10.0,# 现有 CheatedGuilt
	'dread_terror': 15.0,# 现有 Exploration.DreadTerror 10 × 可怕程度（平均 1.5）
	'forest': 22.0,      # 砍伐森林 毁灭 +（第十节定 20，第五轮按 30 回合调）
	'exec_fear': 25.0,   # ExecutedFear 10 → 25（旁边每人）
	'exec_witness': 5.0, # 处决时旁边几个人
	'divorce': 15.0,     # 现有 Gaze.Divorce
	'transgression': 100.0,
	'abroad': 0.6,       # 求注视的人在别国的时间
	'hatred': 60.0, 'worship': 20.0,
	'P_kinkill': 12, 'P_affair': 6, 'P_dread': 6, 'P_kill': 6, 'P_execute': 8, 'P_divorce': 12, 'P_forest': 4,
}
MOOD_DECAY = {'grief': 0.25, 'despair': 0.20, 'terror': 0.40, 'anger': 0.40, 'fear': 0.10}


def route_turns(kinds, desires, P, cap=120, line=80.0):
	mood = {k: 0.0 for k in MOOD_DECAY}
	gaze, kin_kills = 0.0, 0
	for t in range(1, cap + 1):
		if t % 2 == 0:   # 年头：淡忘
			gaze *= 0.8
			for k in mood:
				mood[k] *= 1.0 - MOOD_DECAY[k]
		ev = {}
		def add(d, a):
			ev[d] = ev.get(d, 0.0) + a
		for kind in kinds:
			if t % int(P['P_' + kind]) != 0:
				continue
			if kind == 'kinkill':   # 私下暗害自己的亲人：他也是「在乎死者的人」悲痛 +；新加愧疚两行；杀近亲 杀戮 kill + kin_kill、抛弃 kin_kill
				kin_kills += 1
				mood['grief'] = min(100.0, mood['grief'] + P['kin_grief'] + P['kin_guilt'])
				mood['despair'] = min(100.0, mood['despair'] + P['kin_despair'])
				add('Slaughter', P['kill'] + P['kin_kill'])
				add('Abandon', P['kin_kill'])
			elif kind == 'affair':
				mood['grief'] = min(100.0, mood['grief'] + P['affair_grief'])
			elif kind == 'dread':
				mood['terror'] = min(100.0, mood['terror'] + P['dread_terror'])
			elif kind == 'forest':
				add('Destruction', P['forest'])
			elif kind == 'execute':
				mood['fear'] = min(500.0, mood['fear'] + P['exec_witness'] * P['exec_fear'])
				add('Slaughter', P['kill'])
			elif kind == 'divorce':
				add('Abandon', P['divorce'])
			elif kind == 'kill':
				add('Slaughter', P['kill'])
		morale = 55.0 - 0.3 * mood['grief'] - 0.3 * mood['anger'] - 0.3 * mood['terror'] - 0.5 * mood['despair']
		mb = P['madness']
		read = {
			'Pain': mood['grief'], 'Despair': mood['despair'], 'Rage': mood['anger'],
			'Madness': max(0.0, min(100.0, (mb - morale) / mb * 100.0)),
			'Dread': min(100.0, mood['fear'] / 5.0), 'Obsession': P['hatred'], 'Worship': P['worship'],
			'Lust': 100.0, 'Transgression': P['transgression'] * P['abroad'],
		}
		for d, w in desires:
			gaze += read.get(d, 0.0) * w * P['rate'] * P['own'] + ev.get(d, 0.0) * w * P['own']
		if gaze >= line:
			return t, kin_kills
	return None, kin_kills


ROUTES = [   # 神、所爱（欲望, 权重）、求注视时去做的现有行动
	('撒托古亚', [('Pain', 1.0), ('Despair', 0.7)], ['kinkill', 'affair']),
	('克苏鲁', [('Madness', 1.0), ('Despair', 0.7)], ['kinkill', 'dread']),
	('伊格', [('Abandon', 1.0), ('Pain', 0.7)], ['kinkill', 'divorce', 'affair']),
	('克图格亚', [('Destruction', 1.0), ('Rage', 0.7)], ['forest']),
	('格赫罗斯', [('Dread', 1.0), ('Obsession', 0.7)], ['execute']),
	('伊塔库亚', [('Slaughter', 1.0), ('Transgression', 0.7)], ['kill', 'execute']),
	('哈斯塔', [('Obsession', 1.0), ('Worship', 0.7)], []),
	('达贡', [('Lust', 1.0), ('Slaughter', 0.7)], []),
	('犹格', [('Transgression', 1.0), ('Worship', 0.7)], []),
]


def route_params(argv):
	P = dict(ROUTE_DEFAULTS)
	for i, a in enumerate(argv):
		if a == '--p' and i + 1 < len(argv) and '=' in argv[i + 1]:
			k, v = argv[i + 1].split('=', 1)
			P[k] = float(v)
	return P


def routes_report(m, argv):
	P = route_params(argv)
	print(' '.join('%s=%g' % (k, v) for k, v in P.items()))
	for god, desires, kinds in ROUTES:
		t, kk = route_turns(kinds, desires, P)
		print('  %-6s %-28s -> %s%s' % (god, ', '.join(kinds) or '(state only)', ('%d turns' % t) if t else 'not in 120', (', kin killed %d' % kk) if 'kinkill' in kinds else ''))


# ---- 神看「他在关系网络里造成的变化」（L9c 神性与理性第七轮，2026-10-31 用户定方向）----
#   py -3 Scripts/econ/model.py --run b50k --relweights [--p lo=7 --p mid=17 --p hi=40]
#   一位神几种变化；每种的权重 = 这一笔该给的注视 ÷ 典型变化量（日常 lo、冒险 mid、夺命或献出重要的 hi）；
#   求注视的人照频率去做，变化量在典型值的 0.5 ~ 1.5 倍里随机，报到 80 的回合（中位与 10% ~ 90%）

REL_ROUTES = {   # 神: [(手段与变化, 每几回合一次, 典型变化量, 档)]
	'犹格·索托斯': [('送礼给外国人：外国人好感', 6, 10, 'lo'), ('救人、出使：外国人信任', 8, 25, 'mid'), ('别国的人靠他的安抚物晋升一阶', 16, 1, 'hi')],
	'克苏鲁': [('传教：别人对克苏鲁信仰度合计', 6, 200, 'lo'), ('处决：旁人恐惧合计', 8, 75, 'mid'), ('杀信哈斯塔的人：对头亲友仇恨合计', 16, 160, 'hi')],
	'哈斯塔': [('传教：别人对哈斯塔信仰度合计', 6, 200, 'lo'), ('晋升、立功：别人对他敬重合计', 8, 50, 'mid'), ('杀信克苏鲁的人：对头亲友仇恨合计', 16, 160, 'hi')],
	'达贡': [('结婚：配偶身份', 24, 1, 'mid'), ('生孩子：父母身份', 8, 1, 'mid'), ('杀人或献祭：亲友悲痛合计', 16, 160, 'hi')],
	'伊塔库亚': [('打倒外国人：外国人畏惧', 4, 5, 'lo4'), ('处决外国人：畏惧合计', 8, 125, 'mid'), ('杀越界的外国人：亲友悲痛合计', 16, 160, 'hi')],
	'克图格亚': [('打倒别人：被打倒的人愤怒', 4, 10, 'lo4'), ('献上时：旁人恐惧合计', 12, 100, 'mid'), ('焚烧献上：献进神的理性', 16, 40, 'hi')],   # 打仗时另有破坏改良：城里愤怒合计约 600
	'撒托古亚': [('侍奉：侍奉计数', 1, 1, 'serve'), ('主持献祭：他自己的绝望', 16, 10, 'mid'), ('献上供品：献进神的理性', 16, 40, 'hi')],
	'伊格': [('救同信者：感激', 8, 25, 'mid'), ('断掉配偶、恋人、朋友身份', 24, 1, 'mid'), ('复仇：亲友悲痛合计', 16, 160, 'hi')],
	'格赫罗斯': [('打倒别人：畏惧', 4, 5, 'lo4'), ('处决：畏惧与恐惧合计', 8, 200, 'mid'), ('私下暗害：亲友悲痛合计', 16, 160, 'hi')],
}


def relweights_report(m, argv):
	import random
	P = {'lo': 7.0, 'lo4': 4.0, 'mid': 17.0, 'hi': 40.0, 'serve': 2.0}
	for i, a in enumerate(argv):
		if a == '--p' and i + 1 < len(argv) and '=' in argv[i + 1]:
			k, v = argv[i + 1].split('=', 1)
			P[k] = float(v)

	def turns(acts, scale, cap=150):
		g = 0.0
		for t in range(1, cap + 1):
			if t % 2 == 0:
				g *= 0.8
			for _, period, _, tier in acts:
				if t % period == 0:
					g += P[tier] * scale()
			if g >= 80.0:
				return t
		return 999

	print('per occurrence gaze: ' + ' '.join('%s=%g' % kv for kv in P.items()))
	random.seed(1)
	for god, acts in REL_ROUTES.items():
		runs = sorted(turns(acts, lambda: random.uniform(0.5, 1.5)) for _ in range(300))
		print('%s: median %d, p10 %d, p90 %d' % (god, runs[150], runs[30], runs[270]))
		for name, period, typical, tier in acts:
			print('    %-28s every %2d turns, typical %5g -> weight %.3g' % (name, period, typical, P[tier] / typical))
