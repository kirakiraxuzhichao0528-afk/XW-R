# 帳簿（账）

<!-- AUTO:BEGIN（scripts/gen_docs_ja.py が生成。手で直さない） -->
| 項目 | 内容 |
| --- | --- |
| ID | `YOG.Reason` |
| 系統 | 世界基盤（`WORLD`） |
| 層 | L2 |
| 実装状況 | 稼働中 |
| 中国語の原本 | `DevDocs/2-Systems/WORLD/账.md` |

### 依存関係

| 方向 | 系統 ID |
| --- | --- |
| 上流（これが呼ぶ・読む） | — |
| 下流（これを呼ぶ・読む） | — |

### コードの場所

| 単位 | ファイル |
| --- | --- |
| `XWCore: World/ReasonPool` | `Source/XWCore/Public/World/ReasonPool.h`<br>`Source/XWCore/Private/World/ReasonPool.cpp` |
| `XWCore: World/Items` | `Source/XWCore/Public/World/Items.h`<br>`Source/XWCore/Private/World/Items.cpp` |
| `XWCore: World/ItemsScratch` | `Source/XWCore/Public/World/ItemsScratch.h` |
| `XWCore: World/ItemTypes` | `Source/XWCore/Public/World/ItemTypes.h`<br>`Source/XWCore/Private/World/ItemTypes.cpp` |
| `XWCore: World/ItemContent` | `Source/XWCore/Private/World/ItemContent.cpp` |
| `XWCore: World/Holdings` | `Source/XWCore/Public/World/Holdings.h`<br>`Source/XWCore/Private/World/Holdings.cpp` |

### データ表（`Content/XW/Data/`）

- `Params.csv#Reason`
- `Params.csv#Holdings`

### 骨格（共有データ）との関係

なし
<!-- AUTO:END -->

## 概要

世界の「数えられる価値」をまとめて記帳する骨格（主線、準則 `C1-06`）。中身は三つの帳面からなる。
① 理性：世界の理性の総量は一定（`C0-01`）。人が生まれると理性池（ヨグ＝ソトースの残り）から理性容量を切り出し、死ぬと返す。残高がそのままヨグの理性で、理智線を割るとヨグは正気を失い世界は終わる。
② 道具：理性の葉・装備・特質・宝図・図面の写しなど、すべての道具を一つの登録表に置き、置き場所（城の庫・地面・身に付けている等）と凝固した理性を管理する。
③ 持ち分：金貨・神性などが国庫・都市・人の間でどう動いたかを、一件ごとに「誰から誰へ・理由」付きで記帳する。
プレイヤーには数字としては見えない（ヨグの残高は表示しない）が、「文明が栄えるほどヨグが狂う」という世界の時計そのものであり、国庫や年報の金額もすべてこの帳面から読む。

## 構成要素

### 理性（`World/ReasonPool`）

| 名前 | 種類 | 内容 |
| --- | --- | --- |
| `FReasonPool` | クラス | 理性の総量 `TotalReason` と池の残高 `Available`（どちらも `double`。外向きの値は `float`） |
| `FReasonPool::Initialize` | 関数 | 総量で初期化。開局時は全量がヨグの池にある |
| `Withdraw` / `Deposit` / `DepositExact` | 関数 | 池から取る（足りなければ残りだけ、`float` で正確に表せる数だけ渡し同じ数を引く）/ 返す / `double` で返す |
| `MoveIntoField` | 関数 | 理性を持つ `float` 欄（人の理性容量、道具の凝固理性、神の理性）に加減し、丸めの差額（≥ 0）を池に戻す |
| `AuditConservation` / `GetConservationTolerance` | 関数 | 保存の監査：\|池 + 保持分 − 総量\|。許容差は総量 × 1e-4（最低 0.01） |
| `GetDrainedRatio` | 関数 | 人などに占められた割合 |
| `FReasonPoolParams` | 構造体 | `Params.csv` の `Reason` 段 |
| `XWReason::DrawCapacityFromPool` | 関数 | 出生：その人の理性容量を池から切り出す（池が足りなければ容量はそれだけ） |
| `XWReason::ReturnAllReason` | 関数 | 死亡・献上：理性を主に信じる神（割合 `ToGodShare`）と池に分けて返す |
| `XWReason::RollReasonTraits` | 関数 | 廃止予定（理性の素質は人物テンプレートが振る） |

### 道具（`World/Items`、`World/ItemTypes`、`World/ItemContent`）

| 名前 | 種類 | 内容 |
| --- | --- | --- |
| `FItemRegistry` | クラス | 全道具の登録表（スロット再利用 + 世代番号。人・城と同じ仕組み） |
| `FItemInstance` | 構造体 | 1 件：`DefId`、`Where`、`StoredReason`（凝固した理性）、`Tier`（品級）、`Owner`（持ち主）、`Subject`（図面の写しが写した術式）、`Affixes`（詞条）、`EquipmentBonus[4]`、`SourceGod`、`bBearerMaddened` |
| `FItemLocation` / `EItemPlace` | 構造体 / 列挙 | 置き場所：`Nowhere`（作りたて・運搬中）· `City`（城の庫。首都のものが国庫）· `Tile`（地面）· `Contained`（身に宿る＝特質）· `Equipped`（装備中）· `Held`（身に帯びる＝私物） |
| `FItemDef` | 構造体 | 種類の定義：`Id`、`Category`、`Tags`、`bStorable`、`bDroppable`、`bContainable`、`bUnique`、`SlotCost` |
| `FXWItemKindRegistrar` | 構造体 | ほかの系統が自分の cpp で道具の種類を登録する口（解耦 J4） |

| 関数（`namespace XWItems`） | 何をするか |
| --- | --- |
| `Create` / `PlaceInstance` | 道具を作る |
| `Destroy` | 唯一の正しい破棄。凝固した理性を池に返す |
| `CanMoveTo` / `MoveTo` | 置き場所を移す唯一の口 |
| `ForEach` | 全道具を登録表のスロット順で走査する唯一の方法 |
| `GetAt` / `GetContainedBy` / `GetStoredIn` / `GetHeldBy` / `GetTraitsOf` / `GetLooseTraits` | 場所別・人別の取り出し |
| `GetAvailableTo` / `IsAvailableTo` | その人が使えるもの（自分が帯びている分のみ） |
| `DropAllOnDeath` | 死亡時の処理（下の「主なルール」） |
| `FindDef` / `GetAllDefs` / `GetDefsByCategory` / `GetDefsByTag` | 種類表の検索 |
| `Describe` | パネル用の全名（登録された描写を優先、無ければ「品級·名前（詞条）」） |
| `GetCapacity` / `GetUsedSlots` | 格納数（現在、都市の格納上限は設けていない） |

### 持ち分（`World/Holdings`）

| 名前 | 種類 | 内容 |
| --- | --- | --- |
| `FHolder` / `EHolderKind` | 構造体 / 列挙 | 持ち主：`World`（無から来て無へ消える側）· `Treasury`（国庫）· `City` · `Person` · `PersonAccount`（人の個人帳：帳上の神性。2.0 落地 B0-8） |
| `FLedgerEntry` | 構造体 | 1 件の流れ：`Year`、`FirstTurn`、`LastTurn`、`From`、`To`、`Yield`、`Amount`、`Reason`、`Agent`（経手人）、`bSecret`（内密）、`Count`（まとめた件数） |
| `FLedgerYearSum` | 構造体 | 古い年の合計：持ち主 × 産出 × 理由 × 年の入・出 |
| `FPersonalLuxury` | 構造体 | 個人が持つ珍品の数（1 人 1 種 1 行） |
| `FXWHoldings` | 構造体 | `Balances`（持ち主 → `FYields`）、`Entries`、`Sums`、`WalletIn` / `WalletOut`（照合用の累計）、`Luxuries` |
| `FHoldingsParams` | 構造体 | `Params.csv` の `Holdings` 段 |

| 関数（`namespace XWHoldings`） | 何をするか |
| --- | --- |
| `Get` / `GetAll` | 残高（人の神性はその人の現在の神性を読む） |
| `Transfer` | From → To（どちらも `World` でよい）。負の額は向きを入れ替える。0 で止めない（借金可） |
| `Earn` / `Spend` | 無からの入金 / 無への支出 |
| `Set` | 値を直接設定（開局・開発コマンド・シナリオ）。差額は `World` との 1 件として記帳 |
| `OfCity` | その都市の庫（首都なら国庫） |
| `MergeCapitals` | 新たに首都になった城の残高を国庫に合流（理由 `CapitalMerge`） |
| `ForEachEntry` / `GetYearFlow` | 明細の走査 / 1 持ち主 1 年の純増減と理由別内訳（内密分は除く。年報が読む） |
| `Audit` | 照合：人・城・国庫の残高合計 = 開局以来の外との出入りの差（人の神性は除く） |
| `GetOwnLuxury` / `AddOwnLuxury` / `GetOwnLuxuries` | 個人の珍品 |

## 共有データとしての使い方

ほかの系統は理性・道具・金貨や神性の残高を**自分の欄に持たず**、必ずこの帳簿の関数で読み書きする。カード頭の `write_api` は `XWItems::Create` / `Destroy` / `MoveTo` / `PlaceInstance` / `DropAllOnDeath`、`XWReason::`、`MoveIntoField`、`XWHoldings::Transfer` / `Earn` / `Spend` / `Set`。`read_api` は `XWItems::Get*` / `Find*` / `ForEach` / `CanMoveTo` / `Is*`、`XWHoldings::Get` / `GetAll` / `ForEachEntry` / `GetYearFlow` / `Audit`（前方一致で照合）。カード頭で `YOG.Reason` を読み書きすると宣言している系統カードは 37 枚。

| 使う系統 | 読む／書く | 使う関数 | 何のため |
| --- | --- | --- | --- |
| 出生（都市の成長 `CityGrowth.cpp`、文明誕生 `CivilizationBirth.cpp`、アダム `Adam.cpp`、開局 `YogStart.cpp`、世界 `XWWorld.cpp`） | 書く | `XWReason::DrawCapacityFromPool` | 生まれた人の理性容量を池から切り出す |
| 死亡（`FXWWorld::KillPerson`） | 書く | `XWReason::ReturnAllReason`、`XWItems::DropAllOnDeath` | 魂が天に昇る：一部を神へ、残りを池へ。持ち物の後始末 |
| 家族（`LAND.Family`：`Family.cpp`） | 書く | `XWItems::MoveTo` | 死亡通知の段階で私物を相続人へ（`DropAllOnDeath` より前） |
| 神託（`YOG.Oracles`：`Oracles.cpp`） | 読み書き | `ReturnAllReason`（献上は全額を神へ）、`Withdraw`、`MoveIntoField`、`XWItems::Create`、`XWHoldings::Transfer` | 献上、報酬の道具（種類番号 6 で登録）、神の理性 |
| 序列と昇格（`AGENT.Sequence`：`Sequence.cpp`） | 読み書き | `MoveIntoField`（理性の葉を取り込んで容量に）、`Deposit`、`XWItems::GetAvailableTo` | 昇格、準神の神話形態が理性を燃やす |
| 理性の葉と装備（`AGENT.Appeasement`：`AppeasementKinds.cpp`、`EquipmentTypes.cpp`、`Equipping.cpp`） | 読み書き | `FXWItemKindRegistrar`（種類番号 1・2）、`XWItems::MoveTo` | 理性の葉と装備の種類登録、装備の付け外し |
| 打造（`Crafting.cpp`） | 書く | `Withdraw`、`MoveIntoField`、`XWItems::Create`、`XWHoldings::Transfer` | 作った道具に凝固させる理性を池から取る、費用の支払い |
| 神の陥落（`DivinityFlow.cpp`） | 書く | `XWDivinityFlow::ReleaseOnFall` → `Deposit` | 神が吸った理性を全額池へ |
| 術式研究（`OUTER.Skills`：`SkillResearch.cpp`） | 書く | `FXWItemKindRegistrar`（種類番号 5） | 図面の写し |
| 産出・財政（`LAND.Yields` / `LAND.Finance`：`Revenue.cpp`、`XWWorld::TickTreasuries`） | 読み書き | `XWHoldings::Earn` / `Spend` / `Transfer` / `OfCity` | 都市の産出、維持費、上納・横領・俸禄 |
| 交易・市場・外交（`TradeRoutes.cpp`、`Market.cpp`、`Commerce.cpp`、`Diplomacy.cpp`、`Pacts.cpp`） | 読み書き | `XWHoldings::Transfer`、`XWItems::MoveTo`、`AddOwnLuxury` | 売買、取引、贈与 |
| 規則 AI・宮廷 AI（`Rules.cpp`、`AICourt.cpp`） | 読み書き | `XWHoldings::Get`、`XWItems::GetAvailableTo` ほか | 判断材料と実行 |
| 画面（`SXWHud.cpp`、`SXWYearReport.cpp`、`SXWCityPage.cpp`、`XWC3Person.cpp` ほか） | 読む | `XWHoldings::Get` / `GetYearFlow`、`XWItems::Describe` | ヘッダの金貨、年報、都市の庫、人物の持ち物 |
| 開発ツール（`XWDevCommands.cpp`、`XWConsoleCommands.cpp`） | 読み書き | `XWHoldings::Audit`、`Set` | `XW.Ledger`、長跑の照合 |

### ほかの系統が守ること

| 決まり | 内容 |
| --- | --- |
| 理性の加減は `MoveIntoField` | `float` 欄に直接 `+=` しない。丸めで端数が帳面から消える（2026-10-05 の修正） |
| 理性を置く場所は人か道具 | 新しく理性をしまう場所を作る時は、人の容量か道具の `StoredReason` にぶら下げる。そうしないと監査に映らない |
| 道具の移動は `MoveTo`、走査は `ForEach`、破棄は `Destroy` | 登録表から直接消すと理性が無から消える |
| 削除の前に返す | 人を登録表から外す前に `ReturnAllReason` と `DropAllOnDeath` を呼ぶ（外した後では持ち物が見つからない） |
| 残高は `XWHoldings` だけ | 1 件ごとに From・To・理由（`FName`、例 `CityYield`、`Salary`、`Loot`）を書く。首都の城を読み書きする時は `OfCity` で国庫に置き換える |
| 種類番号を変えない | 道具の種類の登録順（0 汎用の理性の葉 · 1 理性の葉の種類 · 2 装備 · 3 特質 · 4 宝図 · 5 図面の写し · 6 神託の報酬）が内容表の順で、`GetDefsByTag` が使う |

## 主なルール

### 理性

| ルール | 内容 |
| --- | --- |
| 帳の式 | ヨグの池 = 総量 − 生きている人の理性容量 − 神（ヨグ以外）が持つ理性 − 道具に凝固した理性。総量は不変（`C0-01`） |
| 出生と死亡 | 出生で理性容量を池から切り出す。死亡時、主に信じる神がいてヨグでなく陥落もしていなければ `Reason.SoulToGodShare`（0.5）をその神へ、残りを池へ（魂の昇天、Q-131）。主神がヨグ・主神なし・陥落済みなら全額池へ。神託の献上は割り引かずに全額をその神へ |
| 神の陥落 | 吸った理性を全額池へ（`XWDivinityFlow::ReleaseOnFall`） |
| ヨグの理性 | ヨグの `Reason` は池の残高（毎ターン同期）。理智線 `Reason.SanityLine`（100000）を割ると正気を失い、二層の障壁が同時に撤去され、一局が終わる（規則は外なる神のカード「世界の終わり」）。残高の数字は表示しない |
| 「文明が栄えるほどヨグが狂う」 | 追加の規則は無い。生きている人が多いほど池が減るだけ |
| 浮動小数 | 総量と残高は `double`。`Withdraw` は `float` で正確に表せる数だけ渡す。長跑の監査は `double` で合計し、誤差は 0.0000（許容差は誤検知防止のみ） |
| 漏れの症状 | 漏れてもエラーにはならず、誤差が 0 でなくなるだけ（例：2026-09-07、理性の葉を持ったまま死んだ人で誤差 50） |

### 道具

| ルール | 内容 |
| --- | --- |
| 置き場所 | 身に宿る（特質）· 都市の庫 · 地面のマス · 装備中 · 身に帯びる（私物） |
| 持ち主と私物 | 帯びている物の持ち主はその人。城に入る・地面に落ちる・宿ると持ち主は消える。装備しても持ち主は変わらず、外すと元の場所へ。身に帯びられるのは理性の葉・装備・図面の写しだけで、珍品・戦略資源・金貨・宝図は国庫のみ。容量制限なし |
| 私物の出どころ | 贈り物、交渉で得た物。落葉の地・探索の報酬・打造・戦利品は国庫へ（探索隊長が着服した 1 件だけは私物） |
| 使える物 | `GetAvailableTo`：自分が帯びている物だけ（首都の国庫は含まない） |
| 死亡 | 特質は殺した者の国の首都の庫へ。装備中・帯びている物は地図上なら死んだマスに落ちる（城内で死んだ場合は相続人 → なければ自国首都の国庫へ、家族系統が先に処理）。残りは地図上でなければ破棄して理性を返す |
| 格納 | 都市の格納上限は今は設けない。文明の庫＝首都の国庫。特質は首都にしか置けない。落葉の地・探索で得た物は得た瞬間に文明の庫へ |

### 持ち分

| ルール | 内容 |
| --- | --- |
| 窓口 | 金貨・神性の残高はすべて `XWHoldings` で読み書きし、一件ごとに誰から誰へ・理由を書く。都市の産出・維持費・その城の支出は城の庫へ、首都分は国庫へ。残高は負になってよい（借金） |
| 人の神性 | 人の神性はその人の現在の神性そのもの（徴兵で国庫 → 人の 1 件として記帳）。帳上の神性は `PersonAccount` に別に記す |
| まとめ記帳 | 同じ年・同じ持ち主の組・同じ理由・同じ経手人・同じ公開／内密の流れは 1 行にまとめ、`Count` に件数 |
| 明細の保持 | `Holdings.DetailYears`（5 年、仮置き）より古い分は「持ち主 × 産出 × 理由 × 年」の入・出 2 数にまとめる |
| 照合 | `XWHoldings::Audit`：人・城・国庫の残高の合計 = 開局以来の外との出入りの差（人の神性は除く）。開発コマンド `XW.Ledger` |
| 三段の間 | 上納・減額願い・中抜き・横領・俸禄・戦利品・相続・王室私庫の規則は産出のカード「三級持有」（`XWRevenue`） |

### 現在のパラメータ（`Params.csv`）

| パラメータ | 値 | 意味 |
| --- | --- | --- |
| `Reason.Total` | 2000000 | 理性の総量（数値統一調整第二組、ユーザー 11-13 決定） |
| `Reason.SoulToGodShare` | 0.5 | 死者の理性のうち主神へ行く割合 |
| `Reason.SanityLine` | 100000 | 理智線（ユーザー 11-15 第 55 問甲） |
| `Reason.InnerBarrierLiftYear` | 600 | 内側の障壁が撤去される年 |
| `Reason.WakeCount` | 4 | 地上に同時にいる外なる神がこの数でアザトースが目覚め、一局終了 |
| `Holdings.DetailYears` | 5 | 明細を残す年数 |

注記（カードとコードの差）：
- C++ の既定値（`FReasonPoolParams`：総量 300000、`SoulToGodShare` 0.3、`SanityLine` 500000、`InnerBarrierLiftYear` 1000）は `Params.csv` と違う。実行時は `Params.csv` が優先。
- 中国語カードの「出入口」にある `XWAppeasement::Roll` は現存しない。理性の葉は `XWAppeasement::MakeAtTier` で作り、呼び出し側（神託・打造など）が `Withdraw` で理性を取る。
- 中国語カードは監査の対象を「人の理性容量・人の束縛理性・道具の凝固理性」の 3 つとするが、`AuditConservation` が数えるのは「人の理性容量・道具の凝固理性・ヨグ以外の神の理性」。
- 中国語カードは持ち分を「金貨・神性・信仰」とするが、信仰の産出は 2026-11-08（D4-9）に神性へ統合済みで `EYieldType` に信仰は無い。持ち主の種類 `PersonAccount`（B0-8）と種類番号 6（神託の報酬）もカードに書かれていない。

カード頭は `refactor: 重做`：2.0 で「理性・道具・持ち分」を一枚の「帳簿」にまとめ、神性を個人帳に入れ、理性の葉を樹が毎年落とす形にする設計がある（コード変更は D8）。

## 状態とセーブ

| 状態 | 場所 | セーブ項目（`FXWWorld::SerializeState` の段） |
| --- | --- | --- |
| 理性の総量と池の残高 | `FReasonPool`（`TotalReason`、`Available`） | `ReasonPool` |
| 全道具 | `FItemRegistry`（各 `FItemInstance`。`Subject` はセーブ版 169 から） | `Items` |
| 持ち分の帳 | `FXWHoldings`（`Balances`、`Entries`、`Sums`、`WalletIn` / `WalletOut`、`Luxuries`。`MergeIndex` はセーブしない、ロード後に作り直す） | `Holdings`（セーブ版 136 から） |

ターン処理は持たない。出生・死亡・昇格・献上・神の陥落・売買のたびにその場で記帳する。道具の拾得（`XWEquip::TickPickup`）や地面の資源（`XWResources::TickGroundLoot`）は文明結算の段で動く。

## 文字表

| ファイル | キーの接頭辞 | 内容 |
| --- | --- | --- |
| `Content.csv` | `Item.`（`Item.Appeasement.Generic`、`Item.TreasureMap`、`Item.BlueprintCopy` など） | 汎用の理性の葉・宝図・図面の写しなどの名前 |
| `Core.csv` | `Item.Missing`、`Item.Equipment` | 道具が見つからない時の表示、装備の全名 |
| `Panels.csv` | `PersonPanel.SlotNote` | 道具名の注記 |
| `Data.csv` | `LedgerReasons.<理由>` | 帳の理由の表示名（ヘッダ・年報の内訳で使う） |

`zh-Hans` と `ja` の両方にある。理性池そのものは数字を見せないので文字を持たない。

## 画面

| 画面 | 何を読むか |
| --- | --- |
| `DocsJA/ui.md` の『ヘッダ・警報行（顶栏）』の行 | 国庫の金貨、前年の純増減、私庫、理由別の内訳（`GetYearFlow`） |
| `DocsJA/ui.md` の『年報（年报）』の行 | 神性・金貨の 1 年の純増減と理由別内訳 |
| `DocsJA/ui.md` の『都市パネル（城市面板）』の行 | 城の庫・年の帳・所蔵品 |
| `DocsJA/ui.md` の『人物パネル（人物面板）』の行 | 装備・特質・身に帯びた物 |

ヨグの残高は数字で出さない。正気の度合いは神託の口調、凶兆、理性の樹の色（樹身が紫に寄り、天の枝が明滅する。地図レンダラが毎ターン読む）で伝える（中国語カード「呈现需求」）。
