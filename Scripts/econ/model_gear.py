# -*- coding: utf-8 -*-
"""
装备适性的模型（L9c 装备适性、配装与术式搭配；C0-20：先用模型算个差不多的数，再进长跑）。

    py -3 Scripts/econ/model_gear.py [--th 1.45,1.15,0.95] [--god 0.25] [--run d400xxx]

读出生池 Saved/XW/Characters.json 的四维成长（力量、耐力、智力、敏捷）与装备表 Content/XW/Data/Equipment.csv 的属性标签，
按方案草稿 L9c-装备适性与术式搭配.md 的算法算每人对每类武器、每种甲的适性分与档（S / A / B / C）：
    分 = Σ 标签权重 × 这一维的成长 ÷ 他四维成长的平均（第一个标签 0.6、第二个 0.4；只有一个标签 1.0）
       + 装着的构筑术式每条 + skill（按术式类别对上的武器类别）+ 神赐术式 + god（主教时选，之后定型）
报：各类的档位分布、每人有几类 ≥ A、随手打一件合不合身（≥ A）的比例、照「最合身的那类打」的比例。
"""
import csv, io, json, os, sys

sys.stdout = io.TextIOWrapper(sys.stdout.buffer, encoding='utf-8')
ROOT = os.path.abspath(os.path.join(os.path.dirname(__file__), '..', '..'))
ATTR = ['Strength', 'Endurance', 'Intelligence', 'Agility']
# 武器类别（用户定：刀剑、长兵、弓弩、法器、盾）与甲（重、中、轻）对装备表的件
CLASSES = {
	'刀剑': ['Dagger'], '盾': ['SwordShield'], '长兵': ['Spear'], '弓弩': ['Bow'], '法器': ['ManaCrystal', 'Staff'],
	'重甲': ['HeavyArmor'], '中甲': ['LightArmor'], '轻甲': ['ClothArmor'],
}


def arg(name, default):
	return sys.argv[sys.argv.index(name) + 1] if name in sys.argv else default


def tags():
	out = {}
	for r in csv.reader(open(os.path.join(ROOT, 'Content', 'XW', 'Data', 'Equipment.csv'), encoding='utf-8-sig')):
		if not r or r[0].startswith('#') or r[0] == 'Id':
			continue
		out[r[0]] = [t.strip() for t in r[3].split('|') if t.strip()]
	return out


def class_weights(tg):
	w = {}
	for c, items in CLASSES.items():
		acc = [0.0] * 4
		for it in items:
			t = tg.get(it, [])
			ws = [1.0] if len(t) == 1 else [0.6, 0.4]
			for a, x in zip(t, ws):
				acc[ATTR.index(a)] += x / len(items)
		w[c] = acc
	return w


def grade(s, th):
	return 'S' if s >= th[0] else 'A' if s >= th[1] else 'B' if s >= th[2] else 'C'


def main():
	th = [float(x) for x in arg('--th', '1.45,1.15,0.95').split(',')]   # 落地的分数线（Params.csv Aptitude.GradeS / A / B）
	god = float(arg('--god', '0.25'))
	people = json.load(open(os.path.join(ROOT, 'Saved', 'XW', 'Characters.json'), encoding='utf-8-sig'))['characters']
	w = class_weights(tags())
	dist = {c: {'S': 0, 'A': 0, 'B': 0, 'C': 0} for c in CLASSES}
	good_counts = {}
	fit_random = fit_best = 0
	weapons = [c for c in CLASSES if '甲' not in c]
	armors = [c for c in CLASSES if '甲' in c]
	scores_all = []
	for p in people:
		g = p.get('attributeGrowth') or [1, 1, 1, 1]
		m = sum(g) / 4.0 or 1.0
		sc = {c: sum(wk * gk for wk, gk in zip(w[c], g)) / m for c in CLASSES}
		scores_all.append(sc)
		gr = {c: grade(sc[c], th) for c in CLASSES}
		for c in CLASSES:
			dist[c][gr[c]] += 1
		n_good = sum(1 for c in weapons if gr[c] in 'SA')
		good_counts[n_good] = good_counts.get(n_good, 0) + 1
		fit_random += sum(1 for c in weapons if gr[c] in 'SA') / len(weapons)
		best = max(weapons, key=lambda c: sc[c])
		fit_best += 1 if gr[best] in 'SA' else 0
	n = len(people)
	print('people %d, thresholds S >= %.2f, A >= %.2f, B >= %.2f (C below); god skill +%.2f' % (n, th[0], th[1], th[2], god))
	print('\nclass     S    A    B    C   (share of people)')
	for c in CLASSES:
		d = dist[c]
		print('%-4s  %4.0f%% %4.0f%% %4.0f%% %4.0f%%' % (c, d['S'] * 100 / n, d['A'] * 100 / n, d['B'] * 100 / n, d['C'] * 100 / n))
	print('\nweapon classes at S or A per person: ' + ', '.join('%d: %.0f%%' % (k, v * 100 / n) for k, v in sorted(good_counts.items())))
	print('a random weapon fits (S or A): %.0f%%; his best weapon class fits: %.0f%%' % (fit_random * 100 / n, fit_best * 100 / n))
	# 神赐定型：主教选神赐时那一类 + god（这里按他最合身的那类算，看能把多少人的 A 抬到 S）
	lifted = sum(1 for sc in scores_all if grade(max(sc[c] for c in weapons) + god, th) == 'S' and grade(max(sc[c] for c in weapons), th) != 'S')
	print('god skill on his best class lifts A/B to S for %.0f%% of people' % (lifted * 100 / n))
	# 适性乘到装备上（用户暂定 S 1.15 / A 1.0 / B 0.9 / C 0.8）：随手一件的平均倍数
	mult = {'S': 1.15, 'A': 1.0, 'B': 0.9, 'C': 0.8}
	avg = sum(sum(mult[grade(sc[c], th)] for c in weapons) / len(weapons) for sc in scores_all) / n
	print('average multiplier of a random weapon: %.3f' % avg)
	run = arg('--run', None)   # 对实测：长跑的 [XW.Gear]（read_diag.py 读进 m_gear）
	if run:
		import sqlite3
		con = sqlite3.connect(os.path.join(ROOT, 'Saved', 'econ', 'chains.db'))
		rows = con.execute('SELECT turn, people, frozen, s, a, b, c, worn, fit, consigned FROM m_gear WHERE run = ? ORDER BY turn', (run,)).fetchall()
		print('\nmeasured (%s): turn | people frozen | best weapon S A B C | worn fit | consigned gear' % run)
		for r in rows:
			print('  %3d | %4d %3d | %3d %3d %3d %3d | %3d %3d | %3d' % r)
		if rows:
			t, n = rows[-1][0], rows[-1][1] or 1
			print('model says his best weapon class fits (S or A) for %.0f%%; measured at turn %d: %.0f%%' % (fit_best * 100 / len(people), t, (rows[-1][3] + rows[-1][4]) * 100 / n))


if __name__ == '__main__':
	main()
