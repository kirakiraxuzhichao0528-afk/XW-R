# 勅令（敕令）

<!-- AUTO:BEGIN（scripts/gen_docs_ja.py が生成。手で直さない） -->
| 項目 | 内容 |
| --- | --- |
| ID | `COURT.Edicts` |
| 系統 | 教廷・朝政（`COURT`） |
| 層 | L3 |
| 実装状況 | 一部実装 |
| 中国語の原本 | `DevDocs/2-Systems/COURT/敕令.md` |

### 依存関係

| 方向 | 系統 ID |
| --- | --- |
| 上流（これが呼ぶ・読む） | — |
| 下流（これを呼ぶ・読む） | `COURT.CourtDay` |

### コードの場所

| 単位 | ファイル |
| --- | --- |
| `XWCore: World/Edicts` | `Source/XWCore/Public/World/Edicts.h`<br>`Source/XWCore/Private/World/Edicts.cpp` |
| `XWCore: World/EdictActions` | `Source/XWCore/Private/World/EdictActions.cpp` |
| `XWCore: World/EdictActionsShared` | `Source/XWCore/Private/World/EdictActionsShared.h` |
| `XWCore: World/EdictDuties` | `Source/XWCore/Private/World/EdictDuties.cpp` |
| `XWCore: World/EdictChecks` | `Source/XWCore/Private/World/EdictChecks.cpp` |
| `XWCore: World/EdictInstant` | `Source/XWCore/Private/World/EdictInstant.cpp` |
| `XWCore: World/EdictSchemes` | `Source/XWCore/Private/World/EdictSchemes.cpp` |
| `XWCore: World/EdictsShared` | `Source/XWCore/Private/World/EdictsShared.h` |

### データ表（`Content/XW/Data/`）

- `Edicts.csv`
- `EdictKinds.csv`
- `SchemeGoals.csv`
- `MemorialCauses.csv#SchemeAdvice`
- `ReignNames.csv`
- `Params.csv#Edicts`

### 骨格（共有データ）との関係

| 骨格 | 読み書き |
| --- | --- |
| `DRIVE.Commands` | 読み書き |
| `BASE.Errands` | 読み書き |
| `BASE.Network` | 読み書き |
| `BASE.Chronicle` | 読み書き |
| `BASE.Effects` | 読み書き |
| `BASE.Documents` | 書き |
| `YOG.Reason` | 読み書き |
<!-- AUTO:END -->

## 概要

プレイヤー（ヨグの国の王）が自国に下す命令の系統。主人公のいる城を除き、プレイヤーは勅令と奏上を通じてしか世界に影響できない。勅令は 22 の種（国策・任免・封賞・考課・出征・密謀など）に分かれ、臨世の中で 1 回に 3 道まで下す。
担当者は聴令（[聴令](AGENT_Obedience.md)）で従うかを判定され、重要な勅令は聖印院が差し戻すことがある。長い案件は任務（`BASE.Errands`）として進み、陰謀（`Scheme`）で複数の勅令を束ねられる。他国の王も規則 AI（または LLM）で同じ勅令を使う。

## 構成要素

| 区分 | 名前（コード上） | 役割 |
| --- | --- | --- |
| 勅令表 | `FEdictDef`、`EEdictClass`（`Policy` / `Appoint` / `Dispatch` / `Rescript` / `Reward` / `Rite` / `Foreign`）、`EEdictSettle`（`Instant` / `Errand` / `Play`）、`EEdictTarget`、`EEdictReview`、`Edicts.csv` | 1 道 1 行。`Kind`（種）・`Route`（`Edict` / `Free` / `Rescript` / `Delegated` / `Entry` / `Delete`）・`Verb`・`Stake`・危険度・費用・冷却など |
| 種 | `FEdictKindDef`、`EdictKinds.csv` | 22 種。分類（8 門）と解放する機関 |
| 国ごとの状態 | `FCivEdictState`、`FWorldEdicts` | 冷却、年号、約束、抗命、陰謀 |
| 差し戻し | `ERegimeReview`、`EEdictReviewMode`（`Normal` / `Pressure` / `Force`）、`FEdictVote`、`FEdictReviewResult`、`XWEdicts::Review`、`NeedsReview` | 封還の判定と結果 |
| 約束 | `FEdictPromise`、`FEdictDefiance` | 許諾の約束と「保護」、罰されなかった抗命 |
| 陰謀 | `ESchemeStatus`、`FScheme`、`XWEdicts::OpenScheme` / `CloseScheme` / `CheckOpenScheme`、`GetSchemeLimit`、`CountActiveSchemes` | 陰謀の開閉 |
| 検査と実行 | `XWEdicts::Check` / `Execute`、`IsUnlocked`、`GetCooldownLeft`、`UsesCourt`、`Find` / `FindByVerb` / `FindKind`、`GetDanger` | 勅令の検査、実行、解放判定、臨世の回数を使うか |
| 勅令書への読み取り | `XWEdicts::GetCandidates`、`Estimate`、`GetDetail` | 担当者の候補、見積り、細目 |
| 拡張点 | `SetDispatch`、`SetAfterExecute`、`SetAmendHooks` | 他系統が勅令の処理を登録する |
| ターン | `XWEdicts::TickTurn`、`GetReignText` | 約束の期限・抗命・陰謀の判定・年号 |

実装の分担:

| ファイル | 受け持ち |
| --- | --- |
| `Edicts.cpp` | 表の読み込み、解放、冷却、封還（`Review` / `NeedsReview`） |
| `EdictActions.cpp` | 検査と実行の入口（`Check` / `Execute`）、陰謀の開閉、拡張点、勅令書への読み取り |
| `EdictChecks.cpp` | 新しい勅令の対象の検査、任務に出る人手の検査 |
| `EdictInstant.cpp` | 即時に決算する勅令、任務の開始、任務完了時の決算 |
| `EdictDuties.cpp` | 約束、専任の指名と考課、国策の 2 道 |
| `EdictSchemes.cpp` | 年号表、陰謀の目標表と判定 |
| `EdictsShared.h`、`EdictActionsShared.h` | 内部共有 |

## 主なルール

### 臨世での勅令

| 項目 | 現在のルール |
| --- | --- |
| 種と経路 | `EdictKinds.csv` の 22 種: 国策・任免・褒賞・育成・考課・下賜金・買付・式典・婚姻・国交・盟約・圧力・出征・宣戦と講和・神跡討伐・投獄・断罪・赦免・造営・築城・巡察・密謀（分類 8 門と解放する機関つき）。`Edicts.csv` の `Route`: `Edict`（勅令）、`Free`（回数を使わない）、`Rescript`（案の中のみ）、`Delegated`（委任）、`Entry`（入口）、`Delete`（削除予定） |
| 開拓類の候補 | 都市の建設・出征・探査・探索点・神跡挑戦の 5 道は、目標を地図で選ばず、規則 AI が並べる候補（`XWRules::ListExpandCandidates`、行き先 1 か所と隊 1 組で 1 件）から選ぶ。既定は先頭。担当者欄のある勅令（出征・神跡挑戦・探索点）は隊長を替えられる。候補がなければ下せない。救出は職責のみ |
| 回数 | ヨグの国の王が自分で内容を決める勅令（`Route` が Edict で、承認済みの奏上の提案 `bRescripted` でないもの）は、臨世の中でのみ、1 回の臨世に `Edicts.CourtUses`（3）道まで（`FCourtSession::EdictsUsed`）。原指令を下す勅令（国策の制定・撤回、宣戦・講和、賜婚、任命、珍品を賜う、供犠、使節派遣）も数える。案の中の提案、委任、専任の指名、経手人（`Delegate`: 機関の主事や職責で指名された人が派遣するもの）のあるもの、他国の王は数えない。臨世の外は「勅令は臨世の時のみ」、使い切れば「回数を使い切った」で却下 |
| 封還 | 聖印院（`Inst.PrivySeal`）のみ。表の `Review` が Yes（または HighOffice で対象が第 3 位階以上の神官）で、聖印院が立ち、掌印神官長が王本人でない場合、重み `Stake` + 彼自身の損 + 彼の王への不満（意志の負の部分）が `Edicts.SealStakeLine`（20）を超えれば差し戻す。約束（−`WillPromise` 20）・圧力（−`WillPressure` 10）は一部を相殺。王は強行できる（本国の人の王への尊敬 −`ForceRespect` 5、掌印神官長の王への憎悪 +`ForceHatred` 2.5、`EdictForced` を発行）。他国も聖印院を立てていれば同じ。立てていなければ誰も差し戻さない |
| 密令 | 暗中の勅令（`Secret` が Yes）は聖印院の差し戻しを受けない |
| 神戦・シュブ＝ニグラス遠征 | 「出征」種の `GodWar`、`ShubExpedition`。突発案を通さず、勅令書の軍務門から臨世の中でのみ下す（1 道を使う） |
| 解放 | 機関に従う（`IsUnlocked`）。勅令自身の `Unlock`（大赦は告解廷、一件巡察は聖職監察院）、なければ種の `Unlock` を見て、その国がその機関を一度でも立てていれば下せる（`XWInstitutions::WasFounded`、後継の機関に替わっても可）。両方空なら開始時から可。開始時 65 道。下せない時は「この勅令を下す機関がまだ立っていない」 |
| 謁見 | 臨世は `Edicts.SummonsPerCourt`（2）回。臨世の外は `Edicts.SummonsPerYear`（3）人 / 年（人数で数え、相手は開いている突発案の責任者・奏上した人・主題の人に限る）。主人公が遍在で現れて直接会うものは数えない。神性は使わない。回数は `FCourtSession`（`SummonsUsed`・`SummonYear`・`SummonsThisYear`） |
| 代行 | 臨世の代行は批閲の段で王の代わりに勅令を下す。規則 AI の王の手を一通りなぞった後、別国朝廷 AI（`DRIVE`）の判断をもう一度回す。神託札に合う勅令の重み ×3 |

### 検査と実行

| 項目 | 現在のルール |
| --- | --- |
| 下し方 | 旧指令を包む勅令（`Verb` あり）は原指令を下し、指令層の関門が先に勅令の検査を通す。新しい勅令は動詞 `IssueEdict`（Id、Target / TargetCity / TargetCiv / Actor / People / Amount / Slot / bFlag、`Review`、`Promises`、`Scheme`） |
| 検査の順 | 未実装 → 解放 → 冷却 → 金貨 → 封還 → 対象 → 担当者と隊（任務） → 担当者の聴令（`XWObedience::Judge`）。どこかで失敗すれば金は引かず理由を返す |
| 誰が下せるか | 主人公（プレイヤーまたはシナリオ）、他国の王（規則 AI または LLM）。開発コマンドや自国の別の人物が出すものは対象外 |
| 害ある勅令（`Harms`） | 担当者が対象を大切に思えば断る（[聴令](AGENT_Obedience.md)）。「保護」の約束中に下せば違約（信頼 −`BrokenTrust` 10、憎悪 +`BrokenHatred` 5、正統性 −`BrokenLegitimacy` 1） |
| 派遣 | `Class = Dispatch`。暗中の勅令には `Secret = Yes`。界面用の `Group`、規格を選ぶ `PlanKind`、指令 `Method`（派遣の方法）。「命令の変更」`Recall` はプレイヤーのみ、即時、危険度 0 |
| 一人の仕事（`Solo`） | 布教・修行・都市の建設・救助・探索・土地整備・駐屯・偵察・命令の変更・マスでの就労・救済・買い付け・一件の巡察。神授された人に下すときは聴令を判定しない |
| 複数の目標 | 指令 `Targets`（任務類は `Actors` と 1 対 1、1 件に担当者 1 人。人手が足りなければ下せず、補佐は付けられない）。目標ごとに 1 件ずつ処理し、回数・冷却・封還は 1 道分、金貨は目標数分 |
| 期限 | 指令 `Deadline`（年）。任務の期限はこれに従う |
| 世界イベント | `EdictIssued`（Detail に細目）、`EdictDone`（人間関係は `EdictDone.<勅令>` で感情を書く）、`EdictDistorted`、`EdictForced`、`EdictExposed`、`SchemeEnded` |

### 主な個別勅令

| 勅令 | 内容（数値は占位） |
| --- | --- |
| 褒美 `Reward` | 小 `RewardSmall`（20）/ 大 `RewardLarge`（60）金貨。国庫（王室私庫も可）→ 本人の財布。感謝 + 好感。同僚の彼への憎悪 +`RewardEnvy`（1） |
| 寵愛 / 寵愛を解く | 「寵臣」を 1 国に `FavoriteMax`（1）人まで。寵臣の任務進度 +`FavoriteProgressPct`（20）%、同僚の彼への憎悪 +`FavorEnvy`（2.5）。撤回は本人の王への憎悪 +15、同僚の軽蔑 +`DisgraceContempt`（10） |
| 降職 | 聖職を撤去（`XWOffices::Demote`）。総督は城主の座も撤去し、城で規則に従い選び直す。本人の王への憎悪 +10、尊敬 −3、王の彼への信頼 −20。同僚の王への畏怖 +`DemoteFear`（3）、彼への軽蔑 +`DisgraceContempt`（10） |
| 処刑 | 対象は自国の人（主人公・王を除く）。同僚と同城の者の畏怖 +`ExecuteFear`（10）。二級職以上は封還の対象 |
| 大赦、年号 | 大赦: 冷却 5 年。`TargetCity` の城（空なら全国）の影の地下牢にいる本国の人を釈放、減俸を停止。範囲の城は `AmnestyYears`（3）年、安寧 +`AmnestySerenity`（10）（城の年帳 `AmnestyUntil`）。王への憎悪 −5、好感 +3、畏怖 −5。改元: 冷却 10 年、50 金貨、正統性 +`ChangeEraLegitimacy`（5）。王が代わると自動で改元（`ReignNames.csv`、正統性の加算と費用なし） |
| 慶功 `Celebrate` | 30 金貨、冷却 5 年、本国の人の王への尊敬 +`CelebrateRespect`（2） |
| 罷免 `Dismiss` | すべての聖職を撤去。同僚は王を畏れ、彼を軽んじる。対象が第 3 位階以上なら封還の対象 |
| 分封 | 世襲封建。本国の成人と本国の城（首都以外）を選び、附庸領主に任じる。封還の対象 |
| 造営 `Construct` | 国策類。本国の首都以外の城を選ぶ。`Slot` が種類（0 区域・1 建築・2 構築神跡・3 改良）、`Ids[0]` が何か、`Tile` がどの格（建築は不要）。その城の建城計画の先頭に挿入する。改良は格がその城の `OwnedTiles` 内にあり、`XWImprove::CanBuildAt` が通る場合のみ（王が堤防・水路・林場などを指名し、城主が人を出すときに先に修める）。王（プレイヤー）のみが使い、規則 AI の王は下さない |
| 調停 | 双方どちらかの憎悪が `MediateFeud`（40）以上のとき。双方の相手への憎悪を `MediateRelief`（15）減、王への感謝 +`MediateGratitude`（3） |
| 世襲許可 / 和親承諾 | `GrantHereditary`（爵位を世襲に、爵位は上げない）、`AcceptMarriage`（案の中のみ。他国からの和親の申し入れが有効な間、相手の申し出どおりに婚姻を行う） |

### 内容審査で加わった手法

| 手法（種） | 内容（数値は占位） | 回数 |
| --- | --- | --- |
| 専任の指名 `AssignDuty`（任免） | `Ids[0]` で首都の割り振り・首都の造営・布教・探索・築城・神跡挑戦・救助のいずれか（職責 `Duty.*`、1 種 1 人）。引き継ぐ機関が立っていれば指名できない（`XWInstitutions::IsDutyTakenOver`）。本国の成人で王・主人公以外。指名された人は毎年 `InstitutionDuties.csv` の Assignee 行に従って働く | 使わない（`Free`） |
| 転封 `MoveFief`（褒賞） | 領主の封地の主城を本国の王領の城（首都以外）に替える。両城の年産の差 × `MoveFiefScale`（上限 `MoveFiefCap`）で感謝または憎悪 | 使う |
| 爵位の追贈 `PosthumousPeer`（褒賞） | 本国の故人に `Slot` の等級を追贈（以前の追贈より高いこと）。世襲（`bFlag`）なら最年長の成人の子が封地のない爵位を得る | 使う |
| 優先昇格 `PromoteFirst`（育成） | 王 →彼に `PromoteFirst`。同時に `PromoteFirstMax`（3）人まで。昇格の人選で先頭に置き、昇格すれば外れる | 使う |
| 考課 `Evaluate`（考課） | `People` の聖職者を、直近 `EvaluateYears`（10）年の任務の成否で採点（成功 1 ～ 4 点、失敗 −`EvaluateFailPenalty` 2）。`EvaluateUpScore`（6）以上で 1 位階昇格、0 未満か汚職発覚で罷免。王が `Up` / `Keep` / `Dismiss` で差し替えられる | 使わない |
| 救済 `Relief`（下賜金、任務） | 本国の城へ `Amount` 金貨を担当者が運ぶ。届いた分は城へ、その城は `ReliefYears`（5）年安寧 +`ReliefSerenity`（15）。着服分は城の年帳の汚職に記録 | 使う |
| 買い付け `Purchase`（買付、任務） | 城（他国も可）の市場で `Amount` の予算まで `Ids[0]` の品を安い順に国庫で買う（`XWMarket::BuyFor`） | 使う |
| 葬儀の下賜 `Funeral`（式典） | 前回の臨世以後に死んだ本国の故人に 1 度だけ | 使う |
| 投獄 / 釈放 `Release` / 特赦 `Pardon`（赦免） | 投獄は影の地下牢へ。釈放は地下牢の本国の人を出す。特赦は在監・減俸・追徴をすべて解く（`XWRevenue::Pardon`） | 使う |
| 爵位の回復 `RestorePeer`（赦免） | 削爵で失った等級（計数 `PeerLost`）を 1 等返す | 使う |
| 一件の巡察 `InspectCase`（巡察、任務） | `Slot` の案件（本国で開いている、未調査のもの）を調べる。成功すればその年の奏上を事実と照合し、虚偽は王に真の数を示して案件に `bFoundFalse` を記す | 使う |

### 陰謀（Scheme）

| 項目 | 現在のルール |
| --- | --- |
| 開き方 | 目標の種類は `SchemeGoals.csv`。数の上限は `GetSchemeLimit`（政体表の `Schemes` 列など）。開いても臨世の回数は使わない。神僕の献策が採用されれば 1 回使い、その組の勅令を一度に下す |
| ターン | `XWEdicts::TickTurn` が判定。成功・失敗・放棄・無効（`ESchemeStatus`） |
| 交好 | `BefriendOpinionLine`（60）に達すれば成功 |

## 状態とセーブ

| 状態 | 置き場所 | 備考 |
| --- | --- | --- |
| 勅令ごとの冷却、年号（キー・開始ターン・使用数・王） | `FXWWorld::Edicts.Civs`（`FCivEdictState`: `LastIssued`・`Reign`・`ReignStartTurn`・`ReignCount`・`ReignKing`） | セーブに入る |
| 王の約束 | `FWorldEdicts::Promises`（`FEdictPromise`） | 計数 `PromiseRest` は関係ネットワーク |
| 罰されていない抗命 | `FWorldEdicts::Defiances`（`FEdictDefiance`） | |
| 陰謀 | `FWorldEdicts::Schemes`（`FScheme`）、`NextScheme` | |
| 寵臣・弱み | 関係ネットワークの `Favorite`、`Leverage` | 勅令が書く |
| 専任・指名昇進 | 関係ネットワークの職責 `Duty.CapitalLabor` / `Duty.CapitalBuild` / `Duty.Preach` / `Duty.Explore` / `Duty.FoundCity` / `Duty.Trial` / `Duty.Rescue`（人 → 本国）、`PromoteFirst`（王 → 人） | 勅令が書く |
| 造営の計画、減俸と追徴の額 | `CityPlans`、`Revenue` | 他系統の状態。勅令が書く |
| 臨世の回数 | `FCourtSession::EdictsUsed`（[臨世と謁見](COURT_CourtDay.md)） | |

セーブ版: 144（世界の `Edicts` 段）、146（約束に「誰を保護」、抗命の記録）、147（造営の計画、減俸と追徴の額）、175（奏上に `Scheme` と `Bundle`）。

## 文字表

| ファイル | キー接頭辞 |
| --- | --- |
| `Content/XW/Text/<言語>/Data.csv` | `Edicts.<Id>.Name` など（勅令名・説明）、`EdictKinds.*`、`SchemeGoals.*`、`ReignNames.*` |
| `Content/XW/Text/<言語>/Core.csv` | `Command.Edict*`（勅令の拒否理由） |
| `Content/XW/Text/<言語>/Game.csv`、`Explore.csv` | `Edicts.*`（それぞれ少数） |

## 画面

| 画面 | 参照 |
| --- | --- |
| 勅令書: 簡易版（1 巻）、完全版 4 ステップ（門 → 種 → 対象と担当者 → 下す）、密令（入口の「密令」段）。勅令書は `GetCandidates` / `Estimate` / `GetDetail` と `XWObedience::Judge` / `MakeBargain` を読む | [ui.md](../../ui.md) の「勅令書（谕令单）」 |
| 臨世の外殻: 左下の「勅令」で勅令書を開く | [ui.md](../../ui.md) の「臨世の外殻（临世外壳）」 |
| 神戦・シュブ＝ニグラス遠征: 勅令書第 2、3、4 画面に専用の表示 | [ui.md](../../ui.md) の「勅令書（谕令单）」 |
| 造営: 勅令書に造営の入口はまだない（種類・項目・格を選ぶ欄がなく、区域・建築・構築神跡・改良のいずれも画面からは下せない）。指令層と城主の実行は通っている | — |
