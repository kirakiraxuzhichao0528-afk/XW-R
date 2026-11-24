# ゲーム進行（游戏流程）

<!-- AUTO:BEGIN（scripts/gen_docs_ja.py が生成。手で直さない） -->
| 項目 | 内容 |
| --- | --- |
| ID | `BASE.Shell` |
| 系統 | メタ（ゲーム進行）（`META`） |
| 層 | L6 |
| 実装状況 | 稼働中 |
| 中国語の原本 | `DevDocs/2-Systems/META/游戏流程.md` |

### 依存関係

| 方向 | 系統 ID |
| --- | --- |
| 上流（これが呼ぶ・読む） | — |
| 下流（これを呼ぶ・読む） | — |

### コードの場所

| 単位 | ファイル |
| --- | --- |
| `XW: Game/XWDemoGameMode` | `Source/XW/Public/Game/XWDemoGameMode.h`<br>`Source/XW/Private/Game/XWDemoGameMode.cpp` |
| `XW: Game/XWSessionSubsystem` | `Source/XW/Public/Game/XWSessionSubsystem.h`<br>`Source/XW/Private/Game/XWSessionSubsystem.cpp` |
| `XW: Game/XWGameUserSettings` | `Source/XW/Public/Game/XWGameUserSettings.h`<br>`Source/XW/Private/Game/XWGameUserSettings.cpp` |
| `XW: Frontend/XWFrontGameMode` | `Source/XW/Public/Frontend/XWFrontGameMode.h`<br>`Source/XW/Private/Frontend/XWFrontGameMode.cpp` |

### データ表（`Content/XW/Data/`）

- `zh-Hans/Menu.csv`
- `zh-Hans/Settings.csv`

### 骨格（共有データ）との関係

| 骨格 | 読み書き |
| --- | --- |
| `DRIVE.Commands` | 書き |
| `BASE.Chronicle` | 読み |
<!-- AUTO:END -->

## 概要

開局、ターンの進行、セーブとロード、メインメニューへの復帰、設定の保存を受け持つ、ゲーム進行の外殻である。プレイヤーは「メインメニュー → 新規ゲーム ウィザード → 首都選び → 最初の臨世」の流れでゲームに入り、1 年 1 ターンで進める。毎年年報が出て、5 年に 1 度臨世が開く。
世界のゲーム終了（主人公の死、ヨグ失智、アザトース覚醒、シュブ討伐）をここで検出して終了画面を出す。結末の規則そのものは物語エンジンや外神の系統が持ち、ここは「止めて画面を出す」だけである。

## 構成要素

| 単位 | 主な内容 |
| --- | --- |
| `XW: Game/XWDemoGameMode`（`AXWDemoGameMode`） | 局の本体。`StartFromSetup`、`StepTurn`、`StepTurns`、`FoundYogCapital`、`SaveGameTo`、`SaveManual`、`LoadGameFrom`、`ReturnToFrontEnd`、`TryAutosave`、`IsModelThinking`、`StartReplay`、布告ログとガイドの進捗の保持（`AddNoticeRecord`、`HasSeenStory`、`MarkStorySeen`）など |
| `XW: Game/XWSessionSubsystem`（`UXWSessionSubsystem`） | ゲームインスタンス層の会話状態。`FXWNewGameConfig`（地図生成・光・美術）、`RequestSetup`、`RequestLoad`、`SetFrontEndNotice`、`SetFrontEndDataErrors`、`SaveLastConfig` |
| `XW: Game/XWGameUserSettings`（`UXWGameUserSettings`） | 端末ごとの設定（言語、UI 拡大、動きの軽減、心の声の吹き出し、大モデルの設定と回答言語、ガイド、自動セーブ間隔と保持数） |
| `XW: Frontend/XWFrontGameMode`（`AXWFrontGameMode`、`AXWFrontPlayerController`） | メインメニュー側。`StartNewGame`、`LoadGame`、`OpenCharacterMaker`、`OpenMenu`、`OpenWorkshop` |

流れ: 前フロントエンドで `StartNewGame` / `LoadGame` → ゲームレベルの `AXWDemoGameMode` が `UXWSessionSubsystem` の要求（`ConsumeSetupRequest` / `ConsumeLoadRequest`）を読み、開局ウィザードまたはロードへ進む → 局中は `StepTurn` でターンを進め、終了で `ReturnToFrontEnd`。

## 主なルール

| 項目 | 規則 |
| --- | --- |
| 開局 | メインメニュー → 新規ゲーム ウィザード（地図生成パラメータ・美術）→ 首都選び（地図には推奨城地 `YogStart.RecommendedSites`（5）か所だけが光り、それぞれ周囲 `CandidateSight`（3）マスが見える。建都後もこの範囲は探索済みとして残る、[開局と建国](../GODS/YOG_CivBirth.md)）→ 最初の臨世。メインメニュー・ウィザード・首都選び・一時停止メニューはいずれも C3 の画面 |
| ターン進行 | 1 ターン 1 年。毎年年報を出し、5 年に 1 度臨世を開く（[臨世と謁見](../COURT/COURT_CourtDay.md)）。プレイヤーがターンを終えると各文明が一斉に動く。大モデルが有効なら待つ（現状は 1 ターン最大 30 秒） |
| セーブとロード | 手動で保存・読込、5 年ごとに自動セーブ。大モデルが考え中は保存できない |
| 終了 | 主人公が死ぬ、ヨグが失智する、アザトースが覚醒する、シュブを討つと終了パネルを出す。結末は「主人公の死」「ヨグ失智」「アザトース覚醒」「シュブ討伐」の 4 種 |
| 設定 | 言語、画質・解像度・ウィンドウ・垂直同期、UI 拡大、動きの軽減、心の声の吹き出し（V 押下時／常時）、自動セーブ、大モデル（オン・オフ、接続先、鍵は端末の `Saved/XW/LLM.ini` のみ、回答言語は界面に従う／中国語／日本語）。「適用」で `XWModelDesk::SetAnswerLanguage` に渡す。保存先は `UXWGameUserSettings` |
| 主人公の死（滅亡の結末） | 死亡通知で `YogStart` が主人公の死を検出して `FXWWorld::bGameOver`（セーブに入らない）を立て、殺した者・死因（`EndingSlayer` / `EndingCause`：`KillPerson` に渡された死因（`OldAge` 老死・`Sacrifice` 献祭など）、なければ殺害者がいれば `Slain`、その他 `Other`）を記録する。死因の細分は[物語エンジン](../STORY/BASE_Story.md)。そのターンを終えたら終了画面「滅亡の結末」に死因 1 行を添え、以降はターンを進めずに終了画面を 1 度だけ出す。ヨグの国の人が散った、都市を失った、は結末にならない |
| 世界の終わり | ヨグ失智（`EndingCause` = `YogMadness`）、アザトース覚醒（`AzathothWakes`）も `bGameOver` を立てる。規則は[外神](../GODS/YOG_OuterGods.md)。終了パネルはそれぞれ専用の題と 1 文（`UI.Ending.Title.<結末>` / `UI.Ending.Flavor.<結末>`） |
| シュブ討伐 | シュブ遠征に勝つと `EndingCause` = `ShubSlain` で `bGameOver`。題「シュブ討伐」と 1 文（`UI.Ending.Title.ShubSlain` / `UI.Ending.Flavor.ShubSlain`）を出し、滅亡の結末の物語は流さない |
| 結末の物語と本朝史 | 物語エンジンも死亡通知を聞き、死因を細分して本朝史を組み立て、触発点 `Ending` の段を上演する。ヨグ失智・アザトース覚醒・シュブ討伐も本朝史を組む（[物語エンジン](../STORY/BASE_Story.md)） |
| ヨグの都市喪失 | プレイヤーのヨグの国の都市が主交代・解散する時、主人公とヨグの非凡者は先に都市の外へ出る（`XWCityDefense::EvacuateLoyalists`、`LeaveCity`。周囲が埋まって出られなければ都市に残る）。凡人は都市に残る。ヨグの国は都市を全て失っても解散せず（`CivilizationBirth` はプレイヤーの文明を飛ばす）、国庫と人は残り、都市がなければ新たに建てるか取り戻せる |
| ガイド | 端末に 1 つの設定（`UXWGameUserSettings::IsTutorialOn`）。「適用」でコンソール変数 `xw.ui.guide` と、この局のスイッチに同期する。この局のスイッチは存档摘要に入り（版を上げない）、表示層が再生した物語は 1 局に 1 度だけ。新しい局が端末設定に従う部分はまだ未接続 |
| 滅国と再建 | 他国が城をすべて失うと生き残りが建て直し、全員死ねばアダムが新しい始祖を生む（規則は[開局と建国](../GODS/YOG_CivBirth.md)）。ヨグの国は城を失っても解散しない（上の行） |

## 状態とセーブ

| 項目 | 内容 |
| --- | --- |
| 持つ状態 | 現在の 1 局（会話サブシステム）、ゲーム設定（言語、UI 拡大、動きの軽減、心の声の吹き出し、大モデルの回答言語など） |
| セーブ | 設定は端末側に保存し、存档には入らない。この局のガイドのスイッチと再生済みの物語は存档の摘要に入る（[BASE.Save](BASE_Save.md)） |
| ターン時序 | なし |
| 検証 | 自動試験 `XW.Shell.*`（5 件）。シナリオ `l2d-1-结局与时代` は、主人公が都市を出てもヨグの人のまま・文明が解散しない・1 年進めても終わらない・主人公の死だけが滅亡の結末、を確認する |

## 文字表

| ファイル | キー接頭辞 |
| --- | --- |
| `Content/XW/Text/<言語>/Menu.csv` | `Front.*`、`NewGameWizard.*`、`MapGenPage.*`、`SavePage.*`、`SaveFile.*`、`Look.*`、`Workshop.*` |
| `Content/XW/Text/<言語>/UI_Shell.csv` | `UI.Shell.*`（メインメニュー・ポーズなど）、`UI.Settings.*`、`UI.Saves.*`、`UI.Credits.*` |
| `Content/XW/Text/<言語>/Settings.csv` | `Settings.*`（設定画面の文言） |
| `Content/XW/Text/<言語>/Game.csv` | `Demo.*`（局中のトースト） |
| `Content/XW/Text/<言語>/UI_Ending.csv` | `UI.Ending.*`（終了パネルの題 `Title.*`・1 文 `Flavor.*`・本朝史など） |

## 画面

| 画面 | 参照 |
| --- | --- |
| メインメニュー | [ui.md](../../ui.md) の「メインメニュー・ポーズ・クレジット（主菜单）」 |
| 開局ウィザード | [ui.md](../../ui.md) の「開局ウィザード（开局向导）」 |
| 首都選び | [ui.md](../../ui.md) の「首都選び（选首都）」 |
| セーブ画面・ロード画面 | [ui.md](../../ui.md) の「セーブページ（存档页）」「ロードページ（读档页）」 |
| 設定 | [ui.md](../../ui.md) の「設定（设置）」 |
| 結末（終了パネル） | [ui.md](../../ui.md) の「結末と本朝史（结局）」 |
| 上部バー | [ui.md](../../ui.md) の「ヘッダ・警報行（顶栏）」 |

## 保留中の問題（挂起）

| 番号 | 内容 |
| --- | --- |
| Q-009 | 結末：勝ち負けはなく、結末は局を終わらせる物語として物語エンジンの作り直しと一緒に設計する。第一版は滅亡の結末だけ。待設計 |
| Q-010 | 既定のカメラが遠く、人と怪物の模型が見えにくい（既定距離 5100）。実機で見て数を決める |
| Q-011 | 日本語 UI の見た目（字形・字間・禁則）を最後にまとめて調整する |
| Q-012 | 日本語版のいくつかの画面（外交など）を実機で確認する |
