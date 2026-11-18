# 大規模言語モデル（大模型）

<!-- AUTO:BEGIN（scripts/gen_docs_ja.py が生成。手で直さない） -->
| 項目 | 内容 |
| --- | --- |
| ID | `DRIVE.LLM` |
| 系統 | 駆動（AI・ツール）（`DRIVE`） |
| 層 | L5 |
| 実装状況 | 稼働中 |
| 中国語の原本 | `DevDocs/2-Systems/DRIVE/大模型.md` |

### 依存関係

| 方向 | 系統 ID |
| --- | --- |
| 上流（これが呼ぶ・読む） | `BASE.Experience` |
| 下流（これを呼ぶ・読む） | — |

### コードの場所

| 単位 | ファイル |
| --- | --- |
| `XWCore: World/ModelDesk` | `Source/XWCore/Public/World/ModelDesk.h`<br>`Source/XWCore/Private/World/ModelDesk.cpp` |
| `XW: LLM/XWLLMClient` | `Source/XW/Public/LLM/XWLLMClient.h`<br>`Source/XW/Private/LLM/XWLLMClient.cpp` |
| `XW: LLM/XWModelDesk` | `Source/XW/Public/LLM/XWModelDesk.h`<br>`Source/XW/Private/LLM/XWModelDesk.cpp` |
| `XW: LLM/XWLLMCommands` | `Source/XW/Private/LLM/XWLLMCommands.cpp` |

### データ表（`Content/XW/Data/`）

- `LLM.csv`
- `zh-Hans/Prompt.csv`

### 骨格（共有データ）との関係

| 骨格 | 読み書き |
| --- | --- |
| `DRIVE.Commands` | 読み書き |
| `BASE.Documents` | 読み書き |
| `BASE.Chronicle` | 読み |
| `YOG.Reason` | 読み |
| `BASE.Network` | 読み |
<!-- AUTO:END -->

## 概要

LLM（大規模言語モデル）を有効にしたとき、規則 AI が用意した候補の中から選ばせ（他国の王の決定、個人の目標、勅令を果たすやり方、他国の剧情の抉択）、上奏の文面を書かせ、謁見の会話を演じさせる系統。交戦には使わない（すべて規則 AI）。
LLM が無効・失敗のときは必ず規則 AI に落ちるので、世界は LLM なしでも同じように進む。事実と真偽は規則が決め、LLM は言葉と選択だけを担う（`C0-04`）。

カード頭部は `refactor: 重做`（`redo: 未排期`）。2.0 の新設計（「話すことと方案を出すことだけ」に絞る、貴族・王族の婚姻を LLM が決める、人設に最も気にかける 3 人・最も恨む 2 人・心境・国 / 長 / 神への態度を足す）は D8 以降で、まだ実装されていない。以下は第一版 L8b（2026-10-28）で作り直した現状。

## 構成要素

### コードの実際の場所

| 単位 | ファイル | 中身 |
| --- | --- | --- |
| `XWCore: World/ModelDesk` | `Source/XWCore/Public/World/ModelDesk.h`、`Private/World/ModelDesk.cpp` | 名前空間 `XWModelDesk`：問題と書式の組み立て、回答の整形・解析（エンジン非依存） |
| `XW: LLM/*` | `Source/XW/Public/LLM/XWLLMClient.h`・`XWModelDesk.h`、`Source/XW/Private/LLM/XWLLMClient.cpp`・`XWModelDesk.cpp`・`XWLLMCommands.cpp` | HTTP クライアント `XWLLM`、調度役 `FXWModelDesk`、開発コマンド |

### データ構造

| 名前 | 内容 |
| --- | --- |
| `FDeskQuestion` / `FDeskAsk` | 1 回の請求に載せる問題（候補つき）と、その束 |
| `FDeskAnswer` | 選択の回答（各問の番号リストと `thought`） |
| `FDeskWrite` | 文面の請求（上奏・会話の返答） |
| `FXWLLMConfig` | `LLM.csv` から読んだ設定（`Endpoint`・`Model`・`TimeoutSeconds`・`MaxConcurrent`・`WaitBudgetSeconds`・`bValid`） |
| `FXWLLMUserOptions` | プレイヤー設定（接続先 `Endpoint`。空 = `LLM.csv` のまま） |
| `FXWLLMReply` / `FXWLLMToolCall` | 1 回の呼び出し結果（成否、HTTP コード、ツール呼び出し、トークン数、所要秒数、待ち行列秒数） |
| `FRuleSkip::Picks` / `FRuleSkip::StoryPicks` / `bModelStories` | 規則 AI へ渡す答え（`Source/XWCore/Public/World/Rules.h`）。キーは `XWRules::ModelPickKey` |

### 関数群

| 場所 | 関数 | 役割 |
| --- | --- | --- |
| `XWModelDesk` | `BuildKing` / `BuildGoals` / `BuildMethods` / `BuildStories` | 王の決定・個人目標・やり方・剧情路線の問題を組む |
| `XWModelDesk` | `BuildMemorial` / `BuildDialogueReply` / `GetWriteToolName` / `GetWriteToolParameters` / `ParseWrite` | 上奏と会話の書き手ツール `write`（`said`・`inner`・会話の `tier`） |
| `XWModelDesk` | `GetToolName` / `GetToolDescription` / `GetToolParameters(Ask)` | 今回の問題に合わせた回答書式（ツール引数として送る） |
| `XWModelDesk` | `Conform` / `Parse` / `GetFixMessage` / `ParseStoryPick` | 回答の汎用整形、解析、不合格箇所を伝える一文 |
| `XWModelDesk` | `SetAnswerLanguage` / `AnswerLanguageLine` | 回答言語の指定 |
| `FXWModelDesk` | `AskAhead` / `WriteMemorials` / `ReplyDialogues` | 先回りの質問、上奏の書き直し、会話の返答 |
| `FXWModelDesk` | `WhenIdle` / `WaitBlocking` / `Fill` / `Cancel` / `DescribeTrace` | 待機、答えを `FRuleSkip` へ、世界切替で破棄、直近の記録 |
| `XWLLM` | `SendChat` / `IsAvailable` / `IsEnabled` / `SetEnabled` / `SetUserOptions` / `FindApiKey` / `SaveApiKey` | 送信（`bUrgent` で割り込み）、可否、鍵の所在 |
| `FXWWorld` | `bHoldRuleAI` / `RunHeldRules` | 回合開始で規則 AI を止め、答えを入れてから補って走らせる |

## 主なルール

| 項目 | ルール |
| --- | --- |
| オンラインのみ | OpenAI 互換の口（`LLM.csv` の `Endpoint` = 智譜の互換アドレス、`Model` = `glm-4-flash-250414`）。鍵はまず環境変数 `XW_LLM_API_KEY`、なければ `Saved/XW/LLM.ini`。ログには出さない。同時に `MaxConcurrent`（2）件まで、超過分は待ち行列。HTTP の総時間と無受信時間はどちらも `TimeoutSeconds`（60）。ローカルモデルは廃止（開発機では遅く、ゲームと GPU を奪い合った） |
| 優先順 | 王の決定と会話の返答が割り込み、個人目標・やり方・他国の剧情抉択・上奏の文面は後ろ。接続不可・鍵なし・時間切れは規則 AI へ |
| 開閉 | 設定「ゲーム」タブ（既定は無効）、コンソール `XW.LLM.On`。長期実行と場景テストは常に規則のみ |
| プレイヤー設定 | 接続先を変更可（空 = `LLM.csv`）。設定ファイルに保存し、レベルに入るときと「適用」で反映 |
| 決定点 | 決定フレームワークで `AskModel` の印がある点を LLM が選ぶ。王の 6 種（`King.*`、王 1 人 1 請求）と個人目標 `Person.Goal`（年頭の回合、`ModelPeoplePerAsk` 4 人で 1 請求）。問題は規則 AI がその時点で出した候補を段と重みで並べた上位 `ModelCandidatesShown`（5）件。規則が走るとき、その回合の候補に合う最初の答えを使い、合わなければ規則 AI |
| 回答書式 | 請求ごとに書式を生成：`thought`（心の一言）と問ごとの `q1`・`q2`…（選択肢番号のリスト。範囲 1～候補数、最低 1 個、単一選択なら上限 1）。書き手ツール `write` も同様で `said`・`inner` は空不可、会話の `tier` は規則が与える範囲 |
| 回答の読み取り | まず `Conform`（書式どおりに整えるだけで、モデル別の補修はしない）：単値と 1 要素リストの相互読み替え、数字文字列を数値に、欄名の大小・記号違い（`Q1`・`q_1`・`1`）を同一視、余分な外包み（`{"pick": {...}}`）を剥がす、範囲外番号は捨てる。なお不合格（欄の欠落・型違い・範囲外・個数違い）があれば `Prompt.Fix.*` の一文と元の回答を送り返して 1 回だけ直させ、直しても読めなければ最初に読めた部分を使う |
| やり方（L8b-3） | 差遣（任務）が「やり方を選ぶ」子目標に達したとき LLM に聞く（規則 AI も選べる） |
| 他国の剧情抉択 | 他国の人物が抉択のある剧情に当たり、LLM 有効なら「LLM 待ち」として記録。プレイヤーの回合開始時に本人の人設と角色档案で答えさせる（数件で 1 請求）。候補は路線全体（`XWStoryEngine::ListRoutes`、最大 `MaxStoryRoutes` 6、2 本未満なら聞かない）。答えは次回合の規則補走で有効（`FRuleSkip::StoryPicks`）、なければ最初の路線 |
| 交戦 | LLM に聞かない（規則 AI の交戦樹のみ） |
| いつ聞くか | プレイヤーの回合開始時に、次の規則が使う分を先に聞く（`AskAhead`）。「次の回合」を押すと路上の請求だけを最大 `WaitBudgetSeconds`（30）秒待ち、新規は出さない。答えは規則が走る前に `FRuleSkip::Picks` へ |
| 上奏の文面（L8b-4） | その回合プレイヤーに届いた上奏を、上奏者の口調で書き直す（口に出す言葉 + 心の声を 1 回で）。書けなければテンプレート文 |
| 会話（L8b-5） | 規則が段階の範囲を決め、LLM はその範囲で演じる（`COURT.CourtDay` 側） |
| 人設 | 名前・国・性格（`XWPersonality::DescribeForPrompt`）・八維傾向の高い（≥ 65）項と低い（≤ 35）項、角色档案から重要度と新しさで選んだ数条 |
| 他国が読む変化（L8b-7） | 王の請求に「最近あなたに関わる変化」：局面の最近の出来事（新しい順に最大 `ModelRecentShown` 8 件）、他国からの取引提案と要求、知っている各国との関係と見方。規則 AI と同じ局面を読む（`C1-05`） |
| 回合の分割 | LLM 有効時、回合開始は規則の手前で止まり（`bHoldRuleAI`）、`WhenIdle` で路上の答えを回収し、`FRuleSkip` に入れて `RunHeldRules` で補走 |
| プロンプト（Q-056） | すべて `zh-Hans/Prompt.csv` にあり、コードに中国語は書かない。中国語版のみで、システムプロンプト末尾に回答言語を指示する一文（`Prompt.Desk.AnswerIn.<言語>`、`ja` と `zh_Hans`。キーにハイフン不可なので言語の `-` は `_` に置換）。回答言語は設定「LLM の話す言語」（外殻が `XWModelDesk::SetAnswerLanguage`、空 = 画面言語） |
| 失敗（Q-055） | 書式の 1 回の直しを除き、すべて規則 AI へ。再質問せず、失敗率も追わない |
| 再現性（`C0-04`） | 規則に渡した答えは毎回合リプレイログに記録（`picks`、剧情は `stories`）、会話の返答は指令ログへ。リプレイはログどおりで LLM に聞き直さない |
| ログと開発コマンド | 1 呼び出し 1 行で `Saved/XW/CommandLogs/<この局>.llm.jsonl`（無頭の長期実行は `Saved/XW/LLMLogs/`）。`XW.LLM.Status`・`XW.LLM.Use endpoint <アドレス｜->`・`XW.LLM.Last [n]`・`XW.LLM.Reask`・`XW.LLM.Ping`・`XW.LLM.On` |

## 状態とセーブ

| 状態 | 場所 | セーブ |
| --- | --- | --- |
| 先回りの答え（誰・どの決定点・何を選んだか・どの回合用） | `FXWModelDesk` の帳簿 `Book` | しない。読込・世界切替で破棄し、次の回合に聞き直す |
| 直近 20 件の請求と回答 | `FXWModelDesk` の `Traces` | しない（`XW.LLM.Last` で見る） |
| 開閉と接続先 | 開閉はセーブしない。接続先はプレイヤー設定（`UXWGameUserSettings`） | セーブデータには入らない |

セーブ欄なし。旧個人記憶 `ModelMemory`（版 167）と角色档案の埋め込みベクトル（版 168）は削除済み。角色档案は経歴（`BASE.Experience`）、会話は臨世と謁見、決定記録の「LLM が選んだか」は規則 AI の管轄。

## 文字表

| ファイル | キー |
| --- | --- |
| `Content/XW/Text/zh-Hans/Prompt.csv`（中国語のみ。`ja` には置かない） | `Prompt.Desk.*`（決定フレームワークと剧情抉択、`AnswerIn.*`）・`Prompt.Fix.*`・`Prompt.Memo.*`（上奏）・`Prompt.Talk.*`（会話）・`Prompt.Dossier.*`（档案）・`Prompt.Obs.*`（局面）・`Prompt.Decision.*`・`Prompt.Intent.*`・`Prompt.Tendency.*` |
| `Core.csv` | `Prompt.Personality` |
| `UI_Shell.csv` | `UI.Settings.TabModel`・`UI.Settings.LLM*`（設定の LLM タブ） |
| `Settings.csv` | `Settings.LLM`・`Settings.KeyWriteFailed` |

開発コマンドの出力とログは英語（文字表を使わない）。

## 画面

| 画面 | 参照 |
| --- | --- |
| 設定の「LLM」タブ（開閉、接続先、鍵、状態、回答言語） | [ui.md](../../ui.md) の「設定（设置）」 |
| 謁見（群チャット作業台。現状 LLM は接続していない） | [ui.md](../../ui.md) の「群チャット作業台（群聊工作台）」 |

## 長期実行と回帰

| 項目 | 内容 |
| --- | --- |
| 既定 | 長期実行（`XW.Sim.Run`）と場景テストは LLM を開かない。LLM 無効時の 22 項テストと 100 回合 2 局の基線は L8b の各段階で確認済み（文書記載、本稿作成時に未再実行） |
| 止めて補う経路の検証 | `XW.Sim.HoldRules 1` で `XW.Sim.Run` が毎回合規則の手前で止まり、調度を経て補走する（請求は送らない）。結果は通常実行と行単位で一致しなければならない（回帰判定の「照常 / 先停再補」） |
| 実際に聞く | `XW.Sim.LLMTurns N`：`XW.Sim.Run` の最後 N 回合だけ実際に LLM に聞く（毎回合返答を待つ）。ログは `Saved/XW/LLMLogs/sim_*.llm.jsonl` |
| 走らせる前（C0-20・C0-21） | 回帰用の長期実行は `Saved/tools/sim/runs.md` を見て既存の局を流用するか「下一局」に相乗りする。LLM は経済モデル `Scripts/econ/model.py` の対象外（数値調整ではないため） |
| リプレイ | `XW.Replay <セーブ名>` でログどおりに進め、元と一致するかを報告 |
