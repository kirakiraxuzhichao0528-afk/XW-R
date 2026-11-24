# 戦闘（战斗）

<!-- AUTO:BEGIN（scripts/gen_docs_ja.py が生成。手で直さない） -->
| 項目 | 内容 |
| --- | --- |
| ID | `BASE.Combat` |
| 系統 | 国家（`NATIONS`） |
| 層 | L3 |
| 実装状況 | 稼働中 |
| 中国語の原本 | `DevDocs/2-Systems/NATIONS/战斗.md` |

### 依存関係

| 方向 | 系統 ID |
| --- | --- |
| 上流（これが呼ぶ・読む） | — |
| 下流（これを呼ぶ・読む） | — |

### コードの場所

| 単位 | ファイル |
| --- | --- |
| `XWCore: World/Combat` | `Source/XWCore/Public/World/Combat.h`<br>`Source/XWCore/Private/World/Combat.cpp` |
| `XWCore: World/CombatAction` | `Source/XWCore/Private/World/CombatAction.cpp` |
| `XWCore: World/BattleZones` | `Source/XWCore/Public/World/BattleZones.h`<br>`Source/XWCore/Private/World/BattleZones.cpp` |
| `XWCore: World/Morale` | `Source/XWCore/Public/World/Morale.h`<br>`Source/XWCore/Private/World/Morale.cpp` |
| `XWCore: World/Captives` | `Source/XWCore/Public/World/Captives.h`<br>`Source/XWCore/Private/World/Captives.cpp` |
| `XWCore: World/Assassination` | `Source/XWCore/Public/World/Assassination.h`<br>`Source/XWCore/Private/World/Assassination.cpp` |
| `XWCore: World/BattleLog` | `Source/XWCore/Public/World/BattleLog.h`<br>`Source/XWCore/Private/World/BattleLog.cpp` |
| `XWCore: World/BattleLogScratch` | `Source/XWCore/Public/World/BattleLogScratch.h` |

### データ表（`Content/XW/Data/`）

- `Params.csv#Combat`
- `Params.csv#Morale`
- `Params.csv#Captives`
- `Params.csv#Assassins`

### 骨格（共有データ）との関係

| 骨格 | 読み書き |
| --- | --- |
| `BASE.Spatial` | 読み |
| `BASE.Effects` | 読み書き |
| `BASE.Chronicle` | 読み書き |
| `BASE.Network` | 読み書き |
| `BASE.Errands` | 読み書き |
| `YOG.Reason` | 読み書き |
| `AGENT.Sequence` | 読み |
<!-- AUTO:END -->

## 概要

地図上の人対人の戦い：行動（術式・通常攻撃・追撃）、ダメージの着弾、瀕死、処刑と救助、戦闘区域と行動順を扱う。あわせて L7b で入った士気（崩壊と奮起）・小隊・捕縛と囚人・暗殺もこの系統に属する。
1 ターン = 1 年で、両軍が出会うとその年のうちに規則 AI（规则兜底）が数ラウンド自動で戦う。玩家は一切指揮せず、主人公も出陣しない。結果は観戦ページで年ごとに再生して見るだけである。
攻防の数値（パネル・ダメージ式）と「交戦中か」の読み取りは [敵味方と交戦](BASE_CombatState.md)、城の防衛は [都市攻防](BASE_CityDefense.md)、怪物の行動は [怪物](LAND_Monsters.md) が持つ。
神跡戦（隠し帯）と神戦・シュブ遠征（星空）は別のレイヤーに展開するが、行動・ダメージ・瀕死はこの系統の規則を使う。

## 構成要素

### 主なデータ構造

| 名前 | 場所 | 内容 |
| --- | --- | --- |
| `FBattleZone` | `BattleZones.h` | 戦闘区域 1 つ：行動順 `Order`、いま何番目か `Cursor`、城の枠 `Cities`（その枠の `Order` は城の射手守備兵） |
| `XWCombat::FActOrder` | `Combat.h` | 1 回の行動の指示：通常攻撃のマス `AttackTile`、術式の目標マス `SkillTiles`、城として撃つ `AsCity` |
| `XWCombat::FActReport` / `FAttackReport` | `Combat.h` | 行動の結果（放った術式、援護で誰が受けたか、反撃ダメージ、占領した城など） |
| `EAttackResult` / `EFallenActionResult` | `Combat.h` | 攻撃・処刑 / 救助の可否コード（`CliffBlocked`、`NotYourTurn`、`CityCannotShoot` など） |
| `XWCombat::FCombatMonsterHooks` | `Combat.h` | 怪物側が登録する 4 つのフック（`Act` / `Slay` / `TickRecovery` / `ResolveDeaths`） |
| `FMoraleParams` / `FWorldMorale` / `EMoraleBreak` | `Morale.h` | 士気の数値、士気の状態（崩壊中・判定済み・戦闘で加わった恐怖・奮起の期限・小隊の集中目標）、崩壊 4 種（`Flee` / `Berserk` / `Freeze` / `Surrender`） |
| `FCaptiveParams` / `FWorldCaptives` / `ECaptureResult` | `Captives.h` | 捕縛と落城処置の数値、処置記録（`Disposed` / `Entrants`）、捕縛の可否コード |
| `FAssassinParams` | `Assassination.h` | 暗殺の数値（護衛の上限、小戦闘のラウンド数、私的暗殺の閾値） |
| `FBattleRecord` / `FBattleRound` / `FBattleUnit` / `FBattleAct` / `EBattleActKind` | `BattleLog.h` | 観戦記録：1 場の戦い、ラウンドごとの行動順と各人のスナップショット、1 撃ごとの出来事（`Hit` / `Evade` / `Downed` / `Broke` / `Inspired` / `Captured`） |

### 関数群

| まとまり | 主な関数 | 役割 |
| --- | --- | --- |
| 行動 | `XWCombat::Act` / `CanAct` / `Attack` / `PerformBasicAttack` | 能動術式 → 通常攻撃（援護・反撃）→ 追撃術式。`CanAct` は世界を変えない事前チェック |
| ダメージ | `XWCombat::ComputeHit` / `PreviewHit` / `ApplyHit` / `ApplyDamage` / `RollBaseDamage` | ダメージ計算（乱数は世界の乱数流 `EXWRandom::Combat`）、着弾、瀕死化 |
| 術式の代行 | `XWCombat::CastSkillAs` / `RecastScaled` / `TickNow` / `GetFireChance` / `IgniteReachable` | 効果からの再発動・持続ダメージの即時 1 回・発動率・引火の射程無視 |
| 距離・数値 | `XWCombat::GetAttackRange` / `GetStatsIn` / `EnsureHealthIn` / `GetCityEngagedRecoveryPct` | 射程（武器の距離段 + 修正）、世界内の数値（神性上限効果込み） |
| 瀕死の人 | `XWCombat::ExecuteFallen` / `RescueFallen` / `Execute` / `TickDowned` | 同じマスでの処刑・救助、瀕死の期限切れ死 |
| 毎ターン | `XWCombat::TickCombat` / `TickRecovery` / `TickPeriodic` / `TickEngagement` / `ExpireDisengaged` / `DispatchRoundBegin` / `DispatchRoundEnd` | 回復（神性回補）、持続効果、交戦状態の更新、ラウンド開始・終了のトリガ |
| 戦闘区域 | `XWBattle::BeginRound` / `AdvanceAll` / `FinishRound` / `OnEngaged` / `Pass` / `PassCity` / `IsTurnOf` / `GetCurrentActor` | 区域分け・行動順・順番待ち・空過 |
| 登録口 | `FXWCombatMonsterHooksRegistrar` / `FXWBattleAutoActRegistrar` / `XWBattle::AddRoundListener` | 他系統が cpp から登録（戦闘は相手を直接呼ばない） |
| 士気・小隊 | `XWMorale::CheckBottom` / `AddBattleTerror` / `PickBreak` / `GetInspireChance` / `GetDamageFactor` / `OnHit` / `GetFocus` / `FollowLeaders` / `TickTurn` | 士気の底判定、崩壊の種類選び、奮起の加ダメ、小隊の追従と集中攻撃 |
| 捕縛・囚人 | `XWCaptives::CanCapture` / `Capture` / `Imprison` / `Free` / `GetRansom` / `Pillage` / `Massacre` / `CanSack` / `Check` / `Execute` / `TickTurn` / `TickYear` | 捕縛、投獄・釈放、身代金、落城後の略奪・虐殺、関連勅令 |
| 暗殺 | `XWAssassins::TickTurn` / `Strike` / `TryFactionPlot` / `TryPrivatePlot` / `RunPrivatePlots` | 刺客の接近と襲撃、派閥頭目・私怨による暗殺 |
| 観戦記録 | `XWBattleLog::GetAll` / `GetLatestTurn` / `GetVisible` | 観戦ページ用の読み取り口 |

### 処理の流れ（1 年）

| 時機 | 処理 |
| --- | --- |
| ターン頭（「前往」の移動後、規則 AI の前） | `XWMorale::FollowLeaders`：小隊の隊員が隊長のそばへ |
| ラウンド開始 | 領域の再計算 → `DispatchRoundBegin` → `XWBattle::BeginRound`（区域分け・行動順）→ 観戦記録へラウンド通知 |
| 規則 AI の行動 | `XWRules::RunBattles`：各区域で順番に `Act` または空過 |
| ターン結算 | `XWRules::ContinueBattles` で残り `BattleRoundsPerYear − 1` ラウンドを続行 → `TickCombat`（回復・瀕死など） |
| 各文明の結算（盟約の後、任務推進の前） | 士気の解除と恐怖の減衰 → 落城処置（規則 AI の略奪・虐殺）→ 刺客の接近と襲撃 |
| 年頭（盟約の後） | 囚人：元の国の関係値、規則 AI の投降勧告（`XWCaptives::TickYear`） |

## 主なルール

| 項目 | ルール |
| --- | --- |
| 血 = 神性 | 体力上限は凝縮した神性上限（`FPerson::GetDivinityCeiling`）に効果「神性上限」`DivinityCapPct` を掛けたもの（出所は[人物特性](../SOCIETY/BASE_PersonaTags.md)：天使の血筋 +10、生まれつきの凝集 +5）。怪物は種族表の値 |
| 1 年に何ラウンド | 1 ターン 1 年。前ターンに組んだ第 1 ラウンドに加え、ターン結算で `Combat.BattleRoundsPerYear`（3、仮）− 1 ラウンド続ける。各ラウンドで交戦者の攻撃回数・移動力を満タンにし、城も再び撃てる。持続効果・術式状態・瀕死カウントは年 1 回 |
| 誰が指揮するか | 全員が規則 AI の戦術で戦う（`XWRules::RunBattles` / `ContinueBattles`）。玩家由来の個人攻撃・空過・城の射撃は退けられる（理由コード `AutoBattle`）。主人公は出陣も駐屯もしない |
| 戦闘区域 | ラウンド開始時、地図上の交戦中の者を断崖距離 `Combat.ZoneRadius`（3）以内でつなげて 1 区域にする。区域ごとの行動順：先手組 → 実効敏捷 → 序列 → 実効四能力合計 → 乱数。交戦中の者は自分の番にだけ行動（移動 + 1 回の行動、または空過） |
| 行動 | 能動術式（距離内に目標があるときだけ発動率を振る）→ 通常攻撃（援護・反撃・横薙ぎ）→ 追撃術式。1 人 1 ラウンド `Combat.AttacksPerTurn`（1）回、行動後は残り移動力 0 |
| 射程 | 断崖距離（`XWSpatial` の `Cliff`：マス距離 + 高度層差 N ≥ 2 なら N − 1 を加算）で判定、高所ボーナスなし。武器・術式の距離は 1 / 2 / 3 の 3 段。マス距離は足りるが断崖で届かない場合は `CliffBlocked` |
| ダメージ式 | 属性基礎ダメージ（筋力 × 0.30〜0.39 × ダメージ率、防御無視）+ 主ダメージ（兵力 × 区間係数 × 筋力 × ダメージ率 ÷ 防御項）。策略ダメージは筋力・耐久を知力に置き換える。式そのものは `XWCombatStats::ComputeAttackDamage`（敵味方と交戦のカード） |
| ダメージ倍率 | 怪物でない者が攻撃するとき、相手が怪物なら × (1 + `MonsterDamagePct`)、相手が城の中か城の中心にいれば × (1 + `CityAttackDamagePct`)（どちらも攻撃側の人の効果。出所は人物特性：狩人の家・魔物狩りの胆力・攻城の名手・魔物狩り）。初戦マーク `Mark.FirstBattle`（効果 `FirstBattleDamagePct`）× (1 + 値/100)。奮起中 × `XWMorale::GetDamageFactor`（1.1）。城壁軽減と民兵の長の軽減は都市攻防のカード |
| 卸力・隠身・分兵ほか | 卸力（状態 `Block`）は 1 層消費してそのダメージ × (1 − 値)。`Untargetable` の者は通常攻撃・術式の対象外。攻撃側に「耐久無視」があれば防御を割合で減らす。通常攻撃後に `Splash` があれば隣接の敵にも 1 撃。`SkipPrepare` で準備を飛ばして即時発動 |
| 引火 | `Mark.Ignite` を付けられた者は、付けた側のこのラウンド最初の一撃で回避できない。両者が点火者の展開中の領域内なら射程無視（`IgniteReachable`） |
| 護衛 | 護衛者は被保護者から `Combat.GuardDistance`（1）以内のときだけ肩代わりする |
| 瀕死 | 神性 0 で瀕死：動けず、マスを占めない。負傷兵は毎ターン × `Combat.WoundedDecayPerTurn`（0.87）。`Combat.DownedDeathTurns`（5）ターンで死亡。準神は倒れても死なない（神性は国庫そのもので、0 になっても極度に弱るだけ） |
| 処刑と救助 | 同じマスの敵が処刑（理性はヨグへ、装備はその場に落ち、特質は処刑者へ）。同じ側の者が救助すると最寄りの自国の城へ送られる（文明のない者は信じる神の文明の城へ送られ入籍） |
| 神性回補（コード上の名は「征兵」） | 負傷分：自分の城に戻れば 1 ターンで全回復。戦死分：神性上限の割合で回補。自国の各城で毎年最低 `Combat.RecoveryBasePct`（40%）、建物の効果 `DivinityRecovery` が高ければそちら。国庫の神性は使わない。交戦中の城では各人毎ターン上限の `CityEngagedRecoveryPct`（5%）。野外（城外・地図上・瀕死でない・このターン交戦なし）は毎ターン上限の `FieldRecoveryPct`（20%）、金 `FieldRecoveryGold`（4）を出発した城の蔵から払う |
| 士気の下がり方 | 士気 = 民心の個人士気（`XWSerenity::GetPersonMorale`、0〜100）。同じ区域で味方が瀕死：恐怖 +`AllyDownTerror`（10）。それが大切な人（好感 ≥ `CherishedLine` 40）なら恐怖 +`CherishedDownTerror`（25）と怒り +`CherishedDownAnger`（20）。味方の半数以上が瀕死になった一撃で +`HalfDownTerror`（20）。1 階以上上の者に当てられると +`HitByHigherTerror`（5）。交戦離脱後は戦闘で加わった恐怖が毎ターン `DisengagedTerrorDecay`（10）ずつ引く |
| 士気の底 | 士気 ≤ `Morale.BreakLine`（20）で 1 戦 1 人 1 回だけ判定。奮起確率 = `InspireBase`（25）+（自国の王への恩の平均 − `InspireGracePivot` 20）× `InspirePerGrace`（1）、5〜75% に制限。残りは崩壊 |
| 崩壊 4 種 | 劣勢機能で選ぶ：外向感覚・外向感情 → 狂乱（最寄りの者を敵味方問わず 1 ラウンド攻撃）。外向直観・内向感情 → 逃走（最寄りの敵から最も遠い方向へ、離脱まで）。内向感覚・内向思考 → 硬直（2 ラウンド空過）。内向直観・外向思考 → 投降（動かず、捕縛可能、離脱まで）。崩壊者の番は士気側が代行（`FXWBattleAutoActRegistrar`） |
| 連鎖と奮起 | 崩壊：同じ隊・同じ区域の立っている味方に恐怖 +`ContagionTerror`（10、連鎖判定あり）、同じ隊の者は崩壊者への憎しみ +`ContagionHatred`（2.5）。奮起：自分の恐怖を 0 に、`InspireRadius`（2）マス内の味方（自分含む）のダメージ +`InspireDamagePct`（10%）を `InspireTurns`（2）ラウンド、他人の恐怖 −10 |
| 小隊 | 同じ任務の隊長 + 隊員（別の編成は作らない）。隊員は毎ターン隊長のそばへ（探索の隊は除く）。隊長が瀕死なら序列最上位の隊員が引き継ぐ（`XWErrands::SetLeader`）。目標選びは大規模言語モデルの集中目標の次に、隊長が殴っている相手（`GetFocus`） |
| 召還 | 交戦中に召還された者（派遣の `Return`）は自分の番に攻撃せず撤退して帰城する |
| 捕縛 | 個人指令 `CaptureFallen`：同じマスの瀕死の敵、隣接（≤ 1 マス）の投降した敵が対象。その回の行動を使い、最寄りの自国の城へ押送して囚人にする。規則 AI は瀕死の者が信徒以上なら捕縛、凡人は処刑 |
| 暗殺 | 勅令「暗殺」（密令、外交 2、危険度 30）が任務 `Assassinate` を開く（隠密、秘匿度 30、期限 8、徒歩）。担当者 + 隊員 1 名まで、目標は他国の 1 人。毎ターン目標へ近づき（城内なら城の縁まで）、着いたら区域に乗らない小戦闘：`Assassins.Rounds`（2）ラウンド、刺客が先手、目標のそばの護衛（同じ城の自国の二級以上の職・義兄弟・最愛、`MaxGuards` 3 人まで）が肩代わりし反撃。目標が瀕死ならその場で処刑して成功。瀕死の刺客は目標国の囚人、失敗はすべて露見（密令の漏洩） |
| 派閥・私怨の暗殺 | 擁立派閥が反撃するとき（世界イベント `FactionBacklash`）、主人公の国で実力 ≥ `Assassins.FactionPlotStrength`（1 = 王）の派閥の頭目が主人公暗殺の任務を開く。個人目標「復讐」で憎しみ ≥ `PrivatePlotHatred`（70）の者は年頭に自腹 `PrivatePlotGold`（30）金で暗殺を開く。露見すると相手の憎しみ +30、王の信頼 −20 |
| 効果の宿主・怪物フック | `CombatAction.cpp` は `FXWEffectCombatHostRegistrar` で効果骨格に攻撃距離・ダメージ計算・着弾・通常攻撃・術式代行を登録。怪物の行動・死亡・休養・死亡処理は `FXWCombatMonsterHooksRegistrar` 経由で呼ぶ |
| 別レイヤーの戦い | 神跡戦（探索の隊が地図南の隠し帯に移って戦う、[探索](../GROWTH/AGENT_Exploration.md)）、神戦とシュブ遠征（星空のレイヤー、[外神](../GODS/YOG_OuterGods.md)）は別レイヤーに展開する。行動・ダメージ・瀕死はこのカードの規則、1 年のラウンド数は `Combat.BattleRoundsPerYear` |

> コードとの差：`Combat.h` 冒頭の長い注釈（重傷・30% で起立など）は旧仕様のままで、現在の挙動ではない。「征兵」という呼び方は UI・百科では「神性回補」に改める予定（Q-153）。

## 状態とセーブ

| 状態 | 場所 | セーブ |
| --- | --- | --- |
| 戦闘区域と行動順 | `FXWWorld::BattleZones`（`TArray<FBattleZone>`） | 入る |
| 人ごとの戦闘状態 | `FPerson` の `AttacksLeft`・`LastEngagedTurn`・`EngagedSinceTurn`・`DownedTurn`・`WoundedTroops`・`bIncapacitated`・`MovementLeft` | 人と一緒に入る |
| 士気 | `FXWWorld::Morale`（`FWorldMorale`：`Breaks`・`Checked`・`BattleTerror`・`Inspired`・`Focus`） | 入る（L7b） |
| 落城処置 | `FXWWorld::Captives`（`FWorldCaptives`：処置済みの城 `Disposed`、その回に攻め落とした城と最初の入城者 `Entrants`） | 入る（L7b） |
| 囚人 | 関係ネットワークの身分「囚」`Captive`（人 → 城） | 関係ネットワークとして入る |
| 観戦記録 | `XWBattleLog`（世界の一時ブロック `FWorldScratch::BattleLog`、メモリのみ。今年と前年だけ） | 入らない。ロードで空になり、ロード前の戦いは見られない |

## 文字表

`zh-Hans` と `ja` の両方に同じキーがある。

| ファイル | キー接頭辞 | 用途 |
| --- | --- | --- |
| `Enums.csv` | `Enum.EAttackResult.*`・`Enum.EFallenActionResult.*`・`Enum.ECaptureResult.*` | 攻撃・処刑 / 救助・捕縛の可否表示 |
| `Enums.csv` | `Enum.EWorldEventKind.MoraleBroke`・`MoraleInspired`・`CaptiveFreed` | 世界イベント名（士気崩壊・奮起・釈放） |
| `Core.csv` | `Command.CaptiveNotHeld`・`Command.CaptiveNoCity`・`Command.RansomRefused`・`Command.RecruitRefused`・`Command.SackNotJustCaptured`・`Command.AssassinTooMany`・`Command.EdictNoTarget`・`Command.EdictNoGold`・`Command.AutoBattle` | 勅令・指令が下せない理由 |
| `Data.csv` | `Edicts.<Id>.Name / .Desc`（`Assassinate`・`ReleaseCaptive`・`RansomCaptive`・`RecruitCaptive`・`ExecuteCaptive`・`Imprison`・`Pillage`・`Massacre`）、`ErrandKinds.Assassinate.*`・`ErrandPlans.Assassinate.*` | 勅令名・説明、暗殺任務の名前と手立て |
| `UI_GodWar.csv` | `UI.Battle.*` | 観戦ページ（士気は ja で「士気」、瀕死は「瀕死」） |

崩壊の種類は `GetMoraleBreakId` の英字 Id（`Flee` など）で持ち、表示は `UI.Battle.*` 側で文にする。

## 画面

| 画面 | 内容 |
| --- | --- |
| 観戦 | 今年の戦いの再生。1 人ごとに神性バーと士気バー、小札（奮起・崩壊・瀕死・士気低下）、行動順の帯、本年の戦果カード（年代記の `CityCaptured`・`CityHeld`・`OuterSlain`・`GodWarFailed`・`ShubSlain`・`ShubExpeditionLost` と `XWPacts::GetWarScore` を読む）。世界を変えるボタンはなく、捕縛も規則が行い結果を戦果カードの「続いて」に書く。`DocsJA/ui.md` の『观战（観戦）』の行を参照 |
| 人物パネル | 戦闘パネル（四能力・神性など）。`DocsJA/ui.md` の『人物面板（人物パネル）』の行を参照 |
| 都市パネル | 「城防と災害」ページの「囚われた者」ブロック（`XWCaptives::GetCaptureRecord`）。`DocsJA/ui.md` の『城市面板（都市パネル）』の行を参照 |
| 任務 | 暗殺任務がどこまで近づいたかを任務一覧に出す（L7b の残り、未実装）。`DocsJA/ui.md` の『差事（任務）』の行を参照 |

暗殺・囚人の処置・略奪・虐殺は勅令として臨世の勅令書（『谕令单（勅令書）』）から下す。

## 保留中の問題（挂起）

| 番号 | 内容 |
| --- | --- |
| Q-234 | 戦闘の編成時に相手の流派（神跡の番人・怪物・外神）を画面に出す。`Statuses.csv` に流派の列と `FStatusDef::School`、XWCore に「この相手の流派」を返す口、編成画面 `SXWGodWarTeam` / `SXWEdictSheet` の表示の 3 か所が要る。44 の状態すべてに流派があるわけではなく（印・編組・回復など）、列の値を先に決める。待設計 |
| Q-153 | 規則上の「征兵」（戦死分の神性を城で上限の割合だけ補う）という呼び方が、本作に徴兵はないという方針と食い違う。UI・百科は「神性回補」に統一し、カードの「征兵」も改める。待改名 |
| Q-225 | 釣り合いの目標（古典後期に主教 3 人で神跡 1 つを探索し切れる）を確かめるシナリオがない。シナリオを作って数を調べると長時間シミュレーションが変わる。待対応 |
