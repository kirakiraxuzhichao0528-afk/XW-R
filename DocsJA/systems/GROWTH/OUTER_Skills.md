# 術式（术式）

<!-- AUTO:BEGIN（scripts/gen_docs_ja.py が生成。手で直さない） -->
| 項目 | 内容 |
| --- | --- |
| ID | `OUTER.Skills` |
| 系統 | 成長（`GROWTH`） |
| 層 | L3 |
| 実装状況 | 稼働中 |
| 中国語の原本 | `DevDocs/2-Systems/GROWTH/术式.md` |

### 依存関係

| 方向 | 系統 ID |
| --- | --- |
| 上流（これが呼ぶ・読む） | — |
| 下流（これを呼ぶ・読む） | — |

### コードの場所

| 単位 | ファイル |
| --- | --- |
| `XWCore: World/SignatureSkills` | `Source/XWCore/Public/World/SignatureSkills.h`<br>`Source/XWCore/Private/World/SignatureSkills.cpp` |
| `XWCore: World/NeutralSkillPool` | `Source/XWCore/Public/World/NeutralSkillPool.h`<br>`Source/XWCore/Private/World/NeutralSkillPool.cpp` |
| `XWCore: World/SkillEffects` | `Source/XWCore/Public/World/SkillEffects.h`<br>`Source/XWCore/Private/World/SkillEffects.cpp` |
| `XWCore: World/SkillResearch` | `Source/XWCore/Public/World/SkillResearch.h`<br>`Source/XWCore/Private/World/SkillResearch.cpp` |
| `XWCore: World/SkillResearchParams` | `Source/XWCore/Public/World/SkillResearchParams.h` |
| `XWCore: World/SkillSlots` | `Source/XWCore/Public/World/SkillSlots.h`<br>`Source/XWCore/Private/World/SkillSlots.cpp` |
| `XWCore: World/Domains` | `Source/XWCore/Public/World/Domains.h`<br>`Source/XWCore/Private/World/Domains.cpp` |

### データ表（`Content/XW/Data/`）

- `SignatureSkills.csv`
- `Playstyles.csv`
- `NeutralSkills.csv`
- `SkillEffects.json`
- `Params.csv#SkillResearch`
- `zh-Hans/Skills.csv`

### 骨格（共有データ）との関係

| 骨格 | 読み書き |
| --- | --- |
| `BASE.Effects` | 読み書き |
| `AGENT.Sequence` | 読み |
| `BASE.Spatial` | 読み |
| `BASE.Chronicle` | 読み書き |
| `YOG.Reason` | 読み書き |
<!-- AUTO:END -->

## 概要

術式は人物が戦闘で使う技で、二つの系統がある。構築術式（中立構築池）は国が研究・神跡の攻略・図面の写しで習得し、その国の人物が序列に応じた構築枠に装備する。神賜術式（自前池）は主教への昇格時に本途径の 9 つから 1 つを選び、神賜枠に入れて二度と替えられない。
種類は能動・受動・追撃・領域の四つで、領域は交戦中に展開されて範囲内の敵味方に効く。品級 D ～ S のどこまで研究できるかは星位図が決め、各条には流派（猛攻・堅守・迅撃・謀略・汎用）と連動の札が付く。
主人公は開局時に術式を封じられており、一条も装備できない。

## 構成要素

### データ構造

| 名前 | 種類 | 内容 |
| --- | --- | --- |
| `ESkillGrade` | 列挙 | `D`・`C`・`B`・`A`・`S` |
| `ESkillKind` | 列挙 | `Active` 能動・`Passive` 受動・`Pursuit` 追撃・`Domain` 領域 |
| `FSignatureSkillDef` | 構造体 | 自前池（`SignatureSkills.csv`、いまは神賜だけ）の一行：`Id`・`Name`・`School`・`Link`・`Grade`・`Kind`・`Range`・`Duration`・`Target`・`Chance`・`Effect`・`Scaling`・`Pathway`・`Playstyle`（名前と四つの説明文は文字表から） |
| `FNeutralSkillDef` | 構造体 | 中立構築池（`NeutralSkills.csv`）の一行：`Id`・`Name`・`School`・`Link`・`Grade`・`Kind`（`Num` = 未換算）・`Range`・`Target`・`Chance`・`Effect`・`Scaling`。神賜もこの形の写しで引ける |
| `FSkillEffectDef` | 構造体 | 実行用（`SkillEffects.json`）：`Id`・`Ops`（`FEffectOp` の列）・`Prepare`・`TargetsMin`・`TargetsMax`・`bNoBasicAttack`・`DomainAuraOps` |
| `FSkillResearchParams` | 構造体（`World/SkillResearchParams.h`） | `Params.csv` の `SkillResearch` 段：`UnlockCost[]`・`GlobalUniqueFrom`・`CopyGoldPerGrade` |
| `ESkillSlotResult` | 列挙 | 装備の結果：`Ok`・`NoPerson`・`NoCivilization`・`BadSlot`・`SlotClosed`・`NotMortal`・`UnknownSkill`・`NotUnlocked`・`EmptySlot`・`DomainNeedsBishop`・`Sealed` |
| `FSkillBlueprint` | 構造体（`Entity/CivilizationTypes.h`） | 国が習得した一条：`Skill`・`bFromCopy` |

### 関数群

| 名前空間 | 関数 | 役割 |
| --- | --- | --- |
| `XWSignatureSkills` | `GetAll`・`Find`・`GetFileName`・`FindGodSkill`・`GetGodSkillPathway`・`GetGodSkills`・`GetGodSkillPlaystyle` | 自前池と打法表の読表、神賜の検索。`GetGodSkills` は途径の 9 件（打法順、組内は術式 → 領域） |
| `XWNeutralSkills` | `IsSchoolId`・`IsLinkId`・`GetAll`・`Find`・`FindAny`・`GetConverted`・`GetFileName` | 中立池の読表と検索。枠の中の術式は `FindAny`（中立池 → 神賜の順）で引く |
| `XWSkillEffects` | `GetAll`・`Find`・`GetChance`・`IsBoonId`・`IsAffixId`・`GetAffixText`・`GetPassiveAttributeBonus`・`GetPassiveDamageMultiplier`・`GetBattleEntryOps` | 効果指令の読表と、受動・恩寵・詞条の常駐値 |
| `XWSkillResearch` | `ResearchPointId`・`GetCandidates`・`GetResearchGrade`・`TickCivilization`・`AddBlueprint`・`HasBlueprint`・`Knows`・`IsUniqueGrade`・`GetGradeIndex` | 研究による習得 |
| 同上 | `CopyResultId`・`GetCopyCost`・`CanCopy`・`GetCopyable`・`MakeCopy`・`IsCopy`・`GetStoredCopies`・`TickCopies`・`UseCopy` | 図面の写し |
| `XWSkillSlots` | `GetResultName`・`GetResultId`・`CanEquip`・`Equip`・`CanUnequip`・`Unequip`・`ValidatePerson`・`TickValidate` | 枠への装備と毎ターンの検査 |
| `XWDomains` | `GetDomainsOf`・`IsDeployed`・`BeginRound`・`Refresh` | 領域の展開・解除と常駐効果の再計算 |

### 処理の流れ

| 段階 | 場所 | 内容 |
| --- | --- | --- |
| 読表 | `SignatureSkills.cpp`・`NeutralSkillPool.cpp`・`SkillEffects.cpp` | `SignatureSkills.csv` と `Playstyles.csv`、`NeutralSkills.csv`、`SkillEffects.json`。表示文字は文字表から |
| 効果への登録 | `NeutralSkillPool.cpp` | `FXWEffectSkillLookupRegistrar` で `FindAny` を効果系統に渡す（効果系統は術式を呼び返さない） |
| 毎年の研究 | `XWWorldTreasury.cpp` の文明の国庫決算 → `XWSkillResearch::TickCivilization` | 点数がたまっただけ術式を得る |
| 写しの消費 | `XWWorldTurn.cpp` の区域項目の後 → `XWSkillResearch::TickCopies` | 習得していない国に入った写しを使う |
| 枠の検査 | `XWWorldTurn.cpp` → `XWSkillSlots::TickValidate` | 条件を満たさなくなった構築術式を外す |
| 戦闘 | `XWWorldTurn.cpp` → `XWDomains::BeginRound`、`CombatAction.cpp` → `XWDomains::Refresh` | ラウンド開始と毎回の出手前に、領域の展開状態と常駐効果を位置で計算し直す |

## 主なルール

| ルール | 内容 |
| --- | --- |
| 発動順 | 受動 → 領域 → 能動 → 通常攻撃 → 追撃 |
| 領域の重複 | 同じ領域は同じ国で一人分だけ有効（等級の高い方、同じなら先に登録された方；`XWDomains::IsDeployed`）。別の領域は同時に有効 |
| 禁制 | 主人公は開局時に術式を封じられている（`bSkillsSealed`）：一条も装備できず（`Sealed`）、神賜も選ばない。解封は「王の威望と権能」の系統 |
| 術式池 | 中立池 `NeutralSkills.csv` は 125 条：D 15・C 18・B 22・A 50・S 20（能動 69・受動 28・追撃 12・領域 16）、すべて換算済み。自前池 `SignatureSkills.csv` は神賜だけの 63 条：7 途径（`Path.Yog`・`Slumber`・`Yellow`・`Deep`・`Wind`・`Ember`・`Scale`）× 打法 3 × 3 条（神賜領域は 21）。効果データ `SkillEffects.json` は術式 188 条と恩寵 14・詞条 29 |
| 流派と連動 | 両表に `School`（`Assault` 猛攻・`Bulwark` 堅守・`Swift` 迅撃・`Stratagem` 謀略・`General` 汎用；中立池では 27・28・27・27・16）と `Link`（`ApplyBleed`・`ApplyBurn`・`ApplyControl`・`ReadBleed`・`ReadBurn`・`ReadControl`・`Stack`、空 = なし）。神賜の `School` が空なら打法（`Playstyles.csv` の `School`）に従う。読表で `XWNeutralSkills::IsSchoolId`／`IsLinkId` が検査する。流派と連動は画面と規則 AI の選択に使い、実行は効果指令だけを見る |
| 呪いは燃焼 | 以前の呪い・恐慌・妖術はすべて燃焼（策略による持続ダメージ）に統合 |
| 枠 | 序列表 `Sequences.csv` の `ConstructSlots`：凡人 0・信徒 1・司祭 2・主教以上 2。主教以上はほかに神賜枠 1（神賜術式か神賜領域、昇格時に 9 から 1 つ選び、替えられない）。天使は枠が増えない。人物の配列 `FPerson::SkillSlots` は 4 枠 |
| 装備の条件 | `XWSkillSlots::CanEquip`：封印中は不可。開いていない枠は不可。神賜の入った枠は替えられない（`NotMortal`）。換算済みの中立術式であること。構築領域は主教以上（`DomainNeedsBishop`）。自国が習得済みであること（`Knows`）。品級の上限はなく、研究したものは何でも装備できる。一条を何人でも同時に装備できる。条件を満たさなくなったもの（降格・移籍先の国が知らない・表から削除）は `TickValidate` が毎ターン外す |
| 術式研究 | 各都市の書庫系列の建物（効果 `SkillResearchPoints`：書庫 4・大図書館 8・印刷所 12、熟練の学者も出す）が毎年点数を文明の点数庫へ入れる。「本級」= 自国の点灯した星が解放した最高の級（D 書記術・C ルーン学・B 賢者の塔・A 印刷術・S 禁断の秘典）、その級に得られるものがなければ下の級を探す。点数が `SkillResearch.UnlockCost`（D 5・C 10・B 15・A 20・S 25）に届けば差し引き、その級の候補から一様に一条選んで即座に習得。一年に届いた回数だけ得る。候補 = 換算済み・自国が未習得・建図時に神跡へ取り置かれていないもの。`SkillResearch.GlobalUniqueFrom`（A）以上は全世界で唯一。項目も金貨も要らない。習得した術式は `FCivilization::SkillBlueprints` に記録（名前は旧来のまま、「未解読」の状態はない） |
| 神跡の術式 | 神跡表 `NaturalWonders.csv` の `Reward`：`OneS`（啓示・災厄・庇護の 16 座、S 一条）・`TwoA`（豊穣・残照の 16 座、A 二条）。建図時に取り置き（`FLandmarkInstance::RewardSkills`）、研究では出ない。探り終えた文明が直接習得し、S を一条も出せない（他国が取った）ときは A 二条に替える。研究に残るのは A 18 条・S 4 条 |
| 図面の写し | 書庫の項目「図面の写本作成」`CopyBlueprint`（書記術で解放。指令の `Ids[0]` に写す術式。金貨 `SkillResearch.CopyGoldPerGrade`（30）×（品級の序数 + 1）：D 30・C 60・B 90）で、自国が習得済みの一条を道具「図面の写し」（`BlueprintCopy`、`FItemInstance::Subject` = 術式）にして、その都市の倉庫に入れる。写しは市場・オークション・外交取引に出せる。習得していない国（その国の都市の倉庫か人物の手元）に入ると、項目の決算の後で消費され、その国が習得する（`bFromCopy`、さらに写すことはできない）。自国が習得済みの写しは売却用に残る。A 級以上（`GlobalUniqueFrom`）は写せず、他国にも渡せない |
| 恩寵 | `SkillEffects.json` で Id が `Boon.` で始まる項目は術式ではない。中立池と照合せず、常駐の受動として扱う。人物の `FPerson::Boons`（注視の系統が計算）を、四能力・ダメージ・交戦開始の三か所で枠と一緒に読む |
| 神賜は 9 から 1 つ | 打法表 `Playstyles.csv` は 21 行（`Id,Pathway,School`、行順が `GetGodSkills` の並び）。打法は規則用で、名前はプレイヤーに見せない。読表検査：神賜（`Pathway` 記入）は打法必須で本途径のもの、神賜でないものは打法を書かない。各打法はちょうど術式 2 + 領域 1、各途径はちょうど 3 打法。神賜領域も効果・目標選択から引けるよう神賜術式の写しに入り、効果指令が必須 |
| 神賜は一人一条 | 各途径の主教以上は全体で 9 人、神賜はちょうど 9 条なので、一条は同時に一人しか持てない。持ち主は別に保存せず、生きている主教以上の枠を見る（`XWSequence::GetGodSkillHolder`）。持ち主が死ぬか、改宗で司祭に落ちる（神賜を外す）と空く。天使・準神へ昇格しても持ったまま |
| 改宗と領域 | 主教が改宗で司祭に落ちると神賜枠（術式も領域も）が外れる。展開中の領域は、次の再計算（ラウンド開始・出手前）で持ち主の枠にないと分かった時点で解除と同じ扱いになる |
| 領域の展開と解除 | `World/Domains`：枠に領域がある・地図上にいる・交戦中・交戦ラウンドが維持できる数以内、の全部を満たせば展開中（その場で計算し、セーブしない）。維持できる数 = 表の `Duration` と `Combat.DomainMaxRounds`（8）の小さい方（構築領域は `Duration` がなく 8）。交戦に入ると展開し、交戦を離れるか維持数を超えると解除。展開した本人は手を出さず、誰にも攻撃されなくても、3 ラウンドで交戦を離れて解除される。展開・解除はそれぞれ世界事件を一つ記録（浮き文字のため） |
| 領域の範囲と作用 | 範囲は表の距離（1 / 2 / 3）、展開者が中心、崖距離で測る。属性の加算・減傷の増減・距離の変更・他人に掛けるトリガーは常駐効果（`Domain.Aura` タグ）で、ラウンド開始・毎回の出手前・展開時に位置で計算し直し、範囲を出れば外れ、入れば付く。それ以外の指令（ラウンド数付きの状態・ダメージ・回復・自分のトリガー）は展開時に範囲内へ一度だけ。原文の人数（「味方 3 人」など）は範囲内の全員（効果実行器が目標選択で領域を考慮）。「神性が最も高い敵」のように条件で選ぶものは一人だけ。解除時は掛けた常駐効果・「解除まで」の効果・自分のトリガーを外す |
| 常駐の明記 | 位置で実時間に掛ける指令は効果表に `DomainAura` と書く（他人に掛けるトリガーは書かなくても常駐扱い）。`FromRound`／`UntilRound` 付きの常駐指令は期限を過ぎれば外れ、`GrowPerRound` で毎ラウンド変わる値はラウンド開始に掛け直す |
| 構築領域 | 中立池で `Kind = Domain` のもの（B 級以上、距離必須）。構築枠に装備し、主教以上が必要。二つの構築枠どちらにも入れられる。一人が神賜領域と構築領域を同時に持てる（最大 3 つ）。それぞれ別々に展開・ラウンド計算・解除する |
| 心気を読む術式 | 心気 0 ～ 100 を読む条件 `SelfMoraleAtLeast`・`TargetMoraleLower`・`MoraleHighestAlly` と、恐怖を書く指令 `AddTerror` がある（心気は戦闘系統が登録した読み口から読む） |
| 術式向けの効果指令 | 詳細は効果のカード。術式のために加えたもの：`OfTriggerDamage`・`GrowPerRound`・`ChanceGrowEvery` + `ChanceGrow`・条件 `TargetHasActed`・`TargetIntLower`・`FromRound`／`UntilRound`・`TriggerChance` + `MissGrow`・目標 `HighestTroops`・`NearestEnemy`・`OnSuccess`。神性を代価として払う指令はなく、原作で「兵力を代価に」とある術式もその代価を持たない |
| 表示 | 展開・解除でそれぞれ浮き文字一行（「展開『名前』」「解除『名前』」）。人物パネルの神賜枠が領域のときはその旨を出す |

## 状態とセーブ

| 状態 | 場所 | セーブ |
| --- | --- | --- |
| 国が習得した術式 | `FCivilization::SkillBlueprints`（`TArray<FSkillBlueprint>`：`Skill`・`bFromCopy`） | 入る（`FCivilization` の `operator<<`。`bFromCopy` はセーブ版 169 から） |
| 術式研究の点数 | `FCivilization::Points` の `SkillResearch` 項（`XWSkillResearch::ResearchPointId`） | 入る（`SerializeSorted`） |
| 人物の枠 | `FPerson::SkillSlots[4]`（術式 Id、`None` = 空） | 入る（`FPerson` の `operator<<`） |
| 封印 | `FPerson::bSkillsSealed` | 入る |
| 恩寵 | `FPerson::Boons` | 入らない（注視の系統がロード後に計算し直すキャッシュ） |
| 図面の写し | 道具 `FItemInstance`（`Subject` = 術式） | 道具として入る（勘定の系統） |
| 神跡の取り置き | `FLandmarkInstance::RewardSkills` | 入る（神跡の系統） |
| 領域の展開状態 | なし（その場で計算） | 入らない |
| 神賜の持ち主 | なし（主教以上の枠から引く） | 入らない |
| 表とパラメータ | 三つの表と `SkillEffects.json`、`FSkillResearchParams` | 入らない |

## 文字表

`Content/XW/Text/zh-Hans/` と `Content/XW/Text/ja/` の両方に同じキーがある。

| ファイル | キー | 内容 |
| --- | --- | --- |
| `Skills.csv` | `NeutralSkills.<Id>.Name`・`.Target`・`.Chance`・`.Effect`・`.Scaling` | 中立池の名前・目標・発動率・効果・依存する能力（125 × 5 = 625 行） |
| `Skills.csv` | `SignatureSkills.<Id>.Name`・`.Target`・`.Chance`・`.Effect`・`.Scaling` | 神賜の同じ五項目（63 × 5 = 315 行） |
| `Enums.csv` | `Enum.ESkillKind.*` | 種類の名前（品級は `D` ～ `S` の文字をそのまま使い、文字表を通さない） |
| `Enums.csv` | `Enum.ESkillSlotResult.*` | 装備できない理由 |
| `Enums.csv` | `Enum.EWorldEventKind.DomainDeployed`・`DomainRetracted` | 領域の展開・解除の世界事件 |
| `Content.csv` | `Item.BlueprintCopy`・`Item.BlueprintCopy.Of` | 道具「図面の写し」の名前 |
| `Game.csv` | `Demo.FloatDomainDeployed`・`Demo.FloatDomainRetracted` | 地図の浮き文字 |
| `Core.csv` | `Affix.<Id>.Text` | 詞条の説明（`XWSkillEffects::GetAffixText`） |

## 画面

| 画面 | 参照 | 術式との関わり |
| --- | --- | --- |
| 人物パネル | `DocsJA/ui.md` の「人物パネル（人物面板）」行 | 才能ページの「装備と術式」：術式枠、封印、神賜、主人公の「術式封印」 |
| 星位図 | `DocsJA/ui.md` の「星位図（星位图）」行 | 術式研究の等級を解放する星（書記術・ルーン学・賢者の塔・印刷術・禁断の秘典） |
| 市場 | `DocsJA/ui.md` の「市場（集市）」行 | 「宝図と図面の写し」の組、オークションの写しの出品 |
| 大事カード | `DocsJA/ui.md` の「大事カード（大事弹卡）」行 | 神跡攻略で得た術式の開示 |
| 観戦 | `DocsJA/ui.md` の「観戦（观战）」行 | 戦況の記録（いまは術式と通常攻撃を区別せず「攻撃」と書く） |
| 地図の浮き文字・攻撃範囲 | `DocsJA/ui.md` の「ヘッダ・警報行（顶栏）」行（画面カード `局内界面.md`） | 領域の展開・解除の浮き文字、神賜領域「烙罪祭火壇」で狙われた敵の強調表示 |
