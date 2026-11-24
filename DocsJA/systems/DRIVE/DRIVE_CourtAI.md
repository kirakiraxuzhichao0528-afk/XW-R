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

他国の王がどう決めるかを受け持つ。他国の王は主人公と同じ仕組み（上奏、命令の受諾判定、勅令）を使い、ここはその中で王が判断する箇所——外交態度、上奏への御裁可、条件交渉への返答、勅令（勅令の組み合わせ）、謀略、在外の職守の指名と単独枠——をまとめる。
`XWAIDecisions::RunCourt` が毎ターン王ツリーの後に走る（プレイヤーの国は通常走らない）。プレイヤーの国には年頭の謀略の献策（`RunSchemeAdvice`）だけを出す。
「相手がどうなっているか」の判断（開戦理由「要地の争奪」、宣戦の目標選び）は自国の認知——自国が見たことのある地図、自国が知っている神跡——を読み、領土・実行は現状を読む。
AI 文明は将来まとめて簡略化する予定。

## 構成要素

| 識別子 | 場所 | 役割 |
| --- | --- | --- |
| `XWAIDecisions::RunCourt(World, Civ, bAsPlayer)` | `AICourt.cpp` | 入口。`World.IsPlayerControlled(Civ) != bAsPlayer` なら何もしない。宮廷を作り → 外交態度 → 御裁可 → 宮廷を作り直し → 勅令 → 謀略。他国（と、自動操縦の代役が臨世にいるとき）は続けて在外の職守の指名 → 単独枠 |
| `XWAIDecisions::RunSchemeAdvice` | 同上 | プレイヤーの国・年頭・進行中の謀略があるときだけ献策 |
| `XWAIDecisions::AnswerBargainsAsPlayer` | 同上 | 主人公の名義で条件交渉に答える（自動操縦の `RunTurn` が使う） |
| `XWAIDecisions::GetApproach` / `GetAggression` / `IssueAsKing` | 同上 | 外交態度の参照、進攻傾向、王として発令（却下されたら圧力で再審、大胆なら強行） |
| `AssignFieldDuties`、`RunExpandSlot` | 同上 | 空いている在外の職守の指名と、出征・未指名時の建都を王が自ら下す単独枠（候補は `XWRules::ListExpandCandidates`、派遣は `XWRules::RunExpandSlot`） |
| `HasPrizeIn`、`KingAimsAt` | 同上 | 開戦理由「要地の争奪」「王の野望」の判定 |
| `XWAICourtImpl::FCourt`、`BuildCourt` | 同上（名前付き名前空間） | 宮廷：王が見える人（役職者、王と付き合いのある人、王の近親）、知っている国、自国が捕らえた他国人、他国に捕らわれた自国人、野営地の族人 |
| `UpdateApproaches`、`RunRescripts`、`RunEdicts`、`RunSchemes`、`RunSchemeAdvice` | 同上 | 各決定点の実行 |
| `GenerateApproach` / `GenerateRescript` / `GenerateBargain` / `GenerateEdict` / `GenerateBundle` / `GenerateScheme` | 同上 | 決定点の候補を出す（`FXWAIOptionRegistrar` で登録） |
| `Fill*`（`FillReward`、`FillGrantAppeasement`、`FillDemote`、`FillExecute`、`FillAppoint`、`FillEnactPolicy`、`FillCity`、`FillForeignPerson`、`FillForeignCiv`、`FillWar`、`FillPeace`、`FillCaptive`、`FillTrade` ほか） | 同上 | 勅令ごとの候補生成 |
| `LoadEdictBundles`、`LoadWarReasons`、`LoadSchemeAdvice`、`LoadPolicyFlavors` | 同上 | データ表の読み込み |
| `DraftCase`（`XWCases::SetDrafter` に登録） | 同上 | 献策などの案の草稿 |
| `XWCaptives::SetAggressionReader` への登録 | 同上 | 落城処置が進攻傾向を読む |

| データ表 | 内容 |
| --- | --- |
| `AI/EdictBundles.csv` | 勅令の組み合わせ 13 組（Purge、WinOver、Staff、Marriage、CityAffairs、Policy、Relief、Train、Friendship、Pressure、War、Intrigue、Captives）と各組の `Max` |
| `AI/SchemeAdvice.csv` | 謀略の目標ごとに対応する組と、献策者を選ぶ四維 |
| `AI/PolicyFlavors.csv` | 国策の風味（王の傾向による重み） |
| `WarReasons.csv` | 開戦理由 3 種（`Line` と定められる戦争目標 `Goals`。計算のしかたはコードが Id で決める） |
| `AI/Options.csv` | 決定点 `King.Approach`、`King.Rescript`、`King.Bargain`、`King.Edict`、`King.EdictBundle`、`King.Scheme` の選択肢と基本重み。`Compensate` 列（考量の連乗の補正）は `King.Approach` の 5 行だけ有効 |
| `AI/Coverage.csv` | 覆盖診断の行。認知の計数 `BelievedMap.ContestedPrize` / `PactSeizeCity` / `PactSeizeHolySite` はここの判断から出る |

## 主なルール

### 決定点

| 決定点 | ルール |
| --- | --- |
| `King.Approach` 外交態度 | 年頭（初対面は即時）に知っている国ごと 1 つ：中立 0.6、友好 1.4 × 好感 × 情、警戒 1.2 × 敵意 × 臆病 ×（2 − 進攻傾向）、敵対 1.6 × 敵意 × 勝てる × 大胆 × 執念深さ × 進攻傾向、畏怖 1 × 勝てない × 臆病。戦争中は敵対・畏怖 × 2、同盟国は友好 × 1.5。現状維持に慣性。最も重いものを取る。この 5 行だけ考量の連乗に補正（`Compensate` 列：各項を v + (1 − v) × (1 − 1/n) × v に引き上げる）をかけ、1 項が小さいだけで全体が 0 にならないようにする。結果は関係ネットワーク（国 → 国、5 種排他）に書き、対外勅令が読む |
| 敵意 | = 国境摩擦（関係値のその項の正の部分）+ `EnmityKingGrudge`（0.5）× 王同士の仇 − `EnmityOpinionShare`（0.5）× 関係値、0 ~ 100 に収める。考量 `A.Dislike`（0 ~ 60 で線形）が読む |
| 進攻傾向 | 国ごとに都度計算（保存しない）：1 + `AggressionTendencyScale`（0.3）×（大胆 + 執念深さ + 野心 − 理智 − 慈悲、各「王の傾向 − 50」）÷ 250、`AggressionMin` ~ `AggressionMax`（0.5 ~ 1.5）。外交態度、宣戦の実力比（÷ 傾向）、落城処置（略奪・虐殺の閾値 ÷ 傾向、`XWCaptives::SetAggressionReader` で登録）が読む |
| `King.Rescript` 御裁可 | 未裁可・保留の上奏をすべて王が自分で裁く（側近の代理裁可はない）：承認 1 × 意に合う × 上奏者を信じる、却下 0.6 × 合わない × 信じない、保留 0.15。提案が実行できないものは承認しない。「意に合う」は事由別：弾劾は対象への仇、賜婚の願いは情（王自身が当人の一方を愛している——愛慕・情欲 ≥ 60——なら承認しない）、請願・嘆願は慈悲、連名の請願は臆病、賑済・減納の願いは慈悲 × 国庫の余裕、造営の献策は理智、その他 0.7 |
| `King.Bargain` 条件交渉への返答 | 受諾判定で条件が出たらその場で答える：受ける 1 × 安い × 気前、断る 0.4 × 大胆 |
| `King.Edict` 勅令 | 毎ターン、開いている勅令ごとに 1 回だけ候補を出して採点。段：緊急 2・志向 1・日常 0。同じ勅令は出した後、重み × 経過ターン ÷ `EdictRepeatTurns`（6） |
| `King.EdictBundle` 勅令の組み合わせ | 候補を `AI/EdictBundles.csv` の 13 組に分ける（1 通が複数の組に入りうる。晋爵は懐柔、削爵は粛清に入り、どちらも基本重み 0.6）。1 組 1 候補：段 = 組内最良の候補の段、重み = 組内の異なる勅令それぞれ最良の 1 件のうち上位 `Max`（3）通の重みの**平均** × 王の傾向（粛清は執念深さ・冷酷、懐柔は情・気前、任免・理財・国策は理智、婚配は情、救済・俘虜は慈悲、歴練は野心、修好は外向、施圧・開戦は大胆、密謀は不誠実）× 王の個人目標との合致（復讐 → 粛清・密謀、蓄財 → 粛清。考量 `B.Goal`）。傾向が中ほどのときの乗数ぶんは基本重みで補ってある。「今ターンは出さない」の基本重みは 1 ÷（今ターン各組の手持ち通数の平均）。双効用で 1 組選び、その数通をまとめて下す。各通は通常どおり勅令の関門を通り、審査で却下されたら圧力で再審、なお通らず大胆 ≥ `EdictForceBoldness`（60）なら強行発布、通らないものは飛ばす。合計 `EdictsPerTurnMax`（6）通まで。プレイヤーの手操作は組を使わない |
| `King.Scheme` 謀略 | 年頭、枠（`XWEdicts::GetSchemeLimit`）が空いていれば 1 件開き、「開かない」（0.5）が選ばれたら止める。目標ごとに 1 つのやり方。候補は関係ネットワークから読む：保護（同盟国が他国と交戦中、× 誠実）、弱体化（交戦中か敵対の国、× 大胆 × 進攻傾向）、懐柔（友好で相手から自国への関係値が `Edicts.BefriendOpinionLine` 60 未満、× 外向）、改宗（自国主神の信徒が相手国で `SchemeConvertShare` 0.1 以上・過半未満、× 割合 × 2 × 野心）、擁立（王の寵臣か近親で無役、× 野心）、育成（同、天使未満、× 次の段の神性閾値への割合 × 情）。同じ目標・同じ相手の重複はなし。主人公の自動操縦の長時間シミュレーションも同じものを使う |
| 謀略の献策 | プレイヤーの国の年頭（`RunTurn` の中でプレイヤーの国だけ走る。自動操縦の長時間シミュレーションでも走る）：進行中の謀略ごとに、今ターンの勅令候補のうち対象が謀略に合うもの（国 = その国・その都市・その人、人 = その人に対するか、その人を派遣する）を `AI/SchemeAdvice.csv` の組から選び、重み合計が最大の組を 1 本の献策にする。献策者は役職者のうち（王への恩 + その四維 ÷ 2）が最大の人、役職者がいなければ自国の成人から選ぶ。謀略の対象本人は出さない。1 謀略につき未裁可は 1 本まで。合う候補がなければその年は出さない。他国の王は出さない（勅令の組み合わせで直接下す） |
| 神授 | プレイヤーの国では、主人公と神授された人はプレイヤーの指示だけを行う（外派の仕事があれば続け、なければ待つ）。神授されていない人は自分の AI で動く。都市の専門職は規則が自動で配置し（`StaffSpecialists`、首都も）、職を固定された人（`bPostLocked`）は動かさない。派遣ツリーは神授された人を選ばない。自動操縦の長時間シミュレーションでは神授を数えない |
| 在外の職守の指名と単独枠 | 毎ターン宮廷の最後：空いている在外の職守（探索・布教・建都・神跡挑戦・救出。機構が引き受けたもの、担当のいるものは除く）を指名する——まだ在外の職守を持たない人を先に、次に（王への恩 − 恨）の高い順、検査を通らなければ次の人（3 人まで）。首都の 2 件（派工・造営）は王が自分で持つので指名しない。出征と、建都の担当がまだいないときは単独枠で王が自ら下す：隊数 = 候補の数 ×（0.75 + 0.5 × 野心）を四捨五入、1 以上・候補数以下、王の個人目標が立身なら 1 隊多い。診断 `[XW.AI] AssignDuty <職守>`、`ExpandSlot <派遣>.<候補>.<派出>` |

### 勅令候補の主なもの

| 類 | 内容 |
| --- | --- |
| 賞罰 | 賞与、理性の葉を賜う（持てばすぐ 1 段昇格できる人だけ——葉より前の関門をすべて通り、昇格の選び方 `XWRules::GetPromotionPicks` で本人の手持ちと首都の庫から選ばれる数件にその葉があり、持てば `CanPromote` を通る。装備はその枠を埋められる人）、恩寵（好感 ≥ 60）・恩寵の取り消し、謁見、婚姻の許可・禁止・引き離し、降格、処刑（王の仇 ≥ 80、または抗命して仇がある）、投獄、減俸、贓物の追徴、密書の権の下賜、賜婚、封爵など。閾値は `AIRules.csv` の「第一版落地 L9c-E1」段（隊を組むとき「同じ隊を嫌がる」線は勅令と共通の `Edicts.TeamRefuseLine`） |
| 任免 | 王に心を寄せない役人を、最も王に寄った無役の人と替える |
| 調停・儀礼・国策 | 自国の仇同士の調停、大赦、新紀年、王室私庫、国策の制定（重み = AIWeight × 風味、`AI/PolicyFlavors.csv`） |
| 都市 | 赤字の都市への拠出（勅令「都市への拠出」、国庫に `SubsidyReserve` 50 を残す）、減免、造営献策の採用、巡察 |
| 派遣（公開・暗中） | 歴練、監視（信じていない役人）、買収・離間・擁立・色仕掛け・醜聞・人質（敵対・警戒国の王と二級官）、暗殺（交戦国の王）、流言・扇動（敵対国）、人質の解放、野営地の族人の受け入れ。率いる人を選ぶ `PickLeader` / `PickTwoLeaders`（歴練・巡察・監視・外国人への謀略・外国への派遣）は、聖堂で奉仕中で年限に満たない人と、昇格が奉仕だけ足りない人（`XWRules::IsHeldByService`、宮廷を作るとき 1 人 1 回判定）を飛ばす |
| 対外 | 宣戦・奇襲・聖戦：態度が敵対、実力比 ≥ `WarPowerRatio`（1.3）÷ 進攻傾向、さらに開戦理由が 1 つ成立すること。宣戦は目標を 1 つ持つ（成立した理由が定められる目標から `XWPacts::PickGoal` が見積もりで選ぶ）。目標が出せなければ宣戦しない。要求を突きつける形の施圧は宣戦の目標として扱う（禁輸・附庸化などの施圧組の勅令は別にある） |

| 開戦理由（`WarReasons.csv`） | 成立条件 | 定められる目標 |
| --- | --- | --- |
| `Hatred`（消えぬ恨み） | 相手への怨 ≥ 60（ナイアーラトテップの憑依も怨に書かれここを通る） | 都市・金・人・臣従 |
| `KingAim`（王の野望） | 王が相手の王への仇 ≥ `WarKingGrudge`（50）、王の個人目標「復讐」が相手の人を指す、または王の大胆 ≥ 70 かつ相手が自国より弱い | 都市・臣従・金 |
| `Prize`（要地の争奪） | 相手の領内（領土は現状を読む）、理性の樹から 12 格以内に、自国が見たことのある落葉の地か、自国が知っている未攻略の神跡がある（`HasPrizeIn`）。あっても自国が見ていなければ数えない（診断 `[XW.Coverage] BelievedMap.ContestedPrize`） | 聖地・都市 |

| 戦争目標（`XWPacts::PickGoal`） | 選ばれるもの |
| --- | --- |
| 都市 | 相手の非首都の都市のうち、自国が中心マスを見たことがあり、自国の首都に最も近いもの。見ていない都市は候補から外す（診断 `BelievedMap.PactSeizeCity`） |
| 聖地 | 相手の領内の未攻略で自国が知っている神跡。なければ相手の領内で自国が見たことのある落葉の地。見ていない・知らないものは外す（診断 `BelievedMap.PactSeizeHolySite`） |
| 金 | 相手国庫の一定割合 |
| 人 | 王の個人目標「復讐」が指す人 |
| 臣従 | 相手の実力が自国 × `Pacts.GoalYieldRatio`（0.5）未満のときだけ |

候補の中から見積もり（金は額、他は目標ごとの AI 評価値）が最も高い 1 つを取る。国に認知がまだないときは見たかどうかで絞らない。

### ここに無いもの

贈り物・厭戦講和・使節・交易は王ツリーの葉（`DRIVE.RuleAI`）。供犠はヨグの国だけが臨世で下す（手元に供犠項のある神託札があるとき、`XWOracles::CheckOffer`）。規則の王は下さない。探査・探索点・探路・布教・建都・神跡挑戦・救出は機構の職守が行い、出征は単独枠（上の「在外の職守の指名と単独枠」）。落城後の略奪・虐殺は落城処置でその場で答える（閾値は進攻傾向で割る）。施圧された側が従うかどうかは施圧の結算（勝てなければ従う）。

### 長時間シミュレーションと回帰

| 項目 | 内容 |
| --- | --- |
| 何で見るか | 400 ターンの覆盖診断（`[XW.Coverage]` の `EdictIssued.*`、`SchemeEnded`、宣戦・講和、認知の計数 `BelievedMap.ContestedPrize` / `PactSeizeCity` / `PactSeizeHolySite`）と `[XW.AI]`（決定点・選択肢ごとの採択回数、選ばれた組の通数 `AIBundleK <組>.<通数>`、`AssignDuty`、`ExpandSlot`）。`XW.Sim.DiploProbe 1` で `[XW.Diplo]` も出る |
| 数値モデル | 勅令の組み合わせは `Scripts/econ/model_edicts.py --new` と `AIBundleK` を突き合わせる |
| 基準線 | ここを変えたら 100 ターン 2 局の基準線を記録し直す（`AGENTS.md` 第九節） |
| 未検証 | 開戦理由と戦争目標は長時間シミュレーションで十分に検証できていない。長時間シミュレーションでは他国同士がほとんど宣戦せず（`AGENTS.md` 第九節）、宣戦側の `BelievedMap.*` 計数も出ていない。応戦・占領は場景テストだけが頼り |
| 詳細 | 開発コマンド・スクリプト・`runs.md`・数値モデルは `DRIVE_PlayerInput.md` の「長時間シミュレーションと回帰」 |

## 状態とセーブ

| 状態 | セーブ | 説明 |
| --- | --- | --- |
| 外交態度 `Approach` | 関係ネットワークと一緒に入る | 国 → 国、値 = 態度の序数 + 1 |
| 謀略 `World.Edicts.Schemes` | 勅令系統のセーブに入る | 開いた謀略（所有は `COURT.Edicts`） |
| `FCourt`、敵意、進攻傾向 | 入らない | 毎回作り直す・都度計算 |
| `AIRecords` | 入る | 決定記録（`DRIVE.RuleAI`） |

## 文字表

| ファイル | キー | 用途 |
| --- | --- | --- |
| `Content/XW/Text/<言語>/Core.csv` | `Rule.Why.Rescript`、`Rule.Why.Edict` | 御裁可・勅令の理由 |

決定点 Id（`King.*`）は文字表のキーではない。開戦理由の表示名のキー（`WarReasons.<Id>.Name`）はどの文字表にもまだない。上の表の訳名（消えぬ恨み・王の野望・要地の争奪）は中国語の原本が書く名前の訳。

## 画面

他国の王には画面がない。プレイヤーに届くものだけ画面に出る：

| 出るもの | 参照 |
| --- | --- |
| 謀略の献策・結盟の申し出 | `DocsJA/ui.md` の「奏上の冊（呈册页）」「文書の裁可（批阅文书页）」の行 |
| 外交態度・宣戦・講和 | `DocsJA/ui.md` の「外交パネル（外交面板）」の行 |
| 謀略の枠 | `DocsJA/ui.md` の「教廷（教廷）」の行 |
| 条件交渉への返答（プレイヤー側） | `DocsJA/ui.md` の「勅令書（谕令单）」の行 |
