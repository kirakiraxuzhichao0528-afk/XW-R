# -*- coding: utf-8 -*-
"""
多种子长跑的汇总（数值统一调 T3，2026-11-12 用户定）：几局同样的长跑、不同的地图种子，每 50 年取几项读数，报中位数与最低 ~ 最高。

    py -3 Scripts/econ/seeds_summary.py <标签> <日志1> <日志2> ... [--out <md 路径>]

`Scripts/run_seeds.ps1` 跑完自动调用，写 `Saved/tools/sim/<标签>_summary.md`。只读日志，不改任何东西。

每 50 年（各局都有的年份）：
    era        世界时代（[XW.Econ] world 行；Ancient 0 / Classical 1 / Steam 2 / Gods 3）
    people     活人（world 行）
    cities     各国城数合计
    gold       各国国库金合计
    believer+  信徒及以上人数（各国 ranks 合计）；另列 priest+、bishop+
    pool       理性池余额（[XW.Reason]）
    gods       各神吸收的理性合计（[XW.Reason]）
    quasi      准神数（[XW.End]）
    top ms     [XW.Perf] 那一截最耗时一项的每回合毫秒（看有没有越跑越慢）
跑完：
    进古典 / 蒸汽 / 众神的年份（[XW.Era]，没进写 -）、理性守恒误差、跑到第几年、主角死了没有（game over）
"""
import os, re, statistics, sys

RANK_ORDER = ['Believer', 'Priest', 'Bishop', 'Angel', 'Archangel', 'QuasiGod']
ERA = {'Ancient': 0, 'Classical': 1, 'Steam': 2, 'Gods': 3}


def parse(path):
	t = {}   # turn -> dict
	final = {'era_in': {}, 'conservation': None, 'ran': None, 'gameover': None}
	perf_turn = None
	def at(turn):
		return t.setdefault(turn, {'cities': 0, 'gold': 0.0, 'believer+': 0, 'priest+': 0, 'bishop+': 0})
	for raw in open(path, encoding='utf-8', errors='replace'):
		i = raw.find('[XW.')
		if i < 0:
			continue
		line = raw[i:].rstrip('\r\n')
		m = re.match(r'\[XW\.Econ\] turn (\d+) world: people (\d+) .*\| era (\w+)', line)
		if m:
			d = at(int(m.group(1))); d['people'] = int(m.group(2)); d['era'] = ERA.get(m.group(3), -1)
			continue
		m = re.match(r'\[XW\.Econ\] turn (\d+) [^:|]+: cities (\d+) \| people .*\| treasury gold (-?[\d.]+) \| ranks: (.*)$', line)
		if m:
			d = at(int(m.group(1))); d['cities'] += int(m.group(2)); d['gold'] += float(m.group(3))
			ranks = dict((k, int(v)) for k, v in re.findall(r'(\w+) (\d+)', m.group(4)))
			for k, v in ranks.items():
				if k not in RANK_ORDER:
					continue
				r = RANK_ORDER.index(k)
				d['believer+'] += v
				if r >= 1: d['priest+'] += v
				if r >= 2: d['bishop+'] += v
			continue
		m = re.match(r'\[XW\.Reason\] turn (\d+) pool (\d+) .*\| gods (\d+)', line)
		if m:
			d = at(int(m.group(1))); d['pool'] = int(m.group(2)); d['gods'] = int(m.group(3))
			continue
		m = re.match(r'\[XW\.End\] turn (\d+) .*\| quasi-gods (\d+)', line)
		if m:
			at(int(m.group(1)))['quasi'] = int(m.group(2))
			continue
		m = re.match(r'\[XW\.Perf\] turn (\d+):', line)
		if m:
			perf_turn = int(m.group(1))
			continue
		m = re.match(r'\[XW\.Perf\]\s+([\d.]+) ms', line)
		if m and perf_turn is not None:
			d = at(perf_turn); d['top ms'] = max(d.get('top ms', 0.0), float(m.group(1)))
			continue
		m = re.match(r'\[XW\.Era\] (\w+) entered turn (-?\d+)', line)
		if m:
			final['era_in'][m.group(1)] = int(m.group(2))
			continue
		m = re.match(r'\[XW\.Sim\] (?:Reason conservation holds|REASON CONSERVATION BROKEN): error ([\d.]+)', line)
		if m:
			final['conservation'] = float(m.group(1)); continue
		m = re.match(r'\[XW\.Sim\] Ran (\d+) turns', line)
		if m:
			final['ran'] = int(m.group(1)); continue
		m = re.match(r'\[XW\.Sim\] Turn (\d+): the protagonist died', line)
		if m:
			final['gameover'] = int(m.group(1))
	return t, final


COLS = ['era', 'people', 'cities', 'gold', 'believer+', 'priest+', 'bishop+', 'pool', 'gods', 'quasi', 'top ms']


def fmt(v):
	if v is None:
		return '-'
	if isinstance(v, float) and not v.is_integer():
		return '%.1f' % v if abs(v) < 100 else '%.0f' % v
	return '%d' % v


def cell(values):
	vals = [v for v in values if v is not None]
	if not vals:
		return '-'
	med = statistics.median(vals)
	if len(vals) == 1 or min(vals) == max(vals):
		return fmt(med)
	return '%s (%s ~ %s)' % (fmt(med), fmt(min(vals)), fmt(max(vals)))


def main():
	args = sys.argv[1:]
	out = None
	if '--out' in args:
		k = args.index('--out'); out = args[k + 1]; del args[k:k + 2]
	if len(args) < 2:
		print(__doc__); sys.exit(1)
	tag, logs = args[0], args[1:]
	runs = []
	for p in logs:
		if os.path.exists(p):
			runs.append((os.path.basename(p), *parse(p)))
		else:
			print('missing log', p)
	lines = ['# 多种子汇总 %s' % tag, '',
		'%d 局：%s。格子写「中位数 (最低 ~ 最高)」。' % (len(runs), '、'.join(r[0] for r in runs)), '']
	turns = sorted(set.intersection(*[set(k for k in r[1] if k > 0 and k % 50 == 0) for r in runs])) if runs else []
	lines.append('| 年 | ' + ' | '.join(COLS) + ' |')
	lines.append('| --- |' + ' --- |' * len(COLS))
	for turn in turns:
		lines.append('| %d | ' % turn + ' | '.join(cell([r[1][turn].get(c) for r in runs]) for c in COLS) + ' |')
	lines += ['', '| 一局 | 进古典 | 进蒸汽 | 进众神 | 守恒误差 | 跑到 | 主角死 |', '| --- | --- | --- | --- | --- | --- | --- |']
	for name, _, f in runs:
		e = lambda k: str(f['era_in'][k]) if f['era_in'].get(k, -1) >= 0 else '-'
		lines.append('| %s | %s | %s | %s | %s | %s | %s |' % (name, e('Classical'), e('Steam'), e('Gods'),
			'-' if f['conservation'] is None else '%.4f' % f['conservation'], f['ran'] or '-', f['gameover'] or '-'))
	for k in ('Classical', 'Steam', 'Gods'):
		got = [f['era_in'][k] for _, _, f in runs if f['era_in'].get(k, -1) >= 0]
		lines.append('')
		lines.append('进%s：%d / %d 局进了%s' % ({'Classical': '古典', 'Steam': '蒸汽', 'Gods': '众神'}[k], len(got), len(runs),
			'，中位第 %s 年（%d ~ %d）' % (fmt(statistics.median(got)), min(got), max(got)) if got else ''))
	text = '\n'.join(lines) + '\n'
	if out:
		open(out, 'w', encoding='utf-8', newline='\n').write(text)
	sys.stdout.buffer.write(text.encode('utf-8'))


if __name__ == '__main__':
	main()
