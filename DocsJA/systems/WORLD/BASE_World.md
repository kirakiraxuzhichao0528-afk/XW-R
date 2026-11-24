# 世界とターン（世界与回合）

<!-- AUTO:BEGIN（scripts/gen_docs_ja.py が生成。手で直さない） -->
| 項目 | 内容 |
| --- | --- |
| ID | `BASE.World` |
| 系統 | 世界基盤（`WORLD`） |
| 層 | L5 |
| 実装状況 | 稼働中 |
| 中国語の原本 | `DevDocs/2-Systems/WORLD/世界与回合.md` |

### 依存関係

| 方向 | 系統 ID |
| --- | --- |
| 上流（これが呼ぶ・読む） | — |
| 下流（これを呼ぶ・読む） | — |

### コードの場所

| 単位 | ファイル |
| --- | --- |
| `XWCore: World/XWWorld` | `Source/XWCore/Public/World/XWWorld.h`<br>`Source/XWCore/Private/World/XWWorld.cpp` |
| `XWCore: World/XWWorldGenesis` | `Source/XWCore/Private/World/XWWorldGenesis.cpp` |
| `XWCore: World/XWWorldCities` | `Source/XWCore/Private/World/XWWorldCities.cpp` |
| `XWCore: World/XWWorldTurn` | `Source/XWCore/Private/World/XWWorldTurn.cpp` |
| `XWCore: World/XWWorldTreasury` | `Source/XWCore/Private/World/XWWorldTreasury.cpp` |
| `XWCore: World/WorldMovement` | `Source/XWCore/Public/World/WorldMovement.h`<br>`Source/XWCore/Private/World/WorldMovement.cpp` |
| `XWCore: World/WorldVision` | `Source/XWCore/Public/World/WorldVision.h`<br>`Source/XWCore/Private/World/WorldVision.cpp` |
| `XWCore: World/WorldAppearance` | `Source/XWCore/Public/World/WorldAppearance.h`<br>`Source/XWCore/Private/World/WorldAppearance.cpp` |
| `XWCore: World/CityPass` | `Source/XWCore/Public/World/CityPass.h` |
| `XWCore: World/WorldScratch` | `Source/XWCore/Public/World/WorldScratch.h` |
| `XWCore: World/Abyss` | `Source/XWCore/Public/World/Abyss.h`<br>`Source/XWCore/Private/World/Abyss.cpp` |
| `XWCore: XWCoreModule` | `Source/XWCore/Private/XWCoreModule.cpp` |
| `XWCore: Turn/*` | `Source/XWCore/Public/Turn/TurnManager.h`<br>`Source/XWCore/Public/Turn/TurnTypes.h`<br>`Source/XWCore/Private/Turn/TurnManager.cpp` |

### データ表（`Content/XW/Data/`）

なし

### 骨格（共有データ）との関係

| 骨格 | 読み書き |
| --- | --- |
| `BASE.Effects` | 読み |
| `BASE.Chronicle` | 書き |
| `YOG.Reason` | 読み書き |
| `BASE.Network` | 読み書き |
| `AGENT.Sequence` | 読み |
| `BASE.Errands` | 読み書き |
<!-- AUTO:END -->

## 概要

ゲームの全状態を入れる器 `FXWWorld` と、ターン（＝1 年）を進める仕組み `FTurnManager` の二つからなる。
地図・人・都市・神・道具・関係網・編年史・災害などはすべて `FXWWorld` の中にあり、ほかの系統の多くは自分で状態を持たず、ここを通して読み書きする。
ターンは 7 つの段階に分かれ、世界は段階に処理を掛けて各系統の毎ターン処理（Tick）を決まった順に呼ぶ。プレイヤーにとっては「この年を終える」を押すたびに 1 年が進み、5 年ごとに臨世が来る、ゲームの時計そのものである。
乱数は用途別の流れに分け、毎ターン「世界の種 + 用途 + ターン」で撒き直すので、大規模言語モデルを切れば同じセーブからは同じ結果になる（`C0-04`、`C0-05`）。

## 構成要素

### データ構造

| 名前 | 場所 | 内容 |
| --- | --- | --- |
| `FXWWorld` | `World/XWWorld.h` | 全状態の器。地図と生成結果 `GenResult`、実体 `Entities`、都市 `Cities`、区域、神、道具、認知、理性池、戦闘区域、効果、編年史、物語、関係網（組織表を含む）、災害、世界共通の時代、用途別の乱数など |
| `FTurnManager` | `Turn/TurnManager.h` | 現在のターン番号 `CurrentTurn`、段階 `CurrentPhase`、開局済みか、プレイヤーの提出待ちか、段階ごとの委譲 `PhaseDelegates`、遅延効果の処理表 `EffectHandlers` と待ち行列 `PendingEffects` |
| `ETurnPhase` | `Turn/TurnTypes.h` | `TurnBegin` · `GlobalResolution` · `CivilizationResolution` · `EventCheck` · `PlayerAction` · `AIAction` · `TurnEnd` |
| `FDelayedEffect` | `Turn/TurnTypes.h` | 遅延効果 1 件：発動ターン、段階、`EffectType`（処理表の鍵）、`IntParams` / `FloatParams`、入列番号 `SequenceNumber`（同じターン・段階での順序を固定）。セーブするためにラムダではなくデータで持つ |
| `EXWRandom` | `Core/XWRandom.h` | 乱数の用途（`Setup`、`Birth`、`Combat`、`Effects`、`Monsters`、`Exploration`、…、`Disaster`、`Oracle` など）。引退した用途も枠を残す（番号で種を撒くため） |
| `FAbyssParams` / `XWAbyss` | `World/Abyss.h` | 呑舟淵（吸い込む天然神跡）と漂流（下の「主なルール」） |

### 関数

| 関数 | 何をするか |
| --- | --- |
| `FXWWorld::InitializeNewGame` / `InitializeFromGeneration` | 地図生成の結果から新しい世界を作る（世界の種 = 地図の種 ^ `0x5EED5EED`） |
| `FXWWorld::BindTurnHooks` | ターン段階に世界の処理を掛ける（`TurnBegin` → `OnTurnBegin`、`CivilizationResolution` → `OnCivilizationResolution`） |
| `FXWWorld::ReseedRandom` / `GetRandom` / `GetWorldSeed` | 乱数の撒き直し / 用途別の流れ / 世界の種 |
| `FXWWorld::KillPerson` | 人の死の共通口（理性の返却、持ち物、死亡通知） |
| `FXWWorld::SerializeState` | セーブ・ロード（版 `FXWWorld::SaveStateVersion`、現在 205） |
| `FTurnManager::StartGame` / `AdvancePhase` / `RunUntilBlocked` / `RunTurns` | 開局 / 1 段階進める / プレイヤー待ちまで進める / 何ターンか連続で進める（長跑用） |
| `FTurnManager::SubmitPlayerActions` / `IsWaitingForPlayer` | プレイヤー段階を終える / 待っているか（`bAutoAdvancePlayerPhase` が真なら待たない） |
| `FTurnManager::OnPhase` / `RegisterEffectHandler` / `ScheduleEffect` | 段階に処理を掛ける / 遅延効果の処理を登録 / 何ターン後のどの段階に効果を予約 |
| `XWAbyss::SweepIfAbyss` / `TickAdrift` | 呑舟淵に入った人を遠い海へ流す / 漂流者を毎年陸へ寄せる |

### 1 ターンの流れ（コード上）

| 段階 | 実際に動くもの |
| --- | --- |
| ① ターン開始（`OnTurnBegin`） | 乱数の撒き直し → 効果骨格の四能力加算を確定 → 最近の出来事の整理 → 移動力・攻撃回数の回復 → 戦闘区域の編成 → ターンをまたぐ移動 → 漂流（`XWAbyss::TickAdrift`）→ 規則 AI の命令 → 物語の結算 |
| ② 全体結算 | 世界側の登録なし（下の注記） |
| ③ 各文明結算（`OnCivilizationResolution`） | 各都市：市民の配置 → 生産と完成 → 文化による拡張 → 成長（飢えを含む）。続いて全体：交戦ラウンドの終了と戦闘結算 → 術式の状態 → 怪物の巣 → 奉仕・建物の持ち場・凝聚・神の神性 → 注視 → 布教 → 準神の神話形態（`XWSequence::TickMythicForms`）→ 災害（`XWDisasters::TickTurn`）→ 外なる神の到来と災い → 大技・神戦 → 族群と野営 → ヨグの理性を池の残高に同期 → 神の状態 → 障壁 → 世界の終わり（`XWOuterGods::TickEndings`）→ アダム・ナイア・禁制の解除・時代 → 年の結算（加齢、人づきあい、正統性、立場、民心、離反、忘却、家族、職位、機関、上奏 など）→ 文明誕生・交易・城主の継承 … → 国庫・上納 → 土地経営 → 任務 → 勅令 → 国策 → 派閥 → 代理裁可 → 上奏 → 王（`XWAuthority::TickTurn`）→ 主人公の権能 |
| ④ 事件判定 | 世界側の登録なし |
| ⑤ プレイヤー行動 | 唯一止まる段階。プレイヤーが提出するまで待つ（背後で大規模言語モデルの先読み） |
| ⑥ AI 行動 | 世界側の登録なし |
| ⑦ ターン終了 | 世界側の登録なし |

注記（カードとコードの差）：中国語カードは灾害・神話形態・外なる神の接近を「② 全体結算」に置き、④⑥⑦ にも処理があるように書いているが、`BindTurnHooks` が掛けるのは ① と ③ だけで、それらはすべて ③ の `OnCivilizationResolution` の中で決まった順に呼ばれる（テスト以外に ②④⑥⑦ を購読するコードは無い）。`ETurnPhase` の注釈も古い（響動は 2026-11-07 削除済み）。

## 主なルール

| ルール | 内容 |
| --- | --- |
| 時計（2.0 落地 B0-1 ～ B0-3） | 1 ターン 1 年（`Aging.TurnsPerYear` = 1）、5 年に 1 度臨世（`Aging.TurnsPerCourt` = 5）。年の結算（加齢・人づきあい・立場・忘却）は毎ターン走る。ターン単位で書かれていた数は年に換算済み：期間は ÷4 で切り上げ・最低 1 年、毎ターンの産出・消費・維持・増減は ×4、残存率は 4 乗、毎ターンの確率は 1 − (1 − p)^4、規則 AI の産出による点数の重みも ×4。戦闘内のラウンド（交戦・倒れ・領域・士気）と外交・盟約の期限は換算せず、B8 で決め直す |
| 世界の終わり（B0-5、B0-7） | 毎ターン、ヨグの理性を同期した後に 1 回判定（`XWOuterGods::TickEndings`）：ヨグが正気を失う、またはアザトースが目覚める。規則は外なる神のカード |
| 器 | 各系統は多くの場合状態を持たず、`FXWWorld` を通して読み書きする |
| 段階への掛け方 | 各系統は段階を直接いじらず、世界が段階に処理を掛ける（`OnPhase`）。順序は固定 |
| パラメータ | 世界を作る時に `Params.csv` から各系統のパラメータの写しを取る（`MovementParams`、`CombatParams` など） |
| 乱数（`C0-05`） | 乱数はすべて世界の用途別の流れから取る（`GetRandom(EXWRandom::…)`）。毎ターン開始時に「世界の種 + 用途 + ターン」で撒き直す（`ReseedRandom`）ので、前のターンに誰が何回振ったかが次のターンに響かない。世界の種 = 地図の種 ^ `0x5EED5EED`（`GetWorldSeed`）。外見や開局候補のような「一生変わらない乱数」はこれをハッシュして作る。セーブには世界の種と各流れの現在状態を入れる |
| 進め方 | `AdvancePhase` は 1 段階ずつ、`RunUntilBlocked` はプレイヤー待ちまで、`RunTurns` は何ターンか連続（長跑） |
| 遅延効果 | `ScheduleEffect(効果, 何ターン後, どの段階)`。期日に登録済みの処理が実行する。同じターン・段階では入列順 |
| 呑舟淵と漂流（`World/Abyss`、内容審査第 9 批、ユーザー 11-12 決定。中国語カードの規則表には未記載） | 「吸い込み」効果の天然神跡に人が入ると、その 1 人だけが呑舟淵から `Abyss.SweepMinDistance`（15）マス以上離れた遠い深海へ流される（怪物は入れない。乱数は「災害」の流れ）。移動力・前往命令・外派の仕事・任務は打ち切り。立てない海に落ちたら漂流任務になり、毎年開始時に最寄りの陸へ `Abyss.DriftPerYear`（3）マス流れ、陸に着くと上陸。漂流中は毎年恐怖 + `Abyss.AdriftTerror`（5）。死にはしない |

カード頭は `refactor: 重做`：2.0 世界構造で「ターンの結算と年の結算を一つにまとめる」作り直しが予定されている（コード変更は D8）。

## 状態とセーブ

| 状態 | セーブ項目 |
| --- | --- |
| `FXWWorld` の全状態 | `FXWWorld::SerializeState` が段ごとに書く（`GenResult.*`、`Entities`、`Cities`、`Districts`、`Gods`、`TurnManager`、`ReasonPool`、`Items`、`Holdings`、`Errands`、`Network`、`Disasters`、`Chronicle`、`RandomStreams` ほか）。各段の中身は各系統のカードとセーブのカード |
| セーブ版 | `FXWWorld::SaveStateVersion`（現在 205）。形式を変えるたびに +1 し、変更内容をその横の注釈に書く。版が違う、または規則パラメータの配置（指紋）が違うセーブは読み込みを拒否する |
| ターン管理 | `TurnManager` 段：ターン番号、段階、待ち中の遅延効果（委譲と処理表はコードなのでセーブせず、起動時に登録し直す） |
| 乱数 | `RandomStreams` 段：世界の種と、各流れの現在の種（`EXWRandom` の順。用途は末尾にしか足さない） |

## 文字表

| ファイル | キーの接頭辞 | 内容 |
| --- | --- | --- |
| `Enums.csv` | `Enum.ECityPassResult.` | 人を都市に出入りさせる操作の結果文 |
| `Content.csv` | `Name.DefaultCiv` | 既定の文明名 |
| `Data.csv` | `ErrandKinds.Adrift.Name`、`NaturalWonders.NW.MawAbyss.` | 漂流任務、呑舟淵の名前と効果文 |
| `UI_Tile.csv` | `UI.Tile.DangerAbyss` | タイルカードの「入ると遠い海へ流される」警告 |
| `UI.csv` | `UI.Hud.Year`、`UI.Hud.Court`、`UI.Hud.EndYear` | ヘッダの「第 N 年」「次の臨世」「この年を終える」（画面側のキー） |

ターン段階の名前（`GetTurnPhaseId`）はログ用の英字 Id で、文字表には無い。`zh-Hans` と `ja` の両方にある。

## 画面

| 画面 | 関係 |
| --- | --- |
| `DocsJA/ui.md` の『ヘッダ・警報行（顶栏）』の行 | 「第 N 年」と時代名、次の臨世まで何年、「この年を終える」（Enter でも進む） |

中国語カードの「呈现需求」は「ヘッダにターン数、ターン終了ボタン」のみ。
