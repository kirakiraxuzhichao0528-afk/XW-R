# 比两局日志：游戏输出逐行一致（去掉时间戳与耗时行）；再按「Year N」行的时间戳算每回合秒数
# 2026-11-22 代码规范 W1（A3）：日志分类 LogTemp 换成 LogXWCore / LogXW，行首标签统一成 [XW.<系统>]；
# 分类认 LogTemp 与 LogXW*（不收引擎自己的分类），行首标签一律归成 [TAG] 再比，新旧日志可以互比；
# Warning: / Error: 后面那个标签同样归成 [TAG]
import re, sys
from datetime import datetime

# 行首标签：新的 [XW.<系统>]；旧的 [XW]、[XWDemo] 一类、[MapGen]、[CM2DMaker]、[Scenario]
TAG_RE = re.compile(r'^\[(?:XW[A-Za-z0-9_.]*|MapGen|CM2DMaker|Scenario)\]')

def lines(p):
    out, years = [], {}
    for line in open(p, encoding='utf-8', errors='replace'):
        m = re.match(r'\[(\d{4}\.\d\d\.\d\d-\d\d\.\d\d\.\d\d:\d{3})\]\[\s*\d+\]Log(?:Temp|XW\w*): (?:Display: )?((?:Warning: |Error: )?)(.*)$', line.rstrip('\n'))
        if not m:
            continue
        level, body = m.group(2), m.group(3)
        if body.startswith('[XW.Perf]') or 'ms per turn' in body or 'seconds' in body or body.startswith('[XW.Sim] Ran') or ' s)' in body:
            continue
        y = re.match(r'\[XW(?:\.\w+)?\] Year (\d+)', body)
        if y and int(y.group(1)) not in years:
            years[int(y.group(1))] = datetime.strptime(m.group(1), '%Y.%m.%d-%H.%M.%S:%f')
        out.append(level + TAG_RE.sub('[TAG]', body, count=1))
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
