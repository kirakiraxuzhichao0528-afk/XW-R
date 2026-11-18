# 规则 AI（日本語名は本文で）

<!-- AUTO:BEGIN（scripts/gen_docs_ja.py が生成。手で直さない） -->
| 項目 | 内容 |
| --- | --- |
| ID | `DRIVE.RuleAI` |
| 系統 | 駆動（AI・ツール）（`DRIVE`） |
| 層 | L5 |
| 実装状況 | 稼働中 |
| 中国語の原本 | `DevDocs/2-Systems/DRIVE/规则AI.md` |

### 依存関係

| 方向 | 系統 ID |
| --- | --- |
| 上流（これが呼ぶ・読む） | `YOG.Faith`、`LAND.Trade` |
| 下流（これを呼ぶ・読む） | — |

### コードの場所

| 単位 | ファイル |
| --- | --- |
| `XWCore: World/Rules` | `Source/XWCore/Public/World/Rules.h`<br>`Source/XWCore/Private/World/Rules.cpp` |
| `XWCore: World/BehaviorTree` | `Source/XWCore/Public/World/BehaviorTree.h`<br>`Source/XWCore/Private/World/BehaviorTree.cpp` |
| `XWCore: World/AIUtility` | `Source/XWCore/Public/World/AIUtility.h`<br>`Source/XWCore/Private/World/AIUtility.cpp` |
| `XWCore: World/AIDecisions` | `Source/XWCore/Public/World/AIDecisions.h`<br>`Source/XWCore/Private/World/AIDecisions.cpp` |

### データ表（`Content/XW/Data/`）

- `AI/*.json`
- `AI/Coverage.csv`
- `AI/Tendencies.csv`
- `AI/Considerations.csv`
- `AI/Options.csv`
- `Params.csv#AI`

### 骨格（共有データ）との関係

| 骨格 | 読み書き |
| --- | --- |
| `BASE.Spatial` | 読み |
| `DRIVE.Commands` | 読み書き |
| `YOG.Reason` | 読み書き |
| `AGENT.Sequence` | 読み |
| `BASE.Network` | 読み書き |
| `BASE.Errands` | 読み書き |
| `BASE.Chronicle` | 読み |
| `BASE.Effects` | 読み |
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
