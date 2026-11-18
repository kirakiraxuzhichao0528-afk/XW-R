# 外なる神（外神）

<!-- AUTO:BEGIN（scripts/gen_docs_ja.py が生成。手で直さない） -->
| 項目 | 内容 |
| --- | --- |
| ID | `YOG.OuterGods` |
| 系統 | 神々（`GODS`） |
| 層 | L3 |
| 実装状況 | 稼働中 |
| 中国語の原本 | `DevDocs/2-Systems/GODS/外神.md` |

### 依存関係

| 方向 | 系統 ID |
| --- | --- |
| 上流（これが呼ぶ・読む） | — |
| 下流（これを呼ぶ・読む） | `BASE.Story` |

### コードの場所

| 単位 | ファイル |
| --- | --- |
| `XWCore: World/OuterGods` | `Source/XWCore/Public/World/OuterGods.h`<br>`Source/XWCore/Private/World/OuterGods.cpp` |
| `XWCore: World/Nyarlathotep` | `Source/XWCore/Public/World/Nyarlathotep.h`<br>`Source/XWCore/Private/World/Nyarlathotep.cpp` |
| `XWCore: World/GodWar` | `Source/XWCore/Public/World/GodWar.h`<br>`Source/XWCore/Private/World/GodWar.cpp` |
| `XWCore: World/Ultimates` | `Source/XWCore/Public/World/Ultimates.h`<br>`Source/XWCore/Private/World/Ultimates.cpp` |

### データ表（`Content/XW/Data/`）

- `Params.csv#Nyar`
- `Params.csv#OuterGods`
- `OuterGodsBeyond.csv`
- `Params.csv#StarBattle`
- `Params.csv#Expedition`
- `Params.csv#Ultimate`
- `Ultimates.csv`
- `Monsters.csv`

### 骨格（共有データ）との関係

| 骨格 | 読み書き |
| --- | --- |
| `BASE.Chronicle` | 書き |
| `BASE.Network` | 読み書き |
| `YOG.Reason` | 読み書き |
<!-- AUTO:END -->

## 概要

世界の外から迫る神々と、それを阻む二層の障壁、そして終局を扱う系統。開局時から旧支配者 6 柱は天（障壁の間）にあり、内層の障壁が撤去されると旧神に絡め取られなかった旧支配者が地上へ降臨し、外層の外の外なる神 6 柱が一定間隔で次々と落ちてくる。地上の神は毎年周囲を災厄・緑炎・発狂・怪物で荒らし、地上に同時に 4 柱そろえばアザトースが目覚めて一局が終わる。
プレイヤー側の手段は、飛べる者の編隊で星空の層へ上がって神を討つ「神戦」、準神の「大技」（主人公は万門帰一）、主人公とアダムによる「シュブ＝ニグラス遠征」。ナイアーラトテップの憑依（王を操って戦を起こす）もここに含む。

カード頭部は `refactor: 重做`（`redo: 未排期`）。2.0 の新設計（世界構造第十三・十四節：神ごとの差異の詰め、ナイアーラトテップの暗殺・離間の枝、憑依後の生涯記録の異常など）は D8 で実装予定で、以下は現状。響動の水位・交渉・AI の神狩りは 2026-11-07（D1-1、D1-3）に削除済み。

## 構成要素

### データ構造

| 名前 | 場所 | 内容 |
| --- | --- | --- |
| `FYogBarrier` | `OuterGods.h`、`FXWWorld::YogBarrier` | `bActive`（内層が立っている）・`bLifted`・`LiftedTurn`・`bOuterOpen`（外層に口が開いた）・`bOuterLifted` |
| `EBarrierLiftReason` | `OuterGods.h` | `Time`（年限）・`YogMadness`（ヨグ失智） |
| `FOuterGodDef` / `EOuterHarm` | `OuterGods.h` | `OuterGodsBeyond.csv` の 1 行。祟り方 `Disaster` / `Burn` / `Spawn` / `Madness`、半径、年あたり件数、強度、兆しの年数、星空層での単位 `Unit` |
| `FOuterArrivals` | `OuterGods.h`、`FXWWorld::OuterArrivals` | 次の到来の回合 `NextTurn`・誰か `Next`・何陣目 `Round`・兆し記録済み `bOmenNoted`・落下予定マス `NextTile` |
| `FOuterArrivalParams` | `OuterGods.h` | `Params.csv#OuterGods` |
| `FGodWar` / `FGodWars` | `GodWar.h`、`FXWWorld::GodWars` | 1 つの神戦：神・国・戦場中心 `Arena`・星空単位 `Unit`・編隊 `Team`・開始 `Since`・遠征フラグ `bShub` |
| `FStarBattleParams` / `FExpeditionParams` / `EGodWarResult` | `GodWar.h` | `Params.csv#StarBattle` / `#Expedition`、判定結果（`Busy`・`CannotFly`・`Sealed`・`NoAdam`・`NoHero`・`NoDivinity` など） |
| `FUltimateDef` / `FUltimateParams` / `EUltimateResult` / `FUltimateState` | `Ultimates.h`、`FXWWorld::Ultimates` | `Ultimates.csv` の 1 行、`Params.csv#Ultimate`、結果（`NotQuasiGod`・`BadTarget` など）、今年神話形態を開いた人 `Mythic` |
| `FNyarlathotepState` / `FNyarPossession` / `FNyarHiddenEntry` / `ENyarHidden` | `Nyarlathotep.h`、`FXWWorld::Nyarlathotep` | 隠したこと（`AdamLink`・`AdamFreed`・`Possession`）、憑依（宿主・期間・狙う国 `TargetCiv`）、次の憑依の年 `NextYear` |
| `FGod` の欄 | `Entity/GodTypes.h` | `Presence`（`EGodPresence`：`Beyond` 場外・`Star` 天・`Earth` 地上）・`OuterId`・`OuterRound`・`EarthTile`・`Binding` |

### 関数群

| 名前空間 | 関数 | 役割 |
| --- | --- | --- |
| `XWOuterGods` | `TickArrivals` / `Land` / `GetOmenTile` | 外なる神の順番待ち・兆し・落下 |
| `XWOuterGods` | `TickHarm` | 地上の神の年ごとの祟り |
| `XWOuterGods` | `TickBarrier` / `IsBarrierUp` / `LiftBarriers` | 障壁。内層撤去の瞬間に旧神の絡め取りと旧支配者の降臨 |
| `XWOuterGods` | `TickEndings` / `CountAwakeOnEarth` / `GetAwakeOnEarth` | 世界の終わり（ヨグ失智・アザトース覚醒） |
| `XWOuterGods` | `GetBeyondDefs` / `FindBeyondDef` | 外層の外の神の表 |
| `XWGodWar` | `Check` / `Start` / `CheckExpedition` / `StartExpedition` / `TickYear` | 神戦・遠征の開始と年次清算、他国の組隊 |
| `XWGodWar` | `GetUnitOf` / `FindGodAt` / `GetBlood` / `CheckMember` / `GetTeamBlood` / `GetLandedTurn` | 画面用の読み取り |
| `XWUltimates` | `Check` / `CheckReady` / `PreviewSwap` / `Cast` / `TickYear` / `SetCastListener` / `GetAll` / `FindForPath` | 大技。`SetCastListener` は神託が主人公の大技を権能使用として受けるため |
| `XWNyarlathotep` | `TickYear` / `IsPossessed` / `Hide` / `IsHidden` / `FindHidden` | 憑依と「隠したこと」 |

### 回合内の順序（1 回合 = 1 年）

`XWOuterGods::TickArrivals` → `TickHarm` → `XWUltimates::TickYear`（昨年の神話形態を閉じ、他国の準神が撃つか判定）→ `XWGodWar::TickYear` → `TickBarrier` → `TickEndings` → アダム・ナイアーラトテップ・封印解除・神々の時代（`XWEra::TickGods`）。

## 主なルール

| ルール | 内容 |
| --- | --- |
| 旧支配者は天に | 6 柱は開局から天（`Star`）。旧来の「場外から接近」は B9-4 で削除 |
| 障壁 | 二層。内層が立っている間、到来した神は天に留まり落ちられない。第 `Reason.InnerBarrierLiftYear`（600）年に内層が撤去され、同時に外層に口が開く。ヨグ失智で二層とも撤去。編年史「障壁の撤去」 |
| 内層撤去の瞬間 | 年限による撤去のときだけ：理智線に達した旧神（`Elder`）がハンドル順に、星位図上で最も近い天の旧支配者を 1 柱ずつ絡め取る（`FGod::Binding`、終局まで）。余った旧神は中立。絡め取られなかった旧支配者は降臨（`Earth`）し、自文明の首都 `OuterGods.OldOneDescendNearCapital`（3）マス以内に落ちる（首都がなければ自文明の都市の傍、都市もなければ無作為） |
| 外なる神の到来 | 外層が開くと、星位図で原点に近い順に `OuterGods.ArriveEveryYears`（25）年ごとに 1 柱が落ちる。落下先は全首都から `LandMinCapitalDistance`（8）以上、樹根から `LandMinTreeDistance`（8）以上の無作為な陸地（足りなければ首都距離を緩める、乱数流 `EXWRandom::OuterGods`）。落下の `OmenYears`（表では 10）年前に「兆し」を記し、その時点で落下マスを決めておく（`NextTile`）。6 柱が一巡すると同名で次陣、強度 × `RoundStrengthPct`（120%）の陣数乗 |
| 外層の外の神 | `OuterGodsBeyond.csv` の 6 柱：グロース・トゥールスチャ・ツァトゥグァ・ダオロス・ウボ＝サスラ・アブホース。神（`FGod`、`OuterId` を記録）だが途径・信者なし、理性池から取らず、信奉もされない。神性 = 強度 × `OuterGods.DivinityPerStrength`（1260） |
| 地上の祟り | 毎年、地上の神は `Radius`（4）マス内の最寄り `PerYear` 都市に対し：災厄を呼ぶ（洪水、駄目なら旱魃。`XWDisasters::Strike`）・緑炎（建物を 1 段下げ、1 段のものは解体、宮殿は除く。`BurnBuildingsPerYear` 1 棟、凡人の `BurnDeathPct` 10% 死亡）・発狂（都市の全員の恐怖 +`MadnessTerror` 100）。怪物を生む神は近くに `PerYear` 体の `SpawnSpecies` を生む。降臨した旧支配者は一律に災厄、`OldOneHarmRadius` 4 マス・`OldOneHarmPerYear` 2 都市 |
| 神戦（指令 `GodWar`） | 地上の神（外なる神・降臨した旧支配者）に、飛べる自国の立っている者（天使以上。主人公は禁制解除後）で最大 `StarBattle.MaxTeam`（6）人の編隊を送る。1 柱に同時に 1 編隊。地図南の隠し帯（星空の層）の空き戦場で、神は `Monsters.csv` の Habitat `Star` の単位として現れ、編隊は規則 AI で自動戦闘（年 `Combat.BattleRoundsPerYear` 3 回）。単位が倒れれば神は陨落（4 柱に数えない）・編年史「神戦の勝利」。`FightYearsMax`（2）年経過か全滅で失敗。帰還は落下マスから `ReturnRadius`（3）以内。討たれた外なる神の残骸は新しい天然神跡になる（`OuterGods.CorpseBecomesWonder` = 1） |
| 他国の組隊 | 毎回合、地上で誰とも戦っていない神ごとに、プレイヤー操作でなく別の神と戦っておらず、`StarBattle.AIJoinRadius`（12）マス以内に都市を持つ国が、血の多い順に飛べる者を集め、神の単位の血 × `AIPowerRatio`（1.2）に届けば派遣（1 柱につき年 1 国） |
| シュブ＝ニグラス遠征（指令 `ShubExpedition`） | 主人公のみ。禁制解除済みでアダム救出済み、両者が編隊にいること（`Expedition.RequireAdamAndYog` = 1。アダムが他国に入っていても可）、ほかに自国の飛べる者、最大 `Expedition.MaxTeam`（8）人。自国庫の神性 `Expedition.ShubCost`（4000）を消費。星空の層でシュブ＝ニグラス（`Monster.Outer.Shub`、血 20000）と戦い、同時に 1 回のみ。勝てば結局 `ShubSlain`、2 年経過か全滅で参加者全員死亡（主人公が死ねば主人公死亡の結局） |
| 準神の大技（指令 `Ultimate`） | 準神 1 人に 1 技（`Ultimates.csv`、途径ごと。称号は `God.<途径>.Trait`）。条件：準神、途径に大技がある、主人公は禁制解除済み、自国庫の神性 ≥ `Cost`（2000）、目標が大地図上。防げない。自国庫から 2000 を消費し、半径 `Radius`（3）内で `Ops` を順に実行（眠り・凍死・焼死・黄の印 = `Ultimate.MaddenDeathPct` 50% が同士討ちで死・蛇化・溺死・無主の都市化・建物全壊・都市破壊・地形の大洋 / 雪原 / 草原化・火山土・自国民の神性全快 / 他国民の神性枯渇）。その年は神話形態（翌年閉じる）。全世界の各国が撃った国に `Grievance`（60）の恨み（`EOpinionSource::Ultimate`）。編年史「大技の発動」 |
| 万門帰一（`Move:Region`） | 主人公のみ。Tile と Tiles[0] の 2 区画（海上可、地図外・帯の中は不可、重なれば `BadTarget`）を丸ごと入れ替える。マス（地形・地貌・資源・改良・神跡・川）、都市心が区画内の都市とその領土、立っている者、探索点、巣、地上の神がそれぞれの区画とともに移る。境界をまたぐ川は切断。最後に都市心が水上にない・1 マス 1 都市を検査し、各国の視界を再計算 |
| 他国の準神 | 毎年、非プレイヤー国の準神のうち、傾向「野心」≥ `Ultimate.AmbitionLine`（70）か、心境が `FrenzyMoodLine`（60）に達した者は自ら撃つ。慎重な者は亡国の瀬戸際（首都だけが残り、首都 `BesiegeRadius`（2）マス内に交戦国の者）だけ。目標は交戦国の最寄り都市の都市心。1 人年 1 回 |
| ナイアーラトテップの憑依 | 姿のない世界の行為者（地図にいない、殺せない、パネルなし。乱数流 `EXWRandom::Nyarlathotep`）。第 `Nyar.FirstYear`（50）年から `GapMin`～`GapMax`（15～30）年ごとに判定、同時に 1 人。宿主はプレイヤー以外の王のうち、交戦していない国への恨みが最も深く `TenseGrievance`（40）以上の組。`StayMin`～`StayMax`（3～5）年、満了まで離れない。憑依の年、宿主の国はその国に恨み +`HatredAdd`（60、出所は「剧情」と記録し正体を出さない）、開戦理由「恨み」へつながる。心の声は真実のまま、昇格判定には触れない |
| 世界の終わり | 毎回合（ヨグの理性同期の後）：ヨグの理性が理智線未満 → 失智、二層撤去、結局 `YogMadness`。地上で生きている外なる神（陨落・旧神を除く）が同時に `Reason.WakeCount`（4）柱 → 結局 `AzathothWakes` |
| 先知 | 開局時に各外なる神が自分の圏の族群から 1 人選ぶ。規則は開局と建国（`YOG.CivBirth`）側 |

## 状態とセーブ

| 状態 | セーブ（版） |
| --- | --- |
| 神ごとの `OuterId`・`OuterRound` | 188 |
| 神ごとの `EarthTile`・`Binding`、世界の `OuterArrivals` | 189（199 で `NextTile` 追加） |
| `GodWars` | 190（191 で遠征フラグ `bShub`） |
| `Ultimates`（今年神話形態の人） | 192 |
| `YogBarrier` | `FYogBarrier` の 5 欄 |
| `Nyarlathotep` | `Hidden`・`Possessions`（`TargetCiv` 付き）・`NextYear` |

駆逐回数 `BanishCount` は B9 収尾で削除（193）。

## 文字表

| ファイル（`Content/XW/Text/<zh-Hans｜ja>/`） | キー |
| --- | --- |
| `Content.csv` | `OuterGods.<名>.Name`（6 柱）、`Ultimates.<Id>.Name`、`God.<途径>.Trait`（準神の称号） |
| `Chronicle.csv` | `ChronicleText.*`：`BarrierLifted`・`OldOneBound`・`OldOneDescended`・`OuterOmen`・`OuterLanded`・`OuterSlain`・`GodWarFailed`・`ShubSlain`・`ShubExpeditionLost`・`UltimateCast`・`YogMadness`・`AzathothWakes`（一部に `.Plain` 版） |
| `Enums.csv` | `Enum.EChronicleKind.*`（同上）、`Enum.EBarrierLiftReason.*`、`Enum.ECommandVerb.GodWar` / `Ultimate` / `ShubExpedition` |
| `Game.csv` | `GameOver.CauseShubSlain` / `CauseYogMadness` / `CauseAzathothWakes`、`GameOver.TitleShubSlain` / `TitleYogMadness` |
| `UI_GodWar.csv` | `UI.GodWar.*`（編隊ページ）、`UI.Battle.*`（観戦） |
| `UI.csv` | `UI.Hud.Outer` / `OuterValue` / `OuterNone` / `BarrierUp` / `BarrierDown` / `Omen`、`UI.Hud.Alert.OuterOmen*`、`UI.Events.Title.Barrier*` |

## 画面

| 画面 | 参照 |
| --- | --- |
| 上部バーの「外なる神 N / M」（`CountAwakeOnEarth` と `WakeCount`）。ホバーで `GetAwakeOnEarth`・`IsBarrierUp`・`GetOmenTile` | [ui.md](../../ui.md) の「上部バー（顶栏）」 |
| 神戦・遠征の編隊：勅令書の軍務 → 出征で「神戦」「シュブ＝ニグラス遠征」。第三歩が対象と編隊、第四歩が目標・編隊・期限・費用と形勢（編隊の神性合計が神の血の 1.2 倍以上で優勢、0.8～1.2 で互角、0.8 未満で劣勢。表示上の区分のみ） | [ui.md](../../ui.md) の「勅令書（谕令单）」 |
| 観戦：星空の背景、ページ頭の下に大きな血バー | [ui.md](../../ui.md) の「観戦（观战）」 |
| 万門帰一：常駐層の権能バーから 2 区画を選び、プレビュー（`CheckReady`・`PreviewSwap`）して指令 `Ultimate` | [ui.md](../../ui.md) の「権能バーと右クリックメニュー（权能栏与右键菜单）」 |
| 地図：障壁は理性の樹が天へ伸ばす枝として描き（`IsBarrierUp`）、天の神は暗赤 / 紫の星、兆しは落下マスに描く（`XWMapRenderer`） | `DevDocs/3-Art/Visual/地图渲染器.md`（UI カードではない） |
