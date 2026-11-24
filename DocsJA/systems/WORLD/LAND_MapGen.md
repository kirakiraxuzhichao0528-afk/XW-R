# 地図生成（地图生成）

<!-- AUTO:BEGIN（scripts/gen_docs_ja.py が生成。手で直さない） -->
| 項目 | 内容 |
| --- | --- |
| ID | `LAND.MapGen` |
| 系統 | 世界基盤（`WORLD`） |
| 層 | L4 |
| 実装状況 | 稼働中 |
| 中国語の原本 | `DevDocs/2-Systems/WORLD/地图生成.md` |

### 依存関係

| 方向 | 系統 ID |
| --- | --- |
| 上流（これが呼ぶ・読む） | — |
| 下流（これを呼ぶ・読む） | — |

### コードの場所

| 単位 | ファイル |
| --- | --- |
| `XWCore: MapGen/*` | `Source/XWCore/Public/MapGen/MapGenBatchStats.h`<br>`Source/XWCore/Public/MapGen/MapGenContext.h`<br>`Source/XWCore/Public/MapGen/MapGenDebugImage.h`<br>`Source/XWCore/Public/MapGen/MapGenNoise.h`<br>`Source/XWCore/Public/MapGen/MapGenParamTable.h`<br>`Source/XWCore/Public/MapGen/MapGenPass.h`<br>`Source/XWCore/Public/MapGen/MapGenTypes.h`<br>`Source/XWCore/Public/MapGen/MapGenerator.h`<br>`Source/XWCore/Public/MapGen/SemanticTags.h`<br>`Source/XWCore/Public/MapGen/WorldMapBuilder.h`<br>`Source/XWCore/Private/MapGen/MapGenBatchStats.cpp`<br>`Source/XWCore/Private/MapGen/MapGenContext.cpp`<br>`Source/XWCore/Private/MapGen/MapGenDebugImage.cpp`<br>`Source/XWCore/Private/MapGen/MapGenParamTable.cpp`<br>`Source/XWCore/Private/MapGen/MapGenerator.cpp`<br>`Source/XWCore/Private/MapGen/SemanticTags.cpp`<br>`Source/XWCore/Private/MapGen/WorldMapBuilder.cpp` |
| `XWCore: MapGen/Passes/*` | `Source/XWCore/Public/MapGen/Passes/BiomePass.h`<br>`Source/XWCore/Public/MapGen/Passes/ClimatePasses.h`<br>`Source/XWCore/Public/MapGen/Passes/GeologyPass.h`<br>`Source/XWCore/Public/MapGen/Passes/HeightFieldPass.h`<br>`Source/XWCore/Public/MapGen/Passes/HydrologyPass.h`<br>`Source/XWCore/Public/MapGen/Passes/PlateTectonicsPass.h`<br>`Source/XWCore/Public/MapGen/Passes/TerracePass.h`<br>`Source/XWCore/Public/MapGen/Passes/TreeRootPass.h`<br>`Source/XWCore/Public/MapGen/Passes/WorldContentPasses.h`<br>`Source/XWCore/Private/MapGen/Passes/BiomePass.cpp`<br>`Source/XWCore/Private/MapGen/Passes/ClimatePasses.cpp`<br>`Source/XWCore/Private/MapGen/Passes/GeologyPass.cpp`<br>`Source/XWCore/Private/MapGen/Passes/HeightFieldPass.cpp`<br>`Source/XWCore/Private/MapGen/Passes/HydrologyPass.cpp`<br>`Source/XWCore/Private/MapGen/Passes/PlateTectonicsPass.cpp`<br>`Source/XWCore/Private/MapGen/Passes/TerracePass.cpp`<br>`Source/XWCore/Private/MapGen/Passes/TreeRootPass.cpp`<br>`Source/XWCore/Private/MapGen/Passes/WorldContentPasses.cpp` |

### データ表（`Content/XW/Data/`）

- `MapGenParams.csv`

### 骨格（共有データ）との関係

なし
<!-- AUTO:END -->

## 概要

開局時に一度だけ動き、世界の地形を作る。板塊 → 高さ場 → 気候 → 地形帯（バイオーム）→ 水系 → 地質 → 高度層と坂 → 樹根 → 内容（資源・神跡・出生点）と、工程（Pass）を順に重ねていく。
同じ種なら同じ地図になる（`C0-04`）。地図は六角形のマス（`C0-11`）で、高度層と坂による高低差を持つ（`C1-12`）。
プレイヤーは開局ウィザードの「地図」ページで陸の比率・山の多さ・種などを調整し、3D プレビューを見てから首都の位置を選ぶ。世界の中央には理性の樹の根が立つ台地が、南の見えない帯には神跡戦の戦場が作られる。

## 構成要素

### データ構造

| 名前 | 場所 | 内容 |
| --- | --- | --- |
| `FMapGenParams` | `MapGen/MapGenTypes.h` | 生成パラメータすべて（C++ の既定値。開局ウィザードで変えられる） |
| `FMapGenContext` | `MapGen/MapGenContext.h` | 工程の間で受け渡す作業データ（高さ・温度・降水・地形帯・河・高度層・大盆地 `HexBasin` など） |
| `IMapGenPass` | `MapGen/MapGenPass.h` | 工程の共通インターフェース：`GetName`、`GetPassIndex`（乱数の流れの番号）、`Execute` |
| `FMapGenerator` | `MapGen/MapGenerator.h` | 工程の並びを持ち、`Generate`（全部）/ `RunUpTo`（途中まで、デバッグ表示用）を実行 |
| `FWorldGenResult` | `MapGen/WorldMapBuilder.h` | 生成結果：`Map`（`FWorldMap`）、`StartPositions`、`LandmarkTiles`、`Landmarks`、`TreeRootTiles`、`TreeCenterTile`、`SemanticTags`、`ContinentIds`、`ContinentSizes`、`ExpectedCivilizationCount` |
| `FWorldGenValidation` | `MapGen/WorldMapBuilder.h` | 開局制約の確認結果（`Validate`：出生点が足りるか / `ValidateForNewGame`：地図ができていて人が立てる陸があるか） |
| `FSemanticTagTable` / `FSemanticRule` | `MapGen/SemanticTags.h` | 「場所」を意味の名前で引くための標識（物語が座標ではなく場所を参照する） |
| `XWMapGenParamTable` | `MapGen/MapGenParamTable.h` | ウィザード・デバッグ画面に出すパラメータのグループと範囲、統計の要約 |
| `FMapGenBatchStats` | `MapGen/MapGenBatchStats.h` | 一括統計（下の開発コマンド） |
| `XWMapGenDebugImage` | `MapGen/MapGenDebugImage.h` | 各工程のデバッグ画像（BMP） |

### 工程の順番（`FMapGenerator` のコンストラクタ）

| 順 | 工程クラス | 内容 |
| --- | --- | --- |
| 1 | `FPlateTectonicsPass` | 板塊と境界（衝突・沈み込み） |
| 2 | `FHeightFieldPass` | 高さ場 |
| 3 ～ 5 | `FTemperaturePass` / `FWindPass` / `FRainfallPass` | 気温、風、降水（雨陰・大陸性） |
| 6 | `FDownsampleToHexPass` | 連続場を六角マスに落とし、起伏（丘陵・山・大平原）を決める |
| 7 | `FBiomePass` | 地形帯：温度 × 降水表で地形、森・熱帯雨林・湿原の地形被覆 |
| 8 | `FHydrologyPass` | 河（マスの辺に掛ける）・湖 |
| 9 | `FGeologyPass` | 火山・火山性土壌・地熱の裂け目、各マスの板塊境界への近さ |
| 10 | `FTerracePass` | 高度層、坂、坂の補充、孤台、低地の台地、河谷 |
| 11 | `FTreeRootPass` | 樹根の台地 |
| 12 | `FContinentLabelPass` | 大陸番号 |
| 13 | `FResourcePass` | 資源 |
| 14 | `FLandmarkPass` | 天然神跡と、神跡に配る A 級構築術式 |
| 15 | `FContentGuaranteePass` | 資源の最低数の保証 |
| 16 | `FStartPositionPass` | 出生点 |
| 17 | `FSemanticTagPass` | 意味標識 |

その後 `XWWorldMapBuilder::Build` が結果を `FWorldMap` に書き写す（`FWorldMapBulkScope` で一括、河は `SetRiverOnEdge` 経由）。この時に南の隠し帯も付け足す。

## 主なルール

| ルール | 内容 |
| --- | --- |
| 樹根（2.0 落地 B2-3、B2-4） | `FTreeRootPass`（高度層と坂の後）：地図のちょうど中央のマス（水なら `TreeRootSearchRadius` 6 マス以内で一番近い陸）と周囲 `TreeRootRadius`（1）周、計 7 マスを、陸・平地・地形被覆なし・河なしにする。高度層は全図の最高層 + `TreeRootLift`（2）。四方は 2 層以上の断崖で歩いて登れず、飛べる者（天使以上）だけが上がれる。資源・神跡・出生点はここを避ける。`TreeRootTiles` と中心 `TreeCenterTile`（理性の樹の投影の中心、セーブに入る）を記録し、地図上の理性の樹は中心に立つ |
| 板塊境界への近さ | 地質工程が板塊の境界から各マスの近さ 0 ～ 255 を出し、地図を作るときに書き込む（`FWorldMap::SetPlateProximity`、マスと並ぶ表、セーブに入る）。災害の地震判定が読む |
| 隠し帯（2.0 落地 B8c / B2-7） | 地図を作った後（`XWWorldMapBuilder::Build`）、南に `ArenaBandRows`（16）行を足す。全部深淵（`bArena` + `bVoid`）で、中央の 1 列に平原・平地の戦場をいくつか掘る（半径 `ArenaRadius` 3、大地図とも互いとも `ArenaGap` 8 マス離す：射程・視界・戦闘区域より遠い）。マス番号は変わらない（末尾の行に足す）。ロード時は下から数えて帯の行数を出す（`FWorldMap::GetArenaRows`）。出生・落葉・巣・都市の候補地はここを避ける |
| 海と陸（2.0 落地 B2-1） | 陸は約半分（`TargetLandRatio` 0.50、ユーザー 11-07）。海面は固定値ではなく、高さの分布からこの比率になるよう逆算する（10 枚の 80 × 52 で平均 50.0%）。レンダラ `AXWMapRenderer` が開局時に自分の同名の既定値を生成パラメータに写すので、両方とも 0.50 |
| 大きさ | 既定 80 × 52（L9c、ユーザー 2026-10-30 決定、168 × 108 から縮小）。開局で固定。無人の長時間シミュレーション `XW.Sim.Run` も同じ大きさ |
| 再現性 | 同じ種なら同じ地図 |
| 開局制約 | 生成後に確認し、失敗なら理由を出す（例：`WorldGen.TooFewStarts`）。本番の開局（`ValidateForNewGame`）は出生点を見ず、地図ができていることと人が立てる陸があることだけを見る |
| 温帯の荒漠と大陸性 | 温度 × 降水表で温和帯の最も乾いた枠は荒漠。降水は海（近海・深海。湖は除く）からのマス距離で割り引き、`ContinentalityRange`（10）マスで `ContinentalityStrength`（0.15）に達する |
| 気温と降水 | 気温 = 緯度 − 標高 + 二層のノイズ（`TempNoiseAmp`、`TempDetailAmp`）。降水は風向と雨陰にノイズ（`RainNoiseAmp`）を掛け、乾燥帯を砕く層も足す。分類前に斑のゆらぎ（`BandJitterTemp` / `BandJitterRain`、約 `BandPatchTiles` マスで 1 塊）を入れ、帯の境で地形が小さく混ざる |
| 起伏 | 丘陵・山の総量は陸に対する比率（`HillLandRatio` 28%、`MountainLandRatio` 10%）。山 = 尾根（板塊衝突 + 高さ + 尾根ノイズ、`MountainRidgeShare` 60%）+ 高地の山塊 + 平原の孤峰（`MountainLoneShare` 15%：低地に `LonePeakSpacing` マス離して 1 ～ 3 マスの小山を置き、周りを丘陵で囲む）。6 隣のうち `MountainBlobNeighbors` 個以上が山なら丘陵にする（塊の防止）。丘陵は「丘陵度」（高さ順位・隣との落差順位・斑ノイズ）で総量まで補う。低周波ノイズで大平原（`BasinLandShare` 25%）を囲み、そこには山を置かず丘陵度 × `BasinHillFactor` |
| 低地の台地 | 高度層を分けて平滑化した後、低い層（0 ～ 1）・大平原の外・河なし・周囲が全部陸の平地に、`MesaSpacing`（8）マス離して `MesaPerLand`（0.008）× 陸マス数か所、3 ～ `MesaMaxTiles`（7）マスを 1 層持ち上げる（メサ、孤丘）。坂の処理は通常どおりで登れる |
| 地形被覆の撒き方 | 地形は温度 × 降水表で決める。森・熱帯雨林・湿原は同じ気候群の中で比率に応じて塊で撒き、平原にも森が生える。湿原が先（平地の草原から塊で選び、陸の 5%）、熱帯雨林が次（陸の 8%、炎熱帯の湿潤な草原・平原を優先、足りなければ温暖帯から補う） |
| 高度層の分け方 | `FTerracePass`：各マスの高さを周囲 `TerraceBlurRadius`（1）マスの陸と平均してから層に量子化（最高層 `TerraceMaxTiers` 5、高さ曲線 `TerraceHeightExponent` 0.65）。その後 `TerraceSmoothPasses`（2）回、多数決の平滑化（6 隣のうち 4 以上が別の層ならそちらへ）。隣り合う歩ける陸は最大 `TerraceMaxStep`（1）層差で、高い方を削る |
| 坂は「張り出し」だけ | 坂マスは高い層にあり、低い側が外を向く：正面と前方左右の 3 マスが 1 層低く、背後 3 マスは同じ層で坂でない。坂の足元はマス番号のハッシュで選び（`TerraceSlopeChance`、既定は全部。河のあるマスは除く）、合う高い隣から 1 つだけ選ぶ。`TerraceSlopeSpacing`（2）マス以内に別の層とつなぐ坂があれば置かない |
| 坂の補充 | 同じ陸の上で行き来できない台地には、1 層差の縁に坂を補う（形は同じく張り出しのみ）。3 段階で緩める（両側に河なし・間隔を守る → 河を許す → 間隔を無視）。それでもつながらなければその場で整形：境の高いマスの周りを「前 3 マスが 1 層低く、後 3 マスが同層」に局所的に変えて坂を置く（各マス最大 1 層、地形被覆は変えず、河と坂には触れない） |
| 孤台と大きな不通区域 | 補充後もつながらず、その陸で一番大きな部分でもなく、孤台上限（`TerraceStrandedMaxSize` 7）以下の台地は山扱い（行けない。出生点・人の配置・都市の候補地から外す）。上限を超えるものは別の土地として扱い、島と同じく住める |
| 河谷 | `TerraceRiverValley`（1）：河辺の高い 1 マスで、河の向こうの隣がすべて低い場合、その中で最も高い層まで削る（1 回だけ、上流へは伝えない） |
| 出生点 | その陸の「歩いて行き来できる本体」に入らない候補マスは、出生の点数 × `StartScoreSeparatePieceFactor`（0.3）。除外ではなく、出られない高地をなるべく避けるだけ |
| 内容の保証（L9c） | 神跡の後に `FContentGuaranteePass`（乱数の流れ 16）：珍品・戦略・加算資源で数が `GuaranteeLuxuryMin` 2 / `GuaranteeStrategicMin` 2 / `GuaranteeBonusMin` 3 か所に満たない種類は、まず条件に合う空きマスに補い、まだ足りなければ陸の空きマスをその資源の第一の配置条件に作り変えて補う（水上は変えない）。ログ `[XW.MapGen] Content guarantee` に何をどれだけ補ったか |
| 資源の配置 | 類ごとの密度（`WorldContentPasses.cpp` の `ClassDensity`、`EResourceClass::Num` の長さ）。理性の葉は地図に置かない。**1 行書き漏らしてもコンパイルエラーにならず、黙って置かれないだけ** |
| 神跡の配置 | `FLandmarkPass`：毎回全部置く（陸が足りない小さな地図では陸 `LandmarkLandPerWonder` 30 マスにつき 1 か所に減らす）。「どこに置くか」の条件で塊ごとに置き、間隔 `LandmarkMinDistance` 4、十分大きな大陸には最低 1 つ。条件に合う場所が無い陸上の神跡はその場で地形・起伏・被覆を作り変える（湖なら内陸に小湖を掘る。近海・深海は変えない）。それでも置けなければ `[XW.MapGen] Landmark not placed`。最後に中立の構築術式プールの A 級構築術式を混ぜ、各神跡に 1 本（啓示類は 2 本）配る。配られなかった分は学院の研究プールに残る |
| 一括統計 | 開発コマンド `XW.MapGen.Batch [枚数=50] [幅=80] [高さ=52] [最初の種=1] [old] [novalley]`：何十枚も作って海陸・地形帯・起伏・水系・内容と「地形の混ざり具合」を報告。`old` は新しいパラメータを切って旧方式に近づける比較用。最初の 1 枚のデバッグ画像を `Saved/XW/MapGenBatch/` に書く |
| 地図ログ | `[XW.MapGen] Terraces and ramps` の 1 行：層の縁のマス、適格位置、ランダムな坂 / 補充 / その場整形、本体とつながらない台地（孤台 / 大きな区域） |

注記（カードとコードの差）：AUTO 表とカードの `data` にある `MapGenParams.csv` は `Content/XW/Data/` には無く、`Content/XW/Text/<言語>/MapGenParams.csv`（パラメータ名・グループ名・デバッグ表示名の文字表）である。生成パラメータそのものは `FMapGenParams` の C++ 既定値で持ち、開局ウィザードで変える。

## 保留中の問題（挂起）

| 番号 | 内容 |
| --- | --- |
| Q-172 | `FMapGenerator` の `DebugImageDirectory`（`SetDebugImageDirectory` / `GetDebugImageDirectory`）を誰も呼ばず、`MapGenerator.cpp` のデバッグ画像を出す分岐に入らない（デバッグ画像は今はコンソールコマンドが `DumpAll` を直接呼ぶ）。削除する（対応待ち） |
| Q-143 | 陸を半分に増やしてから砂漠が多い：80 × 52 の 10 枚で砂漠が全マスの 19.3%（陸の約 4 割）、氷が陸の 15.4%。海から遠いマスの降水を大陸性で割り引く（`ContinentalityStrength` 0.15）ため、陸が大きくつながると内陸が乾く。調整するなら大陸性か温帯の最も乾いた段（見た目の問題として後でまとめて見る） |

## 状態とセーブ

| 状態 | 内容 | セーブ |
| --- | --- | --- |
| 生成パラメータ | `FMapGenParams`（C++ 既定値 + 開局ウィザードの調整） | セーブしない。地図の種から作る世界の種（地図の種 ^ `0x5EED5EED`）は `RandomStreams` 段に入る |
| 生成結果 | `FXWWorld` の `GenResult`（`FWorldGenResult`） | `GenResult.Map`、`GenResult.StartPositions`、`GenResult.LandmarkTiles`、`GenResult.Landmarks`、`GenResult.TreeRoot`、`GenResult.SemanticTags`、`GenResult.ContinentIds`、`GenResult.ContinentSizes`、`GenResult.ExpectedCivilizationCount` の各段 |
| 作業データ | `FMapGenContext` | 開局後は使わない。セーブしない |

ターン処理は無い（開局時だけ動く）。

## 文字表

| ファイル | キーの接頭辞 | 内容 |
| --- | --- | --- |
| `MapGenParams.csv` | `MapGenDebug.` | パラメータ名、グループ名（`MapGenDebug.Group*`）、デバッグ表示の名前（`MapGenDebug.View*`） |
| `Core.csv` | `WorldGen.` | 生成の統計（`WorldGen.Stats`、`WorldGen.StatsGuarantee`）、開局制約のエラー（`WorldGen.TooFewStarts`） |
| `UI_NewGame.csv` | `UI.NewGame.`、`UI.Capital.` | 開局ウィザードの地図ページ（陸の比率・山地・種・再生成など）と首都選び（画面側のキー） |
| `Menu.csv` | `NewGameWizard.`、`MapGenPage.` | 開局ウィザードの旧ページ（画面側のキー） |

`zh-Hans` と `ja` の両方にある。`[XW.MapGen]` のログは英語。

## 画面

| 画面 | 内容 |
| --- | --- |
| `DocsJA/ui.md` の『開局ウィザード（开局向导）』の行 | 地図生成ページ（陸の比率・山の多さ・種・詳細パラメータ）と 3D プレビュー |
| `DocsJA/ui.md` の『首都選び（选首都）』の行 | 生成した地図の上で首都の候補地を選ぶ |

デバッグ用に、各工程を色分けしたデバッグ画像（`XWMapGenDebugImage`）とパラメータ表（`XWMapGenParamTable`）がある。地図の見た目は地図レンダラ（美術カード `ART.MapRenderer`）。
