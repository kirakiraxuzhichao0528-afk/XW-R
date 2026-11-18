# -*- coding: utf-8 -*-
"""DocsJA の骨組みを系統カード（DevDocs/2-Systems）のヘッダから生成する。
本文（概要・構成・ルール等）は各会話が日本語で書き足す。既にある本文は消さない：
生成するのは <!-- AUTO:BEGIN --> ～ <!-- AUTO:END --> の間だけ。"""
import os, re, glob, sys
ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
SYS = os.path.join(ROOT, 'DevDocs', '2-Systems')
OUT = os.path.join(ROOT, 'DocsJA', 'systems')
LINE_JA = {'COURT':'教廷・朝政','DRIVE':'駆動（AI・ツール）','ECON':'経済・都市建設','GODS':'神々','GROWTH':'成長','META':'メタ（ゲーム進行）','NATIONS':'国家','SOCIETY':'社会','STORY':'物語','WORLD':'世界基盤'}
STATUS_JA = {'在跑':'稼働中','部分':'一部実装','未接':'未接続','规划':'計画中'}
RW_JA = {'读':'読み','写':'書き','读写':'読み書き'}

def parse(path):
    b = open(path, 'rb').read().decode('utf-8').replace('\r\n', '\n').lstrip('﻿')
    m = re.match(r'---\n(.*?)\n---\n', b, re.S)
    head = {}; key = None
    if not m: return head
    for line in m.group(1).split('\n'):
        mk = re.match(r'^([a-z_]+):\s*(.*)$', line)
        if mk:
            key = mk.group(1); v = mk.group(2).strip()
            if v.startswith('[') and v.endswith(']'):
                head[key] = [x.strip() for x in v[1:-1].split(',') if x.strip()]
            elif v == '':
                head[key] = []
            else:
                head[key] = v
        elif key and line.strip().startswith('- '):
            if not isinstance(head.get(key), list): head[key] = []
            head[key].append(line.strip()[2:].strip())
    return head

def src_files(mod_path):
    mod, p = [x.strip() for x in mod_path.split(':', 1)]
    p = p.split('（')[0].split('(')[0].strip()
    hits = []
    base = os.path.join(ROOT, 'Source', mod)
    for sub in ('Public', 'Private', ''):
        for ext in ('.h', '.cpp', '.inl'):
            for f in sorted(glob.glob(os.path.join(base, sub, p + ext))):
                r = os.path.relpath(f, ROOT).replace(os.sep, '/')
                if r not in hits: hits.append(r)
    if not hits:
        # 名前だけで探す（フォルダ構成が変わったもの）
        name = os.path.basename(p)
        for f in sorted(glob.glob(os.path.join(base, '**', name + '.*'), recursive=True)):
            if f.endswith(('.h', '.cpp', '.inl')):
                hits.append(os.path.relpath(f, ROOT).replace(os.sep, '/'))
    return hits or [f'Source/{mod}/…/{p}（未確認）']

def block(h, rel):
    L = []
    L.append('| 項目 | 内容 |'); L.append('| --- | --- |')
    L.append(f"| ID | `{h.get('id','')}` |")
    L.append(f"| 系統 | {LINE_JA.get(h.get('line',''), h.get('line',''))}（`{h.get('line','')}`） |")
    L.append(f"| 層 | {h.get('layer','')} |")
    st = h.get('status',''); L.append(f"| 実装状況 | {STATUS_JA.get(st, st)} |")
    L.append(f"| 中国語の原本 | `DevDocs/2-Systems/{rel}` |")
    L.append('')
    up = h.get('upstream') or []; dn = h.get('downstream') or []
    L.append('### 依存関係'); L.append('')
    L.append('| 方向 | 系統 ID |'); L.append('| --- | --- |')
    L.append(f"| 上流（これが呼ぶ・読む） | {'、'.join('`'+x+'`' for x in up) or '—'} |")
    L.append(f"| 下流（これを呼ぶ・読む） | {'、'.join('`'+x+'`' for x in dn) or '—'} |")
    L.append('')
    L.append('### コードの場所'); L.append('')
    codes = h.get('code') or []
    if codes:
        L.append('| 単位 | ファイル |'); L.append('| --- | --- |')
        for c in codes:
            L.append(f"| `{c}` | {'<br>'.join('`'+f+'`' for f in src_files(c))} |")
    else:
        L.append('なし')
    L.append('')
    L.append('### データ表（`Content/XW/Data/`）'); L.append('')
    data = h.get('data') or []
    L.append('\n'.join(f'- `{d}`' for d in data) if data else 'なし')
    L.append('')
    L.append('### 骨格（共有データ）との関係'); L.append('')
    bb = h.get('backbones') or []
    if bb:
        L.append('| 骨格 | 読み書き |'); L.append('| --- | --- |')
        for x in bb:
            k, _, v = x.partition(':'); L.append(f"| `{k.strip()}` | {RW_JA.get(v.strip(), v.strip())} |")
    else:
        L.append('なし')
    return '\n'.join(L)

TEMPLATE = '''# {name}

<!-- AUTO:BEGIN（scripts/gen_docs_ja.py が生成。手で直さない） -->
{auto}
<!-- AUTO:END -->

## 概要

（この系統が何をするか、ゲーム体験の中での役割。日本語で 3 ～ 6 行）

## 構成要素

（この系統を構成するもの：主なデータ構造・関数群・処理の流れ。表で）

## 主なルール

（現在有効なルール。中国語原本の「规则」節を要約して日本語で）

## 状態とセーブ

（この系統が持つ状態、セーブに入る項目）

## 文字表

（使っている文字表ファイル `Content/XW/Text/<言語>/*.csv` とキーの接頭辞）

## 画面

（関係する UI。`DocsJA/ui.md` の該当行への参照）
'''

def main():
    os.makedirs(OUT, exist_ok=True)
    n = 0
    for p in sorted(glob.glob(os.path.join(SYS, '*', '*.md'))):
        rel = os.path.relpath(p, SYS).replace(os.sep, '/')
        if os.path.basename(p).startswith('_') or os.path.basename(p) == 'README.md': continue
        h = parse(p)
        if 'id' not in h: continue
        line = h.get('line', 'MISC')
        d = os.path.join(OUT, line); os.makedirs(d, exist_ok=True)
        out = os.path.join(d, h['id'].replace('.', '_') + '.md')
        auto = block(h, rel)
        if os.path.exists(out):
            b = open(out, 'rb').read().decode('utf-8')
            b = re.sub(r'<!-- AUTO:BEGIN.*?<!-- AUTO:END -->', lambda m: '<!-- AUTO:BEGIN（scripts/gen_docs_ja.py が生成。手で直さない） -->\n' + auto + '\n<!-- AUTO:END -->', b, flags=re.S)
        else:
            b = TEMPLATE.format(name=h.get('name', h['id']) + '（日本語名は本文で）', auto=auto)
        open(out, 'wb').write(b.encode('utf-8'))
        n += 1
    print('cards', n)
main()
