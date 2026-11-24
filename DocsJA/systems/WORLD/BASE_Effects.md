# 効果（效果）

<!-- AUTO:BEGIN（scripts/gen_docs_ja.py が生成。手で直さない） -->
| 項目 | 内容 |
| --- | --- |
| ID | `BASE.Effects` |
| 系統 | 世界基盤（`WORLD`） |
| 層 | L2 |
| 実装状況 | 稼働中 |
| 中国語の原本 | `DevDocs/2-Systems/WORLD/效果.md` |

### 依存関係

| 方向 | 系統 ID |
| --- | --- |
| 上流（これが呼ぶ・読む） | — |
| 下流（これを呼ぶ・読む） | `YOG.Faith` |

### コードの場所

| 単位 | ファイル |
| --- | --- |
| `XWCore: World/EffectExecutor` | `Source/XWCore/Public/World/EffectExecutor.h`<br>`Source/XWCore/Private/World/EffectExecutor.cpp` |
| `XWCore: World/EffectRules` | `Source/XWCore/Public/World/EffectRules.h`<br>`Source/XWCore/Private/World/EffectRules.cpp` |
| `XWCore: World/BattleEffects` | `Source/XWCore/Public/World/BattleEffects.h`<br>`Source/XWCore/Private/World/BattleEffects.cpp` |
| `XWCore: Entity/SkillOps` | `Source/XWCore/Public/Entity/SkillOps.h`<br>`Source/XWCore/Private/Entity/SkillOps.cpp` |
| `XWCore: Entity/SkillOpTypes` | `Source/XWCore/Public/Entity/SkillOpTypes.h` |
| `XWCore: Entity/StatusTable` | `Source/XWCore/Public/Entity/StatusTable.h`<br>`Source/XWCore/Private/Entity/StatusTable.cpp` |
| `XWCore: World/EffectHost` | `Source/XWCore/Public/World/EffectHost.h`<br>`Source/XWCore/Private/World/EffectHost.cpp` |
| `XWCore: World/Modifiers` | `Source/XWCore/Public/World/Modifiers.h`<br>`Source/XWCore/Private/World/Modifiers.cpp` |
| `XWCore: World/DevModifierScratch` | `Source/XWCore/Public/World/DevModifierScratch.h` |
| `XWCore: World/BuildingModifiers` | `Source/XWCore/Public/World/BuildingModifiers.h`<br>`Source/XWCore/Private/World/BuildingModifiers.cpp` |
| `XWCore: World/LandmarkModifiers` | `Source/XWCore/Private/World/LandmarkModifiers.cpp` |

### データ表（`Content/XW/Data/`）

- `ModifierEffects.csv`
- `Statuses.csv`

### 骨格（共有データ）との関係

| 骨格 | 読み書き |
| --- | --- |
| `BASE.Spatial` | 読み |
| `BASE.Network` | 書き |
<!-- AUTO:END -->

## 概要

ゲーム中のあらゆる「加算・補正・状態」を一か所に集めた共有データ（骨格、原則 `C0-14`）。2 層からなる。
1. **戦闘層**：術式・神の能力が人に掛ける状態（沈黙、流血、護衛……）、修正、トリガー。命令の集合（`FEffectOp`）を実行器が解釈し、効果インスタンスとして人に貼り付け、寿命と衝突を管理する。戦闘・術式・神の能力はすべてこの層の「宿主」にすぎない。
2. **加算層**：都市・文明・タイル・人に掛かるボーナス（「出どころ → 効果 → 数値 → 条件表」）。建物・星・国策・災害などの出どころが条目を差し出し、読む側は `Get` / `Apply` だけで最終値を得る。
プレイヤーにとっては、都市の産出の内訳、戦闘で術式が噛み合うかどうか、国策を選んだ結果が数字にどう出るかの全てがここで決まる。

## 構成要素

### 加算層（`World/Modifiers`・`World/BuildingModifiers`・`World/LandmarkModifiers`）

| 名前 | 種類 | 役割 |
| --- | --- | --- |
| `EModifierScope` | 列挙 | 作用対象：`Tile`・`City`・`Civ`・`Person`・`World` |
| `EModifierStack` | 列挙 | 合わせ方：`Flat`（点数を足す）・`Percent`（百分率を足して最後に 1 回掛ける）・`Multiplier`（1 条ずつ掛ける独立乗区）・`Flag`（1 条でも > 0 なら成立）・`Max`（最大の 1 条だけ、累積しない） |
| `FModifierEffectDef` | 構造体 | 効果目録 `ModifierEffects.csv` の 1 行（`Id`・`Scope`・`Stack`・表示名） |
| `FModifierTarget` | 構造体 | 誰の加算を読むか（`OfTile` / `OfCity` / `OfCiv` / `OfPerson` / `OfWorld`） |
| `FModifierCondition` | 構造体 | 条件 1 件：種類 `Kind`・名前 `Name`・範囲 `Range`・否定 `bNegate` |
| `FModifierEntry` | 構造体 | 条目 1 件：`Effect`・`Value`・`Conditions`・`bToTerritory`（`>Territory`）・`bToCivCities`（`>Civ`）・`ScaleBy`（`~Strength` 等） |
| `FModifierHit` | 構造体 | 提供者が差し出す 1 件：出どころの種類 `SourceKind`・`SourceId`・`SourceName`・`Entry` |
| `FModifierQuery` | 構造体 | 提供者への問い：どの効果か（空 = 全部）、表示名が要るか `bNames` |
| `FModifierSum` | 構造体 | 合算結果（`Flat`・`Percent`・`Multiplier`・`bFlag`・`Best`）と `Apply(Base)` |
| `XWModifiers::Get` / `Apply` / `GetYields` / `GetYieldPercents` | 読み | 1 効果の合算 / 基礎値に適用 / `Yield.*` 各項の点数 / `YieldPct.*` 各項の百分率 |
| `XWModifiers::Explain` / `GetActiveHits` / `DescribeEntries` / `CheckCondition` | 読み | 1 件ずつの内訳（開発コマンド・ツールチップ）/ 条件を満たして合算に入った件の一覧（都市画面の内訳）/ 条目の人向け文字列 / 条件 1 件の現在の成否 |
| `XWModifiers::ParseEntries` / `CheckTileLocal` / `SumTileYields` | 読表 | 各系統の表の `Effects` 列を解析・検査 / 1 タイルだけで計算できるかの検査 / 仮想マップ上でのタイル産出 |
| `XWModifiers::FGetCacheScope` / `InvalidateGetCache` | 性能 | 世界を変えない範囲で同じ対象・同じ効果の `Get` を 1 回だけ計算。命令が 1 つ実行されるたびに無効化 |
| `FXWModifierProviderRegistrar` / `FXWModifierConditionRegistrar` / `FXWModifierTerritoryRegistrar` | 登録 | 提供者・条件・「同じ領地の都市」の引き方を各系統の cpp で登録 |
| `XWBuildingModifiers::GetEntries` / `GetOwnValue` / `GetOwnYields` | 読み | 建物 1 棟の条目、条件なしで出す値・産出（画面、規則 AI の建物評価） |

### 戦闘層（`Entity/SkillOps`・`Entity/StatusTable`・`World/EffectExecutor`・`World/EffectRules`・`World/BattleEffects`・`World/EffectHost`）

| 名前 | 種類 | 役割 |
| --- | --- | --- |
| `FEffectOp` | 構造体 | 命令 1 件：動詞・目標・条件 2 つ・数値の出どころ・フラグ・子命令（`SubOps`）など。術式の中身は `SkillEffects.json` にこの形で書く |
| `EEffectVerb` | 列挙 | 動詞：`Damage`・`Heal`・`ApplyStatus`・`RemoveStatus`・`ConsumeStatus`・`DetonateStatus`・`ModifyAttribute`・`ModifyDamageDealt`・`ModifyDamageTaken`・`ModifyHealingTaken`・`ModifyStatusDuration`・`IgnoreAttribute`・`ModifyRange`・`AddTrigger`・`Counter`・`BasicAttack`・`PickRandom`・`ModifySkillChance`・`ModifySkillRate`・`AllyAttack`・`CastSkill`・`Borrow`・`TickStatus`・`RecastFired`・`PickAllySkills`・`ForEachInRange`・`BlockStatus`・`AddTerror` |
| `EOpTarget` / `EOpCondition` / `EMagnitudeSource` / `EDamageFilter` | 列挙 | 目標の選び方、条件、数値の出どころ、ダメージの種類（攻撃・策略・通常攻撃・主動・追撃・持続・反撃・`Bleed`・`Burn` など） |
| `ValidateEffectOps` / `XWStatusTable::ValidateStatusTags` | 読表 | 命令列と状態名の検査（`AddTrigger` の入れ子は読込時に拒否） |
| `FStatusDef` / `XWStatusTable::Find` / `GetAll` / `IsDamageOverTime` / `IsWardedByControlImmune` | 状態表 | `Statuses.csv` の状態定義 |
| `FEffectContext` | 構造体 | 実行の文脈：世界、施術者、選んだ目標、トリガーの加害者 `TriggerSource` と被害者 `TriggerTarget`、トリガーダメージ、ラウンド、術式 Id、倍率 `EffectScale`・`HealScale` など |
| `XWEffectExec::ResolveTargets` / `EvaluateConditions` / `ResolveMagnitude` / `Run` | 実行 | 目標の解決、条件判定（2 条件の AND）、数値の解決、命令列の実行。接続されていない動詞は `FRunReport::NotWired` に数える（黙って飛ばさない） |
| `XWEffectExec::SetMoraleReader` | 登録 | 心気の読み方（心気の系統が登録） |
| `FEffectInstance` | 構造体 | 人に貼られた効果 1 件：施術者・持ち主・出どころの術式・分類・タグ・層・数値・トリガー・期限アンカー・残りラウンド／回数・層数・積み方 など |
| `EEffectCategory` / `EExpireAnchor` / `EStackPolicy` / `EBattleEvent` | 列挙 | 効果の機能分類（12 類）、期限の基準点、共存の方針、戦闘イベント（`BeforeDamage`・`DamageApplied`・`StatusApplied`・`Evaded` など） |
| `FBattleEffects` | クラス | 効果インスタンスの容器（世界の `FXWWorld::Effects`）。`Apply`・`Remove`・`Dispatch`・`HasStatus`・`GetStacks`・`TickRounds`・`RemoveAllOn` ほか |
| `EApplyStage` / `EApplyResult` | 規則 | 施加の手順、施加結果 |
| `XWEffectHost::GetAttackRange` / `ComputeHit` / `PreviewHit` / `ApplyHit` / `PerformBasicAttack` / `CastSkillAs` / `RecastScaled` / `TickNow` / `FindSkill` | 宿主 | 効果が人を打つ・射程を知る・術式を借りるときの窓口。戦闘が `FXWEffectCombatHostRegistrar`、術式が `FXWEffectSkillLookupRegistrar` で登録する |

### 処理の流れ

| 場面 | 流れ |
| --- | --- |
| 加算を読む | 読む側 `Get(対象, 効果)` → 登録された全提供者に `FModifierQuery` を渡して条目を集める → 条件を対象の範囲に換算して判定 → `Stack` に従って合算 |
| 術式を発動 | 戦闘が `FEffectContext` を作り `XWEffectExec::Run` → 動詞ごとに目標・条件・数値を解決 → 状態は `FBattleEffects::Apply` で貼る → 戦闘イベントで `Dispatch` しトリガーの子命令を実行（再帰深度は最大 8） |
| 毎ターン | 世界ターンの決算で `Effects.TickRounds()`：残りラウンドを 1 減らし 0 で除去（常駐 −1 はそのまま） |
| 人が死ぬ | その人の効果を全て除去（`RemoveAllOn`） |

## 共有データとしての使い方

原則 `C0-14`：ボーナスはここからだけ読む。新しいボーナスはデータの 1 条として書き、ボーナス名や読み関数を新設しない。出どころの系統は自分の表の `Effects` 列に条目を書き、提供者を登録する。骨格は提供者・条件の登録元を逆に呼ばない。

| 使う系統 | 読む／書く | 使う関数 | 何のため |
| --- | --- | --- | --- |
| 建物（`BuildingModifiers`）・建物の持ち場（`BuildingPosts`）・星位図（`Progress/ProgressContent`）・構築神跡（`Wonders`）・天然神跡（`LandmarkModifiers`）・各神の地形特色（`HomeTerrain`）・災害（`Disasters`）・国策（`Policies`）・勅令（`EdictActions`）・懐柔（`Loyalty`）・異化（`Mutations`）・神託の反動（`Oracles`）・人物詞条（`PersonaTags`） | 書き | `FXWModifierProviderRegistrar` | 出どころとして条目を差し出す（出どころの種類 `Building`・`Post`・`Star`・`Wonder`・`Landmark`・`HomeTerrain`・`Disaster`・`Policy`・`Edict`・`Pacify`・`Mutation`・`Oracle`・`PersonaTag`） |
| 都市の攻防（`CityDefense`）・改良（`ImprovementContent`）・寝返り（`Loyalty`）・官職（`Offices`）・関係（`Relations`）・資源（`ResourceContent`）・空間（`Spatial`） | 書き | `FXWModifierConditionRegistrar` | 自分が判定できる条件を登録（`HasGarrison`・`Improvement`・`Undivided`・`Peer`・`AtWar`・`Resource`・`Within`・`NeighborCount`） |
| 領地（`Territory`） | 書き | `FXWModifierTerritoryRegistrar` | 「同じ領地の他の都市」の引き方を登録（`>Territory` 用） |
| 都市の産出（`XWWorld`）・収入（`Revenue`）・安寧（`Serenity`）・寝返り・都市防衛（`CityDefense`）・戦闘の神性回復（`Combat`）・打造（`Crafting`）・術式研究（`SkillResearch`）・序列（`Sequence`）・交易路（`TradeRoutes`）・注視（`Gaze`）・外交（`Diplomacy`）・任務（`Errands`）・上奏（`Memorials`）・災害・探索（`Exploration`）・立場（`Stances`）・絆（`Bonds`）ほか多数 | 読み | `XWModifiers::Get`・`Apply`・`GetYields`・`GetYieldPercents`・`GetActiveHits` | 最終値を得る（例：任務の進度は人の効果 `ErrandProgress`、移動力は `Movement`、注視は `OwnGodGazePct` / `OtherGodGazePct`） |
| 都市画面・体制画面（`SXWCityPage`・`SXWRegimePanel`）・規則 AI（`Rules`）・解放文（`UnlockTexts`） | 読み | `XWModifiers::Apply`・`XWBuildingModifiers::GetOwnValue` / `GetOwnYields`・`DescribeEntries` | 表示と建物の評価 |
| 戦闘（`CombatAction`）・領域（`Domains`）・戦場（`BattleZones`） | 書き・読み | `XWEffectExec::Run`・`FBattleEffects` の各関数・`FXWEffectCombatHostRegistrar` | 術式を走らせ、効果を貼り、イベントを流す。宿主として打撃・射程を提供 |
| 術式（`SkillEffects`・`NeutralSkillPool`） | 書き・読み | `XWStatusTable::ValidateStatusTags`・`FXWEffectSkillLookupRegistrar` | 術式データの検査、術式の検索を登録 |
| 心気（`Morale`） | 書き | `XWEffectExec::SetMoraleReader` | 心気を読む条件のために読み方を登録 |
| 開発コマンド | 読み・書き | `XW.Mod`・`XW.Mod.Add`・`XW.Mod.Clear` | 最終値と内訳の確認、デバッグ用条目（セーブに入らない） |

| 守ること | 内容 |
| --- | --- |
| 提供者の書き方 | `FModifierQuery` を受け、`Query.Wants(効果)` を確かめてから条目をコピーし、表示名は `Query.bNames` のときだけ埋める。差し出す順序は固定（決定性） |
| 作用対象を合わせる | 効果目録の作用対象と読む対象が違う条目は数えない。`>Territory` / `>Civ` は都市の効果だけに書ける（他は読表エラー） |
| 効果は戦闘・術式を呼ばない | 打撃や術式の借用は必ず `XWEffectHost` 経由（`C1-08`） |
| 乱数 | 効果の確率は「効果」用ストリーム（`EXWRandom::Effects`）で引く |

## 主なルール

### 加算層

| ルール | 内容 |
| --- | --- |
| 1 条の形 | 出どころ → 効果 → 数値 → 条件表（Freeciv の `effects.ruleset` に倣う）。効果は共通の目録 `ModifierEffects.csv`（現在 113 件：都市 58・人 24・文明 21・タイル 10） |
| 合算 | 最終値 = (基礎値 + 点数の和 + 最大値) × (1 + 百分率の和 / 100) × Π(1 + 独立乗区 / 100)。フラグは 1 条でも > 0 なら成立。`Max` は最大の 1 条だけ（多段の置き換え用、例：星が与える都市防衛の減傷、神性の回復） |
| 条件 | 種類 + 名前 + 範囲 + 否定。範囲は読む対象から換算（都市を読むとき Civ = その文明、Tile = 都市中心；人を読むとき City = 居る都市；文明を読むとき City = 首都）。換算できなければ不成立 |
| 骨格が持つ条件 | `Capital`・`HasBuilding`・`Water`・`EraAtLeast`・`Faith`・`RankAtLeast`・`RankBelow`・`OutsideBorders`・`BorderCity`・`CapturedWithin`・`Terrain`・`Feature`・`River`・`Elevation`。他は各系統が登録（前節） |
| 条目の書き方 | 各系統の表の `Effects` 列：`効果 数値 [| 条件 …]`、複数は `;` 区切り、条件は `[!]種類[:名前][@範囲]`。例：`Serenity 1 | Capital ; YieldPct.Gold 10 | !AtWar@Civ`。`ParseEntries` が読表時に効果・条件・名前・範囲の誤りを報告 |
| 1 タイルだけで計算 | 規則 AI の「想定マップ」や改良後の予測など世界の無い場面用に、`TileYield.*` と「1 タイルで判定できる」条件（地形・地物・川・起伏）だけを使う別経路（`CheckTileLocal`・`SumTileYields`）。改良表の `Effects` はこの経路 |
| 領地へ広げる | 都市の条目に `| >Territory`：出どころの都市が属する組織の領地の全都市に効く（条件は効く側の都市で判定） |
| 全国の都市へ | `| >Civ`：提供者自身が自国の全都市に配る（現在は構築神跡のみ） |
| 問い合わせの絞り込み | `Get` / `Apply` は 1 効果のみ・表示名なし、`GetYields` は全部・表示名なし、`Explain` は 1 効果・表示名あり。`>Territory` を書いた効果を読表時に覚えておき、該当しない問いでは他都市を集めない |

### 戦闘層

| ルール | 内容 |
| --- | --- |
| 施加の順序 | 目標の妥当性 → トリガー条件 → 確率判定（乱数を消費）→ 免疫／阻止 → 同類の有無 → 積み重ね／上書き／拒否 → インスタンスの作成・更新 → 監視と属性修正の登録 → 結果の記録（`EApplyStage`） |
| 刷新と衝突 | 同じ人に同じ術式が出した同じ修正（分類・ダメージ種類・増減・層・タグが一致）は、施した人に関係なく：同じターンに別の人がもう一度 = 衝突で後着が無効、別のターン = 刷新で強い方が残る（同じ強さなら期限だけ戻す）。領域の常駐効果と、層や組を書いたものは対象外 |
| 免疫と浄化は別物 | 免疫は新しい状態を拒むが既存は消さない／浄化は既存を消すが再施加は防がない |
| 状態表 | `Statuses.csv`（Id・分類・封じる行動権・持続ダメージが攻撃か策略か・免控で防げるか・浄化可否・有益・即時・状態組の構成員）。主な状態：控制 `Silence`・`Disarm`・`Stun`・`Berserk`・`Taunt`・`HealBlock`；持続ダメージ `Bleed`（攻撃）・`Burn`（策略）；行動 `Initiative`・`Combo`・`Counter`・`Splash`・`Guard`・`Dodge`・`Block`・`ControlImmune`；回復と除去 `Regen`・`FirstAid`・`Lifesteal`・`Cleanse`・`Dispel`。ほかに状態組（`ControlGroup.*`・`NegativeGroup.Nine`・`DotGroup.Any`）と術式専用の標識 `Mark.*` |
| 状態組 | 「ある状態を持つか」で状態組を問えば、組のどれか 1 つで成立 |
| 流血と燃焼 | 1 回のダメージは「攻撃／策略」と「通常攻撃／主動／追撃／持続／反撃」の 2 種類を持つ。`Bleed` 修正は「攻撃 + 持続」だけ、`Burn` は「策略 + 持続」だけに効く |
| 護衛の相手 | 単体護衛で目標が無いときは、距離内で施術者が最も気にかけている味方（`XWBonds::GetCare`）、いなければ最も近い味方 |
| 距離 | 「距離内」の選び方は空間骨格の断崖距離、同距離は螺旋順。「隣接」は空間骨格の隣接（断崖越しは除く） |
| 領域 | 神賜の領域が動いていて目標が無いとき、味方／敵の単体・群体は施術者を中心に領域距離内の全員 |
| トリガー | 自分の確率 `TriggerChance`（1 回の判定で子命令すべてを決める）、`MissGrow` で外れるたびに累積、`OncePerRound` で毎ラウンド 1 回、`DamageType` で特定の種類だけ。触発回数・発効回数は別々に減らす（実際に何かした回だけ発効回数を減らす） |
| 戦闘イベント | `BeforeDealDamage` / `BeforeDamage`（実際の計算時、能力値を読む前。予測では流さない）、`ControlAboutToApply`（免控の後・施加の前、`BlockStatus` で取り消せる）、`StatusApplied`（新規に貼られた後）、`AttributeLowered`、`Evaded` など |
| 寿命 | 世界ターンをまたいで残り、毎ターン残りラウンド −1、0 で除去。常駐（−1）は残る。人が死ねば全て除去 |

## 保留中の問題（挂起）

| 番号 | 内容 |
| --- | --- |
| Q-173 | 「出どころが倒れたら効果を消す」が繋がっていない：`FBattleEffects::OnSourceWounded` を誰も呼ばず、`FEffectInstance::bPersistsAfterSourceWounded`（セーブに入る）が偽になることがない。規則を決めて繋ぐか、フィールドごと削る（設計待ち） |

## 状態とセーブ

| 状態 | 場所 | セーブ |
| --- | --- | --- |
| 人に貼られた効果インスタンスと次の Id | `FXWWorld::Effects`（`FBattleEffects`） | 世界のセーブ `Effects` 区画（`Effects`・`NextId`） |
| 発火中のトリガー Id、再帰深度 | `FBattleEffects::FiringIds`・`DispatchDepth` | 入らない |
| 効果目録・状態表・建物の条目 | 各モジュール内（読表結果） | 入らない |
| 登録された提供者・条件・領地の引き方・宿主 | 各モジュール内 | 入らない |
| `Get` のキャッシュ | `XWModifiers` 内部 | 入らない |
| 開発コマンドのデバッグ条目（`XW.Mod.Add`） | 世界の一時ブロック `FWorldScratch::DevModifiers`（`FDevModifierScratch`、`World/DevModifierScratch.h`） | 入らない（ロードや別の局で消える） |

加算層は状態を持たず、毎回出どころから集め直す。効果インスタンスはトリガー（`EBattleEvent`）などの列挙を `uint8` の序数でセーブするため、列挙値は末尾にだけ足し、並びを変えるならセーブ版を上げる（版が違うセーブは読まない）。

## 文字表

| ファイル | キー接頭辞 | 用途 |
| --- | --- | --- |
| `zh-Hans/Data.csv`・`ja/Data.csv` | `ModifierEffects.<Id>.Name` | 効果目録の表示名（探索関係の一部は `Explore.csv`） |
| 同上 | `ModifierConditions.<種類>.Name` | 条件の表示名 |
| 同上 | `Statuses.<Id>.Name` | 状態の表示名 |
| `zh-Hans/Core.csv`・`ja/Core.csv` | `Modifier.Entry`・`Modifier.EntryIf`・`Common.ListSep` | 条目の人向け文字列（「効果名 +数値（条件）」） |
| `zh-Hans/Enums.csv`・`ja/Enums.csv` | `Enum.EEffectVerb.*`・`Enum.EOpTarget.*`・`Enum.EDamageFilter.*`・`Enum.EBattleEvent.*` | 動詞・目標・ダメージ種類・戦闘イベントの表示名 |

## 画面

この系統を専用に見せる画面は無い（`_Coverage.md` でも「界面展示なし」）。画面は読むだけ：都市画面が産出を出どころ別に分けるとき `XWModifiers::GetActiveHits` を読む（C3 第 13 歩）。該当は `DocsJA/ui.md` の `UI.CityPanel`（城市面板）の行を参照。
