"""
Birth quality model (2026-11-05, C0-20): spindle-shaped innate reason capacity and attributes.

Target from the user: about 1 person in 20 can become an Angel; distributions are spindle shaped
(few at both ends, most in the middle). This only calculates; it changes no game data.

What it mirrors (read from the code and data, 2026-11-05):
  - Capacity: PersonTemplates.json, rolled per person, not inherited (Family.cpp MakeChild -> RollDefault).
  - Normal bands reject and reroll outside [min, max] (RollDistribution.cpp).
  - Attributes: value = base 10 * growth; each of the four rolled alone from one distribution.
  - Children: attribute = mean of parents * uniform[0.9, 1.1] (Family.ChildAttributeSpread 0.1).
  - Gate (Sequence.cpp): capacity + stored reason of the items eaten this time >= threshold of the next rank;
    earlier items are already in capacity. Two recipe items per promotion (SequencePromotion.csv,
    Promotion.TierStoredReason): 20, 40, 80, 160, 320.

Usage: py -3 Scripts/econ/model_birth.py [--peak 1146] [--json Saved/XW/Characters.json]
"""
import argparse
import json
import math
import os
import random

SEED = 20261105
THRESHOLD = {'Believer': 100, 'Priest': 300, 'Bishop': 800, 'Angel': 1500, 'QuasiGod': 2100}
EATEN = {'Believer': 20, 'Priest': 60, 'Bishop': 140, 'Angel': 300, 'QuasiGod': 620}   # recipe items, this promotion included
LINE = {k: THRESHOLD[k] - EATEN[k] for k in THRESHOLD}   # innate capacity needed
CAP_LO, CAP_HI = 100.0, 2800.0
TOTAL_NOW = 800000.0
MEAN_NOW = 532.0
GROW_LO, GROW_HI = 0.2, 3.5
BASE = 10.0


def phi(x):
	return 0.5 * (1.0 + math.erf(x / math.sqrt(2.0)))


def tail(line, mu, sd, lo, hi):
	"""P(x >= line) for a normal truncated to [lo, hi]."""
	a, b = phi((lo - mu) / sd), phi((hi - mu) / sd)
	return (b - phi((max(line, lo) - mu) / sd)) / (b - a)


def trunc_mean(mu, sd, lo, hi):
	al, be = (lo - mu) / sd, (hi - mu) / sd
	pdf = lambda z: math.exp(-0.5 * z * z) / math.sqrt(2.0 * math.pi)
	return mu + sd * (pdf(al) - pdf(be)) / (phi(be) - phi(al))


def solve_sd(mu, line, share, lo, hi):
	a, b = 1.0, 3000.0
	for _ in range(80):
		m = 0.5 * (a + b)
		if tail(line, mu, m, lo, hi) < share:
			a = m
		else:
			b = m
	return 0.5 * (a + b)


def roll_norm(rng, mu, sd, lo, hi):
	while True:
		x = rng.gauss(mu, sd)
		if lo <= x <= hi:
			return x


def roll_bands(rng, bands):
	"""bands: (min, max, weight, center or None, deviation)"""
	total = sum(b[2] for b in bands)
	pick = rng.random() * total
	for b in bands:
		if pick < b[2]:
			return roll_norm(rng, b[3], b[4], b[0], b[1]) if b[3] is not None else rng.uniform(b[0], b[1])
		pick -= b[2]
	return bands[-1][0]


CAP_NOW = [(300, 1000, 95, 450, 120), (1000, 2000, 4, None, 0), (2000, 2800, 1, None, 0)]
GROW_NOW = [(0.1, 1, 45, None, 0), (1, 2, 25, None, 0), (2, 3, 27, None, 0), (3, 3.5, 3, None, 0)]


def section_capacity(peak, path):
	rng = random.Random(SEED)
	xs = [roll_bands(rng, CAP_NOW) for _ in range(200000)]
	print('== capacity: needed innate capacity per rank (threshold - reason eaten, this promotion included) ==')
	print('  ' + '  '.join('%s %d' % (k, v) for k, v in LINE.items()))
	print('\n-- now --')
	print('  template  mean %4.0f  ' % (sum(xs) / len(xs)) + '  '.join('%s %5.2f%%' % (k, 100.0 * sum(1 for x in xs if x >= v) / len(xs)) for k, v in LINE.items()))
	if os.path.exists(path):
		data = json.load(open(path, encoding='utf-8-sig'))
		people = data.get('characters', [])
		cs = [p.get('ReasonCapacity', p.get('reasonCapacity')) for p in people]
		cs = [c for c in cs if isinstance(c, (int, float))]
		if cs:
			print('  pool(%d)  mean %4.0f  ' % (len(cs), sum(cs) / len(cs)) + '  '.join('%s %5.2f%%' % (k, 100.0 * sum(1 for x in cs if x >= v) / len(cs)) for k, v in LINE.items()))
	print('\n-- spindle: truncated normal on [%d, %d], sd solved so that P(can be Angel) = 5%% --' % (CAP_LO, CAP_HI))
	print('  median    sd  mean | only-Believer Priest+ Bishop+ Angel+ Quasi+ | per 1000: bishops angels quasi | Reason.Total for peak %d' % peak)
	for mu in (500, 600, 700, 800, 900):
		sd = solve_sd(mu, LINE['Angel'], 0.05, CAP_LO, CAP_HI)
		mean = trunc_mean(mu, sd, CAP_LO, CAP_HI)
		t = {k: tail(v, mu, sd, CAP_LO, CAP_HI) for k, v in LINE.items()}
		print('  %6d %5.0f %5.0f | %12.1f%% %6.1f%% %6.1f%% %5.1f%% %5.2f%% | %9.0f %6.0f %5.1f | %8.0f' % (
			mu, sd, mean, 100 * (1 - t['Priest']), 100 * t['Priest'], 100 * t['Bishop'], 100 * t['Angel'], 100 * t['QuasiGod'],
			1000 * t['Bishop'], 1000 * t['Angel'], 1000 * t['QuasiGod'], TOTAL_NOW + peak * (mean - MEAN_NOW)))
	print('\n-- check by rolling 200000 (median 700) --')
	sd = solve_sd(700, LINE['Angel'], 0.05, CAP_LO, CAP_HI)
	ys = [roll_norm(rng, 700, sd, CAP_LO, CAP_HI) for _ in range(200000)]
	print('  sd %.0f: can be Angel %.2f%% (1 in %.1f)' % (sd, 100.0 * sum(1 for y in ys if y >= LINE['Angel']) / len(ys), len(ys) / max(1, sum(1 for y in ys if y >= LINE['Angel']))))
	print('  histogram (per 100 wide bars of 200):')
	for lo in range(100, 2800, 200):
		n = sum(1 for y in ys if lo <= y < lo + 200)
		print('  %4d-%4d %5.1f%% %s' % (lo, lo + 200, 100.0 * n / len(ys), '#' * int(round(100.0 * n / len(ys)))))


def section_growth():
	rng = random.Random(SEED + 1)
	print('\n== attributes (growth; value = 10 * growth) ==')
	def report(name, roll):
		xs = [[roll() for _ in range(4)] for _ in range(50000)]
		flat = [v for row in xs for v in row]
		avg = [sum(r) / 4.0 for r in xs]
		mf, ma = sum(flat) / len(flat), sum(avg) / len(avg)
		print('  %-22s mean %.2f sd %.2f | one attr >=2 %5.1f%% >=3 %5.2f%% | four-attr average: sd %.2f, >=2 %5.1f%%, >=2.5 %5.2f%%' % (
			name, mf, (sum((v - mf) ** 2 for v in flat) / len(flat)) ** 0.5,
			100.0 * sum(1 for v in flat if v >= 2) / len(flat), 100.0 * sum(1 for v in flat if v >= 3) / len(flat),
			(sum((v - ma) ** 2 for v in avg) / len(avg)) ** 0.5, 100.0 * sum(1 for v in avg if v >= 2) / len(avg), 100.0 * sum(1 for v in avg if v >= 2.5) / len(avg)))
	report('now', lambda: roll_bands(rng, GROW_NOW))
	for mu, sd in ((1.4, 0.45), (1.4, 0.55), (1.4, 0.65)):
		report('spindle %.1f/%.2f' % (mu, sd), lambda m=mu, s=sd: roll_norm(rng, m, s, GROW_LO, GROW_HI))


def section_generations():
	print('\n== generations: attribute value, random pairs, 2000 people, spindle 1.4/0.55 at generation 0 ==')
	print('  gen | now: mean  sd  >=25  >=30 | regress h=0.6: mean  sd  >=25  >=30')
	mu, sd, h = 1.4 * BASE, 0.55 * BASE, 0.6
	noise = sd * math.sqrt(1.0 - h * h / 2.0)
	rng = random.Random(SEED + 2)
	a = [10.0 * roll_norm(rng, 1.4, 0.55, GROW_LO, GROW_HI) for _ in range(2000)]
	b = list(a)
	lo, hi = GROW_LO * BASE, GROW_HI * BASE
	def stat(v):
		m = sum(v) / len(v)
		return m, (sum((x - m) ** 2 for x in v) / len(v)) ** 0.5, 100.0 * sum(1 for x in v if x >= 25) / len(v), 100.0 * sum(1 for x in v if x >= 30) / len(v)
	for gen in range(0, 9):
		print('  %3d | %5.1f %4.1f %5.1f%% %5.2f%% | %5.1f %4.1f %5.1f%% %5.2f%%' % ((gen,) + stat(a) + stat(b)))
		na, nb = [], []
		for _ in range(2000):
			p, q = rng.choice(a), rng.choice(a)
			na.append(0.5 * (p + q) * rng.uniform(0.9, 1.1))
			p, q = rng.choice(b), rng.choice(b)
			nb.append(min(hi, max(lo, mu + h * (0.5 * (p + q) - mu) + rng.gauss(0.0, noise))))
		a, b = na, nb


def section_correlation():
	print('\n== is the future Angel also strong? shared talent between capacity and attributes (median 700) ==')
	sd = solve_sd(700, LINE['Angel'], 0.05, CAP_LO, CAP_HI)
	rng = random.Random(SEED + 3)
	print('  rho | everyone: four-attr avg | can be Angel: four-attr avg, share with avg >= 20, share with avg < 12')
	for rho in (0.0, 0.3, 0.5, 0.7):
		allv, angel = [], []
		for _ in range(60000):
			while True:
				z = rng.gauss(0, 1)
				cap = 700 + sd * z
				if CAP_LO <= cap <= CAP_HI:
					break
			vals = []
			for _ in range(4):
				e = rng.gauss(0, 1)
				g = 1.4 + 0.55 * (rho * z + math.sqrt(1 - rho * rho) * e)
				vals.append(BASE * min(GROW_HI, max(GROW_LO, g)))
			avg = sum(vals) / 4.0
			allv.append(avg)
			if cap >= LINE['Angel']:
				angel.append(avg)
		print('  %.1f | %5.1f | %5.1f  %5.1f%%  %5.1f%%' % (rho, sum(allv) / len(allv), sum(angel) / len(angel), 100.0 * sum(1 for v in angel if v >= 20) / len(angel), 100.0 * sum(1 for v in angel if v < 12) / len(angel)))


def main():
	parser = argparse.ArgumentParser()
	parser.add_argument('--peak', type=int, default=1146, help='peak living people, for Reason.Total')
	parser.add_argument('--json', default='Saved/XW/Characters.json')
	args = parser.parse_args()
	section_capacity(args.peak, args.json)
	section_growth()
	section_generations()
	section_correlation()


if __name__ == '__main__':
	main()
