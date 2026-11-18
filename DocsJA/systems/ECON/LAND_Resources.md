# 資源（资源）

<!-- AUTO:BEGIN（scripts/gen_docs_ja.py が生成。手で直さない） -->
| 項目 | 内容 |
| --- | --- |
| ID | `LAND.Resources` |
| 系統 | 経済・都市建設（`ECON`） |
| 層 | L1 |
| 実装状況 | 稼働中 |
| 中国語の原本 | `DevDocs/2-Systems/ECON/资源.md` |

### 依存関係

| 方向 | 系統 ID |
| --- | --- |
| 上流（これが呼ぶ・読む） | — |
| 下流（これを呼ぶ・読む） | — |

### コードの場所

| 単位 | ファイル |
| --- | --- |
| `XWCore: World/ResourceTypes` | `Source/XWCore/Public/World/ResourceTypes.h` |
| `XWCore: World/ResourceContent` | `Source/XWCore/Private/World/ResourceContent.cpp` |

### データ表（`Content/XW/Data/`）

- `Resources.csv`

### 骨格（共有データ）との関係

| 骨格 | 読み書き |
| --- | --- |
| `BASE.Effects` | 読み書き |
<!-- AUTO:END -->

## 概要

地図のマスに置かれる資源の内容表と、その見え方・取り込み方を受け持つ系統。資源はボーナス資源・珍品・戦略資源の三種で、マスの産出を上乗せし、珍品は全都市の民心の設備源、戦略資源は装備の鍛造や発電所が消費する在庫になる。理性の葉も同じ列挙に属するが地図には置かない。プレイヤーにとっては「どこに都市を建て、どこを改良し、何を市場で買うか」を決める基礎データで、星位図の星を灯すまで見えない資源もある。

## 構成要素

| 区分 | 名前 | 役割 |
| --- | --- | --- |
| 列挙 | `EResourceClass` | `Bonus`（ボーナス）・`Appeasement`（理性の葉、地図に置かない）・`Strategic`（戦略）・`Luxury`（珍品）。値はセーブの添字なので末尾にしか足さない |
| 構造体 | `FResourceDefinition` | 1 種類の資源：`Name`・`DisplayName`・`Class`・`Yields`（マスに足す産出）・`StockpilePerTurn`（毎年在庫に入る量）・`RevealedBy`（見えるようになる星）・`Serenity`・配置条件（`Placements`／`AllowedTerrains` ほか）・`Weight` |
| 構造体 | `FResourcePlacement` | 配置条件 1 件（地形＋起伏＋地貌）。`Matches()` で判定 |
| 構造体 | `FGroundLoot` | 地面に落ちた資源の山（`Tile`・`Resources`・`Counts`） |
| 読み込み | `LoadResources`（`ResourceContent.cpp` 内、`FXWDataTableRegistrar` で登録） | `Resources.csv` を読み、表示名は文字表 `Resources.<Id>.Name` から取る。言語切替時は `FXWTextRefreshRegistrar` で表示名を詰め直す |
| 参照 | `XWResources::GetAll` / `Find` / `FindId` | 内容表の取得 |
| 可視判定 | `XWResources::IsVisibleTo` / `GetLaterRevealId` | 文明がその資源を見られるか。`Later` は「後の時代の資源」 |
| 地面の山 | `XWResources::AddGroundLoot` / `TickGroundLoot` | 山への追加と、上に立った人による拾得 |
| 効果条件 | `GResourceCond`（`FXWModifierConditionRegistrar`、条件名 `Resource`） | 効果骨格に「このマスにこの資源がある」条件を登録 |
| 名前 | `GetResourceClassName` / `GetResourceClassId` | 種類の表示名と英語 Id |

## 主なルール

| ルール | 内容 |
| --- | --- |
| 三種類 | ボーナス資源 10 種、珍品 34 種（民心の設備源、装備の材料）、戦略資源は銅・馬・鉄・硝石・石炭の 5 種が稼働。石油・アルミニウム・ウランは 2026-11-08 に退役（行は消さず `Weight` 0、産出なし、地図に置かない） |
| 行順 | `Resources.csv` の行順がセーブの添字。末尾にしか足さない（`C0-10`） |
| 効果条件 | 効果骨格の条件 `Resource:<資源 Id>`＝このマスにその資源がある。星「深層採掘」がこれで石炭・硝石マスの生産力を上げる |
| 見え方 | `RevealedBy` に星の Id がある資源は、その星を灯すまで見えない。空＝最初から見える。`Later`＝まだ星がなく誰にも見えない。見えない資源はその文明にとって存在しない扱い（`C1-05`）。`Later` 以外の値が実在する星かは星位図側（`ProgressContent.cpp`）が検査する |
| 現在の可視条件 | 銅＝採掘術（`Star.Stonebreaker`）、馬＝獣使いの術（`Star.BeastTamer`）、鉄＝青銅冶金術（`Star.BronzeFire`）、硝石＝火薬学（`Star.Gunpowder`）、石炭＝蒸気機関（`Star.SteamEngine`）。退役 3 種は `Later` |
| 文明の判断 | 国境拡張や AI の資源判断は `FCivilizationKnowledge::GetPerceivedResource` を通す：見たことがあり（認知地図）、かつ見分けられる（星）ときだけ有効。都市建設の候補選びは文明がまだないので通さない |
| マス産出 | `Yields` 列の値をマスに足す。ボーナス資源：小麦・米・バナナ・牛・羊・魚は食料 +8、トウモロコシ・蟹は金貨 +8、鹿・石材は生産力 +4。珍品・戦略資源もそれぞれ表の値 |
| 在庫への流入 | 自国の都市の領土内にあり、改良済み（破壊された改良は不可）で、見えている資源は、1 か所ごとに毎年 `StockpilePerTurn` 分が文明の在庫に入る：銅・馬・鉄・硝石 12、石炭 18、珍品は各 4。戦略資源の在庫に上限はない |
| 装備に要る戦略資源 | 精製（`EGearTier::Common`）は `Crafting.CommonStrategicUnits`（3）個。秘紋・神鋳は装備表 `Equipment.csv` の `StrategicUnits`：遠古 4、古典 5、蒸気 6（規則は鍛造の系統） |
| 珍品の入手 | 34 種すべてに対応する改良がある。改良済みの珍品は毎年在庫に入り、全都市の民心の設備源になる（`Serenity` 列：多くは 1、香水・シナモン・クローブは 2）。市場・競売会でも買える。国庫に 1 つでもあれば「自国が持つ」扱い |
| 地面の山 | `AddGroundLoot` で山を足す（なければ新しく作る）。毎年 `TickGroundLoot`：文明に属する人が上に立てば、先に立った人の文明の在庫に入る |
| 理性の葉 | 列挙にはあるが地図に置かない。落ち葉の地・報酬・物語から得る |
| 今後の変更 | カードの `refactor` は「保留」（作り直し予定なし）。2.0 の世界構造に向けた変更（珍品 34 種をそのまま残して好悪の対象にする、どの所持段階に置くかの整理）は中国語原本の「新设计（待落地）」節にあり、まだ実装されていない |

## 状態とセーブ

| 状態 | 置き場所 | セーブ |
| --- | --- | --- |
| 資源の内容表 | `Resources.csv` → `XWResources::GetAll()` | セーブしない（起動時に読む） |
| マスの資源 | `FTile::Resource`（`FResourceId`） | 地図と一緒にセーブ |
| 地面の資源の山 | `FXWWorld::GroundLoot`（`TArray<FGroundLoot>`） | `GroundLoot` |
| 文明の在庫 | `FCivilization::ResourceStockpile`（文明側の状態。この系統は書き込むだけ） | 文明と一緒にセーブ |

## 文字表

| ファイル（`Content/XW/Text/<zh-Hans｜ja>/`） | キー | 用途 |
| --- | --- | --- |
| `Data.csv` | `Resources.<Id>.Name`（52 件） | 資源の表示名 |
| `Enums.csv` | `Enum.EResourceClass.*`（4 件） | 種類名。ja：ボーナス資源・珍品・戦略資源・理性の葉 |
| `Core.csv` | `Common.ListSep` | 拾得ログの区切り（共通キー） |

## 画面

| 画面 | 関係 |
| --- | --- |
| `DocsJA/ui.md` の「タイル小カード（地块）」の行 | マスの小カードに「資源（自国が見分けられるもの）」を出す |
| `DocsJA/ui.md` の「資源マーカー層・産出アイコン層」の行 | 資源マーカーの層。2026-11-07 から既定で非表示 |
| `DocsJA/ui.md` の「市場（集市）」の行 | 珍品・戦略資源の組（首都の国庫の超過分） |
| `DocsJA/ui.md` の「都市パネル（城市面板）」の行 | 原本の呈示需要は「都市パネルの在庫」。C3 の新しい都市パネルには資源在庫の表示はまだない |
