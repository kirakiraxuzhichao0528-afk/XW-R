# -*- coding: utf-8 -*-
"""时钟模型（2.0 Z1，2026-11-04）：一年的回合数从 4 改成 12，关系、一局长度、一朝花多少时间怎么变。

    py -3 Scripts/econ/model_clock.py --run b50s
    py -3 Scripts/econ/model_clock.py --run b50s --tpy 12 --turns 400 --scale 0.33    关系事件的量全部乘 0.33

模型（故意简单，回长跑验）：
    关系事件表里的行按回合发生，一回合的次数不变：同样的回合数，年数变少，每年流入变多
    残差（相处这类按年写的）每年的量不变；淡忘按年，不变
    第 T 年的值 = I ÷ d × (1 − (1 − d)^T)，I = 表内 ÷ 条数 ÷ 年数 + 残差
    算不到的：AI 的行为会跟着关系变，关系过线后事件次数也会变；只信方向和量级
"""
import os, sqlite3, sys
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from model import DB, Model, arg


def value_at(i, d, years):
	return i * years if d <= 0 else i / d * (1 - (1 - d) ** years)


def main():
	run = arg('--run')
	if not run:
		raise SystemExit('usage: model_clock.py --run <run> [--tpy 12] [--turns 400] [--scale 1]')
	tpy = float(arg('--tpy', 12))
	turns = int(arg('--turns', 400))
	scale = float(arg('--scale', 1))
	m = Model(sqlite3.connect(DB), run)
	years = turns / tpy
	print('run %s：原来 %d 回合 = %.0f 年（一年 %.0f 回合）；改后 %d 回合 = %.1f 年（一年 %.0f 回合）；关系事件量 × %.2f' % (run, m.turns, m.years, m.turns_per_year, turns, years, tpy, scale))
	print('\n%-16s %7s %7s %7s %7s %8s  %s' % ('关系', '实测均', '回落%', '表内/年', '残差/年', '改后均', '改后 / 实测'))
	rows = []
	for k in sorted(m.net):
		n, avg, _, _ = m.net[k]
		d = m.decay.get(k, 0.0) / 100.0
		if d <= 0 or n < 50 or avg < 0.5:
			continue
		table = m.table_inflow(k, {})
		resid = m.solve_resid(avg, table, d)
		# 表内这一局发生了几次是总数：除以新的年数；残差每年不变
		table_new = table * m.years / years * scale * (turns / m.turns)
		new = value_at(table_new + resid, d, years)
		rows.append((new / avg, k, avg, d * 100, table, resid, min(new, 100.0)))
	for ratio, k, avg, d, table, resid, new in sorted(rows, reverse=True):
		print('%-16s %7.1f %6.1f%% %7.2f %7.2f %8.1f  %.2f' % (k, avg, d, table, resid, new, ratio))
	print('\n一局长度（凡人寿命 60、一朝 3 回合）')
	print('  凡人一生 %.0f 回合 = %.0f 朝；%d 回合 = %.1f 代人；%d 回合 = %.0f 个御前日' % (60 * tpy, 60 * tpy / 3, turns, years / 60, turns, turns / 3))
	for minutes in (5, 10, 15):
		print('  每朝 %2d 分钟：%d 回合 %.0f 小时' % (minutes, turns, turns / 3 * minutes / 60))


if __name__ == '__main__':
	main()
