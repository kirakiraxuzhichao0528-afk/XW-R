// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Entity/EntityHandles.h"
#include "Entity/CivilizationTypes.h"
#include "World/Relations.h"
#include "Vision/VisionTypes.h"
#include "World/DiplomacyParams.h"

class FXWWorld;
class FEntityRegistry;
struct FPerson;

/**
 * 外交关系（外交 · 远古部分 w1，2026-10-02，计划 `docs/基地/3-计划/外交.md`）。
 *
 * 每两个文明之间一档关系，记在双方的 `FCivilization::Relations` 里（没记 = 和平）。开局全部和平。
 *   和平：不能互相攻击，控制区不挡人。
 *   戒备：不能互相攻击，但控制区照样挡人（w5 的「领土不让进」也挂在这一档）。
 *   交战：敌对——能打、能占城、控制区挡人。
 * 怪物和谁都敌对（怪物之间除外）；没有文明的人和文明之间照旧敌对（用户定甲）；
 * 都没文明的两个人：信同一位神才是友方。
 *
 * 宣战与议和（w2；目标与按战果议和 2.0 落地 B8-8）：指令都由王下（王 = 首都城主；有王就能下，人在哪、倒没倒下都行）——
 *   宣布戒备：和平 → 戒备。解除戒备：戒备 → 和平（单方面，停战期里也能解）。
 *   正式宣战：戒备满 N 回合、解开「拓疆」→ 交战。突袭宣战：和平或戒备随时 → 交战。宣战时定目标（`WarGoals.csv`）。
 *   提议议和 → 对方的王同意 / 拒绝（N 回合没答复作废）；同意 → 按战果了结，之后停战：戒备 N 回合，期间谁都不能宣战，到了自动回和平。
 *   厌战（1g-2）：由心境推出 —— 宣战那一下宣战方本国的人绝望上涨（突袭更多、圣战减半），自己宣的仗每打一年再涨；
 *   读数 `GetWarWeariness` = 本国活着的人悲痛 + 绝望的平均。
 *
 * 信仰摩擦（w2b；2.0 落地 B8-2 起现算、不存，`GetFaithFriction`）：被侵入方对侵入方 = 本国城里信对方神的人占几成
 *   + 对方正在本国城传教的人数 + 两国主信的神是神谱宿怨。
 *   过第一道线：和平自动转戒备；两边任一方向在线上，都不能解除戒备。
 *   过第二道线：本国的王可以宣「圣战」——不用戒备满几回合、不用「拓疆」，厌战减半。不会自动开战。
 *
 * 关系值与使节（w3；使节 2.0 落地 B8-5 改成真人）：甲对乙的看法，单方向，−100 ~ +100，只给 AI 和人看，不改任何规则。
 *   记账（关系网络的国际关系模块，重做落地 1g）：宣战、占城、议和、扣使节等各记一笔；和平 / 戒备时每回合回落。
 *   现状（每次现算）：正在交战、对方的使节驻在我这里、对方通往我城的商路、我对它的信仰摩擦、盟约（`OpinionOfUs`）、
 *   同一阵线、边境摩擦、政体不同（一直是 0）、神谱宿怨。
 *   派使节：王从首都挑一个人占圣职、去对方首都常驻（不花金币）；开战时两边的使节可能被扣下或被杀。
 *
 * 交易（w4）：两国之间有商路（谁往谁都算）才能交易。王在首都提一份「我给 / 我要」清单，对方的王同意 / 拒绝，5 回合没答复作废；
 *   同意时再查一遍，少一样整份作废。一次性项当场转；每回合金币、承诺不对我传教记成 30 回合协议，开战作废、违约扣关系值。
 *   城市：首都不能交；写明留下的人，其余当场迁到给出方最近的城；不算打下来的城。
 *   索要：索要方对对方关系值 ≤ −30，清单里只有「我要」。
 *
 * 边界（w5）：别国领土让不让进看 `MayEnterTerritory`——交战能进；戒备不能进；和平时领土主人没解开「拓疆」能进，
 *   解开了就要主人给我开过「开放边界」（交易项，单方向，30 回合，双方都要解开拓疆）。跑商的商人例外；
 *   没文明的人、怪物不受限；传教的人不例外。每回合结算把站在不让进的领土里的外国人传送到最近的境外空格。
 */
// 三档关系 `EDiplomaticState` 与关系值来源 `EOpinionSource` 在 `World/Relations.h`（解耦 J3）
XWCORE_API const TCHAR* GetDiplomaticStateName(EDiplomaticState State);
XWCORE_API const TCHAR* GetDiplomaticStateId(EDiplomaticState State);   // 英文 Id（日语版 T-1a）

/** 王的外交指令（w2） */
enum class EDiploOrder : uint8
{
	Guard = 0,      // 宣布戒备
	LiftGuard,      // 解除戒备
	FormalWar,      // 正式宣战
	SurpriseWar,    // 突袭宣战
	HolyWar,        // 圣战（信仰摩擦过第二道线；w2b）
	ProposePeace,   // 提议议和
	AcceptPeace,    // 同意议和（对方提的）
	RejectPeace,    // 拒绝议和
	SendDelegation, // 派代表团（w3）

	Num
};

XWCORE_API const TCHAR* GetDiploOrderName(EDiploOrder Order);
XWCORE_API const TCHAR* GetDiploOrderId(EDiploOrder Order);   // 英文 Id（日语版 T-1a）

enum class EDiploOrderResult : uint8
{
	Ok = 0,
	BadCivilization,   // 文明不存在，或是同一个文明
	NoKing,            // 首都没有城主
	WrongState,        // 现在的关系下不能下这条指令
	InTruce,           // 停战期里不能宣战
	GuardTooShort,     // 戒备还没满几回合，不能正式宣战
	NotUnlocked,       // 没解开「拓疆」，不能正式宣战
	NoOffer,           // 对方没提议和（或已过期）
	FaithConflict,     // 信仰摩擦还在第一道线上，不能解除戒备（w2b）
	FaithTooLow,       // 本国对对方的信仰摩擦没到第二道线，不能宣圣战（w2b）
	NotExplored,       // 认知地图上没探到过对方首都，派不了代表团（w3）
	NoEnvoy,           // 首都挑不出能派的人，或使节的名额满了（2.0 落地 B8-5）
	AlreadySent,       // 已经有使节常驻那里（w3；B8-5 起是真人使节）
	Allied,            // 同盟之间不能宣战、戒备（L7a）
	IsVassal,          // 藩属不能单独宣战（对宗主宣战就是求独立，L7a）
	PeaceTooSoon,      // 开战还没满几回合，不能提议和（L9c 相遇与打仗）

	Num
};

XWCORE_API const TCHAR* GetDiploOrderResultName(EDiploOrderResult Result);

/** 交易清单里一项的种类（w4） */
enum class EDealItemKind : uint8
{
	Gold = 0,         // 金币（一次性）
	GoldPerTurn,      // 每回合金币（30 回合协议）
	Resource,         // 奇珍 / 战略资源（按份，Id = 资源 Id）
	Item,             // 安抚物 / 装备 / 宝图 / 特质（按件，在给出方城库里）
	Blueprint,        // 术式图纸（Id = 术式 Id；抄一份，自己的还在）
	City,             // 城市（首都不能交；Stay = 跟着城走的人）
	NoPreachPromise,  // 承诺不对我传教（30 回合协议）
	OpenBorders,      // 开放边界（30 回合协议，单方向：给出方对收方开放；双方都要解开拓疆；w5）

	Num
};

XWCORE_API const TCHAR* GetDealItemKindName(EDealItemKind Kind);
XWCORE_API const TCHAR* GetDealItemKindId(EDealItemKind Kind);   // 英文 Id（日语版 T-1a）

enum class EDealResult : uint8
{
	Ok = 0,
	BadCivilization,  // 文明不存在 / 同一个
	NoKing,           // 首都没有城主
	NoTradeRoute,     // 两国之间没有商路
	Empty,            // 清单是空的（索要时「我给」不是空的）
	NotHostile,       // 索要：对对方的关系值不够低
	BadItem,          // 有一项不合规：东西不在 / 不够 / 不能交 / 重复
	HasBlueprint,     // 对方已经有这张图纸
	NoRoom,           // 收方首都库放不下
	NoOffer,          // 没有这份提议（或已过期）

	Num
};

XWCORE_API const TCHAR* GetDealResultName(EDealResult Result);

/**
 * 一份交易在答复方（AI 的王）眼里值多少（玩家介入 E-4a，`XWDiplomacy::EvaluateDeal`）。
 * 收到 − 给出 ≥ 要求就接受；要求按答复方对提议方的关系值：友好 0，中立 / 敌视按给出的百分比加定额。索要一律不接受。
 */
struct FDealValuation
{
	/** 答复方收到的总值 / 给出的总值 / 收到 − 给出至少要到多少 */
	float Received = 0.0f;
	float Given = 0.0f;
	float Required = 0.0f;
	bool bAccept = false;
	/** 每一项一行：「收到 金币 50：值 50」 */
	TArray<FString> Lines;
	/** 一句话的理由 */
	FString Why;

	float Shortfall() const { return FMath::Max(0.0f, Required - (Received - Given)); }
};

XWCORE_API const TCHAR* GetOpinionSourceName(EOpinionSource Source);
XWCORE_API const TCHAR* GetOpinionSourceId(EOpinionSource Source);   // 英文 Id（日语版 T-1a）

/** 一个文明对另一个文明的关系值，逐项可见 */
struct FOpinionBreakdown
{
	/** 现状那几项（`AtWar` 起）；记账项（`AtWar` 之前）2.0 落地 B8-1 起不分来源，并进下面的恩、怨 */
	float Contributions[(int32)EOpinionSource::Num] = {};
	/** 恩（加）、怨（减） */
	float Goodwill = 0.0f;
	float Grievance = 0.0f;
	/** 夹在 ± `OpinionLimit` 里的总数 */
	float Total = 0.0f;
};

namespace XWDiplomacy
{
	/** 改关系（双方一起改）。底层开关，不查规则、不算厌战；停战期、谁宣的战、议和提议一并清掉，SinceTurn 记成 Turn */
	XWCORE_API bool SetState(FEntityRegistry& Entities, FCivilizationHandle A, FCivilizationHandle B, EDiplomaticState State, int32 Turn = 0);
	/** 同上，开战时再撤代表团、作废两国之间的协议（这两样在关系网络，L7a-1）；规则里改关系都走这一个 */
	XWCORE_API bool SetState(FXWWorld& World, FCivilizationHandle A, FCivilizationHandle B, EDiplomaticState State, int32 Turn = 0);

	// --- 使节、协议、提议（第一版落地 L7a-1：协议在关系网络，提议是文书；2.0 落地 B8-5 起使节是真人）---
	/** From 有没有使节常驻在 To（读口名沿用代表团） */
	XWCORE_API bool HasDelegation(const FXWWorld& World, FCivilizationHandle From, FCivilizationHandle To);
	/** From 常驻在 To 的使节（官职 `Office.Envoy` + 关系网络身份「驻使」人 → 国）；没有返回空 */
	XWCORE_API FPersonHandle GetEnvoy(const FXWWorld& World, FCivilizationHandle From, FCivilizationHandle To);
	/** 这个人是不是哪一国的驻使；是就给出那一国 */
	XWCORE_API bool IsEnvoy(const FXWWorld& World, FPersonHandle Person, FCivilizationHandle* OutHost = nullptr);
	/** 派一个人去 Host 当使节：Picker 从首都挑（同官职补缺的挑法），任官职、撤下地图住进对方首都（不算对方市民）；成了返回那个人 */
	XWCORE_API FPersonHandle PostEnvoy(FXWWorld& World, FCivilizationHandle Civ, FCivilizationHandle Host, FPersonHandle Picker, FName Reason);
	/** 召回：撤官职与驻使身份，回本国首都 */
	XWCORE_API void RecallEnvoy(FXWWorld& World, FPersonHandle Envoy, FName Reason);
	/** 把人关起来的办法（俘虏那边登记；外交、盟约不回头调俘虏）：Person 被 By 关进 Prison（开战扣使节、战争目标交出来的人，2.0 落地 B8-5、B8-7） */
	using FHoldHandler = void (*)(FXWWorld& World, FPersonHandle Person, FCityHandle Prison, FPersonHandle By, FName Reason);
	XWCORE_API void SetHoldHandler(FHoldHandler Handler);
	XWCORE_API void HoldPerson(FXWWorld& World, FPersonHandle Person, FCityHandle Prison, FPersonHandle By, FName Reason);
	/** 这个人关在哪座城（关系网络「囚」人 → 城；没关 → 空） */
	XWCORE_API FCityHandle GetPrisonOf(const FXWWorld& World, FPersonHandle Person);
	/** 本国使节常驻的首都周围 `EnvoySightRadius` 格并进 Tiles（视野） */
	XWCORE_API void AddEnvoySight(const FXWWorld& World, FCivilizationHandle Civ, TSet<int32>& Tiles);
	/** Giver 作为给出方的协议（每回合金币、不传教承诺、开放边界），按对方、种类排好 */
	XWCORE_API void GetAgreements(const FXWWorld& World, FCivilizationHandle Giver, TArray<FDealAgreement>& Out);
	XWCORE_API bool HasAgreement(const FXWWorld& World, FCivilizationHandle Giver, FCivilizationHandle Receiver, EDealItemKind Kind);
	/** Proposer 对 Target 还挂着的交易提议 */
	XWCORE_API bool FindDealOffer(const FXWWorld& World, FCivilizationHandle Proposer, FCivilizationHandle Target, FDealOffer& Out);
	/** 挂着的提议：bFromCiv = Civ 提给别人的（键是对方），否则别人提给 Civ 的（键是提议方）；按对方排好 */
	XWCORE_API void GetDealOffers(const FXWWorld& World, FCivilizationHandle Civ, bool bFromCiv, TArray<TPair<FCivilizationHandle, FDealOffer>>& Out);

	/** By 的王对 Target 下一条外交指令（w2）。同意 / 拒绝议和时 Target 是提议的一方 */
	XWCORE_API EDiploOrderResult Issue(FXWWorld& World, FCivilizationHandle By, FCivilizationHandle Target, EDiploOrder Order);

	/** 只检查能不能下，不改任何东西（给 AI 列可选指令用） */
	XWCORE_API EDiploOrderResult CanIssue(const FXWWorld& World, FCivilizationHandle By, FCivilizationHandle Target, EDiploOrder Order);

	/** 不查规则直接按正式宣战开战（藩属求独立，L7a）：厌战、关系值、编年史照正式宣战 */
	XWCORE_API void ForceWar(FXWWorld& World, FCivilizationHandle By, FCivilizationHandle Target);
	/** 割城（战争目标「夺城」，2.0 落地 B8-7）：同交易的城，城里的人迁到给出方最近的城 */
	XWCORE_API void CedeCity(FXWWorld& World, FCityHandle City, FCivilizationHandle Giver, FCivilizationHandle Receiver);

	/** 每回合一次：议和提议过期、停战期到点回和平、信仰摩擦、关系值回落、厌战（自己宣的仗给本国的人加绝望） */
	XWCORE_API void TickDiplomacy(FXWWorld& World);

	/** From 对 Toward 攒下的信仰摩擦（w2b；1g 起存在关系网络的国际关系模块） */
	XWCORE_API float GetFaithFriction(const FXWWorld& World, FCivilizationHandle From, FCivilizationHandle Toward);

	/** 信仰摩擦的三项（C3 第 17 步外交页「关系」块的三格）：From 城里信 Toward 主神的人占几成、Toward 在 From 城里传教的人数、两国主神是不是神谱宿怨 */
	struct FFaithFrictionParts
	{
		float Share = 0.0f;
		int32 Preachers = 0;
		bool bGodFeud = false;
	};
	XWCORE_API FFaithFrictionParts GetFaithFrictionParts(const FXWWorld& World, FCivilizationHandle From, FCivilizationHandle Toward);

	/** 厌战（重做落地 1g-2）：本国活着的人悲痛 + 绝望的平均（0 ~ 200） */
	XWCORE_API float GetWarWeariness(const FXWWorld& World, FCivilizationHandle Civ);

	/** From 对 Toward 的关系值，逐项（w3） */
	XWCORE_API FOpinionBreakdown ComputeOpinion(const FXWWorld& World, FCivilizationHandle From, FCivilizationHandle Toward);
	XWCORE_API float GetOpinion(const FXWWorld& World, FCivilizationHandle From, FCivilizationHandle Toward);

	/** 关系值的档位名：友好 / 中立 / 敌视 */
	XWCORE_API const TCHAR* GetOpinionLevelName(const FXWWorld& World, float Opinion);
	XWCORE_API const TCHAR* GetOpinionLevelId(const FXWWorld& World, float Opinion);   // 英文 Id（日语版 T-1e）

	/**
	 * Viewer 对 Target 的**实际情报层**（w3）——全工程只认这一个入口。
	 * = max(认知里的额外授予, 外交算出来的)。外交：L1 地理起步，探到过对方首都 +1、派了代表团 +1、有商路通往对方的城 +1，最高到 L3 内政。
	 * 自己对自己 = L5。
	 */
	XWCORE_API EIntelLayer GetIntelLevel(const FXWWorld& World, FCivilizationHandle Viewer, FCivilizationHandle Target);

	/** 情报从哪来（C3 第 17 步外交页的小字与悬停；条件同 GetIntelLevel）：探到首都 · 有使节 · 有商路 · 授予的层 */
	struct FIntelSources
	{
		bool bCapital = false;
		bool bEnvoy = false;
		bool bTradeRoute = false;
		EIntelLayer Granted = EIntelLayer::Geography;
	};
	XWCORE_API FIntelSources GetIntelSources(const FXWWorld& World, FCivilizationHandle Viewer, FCivilizationHandle Target);

	/**
	 * 这个人能不能进这一格（w5 边界）——只管领土，不管地形、占格。寻路的挡格判断和 `CanStandAt` 都调它。
	 * 没归属的格、本国领土、无主 / 无信仰之城的领土都能进；没文明的人、怪物不受限；正在跑商的商人按 `MayTraderEnter`。
	 */
	XWCORE_API bool MayEnterTerritory(const FXWWorld& World, FPersonHandle Person, int32 Tile);

	/**
	 * 这个文明的商人能不能进这一格（2026-10-05 抽出来）：没归属、本国、交战国能进；对它戒备的国家不能进；
	 * 其余能进（商人不受拓疆、开放边界限制）。`MayEnterTerritory` 对已登记的商人、开商路的检查 `XWTrade::CanEstablish` 都调它
	 */
	XWCORE_API bool MayTraderEnter(const FXWWorld& World, FCivilizationHandle Civ, int32 Tile);

	/** 两国之间有没有商路（谁往谁都算；w4 交易门槛） */
	XWCORE_API bool HasTradeRouteBetween(const FXWWorld& World, FCivilizationHandle A, FCivilizationHandle B);

	/**
	 * Me 认不认识 Other（重做落地 1g-3）：关系网络国际关系的身份「认识」，或这一刻已经满足条件 ——
	 * 见过它的人或城中心，或已有交战 / 代表团 / 商路 / 协议 / 提议（用户 2026-10-04 定乙）。单向：我见过它才算我认识它
	 */
	XWCORE_API bool Knows(const FXWWorld& World, FCivilizationHandle Me, FCivilizationHandle Other);

	/** 文明 Me 认识的别国（注册表序，覆灭的不算）。观察层列外交、主角能力判断「认不认识」都用它（解耦 J1 从观察层移来） */
	XWCORE_API void GetKnownCivilizations(const FXWWorld& World, FCivilizationHandle Me, TArray<FCivilizationHandle>& Out);

	/** 提交易（w4）：By 的王对 Target 提一份清单；bDemand = 索要（Gives 必须空）。新提议替换 By 对 Target 的旧提议 */
	XWCORE_API EDealResult ProposeDeal(FXWWorld& World, FCivilizationHandle By, FCivilizationHandle Target,
		const TArray<FDealItem>& Gives, const TArray<FDealItem>& Wants, bool bDemand);

	/** 答复交易（w4）：By 的王答复 Proposer 提的那份；同意时再查一遍、交割 */
	XWCORE_API EDealResult AnswerDeal(FXWWorld& World, FCivilizationHandle By, FCivilizationHandle Proposer, bool bAccept);

	/** 提交易的检查（不改世界；`ProposeDeal` 先调它，AI 第 b4 步抽出来） */
	XWCORE_API EDealResult CanProposeDeal(const FXWWorld& World, FCivilizationHandle By, FCivilizationHandle Target,
		const TArray<FDealItem>& Gives, const TArray<FDealItem>& Wants, bool bDemand);

	/** 答复交易的检查（不改世界；AI 第 b4 步抽出来）：拒绝只看提议在不在；同意再查商路、逐项合规 */
	XWCORE_API EDealResult CanAnswerDeal(const FXWWorld& World, FCivilizationHandle By, FCivilizationHandle Proposer, bool bAccept);

	/** 这件东西能不能拿来交易：在给出方某座城的库里，种类是安抚物 / 装备 / 宝图 / 特质 */
	XWCORE_API bool CanTradeItem(const FXWWorld& World, FItemHandle Item, FCivilizationHandle Giver);

	/** 交易里一项在 Evaluator 眼里值多少（E-4a）：bReceives = Evaluator 收到这一项（否则是它给出去） */
	XWCORE_API float ValueDealItem(const FXWWorld& World, FCivilizationHandle Evaluator, FCivilizationHandle Other, const FDealItem& Item, bool bReceives);
	/** Proposer 提给 Evaluator 的一份交易（`Gives` = Proposer 给、`Wants` = Proposer 要），Evaluator 怎么看（E-4a） */
	XWCORE_API FDealValuation EvaluateDeal(const FXWWorld& World, FCivilizationHandle Evaluator, FCivilizationHandle Proposer,
		const TArray<FDealItem>& Gives, const TArray<FDealItem>& Wants, bool bDemand);
	/**
	 * 「让这一交易更公平」（E-4a）：Evaluator 不接受时依次试 ① 向 Proposer 多要金币 ② 从 Proposer 能交的东西里按估价从小到大加
	 * ③ 从 Evaluator 给的那边按估价从大到小拿掉（至少留一项）。凑得出返回 true 并给还价清单（每一步都过 `CanProposeDeal`），凑不出 false、OutWhy 写原因
	 */
	XWCORE_API bool MakeFairer(const FXWWorld& World, FCivilizationHandle Evaluator, FCivilizationHandle Proposer,
		const TArray<FDealItem>& Gives, const TArray<FDealItem>& Wants, bool bDemand,
		TArray<FDealItem>& OutGives, TArray<FDealItem>& OutWants, FString& OutWhy);
	/** 一项写成中文（「金币 50」「奇珍 柑橘 ×2」「图纸 某术式」…） */
	XWCORE_API FString DescribeDealItem(const FXWWorld& World, const FDealItem& Item);

	/** 剧情的后果「改关系值」（玩家介入 A-3g）：From 对 Toward 的关系值记一笔（来源「剧情」，同别的记账一样夹在上下限里、慢慢淡忘） */
	XWCORE_API void AddStoryOpinion(FXWWorld& World, FCivilizationHandle From, FCivilizationHandle Toward, float Value);
}
