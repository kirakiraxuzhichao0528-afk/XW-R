# 呈報（呈报）

<!-- AUTO:BEGIN（scripts/gen_docs_ja.py が生成。手で直さない） -->
| 項目 | 内容 |
| --- | --- |
| ID | `DRIVE.PlayerEvents` |
| 系統 | 教廷・朝政（`COURT`） |
| 層 | L5 |
| 実装状況 | 一部実装 |
| 中国語の原本 | `DevDocs/2-Systems/COURT/呈报.md` |

### 依存関係

| 方向 | 系統 ID |
| --- | --- |
| 上流（これが呼ぶ・読む） | — |
| 下流（これを呼ぶ・読む） | — |

### コードの場所

| 単位 | ファイル |
| --- | --- |
| `XWCore: World/PlayerEvents` | `Source/XWCore/Public/World/PlayerEvents.h`<br>`Source/XWCore/Private/World/PlayerEvents.cpp` |
| `XWCore: World/Alerts` | `Source/XWCore/Public/World/Alerts.h`<br>`Source/XWCore/Private/World/Alerts.cpp` |
| `XWCore: World/Memorials` | `Source/XWCore/Public/World/Memorials.h`<br>`Source/XWCore/Private/World/Memorials.cpp` |
| `XWCore: World/MemorialsShared` | `Source/XWCore/Private/World/MemorialsShared.h`<br>`Source/XWCore/Private/World/MemorialsShared.cpp` |
| `XWCore: World/MemorialsInspect` | `Source/XWCore/Private/World/MemorialsInspect.cpp` |
| `XWCore: World/MemorialsBatches` | `Source/XWCore/Private/World/MemorialsBatches.cpp` |
| `XWCore: World/MemorialsEvents` | `Source/XWCore/Private/World/MemorialsEvents.cpp` |
| `XWCore: World/Cases` | `Source/XWCore/Public/World/Cases.h`<br>`Source/XWCore/Private/World/Cases.cpp` |

### データ表（`Content/XW/Data/`）

- `PlayerEvents.csv`
- `MemorialCauses.csv`
- `CaseKinds.csv`
- `CaseAsks.csv`
- `CaseActions.csv`
- `CaseDramas.csv`
- `Params.csv#Memorials`

### 骨格（共有データ）との関係

| 骨格 | 読み書き |
| --- | --- |
| `DRIVE.Commands` | 読み書き |
| `BASE.Documents` | 読み書き |
| `BASE.Chronicle` | 読み書き |
| `BASE.Network` | 読み書き |
| `BASE.Effects` | 読み |
| `BASE.Errands` | 読み |
| `YOG.Reason` | 読み |
<!-- AUTO:END -->

## 概要

ヨグの国（プレイヤーの国）に「いま処理すべきことは何か」を集め、プレイヤーに見せる待ち行列の系統です。奏章（呈報）、案（案件）、警報、開局の待ち事項の四つを扱います。

奏章は臣下が王（主人公）へ上げる文書で、王は臨世の「奏上の冊」で案件単位にまとめて裁可します。ターンを止めるのは開局の首都選びと、年のうちに処理が必要な突発の案だけで、他の事項は年報や警報に流れます。ここには現在有効な規則だけを書き、未実装の新設計は含めません。

## 構成要素

| 区分 | 名前（コードどおり） | 役割 |
| --- | --- | --- |
| 待ち事項 | `FPlayerEventDef` / `FPlayerEvent`、`XWPlayerEvents::Collect` / `Make` / `FindDef` | 毎ターン現算（保存しない）するヨグの国の待ち事項。表は `PlayerEvents.csv`（`Kind`・`Blocks`・`Ready`） |
| 先送り | `XWPlayerEvents::CanPutOff` / `PutOff` | 「いったん放置」の記録（文明側に保存） |
| 奏章 | `FMemorial`、`FMemorialProposal`、`FMemorialCauseDef`、`FWorldMemorials`、`FCityYearSnapshot` | 奏章の記録・添付の提案・事由表・世界全体の保存領域・前年の城の状態 |
| 列挙型 | `EMemorialForm`（Report / Request / Proposal / Impeach / Petition / Memo / Confession）、`EMemorialStatus`（Pending / Held / Done / Suppressed / Expired）、`EMemorialVerdict`（Approve / Reject / Amend / Hold / Read）、`ECaseSubject`（None / Person / City / Civ / Errand / Scheme / Institution / Clique） | 形態・状態・朱批・案の主題 |
| 奏章の処理 | `XWMemorials::GetPending` / `CanRescript` / `Rescript` / `GetProposal` / `ReadInner` / `CanDelegate` / `SetDelegate` / `DecideDelegated` / `NoteAmended` / `Lapse` / `TickTurn` / `TickYear` | 朱批、心の声の閲覧、代批、ターン・年頭の処理 |
| 案 | `FCaseKindDef` / `FCaseActionDef` / `FCaseAskDef`、`XWCases::File` / `ResolveOwner` / `PrepareBook` / `GetBook` / `CanHandle` / `Close` / `OnCourtClosed` / `GetDelegates` / `Preview` | 奏章を案にまとめ、担当者を決め、処理・既定の展開・「どうなるか」の予測を行う |
| 警報 | `FAlertLine` / `FAlertItem`、`XWAlerts::Collect` | 読み取り専用の警報（保存しない）。国ごとに赤を先、金を後に並べる |

処理の流れは、世界の出来事 → 奏章を生成し上位へ順に提出 → `XWCases::File` で案にまとめる → 臨世開始で `XWCases::PrepareBook` が奏上の冊を作る → 指令 `HandleCase` で処理 → 臨世終了時に `XWCases::OnCourtClosed` が未処理の案を既定の展開で処理、です。

| 時機 | 処理 |
| --- | --- |
| 世界の出来事が起きたとき | その場で奏章を生成し、上位への提出まで済ませる |
| ターン終了（勅令の後） | `XWRules::TickDelegatedRescripts`（代批）→ `XWMemorials::TickTurn`（外交書簡・期限切れ・留中の失望） |
| 年頭（他の年次処理の後） | `XWMemorials::TickYear`（年末報告・請安・弾劾・請願・恋愛） |

## 主なルール

ターンを止めるのは開局の首都選びだけです。`PlayerEvents.csv` に `Block` と書かれた他の事項はターンを止めず、ルール委任（`XWAutopilot::ResolveEvents`）が代行内容を知るために残されています。

### 案（案件）

| 項目 | 規則 |
| --- | --- |
| 案に入る条件 | 王の手元に届いた（抑え込まれていない）奏章を、事由表の `CaseKind`・`Asks`・`Subject` で案にまとめる。要望が「知悉のみ」（`CaseAsks.csv` の `ToReport`）のものは案に入らず年報へ。案があるのはヨグの国だけ |
| 併合 | 同国・同案種・同主題で開いている案のうち、開案が直近 `Memorials.CaseMergeCourts`（1）臨世以内のものを一巻にまとめる |
| 担当者 | `CaseKinds.csv` の `Owners` を左から見て最初に見つかった人。王自身は担当になれず、告発の案では被告もなれない。奏章が届くたびに再計算し、誰もいなければ担当なし |
| 突発 | 事由表 `Sudden` が Yes の奏章の案。突発の案は処理を終えないと年を終えられない（`XWCases::CountOpenSudden`） |
| 奏上の冊 | 臨世の開始時に担当者を再決定し、推奨の処理（提案つきなら「準」、担当者がいれば「交辦」、なければ「不理」）を付け、内殿執事長が一巻ごとに一節を書く（文書種別 `CaseBrief`）。突発の案が先、あとは要望の緊急度順 |
| 処理 | 指令 `HandleCase`（`CaseActions.csv`）。準・駁・保留は未裁可の奏章を一通ずつ朱批、交辦は委ねた神官が代批の考え方で処理、不理は臨世の終わりまで放置。臨世の外では突発の案への処理（`bBetweenCourts`）のみ。改・調査は勅令を伴う（`Via` = `Edict`） |
| 既定の展開 | 臨世終了時に開いている案は要望に従う（`XWCases::OnCourtClosed`）。嘆願は申し出た者の感恩 −`Memorials.CaseIgnoreGraceDown`（5）、金・糧の請求と功の誇示は恨み +`Memorials.CaseIgnoreResent`（5）。未裁可の奏章は失効（`Lapse`） |
| 「どうなるか」予測 | `XWCases::Preview(World, 線号, 処理, 委任先)` が実行・人物・現地の三文を現行規則から推定する（読み取り専用、決算には影響しない） |
| 改・調査・起案 | 改は勅令に `Amends` を付けて下す（同種の提案に限る）。調査は勅令「巡察」で、調査員が途中の間は既定展開に進まない。起案は律典庭を立てた後、臨世内で一巻に一度だけ（`Drafter` / `DraftTurn`）、一組最大 `Memorials.DraftMax`（2）道 |
| 量刑 | 汚職の手がかり・災害の隠蔽の責任追及は量刑の提案を伴う。隠蔽の割合が `Memorials.SentenceDockRatio`（0.2）未満は罰俸、`SentenceDemoteRatio`（0.5）未満は降格、それ以上は下獄 |
| 劇 | `CaseDramas.csv` の三条（襲爵の争い・尾大不掉・俸禄滞納の怨み）。奏上の冊の作成時に判定して案に付く（`Dramas`）。決算は変えない |
| 代行（ルール委任） | 奏上の冊を推奨どおり処理し、勅令は朝廷 AI を主人公の立場で走らせる。神託札に合う勅令の重みは `Oracle.AutopilotEdictBoost`（3）倍 |

### 奏章と事由

| 項目 | 規則 |
| --- | --- |
| 受け手 | ヨグの国は全種、他国は事由表 `AI` 欄が Yes の種類のみで、ルール委任の王が朱批する。王自身は上奏しない |
| 形態 | 報告・請示・献策・弾劾・請願・表・謝罪（`EMemorialForm` の 7 値）。密函は届け方（密偵経由）であり内容ではない |
| 事由表 | `MemorialCauses.csv`：形態・緊急か・期限・悪い知らせの度合い・代批の分類・閲覧のみ・`Sudden`・`AI` |
| 上奏者 | 任務は隊長、城の件は城主、国の件は「首輔」（本国最初の二級職位の者、いなければ首都城主）、謝恩・慶賀は本人 |
| 重複提出の防止 | 同一事由・同一人物・同一ターンの件は一通だけ。請願・弾劾・賜婚は未裁可の分があれば再提出しない |

### 上位への提出・密函・隠蔽

| 項目 | 規則 |
| --- | --- |
| 届け方 | 三級職位 → 仕える二級職位 → 王。城の者 → 城主 → 王。二級職位と城主は王へ直接。その場で完結（乱数なし） |
| 中間の一層 | 件が本人（または部下）に関わるとき、王に好意的（意欲 = 恩 + `Memorials.WillDreadWeight`（0.5）× 威 − 恨 + `WillLegitimacyWeight`（0.3）×（正統性 − `WillLegitimacyMid`（50））≥ 0）なら「いつも通り」に書き換え（`XWDocs::Alter`）、そうでなければ抑え込む（状態 `Suppressed`、王には見えない） |
| 密函 | 王が許した「密偵」（関係網 `Eyes`、同時に最大 `Memorials.EyesMax`（3）人）の奏章は常に直達。密偵が一人増えるごとに上司が知る確率 +`EyesLeakPct`（10）%、知られた上司の恨み +`EyesLeakResentment`（2.5） |
| 上奏者の隠蔽 | 隠蔽意欲 = 悪さ + 恨 − 恩 + `FlatteryStep`（5）× 王の褒美の回数（最大 `FlatteryMax`（4））− `ConcealLeverage`（20）× 王が弱みを握る。`ConcealLine`（30）以上で隠し、口に出す値を `ConcealShare`（0.5）だけ良い方へ改め、文言は `.Concealed` に替わる。心の声には真の数が残る |
| 心の声 | すべての奏章に二層の言葉がある。書き換えられた奏章は元の書き手と改めた者の両方の心の声が見える。閲覧は `ReadInner`（精力は使わない）で、不実な奏章を読むと `MemorialSeenThrough` が発生 |

### 朱批

| 朱批 | 規則 |
| --- | --- |
| 準 | 添付の提案を王の名で下す（`bRescripted`、審査は通常どおり）。上奏者の感恩 +`Memorials.ApproveGratitude`（3） |
| 駁 | 理のある駁（報告が不実・提案が実行不能・外交書簡が元々断る内容）は失恩なし。理のない駁は好感 −`RejectAffection`（5）・尊敬 −`RejectRespect`（2）。外交書簡は駁でも相手を断る |
| 改 | 提案の人や数を変えて準。上奏者の好感 −`AmendAffection`（2） |
| 留中 | 明示の留中はターンを止めない。裁可しないと留中扱いで、`HoldTurns`（1）ターンで上奏者の好感 −`HoldAffection`（3）、以降毎年さらに −3。期限つきは期限で失効し、理のない駁として一度計算 |
| 閲 | 表・報告・謝罪は閲覧のみ。好感 +`ReadAffection`（1） |
| 動詞 | `Rescript`（Slot = 呈報、Id = 準/駁/改/留中/閲）。`MemorialRescripted` を発行 |

### 代批

| 項目 | 規則 |
| --- | --- |
| 委ね方 | 動詞 `DelegateRescript`（Id = 事由表の一組：Errand・Military・Foreign・Routine・Memo・Divine・Scholar・Impeach・Petition）。Target を空にすると回収。委ねられるのは御前重臣（職能 Intimate）のみ |
| 判断 | `XWRules::TickDelegatedRescripts` がターン終了時に行う。弾劾・謝罪が本人や親しい者（好感 ≥ `DelegateCloseAffection`（40）・恋人・配偶者・義兄弟）に関わるときは抑え込む。閲覧のみは閲、提案が審査を通れば準、通らなければ駁 |
| 権力掌握 | 一通代批するごとに上奏者の尊敬 +`SwayRespect`（1）（同一人物は年に `SwayPerYear`（3）回まで） |

### 年次・特別な奏章

| 項目 | 規則 |
| --- | --- |
| 年頭の奏章 | 城主ごとの年末報告（人口変化が `YearChangeShare`（0.1）以上、民心階級の変化、城主交代のみ）、民心が不安以下の城の請願（大赦）、王への「恩」が `GreetingGraceBelow`（30）未満の神官の請安、同僚への恨みが `ImpeachGrudge`（40）以上の弾劾（降職）、未婚の恋人同士の賜婚 |
| 連名請願 | 国内の派閥の不満が 100 に達すると頭領が急の請願（事由 `FactionPetition`、期限 `Factions.PetitionWaitTurns`（2）ターン）を出す。要求は国策の撤廃か立太子。準で実施して派閥は解散、駁か失効で派閥が反発 |
| 巡察 | 勅令「巡察」が成功すると、その城の一年分の奏章を事実と照合し、不実なものは「王が心の声を読んだ」扱いにして、固定の調査報告（文書種別 `InspectReport`）を残す。原本が不実なら `InspectFound` を発行し、国内の者の軽蔑 +10 |
| 年次会計 | 年頭に首都以外の城主が「年次会計」（`TaxReport`）を出す。着服者は必ず隠す。巡察で露見すると追徴可能額を記録（`XWRevenue::NoteExposed`）、国内の軽蔑 +15（`GraftExposed`）、王は弱みを握る |
| 減免請示 | 城庫が 4 ターン連続で赤字のとき城主が「減免請示」（`RemissionRequest`）を出す。提案は勅令「減免上交」 |
| 営建献策 | 主人公の国の分城で城主が着任済み・未計画、または計画が空のとき、城主が「営建献策」（`BuildPlan`）を出す。提案は勅令「営建案の採用」 |

## 状態とセーブ

| 状態 | 場所 | 備考 |
| --- | --- | --- |
| 奏章の記録（事由・形態・上奏者・主題・保有者・文書・原本・緊急・密函・提出ターン・期限・提案・駁のときの提案・状態・留中の起点・心の声既読・決裁者と内容・計略・まとめ提案・案の線号） | `FXWWorld::Memorials.List`（`FMemorial`、`Ar <<` で保存） | セーブ |
| 代批の分担 `Delegates`、前年の城の状態 `LastYear`（人口・民心・城主・`CultPct`）、提出済み外交書簡 `Letters`、今年の権力掌握回数 `SwayThisYear`、各国の前年の態度 `EnvoyOpinion`、次の奏章 Id `NextId` | `FWorldMemorials` | セーブ |
| 奏章の文面 | 文書骨格（種類 `Memorial`、発言と心の声） | 文書骨格側 |
| 案 | 文書骨格 `FXWDocuments::Cases`（`FDocCase`）。奏章に `FMemorial::Case` を記録 | セーブ（版 195） |
| 密偵・王の褒美 | 関係網 `Eyes`、計数 `FlatteryPaid` | 関係網側 |
| 待ち事項・警報 | 毎ターン現算 | 保存しない（「いったん放置」の記録のみ文明側） |

セーブ版は、世界の `Memorials` 追加が 145、奏章の `Case` が 195、提案の `Ids`・`CultPct`・`EnvoyOpinion` が 201 です。

## 文字表

| ファイル（`Content/XW/Text/<言語>/`） | キー接頭辞 | 内容 |
| --- | --- | --- |
| `Core.csv` | `Memo.<事由>.*`（`.Said` / `.Brief` / `.Concealed` ほか） | 奏章の文面。`Memo.AllWell.Said` は書き換え後の「いつも通り」 |
| `Core.csv` | `MemorialCauses.<事由>.Short` | 奏上の冊の札に書く事由の短い名前 |
| `Core.csv` | `Case.Brief.Said` / `Case.Preview.*` / `Case.Drama.<短名>` | 内殿執事長の一節、「どうなるか」予測、劇の一文 |
| `Core.csv` | `Command.Case*` / `Command.Memo*` / `Command.NoMemorial` | 指令の失敗理由（例：`Command.CaseBadDelegate`） |
| `Data.csv` | `CaseKinds.` / `CaseAsks.` / `CaseActions.` / `CaseDramas.` / `PlayerEvents.` | 表の表示名と説明 |
| `UI.csv` | `UI.Board.Alert.*` | 警報行の文 |

## 画面

| 画面 | 参照 |
| --- | --- |
| 奏上の冊ページ | [ui.md](../../ui.md) の「奏上の冊（呈册页）」 |
| 文書の裁可ページ | [ui.md](../../ui.md) の「文書の裁可（批阅文书页）」 |
| 勅令書（修改後に準を開く） | [ui.md](../../ui.md) の「勅令書（谕令单）」 |
| 警報行（常駐層） | [ui.md](../../ui.md) の「ヘッダ・警報行（顶栏）」 |
