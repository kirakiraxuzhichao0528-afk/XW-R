# 都市（城市）

<!-- AUTO:BEGIN（scripts/gen_docs_ja.py が生成。手で直さない） -->
| 項目 | 内容 |
| --- | --- |
| ID | `LAND.City` |
| 系統 | 経済・都市建設（`ECON`） |
| 層 | L3 |
| 実装状況 | 稼働中 |
| 中国語の原本 | `DevDocs/2-Systems/ECON/城市.md` |

### 依存関係

| 方向 | 系統 ID |
| --- | --- |
| 上流（これが呼ぶ・読む） | — |
| 下流（これを呼ぶ・読む） | — |

### コードの場所

| 単位 | ファイル |
| --- | --- |
| `XWCore: Entity/CityTypes` | `Source/XWCore/Public/Entity/CityTypes.h` |
| `XWCore: Entity/CityRegistry` | `Source/XWCore/Public/Entity/CityRegistry.h`<br>`Source/XWCore/Private/Entity/CityRegistry.cpp` |
| `XWCore: World/CityGrowth` | `Source/XWCore/Public/World/CityGrowth.h`<br>`Source/XWCore/Private/World/CityGrowth.cpp` |
| `XWCore: World/CityGrowthParams` | `Source/XWCore/Public/World/CityGrowthParams.h` |
| `XWCore: World/CityBorders` | `Source/XWCore/Public/World/CityBorders.h`<br>`Source/XWCore/Private/World/CityBorders.cpp` |
| `XWCore: World/BorderParams` | `Source/XWCore/Public/World/BorderParams.h` |
| `XWCore: World/Serenity` | `Source/XWCore/Public/World/Serenity.h`<br>`Source/XWCore/Private/World/Serenity.cpp` |
| `XWCore: World/SerenityParams` | `Source/XWCore/Public/World/SerenityParams.h` |
| `XWCore: World/Relocation` | `Source/XWCore/Public/World/Relocation.h`<br>`Source/XWCore/Private/World/Relocation.cpp` |

### データ表（`Content/XW/Data/`）

- `Params.csv#CityFounding`
- `Params.csv#CityGrowth`
- `Params.csv#Border`
- `Params.csv#Serenity`
- `MoraleTiers.csv`
- `Params.csv#Relocation`

### 骨格（共有データ）との関係

| 骨格 | 読み書き |
| --- | --- |
| `BASE.Effects` | 読み |
| `YOG.Reason` | 読み書き |
| `BASE.Chronicle` | 書き |
| `BASE.Network` | 読み書き |
| `BASE.Errands` | 読み書き |
<!-- AUTO:END -->

## 概要

城（都市）の登録・建城・成長・領土・民心を受け持つ系統。城は抽象的な人口数を持たず、一人ひとりの人（`FPersonHandle`）を城の民として抱える。毎年、食料の蓄えに応じて夫婦やアダムから人が生まれ、蓄えが尽きれば一人が餓死し、文化が貯まれば領土が一マス広がる。城の民の士気の平均が城の民心になり、5 段階の民心が産出・人口増加・帰属意識を左右する。プレイヤー（ヨグの国）が直接経営するのは化身のいる首都だけで、他の城は城主が経営する。住居や空いた仕事が足りない城からは人が自国の別の城へ移住し、自国の城がどこも満杯になって初めて新しい城が築かれる。

## 構成要素

本作は 1 回合 = 1 年（2.0 落地 B0）。コード上の「毎回合」はそのまま「毎年」に当たる。

| 区分 | 名前 | 役割 |
| --- | --- | --- |
| データ構造 | `FCity`（`Entity/CityTypes.h`） | 一つの城。名前 `Name`、所属文明 `Civilization`、首都 `bIsCapital`、無主 `bUnclaimed`、無信仰 `bFaithless`、中心マス `CenterTile`、建城者 `Founder`、領土 `OwnedTiles`、城の民 `Citizens`、耕作の割り当て `WorkAssignments`、食料の蓄え `FoodStockpile`、住居 `Housing` / `BaseHousing`、文化 `CultureStockpile` / `CultureTilesGained`、生産キュー `ProductionQueue` / `ShelvedProduction`、飢餓 `bStarving`、元の建城文明 `FoundingCivilization`、直近の攻略元 `CapturedFrom`、包囲 `SiegeStartTurn` / `SiegeAttacker` など |
| パラメータ | `FCityFoundingParams` | 建城人数・城どうしの最小間隔・初期領土・作業範囲・基本住居・水辺の住居加算 |
| 登録表 | `FCityRegistry`（`Entity/CityRegistry`） | 城の追加・削除・検索。建城判定 `IsValidCitySite` / `GatherFoundersAt` / `CanFoundCityAt`、領土 `ClaimTile` / `TransferTile` / `SwapTerritory`、城の民 `AddCitizen` / `RemoveCitizen`、`GetWorkableTiles`、建設予約マス `IsTileReserved`、`DestroyCity`、立地 `HasFreshWaterAt` / `IsCoastalAt` |
| 成長 | `XWCityGrowth`（`World/CityGrowth`）、`FCityGrowthParams` | `GetFoodRequiredForNextPop`（次の一人に要る食料）、`GetHousingGrowthMultiplier`（住居による増加倍率）、`TickCityGrowth`（出生と蓄えの消費。コールバック `FBearChild` / `FAdamBear` / `FOnBorn`）、`CanStarve` / `PickStarveVictim`（餓死させる人の選定） |
| 国境 | `XWBorders`（`World/CityBorders`）、`FBorderParams` | `GetCultureCost`、`FindNextCultureTile`、`TickBorderGrowth`（文化による領土拡張） |
| 民心 | `XWSerenity`（`World/Serenity`）、`FSerenityParams`、`ESerenityLevel`、`FSerenityEffect`、`FCityMorale`、`FCitySerenity` | 個人の士気 `GetCitizenMorale` / `GetPersonMorale`、城の民心 `ComputeCityMorale`、段階 `GetMoraleLevel` / `GetSerenityEffect`、設備の喜びの源 `ComputeCitySerenity` / `GetRequiredSerenity`、自国の珍品 `GetCivilizationLuxuries`、心の守り `GetResist`、年次処理 `TickYear` |
| 移住 | `XWRelocation`（`World/Relocation`）、`FRelocationParams` | `CivHasRoom`（自国に受け入れ余地のある城があるか。建城派遣の条件）、`TickTurn`（移動中の人の到着・継続、年初の出発者選び） |

処理の流れ：

| 時機 | 処理 |
| --- | --- |
| 毎年の年頭（人間関係・立場の更新の後） | `XWSerenity::TickYear`：年初の民心で段階を決め、設備と珍品の喜びを城の民に配り、段階に応じて帰属意識を増減 |
| 毎回合の頭（移動命令の消化の後、規則 AI の前） | `XWRelocation::TickTurn`：移動中の人の到着・再出発、新年なら出発者を選ぶ |
| 各文明の決算段階（城ごと） | 産出 → 生産 → 国境拡張 `XWBorders::TickBorderGrowth` → 成長 `XWCityGrowth::TickCityGrowth`（出生・餓死） |
| 毎回合 | 無主の城・無信仰の城の占拠判定 `TickOccupation`（`World/CivilizationBirth` にあり、この系統のコードの外） |

## 主なルール

| ルール | 内容 |
| --- | --- |
| 作業範囲 | 3 環 37 マス（中心を含む）。`CityFounding.WorkRadius` = 3 |
| 城の民は人 | 城は人口数を持たず、人の一覧を持つ。建城で人は消費されない（消耗品ユニットはない） |
| 建城 | 1 人で建てられる（`CityFounding.RequiredFounders` = 1）。城どうしの最小間隔 `CityFounding.MinDistanceBetweenCities` = 5。初期領土は 1 環（`InitialOwnedRadius` = 1）。建てた人はその場で城主になる |
| 王 | 関係ネットワークの職守「王」で、首都に座す（`FXWWorld::GetKingOf` = `XWGovernor::GetMonarch`） |
| 建設予約マス | `FCityRegistry::IsTileReserved`：どこかの城の生産キューにある新築の建物・構築神跡の目標マス。そこには別の建物・神跡を並べられず、改良も建てられず、城の民も耕せない。キューから外せば解放。別に保存せず、キューから毎回計算する（その場での強化はマスを取らない） |
| 住居 | 中心の基本住居 `CityFounding.BaseHousing` = 12、淡水に接すると +`FreshWaterHousingBonus`（6）、海に接すると +`CoastalHousingBonus`（4）。ここまでは建城時に決まる。これに効果骨格の `Housing`（建物：穀物倉庫 4、聖座の穀物塔 8、首都の玉座の間 9 など、構築神跡など）と、領土内の改良の住居（麦畑・漁村・牧場・猟場・果樹園は各 0.5、破壊済みは数えない。`FXWWorld::GetCityImprovementHousing`）が加わる。毎回合計算し直す（`ComputeCityHousing`） |
| 人口増加に要る食料 | `BaseFoodToGrow` + `FoodPerPopStep` ×（人口 − 1）^`FoodGrowthExponent` = 15 + 1.5 ×（人口 − 1）^1.5。城の民は一人あたり毎年 `CityGrowth.FoodPerCitizen` = 4 の食料を消費する。中心の保底は食料 `CityCenterFoodFloor` = 3、生産力 `CityCenterProductionFloor` = 1 |
| 住居による増加倍率 | 住居の残りが 1 なら ×`GrowthAtOneHeadroom`（0.5）。満杯なら停止（`bHardStopAtHousing` = Yes）。さらに民心段階の倍率を掛ける |
| 出生（一年に複数） | 蓄えが足りる分だけ、産める母親の数だけ生まれる（母親は一年に一人まで）。一人生まれるごとに必要食料を差し引き、増えた後の人口で次を計算し直す。まず城内の夫婦（今年すでに産んだ母親は除く）。いなければアダム：その国の生存者が `Adam.StopAtPeople`（10）に達するまで（`FCivilization::bAdamDone`。滅亡後に再建した国は数え直し）、アダムが成人を一人城に産む（出生プールを先に使い、尽きたら男女交互に生成、`Adam.BornMinAge` 18 ～ `BornMaxAge` 24 歳、無信仰、父はアダム、王への信頼 +`Adam.BornTrust` 10・忠誠 +`BornLoyalty` 10）。アダムには一年一人の制限がなく、蓄えだけを見る。どちらもいなければ増えず、食料は残る。一城一年 64 人が上限 |
| 飢餓 | 年の決算で余剰を足した後に蓄え < 0 なら、蓄えを 0 にして一人餓死させる（`FCity::bStarving`）。王は対象外で、王しかいなければ誰も死なない。AI の城はその場で選ぶ：選ぶのは城主（いなければ王）。城主が最も気にかけていない者（`XWBonds::GetCare`）、同じならより恨んでいる者（`GetGrudge`）、さらに同じなら序列の低い者、最後は城の民の並び順。城主自身は最後。子どもも特別扱いしない。ヨグの城は年を止めるイベントになり、プレイヤーが都市パネルで一人を選ぶ（城の命令「餓死」） |
| 文化による国境拡張 | 文化が `Border.CultureBase` 10 + `CultureCoefficient` 6 × n^`CultureExponent` 1.3（n = 文化で取ったマス数）に達すると一マス拡張（`XWBorders::TickBorderGrowth`）。最大 `CultureMaxRadius` = 5 環。一環内の無主マスから点数が最も高いものを選ぶ：見たことのあるマスは認識上の産出 × 産出の重みで採点、見たことのないマス・山・水は 0 点、同点ならマス番号の小さい方。構築神跡が完成するとその城はさらに 2 マス取る（選び方は同じ） |
| 移住（`World/Relocation`） | 毎年、住居が満杯（人口 ≥ 住居）か空いた仕事が足りない城から、移れる成人を選ぶ（王・城主・官でない、神授なし、建物で働いていない、任務中でない）。仕事の割り当てのない者を先に（城の民の順）、次に耕作中の者を新しく来た順に。住居満杯なら移れる者は誰でも、そうでなければ足りない分だけ。一城一年 `Relocation.MaxPerCityPerYear` = 2 まで（仮置き）。行き先は自国で最も近く、まだ受け入れられる城（受け入れ数 = 住居の残りと空いた仕事の残りの小さい方。空いた仕事 = 耕せる空きマス + 建物の空き就業枠 − 城内の手空きの成人 − 向かって来る途中の人。`SearchRadius` = 0 は自国の全城）。実際に歩く：城を出て任務「移住」（`Relocate`）を開き、移動命令で目標の城の隣まで歩き、着いたら入城して任務完了。一年で着かなければ数年かけ、阻まれたら翌年続ける。期限 = 道のり年数 + 2、過ぎると取りやめて人は地図に残る。目標の城が消えたり自国でなくなったら取りやめ。規則 AI は途中の人を動かさない |
| 建城派遣の条件 | 自国にまだ受け入れられる城がある間（`XWRelocation::CivHasRoom`）は建城に人を出さない。人はまず移住し、全城が満杯になってから城主が派遣する（規則 AI `DispatchSettler`。人口 ≥ `AIRules.csv` の `SettleMinPopulation` 12、同時に外にいる建城者は `MaxSettlers` 2 まで） |
| 無主の城 | 文明が滅んでも城は残る（`FCity::bUnclaimed`）。文明に属する人が城の周囲一マスに立つと、城はその文明のものになる（毎回合 `TickOccupation`）。無所属の人だけが立つと無信仰の城になる |
| 無信仰の城 | `FCity::bFaithless`：無主の城に無所属の人が来た場合、または主神が滅んだ文明の城。文明に属する人が隣に立つと、城はその文明のものになり印は消える |
| 無主の城を取る | その文明にまだ首都がなければ首都になる |
| 元の持ち主の記録 | `FCity::FoundingCivilization`（建城時）、`CapturedFrom`（直近に攻略されたときの元の持ち主）。解放に使う |
| ヨグの国の城 | 他国と同じく複数の城を持て、攻略した城も残り、取引で城を受け取れ、他国の城の寝返りや移住も受ける（`FXWWorld::IsPlayerControlled` は「プレイヤーの文明か」だけを答える）。違いは：首都には化身が座し、プレイヤーが直接経営して一度に一項目だけ並べる。他の城は城主が生産を決める。建城に誰を出すかはプレイヤーが命じる（規則 AI は出さない）。城をすべて失っても国は解散しない |
| 士気（個人） | 城の民一人ずつ 0 ～ 100：`Serenity.MoraleBase` 50 + 0.3 ×（自国への帰属意識 − 50）+ 0.2 ×（国の長への忠誠 − 30。王がいれば王、いなければ指導者 `FXWWorld::GetRulerOf`）+ 0.2 ×（本城の城主への忠誠 − 30。王が城主を兼ねるなら一度だけ）+ 0.5 × 喜び − 0.3 ×（悲嘆 + 怒り + 恐怖）− 0.5 × 絶望、結果は 0 ～ 100 に収める（`XWSerenity::GetCitizenMorale`）。帰属意識・忠誠がまだなければ支点として扱う。値は関係ネットワーク（立場・人間関係）にあり、重みは `Params.csv` の Serenity 段 |
| 城の民心 | 城にいて生きている城の民の士気の平均。地図上の人は数えない。誰もいなければ平穏 |
| 5 段階（`MoraleTiers.csv`、境界は仮置き） | 太平 ≥ 65、平穏 ≥ 50、不安 ≥ 35、騒乱 ≥ 20、狂乱 < 20 |
| 段階の効果 | 産出：太平は全産出 ×1.08、不安・騒乱・狂乱は食料以外 ×0.92 / 0.8 / 0.7。人口増加：太平 ×1.08、不安 ×0.85、騒乱 ×0.5、狂乱は停止。帰属意識（毎年、事由 CityMood、寝返りにつながる）：太平 +0.75、不安 −0.25、騒乱 −1、狂乱 −2 |
| 個人の士気と心の守り | 個人の士気も同じ式で、自国の城にいれば本城の城主を、城の外なら自国と王だけを数える。文明のない人は 50。個人の士気の段階で心の守りの係数を取る（太平 1.25、平穏 1、不安 0.9、騒乱 0.6、狂乱 0.5）。外なる神の囁きで改宗するまでの回合数 × 心の守り（最低 1）。布教で他人が加える信仰度は抵抗（心の守りを含む）で割る |
| 設備と珍品の喜び（一本、事由 Amenities） | 毎年、城の民一人ずつに：① 設備：効果骨格の安寧度 `Serenity`（建物・構築神跡など）と天然神跡マスの合計（`ComputeCitySerenity`）を取り分（合計 ÷ ⌈人口 ÷ 2⌉）にして、`Serenity.JoyPerAmenityShare` 10 × 取り分。② 珍品：自国にあるもの（領土内で改良済み、または国庫に一つ以上、`XWSerenity::GetCivilizationLuxuries`）と本人の持ち物の和集合について、一種につき +`Tastes.LuxuryJoyBase` 1、好きな種類はさらに +`LuxuryJoyLike` 2、最愛の種類はさらに +`LuxuryJoyLove` 4、珍品の項は最大 `LuxuryJoyMax` 10。二つを足して一件として記録 |
| 請願 | 民心が不安以下に落ちると、城から一人が請願に出る（上奏の系統） |
| 再設計待ち | 中国語カードのヘッダは `refactor: 重做`、`redo: 未排期`（再設計予定・日程未定）。決定済みで未実装（コードは D8 で着手）：民心が低いと反乱でなく寝返りの閾値が下がる、政体ごとの建城規則の削除、餓死させる人をプレイヤーが選ぶ入口の削除（常に城主が選ぶ） |

## 状態とセーブ

| 項目 | 内容 |
| --- | --- |
| 持つ状態 | 城の登録表 `FCityRegistry`：城ごとの名前、所属文明、中心マス、領土、城の民（人のハンドルの一覧）、生産キュー、蓄え・住居・文化など（`FCity` の各欄）。城主は `FCity` に持たず、関係ネットワークの職守「城主」（`XWGovernor::GetGovernor` / `SetGovernor`） |
| 派生値 | `Housing` は毎回合 `BaseHousing` + 建物などから計算し直す。民心・士気・設備の喜びの源は保存せず、関係ネットワークから毎回計算する。建設予約マスもキューから計算 |
| セーブ欄 | `Cities`（`XWWorldSave.cpp`）。`FCity` の `operator<<` で `Name`、`Civilization`、`bIsCapital`、`bUnclaimed`、`bFaithless`、`CenterTile`、`Founder`、`FoundedTurn`、`OwnedTiles`、`Citizens`、`WorkAssignments`、`FoodStockpile`、`Housing`、`BaseHousing`、`CultureStockpile`、`CultureTilesGained`、`ProductionQueue`、`Projects`、`LastShotTurn`、`CapturedTurn`、`Methods`、`PacifyKind` / `PacifyUntil`、`FoundingCivilization`、`CapturedFrom`、`ShelvedProduction`、`bStarving`、`SiegeStartTurn` / `SiegeAttacker` を書く |
| 移住の記録 | 移住の任務がどの城から出たか：任務の `FromCity`（セーブ版 205。欄は任務の系統 `World/Errands.h`） |
| アダムの打ち止め | `FCivilization::bAdamDone`（文明側のセーブ） |

## 文字表

言語は `zh-Hans` と `ja`（`Content/XW/Text/<言語>/`）。

| ファイル | キー | 使う場所 |
| --- | --- | --- |
| `Enums.csv` | `Enum.ESerenityLevel.*`（Peace / Calm / Uneasy / Turmoil / Frenzy / Default） | `Serenity.cpp` の `GetSerenityLevelName`（民心段階の表示名） |
| `Enums.csv` | `Enum.ECommandVerb.Starve`、`Enum.EWorldEventKind.BorderGrew` | 城の命令「餓死」、出来事「国境の拡大」 |
| `Data.csv` | `ErrandKinds.Relocate.Name`、`PlayerEvents.Starving.Name` / `.Text` | 任務「移住」の名前、飢餓イベント |
| `Data.csv` | `ModifierEffects.Housing.Name`、`ModifierEffects.Serenity.Name`、`ModifierEffects.GrowthFoodPct.Name` | この系統が読む効果の表示名 |
| `UI_City.csv` | `UI.City.*`（見出し・人口と住居・民心ブロック・今年の仕事・食料と人口増加など） | 都市パネル |
| `UI.csv` | `UI.Hud.Alert.Starving`、`UI.Hud.Alert.Starving.Item` | ヘッダの警報行（餓死） |
| `UI_Person.csv` | `UI.Person.MoraleIs` | 人物パネルの個人の士気 |

系統のコード（`Source/XWCore/.../City*`、`Serenity`、`Relocation`）が直接引くのは `Enum.ESerenityLevel.*` だけで、ほかは画面側・データ読み込み側が引く。

## 画面

| 画面 | 関わり |
| --- | --- |
| `DocsJA/ui.md` の「都市パネル（城市面板）」の行 | 見出しの人口 / 住居、民心の段階と値、城庫。「城の民と民心」ページの民心ブロック（5 段階の目盛り、四つの効果、寝返り、去年他の神を信奉した割合、士気の最も低い 3 人）、今年の仕事（耕地・建物内の仕事・任務と移動中・手空きと未成年の 4 組）、食料と人口増加（余剰、あと何年で一人増えるか、今年の出生とうちアダムが産んだ人数）。今年の移入・移出は任務 `Relocate`（今年開かれ、目標または `FromCity` がこの城）から読む |
| `DocsJA/ui.md` の「人物パネル（人物面板）」の行 | 「関係」ページの一行目が個人の士気。移住は「今年何をしているか」に出る |
| `DocsJA/ui.md` の「ヘッダ・警報行（顶栏）」の行 | 警報行の「餓死」 |
| `DocsJA/ui.md` の「地図ラベル層（地图叠加层）」の行 | 地図上の城のバナー |
