# 物語エンジン（剧情引擎）

<!-- AUTO:BEGIN（scripts/gen_docs_ja.py が生成。手で直さない） -->
| 項目 | 内容 |
| --- | --- |
| ID | `BASE.Story` |
| 系統 | 物語（`STORY`） |
| 層 | L4 |
| 実装状況 | 一部実装 |
| 中国語の原本 | `DevDocs/2-Systems/STORY/剧情引擎.md` |

### 依存関係

| 方向 | 系統 ID |
| --- | --- |
| 上流（これが呼ぶ・読む） | `BASE.Chronicle`、`BASE.Experience`、`BASE.PersonaTags`、`BASE.Bonds`、`YOG.Oracles`、`AGENT.Exploration`、`YOG.CivBirth`、`YOG.OuterGods` |
| 下流（これを呼ぶ・読む） | `DRIVE.RuleAI` |

### コードの場所

| 単位 | ファイル |
| --- | --- |
| `XWCore: Story/*` | `Source/XWCore/Public/Story/StoryEngine.h`<br>`Source/XWCore/Public/Story/StoryTable.h`<br>`Source/XWCore/Public/Story/StoryTypes.h`<br>`Source/XWCore/Private/Story/StoryEngine.cpp`<br>`Source/XWCore/Private/Story/StoryTable.cpp` |

### データ表（`Content/XW/Data/`）

- `Story/*.json`
- `Story.csv`
- `Params.csv#Story`

### 骨格（共有データ）との関係

| 骨格 | 読み書き |
| --- | --- |
| `BASE.Chronicle` | 読み書き |
| `YOG.Reason` | 書き |
| `BASE.Network` | 読み書き |
| `BASE.Errands` | 読み |
<!-- AUTO:END -->

## 概要

あらかじめ書かれた「劇」を、世界の状態（パラメータ）で人物と場面を選んで上演する物語エンジンである。AI が文章を生成するのではなく、条件を読んで出番を決め、大モデルは語りと選択の補助に使われる。
物語は 3 層（主幹・断片・ヒント）に結末を加えた構造で、断片は「語り手」が緊張度と周期曲線に沿って選ぶ。主人公の死・世界の終わりでは、年代記から「本朝史」を組み立てて結末画面に渡す。
現在は `FXWWorld::bStoryEngine` が既定で**オフ**であり、開幕・序幕・ガイド・主幹・断片・結末の上演は行われない。布告（`ShowNotice`）と本朝史はエンジンを通らず動く。内容は小説に沿って全面的に書き直す予定で、実装状況は「一部実装」。

## 構成要素

| 種類 | 名前 | 役割 |
| --- | --- | --- |
| 構造体 | `FStoryDef` | 物語表の 1 段（Id・Kind・Layer・Trigger・Roles・Condition・After・Pages ほか） |
| 構造体 | `FStoryPage` / `FStoryOption` / `FStoryEffect` | ページ・選択肢・結果。選択肢は他国の AI 用に `AIWeight`（基礎の重み）と `AIConsiders`（考量 Id の並び）を持てる |
| 構造体 | `FStoryRole` / `FStoryCondition` / `FStoryOperand` | 役割枠・条件木・オペランド |
| 構造体 | `FStorySpeaker` / `FStoryTriggerDef` | 話者・トリガー点の定義 |
| 列挙 | `EStoryKind` | `Opening`（開幕ページ）、`Advisor`（顧問）、`Dialog`（対話）、`Notice`（布告） |
| 列挙 | `EStoryLayer` | `Fragment`（断片）、`Main`（主幹）、`Hint`（ヒント）、`Ending`（結末） |
| 列挙 | `EStoryRoleSource` / `EStoryIfGone` | 役割の人の出所（`Trigger` / `TriggerOther` / `Pick` / `Story`）、人がいなくなった時（`Skip` / `SameCiv` / `Anyone`） |
| 列挙 | `EStoryLogic` / `EStoryCompare` / `EStoryValueType` / `EStoryOnce` | 条件論理・比較・値の型・布告の回数 |
| 構造体 | `FStoryState` | 世界の物語状態（セーブに入る） |
| 構造体 | `FStoryRecord` / `FStoryRoleRecord` | 発生済みの 1 段とその役割の記録 |
| 構造体 | `FStoryPendingTrigger` / `FStoryScheduled` / `FStoryTag` | 未解決のトリガー、後続の予約、人物に付けたタグ |
| 構造体 | `FStoryParams` | 語り手などの数値（`Params.csv` の Story 区画） |
| 列挙 | `EStoryChoiceResult` | プレイヤー選択の検査結果（`Ok` / `NoStory` / `NotAwaiting` / `NotYourStory` / `BadPath`） |

| 関数群（`XWStoryEngine::`） | 主な関数 |
| --- | --- |
| 開始・トリガー | `Reset`、`Note`、`OnEvent`、`Resolve` |
| 選択 | `GetAwaiting`、`CheckChoice`、`Choose`、`AutoChooseAwaiting`、`ListRoutes` |
| 他国の選択の読み口 | `SetAIReaders`、`GetAIReaders`（規則 AI が起動時に考量の読み方を登録する） |
| 語り手 | `GetTension`、`GetTargetTension`、`GetWantedDirection`、`DescribeTeller` |
| タグ | `HasTag`、`GetTags`、`AddTag` |
| 結末と本朝史 | `ClassifyEnding`、`BuildReignHistory`、`GetReignRows`、`GetWorldSummary`、`OnWorldEnd` |
| 診断 | `FindRecord`、`DescribeRecords`、`DescribeChoices`、`MakeBinding` |

処理の流れ: 世界の各所がトリガー点を報告（世界イベント・信号・死亡通知を購読）→ `Note` で未解決列に溜める → 毎ターン、規則の下請けが終わった時点で `Resolve` が発生順に試す → 主幹・ヒント・結末は条件を満たせば上演、断片は候補に集めて語り手が文明ごとに選ぶ。

## 主なルール

| 規則 | 内容 |
| --- | --- |
| 3 層 | 主幹（`Layer: Main`、`After` で前提の道標を示し `Condition` で手がかり・神託・ターンを要求）、断片（既定、文字は事前に書かれパラメータを取る）、ヒント（顧問・布告・開幕・ガイド）、結末（`Ending`）。主幹・ヒント・結末は満たせば上演し、語り手を通らない |
| 断片の主人公 | 30 段の断片は、どの国の人物でも主役になれる。1 段は 1 局に 1 回だけ。別の国に使われるとプレイヤーは見られない |
| 語り手 | 緊張度 = 直近 `Story.TensionWindow`（現在 2）ターンの断片の緊張の和 + 状況（死んだ重要人物 1 人につき `Story.DeathTension` = 1、上限 `Story.DeathTensionMax` = 2。都市喪失 `Story.LostCityTension` = 2。戦争中 `Story.WarTension` = 1。どれも無ければ `Story.CalmTension` = −1）。目標 = 振幅 × sin(2π × ターン / `Story.Period`（現在 3））。振幅 = `Story.AmplitudeBase`（1）+ `Story.AmplitudePerCity`（0.25）×（都市数 − 1）、上限 `Story.AmplitudeMax`（3）。目標が現在より `Story.Deadband`（0.5）を超えて高ければ加圧（緊張 ≥ 0 の断片）、低ければ緩和（≤ 0）、その間は何でも可。同種は `Story.CategoryCooldown`（現在 2）ターン以内を除外。重みで抽選（物語自身の乱数流）。1 文明 1 年に `Story.MaxFragmentsPerTurn`（1）段まで。大モデルの有無で選び方は同じ（`C0-04`） |
| 断片の字段 | `Category`、`Weight`（既定 1）、`Tension`（−2～+2）。断片だけが持つ |
| トリガー点 | 世界から: TurnStart・Born・Promoted・Downed・Rescued・Felled・FirstOut・TrialCleared・CityAttacked（都市ごとにターン 1 回）・CityCaptured・CivMet・Chronicle.<種類>・Event.<世界イベント Id>・Ending。表示層から: GameStart・Manual。トリガーは Id と Count を運ぶ（条件 `World.TriggerId` / `World.TriggerCount`） |
| 結算 | 毎ターン、規則の下請け後に発生順で結算。`ScheduleStory` の予約は期限に直接試す |
| 役割 | 最初の役割が主役。出所は `Trigger` / `Trigger.Other` / `Pick`（物語自身の乱数流で抽選）/ `Story.<Id>.<役割>`（人がいなければ `IfGone`） |
| 一意性 | 各段は 1 局に 1 回、全世界で数える |
| 選ぶ人 | 主役がヨグの国の人ならプレイヤーが選ぶ。それ以外はその場で規則が選び、大モデルは選ばない。そのページの見える選択肢に AI 欄（`AIWeight` 基礎の重み、`AIConsiders` 考量 Id。CK3 の `ai_chance` に倣う）があれば、重み = 基礎の重み × 各考量（主役を読む。対象は 2 番目に結び付いた生きている人）とし、0 と最良 × `KeepRatio` 未満を除いて重み付き抽選する（乱数は世界の種・ターン・物語 Id・ページから作り、世界と物語の乱数流に触れない）。どの選択肢にも書かれていなければ最初の見える選択肢（今の物語表にはどれも書かれていない）。考量の計算は規則 AI が起動時に登録する（`XWStoryEngine::SetAIReaders`）。物語エンジンは規則 AI を呼ばず、規則 AI のヘッダも読まない。登録が無ければ `AIWeight` だけで選ぶ。プレイヤーに渡すヒントと主幹は先頭の役割を主人公にする（`Pick` + `IsProtagonist`） |
| 条件が読むもの | 単人: `Mood.*`、`Identification`、`Loyalty`、`TrustHero`、`FaithLevel`、`CareCount` / `GrudgeCount`（線は `Story.CountCareLine` / `Story.CountGrudgeLine` = 40）、`Orientation`、`HasSpouse` / `HasLover` / `HasSoulmate` / `HasSwornSibling`、`IsAdmirer`、`IsProtagonist`、`IsKing`、`Tags`（物語が貼ったタグ）、`Tag.<人物特性 Id>`（書き込み型の人物特性を持っていれば 1。その場で計算する型は対象外、[BASE.PersonaTags](../SOCIETY/BASE_PersonaTags.md)）、`Experience.<Id>`（経歴の回数ほか）、`Personality.*`。人物間: `Rel.<種類>.<役割>`、`Label.<身分>.<役割>`、`Care.<役割>`、`Grudge.<役割>`。世界: `YogCities`、`Tension`、`Turn`、`Story.<Id>`（その物語が起きたか・選んだ道）、`OracleFulfilled.<大アルカナ>`、`Clue.<手がかり>` |
| タグ | 人物に貼る（結果 `SetTag`、条件 `誰.Tags contains <タグ>`）。序幕の主人公の最初の反応は `Lean.Curious` / `Lean.Pity` / `Lean.Cold` として保存 |
| 結果 | `AddExperience`、`ModifyAttribute`、`GiveGold`、`GiveResource`、`ModifyOpinion`、`SetTag`、`AddRelation`、`World.ScheduleStory`、`World.DealOracle`、`World.RevealSite`、`JoinErrandOf` |
| 主幹の現状 | `Main.AbyssEcho`（第 10 ターンから）→ `Main.AdamPrison`（20 年後）→ `Main.NyarHint`（さらに 6 年後）の 3 段 |
| 滅亡の結末 | 主人公の死亡通知で死因を細分（`ClassifyEnding`: 殺した側が書いた死因を使う。`Sacrifice`（`SacrificeWilling` も含む）/ `Assassinated` / `Usurped`。書かれていなければ、殺した者が怪物か交戦国の人なら `Battle`、それ以外の殺害は `Slain`、殺した者がいなければ `Other`。`OldAge` は書かれうるが主人公は老いず、本朝史には老死の段が無いので「その他」に落ちる）。エンジン有効時は触発点 `Ending` の該当段（6 段: 戦死・暗殺・簒奪・老死・供犠・その他）を上演。結末画面の粗い死因 `World.EndingCause` はヨグ開局が書く |
| 本朝史 | 文字表 `Reign.*` の段落テンプレートを年代記で埋める。題 → 巻頭語（`Reign.Opening.<HeroDeath / YogMadness / AzathothWakes / ShubSlain>`）→ 建国 → 時代ごとの段（大事記に入り本国に見えるもの、重要度 2 以上か本国の事、各時代 `Story.HistoryLinesPerEra`（8）件）→ 我が神のそばの人（気にかける度が深い順に `Story.HistoryClosePeople`（5）人）→ 終局段（`Reign.Death.*` / `Reign.End.*`）→ 結び。ヨグ失智・アザトース覚醒は題が「最後の世界」。組み立ての時機は、主人公の死は死亡通知で即時、他の 3 結末は世界終端判定の後（`XWStoryEngine::OnWorldEnd`）。1 度組み立てたら再度は組まず、物語エンジンのオン・オフに関係しない |
| 本朝史の読み取り口 | `GetReignRows`（年代記の項目番号・時代・大事かどうか）、`GetWorldSummary`（障壁・外神・準神・神戦・滅亡・自国の都市と人口） |
| 序盤の猶予 | 前 `YogStart.GraceTurns`（5）年は、他国からヨグの国へ宣戦しない（停戦扱いで止める）。巣穴の斥候はヨグの国の都市を狙わない。本来の開局（`CivBirthParams.bHumanEmergence`）では他国間も宣戦せず、斥候はどの都市も狙わない。巣穴は従来どおり第 `Monster.FirstNestTurn`（15）年に置かれる |
| プレイヤー選択 | 主役がヨグの国なら記録は `bAwaitingPlayer`（ターンを止める）。完了後に選択経路を指令 `ChooseStory`（物語の選択）として提出、指令ログに入る。世界が経路を検査し通れば記録に入れる |
| 記録と乱数 | 発生した段ごとに `FStoryRecord` を全件保持（セーブに入る）。乱数流は地図の種から作り、世界の乱数流に触らない |
| 開関 | `FXWWorld::bStoryEngine` 既定オフ。シナリオが `"Stories": true` を書けばオン |
| 物語表 | `Content/XW/Text/Story/*.json`（章ごとに 1 ファイル、`_` 始まりは読まない、ただし `_Speakers.json` は例外）。構造は英語 Id、文だけ人が読む。他言語は `Text/<言語>/Story/` に置き、Id・ページ・選択肢で対応付け、合わなければエラー。占位文は当面中国語のみ |
| 検証 | 種類・層・トリガー点・役割・字段・比較・占位符・結果・ジャンプ・物語間参照を検査し、誤りのある段は表に入れない。データ表「Story」として登録され開局前検査が止める |
| 現在の内容 | 開幕 5 ページと序幕後半、顧問とアダムの対話、ガイド 7 段、主幹 4 段（序幕後半を含む）、結末 6 段、断片 29 段（パブリックドメイン作品の翻案）、布告 8 段 |
| 開発コマンド | `XW.Story.List` / `Why` / `Check` / `Play` / `Choose` / `Log` / `Fire` / `Teller` / `History`、ヘッドレス `XW.Sim.StoryWhy` |

## 状態とセーブ

| 項目 | 内容 |
| --- | --- |
| 持つ状態 | `FStoryState`: 乱数流 `Stream`、`Records`、未解決トリガー `Pending`、予約 `Scheduled`、`Tags`、本朝史 `ReignHistory`、結末の死因 `EndingCause`（`RecordIndex` は読み込み後に再構築） |
| セーブ | 世界状態の `StoryState` 区画（`Ar << StoryState`）。`FStoryRecord` は発生の Id・ターン・文明・役割・選択・要約・トリガー Id と個数・緊張を持つ |
| 摘要側 | 表示層の進捗（ガイドのオン・オフ、一度だけ見せた物語）は存档の摘要 `FXWStoryProgress` に入る（[BASE.Save](../META/BASE_Save.md)） |
| ターン時序 | ターン開始、規則の下請け後に結算（語り手が最後に断片を選ぶ）。ターンを進める前にプレイヤーが選ばなかった物語は最初の選択肢を自動選択。主人公が死んだ瞬間に本朝史を組み、結末を上演 |

## 文字表

| ファイル | キー接頭辞 |
| --- | --- |
| `Content/XW/Text/<言語>/Story.csv` | `Reign.*`（本朝史の段落テンプレート）。日本語版は `ja/Story.csv` |
| `Content/XW/Text/Story/*.json`、`Content/XW/Text/ja/Story/*.json` | 物語本文（開幕・布告・ガイド・結末・断片・主幹）。日本語は上演時に重ねる（占位稿の機械訳、確定後に再訳） |
| `Content/XW/Text/<言語>/Core.csv` | 条件の値の表示に使う `Story.Value.*`（`Yes` / `No` / `Empty` / `None` / `FallenCiv` / `NoCiv`） |

## 画面

| 画面 | 参照 |
| --- | --- |
| 物語ページ（`XWC3Story`）、時代バナー | [ui.md](../../ui.md) の「物語ページ（剧情界面）」 |
| 布告カード | [ui.md](../../ui.md) の「告示・時代横断幕（布告）」 |
| 結末画面と本朝史 | [ui.md](../../ui.md) の「結末と本朝史（结局）」 |
