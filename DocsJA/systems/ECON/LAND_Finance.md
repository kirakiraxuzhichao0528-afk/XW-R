# 財政（财政）

<!-- AUTO:BEGIN（scripts/gen_docs_ja.py が生成。手で直さない） -->
| 項目 | 内容 |
| --- | --- |
| ID | `LAND.Finance` |
| 系統 | 経済・都市建設（`ECON`） |
| 層 | L3 |
| 実装状況 | 稼働中 |
| 中国語の原本 | `DevDocs/2-Systems/ECON/财政.md` |

### 依存関係

| 方向 | 系統 ID |
| --- | --- |
| 上流（これが呼ぶ・読む） | — |
| 下流（これを呼ぶ・読む） | — |

### コードの場所

| 単位 | ファイル |
| --- | --- |
| `XWCore: World/Revenue` | `Source/XWCore/Public/World/Revenue.h`<br>`Source/XWCore/Private/World/Revenue.cpp` |

### データ表（`Content/XW/Data/`）

- `Params.csv#Revenue`

### 骨格（共有データ）との関係

| 骨格 | 読み書き |
| --- | --- |
| `YOG.Reason` | 読み書き |
| `BASE.Network` | 読み書き |
| `BASE.Chronicle` | 読み書き |
| `BASE.Effects` | 読み |
<!-- AUTO:END -->

## 概要

お金（金貨・神性）が人・城・国庫の三段の持ち分の間をどう動くかを扱う系統。首都以外の都市から国庫への上納、国庫からの官俸、市民と任務の工賃、封地の取り分、城主の留保と横領、俸禄未払い、年次会計、減免、戦利品、継承、王室私庫を受け持つ。2.0 のカード整理で産出（`LAND.Yields`）から分けたもので、コードは同じ `World/Revenue`。

プレイヤーにとっては「国庫がどれだけ入るか」と「城主が誠実か」の問題として現れる。年次会計の上奏で横領が隠され、監察で暴かれ、減俸・追徴・減免・下賜金・大赦などの勅令で応じる、という内政の循環の土台になる。

## 構成要素

| 要素 | 場所 | 役割 |
| --- | --- | --- |
| `FCityRevenue` | `Revenue.h` | 都市 1 つの会計。今年の `Due`（納付すべき額）・`Paid`（納付額）・`Withheld`（留保）・`Graft`（横領）・`Grafter`、去年の `Last*`、`NegativeTurns`（城庫が連続で赤字の年数）、`LastSubsidyTurn`、`ReliefUntil`、`AmnestyUntil`、`FiefSkim` / `FiefSkimmer`（と去年分） |
| `FWorldRevenue` | `Revenue.h` | 世界全体：`Cities`（都市 → `FCityRevenue`）、`DockedUntil`（減俸がいつまで）、`Exposed`（発覚して追徴できる金貨） |
| `FRevenueParams` | `Revenue.h` | `Params.csv` の `Revenue` 節（上納率、留保・横領の係数、俸禄、工賃、金貨換算、未払い、戦利品、継承、減俸・追徴） |
| `XWRevenue::GetTaxRate` / `IsCutOff` | `Revenue.cpp` | 都市の上納率（国策の 3 段、減免で 1 段下げ）／包囲・首都への道が切れて納められないか（幅優先探索、読み取りのみ） |
| `XWRevenue::GetWithholdRate` / `GetGraftRate` | `Revenue.cpp` | 城主の留保率・横領率 |
| `XWRevenue::GetSalary` / `GetSalaryDivinity` | `Revenue.cpp` | 1 人の年俸（金貨・神性） |
| `XWRevenue::SettleCity` | `Revenue.cpp` | 都市の決算後に毎年 1 回：① 俸禄と未払い → ①b 市民の工賃 → ①c 封地の取り分と上乗せ徴収 → ② 上納（留保・横領）→ ③ 城庫赤字の年数と減免の請願 |
| `XWRevenue::TickTurn` / `TickYear` | `Revenue.cpp` | 年末：減免の残り年数を減らす／年頭：上納の段階による好感、年次会計の繰り越しと「年次会計」（`TaxYear`）の通知 |
| `XWRevenue::CanGrantRemission` / `GrantRemission` | `Revenue.cpp` | 減免の承認（動詞 `GrantRemission`） |
| `XWRevenue::NoteExposed` / `GetExposed` / `Recover` | `Revenue.cpp` | 監察で発覚した横領の記録と追徴 |
| `XWRevenue::DockPay` / `IsDocked` / `Pardon` | `Revenue.cpp` | 減俸、特赦・大赦による減俸停止（と追徴の帳消し） |
| `XWRevenue::NoteSubsidy` / `NoteGraft` / `NoteRelief` / `NoteAmnesty` | `Revenue.cpp` | 下賜金・担当者の着服・救済・大赦を会計に記録 |
| `XWRevenue::GetArrears` | `Revenue.cpp` | その人がその都市で何年分俸禄を未払いか（関係ネットワークのカウント `Arrears`、読み取りのみ。警報・都市パネル・教廷が読む） |
| 戦利品・継承のリスナー | `Revenue.cpp`（`FXWEventListenerRegistrar`） | 都市陥落（`CityChangedHands`）と人の死で発火 |
| 任務の隊長の着服 | `Revenue.cpp` | 起動時に `XWErrands::SetSkimRate(&GetGraftRate)` を登録 |

お金の移動そのものは持ち分の帳簿 `XWHoldings`（`Transfer` · `Earn` · `Spend`、事由つき）で行う。

## 主なルール

### 三段の持ち分と出入り

| 規則 | 内容 |
| --- | --- |
| 三段 | 人・城・国庫。首都の城の持ち分は国庫そのもの（`XWHoldings::OfCity`）。首都になったばかりの都市の城庫は国庫へ合併（`MergeCapitals`、事由 `CapitalMerge`）。国庫は文明に付く |
| 個人アカウント | 持ち主の種類 `PersonAccount`（`FHolder::AccountOf`）。人の神性のうち帳簿上の分はここ（権能の支払い、官俸・封地の取り分・贈り物の神性）。兵力には数えない |
| 入金 | 都市の金貨・神性の産出はその都市の城庫へ（神性はアザトースから直接）。食料・生産力は都市内、科学・文化は星位図へ |
| 都市からの出金 | 建物の維持費、都市の人の序列ごとの維持費（地図上にいる人は出発した都市から、都市の無い人は国庫から）、その都市の購入・改良修理・プロジェクト・徴兵の神性補充・商路と巣の報酬。首都なら国庫から。城庫は赤字になってよく、強制的な取り壊しはない |
| 国庫からの出金 | 勅令の費用、対外（使節・取引・贈与）、王の下賜、物語、神託、儀式、官俸 |
| 王室私庫 | 王の個人持ち分。入りは勅令「王室私庫への繰入」（国庫 → 王室私庫）、戦利品、継承。下賜・買収は勅令のフラグ（`bFlag`）で王室私庫から出せる |
| 取引の三段 | 国と国：外交取引（国庫）。城と人：都市の市場。人と人：私的な売買（個人持ち分）。規則は商路と市場のカード |

### 個人の収入

| 規則 | 内容 |
| --- | --- |
| 官俸 | 毎年、位階ごとに `OfficeGrades.csv` の額（第一位階 金貨 28 … 第九位階・位階なし 8、神性 = 金貨 × 0.4）。兼任なら官職の数だけ受け取る。官でない城主（封君）は `Revenue.SalaryOfficial`（1）。**国庫から**支払い、金貨は本人の持ち分、神性は個人アカウントへ（国庫の神性が足りなければ神性だけ払わず、未払いにもならない）。王と減俸中の人は受け取らない。国策「厚俸令」で ×2（効果 `SalaryPct +100`） |
| 市民の工賃 | 毎年、都市の成人市民 1 人ごとに `Revenue.CitizenWage`（1.48）金貨を新たに発行して個人持ち分へ（事由 `Wage`） |
| 任務の工賃 | 外で任務・派遣の仕事をしている人（`XWErrands::IsOccupied`）は毎年さらに `Revenue.ErrandWage`（4.2）金貨（事由 `ErrandWage`）。その任務の受益者から払い、王が下した任務は国庫、受益者の書いていないものは自国の国庫。足りなければ赤字になり未払い扱い。支払いは任務側のコード |
| 商人の取り分 | 商路が出発都市にもたらす金貨のうち `Trade.MerchantShare`（0.4）をその道を走る人へ（事由 `MerchantShare`） |
| 封地の取り分 | 封君は封地の各都市の当年産出（金貨・神性）から爵位表 `Peerages.csv` の `SharePct`（男爵 10 … 公爵 25、効果 `FiefSharePct` で加算）を受け取る。城庫から出し、国庫には触れない。金貨は本人、神性は個人アカウントへ（事由 `FiefShare`）。王自身の封地は対象外 |
| 金貨産出の換算 | 都市の金貨産出 × `Revenue.GoldYieldScale`（2.52）。民心の補正の前に掛ける（産出のページ） |

### 上納・留保・横領

| 規則 | 内容 |
| --- | --- |
| 上納 | 首都以外の都市で、俸禄の後に金貨・神性それぞれ「率 × その年の産出」を国庫へ（事由 `Tax`）。率：国策「奉納減免令」（`Policy.Tax.Light`）`Revenue.TaxLight` 0.15 · 未制定 `TaxMedium` 0.2 · 「奉納苛徴令」（`Policy.Tax.Heavy`）`TaxHeavy` 0.3。減免中はさらに 1 段下げ |
| 納められない | 都市が包囲中、または首都への道が切れている（自国・同盟国・無主のマスは通れる。他国のマスと交戦国の人が立つマスは通れない）。その年は納めず、お金は都市に残る |
| 留保 | 上納の時点で城主の意欲（集権の項を含む。個人目標「蓄財」なら `Revenue.GoalWealthWill` 10 を引く）が 0 未満なら、留保率 = min(`WithholdMax` 0.5, −意欲 ÷ `WithholdDivisor` 60)。留保分は城庫に残る（公金のまま） |
| 横領 | 欲 = 性格の「貪欲」×（1 − 恩 ÷ 100）×（自国の監察院に長がいて本人でなければ 1 − `GraftCensor` 0.3）×（王が弱みを握っていれば 1 − `GraftLeverage` 0.3）×（1 + `GraftDependents` 0.1 × 扶養する人数：配偶者・未成年の子・恋人）×（「蓄財」なら 1 + `GoalWealthGreed` 0.5）。横領率 = `GraftBase` 0.2 × 欲 ×（`GraftCentralizationBase` 1.5 − 集権度）×（1 + 効果 `GraftPct` / 100）を 0 ～ `GraftMax` 0.3 に収める。「厚俸令」で `GraftPct −50`。留保後の納付すべき金貨から差し引き、ひそかに本人へ（事由 `Graft`）。神性は横領しない。王は留保も横領もしない |
| 封地の上乗せ徴収 | 封君は取り分のほかに、横領率の式で金貨を上乗せして取る（取り分の率 × 金貨産出 × 横領率 ×（1 + 効果 `FiefSkimPct` / 100）、事由 `FiefSkim`）。その都市の今年の「横領」に記録し、`FiefSkim` / `FiefSkimmer` にも残す。監察が去年の分を見つけると追徴できる額に加わり、聖職監察院（なければ首席）が上奏する。神性は取らない |
| 担当者の着服 | 任務の隊長は、授権された金貨を返すときに自分の横領率分を手元に残す。救済・買い付けの担当者が引いた分は `NoteGraft` でその都市の今年の「横領」に記録し、横領した人をその担当者にする |

### 未払い・年次会計・減免

| 規則 | 内容 |
| --- | --- |
| 俸禄未払い | 国庫が俸禄を払えない、または城庫が赤字で本人が維持費 `Revenue.ArrearsUpkeepMin`（2）以上の超凡者（信徒以上）のとき：カウント `Arrears` +1、本人の怒り +`Revenue.ArrearsAnger`（20）。続けて未払いの最初の `ArrearsResentmentTurns`（1）年は、城主（首都の都市か本人が城主なら王）への憎悪 +`ArrearsResentment`（2）。払われたらカウントを 0 にし、未払い中に加えた怒りを戻す。意欲は 1 年ごとに −`Authority.WillArrears`（8）、最大 −`WillArrearsMax`（10） |
| 年次会計 | 都市ごとに 1 年の納付すべき額・納付額・留保・横領を記録。年頭に繰り越し、首都以外で城主がいて金貨の納付義務があった都市は「年次会計」（`TaxYear`。留保か横領があれば `Short`）を通知。ヨグの国では城主が年次会計を上奏する（横領した者は必ず隠す）。監察で隠された横領が見つかると、自国の人の軽蔑 +`GraftContempt`（15）、王が弱みを握り、追徴できる額を記録 |
| 減免の請願 | 城庫が `RemissionNegativeTurns`（1）年続けて赤字なら、どの国の城主も「減免の請願」を出す（他国は規則 AI の王が裁可）。承認＝勅令「上納の減免」で、その都市は `RemissionYears`（2）年のあいだ 1 段下げ。期間中は重ねられない |
| 上納段階による人心 | 年頭に、重い段階なら城主の王への好感 −`HeavyGovernorAffection`（5）・住民 −`HeavyPeopleAffection`（1）。軽い段階なら城主 +`LightGovernorAffection`（3）・住民 +`LightPeopleAffection`（1）。中は変化なし |
| 他国の王の下賜金 | 規則 AI の王が勅令「下賜金」で赤字の分城を埋める。国庫には少なくとも `AIRules.csv` の `SubsidyReserve`（50）を残す |
| 減俸・追徴 | 減俸：`DockPayYears`（2）年俸禄なし、王への憎悪 +`DockPayResentment`（2.5）。追徴：本人の持ち分 → 国庫（発覚した額まで、事由 `Recover`）、王への憎悪 +`RecoverResentment`（5） |
| 救済・大赦・特赦 | 救済・大赦はその都市の会計に期限（`ReliefUntil` · `AmnestyUntil`）を記録し、期限までは勅令側の効果で安寧度が上がる。特赦・大赦は減俸を止め、特赦は追徴できる額も消す（`Pardon`） |

### 戦利品と継承

| 規則 | 内容 |
| --- | --- |
| 戦利品 | 都市を落とすと城庫の金貨・神性の `LootTreasuryShare`（0.7）を攻め手の国庫へ、残りを最初に入城した人へ（神性の残りも国庫へ。王自身が落とした分は王室私庫になる）。首都を落とすと元の国庫の `CapitalLootShare`（0.5）を同じように分け、残りは文明に付いていく |
| 戦利品の献上 | 入城した人の意欲が 0 以上なら取り分の金貨の `LootGiftShare`（0.5）を王の持ち分へ（事由 `LootGift`）。0 未満なら全部手元に残し、国庫からひそかに取った横領として記録 |
| 継承 | 人が死ぬと個人持ち分の金貨は、配偶者が `InheritSpouseShare`（0.5）、残りを成人の子で等分（子がいなければ配偶者が全部）。どちらもいなければ住んでいた都市（首都なら国庫）へ（事由 `Inherit`）。怪物は対象外 |

| 再設計待ち | 内容 |
| --- | --- |
| `refactor`：重做 | 2.0 の再設計（工賃・任務の報酬を新規発行ではなく誰かの持ち分から払う、など。産出カードの新設計）は D8 でコードに入る予定。上の規則はまだ現状 |

## 状態とセーブ

| 状態 | 場所 | セーブ |
| --- | --- | --- |
| 残高と流水（人・個人アカウント・城・国庫） | 持ち分の帳簿 `XWHoldings` | 帳簿のほうでセーブ |
| 都市ごとの年次会計（今年と去年の 2 年分だけ） | `FWorldRevenue::Cities`（`FCityRevenue`） | `FXWWorld::Revenue`（セーブ版 147 から。201 で `AmnestyUntil`、`FiefSkim` · `FiefSkimmer` · `LastFiefSkim` · `LastFiefSkimmer` を追加） |
| 減俸の期限・発覚した横領 | `FWorldRevenue::DockedUntil` · `Exposed` | 同上 |
| 俸禄未払い・減免 | 関係ネットワークのカウント `Arrears`（人 → 都市）・`Remission`（都市 → 文明、残り年数） | 関係ネットワークのセーブ |

## 文字表

この系統のコードは文字表を直接引かない。流水に付ける事由 Id を、画面側が `Data.csv` の `LedgerReasons.<事由>` で名前にする（`zh-Hans` と `ja` の両方にある。キーの無い事由は `LedgerReasons.Other`）。

| 事由 Id | ja の表示 |
| --- | --- |
| `Tax` | 税収 |
| `Graft` | 横領 |
| `Salary` | 俸禄 |
| `Wage` | 工賃 |
| `ErrandWage` | 任務の工賃 |
| `MerchantShare` | 商人の取り分 |
| `FiefShare` | 封地の取り分 |
| `FiefSkim` | 封地からの中抜き |
| `Loot` | 戦利品 |
| `LootGift` | 戦利品の下賜 |
| `Inherit` | 継承 |
| `Recover` | 追徴 |
| `Subsidy` | 拠出 |
| `CapitalMerge` | （キーなし → `LedgerReasons.Other`「その他」） |

関連する画面側・他系統のキー：`UI_City.csv` の `UI.City.Ledger*` · `UI.City.Arrears*` · `UI.City.TaxRate` · `UI.City.GovRates` · `UI.City.ReliefUntil` · `UI.City.AmnestyUntil` · `UI.City.FiefSkim`、`UI.csv` の `UI.Hud.Alert.Arrears*`、`Data.csv` の `Edicts.Remission.*` · `Edicts.Subsidize.*` · `Edicts.DockPay.*` · `Edicts.Recover.*` · `Edicts.PrivyGrant.*` · `Edicts.Pardon.*` · `Edicts.Amnesty.*` · `Edicts.Relief.*`、`Core.csv` の `MemorialCauses.TaxReport.*` · `RemissionRequest.*` · `GraftLead.*` · `FiefSkim.*`、`Policies.Policy.Tax.*`。

## 画面

| 画面 | 参照 | この系統から出すもの |
| --- | --- | --- |
| 都市パネル | `DocsJA/ui.md` の「都市パネル（城市面板）」の行 | 「城庫と年次会計」ブロック：今年と去年の納付すべき額・納付額・留保・横領（横領した人へのリンク）、今年の行のツールチップ（上納率、道が切れているか、城主の留保率・横領率、建物の維持費）、未払いの人（`GetArrears`）、救済・大赦の期限、封地の上乗せ徴収 |
| ヘッダ・警報行 | `DocsJA/ui.md` の「ヘッダ・警報行（顶栏）」の行 | 国庫と王室私庫、前年の事由別流水（`LedgerReasons.*`）、警報「俸禄未払い」 |
| 教廷 | `DocsJA/ui.md` の「教廷（教廷）」の行 | 年度の職務の「照合」表（都市・納付すべき額・納付額・留保・横領と担当者・減免）、発覚済みの横領、今年の俸禄未払い人数 |
| 勅令書 | `DocsJA/ui.md` の「勅令書（谕令单）」の行 | 勅令「上納の減免」「下賜金」「減俸」「追徴」「王室私庫への繰入」「特赦」「大赦」「救済」 |
| 奏上の冊 | `DocsJA/ui.md` の「奏上の冊（呈册页）」の行 | 上奏「年次会計」「減免の請願」「封地の上乗せ徴収」 |
