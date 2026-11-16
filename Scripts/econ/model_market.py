# -*- coding: utf-8 -*-
"""
资源供需交易模型（数值统一调，用户 11-16 第 67 / 70 问甲、第 71 问乙；方案在条件链草稿五.13）。
先只管理性之叶（6 档 × 合哪条途径）——叶子是天使、准神那条链与「买卖循环」的主角；装备、奇珍、战略资源、金币留了位置，第二版再补。

    py -3 Scripts/econ/model_market.py Saved/tools/sim/sim_aqp_s20261112.log                 校准表：每国每档 源 / 汇 / 买 / 周转、守恒
    py -3 Scripts/econ/model_market.py <日志> --fixes                                        收买卖循环的几种改法（M5）
    py -3 Scripts/econ/model_market.py <日志> --set s_buy=0.3 --set tau=2                     改假设

一年一步、按国：源（造出）→ 挂单（城库整库挂，扣掉留件）→ 买单（晋升卡叶子的人按阶）→ 吃掉（晋升、容纳、打造）→ 没用上的寄卖回集市（循环那条边）。
只用 aqp 已有的诊断（第 71 问乙：不加计数），分不清的地方做成参数（PARAMS，「缺数据」的都标了）：

  s_buy     晋升吃掉的叶子里有几成是本人在集市买的（其余是王从首都库赐的）。缺数据：日志只有总的「晋升吃」和总的「买」
  conf      循环里有几成是「有信心但还升不了」的人买的（第 64 问后只剩这类与升得了的人能买）。缺数据
  tau       买来的一件没用上、寄卖回去之前在身上放几年（寄卖每回合查一次，信心一回合一变）。缺数据，取 1 年
  wait      买来的一件到真正吃掉，平均等几年（神性、侍奉、名额）。缺数据，取 20 年
  list      全世界某一档的存量里挂在集市上、别国买得到的比例（扣掉给晋升、容纳留的与首都留的合途径完美、神话）。缺数据，取 0.5
  fit       某一档的叶子合某条途径的比例（种类表首项属性对上本途径主属性）：从数据表算，三条大途径都约 0.47

周转（照 EVE 月度经济报告的 velocity）：买 ÷ 吃。没有循环时 ≤ 1 / s_buy；多出来的就是同一件被来回买卖。
"""
import re
import sys
from collections import defaultdict

TIERS = ['普通', '优秀', '无暇', '完美', '传说', '神话']
RANK_TIER = {'Mortal>Believer': 0, 'Believer>Priest': 1, 'Priest>Bishop': 2, 'Bishop>Angel': 3}   # 晋升表那一阶要的品级（SequencePromotion.csv）
BIG = ('瓦卢西亚', '卡尔克萨', '福马尔哈特', '伊哈·恩斯雷', '拉莱耶', '波瑞亚')
PATH_OF = {'瓦卢西亚': 'Path.Scale', '卡尔克萨': 'Path.Yellow', '福马尔哈特': 'Path.Ember', '伊哈·恩斯雷': 'Path.Deep', '拉莱耶': 'Path.Slumber', '波瑞亚': 'Path.Wind'}
PARAMS = dict(s_buy=0.5, conf=0.5, tau=1.0, wait=20.0, list=0.5)


def fit_fraction(root='.'):
	"""每条途径：叶子种类里首项属性对上本途径主属性的比例（Content/XW/Data/AppeasementKinds.csv × Pathways.csv）"""
	first, hdr = {}, None
	for line in open(root + '/Content/XW/Data/AppeasementKinds.csv', encoding='utf-8-sig'):
		if line.startswith('#'):
			continue
		p = line.rstrip('\n').split(',')
		if p[0] == 'Id':
			hdr = p
			continue
		if hdr and 'Attributes' in hdr and len(p) > hdr.index('Attributes'):
			a = p[hdr.index('Attributes')].split('|')[0].strip()
			if a:
				first[p[0]] = a
	out = {}
	for line in open(root + '/Content/XW/Data/Pathways.csv', encoding='utf-8-sig'):
		if line.startswith('#') or line.startswith('Id'):
			continue
		p = line.split(',')
		shares = dict(zip(['Strength', 'Endurance', 'Intelligence', 'Agility'], map(float, p[1:5])))
		prim = sorted(shares, key=lambda k: -shares[k])[:int(p[5])]
		out[p[0]] = sum(1 for v in first.values() if v in prim) / max(1, len(first))
	return out


def six(s):
	return [int(x) for x in s.split('/')]


def read(path):
	"""一局日志：[XW.Chain]（每国每 50 年叶子的来去、首都合途径的存量、各阶人数）、[XW.Econ]（全世界按档的存量、各阶卡叶子的人数）、[XW.Market]（寄卖件数）"""
	D = dict(flow=defaultdict(dict), capfit=defaultdict(dict), ranks=defaultdict(dict), world={}, stuck=defaultdict(lambda: defaultdict(dict)), consigned=defaultdict(dict))
	for line in open(path, encoding='utf-8', errors='replace'):
		m = re.search(r'\[XW\.Chain\] turn (\d+) (\S+) \| .*?bishops (\d+) angels (\d+) quasi (\d+) .*capital fitting leaves by tier (\S+) \| leaves made (\S+), eaten promote (\S+) contain (\S+) craft (\S+) other (\S+), bought own (\S+) foreign (\S+)', line)
		if m:
			t, civ = int(m.group(1)), m.group(2)
			D['ranks'][civ][t] = (int(m.group(3)), int(m.group(4)), int(m.group(5)))
			D['capfit'][civ][t] = six(m.group(6))
			D['flow'][civ][t] = dict(made=six(m.group(7)), promote=six(m.group(8)), contain=six(m.group(9)), craft=six(m.group(10)), other=six(m.group(11)), own=six(m.group(12)), foreign=six(m.group(13)))
			continue
		m = re.search(r'\[XW\.Econ\] turn (\d+) appeasements by tier 0\.\.5: (\d+) (\d+) (\d+) (\d+) (\d+) (\d+)', line)
		if m:
			D['world'][int(m.group(1))] = [int(m.group(i)) for i in range(2, 8)]
			continue
		m = re.search(r'\[XW\.Econ\] turn (\d+) (\S+) promotion: (.*)', line)
		if m:
			for k, v in re.findall(r'(\w+>\w+) 理性之叶件数不符 (\d+)', m.group(3)):
				D['stuck'][m.group(2)][int(m.group(1))][k] = int(v)
			continue
		m = re.search(r'\[XW\.Market\] turn (\d+) (\S+) consigned appeasements \(common fine higher\): capital (\d+) (\d+) (\d+) \| other cities (\d+) (\d+) (\d+)', line)
		if m:
			D['consigned'][m.group(2)][int(m.group(1))] = [int(m.group(i)) + int(m.group(i + 3)) for i in range(3, 6)]
	return D


def calibrate(D, P):
	"""每国每档：整局的 源 M、吃 E（晋升 / 容纳 / 打造 / 别的）、买 B；循环比例 r = 1 − s_buy × 晋升吃 ÷ 买；一件平均绕几圈 = r ÷ (1 − r)"""
	out = {}
	for civ, series in D['flow'].items():
		last = series[max(series)]
		rows = []
		for k in range(6):
			M = last['made'][k]
			Ep, Ec, Ek, Eo = last['promote'][k], last['contain'][k], last['craft'][k], last['other'][k]
			B = last['own'][k] + last['foreign'][k]
			E = Ep + Ec + Ek + Eo
			r = max(0.0, 1.0 - P['s_buy'] * Ep / B) if B else 0.0
			loops = r / (1 - r) if r < 1 else float('inf')
			rows.append(dict(tier=k, M=M, E=E, Ep=Ep, B=B, foreign=last['foreign'][k], r=r, loops=loops, turnover=(B / E) if E else None))
		out[civ] = rows
	return out


def buyers(D, civ):
	"""买家按阶：整局各阶「卡在叶子」的人·年（[XW.Econ] promotion 每 50 年一格）。哪一阶在买哪一档分不清（高档能顶低档），只给人数"""
	tot = defaultdict(int)
	for t, row in D['stuck'].get(civ, {}).items():
		for k, v in row.items():
			tot[k] += v * 50
	return dict(tot)


def availability(D, civ, t, tier, P, fit):
	"""某国某年某档合本途径、拿得到的件数（给 model_chain 当叶子那一关）：首都合途径的（实测）+ 全世界那一档存量 × 挂出来的比例 × 合途径的比例。
	完美、神话任何一国都能买（第 58 问乙），所以不再乘「够得着的集市」"""
	def step(series, t):
		ks = [k for k in series if k <= t]
		return series[max(ks)] if ks else None
	cap = step(D['capfit'].get(civ, {}), t)
	world = step(D['world'], t)
	have = (cap[tier] if cap else 0)
	market = (world[tier] if world else 0) * P['list'] * fit.get(PATH_OF.get(civ), 0.47)
	return have + market


def fixes(cal, P, horizon=600):
	"""收买卖循环的几种改法（M5）：每国每档每年的买次数、循环绕的圈、多出来的买卖；只管叶子，晋升吃掉的数当作不变（够用就不改晋升年份）"""
	out = []
	for name, fn in [
		('现在', lambda r, row: r),
		('买来的 3 年内不寄卖', lambda r, row: hold(r, 3, P)),
		('买来的 10 年内不寄卖', lambda r, row: hold(r, 10, P)),
		('只给带上叶子就升得了的人买（不看信心）', lambda r, row: r * (1 - P['conf'])),
		('没用上的交回首都库、不寄卖（合本途径的完美 / 神话首都留着；低档照挂）', lambda r, row: r * (0.0 if row['tier'] >= 3 else 0.6)),
		('个人不买叶子，全由王赐 / 王替升得了的人买（同第 61 问）', lambda r, row: 0.0),
	]:
		tot_buy, tot_extra, tied = 0, 0, {}
		years = None
		for civ, rows in cal.items():
			for row in rows:
				if not row['B']:
					continue
				r = fn(row['r'], row)
				need = P['s_buy'] * row['Ep']
				B = need / (1 - r) if r < 1 else row['B']
				tot_buy += B
				tot_extra += B - need
				# 压在用不上的人手里、不在集市上的件数（只算完美、神话：天使、准神要的）：每年绕回来的件数 × 在手上多放的年数
				if row['tier'] in (3, 5) and civ in ('瓦卢西亚', '卡尔克萨', '福马尔哈特'):
					# 绕圈的那些件是升不了的人买的：现在每件在手上放 tau 年就挂回去；「N 年内不寄卖」就在他手上压 N 年；别的改法这些人买不到或交回首都库（首都留着合途径的），不压在人手里
					hold_years = {'现在': P['tau'], '买来的 3 年内不寄卖': 3, '买来的 10 年内不寄卖': 10}.get(name, 0.0)
					loop_per_year = max(0.0, (row['B'] - need)) / horizon   # 实测每年绕回来的件数
					tied[(civ[:2], TIERS[row['tier']])] = round(loop_per_year * hold_years, 1)
		out.append((name, tot_buy, tot_extra, tied))
	return out


def hold(r, years, P):
	"""买来的 N 年内不寄卖：一件要么 N 年内用上（不再绕），要么 N 年后还没用上才寄卖。用上的概率按「平均等 wait 年」的指数分布；N 年内一件最多绕一圈"""
	import math
	used = 1 - math.exp(-years / P['wait'])
	per_year = r * (1 - used) * min(1.0, P['tau'] / years)
	return per_year


def main(argv):
	sys.stdout.reconfigure(encoding='utf-8')
	P = dict(PARAMS)
	for i, a in enumerate(argv):
		if a == '--set':
			k, v = argv[i + 1].split('=')
			P[k] = float(v)
	log = [a for a in argv if a.endswith('.log')][0]
	D = read(log)
	fit = fit_fraction()
	print('assumptions (缺数据的都在这里):', P)
	print('fit fraction (path):', {k: round(v, 2) for k, v in fit.items() if k in PATH_OF.values()})
	cal = calibrate(D, P)
	# 守恒：全世界每档 造出 − 吃掉 对存量的变化（存量是全世界的；各国的源、汇加起来）
	ts = sorted(D['world'])
	if ts:
		M = [sum(r[k]['M'] for r in cal.values()) for k in range(6)]
		E = [sum(r[k]['E'] for r in cal.values()) for k in range(6)]
		dS = [D['world'][ts[-1]][k] - D['world'][ts[0]][k] for k in range(6)]
		print('\nconservation (world, whole run): made − eaten vs stock change')
		for k in range(6):
			print('  %s  made %5d  eaten %5d  made−eaten %5d  stock change %5d  gap %5d' % (TIERS[k], M[k], E[k], M[k] - E[k], dS[k], M[k] - E[k] - dS[k]))
	print('\ncalibration (whole run): made / eaten (promote) / bought (foreign) / turnover bought÷eaten / loop share r / times an item goes round')
	for civ in BIG:
		if civ not in cal:
			continue
		print('== %s  buyers stuck on leaves, person-years: %s' % (civ, buyers(D, civ)))
		for row in cal[civ]:
			if row['B'] or row['E'] or row['M']:
				print('   %s  made %5d  eaten %5d (promote %5d)  bought %5d (foreign %4d)  turnover %5s  r %.2f  loops %5s' % (
					TIERS[row['tier']], row['M'], row['E'], row['Ep'], row['B'], row['foreign'],
					'%.1f' % row['turnover'] if row['turnover'] else '—', row['r'], '%.1f' % row['loops'] if row['loops'] != float('inf') else 'inf'))
	if '--fixes' in argv:
		print('\nfixes (whole run, all nations, all tiers): purchases / purchases beyond what promotions need')
		for name, b, extra, tied in fixes(cal, P):
			print('  %-60s %7.0f  %7.0f   held by people who cannot use them (perfect / mythic): %s' % (name, b, extra, ' '.join('%s%s %.0f' % (k[0], k[1], v) for k, v in sorted(tied.items()))))
	if '--avail' in argv:
		print('\navailability of path-fitting perfect / mythic leaves (for model_chain)')
		for civ in ('瓦卢西亚', '卡尔克萨', '福马尔哈特'):
			print('  %s  perfect %s | mythic %s' % (civ, ' '.join('%d:%.0f' % (t, availability(D, civ, t, 3, P, fit)) for t in range(100, 601, 100)),
				' '.join('%d:%.0f' % (t, availability(D, civ, t, 5, P, fit)) for t in range(100, 601, 100))))


if __name__ == '__main__':
	main(sys.argv[1:])
