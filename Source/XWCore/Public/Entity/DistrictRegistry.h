// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Entity/BuildingTypes.h"
#include "Entity/DistrictTypes.h"
#include "Entity/XWHandle.h"

class FCityRegistry;
class FXWWorld;
class FEntityRegistry;
class FHexGrid;
class FWorldMap;

/** 为什么不能进这栋楼工作 */
enum class EAssignSpecialistResult : uint8
{
	Ok = 0,
	NoDistrict,    // 没有这一格楼 / 没有这个人
	NoSlot,        // 工作位满了
	AlreadyHere,   // 已经在这里工作
};

/**
 * ============================================================================
 * FDistrictRegistry —— 楼格的所有权（2.0 落地 B5：一格一栋、原地升级）
 * ============================================================================
 *
 * 它守两条双向关系：地块 ↔ 楼格（一格最多一栋）、城市 ↔ 楼格（一栋属于且只属于一座城）。
 * 关系由注册表统一维护，任何一边都不许自己改。
 *
 * 这里只管「哪格是哪栋、谁在里面工作」和不看世界就能判的条件（领土、距离、空格、神迹、同线）；
 * 地形、位置条件、首都与封地、人数这些要看世界的，在 `World/BuildingTiles`（`XWBuildingTiles::CanBuild`）。
 * 王座不记在这里：它是首都本身（`XWBuildingTiles::CityHasBuilding` 认 Palace = 首都）。
 * ============================================================================
 */
class XWCORE_API FDistrictRegistry
{
public:
	void Reset();

	FDistrict* Find(FDistrictHandle Handle);
	const FDistrict* Find(FDistrictHandle Handle) const;

	/** 全部楼格（按注册表槽位，可复现） */
	void GetAllDistricts(TArray<FDistrictHandle>& OutHandles) const
	{
		Districts.GetAllHandles(OutHandles);
	}

	/** 一座城的全部楼格（按注册表槽位） */
	void GetDistrictsOf(FCityHandle City, TArray<FDistrictHandle>& OutHandles) const;

	/** 这一格的楼（没有返回空句柄） */
	FDistrictHandle GetDistrictAt(int32 TileIndex) const;
	bool HasDistrictAt(int32 TileIndex) const { return GetDistrictAt(TileIndex).IsSet(); }

	/** 这座城这条线在哪一格（没有返回空句柄） */
	FDistrictHandle FindLine(FCityHandle City, FName Line) const;

	/** 这座城有没有到这一栋（同线、级不低于它；王座另认，见 `XWBuildingTiles::CityHasBuilding`） */
	bool CityHasBuilding(FCityHandle City, FName BuildingId) const;

	/**
	 * 不看世界就能判的条件：城、格有效，本城领土、离城心不远、不是城心、空格、不是构筑神迹、这座城还没有这条线。
	 * 只判新建（第一级）；升级在 `XWBuildingTiles::CanBuild`。
	 */
	EDistrictPlacementResult CanPlaceDistrict(FCityHandle City, int32 TileIndex, FName BuildingId,
		const FCityRegistry& Cities, const FWorldMap& Map, const FHexGrid& Grid,
		const FDistrictParams& Params) const;

	/** 新建一格楼（内部再查一次 `CanPlaceDistrict`） */
	FDistrictHandle PlaceDistrict(FCityHandle City, int32 TileIndex, FName BuildingId,
		const FCityRegistry& Cities, const FWorldMap& Map, const FHexGrid& Grid,
		const FDistrictParams& Params);

	/** 不查条件直接放（读档、场景、开发命令）；这一格已有楼返回空句柄 */
	FDistrictHandle AddPrebuiltDistrict(FDistrict&& District);

	/** 拆掉一格楼（连同在里面工作的人） */
	bool RemoveDistrict(FDistrictHandle Handle);

	/** 万门归一（2.0 落地 B9-6b）：Moves 里的格两两对调；城在 Moved 里的楼照映射换格，城没跟着走的、或城走了楼留在原地的拆掉；格索引重建 */
	void SwapTiles(const TMap<int32, int32>& Moves, const TSet<FCityHandle>& Moved);

	/** 原地升到下一级；到顶了返回 false。工作位变少时撤下超编的人 */
	bool Upgrade(FDistrictHandle Handle);

	/** 降一级（灾害毁楼，2.0 落地 B8b：一级的拆掉）；超出工作位的人出来。返回降了没有 */
	bool Downgrade(FDistrictHandle Handle);

	/** 城里有没有带这个标签的楼（每格按现在这一级） */
	bool CityHasBuildingTag(FCityHandle City, FName Tag) const;

	/** 城里全部楼的维护费 */
	float GetCityGoldMaintenance(FCityHandle City) const;

	/** 这格楼的工作位：楼表 `WorkerSlots` + 效果给的额外工作位（`PostSlots.<线>`，见 `SetExtraSlots`），不小于 0 */
	int32 GetSpecialistSlots(FDistrictHandle District) const;
	int32 GetFreeSpecialistSlots(FDistrictHandle District) const;

	/** 让一个人进这格楼工作（从别处撤下来） */
	bool AssignSpecialist(FDistrictHandle District, FPersonHandle Person, FEntityRegistry& Entities) { return AssignSpecialist(District, Person); }
	bool AssignSpecialist(FDistrictHandle District, FPersonHandle Person);
	EAssignSpecialistResult CanAssignSpecialist(FDistrictHandle District, FPersonHandle Person) const;
	bool RemoveSpecialist(FDistrictHandle District, FPersonHandle Person, FEntityRegistry& Entities);

	/** 这个人在哪格楼里工作（不在楼里返回空句柄） */
	FDistrictHandle GetSpecialistDistrict(FPersonHandle Person) const;

	/**
	 * 效果给的额外工作位（冗余审计第 139 问甲：国策、星按楼线加岗，效果 `PostSlots.<线>`）。
	 * 世界每年派工前与读档后按效果骨架整张换掉（`XWBuildingPosts::RefreshPostSlots`）；换完撤下超编的人。不进存档
	 */
	void SetExtraSlots(TMap<FDistrictHandle, int32>&& Extra);

	friend FArchive& operator<<(FArchive& Ar, FDistrictRegistry& Registry);

private:
	TXWRegistry<FDistrict, FXWDistrictTag> Districts;
	TMap<int32, FDistrictHandle> TileToDistrict;
	TMap<FDistrictHandle, int32> ExtraSlots;   // 派生自效果骨架，不进存档

	void RebuildTileIndex();
};
