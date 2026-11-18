# -*- coding: utf-8 -*-
"""
敕令组合的分布 × 花费（第 116 问甲第二步第 1 条落地前，C0-20：先用模型算个差不多的数）。

    py -3 Scripts/econ/model_edicts.py [--log Saved/tools/sim/sim_aqr_s20261112.log] [--k 1.0,2.0,3.0] [--lean 1.5] [--goal 0.25]

现状（规则AI卡「King.EdictBundle」）：组的权 = 组里不同敕令各取最好一条、前 Max 道的权**相加**；「这回合不下」底权 1。
第 1 条甲：组的权改成前 Max 道的**平均**，再乘王的倾向考量（乘数 0.75 ~ 1.25，按倾向分布平均约 1）
与个人目标对口的组 × --lean（1.5）。

读法：
- 现在的分布从长跑日志末尾的 [XW.AI] King.EdictBundle.<组> 计数取（整局各国合计）；
- 组的权从「相加」变「平均」= 除以这一组被挑中时手上有几道（k，1 ~ Max）；k 看不到，按 --k 给的几档各算一遍；
  「这回合不下」不变（权 1、不受 k 影响）；
- 个人目标对口：--goal 是王立了对口目标（复仇 → 整肃、谋略；求晋身 → 扩张；敛财 → 整肃里的追缴）的那一组被乘 --lean 的比例；
- 花费从日志末尾 [XW.Ledger] 最后一行的 Gold/<事由> 取（整局累计），按「这一组每挑中一次带出多少」折算，再按新分布外推。
只算挑中次数与金币；不算挑中以后下不成（AIEdictFailed）、也不算挑了别的组以后局面的连锁。

用户 11-19 第 127 问甲：「这回合不下」底权也 ÷ 这回合各组手上几道的平均（k̄），所以各组之间按 k̄ / k_b 改比例、王下令的频率不变。
新规则跑过一局后对表：

    py -3 Scripts/econ/model_edicts.py --log <旧局日志> --new <新局日志>

读新局的 [XW.AI] AIBundleK <组>.<k> 计数得每组实测的 k_b，用旧局分布按 k̄ / k_b 推新分布，和新局实测的 King.EdictBundle 计数逐组对。
"""
import io, os, re, sys

sys.stdout = io.TextIOWrapper(sys.stdout.buffer, encoding='utf-8')
ROOT = os.path.abspath(os.path.join(os.path.dirname(__file__), '..', '..'))


def arg(name, default):
    return sys.argv[sys.argv.index(name) + 1] if name in sys.argv else default


LOG = os.path.join(ROOT, arg('--log', 'Saved/tools/sim/sim_aqr_s20261112.log'))
KS = [float(x) for x in arg('--k', '1,2,3').split(',')]
LEAN = float(arg('--lean', '1.5'))
GOAL = float(arg('--goal', '0.25'))

# 组 → 这一组带出的金币事由（ledger 的 reason）与方向（+1 = 国库出钱给人 / 城，−1 = 国库收进来）
BUNDLE_GOLD = {
    'WinOver': [('Reward', +1), ('PrivyGrant', +1)],
    'Purge': [('Recover', -1)],
    'Relief': [('Subsidy', +1)],
    'Policy': [('ChangeEra', +1)],
}
# 第 1 条甲：个人目标对口的组（复仇 → 整肃、谋略；求晋身 → 扩张；敛财 → 整肃）
GOAL_BUNDLES = {'Purge', 'Intrigue', 'Expand'}


def read_log(path):
    counts, gold = {}, {}
    ledger_line = None
    with open(path, encoding='utf-8', errors='replace') as f:
        for line in f:
            m = re.search(r'\[XW\.AI\] King\.EdictBundle\.(\w+) (\d+)', line)
            if m:
                counts[m.group(1)] = int(m.group(2))   # 末尾汇总覆盖前面的
            if '[XW.Ledger] turn' in line and 'Gold/' in line:
                ledger_line = line
    if ledger_line:
        for m in re.finditer(r'Gold/(\w+) in=([\d.]+) out=([\d.]+)', ledger_line):
            gold[m.group(1)] = (float(m.group(2)), float(m.group(3)))
    return counts, gold


def main():
    counts, gold = read_log(LOG)
    if not counts:
        raise SystemExit('no [XW.AI] King.EdictBundle lines in ' + LOG)
    total = sum(counts.values())
    made = sum(v[0] for k, v in gold.items() if k == 'CityYield') or 1.0
    print('日志：%s' % os.path.relpath(LOG, ROOT))
    print('现在：挑了 %d 次（各国合计）；整局城产金币 %.0f' % (total, made))
    print()
    print('%-12s %8s %7s | %s' % ('组', '次数', '占比', '这一组带出的金币（整局、每次）'))
    per = {}
    for b, n in sorted(counts.items(), key=lambda x: -x[1]):
        flows = []
        for reason, sign in BUNDLE_GOLD.get(b, []):
            amt = gold.get(reason, (0.0, 0.0))[1]
            per.setdefault(b, 0.0)
            per[b] += sign * amt / max(1, n)
            flows.append('%s %.0f（每次 %.1f）' % (reason, amt, amt / max(1, n)))
        print('%-12s %8d %6.1f%% | %s' % (b, n, 100.0 * n / total, '；'.join(flows) or '-'))
    print()
    # 新分布：非「不下」的组权 ÷ k，目标对口的 GOAL 比例 × LEAN；「不下」不变
    for k in KS:
        w = {}
        for b, n in counts.items():
            if b == 'Nothing':
                w[b] = float(n)
                continue
            lean = 1.0 + GOAL * (LEAN - 1.0) if b in GOAL_BUNDLES else 1.0
            w[b] = n / k * lean
        s = sum(w.values())
        scale = total / s
        new = {b: v * scale for b, v in w.items()}
        net_now = sum(per.get(b, 0.0) * counts[b] for b in counts)
        net_new = sum(per.get(b, 0.0) * new[b] for b in new)
        print('k = %.1f（组被挑中时平均手上有几道）：' % k)
        for b in sorted(counts, key=lambda x: -counts[x]):
            print('  %-12s %7.0f → %7.0f（%+.0f%%）' % (b, counts[b], new[b], 100.0 * (new[b] / counts[b] - 1.0) if counts[b] else 0.0))
        print('  国库因敕令净流出 %.0f → %.0f（占城产金币 %.2f%% → %.2f%%）' % (net_now, net_new, 100.0 * net_now / made, 100.0 * net_new / made))
        print()
    print('结论读法：只要净流出占城产金币的比例在 1% 上下，第 1 条不改经济的量级（赏赐、追缴、拨款多是国库与人、城之间转手，只有改元是真花掉）。')
    if '--new' in sys.argv:
        compare(counts, os.path.join(ROOT, arg('--new', '')))


def compare(old, path):
    new, _ = read_log(path)
    ks = {}
    with open(path, encoding='utf-8', errors='replace') as f:
        for line in f:
            m = re.search(r'\[XW\.AI\] AIBundleK (\w+)\.(\d+) (\d+)', line)
            if m:
                ks.setdefault(m.group(1), {})[int(m.group(2))] = int(m.group(3))
    if not ks:
        print('新局没有 AIBundleK 计数：', path)
        return
    mean = {b: sum(k * n for k, n in d.items()) / max(1, sum(d.values())) for b, d in ks.items()}
    picks = sum(sum(d.values()) for d in ks.values())
    kbar = sum(k * n for d in ks.values() for k, n in d.items()) / max(1, picks)
    print()
    print('对表（新局 %s；挑中时手上几道的平均 k̄ = %.2f）' % (os.path.relpath(path, ROOT), kbar))
    w = {b: (n if b == 'Nothing' else n * kbar / mean.get(b, kbar)) for b, n in old.items()}
    scale = sum(new.values()) / max(1e-9, sum(w.values()))
    print('%-12s %6s %8s %8s %8s' % ('组', 'k_b', '旧局', '模型推', '新局实测'))
    for b in sorted(set(old) | set(new), key=lambda x: -old.get(x, 0)):
        print('%-12s %6s %8d %8.0f %8d' % (b, ('%.2f' % mean[b]) if b in mean else '-', old.get(b, 0), w.get(b, 0.0) * scale, new.get(b, 0)))


if __name__ == '__main__':
    main()
