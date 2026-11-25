# 画面一覧（新インゲーム UI「C3」）

新 UI（C3）はエンジン内の Slate で作られ、`Source/XW/Private/UI/C3/` にある。画面はすべて `SXWLayerHost`（ビューポートに 1 つだけ載るホスト）の 5 層のどれかに積まれる。下から順に Resident（常駐層：ヘッダ・ナビ）、Page（整頁層）、Panel（パネル層：読み取り専用パネル、背景を暗くする）、Card（弾窓層：小カード・通知）、Modal（モーダル層：全画面の横断幕・確認）。ホバー説明・名詞の説明・右クリックメニューはそのさらに上に出る。Esc は先にメニューと説明を閉じ、次にモーダル、次に一番上の層を閉じる。画面は設計寸法 1600 × 900 を min(高さ / 900, 幅 / 1600) で等倍拡縮する（`SXWLayerHost::DesignScale`）。

旧ウェブ UI は C3 のステップ 26 で削除済みで、旧メニューへ戻す切り替えもない。開発用コマンド `XW.UI.Show <名前>`（`XWC3Commands.cpp`）は引数なしで使い方を表示し、`XW.UI.Show Close` で C3 の層を丸ごと外す。ほかに `XW.UI.Board [Court]`（スタイルボード）、`XW.UI.Lang <zh-Hans | ja>`（文字表とフォントの言語切り替え）、`XW.UI.Sweep <ラベル> [quit] [接頭辞]`（`XWC3Sweep.cpp`。C3 の全画面を `XW.UI.Show` と同じ手順で順に開き、ゲームのビューポートだけを `Saved/XW/Sweep/<ラベル>/` に撮る画面巡検）がある。巡検は 1 枚ごとに前もってコマンドを走らせて状態を整える（元老院は臨世に入る前に `XW.Inst.Found` で立てる、観戦の前に `XW.Battle.Sample` で見本の戦いを記録する、神託の結果の前にカードを差し替えて権能で達成させる）。新しい開局は 5 年進めても祈願が届かないため、祈願を要する「その他の文書」は巡検では撮れない。

画面名は「日本語名（中文カード名）」の形で書く。画面カードは `DevDocs/3-Art/UI/` にある中国語の原本。

## 常駐層

| 画面名 | 表示内容 | 開き方 | コード | 文字表 | 画面カード |
| --- | --- | --- | --- | --- | --- |
| ヘッダ・警報行（顶栏） | 年と時代・次の臨世までの年数と神託・国庫の金貨と神性・科学の星・地上の外神の数、警報行（交戦・城包囲・飢餓など）。左ナビ 8 項目（年報・人物・教廷・外交・星位図・任務・市場・年代記。8 項目とも接続済み）、祈願欄、世界の動き、「この一年を終える」。 | `XW.UI.Show Hud [Compact\|Report\|Full]`、`HudClose`。ゲーム本編は開局後・ロード後に自動で開く（Enter で年を進める）。 | `Source/XW/Private/UI/C3/SXWHud`<br>`Source/XW/Private/Game/XWDemoPlayerController`<br>`Source/XW/Private/Game/XWDemoPlayerControllerMap` | `UI.csv`：`UI.Hud.`<br>`Data.csv`：`LedgerReasons.` | [顶栏.md](../DevDocs/3-Art/UI/顶栏.md)<br>[局内界面.md](../DevDocs/3-Art/UI/局内界面.md) |
| 権能欄・右クリックメニュー（权能栏与右键菜单） | 権能欄（全知・遍在・究極権能の万門帰一。アダムが囚われている間はアダムの貸与として万子同感・血脈牽引も並ぶ）、地図の右クリックメニュー（人・城・タイル）、万門帰一の操作（二つの地を選ぶ → 説明カード → 予覧カード → 発動）。 | `XW.UI.Show MapMenu <タイル>`、`AllGates [甲] [乙]`、`AllGatesCancel`。地図で右クリック、ヘッダ右下の権能欄。 | `Source/XW/Private/UI/C3/XWC3Menus`<br>`Source/XW/Private/UI/C3/SXWAllGates` | `UI_Powers.csv`：`UI.Powers.` / `UI.Menu.` / `UI.AllGates.` | [权能栏与右键菜单.md](../DevDocs/3-Art/UI/权能栏与右键菜单.md) |
| レンズ切り替え（透镜） | 左下の 4 ボタン（地図・改良・信仰・仕事）と凡例。 | `XW.UI.Show Lens <Map\|Improve\|Faith\|Work>`、`LensLegend`。左下のボタン。 | `Source/XW/Private/UI/C3/SXWLensBox`<br>`Source/XW/Private/UI/XWLens.cpp` | `UI_Overlay.csv`：`UI.Overlay.` | [透镜.md](../DevDocs/3-Art/UI/透镜.md) |
| 大事カード（大事弹卡） | 一年の間に起きた大事（城の喪失・外神降臨・宣戦など）を年報の前に 1 枚ずつ表示。 | `XW.UI.Show Events [ターン]`、`EventCard <種類>`（`WarOnUs` は本物の記録がなければ見本を組み立てる。別国が一つもなければ出せない）。年を終えた直後に自動。 | `Source/XW/Private/UI/C3/SXWEventCards` | `UI.csv` / `UI_Banner.csv`：`UI.Events.` | [大事弹卡.md](../DevDocs/3-Art/UI/大事弹卡.md) |
| 年報（年报） | 終えた一年の読み取り値（次の臨世・神託・神性・金貨）、台帳、緊急事項（火山など。左クリックでそのタイルへカメラを移す）。 | `XW.UI.Show YearReport [ターン]`、`YearPage.<n>`。ナビ「年報」、年の終わりに自動。 | `Source/XW/Private/UI/C3/SXWYearReport` | `UI.csv`：`UI.YearReport.`<br>`Data.csv`：`LedgerReasons.` | [年报.md](../DevDocs/3-Art/UI/年报.md) |

## 臨世

| 画面名 | 表示内容 | 開き方 | コード | 文字表 | 画面カード |
| --- | --- | --- | --- | --- | --- |
| 臨世の外殻（临世外壳） | 臨世の枠（段の進行・回数・左下のボタン）、入口ページ、入場確認、教育（ガイド）、終了確認、横断幕。 | `XW.UI.Show Court`、`Guide`、`CourtEntry`、`CourtEnd`、`CourtBanner`、`RackFold`。ヘッダの「第 N 次臨世に入る」。 | `Source/XW/Private/UI/C3/SXWCourtShell`<br>`Source/XW/Private/UI/C3/SXWCourtHub`<br>`Source/XW/Private/UI/C3/SXWCourtDialogs`<br>`Source/XW/Private/UI/C3/SXWGuide`<br>`Source/XW/Private/UI/C3/XWC3Court` | `UI.csv`：`UI.Court.` / `UI.Tutorial.` / `UI.Common.` / `UI.Key.`（教育の手順はデータ表 `Tutorial.csv`） | [临世外壳.md](../DevDocs/3-Art/UI/临世外壳.md) |
| 神託ページ（神谕页） | 臨世第 1 段。前回のカードの結果、新しいカード、やり方、入れ替え。 | `XW.UI.Show Oracle`、`OracleCard`、`OracleHover`、`OracleReveal`、`OracleRevealFlip`。臨世の第 1 段。 | `Source/XW/Private/UI/C3/SXWOraclePage`<br>`Source/XW/Private/UI/C3/SXWOracleReveal` | `UI.csv`：`UI.Oracle.` / `UI.OracleReveal.`<br>`Data.csv`：`OracleItems.` / `OracleArcana.` / `OracleRewards.` | [神谕页.md](../DevDocs/3-Art/UI/神谕页.md) |
| 奏上の冊（呈册页） | 臨世第 2 段。今回届いた祈願の一覧・緊急度・差出人、全文を見る奏上紙。 | `XW.UI.Show Memorials`、`Petition [スレッド]`、`MemorialsHover`。臨世の第 2 段。 | `Source/XW/Private/UI/C3/SXWMemorialsPage`<br>`Source/XW/Private/UI/C3/SXWPetitionPaper` | `UI.csv`：`UI.Memorials.`<br>`Core.csv`：`MemorialCauses.` / `Memo.` | [呈册页.md](../DevDocs/3-Art/UI/呈册页.md) |
| 文書の裁可（批阅文书页） | 祈願を 1 件ずつ印で処理する書案。年の途中の突発祈願にも使う。 | `XW.UI.Show Docs [スレッド]`、`DocsHover.<Act>`、`DocsPick.<Act>`、`DocsOthers`、`DocsStamp`、`DocsYear`。入口ページ「文書の裁可」、右の祈願欄。 | `Source/XW/Private/UI/C3/SXWDocsPage` | `UI.csv`：`UI.Docs.`<br>`Data.csv`：`CaseActions.` | [批阅文书页.md](../DevDocs/3-Art/UI/批阅文书页.md) |
| 評議の卓（群聊工作台） | 評議会・謁見・密室の小議が共用するグループチャット窓（指名・表情・引用・文書の提示・裁決）。発言は 5 種の言い方（説得・約束・威嚇・探り・慰撫）で出す。大モデルが有効で鍵があれば相手の「入力中……」の後に返答が届き、無効・鍵なし・時間切れでは規則のテンプレート文がその場で返る。 | `XW.UI.Show Council`、`Summons`、`SmallCouncil`、`Talk`、`TalkMenu.<n>`、`TalkPick.<n>`、`TalkStep.<n>`、`CouncilOpen`。 | `Source/XW/Private/UI/C3/SXWTalkWindow`<br>`Source/XW/Private/UI/C3/SXWTalkPages` | `UI.csv`：`UI.Talk.`<br>`Data.csv`：`CaseActions.` | [群聊工作台.md](../DevDocs/3-Art/UI/群聊工作台.md) |
| 勅令書（谕令单） | 勅令を下す 4 段の書面（完全版：門類 → 種類 → 対象と担当者 → 発布）と簡易版、密令、神戦・遠征の編成。開拓系の 5 種（建城・出征・探査・探索点・神跡踏破）は第 3 段で規則 AI の候補を並べ、先頭を推薦として既定で選ぶ。勅令「造営」は種類・項目・タイルを選ぶ欄がなく、区域・建物・構築神跡・改良のどれもプレイヤーの画面からは下せない（挂起 Q-235、画面の作り直しで扱う）。 | `XW.UI.Show Edict`、`EdictBrief <Id>`、`EdictStep.<n>`、`EdictGate.<Gate>`、`EdictPick.<Id>`、`SecretOrder`、`GodWar [神]`、`GodWarSend`。外殻左下「勅令」、文書の裁可「修正して承認」、評議の裁決、神託の浮き札「処理へ」、入口ページ「密令」。 | `Source/XW/Private/UI/C3/SXWEdictSheet`<br>`Source/XW/Private/UI/C3/SXWGodWarTeam` | `UI.csv`：`UI.Edict.`<br>`UI_GodWar.csv`：`UI.GodWar.`<br>`Data.csv`：`EdictGates.` / `EdictKinds.` / `Edicts.` | [谕令单.md](../DevDocs/3-Art/UI/谕令单.md) |

## パネル

| 画面名 | 表示内容 | 開き方 | コード | 文字表 | 画面カード |
| --- | --- | --- | --- | --- | --- |
| 人物パネル（人物面板） | 一人の身分・才能（12 歳の定型前は性格を出さない）・人心（心の声と隠し事）・家系図。 | `XW.UI.Show Person [人] [Heart]`、`Family <人>`。人名リンク、右クリックメニュー、ナビ「人物」（化身自身のパネル）。 | `Source/XW/Private/UI/C3/XWC3Person`<br>`Source/XW/Private/UI/C3/XWC3Fold` | `UI_Person.csv`：`UI.Person.`<br>`Data.csv`：`RelationReason.` | [人物面板.md](../DevDocs/3-Art/UI/人物面板.md) |
| 都市パネル（城市面板） | 一つの城の読み取り専用パネル。3 ページ（産出と造営・城中の人と民心・城防と災害）に折り畳みブロック（産出の出所・城庫と年の帳簿・改良・建物・攻略後の処置・民心・今年の仕事・食糧と増加・囚われた人・災害・城防）。別国の城は情報が「内政」に届かなければ「不明」。プレイヤーは生産の手配・購入をしない（指令層が `Command.UseEdict` で拒み、首都の生産は城主が手配する）。勅令「造営」「造営計画の採用」「都市への拠出」から入る導線への作り替えは挂起 Q-236。 | `XW.UI.Show City [城番号] [ページ 1〜3]`、`CityBlock <ブロック>`（引数なしは自国の首都）。城名リンク、右クリックメニュー「都市を見る」。 | `Source/XW/Private/UI/C3/SXWCityPage` | `UI_City.csv`：`UI.City.` | [城市面板.md](../DevDocs/3-Art/UI/城市面板.md) |
| 教廷（教廷） | 機構と神官、国策、派閥と領主の読み取り専用パネル。 | `XW.UI.Show Regime [Institutions\|Policies\|Factions] [機構 Id]`、`RegimeClose`。ナビ「教廷」、任務パネルの「機構の年次職務」。 | `Source/XW/Private/UI/C3/SXWRegimePanel`<br>`Source/XW/Private/UI/C3/XWC3ReadPanel` | `UI_Regime.csv`：`UI.Regime.`<br>`UI_Read.csv`：`UI.Read.` | [教廷.md](../DevDocs/3-Art/UI/教廷.md) |
| 任務（差事） | 勅令による任務と機構の年次職務の進捗。 | `XW.UI.Show Errands [任務 Id]`。ナビ「任務」。 | `Source/XW/Private/UI/C3/SXWErrandsPanel` | `UI_Errands.csv`：`UI.Errands.` | [差事.md](../DevDocs/3-Art/UI/差事.md) |
| 外交パネル（外交面板） | 諸国の関係図と戦事。 | `XW.UI.Show Diplomacy [Nations\|Wars] [文明番号]`、`DiplomacyTip`。ナビ「外交」、国名リンク。 | `Source/XW/Private/UI/C3/SXWDiplomacyPage` | `UI_Diplo.csv`：`UI.Diplo.` | [外交面板.md](../DevDocs/3-Art/UI/外交面板.md) |
| 観戦（观战） | 戦事の観戦と結果。 | `XW.UI.Show Battle [番号]`、`BattleResult [番号]`（新しい開局では戦いがないので、先に `XW.Battle.Sample` で見本を記録する）。外交の戦事、年代記の戦事行の「観戦」。 | `Source/XW/Private/UI/C3/SXWBattleView` | `UI_GodWar.csv`：`UI.Battle.` | [观战.md](../DevDocs/3-Art/UI/观战.md) |
| 星位図（星位图） | 科学・文化の二本の幹、葉の枝と実の枝。 | `XW.UI.Show Stars [星 Id または階]`、`StarsCourt [星 Id]`。ナビ「星位図」、臨世ヘッダの星アイコン。 | `Source/XW/Private/UI/C3/XWC3Stars` | `UI_StarChart.csv`：`UI.Stars.` | [星位图.md](../DevDocs/3-Art/UI/星位图.md) |
| 年代記（编年史） | 自国が知る年代記を臨世ごと・年ごとに分けた一覧。 | `XW.UI.Show Chronicle [All\|Civ\|Person\|World\|God\|War\|Story\|Top] [ターン]`。ナビ「年代記」。 | `Source/XW/Private/UI/C3/SXWChroniclePanel` | `UI_Chronicle.csv`：`UI.Chronicle.` | [编年史.md](../DevDocs/3-Art/UI/编年史.md) |
| 市場（集市） | 財貨の一覧とオークション。 | `XW.UI.Show Market [Goods\|Auction] [出品 Id]`。ナビ「市場」。 | `Source/XW/Private/UI/C3/SXWMarketPanel` | `UI_Market.csv`：`UI.Market.` | [集市.md](../DevDocs/3-Art/UI/集市.md) |
| 探索点と神跡（探索点与神迹） | 知られた神跡、宝図のある落葉の地、根の下のアダムの檻と外神の残骸。 | `XW.UI.Show Explore [探索点 Id\|Leaf <タイル>\|Root]`。 | `Source/XW/Private/UI/C3/SXWExplorePanel` | `UI_Explore.csv`：`UI.Explore.` | [探索点与神迹.md](../DevDocs/3-Art/UI/探索点与神迹.md) |
| タイル小カード（地块） | 地図上の 1 マスの横に出る小カード。 | `XW.UI.Show Tile <タイル> [Omni]`、`TileClose`。地図の右クリック「タイル」。 | `Source/XW/Private/UI/C3/SXWTileCard` | `UI_Tile.csv`：`UI.Tile.`<br>`UI_Explore.csv`：`UI.Explore.` | [地块.md](../DevDocs/3-Art/UI/地块.md) |
| 告示・時代横断幕（布告） | 画面中央の告示カード（キューは操作コントローラが持ち、「第 n / m 条」で順に出す）と、新時代に入る横断幕（年の結算の後、大事カードより先に出る）。出した告示は Id だけを記録し（「一局一回」の判定用、セーブの摘要に入る）、見返す画面はない。年代記からの告示は種類表で「出す」とした、プレイヤーに見える記録だけで、神の注視は告示に出ない。 | `XW.UI.Show Notice <告示 Id>`、`EraBanner [時代]`。年の結算後に自動。 | `Source/XW/Private/UI/C3/SXWNoticeCard`<br>`Source/XW/Private/UI/C3/SXWEraBanner`<br>`Source/XW/Private/Game/XWDemoPlayerController`<br>`Source/XW/Private/Game/XWDemoPlayerControllerNotices`<br>`Source/XW/Private/UI/XWNoticeText.cpp`<br>`Source/XW/Private/Game/XWNoticeLog` | `UI_Banner.csv`：`UI.Notice.` / `UI.Era.` | [布告.md](../DevDocs/3-Art/UI/布告.md) |
| 物語ページ（剧情界面） | オープニング・対話・顧問の 3 種の物語画面（殻のみ。物語エンジンは既定で無効なので本編では出ない。頁の順と選択はコントローラの物語セッションが管理）。 | `XW.UI.Show Story <物語 Id>`（`XW.Story.Play` と同じ予覧、記録に入らない）。 | `Source/XW/Private/UI/C3/SXWStoryPage`<br>`Source/XW/Private/Game/XWDemoPlayerController`<br>`Source/XW/Private/Game/XWDemoPlayerControllerNotices` | `UI_Banner.csv`：`UI.Story.` | [剧情界面.md](../DevDocs/3-Art/UI/剧情界面.md) |

## 外殻（メニュー・設定・セーブ）

| 画面名 | 表示内容 | 開き方 | コード | 文字表 | 画面カード |
| --- | --- | --- | --- | --- | --- |
| メインメニュー・ポーズ・クレジット（主菜单） | 起動後の最初の画面、局内 Esc のポーズメニュー、クレジット。 | `XW.UI.Show MainMenu`、`Pause`、`Credits`。起動時・ゲーム中 Esc。 | `Source/XW/Private/UI/C3/SXWShellPages`<br>`Source/XW/Private/UI/C3/XWC3Shell` | `UI_Shell.csv`：`UI.Shell.` / `UI.Credits.` | [主菜单.md](../DevDocs/3-Art/UI/主菜单.md) |
| 設定（设置） | 画面・インターフェース・ゲーム・モデル・キーの 5 タブ（画面：解像度・ウィンドウモード・画質・垂直同期。インターフェース：言語・UI 拡縮・高速アニメ・心の声の吹き出し 2 段階。ゲーム：自動セーブ・新手ガイド。モデル：オン・オフ・答える言語・接続先・鍵）。 | `XW.UI.Show Settings [Display\|Interface\|Game\|Model\|Keys]`。メインメニュー・ポーズメニューから。 | `Source/XW/Private/UI/C3/SXWShellPages`<br>`Source/XW/Private/UI/C3/XWC3Shell` | `Settings.csv`：`Settings.`<br>`UI_Shell.csv`：`UI.Settings.` | [设置.md](../DevDocs/3-Art/UI/设置.md) |
| セーブページ（存档页） | 手動セーブの作成・上書き。 | `XW.UI.Show Save`。ポーズメニュー「保存」。 | `Source/XW/Private/UI/C3/SXWShellPages`<br>`Source/XW/Private/UI/C3/XWC3Shell` | `Menu.csv`：`SavePage.`<br>`UI_Shell.csv`：`UI.Saves.` | [存档页.md](../DevDocs/3-Art/UI/存档页.md) |
| ロードページ（读档页） | セーブの一覧と読み込み。 | `XW.UI.Show Load`。メインメニュー・ポーズメニュー「読み込み」。 | `Source/XW/Private/UI/C3/SXWShellPages`<br>`Source/XW/Private/UI/C3/XWC3Shell` | `UI_Shell.csv`：`UI.Saves.` | [读档页.md](../DevDocs/3-Art/UI/读档页.md) |
| スタイルボード（界面风格） | 共用部品を一枚に並べた開発用の見本（第 2 ページは C3 各段で追加した部品）。 | `XW.UI.Board [Court]`、`XW.UI.Show Board`、`BoardCourt`、`BoardMenu`。画面巡検は `XW.UI.Sweep`。 | `Source/XW/Private/UI/C3/SXWStyleBoard`<br>`Source/XW/Private/UI/C3/SXWLayerHost`<br>`Source/XW/Private/UI/C3/XWTheme`<br>`Source/XW/Private/UI/C3/XWC3Widgets`<br>`Source/XW/Private/UI/C3/XWC3Commands`<br>`Source/XW/Private/UI/C3/XWC3Sweep`<br>`Source/XW/Private/UI/XWStyle.cpp`<br>`Source/XW/Private/UI/XWWidgets.cpp` | `UI.csv`：`UI.Board.` / `UI.Common.` | [界面风格.md](../DevDocs/3-Art/UI/界面风格.md) |

## 開局・結局

| 画面名 | 表示内容 | 開き方 | コード | 文字表 | 画面カード |
| --- | --- | --- | --- | --- | --- |
| 開局ウィザード（开局向导） | 新ゲームのページ式ウィザード：地図生成パラメータと見た目、プレビュー、首都選びへ。 | `XW.UI.Show NewGame [Map\|Look]`。メインメニュー「新しいゲーム」。 | `Source/XW/Private/UI/C3/SXWNewGamePage`<br>`Source/XW/Private/UI/C3/XWC3Wizard` | `Menu.csv`：`NewGameWizard.` / `MapGenPage.`<br>`UI_NewGame.csv`：`UI.NewGame.` | [开局向导.md](../DevDocs/3-Art/UI/开局向导.md) |
| 首都選び（选首都） | 候補地の表示と選択。 | `XW.UI.Show Capital [1〜5]`（選択中のみ）。開局ウィザードの次の段。 | `Source/XW/Private/UI/C3/SXWNewGamePage` | `UI_NewGame.csv`：`UI.Capital.` | [选首都.md](../DevDocs/3-Art/UI/选首都.md) |
| 結末と本朝史（结局） | 世界の終わりの結末横断幕と、本朝史の 2 画面。 | `XW.UI.Show Ending [原因] [History]`。世界が終わると自動（`OpenGameOver`）。 | `Source/XW/Private/UI/C3/SXWEnding` | `UI_Ending.csv`：`UI.Ending.` | [结局.md](../DevDocs/3-Art/UI/结局.md) |
| 工房（工坊） | 出生プールの人物の一括生成と管理（Slate ページ。`UI/` 直下にあり C3 ではない）。 | メインメニュー「工房」。 | `Source/XW/Private/UI/SXWWorkshopPage.cpp` | なし（`UI/` 直下のため専用表を持たない） | [工坊.md](../DevDocs/3-Art/UI/工坊.md) |
| キャラクター工房（角色工坊） | 能力値と外観を調整して立ち絵を作る別レベル（`L_XWMakerStage`）。 | 工房ページから入る。 | `Source/XW/Private/CharacterMaker2D/SXWCharacterMakerPanel.cpp`<br>`Source/XW/Private/CharacterMaker2D/XWCM2DMakerGameMode.cpp`<br>`Source/XW/Private/CharacterMaker2D/XWMakerStageGameMode.cpp`<br>`Source/XW/Private/CharacterMaker2D/XWCharacterOrbitPawn.cpp` | `CharacterMaker.csv`：`CharacterMaker.` / `Maker.` | [角色工坊.md](../DevDocs/3-Art/UI/角色工坊.md) |

## 地図

地図そのものに重なる部品は `Source/XW/Private/UI/` 直下にあり、C3 の層ホストには載らない。

| 部品 | 内容 | 開き方 | コード | 文字表 | 画面カード |
| --- | --- | --- | --- | --- | --- |
| 地図ラベル層（地图叠加层） | 城のバナーと浮かぶ文字 | 常時 | `Source/XW/Private/UI/SXWMapLabelLayer.cpp` | `UI_Overlay.csv`：`UI.Overlay.`<br>`Game.csv`：`MapLabel.` | [地图叠加层.md](../DevDocs/3-Art/UI/地图叠加层.md) |
| タイル強調層 | 選択・範囲のタイルの強調（色の約束はホバー・選択・移動・攻撃・配置・不可・交戦区域・全知で見通している一帯（淡紫、塗りつぶし）の各色） | 地図の選択に追従 | `Source/XW/Private/UI/SXWTileHighlightLayer.cpp`<br>`Source/XW/Public/UI/XWMapHighlights.h` | なし | 同上 |
| 資源マーカー層・産出アイコン層 | 資源と産出の記号（既定で無効） | 開発コマンド `XW.TileIcons` | `Source/XW/Private/UI/SXWTileResourceLayer.cpp`<br>`Source/XW/Private/UI/SXWTileYieldLayer.cpp` | なし | 同上 |
| 心の声の吹き出し | 人物の頭上の吹き出し | 常時（設定で 2 段階） | `Source/XW/Private/UI/SXWVoiceBubbles.cpp` | `Voice.csv` | 同上 |
| レンズ（透镜） | 地図の着色（地図・改良・信仰・仕事） | 左下の 4 ボタン、`XW.UI.Show Lens <名前>` | `Source/XW/Private/UI/XWLens.cpp` | `UI_Overlay.csv` | [透镜.md](../DevDocs/3-Art/UI/透镜.md) |
