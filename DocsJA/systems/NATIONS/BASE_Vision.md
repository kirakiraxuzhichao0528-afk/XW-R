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
情報の差は「上奏の不実」と並ぶ設計の柱で、他国の内情は情報層（L1〜L5）で段階的に開く。
プレイヤーの地図の霧もヨグの国の認知そのもので、プレイヤーの国にも例外はない。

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
| `GetBelievedMap` / `FXWWorld::GetBelievedMapOf(Civ)` | その文明が思っている地図（認知地図）。二つは同じものを返す。`GetBelievedMapOf` は認知がまだない文明には空を返し、真の地図には戻らない。霧の三態も要る処理は認知オブジェクト（`World.GetKnowledge(Civ)`）を直接取る |
| `GetVisibility` / `IsExplored` / `IsVisible` / `GetExploredCount` / `GetVisibleCount` | 霧の状態 |
| `GetLastKnownOccupant` | 最後に見た占有者 |
| `GetPerceivedResource` | そのマスに資源があると思っているか：見たことがあり、かつ技術で識別できる（`XWResources::IsVisibleTo`）ときだけ |
| `GetIntelGrant` / `SetIntelGrant` | 情報層の「追加付与」部分。実際の情報層は外交の `XWDiplomacy::GetIntelLevel`（= 付与と外交算出の大きい方）だけを読む |

| 時機 | 処理 |
| --- | --- |
| 人の移動、城の境界拡大 | その場で認知を更新（`World/WorldVision.cpp` の `XWVision::RefreshKnowledge` / `RefreshAllKnowledge` が使節の追加マスを文明ごとに算出して `RefreshCivilization` / `RefreshAll` に渡し、続けて主人公の国に全知の範囲を足す） |

## 主なルール

| 項目 | ルール |
| --- | --- |
| 霧の三態 | 見えている（いまの姿）・見たことがある（最後に見た姿）・見たことがない（不明） |
| 人の視界 | 半径 `Vision.BaseSightRadius`（2）マス。丘陵 +`HillsSightBonus`（1）、山 +`MountainSightBonus`（2）。視線の遮りはない |
| 城の中の人 | 城にいる人は野外の視界を出さない（地図上にいる人だけが視界源） |
| 城の視界 | 市中心はそのマスに立つ人と同じに計算する。自分の城の領土は全部見える |
| プレイヤーが見るもの | 地図の霧はヨグの国の認知そのもの。自国の城の領土は全部開き、自国の人は人の視界で見る。他国は自国の人が歩いて行った所・使節の周り・情報層・主人公の全知で見える（[王の威望と権能](../COURT/COURT_Authority.md)） |
| 全知の範囲 | 主人公が全知を向けたマス（`YogAbilities.PresenceTile`）から半径 `YogAbilities.PresenceRadius`（3）マスを、そのターンだけ主人公の国の視界に足す（`XWYogAbilities::AddPresenceSight`） |
| マスの視界 | 自国の城の領土のマスが改良施設の登録（`FXWTileSightRegistrar`）で視界を出せる：そのマスに立つ人と同じに計算し、半径に登録値を足す。登録口は残っているが、いま登録している改良施設はない（哨石場は削除済み、Q-168） |
| 隠し帯 | 帯の中のマス（`FTile::bArena`）と大地図は互いに見えない。帯の中に立つ人は帯の中だけ、大地図の人と城は帯を見ない |
| 使節の視界 | 他国に常駐する自国の使節：その首都の周囲 `Diplomacy.EnvoySightRadius`（2）マスが見える（`XWDiplomacy::AddEnvoySight`）。主人公の全知は駐在使節の周りをまだ見られない（Q-229） |
| 認知だけを読む | AI と文明に代わって判断する処理は認知だけを読む（`C1-05`）。見えない資源はないものとして扱う。プレイヤーの国（ヨグの国）も例外ではなく、規則 AI が代わりに動かす入植・探路・出征、主人公の代行とプレイヤーの宣戦で目標が指定されなかったときの選択は、ヨグの国の認知を読む |
| 認知地図を読む判断 | 城地を選ぶ（そのマスに建てられるか＝地形・起伏・神跡、入植者が毎ターン見直す `IsFoundableNow` の地形部分、城地の点数＝産出・淡水・沿岸・識別できる資源）、自動探索の縁（水かどうか）、改良の目標マスの産出、神跡に挑むときの近くの神跡、観察層の「見たことがあるマス」、城の文化による境界拡大 |
| 見たことがあるものだけ数える | 認知には城と領土を保存しない（Q-232）。そのため城・領土・探索地は現状を読むが、自国が見た・知っているものだけを数える：戦争目標の都市奪取は市中心を見たことのある城だけ、聖地奪取は自国が知っている探索地（`XWExploration::IsKnownBy`）と見たことのあるマスの落葉の地だけ（王・上奏・目標を指定しないプレイヤーの宣戦はすべて `XWPacts::PickGoal`、[外交](LAND_Diplomacy.md)「戦争目標」）。王の開戦理由「奪い合う獲物」も見たことのある落葉の地と知っている探索地だけを数える。出征は見たことのある巣のマスだけを目指す（巣の母がいまどこにいるかは読まない）。交戦で最寄りの敵を探すときは見えている者だけ。布教・交易路・取引の相手城と観察層の「見たことがある城」は市中心を見たことがある城だけ。見たことがあるマスの上が誰の城・誰の領土かは現状を読む |
| 長時間シミュレーションの診断 | 「見たことがない」で外された候補を分類 `BelievedMap` で数える（戦争目標 `PactSeizeCity` / `PactSeizeHolySite`、王の「奪い合う獲物」`ContestedPrize`、出征が見えない目標へ歩いた年 `ExpeditionMarch`、入植者が着いてみたら建てられなかった `SettlerRecheck`） |
| 静的な地理は真の地図 | 経路探索の移動費用、立てるかどうか（`IsStandable`）、高度層と坂、隠し帯は真の地図を読む。認知地図はこれらの層を写さず、高度層は地図生成時にしか書かれないので、どちらを読んでも同じ。経路探索は見たことのないマスを通らない |
| 認知がないとき | 新しく生まれた文明で認知をまだ開いていないときだけ起こる。城の文化による境界拡大は真の地図に戻す（拡張を止めないため）。戦争目標は見たかどうかで絞らない。`GetBelievedMapOf` を通る判断は空を受け取り「知らない」として扱う（城地選びなら建てない） |
| 情報層 | 他国への情報は L1〜L5。外交からは最大 L3（首都を見た・使節がいる・交易路がある、で 1 段ずつ）。L4 / L5 を与える出所はいまない（自国は L5）。どこから来たかは `XWDiplomacy::GetIntelSources` |

> コードとの差：城の視界に半径を足す効果（原本旧版の `VisionRadius`）はいまのコードにもデータにもなく、城の加算は 0。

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
| タイル小カード（地块） | 視界外のマスは自国の認知地図を読み、「最後に見たのは第 N 年」と書く。`DocsJA/ui.md` の『タイル小カード（地块）』の行を参照 |
| 外交パネル | 情報層で表示を削る（L2 未満は王・首都・実力などを出さない）、情報の出所。`DocsJA/ui.md` の『外交パネル（外交面板）』の行を参照 |

## 保留中の問題（挂起）

| 番号 | 内容 |
| --- | --- |
| Q-232 | 認知に「最後に見た城・持ち主・領土」の層がない。城・領土に関する知覚の判断（城地選びの領土と距離、観察層の見た城、布教・交易路・取引の相手城）はいまも現状を読み、「見たことがあるものだけ」の絞り込みを掛けているだけ。やるなら認知にその層を足す（約 300 KB、セーブと骨格に影響）。待設計 |
| Q-168 | マス視界の登録口 `XWVision::SetTileSight` / `FXWTileSightRegistrar` に登録者がなく、加算はつねに 0。登録口と `TileExtra` を消す。待対応 |
| Q-229 | 主人公の全知が駐在使節の周りを見られない（全知はマップ上の自国の人と自国の城だけを数える `HasSubjectAt`）。直すと長時間シミュレーションが変わりうる。待実装 |
