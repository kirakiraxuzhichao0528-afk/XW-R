"""找冗余（2026-10-18 用户定：每做完「重做落地」的一个大步跑一次，见 AGENTS.md 第五节）。

列五类（2026-11-20 冗余审计第 145 问后重写，修法见 DevDocs/5-Flow/Plans/冗余审计/系统梳理3.md 第一节末）：
  1. 头文件里导出（XWCORE_API / XW_API）的函数，去掉注释后整个 Source 里只出现在声明与定义
  2. .cpp 里命名空间级 / static / 匿名命名空间的函数，去掉注释后名字只出现在定义那一处
     （1、2 迭代算：报出的函数体从计数里扣掉再算，一串只互相调用的死函数一次报全）
  3. 文字表（zh-Hans 与 ja 都查）里的键，代码、数据、剧情里都用不到。「用到」只认：
     原样出现；代码里拿来拼接的字面量（TEXT("X.") + Id）开头；Printf / 命名占位的格式串匹配上；
     XWData::Text(TEXT("表"), Id, 字段) 拼的 <表>.<Id>.<字段> 且 Id 在那张表或代码里出现过
  4. 中日文字表不齐的键（Prompt.csv 只有中文是设计，Q-056，不报）
  5. 头文件里结构体字段只写不读（启发式：去掉注释后 .X / ->X 后面紧跟赋值算写、Ar << 算存档、其余算读）

报告只是下限：同名函数互相掩护（不同命名空间的同名函数算一个名字）、类成员函数（虚函数、重载）、
按字符串反射的读法都看不出来；系统线审计仍要按卡逐个看。报出的也要逐个核一遍再删。

要预留的函数：在声明的上一行写 `// 保留：<用在哪一步>`，就不报。
用法：py -3 Scripts/find_unused.py          列出来
      py -3 Scripts/find_unused.py --count  只打数字（写日志用）
"""
import collections
import pathlib
import re
import sys

ROOT = pathlib.Path(__file__).resolve().parent.parent
KEEP = '保留：'
LANGS = ('zh-Hans', 'ja')
ONLY_SOURCE_LANG = {'Prompt.csv'}   # 提示词只有中文（Q-056），日文回落到源语言


def read(p, enc='utf-8'):
    return p.read_bytes().decode(enc, errors='replace').lstrip('﻿')


_CODE_TOKENS = re.compile(r'"(?:\\.|[^"\\\n])*"|//[^\n]*|/\*.*?\*/', re.S)


def strip_comments(t):
    """剥 // 与 /* */，字符串字面量原样留，换行数不变（行号还对得上）"""
    def keep(m):
        s = m.group(0)
        if s.startswith('"'):
            return s
        return ' ' if s.startswith('//') else '\n' * s.count('\n')
    return _CODE_TOKENS.sub(keep, t)


WORD = re.compile(r'\b[A-Za-z_]\w*\b')


def load_source():
    raw = {p: read(p) for p in (ROOT / 'Source').rglob('*') if p.suffix in ('.cpp', '.h')}
    return raw, {p: strip_comments(t) for p, t in raw.items()}


def kept(lines, i):
    """声明那一行或紧挨着它上面的注释块里写了「保留：」"""
    if KEEP in lines[i]:
        return True
    j = i - 1
    while j >= 0 and lines[j].strip().startswith(('//', '/*', '*')):
        if KEEP in lines[j]:
            return True
        j -= 1
    return False


def body_span(text, start):
    """从 start 起找第一个 {，返回到配对 } 的区间；找不到返回 None"""
    i = text.find('{', start)
    if i < 0:
        return None
    depth = 0
    for j in range(i, len(text)):
        c = text[j]
        if c == '{':
            depth += 1
        elif c == '}':
            depth -= 1
            if depth == 0:
                return i, j + 1
    return None


EXPORT_DECL = re.compile(r'(?:XWCORE_API|XW_API)\s+[\w:<>,\s\*&]+?\b(\w+)\s*\(')
FREE_DEF = re.compile(r'^\t{0,2}(?:static\s+|inline\s+|FORCEINLINE\s+)*(?:const\s+)?[A-Za-z_][\w:<>,\*& ]*?[\s\*&]([A-Za-z_]\w*)\s*\([^;{}]*\)\s*(?:const)?\s*(?:\{.*)?$')
SKIP_NAMES = set('if for while switch return sizeof case catch operator TEXT check ensure UE_LOG static_cast Cast new delete'.split())


def candidates(raw, clean):
    """(文件, 行, 名字, 种类)：导出函数的声明、.cpp 里自由函数的定义"""
    out = []
    seen = set()
    for p, t in raw.items():
        if p.suffix != '.h':
            continue
        lines = t.split('\n')
        for i, line in enumerate(lines):
            m = EXPORT_DECL.search(line)
            if not m or m.group(1) in seen or m.group(1) == 'operator' or kept(lines, i):
                continue
            seen.add(m.group(1))
            out.append((p, i + 1, m.group(1), 'export'))
    for p, t in clean.items():
        if p.suffix != '.cpp':
            continue
        lines = raw[p].split('\n')
        for i, line in enumerate(t.split('\n')):
            m = FREE_DEF.match(line)
            if not m:
                continue
            n = m.group(1)
            if n in SKIP_NAMES or n in seen or '::' in line.split('(')[0] or kept(lines, i):
                continue
            # 登记用的全局（FXWDataTableRegistrar GFoo(...)）构造时自己登记，不算函数
            if re.match(r'G[A-Z]', n) and re.search(r'Registrar|Register', line):
                continue
            if re.match(r'^\s*(?:static\s+)?(?:const\s+)?F[A-Z]\w*Registrar', line):
                continue
            seen.add(n)
            out.append((p, i + 1, n, 'free'))
    return out


def unused_functions(raw, clean):
    cands = candidates(raw, clean)
    words = collections.Counter()
    for t in clean.values():
        words.update(WORD.findall(t))
    dead = []
    alive = {c[2]: c for c in cands}
    while True:
        # 导出：声明 + 定义 = 2；自由函数：定义 = 1（有前置声明时 2）
        new = []
        for n, c in list(alive.items()):
            limit = 2 if c[3] == 'export' else (2 if decl_count(clean[c[0]], n) > 1 else 1)
            if words[n] <= limit:
                new.append(c)
        if not new:
            break
        for c in new:
            del alive[c[2]]
            dead.append(c)
            # 把它的函数体（定义那一处）从计数里扣掉，被它调用的函数下一轮再算
            files = [c[0]] if c[3] == 'free' else [p for p in clean if p.suffix == '.cpp']
            rx = re.compile(r'(?m)^[^\n;{}()]*\b' + re.escape(c[2]) + r'\s*\([^;{}]*\)\s*(?:const\s*)?\{')
            for p in files:
                m = rx.search(clean[p])
                if m:
                    span = body_span(clean[p], m.end() - 1)
                    if span:
                        words.subtract(WORD.findall(clean[p][span[0]:span[1]]))
                    break
    return sorted((c[0].relative_to(ROOT).as_posix(), c[1], c[2], c[3]) for c in dead)


def decl_count(text, name):
    """定义 + 前置声明（行首是返回类型、以分号结尾的那种）的个数；调用不算"""
    defs = len(re.findall(r'(?m)^[ \t]*(?!return\b)[A-Za-z_][\w:<>,\*& ]*[\s\*&]' + re.escape(name) + r'\s*\([^;{}]*\)\s*(?:const\s*)?;', text))
    return 1 + defs


# --- 文字键 ---

def text_keys(lang):
    keys = collections.OrderedDict()
    for p in sorted((ROOT / 'Content/XW/Text' / lang).glob('*.csv')):
        for i, line in enumerate(read(p).splitlines(), 1):
            if not line or line.startswith('#') or line.startswith('Key,') or ',' not in line:
                continue
            k = line.split(',', 1)[0].strip()
            if k:
                keys.setdefault(k, (p.name, i))
    return keys


def key_users(clean):
    src = '\n'.join(clean.values())
    lits = set(re.findall(r'"((?:[^"\\\n]|\\.)*)"', src))
    tok = re.compile(r'\w[\w.]*')   # 数字开头的 Id（颜色 1c1614）也要收
    data = set()
    for d in ('Content/XW/Data', 'Content/XW/Text/Story'):
        for p in (ROOT / d).rglob('*'):
            if p.suffix in ('.csv', '.json'):
                data |= set(tok.findall(read(p)))
    for lang in LANGS:   # 文字表正文里引用别的键
        for p in (ROOT / 'Content/XW/Text' / lang).glob('*.csv'):
            for line in read(p).splitlines():
                if ',' in line:
                    data |= set(tok.findall(line.split(',', 1)[1]))
    concat = set(m.group(1) for m in re.finditer(r'"([A-Za-z_][\w.]*)"\s*\)?\s*\)?\s*\+', src))
    # 以点结尾的字面量一定是拿来拼的前缀（三目里 cond ? TEXT("A.") : TEXT("B.") 也算）
    concat |= set(l for l in lits if re.fullmatch(r'[A-Za-z_][\w.]*\.', l))
    fmts = []
    for l in lits:
        if ('%s' in l or '%d' in l or '{' in l) and re.fullmatch(r'[A-Za-z_][\w.%{}]*', l) \
                and len(re.split(r'%[sd]|\{', l)[0]) >= 5:
            pat = re.escape(l).replace('%s', r'[\w.]+').replace('%d', r'\d+')   # %s 填的 Id 可以带点（Ultimate.EternalSleep）
            fmts.append(re.compile(re.sub(r'\\\{\w+\\\}', r'\\w+', pat)))
    tables = set(re.findall(r'XWData::Text\(\s*TEXT\("(\w+)"\)', src))
    return lits, data, concat, fmts, tables, set(WORD.findall(src))


def table_ids(table, cache={}):
    if table not in cache:
        p = ROOT / 'Content/XW/Data' / (table + '.csv')
        ids = None
        if p.exists():
            ids = set()
            for line in read(p).splitlines():
                if line and not line.startswith('#'):
                    ids |= set(x.strip() for x in line.split(',')[:2])
        cache[table] = ids
    return cache[table]


def key_used(k, users):
    lits, data, concat, fmts, tables, srcwords = users
    if k in lits or k in data:
        return True
    parts = k.split('.')
    if len(parts) >= 3 and parts[0] in tables:
        ids = table_ids(parts[0])
        mid = '.'.join(parts[1:-1])
        if ids is None or mid in ids or parts[-2] in ids:
            return True
        # 代码可能改了大小写（颜色表的 #1c1614 读成 1C1614）
        return parts[-2] in srcwords or parts[-2] in data or parts[-2].lower() in {d.lower() for d in data if len(d) == len(parts[-2])}
    # 数据 Id + 字段（Id + TEXT(".Text")）：去掉最后一段是数据里的 Id，「.最后一段」是代码里的字面量
    if len(parts) >= 2 and '.'.join(parts[:-1]) in data and '.' + parts[-1] in lits:
        return True
    # 模板键的底（PickTemplateKey(D, TEXT("Doc.Demo.Report.Inner")) 再接一段）
    if any('.'.join(parts[:n]) in lits for n in range(len(parts) - 1, 1, -1)):
        return True
    # 拼接：代码里紧跟 + 的字面量是键的开头（「X.」整段或「UI.Person.Gate」这种半截）
    if any(k[:i] in concat for i in range(4, len(k))):
        return True
    for r in fmts:
        m = r.match(k)
        if m and (m.end() == len(k) or k[m.end()] == '.'):
            return True
    return False


def unused_text_keys(users):
    out = []
    for lang in LANGS:
        for k, (f, line) in text_keys(lang).items():
            if not key_used(k, users):
                out.append((lang, f, line, k))
    return out


def lang_mismatch():
    zh, ja = text_keys('zh-Hans'), text_keys('ja')
    out = [('ja', zh[k][0], k) for k in zh if k not in ja and zh[k][0] not in ONLY_SOURCE_LANG]
    out += [('zh-Hans', ja[k][0], k) for k in ja if k not in zh]
    return out


# --- 只写不读的字段 ---

FIELD_DECL = re.compile(r'^\t(?:UPROPERTY\([^)]*\)\s*)?(?:mutable\s+)?[A-Za-z_][\w:<>,\*& ]*?[\s\*&]([A-Za-z_]\w*)\s*(?:=[^;]*)?;\s*$')


def member_uses(clean):
    """一次扫出全部 .X / ->X：名字 → [读数, 写数]"""
    use = collections.defaultdict(lambda: [0, 0])
    rx = re.compile(r'(?:\.|->)([A-Za-z_]\w*)\b(\s*(?:[+\-*/|&]?=(?!=)|\+\+|--))?')
    for t in clean.values():
        for line in t.split('\n'):
            serial = '<<' in line
            for m in rx.finditer(line):
                if m.group(2):
                    use[m.group(1)][1] += 1
                elif not serial:
                    use[m.group(1)][0] += 1
    return use


def write_only_fields(raw, clean):
    use = member_uses(clean)
    out = []
    seen = set()
    for p, t in clean.items():
        if p.suffix != '.h':
            continue
        lines = raw[p].split('\n')
        for i, line in enumerate(t.split('\n')):
            m = FIELD_DECL.match(line)
            if not m or '(' in line.split('=')[0] or kept(lines, i):
                continue
            n = m.group(1)
            if n in seen or len(n) < 3:
                continue
            seen.add(n)
            reads, writes = use.get(n, (0, 0))
            if writes and not reads:
                out.append((p.relative_to(ROOT).as_posix(), i + 1, n, writes))
    return sorted(out)


def main():
    sys.stdout.reconfigure(encoding='utf-8')
    raw, clean = load_source()
    funcs = unused_functions(raw, clean)
    users = key_users(clean)
    keys = unused_text_keys(users)
    mism = lang_mismatch()
    fields = write_only_fields(raw, clean)
    if '--count' in sys.argv:
        print(f'find_unused: functions {len(funcs)} · text keys {len(keys)} · zh/ja mismatch {len(mism)} · write-only fields {len(fields)}')
        return
    print(f'Unused functions: {len(funcs)}  (lower bound; check each before deleting)')
    for f, n, name, kind in funcs:
        print(f'  {f}:{n}  {name}  [{kind}]')
    print(f'Unreferenced text keys: {len(keys)}')
    for lang, f, n, k in keys:
        print(f'  {lang}/{f}:{n}  {k}')
    print(f'zh/ja mismatch: {len(mism)}')
    for missing_in, f, k in mism:
        print(f'  missing in {missing_in}: {f}  {k}')
    print(f'Write-only fields (heuristic): {len(fields)}')
    for f, n, name, w in fields:
        print(f'  {f}:{n}  {name}  writes={w}')


if __name__ == '__main__':
    main()
