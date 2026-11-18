# 效果（日本語名は本文で）

<!-- AUTO:BEGIN（scripts/gen_docs_ja.py が生成。手で直さない） -->
| 項目 | 内容 |
| --- | --- |
| ID | `BASE.Effects` |
| 系統 | 世界基盤（`WORLD`） |
| 層 | L2 |
| 実装状況 | 稼働中 |
| 中国語の原本 | `DevDocs/2-Systems/WORLD/效果.md` |

### 依存関係

| 方向 | 系統 ID |
| --- | --- |
| 上流（これが呼ぶ・読む） | — |
| 下流（これを呼ぶ・読む） | `YOG.Faith` |

### コードの場所

| 単位 | ファイル |
| --- | --- |
| `XWCore: World/EffectExecutor` | `Source/XWCore/Public/World/EffectExecutor.h`<br>`Source/XWCore/Private/World/EffectExecutor.cpp` |
| `XWCore: World/EffectRules` | `Source/XWCore/Public/World/EffectRules.h`<br>`Source/XWCore/Private/World/EffectRules.cpp` |
| `XWCore: World/BattleEffects` | `Source/XWCore/Public/World/BattleEffects.h`<br>`Source/XWCore/Private/World/BattleEffects.cpp` |
| `XWCore: Entity/SkillOps` | `Source/XWCore/Public/Entity/SkillOps.h`<br>`Source/XWCore/Private/Entity/SkillOps.cpp` |
| `XWCore: Entity/StatusTable` | `Source/XWCore/Public/Entity/StatusTable.h`<br>`Source/XWCore/Private/Entity/StatusTable.cpp` |
| `XWCore: World/EffectHost` | `Source/XWCore/Public/World/EffectHost.h`<br>`Source/XWCore/Private/World/EffectHost.cpp` |
| `XWCore: World/Modifiers` | `Source/XWCore/Public/World/Modifiers.h`<br>`Source/XWCore/Private/World/Modifiers.cpp` |
| `XWCore: World/BuildingModifiers` | `Source/XWCore/Public/World/BuildingModifiers.h`<br>`Source/XWCore/Private/World/BuildingModifiers.cpp` |
| `XWCore: World/LandmarkModifiers` | `Source/XWCore/Private/World/LandmarkModifiers.cpp` |

### データ表（`Content/XW/Data/`）

- `ModifierEffects.csv`
- `Statuses.csv`

### 骨格（共有データ）との関係

| 骨格 | 読み書き |
| --- | --- |
| `BASE.Spatial` | 読み |
| `BASE.Network` | 書き |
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
