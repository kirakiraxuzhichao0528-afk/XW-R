# -*- coding: utf-8 -*-
"""
朝政节奏的模型（L9c 第三组，Q-124；C0-20：先用模型算个差不多的数，再进长跑）。

    py -3 Scripts/econ/model_court.py [--slots 30] [--repick 0.6] [--believer 0.8] [--approve 0.85] [--years 100]

一个职位（「位子」）上 100 年里会递几次告老、准几次：
    坐上去的人年纪 20 ~ 40 岁均匀；凡人寿命 = 序列表 Mortal 的寿命 + 三角分布 × Aging.MortalVariance（与 Aging.cpp 一样），
    信徒以上的寿命取序列表那一阶（信徒 160 岁，100 年里到不了 80%）；
    过了寿命，每多活一年老死几率 + Aging.DeathChancePerYear；
    年纪 ≥ Memorials.RetireShare × 寿命起，每年年头递一本告老，王准的几率 --approve（b50k 读数：准 88、留中 16、驳 0）；
    现状：准了以后以 --repick 的几率又被点回这个位子（长老制的城主下一回合就补回去 = 1；近臣、监察年头王挑最看重的 ≈ 0.5 ~ 1；封建的城主 = 0）；
    改了以后：准了就不再点回，位子上换一个新人；+age = 挑新人时跳过年纪已过 RetireShare 的。
报：每个位子 100 年里准几次告老、其中「同一个人第二次以后」几次；按 --slots 个位子、--believer 的信徒占比折成一局的总数。
"""
import csv, io, os, random, sys

sys.stdout = io.TextIOWrapper(sys.stdout.buffer, encoding='utf-8')
ROOT = os.path.abspath(os.path.join(os.path.dirname(__file__), '..', '..'))
DATA = os.path.join(ROOT, 'Content', 'XW', 'Data')


def arg(name, default):
	return type(default)(sys.argv[sys.argv.index(name) + 1]) if name in sys.argv else default


def params():
	out = {}
	for r in csv.reader(open(os.path.join(DATA, 'Params.csv'), encoding='utf-8-sig')):
		if len(r) >= 3 and not r[0].startswith('#'):
			out[(r[0], r[1])] = r[2]
	return out


def lifespans():
	out = {}
	for r in csv.DictReader((l for l in open(os.path.join(DATA, 'Sequences.csv'), encoding='utf-8-sig') if not l.startswith('#'))):
		out[r['Rank']] = float(r['Lifespan']) if r['Lifespan'] else -1.0
	return out


def slot(rng, years, life_mean, variance, share, death_step, approve, repick, believer, agefilter=False):
	"""一个位子 years 年：返回（准了几次，其中同一人再准几次，坐过几个人）"""
	approved = again = holders = 0
	y = 0
	while y < years:
		holders += 1
		age = rng.uniform(20, 40)
		life = 160.0 if rng.random() < believer else max(0.0, life_mean + (rng.random() + rng.random() - 1.0) * variance)
		while agefilter and age >= share * life:   # 挑人跳过已到告老年纪的：重抽一个
			age = rng.uniform(20, 40)
			life = 160.0 if rng.random() < believer else max(0.0, life_mean + (rng.random() + rng.random() - 1.0) * variance)
		times = 0
		while y < years:
			if age > life and rng.random() < min(1.0, -(-(age - life) // 1) * death_step):
				break   # 老死：位子换人
			if age >= share * life and rng.random() < approve:
				approved += 1
				again += times > 0
				times += 1
				if rng.random() >= repick:
					y += 1
					break   # 不再点回：位子换人
			age += 1
			y += 1
	return approved, again, holders


def main():
	P = params()
	L = lifespans()
	share = float(P[('Memorials', 'RetireShare')])
	variance = float(P[('Aging', 'MortalVariance')])
	death = float(P[('Aging', 'DeathChancePerYear')])
	years = arg('--years', 100)
	slots = arg('--slots', 30)
	approve = arg('--approve', 0.85)
	believer = arg('--believer', 0.8)
	runs = 4000
	print(f'RetireShare {share} | Mortal lifespan {L["Mortal"]:.0f} ± {variance:.0f} | death +{death}/yr | approve {approve} | {years} years, {slots} slots')
	print('repick | believer | per slot: approved (same person again) | per run (x slots)')
	cases = [(r, False) for r in sorted({0.0, 0.5, 0.8, 1.0, arg('--repick', 0.8)})] + [(0.0, True)]
	for repick, agefilter in cases:
		for b in sorted({0.0, believer}):
			rng = random.Random(124)
			a = g = 0
			for _ in range(runs):
				x, y, _h = slot(rng, years, L['Mortal'], variance, share, death, approve, repick, b, agefilter)
				a += x
				g += y
			tag = ' +age' if agefilter else '     '
			print(f'  {repick:.1f}{tag} |  {b:.0%}  | {a / runs:5.2f} ({g / runs:5.2f}) | {a / runs * slots:6.0f} ({g / runs * slots:5.0f})')


if __name__ == '__main__':
	main()
