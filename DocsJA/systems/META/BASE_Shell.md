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

開局、回合の進行、セーブとロード、メインメニューへの復帰、設定の保存を受け持つ、ゲーム進行の外殻である。プレイヤーは「メインメニュー → 新規ゲーム ウィザード → 首都選び → 最初の臨世」の流れでゲームに入り、1 年 1 回合で進める。
世界のゲーム終了（主人公の死、ヨグ失智、アザトース覚醒、シュブ討伐）をここで検出して終了画面を出す。結末の規則そのものは物語エンジンや外神の系統が持ち、ここは「止めて画面を出す」だけである。
実装は 2.0 向けに再設計予定（未排期）で、2.0 の新設計の一部（5 つの候補地から首都を選ぶ、5 年に 1 度の臨世など）は未実装。

## 構成要素

| 単位 | 主な内容 |
| --- | --- |
| `XW: Game/XWDemoGameMode`（`AXWDemoGameMode`） | 局の本体。`StartFromSetup`、`StepTurn`、`StepTurns`、`FoundYogCapital`、`SaveGameTo`、`SaveManual`、`LoadGameFrom`、`ReturnToFrontEnd`、`TryAutosave`、`IsModelThinking`、`StartReplay`、布告ログとガイドの進捗の保持（`AddNoticeRecord`、`HasSeenStory`、`MarkStorySeen`）など |
| `XW: Game/XWSessionSubsystem`（`UXWSessionSubsystem`） | ゲームインスタンス層の会話状態。`FXWNewGameConfig`（地図生成・光・美術）、`RequestSetup`、`RequestLoad`、`SetFrontEndNotice`、`SetFrontEndDataErrors`、`SaveLastConfig` |
| `XW: Game/XWGameUserSettings`（`UXWGameUserSettings`） | 端末ごとの設定（言語、UI 拡大、動きの軽減、心の声の吹き出し、大モデルの設定と回答言語、ガイド、自動セーブ間隔と保持数） |
| `XW: Frontend/XWFrontGameMode`（`AXWFrontGameMode`、`AXWFrontPlayerController`） | メインメニュー側。`StartNewGame`、`LoadGame`、`OpenCharacterMaker`、`OpenMenu`、`OpenWorkshop` |

流れ: 前フロントエンドで `StartNewGame` / `LoadGame` → ゲームレベルの `AXWDemoGameMode` が `UXWSessionSubsystem` の要求（`ConsumeSetupRequest` / `ConsumeLoadRequest`）を読み、開局ウィザードまたはロードへ進む → 局中は `StepTurn` で回合を進め、終了で `ReturnToFrontEnd`。

## 主なルール

| 項目 | 規則 |
| --- | --- |
| 開局 | メインメニュー → 新規ゲーム ウィザード（地図生成パラメータ・美術）→ 首都選び → 最初の臨世。メインメニュー・ウィザード・首都選び・一時停止メニューはいずれも C3 の画面 |
| 回合進行 | プレイヤーが回合を終えると各文明が一斉に動く。大モデルが有効なら待つ（現状は 1 回合最大 30 秒） |
| セーブとロード | 手動で保存・読込、5 回合ごとに自動セーブ。大モデルが考え中は保存できない |
| 終了 | 主人公が死ぬ、ヨグが失智する、アザトースが覚醒する、シュブを討つと終了パネルを出す。結末は「主人公の死」「ヨグ失智」「アザトース覚醒」「シュブ討伐」の 4 種 |
| 設定 | 言語、画質・解像度・ウィンドウ・垂直同期、UI 拡大、動きの軽減、心の声の吹き出し（V 押下時／常時）、自動セーブ、大モデル（オン・オフ、接続先、鍵は端末の `Saved/XW/LLM.ini` のみ、回答言語は界面に従う／中国語／日本語）。「適用」で `XWModelDesk::SetAnswerLanguage` に渡す。保存先は `UXWGameUserSettings` |
| 主人公の死（滅亡の結末） | 死亡通知で `YogStart` が主人公の死を検出して `FXWWorld::bGameOver`（セーブに入らない）を立て、死んだ者・殺した者・死因（`EndingWho` / `EndingSlayer` / `EndingCause`: `OldAge` / `Sacrifice` / `Overwork` / 殺害者がいれば `Slain` / その他 `Other`）を記録する。その回合を終えたら終了画面「滅亡の結末」に死因 1 行を添え、以降は回合を進めずに終了画面を 1 度だけ出す。ヨグの国の人が散った、都市を失った、は結末にならない |
| 世界の終わり | ヨグ失智（`EndingCause` = `YogMadness`）、アザトース覚醒（`AzathothWakes`）も `bGameOver` を立てる。規則は[外神](../GODS/YOG_OuterGods.md)。終了パネルは各 1 文（`GameOver.CauseYogMadness`、`GameOver.CauseAzathothWakes`）、ヨグ失智は題も専用（`GameOver.TitleYogMadness`） |
| シュブ討伐 | シュブ遠征に勝つと `EndingCause` = `ShubSlain`、`EndingWho` = 主人公名で `bGameOver`。題「シュブ討伐」（`GameOver.TitleShubSlain`）と 1 文（`GameOver.CauseShubSlain`）を出し、滅亡の結末の物語は流さない |
| 結末の物語と本朝史 | 物語エンジンも死亡通知を聞き、死因を細分して本朝史を組み立て、触発点 `Ending` の段を上演する。ヨグ失智・アザトース覚醒・シュブ討伐も本朝史を組む（[物語エンジン](BASE_Story.md)） |
| ヨグの都市喪失 | プレイヤーのヨグの国の都市が主交代・解散する時、主人公とヨグの非凡者は先に都市の外へ出る（`XWCityDefense::EvacuateLoyalists`、`LeaveCity`。周囲が埋まって出られなければ都市に残る）。凡人は都市に残る。ヨグの国は都市を全て失っても解散せず（`CivilizationBirth` はプレイヤーの文明を飛ばす）、国庫と人は残り、都市がなければ新たに建てるか取り戻せる |
| ガイド | 端末に 1 つの設定（`UXWGameUserSettings::IsTutorialOn`）。「適用」でコンソール変数 `xw.ui.guide` と、この局のスイッチに同期する。この局のスイッチは存档摘要に入り（版を上げない）、表示層が再生した物語は 1 局に 1 度だけ。新しい局が端末設定に従う部分はまだ未接続 |
| 保留中の設計 | 2.0 の新設計（5 つの候補地から首都、1 年 1 回合・5 年ごとの臨世、滅亡後の再建、結末の規則は物語エンジンに寄せる）は C3 では未着手 |

## 状態とセーブ

| 項目 | 内容 |
| --- | --- |
| 持つ状態 | 現在の 1 局（会話サブシステム）、ゲーム設定（言語、UI 拡大、動きの軽減、心の声の吹き出し、大モデルの回答言語など） |
| セーブ | 設定は端末側に保存し、存档には入らない。この局のガイドのスイッチと再生済みの物語は存档の摘要に入る（[BASE.Save](BASE_Save.md)） |
| 回合時序 | なし |
| 検証 | 自動試験 `XW.Shell.*`（5 件）。シナリオ `l2d-1-结局与时代` は、主人公が都市を出てもヨグの人のまま・文明が解散しない・1 回合進めても終わらない・主人公の死だけが滅亡の結末、を確認する |

## 文字表

| ファイル | キー接頭辞 |
| --- | --- |
| `Content/XW/Text/<言語>/Menu.csv` | `MainMenu.*`、`Front.*`、`NewGameWizard.*`、`MapGenPage.*`、`SavePage.*`、`SaveFile.*`、`Look.*`、`Workshop.*` |
| `Content/XW/Text/<言語>/Settings.csv` | `Settings.*`（設定画面の文言） |
| `Content/XW/Text/<言語>/Game.csv` | `GameOver.*`（終了パネルの題・死因・回数・最後の出来事など）、`Demo.*`（局中のトースト） |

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
