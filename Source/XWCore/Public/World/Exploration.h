// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Core/XWArchive.h"
#include "Entity/AttributeTypes.h"
#include "Entity/EntityHandles.h"
#include "World/AppeasementTypes.h"
#include "World/Network.h"

class FXWWorld;
struct FPerson;
struct FTile;

/**
 * 探索（第一版落地 L5d，卡 `DevDocs/2-Systems/GROWTH/探索.md`）：合并了原来的挖宝与神迹闯关。
 *
 * ```
 * 探索点（神迹；海渊、异象之地、文明与组织、寻人 2026-11-08 删，2.0 落地 D4-7）一开始谁都看不见
 *   → 发现：神谕指一处、星「藏宝之梦」揭开离首都最近的两处、本国的人走到 2 格内
 *   → 派一队人（敕令「差遣·探索」或个人指令「探索」，一桩差事），走到那里
 *   → 走到了就和这一处的守卫打一场（神迹：一位堕天使，2.0 落地 B2-6；原来分章探、每章挑选择的那一套删了）
 *   → 打赢 = 办成：神迹从奖池抽一次，两条 A 级或一条 S 级构筑图纸（B2-8）；打输 = 差事失败，守卫带着伤留着
 * 落叶之地照挖宝原来的规则：秘藏神启出宝图 → 带图的文明派人站满 2 回合 → 四维判定 → 掷品级（种类看地形）
 * ```
 */

/** 探索点的种类（落叶之地另算，见 `FLeafSite`） */
enum class EExploreSiteKind : uint8
{
	Wonder = 0,   // 神迹：神陨落的地方，给 A 级构筑术式（海渊、异象之地、文明与组织、寻人 2026-11-08 删，D4-7）

	Num
};

XWCORE_API const TCHAR* GetExploreSiteKindId(EExploreSiteKind Kind);
XWCORE_API const TCHAR* GetExploreSiteKindName(EExploreSiteKind Kind);

/** 一处探索点（进存档）。同一时间只有一队在探 */
struct FExploreSite
{
	int32 Id = INDEX_NONE;
	EExploreSiteKind Kind = EExploreSiteKind::Wonder;
	/** 用哪个模板（`ExploreTemplates.csv`：守卫、奖池） */
	FName Template;
	int32 Tile = INDEX_NONE;
	/** 难度：守卫的档 = 难度（神迹的堕天使是 5） */
	int32 Difficulty = 1;
	/** 神迹：哪一座（神迹表 Id） */
	FName Landmark;
	/** 哪些文明发现了它（发现的先后） */
	TArray<FCivilizationHandle> KnownBy;
	/** 打赢了（先打赢的文明拿走术式，之后关闭） */
	bool bDone = false;
	FCivilizationHandle DoneBy;

	// --- 正在打的那一队 ---
	/** 差事 Id；INDEX_NONE = 没人在打 */
	int32 Errand = INDEX_NONE;
	/** 守卫（堕天使；打输了还在、带着伤，下次接着打）、开打的回合 */
	TArray<FPersonHandle> Guardians;
	int32 FightSince = INDEX_NONE;
	/** 一起打过仗的人（羁绊多 +5） */
	TArray<FPersonHandle> Fought;
	/** 出发时的全队（办成或撤回时结羁绊） */
	TArray<FPersonHandle> Team;
	/** 这一处的仗在隐藏带子的哪一片战场打（中心格；2.0 落地 B8c / B2-7）：守卫还在就一直占着，打下来才放；INDEX_NONE = 没有（带子满了就照旧在神迹旁边打） */
	int32 ArenaCenter = INDEX_NONE;

	friend FArchive& operator<<(FArchive& Ar, FExploreSite& S)
	{
		uint8 Kind = (uint8)S.Kind;
		Ar << S.Id << Kind << S.Template << S.Tile << S.Difficulty << S.Landmark << S.KnownBy;
		Ar << S.bDone << S.DoneBy << S.Errand;
		Ar << S.Guardians << S.FightSince << S.Fought << S.Team;
		Ar << S.ArenaCenter;   // 2.0 落地 B8c（存档 187）
		S.Kind = (EExploreSiteKind)FMath::Min<uint8>(Kind, (uint8)EExploreSiteKind::Num - 1);
		return Ar;
	}
};

/** 一处落叶之地（照挖宝原来的规则；进存档）。有宝图才找得到 */
struct FLeafSite
{
	int32 Tile = INDEX_NONE;
	/** 类型（`FallenLeafKinds.csv`，看地形定） */
	FName Kind;
	/** 难度 1 ~ 4：判定的门槛、掷品级查哪一行 */
	int32 Difficulty = 1;
	/** 指向它的那卷秘藏神启；还没人拿到图 = 空 */
	FItemHandle Map;
	/** 正在探查的人（站到这一格的那一年就判，2.0 落地 B6-11） */
	FPersonHandle Explorer;
	/** 招叶招来的（2.0 落地 B6-12）：挖出来多几件（隐修院）、品级高几档（禁 3）；每年落的都是 0 */
	int32 BonusPieces = 0;
	int32 BonusTier = 0;
	/** 神话叶子的保底（数值统一调，用户 11-13 定）：为哪位被古神挑中的天使投的、他那条途径；挖到开出他容纳要的神话叶子。每年落的、招叶的都是空 */
	FPersonHandle GiftFor;
	FName GiftPathway;

	friend FArchive& operator<<(FArchive& Ar, FLeafSite& S)
	{
		Ar << S.Tile << S.Kind << S.Difficulty << S.Map << S.Explorer << S.BonusPieces << S.BonusTier << S.GiftFor << S.GiftPathway;
		return Ar;
	}
};

/** 全世界的探索点与落叶之地（`FXWWorld::Exploration`，进存档） */
struct FWorldExploration
{
	TArray<FExploreSite> Sites;
	/** 按落下的先后排：满了 `LeafMaxOnMap` 先撤最前面那处没人拿到图的 */
	TArray<FLeafSite> Leaves;
	int32 NextId = 0;
	/** 上一次每年落叶是哪一年（2.0 落地 B2-5；-1 = 还没落过） */
	int32 LastLeafYear = -1;
	/** 开局那一批放过了（第一回合放） */
	bool bSeeded = false;
	/** 星「藏宝之梦」已经揭开过两处的文明 */
	TArray<FCivilizationHandle> Dreamed;
	/** 找入口没过、迷了路的人：下一年开头移动力清零（这一年回不了城，2.0 落地 B6-11） */
	TArray<FPersonHandle> Lost;

	friend FArchive& operator<<(FArchive& Ar, FWorldExploration& W)
	{
		Ar << W.Sites << W.Leaves << W.NextId << W.LastLeafYear << W.bSeeded << W.Dreamed << W.Lost;
		return Ar;
	}
};

/** 探索的数（`Params.csv` 的 Exploration 段；第一版落地 L5d，全部占位，开工后按长跑调） */
struct FExplorationParams
{
	/** 圣地项目「凝固理性」一次交几件安抚物（L9c 货物流通收拢 G11，用户定：更快加凝两件；以后挂到星、政体、教义的加成上） */
	int32 CondensePieces = 2;
	/** 招叶（2.0 落地 B6-12）：点了禁 3「唤叶之仪」多落几处、品级高几档 */
	int32 LeafCallBonusSites = 1;
	int32 LeafCallBonusTier = 1;
	/** 差事的期限（年）：走过去加打完 */
	int32 Deadline = 6;
	/** 一队最多几人 */
	int32 MaxTeam = 4;
	/** 规则兜底估闯神迹的险：难度 × 这么多神性（原落叶之地没过的坏事，那一项 2.0 落地 B6-11 换成各类型的 FailDivinity） */
	float BadDivinityPerDifficulty = 10.0f;
	/** 和守卫开打满这么多年还没打赢算输（差事失败，守卫留着） */
	int32 FightTurnsMax = 6;
	/** 神迹战单独一层（2.0 落地 B8c / B2-7）：打完活着的人放回神迹几格内的空格（找不到再往外几格） */
	int32 ArenaReturnRadius = 2;
	/** 本国的人走到几格内自己看见（神迹） */
	int32 SeeRadius = 2;
	/** 星「藏宝之梦」点亮时揭开离首都最近的几处 */
	int32 DreamReveal = 2;
	/** 理性之树每年落几处落叶之地（2.0 落地 B2-5，世界构造第十节；挑格按 `LeafRings.csv` 离树几格的圈权重） */
	int32 LeafPerYear = 6;
	/** 从第几年起每年落（第 0 年开局不落） */
	int32 LeafFirstYear = 1;
	/** 地图上没人拿到图的落叶之地最多几处；满了先撤最早落的那处 */
	int32 LeafMaxOnMap = 36;
	/** 同时在地图上的两处落叶之地之间至少几格 */
	int32 LeafMinSpacing = 4;
	/** 全程同队活着回来的两两好感、信任 +；一起打过仗的再 +；有人死了在乎他的队员（好感 ≥ CareAffection）对队长怨恨 + */
	float BondAffection = 5.0f;
	float BondTrust = 5.0f;
	float BondFought = 5.0f;
	float DeathResentment = 5.0f;
	float CareAffection = 40.0f;
	/** 不肯同队：两人互相仇恨到这么多（或是情敌），差遣的危险度 + FeudDanger（听令照常讨价还价） */
	float FeudLine = 50.0f;
	float FeudDanger = 30.0f;
	/** 私吞：队长按贪率留下一件道具的几率倍数（贪率 × 这个数） */
	float EmbezzleScale = 1.0f;
	/** 探索的判定：成功率 = (四维 − 这个) ÷ CheckAttrSpan，夹在 CheckChanceMin ~ CheckChanceMax（第一版落地 L9c-E1 从代码挪来） */
	float CheckAttrBase = 8.0f;
	/** 探索的判定：四维每多这么多成功率 + 100%（第一版落地 L9c-E1 从代码挪来） */
	float CheckAttrSpan = 10.0f;
	/** 探索的判定：成功率最低（第一版落地 L9c-E1 从代码挪来） */
	float CheckChanceMin = 0.10f;
	/** 探索的判定：成功率最高（第一版落地 L9c-E1 从代码挪来） */
	float CheckChanceMax = 0.95f;
};

/** 落叶之地的数（`Params.csv` 的 FallenLeaf 段；照原来挖宝的数） */
struct FFallenLeafParams
{
	/** 秘藏神启找不到现成的落叶之地时，在挂项目那座城几格内落一处 */
	int32 SearchRadius = 12;
	/** 每高一级难度，判定时属性先扣几 */
	/** 征兆（2.0 落地 B6-10）：新落的叶子几格内的人按智力掷；看见的几率 = 判定成功率 × `OmenSeeShare` */
	int32 OmenRadius = 6;
	float OmenSeeShare = 0.3f;
	float ThresholdPerDifficulty = 4.0f;
	/** 探查成功开几件安抚物（第二件起换一种：首都库里最少的那种；L9c 信徒过半） */
	int32 AppeasementsPerSite = 2;
};

/** 神话叶子的保底（`Params.csv` 的 MythicGift 段，数值统一调，用户 11-13 定） */
struct FMythicGiftParams
{
	/** 被古神挑中的天使只差叶子满几年就投 */
	int32 WaitYears = 10;
	/** 投的那一处落叶之地的难度 */
	int32 Difficulty = 4;
	/** 投在他那座城几格内（本国领土、对得上一种类型、不是城心） */
	int32 Radius = 3;
};

/** 落叶之地的一种（`FallenLeafKinds.csv` 一行） */
struct FFallenLeafKindDef
{
	FName Id;
	FString DisplayName;
	/** 判定看哪几项四维（取平均） */
	TArray<EAttribute> Attributes;
	/** 掷品级的那一行 = 难度 + 这个数（夹在 1 ~ 4） */
	int32 TierShift = 0;
	/** 没过：掉多少神性（进伤兵池） */
	float FailDivinity = 0.0f;
	/** 迷路：每次探查有这么多几率（百分数）多站一回合 */
	float LostChance = 0.0f;
	/** 在水里（要点亮近海涉水才去得了） */
	bool bWater = false;
};

/** 探查的结果 */
enum class EExploreResult : uint8
{
	Ok = 0,
	NoPerson,         // 人不存在或已倒下
	NotAMap,          // 这件道具不是秘藏神启，或找不到它指的落叶之地
	NotYourMap,       // 图不在这个人所属文明的城里
	NotOnSite,        // 人没站在那一处上
	AlreadyExploring,

	Num
};

XWCORE_API const TCHAR* GetExploreResultId(EExploreResult Result);
XWCORE_API const TCHAR* GetExploreResultName(EExploreResult Result);

/** 派一队去探一处探索点的结果 */
enum class EExploreSiteResult : uint8
{
	Ok = 0,
	NoSite,           // 这一格没有探索点
	Unknown,          // 本国还没发现它
	Done,             // 探完了
	Busy,             // 已经有一队在探
	NoPeople,         // 没人，或超过一队的人数
	InvalidPerson,    // 有人不在地图上、倒下了、不存在或在办别的差事
	NotSameCivilization,
	Unreachable,      // 去不了（海渊）

	Num
};

XWCORE_API const TCHAR* GetExploreSiteResultId(EExploreSiteResult Result);
XWCORE_API const TCHAR* GetExploreSiteResultName(EExploreSiteResult Result);

namespace XWExploration
{
	XWCORE_API const FExplorationParams& GetParams();

	// --- 探索点 ---

	XWCORE_API const FExploreSite* FindSite(const FXWWorld& World, int32 Id);
	XWCORE_API const FExploreSite* FindSiteAt(const FXWWorld& World, int32 Tile);
	/** 神迹那一处（按神迹表 Id） */
	XWCORE_API const FExploreSite* FindWonderSite(const FXWWorld& World, FName Landmark);
	XWCORE_API bool IsKnownBy(const FExploreSite& Site, FCivilizationHandle Civ);
	/** 这个人站在这一处上或挨着（神迹算它的每一格） */
	XWCORE_API bool IsAt(const FXWWorld& World, const FExploreSite& Site, int32 Tile);
	/** 显示名：神迹名 / 种类名 + 模板名 */
	XWCORE_API FString Describe(const FXWWorld& World, const FExploreSite& Site);

	/**
	 * 放一处探索点（开局放神迹；场景、开发命令也用）。Template 空 = 按种类挑第一个模板；
	 * Difficulty ≤ 0 = 用模板的难度。DiscoveredBy 设了就当场让这个文明发现。返回 Id
	 */
	XWCORE_API int32 AddSite(FXWWorld& World, EExploreSiteKind Kind, int32 Tile, FName Template = NAME_None, int32 Difficulty = 0,
		FCivilizationHandle DiscoveredBy = FCivilizationHandle());
	/** 让一个文明发现这一处（发「发现探索点」事件）；已经发现过返回 false */
	XWCORE_API bool Reveal(FXWWorld& World, int32 SiteId, FCivilizationHandle Civ);

	/** 派一队去探（不改世界）：Leader 带队，Members 同伴（同一文明，最多 MaxTeam − 1 人） */
	XWCORE_API EExploreSiteResult CanStart(const FXWWorld& World, int32 SiteId, FPersonHandle Leader, const TArray<FPersonHandle>& Members);
	/**
	 * 派出去：开一桩「探索」差事（期限 `Deadline` 年），全队朝那里走；走到了就和守卫打（2.0 落地 B2-6）。
	 * Issuer = 下令的人（王的敕令写王；个人指令写他自己）。返回差事 Id，失败 INDEX_NONE
	 */
	XWCORE_API int32 Start(FXWWorld& World, int32 SiteId, FPersonHandle Leader, const TArray<FPersonHandle>& Members, FNetNode Issuer);
	/** 敕令派的差事接到这一处（敕令表 `Explore` 一行开的差事：TargetTile 指探索点） */
	XWCORE_API void BindErrand(FXWWorld& World, int32 ErrandId);
	/** 撤回：守卫留着（带着伤），羁绊照结 */
	XWCORE_API bool Withdraw(FXWWorld& World, int32 SiteId);

	/**
	 * 估这一队打不打得过这一处的守卫（规则兜底「估得过才去」、面板用）：
	 * 全队的神性 ÷（全队的神性 + 守卫的血），神性 = 兵力 = 血；一位天使带三位主教约等于一位堕天使，约 50%
	 */
	XWCORE_API float EstimateChance(const FXWWorld& World, int32 SiteId, const TArray<FPersonHandle>& Team);
	/** 这一处的守卫还有多少血（没刷出来按模板守卫的满血算） */
	XWCORE_API float GetGuardianBlood(const FXWWorld& World, const FExploreSite& Site);
	/** 守卫还剩几成血（0 ~ 1；还没刷出来算 1）：伤势条、「完好 / 负伤」（C3 第 20 步，只读） */
	XWCORE_API float GetGuardianHealth(const FXWWorld& World, const FExploreSite& Site);
	/** 这一处是不是树根下亚当的囚笼 */
	XWCORE_API bool IsAdamPrison(const FExploreSite& Site);
	/** 宝图在这一国的落叶之地（宝图在本国的城库或本国人身上；落下的先后） */
	XWCORE_API void GetLeavesOf(const FXWWorld& World, FCivilizationHandle Civ, TArray<const FLeafSite*>& Out);
	/** 这一格在落叶的第几圈（0 = 离树最近；`LeafRings.csv` 的行序） */
	XWCORE_API int32 GetLeafRing(const FXWWorld& World, int32 Tile);
	/** 这个人去探这一处的两步把握（找入口看智力、挖看这一种的四维；同结算的式子，只是估计，掷骰照旧） */
	XWCORE_API void EstimateLeafChances(const FXWWorld& World, FPersonHandle Person, const FLeafSite& Site, float& OutFind, float& OutDig);

	/** 这个人是不是哪一处探索点的守卫（守卫不走动，只打射程内的人） */
	XWCORE_API bool IsGuardian(const FXWWorld& World, FPersonHandle Person);
	/** 这一队里有没有不肯同队的两人（互相仇恨 ≥ FeudLine 或是情敌）：有就返回差遣要加的危险度 */
	XWCORE_API float GetFeudDanger(const FXWWorld& World, FPersonHandle Leader, const TArray<FPersonHandle>& Members);

	// --- 落叶之地（照原来挖宝的规则） ---

	/** 秘藏神启的道具 Id */
	XWCORE_API FName GetMapDefId();
	/** 区域项目「凝固理性」的结果 Id（L9c 信徒过半） */
	XWCORE_API FName GetLeafCallResultId();
	/**
	 * 招叶（2.0 落地 B6-12，世界构造第十节第 5 条）：司祭以上主持（B10-5 用户 11-11 定放宽），树在本国领土落 `CondensePieces` 处（点了禁 3 再多 `LeafCallBonusSites` 处、
	 * 挖出的品级高 `LeafCallBonusTier` 档），按离树几格的圈权重挑格（同每年落叶，B2）；这座城的「招叶多一件」`CondensePieces`（隐修院）记在那几处上；
	 * 每处直接给一张宝图（进本国首都库）。理性照旧在挖出来时从犹格池扣。返回落了几处
	 */
	XWCORE_API int32 CallLeaves(FXWWorld& World, FCityHandle City, FPersonHandle Host);

	/** 迷了路的人：回合开头（移动力恢复之后）清零移动力，名单清空（2.0 落地 B6-11） */
	XWCORE_API void HoldLost(FXWWorld& World);
	/** 判定成功率 = (属性 − 8 − 门槛) ÷ 10，夹在 10%~95% */
	XWCORE_API float GetCheckChance(float Attribute);
	XWCORE_API const FFallenLeafKindDef* FindLeafKind(FName Id);
	/** 这一格落下的是哪一种（看地形；对不上返回 None） */
	XWCORE_API FName GetLeafKindAt(const FXWWorld& World, int32 Tile);
	/** 给这座城出一卷秘藏神启：城 `SearchRadius` 格内还没人有图的落叶之地挑最近的一处；没有就在那里落一处新的 */
	XWCORE_API FItemHandle CreateMap(FXWWorld& World, FCityHandle City);
	/** 在指定格放一处落叶之地并出图（场景与命令用）；Kind 空 = 看地形。返回图 */
	XWCORE_API FItemHandle CreateMapAt(FXWWorld& World, FCityHandle City, int32 Tile, FName Kind = NAME_None, int32 Difficulty = 0);
	/**
	 * 神话叶子的保底（数值统一调，用户 11-13 定）：在被挑中的天使住的城 `MythicGift.Radius` 格内本国领土上投一处难度 `MythicGift.Difficulty` 的落叶之地，
	 * 宝图进本国首都库；挖到开出他容纳要的神话叶子（晋升表天使那一行的件数与品级、种类不同、主属性对本途径）。没挖成照常没了。投成了返回 true
	 */
	XWCORE_API bool PlaceMythicGift(FXWWorld& World, FPersonHandle Angel, FName Pathway);
	/** 地图上还有为这条途径投的、没挖完的那一处（古神挑的天使会换人，按途径认） */
	XWCORE_API bool HasMythicGift(const FXWWorld& World, FName Pathway);
	/** 这座城能落叶之地的格（城 `SearchRadius` 格内、走得到、对得上一种） */
	XWCORE_API void GetCandidateTiles(const FXWWorld& World, FCityHandle City, TArray<int32>& Out);
	XWCORE_API const FLeafSite* FindLeafOfMap(const FXWWorld& World, FItemHandle Map);
	XWCORE_API EExploreResult CanStartLeaf(const FXWWorld& World, FPersonHandle Person, FItemHandle Map);
	XWCORE_API EExploreResult StartLeaf(FXWWorld& World, FPersonHandle Person, FItemHandle Map);
	/**
	 * 理性之树落一批落叶之地（2.0 落地 B2-5）：`LeafPerYear` 处，按离树几格的圈权重（`LeafRings.csv`）挑格、难度照圈；
	 * 每回合里到了新的一年（从 `LeafFirstYear` 起）自己调一次；场景、开发命令可以直接调。返回落了几处
	 */
	XWCORE_API int32 DropLeaves(FXWWorld& World);
	/** 落在这一格的落叶之地难度几（离树几格落在 `LeafRings.csv` 哪一圈） */
	XWCORE_API int32 GetLeafDifficultyAt(const FXWWorld& World, int32 Tile);
	/** 掷品级：落叶之地的类型与难度；Fraction 是 0 ~ 1 的一掷 */
	XWCORE_API EAppeasementTier PickLeafTier(const FXWWorld& World, int32 Tile, FName Kind, int32 Difficulty, float Fraction);

	/** 每回合（各文明结算那一段）：开局放探索点、走近发现、藏宝之梦、落叶之地探查与再落、各队的章节 */
	XWCORE_API void TickTurn(FXWWorld& World);

	/** 隐藏带子里一片空的战场（神迹没占着、上面没人）的中心；没有 INDEX_NONE（神战也用，2.0 落地 B9-5） */
	XWCORE_API int32 PickFreeArena(const FXWWorld& World);
	/** 这一格在以 Arena 为中心的那片战场里 */
	XWCORE_API bool IsInArena(const FXWWorld& World, int32 Arena, int32 Tile);
	/** 把一个人搬进那片战场（离中心 MinRadius 格起，站得下的第一格；神迹战 2，神战 1 = 贴着神现身的单位） */
	XWCORE_API bool PlaceInArena(FXWWorld& World, FPersonHandle Person, int32 Arena, int32 MinRadius = 2);
	/** 新的一座天然神迹（神战打死外神坠落的，2.0 落地 B9-5b）补一处探索点；返回探索点 Id，没有模板 INDEX_NONE */
	XWCORE_API int32 AddWonderSite(FXWWorld& World, FName Landmark, int32 Tile);
	/** 把一个人从带子里放回大地图 Anchor 附近（Radius 以内站不下再往外 4 格） */
	XWCORE_API bool ReturnFromArena(FXWWorld& World, FPersonHandle Person, int32 Anchor, int32 Radius);
}
