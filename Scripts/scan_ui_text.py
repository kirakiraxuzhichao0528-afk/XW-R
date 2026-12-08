"""Flag player-visible text keys that break the game text standard (DevDocs/4-Engineering/游戏文本与界面规范.md).

Scans Content/XW/Text/zh-Hans and ja. Each hit prints: table | key | rule id | value (cut to 90 chars).
Rules are heuristics; a hit is a key to read, not a verdict. Keys checked and kept on purpose go into
Scripts/ui_text_ok.txt ("table key rule" per line).

Usage:
  py -3 Scripts/scan_ui_text.py                 # counts per table and rule
  py -3 Scripts/scan_ui_text.py --list [table]  # list hits (one table, or all)
  py -3 Scripts/scan_ui_text.py --lang ja ...   # Japanese tables (default zh-Hans)
"""
import csv
import os
import re
import sys
from collections import Counter

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
TEXT = os.path.join(ROOT, 'Content', 'XW', 'Text')

# Tables the player never sees (prompts for the language model, name pools, dev wizard parameters)
SKIP_TABLES = {'Prompt', 'Names', 'MapGenParams', 'RenderParams'}
# Key prefixes that are dev-only (rule-tree node names, dev command echo, workshop)
# 只查功能字的规则：这些表与键是台词、心声、教学、性格题，允许口语
FUNC_ONLY = {'colloquial'}
SPEECH_TABLES = {'Voice', 'Story', 'PersonalityQuestions'}
SPEECH_PREFIX = ('Memo.', 'Dialogue.', 'Talk.', 'UI.Tutorial.', 'Voice.', 'PersonalityQuestions.', 'Bark.', 'Speech.', 'Case.Drama.')
SPEECH_PART = ('.Inner', '.Said', '.Line', '.How', '.Voice', '.Quote', '.Speech')
SKIP_PREFIX = ('AITree.', 'Dev.', 'Workshop.', 'Board.Dev', 'UI.Board.')

ZH_RULES = [
    ('dev', re.compile(r'第 ?\d+ ?步|C\d\b|规格|占位|巡检|TODO|FIXME|代码|规则代选|由规则|开发|调试|测试用|样张|接口|键名|文字表|数据表|[A-Z][a-z]+[A-Z][A-Za-z]+|\b[A-Z][a-z]{3,}\b')),
    ('chat', re.compile(r'的话|就行|就成|一下|吧$|吧。|呢|啊|嘛|哦|咱|反正|其实|顺手|随手|弄|搞|去.{1,6}用$|借的$|不花$|看地方')),
    ('pronoun', re.compile(r'^(此人|他|她|它|你|这人|那人)|[：:](此人|他|她|你)')),
    ('need_verb', re.compile(r'需要：[^{]*(了|过)$|需要：.*这一局|需要：改')),
    ('ascii_punct', re.compile(r'[一-鿿][:;?!()]|[:;?!()][一-鿿]')),
    ('raw_brace', re.compile(r'\{[^}]*[^A-Za-z0-9_}][^}]*\}')),
    ('dup_space', re.compile(r'  |^ | $')),
    ('ellipsis', re.compile(r'\.\.\.|。。')),
    ('round', re.compile(r'回合')),
    ('old_term', re.compile(r'朝廷|官员|官位|臣子|陛下|卷宗|案卷|奢侈品|活儿|御前')),
    # 中国古风的称呼与宫廷套话（西幻背景，规范 3.15；台词也查）
    ('east_court', re.compile(r'百姓|黎民|庶民|子民|乡里|衙门|官府|州府|县令|知府|朝会|朝堂|科举|状元|万寿无疆|洪福|上表|上书|上殿|入殿|殿上|殿中|朝议|年号|嫡长|天意|上天示警|俸禄|欠俸|罚俸|发俸|拟旨')),
    # 功能字里的口语（规范 3.13；台词、心声、教学、性格题不查）
    ('colloquial', re.compile(r'办砸|办成|搞定|咋|啥|打仗|年头|头一回|这会儿|一块儿|甭|没戏|够呛|管用|顶用|跑商|洗词条|大招|说了算|法子|攒满|见底|闹天灾|白干|吃亏')),
]
JA_RULES = [
    ('dev', re.compile(r'第\d+段階|第\d+歩|C\d\b|仕様|プレースホルダ|仮テキスト|TODO|[A-Z][a-z]+[A-Z][A-Za-z]+|\b[A-Z][a-z]{3,}\b')),
    ('simplified', None),   # characters outside cp932: usually simplified Chinese left in Japanese
    ('zh_grammar', re.compile(r'[这们说么吗呢吧没还个]|的[^な]|了[。、，]?$')),
    ('ascii_punct', re.compile(r'[぀-ヿ一-鿿][:;?!()]|[:;?!()][぀-ヿ一-鿿]')),
    ('zh_punct', re.compile(r'[，；]')),
    ('raw_brace', re.compile(r'\{[^}]*[^A-Za-z0-9_}][^}]*\}')),
    ('round', re.compile(r'ターン')),
    # 中国・日本の宮廷風の呼び方と決まり文句（西洋ファンタジー、規範 3.15）
    ('east_court', re.compile(r'百姓|庶民|臣民|朝議|殿上|元号|年号|上表|上書(?!き)|万寿無疆|天意|俸禄|罰俸')),
    # 功能字的敬体与口语（规范 3.13；台词、心声、教学、性格题不查）
    ('colloquial', re.compile(r'(です|ます|ました|ません|ください)。?$|しくじ|ちゃう|ちゃった|じゃない|すごく|ちょっと|ダメ(?!ー)|やつ')),
]


def read(path):
    out = []
    if not os.path.isfile(path):
        return out
    with open(path, encoding='utf-8-sig', newline='') as f:
        for row in csv.reader(f):
            if not row or row[0].startswith('#') or row[0] == 'Key' or len(row) < 2:
                continue
            out.append((row[0], row[1]))
    return out


def load_ok():
    ok = set()
    p = os.path.join(ROOT, 'Scripts', 'ui_text_ok.txt')
    if os.path.isfile(p):
        for line in open(p, encoding='utf-8'):
            line = line.strip()
            if line and not line.startswith('#'):
                parts = line.split()
                if len(parts) >= 3:
                    ok.add((parts[0], parts[1], parts[2]))
    return ok


def not_cp932(s):
    bad = []
    for ch in s:
        if not ('一' <= ch <= '鿿'):
            continue
        try:
            ch.encode('cp932')
        except UnicodeEncodeError:
            bad.append(ch)
    return bad


def scan(lang):
    rules = ZH_RULES if lang == 'zh-Hans' else JA_RULES
    ok = load_ok()
    hits = []
    folder = os.path.join(TEXT, lang)
    for fn in sorted(os.listdir(folder)):
        if not fn.endswith('.csv'):
            continue
        table = fn[:-4]
        if table in SKIP_TABLES:
            continue
        for key, val in read(os.path.join(folder, fn)):
            if key.startswith(SKIP_PREFIX):
                continue
            plain = re.sub(r'\{[A-Za-z0-9_]+\}', '', val)
            for rid, rx in rules:
                if (table, key, rid) in ok:
                    continue
                if rid in FUNC_ONLY and (table in SPEECH_TABLES or key.startswith(SPEECH_PREFIX) or any(s in key for s in SPEECH_PART)):
                    continue
                if rid == 'simplified':
                    if not_cp932(plain):
                        hits.append((table, key, rid, val))
                    continue
                target = val if rid in ('raw_brace', 'dup_space') else plain
                if rx.search(target):
                    hits.append((table, key, rid, val))
    return hits


def main():
    sys.stdout.reconfigure(encoding='utf-8')
    args = sys.argv[1:]
    lang = 'zh-Hans'
    if '--lang' in args:
        i = args.index('--lang')
        lang = args[i + 1]
        del args[i:i + 2]
    hits = scan(lang)
    if args and args[0] == '--list':
        only = args[1] if len(args) > 1 else None
        for t, k, r, v in hits:
            if only and t != only:
                continue
            print(f'{t} | {k} | {r} | {v[:90]}')
        return
    by = Counter((t, r) for t, k, r, v in hits)
    tables = sorted({t for t, r in by})
    rids = sorted({r for t, r in by})
    print('table'.ljust(16) + ''.join(r[:10].rjust(11) for r in rids))
    for t in tables:
        print(t.ljust(16) + ''.join(str(by.get((t, r), '')).rjust(11) for r in rids))
    print('total', len(hits))


if __name__ == '__main__':
    main()
