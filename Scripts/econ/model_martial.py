# -*- coding: utf-8 -*-
"""
国策「开武学」接上骑士团馆 +1 岗（冗余审计第 139 问，C0-20：先模型）。读 chains.db 里一局的 [XW.Econ]（m_econ）与楼表、改良表、地形产出表。

    py -3 Scripts/econ/model.py --run aqt_s20261112 --martial
    py -3 Scripts/econ/model.py --run aqt_s20261112 --martial --share 0.5 --from-farm 1

模型（故意简单，差不多就进长跑）
    多出的那个岗：骑士团馆这一级的 WorkerYields（每人每年）。岗由自动派工补人：先吃饱再谈别的，
      余粮够才会把一个耕地的人挪进楼；挪走的那一格少了它的产出（--from-farm 1：按草原农田与平原农田的平均算；0：当作闲人补上）。
    哪些城有：楼表骑士团馆的 MinPop；诊断只有各国城数与人口，按「人口 ÷ 城数 ≥ MinPop 的国，它的城都算」估（偏多）。
    哪些国拿到：国策「开武学」有门槛、AI 不一定立；--share 是立了它的国占几成（默认 0.5）。
    报：各国每年多出 / 少掉的产出，占它这一年产出的百分之几；只报总量，不算练兵熟手多一个的后续（城防、出征）——那一层回长跑看。
"""
import csv
import io
import os
import re

ROOT = os.path.abspath(os.path.join(os.path.dirname(__file__), '..', '..'))
DATA = os.path.join(ROOT, 'Content', 'XW', 'Data')
YIELDS = ['Food', 'Production', 'Gold', 'Science', 'Culture', 'Divinity']


def _arg(argv, name, default):
	return argv[argv.index(name) + 1] if name in argv and argv.index(name) + 1 < len(argv) else default


def _rows(name):
	text = open(os.path.join(DATA, name), encoding='utf-8-sig').read()
	lines = [l for l in text.splitlines() if l and not l.startswith('#')]
	return list(csv.DictReader(io.StringIO('\n'.join(lines))))


def _parse_yields(s):
	out = {}
	for part in re.split(r'[·,]', s or ''):
		m = re.match(r'\s*(\w+)\s+([-\d.]+)', part)
		if m:
			out[m.group(1)] = out.get(m.group(1), 0.0) + float(m.group(2))
	return out


def _knights():
	for r in _rows('Buildings.csv'):
		if r['Id'] == 'KnightsHall':
			return _parse_yields(r['WorkerYields']), int(r['MinPop'] or 0), int(r['WorkerSlots'] or 0)
	raise SystemExit('Buildings.csv has no KnightsHall')


def _farm_tile():
	"""草原、平原农田一格的产出平均（地形 + 改良）"""
	terr = {}
	for r in _rows('TerrainYields.csv'):
		if r.get('Kind') == 'Terrain' or list(r.values())[0] == 'Terrain':
			vals = list(r.values())
			terr[vals[1]] = {'Food': float(vals[2] or 0), 'Production': float(vals[3] or 0), 'Gold': float(vals[4] or 0)}
	farm = {}
	for r in _rows('Improvements.csv'):
		if r['Id'] == 'Farm':
			farm = _parse_yields(list(r.values())[1])
	tiles = []
	for t in ('Grassland', 'Plains'):
		y = dict.fromkeys(YIELDS, 0.0)
		for k, v in terr.get(t, {}).items(): y[k] += v
		for k, v in farm.items(): y[k] = y.get(k, 0.0) + v
		tiles.append(y)
	return {k: sum(t[k] for t in tiles) / len(tiles) for k in YIELDS}


def martial_report(m, argv):
	share = float(_arg(argv, '--share', '0.5'))
	from_farm = _arg(argv, '--from-farm', '1') != '0'
	worker, min_pop, slots = _knights()
	tile = _farm_tile() if from_farm else dict.fromkeys(YIELDS, 0.0)
	delta = {k: worker.get(k, 0.0) - tile.get(k, 0.0) for k in YIELDS}
	print(f'骑士团馆：工作位 {slots} → {slots + 1}，MinPop {min_pop}；多一人在岗每年 ' + '、'.join(f'{k} {v:+g}' for k, v in worker.items()))
	print(f'挪走的耕地一格（{"草原 / 平原农田平均" if from_farm else "当作闲人，不扣"}）：' + '、'.join(f'{k} {tile[k]:g}' for k in YIELDS if tile[k]))
	print('每座城每年净变化：' + '、'.join(f'{k} {delta[k]:+g}' for k in YIELDS if delta[k]))
	print(f'立了「开武学」的国占 {share:.0%}（--share）；有骑士团馆的城 = 人口 ÷ 城数 ≥ {min_pop} 的国的全部城（偏多）\n')
	rows = {}
	for t, line in m.cur.execute('SELECT turn, line FROM m_econ WHERE run = ? ORDER BY turn', (m.run,)):
		q = re.match(r'(\S+): cities (\d+) \| people (\d+).*\| Food (\d+) Production (\d+) Gold (\d+) Science (\d+) Culture (\d+) Divinity (\d+)', line)
		if q:
			rows.setdefault(t, []).append((q.group(1), int(q.group(2)), int(q.group(3)), [int(q.group(i)) for i in range(4, 10)]))
	if not rows:
		print('这一局没有 [XW.Econ] 各国行'); return
	for t in sorted(rows):
		if t % 100: continue
		tot = [0] * 6
		gain = [0.0] * 6
		cities = 0
		for name, n, people, ys in rows[t]:
			tot = [a + b for a, b in zip(tot, ys)]
			if n > 0 and people / n >= min_pop:
				cities += n
				for i, k in enumerate(YIELDS): gain[i] += n * delta[k] * share
		pct = [f'{k} {g:+.0f}（{(g / s * 100 if s else 0):+.1f}%）' for k, g, s in zip(YIELDS, gain, tot) if abs(g) > 0.01]
		print(f'第 {t} 年：够格的城 {cities} 座；全世界每年 ' + ('、'.join(pct) if pct else '无变化'))
	print('\n结论读法：占比在 ±几个百分点以内 = 对资源链影响小，进长跑验；练兵熟手、城防这一层模型不算。')
