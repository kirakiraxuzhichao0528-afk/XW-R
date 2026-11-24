# 上奏（呈报）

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

ヨグの国（プレイヤーの国）に「いま処理すべきことは何か」を集め、プレイヤーに見せる待ち行列の系統です。上奏、案（案件）、警報、開局の待ち事項の四つを扱います。

上奏は本国の者（神官・城主・任務の隊長など）が王（主人公）へ上げる文書で、王は臨世の「奏上の冊」で案件単位にまとめて裁可します。ターンを止めるのは開局の首都選びと、年のうちに処理が必要な突発の案だけで、他の事項は年報や警報に流れます。ここには現在有効な規則だけを書き、未実装の新設計は含めません。

## 構成要素

| 区分 | 名前（コードどおり） | 役割 |
| --- | --- | --- |
| 待ち事項 | `FPlayerEventDef` / `FPlayerEvent`、`XWPlayerEvents::Collect` / `Make` / `FindDef` | 毎ターン現算（保存しない）するヨグの国の待ち事項。表は `PlayerEvents.csv`（`Kind`・`Blocks`・`Ready`） |
| 先送り | `XWPlayerEvents::CanPutOff` / `PutOff` | 「いったん放置」の記録（文明側に保存） |
| 上奏 | `FMemorial`、`FMemorialProposal`、`FMemorialCauseDef`、`FWorldMemorials`、`FCityYearSnapshot` | 上奏の記録・添付の提案・事由表・世界全体の保存領域・前年の城の状態 |
| 列挙型 | `EMemorialForm`（Report / Request / Proposal / Impeach / Petition / Memo / Confession）、`EMemorialStatus`（Pending / Held / Done / Suppressed / Expired）、`EMemorialVerdict`（Approve / Reject / Amend / Hold / Read）、`ECaseSubject`（None / Person / City / Civ / Errand / Scheme / Institution / Clique） | 形態・状態・朱批・案の主題 |
| 上奏の処理 | `XWMemorials::GetPending` / `Find` / `CountBlocking` / `CanRescript` / `Rescript` / `GetProposal` / `ReadInner` / `IsTruthful` / `RenderSaid` / `RenderInner` / `CanDelegate` / `SetDelegate` / `GetDelegateFor` / `DecideDelegated` / `SubmitCaseDraft` / `SubmitSchemeAdvice` / `GetBundle` / `NoteAmended` / `Lapse` / `TickTurn` / `TickYear` | 朱批、心の声の閲覧、代批、起案の提出、ターン・年頭の処理 |
| 上奏のファイル分担 | `Memorials.cpp`（照会と朱批）、`MemorialsShared.h` / `.cpp`（一通を上げる共通処理：人の選定・上奏者の隠蔽・上位への提出・密函）、`MemorialsInspect.cpp`（巡察と天災）、`MemorialsBatches.cpp`（第一・第二批の事由）、`MemorialsEvents.cpp`（世界事件の受け取りと外交書簡） | 共有部分は `XWMemorials::Shared` 名前空間 |
| 案 | `FCaseKindDef` / `FCaseActionDef` / `FCaseAskDef`、`XWCases::File` / `Append` / `ResolveOwner` / `SuggestFor` / `PrepareBook` / `GetBook` / `GetOpen` / `CanHandle` / `Close` / `CloseIfDone` / `OnCourtClosed` / `CountOpenSudden` / `GetDelegates` / `NoteDelegated` / `Draft` / `DramaLean` / `GetIgnoreOutcome` / `Preview` | 上奏を案にまとめ、担当者を決め、処理・既定の展開・「どうなるか」の予測を行う |
| 警報 | `FAlertLine` / `FAlertItem`、`XWAlerts::Collect` | 読み取り専用の警報（ターンごとに現算、保存しない）。一類一行で、赤（交戦、城の包囲、餓死、任務の露見、活火山、外神の兆し、神託の反動が迫る）を先、金（俸禄滞納、派閥の不満が満ちる直前、汚職の露見、捕虜の処置待ち、主事の空席、入札で競り負け、昇格可能）を後に並べる。文を組む引数（人・城・国・任務・組織・競売品・タイル）を持つ。昇格可能は人物パネル「昇格」の関門をすべて満たす人で、名簿は世界・国・ターン・指令番号・人数でキャッシュする（指令が一つでも下れば再計算） |

処理の流れは、世界の出来事 → 上奏を生成し上位へ順に提出 → `XWCases::File` で案にまとめる → 臨世開始で `XWCases::PrepareBook` が奏上の冊を作る → 指令 `HandleCase` で処理 → 臨世終了時に `XWCases::OnCourtClosed` が未処理の案を既定の展開で処理、です。

| 時機 | 処理 |
| --- | --- |
| 世界の出来事が起きたとき | その場で上奏を生成し、上位への提出まで済ませる |
| ターン終了（勅令の後） | `XWRules::TickDelegatedRescripts`（代批）→ `XWMemorials::TickTurn`（外交書簡・期限切れ・留中の失望） |
| 年頭（他の年次処理の後） | `XWMemorials::TickYear`（年末報告・請安・弾劾・請願・恋愛） |

## 主なルール

ターンを止めるのは開局の首都選びだけです（首都を選ぶとアダムがその場で最初の一人を生む）。`PlayerEvents.csv` に `Block` と書かれた他の事項はターンを止めず、次のターンボタンも飛ばしません。これらはルール委任（`XWAutopilot::ResolveEvents`）がプレイヤーの代わりに何をするかを知るために残されています（[臨世と謁見](COURT_CourtDay.md)）。

### 待ち事項（プレイヤー事件）

| 項目 | 規則 |
| --- | --- |
| 集め方 | `XWPlayerEvents::Collect` が毎ターンヨグの国の待ち事項を現算する。表 `PlayerEvents.csv` は `Kind`・`Blocks`（`Block` / `Remind`）・`Ready`（画面ができているか）。「止める」かつ「画面ができている」ものだけが本来止める対象で、画面がないものは知らせるだけ |
| 種類（8 種） | 首都選び `YogCapital`（表示層が加える）・物語の選択待ち `Story`（種類が「顧問」のものは知らせるだけで止めず、ターン推進時に代わりに閉じる）・命令のない人 `Idle`（プレイヤーが直接操作する人：主人公と神授の人のみ、`XWMorale::IsPlayerDirected`）・飢えて誰を死なせるか `Starving`（首都のみ。他の城は城主に任せる。生産の手配はプレイヤーが行わず、勅令「造営」「都市への拠出」で関わる）・自国の者が倒れた `Downed`・他国の布教 `Preached`・急奏 `Memorials`（開いている突発案があれば止める）・昇格できる `Promote`（知らせるだけ） |
| いったん放置 | 倒れた・布教されたの二つは「いったん放置」できる（`CanPutOff` / `PutOff`、記録は文明側に保存） |
| 首都の生産 | 首都の生産の手配は待ち事項にならず、城主（担当者）が手配する |

### 案（案件）

| 項目 | 規則 |
| --- | --- |
| 案に入る条件 | 王の手元に届いた（抑え込まれていない）上奏を、事由表の `CaseKind`・`Asks`・`Subject` で案にまとめる（`XWCases::File`）。要望が「知悉のみ」（`CaseAsks.csv` の `ToReport`）のものは案に入らず年報へ。案があるのはヨグの国だけ |
| 主題 | 人（言及された人、なければ上奏者）、城（提案の対象城、なければその人のいる城）、国（提案の対象国）、任務（任務 Id）、計略（計略 Id）、派閥（派閥組織）、なし |
| 併合 | 同国・同案種・同主題で開いている案のうち、開案が直近 `Memorials.CaseMergeCourts`（1）臨世以内のものを一巻にまとめ、要望を合わせる |
| 担当者 | `CaseKinds.csv` の `Owners` を左から見て最初に見つかった人：機関の担当者（主事、空席なら品が最も高い神官）、ある官に就いている人、主題の城の城主、本国で品が最も高い武官、職守 `Duty.<職守>` の担当者（学術と探索 ← 探索、礼儀と神務 ← 布教、営造 ← 首都の造営、民情 ← 首都の割り振り。末尾）。王自身は担当になれず、告発の案では被告もなれない。上奏が届くたびに再計算し、誰もいなければ担当なし |
| 任務に付いて元の案へ | 事由表で `FromErrand` の上奏（任務の報告）は、その任務を生んだ巻へ戻る。巻が閉じていれば開き直す。普段の勅令が派遣した任務は「朝局」の巻へ |
| 突発 | 事由表 `Sudden` が Yes の上奏の案。現在 10 種：辺境の警報（城が攻撃された）、三種の来書（交易・講和・同盟）、同盟の召集、救済の請求、城を落とした後の請示、捕虜の処置、和親の請求、動乱。突発の案は処理を終えないと年を終えられない（`XWCases::CountOpenSudden`、急奏の数 `XWMemorials::CountBlocking`） |
| 奏上の冊 | 臨世の開始（`XWCourtDay::Begin`）で `XWCases::PrepareBook`：開いている巻ごとに担当者を再決定し、推奨の処理（提案つきなら承認、担当者がいれば神官に委任、なければ処理しない）を付け、内殿執事長が一巻ごとに一節を書く（文書種別 `CaseBrief`、案の線に付く、文言 `Case.Brief.Said`）。案が内殿執事長本人のことで、本人が王に向いていない（恩 + 0.5 威 − 恨 < 0）なら抑え込み、冊に入れない。冊（`GetBook`）の順：突発が先、次に要望の緊急度（告発、金・糧の請求、裁定の請求、嘆願、保身、功の誇示、探り）、次に届いた通数 |
| 処理 | 指令 `HandleCase`（`CaseActions.csv`）。**承認**・**却下**・**保留**はこの巻の未裁可の上奏を一通ずつ朱批（閲覧のみは閲）。**神官に委任**（教区署を立てた後のみ）は選んだ人が代批の考え方で一通ずつ決め、選ばなければ担当者。**一括承認**（内殿執事院）は冊の推奨どおり一度に処理（プレイヤーの画面には出さず、規則と代行が使う）。**処理しない**は臨世の終わりまで残す。提案が実行できない（対象が消えた）ものは却下扱い。臨世の外では突発の案への承認・却下・委任のみ |
| 委任先 | `HandleCase` の `Target` = 委任する人（空なら担当者）。候補（`XWCases::GetDelegates`）は本国で聖職を持つか城を治める成年者。王は不可、告発の案では被告も不可。順は ① 担当者（画面で「執事長の推奨」）→ ② 案種の `Owners` で見つかる人 → ③ この巻の上奏者 → ④ その他を位階順（同位階は任務中でない人が先）。候補外なら `Command.CaseBadDelegate`。委任された人は代批の考え方（`XWMemorials::DecideDelegated`：本人や大切な人を暴くものは抑え込み、本人や大切な人に有利なものは承認、その他も承認）で決めるので、上奏者や被告の親しい者を選ぶと偏る。委任された人が `Owners` にある機関の主事なら、その機関の `InstSway` +1。勅令の回数は使わない。臨世終了時の「裁定の請求」の既定の展開は担当者が処理する |
| 既定の展開 | 臨世終了時に開いている案は要望に従う（`XWCases::OnCourtClosed`）。裁定の請求は担当者が処理（委任と同じ）。嘆願は申し出た者の王への感恩 −`Memorials.CaseIgnoreGraceDown`（5）、金・糧の請求と功の誇示は恨み +`Memorials.CaseIgnoreResent`（5）。被告の証拠隠滅・身代わり探し・結論は展開を記録するのみ。未裁可の上奏は失効（`Lapse`、失望は別に数えない）。画面が「処理しないとどうなるか」を事前に書くときは `XWCases::GetIgnoreOutcome`（一巻に複数の要望があれば最も悪い既定の展開）を読む |
| 「どうなるか」予測 | `XWCases::Preview(World, 線号, 処理, 委任先)` が実行・人物・現地の三文（`Case.Preview.*`）を現行規則から推定する（読み取り専用）。承認は同時に下す提案（勅令の回数を使わない）と上奏者の感恩上昇、却下は理のある場合とない場合の両方、保留と処理しないは臨世終了時に要望どおり、委任は `DecideDelegated` で一通ずつ予行して承認・却下・抑え込みの数、調査は判明までは既定の展開に進まず 1 道を使うこと。手元の神託札を満たすものは別に示す（`XWOracles::WouldCompleteCase`）。`XWErrands::CountActiveOf` で一人が抱える任務の数 |
| 案に入った上奏 | 上奏の期限では失効せず、留中の失望もない。臨世かその場の処理を待つ。朱批・代批はそのまま使える |
| 年を止める | ヨグの国の「急奏」は開いている突発案の数（`CountBlocking`）。突発の案を処理し終えないとその年を終えられない。代行は毎ターン推奨どおり処理する（推奨が処理しないなら承認に替える） |
| 代行の臨世 | 奏上の冊の段では推奨どおり処理（処理しないものは残し、臨世終了時に既定の展開）。文書の批閲の段では王の代わりに令を下す：規則委任の王の手順に加え、朝廷 AI をプレイヤーの立場で走らせる（`RunCourt`）。神託札に合う勅令の重みは `Oracle.AutopilotEdictBoost`（3）倍 |

### 案の修正・調査・起案と第二批の事由

| 項目 | 規則 |
| --- | --- |
| 修正して承認 `Act.Amend` | 処理表の `Via` が `Edict`：「案の処理」ではなく、勅令に `Amends`（どの上奏を改めるか）を付けて下す。臨世内で、その上奏の提案が勅令であり、起案の一組ではないこと。同じ種類の中でのみ改められる（汚職の手がかり・災害隠蔽の追及の量刑三種、罰俸・降格・下獄は互いに替えられる）。下せたらその上奏に「改めた」と記録（上奏者の好感 −`AmendAffection`）、巻に未裁可がなければ結案。回数はその勅令の扱いに従う |
| 調査 `Act.Inspect` | 勅令「一事の巡察」（`Via` = `Edict`）。調べる人が途中にいる間、この巻は既定の展開に進まず、上奏も失効しない。不実と判明すれば冊の推奨は却下 |
| 律典廷に起案させる `Act.Draft` | 律典廷を立てた後、臨世内のみ。一巻に一度だけ（案に `DraftTurn` を記録）。律典廷の担当者がその場で一組を起案する（規則委任の王の候補から、この巻の分野で主題に合うものだけを残し、起案者の偏りで `DraftFriendScale` / `DraftFoeScale` を掛け、異なる勅令を最大 `DraftMax`（2）道）。事由「起案」`DraftOrder` としてこの巻に直接入る。承認すると一道ずつ下し、**一道だけ使う**（回数が尽きていれば承認できない）。修正はできない |
| 案号を持つ | 承認・修正・起案で下した勅令は出所の巻を記録（指令 `Case`）し、任務に分けたとき任務も記録する。任務の報告はその巻へ戻る |
| 量刑 | 汚職の手がかり・災害の隠蔽の責任追及は量刑の提案を伴う。隠蔽の割合が `Memorials.SentenceDockRatio`（0.2）未満は罰俸、`SentenceDemoteRatio`（0.5）未満は降格、それ以上は下獄。起案者（戒律署、未設立なら聖職監察院、それもなければ首輔）が対象を大切にしていれば一段軽く、恨みが `DraftHateLine` を超えれば一段重く、最も軽くなれば提案を付けない。承認は御批で回数を使わず、刑を改めると使う |
| 人の推挙 | 提案「任命」付き。承認で任命（`AppointOffice`）、案の主題はその官。人選の争いの上奏も同じ巻へ |
| 機関の勢力 | 計数 `InstSway`（機関組織 → 本国）：委任でその機関の担当者に処理させると +1、主事がいれば毎年 +1 |
| 来使の謁見を処理しない | 既定の展開は「結論」：その国の本国への態度 −`EnvoySnub` |
| 劇 | `CaseDramas.csv` の三条（襲爵の争い、尾大不掉〔城主の専横を含む〕、俸禄滞納の怨み）。奏上の冊の作成時に判定して案に付く（`Dramas`）。内殿執事長の一句 `Case.Drama.<短名>` が加わり、群チャット作業台の立場に `XWCases::DramaLean`（±`DramaLean`）を足す。決算は変えない |
| 数値 | すべて仮置き（`Params.csv` の Memorials 段）。数値の一括調整で扱う |

### 上奏と事由

| 項目 | 規則 |
| --- | --- |
| 受け手 | 各国の王が受ける。ヨグの国は全種、他国は事由表 `AI` 欄が Yes の 8 種（賜婚の請求・上納減免の請示・造営献策・救済の請求・嘆願・弾劾・請願・連名請願。王の決裁が要るもの）のみで、規則委任の王が朱批する。外交書簡は他国の王がその場で自分で決め、上奏を通らない。王自身は上奏しない |
| 主人公の代行長期ラン | 開発命令 `XW.Sim.Autopilot 1` では規則委任がプレイヤーの立場で批閲する：閲覧のみは閲、外交書簡は評価どおり、信用しない上奏者はまず心の声を読む。年頭に例行・表・任務の三組を内殿執事院の主事に代批させる |
| 形態 | 報告・請示・献策・弾劾・請願・表・謝罪（`EMemorialForm` の 7 値）。密函は届け方（密偵経由）であり内容ではない |
| 事由表 | `MemorialCauses.csv`：形態・緊急か（急奏は止める）・期限・悪い知らせの度合い・代批の分類・閲覧のみ・`AI`・`CaseKind`・`Asks`・`Subject`・`Sudden` |
| 主な事由 | 嘆願（献上）・任務の報告（派遣された任務の各段階、成功、失敗、露見。失敗の露見は謝罪）・計略の結果・辺境の警報（本国の城が攻撃された、急）・城の喪失、倒戈、宣戦された（急、首輔が上げる）・城を守った（賀表）・異象（本国の者が注視された）・昇格の報告・謝恩（恩賞・寵愛・任命・城主就任）・外交書簡（他国からの交易・講和の提案：急、首輔が請示、準 = 応じる、駁 = 断る。同盟の召集：同盟国が宣戦された、準 = 援軍、駁 = 行かず盟約違反）・年末報告・請安・弾劾・請願・賜婚の請求・年次会計・上納減免の請示・造営献策・災害の報告・救済や減免の請求・災異の異象 |
| 第一批の新事由 | ヨグの国のみ。急ぎでなく、期限も提案もない（処理は案の側）：城を落とした後の請示（本国が一城を攻略。城主か兵部、突発）・捕虜の処置（本国が他国の人を拘束。捕らえた者か兵部、突発）・告老（官が告老するとき本人）・汚職の手がかり（巡察が故意の虚偽報告を確認。聖職監察院か首輔）・神跡に挑める（本国が探索点を発見）。年頭：都市への拠出の請求（分城の城庫が赤字、城主）・俸禄滞納（滞納されている官本人）・機関の主事（立った機関の主事が空席、首輔）・人の推挙（王が任免する官に空席があり聖職が満ちていない。教区署か首輔が補欠の選び方で一人推す、年に一人）。文言は中国語の仮置きのみ |
| 第二批の事由 | ヨグの国のみ：開戦の請求（年頭。本国のその国への怨みが `WarPleaGrievance` に達し、交戦中でなく、武官のその国の王への恨みが `WarPleaHate` 超。宣戦に戦争目標を付ける）・国庫の危急（年頭。国庫の金が `TreasuryLowYears` 年分の俸給に足りない）・人選の争い（推挙のとき別の派閥の頭領が自派の者を選ぶ）・封の請求（王領の城を攻略・新築した本人）・葬儀（重要な人が死んだとき、最年長の成年子女か配偶者が賜葬を求める）・考課の結果（事由のみ）・罪の起案（戒律署を立てた国で年頭、拘束中の本国人について、起案者が大切にすれば釈放、恨めば処刑を起案）・暗殺の案（私的な暗殺の露見）・冤罪の訴え（本国人が下獄、好感が `InnocenceLine` を超える家族が特赦を求める）・取り過ぎ（巡察で昨年の領主の取り過ぎを判明、追徴）・来使の謁見（駐在使節の国の本国への態度が一年で `EnvoyShift` 変化）・昇格の争い（同階の者の対抗心が `PromoteRivalLine` 超、優先昇格を求める）・子孫の道を求める（`HeirPleaAge` 歳の領主が世襲を求める）・災害隠蔽の追及（巡察で判明）・外神の教団の騒擾（主信が本国の神でない人が `CultShare` に達し、昨年は未達）・機関の権力掌握（機関の勢力が `SwayLine` に達する。上げたら 0 に戻す）・両派の争い（派閥が罷免を求めた相手が別の派閥の頭領なら、その頭領が反訴）・恋敵（官か爵を持つ人が第三者を見つけ、引き離しを求める）・恋慕者の陳情（主人公への恋慕が `AdmirerLine` 超、`AdmirerYears` 年おき）・和親の請求（突発。他国の和親の求めは先に来書として届く。準 = 縁組を受ける、駁 = その国の態度 −`MarriageSnub`）・動乱（突発。民心が騒動未満に落ち、昨年はそうでなかった。城主が救済を求める） |
| 上奏者 | 任務は隊長、城の件は城主、国の件は「首輔」（内殿執事院の担当者。いない・王本人なら本国で最初に見つかる第三位階以上の官、それもいなければ首都城主）、謝恩・昇格の報告は本人 |
| 同一ターンは一通 | 同一事由・同一人物・同一ターンの件は一通だけ。請願・弾劾・賜婚は未裁可の分があれば再提出しない。どちらも上奏者が今いる国だけを見る（国を移った人は元の国に縛られない） |

### 上位への提出・密函・隠蔽

| 項目 | 規則 |
| --- | --- |
| 届け方 | 聖職を持つ者は王へ直接。城の者 → 城主 → 王。城主は王へ直接。その場で完結（乱数なし） |
| 中間の一層 | 件が本人（または部下）に関わるとき、王に向いている（意欲 `XWAuthority::GetWill` ≥ 0。式は[王の威望と権能](COURT_Authority.md)の「意欲」で、聴令・審議と共通）なら「いつも通り」に書き換え（`XWDocs::Alter`。悪い知らせは 0 と言い、原本は変えず、改めた者の心の声を別に記録）、そうでなければ抑え込む（状態 `Suppressed`、王には見えない）。それ以外はそのまま上げる |
| 密函 | 王が許した「密偵」（勅令「密函の権を賜う」、関係ネットワーク `Eyes`、同時に最大 `Memorials.EyesMax`（3）人）と聖職監察院の官の上奏は常に直達。密偵が一人増えるごとに上司が知る確率 +`EyesLeakPct`（10）%、知った上司の本人への恨み +`EyesLeakHatred`（2.5） |
| 上奏者の隠蔽 | 隠蔽意欲 = 悪さ（事由表）+ 恨 − 恩 + `FlatteryStep`（5）× 王の褒美の回数（最大 `FlatteryMax`（4））− `ConcealLeverage`（20）× 王が弱みを握る。`ConcealLine`（30）以上で隠し、口に出す値を `ConcealShare`（0.5）だけ良い方へ改め（悪い知らせは小さく）、文言は `.Concealed` に替わり、事実の状態は「隠蔽」。心の声には真の数が残る |
| 王の褒美 | 表が上がってから `Memorials.FlatteryTurns`（1）ターン以内に王がその上奏者に恩賞を与えると、王が任免する本国の官（第三位階以上と総督）の王への計数 `FlatteryPaid` +1（同一人物は年に最大 +1） |
| 心の声 | すべての上奏に二層の言葉がある。書き換えられた上奏は元の書き手と改めた者の両方の心の声が見える。閲覧は `ReadInner`（無料）で、不実な上奏を読むと `MemorialSeenThrough` が発生し、星位図「王の密偵」の霊感がこれを聞く |

### 朱批

| 朱批 | 規則 |
| --- | --- |
| 準 | 添付の提案を王の名で下す（`bRescripted`、審査は通常どおり）。上奏者の感恩 +`Memorials.ApproveGratitude`（3） |
| 外交書簡の上奏者 | 首輔。律令の前で首輔がいなければ主人公へ直接届き、主人公が王でも受ける |
| 駁 | 理のある駁（報告が不実・提案が実行不能・外交書簡が元々断る内容）は失恩なし。理のない駁は好感 −`RejectAffection`（5）・尊敬 −`RejectRespect`（2）。外交書簡は駁でも相手を断る |
| 改 | 提案の人や数を変えて準。上奏者の好感 −`AmendAffection`（2） |
| 留中 | 明示の留中はターンを止めない。裁可しないと留中扱いで、`HoldTurns`（1）ターンで上奏者の好感 −`HoldAffection`（3）、以降毎年さらに −3。期限つきは期限で失効し、理のない駁として一度計算 |
| 閲 | 表・報告・謝罪は閲覧のみ。好感 +`ReadAffection`（1） |
| 動詞 | `Rescript`（Slot = 上奏、Id = 準/駁/改/留中/閲。改のときは Target・Amount で提案の値を替える）。`MemorialRescripted` を発行 |

### 代批

| 項目 | 規則 |
| --- | --- |
| 委ね方 | 動詞 `DelegateRescript`（Id = 事由表の一組：Errand 任務・Military 軍務・Foreign 外交・Routine 例行・Memo 表・Divine 神務・Scholar 献策・Impeach 弾劾・Petition 請願）。Target を空にすると回収。委ねられるのは内殿執事院の担当者のみ（`Command.BadDelegate`）。代批を設定するのはプレイヤーのみ |
| 判断 | `XWRules::TickDelegatedRescripts` がターン終了時に行う。弾劾・謝罪が本人や親しい者（好感 ≥ `DelegateCloseAffection`（40）・恋人・配偶者・義兄弟）に関わるときは抑え込む（王には見えない）。閲覧のみは閲、提案が審査を通れば準（本人や親しい者に有利なものは必ず準、不実なものも駁さず準）、通らなければ駁 |
| 権力掌握 | 一通代批するごとに上奏者の尊敬 +`SwayRespect`（1）（同一人物は年に `SwayPerYear`（3）回まで） |

### 年次・特別な上奏

| 項目 | 規則 |
| --- | --- |
| 年頭の上奏 | 他の年次決算の後に出す。城主ごとの年末報告（人口変化が `YearChangeShare`（0.1）以上、民心階級の変化、城主交代のみ）、民心が不安以下の城から一人が請願（大赦）、王への「恩」が `GreetingGraceBelow`（30）未満の神官の請安、同僚への恨みが `ImpeachGrudge`（40）以上（国策の `ImpeachLinePct` で増減、復讐の目標なら `GoalRevengeImpeach` だけ下がる）、または弱みを握っている、または同じ人を慕い嫉妬が十分な神官の弾劾（降職の提案。一年に一人）、互いに恋人で未婚の本国の二人の賜婚 |
| 連名請願 | 本国の派閥の不満（`FFactionState::Discontent`）が 100 に達すると頭領が急の請願（事由 `FactionPetition`、期限 `Factions.PetitionWaitTurns`（2）ターン）を出す。提案が要求そのもの：国策の撤廃（`RevokePolicy`）、頭領が最も恨む官の降職、または擁立する者を太子に（`NameHeir`）。準で実施して派閥は解散、駁か失効で派閥が反発（[官爵と派閥](LAND_Governor.md)） |
| 巡察 | 勅令「巡察」が成功すると、その城の一年分の上奏（上奏者がその城に住む）を事実と照合し、不実なものは「王が心の声を読んだ」扱い（真の数が見える）にして、固定の調査報告（文書種別 `InspectReport`）を残す。原本が不実（上奏者自身の隠蔽）なら `InspectFound` を発行し、国内の者の本人への軽蔑 +10。他国の城（他国は閲覧のみの年次会計を受けない）では、その城の昨年の年次会計を直接照合し、昨年の着服がまだ記録されていなければ追徴可能額に記録して `InspectFound` を発行 |
| 年次会計 | 年頭に、首都以外で城主がいて金を上納すべき城の城主が「年次会計」（`TaxReport`、報告、悪さ 30）を出す：今年納めるべき額と納めた額。着服者は必ず隠す（口に出す「納めるべき額」は納めた額、「着服」の事実を別に記録し口では 0）。留保だけの者は隠蔽意欲次第、少なく納めていない者は隠さない。巡察で着服の虚偽が露見すると追徴可能額を記録（`XWRevenue::NoteExposed`）、国内の軽蔑 +15（`GraftExposed`、+10 の代わり）、王は弱みを握る |
| 減免請示 | 城庫が `Revenue.RemissionNegativeTurns`（1）ターン連続で赤字のとき城主が「減免請示」（`RemissionRequest`、請示、期限 2 年）を出す。提案は勅令「減免上交」（対象城は提案の `TargetCity`）、準でその城は 2 年間一段下がる |
| 造営献策 | 主人公の国の分城で城主が着任済み・未計画、または計画が空のとき、城主が「造営献策」（`BuildPlan`、献策、期限 2 年、隠さない）を出す：区域・建物・神跡を順に並べた一列。提案は勅令「造営計画の採用」（[生産](../ECON/LAND_Production.md)の「建城計画」） |
| 監察の上奏 | 聖職監察院の官の上奏は特許なしで密函として直達 |

## 状態とセーブ

| 状態 | 場所 | 備考 |
| --- | --- | --- |
| 上奏の記録（事由・形態・上奏者・主題・保有者・文書・原本・緊急・密函・提出ターン・期限・提案・駁のときの提案・状態・留中の起点・心の声既読・朱批の内容・計略・まとめ提案・案の線号） | `FXWWorld::Memorials.List`（`FMemorial`、`Ar <<` で保存） | セーブ |
| 代批の分担 `Delegates`、前年の城の状態 `LastYear`（人口・民心・城主・`CultPct`）、提出済み外交書簡 `Letters`、今年の権力掌握回数 `SwayThisYear`、各国の前年の態度 `EnvoyOpinion`、次の上奏 Id `NextId` | `FWorldMemorials` | セーブ |
| 上奏の文面 | 文書骨格（種類 `Memorial`、発言と心の声） | 文書骨格側 |
| 案 | 文書骨格 `FXWDocuments::Cases`（`FDocCase`）。上奏に `FMemorial::Case` を記録。案種表 `CaseKinds.csv`、要望表 `CaseAsks.csv` | セーブ（版 195） |
| 密偵・王の褒美 | 関係ネットワーク `Eyes`、計数 `FlatteryPaid` | 関係ネットワーク側 |
| 待ち事項・警報 | 毎ターン現算 | 保存しない（「いったん放置」の記録のみ文明側） |

セーブ版は、世界の `Memorials` 追加が 145、上奏の `Case` が 195、提案の `Ids`（開戦の請求の戦争目標）・前年の `CultPct`・`EnvoyOpinion`（各国の昨年の本国への態度）が 201、案の起案者欄の削除（起案済みは `DraftTurn` のみで判定）が 209 です。

## 文字表

| ファイル（`Content/XW/Text/<言語>/`） | キー接頭辞 | 内容 |
| --- | --- | --- |
| `Core.csv` | `Memo.<事由>.*`（`.Said` / `.Brief` / `.Concealed` ほか） | 上奏の文面。`Memo.AllWell.Said` は書き換え後の「いつも通り」 |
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
