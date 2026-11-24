# 指令と観測（指令与观察）

<!-- AUTO:BEGIN（scripts/gen_docs_ja.py が生成。手で直さない） -->
| 項目 | 内容 |
| --- | --- |
| ID | `DRIVE.Commands` |
| 系統 | 駆動（AI・ツール）（`DRIVE`） |
| 層 | L5 |
| 実装状況 | 稼働中 |
| 中国語の原本 | `DevDocs/2-Systems/DRIVE/指令与观察.md` |

### 依存関係

| 方向 | 系統 ID |
| --- | --- |
| 上流（これが呼ぶ・読む） | — |
| 下流（これを呼ぶ・読む） | — |

### コードの場所

| 単位 | ファイル |
| --- | --- |
| `XWCore: World/Commands` | `Source/XWCore/Public/World/Commands.h`<br>`Source/XWCore/Private/World/Commands.cpp` |
| `XWCore: World/Observation` | `Source/XWCore/Public/World/Observation.h`<br>`Source/XWCore/Private/World/Observation.cpp` |
| `XWCore: World/ObservationActions` | `Source/XWCore/Private/World/ObservationActions.h`<br>`Source/XWCore/Private/World/ObservationActions.cpp` |
| `XWCore: World/ObservationJson` | `Source/XWCore/Private/World/ObservationJson.cpp` |
| `XWCore: World/AIParams` | `Source/XWCore/Public/World/AIParams.h` |
| `XWCore: World/Replay` | `Source/XWCore/Public/World/Replay.h`<br>`Source/XWCore/Private/World/Replay.cpp` |

### データ表（`Content/XW/Data/`）

なし

### 骨格（共有データ）との関係

| 骨格 | 読み書き |
| --- | --- |
| `BASE.Effects` | 読み |
| `BASE.Chronicle` | 読み書き |
| `YOG.Reason` | 読み書き |
| `BASE.Errands` | 読み |
| `BASE.Documents` | 読み |
<!-- AUTO:END -->

## 概要

プレイヤー・ルール AI・大規模言語モデルが共有する「動詞」の層と、AI が見てよい世界（観測）と、一局の再生（リプレイ）をまとめた系統。中国語の原本は旧「指令層」「観測層」「再生」の 3 枚を 1 枚に合わせたもの。
世界を変える入口は `XWCommand::Issue` だけ（底層約束 `C0-08`）。AI が読めるのは自分の文明の認知範囲だけで、真の世界は読まない（`C1-05`）。
この系統は骨格でもあり、他の系統はカード頭の `backbones` で読み書きを宣言する（読みの入口 `XWCommand::Check` と `XWObserve::`、書きの入口 `XWCommand::Issue` と `XWCommand::AddGate`）。
不変の結果を保証するため、記録するのはモデルの回答とプレイヤーの命令の 2 つだけ（`C0-04`）。

## 構成要素

### 指令（`World/Commands`）

| 識別子 | 役割 |
| --- | --- |
| `FXWCommand` | 1 つの指令：`Verb`、`Issuer`（下令者）、`Actor`、`Delegate`（経手人）、`Source` と引数（`Tile` / `Tiles`、`Target`、`People`、`City`、`TargetCity`、`TargetCiv`、`Item` / `Items`、`Id` / `Ids`、`Slot`、`Amount`、`bFlag`、`Gives` / `Wants`、`Review`、`Promises`、`Scheme`、`Method`、`bRescripted`、`Targets` / `Actors`、`Deadline`、`Quote`、`Doc`、`Case`、`Amends`、`Reason`） |
| `ECommandVerb` | 動詞。末尾にだけ追加する。`GetCommandVerbRole` で個人・都市・文明のどれかが決まる |
| `ECommandRole` | `Person` / `City` / `Civilization` |
| `ECommandSource` | `Rule` / `Model` / `Player` / `Scenario` / `Dev`。記録だけで権限には影響しない |
| `FCommandResult` | `bOk`、`Code`（各系統の理由名をそのまま使う）、`Text` |
| `XWCommand::Check` | 検査だけ（世界を変えない） |
| `XWCommand::Issue` | 検査して通れば実行、成否にかかわらず記録 |
| `XWCommand::AddGate` / `FXWCommandGateRegistrar` | 他系統が「検査」と「実行後」の 2 つのフックを登録する関門。検査は権限と動詞の検査の後に走り、止められる。指令層からは呼び返さない（現在は `EdictActions.cpp`、`Exploration.cpp` が登録） |
| `XWCommand::ToJson` / `ToJsonObject` / `FromJson` / `LogEntryToJson`、`FCommandLogEntry` | 指令の JSON と指令ログの 1 件 |
| `XWCommand::IsGranted` / `IsGrantedSolo` | 神授された人か（プレイヤーが直接操作する）／神授された人への「一人の用事」（勅令表の Solo、受諾判定なし）か |

### 観測（`World/Observation`）

| 識別子 | 役割 |
| --- | --- |
| `XWObserve::ObservePerson` → `FPersonObservation` | 一般の人の局面：自分、周囲 `AI.ObsRadius`（4）格の見たことのある格、見える人、見たことのある都市 |
| `XWObserve::ObserveCity` → `FCityObservation` | 城主の局面：自分の都市、市民、都市中心から `AI.CityObsRadius`（6）格、王が今ターン下した命令 |
| `XWObserve::ObserveCivilization` → `FCivObservation` | 王の局面：自国、各都市の要約（`FCitySummary`）、他国（`FObservedCiv`） |
| `XWObserve::ToJson`（3 種）、`DescribeDealItem` | モデルに渡す JSON（項目名は英語、中身は現在の言語） |
| `FAIParams` | `Params.csv` の `AI` 段（`ObsRadius`、`MaxMoveCandidates`、`CityObsRadius`、`EventKeepTurns`、`RuleAI`） |
| `EventsForPerson` / `EventsForCity` / `EventsForCiv`（`Observation.cpp` 内） | 「最近起きたこと」を立場ごとに切り出す |

### 再生（`World/Replay`）

| 識別子 | 役割 |
| --- | --- |
| `XWReplay::SkipToJson` / `SkipFromJson` | 1 ターン分のルールへの受け渡し（`FRuleSkip`）を再生ログの 1 行 `{"turn":N,"skip":{…}}` と相互変換。大規模言語モデルは決定を選ばないので、`FRuleSkip` は現在空（古いログの `picks`・`stories`・`modelStories` は読んでも無視） |
| `XWReplay::NormalizeLogLine` / `ParseLogLine` | 指令ログの行を比較用に正規化（通し番号 `Seq` を除く）・分解（ターン、出所、指令 JSON） |

## 主なルール

### 指令

| 項目 | ルール |
| --- | --- |
| 権限 | 個人の指令は本人だけ（実行者 = 下令者）。都市の指令は城主、城主が空位または城外なら王が代わりに下す（主人公は城外でも在任扱い）。文明の指令は王、空位なら `NoKing`。物語の選択はその文明の誰でも |
| プレイヤーが直接動かせる人 | 出所 `Player` の個人指令は主人公と神授された人にだけ出せる。それ以外の人には `UseDispatch`（派遣を出す） |
| 戦いは指揮しない | 出所 `Player` の攻撃 `Attack`・空過 `Pass`・都市の攻撃 `CityAttack`・都市の空過 `CityPass` は `AutoBattle` で止める。戦いは各自が規則 AI で戦う（場景と規則 AI は出せる） |
| 排産と購入 | 出所 `Player` の建物の予約 `EnqueueBuilding`・構築神跡の予約 `EnqueueWonder`・購入 `Purchase` は `UseEdict` で止める。排産と購入は勅令（造営・造営計画の採用・都市への拠出）で行い、首都の排産も城主（規則 AI の城主ツリー）に任せる。プレイヤー事件に「首都の生産キューが空」はない。プレイヤーの国の首都は一度に 1 件しか予約できない（`OneAtATime`。ほかの都市と AI の都市は複数可） |
| 未成年 | 個人指令の実行者と探索の同行者は成人であること。そうでなければ `Minor` |
| 経手人 `Delegate` | 機関の長または指名された人が王の授権で代わりに下す（下令者は王のまま、受諾判定も王に対するものとして判定）。経手人つきの指令は臨世の回数を使わない。実行者が条件交渉を持ち出したら、長が規則どおりにその場で答え、条件は国庫から払う。指令ログの JSON に `Delegate` を記録 |
| 検査の深さ | 「完全」= 各系統の既存の `Can…` を呼ぶ。「汎用」= いくつかだけ見て、実行時に失敗することもある |
| 受諾判定 | プレイヤーがヨグの国の人に「大事」の指令を出すと、検査通過後・実行前に受諾判定を問う。条件交渉は `Bargain` を返して条件を記録、先延ばし・拒否は `Delayed` / `Refused`、いずれも本人の台詞付き。条件には `AnswerBargain` で答える。他国の王の指令と経手人つきの指令では、条件交渉に規則がその場で答え、応じなければ `BargainRefused` |
| 勅令 | `IssueEdict`（文明の指令、王が下す。Id = 勅令。他国の王も規則 AI で出す）、謀略の `OpenScheme` / `CloseScheme`。`Review`（圧力・強行発布）、`Promises`（約束で票を買う人）、`Scheme` も記録。古い指令を包む勅令（宣戦・任命・賜婚など）は関門で勅令を検査し、星が未点灯なら全文明で `EdictLocked`。ヨグの国の勅令（勅令の経路のもの）は臨世でしか出せず（`EdictNotInCourt`）、1 回の臨世で `Edicts.CourtUses`（3）道まで（`EdictUsesOut`）。上奏の裁可で通った提案と経手人つきの指令は回数を使わない |
| 御裁可 | `Rescript`、`ReadInner`、`DelegateRescript`、案の処理 `HandleCase`（Slot = 案、Id = 処理の仕方） |
| 国策・職位 | `EnactPolicy` / `RevokePolicy`（結果 `EPolicyResult`）、`AppointOffice`、`NameHeir` |
| その他の動詞 | 賜婚 `ArrangeMarriage`、贈り物 `Gift`（受諾判定なし、`XWTastes::CanGive` / `Give`）、落城都市の処置 `PacifyCity`（`Conciliate` / `Suppress` / `Edify`）、手動任命 `ReplaceOfficer`、研究 `SetResearch`（前提が点いた星ならどれでも）、群議 `Talk`（`Quote`・`Doc` 付き） |
| 臨世と権能 | 臨世の進行 `CourtBegin` / `CourtNext` / `CourtGoTo` / `EndCourt`、神託札の引き直し `SwapOracle`（主人公のみ）。権能 `YogLook` / `YogPresence` / `YogOmnipresence` / `YogPanel` / `YogFate`、究極権能 `Ultimate`、神戦 `GodWar`、シュブ＝ニグラス遠征 `ShubExpedition` |
| 市場と競売 | `MarketBuy` / `MarketSell` / `MarketConsign` / `AuctionSubmit` / `AuctionBid`（個人の指令） |
| プレイヤー専用 | 目的地への移動 `GoTo`・待機 `Standby`・自動操縦 `Delegate`・飢えで誰を死なせるか `Starve`・後回し `PutOff`・物語の選択 `ChooseStory`・条件への返答 `AnswerBargain` など、画面入力のためだけの動詞 |
| 指令ログ | `FXWWorld::CommandLog`（メモリ内）。ゲーム層が毎ターン `Saved/XW/CommandLogs/<開始時刻>_<種>.jsonl` に追記（`XWCore` はファイルを書かない）。句柄は「添字.世代」、人・都市・文明は名前でも可、格は `[列, 行]`。目標格のない `Tiles` は `null` |

### 観測

| 項目 | ルール |
| --- | --- |
| 認知だけ | ルール AI もモデルも観測層の局面だけを読む。他国の内情は情報層で切る |
| できること | 動詞ごとに候補指令を並べ、`XWCommand::Check` を通ったものだけを出す。1 つも通らなければ理由を出す。昇格・術式装備・探索は部品だけ渡す |
| 最近の出来事 | `XWEvents::Note` の世界事件を `AI.EventKeepTurns`（2）ターンだけ保持し、立場ごとに見える分だけ。文明分は情報の段階に応じて知っている国同士の宣戦・講和・易主も含む |
| 研究候補 | 各幹の研究可能な星をすべて候補にする |
| 厭戦 `warWeariness` | 自国の生きている人の悲嘆 + 絶望の平均（`XWDiplomacy::GetWarWeariness`、0 ~ 200） |

### 再生

| 項目 | ルール |
| --- | --- |
| 記録するもの | 大規模言語モデルの回答とプレイヤーの命令だけ。ルール・乱数・決算は決定論的 |
| 再生 | セーブから出発してルールは通常どおり走る。ルールへの受け渡しは再生ログ（`<局>.replay.jsonl`、指令ログの隣、正式ゲームでは毎局書く、1 ターン 1 行）から読む（現在は空）。指令ログから出所がプレイヤー・開発コマンド・大規模言語モデルの命令を読み、そのターンのルールの後に元の順で出し直す（規則 AI は大規模言語モデル出所の命令を出さない） |
| 指令だけでは足りない理由 | ルールも世界の乱数を振るので、ルールを走らせないと乱数がずれる |
| 入口 | `XW.Replay <セーブ名>`（ゲーム内。セーブを読み、指令ログどおりに進めて最後に命令を照合）と、長時間シミュレーションのコンソール変数 `XW.Sim.Replay <ログ>`（`XW.Sim.Run` が再生ログ `*.replay.jsonl` と隣の指令ログで毎ターン規則を止めて再生し、指令ログを 1 件ずつ照合） |

### 長時間シミュレーションと回帰

| 項目 | 内容 |
| --- | --- |
| 不変性 | 再生と元の局を行単位で照合。テストは `XW.Core.Determinism` |
| 長時間シミュレーションの命令 | 長時間シミュレーションでも全命令は指令ログに残る。自動操縦の局では `[XW.Auto]` に `Cmd.<動詞>.<結果>` が数えられる |
| 詳細 | `DRIVE_PlayerInput.md` の「長時間シミュレーションと回帰」 |

## 状態とセーブ

| 状態 | セーブ | 説明 |
| --- | --- | --- |
| `FXWWorld::CommandLog` | 入らない | 指令ログ（別ファイル `Saved/XW/CommandLogs/*.jsonl`）。`FCommandLogEntry::Reason` はメモリ内だけ |
| 再生ログ `*.replay.jsonl` | 入らない | 指令ログの隣の別ファイル |
| 関門の登録 | 入らない | 起動時に静的登録 |
| 観測の局面 | 入らない | 毎回作る。最近の出来事もメモリ内だけ |

## 文字表

| ファイル | キー接頭辞 | 用途 |
| --- | --- | --- |
| `Content/XW/Text/<言語>/Enums.csv` | `Enum.ECommandVerb.*`、`Enum.ECommandSource.*`、`Enum.ECommandRole.*` | 動詞・出所・役割の表示名 |
| `Content/XW/Text/<言語>/Core.csv` | `Command.*` | 指令層の結果文（一部は `Data.csv`、`Explore.csv` にもある） |
| 同上 | `Obs.*` | 観測の「できない理由」など |
| `Content/XW/Text/zh-Hans/Prompt.csv` | `Prompt.Obs.*` | モデル向け観測の文（モデル用プロンプトは翻訳しない） |

## 画面

専用画面はない。プレイヤーの操作はすべてここの動詞になる：

| 操作 | 参照 |
| --- | --- |
| 地図の左クリック選択・右クリック命令 | `DocsJA/ui.md` の「権能欄・右クリックメニュー（权能栏与右键菜单）」「タイル強調層」の行 |
| 勅令・条件交渉への返答 | `DocsJA/ui.md` の「勅令書（谕令单）」の行 |
| 御裁可・案の処理 | `DocsJA/ui.md` の「奏上の冊（呈册页）」「文書の裁可（批阅文书页）」の行 |
| 群議 | `DocsJA/ui.md` の「評議の卓（群聊工作台）」の行 |
