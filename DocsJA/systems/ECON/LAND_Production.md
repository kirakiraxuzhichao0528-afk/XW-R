# 生产（日本語名は本文で）

<!-- AUTO:BEGIN（scripts/gen_docs_ja.py が生成。手で直さない） -->
| 項目 | 内容 |
| --- | --- |
| ID | `LAND.Production` |
| 系統 | 経済・都市建設（`ECON`） |
| 層 | L3 |
| 実装状況 | 稼働中 |
| 中国語の原本 | `DevDocs/2-Systems/ECON/生产.md` |

### 依存関係

| 方向 | 系統 ID |
| --- | --- |
| 上流（これが呼ぶ・読む） | — |
| 下流（これを呼ぶ・読む） | — |

### コードの場所

| 単位 | ファイル |
| --- | --- |
| `XWCore: World/ProductionQueue` | `Source/XWCore/Public/World/ProductionQueue.h`<br>`Source/XWCore/Private/World/ProductionQueue.cpp` |
| `XWCore: World/ProductionItem` | `Source/XWCore/Public/World/ProductionItem.h` |
| `XWCore: World/ProductionLedger` | `Source/XWCore/Public/World/ProductionLedger.h`<br>`Source/XWCore/Private/World/ProductionLedger.cpp` |
| `XWCore: World/Projects` | `Source/XWCore/Public/World/Projects.h`<br>`Source/XWCore/Private/World/Projects.cpp` |
| `XWCore: World/ProjectTypes` | `Source/XWCore/Public/World/ProjectTypes.h` |
| `XWCore: World/CityPlans` | `Source/XWCore/Public/World/CityPlans.h`<br>`Source/XWCore/Private/World/CityPlans.cpp` |

### データ表（`Content/XW/Data/`）

- `Projects.csv`

### 骨格（共有データ）との関係

| 骨格 | 読み書き |
| --- | --- |
| `BASE.Chronicle` | 書き |
| `YOG.Reason` | 読み書き |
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
