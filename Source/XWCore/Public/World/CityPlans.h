// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Entity/EntityHandles.h"
#include "Core/XWArchive.h"

class FXWWorld;

/**
 * ============================================================================
 * 建城规划（系统卡 LAND.Production「建城规划」）
 * ============================================================================
 *
 * | 项 | 规则 |
 * | --- | --- |
 * | 是什么 | 王给一座分城定的一串要建的东西（区域连同格、建筑、构筑神迹），排好先后；记在这里（城的经营安排，不进关系网络） |
 * | 城主怎么用 | 排产时先排规划里第一项能建的（区域格被占、没解锁的跳过看下一项）；规划排空或都建不了才自己挑（`XWRules` 的城主树） |
 * | 照不照办 | 按城主的意愿（听令那一套，含集权项）：照做档照规划；讨价还价档这一年拨过款才照；推脱、抗旨档自己挑 |
 * | 营建献策 | 新城建成、规划排空时，城主递一本「营建献策」：规则兜底按他的估分排出来的一份（`Suggest`），准了就是这座城的规划 |
 * | 敕令 | 「营建」往规划里插一项排到最前；「采纳规划」用献策那一份 |
 */

/** 规划里一项是什么 */
enum class ECityPlanKind : uint8
{
	District = 0,   // 新楼：一条线的第一级，写格（枚举名沿用 District；Id 是楼）
	Building,       // 升到这一栋（原地升级，不写格）
	Wonder,
	Improvement,    // 改良：写格；Id 是改良表 Id（加在末尾，存档按 uint8 存，旧档不错位）
	Num
};

XWCORE_API const TCHAR* GetCityPlanKindId(ECityPlanKind Kind);

struct FCityPlanItem
{
	ECityPlanKind Kind = ECityPlanKind::Building;
	FName Id;
	/** 区域、神迹的格（建筑不用） */
	int32 Tile = INDEX_NONE;

	bool operator==(const FCityPlanItem& O) const { return Kind == O.Kind && Id == O.Id && Tile == O.Tile; }

	friend FArchive& operator<<(FArchive& Ar, FCityPlanItem& I)
	{
		uint8 K = static_cast<uint8>(I.Kind);
		Ar << K << I.Id << I.Tile;
		I.Kind = static_cast<ECityPlanKind>(K);
		return Ar;
	}
};

struct FCityPlan
{
	TArray<FCityPlanItem> Items;

	friend FArchive& operator<<(FArchive& Ar, FCityPlan& P) { Ar << P.Items; return Ar; }
};

/** 全世界的建城规划（存档一段） */
struct FWorldCityPlans
{
	TMap<FCityHandle, FCityPlan> Cities;
	/** 城主最近一本营建献策里的那一份（准了就换上） */
	TMap<FCityHandle, FCityPlan> Proposed;

	friend FArchive& operator<<(FArchive& Ar, FWorldCityPlans& P)
	{
		XWArchive::SerializeSorted(Ar, P.Cities);
		XWArchive::SerializeSorted(Ar, P.Proposed);
		return Ar;
	}
};

namespace XWCityPlans
{
	/** 这座城的规划（没有 = nullptr） */
	XWCORE_API const FCityPlan* Find(const FXWWorld& World, FCityHandle City);
	XWCORE_API const FCityPlan* FindProposed(const FXWWorld& World, FCityHandle City);

	/** 往规划里插一项（Index 0 = 排到最前；已有同一项就挪过去） */
	XWCORE_API void Insert(FXWWorld& World, FCityHandle City, const FCityPlanItem& Item, int32 Index = 0);
	XWCORE_API void Set(FXWWorld& World, FCityHandle City, const FCityPlan& Plan);
	XWCORE_API void Clear(FXWWorld& World, FCityHandle City);
	XWCORE_API void SetProposed(FXWWorld& World, FCityHandle City, const FCityPlan& Plan);
	/** 准了献策：献策那一份换成规划 */
	XWCORE_API bool AdoptProposed(FXWWorld& World, FCityHandle City);

	/** 这一项在这座城建好了没有 */
	XWCORE_API bool IsDone(const FXWWorld& World, FCityHandle City, const FCityPlanItem& Item);
	/** 这一项的 Id 在表里有没有（敕令「营建」查） */
	XWCORE_API bool IsKnown(const FCityPlanItem& Item);
	/** 给人看：只写名字（「学院」），不写格号 */
	XWCORE_API FString Describe(const FCityPlanItem& Item);

	/**
	 * 献策怎么排：规则兜底按城主的估分排（`XWRules` 登记，规划这一层不往上调）；没登记 = 空
	 */
	using FPlanSuggester = void (*)(const FXWWorld& World, FCityHandle City, TArray<FCityPlanItem>& Out);
	XWCORE_API void SetSuggester(FPlanSuggester Suggester);
	XWCORE_API void Suggest(const FXWWorld& World, FCityHandle City, TArray<FCityPlanItem>& Out);

	/** 回合结束：建好了的从规划里拿掉；拿空了发「规划排空」（营建献策听它） */
	XWCORE_API void TickTurn(FXWWorld& World);
}
