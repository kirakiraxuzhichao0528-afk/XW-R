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

一つの文明が権力をどう組織するかを扱う系統です。主な要素は、機関 12 階（星の解放に応じて自動で設立され、新旧が交替する役所）、国策（27 条）、集権度の三つで、ヨグの国を含む各国が同じ規則で動きます。

政体は固定の一行しか残っておらず、換える・選ぶという操作はありません。プレイヤーに見えるのは、星を点灯して機関が増えること、臨世で勅令「国策を立てる」を下して国策を推進すること、臨世で「専任者の指名」をして機関がまだ引き継いでいない職守を任せること、そして機関が毎年自動で行う務め（巡察など）です。

## 構成要素

| 区分 | 名前（コードどおり） | 役割 |
| --- | --- | --- |
| 体制 | `FRegimeDef`、`ERegimeKind`、`ESuccessionRule`、`XWRegime::GetCurrent` / `GetPolicySlots` / `GetSchemeSlots` / `GetCentralization` / `GetOrganization` / `EnsureOrganization` | 体制表（`Regimes.csv`、実質一行）の読み出し、国策枠・集権度、王庭組織の用意 |
| 機関 | `FInstitutionDef`、`XWInstitutions::GetAll` / `Find` / `GetOrganization` / `IsFounded` / `WasFounded` / `IsUnlocked` / `Found` / `GetCentralization` / `GetExtraPolicySlots` / `GetDoer` / `GetDuties` / `TickTurn` / `TickYear` | 機関 15 個の設立・交替・年次の務め |
| 機関の務め | `RegisterDuty`（務めの登録、`FDutyHandler`）、`SetDoerResolver`（`FDoerResolver`）、`IsDutyTakenOver`、`GetAssignee`、`HasDutyDoer`、`GetDutyDoer` | 表 `InstitutionDuties.csv` の務めを各モジュールが登録して実行。機関は呼び出し先を知らない |
| 国策 | `FPolicyDef`、`FPolicyHold`、`FCivilizationRegimes`、`EPolicyResult`、`XWPolicies::GetAll` / `Find` / `IsUnlocked` / `GetEnacted` / `CountUsed` / `GetPushing` / `CanEnact` / `Enact` / `CanRevoke` / `Revoke` / `TickTurn`、`GetPolicyResultId` / `GetPolicyResultName` | 国策表（`Policies.csv`）、立てる・撤回、推進中の国策 |
| 国策の拡張点 | `SetStakeholderWriter`（`FStakeholderWriter`）、`SetPushReview`（`FPushReview`）、`FXWPolicyReviewRegistrar` | 得をする人・恨む人の記録と審議（聖職側が登録） |
| 数値 | `FRegimeParams` | `Params.csv` の Regime 段 |

| 時機 | 処理 |
| --- | --- |
| ターン決算（城主補充の後・聖職の前） | `XWInstitutions::TickTurn`：王庭組織の用意、星が点灯した機関の設立、交替 |
| ターン終了（勅令の後） | `XWPolicies::TickTurn`：表から消えた国策の失効、枠超過の撤回、プレイヤーが推進中の国策の票の再計算 |
| 年頭（聖職の後） | `XWInstitutions::TickYear`：機関が表の務めを実行（開拓の五件はターン中の派遣木の位置で行う） |

## 主なルール

### 体制・集権

| 項目 | 現在の規則 |
| --- | --- |
| 体制表 | `Regimes.csv` は `Polity.Abdication` の一行だけ（読み込み時に「ちょうど一行」を検査）。王庭の組織 `Court`、城主の継承規則、計略 1、倒戈する城主の割合 0.45、全体効果なし。`XWRegime::GetCurrent` はどの文明にもこの行を返す。国策枠と集権度は機関で計算し、審議は掌印神官長の封還（勅令の系統）。星に政体を解放する項目はない |
| 王庭組織 | 一国に一つ（`XWRegime::EnsureOrganization`、機関のターン決算で補う）。名前は「文明名 + 王庭」。機関に属さない官（武官・総督・使節）がこれに属する |
| 集権度 | `XWRegime::GetCentralization` = `Regime.BaseCentralization`（0.6）+ 設立済み機関の `CentralizationAdd`（被交替機関も含む）。12 階すべて設立で 0.8 |
| 集権度の読み手 | 城主の聴令意欲 +10 ×（集権 − 0.5）（聴令の系統）、派閥の不満の蓄積 ×（1.5 − 集権）（[官爵と派閥](LAND_Governor.md)）、城主の留保・着服率 ×（1.5 − 集権）（産出の系統「三級の保有」） |
| 城主 | 都市を建てた者がその場で城主になる |
| 倒戈 | 城主の割合・信仰票の重み・領地ごとの合同投票は体制表の一行を読む |

### 機関（`World/Institutions`、`Institutions.csv`）

| 項目 | 現在の規則 |
| --- | --- |
| 構成 | 12 階 15 個：内殿執事院（`Inst.Chamberlain`）→ 聖座私庫（`Inst.CountingHouse`）→ 告解廷（`Inst.ChapelRoyal`）→ 長老神官会（`Inst.Senate`）→ 律典廷（`Inst.Chancery`）→ 聖印院（`Inst.PrivySeal`）→ 教区署・奉納署・宣教署・聖戦署（同一階、`Inst.Interior` / `Inst.Treasury` / `Inst.ForeignFaith` / `Inst.War`）→ 営繕署（`Inst.Works`）→ 戒律署（`Inst.Justice`）→ 聖職監察院（`Inst.Audit`）→ 影の聖典（`Inst.SecretGuard`）→ 枢機会議（`Inst.PrivyCouncil`） |
| 設立 | 星の機関解放（`ProgressTree.json` の type `Institution`：Chamberlain、CountingHouse、ChapelRoyal、Senate、Chancery、PrivySeal、Ministries、Works、Justice、Audit、SecretGuard、PrivyCouncil）が点灯すると、次のターン（一年）に設立。内殿執事院の星は開局から点灯なので開局に設立される。役所は格を占めず生産もせず、星に応じて自動で建つ。設立時に組織を作り、年代記に「機関設立」を記録 |
| 交替 | 表の `Replaces` の旧機関を失効させる：奉納署は聖座私庫、宣教署は告解廷、枢機会議は長老神官会と律典廷を引き継ぐ。旧機関の官は新機関の同じ位置の官へ移る（主事は主事へ、他は品が最も近く空席のある官へ）。聖職は[官爵と派閥](LAND_Governor.md)の「聖職」 |
| 枠と集権 | 国策枠 `PolicySlots`、集権度 `CentralizationAdd`、臨世で増える段 `CourtSegments`（`bCourtOnly` は臨世だけで年次の務めをしない機関） |

### 年次の務め（`InstitutionDuties.csv`、`XWInstitutions::TickYear`）

| 項目 | 現在の規則 |
| --- | --- |
| 実行者 | 毎年一国一回。立っている機関は主事（空席なら品が最も高い官。聖職側が `SetDoerResolver` で登録）が行い、機関に官が一人もいなければその年は行わない。同じ務めを複数の機関が行えるときは担当者のいる機関。表に行のない機関（内殿執事院・長老神官会・律典廷・聖印院・枢機会議）は毎年の務めをせず、臨世でだけ使う。やり方は各モジュールが登録（`RegisterDuty`）し、機関は呼び戻さない |
| 指定担当の七件 | 機関がまだ引き継いでいない七件は指定の専任者（職守 `Duty.*`、`GetAssignee`）が行う：首都の割り振り `Duty.CapitalLabor`、首都の造営 `Duty.CapitalBuild`、布教 `Duty.Preach`、探索 `Duty.Explore`、築城 `Duty.FoundCity`、神跡挑戦 `Duty.Trial`、救助 `Duty.Rescue`。首都の二件は本人が首都にいる必要があり、首都を出た年は止まる。開拓の五件（探索・布教・築城・神跡挑戦・救助）は年頭ではなく、ターン中の派遣木の位置で、この職守の現在の担当者（`XWInstitutions::GetDutyDoer`：引き継ぎ前は指名された人、引き継ぎ後は機関の主事。一年の件数は表の `Count`）が人を送る。担当者がいなければ行わない |
| 七件を引き継ぐ機関 | 首都の割り振り → 聖座私庫（その後 → 奉納署）。首都の造営 → 営繕署。布教・探索 → 告解廷（三階）→ 宣教署（七階）。築城 → 営繕署。神跡挑戦 → 告解廷、宣教署が立てばそちらへ。救助（城から人を送り、倒れた本国人を助ける。外にいる人が自分で向かうものは含まない）→ 聖戦署。探索は探索点、落葉の地の探査、未知の方向への道探しをまとめて行う |
| 派遣の仕方 | 職守の派遣は王の授権で、主事か指名された人が経手する（指令の `Delegate`）。王への聴令で判定し、拒否・遅延されればその件はその年行わない（圧力・強行・談判の代答はしない）。経手した令は臨世の回数を使わない。人選は規則 AI の候補一覧（`XWRules::ListExpandCandidates`） |
| 引き継ぎ | 引き継ぐ機関が立ち、かつ担当者（主事、空席なら品が最も高い官）がいるときに限り引き継ぎとなる。その年に指名された人の職守を外し、世界事件「機関の引き継ぎ」を出す（神託「機関への委託」がこれを聞く）。立ったが人がいない間は、指名された人がそのまま行い、空いていれば指名もできる（ヨグの国の王も他国の王も同じ）。駐屯も同じで、聖戦署に人がいればそこが行い、それまでは従来どおり自動で駐屯軍を補う |
| 経手人の記録 | 職守による一度の派遣（`FPersonJob::Delegate`）とその派遣に順に付く任務（`FErrand::Delegate`）は経手人を記録する。年代記の建城・神跡踏破は「某が命を受けて」と書き、年報「勅令の進捗」は経手人ごとに一行でこの年に終えた件数を数える（[臨世と謁見](COURT_CourtDay.md)） |
| すべての国に同じ | ヨグの国も他国も同じ規則：派遣木は王の名でこれらの種類（出征・建城・探査・布教・神跡・探索点）を送らず、職守だけが送る。担当者のいない件は年の間誰も行わない。ヨグの国は臨世で王が「専任者の指名」をする（最初の臨世から可能、回数を使わない。代行長期ランでは代行者が他国と同じ規則で臨世に指名）。他国の王は一年目から毎年、空いている外回りの職守を指名する。首都の造営に担当者がいなければ首都は新規着工しない（建設中のものは続ける）。駐屯は聖戦署が立てばそこが行う。首都の割り振りに担当者がいなければ従来どおり自動で配置 |
| 指名と機関 | `XWInstitutions::IsDutyTakenOver`：この国のこの件（`InstitutionDuties.csv` の Duty）に Assignee 以外の行があり、その機関が立って人がいれば引き継ぎ済みで、勅令「専任者の指名」はもう使えない。`HasDutyDoer`：引き継いだ機関に人がいるか、専任者が指名されている。`GetDutyDoer`：今この件を誰が行うか（表の順で最初の一行、その行の `Count` も返す） |
| 考課（教区署） | 第三位階以下の官を毎年評点で昇一位階・留任・降一位階（同機関の同じ線に空きがあるときだけ降格）。主事は自派に一段甘い。降格された人の主事への恨み +`Edicts.EvaluateDemoteHatred`（5） |
| 審理（戒律署） | 影の地下牢にいる第三位階以下の本国人：主事の恨みが `Edicts.TrialGrudgeLine`（40）以上なら一年延長、それ以外は釈放し、着服が判明していれば罰俸。第三位階以上は王に残す |
| 監視（影の聖典） | 王への恨みが最も高い者、派閥の頭領を先に、勅令「監視」と同じく人を送り、毎年 Count 人。職守と同じ経路：王の授権・主事の経手、臨世の回数を使わず、検査と聴令は通常どおり。拒否された相手はその年監視しない |
| 弾劾（聖職監察院） | 巡察で着服が判明した本国人について、主事が弾劾を書いて案巻に入れる。対立派閥の者を先に書く。恨みによる各人の弾劾は従来どおり |
| 巡察（聖職監察院） | `Duty.Inspect`（`World/Memorials` が登録）：首都以外の城を昨年の着服が多い順に一年 2 城。決算は勅令「一城の巡察」と同じ（上奏の照合、年次会計の着服の確認、追徴可能額の記録） |
| 宣教署の外交 | 近隣の探訪（`Duty.SeekNeighbors`、`World/Rules` が登録。規則は外交の系統「近隣の探訪」）、使節の補充（`Duty.Envoys`、`World/Diplomacy` が登録） |
| 接続済みの務め | 巡察、近隣の探訪、使節の派遣、考課、審理、監視、弾劾 |
| 未接続 | 照合（城主はもともと年次会計を出す）、補欠（もともと教区署が選ぶ）、俸給と昇格順の偏り（自派を先に）、将の推薦と密報（新しい事由が要る） |

### 国策（`World/Policies`、`Policies.csv`）

| 項目 | 現在の規則 |
| --- | --- |
| 数 | 27 条（賦 4・地 2・商 4・軍 4・才 3 ＋学術振興令・吏 3・教 2・爵 2・超凡 2）。効果は具体的な建物・タイル・人（麦畑、市場、兵営、書庫、水辺の城、司祭以上など）に付く |
| 国策枠 | `Regime.PolicyBaseSlots`（1）＋ 設立済み機関の `PolicySlots`（長老神官会・教区署・戒律署・聖職監察院・枢機会議が各 +1）＋ 効果 `PolicySlots`。推進中の国策も一枠を使う。同じ組は排他 |
| 解放 | 星による解放（`ProgressTree.json`）：賦の 4 条は「奉納制度」、地 2 条は「土地制度」、軍 4 条は「兵制」、爵 2 条は「爵位制度」など、組ごとに一つの星に付く。表から消えた国策はターン決算で失効 |
| 立てる・撤回 | 動詞 `EnactPolicy` / `RevokePolicy`（Id = 国策）。ルール委任・大模型はその場で立てる。プレイヤーの勅令「国策を立てる」は段階推進で、毎ターン「国策を立てる」の審議（掌印神官長の封還）を再計算し、通れば一段進み、三段で成立。三回阻まれれば失敗。審議者がいなければ（聖印院が未設立か主事がいない）その場で成立。同時に推進できるのは一条。撤回は `MinYears`（表ではすべて 5 年、臨世一回分）を満たした後で、推進中の一条を撤回すると推進をやめる |
| 得失の記録 | 表の `Gainers` / `Losers`：立てたとき得をする人は王への好感 +`Regime.PolicyGainerAffection`（5）、恨む人は王への恨み +`Regime.PolicyLoserHatred`（5）。撤回では逆。記号を人に当てるのは聖職側（`XWPolicies::SetStakeholderWriter`）：King・Governor・People・Official・Peer（領主）・Commoner・General・Warrior・Clerk・LowRank・HighRank・ConqueredPeople・Inst.<機関>。商人・農民・鍛冶・学者・海辺の城主・諸子・長子はまだ人に当たらない |
| 傾向 | 各条の `Leans` はルール委任の重みと閾値を調整する。他国の王の傾向は `AI/PolicyFlavors.csv` |
| 上納と俸禄 | 上納の組 `Tax`：奉納減免令 `Policy.Tax.Light`（上納 15%）、奉納苛徴令 `Policy.Tax.Heavy`（30%）。立てていないか奉納統一令・田畑割奉納令は 20%。減免・苛徴の `AIWeight` は 0（ルール委任は立てない）。俸禄厚遇令 `Policy.Office.Integrity` は `SalaryPct` +30、`GraftPct` −30 |
| 諸子分封制 | 効果 `FiefPartition`：領主の死亡時、長子が封地を継ぎ、他の成年の子女は封地内の城を一つずつ分けられ、それぞれ別の封地を立てて城主になる。分けられた者と長子の王への感恩 +`Regime.PartitionGratitude`（5） |
| 分封 | 勅令「分封」で王が本国の城（首都以外・附庸領でないもの）を本国の成年の者に与える |

### 国策の効果

`Policies.csv` の `Effects`。条件は `RankBelow`、`BorderCity:格数`、`CapturedWithin:年数` など。

| 国策 | 効果 | 読み手 |
| --- | --- | --- |
| 奉納統一令 | 市場の在職者一人ごとに +0.5 金 | 建物の在職産出 |
| 田畑割奉納令 | 巡察は封地を先に調べる `InspectFiefFirst` | 聖職監察院の城選び |
| 土地均分令・土地自由令 | 領主の取り過ぎ `FiefSkimPct` −50 / +50。自由令は封地の分成 `FiefSharePct` +2 | 年次会計の封地分成と領主の取り過ぎ |
| 重農令 | 本国の商路の金 `TradeRoutePct` −25 | 商路 |
| 開港令・鎖港令 | 他の神の布教への抵抗 `FaithResistPct` −5 / +15 | 改宗への抵抗 |
| 聖座専売令 | 個人が市場で装備を買う価格 `GearPricePct` +25（王が国庫で買う分は除く） | 市場価格 |
| 開拓騎士団 | 辺境の城（3 格以内に他国の土地）の麦畑 +1 糧 | タイルの産出 |
| 登用試練制・世襲庇護制 | 補欠の評点：庶民 `CandidateCommonerBonus` +10。爵家の子弟 `CandidateHeirBonus` +20、能力の重み `CandidateAbilityPct` −20。爵を持つ人の聴令 `PeerObedience` +5 | 補欠の人選、聴令の恩 |
| 騎士学院設立令 | 騎士団本部の席が一つ増える。昇格時に力・敏捷 +1 | 建物の席、昇格の加点 |
| 勤務考課制 | 任務が期限までに成らなければ担当者を罰俸（`OverduePenalty`） | 任務終了の事件 |
| 一族連座制 | 告発：弾劾の閾値 `ImpeachLinePct` −25。連座：下獄・処刑・罷免された人の家の成年者の王への恐れ +・恨み +（`Edicts.GuiltFear` / `GuiltHatred`、各 5）、あわせて罰俸 | 弾劾、勅令の事件 |
| 異族帰化令 | 新たに占領した（`CapturedWithin:20`）城の帰属感が毎年 +1。新占領の城では襲爵が世襲されない（`NoHeirOnCaptured`、`Regime.NewCityYears`（20）） | 帰属感、襲爵 |
| 附庸冊封制 | 他国への援助の金 `AidGoldPct` +50 | 援助 |
| 降等襲爵制 | 襲爵が一等下がる（`InheritRankDrop`）、継ぐ者の王への恨み +`Regime.InheritDropHatred`（5） | 襲爵 |
| 誰もが登れる階梯 | 昇格の加点 +10%。信徒以上の人の出費 `UpkeepPct` −10% | 昇格の加点、人の出費 |
| 頂きは独りで | 司祭以下の凝聚 `DivinityCondensePct` −20% | 凝聚 |
| 未接続 | 戦功叙爵制の「自動の封の請求」は新しい事由が要り、まだ接続していない | — |

### 機関の勢力

計数 `InstSway`（機関組織 → 本国）：王が案をその機関の担当者に委任すると +1、主事がいれば毎年 +1。`Memorials.SwayLine`（10）に達すると聖職監察院（当事者なら首輔）が「機関の権力掌握」を上奏し、計数をゼロに戻す（[上奏](DRIVE_PlayerEvents.md)）。

## 状態とセーブ

| 状態 | 場所 |
| --- | --- |
| 立てた国策（Id と立てたターン）、推進中の国策・段・阻まれた回数 | `FCivilization::Regimes`（`FCivilizationRegimes`：`Policies` / `PushPolicy` / `PushStage` / `PushBlocked`。`Ar <<` で保存。セーブ版 146） |
| 王庭組織、機関の組織（設立済みか・交替されたか）。太子は関係ネットワークの職守「太子」。国策の得失で変わる好感・恨みも関係ネットワークに書く | 関係ネットワーク（組織表と組織 → 文明の「所属」）。機関は 1 機関 = 1 組織で、種類 = 機関 Id。独自には保存しない |
| 体制そのもの | 保存しない（どの国も表の唯一の一行） |

## 文字表

| ファイル（`Content/XW/Text/<言語>/`） | キー接頭辞 | 内容 |
| --- | --- | --- |
| `Data.csv` | `Institutions.<Id>.Name` | 機関の表示名 |
| `Data.csv` | `Policies.<Id>.Name` / `.Description` | 国策の名前と説明 |
| `Data.csv` | `Regimes.<Id>.Name`、`RegimeOrganizations.<Id>.Name` | 体制表の一行と王庭組織の名前 |
| `Data.csv` | `InstitutionDuties.<Duty>.Name` | 年次の務め・職守の名前 |
| `UI_Regime.csv` | `PolicyGroups.*` / `PolicyStakes.*` | 教廷画面の国策の組・得失の文言 |
| `Enums.csv` | `Enum.EPolicyResult.*` | 国策の結果の表示名 |

## 画面

| 画面 | 参照 |
| --- | --- |
| 教廷（機関十二階・国策枠・派閥と領主の読み取り専用パネル。国策を立てるのは臨世で勅令を下す） | [ui.md](../../ui.md) の「教廷（教廷）」 |
| 勅令書（国策を立てる勅令） | [ui.md](../../ui.md) の「勅令書（谕令单）」 |
