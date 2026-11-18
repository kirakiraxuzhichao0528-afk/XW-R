# 神（日本語名は本文で）

<!-- AUTO:BEGIN（scripts/gen_docs_ja.py が生成。手で直さない） -->
| 項目 | 内容 |
| --- | --- |
| ID | `YOG.Gods` |
| 系統 | 神々（`GODS`） |
| 層 | L3 |
| 実装状況 | 稼働中 |
| 中国語の原本 | `DevDocs/2-Systems/GODS/神.md` |

### 依存関係

| 方向 | 系統 ID |
| --- | --- |
| 上流（これが呼ぶ・読む） | — |
| 下流（これを呼ぶ・読む） | — |

### コードの場所

| 単位 | ファイル |
| --- | --- |
| `XWCore: Entity/GodTypes` | `Source/XWCore/Public/Entity/GodTypes.h` |
| `XWCore: Entity/GodRegistry` | `Source/XWCore/Public/Entity/GodRegistry.h`<br>`Source/XWCore/Private/Entity/GodRegistry.cpp` |
| `XWCore: World/DivineState` | `Source/XWCore/Public/World/DivineState.h`<br>`Source/XWCore/Private/World/DivineState.cpp` |
| `XWCore: Entity/GodContent` | `Source/XWCore/Private/Entity/GodContent.cpp` |
| `XWCore: World/Pantheon` | `Source/XWCore/Public/World/Pantheon.h`<br>`Source/XWCore/Private/World/Pantheon.cpp` |
| `XWCore: World/DivinityFlow` | `Source/XWCore/Public/World/DivinityFlow.h`<br>`Source/XWCore/Private/World/DivinityFlow.cpp` |
| `XWCore: World/GodKingdom` | `Source/XWCore/Public/World/GodKingdom.h`<br>`Source/XWCore/Private/World/GodKingdom.cpp` |
| `XWCore: World/HomeTerrain` | `Source/XWCore/Public/World/HomeTerrain.h`<br>`Source/XWCore/Private/World/HomeTerrain.cpp` |

### データ表（`Content/XW/Data/`）

- `Pathways.csv`
- `PantheonRelations.csv`
- `Params.csv#DivinityFlow`
- `Params.csv#Pathway`

### 骨格（共有データ）との関係

| 骨格 | 読み書き |
| --- | --- |
| `YOG.Reason` | 読み書き |
| `BASE.Network` | 書き |
| `BASE.Chronicle` | 読み書き |
| `BASE.Effects` | 読み書き |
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
