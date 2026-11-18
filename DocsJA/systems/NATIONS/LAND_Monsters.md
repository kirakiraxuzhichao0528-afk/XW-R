# 怪物（怪物）

<!-- AUTO:BEGIN（scripts/gen_docs_ja.py が生成。手で直さない） -->
| 項目 | 内容 |
| --- | --- |
| ID | `LAND.Monsters` |
| 系統 | 国家（`NATIONS`） |
| 層 | L3 |
| 実装状況 | 稼働中 |
| 中国語の原本 | `DevDocs/2-Systems/NATIONS/怪物.md` |

### 依存関係

| 方向 | 系統 ID |
| --- | --- |
| 上流（これが呼ぶ・読む） | — |
| 下流（これを呼ぶ・読む） | — |

### コードの場所

| 単位 | ファイル |
| --- | --- |
| `XWCore: World/Monsters` | `Source/XWCore/Public/World/Monsters.h`<br>`Source/XWCore/Private/World/Monsters.cpp` |

### データ表（`Content/XW/Data/`）

- `Monsters.csv`
- `MonsterDrops.csv`
- `NestTiers.csv`
- `Params.csv#Monster`

### 骨格（共有データ）との関係

| 骨格 | 読み書き |
| --- | --- |
| `BASE.Chronicle` | 書き |
| `YOG.Reason` | 書き |
<!-- AUTO:END -->

## 概要

中立の怪物：巣（魔物の巣）の出現、斥候と襲撃、怪物の自動行動、休養、死亡と掉落（ドロップ）を扱う。文明 6 の蛮族の前哨地にならい、時間を長く引き伸ばしたもの。
怪物は種族を持つ「人」（`FPerson`）で、戦闘・行動順・術式・ダメージ式は人と同じものを使う。序盤の脅威、珍品・戦略資源の入手先であり、神跡の番人（堕天使）や神戦の星空の単位もこの種族表に載る。
戦闘からは登録したフック経由で呼ばれ、戦闘は怪物を直接呼ばない。

## 構成要素

| 名前 | 種類 | 内容 |
| --- | --- | --- |
| `EMonsterHabitat` | 列挙 | 出没地形：`Woods`（森と沼）・`Plains`（原野）・`Hills`（丘陵）・`Anywhere`（どこでも）・`Guardian`（探索地の番人）・`Star`（星空、神戦で神が現れる単位） |
| `FMonsterDef` | 構造体 | `Monsters.csv` の 1 行：`Id`・`Name`・`Tier`（段）・`Range`（射程）・`Attributes`（筋 / 耐 / 知 / 敏）・`Blood`（血 = 神性上限）・`Skill`（中立構築術式、凡人スロット 1 に装備）・`LuxurySet`（どの珍品セットを落とすか）・`Habitat` |
| `FMonsterParams` | 構造体 | `Params.csv` の Monster 段（巣の数・間隔・距離・斥候・清巣報酬・巣の母の種族） |
| `FMonsterNest` | 構造体 | 巣 1 つ：`Tile`・`Habitat`・`bRaiding`・`Target`・`bScoutReturning`・`SeenCity`・`Mother`・`Scout`・`Raiders`・`LastSpawnTurn` |
| `FMonsterDropDef` | 構造体 | `MonsterDrops.csv` の 1 行（段ごとの珍品・戦略資源の数と確率） |

| まとまり | 主な関数（`XWMonsters`） |
| --- | --- |
| 表の読み取り | `GetAll` / `Find` / `FindFor` / `FindDrop` |
| 生成 | `Spawn`（無文明・理性 0・血満タン・術式をスロット 1、名前は「種族名・番号」） |
| 行動と休養 | `Act` / `TickRecovery` / `AddStationaryCheck`（`FXWMonsterStationaryRegistrar`：探索地の番人など「動かない」の登録） |
| 死亡 | `Slay`（掉落 → 除去、神性は消散）/ `ResolveDeaths`（古い待機名簿を消すだけ） |
| 巣 | `TickNests` / `SpawnNests` / `CreateNest` / `FindNestOf` / `GetHabitatAt` / `PickSpecies` |
| 他系統への登録 | 戦闘へ `FXWCombatMonsterHooksRegistrar`（`Act`・`Slay`・`TickRecovery`・`ResolveDeaths`）、装備へ `XWEquip::SetNaturalRange`（種族表の `Range` を天然の射程に） |

| 時機 | 処理 |
| --- | --- |
| 毎ターン結算 | `TickNests`：死んだ成員の掃除 → 初回・定期の巣の出現 → 斥候の補充 → 襲撃中の巣が間隔ごとに怪物を出す |
| 戦闘中（フック） | 怪物の番で `Act`、殺されたら `Slay`、ターン末に `TickRecovery`、ダメージ一巡後に `ResolveDeaths` |

## 主なルール

| 項目 | ルール |
| --- | --- |
| 実体 | 種族を持つ人（`FPerson::MonsterSpecies`）。どの文明にも属さず理性容量 0。血 = 神性で、上限・四能力・射程・術式は種族表どおり |
| 系統（流派） | 怪物の流派は自分の術式（`Skill` 列）の中立池での `School`。別の欄は持たない |
| 敵対 | 怪物同士は戦わず、それ以外の全員と敵対 |
| 段 | 1 段：凡人 1 対 1。2 段：凡人 3〜4 人が要る。3 段：信徒の相手。5 段：神跡の堕天使（天使 1 人 + 主教 3 人でおおむね勝てる、血 5400 は仮）。星空の神々・降臨した旧支配者・シュブ＝ニグラス・蛇人も 5 段（または 2 段）で種族表に載る |
| 出没 | 森と沼（森林・雨林・湿地）・原野（平原 / 草原で `HorseRadius` 3 マス内に馬）・丘陵・どこでも・番人（探索地の横だけ、巣からは出ない）・星空（神戦の星空レイヤーだけ） |
| 番人 | 神跡の番人は堕天使（`Monster.FallenAngel`、5 段）1 種だけ。神跡 1 か所に 1 体、動かず射程内の者だけを撃つ |
| 休養 | 交戦を離れた後（`Combat.DisengageTurns` ターン交戦なし）、毎年血の上限の `Combat.MonsterRecoverPercent`（80%）を回復。交戦中と瀕死の間は回復しない |
| 死亡 | 怪物も瀕死になる。`Combat.DownedDeathTurns`（5）ターンたつか、処刑・供犠されると `XWMonsters::Slay` で死ぬ。神性は散らずに消える。救助はない |
| 掉落 | 段ごと（`MonsterDrops.csv`：1 段 珍品 1（50%）・2 段 珍品 1（100%）+ 戦略資源 1（50%）・3 段 珍品 2 + 戦略資源 1・4 段 各 2・5 段 各 3、仮）に倒した者の文明の蔵へ。`LuxurySet` が空の種族は珍品を落とさない。文明のない者が倒すとそのマスに落ち（`XWResources::AddGroundLoot`）、文明のある者が上に立つと回収 |
| 巣の出現 | 第 `FirstNestTurn`（15）年に `InitialNests`（4）個、その後 `NestInterval`（8）年ごとに 1 個、最大 `MaxNests`（8）個。どの文明からも見えず、城から `NestMinCityDistance`（7）マス以上、人から `NestMinPersonDistance`（7）マス以上、他の巣から `NestMinSpacing`（5）マス以上の陸地。地形で出没の種類と出せる種族が決まる |
| 何段を出すか | このゲームで経過した年数で `NestTiers.csv` の該当行の 3 段の重み（0 年 80 / 20 / 0・40 年 65 / 30 / 5・150 年 50 / 35 / 15・400 年 35 / 40 / 25、仮）。その段に出せる種族がなければ 1 段下げる。斥候は 1 段だけ。巣からは 4 段以上は出ない |
| 斥候と襲撃 | 巣はまず斥候を `ScoutWanderRadius`（8）マス内でうろつかせ、`ScoutSight`（3）マス内に城を見ると巣へ戻って知らせ、巣は襲撃に移る：`RaidSpawnInterval`（2）ターンごとに 1 体、場にいる数は `NestMaxMembers`（4、斥候を含み巣の母は含まない）まで、その城へ向かう |
| 開局の猶予 | 最初の `YogStart.GraceTurns`（5）年は、斥候が玩家の国（ヨグの国）の城を見ない。真の開局（`CivBirthParams.bHumanEmergence`）ではどの城も見ない |
| 巣の掃討 | 巣の母を倒すと巣が消え、倒した者の文明は巣の母の掉落 × `ClearDropMultiplier`（2）と金 `ClearGold`（50）を得る |
| 自動行動 | 射程内に目標（立っている敵対者と、城の防備が空でない敵の城）があれば最寄りを撃つ。なければ `Combat.MonsterChaseRadius`（3）マス内の最寄りへ向かう。人を撃てなかったターンは、完全な改良施設の上なら破壊（`XWImprove::Pillage`）、そうでなければ半径内の最寄りの改良施設へ向かう。巣の母と番人は動かない |

> 原本カードとコード・データの差：原本は「18 種」「4 段は探索地の番人」「斥候は 8 マス内で城を見る」「襲撃は 5 ターンごと」「猶予は 20 ターン」と書くが、現在の `Monsters.csv` は 19 行で 4 段の種族はなく、`ScoutSight` は 3（8 はうろつく半径 `ScoutWanderRadius`）、`RaidSpawnInterval` は 2、`YogStart.GraceTurns` は 5（1 ターン 1 年への換算後）。上の表は数値をコードとデータに合わせた。`Monsters.h` 冒頭の「怪物は瀕死にならない」という注釈も古く、実装は瀕死になる。

## 状態とセーブ

| 状態 | 場所 | セーブ |
| --- | --- | --- |
| 巣 | `FXWWorld::MonsterNests`（`TArray<FMonsterNest>`） | 入る |
| 怪物そのもの | 人（`FPerson`、種族 Id `MonsterSpecies` も人と一緒） | 人と一緒に入る |
| 死亡待ちの名簿 | `FXWWorld::PendingMonsterDeaths` | 旧仕様の名残。`ResolveDeaths` が消すだけ |
| 種族表・掉落表・段の重み | `Monsters.csv`・`MonsterDrops.csv`・`NestTiers.csv` | データ（セーブに入らない） |

## 文字表

`zh-Hans` と `ja` の両方に同じキーがある。

| ファイル | キー接頭辞 | 用途 |
| --- | --- | --- |
| `Data.csv` | `Monsters.<Id>.Name`（例 `Monsters.Monster.RotWolf.Name` = 腐鬣狼、`Monsters.Monster.BroodMother.Name` = 巣の母） | 種族名（`XWData::Text` が読む） |
| `Enums.csv` | `Enum.EMonsterHabitat.*` | 出没地形の名前（ja：森と沼・原野・丘陵・どこでも・探索地の番人・星空） |
| `UI_City.csv` | `UI.City.Nest` など | 都市パネルの「魔物の巣」の行 |

怪物の死亡メモ（`MonsterDeathNotes`）は英語のログ文で、文字表を使わない。

## 画面

| 画面 | 内容 |
| --- | --- |
| 地図 | 原本の呈現需求では、群系の原型動物 × 近くの神跡や巣の神による異形化で描き、LayerLab「2D Minimal - Enemy Monster」の素材（`/Game/XW/Monsters2D/`）を種族 → 変体のデータ表にして使う予定（この系統の作り直しと一緒に行う、まだつないでいない） |
| 都市パネル | 「城防と災害」ページの城防ブロックに、この城を狙う巣と来襲中を出す。`DocsJA/ui.md` の『城市面板（都市パネル）』の行を参照 |
| 観戦 | 怪物との戦いは相手側を「怪物」として再生する。`DocsJA/ui.md` の『观战（観戦）』の行を参照 |
| 探索地と神跡 | 神跡の番人（堕天使）との戦況。`DocsJA/ui.md` の『探索点与神迹（探索地と神跡）』の行を参照 |
