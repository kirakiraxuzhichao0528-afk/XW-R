# -*- coding: utf-8 -*-
"""
神的专属区域的模型（Q-020，2026-11-01；C0-20）：典型选址下，专属区域比被替换的通用区域多产多少。

    py -3 Scripts/econ/model_district.py

不读长跑，只读表：DistrictAdjacency.csv（通用行 + Pathway 列的专属行）、Districts.csv（基础产出、专家产出）、
GodDistricts.csv（专家多产的、造价百分比、Effects 里的 Yield.*）。选址按三档（少 / 典型 / 多）摆邻格，向下取整同游戏。
只算看得见的产出；神味那一条（回补、注视、蛇毒……）不折算成产出，列在 Effects 里看。
"""
import csv, io, os

ROOT = os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
DATA = os.path.join(ROOT, 'Content', 'XW', 'Data')

def rows(name):
	text = open(os.path.join(DATA, name), encoding='utf-8-sig').read()
	lines = [l for l in text.splitlines() if l and not l.startswith('#')]
	return list(csv.DictReader(io.StringIO('\n'.join(lines))))

def yields(cell):
	out = {}
	for part in (cell or '').split('·'):
		part = part.strip()
		if part:
			k, v = part.split()
			out[k] = out.get(k, 0) + float(v)
	return out

# 三档选址：邻格里各种来源有几个（专属区域多出来的来源也在里面）
SITES = {
	'少':   {'AnyDistrict': 1, 'Mountain': 0, 'Woods': 1, 'Rainforest': 0, 'Water': 1, 'Marsh': 0, 'OpenPlains': 1, 'Reef': 0, 'NaturalWonder': 0, 'GovernmentPlazaDistrict': 0},
	'典型': {'AnyDistrict': 2, 'Mountain': 1, 'Woods': 2, 'Rainforest': 1, 'Water': 2, 'Marsh': 1, 'OpenPlains': 2, 'Reef': 0, 'NaturalWonder': 0, 'GovernmentPlazaDistrict': 0},
	'多':   {'AnyDistrict': 3, 'Mountain': 2, 'Woods': 3, 'Rainforest': 2, 'Water': 3, 'Marsh': 2, 'OpenPlains': 3, 'Reef': 1, 'NaturalWonder': 0, 'GovernmentPlazaDistrict': 1},
}
SPECIALISTS = 2   # 典型在岗专家数

def adjacency(rules, site, pathway):
	out = {}
	for r in rules:
		if r['Pathway'] and r['Pathway'] != pathway:
			continue
		n = site.get(r['Source'], 0)
		steps = n // int(r['PerCount'])
		if steps:
			out[r['Yield']] = out.get(r['Yield'], 0) + float(r['Amount']) * steps
	return out

def main():
	adj = rows('DistrictAdjacency.csv')
	for r in adj:
		r.setdefault('Pathway', '')
		r['Pathway'] = r['Pathway'] or ''
	districts = {r['Id']: r for r in rows('Districts.csv')}
	gods = rows('GodDistricts.csv')
	print('%-18s %-6s %-26s %-26s %s' % ('专属区域', '选址', '通用（基础+相邻+专家）', '专属', '倍数'))
	for g in gods:
		base_row = districts[g['Replaces']]
		rules = [r for r in adj if r['District'] == g['Replaces']]
		extra_spec = yields(g['SpecialistYields'])
		effect_yields = {}
		for e in (g['Effects'] or '').split(';'):
			e = e.strip()
			if e.startswith('Yield.') and '|' not in e:
				k, v = e.split()
				effect_yields[k[len('Yield.'):]] = effect_yields.get(k[len('Yield.'):], 0) + float(v)
		for site_name, site in SITES.items():
			def total(pathway, unique):
				t = {}
				for src in (yields(base_row['BaseYields']), adjacency(rules, site, pathway)):
					for k, v in src.items(): t[k] = t.get(k, 0) + v
				for k, v in yields(base_row['SpecialistYields']).items(): t[k] = t.get(k, 0) + v * SPECIALISTS
				if unique:
					for k, v in extra_spec.items(): t[k] = t.get(k, 0) + v * SPECIALISTS
					for k, v in effect_yields.items(): t[k] = t.get(k, 0) + v
				return t
			gen, uni = total('', False), total(g['Pathway'], True)
			gs, us = sum(gen.values()), sum(uni.values())
			fmt = lambda t: ' '.join('%s %g' % (k, v) for k, v in sorted(t.items()) if v)
			print('%-18s %-6s %-26s %-26s %.2f' % (g['Id'], site_name, fmt(gen), fmt(uni), us / gs if gs else 0))
		print('%-18s 造价 %g%%（60 → %g）；神味：%s' % ('', float(g['CostPct']), 60 * float(g['CostPct']) / 100, g['Effects']))

if __name__ == '__main__':
	main()
