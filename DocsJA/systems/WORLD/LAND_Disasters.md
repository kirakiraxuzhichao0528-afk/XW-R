# 災害（灾害）

<!-- AUTO:BEGIN（scripts/gen_docs_ja.py が生成。手で直さない） -->
| 項目 | 内容 |
| --- | --- |
| ID | `LAND.Disasters` |
| 系統 | 世界基盤（`WORLD`） |
| 層 | L3 |
| 実装状況 | 稼働中 |
| 中国語の原本 | `DevDocs/2-Systems/WORLD/灾害.md` |

### 依存関係

| 方向 | 系統 ID |
| --- | --- |
| 上流（これが呼ぶ・読む） | — |
| 下流（これを呼ぶ・読む） | — |

### コードの場所

| 単位 | ファイル |
| --- | --- |
| `XWCore: World/Disasters` | `Source/XWCore/Public/World/Disasters.h`<br>`Source/XWCore/Private/World/Disasters.cpp` |

### データ表（`Content/XW/Data/`）

- `Disasters.csv`
- `Params.csv#Disaster`
- `Data.csv#Disasters.*`

### 骨格（共有データ）との関係

| 骨格 | 読み書き |
| --- | --- |
| `BASE.Effects` | 読み書き |
| `BASE.Chronicle` | 書き |
| `BASE.Network` | 書き |
| `YOG.Reason` | 読み書き |
<!-- AUTO:END -->

## 概要

洪水・干ばつ・噴火・地震・火災の 5 種の天災。都市の改良を壊し、建物の級を下げ、凡人を死なせ、そして凶兆として王の正統性を下げる（天人相関：災異は天意の不満）。
過ぎた後に恵みを残すものもある（沃土、火山性土壌、焦土、鉱脈の露出、地熱の裂け目）。
被災した都市の城主は上奏で被害を報告し、救済金や上納の減免を願い出る。プレイヤーは臨世でそれを裁き、平時は堤防・水路・伐採場や穀物倉庫・観測塔で備える。
洪水と干ばつは第一版落地 L7c（2026-10-25）、噴火・地震・火災と大小 2 段階は 2.0 落地 B8b（ユーザー 11-08 決定）。参照は文明 6 嵐の訪れの環境効果（地震は無いので独自設計）。

## 構成要素

### データ構造（`Source/XWCore/Public/World/Disasters.h`）

| 名前 | 種類 | 内容 |
| --- | --- | --- |
| `EDisasterKind` | 列挙 | `Flood` · `Drought` · `Volcano` · `Quake` · `Fire`（疫病は 2026-11-08 削除） |
| `FDisasterDef` | 構造体 | `Disasters.csv` の 1 行：`Chance`、`MinPopulation`、`MinTurns` / `MaxTurns`、`Omen`、`MajorOmen` |
| `FCityDisaster` | 構造体 | 1 都市の状態：`DroughtUntil`、`FertileTiles` / `FertileUntil` / `FertileFood`（沃土）、`LastFlood`、`BurntTiles` / `BurntUntil`（焦土）、`OreUntil`（鉱脈の露出） |
| `FCivDisasterOmens` | 構造体 | 1 国が今年それぞれの災害で凶兆を数えたか（年を記録） |
| `FWorldDisasters` | 構造体 | 世界全体：`Cities`、`Omens`、`ActiveVolcanoes`（マス → 活動を始めたターン） |
| `FDisasterParams` | 構造体 | `Params.csv` の `Disaster` 段 |
| `FDisasterOutlook` | 構造体 | 都市パネル用：起こり得るか、理由（`UI.City.Why.<Reason>`）、可能性が高いか、火山のマス |

### 関数（`namespace XWDisasters`）

| 関数 | 何をするか |
| --- | --- |
| `TickTurn` | 毎ターンの判定：期限切れの終了 → 火山をマス順に振る → 各都市で残り 4 種を 1 回ずつ振る |
| `Strike` | 1 都市を 1 回被災させる（振って当たった時、またはシナリオ・開発コマンドの指定）。条件外・既に干ばつ中なら失敗 |
| `IsEligible` / `Describe` | その都市が遭い得るか / 理由と可能性（都市パネルの読み口。判定は `IsEligible` と同じ） |
| `IsDrought` / `IsVolcanoActive` / `Find` / `FindDef` | 読み取り |
| `IsGuarded` | そのマスが減災の改良に守られているか（`Improvements.csv` の `Mitigation` 列） |
| `KindOfChronicle` | 編年史「天災」の `Count` を種類に戻す（上奏が使う） |

内部で効果骨格の提供者（`FXWModifierProviderRegistrar`）を登録し、都市を読む時に干ばつの減産、沃土・焦土の食料増、鉱脈露出の生産増を返す。

## 主なルール

| ルール | 内容 |
| --- | --- |
| 判定 | ターン ③ 各文明結算の処理（`FXWWorld::OnCivilizationResolution`）の中、「守り切った都市」の後・外なる神の到来の前に `XWDisasters::TickTurn` が走る。洪水・干ばつ・地震・火災は各都市で種類ごとに毎年 1 回振る（条件外・干ばつ中は振らない）。火山は火山ごとに振る：静かな火山は `Disasters.csv` の確率で活動を始め、活動中の火山は `Disaster.VolcanoEruptChance`（0.5）で噴火し、噴火後は静まる。乱数は「災害」の流れ `EXWRandom::Disaster` |
| 確率・凶兆（`Disasters.csv`、仮置き） | 洪水 0.01 · 干ばつ 0.01（1 ～ 2 年続く）· 火山の活動開始 0.03 · 地震 0.02 · 火災 0.03。凶兆は小 −2・大 −5（`Omen` / `MajorOmen`） |
| 大小 2 段階 | 当たったらもう一度振り、`Disaster.MajorChance`（0.2）で大災害。編年史の項目 `Id` に `Major` |
| 被害倍率 | どの種類も都市の `DisasterDamagePct.<種類>` を掛ける（各神の地形特色：ダゴン・クトゥルフの国は洪水、クトゥグアは噴火、イグは火災、ハスターは地震が −50%、`Pathway.HomeDisasterDamagePct`）。改良・建物の破壊確率と死者数にまとめて掛かる |
| 死者 | 凡人だけが死ぬ（王・主人公・怪物を除く）。市民の並びの後ろから死に、死因 `Disaster`、理性は通常どおり戻る。同じ都市で生き残った人の恐怖が `Disaster.TerrorPerDeath`（3）× 死者数増える |
| 建物の被害 | 1 級下がる。1 級の建物は取り壊し（`FDistrictRegistry::Downgrade`）。定員を超えた人は外へ出る。再建は普通の昇級 |
| 洪水 | 領土に川沿いか河原の陸マスがある都市。それらのマスの改良が 50%（大 75%）で「破壊」状態（修理が必要）。備蓄食料は半分に（`Disaster.FloodFoodKeep` 0.5）。大洪水は凡人も死ぬ（`Disaster.FloodDeathsMajor` 2 × 守られていない浸水マスの割合）。その後、浸水マスは耕せば食料 +4・2 年（大 +8・3 年、沃土） |
| 洪水の減災 | 堤防（`Mitigation` 列 `FloodGuard 1`）に守られた浸水マス（堤防自身と隣）は改良が壊れず、大水にも数えない。失う備蓄は「守られていない浸水マスの割合」も掛ける。穀物倉庫・聖座の穀物塔の `FloodFoodLossPct`（−75）でさらに減る。「守られている」= 数マス以内に壊れていない改良がその効果を持ち、その値が守る半径（`IsGuarded`） |
| 干ばつ | 領土の陸マスの半分以上が砂漠・平原で、市中心が川・湖・オアシスに接していない都市。1 ～ 2 年（大は 2 倍）、耕されて食料 1 以上の陸マスの食料 −4（`Disaster.DroughtFood`）。大干ばつは農場・牧場を壊す（水路に守られたものは除く）。後の恵みは無い |
| 干ばつの減災 | 水路（`DroughtGuard 2`）から 2 マス以内の耕作マスは減産しない。減産分に `DroughtFoodLossPct`（聖座の穀物塔 −25）を掛ける。救済額は減った分で見積もる |
| 噴火 | 領土 2 マス以内に火山がある都市。小は火山の周囲 1 マス、大は 2 マスに及ぶ。及んだマスの改良は 80% で破壊、大噴火は及んだマスの建物が 50% で 1 級下がる。市中心が及ぶ範囲 + 1 マス以内の都市で凡人が死ぬ（小 2・大 5、火山監視塔の `VolcanoDeathPct` −50 を掛ける）。及んだ空き地は 30% で火山性土壌に。噴火後に地熱の裂け目判定（10%）。三つの活火山の天然神跡も主マスが火山マスで、同じ規則で活動・噴火する |
| 火山を「先に知る」 | 都市に効果 `VolcanoWarningTurns`（火山監視塔 1）があり、市中心 3 マス以内に活火山があれば、年報の急報 1 行（`YearReport.cpp`、`Report.Volcano`、そのマス付き）と警報行「火山活動」（`Alerts.cpp`、`UI.Hud.Alert.Volcano`）。主人公の全知の範囲内で活動中、かつ監視塔がまだ知らせていない火山も急報 1 行（`Report.VolcanoSeen`）。読むだけで確率は変えない |
| 地震 | 市中心が板塊の境界に近い（`GetPlateProximity` ≥ `Disaster.QuakeMinProximity` 150）都市。予兆なし（地動観測塔は死者を減らすだけ）。改良は 20% で破壊、建物は 10%（大 30%）で 1 級下がり、大地震は都市で最も級の高い 1 棟が必ず下がる（同級ならマス番号の小さい方）。凡人が死ぬ（小 2・大 6、`QuakeDeathPct`：地動観測塔 −50）。その後 3 年、人が働く鉱山 1 つにつき生産 +4（鉱脈の露出）。地熱の裂け目判定 |
| 火災 | 領土に森・熱帯雨林・草原がある都市。1 マスが燃える（都市の領土順に乱数で選ぶ）：森・熱帯雨林は更地になり（生え戻らない）、上の改良は破壊。大火はその年に隣の森林・草原へ広がる。凡人が死ぬ（小 1・大 3）。燃えたマスは 3 年、耕せば食料 +4（焦土） |
| 火災の減災 | 伐採場（`FireSpreadBlock 2`）から 2 マス以内には大火が広がらない。火元から 2 マス以内に伐採場があれば `FireChancePct`（−50）で半分は燃え出さない |
| 地形の変化 | 火山性土壌・地熱の裂け目・焼けて更地は `FWorldMap::SetFeature` で書く（変更通知が出て地図が更新される） |
| 城主の減災 | 規則 AI：洪水・干ばつ・噴火・地震が起こり得る都市では、穀物倉庫の系統・火山監視塔・地動観測塔の生産評価に `MitigationBonus`（`AIRules.csv`、8）を足す。改良を造らせる時も、まだ守られていないマスへの堤防・水路・伐採場に同じ値を足す |
| 王の名指し | 王は勅令「造営」で減災の建物を首都以外の都市の建設計画の先頭に差し込める。減災の改良（堤防・水路・伐採場）も名指しできる（造営の種類「改良」。そのマスが自都市の領土にあり今造れること）。城主は人を出すとき計画で名指しされたマスを先に造る |
| 凶兆 | 自国の都市が被災すると王の正統性が下がる（`XWAuthority::AddLegitimacy`、出所 `Disaster`）。同じ年・同じ種類は 1 回だけ |
| 編年史 | 「天災」`EChronicleKind::Disaster`（当事国が知る）：`Count` 0 洪水 · 1 干ばつ · 2 噴火 · 3 地震 · 4 火災。大は `Id` = `Major`、`Amount` = 見積もった救済金 |
| 上奏（プレイヤーの国） | 上奏が編年史を聞いて動く：被災都市の城主が「災害報」を出す（首都か城主が王なら首席が出す）。首都以外の都市はさらに「伺い」で救済金を願い（裁可すると勅令「都市への拠出」）、額が見積もれなければ上納の減免を願う。自国で序列が最も高い祭司（司祭以上、王を除く）が「異象」を出す。救済の願いは C1 で決めた 12 種の突発の一つ（処理しないと年を終えられない）。災害そのものは突発に数えない |
| 救済の見積もり | 壊れた改良 1 件 = 修理費相当、流された備蓄 1 = 1 金、1 級下がった建物 1 棟 = 60 金（`ReliefBuildingGold`）、死者 1 人 = 10 金（`ReliefDeathGold`）。干ばつは被災マス × 年数 × 8 金（`ReliefDroughtGold`） |
| 他国の王 | ヨグの国と同じく城主が上奏し、規則 AI が裁可する |

注記（データ・注釈とコードの差）：
- `Params.csv` の `QuakeBuildingChanceMajor` の備考は「城壁の系統は必ず 1 級下がる」のままだが、コードは「最も級の高い 1 棟」（城壁は削除済み）。
- `Disasters.h` 冒頭の注釈は数値が 1 ターン 1 季節時代のまま（食料 +1 など）。現行値は上表（×4）。

### 現在のパラメータ（`Params.csv` の `Disaster` 段、主なもの）

| パラメータ | 値 | パラメータ | 値 |
| --- | --- | --- | --- |
| `FloodPillageChance` | 0.5 | `FloodPillageChanceMajor` | 0.75 |
| `FloodFoodKeep` | 0.5 | `FloodDeathsMajor` | 2 |
| `FertileYears` / `FertileFood` | 2 / 4 | `FertileYearsMajor` / `FertileFoodMajor` | 3 / 8 |
| `DroughtFood` | 4 | `MajorChance` | 0.2 |
| `VolcanoEruptChance` | 0.5 | `VolcanoPillageChance` | 0.8 |
| `VolcanoBuildingChance` | 0.5 | `VolcanoDeaths` / `VolcanoDeathsMajor` | 2 / 5 |
| `VolcanicSoilChance` | 0.3 | `GeothermalFissureChance` | 0.1 |
| `QuakeMinProximity` | 150 | `QuakePillageChance` | 0.2 |
| `QuakeBuildingChance` / `QuakeBuildingChanceMajor` | 0.1 / 0.3 | `QuakeDeaths` / `QuakeDeathsMajor` | 2 / 6 |
| `QuakeOreYears` / `QuakeOreProduction` | 3 / 4 | `FireDeaths` / `FireDeathsMajor` | 1 / 3 |
| `BurntYears` / `BurntFood` | 3 / 4 | `FireGuardRadius` | 2 |
| `TerrorPerDeath` | 3 | `ReliefRepairGold` / `ReliefFoodGold` / `ReliefDroughtGold` | 1 / 1 / 8 |
| `ReliefBuildingGold` / `ReliefDeathGold` | 60 / 10 | | |

## 保留中の問題（挂起）

| 番号 | 内容 |
| --- | --- |
| Q-230 | 災害の地図特効：活火山だけ専用のモデルがある（`XWMapRendererRefresh.cpp`）。煙・噴火・焦土・地割れ・火は無い。美術の格上げ時に作る |

## 状態とセーブ

| 状態 | セーブ項目 |
| --- | --- |
| `FXWWorld::Disasters`（`FWorldDisasters`）：都市ごとの干ばつの期限、沃土のマスと上乗せ量と期限、焦土のマスと期限、鉱脈露出の期限、前回の洪水。国ごと・種類ごとの凶兆を数えた年。活火山（マス → 開始ターン） | `Disasters` 段（凶兆は 5 種ぶん）。マップ型は並べ替えて書く |
| 乱数の流れ「災害」 | `RandomStreams` 段の 1 枠 |
| 各マスの板塊境界への近さ | 地図側（`FWorldMap::GetPlateProximity`、地図のカード） |

## 文字表

| ファイル | キーの接頭辞 | 内容 |
| --- | --- | --- |
| `Data.csv` | `Disasters.<Id>.Name` | 災害の名前（洪水・干ばつ・噴火・地震・火災） |
| `Data.csv` | `ModifierEffects.DisasterDamagePct.<種類>.Name`、`ModifierEffects.FloodFoodLossPct.Name` など | 減災・被害倍率の効果名 |
| `UI_City.csv` | `UI.City.BlockDisasters`、`UI.City.Disaster*`、`UI.City.Why.<Reason>` | 都市パネルの災害ブロック、理由（`RiverLand`、`DryLand`、`VolcanoNear`、`NearPlate`、`Flammable`、`TooSmall` など） |
| `UI_Tile.csv` | `UI.Tile.DangerVolcano` | タイルカードの「火山が活動中」 |
| `Game.csv` | `MapLabel.Mark.Flood`、`MapLabel.Mark.Drought` | 地図の小標（洪・旱） |
| `Chronicle.csv` | `ChronicleText.Disaster`、`ChronicleText.Disaster.<0～4>` | 編年史の文（編年史系統が出す） |
| `Core.csv` | `Memo.Disaster.*`、`Memo.ReliefRequest.*`、`Memo.DisasterOmen.*`、`MemorialCauses.Disaster*`、`Report.Volcano`、`Report.VolcanoSeen`、`Rule.Why.DisasterRisk` | 上奏・年報・規則 AI の理由文（それぞれの系統が出す） |
| `UI.csv` | `UI.Hud.Alert.Volcano*` | 警報行 |

`zh-Hans` と `ja` の両方にある。開発コマンド `XW.Disaster <都市番号> <flood | drought | clear>` の出力は英語のログ。

## 画面

| 画面 | 内容 |
| --- | --- |
| `DocsJA/ui.md` の『地図ラベル層（地图叠加层）』の行 | 被災都市のバナー右に小さな丸標：洪（その年か前年に浸水、`FCityDisaster::LastFlood`）· 旱（`IsDrought`）。噴火・地震・火災の小標は未実装 |
| `DocsJA/ui.md` の『都市パネル（城市面板）』の行 | 「城防と災害」ページの災害ブロック：5 枚のカード（起こり得るか、理由、可能性の高低、減災の建物と改良）、活動中の干ばつ・火山、沃土・焦土・鉱脈露出が何年まで、最近 3 件の「天災」。干ばつの残り年数と大小はまだ描いていない |
| `DocsJA/ui.md` の『タイル小カード（地块）』の行 | 危険の行「火山が活動中で噴火する」 |
| `DocsJA/ui.md` の『年報（年报）』と『ヘッダ・警報行（顶栏）』の行 | 火山監視塔の急報、全知で見えた活火山の急報、警報「火山活動」 |
