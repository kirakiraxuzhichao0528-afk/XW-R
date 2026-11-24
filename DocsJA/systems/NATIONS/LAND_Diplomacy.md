# 外交（外交）

<!-- AUTO:BEGIN（scripts/gen_docs_ja.py が生成。手で直さない） -->
| 項目 | 内容 |
| --- | --- |
| ID | `LAND.Diplomacy` |
| 系統 | 国家（`NATIONS`） |
| 層 | L3 |
| 実装状況 | 稼働中 |
| 中国語の原本 | `DevDocs/2-Systems/NATIONS/外交.md` |

### 依存関係

| 方向 | 系統 ID |
| --- | --- |
| 上流（これが呼ぶ・読む） | — |
| 下流（これを呼ぶ・読む） | — |

### コードの場所

| 単位 | ファイル |
| --- | --- |
| `XWCore: World/Diplomacy` | `Source/XWCore/Public/World/Diplomacy.h`<br>`Source/XWCore/Private/World/Diplomacy.cpp` |
| `XWCore: World/DiplomacyParams` | `Source/XWCore/Public/World/DiplomacyParams.h` |
| `XWCore: World/DiplomacyAcquaintance` | `Source/XWCore/Private/World/DiplomacyAcquaintance.cpp` |
| `XWCore: World/DiplomacyDeals` | `Source/XWCore/Private/World/DiplomacyDeals.cpp` |
| `XWCore: World/DiplomacyShared` | `Source/XWCore/Private/World/DiplomacyShared.h` |
| `XWCore: World/Pacts` | `Source/XWCore/Public/World/Pacts.h`<br>`Source/XWCore/Private/World/Pacts.cpp` |

### データ表（`Content/XW/Data/`）

- `Params.csv#Diplomacy`
- `Params.csv#Pacts`
- `Params.csv#War`
- `WarGoals.csv`

### 骨格（共有データ）との関係

| 骨格 | 読み書き |
| --- | --- |
| `BASE.Documents` | 読み書き |
| `BASE.Effects` | 読み |
| `BASE.Chronicle` | 読み書き |
| `YOG.Reason` | 読み書き |
| `BASE.Network` | 読み書き |
<!-- AUTO:END -->

## 概要

国と国の関係を変える規則：関係の 3 段（平和・警戒・交戦）、関係値（恩・怨と現状項目）、宣戦と和平、戦争目標と戦果、使節、取引、既知（出会い）、情報層、国境、そして盟約（同盟・従属・婚姻・通商・禁輸・貸付・援助・星の伝授）。
プレイヤーは臨世の勅令書で対外の勅令を下すだけで、他国の AI を直接いじれない。他国は関係ネットワーク・世界イベント・自分の認知を通じて動く。
関係の読み取り（敵対か、どの段か）と関係値の記帳口は [敵味方と交戦](BASE_CombatState.md)（`XWRelations`、L2）にあり、ここは規則だけを持つ。

## 構成要素

### 主なデータ構造

| 名前 | 場所 | 内容 |
| --- | --- | --- |
| `FDiplomaticTie` | `Entity/CivilizationTypes.h` | 双方の `FCivilization::Relations` に記す 1 本の関係：`State`・`SinceTurn`・`TruceUntil`・`bDeclaredByUs`・`bSurprise`・`bHolyWar`・`PeaceOfferTurn`（記録なし = 平和） |
| `EDiploOrder` / `EDiploOrderResult` | `Diplomacy.h` | 王の外交指令（警戒宣言・警戒解除・正式宣戦・奇襲・聖戦・和平提案 / 受諾 / 拒否・使節派遣）と可否コード（`InTruce`・`GuardTooShort`・`FaithTooLow`・`Allied`・`IsVassal`・`PeaceTooSoon`・`NoEnvoy` など） |
| `EDealItemKind` / `EDealResult` / `FDealValuation` | `Diplomacy.h` | 取引の項目種類、可否コード、AI の見積もり |
| `FOpinionBreakdown` | `Diplomacy.h` | 関係値の内訳（記帳 + 現状） |
| `FDiplomacyParams` | `Diplomacy.h` | `Params.csv` の Diplomacy 段 |
| `FPactParams` / `FWarScoreParams` | `Pacts.h` | `Params.csv` の Pacts 段・War 段 |
| `EWarGoalKind` / `FWarGoalDef` | `Pacts.h` | 戦争目標 5 種（`City`・`Gold`・`Person`・`Site`・`Vassal`）と `WarGoals.csv` の 1 行（`Amount`・`Score`・`AIValue`） |
| `FWarRecord` | `Pacts.h` | 1 つの戦争：誰が誰に、目標、開戦ターン、戦果の元（奪った城・首都の数、相手の開戦時の成年人数と死者数） |
| `FAllyCall` / `FWorldPacts` | `Pacts.h` | 同盟の召集（プレイヤーが呼ばれた側）、盟約の状態全体（`Calls`・`Wars`、`FXWWorld::Pacts`） |

### 関数群

| まとまり | 主な関数 |
| --- | --- |
| 関係の段 | `XWDiplomacy::Issue` / `CanIssue` / `SetState` / `ForceWar` |
| 使節 | `XWDiplomacy::PostEnvoy` / `RecallEnvoy` / `GetEnvoy` / `IsEnvoy` / `HasDelegation` / `HoldPerson` / `GetPrisonOf` / `AddEnvoySight` |
| 取引と協定 | `XWDiplomacy::ProposeDeal` / `AnswerDeal` / `CanProposeDeal` / `CanAnswerDeal` / `EvaluateDeal` / `ValueDealItem` / `MakeFairer` / `GetAgreements` / `HasAgreement` / `FindDealOffer` / `GetDealOffers` / `CedeCity` |
| 関係値 | `XWDiplomacy::ComputeOpinion` / `GetOpinion` / `GetOpinionLevelName` / `AddStoryOpinion` / `GetFaithFriction` / `GetFaithFrictionParts` / `GetWarWeariness` |
| 既知と情報 | `XWDiplomacy::Knows` / `GetKnownCivilizations` / `GetIntelLevel` / `GetIntelSources` |
| 国境 | `XWDiplomacy::MayEnterTerritory` / `MayTraderEnter` / `HasTradeRouteBetween` |
| 盟約の勅令 | `XWPacts::Handles` / `Check` / `Execute`（`Alliance`・`BreakAlliance`・`AidAlly`・`RefuseAlly`・`Vassalize`・`ReleaseVassal`・`MarriageAlliance`・`AcceptMarriage`・`MarketTrade`・`Embargo`・`Loan`・`Aid`・`Teach`） |
| 盟約の読み取り | `XWPacts::GetPower` / `AreAllies` / `GetSuzerain` / `IsEmbargoed` |
| 戦争目標と戦果 | `XWPacts::ReadGoal` / `PickGoal` / `IsGoalValid` / `YieldsToGoal` / `YieldGoal` / `GiveGoal` / `SetWarGoal` / `IsGoalTaken` / `GetWarScore` / `FindWar` / `FindGoalDef` |
| 毎ターン・毎年 | `XWDiplomacy::TickDiplomacy` / `XWPacts::TickTurn` / `XWPacts::TickYear` |

### 処理の流れ

| 時機 | 処理 |
| --- | --- |
| 毎ターン `XWDiplomacy::TickDiplomacy` | 既知（年頭は伝聞も）→ 和平提案の期限切れ → 信仰摩擦 → 取引と協定 → 入れない外国人を国外へ移す → 関係値の減衰 → 厭戦（自分が宣した戦争で絶望が増える）。停戦明けで平和に戻す処理と厭戦の累加は、相手文明のハンドル順に並べてから回す（結果を決定的にするため） |
| 続いて `XWPacts::TickTurn` | 召集の期限切れを裏切りとする → 片方が消えた、あるいはもう戦っていない戦争を消す |
| 毎年 `XWPacts::TickYear` | 朝貢、従属国の人心、規則 AI の従属国の独立 → 貸付の返済 |
| 宣戦・和平成立・都市の陥落（年代記） | 宣戦：戦争を 1 つ記録、宗主・従属の相互参戦、同盟の召集、宗主への宣戦は独立戦争。和平：戦果で決着。陥落：宣戦側の戦果に加算 |

## 主なルール

### 関係と宣戦・和平

| 項目 | ルール |
| --- | --- |
| 関係の 3 段 | 平和（攻撃不可、支配区域は止めない）・警戒（攻撃不可、支配区域は止める）・交戦（攻撃・占領可）。停戦期間・誰が宣したか・奇襲・聖戦・和平提案と一緒に `FDiplomaticTie` に記す。関係値とは別に持つ（状態と見方を分ける） |
| 誰が下すか | 王（首都の城主）。居場所や瀕死かは問わない。入口は `XWDiplomacy::Issue` |
| 宣戦 | 警戒を `Diplomacy.GuardTurnsBeforeWar`（1 年）続けてから正式宣戦（正式宣戦と国境開放には能力「国境管理」`BorderControl` が必要）。奇襲はいつでも。聖戦は信仰摩擦が第二の線を越えたとき。同盟国とは宣戦・警戒できない（`Allied`）、従属国は単独で宣戦できない（`IsVassal`） |
| 和平と停戦 | 開戦の年はどちらも和平を提案できない（`PeaceMinTurns` 1 年、`PeaceTooSoon`）。提案は `PeaceOfferTurns`（1 年）答えがなければ失効。和平後の停戦は `TruceTurns`（5 年）、その間は宣戦も警戒解除もできない（`InTruce`）。宣戦回数に上限はない |
| 開局の猶予 | 最初の `YogStart.GraceTurns`（5）年は他国がヨグの国に宣戦しない（停戦扱い）。真の開局（`CivBirthParams.bHumanEmergence`）では他国同士も宣戦しない。直接開局のシナリオはヨグだけを守る |
| 戦争目標 | 正式・奇襲・聖戦の宣戦は目標を 1 つ持つ（`WarGoals.csv`）：都市の奪取（首都以外 1 城）・金品の要求（相手国庫の 3 割）・人物の引き渡し（渡されると囚人）・聖地の奪取（神跡のマスと周囲 1 周を自分の最寄りの城へ。落葉の地なら宝図を首都へ）・臣従の強要。命令の `Ids[0]` で種類を指定し、指定がなければ `XWPacts::PickGoal` が出せるもののうち価値最大を選ぶ（金品は要求額、他は `AIValue`。臣従は実力が自分の `Pacts.GoalYieldRatio` 0.5 未満の国だけ） |
| 戦争目標は見たものだけ | `PickGoal` の都市奪取は、自国が市中心を見たことのある首都以外の城のうち自分の首都に最も近いもの。聖地奪取は、相手の領土にあって自国が知っている（`XWExploration::IsKnownBy`）まだ奪っていない神跡、なければ相手の領土で自国が見たことのあるマスの落葉の地。一つもなければその種類は出さない。自国の認知がまだないときは絞らない。王・上奏・目標を指定しないプレイヤーの宣戦はすべてここを通る（[視界と認知](BASE_Vision.md)「見たことがあるものだけ数える」）。外された候補は長時間シミュレーションの診断 `BelievedMap` の `PactSeizeCity` / `PactSeizeHolySite` に数える |
| 威圧 = 目標を示し、渡さなければ戦う | 相手の実力が宣戦側の `GoalYieldRatio` 未満なら、目標を見てそのまま渡し開戦しない（プレイヤーの国も規則 AI の王が代わりに決める）。渡した側は怨を 1 筆（出所 `ForcedYield`、`Diplomacy.OpinionGoalYielded` −7.5）、年代記に「譲歩を強いられた」`GoalYielded`。宣戦や「宣戦された」は記さない。それ以外は開戦し、目標を `FWorldPacts::Wars` に記す |
| 戦果で和平 | 戦果（`Params.csv` の War 段、`ScoreMax` 100 で頭打ち）= 相手の城 1 つ +`ScorePerCity`（25、首都は 2 つ分）+ 相手の開戦時成年人口の死者 1% ごと +`ScorePerDeathPct`（1）+ 目標を手にした +`ScoreGoalTaken`（50）。和平成立時、目標の `Score` に届いていれば目標どおり、届かなければ「戦果 ÷ Score」で按分（金は比例、城・人・聖地・臣従は `AIValue` × 比率の金に換算）、戦果 0 は白紙和平。世界イベント `PactChanged` に `WarResult.Taken / Partial / White` を記す。最後の城を失って初めて滅亡 |
| 規則 AI の和平 | 厭戦が `PeaceWarWeariness`（12、`AIRules.csv`）を越えるか、相手の戦果が `WarScoreYield`（60）に届けば相手の和平を受ける。自分の戦争で戦果が目標の線に届けば和平を提案（`PeaceGoalTaken`） |
| 厭戦 | 心境から導く：正式宣戦の瞬間、宣戦国の生きている人の絶望 +`WearinessDespairFormalWar`（10）、奇襲は +15、聖戦は × `HolyWarWearinessScale`（0.5）。自分が宣した戦争は 1 年ごとに +`WearinessDespairPerWarTurn`（4）。読み値 `GetWarWeariness` = 自国の生きている人の悲痛 + 絶望の平均 |
| 第三国 | 宣戦国を知っている文明だけが「他国への宣戦」を記す |
| 付いてくる従属国 | 宗主が宣戦すると、その国と交戦していない従属国も同じ相手に開戦（`Pacts.VassalFollowWar` = Yes） |

### 関係値

| 項目 | ルール |
| --- | --- |
| 構成 | 片方向、±100 に収める。AI と人が見るだけで規則は変えない。関係値 = 恩 − 怨 + 現状。恩・怨は関係ネットワーク（文明 → 文明、`Goodwill` / `Grievance`）に各 0 〜 `OpinionLimit`（100） |
| 記帳 | `XWRelations::AddOpinion` に出所（`EOpinionSource`）を付けて記す。主な値：正式宣戦された −30・奇襲 −45・聖戦 −15、他国への宣戦 −6、城を奪われた −15、解放された +20、和平 +10、取引 +5、違約 −30、要求 −10、中傷 −10、陰謀露見 −20 |
| 減衰 | 平和・警戒のとき記帳分は毎年 `OpinionRetain`（0.8853）を残す。交戦中は減らない。0.01 未満は 0。関係ネットワーク共通の忘却は使わず外交が行う |
| 現状項目（毎回算出） | 交戦中 `OpinionAtWar`（−20）、相手の使節が常駐 `OpinionEnvoy`（+5）、相手からの交易路 1 本 +2（最大 +6）、信仰摩擦 1 点 × `OpinionPerFriction`（−0.5）、盟約（相手の効果 `OpinionOfUs`）、同じ陣営（自分の主神が旧神ならヨグの国へ +20）、国境摩擦（6 マス以内の城の組 1 つ −6、最大 −30）、神々の宿怨（`PantheonRelations.csv` で遠ざけた組 −15）。政体の違いの項 `RegimeClash` は政体が 1 種類しかないのでつねに 0 |
| 信仰摩擦 | 保存せず毎回算出（`GetFaithFriction`、侵入される側 → 侵入する側）：自国の城で相手の神を信じる人の割合 × `FrictionShareWeight`（200）+ 自国の城で布教している相手の人数 × `FrictionPerPreacher`（10）+ 主神が宿怨なら `FrictionGodFeud`（15）。第一の線 `FrictionGuardLine`（20）を越えると平和が自動で警戒になり、どちらか向きが線上なら解けない。第二の線 `FrictionHolyWarLine`（50）で聖戦可 |
| 外交態度 | 他国の王は毎年、知っている国ごとに中立・友好・警戒・敵対・畏怖のいずれかを決め、関係ネットワークに 1 つの数 `Approach` として記す。規則 AI の対外勅令はこれを読む（敵対で宣戦、友好で同盟・婚姻など）。ヨグの国にはない |
| 聞いている世界イベント | 「都市の主が変わる」：攻略 → 原所有者が新所有者に −15、解放 → +20。「布教開始」：布教しない約束がある相手への布教は違約（−30）で約束も無効 |
| 交易路の好感上限 | ギルド会館は毎年、交易路を開いてきた国に恩 +`Posts.GuildHallGoodwill`（5）、相手の恩が `Posts.TradeGoodwillCap`（10）に達したら止まる |
| 大技の怨 | 出所「大技を放った」`EOpinionSource::Ultimate`：全世界の国が放った国に大きな怨を記す（記帳は B9 の大技側） |

### 使節・既知・情報・国境・取引

| 項目 | ルール |
| --- | --- |
| 使節 | 真人：聖職 `Office.Envoy`（第五位階、定員 = 知っていて交戦していない国、1 国 1 人）+ 関係ネットワークの身分「駐在使節」`Envoy`（人 → 国）。宣教署が立っていれば署が毎年補充（`Duty.Envoys`）、なければ王が「使節を送る」（`SendDelegation`）。首都の成年凡人・無官・城主でない・囚われていない者から選ぶ。条件：交戦していない、相手の首都を見たことがある、まだ使節がいない（`AlreadySent`）、定員と聖職があり人を選べる（`NoEnvoy`）。金は使わない |
| 使節の任地 | 地図から下がり、どの城の名簿にも入らず相手の首都に住む（相手の市民ではない）。俸禄は自国の首都から。相手の関係値 +5、相手首都の周囲 2 マスが見える、情報層 +1 |
| 開戦時の使節 | 双方の常駐使節について 1 回ずつ振る：`EnvoySeizeChance`（30%）で拘束され聖職を解かれる、外れれば自国の首都へ帰る。拘束された者は `EnvoyKillChance`（5%）で殺され原国が怨 `GrievanceEnvoyKilled`（40）、殺されなければ相手の首都に投獄され怨 `GrievanceEnvoyHeld`（20）（その後も毎年 −5）。首都がなくなれば召還 |
| 既知（出会い） | 関係ネットワークの身分 `Met`（片方向）。相手の人か市中心を見た、自国の人が相手の領土に入った、交戦・使節・交易路・協定・提案がある、のどれか。毎ターンの頭にまだ知らない組を調べ、初めてなら身分を記して世界イベント `CivMet`。伝聞：A が B を、B が C を知り、両方がそろってから `HearsayYears`（10）年たつと A も C を知る（計数 `HeardFrom`）。読み口は `Knows` |
| 隣国の探訪 | 機関の毎年の務め `Duty.SeekNeighbors`（宣教署、年 1 人）：首都から `SeekNeighborDistance`（20）マス内に知らない国があれば、首都の手すきの者を「探路」に出す（`Id` = `SeekNeighbor`、目標はその国で首都に最も近い城）。知れば帰城 |
| 情報層 | 唯一の入口 `GetIntelLevel`。外交からは最大 L3（首都を見た・使節・交易路で各 +1）。自国は L5 |
| 国境 | `MayEnterTerritory`：交戦なら入れる、警戒なら入れない、平和なら持ち主が「国境管理」を持っていれば国境開放が必要。文明のない者と怪物は制限なし。入れない領土にいる外国人は毎ターン最寄りの国外の空きマスへ移される |
| 取引（内部 Id `ProposeDeal` / `AnswerDeal`） | 交易路が必要。王が「渡す / 欲しい」の一覧を出し、相手は 5 ターン以内に答える。扱えるのは金・毎ターン金（30 ターン）・城・国境開放・布教しない約束。珍品・戦略資源・物品・図面は不可（`BadItem`、品物は市場へ）。AI は見積もり（`EvaluateDeal`）で答え、関係値で敷居が変わる。規則 AI の王が出すのは相互の国境開放だけ |
| 協定・提案の保存先 | 30 ターン協定は関係ネットワークの計数（`PactGold`・`PactGoldAmount`・`PactNoPreach`・`PactOpenBorders`、値 = 何ターンまで）。取引の提案は文書（種類 `DealOffer`）。開戦で使節を拘束し協定を無効にするのは `SetState(FXWWorld&…)` |
| 和親の求め | 他国の規則 AI の王がプレイヤーの国に「和親」を下すと、その場で処理せず期限（計数 `PactMarriageOffer`）と相手の人（`MarriageOffered`）を記し、突発の「和親の請い」を届ける。許せば勅令「縁組を受ける」、退ければ相手の態度 −`Memorials.MarriageSnub`（5）、期限で失効。他国同士はその場で処理。使節の謁見を無視すると −`EnvoySnub`（5） |

### 盟約（`World/Pacts`）

| 項目 | ルール |
| --- | --- |
| 共通 | 対外の勅令は外交側が検査・結算する。相手の王は見積もりでその場で答え、断られると下せない（`Command.PactRefused`）。数は `Params.csv` の Pacts 段で、すべて仮 |
| 同盟 | 対称の身分 `Ally`。平和、相手の自分への関係値 ≥ `AllianceOpinion`（40）、互いに相手の同盟国と交戦していない、どちらも従属国でない。相手の見積もり = 関係値 − 40 + 共通の敵 × 20 +（自分の実力 ÷ 相手 − 1）× 20、≥ 0 で承諾。片方が宣戦されると規則 AI の同盟国は関係値 ≥ `AllyCallOpinion`（30）で参戦、そうでなければ裏切り（同盟解消、−30）。プレイヤーが呼ばれた側なら召集を記し、首輔（いなければ主人公）が「同盟国の召集」を奏上、`AllyCallTurns`（3）ターン出兵しなければ裏切り。解消は −10。別国からプレイヤーへの同盟申し込みは来書として `AllianceOfferTurns`（5）ターン残る |
| 従属と朝貢 | 身分 `VassalOf`（従属国 → 宗主、排他）。「従属化」は相手の実力 < 自分の半分、関係値 ≥ 20、見積もり = 関係値 − 20 +（1 − 2 × 実力比）× 40。朝貢：年頭に前年の国庫の金収入の `TributeShare`（15%）を宗主へ。相互参戦。従属国は単独で宣戦・同盟・従属化できず、宗主への宣戦は独立戦争。従属国の人は宗主国への認同が毎年 +1、自国 −1。規則 AI の従属国は実力が宗主の 80% に達するか関係値 < 0 で年頭に独立を求める。「従属の解除」で関係値 +10 |
| 婚姻同盟 | 自国の成年未婚の 1 人を出し、相手の王が自国の未婚成年の王族（子・兄弟姉妹）から年長で婚俗が許す者を選ぶ。相手の関係値 ≥ 0 で承諾。賜婚として扱い、出した者は相手の籍に入り首都へ移る（`MarriedFrom`）。両国の恩 +20、一方が死ぬと `MarriageDeathGoodwillLoss`（10）減る。心に別の恋人がいれば王への恨み +15 |
| 通商・禁輸・貸付・援助・星の伝授 | 通商：平和・禁輸なし・関係値 ≥ −10、20 ターン、両国間の交易路 1 本につき金 +2（計数 `PactMarket`）。禁輸：身分 `Embargo`、両国間の交易路は開けず走っているものも断つ、相手 −20・その同盟国 −10。貸付：国庫から金を貸し、関係値 ≥ −30 で受ける。元本 × 1.4 を 4 年で返す（毎年元本 25% + 利息 10%）、滞ると −10。援助：金か国庫の物品、相手 + 見積もり ÷ 10（最大 20）。星の伝授：自分が点け相手がまだで前提はそろっている星を 1 つ、相手がその場で点け +15 |

> コードとの差：`FPactParams::MarriageLoverHatred` の C++ 既定値は 30 だが `Params.csv` は 15（上の表はこちら）。`Diplomacy.h` 冒頭の注釈は国境管理の能力を旧名「拓疆」で呼んでいる。

> 情報の読み方の残り：戦争目標の金品要求は相手の本当の国庫を、王の実力比べは本当の国力を読んでいる（Q-233、下の「保留中の問題」）。

## 状態とセーブ

| 状態 | 場所 | セーブ |
| --- | --- | --- |
| 関係の 3 段・停戦・宣戦者・奇襲・聖戦・和平提案 | 双方の `FCivilization::Relations`（`FDiplomaticTie`） | 文明と一緒に入る |
| 恩・怨、外交態度 `Approach` | 関係ネットワークの国対国モジュール（`Nation`） | 入る（セーブ版 185） |
| 既知 `Met`、伝聞 `HeardFrom`、駐在使節 `Envoy`、同盟 `Ally`、従属 `VassalOf`、禁輸 `Embargo`、嫁ぎ元 `MarriedFrom` | 関係ネットワークの身分と計数 | 入る |
| 協定・来書の期限・貸付 | 関係ネットワークの計数（`PactGold` / `PactGoldAmount` / `PactNoPreach` / `PactOpenBorders` / `PactMarket` / `PactAllianceOffer` / `PactMarriageOffer` / `LoanPrincipal` / `LoanOwed` / `LoanArrears`） | 入る |
| 取引の提案 | 文書（種類 `DealOffer`） | 入る |
| 召集と進行中の戦争 | `FXWWorld::Pacts`（`FWorldPacts`：`Calls`・`Wars` の `FWarRecord`） | 入る（セーブ版 185 で召集 + 戦争に置き換え） |
| 信仰摩擦 | 保存しない（毎回算出）。シナリオ用の `FXWWorld::DebugFriction` もセーブに入らない | — |

## 文字表

`zh-Hans` と `ja` の両方に同じキーがある。

| ファイル | キー接頭辞 | 用途 |
| --- | --- | --- |
| `Enums.csv` | `Enum.EDiplomaticState.*`・`Enum.EDiploOrder.*`・`Enum.EOpinionSource.*`・`Enum.EDealItemKind.*`・`Enum.OpinionLevel.*` | 関係の段、外交指令、関係値の出所、取引項目、関係値の段（友好・中立・敵視） |
| `Enums.csv` | `Enum.EChronicleKind.WarDeclared`・`PeaceMade`・`GoalYielded`、`Enum.EWorldEventKind.CivMet`・`PactChanged` | 年代記の種類、世界イベント名 |
| `Chronicle.csv` | `ChronicleText.WarDeclared.*`・`ChronicleText.PeaceMade`・`ChronicleText.GoalYielded.*`（目標の種類ごとの文） | 年代記の文 |
| `Core.csv` | `Command.Pact*`（`PactRefused`・`PactWrongState`・`PactLowOpinion`・`PactVassal` など）・`Command.EdictNoTarget`・`Command.EdictNoGold`・`Deal.*` | 勅令が下せない理由、取引の文 |
| `Panels.csv` | `DealTable.*` | 取引表 |
| `Data.csv` | `Edicts.<Id>.Name / .Desc`（`Alliance`・`Vassalize`・`MarriageAlliance`・`AcceptMarriage`・`MarketTrade`・`Embargo`・`Loan`・`Aid`・`Teach` など）、`WarGoals.<Id>.Name` | 勅令名、戦争目標名 |
| `UI_Diplo.csv` | `UI.Diplo.*` | 外交パネル |

`WarResult.Taken / Partial / White` と `WarGoal.<種類>` は世界イベント `PactChanged` に付ける Id で、文字表のキーではない。

## 画面

| 画面 | 内容 |
| --- | --- |
| 外交パネル | 読み取り専用。諸国ページ（関係図、国ごとの情報・実力・関係・態度、関係値の記帳と現状の内訳、信仰摩擦 3 項目 `GetFaithFrictionParts`、情報の出所 `GetIntelSources`）と戦事ページ（目標と戦果、厭戦、「第 N 年から和平を提案できる」（開戦年 + `PeaceMinTurns`）と提案済みか、同盟と従属、年代記、観戦への入口）。宣戦・和平・使節・取引のボタンはない。`DocsJA/ui.md` の『外交パネル（外交面板）』の行を参照 |
| 勅令書 | 宣戦・和平・盟約などの対外勅令は臨世の勅令書で下す。`DocsJA/ui.md` の『勅令書（谕令单）』の行を参照 |
| 奏上の冊 / 文書の裁可 | 同盟の申し込み・同盟国の召集・和親の請いは奏上・祈願として届く。`DocsJA/ui.md` の『奏上の冊（呈册页）』『文書の裁可（批阅文书页）』の行を参照 |
| 大事 | 宣戦（国・理由：正式 / 奇襲 / 聖戦）の大事カード。`DocsJA/ui.md` の『大事カード（大事弹卡）』の行を参照 |
| 観戦 | 戦果分 `XWPacts::GetWarScore` を本年の戦果カードに出す。`DocsJA/ui.md` の『観戦（观战）』の行を参照 |

まだ作っていない表示：「伝聞」でどの国から聞いたか（関係ネットワーク `Met` の事由を読む）を外交ページの冒頭に書くこと。

## 保留中の問題（挂起）

| 番号 | 内容 |
| --- | --- |
| Q-233 | 情報の 2 項目がまだ真の値を読む：宣戦の金品要求は相手の本当の国庫、王の実力比べは本当の国力。情報（駐在使節・交易路・見た城）から読むようにするには別に方案が要る。待設計 |
| Q-052 | 取引の「人」の項目（人質・亡命）が未実装。途径・信仰・忠誠・継承に関わる。待設計 |
| Q-053 | 間諜：「外国の城にいて市民に数えない」状態が要る（真人の使節側は実装済み）。待設計 |
| Q-114 | 神ごとの特色で関係値を 1 筆記す：ヨグ＝ソトースの遊牧の天幕を他国の境に建てると、その国の自国への関係値が下がる（新しい記帳の種類が要る）。待実装 |
| Q-156 | シナリオ `w2b-1` 信仰衝突が赤のまま：出産条件を緩めた後、厭戦の実測が期待値とずれる（7.25 / 6.26、期待 5.56 / 4.0）。待定 |
