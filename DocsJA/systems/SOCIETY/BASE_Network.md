# 关系网络（日本語名は本文で）

<!-- AUTO:BEGIN（scripts/gen_docs_ja.py が生成。手で直さない） -->
| 項目 | 内容 |
| --- | --- |
| ID | `BASE.Network` |
| 系統 | 社会（`SOCIETY`） |
| 層 | L2 |
| 実装状況 | 一部実装 |
| 中国語の原本 | `DevDocs/2-Systems/SOCIETY/关系网络.md` |

### 依存関係

| 方向 | 系統 ID |
| --- | --- |
| 上流（これが呼ぶ・読む） | — |
| 下流（これを呼ぶ・読む） | `LAND.Government`、`YOG.Faith` |

### コードの場所

| 単位 | ファイル |
| --- | --- |
| `XWCore: World/Network` | `Source/XWCore/Public/World/Network.h`<br>`Source/XWCore/Private/World/Network.cpp` |
| `XWCore: World/Interests` | `Source/XWCore/Public/World/Interests.h`<br>`Source/XWCore/Private/World/Interests.cpp` |
| `XWCore: World/Territory` | `Source/XWCore/Public/World/Territory.h`<br>`Source/XWCore/Private/World/Territory.cpp` |

### データ表（`Content/XW/Data/`）

- `RelationKinds.csv`
- `RelationCounters.csv`
- `Interests.csv`
- `Params.csv#Network`

### 骨格（共有データ）との関係

なし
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
