# 移動（移动）

<!-- AUTO:BEGIN（scripts/gen_docs_ja.py が生成。手で直さない） -->
| 項目 | 内容 |
| --- | --- |
| ID | `BASE.Movement` |
| 系統 | 世界基盤（`WORLD`） |
| 層 | L2 |
| 実装状況 | 稼働中 |
| 中国語の原本 | `DevDocs/2-Systems/WORLD/移动.md` |

### 依存関係

| 方向 | 系統 ID |
| --- | --- |
| 上流（これが呼ぶ・読む） | — |
| 下流（これを呼ぶ・読む） | — |

### コードの場所

| 単位 | ファイル |
| --- | --- |
| `XWCore: Movement/*` | `Source/XWCore/Public/Movement/HexPathfinder.h`<br>`Source/XWCore/Public/Movement/MapOccupancy.h`<br>`Source/XWCore/Public/Movement/MovementRules.h`<br>`Source/XWCore/Private/Movement/HexPathfinder.cpp`<br>`Source/XWCore/Private/Movement/MapOccupancy.cpp`<br>`Source/XWCore/Private/Movement/MovementRules.cpp` |
| `XWCore: World/MoveOrders` | `Source/XWCore/Public/World/MoveOrders.h`<br>`Source/XWCore/Private/World/MoveOrders.cpp` |

### データ表（`Content/XW/Data/`）

- `Params.csv#Movement`
- `Params.csv#PersonMovement`
- `Params.csv#Abyss`

### 骨格（共有データ）との関係

| 骨格 | 読み書き |
| --- | --- |
| `BASE.Effects` | 読み |
<!-- AUTO:END -->

## 概要

六角形マップ上で人が動くための規則一式：経路探索（A*）、タイルに入る費用、高低差（段・坂・断崖）、1 タイル 1 人の占有、敵の支配域、そして何ターンにもわたる「目的地へ向かう」命令。
平時は 1 ターン = 1 年で、人は敏捷に応じて年に 4 ～ 20 タイル分歩く。交戦中は戦闘用の移動力（1 ～ 5、飛べる者は +3）を使う。航海術・登攀術・騎乗術などの星、各神の地形特色、道路の時代、呑舟淵が「どこへ行けるか」を変える。
経路探索・実際の移動・規則 AI の到達見積もり・画面の移動範囲表示は、すべて同じ「このタイルからあのタイルへの費用」を問うので、表示と実際が食い違わない。

## 構成要素

| 名前 | 種類 | 役割 |
| --- | --- | --- |
| `FMovementCostParams` | 構造体（`Movement/MovementRules.h`） | 1 人分の移動パラメータ：地形ごとの費用（`FlatCost`・`HillsCost`・`ForestCost`・`RainforestCost`・`MarshCost`）、渡河 `RiverCrossingExtraCost`、道路 `RoadCost`・沿道の渡河 `RoadRiverCrossingCost`・時代別 `RoadCostByEra` / `RoadBridgeCostByEra`・橋 `bRoadBridge`、`bWaterPassable`・`bFlying`・`bCoastalWading`（航海）・`bClimbing`（登攀）・`bAbyssEnterable`、地形特色のマスク（`HomeTerrainMask` 等、`WalkTerrainMask` / `WalkElevationMask`・`bWalkOwnOnly`・`IsOwnTile`） |
| `XWMovement::GetEnterCost` / `IsPassable` / `GetStepCost` / `GetMapStepCost` | 関数 | タイルに入る費用・通れるか（1 タイルだけを見る）・1 歩の費用・地図上の 1 歩の費用（領土の制限もここ） |
| `XWMovement::CanCrossTerrace` / `IsClimbStep` / `IsStandable` / `IsWadeable` / `StopsOnEnter` / `ApplyRoadEra` | 関数 | 段差を越えられるか・登攀の 1 歩か・立てるか・水に入れるか・入ったら止まるか・時代で道路の値を埋める |
| `FHexPathfinder` / `FPathRequest` / `FPathResult` | クラス・構造体（`Movement/HexPathfinder.h`） | A* の最短経路 `FindPath` と、費用上限内の到達可能タイル `FindReachable`。要求は起点・終点・`CostParams`・`MaxCost`（負 = 無制限、0 = 一歩も動けない）・支配域の問い `IsInEnemyZoC`・塞がった終点の許可 `bAllowBlockedGoal`・塞がったタイルの問い `IsBlocked` |
| `FMapOccupancy` | クラス（`Movement/MapOccupancy.h`） | タイル → そこにいる人の索引（世界の `Occupancy`）。`OnPersonMoved`・`OnPersonRemoved`・`GetPeopleAt`・`IsOccupied`・`HasForeignerAt`・`IsInHostileZoneOfControl`・`Rebuild` |
| `FMovePlan` | 構造体（`World/MoveOrders.h`） | 移動計画：可否 `bOk`・理由 `WhyNot`・経路 `Tiles`・各タイルに着くターン `TurnOf`・支配域で止まるタイル `ZocStop`・所要ターン `Turns` |
| `XWMoveOrders::Plan` / `CheckGoTo` / `GoTo` / `Advance` / `TickGoals` / `SeesEnemy` | 関数 | 計画、「前往」命令の検査と実行、そのターン分の前進、ターン開始時の継続移動、視界内に立っている敵がいるか |
| `XWMoveOrders::AddZoneOfControlSource` / `IsInHostileZoneOfControl` / `FXWZoneOfControlRegistrar` | 関数・登録 | 支配域：立っている敵対者 + 他系統が登録した源（改良の哨塔、`Improving`） |
| 世界側の入口（`XWMovement`、`World/WorldMovement.h`） | 関数 | `GetMovementParamsFor`（人ごとのパラメータ）・`GetBaseMovementParams`（無所属・商人用の基礎値）・`GetTurnMovement`・`ComputeYearlyMovement`・`ComputeMaxMovement`・`PlanPath`・`MovePersonTo`・`PlacePersonAt`・`TakePersonOffMap`・`CanStandAt`・`LeaveCity` / `CanLeaveCity`・`EnterCity` / `CanEnterCity` |

### 処理の流れ

| 場面 | 流れ |
| --- | --- |
| ターン開始 | 移動力を回復（`GetTurnMovement`）→ `XWMoveOrders::TickGoals`：待機中の人が敵を見たら待機を解き、目的地のある人を登録表の順に、止まるべきか見てから続きを歩かせる（毎回経路を探し直し、新しい障害は迂回） |
| 「前往」命令 | `GoTo` が目的地を `FPerson::MoveGoal` に記録 → このターン行ける所まで進む → 以後毎ターン `Advance` |
| 1 歩ずつの移動 | `MovePersonTo` → 経路探索 → 占有表を更新 → 呑舟淵なら `XWAbyss::SweepIfAbyss` |

## 主なルール

| ルール | 内容 |
| --- | --- |
| 費用は一か所で | 経路探索・実行・規則 AI の到達見積もり・画面の移動範囲は同じ「このタイルからあのタイルへ何移動力か」を使う |
| 入る費用 | 平地 1・丘陵 2・森林／雨林／沼沢 2（`Movement.FlatCost` 1、`HillsCost` 2、`ForestCost` 2、`RainforestCost` 2、`MarshCost` 2）。渡河は +2（`Movement.RiverCrossingExtraCost`）。道路のあるタイルは地形を上書きして道路の値。山脈と水域は通れない（水に入れる者を除く） |
| 深淵 | 地図南端の隠し帯のうち戦場でないタイル（`FTile::bVoid`）には誰も入れない（飛行・水上でも不可、`GetEnterCost` が最初に判定）。戦場は深淵に囲まれ、大地図からは歩いて入れず、探索だけが出し入れする |
| 1 年の移動力 | 平時は `ComputeYearlyMovement`：敏捷が最も低い人で `PersonMovement.YearlyBase`（4）、有効敏捷が `YearlyAgilityThresholds`（8・20・30・42・55・70・85・95）を 1 段越えるごとに `YearlyStep`（2）増え、年 4 ～ 20 タイル分（費用で数える）。飛べる者も平時は増えない |
| 戦闘の移動力 | 交戦中は `ComputeMaxMovement`：有効敏捷（装備・被動術式込み）が `PersonMovement.AgilityThresholds`（8・30・55・85）で区切って 1 ～ 5、飛べる者（序列表の「飛行」、天使から）は `FlyingBonus`（3）を足す。怪物は各自の値、アダムは動けない |
| 効果の加算 | どちらの移動力にも効果骨格の人の効果 `Movement` を足す（構築神跡の迎賓の門・峡谷の風橋で自国民 +1 など。水上でも） |
| 隣の 1 歩 | 移動力が 1 歩分に足りなくても、残りがあり高低差が通れれば隣へは進める（残りを使い切る、文明6 の規則） |
| 高低差 | 同じ層は自由。1 層差は坂だけ。2 層以上は断崖で通れない。水に入れるのは 0 層の陸からだけ。飛行は制限なし |
| 登攀 | 星「登攀術」の能力 `Cliffclimb`（`bClimbing`）：坂の無い 1 層の断崖を越えられる（`IsClimbStep`）。その 1 歩で残りの移動力を使い切る（経路探索はそのターンの終点として扱い、`Plan` もそこで区切る）。2 層以上・孤台は不可、飛行は登攀扱いしない |
| 航海術 | 星「航海術」（`Star.ShallowsSailor`、能力 `CoastalWading`、`bCoastalWading`）：近海・深海・湖の全水域を平地と同じ 1 で歩け、水に入っても止まらず、水上でもターン開始時に満タン。凍った水域（地物「氷」）は飛行以外誰も通れない |
| 水に入れる人 | 造船所で熟達した人、造船所のある都市から行商路に出る商人は、自国が航海術を持たなくても航海扱い |
| 地形特色 | 国の主神が好む地形は平地扱い（道路があれば道路）（`XWHomeTerrain::FillMovement`）。クトゥルフの民は海岸と深海を歩ける（航海術が無いうちは自国領内の水域のみ、点灯後はどこでも、上陸は領土を問わない）。ハスターの民は自国領内の山を歩ける。領土の制限は `GetMapStepCost`・`IsStandable` で判定（`IsPassable` は 1 タイルしか見ないので判定しない） |
| 平地の疾走 | 星「騎乗術」：ターン開始時に平地（森林・雨林が無い、沼沢は平地扱い）に立っていればそのターン移動力 +1。都市の外の人だけ |
| 道路と橋 | 道路の格は世界の時代で、時代が上がると全世界の道路が一斉に上がる（`GetBaseMovementParams` が `XWEra::GetEra` で `ApplyRoadEra`）：太古の土道 1・橋なし（両端に道路があっても道路なしの渡河として計算）／古典の石道 1・橋 3／蒸気の砕石道 0.75・橋 2.25／神々の神工の道 0.5・橋 1.5（`Movement.RoadCostByEra`・`RoadBridgeCostByEra`、−1 = 橋なし、仮値）。自国の星「騎乗術」は道路 −0.25・渡河 −2 を重ねる（入る費用は 0.1 未満にならない）。文明を持つ人だけ。鉄道は作らない |
| 占有 | 1 タイル 1 人（`C1-11`）。都市に入ると地図から消える。都市中心のタイルは止まれず通り抜けもできない。行商路の商人は占有の制限を受けない |
| 支配域 | 敵の支配域に入ればそのターンは止まる（行商路の商人は例外）。敵の哨塔のタイルと隣接タイルも支配域。経路探索・移動・規則 AI の経路はすべて `XWMoveOrders::IsInHostileZoneOfControl` を通る（立っている敵対者 + 登録された源。移動層は登録元を呼び返さない） |
| ターンをまたぐ移動 | `XWMoveOrders` が経路を 1 ターンずつに切る。そのターンは残りの移動力、以後は満タン（`GetTurnMovement`）。水に入るタイル・支配域に入るタイルでそのターンは止まる。1 歩がターン全体の移動力より高ければそのターンはその 1 歩だけ |
| 「前往」 | 目的地を `FPerson::MoveGoal` に記録し、毎ターン開始時に続きを歩く。着いた・道が無い・視界に敵・交戦に入った時に解除 |
| 都市の出入り | 出るのは `XWMovement::LeaveCity` だけ：建物と土地の仕事を外し、都市の周囲 1 タイルに立つ（指定可。未指定なら方角順に最初の空きタイル、6 方向とも立てなければ出られない）。入るのは `EnterCity` だけ：自国のいずれかの都市の周囲 1 タイルに立っていること |
| 商人 | 移動規則は他の人と同じ（行商路の開設と出発は商人本人のパラメータで判定、航海術があれば海も歩ける）。ただし行商路の経路探索は陸だけ |
| 呑舟淵 | 「巻き込み」`SweepAway` を持つ天然神跡。人は入れる（`bAbyssEnterable`、`GetMovementParamsFor` が怪物以外に与える。その海に立てる人だけが到達できる）、怪物は入れない。入れば止まる（`StopsOnEnter`。経路は通り抜けないが避けもしないので AI の人も迷い込む）。入った 1 人は `XWAbyss::SweepIfAbyss` で遠い海へ飛ばされる：深海・凍っていない・神跡が無い・誰もいない・立てる（領土の制限込み）、呑舟淵から `Abyss.SweepMinDistance`（15）タイル以上。候補はタイル順に並べ「災害」乱数ストリームで選ぶ。付いてきた人は巻き込まれない。飛ばされた人は移動力 0、「前往」解除、派遣作業を外され、手持ちの任務は放棄（続けてやる物は締める） |
| 漂流 | 立てない海（航海術なし）に落ちた人には任務「漂流」`Adrift` が開く。毎年の初め（`XWAbyss::TickAdrift`、移住の後・規則 AI の前）に移動力を使わず最寄りの立てる陸へ `Abyss.DriftPerYear`（3）タイル流される（神跡のタイルには流れない）。上陸で成功。漂流中は毎年恐怖 + `Abyss.AdriftTerror`（5）、血は減らず死なない。自国が航海術を点けた時点で成功 |

## 状態とセーブ

| 状態 | 場所 | セーブ |
| --- | --- | --- |
| 占有表（タイル → 人の並び） | `FXWWorld::Occupancy`（`FMapOccupancy`） | 世界のセーブ `Occupancy` 区画。同じタイルの複数人の順序が後の処理に効くので、再構築せずそのまま保存（キー順で書く） |
| 「前往」の目的地 | `FPerson::MoveGoal` | 人と一緒に `Entities` 区画 |
| 派遣作業の行き先（規則 AI の歩き） | 任務帳簿の `FXWErrands::Walks` | `Errands` 区画 |
| 移動パラメータ | 世界が表から持つコピー・人ごとにその場で組み立て | 入らない |

## 文字表

| ファイル | キー接頭辞 | 用途 |
| --- | --- | --- |
| `zh-Hans/Core.csv`・`ja/Core.csv` | `Move.*` | 動けない理由（`Move.Already`・`Move.Blocked`・`Move.Downed`・`Move.NoPath`・`Move.NoTile`・`Move.NotOnMap`・`Move.Occupied`・`Move.Unstandable`）。`FMovePlan::WhyNot` や命令の検査結果に入る |

## 画面

この系統専用の画面カードは無い（`_Coverage.md` でも「界面展示なし」）。原本の呈現需求は「人を選ぶと歩ける範囲と経路を出す（平時は 1 年分、交戦中は戦闘の移動力）」。経路のプレビューはプレイヤーコントローラ（`XW` モジュールの `XWDemoPlayerController`）が `XWMoveOrders::Plan` で描く。C3 以降、地図の右クリックは右クリックメニューを出すだけで、選んだ人への移動命令にはならない：`DocsJA/ui.md` の `UI.MapOverlay`（地图叠加层）の行を参照。

## 保留中の問題（挂起）

| 番号 | 内容 |
| --- | --- |
| Q-150 | A* のヒューリスティックが、道路の費用が 1 未満（騎乗術で 0.75 など、下限 0.1）のとき見積もり過大になり、最短でない経路を返しうる（コードを読んで判明、未実測）。直し方：ヒューリスティックにその要求の最小 1 歩費用を掛ける。時期は未定 |
| Q-228 | 汽船と鉄道（科 11）が未実装：平時に年あたり数タイル多く歩く、海路と行商路を速くする。現在の道路は時代で上がるだけ（`XWMovement::ApplyRoadEra`）、`Star.Railway` は `Unlock.SteamDock` を解禁するだけで、行商路の経路探索は陸のみ。実装すると長期シミュレーションが変わる（設計待ち） |
