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
 * 探索点（神迹 · 海渊 · 异象之地 · 文明与组织 · 寻人）一开始谁都看不见
 *   → 发现：神谕指一处、星「藏宝之梦」揭开离首都最近的两处、本国的人走到 2 格内
 *   → 派一队人（敕令「差遣·探索」或个人指令「探索」，一桩差事），走到那里
 *   → 一章花 2 回合：读到这一章（可怕的章全队恐惧 +），挑一个选择（队长按性格挑 / 关键处递请示 / 主角在队里玩家选）
 *   → 打的选择在旁边刷守卫真打；不打的掷骰：1~10 + 四维平均 ÷ 5 + 线索 − 难度 × 3（照 Stellaris 考古）
 *   → 最后一章突破 = 办成，按差事的评价从探索奖池抽奖；队长可能私吞一件
 * 落叶之地照挖宝原来的规则：秘藏神启出宝图 → 带图的文明派人站满 2 回合 → 四维判定 → 掷品级（种类看地形）
 * ```
 */

/** 探索点的种类（落叶之地另算，见 `FLeafSite`） */
enum class EExploreSiteKind : uint8
{
	Wonder = 0,   // 神迹：神陨落的地方，给 A 级构筑术式
	Abyss,        // 海渊：亚当被囚禁的海底（第一版只到「海底的回声」）
	Vision,       // 异象之地：有神在低语，给神性、被神注视，最危险
	Intel,        // 文明与组织：潜入别国、查一个教派
	Search,       // 寻人

	Num
};

XWCORE_API const TCHAR* GetExploreSiteKindId(EExploreSiteKind Kind);
XWCORE_API const TCHAR* GetExploreSiteKindName(EExploreSiteKind Kind);

/** 一个文明在一处探索点上的进度（撤回了也留着，下次接着探） */
struct FExploreProgress
{
	/** 过了几章 */
	int32 Chapter = 0;
	/** 这一章攒的线索（每条判定 +1；突破下一章清零） */
	int32 Clues = 0;

	friend FArchive& operator<<(FArchive& Ar, FExploreProgress& P)
	{
		Ar << P.Chapter << P.Clues;
		return Ar;
	}
};

/** 一处探索点（进存档）。同一时间只有一队在探 */
struct FExploreSite
{
	int32 Id = INDEX_NONE;
	EExploreSiteKind Kind = EExploreSiteKind::Wonder;
	/** 用哪一套章节（`ExploreTemplates.csv`） */
	FName Template;
	int32 Tile = INDEX_NONE;
	/** 难度 1 ~ 4：判定扣 难度 × 3，守卫的档 = 难度 */
	int32 Difficulty = 1;
	/** 神迹：哪一座（神迹表 Id） */
	FName Landmark;
	/** 文明与组织、寻人：目标（那国、那个教派、那个人） */
	FNetNode Target;
	/** 异象之地：在这里低语的神 */
	FGodHandle God;
	/** 哪些文明发现了它（发现的先后） */
	TArray<FCivilizationHandle> KnownBy;
	TMap<FCivilizationHandle, FExploreProgress> Progress;
	/** 探完了（神迹：先探完的文明拿走术式，之后关闭） */
	bool bDone = false;
	FCivilizationHandle DoneBy;

	// --- 正在探的那一队 ---
	/** 差事 Id；INDEX_NONE = 没人在探 */
	int32 Errand = INDEX_NONE;
	/** 这一章在这里待了几回合（到 `ChapterTurns` 就挑选择） */
	int32 ChapterTurns = 0;
	/** 这一章的文字读过了（可怕的章已经加过恐惧） */
	bool bChapterRead = false;
	/** 等谁选：请示的奏章 Id / 主角亲自选；等了从哪回合起 */
	int32 Memorial = INDEX_NONE;
	bool bAwaitPlayer = false;
	int32 WaitSince = INDEX_NONE;
	/** 队长挑的（等请示时就是请示里推荐的那一项） */
	FName Suggested;
	/** 打的选择：刷出来的守卫、开打的回合 */
	TArray<FPersonHandle> Guardians;
	int32 FightSince = INDEX_NONE;
	/** 一起打过仗的人（羁绊多 +5） */
	TArray<FPersonHandle> Fought;
	/** 出发时的全队（办成或撤回时结羁绊） */
	TArray<FPersonHandle> Team;

	friend FArchive& operator<<(FArchive& Ar, FExploreSite& S)
	{
		uint8 Kind = (uint8)S.Kind;
		Ar << S.Id << Kind << S.Template << S.Tile << S.Difficulty << S.Landmark << S.Target << S.God << S.KnownBy;
		XWArchive::SerializeSorted(Ar, S.Progress);
		Ar << S.bDone << S.DoneBy << S.Errand << S.ChapterTurns << S.bChapterRead << S.Memorial << S.bAwaitPlayer << S.WaitSince << S.Suggested;
		Ar << S.Guardians << S.FightSince << S.Fought << S.Team;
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
	/** 正在探查的人 */
	FPersonHandle Explorer;
	int32 ExploreTurns = 0;
	/** 沙海迷路：这一次要多站几回合 */
	int32 ExtraTurns = 0;

	friend FArchive& operator<<(FArchive& Ar, FLeafSite& S)
	{
		Ar << S.Tile << S.Kind << S.Difficulty << S.Map << S.Explorer << S.ExploreTurns << S.ExtraTurns;
		return Ar;
	}
};

/** 探完的落叶之地过几年在附近再落一处 */
struct FLeafRegrow
{
	int32 Tile = INDEX_NONE;
	int32 Difficulty = 1;
	int32 Turn = 0;

	friend FArchive& operator<<(FArchive& Ar, FLeafRegrow& R)
	{
		Ar << R.Tile << R.Difficulty << R.Turn;
		return Ar;
	}
};

/** 全世界的探索点与落叶之地（`FXWWorld::Exploration`，进存档） */
struct FWorldExploration
{
	TArray<FExploreSite> Sites;
	TArray<FLeafSite> Leaves;
	TArray<FLeafRegrow> Regrow;
	int32 NextId = 0;
	/** 开局那一批放过了（第一回合放） */
	bool bSeeded = false;
	/** 星「藏宝之梦」已经揭开过两处的文明 */
	TArray<FCivilizationHandle> Dreamed;

	friend FArchive& operator<<(FArchive& Ar, FWorldExploration& W)
	{
		Ar << W.Sites << W.Leaves << W.Regrow << W.NextId << W.bSeeded << W.Dreamed;
		return Ar;
	}
};

/** 探索的数（`Params.csv` 的 Exploration 段；第一版落地 L5d，全部占位，开工后按长跑调） */
struct FExplorationParams
{
	/** 圣地项目「凝固理性」一次交几件安抚物（L9c 货物流通收拢 G11，用户定：更快加凝两件；以后挂到星、政体、教义的加成上） */
	int32 CondensePieces = 2;
	/** 一章在探索点上待几回合 */
	int32 ChapterTurns = 2;
	/** 差事的期限：章数 × 这么多回合 */
	int32 DeadlinePerChapter = 6;
	/** 一队最多几人 */
	int32 MaxTeam = 4;
	/** 骰子几面 */
	int32 DieSides = 10;
	/** 四维平均除以几 */
	float AttributeDivisor = 5.0f;
	/** 每一级难度扣几 */
	float DifficultyStep = 3.0f;
	/** 到这个数拿到一条线索 */
	float ClueLine = 8.0f;
	/** 到这个数突破下一章 */
	float BreakLine = 14.0f;
	/** 没进展时骰子掷到这个数以下出坏事 */
	int32 BadDieMax = 2;
	/** 坏事：每人掉 难度 × 这么多神性（进伤兵池，最少留 1） */
	float BadDivinityPerDifficulty = 10.0f;
	/** 可怕的章：队里每人恐惧 + 可怕程度 × 这么多 */
	float DreadTerror = 10.0f;
	/** 关键处的请示：几回合没批就照队长的 */
	int32 KeyWaitTurns = 6;
	/** 打的选择：守卫刷几只（难度 ÷ 2 向上取整，最少 1）；开打满这么多回合还没赢算输 */
	int32 FightTurnsMax = 6;
	/** 本国的人走到几格内自己看见（神迹、海渊、异象之地） */
	int32 SeeRadius = 2;
	/** 星「藏宝之梦」点亮时揭开离首都最近的几处 */
	int32 DreamReveal = 2;
	/** 地图上放几处：异象之地、落叶之地各 × 地图放大倍数 */
	float VisionPerScale = 3.0f;
	float LeafPerScale = 6.0f;
	/** 异象之地离起始点、城至少几格；两处落叶之地之间至少几格 */
	int32 VisionMinDistance = 7;
	int32 LeafMinSpacing = 4;
	/** 落叶之地探完以后几年在附近（几格内）再落一处 */
	int32 LeafRegrowYears = 5;
	int32 LeafRegrowRadius = 3;
	/** 异象之地办成：神性进国库 难度 × 这么多；队员被那位神注视 + 难度 × 这么多 */
	float VisionDivinityPerDifficulty = 40.0f;
	float VisionGazePerDifficulty = 10.0f;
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
	/** 探查要站满几回合 */
	int32 ExploreTurnsNeeded = 2;
	/** 每高一级难度，判定时属性先扣几 */
	float ThresholdPerDifficulty = 4.0f;
	/** 难度按离最近的城（或起始点）的距离：每这么多格 +1，1 ~ 4 */
	int32 DifficultyPerTiles = 6;
	/** 探查成功开几件安抚物（第二件起换一种：首都库里最少的那种；L9c 信徒过半） */
	int32 AppeasementsPerSite = 2;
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
	/** 没过：这么多几率（百分数）再掉 难度 × `Exploration.BadDivinityPerDifficulty` 神性（进伤兵池，最少留 1；原来染瘟疫，2026-11-08 改，D4-4） */
	float HurtChance = 0.0f;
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

/** 一个选择现在的样子（面板、请示、规则兜底用） */
struct FExploreChoiceView
{
	FName Id;
	FString Text;
	bool bCombat = false;
	/** 满足条件才出现的特殊选项 */
	bool bSpecial = false;
	/** 判定的期望值（不打的选择）：平均掷出多少 */
	float Expected = 0.0f;
};

namespace XWExploration
{
	XWCORE_API const FExplorationParams& GetParams();

	// --- 探索点 ---

	XWCORE_API const FExploreSite* FindSite(const FXWWorld& World, int32 Id);
	XWCORE_API const FExploreSite* FindSiteAt(const FXWWorld& World, int32 Tile);
	/** 神迹那一处（按神迹表 Id） */
	XWCORE_API const FExploreSite* FindWonderSite(const FXWWorld& World, FName Landmark);
	/** 这一处有几章 */
	XWCORE_API int32 GetChapterCount(const FExploreSite& Site);
	XWCORE_API bool IsKnownBy(const FExploreSite& Site, FCivilizationHandle Civ);
	XWCORE_API FExploreProgress GetProgress(const FExploreSite& Site, FCivilizationHandle Civ);
	/** 这个人站在这一处上或挨着（神迹算它的每一格） */
	XWCORE_API bool IsAt(const FXWWorld& World, const FExploreSite& Site, int32 Tile);
	/** 显示名：神迹名 / 种类名 + 模板名 */
	XWCORE_API FString Describe(const FXWWorld& World, const FExploreSite& Site);

	/**
	 * 放一处探索点（神谕、奏章生成文明与组织、寻人用；场景、开发命令也用）。Template 空 = 按种类挑第一个模板；
	 * Difficulty ≤ 0 = 用模板的难度。DiscoveredBy 设了就当场让这个文明发现。返回 Id
	 */
	XWCORE_API int32 AddSite(FXWWorld& World, EExploreSiteKind Kind, int32 Tile, FName Template = NAME_None, int32 Difficulty = 0,
		FNetNode Target = FNetNode(), FCivilizationHandle DiscoveredBy = FCivilizationHandle());
	/** 让一个文明发现这一处（发「发现探索点」事件）；已经发现过返回 false */
	XWCORE_API bool Reveal(FXWWorld& World, int32 SiteId, FCivilizationHandle Civ);

	/** 派一队去探（不改世界）：Leader 带队，Members 同伴（同一文明，最多 MaxTeam − 1 人） */
	XWCORE_API EExploreSiteResult CanStart(const FXWWorld& World, int32 SiteId, FPersonHandle Leader, const TArray<FPersonHandle>& Members);
	/**
	 * 派出去：开一桩「探索」差事（期限 = 剩下的章数 × `DeadlinePerChapter`），全队朝那里走。
	 * Issuer = 下令的人（王的敕令写王；个人指令写他自己）。返回差事 Id，失败 INDEX_NONE
	 */
	XWCORE_API int32 Start(FXWWorld& World, int32 SiteId, FPersonHandle Leader, const TArray<FPersonHandle>& Members, FNetNode Issuer);
	/** 敕令派的差事接到这一处（敕令表 `Explore` 一行开的差事：TargetTile 指探索点） */
	XWCORE_API void BindErrand(FXWWorld& World, int32 ErrandId);
	/** 撤回：进度留着，羁绊照结 */
	XWCORE_API bool Withdraw(FXWWorld& World, int32 SiteId);

	/** 估这一队在这一处这一章掷出线索以上的几率（四维取全部四项的平均；规则兜底、面板用） */
	XWCORE_API float EstimateChance(const FXWWorld& World, int32 SiteId, const TArray<FPersonHandle>& Team);
	/** 这一章能挑的选择（条件不满足的特殊选项不列） */
	XWCORE_API void GetChoices(const FXWWorld& World, const FExploreSite& Site, TArray<FExploreChoiceView>& Out);
	/** 队长按性格挑的那一项 */
	XWCORE_API FName PickByLeader(const FXWWorld& World, const FExploreSite& Site);
	/** 玩家（主角在队里）或朱批定了这一章选哪一项 */
	XWCORE_API bool Choose(FXWWorld& World, int32 SiteId, FName Choice, FString* OutWhy = nullptr);

	/** 这个人是不是哪一处探索点的守卫（守卫不走动，只打射程内的人） */
	XWCORE_API bool IsGuardian(const FXWWorld& World, FPersonHandle Person);
	/** 这一队里有没有不肯同队的两人（互相仇恨 ≥ FeudLine 或是情敌）：有就返回差遣要加的危险度 */
	XWCORE_API float GetFeudDanger(const FXWWorld& World, FPersonHandle Leader, const TArray<FPersonHandle>& Members);

	// --- 落叶之地（照原来挖宝的规则） ---

	/** 秘藏神启的道具 Id */
	XWCORE_API FName GetMapDefId();
	/** 区域项目「凝固理性」的结果 Id（L9c 信徒过半） */
	XWCORE_API FName GetAppeasementResultId();
	/** 凝固理性交一件：品级照 `AppeasementTiers.csv` 第 1 行掷，种类挑首都库里最少的（同样少按表序），凝固的理性从犹格池划，进首都库；首都库放不下返回空（下回合再交） */
	XWCORE_API FItemHandle CondenseAppeasement(FXWWorld& World, FCityHandle City);
	/** 判定成功率 = (属性 − 8 − 门槛) ÷ 10，夹在 10%~95% */
	XWCORE_API float GetCheckChance(float Attribute);
	XWCORE_API const FFallenLeafKindDef* FindLeafKind(FName Id);
	/** 这一格落下的是哪一种（看地形；对不上返回 None） */
	XWCORE_API FName GetLeafKindAt(const FXWWorld& World, int32 Tile);
	/** 给这座城出一卷秘藏神启：城 `SearchRadius` 格内还没人有图的落叶之地挑最近的一处；没有就在那里落一处新的 */
	XWCORE_API FItemHandle CreateMap(FXWWorld& World, FCityHandle City);
	/** 在指定格放一处落叶之地并出图（场景与命令用）；Kind 空 = 看地形。返回图 */
	XWCORE_API FItemHandle CreateMapAt(FXWWorld& World, FCityHandle City, int32 Tile, FName Kind = NAME_None, int32 Difficulty = 0);
	/** 这座城能落叶之地的格（城 `SearchRadius` 格内、走得到、对得上一种） */
	XWCORE_API void GetCandidateTiles(const FXWWorld& World, FCityHandle City, TArray<int32>& Out);
	XWCORE_API const FLeafSite* FindLeafOfMap(const FXWWorld& World, FItemHandle Map);
	XWCORE_API EExploreResult CanStartLeaf(const FXWWorld& World, FPersonHandle Person, FItemHandle Map);
	XWCORE_API EExploreResult StartLeaf(FXWWorld& World, FPersonHandle Person, FItemHandle Map);
	/** 掷品级：落叶之地的类型与难度、所在格及旁边资源的富矿倍率；Fraction 是 0 ~ 1 的一掷 */
	XWCORE_API EAppeasementTier PickLeafTier(const FXWWorld& World, int32 Tile, FName Kind, int32 Difficulty, float Fraction);

	/** 每回合（各文明结算那一段）：开局放探索点、走近发现、藏宝之梦、落叶之地探查与再落、各队的章节 */
	XWCORE_API void TickTurn(FXWWorld& World);
}
