# 地図（地图）

<!-- AUTO:BEGIN（scripts/gen_docs_ja.py が生成。手で直さない） -->
| 項目 | 内容 |
| --- | --- |
| ID | `LAND.Tile` |
| 系統 | 世界基盤（`WORLD`） |
| 層 | L1 |
| 実装状況 | 稼働中 |
| 中国語の原本 | `DevDocs/2-Systems/WORLD/地图.md` |

### 依存関係

| 方向 | 系統 ID |
| --- | --- |
| 上流（これが呼ぶ・読む） | — |
| 下流（これを呼ぶ・読む） | — |

### コードの場所

| 単位 | ファイル |
| --- | --- |
| `XWCore: World/WorldMap` | `Source/XWCore/Public/World/WorldMap.h`<br>`Source/XWCore/Private/World/WorldMap.cpp` |
| `XWCore: World/TileTypes` | `Source/XWCore/Public/World/TileTypes.h`<br>`Source/XWCore/Private/World/TileTypes.cpp` |
| `XWCore: World/TilePalette` | `Source/XWCore/Public/World/TilePalette.h`<br>`Source/XWCore/Private/World/TilePalette.cpp` |
| `XWCore: Hex/*` | `Source/XWCore/Public/Hex/HexCoords.h`<br>`Source/XWCore/Public/Hex/HexGrid.h`<br>`Source/XWCore/Public/Hex/HexVertexTopology.h`<br>`Source/XWCore/Private/Hex/HexGrid.cpp`<br>`Source/XWCore/Private/Hex/HexVertexTopology.cpp` |
| `XWCore: Render/HexRaster` | `Source/XWCore/Public/Render/HexRaster.h`<br>`Source/XWCore/Private/Render/HexRaster.cpp` |

### データ表（`Content/XW/Data/`）

なし

### 骨格（共有データ）との関係

なし
<!-- AUTO:END -->

## 概要

世界がどんな姿をしているかを持つ層。六角形のマス（タイル）一つずつに、地形・起伏・地形被覆・河・高度層・資源・改良・神跡がある。
六角グリッドの座標・マス距離・隣・環・頂点と辺の計算（旧「六角グリッド」カード）もここに含む。
マスの産出と通行はこの三層（基礎地形 × 起伏 × 地形被覆）で決まり、高度層と坂が「どこへ歩いて行けるか」を決める。プレイヤーは地図を眺め、マスに乗せた小カードで産出や危険を読む。
地図を書き換えられるのは地図生成・土地経営・災害など限られた系統だけで、ほかは読むだけ（`C0-11`、`C1-12`）。

## 構成要素

### データ構造

| 名前 | 場所 | 内容 |
| --- | --- | --- |
| `FWorldMap` | `World/WorldMap.h` | 世界地図：グリッド `Grid`、マスの配列 `Tiles`、平行配列 `Terraces`（高度層と坂）と `PlateProximity`（板塊境界への近さ）、構築神跡 `ConstructedWonders`（マス → Id）、変更通知 `TileChangedDelegate`、隠し帯の行数 `ArenaRows` |
| `FTile` | `World/TileTypes.h` | 1 マス（12 バイト以下に制限）：`Terrain`、`Elevation`、`Feature`、`RiverEdges`（6 方向の辺に河があるかの下位 6 ビット）、`bHasRoad`、`bImprovementPillaged`（改良が壊れている）、`bArena`（隠し帯）、`bVoid`（深淵）、`Resource`、`Improvement`、`Landmark`。帰属は持たない（帰属の真実は `FCity::OwnedTiles` と `FCityRegistry::GetTileOwner`） |
| `FTileTerrace` | `World/TileTypes.h` | 高度層 `Tier`（水 −1、陸 0 ～ 最高層）、坂の低い側の向き `SlopeDir`、孤台 `bStranded`、陸からの距離 `LandDistance`。`CanStep` で隣へ歩けるか判定 |
| `ETerrainType` | `World/TileTypes.h` | `Grassland` 草原 · `Plains` 平原 · `Desert` 砂漠 · `Tundra` 凍土 · `Snow` 雪原 · `Coast` 近海 · `Ocean` 深海 · `Lake` 湖 |
| `EElevationType` | `World/TileTypes.h` | `Flat` 平地 · `Hills` 丘陵 · `Mountains` 山 |
| `EFeatureType` | `World/TileTypes.h` | `None` · `Forest` 森 · `Rainforest` 熱帯雨林 · `Marsh` 湿原 · `Oasis` オアシス · `Ice` 流氷 · `Floodplains` 河原 · `Reef` 暗礁 · `Volcano` 火山 · `VolcanicSoil` 火山性土壌 · `GeothermalFissure` 地熱の裂け目 |
| `ETileChangeFlags` | `World/TileTypes.h` | 変更の種類のビット：`Terrain`、`Elevation`、`Feature`、`Resource`、`River`、`Improvement`、`Landmark`、`Road`、まとめ `AffectsAdjacency`、`AffectsMovement` |
| `FHexGrid` | `Hex/HexGrid.h` | 幅・高さ、番号 ↔ 座標、東西の折り返し、`GetNeighbor` / `GetNeighbors` / `GetDistance` / `GetRing` / `GetSpiral` |
| `FHexOffset` / `FHexAxial` / `FHexCube`、`EHexDirection` | `Hex/HexCoords.h` | 3 種の座標と 6 方向（東・北東・北西・西・南西・南東。順番は変えない） |
| `FHexVertexTopology` | `Hex/HexVertexTopology.h` | 頂点：各マスが北・南の 2 頂点を持つ（`VertexId = マス × 2 + 0/1`）、`GetAdjacentHexes` |

### 関数

| 関数 | 何をするか |
| --- | --- |
| `FWorldMap::GetTile` / `GetTiles` / `GetTerrace` / `GetPlateProximity` / `HasRiverOnEdge` | 読み取り（const 参照で直接読んでよい） |
| `SetTerrain` / `SetElevation` / `SetFeature` / `SetResource` / `SetImprovement` / `SetImprovementPillaged` / `SetRoad` / `SetLandmark` / `SetRiverOnEdge` / `SetTerrace` / `SetConstructedWonder` / `CopyTileFrom` | 書き込みは必ずこれらを通す。値が変わった時だけ変更通知を出す |
| `OnTileChanged` | 変更の購読（マス番号と変更ビット） |
| `FWorldMapBulkScope` | 一括変更の範囲（RAII）。範囲内は印だけ貯め、一番外側を抜ける時に 1 マス 1 回だけ通知。地図生成や広い地形改造で使う |
| `GetArenaRows` / `GetMainHeight` / `GetMainGrid` / `IsArenaTile` | 南の隠し帯を除いた大地図の範囲 |
| `GetTerrainName` / `GetTerrainId` など | 表示名（文字表から）/ 英字 Id（データ表・JSON で使う） |
| `XWTilePalette::GetTerrainColor` / `GetTileColor` | マスの配色（`XWCore` に 1 部だけ置き、地図生成のデバッグ画像・デバッグパネル・地図レンダラ `XWMapRendererBuild.cpp` が共用。美術の素材ではない） |

## 主なルール

| ルール | 内容 |
| --- | --- |
| 三層構造 | 基礎地形 × 起伏 × 地形被覆が、1 マスの産出と通行を決める |
| 種類と性質 | 種類は列挙（コードがそれで規則を書くため）、産出・移動コストなどの性質はデータ |
| 高度層 | 水は −1 層、陸は 0 ～ 最高層（既定 5）。坂と孤台は地図生成で決まり、開局後は変わらない |
| 歩けるか（`FTileTerrace::CanStep`） | 同じ層は歩ける。1 層差は坂だけ（高い方が坂で、低い側がこちらを向いている）。2 層以上の差は断崖。水同士、水と 0 層の陸（浜）は行き来でき、それより高い岸は断崖 |
| 誰が地図を変えられるか | 書き込みはすべて `FWorldMap` の Set 系（`SetTerrain`・`SetFeature`・`SetImprovement`・`SetImprovementPillaged`・`SetResource`・`SetRoad`・`SetLandmark`・`SetRiverOnEdge`・`SetConstructedWonder`・`CopyTileFrom`）を通す。呼ぶのは次だけ：地図生成（`XWWorldMapBuilder::Build`）、土地経営（`Improving.cpp`：改良の建設と修理、`UnitActions.cpp`：伐採・湿原の干拓で被覆を除く、収穫で資源を除く）、改良を「破壊」状態にする怪物の略奪（`XWImprove::Pillage`）・城破りの後始末（`Captives.cpp`）・災害（被覆も変える：火山性土壌・地熱の裂け目・焼けて更地）、建物のマス占有（`BuildingTiles.cpp` が建物を置くとき元の改良を外し被覆を除く、`Commands.cpp` が新しい建物を生産に入れるとき目標マスの改良を外す）、建城で市中心の被覆を除く（`XWWorldCities.cpp`、火山は除かない）、商人の通ったマスに道を敷く（`TradeRoutes.cpp`）、構築神跡の設置（`Wonders.cpp`）、神戦で倒された外なる神がそのマスに墜ちて天然神跡 `NW.Remains.<名>` になる（`GodWar.cpp`）、終極権能（`Ultimates.cpp`：地形を深海・雪原・草原に変えて改良を外す、被覆を火山性土壌に、「万門帰一」で 2 か所の土地をマスごと入れ替え境界をまたぐ川を切る）。ほかは読むだけ |
| 変更の通知 | Set 系は値が変わったときだけ `OnTileChanged`（マス番号 + `ETileChangeFlags`）を出す。`FWorldMapBulkScope` の中では溜めて、一番外側を出るときにまとめて 1 回。現在の購読者は無い |
| 地形と起伏 | 地形：草原 · 平原 · 砂漠 · 凍土 · 雪原 · 近海 · 深海 · 湖。起伏：平地 · 丘陵 · 山。湖には起伏がない |
| 地形被覆 | 森 · 熱帯雨林 · 湿原 · オアシス · 流氷 · 河原 · 暗礁 · 火山 · 火山性土壌 · 地熱の裂け目。地形の上に重なる |
| 地質 | 火山は山マスに、板塊境界の近くに生まれ、活動・噴火する（災害のカード）。噴火の後に空き地が火山性土壌に、地熱の裂け目が現れることがある。各マスの板塊境界への近さ（0 ～ 255）は地図生成時に保存し、地震が読む（`FWorldMap::GetPlateProximity`）。火山性土壌は火山に接する陸で、農場・鉱山を建てられる。地熱の裂け目は平地 / 丘陵、境界の近くで、取り除けない |
| 資源の置き場 | 流氷・火山・火山性土壌・地熱の裂け目には資源を置かない。ほかは civilopedia の資源ページ「配置」欄どおり：被覆があれば被覆だけを見て、無ければ地形 + 起伏を見る |
| 高低差は別に持つ | 高度層・坂の向き・孤台・陸からの距離は `FWorldMap` の平行配列 `FTileTerrace` に置き、`FTile` には入れない（認知地図は `FTile` を丸ごと複写するので軽く保つ）。描画は `FWorldMap::GetTerrace` を読む |
| 形と方向 | 尖頂（pointy-top）の六角形。6 方向の順番は固定 |
| 座標 | オフセット座標（odd-r、保存用）· 軸座標（隣・環・直線）· 立方座標（マス距離） |
| 折り返し | 東西はつながって筒になり、南北はつながらない。隣・距離は自動で処理 |
| マス距離 | グリッドが出すのは最少歩数のマス距離だけ（高低差は見ない）。規則の「何マス以内」「どれだけ遠い」は空間検索（`BASE.Spatial`）で 4 種の距離から選ぶ（`C0-15`）。地図生成・移動・視界の土台はマス距離を直接使ってよい |
| 環 | 第 N 環は 6N マス、N 環以内は 1 + 3N(N+1) マス |
| 辺と頂点 | 河は辺に掛ける。頂点は各マスが北・南の 2 つを持つ |

### マスの基本産出（`Content/XW/Data/TerrainYields.csv`、1 年あたり）

| 種別 | 食料 | 生産 | 金貨 | 科学 |
| --- | --- | --- | --- | --- |
| 草原 | 16 | | | |
| 平原 | 12 | 4 | | |
| 砂漠 · 雪原 | 0 | | | |
| 凍土 | 8 | | | |
| 近海 · 湖 | 12 | | 4 | |
| 深海 | 8 | | | |
| 森（加算） | | +4 | | |
| 熱帯雨林 · 湿原（加算） | +8 | | | |
| オアシス（加算） | +16 | | +4 | |
| 暗礁（加算） | +8 | +4 | | |
| 地熱の裂け目（加算） | | | | +4 |
| 丘陵（加算） | | +4 | | |
| 河原（砂漠の上のみ加算） | +12 | | | |

火山・火山性土壌には固定の産出が無い。この表を読むのは産出の系統（`World/YieldTypes.cpp`）。

注記：コード一覧にある `Render/HexRaster` は名前空間 `XWHexRaster` の中身が空で、関数は残っていない。

## 状態とセーブ

| 状態 | セーブ |
| --- | --- |
| `FWorldMap`：各マスの地形・起伏・被覆・河（辺）・道・改良の破壊・隠し帯の印・資源・改良・神跡。平行配列の高度層と坂・板塊境界への近さ、構築神跡の表 | 地図生成の結果 `GenResult` の `GenResult.Map` 段（板塊距離の表を含む）。`FTile` は欄ごとに書き、道・破壊・隠し帯・深淵の 4 ビットは 1 バイトに詰める |
| 隠し帯の行数 `ArenaRows` | セーブしない。ロード時にマスの `bArena` から数える |
| グリッドの幅・高さ・折り返し | 地図と一緒に保存（グリッド自体は計算だけで状態を持たない） |

ターン処理は無い（土地経営の任務が完了した時などにその場で変わる）。

## 文字表

| ファイル | キーの接頭辞 | 内容 |
| --- | --- | --- |
| `Enums.csv` | `Enum.ETerrainType.`、`Enum.EElevationType.`、`Enum.EFeatureType.` | 地形・起伏・地形被覆の表示名（`GetTerrainName` などが読む） |
| `UI_Tile.csv` | `UI.Tile.` | タイル小カードの文字（画面側のキー） |

`zh-Hans` と `ja` の両方にある。データ表や JSON では英字 Id（`GetTerrainId` など）を使う。

## 画面

| 画面 | 内容 |
| --- | --- |
| `DocsJA/ui.md` の『タイル小カード（地块）』の行 | マスの横に出る小カード：地形 · 被覆、危険、地形 · 高低 · 河辺、産出、資源、水、改良（壊れていれば明記）、道、帰属 |
| `DocsJA/ui.md` の『レンズ（透镜）』の行 | 地図の着色（地図・改良・信仰・仕事） |
| `DocsJA/ui.md` の『地図ラベル層（地图叠加层）』の行 | 地図上のラベル類 |

地図の描画は尖頂の六角形で並べる（美術カード `ART.MapRenderer`、`ART.MapModels`）。旧美術が平頂で描かれていた件は挂起 Q-002（R 線の模型は尖頂で作り直し済み、残る地面画像は L9a 後にまとめて確認）。
