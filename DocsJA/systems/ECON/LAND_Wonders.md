# 構築神跡（构筑神迹）

<!-- AUTO:BEGIN（scripts/gen_docs_ja.py が生成。手で直さない） -->
| 項目 | 内容 |
| --- | --- |
| ID | `LAND.Wonders` |
| 系統 | 経済・都市建設（`ECON`） |
| 層 | L3 |
| 実装状況 | 稼働中 |
| 中国語の原本 | `DevDocs/2-Systems/ECON/构筑神迹.md` |

### 依存関係

| 方向 | 系統 ID |
| --- | --- |
| 上流（これが呼ぶ・読む） | `YOG.Faith` |
| 下流（これを呼ぶ・読む） | — |

### コードの場所

| 単位 | ファイル |
| --- | --- |
| `XWCore: World/Wonders` | `Source/XWCore/Public/World/Wonders.h`<br>`Source/XWCore/Private/World/Wonders.cpp` |

### データ表（`Content/XW/Data/`）

- `Wonders.csv`
- `Params.csv#Wonder`

### 骨格（共有データ）との関係

| 骨格 | 読み書き |
| --- | --- |
| `BASE.Chronicle` | 書き |
| `BASE.Effects` | 書き |
| `BASE.Spatial` | 読み |
| `YOG.Reason` | 書き |
<!-- AUTO:END -->

## 概要

プレイヤーや各国が都市の領土に建てる人工の神跡（構築神跡）の置き場所・建設・完成後の効果を受け持つ系統。地図上の天然神跡（探索地点）とは別物。7 柱の神それぞれに 3 座、計 21 座があり、主神がその途径である文明だけが建てられ、星位図の星を灯すと解放される。世界に 1 座しか建たないため他国との建設競争になり、完成すると都市の領土が一回り広がり、効果骨格を通じて都市・全国・自国の人に効果を配る。また、主教が天使へ昇格する場所でもあり、天使 1 人に 1 座が結び付く。

## 構成要素

| 区分 | 名前 | 役割 |
| --- | --- | --- |
| 構造体 | `FWonderDef` | 1 座の定義：`Id`・`DisplayName`・`Pathway`・`ProductionCost`・`SiteRange`・`Terrains`／`Features`／`Elevations`・`Placement`（`FPlacementGroups`）・`Effects`（`FModifierEntry` の配列）・`PlacementText` |
| 列挙 | `EWonderResult` | 置けない理由：`UnknownWonder`・`InvalidCity`・`WrongPathway`・`NotUnlocked`・`AlreadyBuilt`・`AlreadyQueued`・`TooFarFromCenter`・`NotOwnedByCity`・`TileOccupied`・`TerrainNotAllowed` |
| パラメータ | `FWonderParams` | `Params.csv` の `Wonder` 段（`LostRaceGoldShare`） |
| 読み込み | `LoadWonders`（`FXWDataTableRegistrar`）/ `FXWTextRefreshRegistrar` | `Wonders.csv` を読み、名前と配置説明を文字表から取る。言語切替で詰め直す |
| 参照 | `XWWonder::GetAll` / `Find` / `GetResultName` / `GetOwnerCity` | 定義の取得、結果の表示名、その神跡を持つ都市 |
| 配置 | `XWWonder::CanPlace` / `FindPlaceableTile` | 指定マスに置けるか／置けるマスを探す（内部で `MatchesSite` が地形・地貌・起伏と `XWPlacement::Check` を判定） |
| 建設 | `XWWonder::CanEnqueue` / `Enqueue` / `OnProductionFinished` / `BuildNow` | 生産予約への登録と、完成時の処理 |
| 完成処理 | `Complete` / `Compensate`（`Wonders.cpp` 内） | マスへの記録、年代記、他都市の同じ神跡の撤去と補償、領土拡張 |
| 効果 | `ProvideWonders`（`FXWModifierProviderRegistrar`） | 効果骨格の提供元として、建った神跡の効果を都市・文明・人・マスへ配る（出所の種類 `Wonder`） |
| 登録 | `FXWUnlockTargetRegistrar`（`EUnlockType::Wonder`）/ `FXWProductionNameRegistrar`（`EProductionItemType::Wonder`） | 星位図の解放対象の検査、生産項目の表示名 |

## 主なルール

| ルール | 内容 |
| --- | --- |
| 内容表 | `Wonders.csv` 1 行 1 座（21 座、7 柱 × 3 座）。列：`Pathway`・`ProductionCost`（仮値：遠古 180、古典 300、蒸気 450）・`SiteRange`（現在すべて `Hex3`、3 環）・`Terrains`／`Features`／`Elevations`（空＝制限なし）・`Placement`（`XWPlacement` の書式）・`Effects`（効果骨格の書式。`| >Civ` は自国の全都市へ） |
| 誰が建てられるか | 主神がその途径の文明（`FCivilization::Pathway`、違えば `WrongPathway`）。その神跡を解放する星を自国が灯していること（`NotUnlocked`）。世界でまだ誰も建てていないこと |
| 星による解放 | 遠古・古典の各 7 座は星位図の星に掛かっている。蒸気の 7 座はまだ星がなく誰も建てられない（保留課題 Q-154） |
| 置き場所 | 都市中心から `SiteRange` 以内（空間骨格 `XWSpatial`）、自都市の領土内。都市中心・建物のマス・改良・天然神跡・他の構築神跡・水・山・孤立した台地には置けない。地形・地貌・起伏の条件と位置条件を満たすこと |
| 建設 | 生産予約の一種（マスを指定）。予約済みのものは金貨で買える。投入する生産力に 1 ＋ 効果 `WonderProductionPct` ÷ 100 を掛ける。予約時のマスの重複は `FCityRegistry::IsTileReserved` で確認 |
| 建設競争 | 1 座が完成すると、他都市で建設中の同じ神跡を予約から外す。投入済み生産力の `Wonder.LostRaceGoldShare`（0.5）を金貨にしてその都市の蔵へ、残りは予約の次の項目へ（次がなければ全額金貨） |
| 領土拡張 | 完成すると都市の領土が外側へ一回り広がる。既存の領土に接する無主のマスをすべて取る（マス番号順）。他国・他都市のマスは取らない |
| 隣接ボーナス | 完成時、隣接するマスの区域の隣接ボーナスを再計算する（出所 `Wonder`） |
| 効果の配り方 | 都市・マスの効果は神跡のある都市へ（`>Civ` 付きは自国の全都市へ）、文明の効果は全国へ、人の効果は自国の人へ。教義による効果は 2026-11-08 に教義ごと削除 |
| 戦い方 | 神が授ける「戦い方」は術式設計の参考にすぎず、神跡は戦い方に合わせない |
| 天使との結び付き | 主教は、自国の途径の構築神跡で天使が結び付いていない 1 座がある都市で天使に昇格し、その 1 座が彼に結び付く（`FPerson::BoundWonder`）。天使が死ぬか位階を落とすと空く。ルール AI は、構築神跡だけが足りない主教がいる都市で城主に先に建てさせる |
| 作り直し予定 | カードの `refactor` は「重做」（日程未定）。2.0 では各神 3 座の効果をその神の好むもの・戦い方に合わせ、名前を西洋ファンタジー風に付け直す予定。雲上の都市（マチュ・ピチュ）の旧「区域の隣接ボーナス +25%」の代わりの効果は未定（中国語原本「新设计（待落地）」、未実装） |

### 21 座（現在のデータ）

効果の数値は仮値。「本都市」は神跡のある都市、「全都市」は自国の全都市、「自国の人」は自国の人物。名前は ja 文字表の現在の表示名（括弧内は中国語名）。

| Id | 神 | 時代 | 名前 | 位置（`Wonders.csv`） | 効果（`Effects`） |
| --- | --- | --- | --- | --- | --- |
| `IshtarGate` | ヨグ＝ソトース | 遠古 | イシュタル門（迎宾之门） | 都市中心に隣接 | 本都市 科学 +8・文化 +4、自国の人 移動力 +1 |
| `GreatLibrary` | ヨグ＝ソトース | 古典 | アレクサンドリア図書館（群星书库） | 平地、学問系の建物の隣 | 本都市 科学 +12・術式研究ポイント +8 |
| `BigBen` | ヨグ＝ソトース | 蒸気 | ビッグ・ベン（时之钟塔） | 川沿い、商路系の建物の隣 | 本都市 金貨 +32 |
| `GreatBath` | ダゴン | 遠古 | 大浴場（潮汐浴池） | 氾濫原 | 本都市 住宅 +3・安寧度 +1、氾濫原マス 神性 +4 |
| `GreatLighthouse` | ダゴン | 古典 | アレクサンドリアの大灯台（深渊灯塔） | 近海、造船所の隣 | 本都市 金貨 +16・交易路の容量 +1 |
| `StatueOfLiberty` | ダゴン | 蒸気 | 自由の女神像（海父巨像） | 近海、造船所の隣 | 全都市 帰属意識 毎年 +2、自国の人 王への忠誠の目標 +10 |
| `Etemenanki` | クトゥグア | 遠古 | エテメナンキ（烽火高台） | 氾濫原か湿地 | 本都市の湿地マス・氾濫原マス それぞれ生産力 +4・科学 +4 |
| `TerracottaArmy` | クトゥグア | 古典 | 兵馬俑（焰卫陶兵） | 軍営系の建物の隣（地形は不問） | 自国の人 最初の戦闘で与えるダメージ +10%、本都市 生産力 +8 |
| `RuhrValley` | クトゥグア | 蒸気 | ルール工業地帯（熔炉之谷） | 川沿い、鍛冶系の建物の隣 | 本都市 生産力 +20%、採掘場マス 生産力 +4 |
| `HangingGardens` | イグ | 遠古 | 空中庭園（蛇藤花园） | 川沿い | 本都市 住宅 +2、全都市 成長に要る食料 −10% |
| `ChichenItza` | イグ | 古典 | チチェン・イッツァ（羽蛇神殿） | 制限なし | 本都市の熱帯雨林マス 文化 +8・生産力 +4 |
| `PanamaCanal` | イグ | 蒸気 | パナマ運河（蛇行运河） | 平地、海か湖に面する | 本都市 金貨 +32・交易路の容量 +1・交易路の収入 +20% |
| `Pyramids` | クトゥルフ | 遠古 | ピラミッド（沉眠石冢） | 砂漠（氾濫原を含む）、丘陵でない | 本都市 文化 +8・生産力 +4・安寧度 +1 |
| `MausoleumHalicarnassus` | クトゥルフ | 古典 | マウソロス霊廟（梦者陵寝） | 造船所の隣 | 本都市の海岸マス 科学 +4・神性 +4・文化 +4 |
| `Hermitage` | クトゥルフ | 蒸気 | エルミタージュ美術館（沉城藏珍馆） | 川沿い | 本都市 文化 +24、全都市 文化 +10% |
| `TempleOfArtemis` | イタクァ | 遠古 | アルテミス神殿（风语神庙） | 牧場・猟場の隣 | 本都市 食料 +12・住宅 +2、牧場・猟場マス 金貨 +4 |
| `MachuPicchu` | イタクァ | 古典 | マチュ・ピチュ（云巅之城） | 高所 | 本都市 金貨 +16 |
| `GoldenGateBridge` | イタクァ | 蒸気 | ゴールデン・ゲート・ブリッジ（跨峡风桥） | 平地、海に面する | 本都市 安寧度 +3・交易路の収入 +20%、自国の人 移動力 +1 |
| `OracleOfDelphi` | ハスター | 遠古 | デルフォイの神託所（低语神谕所） | 丘陵 | 本都市 文化 +4・神性 +12 |
| `Colosseum` | ハスター | 古典 | コロッセウム（黄衣斗技场） | 平地、都市中心に隣接 | 本都市 文化 +8・安寧度 +1、全都市 安寧度 +1 |
| `BolshoiTheatre` | ハスター | 蒸気 | ボリショイ劇場（卡尔克萨大剧院） | 平地、都市中心に隣接 | 本都市 文化 +24、全都市 帰属意識 毎年 +1 |

途径との対応：ヨグ＝ソトース `Path.Yog`、ダゴン `Path.Deep`、クトゥグア `Path.Ember`、イグ `Path.Scale`、クトゥルフ `Path.Slumber`、イタクァ `Path.Wind`、ハスター `Path.Yellow`。

## 状態とセーブ

| 状態 | 置き場所 | セーブ |
| --- | --- | --- |
| 21 座の内容表 | `Wonders.csv` → `XWWonder::GetAll()` | セーブしない（起動時に読む） |
| 建った神跡 | `FWorldMap::ConstructedWonders`（`TMap<int32, FName>`、マス番号 → 神跡 Id、`SetConstructedWonder` で書く） | 地図と一緒にセーブ（セーブ版 126 で Id を変更） |
| 天使が結び付いた神跡 | `FPerson::BoundWonder` | 人物と一緒にセーブ（セーブ版 127 で追加） |
| 建設中 | 都市の生産予約（`EProductionItemType::Wonder`、マス指定） | 都市側でセーブ |

## 文字表

| ファイル（`Content/XW/Text/<zh-Hans｜ja>/`） | キー | 用途 |
| --- | --- | --- |
| `Data.csv` | `Wonders.<Id>.Name`・`Wonders.<Id>.Placement`（21 座 × 2 件） | 名前と配置条件の一文 |
| `Enums.csv` | `Enum.EWonderResult.*`（12 件） | 置けない理由 |
| `Core.csv` | `Wonder.Lost`・`Wonder.Failed` | 建設競争で負けた・完成しなかったときのログ文 |
| `Chronicle.csv` | `ChronicleText.WonderBuilt` | 年代記「構築神跡の完成」（年代記の系統が書式を持つ） |
| `Data.csv` | `ModifierEffects.WonderProductionPct.Name` | 効果名「構築神跡への生産力」（効果骨格側） |

文字表と現データのずれ（未修正）：

| 項目 | 内容 |
| --- | --- |
| ja の名前 | ja の `Wonders.<Id>.Name` は原型の実在名（イシュタル門など）のままで、中国語側で付け直した名前（迎宾之门など）に対応する訳になっていない |
| 配置の一文 | `TerracottaArmy` と `ChichenItza` の `Placement` 文は zh・ja とも旧条件（平地の草原か平原／熱帯雨林）のまま。データではすでに外されている |

## 画面

| 画面 | 関係 |
| --- | --- |
| `DocsJA/ui.md` の「都市パネル（城市面板）」の行 | 産出の出所に神跡などのボーナスを出す。旧パネル（6e）では本途径の 3 座と建てられない理由、建った神跡の効果と結び付いた天使を出していたが、現行パネルでの扱いは未確認 |
| `DocsJA/ui.md` の「人物パネル（人物面板）」の行 | 天使が結び付いた神跡 |
| `DocsJA/ui.md` の「星位図（星位图）」の行 | 神跡を解放する星 |
| `DocsJA/ui.md` の「年代記（编年史）」の行 | 構築神跡の完成記録 |
| 地図上の模型 | 美術：時代と信仰の題材で 1 座ごとに専用の大型模型。作り直し時に合わせて作る予定 |
