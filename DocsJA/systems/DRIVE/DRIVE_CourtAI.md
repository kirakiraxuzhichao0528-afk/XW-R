# 他国朝廷 AI（别国朝廷 AI）

<!-- AUTO:BEGIN（scripts/gen_docs_ja.py が生成。手で直さない） -->
| 項目 | 内容 |
| --- | --- |
| ID | `DRIVE.CourtAI` |
| 系統 | 駆動（AI・ツール）（`DRIVE`） |
| 層 | L5 |
| 実装状況 | 稼働中 |
| 中国語の原本 | `DevDocs/2-Systems/DRIVE/别国朝廷AI.md` |

### 依存関係

| 方向 | 系統 ID |
| --- | --- |
| 上流（これが呼ぶ・読む） | — |
| 下流（これを呼ぶ・読む） | — |

### コードの場所

| 単位 | ファイル |
| --- | --- |
| `XWCore: World/AICourt` | `Source/XWCore/Private/World/AICourt.cpp` |

### データ表（`Content/XW/Data/`）

- `AI/EdictBundles.csv`
- `AI/SchemeAdvice.csv`
- `AI/PolicyFlavors.csv`
- `WarReasons.csv`

### 骨格（共有データ）との関係

| 骨格 | 読み書き |
| --- | --- |
| `BASE.Spatial` | 読み |
| `DRIVE.Commands` | 読み書き |
| `YOG.Reason` | 読み書き |
| `AGENT.Sequence` | 読み |
| `BASE.Network` | 読み書き |
| `BASE.Errands` | 読み書き |
| `BASE.Chronicle` | 読み |
| `BASE.Effects` | 読み |
| `BASE.Documents` | 読み |
<!-- AUTO:END -->

## 概要

他国の王がどう決めるかを受け持つ。他国の王は主人公と同じ仕組み（上奏、命令の受諾判定、勅令）を使い、ここはその中で王が判断する箇所——外交態度、上奏への御裁可、条件交渉への返答、勅令（勅令の組み合わせ）、謀略——をまとめる。
`XWAIDecisions::RunCourt` が毎ターン王ツリーの後に走る（プレイヤーの国は通常走らない）。プレイヤーの国には年頭の謀略の献策（`RunSchemeAdvice`）だけを出す。
中国語の原本は 2.0 でルール AI のカードから分けたもので、AI 文明は将来まとめて簡略化する予定。

## 構成要素

| 識別子 | 場所 | 役割 |
| --- | --- | --- |
| `XWAIDecisions::RunCourt(World, Civ, bAsPlayer)` | `AICourt.cpp` | 入口。`World.IsPlayerControlled(Civ) != bAsPlayer` なら何もしない。宮廷を作り → 外交態度 → 御裁可 → 宮廷を作り直し → 勅令 → 謀略 |
| `XWAIDecisions::RunSchemeAdvice` | 同上 | プレイヤーの国・年頭・進行中の謀略があるときだけ献策 |
| `XWAIDecisions::AnswerBargainsAsPlayer` | 同上 | 主人公の名義で条件交渉に答える（自動操縦の `RunTurn` が使う） |
| `XWAIDecisions::GetApproach` / `GetAggression` / `IssueAsKing` / `PreviewDecision` | 同上 | 外交態度の参照、進攻傾向、王として発令、決定の試算 |
| `XWAICourtImpl::FCourt`、`BuildCourt` | 同上（名前付き名前空間） | 宮廷：王が見える人（役職者、王と付き合いのある人、王の近親）、知っている国、自国が捕らえた他国人、他国に捕らわれた自国人、野営地の族人 |
| `UpdateApproaches`、`RunRescripts`、`RunEdicts`、`RunSchemes`、`RunSchemeAdvice` | 同上 | 各決定点の実行 |
| `GenerateApproach` / `GenerateRescript` / `GenerateBargain` / `GenerateEdict` / `GenerateBundle` / `GenerateScheme` | 同上 | 決定点の候補を出す（`FXWAIOptionRegistrar` で登録） |
| `Fill*`（`FillReward`、`FillGrantAppeasement`、`FillDemote`、`FillExecute`、`FillAppoint`、`FillEnactPolicy`、`FillCity`、`FillForeignPerson`、`FillForeignCiv`、`FillWar`、`FillPeace`、`FillCaptive`、`FillTrade` ほか） | 同上 | 勅令ごとの候補生成 |
| `LoadEdictBundles`、`LoadWarReasons`、`LoadSchemeAdvice`、`LoadPolicyFlavors` | 同上 | データ表の読み込み |
| `DraftCase`（`XWCases::SetDrafter` に登録） | 同上 | 献策などの案の草稿 |
| `XWCaptives::SetAggressionReader` への登録 | 同上 | 落城処置が進攻傾向を読む |

| データ表 | 内容 |
| --- | --- |
| `AI/EdictBundles.csv` | 勅令の組み合わせ 15 組（Purge、WinOver、Staff、Marriage、CityAffairs、Policy、Relief、Expand、Train、Divine、Friendship、Pressure、War、Intrigue、Captives）と各組の `Max` |
| `AI/SchemeAdvice.csv` | 謀略の目標ごとに対応する組と、献策者を選ぶ四維 |
| `AI/PolicyFlavors.csv` | 国策の風味（王の傾向による重み） |
| `WarReasons.csv` | 開戦理由 3 種（Line と定められる戦争目標） |
| `AI/Options.csv` | 決定点 `King.Approach`、`King.Rescript`、`King.Bargain`、`King.Edict`、`King.EdictBundle`、`King.Scheme` の選択肢と基本重み |

## 主なルール

### 決定点

| 決定点 | ルール |
| --- | --- |
| `King.Approach` 外交態度 | 年頭（初対面は即時）に知っている国ごと 1 つ：中立 0.6、友好 1.4 × 好感 × 情、警戒 1.2 × 敵意 × 臆病、敵対 1.6 × 敵意 × 勝てる × 大胆 × 執念深さ、畏怖 1 × 勝てない × 臆病。戦争中は敵対・畏怖 × 2、同盟国は友好 × 1.5。現状維持に慣性。この 5 行だけ考量の連乗に補正（`Compensate` 列）をかけ、1 項が小さいだけで全体が 0 にならないようにする。結果は関係網（国 → 国、5 種排他）に書き、対外勅令が読む |
| 敵意 | = 国境摩擦（関係値のその項の正の部分）+ `EnmityKingGrudge`（0.5）× 王同士の仇 + `EnmityOracleStrike`（20、下記の注）− `EnmityOpinionShare`（0.5）× 関係値、0 ~ 100 に収める。考量 `A.Dislike` が読む |
| 進攻傾向 | 国ごとに都度計算（保存しない）：1 + `AggressionTendencyScale`（0.3）×（大胆 + 執念深さ + 野心 − 理智 − 慈悲、各「王の傾向 − 50」）÷ 250、`AggressionMin` ~ `AggressionMax`（0.5 ~ 1.5）。外交態度、宣戦の実力比、落城処置（略奪・虐殺の閾値 ÷ 傾向）が読む |
| `King.Rescript` 御裁可 | 未裁可・保留の上奏をすべて王が自分で裁く：承認 1 × 意に合う × 上奏者を信じる、却下 0.6 × 合わない × 信じない、保留 0.15。提案が実行できないものは承認しない。「意に合う」は事由別（弾劾は対象への仇、賜婚は情、請願は慈悲など）。精力は廃止済みで、精力不足で側近に代理裁可させることはない |
| `King.Bargain` 条件交渉への返答 | 受諾判定で条件が出たらその場で答える：受ける 1 × 安い × 気前、断る 0.4 × 大胆 |
| `King.Edict` 勅令 | 毎ターン、開いている勅令ごとに 1 回だけ候補を出して採点。段：緊急 2・志向 1・日常 0。同じ勅令は出した後、重み × 経過ターン ÷ `EdictRepeatTurns`（6） |
| `King.EdictBundle` 勅令の組み合わせ | 候補を `AI/EdictBundles.csv` の組に分け、組の重み = 組内の異なる勅令それぞれ最良の 1 件、上位 `Max`（3）通の合計。「今ターンは出さない」（基本重み 1）を加えて双効用で 1 組選び（モデル使用時はモデルが選ぶ）、まとめて下す。各通は通常どおり勅令の関門を通り、審査で却下されたら圧力で再審、なお通らず大胆 ≥ 60 なら強行発布。合計 `EdictsPerTurnMax`（6）通まで。プレイヤーの手操作は組を使わない |
| `King.Scheme` 謀略 | 年頭、枠（`XWEdicts::GetSchemeLimit`）が空いていれば 1 件開き、「開かない」（0.5）が選ばれたら止める。目標ごとに 1 つのやり方：保護（同盟国が交戦中）、弱体化（交戦中か敵対の国）、懐柔（友好で関係値が `Edicts.BefriendOpinionLine` 60 未満）、改宗（自国主神の信徒が相手国で `SchemeConvertShare` 0.1 以上・過半未満）、擁立（王の寵臣か近親で無役）、育成（同、天使未満）。同じ目標・同じ相手の重複はなし |
| 謀略の献策 | プレイヤーの国の年頭：進行中の謀略ごとに、今ターンの勅令候補のうち対象が謀略に合うものを `AI/SchemeAdvice.csv` の組から選び、重み合計が最大の組を 1 本の献策にする。献策者は役職者のうち（王への恩 + その四維 ÷ 2）が最大の人。1 謀略につき未裁可は 1 本まで。合う候補がなければその年は出さない。他国の王は出さない |

### 勅令候補の主なもの

| 類 | 内容 |
| --- | --- |
| 賞罰 | 賞与、下賜（理性の葉はそれで 1 段昇格できる人だけ、`XWRules::PromotesWith`）、恩寵・恩寵の取り消し、謁見、婚姻の許可・禁止・引き離し、降格、処刑、投獄、減俸、贓物の追徴、賜婚、封爵など。閾値は `AIRules.csv` の「第一版落地 L9c-E1」段 |
| 任免 | 王に心を寄せない役人を、最も王に寄った無役の人と替える |
| 調停・儀礼・国策 | 自国の仇同士の調停、大赦、新紀年、王室私庫、国策の制定（重み = AIWeight × 風味、`AI/PolicyFlavors.csv`） |
| 都市 | 赤字の都市への拨款（国庫に `SubsidyReserve` 50 を残す）、減免、営建献策の採用、巡察 |
| 差遣・密諭 | 歴練、監視、買収・離間・擁立・色仕掛け・醜聞・人質（敵対・警戒国の王と二級官）、暗殺（交戦国の王）、流言・扇動、人質の解放、野営地の族人の受け入れ |
| 対外 | 宣戦・奇襲・聖戦：態度が敵対、実力比 ≥ `WarPowerRatio`（1.3）÷ 進攻傾向、さらに開戦理由が 1 つ成立すること。宣戦は目標を 1 つ持つ（成立した理由が定められる目標から `XWPacts::PickGoal` が見積もりで選ぶ）。目標が出せなければ宣戦しない |

| 開戦理由（`WarReasons.csv`） | 成立条件 | 定められる目標 |
| --- | --- | --- |
| `Hatred`（消えぬ恨み） | 相手への怨 ≥ 60（ナイアーラトテップの憑依も怨に書かれここを通る） | 都市・金・人・臣従 |
| `KingAim`（王の野望） | 王が相手の王への仇 ≥ `WarKingGrudge`（50）、王の個人目標「復讐」が相手の人を指す、または王の大胆 ≥ 70 かつ相手が弱い | 都市・臣従・金 |
| `Prize`（要地の争奪） | 相手領内、理性の樹から 12 格以内に落葉の地か未攻略の神跡がある | 聖地・都市 |

### ここに無いもの

贈り物・供犠・厭戦講和・使節・交易は王ツリー（`DRIVE.RuleAI`）。出征・建都・探査・布教・神跡挑戦・救出は派遣ツリー。落城後の略奪・虐殺は落城処置。

注：敵意の `EnmityOracleStrike` は現状いつも 0。`OracleStrikes` が常に false を返す（2.0 で他国に神託が無くなり、ナイアーラトテップの憑依用に残してある。Q-155）。

### 長期実行と回帰

| 項目 | 内容 |
| --- | --- |
| 何で見るか | 400 ターンの覆盖診断（`[XW.Coverage]` の `EdictIssued.*`、`SchemeEnded`、宣戦・講和）と `[XW.AI]`（決定点・選択肢ごとの採択回数）。`XW.Sim.DiploProbe 1` で `[XW.Diplo]` も出る |
| 基準線 | ここを変えたら 100 ターン 2 局の基準線を記録し直す（`AGENTS.md` 第九節） |
| 未検証 | 開戦理由と戦争目標（2.0 落地 B8）は長期実行でまだ検証していない。長期実行では他国同士がほとんど戦争しない状態が続いており（`AGENTS.md` 第九節の Q-125）、応戦・占領は場景テストだけが頼り |
| 詳細 | 開発コマンド・スクリプト・`runs.md`・数値モデルは `DRIVE_PlayerInput.md` の「長期実行と回帰」 |

## 状態とセーブ

| 状態 | セーブ | 説明 |
| --- | --- | --- |
| 外交態度 `Approach` | 関係網と一緒に入る | 国 → 国、値 = 態度の序数 + 1 |
| 謀略 `World.Edicts.Schemes` | 勅令系統のセーブに入る | 開いた謀略（所有は `COURT.Edicts`） |
| `FCourt`、敵意、進攻傾向 | 入らない | 毎回作り直す・都度計算 |
| `AIRecords` | 入る | 決定記録（`DRIVE.RuleAI`） |

## 文字表

| ファイル | キー | 用途 |
| --- | --- | --- |
| `Content/XW/Text/<言語>/Core.csv` | `Rule.Why.Rescript`、`Rule.Why.Edict` | 御裁可・勅令の理由 |
| `Content/XW/Text/<言語>/Data.csv` | `WarReasons.<Id>.Name` | 開戦理由の表示名（`ja`：消えぬ恨み・王の野望・要地の争奪） |

決定点 Id（`King.*`）は文字表のキーではない。

## 画面

他国の王には画面がない。プレイヤーに届くものだけ画面に出る：

| 出るもの | 参照 |
| --- | --- |
| 謀略の献策・結盟の申し出 | `DocsJA/ui.md` の「呈册页」「批阅文书页」の行 |
| 外交態度・宣戦・講和 | `DocsJA/ui.md` の「外交面板」の行 |
| 謀略の枠 | `DocsJA/ui.md` の「教廷」の行 |
| 条件交渉への返答（プレイヤー側） | `DocsJA/ui.md` の「谕令单」の行 |
