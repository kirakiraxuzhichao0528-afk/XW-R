# -*- coding: utf-8 -*-
"""
条件链通查（数值统一调，用户 11-16 第 59 问）：读一局长跑里的 [XW.Chain] / [XW.Econ] / [XW.Reason] / 规则兜底计数，按条件链逐环列实测。

    py -3 Scripts/econ/read_chain.py Saved/tools/sim/sim_aqo_s20261112.log

环（条件链草稿第一节）：A1 天使果实 · A2 主教 · A3 神迹 · A4 完美叶子 · A5 理性 · A6 神性 · A8 王挑人 ·
Q1 古神 · Q2 神挑天使 · Q3 准神果实 · Q5 神话叶子 · 蒸汽 / 众神 · 犹格的理性曲线
"""
import re
import sys
from collections import defaultdict, OrderedDict

BIG = ('瓦卢西亚', '卡尔克萨', '福马尔哈特', '伊哈·恩斯雷', '拉莱耶', '波瑞亚')
SIX = lambda s: [int(x) for x in s.split('/')]


def read(path):
	R = dict(fruit=defaultdict(dict), elder={}, chain=defaultdict(dict), econ=defaultdict(dict), pool={}, era={}, angels=defaultdict(list),
		quasi=[], bishops_first={}, counters={}, wonders_built=[], gift=[])
	year = 0
	for line in open(path, encoding='utf-8', errors='replace'):
		m = re.search(r'\[XW(?:\.\w+)?\] Year (\d+)', line)
		if m:
			year = int(m.group(1))
		m = re.search(r'\[XW\.Chain\] year (\d+) (\S+) fruit (\S+)', line)
		if m:
			R['fruit'][m.group(2)].setdefault(m.group(3), int(m.group(1)))
		m = re.search(r'\[XW\.Chain\] year (\d+) god (\S+) elder', line)
		if m:
			R['elder'].setdefault(m.group(2), int(m.group(1)))
		m = re.search(r'\[XW\.Chain\] turn (\d+) (\S+) \| (.*)', line)
		if m:
			R['chain'][m.group(2)][int(m.group(1))] = m.group(3)
		m = re.search(r'\[XW\.Econ\] turn (\d+) (\S+) promotion: (.*)', line)
		if m:
			R['econ'][m.group(2)][int(m.group(1))] = m.group(3)
		m = re.search(r'\[XW\.Reason\] turn (\d+) pool (\d+)', line)
		if m:
			R['pool'][int(m.group(1))] = int(m.group(2))
		m = re.search(r'\[XW\.Era\] (\w+) entered turn (-?\d+)', line)
		if m:
			R['era'][m.group(1)] = int(m.group(2))
		m = re.search(r'\[XW(?:\.\w+)?\] (\S+) promoted at (\S+) to 天使', line)
		if m:
			civ = next((c for c in BIG if m.group(2).startswith(c)), m.group(2))
			R['angels'][civ].append(year)
		m = re.search(r'\[XW(?:\.\w+)?\] (\S+) promoted at (\S+) to 主教', line)
		if m:
			civ = next((c for c in BIG if m.group(2).startswith(c)), m.group(2))
			R['bishops_first'].setdefault(civ, year)
		m = re.search(r'\[XW(?:\.\w+)?\] (\S+) contained the trait', line)
		if m:
			R['quasi'].append((year, m.group(1)))
		m = re.search(r'\[XW(?:\.\w+)?\] (\S+) built wonder (\S+) ', line)
		if m:
			R['wonders_built'].append((year, m.group(1), m.group(2)))
		m = re.search(r'Rule AI (\S+) angel wonder: (.*)', line)
		if m:
			R['counters'][m.group(1)] = m.group(2).strip()
		m = re.search(r'A mythic gift place falls near (\S+) for (\S+)', line)
		if m:
			R['gift'].append((year, m.group(1), m.group(2)))
	return R


def blockers(text, rank):
	"""[XW.Econ] promotion 那一行里某一阶卡在哪（计数）"""
	return dict((k.strip(), int(v)) for k, v in re.findall(rank + r' ([^,|]+?) (\d+)(?=,|$| \|)', text))


def main(argv):
	sys.stdout.reconfigure(encoding='utf-8')
	R = read(argv[0])
	print('eras:', R['era'])
	print('elder gods (year):', R['elder'])
	pool = R['pool']
	print('Yog pool by 50 years:', ' '.join('%d:%dk' % (t, pool[t] // 1000) for t in sorted(pool) if t % 50 == 0))
	print('quasi-gods:', R['quasi'])
	print('mythic gift places:', R['gift'])
	for civ in BIG:
		if civ not in R['chain'] and civ not in R['fruit']:
			continue
		print('\n==', civ)
		print('  fruits (year):', R['fruit'].get(civ, {}))
		print('  first bishop:', R['bishops_first'].get(civ), '| angels:', R['angels'].get(civ, []))
		print('  wonders built:', [(y, w) for y, c, w in R['wonders_built'] if c.startswith(civ)])
		for t in sorted(R['chain'].get(civ, {})):
			if t % 100 != 0 and t != max(R['chain'][civ]):
				continue
			x = R['chain'][civ][t]
			m = re.search(r'bishops (\d+) angels (\d+) quasi (\d+) \| wonders (.*?)\| chosen (.*?) \| capital fitting leaves by tier (\S+)', x)
			e = R['econ'].get(civ, {}).get(t, '')
			pb = blockers(e, 'Priest>Bishop')
			ba = blockers(e, 'Bishop>Angel')
			if m:
				print('  %d: bishops %s angels %s quasi %s | wonders %s| chosen %s | capital fit %s' % (t, m.group(1), m.group(2), m.group(3), m.group(4), m.group(5), m.group(6)))
			if pb or ba:
				print('       priest>bishop stuck %s | bishop>angel stuck %s' % (pb, ba))
		last = R['chain'].get(civ, {})
		if last:
			x = last[max(last)]
			m = re.search(r'leaves made (\S+), eaten promote (\S+) contain (\S+) craft (\S+) other (\S+), bought own (\S+) foreign (\S+)', x)
			if m:
				print('  leaves by tier 0..5 (whole run): made %s | eaten promote %s contain %s craft %s other %s | bought own %s foreign %s' % m.groups())
		print('  angel wonder counters:', R['counters'].get(civ, ''))


if __name__ == '__main__':
	main(sys.argv[1:])
