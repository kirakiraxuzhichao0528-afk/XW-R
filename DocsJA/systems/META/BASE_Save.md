# セーブ（存档）

<!-- AUTO:BEGIN（scripts/gen_docs_ja.py が生成。手で直さない） -->
| 項目 | 内容 |
| --- | --- |
| ID | `BASE.Save` |
| 系統 | メタ（ゲーム進行）（`META`） |
| 層 | L4 |
| 実装状況 | 稼働中 |
| 中国語の原本 | `DevDocs/2-Systems/META/存档.md` |

### 依存関係

| 方向 | 系統 ID |
| --- | --- |
| 上流（これが呼ぶ・読む） | — |
| 下流（これを呼ぶ・読む） | — |

### コードの場所

| 単位 | ファイル |
| --- | --- |
| `XWCore: World/XWWorldSave` | `Source/XWCore/Private/World/XWWorldSave.cpp` |
| `XW: Game/XWSaveFile` | `Source/XW/Public/Game/XWSaveFile.h`<br>`Source/XW/Private/Game/XWSaveFile.cpp` |
| `XW: Game/XWNewGameConfigIO` | `Source/XW/Public/Game/XWNewGameConfigIO.h`<br>`Source/XW/Private/Game/XWNewGameConfigIO.cpp` |

### データ表（`Content/XW/Data/`）

なし

### 骨格（共有データ）との関係

なし
<!-- AUTO:END -->

## 概要

世界状態のシリアライズ、セーブファイル、自動セーブ、新規ゲーム設定の読み書きを担う。プレイヤーにとっては、続きから遊ぶ・好きな時点に戻る・開局設定を次回に引き継ぐための基盤である。
世界状態そのものの中身は[世界とターン](../WORLD/BASE_World.md)の系統が持ち、この系統は「ファイルの形」と「入出力の入口」だけを扱う。
読み込みは通常のセーブ／ロードで、回数制限も計数もなく、ロード後の結果は変わらない（`C0-04`）。

## 構成要素

| 単位 | 主な内容 |
| --- | --- |
| `XWCore: World/XWWorldSave`（`FXWWorld::SerializeState`） | 世界状態の直列化。区画ごとに `Mark(TEXT("..."))` を打って並べる。`FXWWorld::SaveStateVersion`（現在 210）とルールパラメータ指紋 `FXWWorld::GetRuleParamsFingerprint` を先頭に持つ |
| `XW: Game/XWSaveFile`（`XWSaveFile::`） | ファイルの入出力。`Save`、`Load`、`LoadFromBytes`、`ReadSummary`、`ListSaves`、`FindLatestLoadable`、`DeleteSave`、`PruneAutosaves`、`GetDisplayName`、`GetCompatText`、`GetSlotPath`、`GetAutosaveSlotName`、`MakeManualSlotName` |
| `XW: Game/XWSaveFile` の型 | `FXWSaveSummary`（摘要）、`EXWSaveCompat`（`Ok` / `Corrupt` / `FileVersion` / `StateVersion` / `RuleParams`）、`FXWSaveSectionRegistrar`（表示層が摘要に項目を足す登録口） |
| `XW: Game/XWNewGameConfigIO`（`XWNewGameConfigIO::`） | 「前回の開局設定」の読み書き。`Save`、`Load`、`ToJson`、`FromJson`、`GetFilePath`、`FormatVersion` = 1 |
| `XW: Game/XWNewGameConfigIO` の型 | `FXWConfigSectionRegistrar`（外観 `Look` と美術パラメータ `Render` を表示層が登録して読み書きする口） |

## 主なルール

| 項目 | 規則 |
| --- | --- |
| ファイル | バイナリ。マジック `XWSV`（`XWSaveFile::Magic`）+ ファイル版（`XWSaveFile::FileVersion` = 1）+ 摘要 JSON + 世界状態（世界状態版とルールパラメータ指紋を自前で持つ）。`Saved/XW/Saves/<スロット名>.xwsave` |
| 版 | `FXWWorld::SaveStateVersion`（`XWWorld.h`）は世界の状態かその直列化に互換性のない変更があるたびに +1 する。版またはルールパラメータ指紋が合わなければ読み込まず、ログ（`[XW.Save]`）に理由を出す。古いセーブは読めない（210 より前のセーブはすべて無効） |
| 互換性の表示 | 読めないセーブも一覧には出し、灰色にして理由を示す（`EXWSaveCompat` と `GetCompatText`）。一覧は摘要と世界状態先頭の版・指紋だけを読む |
| 摘要 | 名前、ターン、文明数、保存時刻、ゲーム版、開局設定、セーブ時の年・時代 Id・臨世中かどうか。布告ログ、ガイドのオン・オフ、再生済みの物語も摘要に入れる。摘要への項目追加はファイル版を上げず、欠けた項目は既定値で読む。一覧は摘要だけを読む |
| 王 | 人に寿命の減り `LifespanLost` を記す。威望と正統性は保存せず毎回算出 |
| スロット | クイックセーブ `Quick`（F5）、自動セーブ `Auto_<ターン>`（既定 5 年ごと、既定で最新 5 個を保持、`UXWGameUserSettings` の自動セーブ設定）、手動セーブ `Save_<保存時刻>`（名前は摘要に書く。最大 24 文字 `MaxNameLength`） |
| 勅令・奏上・派閥など | 世界状態の区画として直列化される。勅令 `Edicts`（各国の勅令ごとの前回のターン、年号、審査の約束、謀略。`TMap` はキーを整列してから書く）、上奏 `Memorials`（上奏の記録、代理裁可の分担、年末奏報の前年比較、届いた外交の来書、今年の代理裁可の回数）、派閥 `Factions`（擁立の相手・反撃・連名の請願）など。区画の並びは `XWWorldSave.cpp` の `Mark` を参照 |
| ロード後の地図の高さ | 生成コンテキストはセーブに入れない。摘要の地図パラメータで生成し直し、高さの描画だけに使う。地形タイルはセーブが正 |
| セーブに入らないもの | 指令ログと再生ログ（別ファイル）、恩寵と四維加算のキャッシュ、職務の逆引き（ロード後に再計算・再構築）、`bGameOver` |
| 世界の一時ブロック | ターンをまたいで使い回すがセーブしないキャッシュは `FWorldScratch`（`World/WorldScratch.h`）にまとめる（権威・観戦記録・開発用修正子・道具・規則の各キャッシュ）。世界ごとに 1 つで、ロード時に `SerializeState` が丸ごと空にし、必要に応じて作り直す |
| 表示層の分 | 開局設定の外観・美術、摘要の表示済み布告 Id（`ShownNotices`）は表示層が自分の cpp で `FXWConfigSectionRegistrar` / `FXWSaveSectionRegistrar` に登録して読み書きする。摘要の年と臨世中かどうかはゲーム進行が `FXWSaveWorldInfoRegistrar` に記入方法を登録する（臨世の暦を読む）。セーブと開局設定の読み書きは表示層も臨世も呼び返さない（Q-074） |
| 制限 | 大モデルがそのターンの分を考え終えるまでは保存できない（`AXWDemoGameMode::SaveGameTo` が `IsModelThinking` で断る。F5 もトースト `Demo.SaveWhileThinking` を出して断る）。開局が終わっていないときも F5 では保存できない |
| 開局設定の保存 | `Saved/XW/LastNewGame.json`。開局ウィザードで「開始」を押した時だけ保存。ファイルが無い・版が合わなければ丸ごと無かったことにして既定値を使う。欠けた項目は既定値、未知のキーは無視、数値は範囲に収める |

## 状態とセーブ

| 項目 | 内容 |
| --- | --- |
| 持つ状態 | セーブファイルと新規ゲーム設定。世界状態そのものは世界とターンの系統が持つ |
| ターン時序 | なし |
| セーブ字段 | 世界状態の各区画（`Mark` 名）と摘要 JSON。個別の字段表は中国語原本では未記入 |
| セーブ版 | `FXWWorld::SaveStateVersion` = 210、ファイル版 `XWSaveFile::FileVersion` = 1、開局設定 `XWNewGameConfigIO::FormatVersion` = 1 |

## 文字表

| ファイル | キー接頭辞 |
| --- | --- |
| `Content/XW/Text/<言語>/Menu.csv` | `SaveFile.*`（`Auto` / `Quick` / `Corrupt` / `FileVersion` / `StateVersion` / `RuleParams`。スロットの表示名と読めない理由） |
| `Content/XW/Text/<言語>/Game.csv` | `Demo.*`（`Autosaved` / `AutosaveFailed` / `LoadFailed` / `NoWorld` / `SaveWhileThinking` など、セーブ・ロード時のトースト） |
| `Content/XW/Text/<言語>/UI_Shell.csv` | `UI.Saves.*`（セーブ・ロード画面の行・上書き・削除の確認など）、`UI.Shell.SaveBlockedThinking` |

## 画面

| 画面 | 参照 |
| --- | --- |
| セーブ画面 | [ui.md](../../ui.md) の「セーブページ（存档页）」 |
| ロード画面 | [ui.md](../../ui.md) の「ロードページ（读档页）」 |
| 開局ウィザード（前回設定の引き継ぎ） | [ui.md](../../ui.md) の「開局ウィザード（开局向导）」 |
