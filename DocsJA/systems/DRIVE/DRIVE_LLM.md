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

LLM（大規模言語モデル）を有効にしたとき、言葉と方案だけを担う系統。上奏の文面を書き、評議会・謁見・密室小議で神僕の返答を演じ、衆に問う（`AskAll`）ときには方案を出す人に代わって規則が用意した候補から主張するものを選び、理由を書く。
決定はすべて規則 AI が行う（王の決定、個人目標、任務のやり方、他国の物語の抉択、交戦）。LLM が無効・失敗のときはテンプレート文になり、世界は LLM なしでも同じように進む。事実と真偽は規則が決め、LLM は言葉だけを担う（`C0-04`）。
参考：GOAP（F.E.A.R.、目標とやり方を分ける）、Suck Up!（信頼の仕組みで LLM の範囲を決める）、Façade（発話の意図）、Generative Agents（記憶を関連・重要・新しさで選ぶ）、1001 Nights。

## 構成要素

### コードの実際の場所

| 単位 | ファイル | 中身 |
| --- | --- | --- |
| `XWCore: World/ModelDesk` | `Source/XWCore/Public/World/ModelDesk.h`、`Private/World/ModelDesk.cpp` | 名前空間 `XWModelDesk`：上奏・会話・方案の問題と人設の組み立て、ツール書式、回答の整形・解析（エンジン非依存） |
| `XW: LLM/*` | `Source/XW/Public/LLM/XWLLMClient.h`・`XWModelDesk.h`、`Source/XW/Private/LLM/XWLLMClient.cpp`・`XWModelDesk.cpp`・`XWLLMCommands.cpp` | HTTP クライアント `XWLLM`、調度役 `FXWModelDesk`、開発コマンド |

### データ構造

| 名前 | 内容 |
| --- | --- |
| `FDeskWrite` | 1 回の文面の請求（対象の文書 `Document`、`System`、`User`）。上奏・会話の返答・方案で共通 |
| `FXWLLMConfig` | `LLM.csv` から読んだ設定（`Endpoint`・`Model`・`TimeoutSeconds`・`MaxConcurrent`・`bValid`） |
| `FXWLLMUserOptions` | プレイヤー設定（接続先 `Endpoint`。空 = `LLM.csv` のまま） |
| `FXWLLMReply` / `FXWLLMToolCall` | 1 回の呼び出し結果（成否、失敗理由、HTTP コード、本文、思考内容、ツール呼び出し、終了理由、トークン数、所要秒数、待ち行列秒数） |

### 関数群

| 場所 | 関数 | 役割 |
| --- | --- | --- |
| `XWModelDesk` | `BuildMemorial` / `BuildDialogueReply` / `GetWriteToolName` / `GetWriteToolParameters` / `ParseWrite` | 上奏と会話の書き手ツール `write`（`said`・`inner`、会話はさらに `tier`） |
| `XWModelDesk` | `BuildProposal` / `GetProposeToolName` / `GetProposeToolDescription` / `GetProposeToolParameters` / `ParseProposal` | 方案のツール `propose`（`pick`・`said`・`inner`） |
| `XWModelDesk` | `Conform` / `GetToolDescription` | 回答の汎用整形、`write` ツールの説明 |
| `XWModelDesk` | `SetAnswerLanguage` / `AnswerLanguageLine` | 回答言語の指定 |
| `ModelDesk.cpp` 内 | `Persona` | 人設の組み立て（下の「人設」） |
| `FXWModelDesk` | `WriteMemorials` / `ReplyDialogues` / `ProposeDialogues` | 上奏の書き直し、会話の返答、方案 |
| `FXWModelDesk` | `Cancel` / `SetLogPath` / `DescribeTrace` / `NumTraces` | 世界切替で路上の回答を破棄、呼び出しログの場所、直近の記録 |
| `XWLLM` | `SendChat` / `IsAvailable` / `IsEnabled` / `SetEnabled` / `SetUserOptions` / `FindApiKey` / `SaveApiKey` / `NumInFlight` / `NumQueued` | 送信（`bUrgent` で割り込み）、可否、鍵の所在、路上と待ち行列の件数 |

## 主なルール

| 項目 | ルール |
| --- | --- |
| オンラインのみ | OpenAI 互換の口（`LLM.csv` の `Endpoint` = 智譜の互換アドレス、`Model` = `glm-4-flash-250414`）。鍵はまず環境変数 `XW_LLM_API_KEY`、なければ `Saved/XW/LLM.ini`。ログには出さない。同時に `MaxConcurrent`（2）件まで、超過分は待ち行列。HTTP の総時間と無受信時間はどちらも `TimeoutSeconds`（60）秒（UE 既定では 30 秒バイトが来ないと切れるため）。ローカルモデルは使わない（開発機では遅く、ゲームと GPU を奪い合う） |
| 優先順 | 会話の返答と方案が割り込み、上奏の文面は後ろ。接続不可・鍵なし・時間切れはテンプレート文 |
| 開閉 | 設定「ゲーム」タブ（既定は無効）、コンソール `XW.LLM.On`。長時間シミュレーションと場景テストは常に規則のみ |
| プレイヤー設定 | 接続先を変更可（空 = `LLM.csv`）。設定ファイルに保存し、レベルに入るときと「適用」で反映 |
| 決定は選ばない | 規則 AI の決定点、他国の物語の抉択、任務のやり方は LLM に聞かない。長時間シミュレーションと場景はもともと LLM を開かない |
| 回答書式 | ツール引数として送る。`write`：`said`・`inner` は空不可、会話の `tier` は規則の段の上下 1 段以内（0 ~ 2）。`propose`：`pick`（1 ~ 候補数）・`said`・`inner` すべて必須 |
| 回答の読み取り | まず `Conform`（書式どおりに整えるだけで、モデル別の補修はしない）：単値と 1 要素リストの相互読み替え、数字文字列を数値に、欄名の大小・記号違い（`Q1`・`q_1`・`1`）を同一視、余分な外包みを剥がす。なお不合格（欄の欠落・型違い・範囲外・空）ならテンプレート文にし、聞き直さない |
| 交戦 | LLM に聞かない（規則 AI の交戦樹のみ） |
| いつ聞くか | プレイヤーのターンの始まりに、このターン受け取った上奏を書き直させる。群議でプレイヤーが「話す」`Speak` を出したとき（LLM 有効なら返答待ちの印 `bFlag`）その相手に、衆に問う `AskAll` を出したとき方案を出す人に聞く。先回りして聞かず、「次のターン」を押しても待たない |
| 上奏の文面 | そのターンプレイヤーに届いた上奏を、上奏者の口調で書き直す（口に出す言葉 + 心の声を 1 回で）。プロンプトには人設、王への恩・畏・恨（`FKingRegard`）、テンプレートの文面と真偽を載せる。書けなければテンプレート文。文字だけを変え、事実と真偽は規則が決める |
| 会話 | 評議会・謁見・密室小議で神僕が話す言葉。規則が段の範囲と事実を決め、LLM はその範囲で `said`・`inner`・`tier` を書く（`BuildDialogueReply` → `FXWModelDesk::ReplyDialogues`）。プロンプトは人設、恩・畏・恨、その場の最近 8 句、話しかけの意図（`Prompt.Intent.*`）、許される段。返答は出所 LLM の `DialogueReply` として指令ログに入る。無効・鍵なし・時間切れは規則の段のテンプレート文。詳細は `COURT.CourtDay` |
| 方案 | 我が神（プレイヤー）への神僕の提案で、採るかどうかはプレイヤーが決める。衆に問う `AskAll` で並んだ提案の句を LLM に渡す。候補は規則が出す（その巻で使える処理の仕方、一括承認を除く。`XWDialogue::GetProposalCandidates`）。プロンプトは人設、恩・畏・恨、最近 8 句、この案、その人の立場、規則が見積もった方式（`BuildProposal`、`Prompt.Propose.*`）。戻ったら `Talk` の `Repropose`（出所 LLM）でその句の提案と文面を差し替える（`FXWModelDesk::ProposeDialogues`、割り込み。戻る前にプレイヤーが決めた・場を移ったなら出さない）。無効・失敗なら規則の句のまま。謀略の献策・造営の献策は言葉だけで、組み合わせと並びは規則が決める |
| 人設 | 名前・国・性格（`XWPersonality::DescribeForPrompt`）・八維傾向の高い（≥ 65）項と低い（≤ 35）項。人物の詞条（書き込み型と算出型。隠れた恩賜と被注視は本人が知らないので書かない）。最も気にかける 3 人と最も恨む 2 人（関係ネットワークの気にかける度合 `XWBonds::GetCare`・恨み `GetHate` が 0 より大きい生者、高い順）。目立つ心境（対象が自分の心境のうち 50 以上のものを名前と値で）。態度（0 ~ 100、まだ書かれていない項目は書かない）：本国への帰属意識（`Identification`）、王への忠誠・信頼・畏怖（王本人なら書かない）、主に信じる神への信仰・恐れ（`Faith` / `Dread`）。最後に角色档案から重要度と新しさで選んだ数条（`BASE.Experience`）。文字は `Prompt.Desk.*` |
| ターンの分割 | 正式ゲームのターン開始は規則の手前で止まらない（`bHoldRuleAI` は長時間シミュレーションの「止めて補う」と再生だけが使う） |
| プロンプト（Q-056） | すべて `zh-Hans/Prompt.csv` にあり、コードに中国語は書かない。中国語版のみで、システムプロンプト末尾に回答言語を指示する一文（`Prompt.Desk.AnswerIn.<言語>`、`ja` と `zh_Hans`。キーにハイフン不可なので言語の `-` は `_` に置換）。回答言語は設定「LLM の話す言語」（外殻が `XWModelDesk::SetAnswerLanguage`、空 = 画面言語） |
| 失敗（Q-055） | すべてテンプレート文（方案は規則の句のまま）。聞き直さず、失敗率も追わない |
| 再現性（`C0-04`） | 会話の返答と方案の書き直しは出所 LLM の命令として指令ログに入る。再生はログの出所 LLM の命令を出し直し、LLM に聞き直さない。再生ログの 1 ターン 1 行の `skip` は空 |
| ログと開発コマンド | 1 呼び出し 1 行で `Saved/XW/CommandLogs/<この局>.llm.jsonl`（指令ログの隣）。`XW.LLM.Status`（設定・可否・待ち行列）・`XW.LLM.Use endpoint <アドレス｜->`・`XW.LLM.Last [n]`（直近の請求のプロンプトと回答）・`XW.LLM.Ping`・`XW.LLM.On` |

## 状態とセーブ

| 状態 | 場所 | セーブ |
| --- | --- | --- |
| 直近 20 件の請求と回答 | `FXWModelDesk` の `Traces` | しない（`XW.LLM.Last` で見る） |
| この世代で聞いた方案の句 | `FXWModelDesk` の `AskedProposals` | しない。`Cancel`（読込・世界切替）で消す |
| 開閉と接続先 | 開閉はセーブしない。接続先はプレイヤー設定（`UXWGameUserSettings`） | セーブデータには入らない |

自前のセーブ欄はない。角色档案は経歴（`BASE.Experience`）、会話は臨世と謁見、決定記録は規則 AI の管轄。

## 文字表

| ファイル | キー |
| --- | --- |
| `Content/XW/Text/zh-Hans/Prompt.csv`（中国語のみ。`ja` には置かない） | `Prompt.Desk.*`（システムプロンプト、人設・詞条・気にかける人・恨む人・心境・態度、`write` の説明、`AnswerIn.*`）・`Prompt.Fix.*`（整形の不合格の説明）・`Prompt.Memo.*`（上奏）・`Prompt.Talk.*`（会話）・`Prompt.Propose.*`（方案）・`Prompt.Dossier.Header`（档案の見出し。档案の文は中日両方の `Dossier.csv` にあり、`XWText::StrFIn` で常に中国語を取る）・`Prompt.Obs.*`（局面）・`Prompt.Intent.*`（話しかけの意図）・`Prompt.Tendency.*`（八維傾向） |
| `Core.csv` | `Prompt.Personality` |
| `UI_Shell.csv` | `UI.Settings.TabModel`・`UI.Settings.LLM*`（設定の LLM 欄） |
| `Settings.csv` | `Settings.KeyWriteFailed` |

開発コマンドの出力とログは英語（文字表を使わない）。

## 画面

| 画面 | 参照 |
| --- | --- |
| 設定の「LLM」欄（開閉、接続先、鍵、状態、回答言語） | [ui.md](../../ui.md) の「設定（设置）」 |
| 謁見・評議会（群チャット作業台。LLM が返答と方案の文面を書く） | [ui.md](../../ui.md) の「評議の卓（群聊工作台）」 |

## 仕様のみ（実装しない）

群チャット作業台で一時停止して吹き出しを数個（最大 8、複数人にまたがってよい）選び、「誰かに整理させる」で場にいる神僕を 1 人選ぶと、その人が要点カードにまとめて上に固定する。

| 項目 | 仕様 |
| --- | --- |
| 規則が決めるもの | 各吹き出しの話し手と立場（賛成・反対・様子見）、提案の札。整理する人の私心：各話し手との関係（好感・憎しみ・派閥）で、どれを前に書き、どれを略すかが決まる |
| LLM が書くもの | 要点カードの文面（誰が何を主張し、どこで割れているか）。私心どおり自分と盟友に寄せ、心の声に何を伏せたかを書く |
| 無効時 | テンプレート：1 人 1 行「誰・立場・提案」、規則の順で偏りなし |
| できること | 固定、群ファイルへの保存（信用度 = 整理した人のプレイヤーから見た信用）、勅令書へ下書きとしてドラッグ |
| 回数 | 王の動作 1 回 |
| 書き戻し | 略された・伏せられた人が知ると（要点カードを見た人がその場にいる）整理した人への嫌悪 +1（同じ議題は 1 件にまとめる） |

## 長時間シミュレーションと回帰

| 項目 | 内容 |
| --- | --- |
| 既定 | 長時間シミュレーション（`XW.Sim.Run`）と場景テストは LLM を開かない。自動テストはない |
| 止めて補う経路の検証 | `XW.Sim.HoldRules 1` で `XW.Sim.Run` が毎ターン規則の手前で止まり、補って走らせる（請求は送らない）。結果は通常実行と行単位で一致しなければならない（回帰判定の「照常 / 先停再補」） |
| 走らせる前（C0-20・C0-21） | 回帰用の長時間シミュレーションは `Saved/tools/sim/runs.md` を見て既存の局を流用するか「下一局」に相乗りする。LLM は経済モデル `Scripts/econ/model.py` の対象外（数値調整ではないため） |
| リプレイ | `XW.Replay <セーブ名>` でログどおりに進め（出所 LLM の命令も出し直す）、元と一致するかを報告 |
