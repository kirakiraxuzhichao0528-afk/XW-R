# 制度（制度）

<!-- AUTO:BEGIN（scripts/gen_docs_ja.py が生成。手で直さない） -->
| 項目 | 内容 |
| --- | --- |
| ID | `LAND.Government` |
| 系統 | 教廷・朝政（`COURT`） |
| 層 | L3 |
| 実装状況 | 一部実装 |
| 中国語の原本 | `DevDocs/2-Systems/COURT/制度.md` |

### 依存関係

| 方向 | 系統 ID |
| --- | --- |
| 上流（これが呼ぶ・読む） | `BASE.Network`、`LAND.Progress` |
| 下流（これを呼ぶ・読む） | `LAND.Governor`、`YOG.Faith` |

### コードの場所

| 単位 | ファイル |
| --- | --- |
| `XWCore: World/Regime` | `Source/XWCore/Public/World/Regime.h`<br>`Source/XWCore/Private/World/Regime.cpp` |
| `XWCore: World/RegimeTypes` | `Source/XWCore/Public/World/RegimeTypes.h` |
| `XWCore: World/RegimeParams` | `Source/XWCore/Public/World/RegimeParams.h` |
| `XWCore: World/Institutions` | `Source/XWCore/Public/World/Institutions.h`<br>`Source/XWCore/Private/World/Institutions.cpp` |
| `XWCore: World/Policies` | `Source/XWCore/Public/World/Policies.h`<br>`Source/XWCore/Private/World/Policies.cpp` |

### データ表（`Content/XW/Data/`）

- `Regimes.csv`
- `Institutions.csv`
- `InstitutionDuties.csv`
- `Policies.csv`
- `Params.csv#Regime`

### 骨格（共有データ）との関係

| 骨格 | 読み書き |
| --- | --- |
| `BASE.Effects` | 読み書き |
| `BASE.Network` | 読み書き |
| `BASE.Chronicle` | 読み書き |
| `YOG.Reason` | 書き |
<!-- AUTO:END -->

## 概要

一つの文明が権力をどう組織するかを扱う系統です。主な要素は、機関 12 階（星の解放に応じて自動で設立される役所）、国策（27 条）、集権度の三つで、ヨグの国を含む各国が同じ規則で動きます。

政体は固定の一行しか残っておらず、換える・選ぶという操作はありません。プレイヤーに見えるのは、星を点灯して機関が増えること、臨世で勅令「国策を立てる」を下して国策を推進すること、そして機関が毎年自動で行う務め（巡察など）です。

## 構成要素

| 区分 | 名前（コードどおり） | 役割 |
| --- | --- | --- |
| 体制 | `FRegimeDef`、`ERegimeKind`、`ESuccessionRule`、`XWRegime::GetCurrent` / `GetPolicySlots` / `GetSchemeSlots` / `GetCentralization` / `GetOrganization` / `EnsureOrganization` | 体制表（`Regimes.csv`、実質一行）の読み出し、国策枠・集権度、王庭組織の用意 |
| 機関 | `FInstitutionDef`、`XWInstitutions::GetAll` / `Find` / `IsFounded` / `WasFounded` / `IsUnlocked` / `Found` / `GetCentralization` / `GetExtraPolicySlots` / `GetDoer` / `GetDuties` / `TickTurn` / `TickYear` | 機関 15 個の設立・交替・年次の務め |
| 機関の務め | `RegisterDuty`（務めの登録、`FDutyHandler`）、`SetDoerResolver`（`FDoerResolver`）、`IsDutyTakenOver`、`GetAssignee`、`HasDutyDoer` | 表 `InstitutionDuties.csv` の務めを各モジュールが登録して実行。機関は呼び出し先を知らない |
| 国策 | `FPolicyDef`、`FPolicyHold`、`FCivilizationRegimes`、`EPolicyResult`、`XWPolicies::GetAll` / `Find` / `IsUnlocked` / `GetEnacted` / `CountUsed` / `GetPushing` / `CanEnact` / `Enact` / `CanRevoke` / `Revoke` / `TickTurn` / `TickYear` | 国策表（`Policies.csv`）、立てる・撤回、推進中の国策 |
| 国策の拡張点 | `SetStakeholderWriter`（`FStakeholderWriter`）、`SetPushReview`（`FPushReview`）、`FXWPolicyReviewRegistrar` | 得をする人・恨む人の記録と審議（聖職側が登録） |
| 数値 | `FRegimeParams` | `Params.csv` の Regime 段 |

| 時機 | 処理 |
| --- | --- |
| ターン決算（城主補充の後・聖職の前） | `XWInstitutions::TickTurn`：王庭組織の用意、星が点灯した機関の設立、交替 |
| ターン終了（勅令の後） | `XWPolicies::TickTurn`：表から消えた国策の失効、枠超過の撤回、プレイヤーが推進中の国策の票の再計算 |
| 年頭（聖職の後） | `XWInstitutions::TickYear`：機関が表の務めを実行 |
| 年頭（職位の後） | `XWPolicies::TickYear`：領地国策（現在の固定体制では使わない） |

## 主なルール

### 体制・集権

| 項目 | 現在の規則 |
| --- | --- |
| 体制表 | `Regimes.csv` は `Polity.Abdication` の一行だけ（読み込み時に「ちょうど一行」を検査）。王庭の組織 `Court`、城主の継承規則、審議なし（王の独断）、計略 1、倒戈する城主の割合 0.45。`XWRegime::GetCurrent` はどの文明にもこの行を返す |
| 王庭組織 | 一国に一つ。名前は「文明名 + 王庭」。機関に属さない官（武官・総督・使節）がこれに属する |
| 集権度 | `XWRegime::GetCentralization` = `Regime.BaseCentralization`（0.6）+ 設立済み機関の `CentralizationAdd`（被交替機関も含む）。12 階すべて設立で 0.8 |
| 集権度の読み手 | 城主の従順意欲 +10 ×（集権 − 0.5）、派閥の不満の蓄積 ×（1.5 − 集権）、城主の着服・汚職率 ×（1.5 − 集権） |
| 城主 | 都市を建てた者がその場で城主になる |

### 機関（`World/Institutions`、`Institutions.csv`）

| 項目 | 現在の規則 |
| --- | --- |
| 構成 | 12 階 15 個：内殿執事院（`Inst.Chamberlain`）→ 聖座私庫（`Inst.CountingHouse`）→ 告解庭（`Inst.ChapelRoyal`）→ 長老神官会（`Inst.Senate`）→ 律典庭（`Inst.Chancery`）→ 聖印院（`Inst.PrivySeal`）→ 教区署・奉納署・宣教署・聖戦署（同一階、`Inst.Interior` / `Inst.Treasury` / `Inst.ForeignFaith` / `Inst.War`）→ 営造署（`Inst.Works`）→ 戒律署（`Inst.Justice`）→ 聖職監察院（`Inst.Audit`）→ 黯影聖典（`Inst.SecretGuard`）→ 枢機会議（`Inst.PrivyCouncil`） |
| 設立 | 星の機関解放（`ProgressTree.json` の type `Institution`）が点灯すると、次のターン（一年）に設立。内殿執事院の星は開局から点灯なので開局に設立される。建物の枠も生産も占めず、星に応じて自動で建つ。設立時に組織を作り、年代記に「機関設立」を記録 |
| 交替 | 表の `Replaces` の旧機関を失効させる：奉納署は聖座私庫、宣教署は告解庭、枢機会議は長老神官会と律典庭を引き継ぎ、旧機関の官は新機関の同じ位置の官へ移る |
| 枠と集権 | 国策枠 `PolicySlots`、集権度 `CentralizationAdd`、臨世で増える段 `CourtSegments`（`bCourtOnly` は臨世だけで年次の務めをしない機関） |

### 年次の務め（`InstitutionDuties.csv`、`XWInstitutions::TickYear`）

| 項目 | 現在の規則 |
| --- | --- |
| 実行者 | 立っている機関の主事（空席なら位階最高の官）。誰もいなければ実行しない。同じ務めを複数の機関が行えるときは立っている一つだけ |
| 指定担当 | 機関が引き継いでいない四件（首都の人員配置 `Duty.CapitalLabor`、首都営建 `Duty.CapitalBuild`、布教 `Duty.Preach`、探索 `Duty.Explore`）は、指定された専任者が行う。機関が引き継ぐと指定は外れ、世界事件「機関の引き継ぎ」を出す |
| ヨグの国 | 布教・探索は担当者が毎年送り出す。首都営建は担当者がいなければ新規着工しない。首都の人員配置は担当者がいなければ従来どおり自動 |
| 他国 | 布教・探索・首都営建は従来どおりルール委任の派遣木が行う |
| 接続済みの務め | 巡察（聖職監察院）、近隣の探訪・使節の派遣、考課（教区署：第三位階以下の官を昇・留・降）、審理（戒律署）、監視（黯影聖典）、弾劾（聖職監察院） |
| 未接続 | 照合、補欠（教区署が既に担当）、俸給と昇進順の偏り、将の推薦と密報 |

### 国策（`World/Policies`、`Policies.csv`）

| 項目 | 現在の規則 |
| --- | --- |
| 数 | 27 条（賦 4・地 2・商 4・軍 4・才 3 ＋学術振興令・吏 3・教 2・爵 2・超凡 2） |
| 国策枠 | `Regime.PolicyBaseSlots`（1）＋ 設立済み機関の `PolicySlots`（長老神官会・教区署・戒律署・聖職監察院・枢機会議が各 +1）＋ 効果 `PolicySlots`。推進中の国策も一枠を使う。同じ組は排他 |
| 立てる・撤回 | 動詞 `EnactPolicy` / `RevokePolicy`（Id = 国策）。ルール委任・大模型はその場で立てる。プレイヤーの勅令「国策を立てる」は段階推進で、毎ターン審議の票を再計算し、通れば一段進み、三段で成立。三回阻まれれば失敗。審議者がいなければ（王の独断）その場で成立。同時に推進できるのは一条。撤回は `MinYears`（表では 5 年）を満たした後 |
| 解放 | 星による解放。表から消えた国策はターン決算で失効 |
| 得失の記録 | 表の `Gainers` / `Losers`：立てたとき得をする人は王への好感 +`Regime.PolicyGainerAffection`（5）、恨む人は王への恨み +`Regime.PolicyLoserHatred`（5）。撤回では逆 |
| 傾向 | 各条の `Leans` はルール委任の重みと閾値を調整する。他国の王の傾向は `AI/PolicyFlavors.csv` |
| 上納の関連 | 減免奉納令 `Policy.Tax.Light`（上納 15%）、苛征奉納令 `Policy.Tax.Heavy`（30%）。立てていないか統一奉納令・按田奉納令は 20%。厚俸令 `Policy.Office.Integrity` は `SalaryPct` +30、`GraftPct` −30 |
| 諸子分封制 | 領主の死亡時、長子が封地を継ぎ、他の成年の子女は封地内の城を一つずつ分けられる。分けられた者と長子の王への感恩 +`Regime.PartitionGratitude`（5） |
| 分封 | 勅令「分封」で王が本国の城（首都以外・附庸領でないもの）を成年の者に与える |
| 倒戈 | 城主の割合・信仰票の重み・領地ごとの合同投票は体制表の一行を読む |

### 機関の勢力

計数 `InstSway`（機関組織 → 本国）：王が案をその機関の担当者に交辦すると +1、主事がいれば毎年 +1。`Memorials.SwayLine`（10）に達すると聖職監察院（当事者なら首輔）が「機関の権力掌握」を上奏し、計数をゼロに戻す。

## 状態とセーブ

| 状態 | 場所 |
| --- | --- |
| 立てた国策（Id と立てたターン）、推進中の国策・段・阻まれた回数 | `FCivilization::Regimes`（`FCivilizationRegimes`：`Policies` / `PushPolicy` / `PushStage` / `PushBlocked`。`Ar <<` で保存。セーブ版 146） |
| 世襲貴族制の領地国策の欄 | `FCity::Methods`（現在の固定体制では使わない） |
| 王庭組織、機関の組織（設立済みか・交替されたか）。国策の得失で変わる好感・恨みも関係網に書く | 関係網（組織表と組織 → 文明の「所属」）。機関は 1 機関 = 1 組織で、種類 = 機関 Id。独自には保存しない |
| 体制そのもの | 保存しない（どの国も表の唯一の一行） |

## 文字表

| ファイル（`Content/XW/Text/<言語>/`） | キー接頭辞 | 内容 |
| --- | --- | --- |
| `Data.csv` | `Institutions.<Id>.Name` | 機関の表示名 |
| `Data.csv` | `Policies.<Id>.Name` / `.Description` | 国策の名前と説明 |
| `Data.csv` | `Regimes.<Id>.Name` / `.Summary`、`RegimeOrganizations.<Id>.Name` | 体制表の一行と王庭組織の名前 |
| `Panels.csv` | `PolicyPanel.*` | 国策パネルの文言 |
| `UI_Regime.csv` | `PolicyGroups.*` / `PolicyStakes.*` | 教廷画面の国策の組・得失の文言 |
| `Enums.csv` | `Enum.EPolicyResult.*` / `Enum.ERegimeKind.*` | 国策の結果・体制種別の表示名 |

## 画面

| 画面 | 参照 |
| --- | --- |
| 教廷（機関十二階・国策枠・派閥と領主の読み取り専用パネル。国策を立てるのは臨世で勅令を下す） | [ui.md](../../ui.md) の「教廷（教廷）」 |
| 勅令書（国策を立てる勅令） | [ui.md](../../ui.md) の「勅令書（谕令单）」 |
