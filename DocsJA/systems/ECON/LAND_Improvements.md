# 土地の経営（地块经营）

<!-- AUTO:BEGIN（scripts/gen_docs_ja.py が生成。手で直さない） -->
| 項目 | 内容 |
| --- | --- |
| ID | `LAND.Improvements` |
| 系統 | 経済・都市建設（`ECON`） |
| 層 | L3 |
| 実装状況 | 稼働中 |
| 中国語の原本 | `DevDocs/2-Systems/ECON/改良.md` |

### 依存関係

| 方向 | 系統 ID |
| --- | --- |
| 上流（これが呼ぶ・読む） | — |
| 下流（これを呼ぶ・読む） | — |

### コードの場所

| 単位 | ファイル |
| --- | --- |
| `XWCore: World/ImprovementTypes` | `Source/XWCore/Public/World/ImprovementTypes.h` |
| `XWCore: World/ImprovementContent` | `Source/XWCore/Private/World/ImprovementContent.cpp` |
| `XWCore: World/Improving` | `Source/XWCore/Public/World/Improving.h`<br>`Source/XWCore/Private/World/Improving.cpp` |
| `XWCore: World/UnitActions` | `Source/XWCore/Public/World/UnitActions.h`<br>`Source/XWCore/Private/World/UnitActions.cpp` |
| `XWCore: World/UnitActionParams` | `Source/XWCore/Public/World/UnitActionParams.h` |
| `XWCore: World/Placement` | `Source/XWCore/Public/World/Placement.h`<br>`Source/XWCore/Private/World/Placement.cpp` |

### データ表（`Content/XW/Data/`）

- `Improvements.csv`
- `ErrandKinds.csv`
- `Params.csv#District`
- `Params.csv#UnitAction`

### 骨格（共有データ）との関係

| 骨格 | 読み書き |
| --- | --- |
| `BASE.Effects` | 読み書き |
| `YOG.Reason` | 読み書き |
| `BASE.Errands` | 読み書き |
| `BASE.Chronicle` | 読み書き |
<!-- AUTO:END -->

## 概要

人をマスに送り、そのマスに手を加える系統。改良（資源に対応させて産出を足す施設）を修める、壊れた改良を修復する、森の伐採・湿原の干拓・資源の収穫を行う。どれも「人がそのマスに立って命じ、任務を開いて、任務が終わったときに結果が出る」という同じ流れで、人がその場を離れれば放棄になる。改良は 9 種で、産出を出す 6 種、災害を軽減する堤防・水路、敵の足を止める見張り砦がある。地図を書き換えられるのは地図生成とこの系統だけ（`C0-11`）。

## 構成要素

| 区分 | 名前 | 役割 |
| --- | --- | --- |
| 改良の定義 | `FImprovementDef`（`World/ImprovementTypes.h`） | 改良表の一行：`Id`、`Yields`、`Housing`、`Effects`（自マスへの加算）、`Tags`、地形条件 `AllowedTerrains` / `AllowedFeatures` / `AllowedElevations` / `TerrainOverrideFeatures`、資源 `bRequiresResource` / `ImprovedResources`、`DamageTakenPct`、`bHaltsEnemies`、災害軽減 `Mitigation`、`bNoWorker`、配置条件 `Placement`。`MatchesTerrain`、`Improves` |
| 改良表の読み出し | `XWImprovements`（`World/ImprovementTypes.h`、実装 `World/ImprovementContent.cpp`） | `GetAll`、`Find`、`FindId`、`IsKind`、`IsAvailableTo`、`FindImprovementForResource`。読み込み時に `FXWUnlockTargetRegistrar` で「改良 Id が `Improvements.csv` にあるか」を星位図に登録 |
| 改良の工事 | `XWImprove`（`World/Improving`）、`EImproveResult` | 判定 `CanBuildAt` / `CheckPlacement` / `CanStart`、開始 `Start` / `StartTileWork`、価格 `GetGoldCost` / `GetRepairCost`、`IsTileBeingWorked`、任務種別 `GetTileWorkKind` / `GetQuickWorkKind` / `IsTileWorkKind`、放棄判定 `TickTileWorks`、破壊 `Pillage`、AI 用 `SuggestImprovement`、外部フック `SetHooks`（`FBuiltHook` 完成直後、`FOutsideCheck` 国境外で建てられるか。`FXWImprovementHooksRegistrar` で登録） |
| マスでの行動 | `XWUnitAction`（`World/UnitActions`）、`EUnitAction`、`EUnitActionResult`、`FUnitActionOutcome`、`FUnitActionParams` | 行動：`ClearWoods`（森の伐採）、`ClearRainforest`（熱帯雨林の伐採）、`DrainMarsh`（湿原の干拓）、`HarvestCopper` / `HarvestStone` / `HarvestFarmBonus`（収穫）。`GetUnlockId`、`IsUnlocked`、`CanDo`（その人が今できるか）、`CanDoAt`（その文明がそのマスでできるか）、`GetAvailable`（足元でできる行動の一覧。パネルと AI が共用）、`Perform`（開始） |
| 配置条件 | `XWPlacement`（`World/Placement`）、`FPlacementCond`、`FPlacementGroups` | `Parse`、`Check`。`A ; B \| C` = A かつ（B または C）。改良表・建物表・構築神跡表の `Placement` 列が共用 |
| マスの状態 | `FTile::Improvement`、`FTile::bImprovementPillaged`（`World/TileTypes.h`） | マス上の改良と破壊済みの印。`GetWorkingImprovement` は破壊済みなら「なし」を返す |

処理の流れ（各文明の決算段階）：

| 順 | 処理 |
| --- | --- |
| 1 | 国庫の決算 |
| 2 | `XWImprove::TickTileWorks`：その場を離れた人の工事を放棄 |
| 3 | 任務の進行 `XWErrands::TickTurn`：完了した任務で改良を完成・修復し、伐採・収穫の産出を渡す（世界の出来事「任務の終了」を受けて処理） |

## 主なルール

改良 9 種（`Improvements.csv`。数値は仮置き。B0 以降は一回合一年 × 4 の尺度）：

| 改良（`Id`） | 産出 | 主な条件 | 解放タグ |
| --- | --- | --- | --- |
| 麦畑（`Farm`） | 食料 8、住居 0.5。川沿いなら自マスに生産力 +4（`TileYield.Production 4 \| River`） | 草原・平原の平地（空地・氾濫原・火山性土壌）、または対応資源 | `Unlock.First` |
| 漁村（`FishingBoats`） | 食料 8、住居 0.5 | 沿岸・湖、資源が必要 | `Unlock.ShallowsSailor` |
| 採掘場（`Mine`。旧採石場を統合） | 生産力 4 | 丘陵、または対応資源（鉱・石など） | `Unlock.Stonebreaker` |
| 牧場・猟場（`Pasture`。旧野営地を統合） | 生産力 4、金貨 4、住居 0.5 | 資源が必要 | `Unlock.BeastTamer` |
| 伐採場（`LumberMill`） | 生産力 4。防火 `FireSpreadBlock 2 ; FireChancePct -50` | 森林 | `Unlock.BeastTamer` |
| 果樹園（`Plantation`） | 金貨 8、住居 0.5 | 資源が必要 | `Unlock.Aqueduct` |
| 堤防（`Levee`） | なし。軽減 `FloodGuard 1` | 平地、川沿い（`River`） | `Unlock.Aqueduct` |
| 水路（`Canal`） | なし。軽減 `DroughtGuard 2` | 平地、川沿いか湖沿い（`River \| Lake`） | `Unlock.Aqueduct` |
| 見張り砦（`Outpost`） | なし。乗っている人の被ダメージ −15%、敵の足止め | 草原・平原・砂漠・ツンドラ・雪原の平地か丘陵の空き地 | `Unlock.TitanWall` |

| ルール | 内容 |
| --- | --- |
| 改良の工事は任務 | 自国領土内のそのマスに立つ人が命じる（`XWImprove::Start`）。確認：建てられるか（`CanBuildAt`）、その人が他の任務中でないか、そのマスを誰かが工事中でないか、そのマスが属する城の城庫（首都は国庫）に金貨が足りるか。`District.ImprovementGold` = 50 を払い（一律の価格、仮置き）、任務 `TileWork` を開く（一年で完成。期限 = 既定の回合数 × `District.TileWorkDeadlineFactor` 2）。その人のこの回合の移動力は尽きる。進み具合は筋力・耐久で決まる（任務骨格の式）。任務完了時にそのマスにまだ建てられれば完成 |
| 修復 | 破壊された改良（改良なしとして扱う）も人を送って直す。同じ種類をもう一度修めるのが修復（`CanBuildAt` が「このマスはこの種類で、壊れている」を認める）。価格も任務も同じで、完了で破壊済みの印が消える。修復費（災害の救済見積もりも読む）= `ImprovementGold` ×（1 + 効果 `RepairCostPct` %）（`XWImprove::GetRepairCost`）。生産キューでは修復しない |
| 離れたら放棄 | 毎回合、任務の進行の前に（`XWImprove::TickTileWorks`）：工事の人がそのマスにいない（立ち去った・入城した・死んだ）か、そのマスにもう建てられない（領土を失った・他人が先に建てた・建物が建った）なら任務は放棄、金貨は戻らない |
| 伐採・干拓・収穫 | 同じ流れ：そのマスに立つ人が命じ（`XWUnitAction::Perform`）、任務 `TileWorkQuick` を開く（費用なし）、移動力は尽きる。完了時にまだできれば（`CanDoAt`：解放済み・自国領土・足元に対象がある）産出を渡し、地形の特徴や資源を取り除く。産出はそのマスの属する城へ：森林は生産力のみ、熱帯雨林は食料と生産力を半分ずつ（`UnitAction.RainforestFoodShare` 0.5）、湿原は食料のみ（`MarshFoodScale` 1）。収穫は資源ごとの産出の種類で分ける（食料は城へ、生産力は建設中の項目へ、その他はその城の城庫、首都は国庫へ）。量 = `UnitAction.ClearBaseYield`（20）に効果 `ClearYield` と所属の城の `ClearYieldPct` を掛ける。城に建設中の項目がなければ生産力は失われる |
| 住居 | 麦畑・漁村・牧場・猟場・果樹園は所属の城に住居 0.5 ずつ（`Housing` 列、破壊済みは数えない） |
| 人の要らない改良（`NoWorker` 列） | 堤防・水路：産出せず、耕せず（`IsTileWorkable` が認める）、そのマスを占有する |
| 災害の軽減（`Mitigation` 列） | 効果骨格の書式でマス範囲の語だけ。数は守るマス数：堤防 `FloodGuard 1` は自マスと隣の浸水マスを守る（洪水で壊れず、大水に数えない）。水路 `DroughtGuard 2` は 2 マス以内の耕作マスで旱魃の減収なし。伐採場 `FireSpreadBlock 2` は 2 マス以内で大火が広がらず、`FireChancePct -50` は 2 マス以内の出火確率半減。破壊済みのものは守らない。災害の系統が読む（`XWDisasters::IsGuarded`） |
| 破壊 | `XWImprove::Pillage`：改良に破壊済みの印を付ける。魔物が人を襲えなかったとき、洪水のときに呼ばれる |
| 見張り砦 | 平地・丘陵の空き地に建て、産出なし。`HaltsEnemies`：敵が砦のマスか隣のマスに入るとその回合の移動が終わる（支配地域に重ねて `FXWZoneOfControlRegistrar` で移動に登録。他国の人は砦の城の文明と交戦中のときだけ、魔物と無文明の人は常に）。`DamageTakenPct`（−15）：乗っている人の被ダメージ −15%（破壊済みは無効） |
| 建てられる場所 | 自国領土内のみ。文明単位の解放（`Tags` 列の `Unlock.<星>`）。資源のあるマスでは改良と資源が対応するかだけを見て、改良自身の地形条件は見ない（見えない資源は無いものとする）。資源専用の種類は資源がなければ不可。神跡マス・構築神跡マス・建物マス・建設予約マスは不可。地形が合わなくても、その神を主に信じる国は `HomeBuildSites.csv` にある地形で可（ダゴン 沿岸と湖で漁村、イタクァ 雪原で採掘場と牧場・猟場、クトゥグア 火山で採掘場、イグ 熱帯雨林で麦畑・果樹園・伐採場、湿原で麦畑・果樹園、ハスター 山で採掘場。建物の系統を参照） |
| 星による追加産出 | 星の効果に書く（`TileYield.* \| Improvement:<改良>`）：麦畑・漁村は食料、採掘場・牧場・猟場は生産力、果樹園は金貨。旧採石場・野営地の分は採掘場・牧場・猟場に統合。人が働いているマスだけ |
| 自マスへの加算 | `Effects` 列（効果骨格の書式）。書けるのは `TileYield.*` だけで、条件はそのマスだけで判断できるもの（地形・地形の特徴・川沿い）に限る。読み込み時に `XWModifiers::CheckTileLocal` で検査し、マスの産出は `XWModifiers::SumTileYields` で読む。現在は麦畑の `TileYield.Production 4 \| River` だけ |
| 加算の条件「改良」 | 効果骨格の条件 `Improvement`（マス）：そのマスに有効なこの種類の改良がある。この系統が効果骨格に登録する |
| 配置条件 | `Placement` 列は `World/Placement`（`XWPlacement::Parse / Check`）。条件 `MinCenter:N`・`MaxCenter:N`・`NearCenter`・`NearBuilding:<建物の線>+…`・`WithinFeature:<地形の特徴>`・`NearResource:<資源>+…`・`NearImprovement:<改良>+…`・`River`・`Lake`・`Sea`・`High`・`Low`・`Wet` |
| 規則 AI | 城主が城ごとに人を送る（`DispatchJobs`：収益の十分なマスを選び、その城の城庫が価格を払えるときだけ）。洪水・旱魃・火災の起こりうる城では、まだ守られていないマスへの堤防・水路・伐採場に `MitigationBonus`（8、仮置き）を加える。破壊された同種の改良も候補（修復）。送られた人は着いたら命じ、工事中はその場を動かない |
| 再設計待ち | 中国語カードのヘッダは `refactor: 重做`、`redo: 未排期`。未実装：採掘場・牧場・猟場を資源と地形の特徴で旧採石場・旧野営地の見た目にする（美術待ち）、蒸気時代の葉「新式農耕」「鉱冶」（B6 待ち）、荘園（古典の改良。Q-112） |

## 状態とセーブ

| 項目 | 内容 |
| --- | --- |
| 持つ状態 | マス上の改良と破壊済みの印（`FTile::Improvement`、`bImprovementPillaged`。地図に保存） |
| 任務 | 改良の工事（新築と修復）は任務種別 `TileWork`（改良の建設）、伐採・干拓・収穫は `TileWorkQuick`（土地の整備）として任務骨格に記録（`ErrandKinds.csv`：どちらも既定 1 回合、能力は筋力・耐久） |
| セーブ欄 | 改良は地図の `FTile`（`Improvement` と、フラグのビット `bImprovementPillaged`）。工事・伐採の任務は `Errands` |

## 文字表

言語は `zh-Hans` と `ja`（`Content/XW/Text/<言語>/`）。

| ファイル | キー | 使う場所 |
| --- | --- | --- |
| `Data.csv` | `Improvements.<Id>.Name` | 改良の表示名（`ImprovementContent.cpp` が `XWData::Text` で読み、言語切替で詰め直す） |
| `Enums.csv` | `Enum.EImproveResult.*` | `Improving.cpp` の `GetImproveResultName`（工事できない理由） |
| `Enums.csv` | `Enum.EUnitAction.*`、`Enum.EUnitActionResult.*` | `UnitActions.cpp` の行動名・できない理由 |
| `Enums.csv` | `Enum.EWorldEventKind.ImprovementPillaged`、`Enum.ECommandVerb.Improve` | 出来事「改良が破壊された」、命令「改良を建てる」 |
| `Data.csv` | `ErrandKinds.TileWork.Name`、`ErrandKinds.TileWorkQuick.Name` | 任務名（改良の建設・土地の整備） |
| `Data.csv` | `UnlockTexts.<行動>.Name` / `.Text`（`ClearWoods` など） | 星位図の解放説明 |
| `Data.csv` | `LedgerReasons.Improve`、`LedgerReasons.Harvest`、`ModifierConditions.Improvement.Name`、`ModifierEffects.RepairCostPct.Name`、`ModifierEffects.ClearYield.Name` | 国庫の出納の事由、効果・条件の表示名 |
| `Game.csv` | `Lens.HasImprovement`、`Lens.Pillaged`、`Lens.ImproveOption`、`Lens.ImproveLocked`、`Lens.DistrictHere`、`Lens.TileReserved`、`MapLabel.Work` | 改良レンズの説明、地図の工事現場ラベル |
| `UI_City.csv` | `UI.City.BlockImprovements`、`Ruined`、`RuinedOne`、`Fixing`、`TileNo` | 都市パネルの改良ブロック |
| `UI_Tile.csv` | `UI.Tile.Improvement`、`UI.Tile.Pillaged` | タイル小カード |
| `UI_Overlay.csv` | `UI.Overlay.Lens.Improve`、`UI.Overlay.Legend.Work` / `WorkTip` | レンズのボタンと凡例 |

## 画面

| 画面 | 関わり |
| --- | --- |
| `DocsJA/ui.md` の「人物パネル（人物面板）」の行 | 建てられる改良・できるマスの行動を並べ、できないものは灰色で理由（他の任務中、このマスは工事中など）。破壊された改良には「修復」 |
| `DocsJA/ui.md` の「レンズ（透镜）」の行 | 改良レンズ：自国の城の各マスに既存の改良名、建てられる種類ごとの産出の変化と価格 |
| `DocsJA/ui.md` の「地図ラベル層（地图叠加层）」の行 | 工事中のマス（任務 `TileWork`。`TileWorkQuick` は描かない）に金色の破線枠と「改良名 · 建設中」。パネルにはまだ進み具合がない |
| `DocsJA/ui.md` の「都市パネル（城市面板）」の行 | 改良ブロック：破壊された数と修復中の数 |
| `DocsJA/ui.md` の「タイル小カード（地块）」の行 | そのマスの改良と破壊済みの表示 |
| 地図（美術） | 改良ごとに three.js の低ポリ模型（`Prim_Imp_<Id>`）。採掘場・牧場・猟場は資源と地形の特徴で旧採石場・旧野営地の姿（`MapModels.csv` の `Improvement+Resource` 行）。破壊済みは種類を問わず `State,Pillaged`（`ui.md` の対象外） |
