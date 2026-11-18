# 战斗（日本語名は本文で）

<!-- AUTO:BEGIN（scripts/gen_docs_ja.py が生成。手で直さない） -->
| 項目 | 内容 |
| --- | --- |
| ID | `BASE.Combat` |
| 系統 | 国家（`NATIONS`） |
| 層 | L3 |
| 実装状況 | 稼働中 |
| 中国語の原本 | `DevDocs/2-Systems/NATIONS/战斗.md` |

### 依存関係

| 方向 | 系統 ID |
| --- | --- |
| 上流（これが呼ぶ・読む） | — |
| 下流（これを呼ぶ・読む） | — |

### コードの場所

| 単位 | ファイル |
| --- | --- |
| `XWCore: World/Combat` | `Source/XWCore/Public/World/Combat.h`<br>`Source/XWCore/Private/World/Combat.cpp` |
| `XWCore: World/CombatAction` | `Source/XWCore/Private/World/CombatAction.cpp` |
| `XWCore: World/BattleZones` | `Source/XWCore/Public/World/BattleZones.h`<br>`Source/XWCore/Private/World/BattleZones.cpp` |
| `XWCore: World/Morale` | `Source/XWCore/Public/World/Morale.h`<br>`Source/XWCore/Private/World/Morale.cpp` |
| `XWCore: World/Captives` | `Source/XWCore/Public/World/Captives.h`<br>`Source/XWCore/Private/World/Captives.cpp` |
| `XWCore: World/Assassination` | `Source/XWCore/Public/World/Assassination.h`<br>`Source/XWCore/Private/World/Assassination.cpp` |
| `XWCore: World/BattleLog` | `Source/XWCore/Public/World/BattleLog.h`<br>`Source/XWCore/Private/World/BattleLog.cpp` |

### データ表（`Content/XW/Data/`）

- `Params.csv#Combat`
- `Params.csv#Morale`
- `Params.csv#Captives`
- `Params.csv#Assassins`

### 骨格（共有データ）との関係

| 骨格 | 読み書き |
| --- | --- |
| `BASE.Spatial` | 読み |
| `BASE.Effects` | 読み書き |
| `BASE.Chronicle` | 読み書き |
| `BASE.Network` | 読み書き |
| `BASE.Errands` | 読み書き |
| `YOG.Reason` | 読み書き |
| `AGENT.Sequence` | 読み |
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
