# 視界と認知（视野与认知）

<!-- AUTO:BEGIN（scripts/gen_docs_ja.py が生成。手で直さない） -->
| 項目 | 内容 |
| --- | --- |
| ID | `BASE.Vision` |
| 系統 | 国家（`NATIONS`） |
| 層 | L2 |
| 実装状況 | 稼働中 |
| 中国語の原本 | `DevDocs/2-Systems/NATIONS/视野与认知.md` |

### 依存関係

| 方向 | 系統 ID |
| --- | --- |
| 上流（これが呼ぶ・読む） | — |
| 下流（これを呼ぶ・読む） | — |

### コードの場所

| 単位 | ファイル |
| --- | --- |
| `XWCore: Vision/*` | `Source/XWCore/Public/Vision/CivilizationKnowledge.h`<br>`Source/XWCore/Public/Vision/VisionTypes.h`<br>`Source/XWCore/Private/Vision/CivilizationKnowledge.cpp` |

### データ表（`Content/XW/Data/`）

- `Params.csv#Vision`

### 骨格（共有データ）との関係

なし
<!-- AUTO:END -->

## 概要

文明ごとに「その文明が思っている世界」を持つ。見えているマスは毎回真の地図から写し、見えないマスは最後に見たときの姿のまま残す。
これが霧（三態）と、AI の誤判断の土台になる。AI や文明に代わって判断する処理はこの認知だけを読み、真の世界を読まない（`C1-05`）。
情報の差は「呈報の不実」と並ぶ設計の柱で、他国の内情は情報層（L1〜L5）で段階的に開く。

> 原本カードの頭は `refactor: 重做`（`redo: 未排期`）。2.0 で「全知」が親臨・洞察を置き換える作り直しが予定されているが、下の「主なルール」は現在のコードの動きだけを書く。

## 構成要素

コードは `Source/XWCore/Public/Vision/VisionTypes.h`・`Vision/CivilizationKnowledge.h`・`Private/Vision/CivilizationKnowledge.cpp` の 3 ファイル。

| 名前 | 種類 | 内容 |
| --- | --- | --- |
| `ETileVisibility` | 列挙 | `Unexplored`（未探索）・`Explored`（見たことがある）・`Visible`（いま見えている） |
| `EIntelLayer` | 列挙 | 情報層 `Geography`（L1 地理）・`Surface`（L2 表層）・`Domestic`（L3 内政）・`Mind`（L4 心）・`Omen`（L5 予兆） |
| `FVisionParams` | 構造体 | `BaseSightRadius`・`HillsSightBonus`・`MountainSightBonus`（`Params.csv` の Vision 段） |
| `FLastKnownOccupant` | 構造体 | そのマスに最後に見た者：`bHasKnowledge`・`Civilization`・`PersonCount`・`LastSeenTurn` |
| `FCivilizationKnowledge` | クラス | 1 文明の認知：思っている地図 `BelievedMap`（`FWorldMap` の写し）、マスごとの `Visibility`、`LastKnownOccupants`、追加付与された情報層 `IntelGrants` |
| `FKnowledgeSystem` | クラス | 全文明の認知（`FXWWorld::Knowledge`）。`InitializeCivilization` / `Find` / `ComputeVisibleTiles` / `RefreshCivilization` / `RefreshAll` |
| `XWVision::SetTileSight` / `FXWTileSightRegistrar` | 登録口 | 自国領のマスが自前の視界を出すとき、改良施設側が登録する（視界から改良施設を呼ばない） |

| 主な読み取り口 | 内容 |
| --- | --- |
| `GetBelievedMap` | その文明が思っている地図。AI はこれだけを読む |
| `GetVisibility` / `IsExplored` / `IsVisible` / `GetExploredCount` / `GetVisibleCount` | 霧の状態 |
| `GetLastKnownOccupant` | 最後に見た占有者 |
| `GetPerceivedResource` | そのマスに資源があると思っているか：見たことがあり、かつ技術で識別できる（`XWResources::IsVisibleTo`）ときだけ |
| `GetIntelGrant` / `SetIntelGrant` | 情報層の「追加付与」部分。実際の情報層は外交の `XWDiplomacy::GetIntelLevel`（= 付与と外交算出の大きい方）だけを読む |

| 時機 | 処理 |
| --- | --- |
| 人の移動、城の境界拡大 | その場で認知を更新（`FXWWorld` が城の視界加算と使節の追加マスを算出して `RefreshAll` / `RefreshCivilization` に渡す） |

## 主なルール

| 項目 | ルール |
| --- | --- |
| 霧の三態 | 見えている（いまの姿）・見たことがある（最後に見た姿）・見たことがない（不明） |
| 人の視界 | 半径 `Vision.BaseSightRadius`（2）マス。丘陵 +`HillsSightBonus`（1）、山 +`MountainSightBonus`（2）。視線の遮りはない |
| 城の中の人 | 城にいる人は野外の視界を出さない（地図上にいる人だけが視界源） |
| 城の視界 | 市中心はそのマスに立つ人と同じに計算し、効果 `VisionRadius`（城）を半径に足す。自分の城の領土は全部見える |
| マスの視界 | 自国の城の領土のマスが改良施設の登録（`FXWTileSightRegistrar`）で視界を出せる：そのマスに立つ人と同じに計算し、半径に登録値を足す。破壊された改良施設は出さない |
| 隠し帯 | 帯の中のマス（`FTile::bArena`）と大地図は互いに見えない。帯の中に立つ人は帯の中だけ、大地図の人と城は帯を見ない |
| 使節の視界 | 他国に常駐する自国の使節：その首都の周囲 `Diplomacy.EnvoySightRadius`（2）マスが見える（`XWDiplomacy::AddEnvoySight`。`FXWWorld` が文明ごとに算出し、`ExtraTiles` として渡す） |
| 認知だけを読む | AI と文明に代わって判断する処理は認知だけを読む（`C1-05`）。見えない資源はないものとして扱う |
| 情報層 | 他国への情報は L1〜L5。外交からは最大 L3（首都を見た・使節がいる・交易路がある、で 1 段ずつ）。L4 / L5 を与える出所はいまない（自国は L5）。どこから来たかは `XWDiplomacy::GetIntelSources` |

> コードとの差：効果 `VisionRadius` を与えるデータ（原本の例はグロースの像 +2）は現在の `Content/XW/Data` にない。`FXWTileSightRegistrar` を登録している改良施設（原本の例は哨石場 `TileVision` 2）もコードに見当たらない。仕組みは動くが、いまは加算 0 になる。

## 状態とセーブ

| 状態 | 場所 | セーブ |
| --- | --- | --- |
| 各文明の認知 | `FXWWorld::Knowledge`（`FKnowledgeSystem`、文明 → `FCivilizationKnowledge`） | 入る（`Knowledge`：思っている地図・霧・最後に見た占有者・情報層の付与） |

## 文字表

| ファイル | キー接頭辞 | 用途 |
| --- | --- | --- |
| `Enums.csv`（`zh-Hans` / `ja`） | `Enum.EIntelLayer.*` | 情報層の名前（ja：L1 地理・L2 表層・L3 内政・L4 心・L5 予兆、既定は「不明」） |

霧そのものは文字を持たない。外交パネルの情報の言葉（概略・普通・やや詳細・詳細・全知）は `UI_Diplo.csv` の `UI.Diplo.Intel*`（外交パネル側）。

## 画面

| 画面 | 内容 |
| --- | --- |
| 地図の霧 | 地図描画が認知の三態で霧を描く。観察層は認知に沿って局面を出す（専用の UI カードはない） |
| 地块（タイル）カード | 視界外のマスは自国の認知地図を読み、「最後に見たのは第 N 年」と書く。`DocsJA/ui.md` の『地块（タイル）』の行を参照 |
| 外交パネル | 情報層で表示を削る（L2 未満は王・首都・実力などを出さない）、情報の出所。`DocsJA/ui.md` の『外交面板（外交）』の行を参照 |
