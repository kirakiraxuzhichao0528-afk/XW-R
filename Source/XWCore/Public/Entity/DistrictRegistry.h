// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Entity/BuildingTypes.h"
#include "Entity/DistrictTypes.h"
#include "Entity/SpecialistTypes.h"
#include "Entity/XWHandle.h"

class FCityRegistry;
class FXWWorld;
class FEntityRegistry;
class FHexGrid;
class FWorldMap;

/**
 * ============================================================================
 * FDistrictRegistry —— 区域的所有权与放置规则
 * ============================================================================
 *
 * 【它守两条双向关系】
 *
 *       地块  ↔  区域      一格最多一个区域
 *       城市  ↔  区域      一个区域属于且只属于一座城
 *
 *   与 FCityRegistry 同一个模式：**关系由注册表统一维护，
 *   任何一边都不许自己改**。M2 的经验是这类双向关系一旦让调用方各改一半，
 *   迟早出现"地块认为自己有区域、区域认为自己在别处"这种查不出来的错位。
 *
 * 【⭐ 放置检查拆成两截】
 *
 *       CanPlaceDistrict()   完整检查，返回**具体原因**
 *       PlaceDistrict()      执行，内部再查一次
 *
 *   返回具体原因是为了 UI ——「不能建」和「不能建，因为这一格不临河」
 *   对玩家是完全不同的两句话。这与 M2.1 把建城拆成
 *   IsValidCitySite / GatherFoundersAt 是同一个道理。
 * ============================================================================
 */
class XWCORE_API FDistrictRegistry
{
public:
	void Reset();

	FDistrict* Find(FDistrictHandle Handle);
	const FDistrict* Find(FDistrictHandle Handle) const;

	void GetAllDistricts(TArray<FDistrictHandle>& OutHandles) const
	{
		Districts.GetAllHandles(OutHandles);
	}

	/** 这座城的所有区域（不含隐式的城市中心） */
	void GetDistrictsOf(FCityHandle City, TArray<FDistrictHandle>& OutHandles) const;

	/** 这一格上的区域。无效句柄表示没有 */
	FDistrictHandle GetDistrictAt(int32 TileIndex) const;

	bool HasDistrictAt(int32 TileIndex) const { return GetDistrictAt(TileIndex).IsSet(); }

	// --- 放置 -----------------------------------------------------------

	/**
	 * 能不能在这一格建这种区域。
	 * @return 具体原因 —— UI 要能告诉玩家为什么不行
	 */
	EDistrictPlacementResult CanPlaceDistrict(FCityHandle City, int32 TileIndex,
		EDistrictType Type, EBuildTrack Track,
		const FCityRegistry& Cities, const FWorldMap& Map, const FHexGrid& Grid,
		const FDistrictParams& Params) const;

	/**
	 * 建一个区域。会重新做一次完整检查。
	 * @return 新区域的句柄；条件不满足时无效
	 */
	FDistrictHandle PlaceDistrict(FCityHandle City, int32 TileIndex,
		EDistrictType Type, EBuildTrack Track,
		const FCityRegistry& Cities, const FWorldMap& Map, const FHexGrid& Grid,
		const FDistrictParams& Params);

	/**
	 * ⚠️ 直接塞一个**已经建好**的区域，跳过所有放置检查。
	 *
	 * 只给城市中心用 —— 它是建城时白给的，不受地形/名额/距离约束。
	 * ⚠️ 别拿它绕过 PlaceDistrict 的规则，那些检查是有理由的。
	 */
	FDistrictHandle AddPrebuiltDistrict(FDistrict&& District);

	/** 拆掉一个区域。⚠️ 会一并清掉地块索引 */
	bool RemoveDistrict(FDistrictHandle Handle);

	// --- 名额 -----------------------------------------------------------

	/** 这座城当前有几个**专业区域**（占名额的那些） */
	int32 GetDistrictCount(FCityHandle City) const;

	/** 这个文明有没有某种区域了 —— 政府广场这类「每文明一个」要用 */
	bool HasDistrictOfType(FCivilizationHandle Civilization, EDistrictType Type,
		const FCityRegistry& Cities) const;

	/** ⭐ 这座城有没有这种区域了 —— 文明6 的「每城一个」规则要用 */
	bool HasDistrictTypeInCity(FCityHandle City, EDistrictType Type) const;

	/** 这座城按人口最多能有几个区域 */
	int32 GetDistrictLimit(FCityHandle City, const FCityRegistry& Cities,
		const FDistrictParams& Params) const;

	/** 还能再建几个 */
	int32 GetRemainingDistrictSlots(FCityHandle City, const FCityRegistry& Cities,
		const FDistrictParams& Params) const;


	// --- 建筑 -----------------------------------------------------------

	/**
	 * 能不能在这个区域上建这栋楼。
	 * @return 具体原因 —— 与放置区域同理，UI 要能说清为什么不行
	 */
	EBuildingPlacementResult CanAddBuilding(FDistrictHandle District, FName BuildingId) const;

	/** 建一栋楼。会重新做一次完整检查 */
	bool AddBuilding(FDistrictHandle District, FName BuildingId);

	/** 拆一栋楼。⚠️ 会连带拆掉以它为前置的楼 */
	bool RemoveBuilding(FDistrictHandle District, FName BuildingId);

	// --- 汇总（这些都要遍历建筑，所以收在注册表里） ---------------------

	/** 这座城所有建筑提供的产出之和。⚠️ **只算本城的楼** */
	FYields GetCityBuildingYields(FCityHandle City) const;

	/**
	 * ⭐⭐ **别的城**投射到这座城的产出（BD-1-3）。
	 *
	 * ⚠️⚠️ 与 `GetCityBuildingYields` **是两件事，不要合并**：
	 *    那一个只看本城的楼，这一个要扫全图找覆盖得到这里的楼。
	 *
	 * 【⭐ 规则】
	 *   · 测距两端 = **源建筑所在的区域格** → **本城的市中心格**
	 *   · ⚠️ **只收同文明的投射**（2026-09-20 用户定）
	 *   · ⚠️ 防叠加：同一种楼**只算最强的一份**
	 *   · ⭐ 源建筑所在的城**自己也在范围内**（距离 0），所以近处的城照样收得到
	 *
	 * ⏳ 性能：`O(全图区域数)` per city per turn。⚠️ 城多了要加空间索引，
	 *    ⭐ 现在只有几座城，先直算（BD-1 阶段全表 `EffectRange = 0`，连循环体都不进）。
	 *
	 * @param OutDivinityCapacity ⭐ 顺带带回范围内投来的神性载量容量
	 */
	FYields GetRangedYieldsFor(FCityHandle City, const FCityRegistry& Cities,
		const FHexGrid& Grid, float* OutDivinityCapacity = nullptr) const;

	/**
	 * ⭐⭐ 这座城有没有某项**能力**（BD-1-2）。
	 *
	 * ⚠️⚠️ **BD-1 阶段恒返回 false** —— 没有一栋楼填了 `Abilities`。
	 *    ⭐ 这是预期行为，第一个真消费者在 BD-4-3（🔗 H-49 的征兵尾巴）。
	 */
	bool CityHasAbility(FCityHandle City, EBuildingAbility Ability) const;

	/**
	 * ⭐⭐ 这座城**所有专家**的产出（M6.3-2a）。
	 *
	 * ⚠️⚠️ 这是**补债**：专家岗从 M3.3 就在，但产出结算里**一次都没出现过** ——
	 *    ⭐ 上岗在此之前是纯亏，占着一个人什么都不给，而且**不报错**。
	 *
	 * ⭐ 每个专家给「所在区域的文明6 专家产出」+「本作独有的额外信仰」。
	 * ⚠️ 失效的区域不产出 —— 与建筑同一条规矩。
	 */
	FYields GetCitySpecialistYields(FCityHandle City,
		const FSpecialistParams& Params) const;

	/** ⭐ 这座城一共有几个专家在岗 —— 给面板与长跑观测用 */
	int32 GetCitySpecialistCount(FCityHandle City) const;

	/** 这座城所有建筑提供的住房之和 */
	float GetCityBuildingHousing(FCityHandle City) const;

	/**
	 * ⭐ 这座城所有**区域**提供的住房之和（2026-09-11 补）。
	 * ⚠️ 目前只有邻里给，而且按它脚下那块地的魅力给 —— 所以要地图。
	 */
	float GetCityDistrictHousing(FCityHandle City, const FWorldMap& Map) const;

	/** ⭐ 这座城的神性仓储总容量（回廊自带 + 仓库建筑） */
	float GetCityDivinityStorage(FCityHandle City) const;

	/**
	 * ⭐ 这座城的神性载量**容量** —— 主要来自安抚物。
	 * 「有安抚物才可以开始建造神迹建筑」（2026-08-31 用户定）。
	 */
	/**
	 * ⚠️ @param Items ⭐ 全局道具表（M7.6）—— 没有就传 nullptr。
	 *
	 *   ⚠️ 载量的**主来源**是放进宫殿格子的安抚物，⭐ 而安抚物 M7.6 起
	 *      归道具系统管 —— ⚠️ 不传它，算出来的只有建筑那一份。
	 *   ⭐ 与 `AuditConservation` 同一个惯例：可选指针，⚠️ 生产代码一律要传。
	 */
	float GetCityDivinityCapacity(FCityHandle City, const FCityRegistry& Cities,
		const FXWWorld* World = nullptr) const;

	/**
	 * ⭐ 这座城的神性载量**占用** —— ⚠️ 只算**还在运转**的设施（2026-09-11）。
	 *
	 * ⚠️⚠️ 与下面那个函数**不是一回事**，别互相替用：
	 *    ⭐ 这一个回答「安抚物撑不撑得住」，停摆的设施不占位置。
	 */
	float GetCityDivinityLoad(FCityHandle City) const;

	/**
	 * ⭐⭐ 这座城的设施**持有**的神性 —— 给神性守恒审计用（M6.7）。
	 *
	 * ⚠️⚠️ **失效的设施照样持有** —— 建它时扣的那一笔神性还在楼里，
	 *    ⭐ 停摆不会让它蒸发。少算这一份，审计会报"凭空消失"。
	 */
	float GetCityDivinityHeld(FCityHandle City) const;

	/**
	 * ⭐ 这座城一共有几个**安抚物格子**（目前只有宫殿提供）。
	 * 只有占着格子的安抚物才提供神性载量。
	 */
	int32 GetCityAppeasementSlots(FCityHandle City) const;

	/** ⭐ 这座城每回合的金币维护费（L3-2） */
	float GetCityGoldMaintenance(FCityHandle City) const;

	// --- 专家岗 ---------------------------------------------------------

	/** 这个区域一共有几个专家槽位（由建筑提供） */
	int32 GetSpecialistSlots(FDistrictHandle District) const;

	/** 还空着几个 */
	int32 GetFreeSpecialistSlots(FDistrictHandle District) const;

	/**
	 * 把一个市民派进区域当专家。
	 *
	 * ⚠️ 调用方要保证这人是这座城的市民 —— 注册表不认识市民名册。
	 * ⭐ 只有**特色区域**（Pathway 非空）会给他挂上培养途径；
	 *    其他区域的专家只产出，不碰履历。
	 */
	bool AssignSpecialist(FDistrictHandle District, FPersonHandle Person,
		FEntityRegistry& Entities);

	/** 把专家撤出来 */
	bool RemoveSpecialist(FDistrictHandle District, FPersonHandle Person,
		FEntityRegistry& Entities);

	/** 这个人在哪个区域当专家。无效句柄 = 不是专家 */
	FDistrictHandle GetSpecialistDistrict(FPersonHandle Person) const;
	// --- 相邻加成 -------------------------------------------------------

	/**
	 * ⭐ 取一个区域的相邻加成 —— **走缓存**。
	 *
	 * 缓存脏了才重算。这是整个区域系统里唯一的热点：
	 * 每回合每座城的每个区域都要用到它，AI 那边还会放大几十倍。
	 */
	const FYields& GetAdjacency(FDistrictHandle Handle,
		const FWorldMap& Map, const FHexGrid& Grid);

	/** 这座城所有区域的相邻加成之和 */
	FYields GetCityAdjacencyTotal(FCityHandle City,
		const FWorldMap& Map, const FHexGrid& Grid);

	// --- 相邻加成缓存 ---------------------------------------------------

	/**
	 * 把某一格附近所有区域的相邻加成缓存标脏。
	 *
	 * ⭐ 这是**局部失效**的入口：地块一变，只有可能受它影响的区域才需要重算，
	 *    而不是全图刷一遍。见 M3.2。
	 */
	void InvalidateAdjacencyNear(int32 TileIndex, const FHexGrid& Grid, int32 Radius = 1);

	/** 把所有区域的缓存标脏（读档、大规模地形改动后用） */
	void InvalidateAllAdjacency();

	friend FArchive& operator<<(FArchive& Ar, FDistrictRegistry& Registry);

private:
	TXWRegistry<FDistrict, FXWDistrictTag> Districts;

	/**
	 * 地块 → 区域。
	 * ⚠️ 派生索引，可从 Districts 重建；存档只存 Districts，读档后 Rebuild。
	 *    与 FMapOccupancy 同理 —— 存两份可能不一致的数据是自找麻烦。
	 */
	TMap<int32, FDistrictHandle> TileToDistrict;

	/** 从 Districts 重建 TileToDistrict */
	void RebuildTileIndex();
};
