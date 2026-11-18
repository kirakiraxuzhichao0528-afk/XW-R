# 官爵と派閥（官爵与朋党）

<!-- AUTO:BEGIN（scripts/gen_docs_ja.py が生成。手で直さない） -->
| 項目 | 内容 |
| --- | --- |
| ID | `LAND.Governor` |
| 系統 | 教廷・朝政（`COURT`） |
| 層 | L3 |
| 実装状況 | 稼働中 |
| 中国語の原本 | `DevDocs/2-Systems/COURT/官爵与朋党.md` |

### 依存関係

| 方向 | 系統 ID |
| --- | --- |
| 上流（これが呼ぶ・読む） | `LAND.Government`、`YOG.Faith` |
| 下流（これを呼ぶ・読む） | — |

### コードの場所

| 単位 | ファイル |
| --- | --- |
| `XWCore: World/Governor` | `Source/XWCore/Public/World/Governor.h`<br>`Source/XWCore/Private/World/Governor.cpp` |
| `XWCore: World/Offices` | `Source/XWCore/Public/World/Offices.h`<br>`Source/XWCore/Private/World/Offices.cpp` |
| `XWCore: World/Factions` | `Source/XWCore/Public/World/Factions.h`<br>`Source/XWCore/Private/World/Factions.cpp` |

### データ表（`Content/XW/Data/`）

- `Offices.csv`
- `OfficeGrades.csv`
- `Peerages.csv`
- `Params.csv#Regime`
- `Params.csv#Factions`

### 骨格（共有データ）との関係

| 骨格 | 読み書き |
| --- | --- |
| `BASE.Chronicle` | 書き |
| `BASE.Network` | 読み書き |
| `BASE.Effects` | 読み書き |
<!-- AUTO:END -->

## 概要

聖職（12 階の機関に属する官、武官、総督、使節）、城主、王位の継承、封地と爵位、そして派閥（朋党）を扱う系統です。城主・王・太子は関係網の「職守」であり、聖職は人と機関組織の関係として持ちます。

各国が同じ規則で官を任じ、俸給を払い、爵を与えます。プレイヤーが関わるのは、臨世での任命・分封・襲爵の裁可と、派閥の連名請願（国策の撤回や官の罷免を求められる）への対応です。派閥の不満は警報にも出ます。

## 構成要素

| 区分 | 名前（コードどおり） | 役割 |
| --- | --- | --- |
| 城主・王 | `XWGovernor::GetGovernor` / `SetGovernor`（城主の唯一の書き口）、`GetMonarch` / `SyncMonarch`、`IsGovernorPresent`、`PickSuccessor`、`TickSuccession`、`SetGovernorPicker`（`FGovernorPicker`） | 城主は関係網の職守「城主」（人 → 城）、王は職守「王」（人 → 文明）。王は首都城主と同期する。読みは `FXWWorld::GetKingOf` |
| 官職 | `FOfficeDef`、`EOfficeLine`、`XWOffices::GetOffice` / `GetOffices` / `HoldsOffice` / `ServesIn` / `IsHighOfficial` / `IsKingLevel` / `GetHolders` / `GetHead` / `GetSeatLimit` / `IsOfficeOpen` / `PickForOffice` / `Appoint` / `Dismiss` / `DismissFrom` / `Demote` / `CanReplace` / `Replace` / `CanAppointOffice` / `AppointOffice` | 官 54 個（`Offices.csv`）の任免・兼官・降職 |
| 結果列挙 | `EReplaceOfficerResult`、`EAppointOfficeResult` | 任命・交代の結果 |
| 爵と封地 | `FPeerageDef`、`XWOffices::FindPeerage` / `GetPeerRank` / `GetFiefLord` / `GetFiefsOf` / `EnfeoffTo` / `CanEnfeoffTo` / `IsFiefSeat` / `SetHereditary` / `IsHereditary` / `InheritFief` / `ChangePeerage` / `MoveFief` / `GetTitleRank` / `GrantTitle` / `GetPeerLost` / `RestorePeerage` | 五等爵（`Peerages.csv`）、封地、世襲、改封、復爵 |
| 継承 | `XWOffices::GetSuccessionRule` / `GetEldestChild` / `CanNameHeir` / `NameHeir` | 王位継承（神ごとに規則が違う） |
| 俸給 | `FOfficeGradeDef`、`XWOffices::FindGrade` | 位階別の年俸（`OfficeGrades.csv`） |
| 派閥 | `FFactionState`、`FWorldFactions`、`FFactionParams`、`XWFactions::FindFactionOf` / `GetMembers` / `GetHead` / `GetPower` / `GetDiscontent` / `Find` / `IsInBacklash` / `Found` / `Join` / `RecruitAround` / `OnPetitionAnswered` / `TickTurn` / `TickYear` | 派閥の結成・加入・不満・連名請願・反発 |
| 時機の処理 | `XWOffices::TickTurn` / `TickYear` / `OnCityLost` / `OnCityCaptured` / `GetSeated` | 総督の整合、告老・補欠、城の喪失・占領時の処理 |

| 時機 | 処理 |
| --- | --- |
| ターン決算（城主補充の後） | `XWInstitutions::TickTurn`（機関設立）→ `XWOffices::TickTurn`（総督職の整合、城を管理しない総督の解任） |
| ターン終了（国策の後） | `XWFactions::TickTurn`：反発の期限切れ、実力が基準を超えれば不満を蓄積、満ちれば連名請願 |
| 年頭（国策の後） | `XWOffices::TickYear`（告老・補欠）、`XWFactions::TickYear`（頭領交代・小さな派閥の解散・加入） |

## 主なルール

### 城主・王

| 項目 | 現在の規則 |
| --- | --- |
| 城主 | 都市を建てた者が城主になる。戦死・老衰もあり、人口に含まれる。主人公は首都を建てた時点で城主 |
| 在任 | 城主が城内にいるときだけ在任（`IsGovernorPresent`）。不在なら倒戈投票に数えず、城の指令は王が代行し、継承も起きない。主人公は城外でも在任 |
| 王 | 首都城主と同期（`SyncMonarch`）。城の移動・首都の選び直しの後も調整される |
| 任命 | 首都以外の城が新城主を得ると世界事件 `GovernorAppointed` を出し、新城主の王への感恩 +15・好感 +5 |
| 総督 | 首都以外で封地でない城では、在任城主に毎ターン総督の職を補う。城を失う前に総督は首都へ戻り職を解く |
| 城主の空き（封地） | 領主が生存して未着座なら領主。主城に着座中の領主なら他の城は家臣から。領主が死ぬと、世襲なら長子が継ぐ（諸子分封制なら城を分ける）。ヨグの国では封地待ちの案（襲爵）を立て、臨世で王が `ConfirmFiefHeir`（枠を使わない）か `ReassignFief`（一枠使う）。世襲でない・長子がいない場合は封地を撤廃 |
| 城主の空き（封地以外） | 王が本城の成年者から尊敬 + 信頼の最も高い者を選ぶ（同点は知力 + 力）。本城に人がいなければ空のまま。ヨグの国の総督は王一級の件で臨世を待つ（代行では規則が代わりに選ぶ） |
| 成年のみ | 補欠・城主・継承の候補は成年（`IsAdultMortal`）に限る |

### 聖職（`World/Offices`、`Offices.csv` の 54 官）

| 項目 | 現在の規則 |
| --- | --- |
| 構成 | 各機関の主事と属官、武官三級、総督、使節。どの機関に属するか（空なら王庭）・位階・準位階・定員・主事か・文武（`EOfficeLine`）を表に持つ |
| 位階 | 第一位階が最高（数字が小さいほど上）、10 = 無位階。`Regime.KingGradeLine`（3）以内が高位（`IsHighOfficial`） |
| 兼官 | 一人が複数の官を持てる。`Appoint` は兼官でも元の官を外さない。成年の凡人で王でなく、機関が立っていて定員が空いていること |
| 王一級 | 第三位階以上と総督は王が任免。臨世でだけ処理し、空席の間はその件を誰も管理しない |
| 主事 | 機関の主事が空なら、同機関で位階最高の官が日常を代行する（任命ではない） |
| 降職 | `Demote` は位階最高の官を外す。総督なら城主も外す。王の信頼 −20 |
| 手動の任命 | 指令 `ReplaceOfficer`（交代：位階最高の官を引き継ぐ）、`AppointOffice`（Id = 官 Id。機関が未設立なら Locked、定員が満ちていれば Full） |
| 官は職務を持つ | 官（総督を除く）は耕作も建物勤務もしない（`GetSeated` の除外名簿） |
| 補欠と告老 | 年頭に寿命の `Regime.RetireLifeShare`（0.85）に達した官は退任（総督は城も返す、世界事件 `OfficialRetired`）。補欠は主事を優先し、他は位階の高い順。王一級は王が選び、他は教区署の担当者（未設立なら王）が選ぶ。候補は首都にいて官・城・封地がなく、捕囚でなく、まだ告老でない成年凡人。上限として在任の官（総督を除く）は成年人口の `Regime.OfficialShare`（0.1）以下 |
| 俸給 | 位階ごとの年俸（`OfficeGrades.csv`）を国庫から払う。官でない城主は `SalaryOfficial`。国庫が足りなければ滞納し、城主の恨みと意欲低下（滞納 1 ターンごとに −2、最大 −10） |
| 汚職 | 首都以外の城主が上納の際に、意欲が負なら留保、性格・恩・監察・弱み・集権度に応じて着服する。年次会計では着服者が必ず隠す |
| 軽蔑 | 敗戦（城を失う前）では守備の城主への軽蔑 +`Regime.LostCityContempt`（10）、王自らなら +`LostCityKingContempt`（5）。失寵・降職は同僚から +10、汚職の露見は +10（年次会計なら +15）。威 = 畏れ − 0.5 軽蔑 |

### 爵と封地（`Peerages.csv`）

| 項目 | 現在の規則 |
| --- | --- |
| 五等爵 | 公 25%・侯 20%・伯 15%・子 12%・男 10%（封地分成の割合）。爵は関係網の計数 `PeerRank`（領主 → 封地）。新封は男爵 |
| 継承 | 領主が死ぬと爵は封地とともに継ぐ者へ移る。公・侯を処刑すると王への尊敬が追加で −10 / −8（`ExecuteRespect`） |
| 従順の加算 | 領主が隊長で任務の隊員が心気崩壊するとき、爵の従順加算（男 4 ～ 公 10、`ObedienceBonus`）を心気に足す |
| 世襲・準世襲 | 勅令「準世襲」は世襲だけを許し、爵を上げない。年齢が基準に達した領主が「子孫の道を求める」で請う |
| 改封 | `XWOffices::MoveFief`：領主の封地主城を、本国の王領の城（首都でなく封地内でない）へ移す。移動前後の一年の産出差を勅令に返す |
| 封地のない爵 | 計数 `TitleRank`（人 → 本国、1 男 ～ 5 公）。追授・復爵の者が持つ。`GetTitleRank` |
| 削爵・復爵 | 削爵時に計数 `PeerLost` を記録。`RestorePeerage` で一等戻す（封地は戻らない） |
| 王領の請封 | 王領の城を落とした・建てた者が、封を求める奏章を出す |
| 降等襲爵制・新占領 | 降等襲爵制の国策では襲爵が一等下がり、継ぐ者の恨み +`Regime.InheritDropHatred`（5）。新占領の城は `Regime.NewCityYears`（20）年内は襲爵しない設定（国策 `NoHeirOnCaptured` 時） |

### 王位の継承

| 神（主信、`Pathways.csv` の `Succession`） | 方式 | 規則 |
| --- | --- | --- |
| クトゥルフ（`Path.Slumber`） | 神授（`Divine`） | 主神を信じ序列が最高の者。同階は主神の注視（関係網 `Gaze`）の深さで比べる |
| ハスター（`Path.Yellow`）・ダゴン（`Path.Deep`） | 世襲（`Hereditary`） | 王が指名した者（職守「太子」、勅令か上書で立てる）。指名がなければ最年長の成年子女 |
| イタクァ（`Path.Wind`）・イグ（`Path.Scale`） | 選挙（`Election`） | 第三位階以上の官が投票。候補は首都の人と第三位階以上の官。各人は印象の最も高い者に投じ、同数は知力 + 力 |
| クトゥグア（`Path.Ember`） | 禅譲（`Abdication`） | 王が最も信頼する成年者（信頼したことのない者は除く）。王が `Regime.AbdicateAge`（60）歳になると年頭に譲位し、年代記に「王の交代」を記す |
| ヨグ（`Path.Yog`、ヨグの国） | 終身（`Protagonist`） | 主人公は終身在位 |

主神のいない国や、上記以外の神は選挙に従います。
候補は首都にいる者・第三位階以上の官・旧王の子女に限る。決まらなければ選挙、それでも官がいなければ「首都で知力 + 力が最高の者」。

### 派閥（`World/Factions`、組織種類 `Faction`）

| 項目 | 現在の規則 |
| --- | --- |
| 結成 | 核は第三位階以上の官。師弟・同郷・姻戚・同期（任官時に計数 `FirstOffice`）の関係があるか、核への好感が `Factions.JoinAffection`（30）以上の成年者が年頭に加入（一人一派）。`Factions.MinMembers`（3）人に満たなければ解散（傀儡で起こした派閥は除く）。頭領が死ぬと実力最大の成員が継ぐ |
| 実力 | 成員が管理する城の人口 + 一人 1。王側（首都の人口 + 派閥外の王任免の官が管理する城の人口）と比べる |
| 不満 | 頭領が王に不満（恨み ≥ `Factions.HateLine`（20）または意欲 < `WillLine`（−10）、恐れが胆力以上なら除く）で、実力が `PowerLine`（0.8）を超えると毎ターン + `DiscontentStep`（20）×（`CentralizationBase`（1.5）− 集権度）。そうでなければ −20。100 に達すると連名請願 |
| 連名請願の要求 | 立てて年限を過ぎた国策の撤回（最後に立てたもの）。なければ頭領が最も恨む（派閥外の官や城主の）降職（勅令「降職」、総督なら城も）。それもなければ不満を 0 に戻す。傀儡派閥は立太子 |
| ヨグの国 | 頭領が急の請願奏章（事由 `FactionPetition`）を出す。期限 `PetitionWaitTurns`（2）ターン |
| 他国 | 実力が `AIGrantPower`（1）以上なら王が許可 |
| 許可（準） | 要求を実施し派閥は解散。成員の王への感恩 +`GrantGratitude`（5）、国内の畏れ −`ConcessionFear`（3） |
| 却下・期限切れ | 反発：成員は `BacklashYears`（2）年間、王の勅令に必ず抗命し、不満を 0 に戻して再び蓄積（擁立派閥は頭領が主人公を暗殺に向かう） |
| 傀儡の擁立 | 密旨が成功すると、本人の王への感恩 +`ProxyGratitude`（15）。他国で本人を頭領とする擁立派閥を作り、王に不満の親族・友人が加わる。王が許せば本人が太子 |

## 状態とセーブ

| 状態 | 場所 |
| --- | --- |
| 城主・王・太子 | 関係網の職守（独自には保存しない）。`FCity::Governor` は廃止 |
| 聖職 | 関係網の「官の Id → 機関の組織」関係（官 1 種 = 1 行、`RelationKinds.csv`）。機関に属さない官は王庭に属する |
| 爵・封地・世襲・復爵 | 関係網の計数 `PeerRank` / `TitleRank` / `PeerLost` と職守。官任時の `FirstOffice` |
| 派閥 | 関係網の組織（種類 `Faction`、所属 `OrganOf` → 文明）、成員 `FactionMember`、頭領 `FactionHead`、不満 `Discontent`（派閥 → 文明） |
| 擁立・反発・連名請願の状況 | `FXWWorld::Factions`（`FWorldFactions::List` の `FFactionState`：`Org` / `Civ` / `Claimant` / `BacklashUntil` / `Petition`、`Ar <<` で保存） |

セーブ版は、聖職の関係種を一官一種にした 184、派閥の記録を追加した 146 です。

## 文字表

| ファイル（`Content/XW/Text/<言語>/`） | キー接頭辞 | 内容 |
| --- | --- | --- |
| `Data.csv` | `Offices.<Id>.Name`、`Offices.Grade.*` | 官名と位階の表示（第一位階 ～ 第九位階・準位階・無位階） |
| `UI_Regime.csv` | `Peerages.<Id>.Name` | 爵名 |
| `Core.csv` | `Faction.Name`（「{Head}一派」） | 派閥の名前 |
| `Core.csv` | `Memo.FactionPetition.*` / `Memo.FactionFeud.*` | 連名請願・派閥の反訴の奏章文 |

## 画面

| 画面 | 参照 |
| --- | --- |
| 教廷（「派閥と領主」ページ：王と太子、派閥と不満、領主を爵などで表示。読み取り専用） | [ui.md](../../ui.md) の「教廷（教廷）」 |
| 奏上の冊ページ（連名請願・襲爵などの奏章） | [ui.md](../../ui.md) の「奏上の冊（呈册页）」 |
| 警報（派閥の不満が満ちる直前・俸給の滞納） | [ui.md](../../ui.md) の「ヘッダ・警報行（顶栏）」 |
