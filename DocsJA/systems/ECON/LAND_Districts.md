# 建物（建筑）

<!-- AUTO:BEGIN（scripts/gen_docs_ja.py が生成。手で直さない） -->
| 項目 | 内容 |
| --- | --- |
| ID | `LAND.Districts` |
| 系統 | 経済・都市建設（`ECON`） |
| 層 | L3 |
| 実装状況 | 稼働中 |
| 中国語の原本 | `DevDocs/2-Systems/ECON/建筑.md` |

### 依存関係

| 方向 | 系統 ID |
| --- | --- |
| 上流（これが呼ぶ・読む） | — |
| 下流（これを呼ぶ・読む） | — |

### コードの場所

| 単位 | ファイル |
| --- | --- |
| `XWCore: Entity/DistrictTypes` | `Source/XWCore/Public/Entity/DistrictTypes.h`<br>`Source/XWCore/Private/Entity/DistrictTypes.cpp` |
| `XWCore: Entity/BuildingTypes` | `Source/XWCore/Public/Entity/BuildingTypes.h`<br>`Source/XWCore/Private/Entity/BuildingTypes.cpp` |
| `XWCore: Entity/DistrictRegistry` | `Source/XWCore/Public/Entity/DistrictRegistry.h`<br>`Source/XWCore/Private/Entity/DistrictRegistry.cpp` |
| `XWCore: World/BuildingPosts` | `Source/XWCore/Public/World/BuildingPosts.h`<br>`Source/XWCore/Private/World/BuildingPosts.cpp` |
| `XWCore: World/BuildingTiles` | `Source/XWCore/Public/World/BuildingTiles.h`<br>`Source/XWCore/Private/World/BuildingTiles.cpp` |

### データ表（`Content/XW/Data/`）

- `Buildings.csv`
- `HomeBuildSites.csv`
- `Params.csv#District`
- `Params.csv#Posts`
- `Buildings.csv#Effects`

### 骨格（共有データ）との関係

| 骨格 | 読み書き |
| --- | --- |
| `BASE.Network` | 読み書き |
| `BASE.Effects` | 読み書き |
| `BASE.Spatial` | 読み |
| `BASE.Chronicle` | 読み |
| `YOG.Reason` | 書き |
<!-- AUTO:END -->

## 概要

城の中の建物を受け持つ系統。城の一マスに建物が一棟立ち、一つの機能線（祭祀・学問・軍営など）は一つの城で一マスだけを占め、その場で段階を上げる（強化）。「どの城のどのマスにどの建物があるか」の登録と、そのマスに建てられるかの判定を持つ。建物は器であり、持つのは「あるかないか」という事実だけ（`C1-09`）。効果は効果骨格を通して他の系統が読む。あわせて、建物の就業枠で働く人の規則（技能の熟練、熟練者、弟子入り、守備・学者・隠修・朝見・信仰の場・闘技・商業組合などの固有の働き。`World/BuildingPosts`）もこの系統にある。

## 構成要素

| 区分 | 名前 | 役割 |
| --- | --- | --- |
| データ構造 | `FDistrict`（`Entity/DistrictTypes.h`。型名は旧称のままで、意味は「建物マス」） | マス番号 `TileIndex`、所属の城 `City`、今の段階の建物 Id `Building`、中で働く人 `Workers`。`HasBuilding`（同じ線で段階が同じか上なら「ある」）、`GetLine`、`GetLevel` |
| 建物の定義 | `FBuildingDef`（`Entity/BuildingTypes.h`）、`XWBuilding` | 建物表の一行：`Id`、`Line`、`Level`、`MinPop`、`Effects`、`Tags`、`WorkerSlots`、`WorkerYields`、`Craft`、`ProductionCost`、`GoldMaintenance`、`bNoGoldPurchase`、`Placement`、`Only`。`Find` / `GetAll` / `IsKind` / `FindLevel`（線と段階から引く）/ `FindNext`（次の段階） |
| パラメータ | `FDistrictParams` | `Params.csv` の District 段（中心からの距離、改良の価格、城心の金貨など） |
| 建てられない理由 | `EDistrictPlacementResult` | `TooFarFromCenter`、`NotOwnedByCity`、`TileAlreadyHasDistrict`、`CityAlreadyHasThisDistrict`、`TileIsCityCenter`、`TerrainNotAllowed`、`PopulationTooLow`、`TileHasWonder`、`WrongLevel`、`BadPlacement`、`CapitalOnly`、`FiefSeatOnly` など。画面で一条ずつ理由を出せる |
| 登録表 | `FDistrictRegistry`（`Entity/DistrictRegistry`） | `GetDistrictsOf` / `GetDistrictAt` / `FindLine` / `CityHasBuilding` / `CityHasBuildingTag`（タグで問う）、`CanPlaceDistrict` / `PlaceDistrict` / `AddPrebuiltDistrict` / `RemoveDistrict`、`Upgrade` / `Downgrade`、`GetCityGoldMaintenance`、就業枠 `GetSpecialistSlots` / `GetFreeSpecialistSlots` / `AssignSpecialist` / `CanAssignSpecialist`（結果 `EAssignSpecialistResult`）/ `RemoveSpecialist` / `GetSpecialistDistrict` |
| 世界層の建設 | `XWBuildingTiles`（`World/BuildingTiles`）、`FHomeBuildSite` | `GetPalaceId`、`CityHasBuilding`（玉座の間 = 首都かどうか）、`FindLine`、神ごとの地形 `FindHomeSite` / `GetHomeWorkable` / `IsHomeWorkable`、新築判定 `CanBuild`、建設 `Build`（生産の完成・金貨での購入どちらもここを通る） |
| 建物で働く人 | `XWBuildingPosts`（`World/BuildingPosts`）、`FPostsParams` | `GetPostCraft`（その建物で磨く技能）、`GetPostHolders`、`TickTurn`（熟練・隠修）、`TickYear`（朝見・信仰の場・闘技・商業組合）、`Describe`（開発コマンド `XW.Posts`） |
| 建物の効果 | `World/BuildingModifiers`（他系統のコード） | マスごとに今の建物の `Effects` を解釈し、「建物」を出所として効果骨格に渡す |

処理の流れ：

| 時機 | 処理 |
| --- | --- |
| 生産キューに建物を並べたとき | 目標マスが建設予約マスになる（`FCityRegistry::IsTileReserved`） |
| 各文明の決算段階（生産の完成） | `XWBuildingTiles::Build`：新築ならマスの改良を撤去し地形の特徴を消す、強化ならその場で次の段階に差し替え |
| 毎ターン（侍奉の後） | `XWBuildingPosts::TickTurn`：就業者の熟練、弟子、隠修 |
| 毎年（年次決算の最後） | `XWBuildingPosts::TickYear`：朝見、信仰の場、闘技、商業組合 |

## 主なルール

建物は 32 棟・16 線（`Buildings.csv`。玉座の間も一線と数える）。数値はすべて仮置き。

| 線（`Line`） | 段階 1 → 2 → 3 | 限定・配置 |
| --- | --- | --- |
| `Throne` | 玉座の間（`Palace`） | 首都そのもの。マスを取らない |
| `Worship` | 先祖の碑 → 祈りの神殿 → 大神殿 | — |
| `Granary` | 穀物倉庫 → 聖座の穀物塔 | — |
| `Military` | 兵舎 → 騎士団本部 → 銃兵営 | — |
| `Smithing` | 鍛冶屋 → 鍛冶工房 → 蒸気鍛冶所 | — |
| `Learning` | 書庫 → 大図書館 → 印刷所 | — |
| `Leaf` | 葉探しの館 → 召葉の祭壇 → 森の修道院 | — |
| `Trade` | 市場 → 商業組合 → 取引所 | — |
| `Dock` | 造船所 → 蒸気造船所 | `Sea \| Lake` |
| `Arena` | 闘技場 → 大闘技場 | — |
| `Stage` | 吟遊詩人の館 → 大歌劇場 | — |
| `QuakeTower` | 地動観測塔 | — |
| `VolcanoWatch` | 火山監視塔 | `WithinFeature:Volcano` |
| `Embassy` | 大使館 | 首都のみ |
| `SkyTower` | 星見の塔 | 首都のみ |
| `Domain` | 領主の館 | 封地の主城のみ |

| ルール | 内容 |
| --- | --- |
| 一マス一棟 | 一つの線は一つの城で一マスだけ。強化はその場で次の段階に丸ごと差し替える（効果・就業枠・維持費も新しい行のもの）。高い段階があれば低い段階も「ある」とみなす（`FDistrict::HasBuilding`） |
| 玉座の間 | 首都そのもので、マスを取らない。`XWBuildingTiles::CityHasBuilding(Palace)` = 首都かどうか。効果は首都に付き、首都が移れば効果も移る |
| 建物表 | `Buildings.csv`：`Id,Line,Level,MinPop,Effects,WorkerSlots,WorkerYields,Craft,ProductionCost,GoldMaintenance,NoGoldPurchase,Placement,Only,Tags`。一つの線の段階は 1 から連番でなければならない（読み込み時に検査） |
| 新築と強化 | 生産項目「建物」は目標マスを持つ（`MakeBuildingItem`）。マスにその線がなければ新築（段階 1 のみ）、あれば次の段階へ強化 |
| 新築できるマス（`XWBuildingTiles::CanBuild`） | 本城の領土、中心から `District.MaxDistanceFromCenter` = 3 以内、城心でない、他の建物がない、構築神跡でない、この城にまだその線がない。地形は陸地で、山・火山・氷・通れない神跡でない（神ごとの例外は下）。配置条件 `Placement`（`Sea`、`Lake`、`NearBuilding:<線>`、`WithinFeature:<地形の特徴>`（半径 `District.WithinFeatureRadius` = 3）など）、限定 `Only`（`Capital` 首都のみ、`FiefSeat` 封地の主城のみ）、城の人口が `MinPop` 以上（段階 2 は 10、段階 3 は 20）。理由は `EDistrictPlacementResult` に入る |
| 神ごとに建てられる地形（`HomeBuildSites.csv`） | その神を主に信じる国だけ：ダゴン 沿岸と湖、クトゥルフ 外洋、イタクァ 氷と雪原、クトゥグア 火山、イグ 熱帯雨林と湿原、ハスター 山。`Buildings` 列 `All` = 全建物可、`Improvements` 列 = 修められる改良、`KeepFeature` = 建てても地形の特徴を消さない（イグ）、`Workable` = 本城の領土内でそのマスをその神の民に耕作開放（イタクァの氷、クトゥグアの火山、ハスターの山。`XWBuildingTiles::GetHomeWorkable`。仕事の割り当て・「このマスを耕す」・移住の空き仕事の計算がすべて認める）、`Look` = 見た目の種類 |
| 完成 | 新築：マスの改良を撤去、地形の特徴を消す（火山と `KeepFeature` は残す）。強化：その場で差し替え、新しいマスを取らず、工事現場も描かない |
| 建設予約マス | 新築の建物をキューに並べた瞬間に目標マスを押さえる：別の建物・構築神跡を並べられず、改良も建てられず、城の民も耕せない。外せば解放（都市の系統「建設予約マス」） |
| 災害による損壊 | 地震・大規模な噴火で建物が壊れると一段階下がり、段階 1 なら撤去（`FDistrictRegistry::Downgrade`）。就業枠を超えた人は外に出る。再建は通常の強化 |
| 建物の効果 | `Effects` 列（効果骨格の書式）：産出、住居、安寧度、毎年の帰属意識、神性の回復（最高値を取る）、鍛造可、術式研究点、人口増加に要る食料、災害軽減（`FloodFoodLossPct`、`DroughtFoodLossPct`、火山監視塔と地動観測塔の `VolcanoDeathPct` / `QuakeDeathPct` で火山・地震の死者半減）など。対象は城（所在の城）、人（この城から出発する人）、国（この城の国。国のどこか一城にあれば成立し、最高値を取って重ならない。現在、国に効く効果を書いた建物はない）。城心は金貨 `District.CityCenterGold` = 8 を自前で出す |
| 建物で働く | `WorkerSlots` が建物の基本の就業枠で、これにその城のその線の効果 `PostSlots.<線>`（国策「騎士学院設立令」で軍営線 +1）を足したものが入れる人数（`FDistrictRegistry::GetSpecialistSlots`。世界が毎年の配置の前とロード後に `XWBuildingPosts::RefreshPostSlots` で更新し、減ったら枠を超えた人を外す）。`WorkerYields` が一人あたりの産出加算（働いている人数分だけ、枠で頭打ち）。人を建物に入れる入口は耕作と同じ（命令「このマスを耕す」を建物マスに向ける = その建物に入る。自動割り当て `AutoAssignCitizens` は建物の空き枠と空き地を産出の重みで一緒に比べる）。建物マス自体は地形の産出を出さない |
| 働けるマス | 本城の領土、作業範囲 `CityFounding.WorkRadius`（3 環）以内、城心でない、働ける地形（山・水は不可。造船所で水が、`HomeBuildSites.csv` の `Workable` でハスターの山が解放）、構築神跡・建物・建設予約マス・人の要らない改良（堤防・水路）でない。産出はその城の文明に見えている資源で数える |
| 自動配置 | 「産出 × 産出の重み」の合計で採点する貪欲法で、同点はマス番号順。建物の空き就業枠（一人あたり `WorkerYields`）と空き地を同じ候補に並べる。手の空いた人だけに配る（すでに耕している人・建物で働く人は動かさない。未成年と修練中の人は配らない） |
| 市民の配置 | `AutoAssignCitizens` は産出の重み（重み表に、立っている国策の傾向も掛ける）でマスを選ぶ。純食料が `CityGrowth.AssignFoodSurplus`（2）に届くまでは食料だけを見て、届いたら総合点で選ぶ（まず食料が足りること） |
| 維持費 | 建物ごとに `GoldMaintenance`（合計 `GetCityGoldMaintenance`）。金貨が足りなくても建物は壊さない |
| タグ | `CityHasBuildingTag` でタグを問う。造船所の `WaterWork`：水のマスを耕せ、この城から出る商路が水路を通れる。祭祀線の `Serve`：侍奉・神託・布教が読む |
| 解放 | `Tags` 列の `Unlock.<星>`。その星が灯るまで並べることも買うこともできない（`XWProgress::IsUnlocked`）。祈りの神殿は `Unlock.PrayerHall`、聖座の穀物塔・蒸気造船所・大闘技場・大歌劇場は自前の `Unlock.<Id>`、地動観測塔と火山監視塔は `Unlock.StoneWall` |
| 理性の葉の線 | 葉探しの館：出発した人が落葉を掘ると 3 件多く開く（人の効果 `FallenLeafPieces`）。召葉の祭壇：「召葉」を掛けられ（司祭以上がこの建物で働いて主宰）、召葉が 1 年短い（城の効果 `CondenseTurns`）。森の修道院：召葉 1 年短縮、呼んだ各地点で 1 件多く開く（`CondensePieces`） |
| 規則 AI | 城主が生産を決める（生産の系統）。強化は価値 ÷ 費用で選ぶ。新築は失うものが最も少ないマス（そのマスの元の産出を産出の重みで測り最低のもの）。価値 = 自前の産出（産出の重み）+ 住居 × 住居の重み + 線の基礎点（`AIRules.csv` の `LinePriority`）+ 城が不安なら安寧度 × `UnrestSerenityWeight` + 洪水・旱魃・火山・地震が起こりうる城では穀倉線・火山監視塔・地動観測塔に `MitigationBonus`（8） |
| 事実だけを記録 | 登録表は「どの城のどのマスにどの建物、誰が働いているか」だけを記録し、効果は他の系統がこの事実を読んで自分で計算する（`C1-09`） |

建物で働く人（元「建物の就業」カード）：

| ルール | 内容 |
| --- | --- |
| 就業先の技能 | 建物の `Craft` 列がそこで磨く技能（`GetPostCraft`。興味表の技能 Id でなければ読み込みで弾く）：祭祀線 祭祀、学問線 学問、軍営線 教練、鍛冶線 鍛冶、理性の葉線 隠修、商路線 交易、造船線 航海。闘技線・舞台線・大使館は就業枠があっても技能を磨かない |
| 毎ターン（`TickTurn`、侍奉の後） | 就業者の熟練 +1。まだ熟練者になっていない弟子で、師匠も同じ建物で働いているなら +`Posts.ApprenticeRate`（2）。隠修を磨く人は主に信じる神への信仰度 +`HermitFaithPerTurn`（4）、喜び +`HermitJoyPerTurn`（4） |
| 毎年（`TickYear`、年次決算の最後） | 朝見：首都があれば、各城の城主（王でない者）の王への忠誠 +`AudienceLoyalty`（2）、好感 +`AudienceAffection`（2）。信仰の場：先祖の碑（祭祀線段階 1 以上）がある城では城の民全員の自国の主神への信仰度 +`MonumentFaithPerYear`（3） |
| 効果の出所「就業」 | 城を読むとき：学問線の就業者一人ごとに術式研究点「知力 ÷ `ScholarIntelligenceDivisor`（50）」（熟練者は ×`AdeptScale` 1.5）。軍営線に熟練した教官が就業中なら城防による軽減 +`GuardAdeptWallBonus`（5、人数で重ならない）。大図書館のある城では熟練した学者一人ごとに研究点 +`SageAdeptPoints`（1） |
| 籠城 | 城の攻防で守備兵を選ぶとき、軍営線の教練の就業者を優先（`XWCityDefense::GetDefender`） |
| 鍛冶 | 鍛造には鍛冶線に人が必要（`ECraftCheck::NoSmith`。項目を掛けるとき・完成の決算時に確認し、途中で抜けたら戻るまで決算を待つ）。熟練した鍛冶師がいれば、作った装備の主能力 +`Crafting.AdeptSmithBonus`（1、重ならない） |
| 教官 | 出発した城に騎士団本部があり軍営線に熟練した教官がいれば、最初の戦闘の与ダメージ +`Posts.DrillAdeptFirstBattlePct`（10%、重ならない） |
| 闘技（`Posts.ArenaEveryYears` = 2 年に一度） | 闘技場（闘技線）のある城で、城内の非凡者を筋力 + 敏捷で比べ、一位が二位に勝つ。負けた側は勝った側への競争心 +`ArenaRivalry`（10）、勝った側は負けた側への尊敬 +`ArenaRespect`（5） |
| 商業組合 | 毎年、この城に来る外国の商路について、両国が互いに「知り」、相手の本国への好感 +`GuildHallGoodwill`（5、上限 `TradeGoodwillCap` 10。`TradedWithUs`）。熟練した商人が就業中なら、この城から出る商路の金貨 +`TraderAdeptGold`（2、効果 `TradeRouteGold`） |
| 造船所 | 造船所で熟練者になった人は、航海術の星が灯っていなくても海を行ける |
| 項目の短縮 | 祭祀線の熟練者は葉の感応、学問線の熟練者は図面の写し、鍛冶線の熟練者は鍛造を速める：その城の熟練者一人ごとに `ProjectTurnsPerAdept`（1）ターン短縮、最低 `ProjectMinTurns`（1）ターン（規則は生産の系統） |
| 規則 AI（就業） | 一人あたり産出（`WorkerYields`）があれば産出の重みで評価。軍営線の教練枠は城が脅かされている（城心から歩いて 5 歩以内に交戦国の人か魔物）とき最低 `GuardPostValue`（24）、鍛冶線は首都の蔵に理性の葉があるとき最低 `SmithPostValue`（64）、隠修は民心が平穏未満のとき `HermitPostValue`（12）、それ以外は 0（中の人は出て最良の空き地を耕す）。値は `AIRules.csv` |
| 診断 | 開発コマンド `XW.Posts`。長時間シミュレーション（自動対局）で `XW.Sim.PostsProbe 1` で最後に `[XW.Posts]` を建物ごと・合計で出す |
| 保留中 | Q-068：市民の枠・巨作の枠・特質の枠・収納の統一整理（宝の地図・理性の葉・特質をどこに置くか、枠を取るか） |

## 状態とセーブ

| 項目 | 内容 |
| --- | --- |
| 持つ状態 | 建物マスの登録表 `FDistrictRegistry`：マスごとにマス番号、所属の城、今の段階の建物 Id、中で働く人 `Workers`。線と段階は建物表から引く。建物表 `Buildings.csv`、神ごとの地形 `HomeBuildSites.csv` |
| 別に持たないもの | 熟練は関係ネットワークの「人 → 技能」のカウンタ `Proficiency`、師弟は関係「師匠」`Mentor`、就業枠の顔ぶれは建物マスの `Workers` |
| セーブ欄 | `Districts`（`XWWorldSave.cpp`。`FDistrict` の `TileIndex`、`City`、`Building`、`Workers`。SaveStateVersion 182） |

## 文字表

言語は `zh-Hans` と `ja`（`Content/XW/Text/<言語>/`）。

| ファイル | キー | 使う場所 |
| --- | --- | --- |
| `Data.csv` | `Buildings.<Id>.Name` | 建物の表示名（`BuildingTypes.cpp` が `XWData::Text` で読み、言語切替で詰め直す） |
| `Enums.csv` | `Enum.EDistrictPlacementResult.*` | `DistrictTypes.cpp` の `GetPlacementResultName`（建てられない理由） |
| `Data.csv` | `Interests.Craft.<技能>.Name`、`RelationCounters.Proficiency.Name`、`RelationKinds.Mentor.Name`、`PersonaTags.Computed.Adept` | 技能名・熟練・師匠・「〇〇の熟練者」 |
| `UI_City.csv` | `UI.City.BlockBuildings`、`BuildingsHead`、`BuildingsSummary`、`PerWorker`、`Building`、`NextLevel`、`StarLit` / `StarDark` / `StarUnlocks` / `StarClick`、`Unbuilt` / `UnbuiltTitle` / `LockedList`、`Upkeep`、`GroupBuilding`、`SrcBuildingWorkers` | 都市パネルの建物ブロック |
| `UI_Person.csv` | `UI.Person.Adept`、`UI.Person.AdeptTitle`、`UI.Person.Mentor` | 人物パネルの熟練と師匠 |
| `Game.csv` | `Lens.TileReserved`、`Lens.DistrictHere` | 建設予約マス・建物マスの説明 |

## 画面

| 画面 | 関わり |
| --- | --- |
| `DocsJA/ui.md` の「都市パネル（城市面板）」の行 | 「産出と建設」ページの建物ブロック：線ごとに一枠（線名・建物名・効果 `XWModifiers::DescribeEntries`・一人あたり産出・就業 n / 枠・建設の進み・次の段階と人口の可否・次の段階を解放する星の点灯）。枠の下に鍛造・計画・未建設（建設可・解放待ち。ホバーで一覧と維持費）。内訳ブロックは建物ごとの産出（`XWCityYields::Explain`）。パネル内は閲覧のみ |
| `DocsJA/ui.md` の「勅令書（谕令单）」の行 | 新築・強化は臨世の勅令で行う。建てられない理由（`EDistrictPlacementResult`）は勅令書にだけ書く |
| `DocsJA/ui.md` の「星位図（星位图）」の行 | 建物を解放する星（都市パネルからの移動先） |
| `DocsJA/ui.md` の「人物パネル（人物面板）」の行 | 技能ごとの熟練度と師匠を一行で |
| 地図（美術） | 一マスに主体一つ。線と段階で主体を丸ごと替える（強化はその場で模型を替え、工事現場は描かない）。城心は別に描く（内城 + 基壇、首都は玉座の間を加える）。`MapModels.csv` の建物行は線ごと、神ごとの地形は `HomeBuildSites.csv` の `Look` で見た目を替える（`ui.md` の対象外、美術カード「地图模型」） |
