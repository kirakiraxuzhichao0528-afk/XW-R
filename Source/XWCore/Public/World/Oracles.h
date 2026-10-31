// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Entity/EntityHandles.h"
#include "World/Tarot.h"
#include "World/Network.h"

class FXWWorld;
struct FXWCommand;
struct FCommandResult;

/**
 * ============================================================================
 * 神谕（第一版落地 L5b 重写，卡 `DevDocs/2-Systems/GODS/神谕.md`）
 * ============================================================================
 *
 * 神给接的人下任务（苏丹牌 + 六道轮回）。三种接的人（「座」`FOracleSeat`）：
 *   · 犹格 → 主角（犹格文明的王）；别的神 → 主信它的文明（王替教会挑）；任何神 → 它的神选（个人，只有支线）
 * 每次来三条、挑一条：主线必须挑（玩家几回合不挑就由规则兜底替他挑），支线可以都不接。
 * 一条神谕 = 一个模板（`Oracles.csv`）+ 现填的参数（目标、要做到多少、档位、期限）。完成按局面判（读已有的状态，`C0-12`），
 * 不再靠献祭。办成按评价（差事骨架：剩余期限、小队没人倒下、没败露）抽奖；主线失败反噬，支线失败只加「神的不满」。
 *
 * 献上（`Offer`，指令「献祭」）也在这里：把人或东西献给一位神，当场完成；理性全额进那位神，神性消散。
 * 仪式献祭（几回合的主持、祈愿、血饲）2026-10-25 整个删了。
 * ============================================================================
 */

/** 主线 / 支线 */
/** 主线 / 支线 / 注视（L9c 神谕重构：主信的神发给只差被注视的司祭，办成就注视他；座是他个人的「注视座」） */
enum class EOracleLine : uint8 { Main = 0, Side, Gaze, Num };
XWCORE_API const TCHAR* GetOracleLineId(EOracleLine Line);

/**
 * 模板的种类：完成条件怎么判。前 9 种是主线的「按类」，后面是支线的「按欲望」，再后面是附加池与亚当的请求用到的。
 * ⚠️ 存档里存的是下标：只能往后加
 */
enum class EOracleKind : uint8
{
	Expand = 0,     // 扩张：本国城数到参数
	Preach,         // 传教：目标城里主信这位神的人数到参数
	Cultivate,      // 栽培：目标的人升到下一阶
	Offer,          // 献上：献给这位神一个人或一件东西（档 1~2 物或怪物，档 3 起要人）
	Guard,          // 守护：期限内目标城没丢 / 目标的人都活着（到期算办成）
	Strike,         // 打击：对头的信徒死几个（本国的人杀的）
	Diplomacy,      // 外交：目标国对本国的关系值到参数
	Explore,        // 探索：本国的人看到目标那一格（L5d 换成探索点）
	Seek,           // 寻人：本国的人找到目标（走到旁边），再把他带回首都（找到的那个人进首都）
	Slaughter,      // 杀戮：杀几个人或怪物
	Transgression,  // 越界：进几个别国的国境
	Worship,        // 被膜拜：尊敬目标（≥ 60）的人数到参数
	Dread,          // 恐惧：畏惧目标（≥ 40）的人数到参数
	Destruction,    // 毁灭：破坏几处改良
	Pain,           // 痛苦：目标倒下，或他的近亲死了
	Still,          // 静守（撒托古亚）：期限内本国不打人、不建成东西（到期算办成）
	Spare,          // 别献他（亚当的请求）：期限内不献目标（到期算办成）
	Lust,           // 色欲：结婚或露水情缘几次（第一版落地 L6 的事件）
	Abandon,        // 抛弃：离婚、和挚友反目或背誓
	Despair,        // 绝望：目标在乎的人死了
	Support,        // 扶持某神（犹格要盟友，第一版落地 L5c）：目标神吸收的理性在期限内涨到参数
	Decipher,       // 解密（第一版落地 L8a）：本国的探索每有一章出了线索或突破 +1，攒到参数（剧情引出：亚当「海底的回声」）
	Rage,           // 狂怒（第一版落地 L7b）：本国（或神选）的人在战斗里心气崩溃成「发狂」几次
	Madness,        // 疯狂（L7b）：目标心气崩溃（哪一种都算）
	Obsession,      // 执念（L7b）：目标执迷于一个人——暗恋着谁（爱慕到恋人线、对方不回应），或嫉妒到线
	Reconcile,      // 调和（节制，第一版落地 L8c5t）：本国两个互相仇恨或怨恨的人，双方对对方都降到线下
	Deed,           // 履约（注视神谕，L9c 神谕重构）：走到对象身边（同城或相邻）亲手做这件事，做的那一刻按模板的 Effects 改关系网络
	Num
};
XWCORE_API const TCHAR* GetOracleKindId(EOracleKind Kind);

/**
 * 阶梯的一阶（L9c 神谕过期，2026-10-30 用户定「按文明的实际状态来，先让宣战、再让打架」）：一阶就是一条完整的神谕。
 * 出牌时按 `Oracles.csv` 的 Stages 一栏依次判「这一阶还缺不缺」，挑第一个缺的；都不缺就是原条件（Own）。
 * ⚠️ 存档里存的是下标：只能往后加
 */
enum class EOracleStage : uint8
{
	Own = 0,     // 原条件（模板的 Kind）
	Arm,         // 备战：对交战对象的实力比到 ArmRatio
	Declare,     // 宣战：和交战对象进入战争
	Engage,      // 出战：本国（或神选）的人交战 档位 次
	Hunt,        // 剿怪：同出战，去打怪物（杀戮、狂怒打不过别国时）
	Renown,      // 显赫：建成神迹、攻下城、办成别的神谕（神选：晋升、探索突破）档位 次
	Intimidate,  // 立威：处决、献祭、扣人质 档位 次
	Parts,       // 备件：栽培的目标凑得齐晋升要的安抚物
	Pioneer,     // 开拓：有能建城的空地
	Gift,        // 备礼：首都库有档位以上的物
	Victim,      // 备祭：有能献的人（关着的囚、倒下的敌人、心甘情愿的信徒）
	Num
};
XWCORE_API const TCHAR* GetOracleStageId(EOracleStage Stage);

/** 是谁下的：神 / 奈亚冒充的（假神谕）/ 亚当经奈亚递的请求 */
enum class EOracleSource : uint8 { God = 0, Fake, Adam, Num };
XWCORE_API const TCHAR* GetOracleSourceId(EOracleSource Source);

/** 模板（`Oracles.csv` 一行）。名字、神的话在文字表 `Oracles.<Id>.Name / Words`，话里的参数用 {Target} {Goal} {Turns} */
struct FOracleTemplate
{
	FName Id;
	EOracleLine Line = EOracleLine::Main;
	EOracleKind Kind = EOracleKind::Expand;
	/** 支线：这条对得上哪几种关系变化（`Interests.csv` 的 Change 一类，`a | b`；神只出它所爱的变化对得上的，L9c 神性与理性起；原来是原始欲望） */
	TArray<FName> Desires;
	/** 附加池：只有这些途径的神会下（空 = 通用池） */
	TArray<FName> Gods;
	EOracleSource Source = EOracleSource::God;
	int32 TierMin = 1;
	int32 TierMax = 3;
	float Weight = 1.0f;
	/** 参数倍率（远行 = 探索 × 2、大笔供奉 = 献上的物品档 + 1……） */
	float Scale = 1.0f;
	/** 目标在别国（犹格「远播」：栽培关系好的别国的人） */
	bool bForeign = false;
	/** 守护的是人（伊格「护巢」、亚当「护一个孩子」）而不是城 */
	bool bPeople = false;
	FString Name;
	FString Words;
	/** 是哪张大阿卡纳（`OracleArcana.csv`，第一版落地 L8c5t）；类（Kind）是完成条件 */
	FName Arcana;
	/** 阶梯（L9c 神谕过期）：出牌时依次判的几阶（空 = 只有原条件） */
	TArray<EOracleStage> Stages;
	/** 注视神谕（L9c 神谕重构）：对象从他的关系网络里怎么挑（Beloved 最爱慕的未婚者 · RivalBeliever 认识的信别的神的人 · Cared 他在乎的人 · Foreigner 认识的外国人 · Hated 他恨的人 · Self 他自己 · Coldest 在乎的人里最不念旧情的 · Townsman 同城的人 · Kin 近亲） */
	FName TargetRule;
	/** 履约做的那一刻改什么（| 隔开）：TargetGod.<关系>+N（对象对这位神）· TargetMe.<关系>+N（对象对他）· MeTarget.<关系>+N · TargetMood.<心境>+N · Kill · Wed · CutTies · OfferItem */
	TArray<FString> Effects;
};

/** 一张大阿卡纳（`OracleArcana.csv`）：号、认哪几种花色；名字与神的口气在文字表 `OracleArcana.<Id>.Name / Words` */
struct FOracleArcanaDef
{
	FName Id;
	int32 Number = 0;
	TArray<ETarotSuit> Suits;
	FString Name;
	FString Words;
};

/** 规则兜底读：一条手上的神谕要哪几种花色、目标是谁、还差几点（第一版落地 L8c5t） */
struct FOracleSuitWant
{
	TArray<ETarotSuit> Suits;
	FNetNode Target;
	float PipsLeft = 0.0f;
};

/** 一条神谕（手上的或摆着待挑的）。双神神谕的第二位神的那一半在 `Second` 里 */
struct FOracleGoal
{
	FName Template;
	FGodHandle God;
	/** 目标：城 / 人 / 文明 / 神（打击的对头） */
	FNetNode Target;
	TArray<FPersonHandle> People;
	int32 TargetTile = INDEX_NONE;
	/** 开始时的读数、要做到的读数（扩张的城数、传教的人数……；事件计数类开始是 0） */
	float Base = 0.0f;
	float Goal = 1.0f;
	/** 事件计数（杀了几个、献了几次……） */
	int32 Count = 0;
	/** 越界：进过的国 */
	TArray<FCivilizationHandle> Seen;
	/** 寻人：找到他的那个本国的人（之后只要他进首都） */
	FPersonHandle Finder;
	/** 守护、静守、别献他：期间被破了 */
	bool bBroken = false;
	/** 阶梯的这一阶（L9c 神谕过期；Own = 原条件） */
	EOracleStage Stage = EOracleStage::Own;
	/** 打仗那一族的交战对象（备战、宣战、出战按它判） */
	FCivilizationHandle Foe;
	/** 目标不是死在本国手里：作罢（不罚、不计进过期率） */
	bool bVoid = false;
	/** 相对自身的几条路的底数（L9c 神谕重构：扩张的领土格与人口、被膜拜的尊敬合计……接下时的读数） */
	TArray<float> Bases;

	friend FArchive& operator<<(FArchive& Ar, FOracleGoal& G)
	{
		uint8 Stage = (uint8)G.Stage;
		Ar << G.Template << G.God << G.Target << G.People << G.TargetTile << G.Base << G.Goal << G.Count << G.Seen << G.Finder << G.bBroken;
		Ar << Stage << G.Foe << G.bVoid;   // 存档 173（L9c 神谕过期）
		Ar << G.Bases;   // 存档 174（L9c 神谕重构）
		G.Stage = (EOracleStage)Stage;
		return Ar;
	}
};

struct FOracleTask
{
	FOracleGoal First;
	/** 双神神谕：第二位神的那一条（空 = 单神） */
	FOracleGoal Second;
	EOracleLine Line = EOracleLine::Main;
	EOracleSource Source = EOracleSource::God;
	int32 Tier = 1;
	int32 DealtTurn = INDEX_NONE;
	/** 到哪一回合（含）还没办成就到期 */
	int32 Deadline = INDEX_NONE;
	/** 派去办的差事（敕令「办神谕」；没派 = INDEX_NONE） */
	int32 Errand = INDEX_NONE;
	/** 欺瞒（敕令「欺瞒神谕」）：0 没有 · 1 拖着 · 2 谎报完成；从哪回合起判败露、判到哪回合 */
	uint8 Deceit = 0;
	int32 DeceitFrom = INDEX_NONE;
	int32 DeceitUntil = INDEX_NONE;
	/** 谎报换来的奖励（败露了收回） */
	TArray<FItemHandle> RewardItems;
	float RewardDivinity = 0.0f;
	/** 小阿卡纳记的点数（L8c5t）：这期间这一国下的认的花色的敕令，办成时 ≥ 档位 × `SuitPipsPerTier` 评价 +1 档 */
	float SuitPips = 0.0f;

	bool IsSet() const { return !First.Template.IsNone(); }
	bool IsDual() const { return !Second.Template.IsNone(); }

	friend FArchive& operator<<(FArchive& Ar, FOracleTask& T)
	{
		uint8 Line = (uint8)T.Line, Source = (uint8)T.Source;
		Ar << T.First << T.Second << Line << Source << T.Tier << T.DealtTurn << T.Deadline << T.Errand;
		Ar << T.Deceit << T.DeceitFrom << T.DeceitUntil << T.RewardItems << T.RewardDivinity << T.SuitPips;
		T.Line = (EOracleLine)Line;
		T.Source = (EOracleSource)Source;
		return Ar;
	}
};

/** 一个接神谕的「座」：一位神 × 一个接的人（文明或神选） */
struct FOracleSeat
{
	/** 文明（主信这位神的国 / 犹格文明）或人（神选） */
	FNetNode Receiver;
	FGodHandle God;
	FOracleTask Main;
	FOracleTask Side;
	/** 摆着待挑的三条（同一条线）；空 = 没在挑 */
	TArray<FOracleTask> Choices;
	EOracleLine ChoiceLine = EOracleLine::Main;
	int32 ChoicesTurn = INDEX_NONE;
	int32 NextMain = INDEX_NONE;
	int32 NextSide = INDEX_NONE;
	/** 主线失败次数（反噬等级 = 这个 − 1，封顶）；办成一条主线 −1 */
	int32 Defiance = 0;
	/** 谎报了、还在判败露的那一条（办完的主线挪到这里） */
	FOracleTask Lie;
	/** 这一座不再有效（神选换人了、国没了）：留着不删，记录 */
	bool bClosed = false;
	/** 注视座（L9c 神谕重构）：主信的神发给只差被注视的司祭；手上的那一条放在 Side，NextSide 是下一条最早哪回合；被注视了或不再合格就关座 */
	bool bGaze = false;
	/** 注视座发过的模板（同一个人不重复抽同一条） */
	TArray<FName> Used;

	bool IsPerson() const { return Receiver.Kind == ENetNodeKind::Person; }

	friend FArchive& operator<<(FArchive& Ar, FOracleSeat& S)
	{
		uint8 Line = (uint8)S.ChoiceLine;
		Ar << S.Receiver << S.God << S.Main << S.Side << S.Choices << Line << S.ChoicesTurn << S.NextMain << S.NextSide << S.Defiance << S.Lie << S.bClosed;
		Ar << S.bGaze << S.Used;   // 存档 174（L9c 神谕重构）
		S.ChoiceLine = (EOracleLine)Line;
		return Ar;
	}
};

/** 反噬落下的减产（城 → 到哪回合、几成） */
struct FOracleBlight
{
	int32 Until = 0;
	float Percent = 0.0f;

	friend FArchive& operator<<(FArchive& Ar, FOracleBlight& B) { Ar << B.Until << B.Percent; return Ar; }
};

/** 神谕的世界状态（进存档） */
struct FXWOracleState
{
	TArray<FOracleSeat> Seats;
	TMap<FCityHandle, FOracleBlight> Blights;
	/** 犹格被瞒过去的次数（以后犹格变疯时读，第一版只记） */
	int32 Deceptions = 0;
};

/** 神谕的可调参数（`Params.csv` 的 Oracle 段） */
struct FOracleParams
{
	/** 第一条主线最早哪一回合来 */
	int32 FirstTurn = 10;
	/** 主线一条结束（成、败、到期）后隔几回合来下一条 */
	int32 MainGap = 2;
	/** 支线间隔（回合，随机） */
	int32 SideGapMin = 4;
	int32 SideGapMax = 20;
	/** 三条摆着几回合：规则兜底的主线当场挑；支线到时候没挑就作罢（玩家的主线不挑就挡回合，用户 2026-10-26 定） */
	int32 ChooseTurns = 2;
	/** 期限：一 ~ 四档 */
	int32 TierTurns1 = 8;
	int32 TierTurns2 = 12;
	int32 TierTurns3 = 16;
	int32 TierTurns4 = 24;
	/** 神选：这位神对他的注视度至少这么多（最高的那个） */
	float ChosenGazeMin = 20.0f;
	/** 双神神谕：被两位非死敌的神注视、两边都到神选线的人，支线有这个几率（百分数）出双神的 */
	float DualChance = 10.0f;
	/** 支线里换成奈亚假神谕 / 亚当请求的几率（百分数；亚当只给主角） */
	float FakeChance = 10.0f;
	float AdamChance = 15.0f;
	/** 奖励：普通、中等、上等、完美各抽几次 */
	int32 RollsCommon = 1;
	int32 RollsMedium = 1;
	int32 RollsHigh = 2;
	int32 RollsPerfect = 3;
	/** 小阿卡纳（L8c5t）：办成时记的点数 ≥ 档位 × 它，评价 +1 档 */
	float SuitPipsPerTier = 6.0f;
	/** 调和（L8c5t）：挑对象时两边对对方的仇恨或怨恨都到这么多；办成要两边都降到 ReconcileLine 以下 */
	float ReconcileFeud = 40.0f;
	float ReconcileLine = 20.0f;
	/** 奖励的神性：档位 × 这个，从这位神身上扣 */
	float DivinityPerTier = 50.0f;
	/** 奖励的研究：在研的星推进 档位 × 这个（占花费） */
	float ResearchPerTier = 0.1f;
	/** 小队的人对这位神的注视度 + 档位 × 这个 */
	float SquadGazePerTier = 5.0f;
	/** 主线失败：小队每人掉神性 档位 × 这个（占上限） */
	float FailDivinityPerTier = 0.1f;
	/** 反噬等级封顶 */
	int32 MaxLevel = 3;
	/** 反噬：每级死几个人 / 附近每个巢穴多刷几只 / 几个信徒改信对头 / 首都减产几成（一年） */
	int32 DeathsPerLevel = 1;
	int32 RaidersPerLevel = 1;
	int32 ConvertsPerLevel = 2;
	float BlightPercentPerLevel = 15.0f;
	/** 巢穴离本国的城几格内算「附近」 */
	int32 NestRange = 8;
	/** 神的不满：主线失败、支线失败、谎报败露；每年降；满了反噬升一级 */
	float DispleasureMainFail = 20.0f;
	float DispleasureSideFail = 10.0f;
	float DispleasureDeceit = 40.0f;
	float DispleasureDecayPerYear = 10.0f;
	float DispleasureFull = 100.0f;
	/** 欺瞒：判几回合，每回合败露几率 = 基数 × (1 + 被犹格注视 ≥ 线的本国人数 × 每人) */
	int32 DeceiveWatchTurns = 8;
	float DeceiveExposeBase = 5.0f;
	float DeceiveExposePerGazed = 0.5f;
	float DeceiveGazeLine = 20.0f;
	/** 战斗里神给交战中的神选补神性（每回合最多） */
	float ChosenBattleAid = 10.0f;
	/** 献上：被献的人信这位神至少这么多就心甘情愿（不求情，在乎他的人怨恨减半） */
	float WillingFaith = 80.0f;
	/** 献上一个人：同城的人对王畏惧 +、信这位神的本国人对王尊敬 +、信别的神的本国人对王怨恨 +；心甘情愿时在乎他的人对王怨恨 + */
	float OfferCityFear = 5.0f;
	float OfferBelieverRespect = 3.0f;
	float OfferOtherResentment = 5.0f;
	float OfferWillingResentment = 10.0f;
	/** 神谕「被膜拜」：对他的尊敬到这么多的人才算（第一版落地 L9c-E1 从代码挪来） */
	float WorshipLine = 60.0f;
	/** 神谕「恐惧」：对他的恐惧到这么多的人才算（第一版落地 L9c-E1 从代码挪来） */
	float DreadLine = 40.0f;
	/** 神谕「执念」：对谁的情欲到这么多算执念（第一版落地 L9c-E1 从代码挪来） */
	float ObsessionLustLine = 60.0f;
	/** 神谕「绝望」「献上心甘情愿的人」：在乎到这么多才算在乎的人（第一版落地 L9c-E1 从代码挪来） */
	float CareLine = 40.0f;
	/** 阶梯（L9c 神谕过期）：备战要的实力比（我 ÷ 交战对象）；出战看本国的人最近几回合交过手；显赫、立威看离线不到几点的人 */
	float ArmRatio = 1.3f;
	int32 EngagedRecentTurns = 8;
	float NearLineGap = 10.0f;
	/** 要走路的几种：期限 = 档位期限与「走过去所需 × WalkSlack」取大；一回合按 WalkTilesPerTurn 格算 */
	float WalkSlack = 1.5f;
	float WalkTilesPerTurn = 1.4f;
	/** 计数类到期做到这么多（占要做到的）也算办成，评价只给普通（用户 2026-10-30 定辛） */
	float PartialShare = 0.5f;
	/** 相对自身的几条路（L9c 神谕重构）：每档涨本国自己的百分之几——扩张的领土格与人口、传教的信徒、探索的已探格、被膜拜与恐惧对王的合计；越界走到离首都 档 × FarWalkPerTier 格外 */
	float ExpandGrowPct = 3.0f;
	float PreachGrowPct = 5.0f;
	float ExploreGrowPct = 4.0f;
	float RegardGrowPct = 5.0f;
	int32 FarWalkPerTier = 6;
	/** 保底（以代价销卡）：离到期几回合内、进度不到多少时规则兜底用；代价是一件档位以上的物，或国库 档位 × 这么多神性 */
	int32 FallbackTurns = 3;
	float FallbackProgressLine = 0.5f;
	float FallbackDivinityPerTier = 100.0f;
	/** 引导推进：这一国多少回合没做过这类事算「好久没做」（满），发牌权重 × (1 + GuideBoost × 好久程度) */
	int32 GuideTurns = 40;
	float GuideBoost = 1.0f;
	/** 注视神谕：拒绝了这位神对他不满 +、对这位神信仰 −，隔几回合才来下一条；失败另掉神性 档位 × 这个（占上限） */
	float GazeRefuseDispleasure = 20.0f;
	float GazeRefuseFaith = 10.0f;
	int32 GazeCooldownTurns = 4;
	float GazeFailDivinityPerTier = 0.1f;
	/** 注视神谕：收信的司祭要的理性（理性容量 + 身上安抚物凝固的）与体内神性（主教门槛） */
	float GazeReasonLine = 800.0f;
};

/** 规则兜底读：手上的神谕这一阶要王下哪道敕令、对着谁（「办神谕」就下那一道，L9c 神谕过期） */
struct FOracleEdictWant
{
	EOracleLine Line = EOracleLine::Main;
	FName Template;
	EOracleStage Stage = EOracleStage::Own;
	FNetNode Target;
	FCivilizationHandle Foe;
};

/** 小队或神选这回合往哪走（L9c 神谕过期）：Walk 走到那一格；Fight 去打那一格的人（出征那套）；Scout 往没探过的地方走 */
enum class EOracleWalk : uint8 { None = 0, Walk, Fight, Scout };
struct FOracleWalkGoal
{
	EOracleWalk Mode = EOracleWalk::None;
	int32 Tile = INDEX_NONE;
};

namespace XWOracles
{
	XWCORE_API const TArray<FOracleTemplate>& GetAll();
	XWCORE_API const FOracleTemplate* Find(FName Id);
	/** 大阿卡纳（L8c5t） */
	XWCORE_API const FOracleArcanaDef* FindArcana(FName Id);
	/** 这一国手上的神谕要哪几种花色（主线、支线各一条；点数够了的不列） */
	XWCORE_API void GetSuitWants(const FXWWorld& World, FCivilizationHandle Civ, TArray<FOracleSuitWant>& Out);
	/** 规则兜底的三选一（第一版落地 L8c5，由规则兜底登记 `King.Oracle`；没登记就挑离完成最近的）：返回 Choices 的下标 */
	using FRulePicker = int32 (*)(const FXWWorld& World, const FOracleSeat& Seat);
	XWCORE_API void SetRulePicker(FRulePicker Picker);
	/** 这位神偏好哪类（`OracleGods.csv`；表里没有按 1） */
	XWCORE_API float GetGodWeight(FName Pathway, EOracleKind Kind);

	/** 回合结算：神选、判完成与到期、欺瞒的败露、发三条、规则兜底挑、战斗里补神选 */
	XWCORE_API void Tick(FXWWorld& World);
	/** 年头：神的不满回落、满了反噬 */
	XWCORE_API void TickYear(FXWWorld& World);
	/** 重挑神选（每位神注视它最高、到线的人；`Tick` 在年头自己调，场景单独调） */
	XWCORE_API void RefreshChosen(FXWWorld& World);

	/** 找座（没有返回空） */
	XWCORE_API const FOracleSeat* FindSeat(const FXWWorld& World, FNetNode Receiver, FGodHandle God);
	/** 这个文明的那一座（它的神 → 它） */
	XWCORE_API const FOracleSeat* FindCivSeat(const FXWWorld& World, FCivilizationHandle Civ);
	/** 这个人是哪位神的神选（没有返回空） */
	XWCORE_API FGodHandle GetChosenGod(const FXWWorld& World, FPersonHandle Person);

	/** 玩家的国有摆着待挑的主线（挡回合：玩家事件「神谕待挑」，用户 2026-10-26 定） */
	XWCORE_API bool HasPendingMainChoice(const FXWWorld& World, FCivilizationHandle Civ);

	/** 挑一条（指令「领受神谕」：Slot = 第几条；Slot −1 = 支线都不接） */
	XWCORE_API FCommandResult CheckChoose(const FXWWorld& World, const FXWCommand& C);
	XWCORE_API FCommandResult Choose(FXWWorld& World, const FXWCommand& C);

	/** 欺瞒（敕令「欺瞒神谕」，只对犹格给主角的主线）：bLie false = 拖着（期限延长一半），true = 谎报完成（当场按普通结算） */
	XWCORE_API FCommandResult CheckDeceive(const FXWWorld& World, FCivilizationHandle Civ, bool bLie);
	XWCORE_API void Deceive(FXWWorld& World, FCivilizationHandle Civ, bool bLie);

	/**
	 * 献上（指令「献祭」）：Target = 人（本国有圣堂区的城里的人；或倒下的敌人、怪物，本国的人站在旁边）或 Item（首都库里的安抚物、装备）；
	 * Id = 献给哪位神（途径 Id，空 = 本国的神）；bFlag = 求情驳回了，不再求情。
	 * 人不心甘情愿、又是玩家下的：先递一本「求情」奏章，准了就不献
	 */
	XWCORE_API FCommandResult CheckOffer(const FXWWorld& World, const FXWCommand& C);
	XWCORE_API FCommandResult Offer(FXWWorld& World, const FXWCommand& C);
	/** 本国现在能献的（规则兜底用：倒下的敌人与怪物、首都库里的物品；不列本国的人） */
	XWCORE_API void GatherOfferCandidates(const FXWWorld& World, FCivilizationHandle Civ, TArray<FXWCommand>& Out);
	/** 这一国手上的主线要不要献上（规则兜底开口子） */
	XWCORE_API bool WantsOffer(const FXWWorld& World, FCivilizationHandle Civ, bool* bOutPerson = nullptr);

	/** 阶梯（L9c 神谕过期）：这一国手上的神谕要的交战对象（打仗那一族；规则兜底按它加敌意、算宣战理由、进志向档） */
	XWCORE_API void GetWarFoes(const FXWWorld& World, FCivilizationHandle Civ, TArray<FCivilizationHandle>& Out);
	/** 这一国手上的神谕（主线、支线）此刻的阶与对象 */
	XWCORE_API void GetEdictWants(const FXWWorld& World, FCivilizationHandle Civ, TArray<FOracleEdictWant>& Out);
	/** 这一条此刻是哪一阶、哪一种（规则兜底判办不办得到、挑敕令） */
	XWCORE_API EOracleStage GetStage(const FOracleTask& Task);
	XWCORE_API EOracleKind GetKind(const FOracleTask& Task);
	/** 这一条要不要派人走（探索、远行、寻人、越界、出战、剿怪、开拓） */
	XWCORE_API bool NeedsWalkers(const FXWWorld& World, const FOracleSeat& Seat, const FOracleTask& Task);
	/** 这个人（办神谕的小队、神选）这回合往哪走；没有返回 Mode = None */
	XWCORE_API FOracleWalkGoal GetWalkGoal(const FXWWorld& World, FPersonHandle Person);
	/** 本国手上有静守（撒托古亚）：规则兜底不宣战、不营建、不出手 */
	XWCORE_API bool IsHoldingStill(const FXWWorld& World, FCivilizationHandle Civ);
	/** 规则兜底登记：这一国此刻有没有能建城的空地（开拓那一阶读；神谕不往上调规则兜底） */
	using FSiteProbe = bool (*)(const FXWWorld& World, FCivilizationHandle Civ);
	XWCORE_API void SetSiteProbe(FSiteProbe Probe);
	/** 潮汐祭这类要献人的：本国心甘情愿的信徒（在有圣堂区的城里、信这位神 ≥ WillingFaith；规则兜底为它可以献） */
	XWCORE_API void GatherWillingVictims(const FXWWorld& World, FCivilizationHandle Civ, TArray<FPersonHandle>& Out);

	/** 保底（L9c 神谕重构，以代价销卡）：这一国手上的主线（bSide = 支线）能不能现在付代价办成；付的是首都库一件档位以上的物，没有就国库 档位 × FallbackDivinityPerTier 神性 */
	XWCORE_API FCommandResult CheckSettle(const FXWWorld& World, FCivilizationHandle Civ, bool bSide);
	XWCORE_API FCommandResult Settle(FXWWorld& World, FCivilizationHandle Civ, bool bSide);
	/** 规则兜底：该不该用保底（离到期 FallbackTurns 内、进度不到 FallbackProgressLine、付得起） */
	XWCORE_API bool WantsSettle(const FXWWorld& World, FCivilizationHandle Civ, bool bSide);

	/** 首都减产（反噬）：这座城现在被压几成 */
	XWCORE_API float GetBlightPercent(const FXWWorld& World, FCityHandle City);

	/** 发一条指定的模板（开发命令、场景）：直接接下，不摆三条。成了返回 true */
	XWCORE_API bool Deal(FXWWorld& World, FNetNode Receiver, FGodHandle God, FName Template, int32 Tier = 0);
	/** 当场办成 / 到期（开发命令、场景） */
	XWCORE_API void Fulfill(FXWWorld& World, FNetNode Receiver, FGodHandle God, EOracleLine Line);
	XWCORE_API void Expire(FXWWorld& World, FNetNode Receiver, FGodHandle God, EOracleLine Line);

	/** 一条神谕写成一句（神的话 + 要做到什么 + 进度 + 期限） */
	XWCORE_API FString DescribeTask(const FXWWorld& World, const FOracleSeat& Seat, const FOracleTask& Task);
	/** 这个文明手上的神谕写成一行（观察层、开发命令） */
	XWCORE_API FString DescribeHand(const FXWWorld& World, FCivilizationHandle Civ);
	/** 进度 0~1（规则兜底挑「离完成最近」的） */
	XWCORE_API float GetProgress(const FXWWorld& World, const FOracleSeat& Seat, const FOracleTask& Task);

	XWCORE_API void Serialize(FArchive& Ar, FXWOracleState& State);
}
