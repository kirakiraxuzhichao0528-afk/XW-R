# 比两局日志：游戏输出逐行一致（去掉时间戳与耗时行）；再按「Year N」行的时间戳算每回合秒数
import re, sys
from datetime import datetime

def lines(p):
    out, years = [], {}
    for line in open(p, encoding='utf-8', errors='replace'):
        m = re.match(r'\[(\d{4}\.\d\d\.\d\d-\d\d\.\d\d\.\d\d:\d{3})\]\[\s*\d+\]LogTemp: (?:Display: )?(.*)$', line.rstrip('\n'))
        if not m:
            continue
        body = m.group(2)
        if body.startswith('[XW.Perf]') or 'ms per turn' in body or 'seconds' in body or body.startswith('[XW.Sim] Ran') or ' s)' in body:
            continue
        y = re.match(r'\[XW\] Year (\d+)', body)
        if y and int(y.group(1)) not in years:
            years[int(y.group(1))] = datetime.strptime(m.group(1), '%Y.%m.%d-%H.%M.%S:%f')
        out.append(body)
    return out, years

a, ya = lines(sys.argv[1])
b, yb = lines(sys.argv[2])
print('lines', len(a), len(b))
diff = [(i, x, y) for i, (x, y) in enumerate(zip(a, b)) if x != y]
print('differing lines:', len(diff) + abs(len(a) - len(b)))
for i, x, y in diff[:8]:
    print('  @%d\n   A %s\n   B %s' % (i, x[:200], y[:200]))
for name, ys in (('A', ya), ('B', yb)):
    ks = sorted(ys)
    if len(ks) >= 2:
        print('%s: years %d-%d, %.2f s per turn' % (name, ks[0], ks[-1], (ys[ks[-1]] - ys[ks[0]]).total_seconds() / (ks[-1] - ks[0])))
