// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Entity/AttributeTypes.h"
#include "Entity/EntityHandles.h"
#include "World/YieldTypes.h"

struct FTile;

class FXWWorld;

/**
 * 效果与加成骨架里「城、文明、格、人」这一层（骨架-效果，2026-10-19 用户定；`C0-14`）。
 *
 * 一条加成 = 来源 → 效果 → 数值 → 条件表（借 Freeciv `effects.ruleset` 的「种类 + 数值 + 条件」）。
 * 效果是一张共用的目录 `ModifierEffects.csv`（借 Unciv：建筑、政体、教体……挂的都是同一种加成）；
 * 来源各自管自己的数据（表里一列 `Effects`，写法见 `ParseEntries`），登记一个提供方交出条目；
 * 读方只问这里：`Get` / `Apply` / `Explain`。
 *
 * 叠加（借 UE GAS 的合并公式与通行做法）：最终值 = (基础值 + 点数之和) × (1 + 百分比之和 / 100) × Π(1 + 独立乘区 / 100)。
 * 战斗里的效果、被动术式、神注视的恩赐仍在 `BattleEffects` / `SkillEffects`，不走这里。
 */

/** 加成作用在哪一类对象上 */
enum class EModifierScope : uint8
{
	Tile = 0,
	City,
	Civ,
	Person,
	World,

	Num
};

/** 同一效果的多条怎么合起来 */
enum class EModifierStack : uint8
{
	Flat = 0,     // 点数：相加
	Percent,      // 百分比：相加后一次乘上
	Multiplier,   // 独立乘区：每条各乘一次（借 Freeciv Output_Bonus_2）
	Flag,         // 开关：有一条数值 > 0 就成立
	Max,          // 取最高：只取数值最大的一条、不累加（多级之间替换的效果；借 Wesnoth 回复取最好，3d-2）

	Num
};

XWCORE_API const TCHAR* GetModifierScopeId(EModifierScope Scope);
XWCORE_API const TCHAR* GetModifierStackId(EModifierStack Stack);

/** 效果目录的一行 */
struct FModifierEffectDef
{
	FName Id;
	EModifierScope Scope = EModifierScope::City;
	EModifierStack Stack = EModifierStack::Flat;
	/** 显示名（文字表 `ModifierEffects.<Id>.Name`） */
	FString Name;
};

/** 读谁的加成 */
struct FModifierTarget
{
	EModifierScope Scope = EModifierScope::World;
	int32 Tile = INDEX_NONE;
	FCityHandle City;
	FCivilizationHandle Civ;
	FPersonHandle Person;

	static FModifierTarget OfTile(int32 Index) { FModifierTarget T; T.Scope = EModifierScope::Tile; T.Tile = Index; return T; }
	static FModifierTarget OfCity(FCityHandle H) { FModifierTarget T; T.Scope = EModifierScope::City; T.City = H; return T; }
	static FModifierTarget OfCiv(FCivilizationHandle H) { FModifierTarget T; T.Scope = EModifierScope::Civ; T.Civ = H; return T; }
	static FModifierTarget OfPerson(FPersonHandle H) { FModifierTarget T; T.Scope = EModifierScope::Person; T.Person = H; return T; }
	static FModifierTarget OfWorld() { return FModifierTarget(); }
};

/** 一条条件（借 Freeciv 的 reqs：种类 + 名字 + 范围 + 是否取反） */
struct FModifierCondition
{
	FName Kind;
	FName Name;
	/** 在谁身上判断（相对读的对象：读城时 City = 这座城、Civ = 它的文明……） */
	EModifierScope Range = EModifierScope::City;
	bool bNegate = false;
};

/** 一条加成 */
struct FModifierEntry
{
	FName Effect;
	float Value = 0.0f;
	TArray<FModifierCondition> Conditions;
	/** 作用到领地（`>Territory`；骨架-领地 5-0，用户定甲）：城的加成，来源所在城属于哪个组织的领地，那片领地的每座城都吃到；条件在吃到的那座城上判断 */
	bool bToTerritory = false;
	/** 作用到全国每城（`>Civ`；第 6 步 6b）：城的加成，交出条目的提供方自己给本国的每座城（骨架只认这个标记） */
	bool bToCivCities = false;
	/** 按任职者的哪一项四维浮动（`~Strength`；5d-1，只有体制表的君主、城主两列能写）：骨架本身不管，交出条目的提供方按任职者乘好 */
	EScalingAttribute ScaleBy = EScalingAttribute::None;
};

/** 提供方交出来的一笔：条目 + 是谁给的 */
struct FModifierHit
{
	FName SourceKind;   // 来源种类（Building、Polity……）
	FName SourceId;
	FString SourceName; // 显示用
	FModifierEntry Entry;
};

/** 提供方被问的是什么（L9c 加成提速）：只要哪个效果（空 = 全部，读 8 种产出时）、要不要显示名（只有 `Explain` 要） */
struct FModifierQuery
{
	FName Effect;
	bool bNames = true;
	bool Wants(FName E) const { return Effect.IsNone() || E == Effect; }
};

/** 合起来的结果 */
struct FModifierSum
{
	float Flat = 0.0f;
	float Percent = 0.0f;
	float Multiplier = 1.0f;
	bool bFlag = false;
	/** 取最高的那一条（`Max` 叠法；没有条目时 0），和点数一起加在基础值上 */
	float Best = 0.0f;
	bool bHasBest = false;

	float Apply(float Base) const { return (Base + Flat + Best) * (1.0f + Percent / 100.0f) * Multiplier; }
};

namespace XWModifiers
{
	XWCORE_API const TArray<FModifierEffectDef>& GetEffects();
	XWCORE_API const FModifierEffectDef* FindEffect(FName Id);

	/**
	 * 解析各系统表里 `Effects` 列的写法（读表时调，写错就报；借 Unciv 的校验）：
	 *   多条用 `;` 隔开；一条 = `效果 数值 [| 条件 …]`；条件 = `[!]种类[:名字][@范围]`，范围省略 = 效果的作用对象；
 *   `| >Territory` = 作用到领地（只给城的效果；5-0）
	 *   `| ~Strength` = 按任职者的这一项四维浮动（只有 bAllowScale 的表能写：体制表的君主、城主两列，5d-1）
	 *   例：`Yield.Food +2 | HasDistrict:HolySite`、`Serenity 1 | Capital ; YieldPct.Gold 10 | !AtWar@Civ`
	 */
	XWCORE_API bool ParseEntries(const FString& Text, TArray<FModifierEntry>& Out, FString& OutError, bool bAllowScale = false);

	/** 某个对象身上某个效果合起来是多少（只算条件全部满足的条目；效果的作用对象要和 Target 一致） */
	XWCORE_API FModifierSum Get(const FXWWorld& World, const FModifierTarget& Target, FName Effect);
	/** 基础值套上加成 */
	XWCORE_API float Apply(const FXWWorld& World, const FModifierTarget& Target, FName Effect, float Base);
	/** `Yield.*` 各项（点数）合起来（3d-3：城市产出里建筑那一份从这里读） */
	XWCORE_API FYields GetYields(const FXWWorld& World, const FModifierTarget& Target);
	/** 每种产出的百分比之和（效果 `YieldPct.<产出>`）：同一目标只收一遍来源；城的产出在加法各项算完以后整体乘 (1 + 这个 / 100) */
	XWCORE_API FYields GetYieldPercents(const FXWWorld& World, const FModifierTarget& Target);
	/** 每一笔从哪来：来源、数值、条件、满没满足（界面提示、开发命令用） */
	XWCORE_API void Explain(const FXWWorld& World, const FModifierTarget& Target, FName Effect, TArray<FString>& OutLines);
	/** 条件都满足、合进这个效果的那几笔（来源与条目，不合并；C3 第 13 步城市面板拆产出来源） */
	XWCORE_API void GetActiveHits(const FXWWorld& World, const FModifierTarget& Target, FName Effect, TArray<FModifierHit>& Out);

	/** 给人看的一串条目：「效果名 +数值（条件）」，用 Sep 连起来（面板用，第 6 步 6e） */
	XWCORE_API FString DescribeEntries(const TArray<FModifierEntry>& Entries, const FString& Sep);
	/** 一条条件此刻成不成立 */
	XWCORE_API bool CheckCondition(const FXWWorld& World, const FModifierTarget& Target, const FModifierCondition& Condition);

	/** 同属一片领地的其他城（不含它自己）；领地模块登记，骨架不回头调它（5-0） */
	using FTerritoryLookup = void (*)(const FXWWorld& World, FCityHandle City, TArray<FCityHandle>& Out);
	XWCORE_API void SetTerritoryLookup(FTerritoryLookup Lookup);

	/** 提供方：交出这个对象身上 `Query` 要的那个效果的条目（空 = 全部；骨架再按条件筛）；先后顺序固定（确定性）。`Query.bNames` 为假时不填显示名 */
	using FProvider = void (*)(const FXWWorld& World, const FModifierTarget& Target, const FModifierQuery& Query, TArray<FModifierHit>& Out);
	XWCORE_API void AddProvider(FProvider Provider);

	/**
	 * 在这个作用域里 `Get` 同一个对象、同一项加成只算一次（性能，L9c：后期每回合十万次级）。只在不改世界的地方开（看局面、挑东西）；
	 * 任何一条令执行完（XWCommand::Issue）就作废，结果和不缓存一样
	 */
	struct XWCORE_API FGetCacheScope
	{
		FGetCacheScope();
		~FGetCacheScope();
		FGetCacheScope(const FGetCacheScope&) = delete;
		FGetCacheScope& operator=(const FGetCacheScope&) = delete;
	private:
		bool bOwner = false;
	};
	XWCORE_API void InvalidateGetCache();

	/** 条件种类：在 Subject（已按范围换好的对象）身上判断；ValidateName 读表时查名字（可空） */
	using FConditionFn = bool (*)(const FXWWorld& World, const FModifierTarget& Subject, FName Name);
	using FConditionNameCheck = bool (*)(FName Name);
	/** 只看这一格就能判断的条件（地形、地貌、临河……；3d-3b）：格产出在假想地图上算时用，不要世界 */
	using FTileConditionFn = bool (*)(const FTile& Tile, FName Name);
	XWCORE_API void AddCondition(FName Kind, FConditionFn Fn, uint8 RangeMask, bool bNeedsName, FConditionNameCheck ValidateName = nullptr, FTileConditionFn TileFn = nullptr);

	// ---- 只看这一格（3d-3b）：改良给自己那一格的产出，在 `FYieldTable::ComputeTileYields` 里读 ----
	// 规则兜底在「它以为的地图」、透镜在「建了改良之后」的假想地图上都要算格产出，那里没有世界，
	// 所以这一路只认 `TileYield.*` 效果、只认登记了「只看这一格」判断的条件（范围是格）。

	/** 条目能不能只看一格来算（读表时校验；不能就说为什么） */
	XWCORE_API bool CheckTileLocal(const TArray<FModifierEntry>& Entries, FString& OutError);
	/** 条目里 `TileYield.*` 各项在这一格上合起来是多少（条件按这一格判断） */
	XWCORE_API FYields SumTileYields(const TArray<FModifierEntry>& Entries, const FTile& Tile);

	/** 重算每个人身上效果骨架给的四维加值缓存（`FPerson::ModifierAttrBonus`，效果 `Attr.*`；5d-1）：每回合开头、换体制、读档后调 */
	XWCORE_API void RefreshAttributeBonuses(FXWWorld& World);
}

/** 在 .cpp 里用：`static FXWModifierProviderRegistrar GProvider(&Provide);` */
struct XWCORE_API FXWModifierProviderRegistrar
{
	explicit FXWModifierProviderRegistrar(XWModifiers::FProvider Provider) { XWModifiers::AddProvider(Provider); }
};

/** 在 .cpp 里用：领地模块登记「同属一片领地的城」的查法（5-0） */
struct XWCORE_API FXWModifierTerritoryRegistrar
{
	explicit FXWModifierTerritoryRegistrar(XWModifiers::FTerritoryLookup Lookup) { XWModifiers::SetTerritoryLookup(Lookup); }
};

/** 在 .cpp 里用：各系统登记自己能判断的条件（驻军、交战……），骨架不回头调它们 */
struct XWCORE_API FXWModifierConditionRegistrar
{
	FXWModifierConditionRegistrar(const TCHAR* Kind, XWModifiers::FConditionFn Fn, uint8 RangeMask, bool bNeedsName, XWModifiers::FConditionNameCheck ValidateName = nullptr, XWModifiers::FTileConditionFn TileFn = nullptr)
	{
		XWModifiers::AddCondition(FName(Kind), Fn, RangeMask, bNeedsName, ValidateName, TileFn);
	}
};

/** 条件能用在哪些范围（位掩码） */
constexpr uint8 ModifierRangeBit(EModifierScope Scope) { return (uint8)(1u << (uint8)Scope); }
