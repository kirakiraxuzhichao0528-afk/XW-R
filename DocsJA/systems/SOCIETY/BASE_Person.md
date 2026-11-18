# 人（日本語名は本文で）

<!-- AUTO:BEGIN（scripts/gen_docs_ja.py が生成。手で直さない） -->
| 項目 | 内容 |
| --- | --- |
| ID | `BASE.Person` |
| 系統 | 社会（`SOCIETY`） |
| 層 | L1 |
| 実装状況 | 一部実装 |
| 中国語の原本 | `DevDocs/2-Systems/SOCIETY/人.md` |

### 依存関係

| 方向 | 系統 ID |
| --- | --- |
| 上流（これが呼ぶ・読む） | — |
| 下流（これを呼ぶ・読む） | — |

### コードの場所

| 単位 | ファイル |
| --- | --- |
| `XWCore: Entity/PersonTypes` | `Source/XWCore/Public/Entity/PersonTypes.h` |
| `XWCore: Entity/PersonFactory` | `Source/XWCore/Public/Entity/PersonFactory.h`<br>`Source/XWCore/Private/Entity/PersonFactory.cpp` |
| `XWCore: Entity/PersonTemplate` | `Source/XWCore/Public/Entity/PersonTemplate.h`<br>`Source/XWCore/Private/Entity/PersonTemplate.cpp` |
| `XWCore: Entity/AttributeTypes` | `Source/XWCore/Public/Entity/AttributeTypes.h`<br>`Source/XWCore/Private/Entity/AttributeTypes.cpp` |
| `XWCore: Entity/NameTable` | `Source/XWCore/Public/Entity/NameTable.h` |
| `XWCore: Entity/NameContent` | `Source/XWCore/Private/Entity/NameContent.cpp` |
| `XWCore: Entity/AppearanceTypes` | `Source/XWCore/Public/Entity/AppearanceTypes.h` |
| `XWCore: Entity/AppearanceContent` | `Source/XWCore/Private/Entity/AppearanceContent.cpp` |
| `XWCore: Entity/AppearanceRoll` | `Source/XWCore/Private/Entity/AppearanceRoll.cpp` |
| `XWCore: Entity/AuthoredCharacter` | `Source/XWCore/Public/Entity/AuthoredCharacter.h`<br>`Source/XWCore/Private/Entity/AuthoredCharacter.cpp` |
| `XWCore: Entity/RollDistribution` | `Source/XWCore/Public/Entity/RollDistribution.h`<br>`Source/XWCore/Private/Entity/RollDistribution.cpp` |
| `XWCore: Entity/LifeStage` | `Source/XWCore/Public/Entity/LifeStage.h`<br>`Source/XWCore/Private/Entity/LifeStage.cpp` |
| `XWCore: World/Aging` | `Source/XWCore/Public/World/Aging.h`<br>`Source/XWCore/Private/World/Aging.cpp` |
| `XWCore: Entity/Personality` | `Source/XWCore/Public/Entity/Personality.h`<br>`Source/XWCore/Private/Entity/Personality.cpp` |

### データ表（`Content/XW/Data/`）

- `Params.csv#LifeStage`
- `PersonTemplates.json`
- `Names.csv`
- `Palettes.csv`
- `Params.csv#Aging`
- `AI/Tendencies.csv`
- `Params.csv#Appearance`
- `zh-Hans/Names.csv`
- `PersonalityQuestions.csv`
- `PersonalityTypes.csv`
- `Licenses/TypeJung-LICENSE.txt`
- `Params.csv#Personality`

### 骨格（共有データ）との関係

| 骨格 | 読み書き |
| --- | --- |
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
