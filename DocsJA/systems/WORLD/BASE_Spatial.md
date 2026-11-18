# 空間検索（空间查询）

<!-- AUTO:BEGIN（scripts/gen_docs_ja.py が生成。手で直さない） -->
| 項目 | 内容 |
| --- | --- |
| ID | `BASE.Spatial` |
| 系統 | 世界基盤（`WORLD`） |
| 層 | L2 |
| 実装状況 | 一部実装 |
| 中国語の原本 | `DevDocs/2-Systems/WORLD/空间查询.md` |

### 依存関係

| 方向 | 系統 ID |
| --- | --- |
| 上流（これが呼ぶ・読む） | — |
| 下流（これを呼ぶ・読む） | — |

### コードの場所

| 単位 | ファイル |
| --- | --- |
| `XWCore: World/Spatial` | `Source/XWCore/Public/World/Spatial.h`<br>`Source/XWCore/Private/World/Spatial.cpp` |

### データ表（`Content/XW/Data/`）

- `Ranges.csv`

### 骨格（共有データ）との関係

| 骨格 | 読み書き |
| --- | --- |
| `BASE.Effects` | 書き |
<!-- AUTO:END -->

## 概要

「ある場所が周囲何マスに影響するか」を答える共通の検索窓口。距離の測り方と、距離による減衰をここ一か所にまとめ、各系統が自分でマスを数えないようにする（開発約束 `C0-15`）。
地図には高度層・坂・断崖による高低差がある（`C1-12`）ため、距離はマス距離・断崖距離・歩行距離・隣接の 4 種類から選ぶ。
範囲は目録 `Ranges.csv` に Id 付きで並べ、各系統は Id で取り出す。プレイヤーが直接見る機能ではなく、戦闘の射程、駐留兵の招集、都市への脅威判定、構築神跡の設置距離など、裏で「どこまで届くか」を決める部品である。
骨格（共有データ）の分類では「ツール」扱い（カード頭 `backbone: 工具`）。状態を持たず、読むたびにその場で計算する。

## 構成要素

### データ構造（`Source/XWCore/Public/World/Spatial.h`）

| 名前 | 種類 | 内容 |
| --- | --- | --- |
| `ESpatialDistance` | 列挙 | `Hex`（マス距離）· `Cliff`（断崖距離）· `Walk`（歩行距離）· `Adjacent`（隣接） |
| `ESpatialFalloff` | 列挙 | `None` · `Linear` · `Inverse` · `Exponential`（距離 → 0 ～ 1 の重み） |
| `FRangeDef` | 構造体 | `Ranges.csv` の 1 行：`Id`、`Distance`、`Radius`、`Falloff`、`FalloffParam`（既定 0.5） |
| `FSpatialTileHit` / `FSpatialPersonHit` / `FSpatialCityHit` | 構造体 | 範囲内のマス・人・都市と、その距離 |
| `FSpatialSource` | 構造体 | 影響の合計に使う出所 1 つ（マスと値） |

### 関数（`namespace XWSpatial`）

| 関数 | 何をするか |
| --- | --- |
| `GetRanges` / `FindRange` | 範囲目録の全行 / Id で 1 行（初回に `Ranges.csv` を読む。表の登録名 `Ranges`） |
| `GetDistance` | 2 マス間の距離。届かない・隣接でない場合は `INDEX_NONE`。歩行距離は `MaxSteps`（既定 32）歩まで探す |
| `GetTilesWithin` | 中心から半径以内のマス（中心を含む） |
| `GetPeopleWithin` | 範囲内で地図上にいる人（怪物も含む。フィルタ関数で絞れる） |
| `GetCitiesWithin` | 範囲内の都市（市中心のマスで判定） |
| `GetTilesInRange` | 目録の Id で範囲を取る。Id が無ければ `false` |
| `Falloff` | 距離 → 重み（種類・半径・パラメータ指定版と `FRangeDef` 版の 2 つ） |
| `SumInfluence` | Σ（出所の値 × 減衰）。範囲内の出所だけ数える（宣言に「保留：周辺加算の作り直し用」の注記あり） |
| `MatchesTileFilter` / `IsKnownTileFilter` | マスの絞り込み条件に合うか / 条件の書き方が正しいか |
| `GetSpatialDistanceId` / `GetSpatialFalloffId` | 列挙 ↔ 英字 Id（`Ranges.csv` の読み込みに使う） |

### 処理の流れ

| 距離の種類 | 内部の計算 |
| --- | --- |
| `Hex` | `FHexGrid::GetSpiral` で半径ぶんの候補を出し、`FHexGrid::GetDistance` で測る |
| `Cliff` | 同じ候補に対し、マス距離 + （両端の高度層差 N ≥ 2 なら）N − 1 |
| `Walk` | 中心から歩数制限付きの塗りつぶし（`SpatialWalkFlood`）。1 歩ごとに `XWMovement::GetMapStepCost`（世界の移動パラメータ）で通れるか判定し、通れないマスは飛ばす |
| `Adjacent` | 6 隣のうち高度層差 2 以上（断崖）を除く。半径は 0 か 1 のみ |

結果は「距離 → マス番号」の順に並べ替えて返す（`C0-04`：走査順に左右されない）。

## 共有データとしての使い方

ほかの系統はこのモジュールを**読むだけ**で、書き込みの窓口は無い。範囲を足したいときは `Ranges.csv` に 1 行足す。カード頭の `read_api` は `XWSpatial::GetDistance` / `GetTilesWithin` / `GetPeopleWithin` / `GetCitiesWithin` / `GetTilesInRange` / `Falloff` / `SumInfluence` / `MatchesTileFilter`。

| 使う系統 | 読む／書く | 使う関数 | 何のため |
| --- | --- | --- | --- |
| 戦闘（`BASE.Combat`：`CombatAction.cpp`、`BattleZones.cpp`） | 読む | `GetDistance(…, Cliff)` | 攻撃の射程、戦闘区域のまとまり判定 |
| 効果の実行（`EffectExecutor.cpp`）、領域（`Domains.cpp`） | 読む | `GetDistance(…, Cliff)`、`GetDistance(…, Adjacent)` | 術式の目標選び、護衛距離、「隣接」「N マス以内」の条件 |
| 効果骨格（`BASE.Effects`） | 本モジュールが条件を登録 | `Within:<範囲 Id>/<マス条件>`、`NeighborCount:<マス条件>/<最小>-<最大>` | 効果の発動条件「範囲内に〇〇がある」「隣に〇〇が何マス」。`FXWModifierConditionRegistrar` で登録（AUTO 表の `BASE.Effects：書き` はこれ） |
| 規則 AI（`DRIVE.RuleAI`：`Rules.cpp`） | 読む | `FindRange("Walk5")` + `GetPeopleWithin`、`FindRange("Walk3")` + `GetDistance` | 都市が脅かされているか（5 歩以内の敵）、駐留兵の招集（3 歩で帰れるか）、移動先の射程 |
| 構築神跡（`LAND.Wonders`：`Wonders.cpp`） | 読む | `FindRange(SiteRange)` + `GetDistance` | 市中心から置ける距離（`Wonders.csv` の `SiteRange` 列、現在は全行 `Hex3`）。読み込み時に Id の存在も確認 |
| 探索（`AGENT.Exploration`：`Exploration.cpp`） | 読む | `GetTilesWithin(…, Hex)` | 都市周辺のマス集め |
| 主人公の権能（`YogAbilities.cpp`、カード上は `COURT.Authority`） | 読む | `GetCitiesWithin` / `GetPeopleWithin` / `GetTilesWithin`（すべて `Hex`） | 権能の効く範囲 |
| 開発ツール・プレイヤー入力（`XWDevCommands.cpp`、`XWDemoPlayerController.cpp`） | 読む | `FindRange`、各 `Get*Within`、`GetDistance(…, Cliff)` | 開発コマンド `XW.Range`、射程表示 |

### ほかの系統が守ること

| 決まり | 内容 |
| --- | --- |
| 自分でマスを数えない | 「何マス以内」「どれだけ遠いか」は本モジュール経由（`C0-15`）。`GetDistance(`・`GetNeighbors(`・`GetRing(`・`GetSpiral(` を直接使う箇所はカード頭 `legacy` に登録された旧い書き方で、`Scripts/devdocs.py` がコードと照合して警告する |
| 例外（ユーザー決定 1 甲） | 六角グリッド（`LAND.Tile`）、地図生成（`LAND.MapGen`）、移動・経路探索（`BASE.Movement`）、視界（`BASE.Vision`）、世界状態（`BASE.World`）、プレイヤー入力（`DRIVE.PlayerInput`）、本カード自身は距離計算の土台そのものなので旧い書き方でも違反にしない（カード頭 `exempt`） |
| 範囲は目録に | 新しい半径は `Ranges.csv` に Id を足して取る。各系統が `Params.csv` に持っている半径は、骨格へ移す際にここへ移す |
| 保留中のカード | 2026-10-19 時点で残す玩法カード 10 枚はまだ移行しない（ユーザー決定 2 乙）。移行する時は高低差を見て距離の種類を選び直し、規則変更として長跑基線を取り直す（3 乙） |
| 結果の順序に頼ってよい | 返る配列は常に距離 → 番号順なので、呼ぶ側で並べ替えなくてよい |

## 主なルール

| 項目 | ルール |
| --- | --- |
| 4 種類の距離 | マス距離 `Hex`（六角形のマス数のみ）· 断崖距離 `Cliff`（マス距離 + 両端の高度層差 N ≥ 2 の時に N − 1 を足す。戦闘の射程と同じ計算）· 歩行距離 `Walk`（中心から歩数制限付きで塗りつぶし、1 歩ごとに実際の経路探索と同じ規則 `XWMovement::GetMapStepCost` を使う。たどり着けないマスは数えない）· 隣接 `Adjacent`（6 隣、断崖越しは除く。半径は 0 / 1 のみ） |
| 減衰 | `None` = 1 · `Linear` = 1 − 距離 / (半径 + 1) · `Inverse` = 1 / 距離（距離 0 は 1）· `Exponential` = パラメータ ^ 距離（既定 0.5）。範囲外は 0 |
| 範囲目録 `Ranges.csv` | 1 行 1 範囲。現在の行：`Adjacent`、`Hex1`、`Hex2`、`Hex3`（都市の作業範囲）、`Hex5`（領土の最大）、`Cliff2`、`Cliff3`、`Walk2`、`Walk3`、`Walk5`、`Hex9Inverse`（9 マス以内を 1 / 距離で減衰）、`Hex5Linear`、`Hex5Half`（1 マスごとに半減）。読み込み時に、Id 重複・半径が負・`Adjacent` で半径 2 以上をエラーにする |
| 門扉の相互通行は距離を変えない（Q-020、2026-11-01 ユーザー決定） | 門扉聖所の「別の聖所へ一歩で移る」は経路探索の 1 歩（`FPathRequest::LinkedTiles`）にだけ入る。ここの歩行距離（`Walk*`）は地面を歩いた歩数のまま |
| マスの絞り込み条件（Unciv の tileFilter に倣う） | `City`（市中心）· `Capital`（首都の市中心）· `Water`（水）· `Landmark`（神跡のあるマス）· `Terrain.<Id>` · `Feature.<Id>` |
| 効果骨格への条件 | `Within:<範囲 Id>/<マス条件>`：読む側のマス（都市なら市中心、人ならその人の立つマス）の範囲内に条件を満たすマスがある · `NeighborCount:<マス条件>/<最小>-<最大>`：隣接（断崖越しを除く）で条件を満たすマス数がその区間に入る |
| 開発コマンド | `XW.Range <範囲 Id \| Hex:N \| Cliff:N \| Walk:N \| Adjacent:1> <マス番号 \| city:N \| cliff:N>`：範囲内のマス（高度層つき）・人・都市と距離を一覧。`cliff:N` は N 番目の都市に一番近い断崖沿いのマス |

注記（カードとコードの差）：中国語カードと `Spatial.h` の注釈は絞り込み条件に `District.<種類>` を挙げているが、`IsKnownTileFilter` / `MatchesTileFilter` は `District.` を受け付けない（未実装）。逆に `Landmark` は実装済みで、カードでは骨格節にだけ書かれている。また `Walk2`（毒蛇林の蛇毒用、2026-11-01 追加）はコード・データのどこからもまだ読まれていない。`Within` / `NeighborCount` 条件も現在のデータ表では使われていない。

2.0 の決定（2026-11-07）：骨格ではなく「空間検索」というツールに格下げ。`C0-15` は開発約束に残し、`devdocs.py` の旧い書き方の照合も残す。カードの統合とコードの変更は D8 で行う予定。

## 状態とセーブ

| 項目 | 内容 |
| --- | --- |
| 持つ状態 | なし。範囲目録 `Ranges.csv`（列 `Id`、`Distance`、`Radius`、`Falloff`、`FalloffParam`、`Note`）を初回に読んでメモリに置くだけ |
| ターン処理 | なし。読むたびに計算する |
| セーブ項目 | なし |

## 文字表

使っていない。プレイヤー向けの文字は出さず、`Ranges.csv` の読み込みエラーと開発コマンド `XW.Range` の出力は英語でログに出す。

## 画面

現在なし。将来、画面で範囲を描く時（射程や権能の効果範囲の表示など）にここを読む予定（中国語カード「呈现需求」）。`DocsJA/ui.md` に対応する行はない。
