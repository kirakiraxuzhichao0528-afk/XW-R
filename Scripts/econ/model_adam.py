# -*- coding: utf-8 -*-
"""
亚当按国生到 N 人的模型（2.0 落地 B10，用户 11-11 选丙；C0-20：改规则先在这里算完再进长跑）。

    py -3 Scripts/econ/model_adam.py [--seeds 400] [--years 200]

一国一城的蒙特卡洛，照现在的参数（2026-11-11 读的 Params.csv）：
  - 寿命：60 ± 50 三角分布（Aging.MortalVariance，两次取平均）；过了寿命每多一年老死几率 +0.1（Aging.DeathChancePerYear）
  - 吃粮：每个市民 4（CityGrowth.FoodPerCitizen）；长一个人要 15 + 1.5 × (人口 − 1)^1.5（Base / FoodPerPopStep / Exponent）
  - 存粮够就生：先看能生的母亲（18 ~ 45 岁、今年没生过、城里有 18 ~ 60 岁的男人能当父亲；Family.Fertile*Max，情爱 18 岁起），
    没有才轮到亚当（生 18 ~ 24 岁的成年人，男女轮流）；存粮见底饿死一个
  - 产粮：城的产粮 = 底子 + 每个市民 × 每人产粮，底子随人数慢慢涨（区域、改良）。两种地：
      小国：底子 44、每人 0.4（b10b 第 50 年：拉莱耶 10 市民 48 粮、伊哈 10 市民 56 粮、福马尔哈特 24 市民 140 粮，每人约 5）
      大国：每人 12（b10b 第 50 年：瓦卢西亚 54 市民 785 粮、卡尔克萨 35 市民 427 粮）
  - 配上对：每位能生的母亲今年能找到父亲的几率 1 − 0.7^（城里能当父亲的男人数），近似婚配、恋人、情欲三条路
  - 灭国（人死光）就重建：1 位始祖，亚当重新开始生
亚当的规则两种：现在（全世界第一个孩子那年停，约第 6 年）；丙（本国活人到 N 停，重建后重新开始）。
理性：每人身上平均约 551（b10b 第 50 年池读数 avg 551），池总量 330 万。
"""
import argparse
import random
import statistics

FOOD_PER_CITIZEN = 4.0
BASE_FOOD, PER_POP_STEP, EXPONENT = 15.0, 1.5, 1.5
MOTHER_MAX, FATHER_MAX, ADULT = 45, 60, 18
LIFE_MID, LIFE_VAR, DEATH_STEP = 60.0, 50.0, 0.1
PAIR_MISS = 0.93   # 校准到 b10b：小国的地 6 ~ 8 位开局，第 200 年缩到 1 人（拉莱耶 100 年只生了 7 个孩子）
AVG_REASON, POOL_TOTAL = 551.0, 3300000.0
# 小国：拉莱耶 200 年产粮一直 44 ~ 48，按最差的算；伊哈后来建了区域涨到 363（--build 试）
LAND = {'small': dict(base=44.0, per=0.4, build=0.0), 'big': dict(base=44.0, per=12.0, build=0.02)}


def required(pop):
	return BASE_FOOD + PER_POP_STEP * max(0, pop - 1) ** EXPONENT


class Person:
	__slots__ = ('age', 'female', 'life', 'bore')

	def __init__(self, rng, age, female):
		self.age, self.female = age, female
		self.life = LIFE_MID + LIFE_VAR * (rng.random() + rng.random() - 1.0)
		self.bore = -1


def run(rng, land, founders, rule, n_line, years, adam_stop_year=6):
	L = LAND[land]
	people = [Person(rng, rng.randint(18, 24), i % 2 == 1) for i in range(founders)]
	base, stock, stopped, adam_births, rebuilds, peak_adam_alive = L['base'], 0.0, False, founders, 0, 0
	adam_born = set(id(p) for p in people)
	track = {}
	for year in range(1, years + 1):
		# 老死
		alive = []
		for p in people:
			p.age += 1
			if p.age > p.life and rng.random() < DEATH_STEP * (p.age - p.life):
				continue
			alive.append(p)
		people = alive
		if not people:   # 灭国重建：1 位始祖，亚当重新开始
			rebuilds += 1
			people = [Person(rng, rng.randint(18, 24), False)]
			adam_born.add(id(people[0]))
			adam_births += 1
			base, stock, stopped = L['base'], 0.0, False
		# 粮
		cit = len(people)
		stock += base + L['per'] * cit - FOOD_PER_CITIZEN * cit
		base += L['build'] * cit
		if stock < 0:
			stock = 0.0
			if len(people) > 1:
				people.pop(rng.randrange(1, len(people)))
		# 停不停
		if rule == 'now':
			adam_on = year <= adam_stop_year
		elif rule == 'floor':   # 对照：人数掉到 N 以下亚当又生（兜底线，不是用户定的丙）
			adam_on = len(people) < n_line
		else:
			if len(people) >= n_line:
				stopped = True
			adam_on = not stopped
		# 生
		for _ in range(64):
			if stock < required(len(people)):
				break
			men = sum(1 for p in people if not p.female and ADULT <= p.age <= FATHER_MAX)
			mothers = [p for p in people if p.female and ADULT <= p.age <= MOTHER_MAX and p.bore != year]
			mother = None
			for m in mothers:
				if men and rng.random() < 1.0 - PAIR_MISS ** men:
					mother = m
					break
			if mother:
				mother.bore = year
				people.append(Person(rng, 0, rng.random() < 0.5))
			elif adam_on and (rule == 'now' or len(people) < n_line):
				p = Person(rng, rng.randint(18, 24), adam_births % 2 == 1)
				people.append(p)
				adam_born.add(id(p))
				adam_births += 1
			else:
				break
			stock -= required(len(people) - 1)
			if rule == 'n' and len(people) >= n_line:
				stopped = True
				adam_on = False
		peak_adam_alive = max(peak_adam_alive, sum(1 for p in people if id(p) in adam_born))
		if year in (50, 100, 200, 300, years):
			track[year] = len(people)
	return track, adam_births, rebuilds, peak_adam_alive


def summarize(label, results, years):
	cols = [y for y in (50, 100, 200, 300) if y <= years]
	meds = ['%5.0f' % statistics.median(r[0][y] for r in results) for y in cols]
	low = sum(1 for r in results if r[0][max(cols)] <= 2) / len(results)
	adam = statistics.median(r[1] for r in results)
	adam_hi = sorted(r[1] for r in results)[int(len(results) * 0.9)]
	reb = statistics.mean(r[2] for r in results)
	print('%-34s %s | ≤2 人 %4.0f%% | 亚当生 中位 %3.0f 九成 %3d | 重建 %.2f 次' % (label, ' '.join(meds), low * 100, adam, adam_hi, reb))
	return adam_hi


def main():
	ap = argparse.ArgumentParser()
	ap.add_argument('--seeds', type=int, default=400)
	ap.add_argument('--years', type=int, default=200)
	ap.add_argument('--build', type=float, default=None, help='小国的地底子产粮每年每人涨多少（伊哈那样建了区域）')
	a = ap.parse_args()
	if a.build is not None:
		LAND['small']['build'] = a.build
	Y = a.years
	sims = lambda land, f, rule, n: [run(random.Random(s * 7919 + f), land, f, rule, n, Y) for s in range(a.seeds)]
	print('人口中位：第 50 / 100 / 200 年；「≤2 人」= 第 %d 年只剩 0 ~ 2 人的局占几成\n' % Y)
	print('== 对 b10b（现在的规则：亚当第 6 年停）')
	for land, f in (('small', 6), ('small', 8), ('big', 10), ('big', 13), ('small', 13), ('big', 6)):
		summarize('%s 地 %2d 位开局' % ('小国' if land == 'small' else '大国', f), sims(land, f, 'now', 0), Y)
	print('\n== 丙：本国活人到 N 停，重建后重来（小国的地；开局 1 位始祖）')
	worst = {}
	for n in (4, 6, 8, 10, 12, 14, 16, 20):
		worst[n] = summarize('N = %2d' % n, sims('small', 1, 'n', n), Y)
	print('\n== 对照：兜底线（人数掉到 N 以下亚当又生；小国的地）')
	for n in (4, 6, 8, 10):
		summarize('floor N = %2d' % n, sims('small', 1, 'floor', n), Y)
	print('\n== 丙：大国的地，开局 1 位始祖')
	for n in (8, 12):
		summarize('N = %2d' % n, sims('big', 1, 'n', n), Y)
	print('\n== 亚当生的人身上的理性（每国九成分位 × 6 国 × 人均 %.0f，占池 %.0f 万）' % (AVG_REASON, POOL_TOTAL / 10000))
	for n, hi in worst.items():
		r = hi * 6 * AVG_REASON
		print('N = %2d：最多 %4d 人 · %6.0f 理性 · 占池 %.2f%%（人死理性回池，守恒不变）' % (n, hi * 6, r, r / POOL_TOTAL * 100))


if __name__ == '__main__':
	main()
