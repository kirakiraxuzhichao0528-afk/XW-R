// Copyright Epic Games, Inc. All Rights Reserved.

#include "World/ProductionQueue.h"

#include "Entity/BuildingTypes.h"
#include "Entity/CityRegistry.h"
#include "Entity/DistrictRegistry.h"
#include "Entity/EntityRegistry.h"
#include "Hex/HexGrid.h"
#include "Progress/CivilizationProgress.h"
#include "Progress/ProgressTree.h"
#include "World/WorldMap.h"

const TCHAR* GetProductionItemTypeName(EProductionItemType Type)
{
	switch (Type)
	{
	case EProductionItemType::District: return TEXT("区域");
	case EProductionItemType::Building: return TEXT("建筑");
	case EProductionItemType::Unit:     return TEXT("单位");
	case EProductionItemType::Project:  return TEXT("工程");
	default:                            return TEXT("未知");
	}
}

const TCHAR* GetPurchaseCurrencyName(EPurchaseCurrency Currency)
{
	switch (Currency)
	{
	case EPurchaseCurrency::Gold:     return TEXT("金币");
	case EPurchaseCurrency::Faith:    return TEXT("信仰");
	case EPurchaseCurrency::Divinity: return TEXT("神性");
	default:                          return TEXT("未知");
	}
}

const TCHAR* GetProductionResultName(EProductionResult Result)
{
	switch (Result)
	{
	case EProductionResult::Ok:                return TEXT("可以");
	case EProductionResult::InvalidCity:       return TEXT("城市无效");
	case EProductionResult::InvalidItem:       return TEXT("条目无效");
	case EProductionResult::ItemNotBuildable:  return TEXT("这一项现在建不了");
	case EProductionResult::AlreadyQueued:     return TEXT("队列里已经有了");
	case EProductionResult::WrongCurrency:     return TEXT("这种货币买不了这种东西");
	case EProductionResult::NotEnoughCurrency: return TEXT("钱不够");
	case EProductionResult::NotUnlocked:       return TEXT("三棵树还没解锁它");
	case EProductionResult::NotImplemented:    return TEXT("这类东西还没实现");
	default:                                   return TEXT("未知原因");
	}
}

FString FProductionItem::Describe() const
{
	switch (Type)
	{
	case EProductionItemType::District:
		return FString::Printf(TEXT("%s%s（格 %d）"),
			GetBuildTrackName(Track), GetDistrictTypeName(DistrictType), TargetTile);

	case EProductionItemType::Building:
	{
		const FBuildingDef* Def = XWBuilding::Find(BuildingId);
		return Def ? Def->DisplayName : BuildingId.ToString();
	}

	default:
		return FString::Printf(TEXT("%s（未实现）"), GetProductionItemTypeName(Type));
	}
}

namespace XWProduction
{

FProductionItem MakeDistrictItem(EDistrictType Type, int32 TargetTile, EBuildTrack Track)
{
	FProductionItem Item;
	Item.Type = EProductionItemType::District;
	Item.DistrictType = Type;
	Item.TargetTile = TargetTile;
	Item.Track = Track;

	// ⚠️⚠️ 占位成本。文明6 的区域成本随时代与已建区域数增长，
	//    我们还没有时代系统（M4），先用固定值。
	Item.ProductionCost = 60.0f;

	// ⭐ 神迹轨额外要信仰 —— 走这条路的代价之一
	if (Track == EBuildTrack::Miracle)
	{
		Item.ProductionCost *= 1.5f;
		Item.FaithCost = 80.0f;
	}

	return Item;
}

FProductionItem MakeBuildingItem(FName BuildingId, FDistrictHandle TargetDistrict)
{
	FProductionItem Item;
	Item.Type = EProductionItemType::Building;
	Item.BuildingId = BuildingId;
	Item.TargetDistrict = TargetDistrict;

	if (const FBuildingDef* Def = XWBuilding::Find(BuildingId))
	{
		Item.Track = Def->Track;
		Item.ProductionCost = Def->ProductionCost;
		Item.FaithCost = Def->FaithCost;
		// ⚠️ 神迹轨的额外成本只有信仰 —— 神性是拿来造人的，不该拿去盖楼
	}

	return Item;
}

/** 两项是不是"同一件事" —— 用来挡重复排队 */
static bool IsSameItem(const FProductionItem& A, const FProductionItem& B)
{
	if (A.Type != B.Type)
	{
		return false;
	}

	switch (A.Type)
	{
	case EProductionItemType::District:
		// ⚠️ 同一格上排两个区域是没意义的，哪怕类型不同 ——
		//    先建的那个会把地占掉，后一个必然作废。
		return A.TargetTile == B.TargetTile;

	case EProductionItemType::Building:
		return A.BuildingId == B.BuildingId && A.TargetDistrict == B.TargetDistrict;

	default:
		return false;
	}
}

EProductionResult CanEnqueue(FCityHandle CityHandle, const FProductionItem& Item,
	const FCityRegistry& Cities, const FDistrictRegistry& Districts,
	const FWorldMap& Map, const FHexGrid& Grid, const FDistrictParams& Params,
	const FEntityRegistry& Entities, const FProgressTreeSet& Trees)
{
	const FCity* City = Cities.Find(CityHandle);
	if (!City)
	{
		return EProductionResult::InvalidCity;
	}

	// --- ⭐⭐ 三棵树解锁了没有（M4.6）---
	//
	// ⚠️⚠️ 这一段是**补漏**：在此之前 EUnlockType::District / Building /
	//      BuildTrack 在整个代码库里**除了取名字之外一次都没被查过**。
	//      三棵树全研出来了，却没有任何东西是"研出来才能建"的 ——
	//      整棵树对建造毫无约束力，神迹轨也从来没被锁上过。
	//
	// ⭐ 同一种病的第三例（前两次：没有金币来源、没有人往队列下单）：
	//    **系统不报错地关着**。所以这三条各自都要有测试盯着。
	{
		const FCivilization* Civ = Entities.FindCivilization(City->Civilization);
		if (!Civ)
		{
			return EProductionResult::InvalidCity;
		}
		const FCivilizationProgress& Progress = Civ->Progress;

		// ⭐ 神迹轨本身要先解锁（神学树的「神迹建造」）
		if (Item.Track == EBuildTrack::Miracle
			&& !XWProgress::IsUnlocked(EUnlockType::BuildTrack, TEXT("Miracle"),
				Progress, Trees))
		{
			return EProductionResult::NotUnlocked;
		}

		if (Item.Type == EProductionItemType::District
			&& !XWProgress::IsUnlocked(EUnlockType::District,
				FName(GetDistrictTypeId(Item.DistrictType)), Progress, Trees))
		{
			return EProductionResult::NotUnlocked;
		}

		if (Item.Type == EProductionItemType::Building
			&& !XWProgress::IsUnlocked(EUnlockType::Building, Item.BuildingId,
				Progress, Trees))
		{
			return EProductionResult::NotUnlocked;
		}
	}

	// ⚠️ 真的去问放置规则 —— 排一个根本建不了的东西没有意义，
	//    而且会在几十回合后才以"完成时作废"的形式暴露出来。
	switch (Item.Type)
	{
	case EProductionItemType::District:
	{
		const EDistrictPlacementResult Placement = Districts.CanPlaceDistrict(
			CityHandle, Item.TargetTile, Item.DistrictType, Item.Track,
			Cities, Map, Grid, Params);
		if (Placement != EDistrictPlacementResult::Ok)
		{
			return EProductionResult::ItemNotBuildable;
		}
		break;
	}

	case EProductionItemType::Building:
	{
		const EBuildingPlacementResult Placement =
			Districts.CanAddBuilding(Item.TargetDistrict, Item.BuildingId);
		if (Placement != EBuildingPlacementResult::Ok)
		{
			return EProductionResult::ItemNotBuildable;
		}
		break;
	}

	default:
		// ⏳ 单位与工程还没实现
		return EProductionResult::NotImplemented;
	}

	for (const FProductionItem& Queued : City->ProductionQueue)
	{
		if (IsSameItem(Queued, Item))
		{
			return EProductionResult::AlreadyQueued;
		}
	}

	return EProductionResult::Ok;
}

EProductionResult Enqueue(FCityHandle CityHandle, const FProductionItem& Item,
	FCityRegistry& Cities, const FDistrictRegistry& Districts,
	const FWorldMap& Map, const FHexGrid& Grid, const FDistrictParams& Params,
	const FEntityRegistry& Entities, const FProgressTreeSet& Trees)
{
	const EProductionResult Result = CanEnqueue(CityHandle, Item, Cities,
		Districts, Map, Grid, Params, Entities, Trees);
	if (Result != EProductionResult::Ok)
	{
		return Result;
	}

	// ⚠️ 单队列 —— 加在末尾，不插队
	Cities.Find(CityHandle)->ProductionQueue.Add(Item);
	return EProductionResult::Ok;
}

/**
 * 把一项真正变成现实。
 * @return 是否成功（目标可能在排队期间失效了）
 */
static bool Realize(FCityHandle CityHandle, const FProductionItem& Item,
	const FCityRegistry& Cities, FDistrictRegistry& Districts,
	const FWorldMap& Map, const FHexGrid& Grid, const FDistrictParams& Params)
{
	switch (Item.Type)
	{
	case EProductionItemType::District:
		return Districts.PlaceDistrict(CityHandle, Item.TargetTile, Item.DistrictType,
			Item.Track, Cities, Map, Grid, Params).IsSet();

	case EProductionItemType::Building:
		return Districts.AddBuilding(Item.TargetDistrict, Item.BuildingId);

	default:
		return false;
	}
}

FProductionTickResult TickProduction(FCityHandle CityHandle, float Production,
	FCityRegistry& Cities, FDistrictRegistry& Districts,
	const FWorldMap& Map, const FHexGrid& Grid, const FDistrictParams& Params,
	float AvailableDivinity)
{
	FProductionTickResult Result;

	FCity* City = Cities.Find(CityHandle);
	if (!City || Production <= 0.0f)
	{
		return Result;
	}

	// ⚠️ 有上限的循环：溢出的生产力会滚到下一项，但一回合造完一整条队列
	//    是不该发生的 —— 真发生了多半是成本表出了问题，不该悄悄跑一万次。
	int32 Guard = 0;
	float Remaining = Production;

	while (Remaining > 0.0f && City->ProductionQueue.Num() > 0 && Guard < 32)
	{
		++Guard;

		// ⭐ 生产力只投给**队首** —— 单队列的含义就在这里
		FProductionItem& Head = City->ProductionQueue[0];

		const float Needed = Head.GetRemaining();
		const float Invested = FMath::Min(Remaining, Needed);
		Head.AccumulatedProduction += Invested;
		Remaining -= Invested;

		// ⭐⭐ M8.3-8：⚠️ 这一回合的锤子投给了谁 —— ⭐ 只记，不解释
		FProductionTickResult::FInvestment Note;
		Note.Id = Head.GetLedgerId();
		Note.Invested = Invested;
		Note.EnqueuedTurn = Head.EnqueuedTurn;

		if (!Head.IsComplete())
		{
			// ⚠️ 没完成也要记 —— ⭐⭐ 「投了几百锤还没完成」正是**产能竞争**的样子，
			//    ⚠️⚠️ 只在完成时记账的话，永远建不完的那些项**一栏数字都不会有**。
			Result.Investments.Add(MoveTemp(Note));
			break;
		}

		// --- ⭐⭐ 神迹要先看**神性够不够**（M6.8，2026-09-06 用户定）---
		//
		//   > 用户原话：「**神性不够就建不成神迹** 是肯定的」
		//
		//   ⚠️⚠️ 在此之前它是**建得成的**：生产力攒够就落成，
		//      ⭐ 而世界层再去扣神性时扣不到，那份神性就是**凭空造的**
		//      （账本上那栏 `Created` 就是为它开的）。
		//
		//   ⭐ 现在改成：**攒好了也先不落成**，留在队首等神性。
		//      ⚠️ 生产力不退也不浪费 —— 它就存在这一项里，
		//      ⭐ 于是「神散空了」会**卡住整条队列**，
		//         而那正是「信仰不能换神性了，需要其他途径获取」的体感。
		{
			float MiracleCost = 0.0f;
			if (Head.Type == EProductionItemType::Building)
			{
				if (const FBuildingDef* Def = XWBuilding::Find(Head.BuildingId))
				{
					if (Def->Track == EBuildTrack::Miracle && Def->DivinityLoad > 0.0f)
					{
						MiracleCost = Def->DivinityLoad;
					}
				}
			}

			// ⚠️ 减掉这一回合已经允诺出去的 —— ⭐ 一回合连造两栋神迹时，
			//    第二栋看到的余额必须是扣过第一栋的。
			const float Left = AvailableDivinity - Result.MiracleDivinityDrawn;

			if (MiracleCost > 0.0f && MiracleCost > Left + KINDA_SMALL_NUMBER)
			{
				Result.BlockedByDivinity += 1;
				Result.BlockedDescriptions.Add(FString::Printf(
					TEXT("%s（要 %.1f 神性，只剩 %.1f）"),
					*Head.Describe(), MiracleCost, FMath::Max(0.0f, Left)));

				// ⭐⭐ M8.3-8：⚠️ 这就是**神性竞争**那一栏
				Note.bStalledByDivinity = true;
				Result.Investments.Add(MoveTemp(Note));

				break;   // ⭐ 留在队首等着 —— ⚠️ 不作废、不退生产力
			}
		}

		// --- 完成 ---
		const FProductionItem Finished = Head;

		// ⭐ M8.3-8：⚠️ 记在 `RemoveAt` **之前** —— `Head` 是队列里那一项的引用
		Note.bCompleted = true;
		Result.Investments.Add(MoveTemp(Note));

		City->ProductionQueue.RemoveAt(0);

		if (Realize(CityHandle, Finished, Cities, Districts, Map, Grid, Params))
		{
			Result.CompletedCount += 1;
			Result.CompletedDescriptions.Add(Finished.Describe());

			// ⏳⏳ **神迹设施占的神性，是从对应的神那里来的**
			//    （M6.2-3，2026-09-04 用户定；这是占位途径，后续会有更多）。
			//
			//    ⚠️ 这里**不认识神**，只把数字攒起来 ——
			//       ⭐ 由世界层去扣那位神的 `Divinity`。
			if (Finished.Type == EProductionItemType::Building)
			{
				if (const FBuildingDef* Def = XWBuilding::Find(Finished.BuildingId))
				{
					if (Def->Track == EBuildTrack::Miracle && Def->DivinityLoad > 0.0f)
					{
						Result.MiracleDivinityDrawn += Def->DivinityLoad;
					}
				}
			}
		}
		else
		{
			// ⚠️ 排队期间目标失效了（地被别的区域占了、目标区域被拆了…）。
			//    ⭐ 投进去的生产力**不退** —— 与文明6 一致，
			//    也让"排队时不检查"的代价落在玩家身上，而不是变成一个软性提示。
			Result.InvalidatedCount += 1;
		}

		City = Cities.Find(CityHandle);   // Realize 可能动过城市
		if (!City)
		{
			break;
		}
	}

	return Result;
}

bool IsPurchasableWith(const FProductionItem& Item, EPurchaseCurrency Currency)
{
	// ⭐ L2-6 的购买域。这三条是**内容的边界**，不是数值 ——
	//    放开任何一条都会让另外两种货币失去意义。
	switch (Currency)
	{
	case EPurchaseCurrency::Gold:
		// 金币 → 普通建筑、普通单位。⚠️ 买不了神迹的东西
		return Item.Track == EBuildTrack::Normal
			&& (Item.Type == EProductionItemType::Building
				|| Item.Type == EProductionItemType::Unit);

	case EPurchaseCurrency::Faith:
		// 信仰 → 宗教建筑、神迹工程
		if (Item.Track == EBuildTrack::Miracle)
		{
			return true;
		}
		if (Item.Type == EProductionItemType::Building)
		{
			// 宗教建筑 = 建在圣地上的
			const FBuildingDef* Def = XWBuilding::Find(Item.BuildingId);
			return Def && Def->RequiredDistrict == EDistrictType::HolySite;
		}
		return false;

	case EPurchaseCurrency::Divinity:
		// ⭐⭐ 神性**只给单位提升层级用**（L2-6）——
		//    「神性不是拿来堆产出的，是拿来造人的」。
		//    ⏳ 单位的层级系统在 M6，所以现在这条永远是 false。
		//       但规则先写在这里，免得将来有人顺手用神性买了栋楼。
		return false;

	default:
		return false;
	}
}

float GetPurchasePrice(const FProductionItem& Item, EPurchaseCurrency Currency)
{
	// ⚠️⚠️ 占位公式。文明6 的购买价是按产能折算的固定倍率。
	const float Remaining = Item.GetRemaining();

	switch (Currency)
	{
	case EPurchaseCurrency::Gold:     return Remaining * 4.0f;
	case EPurchaseCurrency::Faith:    return Remaining * 3.0f;
	case EPurchaseCurrency::Divinity: return Remaining * 1.0f;
	default:                          return 0.0f;
	}
}

EProductionResult Purchase(FCityHandle CityHandle, const FProductionItem& Item,
	EPurchaseCurrency Currency,
	FCityRegistry& Cities, FDistrictRegistry& Districts, FEntityRegistry& Entities,
	const FWorldMap& Map, const FHexGrid& Grid, const FDistrictParams& Params,
	const FProgressTreeSet& Trees)
{
	FCity* City = Cities.Find(CityHandle);
	if (!City)
	{
		return EProductionResult::InvalidCity;
	}

	FCivilization* Civ = Entities.FindCivilization(City->Civilization);
	if (!Civ)
	{
		return EProductionResult::InvalidCity;
	}

	// ⭐ 先查购买域 —— 这是内容边界，比"钱够不够"更要紧
	if (!IsPurchasableWith(Item, Currency))
	{
		return EProductionResult::WrongCurrency;
	}

	// 再查这东西现在建不建得了
	const EProductionResult CanBuild =
		CanEnqueue(CityHandle, Item, Cities, Districts, Map, Grid, Params,
			Entities, Trees);
	if (CanBuild != EProductionResult::Ok && CanBuild != EProductionResult::AlreadyQueued)
	{
		return CanBuild;
	}

	// 查钱
	const EYieldType Yield =
		(Currency == EPurchaseCurrency::Gold)  ? EYieldType::Gold  :
		(Currency == EPurchaseCurrency::Faith) ? EYieldType::Faith : EYieldType::Divinity;

	const float Price = GetPurchasePrice(Item, Currency);
	if (Civ->Treasury.Get(Yield) < Price)
	{
		return EProductionResult::NotEnoughCurrency;
	}

	// ⚠️ 购买是**直接完成**，不是加速（文明6 的规则）
	if (!Realize(CityHandle, Item, Cities, Districts, Map, Grid, Params))
	{
		return EProductionResult::ItemNotBuildable;
	}

	// ⚠️ 扣钱放在**成功之后** —— 失败了不能白扣。
	//    反过来写的话，一次失败的购买会静默地烧掉玩家的国库。
	Civ = Entities.FindCivilization(City->Civilization);
	Civ->Treasury.Values[(int32)Yield] -= Price;

	// 队列里如果排着同一件事，把它撤掉
	City = Cities.Find(CityHandle);
	if (City)
	{
		for (int32 Index = City->ProductionQueue.Num() - 1; Index >= 0; --Index)
		{
			if (IsSameItem(City->ProductionQueue[Index], Item))
			{
				City->ProductionQueue.RemoveAt(Index);
			}
		}
	}

	return EProductionResult::Ok;
}

} // namespace XWProduction
