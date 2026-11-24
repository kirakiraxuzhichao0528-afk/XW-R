# 産出（产出）

<!-- AUTO:BEGIN（scripts/gen_docs_ja.py が生成。手で直さない） -->
| 項目 | 内容 |
| --- | --- |
| ID | `LAND.Yields` |
| 系統 | 経済・都市建設（`ECON`） |
| 層 | L3 |
| 実装状況 | 稼働中 |
| 中国語の原本 | `DevDocs/2-Systems/ECON/产出.md` |

### 依存関係

| 方向 | 系統 ID |
| --- | --- |
| 上流（これが呼ぶ・読む） | — |
| 下流（これを呼ぶ・読む） | — |

### コードの場所

| 単位 | ファイル |
| --- | --- |
| `XWCore: World/YieldTypes` | `Source/XWCore/Public/World/YieldTypes.h`<br>`Source/XWCore/Private/World/YieldTypes.cpp` |
| `XWCore: World/CityYields` | `Source/XWCore/Public/World/CityYields.h`<br>`Source/XWCore/Private/World/CityYields.cpp` |
| `XWCore: World/Revenue` | `Source/XWCore/Public/World/Revenue.h`<br>`Source/XWCore/Private/World/Revenue.cpp` |

### データ表（`Content/XW/Data/`）

- `Params.csv#Revenue`
- `TerrainYields.csv`

### 骨格（共有データ）との関係

| 骨格 | 読み書き |
| --- | --- |
| `YOG.Reason` | 読み書き |
| `BASE.Network` | 読み書き |
| `BASE.Chronicle` | 読み書き |
| `BASE.Effects` | 読み |
<!-- AUTO:END -->

## 概要

世界のどこで毎年どれだけの食料・生産力・金貨・科学・文化・神性が生まれるかを計算する系統。マス（地块）の産出を地形・起伏・地貌・資源・改良から積み上げ、都市の産出は「耕されているマス＋城の中心＋建物と建物で働く人＋効果骨格の加算」に百分率・金貨換算・民心・抵抗を順に掛けて求める。市民をどのマス・どの建物に配置するかもここで決める。

プレイヤーには都市パネルの産出バーと内訳として見え、建設（生産力）、人口増加（食料）、星位図（科学）、領土拡張（文化）、城庫・国庫（金貨・神性）の入口になる。お金が人・城・国庫の間をどう動くか（上納・俸禄・横領など）は同じ `World/Revenue` のコードだが、規則は財政（`LAND.Finance`）のカードにまとめてある。

## 構成要素

| 要素 | 場所 | 役割 |
| --- | --- | --- |
| `EYieldType` | `YieldTypes.h` | 産出 6 種：`Food` · `Production` · `Gold` · `Science` · `Culture` · `Divinity`。理性は産出ではない（人が生まれつき持つ池） |
| `FYields` | `YieldTypes.h` | 6 軸の固定長配列 `Values`。`Get` / `Set` / `Add`、`+=`・`*`、`ToString`、セーブ用 `operator<<` |
| `GetYieldName` / `GetYieldId` | `YieldTypes.cpp` | 表示名（文字表 `Enum.EYieldType.*`）と英語 Id |
| `FYieldTable` | `YieldTypes.h` / `.cpp` | 地形 `TerrainYields`・地貌 `FeatureYields`・起伏 `ElevationYields`・氾濫原の追加 `FloodplainYields`。`TerrainYields.csv` から読む（`GetPlaceholder`、データ表登録 `TerrainYields`） |
| `FYieldTable::ComputeTileYields(Tile, Viewer)` | `YieldTypes.cpp` | 1 マス単体の産出。`Viewer` の文明が見えない資源は無いものとして扱う |
| `FYieldTable::ComputeTileYields(Map, TileIndex, Viewer)` | `YieldTypes.cpp` | 隣接する神跡の影響込み。地図を持つ呼び出し側はこちらを使う |
| `XWCityYields::ComputeCityYields(City, …)` | `CityYields.cpp` | 都市中心（保底つき）＋耕されているマスの合計。耕作の割り当ては人のハンドル順に足す |
| `XWCityYields::ComputeCityYields(World, City)` | `World/XWWorldCities.cpp` | 都市の年産出の正本。上の合計に城の中心の金貨、建物、就業者、マスへの加算、百分率、金貨換算、民心、抵抗を順に適用。文明全体は `ComputeCivilizationYields` |
| `XWCityYields::Explain` ＋ `FCityYieldSource` | `XWWorldCities.cpp`（`ComputeCityYields` の隣）/ `CityYields.h` | 読み取り専用。産出を出所別に分解（`Kind`：`Tiles` · `Center` · `Building` · `Specialist` · `TileBonus` · 効果の出所種類 · `Other` · `GoldScale` · `Morale` · `Resist`）。合計は正本と一致し、順序は両方同時に直す |
| `XWCityYields::AutoAssignCitizens` / `ReassignCitizensNow` | `CityYields.cpp` / `XWWorldCities.cpp` | 手の空いた市民をマスと建物の空き就業枠に貪欲法で配置（規則は建物のページ「働けるマス」「自動配置」） |
| `XWCityYields::UnassignCitizen` | `CityYields.cpp` | 市民 1 人をマスから外す |
| `XWCityYields::CheckWorkTile` | `CityYields.cpp` | 「このマスを耕す」が可能か。不可なら理由（文字表 `Work.*`） |
| `XWCityYields::IsTileWorkable(Tile, bCityWorksWater)` | `CityYields.cpp` | 山・働けない神跡・人の要らない改良は不可。水域は造船所（`WaterWork` タグの建物）がある都市だけ可 |
| `XWRevenue::*`・`FWorldRevenue` | `Revenue.h` / `.cpp` | 上納・俸禄・留保・横領・年次会計。中身は財政（`LAND.Finance`）のページを参照 |

### 処理の流れ（毎年）

| 時機 | 処理 |
| --- | --- |
| 各文明の決算の最初 | 首都になったばかりの都市の城庫を国庫に合併 → 市民配置 → 都市産出を計算 → 金貨・神性を各都市の庫へ |
| 各文明の決算 | 建物と人の維持費の後、都市ごとに `XWRevenue::SettleCity`（俸禄・上納など。財政のページ） |
| 年末 | `XWRevenue::TickTurn`（減免の残り年数を減らす） |
| 年頭（上奏の前） | `XWRevenue::TickYear`（年次会計の繰り越しと「年次会計」の通知） |

## 主なルール

| 規則 | 内容 |
| --- | --- |
| 6 軸 | 食料・生産力・金貨・科学・文化・神性。信仰の産出は 2026-11-08 に神性へ 1:1 で統合（人の神への信仰度は関係ネットワーク側の別物） |
| マスの産出 | 地形＋地貌＋起伏（＋氾濫原は下の地形ごとの追加）＋資源＋改良。資源は見えている文明だけに数え、合う改良が乗ると資源分をもう一度足す。改良は自分の `Effects`（「このマスだけ」の加算、例：川沿いの農場 +1 生産力）も足す。合計は各軸 0 未満にならない |
| マスの基本値 | 地形・地貌・起伏・氾濫原の数値は `TerrainYields.csv`（行の種類 `Terrain` / `Feature` / `Elevation` / `Floodplain`） |
| 神跡のマス | 働ける神跡は神跡表の産出が地形・地貌・資源の代わりになる。働けない神跡は 0。地図ありの計算では、隣接する神跡ごとに 1 回だけ `AdjacentYields` を足し、骨田型（`DoubleAdjacentTerrain`）は地形産出をもう 1 回足す |
| 都市中心 | 常に数え、市民を使わない。食料は `CityGrowth.CityCenterFoodFloor`（3）、生産力は `CityGrowth.CityCenterProductionFloor`（1）を下回らない |
| 都市の産出（加算の順） | 耕されているマスと都市中心 → 城の中心の金貨 `District.CityCenterGold`（8）→ 建物（効果骨格の都市向け `Yield.*`。玉座の間は首都に付く）→ 建物で働く人（建物表 `WorkerYields` を 1 人ずつ、就業枠まで）と効果 `SpecialistYield.*` → 人が働くマスへの効果 `TileYield.*`。建物のマス自体は地形産出を出さない |
| 修正の順 | 加算が全部終わってから ① 百分率 `YieldPct.<産出>`（同じ産出の百分率を合計して 1 回だけ (1 + 合計 / 100) を掛け、0 未満にしない。`XWModifiers::GetYieldPercents`）→ ② 金貨だけ × `Revenue.GoldYieldScale`（2.52）→ ③ 民心の段階の倍率（全産出 × `AllYieldMultiplier`、食料以外はさらに × `NonFoodMultiplier`。`SerenityParams.bEffectsEnabled` のときだけ）→ ④ 抵抗：全産出 ×（1 − `Loyalty.ResistYieldPenalty`（0.5）× 抵抗者の割合） |
| 働けるマス・自動配置 | 規則は建物（`LAND.Districts`）のページ（中国語カードでも建物カードにある） |
| 産出の重み | `AIRules.csv` の `YieldWeight`：食料 2 · 生産力 1.5 · 金貨 0.8 · 科学 1 · 文化 1 · 神性 1.2。立っている国策の傾向も掛ける。城主の生産選択・文化による領土拡張のマス選びも同じ重み |
| 「このマスで働く」 | 個人指令。その城の人本人か王が下したものだけ受け付ける（他の人が下すと `NotYourCity`。規則による配置・入れ替えは本人が下す）。マスを指すとそこを耕す（建物で働いていた人は出てくる。そのマスに人がいれば入れ替え、`XWCityYields::CheckWorkTile`）。建物のマスを指すと空き枠があればそこで働く（元の耕地は手放す） |
| 都市の入金 | 金貨・神性はその都市の城庫へ（首都は国庫）。神性はアザトースから直接来て、どの神からも引かない。食料・生産力は都市の中だけ、科学・文化は星位図へ |
| 保留中 | Q-182：市民の賃金を城庫から払う（今は無から生まれる）。Q-183：個人の神性を凝聚・贈り物に使える。Q-184：道中の損耗。Q-185：王室私庫から出す密諭の秘匿度 +10 |

## 状態とセーブ

産出そのものは毎回計算し、セーブしない。カードが持つ状態は財政と共有している。

| 状態 | 場所 | セーブ |
| --- | --- | --- |
| 残高と流水（人・城・国庫） | 持ち分の帳簿 `XWHoldings`（持ち主 `FHolder::OfPerson` · `OfCity` · `Treasury`） | 帳簿のほうでセーブ |
| 都市ごとの年次会計 | `FWorldRevenue::Cities`（`FCityRevenue`：今年と去年の納付すべき額・納付額・留保・横領・横領した人、城庫が連続で赤字の年数、最後の都市への拠出の年、救済・大赦の期限、封地の上乗せ徴収） | `FXWWorld::Revenue`（セーブ版 147 から。201 で `FiefSkim` · `FiefSkimmer` · `LastFiefSkim` · `LastFiefSkimmer`、`AmnestyUntil` を追加） |
| 減俸・発覚した横領 | `FWorldRevenue::DockedUntil`（減俸がいつまで）・`Exposed`（追徴できる金貨） | 同上 |
| 俸禄未払い・減免 | 関係ネットワークのカウント `Arrears`（人 → 都市）・`Remission`（都市 → 文明、残り年数） | 関係ネットワークのセーブ |
| 市民の配置 | `FCity::WorkAssignments`（都市の状態） | 都市のセーブ |

## 文字表

`zh-Hans` と `ja` の両方に同じキーがある。

| ファイル | キー | 用途 |
| --- | --- | --- |
| `Enums.csv` | `Enum.EYieldType.*`（`Food` … `Divinity`、`Default`） | 産出の名前（`GetYieldName`） |
| `Core.csv` | `Yield.None` | `FYields::ToString` で全部 0 のとき |
| `Core.csv` | `Work.*`（`NoCity` · `NoTile` · `Center` · `OutOfRange` · `NotOwned` · `Unworkable` · `Wonder` · `District` · `Reserved`） | `CheckWorkTile` の不可理由 |
| `Core.csv` | `Command.NotYourCity` | 「このマスで働く」をその城の人・王以外が下したときの拒否文（`Commands.cpp`） |
| `Data.csv` | `LedgerReasons.*` | `World/Revenue` が書く流水の事由名（`Tax` · `Graft` · `Salary` · `Wage` など。一覧は財政のページ）。画面側（トップバー、年報）が読む |
| `UI_City.csv` | `UI.City.Src.*` · `UI.City.YieldUse.*` | 画面側のコードが `Explain` の `Kind` ごとに引く内訳の見出しと、産出ごとの用途の一文 |

## 画面

| 画面 | 参照 | この系統から出すもの |
| --- | --- | --- |
| 都市パネル | `DocsJA/ui.md` の「都市パネル（城市面板）」の行 | 「産出と建設」ページの産出バー（6 軸）と内訳（`XWCityYields::Explain`）。城庫（首都は国庫）の読み |
| ヘッダ・警報行 | `DocsJA/ui.md` の「ヘッダ・警報行（顶栏）」の行 | 国庫・王室私庫の金貨と神性、前年の事由別流水 |
| タイル小カード | `DocsJA/ui.md` の「タイル小カード（地块）」の行 | マスの産出（アイコンと数） |
| 産出アイコン層 | `DocsJA/ui.md` の「資源マーカー層・産出アイコン層」の行 | 産出アイコン層（2026-11-07 から既定でオフ、開発コマンド `XW.TileIcons`） |
