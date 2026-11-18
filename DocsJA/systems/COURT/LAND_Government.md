# 制度（日本語名は本文で）

<!-- AUTO:BEGIN（scripts/gen_docs_ja.py が生成。手で直さない） -->
| 項目 | 内容 |
| --- | --- |
| ID | `LAND.Government` |
| 系統 | 教廷・朝政（`COURT`） |
| 層 | L3 |
| 実装状況 | 一部実装 |
| 中国語の原本 | `DevDocs/2-Systems/COURT/制度.md` |

### 依存関係

| 方向 | 系統 ID |
| --- | --- |
| 上流（これが呼ぶ・読む） | `BASE.Network`、`LAND.Progress` |
| 下流（これを呼ぶ・読む） | `LAND.Governor`、`YOG.Faith` |

### コードの場所

| 単位 | ファイル |
| --- | --- |
| `XWCore: World/Regime` | `Source/XWCore/Public/World/Regime.h`<br>`Source/XWCore/Private/World/Regime.cpp` |
| `XWCore: World/RegimeTypes` | `Source/XWCore/Public/World/RegimeTypes.h` |
| `XWCore: World/Institutions` | `Source/XWCore/Public/World/Institutions.h`<br>`Source/XWCore/Private/World/Institutions.cpp` |
| `XWCore: World/Policies` | `Source/XWCore/Public/World/Policies.h`<br>`Source/XWCore/Private/World/Policies.cpp` |

### データ表（`Content/XW/Data/`）

- `Regimes.csv`
- `Institutions.csv`
- `InstitutionDuties.csv`
- `Policies.csv`
- `Params.csv#Regime`

### 骨格（共有データ）との関係

| 骨格 | 読み書き |
| --- | --- |
| `BASE.Effects` | 読み書き |
| `BASE.Network` | 読み書き |
| `BASE.Chronicle` | 読み書き |
| `YOG.Reason` | 書き |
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
