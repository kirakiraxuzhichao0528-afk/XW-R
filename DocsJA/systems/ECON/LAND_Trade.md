# 交易路と市場（商路与集市）

<!-- AUTO:BEGIN（scripts/gen_docs_ja.py が生成。手で直さない） -->
| 項目 | 内容 |
| --- | --- |
| ID | `LAND.Trade` |
| 系統 | 経済・都市建設（`ECON`） |
| 層 | L3 |
| 実装状況 | 稼働中 |
| 中国語の原本 | `DevDocs/2-Systems/ECON/商路与集市.md` |

### 依存関係

| 方向 | 系統 ID |
| --- | --- |
| 上流（これが呼ぶ・読む） | — |
| 下流（これを呼ぶ・読む） | `DRIVE.RuleAI` |

### コードの場所

| 単位 | ファイル |
| --- | --- |
| `XWCore: World/TradeRoutes` | `Source/XWCore/Public/World/TradeRoutes.h`<br>`Source/XWCore/Private/World/TradeRoutes.cpp` |
| `XWCore: World/Market` | `Source/XWCore/Public/World/Market.h`<br>`Source/XWCore/Private/World/Market.cpp` |
| `XWCore: World/Commerce` | `Source/XWCore/Public/World/Commerce.h`<br>`Source/XWCore/Private/World/Commerce.cpp` |

### データ表（`Content/XW/Data/`）

- `Params.csv#Trade`
- `Params.csv#Market`
- `Params.csv#Commerce`

### 骨格（共有データ）との関係

| 骨格 | 読み書き |
| --- | --- |
| `BASE.Effects` | 読み |
| `BASE.Chronicle` | 読み書き |
| `YOG.Reason` | 読み書き |
| `BASE.Network` | 読み書き |
| `DRIVE.Commands` | 読み書き |
| `BASE.Errands` | 読み書き |
<!-- AUTO:END -->

## 概要

都市から商人（具体的な一人の人物）を他の都市へ送り出す交易路と、品物が流れる市場・競売会をまとめて受け持つ系統。交易路は起点都市に金貨と神性をもたらし、商人の私財を潤し、歩いた道に道路を敷き、指定すれば相手都市への浸透も積む。品物の所持は人・都市・国庫の三段階で、品物の移動はすべて市場と競売会を通る（外交は品物を交換しない）。市場は各都市の需給倍率で値が動き、競売会は世界に一つ、3 年ごとに第二価格方式で開かれる。プレイヤーは市場・競売会を眺め、勅令「買い付け」で国庫から買わせる。

## 構成要素

| 区分 | 名前 | 役割 |
| --- | --- | --- |
| 構造体 | `FTradeRoute` | 走っている交易路 1 本：`Merchant`・`HomeCity`・`TargetCity`・`State`（`ETradeLegState`：`Outbound`／`Staying`／`Returning`）・`TurnsStayed`・`TurnsTraveling`・`bPenetrate`・`TotalYielded` |
| 列挙 | `ETradeResult` | 開設できない理由：`InvalidCity`・`NotUnlocked`・`SameCity`・`AlreadyHasRoute`・`TooManyRoutes`・`NoCitizenToSend`・`Unreachable`・`Guarded`・`Embargoed`。`Closed` は列挙に残るだけで、現在どこからも返されない |
| パラメータ | `FTradeParams` / `FMarketParams` / `FCommerceParams` | `Params.csv` の `Trade`・`Market`・`Commerce` 段 |
| 交易路 | `XWTrade::CanEstablish` / `Establish` | 開設判定（経路探索まで含め、Can と Do の判断を一致させる）と開設。商人は都市に最後に籍を入れた成人 |
| 交易路 | `XWTrade::TickTradeRoutes` / `TickTradePlanning` | 毎年の往復・滞在・産出・浸透・終了処理／ルール AI がオフのときの自動計画 |
| 交易路 | `XWTrade::GetRouteGold` / `SetRoutePairHooks` / `FXWRoutePairRegistrar` | 1 本あたりの金貨の計算／外交側が通商・禁輸の判定を登録するフック（交易路から外交は呼ばない） |
| 道路 | `WalkAndPave`（`TradeRoutes.cpp` 内） | 商人が実際に歩いたマスに `FWorldMap::SetRoad` で道を敷く |
| 市場 | `XWMarket::GetListed` / `GetPrice` / `GetValue` / `GetBuyback` / `CanReach` / `IsOpenGoods` / `GetMarketsFor` | 出品一覧・売値・見積・都市の買取価格・誰がどこで買えるか |
| 市場 | `XWMarket::CheckBuy` / `Buy` / `CheckSell` / `Sell` / `CheckConsign` / `Consign` | 品物の購入・都市への売却・委託販売 |
| 市場 | `XWMarket::GetLuxuryOnSale` / `GetLuxuryPrice` / `GetStrategicPrice` / `CheckBuyLuxury` / `BuyLuxury` / `PayCity` | 珍品・戦略資源の個数売り、自費鍛造の不足分の即時購入 |
| 市場 | `XWMarket::BuyFor` / `SetHoldBack` | 勅令「買い付け」で王が国庫から買う／昇格用に出品しない理性の葉を登録するフック |
| 需給・競売 | `FWorldCommerce`（`Factors`・`Lots`・`Bids`・`NextLot`・`AuctionTurn`・`Venue`・`Held`・`VenueCity`・`Consignments`） | 世界の商業状態 |
| 需給・競売 | `FCommerceFactor` / `FAuctionLot`（`EAuctionLotKind`）/ `FAuctionBid`（`EAuctionPurse`）/ `FConsignment` | 需給倍率・出品・入札・委託 |
| 需給 | `XWCommerce::GetGoodsKey` / `GetLuxuryKey` / `GetFactor` / `NoteBought` / `NoteSold` | 品物の種類キー（`A.<品級>.<属性>`・`G.<品級>`・`B.<品級>`・`M`・`L.<資源>`）と倍率の増減 |
| 競売 | `XWCommerce::CanJoin` / `CheckSubmit` / `Submit` / `CheckBid` / `Bid` / `GetTopBid` / `GetBidOf` / `GetReserve` / `DescribeLot` | 参加資格・出品・入札・読み取り口 |
| 毎年 | `XWCommerce::TickTurn` | 年初の倍率の戻り、開催年の競売処理と次回の決定 |
| 処理順 | `XWWorld.cpp` | 各文明の決算段階で `TickTradePlanning` → `TickTradeRoutes`、その後 `XWCommerce::TickTurn` |

## 主なルール

### 交易路

| ルール | 内容 |
| --- | --- |
| 開設条件 | 文明が `Trade.TradeUnlock`（`TradeRoute`）を解放済み。2 都市間にまだ同じ路線がない。1 都市から出せる本数＝`Trade.MaxRoutesPerCity`（1）＋効果「交易路の容量」（`TradeRouteCapacity`：交易系統の建物 市場 +1・商業組合 +2・取引所 +3〔各段階の値はその段階までの合計で、足し合わせない〕、蒸気造船所 +1、構築神跡のアレクサンドリアの大灯台・パナマ運河 各 +1）。成人がいない都市は開けない（`NoCitizenToSend`）。相手が警戒中（`Guarded`）・禁輸中（`Embargoed`）・たどり着けない（`Unreachable`）なら開けない |
| 経路 | 商人本人の移動パラメータで経路探索し、途中で他の都市中心を通らない。造船所系の建物（タグ `WaterWork`）がある都市から出る場合は近海を渡れる |
| 商人 | 開設すると都市から一人抜ける。商人には任務 `Trade` が立ち、元の任務は取りやめ。交易路がどう終わっても任務を閉じる。交易中の商人は戦闘に加わらない |
| 往復 | 往路 → 目的都市に `Trade.StayTurns`（3）年滞在 → 復路。往路・復路それぞれ `Trade.MaxTravelTurns`（10）年歩いて着かなければ打ち切り。商人が死ぬ、どちらかの都市がなくなる、両国が禁輸になると、その場で切れる |
| 産出 | 滞在中の毎年、起点都市に金貨＝（`Trade.GoldPerTurn` 21.6 × 国際倍率 ＋ 効果 `TradeRouteGold`〔交易系統の建物で働く熟練の商人〕＋ 他国行きなら `ForeignTradeRouteGold`〔天然神跡の神涙の湖・金骸城 各 4〕＋ 通商の加算）×（1 ＋ `TradeRoutePct` ÷ 100〔パナマ運河・ゴールデン・ゲート・ブリッジ 各 +20%〕）。国際倍率 `Trade.InternationalMultiplier` は 2、国内は 1。あわせて神性 `Trade.FaithPerTurn`（4）× 国際倍率（パラメータ名は Faith のままだが、出るのは神性） |
| 商人の取り分 | 金貨の `Trade.MerchantShare`（0.4）が商人の私財に、残りが起点都市に入る。商人が死ねば全額都市へ |
| 浸透 | 出発前に `bPenetrate` を決めた国際路線だけ、滞在中毎年 `Trade.PenetrationPerTurn`（6）を相手都市の浸透帳簿に積む |
| 通商・禁輸 | 盟約の系統（`Pacts.cpp` の `FXWRoutePairRegistrar`）が登録したフックで判定（交易路から盟約は呼ばない）。通商中は両国間の路線 1 本あたり金貨 ＋`Pacts.MarketRouteGold`（2）（`GetRouteGold` の最後、収入倍率を掛ける前に加算）。禁輸になると新規は開けず、走っている路線もその場で切れる |
| 道路 | 商人が毎年実際に歩いたマスに道を敷く（計画だけで歩いていないマスには敷かない）。マスには「ある・ない」だけを記録し、壊れない。道の等級は世界の時代に従う（土の道・石の道・砕石の道・神工の道）。移動コストの詳細は移動の系統が持つ |
| 計画 | ルール AI がオンなら城主が命じる。オフなら `TickTradePlanning` が自動で計画（人口が `Trade.MinPopulationToSend`（6）未満の都市は出さない） |

### 市場

| ルール | 内容 |
| --- | --- |
| 見積 | `XWDiplomacy::ValueDealItem` で売り手の国の目線で見積もる。珍品は王の好悪で ×（1 ＋ 好悪 ÷ 100 × `Tastes.DealTasteSpan` 0.5）。理性の葉・宝の地図・特質＝`Diplomacy.DealItemBaseValue`（10）＋凝固した理性 × `Diplomacy.DealItemReasonValue`（0.1）。図面の写しは `Diplomacy.DealBlueprintValues`（D ～ S：45・68・100・150・225、受け手の国がすでに持つなら 0）。装備は材料費：`GoldCost`（遠古 40・古典 56・蒸気 78）＋戦略資源の個数 × `DealStrategicValue`（10）＋珍品の個数 × `DealLuxuryOwnedValue`（8）＋理性の葉の枚数 ×（10 ＋その段の葉の凝固した理性 × 0.1）。材料は鍛造のレシピ（`XWCrafting::GetRecipe`）どおりで、精製は減らした材料（戦略資源 3）、秘紋・神鋳は `Equipment.csv`（戦略資源 4・5・6）。自国に必要な者がいれば × `Diplomacy.DealNeedScale`（1.5）（自国の人に売るときは掛けない） |
| 出品物 | 都市の蔵の品物（装備・理性の葉・図面の写し・宝の地図。首都の蔵＝国庫）と委託品。昇格用に確保した理性の葉、自国の途径に合う完璧・神話の理性の葉、競売に出ている品は出さない |
| 需給倍率 | 都市ごと・品物の種類ごとに 1 つ、基準 1。その都市で 1 つ買われると × `Commerce.BuyFactor`（1.1）、売られると × `Commerce.SellFactor`（0.9）。`Commerce.FactorMin` 0.25 ～ `Commerce.FactorMax` 4 に収める。毎年年初に `Commerce.YearlyReturn`（0.5）だけ 1 に戻り、1 との差が 0.01 未満なら記録を消す |
| 売値 | 見積 × 需給倍率 ×（1 ＋ `Market.Markup` 0.2）。他国の人には `Market.ForeignMarkup`（0.3）＋ `Market.ForeignMarkupPer50`（0.3）×（−関係値 ÷ 50）を加算、加算分は 0.3 を下回らない |
| 誰が買えるか | 自国の人はどこにいても自国のどの都市の市場でも買え、品物はその場で手元に届く。同盟国の人、こちらに国境を開いている国の人も同様。その他の他国の人は買えない。例外として完璧・神話の理性の葉はどの国の人でも買える（交戦中・禁輸中は不可）。無国籍者は都市内か都市中心の隣接 1 マスにいること。支払いは自分の私財、王と城主は治める都市の蔵でも払える。他国の人には交戦中・禁輸中は売らない |
| 都市への売却 | 手元の品（装備中は不可）を自国の近くの都市へ：見積 × 需給倍率 × `Market.Buyback`（0.5）。都市の蔵の金貨が足りなければ売れない。競売に出している品、委託中の品は売れない |
| 委託販売 | `MarketConsign`：手元の理性の葉・装備・図面の写しを自国の一都市の市場に出す。売れたら売り手が `Market.ConsignSellerShare`（0.9）、残りが都市の蔵へ。品物が手元を離れたら委託は無効 |
| 珍品・戦略資源 | 首都の市場に、国庫の各珍品の `Market.LuxuryKeep`（2）超過分、各戦略資源の `Market.StrategicKeep`（12）超過分を個数で出す。買った珍品は買い手個人の持ち物（都市の金で買えば国庫）。戦略資源は買い手の国の在庫へ（無国籍者は買えない） |
| 即時購入 | 自費で鍛造するとき足りない材料は首都の市場価格でその場で買う（`XWMarket::PayCity`） |
| 買い付け | `XWMarket::BuyFor`：王が国庫で一都市の市場から予算まで買う。珍品・戦略資源は 1 個ずつ、道具は安い順。その都市で競売会があれば見積を上限に代理入札 |

### 競売会

| ルール | 内容 |
| --- | --- |
| 開催 | 世界に一つ。`Commerce.AuctionYears`（3）年ごとの年初の決算で開く（初回は 3 年目の年初）。名前は初回開催時に交易路が最も多い都市の名で、以後固定 |
| 参加者 | 王と城主のみ。自分の私財・手元の品、または治める都市の蔵（王は国庫）で参加。珍品の出品は王が国庫からのみ。珍品の購入は都市の金で（国庫に入る） |
| 出品 | 理性の葉・装備・図面の写し・宝の地図・珍品（個数）。A 級以上の図面は外に出せない（唯一でない図面は写しを作って出す）。1 人 1 回 `Commerce.AuctionLotsPerSeller`（3）件まで。開催時に品物がない、または出品者がその都市を治めていなければ無効 |
| 入札と落札 | 入札はいつでも出し直せる（0＝撤回）。最低価格＝見積 × `Commerce.AuctionReserve`（0.5）。自国の出品は買えない。開催時に金が足りない入札は数えない。第二価格方式：最高入札者が「2 番目の価格＋1 刻み（見積 × `Commerce.AuctionStep` 0.05、最低 1）」を払う（自分の入札額が上限）。入札者が 1 人なら最低価格。売り手が `Commerce.AuctionSellerShare`（0.9）、残りは開催都市の城主へ。需給倍率は動かない。自分の金で他人への贈り物として落札した場合は贈与として扱う |
| 年代記 | 開催ごとに年代記 `Auction` を 1 件（名前・成立件数・総額・最高額の品） |

### 共通

| ルール | 内容 |
| --- | --- |
| 命令 | `MarketBuy`・`MarketSell`・`MarketConsign`・`AuctionSubmit`・`AuctionBid`（気力は使わない） |
| 保存則 | 品物の場所と持ち主、金貨と珍品の持ち主が変わるだけで、理性は出入りしない |
| 世界イベント | `ItemBought`・`ItemSold`・`ItemAuctioned` |
| 作り直し予定 | カードの `refactor` は「重做」（日程未定）。2.0 では交易路がもたらす好感に上限、宝の地図の贈与・強奪、都市封鎖フックの撤去、勅令「買い付け」で人を派遣して参加、を予定（中国語原本「新设计（待落地）」、未実装） |

## 状態とセーブ

| 状態 | 置き場所 | セーブ |
| --- | --- | --- |
| 交易路の一覧 | `FXWWorld::TradeRoutes`（`TArray<FTradeRoute>`） | `TradeRoutes` |
| 浸透帳簿 | `FXWWorld::PenetrationLedger`（`TMap<FCityHandle, float>`） | `PenetrationLedger` |
| 道路 | 地図のマス（`FWorldMap::SetRoad`） | 地図と一緒にセーブ |
| 商業 | `FXWWorld::Commerce`（`FWorldCommerce`）：需給倍率・出品・入札・次の出品 Id・次回開催の年・競売会の名前と都市・開催回数・委託 | `Commerce`（セーブ版 169。170 で `VenueCity` と `Consignments` を追加） |
| 個人の珍品 | 所持の帳簿 `FXWHoldings::Luxuries`（`XWHoldings::GetOwnLuxury`・`AddOwnLuxury`・`GetOwnLuxuries`） | 所持の帳簿 `Holdings` と一緒にセーブ |
| 市場の出品 | 保存しない。都市の蔵の品物から毎回計算（キャッシュ `FListedCacheScope`） | — |

## 文字表

| ファイル（`Content/XW/Text/<zh-Hans｜ja>/`） | キー | 用途 |
| --- | --- | --- |
| `Enums.csv` | `Enum.ETradeResult.*`（12 件） | 交易路を開けない理由 |
| `Core.csv` | `Command.Market*`（12 件）・`Command.Auction*`（12 件）・`Command.Ok` | 市場・競売会の命令結果 |
| `Core.csv` | `Auction.Lot.Luxury` | 珍品の出品名 |
| `Chronicle.csv` | `Chronicle.AuctionTop`・`ChronicleText.Auction.*` | 競売会の年代記 |
| `UI_Market.csv` | `UI.Market.*`（79 件） | 市場画面 |
| `UI_City.csv` | `UI.City.RouteOut`・`UI.City.RouteIn`・`UI.City.SrcSummary` | 都市パネルの交易路欄 |

## 画面

| 画面 | 関係 |
| --- | --- |
| `DocsJA/ui.md` の「市場（集市）」の行 | 全国一枚の品目表（五組・売値・需給・委託者・自国に必要な者）と競売会タブ（出品・入札・前回）。読み取り専用。読み口は `XWMarket::GetValue`・`XWCommerce::GetTopBid`・`XWCommerce::GetBidOf` |
| `DocsJA/ui.md` の「都市パネル（城市面板）」の行 | 産出の出所に交易路の本数と、送り出し・受け入れの行 |
| `DocsJA/ui.md` の「タイル小カード（地块）」の行 | 道路の等級と橋の有無 |
| `DocsJA/ui.md` の「年代記（编年史）」の行 | 競売会の記録 |
| 地図上の交易路 | 中国語原本の呈示需要にあるが、現行 UI カードでの扱いは未確認 |
