"""DevDocs 文档工具：检查卡片、生成注册表与框架图、取挂起号。

规则见 DevDocs/文档框架.md，用法见 DevDocs/4-Engineering/文档工具.md。

Usage:
  py -3 Scripts/devdocs.py                 检查 + 重新生成 _ 开头的文件
  py -3 Scripts/devdocs.py --check         只检查，不写文件（提交前钩子）；生成文件过期也算错
  py -3 Scripts/devdocs.py --next-issue    下一个 Q 号
  py -3 Scripts/devdocs.py --sync <msgfile>  提交信息钩子：改了系统认领的文件、卡没改 → 警告
  py -3 Scripts/devdocs.py --skips         列出写了 [doc-skip] 的提交
  py -3 Scripts/devdocs.py --ratchet       把代码耦合的现状记成新基线（只在耦合减少后用）

只用标准库。卡片头部是 YAML 的一个子集：`key: value`、`key: [a, b]`、`key:` 下接 `  - item`，
` #` 之后是注释（`Params.csv#Clamor` 里的 # 前面没有空格，不算注释）。
"""
import argparse
import csv
import fnmatch
import json
import os
import re
import subprocess
import sys
from collections import defaultdict
from pathlib import Path

# 未认领的代码单元、数据与文本表、Params.csv 的段算错误（2026-10-17 第 8 步打开）；资产目录始终是警告，等美术卡建起来
STRICT_CLAIMS = True

ROOT = Path(__file__).resolve().parent.parent
DOCS = ROOT / 'DevDocs'
SYS_DIR = DOCS / '2-Systems'
BONE_DIR = SYS_DIR / '0-Backbone'            # 骨架卡：代码逻辑的一条线（文档框架 4.9）
ART_DIR = DOCS / '3-Art'
VISUAL_DIR = ART_DIR / 'Visual'
UI_DIR = ART_DIR / 'UI'
FLOW_DIR = DOCS / '5-Flow'
SOURCE = ROOT / 'Source'
CONTENT = ROOT / 'Content'
CONTENT_XW = CONTENT / 'XW'
COMMANDS_H = SOURCE / 'XWCore' / 'Public' / 'World' / 'Commands.h'

# 系统分组（2026-10-23 自上而下重新设计：原来三横一竖的线作废）。编号是永久流水号，不随分组改
SYSTEM_LINES = ['COURT', 'STORY', 'ECON', 'GROWTH', 'SOCIETY', 'NATIONS', 'GODS', 'DRIVE', 'WORLD', 'META']
LINE_NAMES = {
    'COURT': '核心 · 教廷', 'STORY': '核心 · 剧情与记录',
    'ECON': '支撑 · 经济', 'GROWTH': '支撑 · 成长', 'SOCIETY': '支撑 · 人与社会',
    'NATIONS': '支撑 · 国与国', 'GODS': '支撑 · 诸神',
    'DRIVE': '驱动', 'WORLD': '底座 · 世界', 'META': '底座 · 元系统',
    'ART': '美术', 'UI': '界面',
}
LINE_TIERS = [('核心', ['COURT', 'STORY']), ('支撑', ['ECON', 'GROWTH', 'SOCIETY', 'NATIONS', 'GODS']),
              ('驱动', ['DRIVE']), ('底座', ['WORLD', 'META'])]
UNDRAWN_LINES = {'DRIVE', 'WORLD', 'META'}  # 人人都用，框架图上不画箭头
ID_RE = re.compile(r'^[A-Z]+\.[A-Za-z]+$')
LAYERS = [f'L{i}' for i in range(7)]
SYS_REFACTOR = ['保留', '重做', '删除', '待定']
UI_REFACTOR = ['保留', '合并', '重做', '待定']
SYS_STATUS = ['在跑', '部分', '未做']
BONE_STATUS = ['在跑', '部分', '未建']
BONE_MODES = ['读', '写', '读写']
ART_STATUS = ['占位', '替换中', '定稿']

SCALAR_FIELDS = {'id', 'name', 'line', 'layer', 'parent', 'refactor', 'redo', 'status', 'principle', 'backbone'}
# 系统卡兼骨架（2.0 合卡 P2，用户 2026-11-07 定骨架卡并进系统卡）：卡头 backbone: 主线 / 工具，另写 principle、read_api、write_api、legacy
BACKBONE_KINDS = ['主线', '工具']
REQUIRED = {
    'system': ['id', 'name', 'line', 'layer', 'code', 'data', 'refactor', 'status'],
    'ART': ['id', 'name', 'line', 'serves', 'status'],
    'UI': ['id', 'name', 'line', 'reads', 'code', 'refactor'],
    'BONE': ['id', 'name', 'line', 'principle', 'status', 'overlaps', 'modules', 'read_api', 'write_api', 'legacy'],
}
MODULES = ['XWCore', 'XW', 'XWEditorTools']

# 数据引用按这个顺序找文件；未认领检查的范围也是这几处
DATA_ROOTS = [CONTENT_XW / 'Data', CONTENT_XW / 'Text' / 'zh-Hans', CONTENT_XW / 'Text']
DATA_EXCLUDE = ['Data/Scenarios/*']        # 场景测试的数据，归测试，不归系统
ASSET_EXCLUDE_XW = {'Data', 'Text'}

COUPLING_BASELINE = SYS_DIR / 'coupling-baseline.json'
DRIVER_LAYERS = {'L5', 'L6'}               # 驱动与呈现：调用谁都合理，不计入耦合

GEN_HEADER = '<!-- 自动生成：py -3 Scripts/devdocs.py。勿手改，改卡片后重新生成 -->\n\n'
Q_RE = re.compile(r'\bQ-(\d{3,})\b')
ISSUE_LINE_RE = re.compile(r'^\s*-\s*Q-(\d{3,})\s*(?:·\s*(.*))?$')


# ---------------------------------------------------------------- 基础

class Report:
    def __init__(self):
        self.errors, self.warnings = [], []

    def error(self, where, msg):
        self.errors.append(f'{where}: {msg}')

    def warn(self, where, msg):
        self.warnings.append(f'{where}: {msg}')

    def claim(self, where, msg):
        (self.error if STRICT_CLAIMS else self.warn)(where, msg)


def rel(p):
    return Path(p).resolve().relative_to(ROOT).as_posix()


def read_text(p):
    return Path(p).read_text(encoding='utf-8-sig')


def split_list(val):
    return [x.strip() for x in val.strip()[1:-1].split(',') if x.strip()]


def parse_front(text):
    """返回 (头部 dict 或 None, 正文, 头部错误列表)。"""
    lines = text.splitlines()
    if not lines or lines[0].strip() != '---':
        return None, text, []
    end = next((i for i in range(1, len(lines)) if lines[i].strip() == '---'), None)
    if end is None:
        return None, text, ['头部没有结束的 ---']
    data, errs, key = {}, [], None
    for n, raw in enumerate(lines[1:end], start=2):
        line = re.sub(r'\s+#.*$', '', raw)
        if not line.strip() or line.lstrip().startswith('#'):
            continue
        m = re.match(r'^([A-Za-z_]+):\s*(.*)$', line)
        if m and not raw[:1].isspace():
            key, val = m.group(1), m.group(2).strip()
            if val.startswith('['):
                if not val.endswith(']'):
                    errs.append(f'第 {n} 行列表没闭合')
                data[key] = split_list(val + ']' if not val.endswith(']') else val)
            else:
                data[key] = val if val else []
        elif line.strip().startswith('- ') and key is not None:
            if not isinstance(data.get(key), list):
                errs.append(f'第 {n} 行：{key} 已经有值，不能再接列表项')
                continue
            data[key].append(line.strip()[2:].strip())
        else:
            errs.append(f'第 {n} 行看不懂：{raw.strip()}')
    for k in SCALAR_FIELDS:
        if isinstance(data.get(k), list):
            if data[k]:
                errs.append(f'{k} 应该是单个值')
            data[k] = ''
    return data, '\n'.join(lines[end + 1:]), errs


def section(body, title):
    """取 `## <title>` 这一节的正文行。"""
    out, inside = [], False
    for line in body.splitlines():
        if line.startswith('## '):
            inside = line[3:].strip().startswith(title)
            continue
        if inside:
            out.append(line)
    return out


def md_table(lines):
    """解析一节里的第一张 markdown 表，返回 (表头, 行列表)。"""
    rows = [l.strip() for l in lines if l.strip().startswith('|')]
    if len(rows) < 2:
        return [], []
    cells = lambda r: [c.strip() for c in r.strip('|').split('|')]
    return cells(rows[0]), [cells(r) for r in rows[2:]]


def node_id(card_id):
    return re.sub(r'\W', '_', card_id)


def label(text):
    return text.replace('"', "'")


# ---------------------------------------------------------------- 工程里有什么

def source_units():
    """{单元键: [文件]}。单元键 = 模块:Public/Private 之后的路径去掉扩展名；Tests 目录不算。"""
    units = defaultdict(list)
    for module in MODULES:
        mdir = SOURCE / module
        for f in sorted(mdir.rglob('*')):
            if f.suffix not in ('.h', '.cpp') or not f.is_file():
                continue
            parts = f.relative_to(mdir).parts
            if parts[0] not in ('Public', 'Private') or 'Tests' in parts:
                continue
            units[f'{module}:' + Path(*parts[1:]).with_suffix('').as_posix()].append(rel(f))
    return units


def data_files():
    """{Content/XW 之后的路径}：数据表与文本表（日文译文不算，跟着中文走）。"""
    out = set()
    for f in (CONTENT_XW / 'Data').rglob('*'):
        if f.is_file():
            out.add(f.relative_to(CONTENT_XW).as_posix())
    for f in (CONTENT_XW / 'Text').rglob('*'):
        if f.is_file() and 'ja' not in f.relative_to(CONTENT_XW / 'Text').parts[:1]:
            out.add(f.relative_to(CONTENT_XW).as_posix())
    return {p for p in out if not any(fnmatch.fnmatch(p, pat) for pat in DATA_EXCLUDE)}


# 编辑器在本机生成、不进库的目录（新克隆里没有），不要求美术卡认领
ASSET_EXCLUDE_ENGINE = {'Collections', 'Developers'}


def asset_dirs():
    """需要美术卡认领的资产目录（Content 下的路径，/Game 形式）。"""
    out = []
    for d in sorted(CONTENT_XW.iterdir()):
        if d.is_dir() and d.name not in ASSET_EXCLUDE_XW:
            out.append('/Game/XW/' + d.name)
    for d in sorted(CONTENT.iterdir()):
        if d.is_dir() and d.name != 'XW' and not d.name.startswith('__') and d.name not in ASSET_EXCLUDE_ENGINE:
            out.append('/Game/' + d.name)
    return out


def command_verbs():
    if not COMMANDS_H.exists():
        return None
    text = read_text(COMMANDS_H)
    m = re.search(r'enum class ECommandVerb[^{]*\{(.*?)\n\s*Num', text, re.S)
    if not m:
        return None
    return set(re.findall(r'^\s*([A-Z][A-Za-z0-9]*)\s*(?:=\s*[^,]+)?,', m.group(1), re.M))


def params_systems():
    p = CONTENT_XW / 'Data' / 'Params.csv'
    if not p.exists():
        return set()
    rows = [r for r in csv.reader(read_text(p).splitlines()) if r and not r[0].startswith('#')]
    return {r[0] for r in rows[1:] if r}


def text_keys(path):
    rows = [r for r in csv.reader(read_text(path).splitlines()) if r and not r[0].startswith('#')]
    return [r[0] for r in rows[1:] if r]


# ---------------------------------------------------------------- 读卡片

class Card:
    def __init__(self, path, data, body):
        self.path, self.data, self.body = path, data, body
        self.id = data.get('id', '')
        self.line = data.get('line', '')
        self.kind = 'system' if self.line in SYSTEM_LINES else self.line

    def get(self, k):
        v = self.data.get(k, [])
        return v if isinstance(v, list) else [v]

    @property
    def name(self):
        return self.data.get('name', '')


def load_cards(rep):
    cards = []
    for base in (SYS_DIR, ART_DIR):
        if not base.exists():
            continue
        for f in sorted(base.rglob('*.md')):
            if f.name.startswith('_'):
                continue
            data, body, errs = parse_front(read_text(f))
            for e in errs:
                rep.error(rel(f), e)
            if data is not None:
                cards.append(Card(f, data, body))
    return cards


# ---------------------------------------------------------------- 检查

def resolve_code(ref, units):
    m = re.match(r'^(\w+):\s*(.+)$', ref)
    if not m or m.group(1) not in MODULES:
        return None
    key = f'{m.group(1)}:{m.group(2).strip()}'
    return [u for u in units if fnmatch.fnmatch(u, key)]


def resolve_data(ref, files):
    path, _, anchor = ref.partition('#')
    path = path.strip()
    for root in DATA_ROOTS:
        prefix = root.relative_to(CONTENT_XW).as_posix() + '/'
        hits = [f for f in files if fnmatch.fnmatch(f, prefix + path)]
        if hits:
            return hits, anchor.strip()
    return [], anchor.strip()


def check(cards, rep):
    units, files = source_units(), data_files()
    by_id, claims = {}, defaultdict(set)   # claims: 单元键 / 数据路径 / 资产目录 → {卡 id}
    params_used = set()
    verbs = command_verbs()
    psys = params_systems()
    key_cache = {}

    for c in cards:
        where = rel(c.path)
        kind = c.kind if c.kind in REQUIRED else None
        if kind is None:
            rep.error(where, f'line「{c.line}」不合法，应为 {SYSTEM_LINES + ["ART", "UI", "BONE"]}')
            continue
        for k in REQUIRED[kind]:
            if k not in c.data:
                rep.error(where, f'缺必填字段 {k}')
        if not ID_RE.match(c.id):
            rep.error(where, f'id「{c.id}」格式应为「前缀.英文名」')
        elif kind != 'system' and not c.id.startswith(c.line + '.'):
            rep.error(where, f'id「{c.id}」要以「{c.line}.」开头')
        if c.id in by_id:
            rep.error(where, f'id「{c.id}」和 {rel(by_id[c.id].path)} 重复')
        by_id[c.id] = c
        expect_dir = {'ART': VISUAL_DIR, 'UI': UI_DIR, 'BONE': BONE_DIR}.get(c.line, SYS_DIR / c.line)
        if not c.path.resolve().is_relative_to(expect_dir.resolve()):
            rep.error(where, f'line 是 {c.line}，卡片应放在 {rel(expect_dir)}/')

        if kind == 'system':
            if c.data.get('layer') not in LAYERS:
                rep.error(where, f'layer「{c.data.get("layer")}」不合法，应为 L0~L6')
            if c.data.get('refactor') not in SYS_REFACTOR:
                rep.error(where, f'refactor 应为 {SYS_REFACTOR}')
            if c.data.get('status') not in SYS_STATUS:
                rep.error(where, f'status 应为 {SYS_STATUS}')
            if c.data.get('backbone') and c.data.get('backbone') not in BACKBONE_KINDS:
                rep.error(where, f'backbone 应为 {BACKBONE_KINDS}')
        elif kind == 'ART':
            if c.data.get('status') not in ART_STATUS:
                rep.error(where, f'status 应为 {ART_STATUS}')
        elif kind == 'UI':
            if c.data.get('refactor') not in UI_REFACTOR:
                rep.error(where, f'refactor 应为 {UI_REFACTOR}')
        elif kind == 'BONE':
            if c.data.get('status') not in BONE_STATUS:
                rep.error(where, f'status 应为 {BONE_STATUS}')
            for ref in c.get('modules'):
                if not resolve_code(ref, units):
                    rep.error(where, f'modules「{ref}」找不到文件')

        for ref in c.get('code'):
            hit = resolve_code(ref, units)
            if hit is None:
                rep.error(where, f'code「{ref}」格式应为「模块: 路径」，模块是 {MODULES}')
            elif not hit:
                rep.error(where, f'code「{ref}」找不到文件')
            for u in hit or []:
                claims[u].add(c.id)
        for field in ('data', 'text'):
            for ref in c.get(field):
                hits, anchor = resolve_data(ref, files)
                if not hits:
                    rep.error(where, f'{field}「{ref}」在 Content/XW/Data 或 Content/XW/Text 下找不到')
                for h in hits:
                    claims[h].add(c.id)
                if anchor and len(hits) == 1:
                    if hits[0].endswith('Data/Params.csv'):
                        params_used.add(anchor)
                        if anchor not in psys:
                            rep.error(where, f'Params.csv 里没有 System「{anchor}」')
                    elif hits[0].startswith('Text/') and hits[0].endswith('.csv'):
                        keys = key_cache.setdefault(hits[0], text_keys(CONTENT_XW / hits[0]))
                        pre = anchor.rstrip('*')
                        if not any(k.startswith(pre) for k in keys):
                            rep.error(where, f'{hits[0]} 里没有以「{pre}」开头的键')
        for ref in c.get('content'):
            p = CONTENT / ref.removeprefix('/Game/').strip('/')
            if not (p.is_dir() or p.with_suffix('.uasset').exists() or p.with_suffix('.umap').exists()):
                rep.error(where, f'content「{ref}」不存在')
            claims[ref.rstrip('/')].add(c.id)
        for ref in c.get('tools'):
            if not (ROOT / ref).exists():
                rep.error(where, f'tools「{ref}」不存在')
        if kind == 'UI' and verbs is not None:
            for v in c.get('issues'):
                if v not in verbs:
                    rep.error(where, f'issues「{v}」不是指令层的动词（Commands.h ECommandVerb）')

    # 引用
    sys_cards = {i: c for i, c in by_id.items() if c.kind == 'system'}
    for c in by_id.values():
        where = rel(c.path)
        refs = {'parent': c.get('parent'), 'upstream': c.get('upstream'), 'downstream': c.get('downstream'),
                'serves': c.get('serves'), 'reads': c.get('reads')}
        for field, ids in refs.items():
            for i in ids:
                if i and i not in sys_cards:
                    rep.error(where, f'{field}「{i}」不是已有的系统卡')
        for i in c.get('overlaps'):
            if i and i not in sys_cards:
                rep.error(where, f'overlaps「{i}」不是已有的系统卡')
        for i in c.get('opens') + c.get('assets'):
            if i and i not in by_id:
                rep.error(where, f'「{i}」不是已有的卡')
    for c in sys_cards.values():
        where = rel(c.path)
        for u in c.get('upstream'):
            if u in sys_cards:
                if c.id not in sys_cards[u].get('downstream'):
                    rep.warn(where, f'上游写了 {u}，但 {u} 的 downstream 没写 {c.id}')
                lu, lc = sys_cards[u].data.get('layer', ''), c.data.get('layer', '')
                if lu in LAYERS and lc in LAYERS and lu > lc:
                    rep.warn(where, f'{lc} 依赖了更上层的 {u}（{lu}），违反「层依赖只向下」')
        for d in c.get('downstream'):
            if d in sys_cards and c.id not in sys_cards[d].get('upstream'):
                rep.warn(where, f'下游写了 {d}，但 {d} 的 upstream 没写 {c.id}')

    # 未认领
    unclaimed = {
        'code': sorted(u for u in units if u not in claims),
        'data': sorted(f for f in files if f not in claims),
        'params': sorted(s for s in psys if s not in params_used) if 'Data/Params.csv' in claims else [],
        'assets': [d for d in asset_dirs()
                   if not any(k == d or k.startswith(d + '/') or d.startswith(k + '/') for k in claims if k.startswith('/Game/'))],
    }
    if unclaimed['code']:
        rep.claim('未认领', f'{len(unclaimed["code"])} 个代码单元没有卡认领（清单见 2-Systems/_Lookup.md）')
    if unclaimed['data']:
        rep.claim('未认领', f'{len(unclaimed["data"])} 张数据 / 文本表没有卡认领（清单见 2-Systems/_Lookup.md）')
    if unclaimed['params']:
        rep.claim('未认领', f'Params.csv 有 {len(unclaimed["params"])} 段没有卡认领（清单见 2-Systems/_Lookup.md）')
    if unclaimed['assets']:
        # 资产目录等美术卡建起来再升级（2026-10-17 用户定），在那之前一直是警告
        rep.warn('未认领', f'{len(unclaimed["assets"])} 个资产目录没有美术卡认领（清单见 2-Systems/_Lookup.md）')
    return by_id, claims, unclaimed, units


# ---------------------------------------------------------------- 骨架（代码逻辑一线）

def is_bone(c):
    """骨架：旧的骨架卡，或卡头写了 backbone 的系统卡"""
    return c.kind == 'BONE' or (c.kind == 'system' and bool(c.data.get('backbone')))


def bone_patterns(bone):
    """骨架卡的读 / 写 / 旧数入口 → [(正则, 类)]；入口按前缀匹配（`XWNetwork::Get` 也算 `GetCount`）"""
    out = []
    for field, kind in (('read_api', '读'), ('write_api', '写'), ('legacy', '旧')):
        for tok in bone.get(field):
            out.append((re.compile(r'(?<![A-Za-z0-9_])' + re.escape(tok)), kind))
    return out


def parse_backbones(c):
    """系统卡的 backbones 字段：「BONE.X: 读写」→ {BONE.X: 读写}"""
    out = {}
    for item in c.get('backbones'):
        bid, _, mode = item.partition(':')
        out[bid.strip()] = mode.strip()
    return out


def backbone_usage(cards):
    """{系统卡 id: {骨架 id: {'读', '写', '旧'}}}：扫系统卡认领的代码（去掉注释）"""
    units = source_units()
    bones = [c for c in cards if is_bone(c)]
    pats = {b.id: bone_patterns(b) for b in bones}
    usage = defaultdict(lambda: defaultdict(set))
    for c in cards:
        if c.kind != 'system':
            continue
        texts = []
        for ref in c.get('code'):
            for u in resolve_code(ref, units) or []:
                texts += [strip_comments(read_text(ROOT / f)) for f in units[u]]
        blob = '\n'.join(texts)
        for bid, ps in pats.items():
            for rx, kind in ps:
                if rx.search(blob):
                    usage[c.id][bid].add(kind)
    return usage


# 正文核对（2026-10-22 文档补同步 S8）：卡片正文里点名的代码标识符、数据表、场景要在仓库里找得到。
# 只认像代码的写法，避免把中文说明误报：带 `::` 的、F / E / XW 打头的大驼峰、.csv / .json 文件名。
# 同一行写了「原 / 删 / 取代 / 作废 / 改名 / 旧」的是在说历史，不查。都只报警告，不拦提交。
BODY_ID_RE = re.compile(r'^(?:[A-Za-z_]\w*::[A-Za-z_]\w*(?:::\w+)*|(?:F|E|XW)[A-Z][A-Za-z0-9]+|[\w.-]+\.(?:csv|json))$')
HISTORY_RE = re.compile(r'原|删|取代|作废|改名|旧')
SCENARIO_RE = re.compile(r'^[a-z0-9]{1,6}(?:-[a-z0-9]{1,4}){1,3}-[^\s`]*[\u4e00-\u9fff][^\s`]*$')


def repo_blob():
    """代码（含注释）、数据表、文字表、脚本拼成一段，供正文核对用"""
    parts = []
    for base, pats in ((SOURCE, ('*.h', '*.cpp', '*.cs')), (CONTENT_XW, ('*.csv', '*.json')), (ROOT / 'Scripts', ('*.py',))):
        if base.exists():
            for pat in pats:
                for f in base.rglob(pat):
                    try:
                        parts.append(f.read_text(encoding='utf-8-sig', errors='ignore'))
                    except OSError:
                        pass
    return '\n'.join(parts)


def check_body_refs(cards, rep):
    blob = repo_blob()
    files = {f.name for base in (CONTENT, SOURCE, ROOT / 'Saved' / 'XW', ROOT / 'Scripts') if base.exists() for f in base.rglob('*') if f.is_file()}
    scen_dir = CONTENT_XW / 'Data' / 'Scenarios'
    scenarios = [f.stem for f in scen_dir.glob('*.json')] if scen_dir.exists() else []
    canon = sorted((DOCS / '1-Canon').glob('*.md')) if (DOCS / '1-Canon').exists() else []
    targets = [(rel(c.path), c.body) for c in cards] + [(rel(p), read_text(p)) for p in canon]
    for where, body in targets:
        missing, bad_scen = set(), set()
        for line in body.splitlines():
            if HISTORY_RE.search(line):
                continue
            for tok in re.findall(r'`([^`\n]+)`', line):
                tok = tok.strip()
                if SCENARIO_RE.match(tok):
                    if not any(s.startswith(tok) for s in scenarios):
                        bad_scen.add(tok)
                    continue
                for part in re.split(r'[\s/,|()=<>+]+', tok):
                    part = part.strip('.:;#*')
                    if not BODY_ID_RE.match(part):
                        continue
                    if part.endswith(('.csv', '.json')):
                        if Path(part).name not in files:
                            missing.add(part)
                    elif part not in blob and part.split('::')[-1] not in blob:
                        missing.add(part)
        if missing:
            rep.warn(where, f'正文写的 {", ".join(sorted(missing))} 在代码与数据里找不到：改了名或删了就改卡')
        if bad_scen:
            rep.warn(where, f'正文写的场景 {", ".join(sorted(bad_scen))} 不存在')


def check_backbones(cards, usage, rep):
    bone_ids = {c.id for c in cards if is_bone(c)}
    system_ids = {c.id for c in cards if c.kind == 'system'}
    for b in cards:   # 骨架卡的 exempt：这些系统卡本身就是骨架的底层，用到旧数不算违例（2026-10-19）
        if is_bone(b):
            for eid in b.get('exempt'):
                if eid not in system_ids:
                    rep.error(rel(b.path), f'exempt「{eid}」不是已有的系统卡')
    # legacy 里的旧数在代码里已经没有了：该从骨架卡删掉（2026-10-22 S8；KeepByRank、GetGrowthMultiplier 删了几天卡上还挂着）
    units = source_units()
    code = '\n'.join(strip_comments(read_text(ROOT / f)) for fs in units.values() for f in fs)
    for b in cards:
        if is_bone(b):
            for tok in b.get('legacy'):
                if not re.search(r'(?<![A-Za-z0-9_])' + re.escape(tok), code):
                    rep.warn(rel(b.path), f'legacy「{tok}」在代码里已经没有了，从卡头和「旧数」一行删掉')
    for c in cards:
        if c.kind != 'system':
            continue
        where = rel(c.path)
        declared = parse_backbones(c)
        for bid, mode in declared.items():
            if bid == c.id:
                rep.error(where, f'backbones 不用写自己（{bid}）')
            elif bid not in bone_ids:
                rep.error(where, f'backbones「{bid}」不是已有的骨架（骨架卡或卡头写了 backbone 的系统卡）')
            elif mode not in BONE_MODES:
                rep.error(where, f'backbones「{bid}: {mode}」的读写应为 {BONE_MODES}')
        for bid in bone_ids:
            if bid == c.id:
                continue
            used = usage[c.id].get(bid, set()) & {'读', '写'}
            want = ''.join(k for k in ('读', '写') if k in used)
            have = declared.get(bid, '')
            if want and not have:
                rep.warn(where, f'代码{want}了骨架 {bid}，卡头 backbones 没写')
            elif have and want and set(want) - set(have):
                rep.warn(where, f'代码{want}了骨架 {bid}，卡头只写了「{have}」')


def check_redo_flags(cards, rep):
    """C0-16 不做两遍：挂起里定了要重构 / 重写 / 重做，卡头却还标「保留」→ 警告（2026-10-18 剧情引擎 Q-076 就是这样漏的）"""
    for c in cards:
        if c.kind != 'system' or c.data.get('refactor') != '保留':
            continue
        for line in section(c.body, '挂起'):
            if ISSUE_LINE_RE.match(line) and re.search(r'重构|重写|(?:体系|系统|整体|全部)\S{0,6}重做', line):
                rep.warn(rel(c.path), f'挂起里写着要重构 / 重写（{line.strip()[:40]}…），卡头 refactor 还是「保留」：定了要重写就改成「重做」并在计划表加一行（C0-16）')
                break


def check_code_flows(rep):
    """资源链守门（第一版落地 L9c-E3）：代码里往关系网络、持有的账、信仰写入的地方，没进 Scripts/econ/code_flows.csv 的报警告"""
    import importlib.util
    path = ROOT / 'Scripts' / 'econ' / 'build_db.py'
    snap = ROOT / 'Scripts' / 'econ' / 'code_flows.csv'
    if not path.exists() or not snap.exists():
        return
    spec = importlib.util.spec_from_file_location('xw_econ_build_db', path)
    mod = importlib.util.module_from_spec(spec)
    spec.loader.exec_module(mod)
    import csv as _csv
    known = set()
    with open(snap, encoding='utf-8-sig') as fh:
        for r in _csv.DictReader(fh):
            known.add((r['File'], r['Write'], r['Pool'], r['Reason']))
    new = sorted(set((f, w, p, r) for f, _, w, p, r, _ in mod.scan_code_writes()) - known)
    for f, w, p, r in new[:20]:
        rep.warn(f, f'资源链：新的写入 {w} 写 {p}（原因 {r or "-"}）没进 Scripts/econ/code_flows.csv：跑 py -3 Scripts/econ/build_db.py --snapshot')
    if len(new) > 20:
        rep.warn('Scripts/econ/code_flows.csv', f'另有 {len(new) - 20} 处新的写入没进快照')


def check_redo_steps(cards, rep):
    """卡头 refactor 和计划表对上（2026-10-23 用户定：重做做完了卡头还写「重做」的有 30 张）：
    refactor 是「重做 / 删除」的要写 redo（计划表的哪一步，如「补完 C5」，或「未排期」）；那一步在计划表里标了「完成」就报错——
    做完了就把 refactor 改成「保留」（或把 redo 改成后面还没做的那一步）；refactor 是「保留」还写着 redo 的报警告"""
    plans = {}
    for c in cards:
        if c.kind != 'system':
            continue
        where = rel(c.path)
        mark, step = c.data.get('refactor'), (c.data.get('redo') or '').strip()
        if mark not in ('重做', '删除'):
            if step:
                rep.warn(where, f'refactor 是「{mark}」，卡头还写着 redo: {step}：没有要做的重做就删掉这一行')
            continue
        if not step:
            rep.error(where, f'refactor 是「{mark}」，卡头要写 redo：等计划表的哪一步（如「补完 C5」），没排进计划表写「未排期」')
            continue
        if step == '未排期':
            continue
        parts = step.split()
        if len(parts) != 2:
            rep.error(where, f'redo: {step} 要写成「计划名 步号」（如「补完 C5」）或「未排期」')
            continue
        name, sid = parts
        if name not in plans:
            f = DOCS / '5-Flow' / 'Plans' / f'{name}.md'
            rows = None
            if f.exists():
                rows = {}
                for line in f.read_text(encoding='utf-8').splitlines():
                    cells = [x.strip() for x in line.strip().strip('|').split('|')]
                    if line.startswith('| ') and len(cells) >= 2:
                        rows.setdefault(cells[0], cells[-1])
            plans[name] = rows
        rows = plans[name]
        if rows is None:
            rep.error(where, f'redo: {step} 指的计划表 Plans/{name}.md 不存在')
        elif sid not in rows:
            rep.error(where, f'redo: {step} 在 Plans/{name}.md 里找不到这一步')
        elif rows[sid].startswith('完成'):
            rep.error(where, f'redo: {step} 那一步已经完成，卡头 refactor 还是「{mark}」：重做做完了就改成「保留」（并删掉 redo），还有后续就把 redo 改成那一步')


def gen_backbones(cards, usage, here):
    bones = sorted((c for c in cards if is_bone(c)), key=lambda b: b.id)
    systems = sorted((c for c in cards if c.kind == 'system'), key=lambda c: c.id)
    out = ['# 骨架 × 系统卡\n\n',
           '代码逻辑一线（骨架）与游戏逻辑一线（系统卡）的交叉（`文档框架.md` 4.9）。格子：卡头声明的读写；',
           '「旧」= 代码还在用这个骨架要替换掉的旧数 / 旧读法（准则的待改项）；「例外」= 骨架卡 `exempt` 里登记的底层，用到旧数不算违例；⚠️ = 代码与卡头不一致。\n\n',
           '## 骨架\n\n| 骨架 | 准则 | 状态 | 重叠的系统卡 | 声明读写的卡 | 还在用旧数的卡 | 例外 |\n| --- | --- | --- | --- | --- | --- | --- |\n']
    for b in bones:
        users = sum(1 for c in systems if b.id in parse_backbones(c))
        exempt = set(b.get('exempt'))
        legacy = sum(1 for c in systems if '旧' in usage[c.id].get(b.id, set()) and c.id not in exempt)
        out.append(f'| [{b.name}]({link(b, here)}){"（工具）" if b.data.get("backbone") == "工具" else ""} | `{b.data.get("principle")}` | {b.data.get("status")} | '
                   f'{"、".join(b.get("overlaps")) or "—"} | {users} | {legacy} | {len(exempt) or "—"} |\n')
    out.append('\n## 交叉表\n\n| 系统卡 | ' + ' | '.join(b.name for b in bones) + ' |\n| --- |' + ' --- |' * len(bones) + '\n')
    for c in systems:
        declared = parse_backbones(c)
        row, any_cell = [], False
        for b in bones:
            used = usage[c.id].get(b.id, set())
            have = declared.get(b.id, '')
            want = ''.join(k for k in ('读', '写') if k in used)
            cell = have
            if want and set(want) - set(have):
                cell += f'⚠️{want}'
            if '旧' in used:
                cell += ('·' if cell else '') + ('例外' if c.id in b.get('exempt') else '旧')
            if c.id in b.get('overlaps') or c.id == b.id:
                cell = ('本身·' + cell) if cell else '本身'
            any_cell |= bool(cell)
            row.append(cell)
        if any_cell:
            out.append(f'| [{c.id}]({link(c, here)}) | ' + ' | '.join(row) + ' |\n')
    return ''.join(out)


def draft_backbones(cards, usage):
    """给还没有 backbones 字段的系统卡按代码引用写初稿（插在 refactor 之前）"""
    n = 0
    for c in cards:
        if c.kind != 'system' or 'backbones' in c.data:
            continue
        used = usage.get(c.id, {})
        items = []
        for bid in sorted(used):
            mode = ''.join(k for k in ('读', '写') if k in used[bid])
            if mode:
                items.append(f'  - {bid}: {mode}')
        text = read_text(c.path)
        nl = '\r\n' if '\r\n' in text else '\n'
        field = ('backbones:' + nl + nl.join(items)) if items else 'backbones: []'
        new = re.sub(r'(?m)^refactor:', field.replace('\\', '\\\\') + nl + 'refactor:', text, count=1)
        if new != text:
            c.path.write_bytes(new.encode('utf-8'))
            n += 1
    print(f'backbones 初稿写进 {n} 张系统卡')


# ---------------------------------------------------------------- 挂起

def collect_issues(cards, rep):
    issues, seen = [], {}
    for c in cards:
        for line in section(c.body, '挂起'):
            m = ISSUE_LINE_RE.match(line)
            if not m:
                if Q_RE.search(line):
                    rep.error(rel(c.path), f'挂起行格式应为「- Q-012 · 标题 · 状态 · (旧 H-1)」：{line.strip()}')
                continue
            num = int(m.group(1))
            if num in seen:
                rep.error(rel(c.path), f'Q-{num:03d} 和 {seen[num]} 重复')
            seen[num] = rel(c.path)
            parts = [p.strip() for p in (m.group(2) or '').split('·')]
            issues.append({'num': num, 'card': c, 'title': parts[0] if parts else '',
                           'status': parts[1] if len(parts) > 1 else '', 'note': ' · '.join(parts[2:])})
    # Q-Closed 只认「- Q-」开头的行，H-to-Q 只认表格行（说明文字里的示例号不算）
    really_closed = flow_numbers('Q-Closed.md', r'^\s*-\s*Q-')
    mapped = flow_numbers('H-to-Q.md', r'^\s*\|')
    closed = (really_closed | mapped) - {i['num'] for i in issues}
    return issues, closed, really_closed


def flow_numbers(name, line_pat):
    p = FLOW_DIR / name
    if not p.exists():
        return set()
    # 一行只认第一个 Q 号：说明里的「并入 Q-068」不算关掉 Q-068
    out = set()
    for line in read_text(p).splitlines():
        if re.match(line_pat, line):
            m = Q_RE.search(line)
            if m:
                out.add(int(m.group(1)))
    return out


def check_code_q_refs(issues, closed, really_closed, rep):
    open_nums = {i['num'] for i in issues}
    for f in sorted(SOURCE.rglob('*')):
        if f.suffix not in ('.h', '.cpp', '.cs') or not f.is_file():
            continue
        for n, line in enumerate(read_text(f).splitlines(), 1):
            for m in Q_RE.finditer(line):
                num = int(m.group(1))
                if num in really_closed:
                    rep.warn(f'{rel(f)}:{n}', f'引用的 Q-{num:03d} 已关闭，注释该更新了')
                elif num not in open_nums and num not in closed:
                    rep.error(f'{rel(f)}:{n}', f'引用的 Q-{num:03d} 不存在')


def next_issue(cards):
    rep = Report()
    issues, closed, _ = collect_issues(cards, rep)
    used = {i['num'] for i in issues} | closed
    return f'Q-{(max(used) + 1 if used else 1):03d}'


# ---------------------------------------------------------------- 代码耦合

def strip_comments(text):
    return re.sub(r'//[^\n]*|/\*.*?\*/', '', text, flags=re.S)


def code_coupling(cards):
    """按命名空间函数调用（`XWxxx::`）扫出系统之间的代码依赖：{调用方: {被调方: {命名空间}}}。

    命名空间归属 = 声明它的头文件被哪张卡认领。没算 FXWWorld 的成员函数和只读类型，是下限。
    """
    units = source_units()
    unit_card = {}
    for c in cards:
        for ref in c.get('code'):
            for u in resolve_code(ref, units) or []:
                unit_card[u] = c.id
    ns_owner, texts = {}, defaultdict(list)
    for u in sorted(units):
        if u not in unit_card:
            continue
        for f in units[u]:
            raw = read_text(ROOT / f)
            if f.endswith('.h'):
                for n in re.findall(r'^\s*namespace\s+(XW\w+)', raw, re.M):
                    ns_owner.setdefault(n, unit_card[u])
            texts[u].append(strip_comments(raw))
    edges = defaultdict(lambda: defaultdict(set))
    for u, ts in texts.items():
        src = unit_card[u]
        for t in ts:
            for n in set(re.findall(r'\b(XW\w+)::', t)):
                dst = ns_owner.get(n)
                if dst and dst != src:
                    edges[src][dst].add(n)
    return edges


def strongly_connected(graph):
    index, low, stack, on, out, counter = {}, {}, [], set(), [], [0]

    def visit(v):
        index[v] = low[v] = counter[0]
        counter[0] += 1
        stack.append(v)
        on.add(v)
        for w in sorted(graph.get(v, ())):
            if w not in index:
                visit(w)
                low[v] = min(low[v], low[w])
            elif w in on:
                low[v] = min(low[v], index[w])
        if low[v] == index[v]:
            comp = []
            while True:
                w = stack.pop()
                on.discard(w)
                comp.append(w)
                if w == v:
                    break
            if len(comp) > 1:
                out.append(sorted(comp))

    sys.setrecursionlimit(max(10000, sys.getrecursionlimit()))
    for v in sorted(graph):
        if v not in index:
            visit(v)
    return sorted(out, key=lambda c: (-len(c), c))


def analyze_coupling(cards, edges):
    by_id = {c.id: c for c in cards}
    layer = lambda i: by_id[i].data.get('layer', '') if by_id[i].kind == 'system' else 'L6'
    driver_edges, core = 0, defaultdict(set)
    upward, undeclared = [], defaultdict(list)
    for s, ts in edges.items():
        for t, via in ts.items():
            if layer(s) in DRIVER_LAYERS:
                driver_edges += 1
                continue
            core[s].add(t)
            if layer(t) in LAYERS and layer(s) in LAYERS and layer(t) > layer(s):
                upward.append((s, t, via))
            if by_id[s].kind == 'system' and t not in by_id[s].get('upstream'):
                undeclared[s].append(t)
    mutual = sorted({tuple(sorted((s, t))) for s in core for t in core[s] if s in core.get(t, ())})
    cycles = strongly_connected(core)
    metrics = {
        'mutual_pairs': len(mutual),
        'largest_cycle': len(cycles[0]) if cycles else 0,
        'upward_calls': len(upward),
        'rule_edges': sum(len(v) for v in core.values()),
    }
    return {'edges': edges, 'core': core, 'driver_edges': driver_edges, 'upward': sorted(upward),
            'mutual': mutual, 'cycles': cycles, 'undeclared': undeclared, 'metrics': metrics}


METRIC_NAMES = {
    'mutual_pairs': '互相调用（对）',
    'largest_cycle': '最大的环（个系统）',
    'upward_calls': '向上层调用（条）',
    'rule_edges': '规则层之间的调用（条）',
}


def check_coupling(cp, rep):
    if not COUPLING_BASELINE.exists():
        return
    base = json.loads(read_text(COUPLING_BASELINE))
    for k, v in cp['metrics'].items():
        if k in base and v > base[k]:
            rep.warn('代码耦合', f'{METRIC_NAMES[k]} 从基线 {base[k]} 涨到 {v}；只许降不许升（明细见 2-Systems/_Coupling.md）')


def gen_coupling(cards, cp, here):
    by_id = {c.id: c for c in cards}
    fmt = lambda i: f'[{i}]({link(by_id[i], here)})'
    base = json.loads(read_text(COUPLING_BASELINE)) if COUPLING_BASELINE.exists() else {}
    out = ['# 代码耦合\n\n',
           '脚本扫描代码里的命名空间函数调用（`XWxxx::`）得出：设计依赖写在卡片 `upstream`，这里是代码的实际情况，两者的差就是解耦清单。',
           '没算 `FXWWorld` 的成员函数和只读类型，是下限。驱动与呈现层（`L5` / `L6`）调用谁都合理，不计入耦合。\n\n',
           '## 汇总\n\n| 指标 | 现在 | 基线 |\n| --- | --- | --- |\n']
    for k, name in METRIC_NAMES.items():
        out.append(f'| {name} | {cp["metrics"][k]} | {base.get(k, "—")} |\n')
    out.append(f'| 驱动与呈现层发出的调用（不计） | {cp["driver_edges"]} | — |\n')
    out.append('\n指标只许降不许升：涨了 `devdocs.py` 会警告；降了之后跑 `py -3 Scripts/devdocs.py --ratchet` 记成新基线。\n')

    out.append(f'\n## 互相调用（{len(cp["mutual"])} 对）\n\n')
    if cp['mutual']:
        out.append('| 系统 A | 系统 B | A 调 B 经由 | B 调 A 经由 |\n| --- | --- | --- | --- |\n')
        for a, b in cp['mutual']:
            ab = '、'.join(f'`{n}`' for n in sorted(cp['edges'][a][b]))
            ba = '、'.join(f'`{n}`' for n in sorted(cp['edges'][b][a]))
            out.append(f'| {fmt(a)} | {fmt(b)} | {ab} | {ba} |\n')
    else:
        out.append('（无）\n')

    out.append(f'\n## 向上层调用（{len(cp["upward"])} 条）\n\n')
    if cp['upward']:
        out.append('按卡片的 `layer` 判断；层本身在第 4 步还会调整。\n\n| 调用方 | 层 | 被调方 | 层 | 经由 |\n| --- | --- | --- | --- | --- |\n')
        for s, t, via in cp['upward']:
            out.append(f'| {fmt(s)} | {by_id[s].data.get("layer", "")} | {fmt(t)} | {by_id[t].data.get("layer", "")} | '
                       f'{"、".join(f"`{n}`" for n in sorted(via))} |\n')
    else:
        out.append('（无）\n')

    out.append(f'\n## 环（{len(cp["cycles"])} 个）\n\n')
    if cp['cycles']:
        for i, comp in enumerate(cp['cycles'], 1):
            out.append(f'{i}. **{len(comp)} 个系统**：{"、".join(comp)}\n')
    else:
        out.append('（无）\n')

    out.append('\n## 每个系统\n\n| 系统 | 调用（规则层） | 被调用（规则层） | 代码有、设计没声明 |\n| --- | --- | --- | --- |\n')
    called_by = defaultdict(set)
    for s, ts in cp['core'].items():
        for t in ts:
            called_by[t].add(s)
    for c in sorted(cards, key=lambda c: c.id):
        if c.kind != 'system':
            continue
        calls, by = sorted(cp['core'].get(c.id, ())), sorted(called_by.get(c.id, ()))
        und = sorted(cp['undeclared'].get(c.id, ()))
        out.append(f'| {fmt(c.id)} | {"、".join(calls) or "—"} | {"、".join(by) or "—"} | {len(und) or "—"} |\n')
    return ''.join(out)


# ---------------------------------------------------------------- 生成

def link(card, here):
    a = Path(rel(card.path))
    b = Path(rel(here)).parent
    try:
        return a.relative_to(b).as_posix()
    except ValueError:
        up = len(b.relative_to('DevDocs').parts)
        return '../' * up + a.relative_to('DevDocs').as_posix()


def by_line(cards, line):
    return sorted((c for c in cards if c.line == line), key=lambda c: c.id)


def gen_registry(cards, here):
    out = ['# 系统注册表\n', '每个系统一行。改卡片头部，不改这里。\n']
    for line in SYSTEM_LINES:
        cs = by_line(cards, line)
        out.append(f'\n## {line} · {LINE_NAMES[line]}（{len(cs)}）\n')
        if not cs:
            out.append('\n（还没有卡片）\n')
            continue
        out.append('\n| Id | 名称 | 层 | 父 | 代码 | 数据 | 重构 | 状态 |\n| --- | --- | --- | --- | --- | --- | --- | --- |\n')
        for c in cs:
            out.append(f'| [{c.id}]({link(c, here)}) | {c.name} | {c.data.get("layer", "")} | {c.data.get("parent", "")} | '
                       f'{"<br>".join(c.get("code"))} | {"<br>".join(c.get("data"))} | {c.data.get("refactor", "")} | {c.data.get("status", "")} |\n')
    return ''.join(out)


def mermaid_classes():
    return ('  classDef redo fill:#fde2c8,stroke:#d9822b\n'
            '  classDef drop fill:#eeeeee,stroke:#999999,stroke-dasharray:4 3,color:#777777\n'
            '  classDef tbd stroke-dasharray:4 3\n')


def refactor_class(c):
    return {'重做': 'redo', '删除': 'drop', '待定': 'tbd'}.get(c.data.get('refactor', ''), '')


def gen_overview(cards):
    sys_cards = {c.id: c for c in cards if c.kind == 'system'}
    edges = defaultdict(int)
    for c in sys_cards.values():
        for u in c.get('upstream'):
            src = sys_cards.get(u)
            if src and src.line != c.line and src.line not in UNDRAWN_LINES and c.line not in UNDRAWN_LINES:
                edges[(src.line, c.line)] += 1
    out = ['# 系统总框架图\n\n',
           '四档十组和组之间的依赖。箭头从被依赖的组指向依赖它的组，数字是跨组依赖的条数。\n',
           '驱动与底座人人都用，不画箭头。分组的来历见 `DevDocs/5-Flow/Plans/_Done/自上而下重新设计.md`，玩法见 `DevDocs/1-Canon/游戏设计总纲.md`。\n\n',
           '```mermaid\nflowchart TB\n']
    for i, (tier, lines) in enumerate(LINE_TIERS):
        out.append(f'  subgraph T{i}["{tier}"]\n    direction LR\n')
        for line in lines:
            out.append(f'    {line}["{LINE_NAMES[line]}<br/>{len(by_line(cards, line))} 个系统"]\n')
        out.append('  end\n')
    out.append(''.join(f'  T{i} ~~~ T{i + 1}\n' for i in range(len(LINE_TIERS) - 1)))
    for (a, b), n in sorted(edges.items()):
        out.append(f'  {a} -->|{n}| {b}\n')
    out.append('```\n')
    return ''.join(out)


def gen_line_map(cards, line):
    sys_cards = {c.id: c for c in cards if c.kind == 'system'}
    mine = by_line(cards, line)
    ids = {c.id for c in mine}
    children = defaultdict(list)
    for c in mine:
        p = c.data.get('parent', '')
        children[p if p in ids else ''].append(c)

    out = [f'# {line} · {LINE_NAMES[line]} · 框架图\n\n',
           '框套框是父子系统；箭头从被依赖的系统指向依赖它的系统。虚线圆是别的组。',
           '橙色 = 重做，灰色虚线 = 删除，虚线框 = 待定。\n\n']
    if not mine:
        return ''.join(out) + '（还没有卡片）\n'
    out.append('```mermaid\nflowchart LR\n')

    def emit(c, depth):
        pad = '  ' * depth
        if children.get(c.id):
            out.append(f'{pad}subgraph G_{node_id(c.id)}["{label(c.name)}"]\n')
            out.append(f'{pad}  {node_id(c.id)}["{label(c.name)}<br/>{c.id}"]\n')
            for ch in children[c.id]:
                emit(ch, depth + 1)
            out.append(f'{pad}end\n')
        else:
            out.append(f'{pad}{node_id(c.id)}["{label(c.name)}<br/>{c.id}"]\n')

    for c in children['']:
        emit(c, 1)
    externals = set()
    for c in mine:
        for u in c.get('upstream'):
            src = sys_cards.get(u)
            if not src:
                continue
            if src.line == line:
                out.append(f'  {node_id(u)} --> {node_id(c.id)}\n')
            elif src.line not in UNDRAWN_LINES or line in UNDRAWN_LINES:
                externals.add(src.line)
                out.append(f'  X_{src.line} -.-> {node_id(c.id)}\n')
        for d in c.get('downstream'):
            dst = sys_cards.get(d)
            if dst and dst.line != line and (dst.line not in UNDRAWN_LINES or line in UNDRAWN_LINES):
                externals.add(dst.line)
                out.append(f'  {node_id(c.id)} -.-> X_{dst.line}\n')
    for e in sorted(externals):
        out.append(f'  X_{e}(("{e}"))\n')
    out.append(mermaid_classes())
    for c in mine:
        cls = refactor_class(c)
        if cls:
            out.append(f'  class {node_id(c.id)} {cls}\n')
    out.append('```\n')
    return ''.join(out)


def gen_lookup(cards, claims, unclaimed, units, here):
    by_id = {c.id: c for c in cards}
    fmt = lambda ids: '、'.join(f'[{i}]({link(by_id[i], here)})' for i in sorted(ids))
    out = ['# 反查表\n\n', '给一个文件，查它属于哪个系统。\n']
    code = sorted(k for k in claims if ':' in k and not k.startswith('/Game/'))
    data = sorted(k for k in claims if ':' not in k and not k.startswith('/Game/'))
    assets = sorted(k for k in claims if k.startswith('/Game/'))
    for title, keys in (('代码', code), ('数据与文本表（Content/XW/ 之后的路径）', data), ('资产目录', assets)):
        out.append(f'\n## {title}\n\n')
        if not keys:
            out.append('（无）\n')
            continue
        out.append('| 文件 | 卡片 |\n| --- | --- |\n')
        for k in keys:
            out.append(f'| `{k}` | {fmt(claims[k])} |\n')
    out.append('\n## 未认领\n\n')
    if STRICT_CLAIMS:
        out.append('代码单元、数据与文本表、Params.csv 的段没有卡认领算错误（2026-10-17 第 8 步起）；资产目录等美术卡建起来之前算警告。\n')
    else:
        out.append('现在算警告。梳理完成后（文档框架第十节第 8 步）全部升级为错误。\n')
    for title, key in (('代码单元', 'code'), ('数据与文本表', 'data'), ('Params.csv 的段', 'params'), ('资产目录', 'assets')):
        items = unclaimed[key]
        out.append(f'\n### {title}（{len(items)}）\n\n')
        out.append('（无）\n' if not items else ''.join(f'- `{i}`\n' for i in items))
    return ''.join(out)


def gen_refactor(cards, here):
    out = ['# 重构清单\n\n', '按系统卡的 `refactor` 分组。系统重构阶段的待办从这里取。\n']
    for mark in ['重做', '删除', '待定', '保留']:
        cs = sorted((c for c in cards if c.kind == 'system' and c.data.get('refactor') == mark), key=lambda c: c.id)
        out.append(f'\n## {mark}（{len(cs)}）\n\n')
        out.append('（无）\n' if not cs else ''.join(f'- [{c.id}]({link(c, here)}) {c.name} · {c.data.get("status", "")}' + (f' · 等 {c.data.get("redo")}' if c.data.get('redo') else '') + '\n' for c in cs))
    return ''.join(out)


def gen_assets(cards, here):
    arts = by_line(cards, 'ART')
    out = ['# 资产进度看板\n\n', '每张美术卡一行；「清单」一节的表按「状态」列计数。\n\n']
    if not arts:
        return ''.join(out) + '（还没有卡片）\n'
    out.append('| 卡片 | 名称 | 整体状态 | 占位 | 替换中 | 定稿 | 服务系统 |\n| --- | --- | --- | --- | --- | --- | --- |\n')
    for c in arts:
        head, rows = md_table(section(c.body, '清单'))
        counts = defaultdict(int)
        if '状态' in head:
            k = head.index('状态')
            for r in rows:
                if k < len(r):
                    counts[r[k]] += 1
        out.append(f'| [{c.id}]({link(c, here)}) | {c.name} | {c.data.get("status", "")} | {counts["占位"]} | {counts["替换中"]} | '
                   f'{counts["定稿"]} | {"、".join(c.get("serves"))} |\n')
    return ''.join(out)


def gen_ui_map(cards):
    uis = by_line(cards, 'UI')
    out = ['# 界面跳转图\n\n', '箭头 = 能从这个界面打开那个界面（界面卡的 `opens`）。橙色 = 重做，虚线框 = 待定。\n\n']
    if not uis:
        return ''.join(out) + '（还没有卡片）\n'
    out.append('```mermaid\nflowchart LR\n')
    for c in uis:
        out.append(f'  {node_id(c.id)}["{label(c.name)}<br/>{c.id}"]\n')
    for c in uis:
        for o in c.get('opens'):
            out.append(f'  {node_id(c.id)} --> {node_id(o)}\n')
    out.append(mermaid_classes())
    for c in uis:
        cls = refactor_class(c)
        if cls:
            out.append(f'  class {node_id(c.id)} {cls}\n')
    out.append('```\n')
    return ''.join(out)


def gen_coverage(cards, here):
    by_id = {c.id: c for c in cards}
    shown, served = defaultdict(list), defaultdict(list)
    for c in cards:
        if c.line == 'UI':
            for r in c.get('reads'):
                shown[r].append(c.id)
        if c.line == 'ART':
            for s in c.get('serves'):
                served[s].append(c.id)
    fmt = lambda ids: '、'.join(f'[{i}]({link(by_id[i], here)})' for i in sorted(ids)) or '—'
    out = ['# 呈现覆盖\n\n', '每个系统被哪些界面展示、用了哪些美术资产。重构 → 视觉 → UI 三个阶段之间的交接单。\n\n',
           '| 系统 | 线 | 状态 | 重构 | 界面 | 美术 | 提示 |\n| --- | --- | --- | --- | --- | --- | --- |\n']
    syss = sorted((c for c in cards if c.kind == 'system'), key=lambda c: (SYSTEM_LINES.index(c.line), c.id))
    if not syss:
        return ''.join(out[:2]) + '（还没有系统卡）\n'
    for c in syss:
        flags = []
        if c.data.get('status') == '在跑' and not shown[c.id]:
            flags.append('没有界面展示')
        if c.data.get('refactor') == '删除' and shown[c.id]:
            flags.append('系统要删，界面要连带改')
        out.append(f'| [{c.id}]({link(c, here)}) | {c.line} | {c.data.get("status", "")} | {c.data.get("refactor", "")} | '
                   f'{fmt(shown[c.id])} | {fmt(served[c.id])} | {"；".join(flags)} |\n')
    return ''.join(out)


def gen_issues(issues, here):
    out = ['# 挂起汇总\n\n', '从各卡片的「挂起」一节汇总。取号：`py -3 Scripts/devdocs.py --next-issue`。',
           '关掉的从卡里删掉，记一行进 `Q-Closed.md`。\n']
    if not issues:
        return ''.join(out) + '\n（没有开着的挂起）\n'
    groups = defaultdict(list)
    for i in issues:
        groups[i['card'].line].append(i)
    for line in SYSTEM_LINES + ['ART', 'UI']:
        if not groups[line]:
            continue
        out.append(f'\n## {line} · {LINE_NAMES[line]}（{len(groups[line])}）\n\n| 编号 | 标题 | 状态 | 卡片 | 备注 |\n| --- | --- | --- | --- | --- |\n')
        for i in sorted(groups[line], key=lambda i: i['num']):
            c = i['card']
            title, note = rebase_links(i['title'], c.path, here), rebase_links(i['note'], c.path, here)
            out.append(f'| Q-{i["num"]:03d} | {title} | {i["status"]} | [{c.id}]({link(c, here)}) | {note} |\n')
    return ''.join(out)


def rebase_links(text, src, here):
    """卡片里的相对链接是相对卡片所在目录的，搬进生成文件要改成相对 here（2026-10-22 S8：_Issues.md 里两条坏链接）"""
    def fix(m):
        target = m.group(2)
        if re.match(r'^[a-z]+:|^#', target):
            return m.group(0)
        path, _, frag = target.partition('#')
        absolute = (Path(src).parent / path).resolve()
        new = Path(os.path.relpath(absolute, Path(here).resolve().parent)).as_posix()
        return f'[{m.group(1)}]({new}{"#" + frag if frag else ""})'
    return re.sub(r'\[([^\]]*)\]\(([^)\s]+)\)', fix, text)


def generated(cards, claims, unclaimed, units, issues, cp, usage):
    files = {
        SYS_DIR / '_Backbones.md': lambda h: gen_backbones(cards, usage, h),
        SYS_DIR / '_Coupling.md': lambda h: gen_coupling(cards, cp, h),
        SYS_DIR / '_Registry.md': lambda h: gen_registry(cards, h),
        SYS_DIR / '_Overview.md': lambda h: gen_overview(cards),
        SYS_DIR / '_Lookup.md': lambda h: gen_lookup(cards, claims, unclaimed, units, h),
        SYS_DIR / '_Refactor.md': lambda h: gen_refactor(cards, h),
        ART_DIR / '_Assets.md': lambda h: gen_assets(cards, h),
        UI_DIR / '_Map.md': lambda h: gen_ui_map(cards),
        ART_DIR / '_Coverage.md': lambda h: gen_coverage(cards, h),
        FLOW_DIR / '_Issues.md': lambda h: gen_issues(issues, h),
    }
    for line in SYSTEM_LINES:
        files[SYS_DIR / line / '_Map.md'] = (lambda l: lambda h: gen_line_map(cards, l))(line)
    return {p: GEN_HEADER + f(p) for p, f in files.items()}


# ---------------------------------------------------------------- 提交钩子

def git(*args):
    r = subprocess.run(['git', *args], cwd=ROOT, capture_output=True, text=True, encoding='utf-8')
    return r.stdout


def sync_check(msg_file, cards):
    msg = Path(msg_file).read_text(encoding='utf-8', errors='replace')
    if '[doc-skip]' in msg:
        print('devdocs: 提交信息写了 [doc-skip]，跳过文档同步检查（py -3 Scripts/devdocs.py --skips 可以查到）')
        return
    staged = [l for l in git('diff', '--cached', '--name-only').splitlines() if l]
    staged_set = set(staged)
    units, files = source_units(), data_files()
    unit_of = {f: u for u, fs in units.items() for f in fs}
    owners = defaultdict(set)   # 卡 id → 触发它的文件
    for c in cards:
        claimed = set()
        for ref in c.get('code'):
            claimed |= set(resolve_code(ref, units) or [])
        for field in ('data', 'text'):
            for ref in c.get(field):
                claimed |= {'D:' + h for h in resolve_data(ref, files)[0]}
        for f in staged:
            key = unit_of.get(f)
            if key is None and f.startswith('Content/XW/'):
                key = 'D:' + f[len('Content/XW/'):]
            if key in claimed and rel(c.path) not in staged_set:
                owners[c.id].add(f)
    if owners:
        by_id = {c.id: c for c in cards}
        print('devdocs ⚠️ 这些系统的文件改了，卡片没改，可能需要同步（不需要就在提交信息里写 [doc-skip]）：')
        for i in sorted(owners):
            print(f'  {i}  {rel(by_id[i].path)}  ← {", ".join(sorted(owners[i]))}')


# ---------------------------------------------------------------- 入口

def main():
    try:
        sys.stdout.reconfigure(encoding='utf-8', errors='replace')
        sys.stderr.reconfigure(encoding='utf-8', errors='replace')
    except Exception:
        pass
    ap = argparse.ArgumentParser(description='DevDocs 文档工具')
    ap.add_argument('--check', action='store_true', help='只检查，不写文件')
    ap.add_argument('--next-issue', action='store_true', help='下一个 Q 号')
    ap.add_argument('--sync', metavar='MSGFILE', help='提交信息钩子用')
    ap.add_argument('--skips', action='store_true', help='列出写了 [doc-skip] 的提交')
    ap.add_argument('--ratchet', action='store_true', help='把代码耦合的现状记成新基线')
    ap.add_argument('--draft-backbones', action='store_true', help='按代码引用给还没有 backbones 字段的系统卡写初稿')
    args = ap.parse_args()

    if args.skips:
        print(git('log', '--fixed-strings', '--grep=[doc-skip]', '--format=%h %ad %s', '--date=short') or '（没有）')
        return 0

    rep = Report()
    cards = load_cards(rep)
    if args.next_issue:
        print(next_issue(cards))
        return 0
    if args.sync:
        sync_check(args.sync, cards)
        return 0

    _, claims, unclaimed, units = check(cards, rep)
    issues, closed, really_closed = collect_issues(cards, rep)
    check_code_q_refs(issues, closed, really_closed, rep)
    cp = analyze_coupling(cards, code_coupling(cards))
    if args.ratchet:
        COUPLING_BASELINE.write_text(json.dumps(cp['metrics'], ensure_ascii=False, indent=2) + '\n',
                                     encoding='utf-8', newline='\n')
        print(f'耦合基线已更新：{cp["metrics"]}')
    check_coupling(cp, rep)
    usage = backbone_usage(cards)
    if args.draft_backbones:
        draft_backbones(cards, usage)
        return 0
    check_backbones(cards, usage, rep)
    check_redo_flags(cards, rep)
    check_redo_steps(cards, rep)
    check_code_flows(rep)
    check_body_refs(cards, rep)

    outputs = generated(cards, claims, unclaimed, units, issues, cp, usage)
    stale = []
    for path, content in outputs.items():
        old = path.read_text(encoding='utf-8') if path.exists() else None
        if old != content:
            if args.check:
                stale.append(rel(path))
            else:
                path.parent.mkdir(parents=True, exist_ok=True)
                path.write_text(content, encoding='utf-8', newline='\n')
                print(f'生成 {rel(path)}')
    if stale:
        rep.error('生成文件', f'{len(stale)} 个过期，跑一次 py -3 Scripts/devdocs.py 再 git add DevDocs：{", ".join(stale)}')

    for w in rep.warnings:
        print(f'⚠️  {w}')
    for e in rep.errors:
        print(f'❌ {e}')
    n_sys = sum(1 for c in cards if c.kind == 'system')
    n_bone = sum(1 for c in cards if is_bone(c))
    print(f'devdocs: 骨架卡 {n_bone} · 系统卡 {n_sys} · 美术卡 {len(by_line(cards, "ART"))} · 界面卡 {len(by_line(cards, "UI"))} · '
          f'开着的挂起 {len(issues)} · 错误 {len(rep.errors)} · 警告 {len(rep.warnings)}')
    m = cp['metrics']
    print(f'代码耦合: 互相调用 {m["mutual_pairs"]} 对 · 最大环 {m["largest_cycle"]} · 向上层调用 {m["upward_calls"]} · 规则层调用 {m["rule_edges"]}')
    return 1 if rep.errors else 0


if __name__ == '__main__':
    sys.exit(main())
