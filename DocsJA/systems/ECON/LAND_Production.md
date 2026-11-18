# 生産（生产）

<!-- AUTO:BEGIN（scripts/gen_docs_ja.py が生成。手で直さない） -->
| 項目 | 内容 |
| --- | --- |
| ID | `LAND.Production` |
| 系統 | 経済・都市建設（`ECON`） |
| 層 | L3 |
| 実装状況 | 稼働中 |
| 中国語の原本 | `DevDocs/2-Systems/ECON/生产.md` |

### 依存関係

| 方向 | 系統 ID |
| --- | --- |
| 上流（これが呼ぶ・読む） | — |
| 下流（これを呼ぶ・読む） | — |

### コードの場所

| 単位 | ファイル |
| --- | --- |
| `XWCore: World/ProductionQueue` | `Source/XWCore/Public/World/ProductionQueue.h`<br>`Source/XWCore/Private/World/ProductionQueue.cpp` |
| `XWCore: World/ProductionItem` | `Source/XWCore/Public/World/ProductionItem.h` |
| `XWCore: World/ProductionLedger` | `Source/XWCore/Public/World/ProductionLedger.h`<br>`Source/XWCore/Private/World/ProductionLedger.cpp` |
| `XWCore: World/Projects` | `Source/XWCore/Public/World/Projects.h`<br>`Source/XWCore/Private/World/Projects.cpp` |
| `XWCore: World/ProjectTypes` | `Source/XWCore/Public/World/ProjectTypes.h` |
| `XWCore: World/CityPlans` | `Source/XWCore/Public/World/CityPlans.h`<br>`Source/XWCore/Private/World/CityPlans.cpp` |

### データ表（`Content/XW/Data/`）

- `Projects.csv`

### 骨格（共有データ）との関係

| 骨格 | 読み書き |
| --- | --- |
| `BASE.Chronicle` | 書き |
| `YOG.Reason` | 読み書き |
| `BASE.Effects` | 読み |
<!-- AUTO:END -->

## 概要

都市が生産力で何を建てるかを扱う系統。都市ごとに 1 本の生産キュー（建物の新設・強化、構築神跡）を持ち、毎年の生産力を先頭の項目に注ぎ込む。金貨での即時購入、生産力の行き先を記録する生産総帳、建物に掛ける「プロジェクト」（葉の感応、召葉、図面の写本作成、鍛造）、王が首都以外の都市に定める建設計画と城主の造営の献策もここにある。

プレイヤー（ヨグの化身）は直接の建設操作をほぼせず、首都も含めて城主が規則どおりに生産を選ぶ。プレイヤーが関わるのは勅令（造営・計画の採用・下賜金）と、上奏される造営の献策の承認であり、結果は都市パネルの「産出と建設」ページで読む。

## 構成要素

| 要素 | 場所 | 役割 |
| --- | --- | --- |
| `FProductionItem` | `ProductionItem.h` | キューの 1 項目。`Type`（`EProductionItemType`：`Building` · `Unit` · `Project` · `Wonder`。実際に使うのは `Building` と `Wonder`）、`BuildingId`、`TargetTile`、`ProductionCost`、`AccumulatedProduction`、`EnqueuedTurn`（下した年。セーブ対象）。`GetRemaining` · `IsComplete` · `Describe` · `GetLedgerId` |
| `FXWProductionNameRegistrar` / `XWProduction::AddItemNameLookup` | `ProductionItem.h` | 生産は作られる側を呼び返さない。構築神跡の表示名は神跡側が登録し、`Describe` は登録を引くだけ（未登録なら Id） |
| `XWProduction::MakeBuildingItem` | `ProductionQueue.h` | 「このマスにこの建物」の項目を作る。マスにその系列がなければ新設、あれば 1 段強化。費用は表から |
| `XWProduction::CanEnqueue` / `Enqueue` | `ProductionQueue.cpp` | 置けるかを実際に配置規則へ問い合わせ、末尾に積む。建物の費用は効果 `BuildingCostPct` で調整（呼び出し側が渡す） |
| `XWProduction::TickProduction` | `ProductionQueue.cpp` | 1 年分の生産力を先頭へ。余りは次の項目へ。構築神跡には `WonderProductionPct` を掛ける。結果は `FProductionTickResult`（完成数、`FinishedBuildings`、`FinishedWonders`、`Investments`）で世界層へ返す |
| `XWProduction::IsPurchasableWith` / `GetPurchasePrice` / `CanPurchase` / `Purchase` | `ProductionQueue.cpp` | 金貨での即時購入。`EPurchaseCurrency` は `Gold` のみ |
| `XWProduction::Shelve` / `RestoreShelved` / `IsSameShelfItem` | `ProductionQueue.cpp` | キューから下ろした項目の進捗を `FCity::ShelvedProduction` に保管し、同じ項目を再び積むと戻す |
| `XWProduction::GetReservedTiles` | `ProductionQueue.cpp` | 建設中で取ってあるマスの一覧（判定の正本は `FCityRegistry::IsTileReserved`） |
| `EProductionResult` | `ProductionQueue.h` | 失敗理由：`ItemNotBuildable` · `AlreadyQueued` · `WrongCurrency` · `NotEnoughCurrency` · `NotUnlocked` · `TileReserved` など |
| `FProductionLedger` / `FBuildAccount` / `EBuildBlockReason` | `ProductionLedger.h` / `.cpp` | 生産総帳（診断用、セーブしない）。項目ごとに検討・可能・選択・投入・完成・待ち年数と、不可の理由の分類を数える |
| `FProjectDef` / `FActiveProject` / `EProjectKind` / `EProjectResult` | `ProjectTypes.h` | プロジェクトの定義（`RequiredBuilding`、`Kind`、`CostYield` / `CostAmount`、`Turns`、`PostCraft`、`ResultId`）と、都市に掛かっている 1 件（掛けた建物、経過年数、鍛造の注文と出資者 `Patron`） |
| `XWProject::CanStart` / `Start` / `Stop` / `TickProjects` / `GetTurns` / `GetCostAmount` / `CheckCopy` | `Projects.cpp` | プロジェクトの開始・取り下げ・毎年の進行と精算。`Projects.csv` を読み、星位図に「プロジェクト Id が存在するか」の判定を `FXWUnlockTargetRegistrar` で登録 |
| `FCityPlanItem` / `FCityPlan` / `FWorldCityPlans` / `ECityPlanKind` | `CityPlans.h` | 建設計画の 1 項目（`District`＝新しい建物の系列の第 1 段とマス、`Building`＝その場で強化、`Wonder`）、都市ごとの計画、城主の献策（`Proposed`） |
| `XWCityPlans::Find` / `Insert` / `Set` / `Clear` / `SetProposed` / `AdoptProposed` / `IsDone` / `IsKnown` / `Describe` / `Suggest` / `TickTurn` | `CityPlans.cpp` | 計画の読み書き。献策の中身は規則 AI が `SetSuggester` で登録した関数が作る |

### 処理の流れ（毎年）

| 時機 | 処理 |
| --- | --- |
| 各文明の決算 | 都市の生産力で `TickProduction` → 完成した建物は `XWBuildingTiles::Build`、構築神跡は神跡側で落成 → 投入・完成を `FProductionLedger` に記録 |
| 各文明の決算 | `XWProject::TickProjects`：プロジェクトの年数を進め、満了したら精算 |
| 年末 | `XWCityPlans::TickTurn`：建て終わった項目を計画から外し、空になったら「計画が空になった」（`CityPlanEmptied`）を通知 |

## 主なルール

| 規則 | 内容 |
| --- | --- |
| 単一キュー | 都市ごとに 1 本。生産力は先頭の 1 項目だけに入り、余りは次へ。建てられるもの：建物（新設は第 1 段、既存の系列はその場で 1 段強化。可否は `XWBuildingTiles::CanBuild`）と構築神跡。改良の修復はキューに入れず、人を派遣する |
| 建設中のマス | 新設の建物・構築神跡はキューに積んだ時点で目標マスを取る（別に保存せずキューから算出）。そのマスの産出は止まり、耕していた人はその場で配置換え。元の改良は取り壊す。強化は新しいマスを取らない |
| 構築神跡の生産加算 | 神跡に入る生産力 ×（1 + 都市の効果 `WonderProductionPct`） |
| 費用の調整 | 建物は積んだ時点の効果 `BuildingCostPct`（教義など）で費用を決める |
| 購入 | 金貨のみ（信仰・神性での購入は 2026-11-08 に削除）。買うと即完成し、代金は完成後に城庫（首都は国庫）から引く（流水の事由 `Purchase`）。価格 = 残り生産力 × `District.PurchaseGoldPerProduction`（4）。`bNoGoldPurchase` の建物（城壁）は買えない。新設は目標マスが必要 |
| 首都は一度に一つ | プレイヤーが操る文明の首都で、キューに項目があるときにさらに積もうとすると拒否（コマンド側 `OneAtATime`）。他の都市・AI の都市は複数積める |
| 下ろす | 都市の動詞「下ろす」（`Dequeue`）で進捗ごと `ShelvedProduction` へ。同じ項目を積み直すと進捗が戻る |
| 誰が生産を選ぶか | 首都も規則 AI の城主が毎年選ぶ（ヨグの国は操作しなくても回る）。プレイヤーも首都で自分で積む・買う・改良を直すことはできる。ヨグの他の都市は城主が生産・購入・土地購入・改良修復・飢えたときの人選びをし、城庫を使う。プレイヤーへのイベントで生産と飢えを報告するのは首都だけ |
| 建設計画 | 城主は生産を選ぶとき、まず計画の中で今積める最初の項目を積む（新設・神跡はそのマスにまだ置けること、強化はそのマスの建物が残っていること）。どれも積めなければ自分で選ぶ。建て終わった項目は毎年計画から外し、空になったら通知 |
| 計画に従うか | 城主の意欲（集権の項を含む、勅令への服従と同じ計算）で決める：従う段階なら計画どおり、交渉の段階ならこの 1 年に下賜金を受けたときだけ従う、引き延ばし・拒否の段階なら自分で選ぶ |
| 造営の献策 | ヨグの国の首都以外の都市で、城主がいて計画がないとき、または計画が空になったとき、城主が「造営の献策」を上奏する。中身は規則 AI が城主の見積もりで並べた建物・神跡、最大 `AIRules.csv` の `PlanSuggestItems`（6）件、点の高い順。承認＝勅令「築城計画の採用」で差し替え、却下＝そのまま |
| 勅令 | 「造営」：首都以外の都市の計画に 1 項目（種類・Id・マス）を先頭に差し込む。「築城計画の採用」：献策のものを採用。「下賜金」：国庫 → 城庫 |
| プロジェクトは建設と並行 | 「プロジェクトを掛ける」「プロジェクトを下ろす」はキューとは別。都市ごとの `FCity::Projects` に入り、生産力は使わず、建物 1 つにつき同時に 1 件。必要な建物が無くなると自動で下ろす。下ろしたら経過年数は無効 |
| プロジェクトの 2 種類 | `Continuous`（継続：毎年 A を払って B を得る。現在は該当なし）と `Timed`（成果あり：所定の年数が満ちたら精算し、そのときに初めて代金を払う。庫が足りない、または成果を渡せないときは待つ） |
| 現在のプロジェクト（`Projects.csv`） | `HiddenOracle` 葉の感応：葉探しの館、2 年、神性 30、宝の地図。`CondenseReason` 召葉：召葉の祭壇、2 年、神性 40（1 回いくら）、その建物で働く司祭以上が主宰（いなければ `NoHost`、満了しても待つ）、年数は効果 `CondenseTurns` で短縮（最短 1 年）。`CopyBlueprint` 図面の写本作成：書庫、1 年、金貨 30 ×（品級の序数 + 1）、写せなくなったら代金なしで下ろす。`Craft` 鍛造：鍛冶屋、1 年、装備表の金貨価格、材料が無くなったら代金なしで下ろす |
| 熟練者による短縮 | `PostCraft` の技芸（葉の感応・召葉 `Craft.Contemplation`、写本 `Craft.Scholarship`、鍛造 `Craft.Smithing`）の熟練者がその都市の持ち場に 1 人いるごとに `Posts.ProjectTurnsPerAdept`（1）年短縮、最短 `Posts.ProjectMinTurns`（1）年（もともと短いものはそのまま）。毎年 `XWProject::GetTurns` で算出 |
| 誰が払うか | プロジェクトの代金はその都市の城庫（首都は国庫、流水の事由 `Project`）。鍛造で個人が出資した場合はその人の持ち分 |
| 再設計待ち | カードの `refactor` は「重做」。2.0 では「下ろす」と進捗の保管・首都の一度に一つを削除し、プレイヤーは生産を選ばず城主に任せる方針（D8 でコードに入る予定）。上の規則はまだ現状 |

## 状態とセーブ

| 状態 | 場所 | セーブ |
| --- | --- | --- |
| 生産キュー | `FCity::ProductionQueue`（各項目の `EnqueuedTurn` を含む） | 都市のセーブ |
| 下ろした項目の進捗 | `FCity::ShelvedProduction` | 都市のセーブ |
| 掛かっているプロジェクトと経過年数 | `FCity::Projects`（`FActiveProject`。鍛造の注文・出資者を含む） | 都市のセーブ（キューとは別に保存） |
| 建設計画と献策 | `FXWWorld::CityPlans`（`FWorldCityPlans`：`Cities` と `Proposed`） | セーブ版 147 から |
| 生産総帳 | `FXWWorld` の `FProductionLedger` | セーブしない（診断の証拠であって状態ではない） |

## 文字表

`zh-Hans` と `ja` の両方に同じキーがある。

| ファイル | キー | 用途 |
| --- | --- | --- |
| `Enums.csv` | `Enum.EProductionItemType.*` | 生産項目の種類名 |
| `Enums.csv` | `Enum.EProductionResult.*` | 積む・買うの失敗理由 |
| `Enums.csv` | `Enum.EProjectKind.*`（`Continuous` · `Timed`） | プロジェクトの種類名 |
| `Enums.csv` | `Enum.EProjectResult.*` | プロジェクトを掛けられない理由 |
| `Core.csv` | `Production.*`（`AtTile` · `Wonder` · `NotImplemented`） | `FProductionItem::Describe` |
| `Data.csv` | `Projects.<Id>.Name` | プロジェクトの表示名（`Projects.csv` には Id と数値だけ） |
| `Data.csv` | `LedgerReasons.Purchase` · `LedgerReasons.Project` | 購入・プロジェクトの流水の事由名 |
| `Data.csv` | `Edicts.Construct.*` · `Edicts.AdoptPlan.*` · `Edicts.Subsidize.*` | 計画まわりの勅令名（勅令側のコードが引く） |
| `Core.csv` | `Command.OneAtATime` | 首都は一度に一つ、の拒否文（コマンド側 `Commands.cpp` が引く） |

`XWCityPlans::Describe` は文字表を使わず「名前 (マス番号)」を組み立てる。

## 画面

| 画面 | 参照 | この系統から出すもの |
| --- | --- | --- |
| 都市パネル | `DocsJA/ui.md` の「都市パネル（城市面板）」の行 | 「産出と建設」ページの建物ブロック：建設中の進捗、鍛造（物・建物・出資者・残り年数）、次の計画（献策なら城主名）、未建設。ページ下に「閲覧のみ」の一文（`UI.City.FootReadOnly`） |
| 勅令書 | `DocsJA/ui.md` の「勅令書（谕令单）」の行 | 勅令「造営」「築城計画の採用」「下賜金」 |
| 奏上の冊 | `DocsJA/ui.md` の「奏上の冊（呈册页）」の行 | 城主の「造営の献策」の上奏 |
| 計画ページ | （未実装） | カードの呈現需要では都市パネルに「計画」ページ（見る・並べ替え・増減）を予定。現在は開発コマンド `XW.Plan` |
