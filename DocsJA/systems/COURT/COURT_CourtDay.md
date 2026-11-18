# 御前日与召见（日本語名は本文で）

<!-- AUTO:BEGIN（scripts/gen_docs_ja.py が生成。手で直さない） -->
| 項目 | 内容 |
| --- | --- |
| ID | `COURT.CourtDay` |
| 系統 | 教廷・朝政（`COURT`） |
| 層 | L5 |
| 実装状況 | 一部実装 |
| 中国語の原本 | `DevDocs/2-Systems/COURT/御前日与召见.md` |

### 依存関係

| 方向 | 系統 ID |
| --- | --- |
| 上流（これが呼ぶ・読む） | `COURT.Edicts`、`BASE.Documents`、`COURT.Authority` |
| 下流（これを呼ぶ・読む） | — |

### コードの場所

| 単位 | ファイル |
| --- | --- |
| `XWCore: World/CourtDay` | `Source/XWCore/Public/World/CourtDay.h`<br>`Source/XWCore/Private/World/CourtDay.cpp` |
| `XWCore: World/Dialogue` | `Source/XWCore/Public/World/Dialogue.h`<br>`Source/XWCore/Private/World/Dialogue.cpp` |
| `XWCore: World/YearReport` | `Source/XWCore/Public/World/YearReport.h`<br>`Source/XWCore/Private/World/YearReport.cpp` |
| `XW: UI/C3/XWC3Court` | `Source/XW/Private/UI/C3/XWC3Court.h`<br>`Source/XW/Private/UI/C3/XWC3Court.cpp` |
| `XW: UI/C3/SXWCourtShell` | `Source/XW/Private/UI/C3/SXWCourtShell.h`<br>`Source/XW/Private/UI/C3/SXWCourtShell.cpp` |
| `XW: UI/C3/SXWCourtHub` | `Source/XW/Private/UI/C3/SXWCourtHub.h`<br>`Source/XW/Private/UI/C3/SXWCourtHub.cpp` |
| `XW: UI/C3/SXWCourtDialogs` | `Source/XW/Private/UI/C3/SXWCourtDialogs.h`<br>`Source/XW/Private/UI/C3/SXWCourtDialogs.cpp` |
| `XW: UI/C3/SXWMemorialsPage` | `Source/XW/Private/UI/C3/SXWMemorialsPage.h`<br>`Source/XW/Private/UI/C3/SXWMemorialsPage.cpp` |
| `XW: UI/C3/SXWPetitionPaper` | `Source/XW/Private/UI/C3/SXWPetitionPaper.h`<br>`Source/XW/Private/UI/C3/SXWPetitionPaper.cpp` |
| `XW: UI/C3/SXWDocsPage` | `Source/XW/Private/UI/C3/SXWDocsPage.h`<br>`Source/XW/Private/UI/C3/SXWDocsPage.cpp` |
| `XW: UI/C3/SXWTalkWindow` | `Source/XW/Private/UI/C3/SXWTalkWindow.h`<br>`Source/XW/Private/UI/C3/SXWTalkWindow.cpp` |
| `XW: UI/C3/SXWTalkPages` | `Source/XW/Private/UI/C3/SXWTalkPages.cpp` |

### データ表（`Content/XW/Data/`）

- `Params.csv#Aging`
- `CourtSegments.csv`
- `DialogueIntents.csv`
- `TalkKinds.csv`
- `TalkFaces.csv`
- `TalkWritebacks.csv`
- `Params.csv#Dialogue`

### 骨格（共有データ）との関係

| 骨格 | 読み書き |
| --- | --- |
| `DRIVE.Commands` | 読み書き |
| `BASE.Effects` | 読み |
| `BASE.Chronicle` | 読み |
| `BASE.Documents` | 読み書き |
| `BASE.Network` | 読み書き |
| `BASE.Errands` | 読み |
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
