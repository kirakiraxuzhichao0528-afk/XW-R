# 敵味方と交戦（敌我与交战）

<!-- AUTO:BEGIN（scripts/gen_docs_ja.py が生成。手で直さない） -->
| 項目 | 内容 |
| --- | --- |
| ID | `BASE.CombatState` |
| 系統 | 国家（`NATIONS`） |
| 層 | L2 |
| 実装状況 | 稼働中 |
| 中国語の原本 | `DevDocs/2-Systems/NATIONS/敌我与交战.md` |

### 依存関係

| 方向 | 系統 ID |
| --- | --- |
| 上流（これが呼ぶ・読む） | — |
| 下流（これを呼ぶ・読む） | — |

### コードの場所

| 単位 | ファイル |
| --- | --- |
| `XWCore: World/BattleState` | `Source/XWCore/Public/World/BattleState.h`<br>`Source/XWCore/Private/World/BattleState.cpp` |
| `XWCore: World/CombatStats` | `Source/XWCore/Public/World/CombatStats.h`<br>`Source/XWCore/Private/World/CombatStats.cpp` |
| `XWCore: World/CombatParams` | `Source/XWCore/Public/World/CombatParams.h` |
| `XWCore: World/Relations` | `Source/XWCore/Public/World/Relations.h`<br>`Source/XWCore/Private/World/Relations.cpp` |

### データ表（`Content/XW/Data/`）

なし

### 骨格（共有データ）との関係

| 骨格 | 読み書き |
| --- | --- |
| `AGENT.Sequence` | 読み |
| `BASE.Effects` | 書き |
| `BASE.Network` | 読み書き |
<!-- AUTO:END -->

## 概要

戦闘以外の系統（移動・効果・怪物・都市攻防・年代記など）が聞く読み取り専用の問い合わせと、どの系統にも依存しない純粋な数値式を集めた L2 の層。
「この人は戦っているか、このターンもう動いたか」「2 つの文明はどういう関係か、2 人は敵対しているか」に答え、戦闘パネルとダメージ式を提供し、国同士の関係値の記帳口を持つ。
疎結合化 J7 で戦闘から、J3 で外交（旧「文明関係」カード）から切り出された。行動・着弾・瀕死・処刑は [戦闘](BASE_Combat.md)、関係を変える規則（宣戦・和平・関係値の算出）は [外交](LAND_Diplomacy.md) が持つ。

## 構成要素

### 交戦状態（`World/BattleState`、`XWBattleState`）

| 関数 | 答えること |
| --- | --- |
| `IsNonCombatant` | 交易路を走っている商人か（戦闘に加わらない仮の免除） |
| `HasActed` | このターンもう行動したか（`AttacksLeft` < `Combat.AttacksPerTurn`。人がいなくても真） |
| `FindZoneOf` | どの戦闘区域の行動順にいるか（いなければ `INDEX_NONE`） |
| `GetEngagedRound` | 交戦何ラウンド目か（`EngagedSinceTurn` から数え、交戦していない・離脱済みなら 1） |

### 戦闘の数値（`World/CombatStats`、`XWCombatStats`）

| 名前 | 内容 |
| --- | --- |
| `FCombatStats` | 戦闘パネル：`Attack`（筋力）・`Defense`（耐久）・`Troops`（兵力 = 神性）・`MaxHealth`（神性上限）・`Speed`（敏捷） |
| `FCombatParams` | `Params.csv` の Combat 段（`World/CombatParams.h`。カードは戦闘の系統に属する） |
| `GetStatsFor` | 序列から戦闘パネルを算出（個人差は本人の安定ハッシュ、乱数流は使わない） |
| `GetUpkeepFor` | 養う金貨 |
| `GetTroopBandCoefficient` | 兵力の区間係数 |
| `ComputeAttackDamage` | 攻撃ダメージ = 属性基礎ダメージ + 主ダメージ |
| `GetAttributeScale` / `GetContestedScale` | 属性によるスケーリング（対抗なし / 対抗あり） |

### 文明関係（`World/Relations`、`XWRelations`）

| 名前 | 内容 |
| --- | --- |
| `EDiplomaticState` | `Peace`（平和）・`Guarded`（警戒）・`War`（交戦） |
| `EOpinionSource` | 関係値の出所。`AtWar` より前は記帳項目（宣戦・和平・取引・違約・要求・物語・贈り物・中傷・陰謀露見・裏切り・婚姻・援助・伝授・禁輸・借金・捕虜・略奪・虐殺・譲歩強要・大技）、`AtWar` 以降は毎回算出する現状項目（交戦中・使節・交易路・信仰摩擦・盟約・同じ陣営・国境摩擦・政体の違い・神々の宿怨） |
| `GetOpinionSourceId` | 関係値の出所の英字 Id（関係ネットワークの事由に記す Id もこれ。対応表はここに 1 つだけ） |
| `GetState` / `FindTie` / `IsAtWar` | 2 国の関係（`FCivilization::Relations` の `FDiplomaticTie`。記録なし = 平和） |
| `AreHostile` | 2 人が敵対しているか |
| `BlocksZoneOfControl` | 相手の支配区域が自分を止めるか |
| `AddOpinion` / `GetGoodwill` / `GetGrievance` | 国 → 国の恩・怨の記帳と読み取り |
| 効果の条件 `AtWar` | 加算条件「交戦中」（文明）。`FXWModifierConditionRegistrar` で登録 |

## 主なルール

| 問い合わせ / 式 | ルール |
| --- | --- |
| 交戦の開始と離脱 | 攻撃するか被弾すると交戦に入る。`Combat.DisengageTurns`（3）ターン連続で攻撃も被弾もなければ離脱。歩いて通るだけでは数えない |
| 交戦ラウンド | 交戦に入った世界ターンが第 1 ラウンド。交戦していない・離脱済みはどちらも 1 |
| 領域の最大ラウンド | `Combat.DomainMaxRounds`（8）：神賜の領域を展開してから維持できる最大の交戦ラウンド数。表の `Duration` がより短ければ表の値。読むのは領域（術式の系統）だけ |
| 敵対（`AreHostile`） | 怪物は誰とでも敵対（怪物同士は除く）。同じ文明は味方。文明あり対文明なしは敵対。文明のない 2 人は同じ神を信じていれば味方。異なる文明は交戦中かどうかで決まる |
| 支配区域（`BlocksZoneOfControl`） | 敵味方の判定は同じだが、異なる文明は平和でなければ（交戦・警戒）止める |
| 関係の 3 段 | 平和・警戒・交戦。同じ文明、あるいはどちらかが無効なら平和 |
| 恩と怨（`AddOpinion`） | From が Toward に 1 筆記す（2.0 落地 B8-1）。正なら恩 `Goodwill`、負なら怨 `Grievance`（絶対値で保存）。それぞれ 0 〜 `Diplomacy.OpinionLimit`（100）に収める。出所（`EOpinionSource`）は関係ネットワークの事由に残る |
| 文明の王 | 関係ネットワークの職守「王」（`XWGovernor::GetMonarch`）で、この系統には置かない |

## 状態とセーブ

この系統は状態を持たない（セーブ項目なし）。読むものは次のとおり。

| 読むもの | 場所 |
| --- | --- |
| 攻撃回数・交戦ターン | `FPerson::AttacksLeft`・`LastEngagedTurn`・`EngagedSinceTurn` |
| 戦闘区域の行動順 | `FXWWorld::BattleZones` |
| 交易路 | `FXWWorld::TradeRoutes` |
| 国同士の関係 | 双方の `FCivilization::Relations`（`FDiplomaticTie`：`State`・`SinceTurn`・`TruceUntil`・`bDeclaredByUs`・`bSurprise`・`bHolyWar`・`PeaceOfferTurn`。外交の規則が書く） |
| 恩・怨 | 関係ネットワークの国対国モジュール `Nation`（文明 → 文明、種類 `Goodwill` / `Grievance`） |
| 数値 | `FCombatParams`（`Params.csv` の Combat 段） |

## 文字表

この系統のコードは文字表を直接引かない。ここで定義する列挙の表示名は外交側の関数（`GetDiplomaticStateName`・`GetOpinionSourceName`）が引く。

| ファイル | キー接頭辞 | 用途 |
| --- | --- | --- |
| `Enums.csv`（`zh-Hans` / `ja`） | `Enum.EDiplomaticState.*` | 平和・警戒・交戦 |
| `Enums.csv`（`zh-Hans` / `ja`） | `Enum.EOpinionSource.*` | 関係値の出所 33 項目 |

## 画面

| 画面 | 内容 |
| --- | --- |
| 人物パネル | 戦闘パネル（`GetStatsFor` の値）を読む。`DocsJA/ui.md` の『人物パネル（人物面板）』の行を参照 |
| 戦闘バー | 原本カードの呈現需求にある「战斗条」。専用の UI カードはない |
| 外交パネル | 関係の 3 段と関係値の出所の表示に使われる。`DocsJA/ui.md` の『外交パネル（外交面板）』の行を参照 |
