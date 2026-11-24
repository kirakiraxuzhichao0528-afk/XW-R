# 人物特性（角色词条）

<!-- AUTO:BEGIN（scripts/gen_docs_ja.py が生成。手で直さない） -->
| 項目 | 内容 |
| --- | --- |
| ID | `BASE.PersonaTags` |
| 系統 | 社会（`SOCIETY`） |
| 層 | L3 |
| 実装状況 | 一部実装 |
| 中国語の原本 | `DevDocs/2-Systems/SOCIETY/角色词条.md` |

### 依存関係

| 方向 | 系統 ID |
| --- | --- |
| 上流（これが呼ぶ・読む） | — |
| 下流（これを呼ぶ・読む） | `BASE.Story` |

### コードの場所

| 単位 | ファイル |
| --- | --- |
| `XWCore: World/PersonaTags` | `Source/XWCore/Public/World/PersonaTags.h`<br>`Source/XWCore/Private/World/PersonaTags.cpp` |

### データ表（`Content/XW/Data/`）

- `PersonaTags.csv`
- `Params.csv#PersonaTags`

### 骨格（共有データ）との関係

| 骨格 | 読み書き |
| --- | --- |
| `BASE.Effects` | 読み書き |
| `BASE.Network` | 読み書き |
| `YOG.Reason` | 読み |
<!-- AUTO:END -->

## 概要

一人の人物に付く数枚の短い札（人物特性）。人柄・出自・経歴を一目で読ませるとともに、物語の人選、規則 AI、大規模言語モデルのプロンプトに渡すパラメータになる。
12 歳の年に出自 1 枚とランダム 2 枚が定まり、後天の特性は経歴の回数が線に届くと年頭に付く。効果は効果骨格（出所の種類 `PersonaTag`）を通して小幅に効く。
書き込み型（人物に保存する）のほか、熟練者・異化・準神の称号・神の恩寵・神の注視は計算で求めて特性として表示する（恩寵と注視は隠し特性）。

## 構成要素

### データ構造（`Source/XWCore/Public/World/PersonaTags.h`）

| 名前 | 中身 |
| --- | --- |
| `FPersonaTagParams` | `Params.csv` の PersonaTags 段：`WeightCommon` / `WeightUncommon` / `WeightRare`（三段階の抽選重み）、`RandomCount`（ランダム特性の枚数）、`RichGold`（出自「商家」の金貨の線） |
| `EPersonaTagKind` | `Origin`（出自）・`Random`（ランダム）・`Acquired`（後天） |
| `FPersonaTagDef` | `PersonaTags.csv` の 1 行：`Id`、`Kind`、`Weight`（`Tier` から決まる）、`Polarity`（Good / Bad / Mixed）、`Condition` / `ConditionArg` / `ConditionCount`、`Effects`（`FModifierEntry` の配列）、`Lifespan`（得たときの寿命の増減）、`Name` |
| `XWPersonaTags::FDisplayedTag` | 画面に出す 1 枚：`Id`、`Name`、`Polarity`、`bHidden`（隠し特性。心の声を聴いたときだけ見える） |

### 関数（`namespace XWPersonaTags`）

| 関数 | 役割 |
| --- | --- |
| `GetAll` / `Find` / `GetKindId` | 表の読み出し（初回に `PersonaTags.csv` を読む） |
| `TickYear` | 年頭（年齢加算の後）：未抽選の成人に抽選、後天特性の判定、「毎年の驚懼」の書き込み |
| `GetDisplayed` | 表示する特性の一覧：書き込み型＋計算型（`Adept` / `Mutation` / `Title`、`bShowHidden` のとき `Gazed` / `Boon`）。人物パネルと大規模言語モデルの人物設定が読む |
| `Grant` | 書き込み型を 1 枚付ける（既にあれば付けない）。寿命の効果はその場で `LifespanLost` に書く |
| `Reroll` | 引き直し：出自とランダムを外して 12 歳の手順で抽き直す。後天は残す。未定型の人は対象外 |
| `MoodFactor` | 心境を加えるときの倍率：悲嘆は 1 ＋（`GriefPct` ＋ `MoodSwingPct`）%、憤怒・驚懼は 1 ＋ `MoodSwingPct`% |
| `DescribeWorld` | 全世界で各特性を何人が持つか（長時間シミュレーションの末尾ログ `[XW.Persona]`、開発コマンド `XW.PersonaTags`） |

### 処理の流れ

| 段階 | 内容 |
| --- | --- |
| 年頭 | `XWAging::Tick`（年齢加算）の直後に `XWPersonaTags::TickYear`（`XWWorldTurn.cpp`） |
| 抽選（内部 `Roll`） | `bPersonaRolled` を立て、出自候補を `OriginHolds` で絞り `PickWeighted` で 1 枚、外れたら `Fallback` 行。ランダムは `RandomCount` 枚を重複なしで |
| 効果の提供（内部 `Provide`） | 効果骨格の提供者として登録（`FXWModifierProviderRegistrar`）。人物を読むときに持っている書き込み型の `Effects` を出所 `PersonaTag` で返す |
| 外部からの呼び出し | 神託の褒賞アイテム「再生の種」（`Oracle.Reroll`）を使うと `Reroll`（`Oracles.cpp`） |
| 外部からの読み取り | 物語の条件 `<役>.Tag.<Id>`（`StoryTable.cpp`）、大規模言語モデルの人物設定（`ModelDesk.cpp` の `TagLine`）、人物パネル（`XWC3Person.cpp`） |

## 主なルール

| ルール | 内容 |
| --- | --- |
| 表 | `PersonaTags.csv`：出自 32 行、ランダム 28 行、後天 32 行。名前は暫定名、数値は仮置き |
| いつ抽くか | 年頭、年齢加算の後。成人（`LifeStage.AdultAge` ＝ 12）で、まだ抽いていない人が 1 回だけ抽く（満 12 歳の年。開局時に成人の人は最初の年頭）。主人公と怪物は抽かない |
| 出自 1 枚 | そのときの家庭を読み、条件の合う行から段階の重みで 1 枚：普通 `WeightCommon` ＝ 2.25、珍しい `WeightUncommon` ＝ 1.5、希少 `WeightRare` ＝ 1。どれも合わなければ `Fallback`（平民） |
| 出自の条件 | `ParentKing`（父か母が王）・`ParentGovernor`（城主）・`ParentCraft:<技芸>`（その技芸の持ち場）・`ParentRank:<序列>`・`ParentForeignFaith`（主に信じる神が自国の主神でない）・`ParentNoFaith`（両親とも信仰なし）・`ParentFarmer`（耕地に就く）・`ParentRich`（私財の金貨が `RichGold` ＝ 300 以上）・`BirthByWater`（生まれた城が水辺）・`ParentExperience:<経歴>`・`Founder`（アダムの子で城地を探している／城を建てた）・`AdamBorn`（それ以外のアダムの子）・`NoCivilization`（国がない。アダムの子と樹根の看守は除く）・`ParentForeign`（父か母が他国人）・`Orphan`（両親とも亡い）・`Bastard`（両親が夫婦でない）・`ParentPeer:High/Low`（爵が公侯／伯子男）・`ParentFief`（封地あり）・`ParentOffice:High/Low`（第三位階以上／第六位階以下）・`ParentMilitary`（武官）・`ParentOuterFaith`（主に信じる神がどの国の主神でもない＝外なる神）・`ParentMiner`（鉱山の格に就く）・`ParentCriminal`（投獄歴か処刑） |
| ランダム 2 枚 | ランダム 28 行から段階の重みで重複なしに `RandomCount` ＝ 2 枚 |
| 後天 | 毎年頭、成人について判定：`Experience:<経歴>:<回数>` の回数に届けば得て、以後ずっと持つ（例：投獄歴 1 回で「投獄の過去」、考課優等 2 回で「考課優等」、完璧な任務 3 回で「任務の名手」）。条件 `Favored` の「寵臣」だけは外れることがある：年頭に、自国の王がその人に寵臣のラベル（`Favorite`）を付けていれば付け、外されていれば取り除く |
| 効果 | 効果骨格を通る（出所の種類 `PersonaTag`）。寿命の項は得たときに `LifespanLost` へ書く（正の値は寿命が延びる）。特性専用の効果語：悲嘆 `GriefPct`、心境の振れ `MoodSwingPct`、他神の注視 `OtherGodGazePct`、毎年の驚懼 `YearlyFear`（年頭に心境「恐怖」`Terror` へ自分→自分で加算） |
| 乱数 | 専用の乱数流 `EXWRandom::PersonaTags`（最後尾に追加、`C0-04`） |
| 計算型（表示のみ） | 熟練者（技芸が線に届く、「〇〇の熟練者」）・異化（天使の異化）・称号（準神のとき途径の特質名）。神の注視と神の恩寵は隠し特性で、`bShowHidden` のときだけ出す |
| 隠し特性の見え方 | 人物パネルでは、王がその年にその人の心の声を聴いた（権能「人心洞察」、`XWYogAbilities::IsRevealed`）ときだけ `bShowHidden` を立てる。聴いていなければ出さない |
| 物語の人選 | 物語の条件 `<役>.Tag.<特性 Id>`：その人が書き込み型の特性を持っていれば 1（`FPerson::PersonaTags` を読む。Id は表の読み込み時に検査）。計算型（熟練者・異化・恩寵・注視）は数えない |
| 大規模言語モデル | 大規模言語モデルを使うとき、人物設定に特性名を並べる（書き込み型と計算型。隠し特性の恩寵・注視は書かない） |
| 引き直し | 神託の「再生の種」を定型済みの人に与えると、出自とランダムを外して抽き直す。後天は残す |
| シナリオ | 既定では抽かない（`FXWWorld::bDebugNoPersonaTags`）。シナリオ JSON に `"PersonaTags": true` と書いたときだけ抽く |
| 読み取りログ | 長時間シミュレーションの末尾に `[XW.Persona]`：生存者数、抽選済みの人数、各特性の人数（`[XW.Sim]` の行比較には入らない） |

## 状態とセーブ

| 状態 | 置き場所 | セーブ |
| --- | --- | --- |
| 書き込み型特性の Id 一覧 | `FPerson::PersonaTags`（`TArray<FName>`） | 入る（`FPerson` の `operator<<`、セーブ版 180 で追加） |
| 抽選済みかどうか | `FPerson::bPersonaRolled` | 入る（同上） |
| 特性の定義表 | メモリ上の `PersonaTags.csv` | 入らない（起動時に読む） |
| 計算型（熟練者・異化・称号・恩寵・注視） | 保存しない（それぞれの持ち主の状態から毎回計算） | 入らない |
| シナリオ用スイッチ | `FXWWorld::bDebugNoPersonaTags` | 入らない |

## 文字表

| ファイル（`zh-Hans` / `ja` 共通） | キー | 用途 |
| --- | --- | --- |
| `Data.csv` | `PersonaTags.<Id>.Name`（`<Id>` は `Origin.*` 32・`Random.*` 28・`Acquired.*` 32） | 特性名（`XWData::Text(TEXT("PersonaTags"), Id, TEXT("Name"))`） |
| `Data.csv` | `PersonaTags.Computed.Adept` / `Mutation` / `Gazed` / `Boon` | 計算型の表示名（`{Craft}` / `{Name}` / `{God}`） |
| `UI_Person.csv` | `UI.Person.Tags`、`UI.Person.TagsLater`、`UI.Person.TagKind.Origin` / `Random` / `Acquired` | 人物パネルの見出しと区分（画面側のキー） |
| `Prompt.csv` | `Prompt.Desk.Tags`（`{List}`） | 大規模言語モデルの人物設定の特性の行 |

画面仕様にある味わいの一文 `PersonaTags.<Id>.Flavor` は、まだ文字表に 1 行もない。

## 画面

| 画面 | 内容 |
| --- | --- |
| `DocsJA/ui.md` の「人物パネル（人物面板）」行 | 身分欄の「人物特性」：1 枚 1 マス、角に出自／ランダム／後天、良し悪しの三色、ホバーで効果・性質・由来。隠し特性はその年に心の声を聴いたときだけ。12 歳未満は「N 年後（12 歳）に定まる」 |
