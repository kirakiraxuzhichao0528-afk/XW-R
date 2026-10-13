// Copyright Epic Games, Inc. All Rights Reserved.

#include "World/ProductionQueue.h"
#include "World/Creeds.h"
#include "Core/XWParams.h"
#include "World/LandmarkTypes.h"
#include "World/ImprovementTypes.h"

#include "Entity/BuildingTypes.h"
#include "Entity/CityRegistry.h"
#include "Entity/DistrictRegistry.h"
#include "Entity/EntityRegistry.h"
#include "Hex/HexGrid.h"
#include "Progress/CivilizationProgress.h"
#include "Progress/ProgressTree.h"
#include "World/Wonders.h"
#include "World/WorldMap.h"
#include "Core/XWText.h"

const TCHAR* GetProductionItemTypeName(EProductionItemType Type)
{
	switch (Type)
	{
	case EProductionItemType::District: return XWText::Ptr(TEXT("Enum.EProductionItemType.District"));
	case EProductionItemType::Building: return XWText::Ptr(TEXT("Enum.EProductionItemType.Building"));
	case EProductionItemType::Unit:     return XWText::Ptr(TEXT("Enum.EProductionItemType.Unit"));
	case EProductionItemType::Project:  return XWText::Ptr(TEXT("Enum.EProductionItemType.Project"));
	case EProductionItemType::Wonder:   return XWText::Ptr(TEXT("Enum.EProductionItemType.Wonder"));
	case EProductionItemType::Repair:   return XWText::Ptr(TEXT("Enum.EProductionItemType.Repair"));
	default:                            return XWText::Ptr(TEXT("Enum.EProductionItemType.Default"));
	}
}

const TCHAR* GetPurchaseCurrencyName(EPurchaseCurrency Currency)
{
	switch (Currency)
	{
	case EPurchaseCurrency::Gold:     return XWText::Ptr(TEXT("Enum.EPurchaseCurrency.Gold"));
	case EPurchaseCurrency::Faith:    return XWText::Ptr(TEXT("Enum.EPurchaseCurrency.Faith"));
	case EPurchaseCurrency::Divinity: return XWText::Ptr(TEXT("Enum.EPurchaseCurrency.Divinity"));
	default:                          return XWText::Ptr(TEXT("Enum.EPurchaseCurrency.Default"));
	}
}

const TCHAR* GetProductionResultName(EProductionResult Result)
{
	switch (Result)
	{
	case EProductionResult::Ok:                return XWText::Ptr(TEXT("Enum.EProductionResult.Ok"));
	case EProductionResult::InvalidCity:       return XWText::Ptr(TEXT("Enum.EProductionResult.InvalidCity"));
	case EProductionResult::InvalidItem:       return XWText::Ptr(TEXT("Enum.EProductionResult.InvalidItem"));
	case EProductionResult::ItemNotBuildable:  return XWText::Ptr(TEXT("Enum.EProductionResult.ItemNotBuildable"));
	case EProductionResult::AlreadyQueued:     return XWText::Ptr(TEXT("Enum.EProductionResult.AlreadyQueued"));
	case EProductionResult::WrongCurrency:     return XWText::Ptr(TEXT("Enum.EProductionResult.WrongCurrency"));
	case EProductionResult::NotEnoughCurrency: return XWText::Ptr(TEXT("Enum.EProductionResult.NotEnoughCurrency"));
	case EProductionResult::NotUnlocked:       return XWText::Ptr(TEXT("Enum.EProductionResult.NotUnlocked"));
	case EProductionResult::NotImplemented:    return XWText::Ptr(TEXT("Enum.EProductionResult.NotImplemented"));
	case EProductionResult::TileReserved:      return XWText::Ptr(TEXT("Enum.EProductionResult.TileReserved"));
	default:                                   return XWText::Ptr(TEXT("Enum.EProductionResult.Default"));
	}
}

FString FProductionItem::Describe() const
{
	switch (Type)
	{
	case EProductionItemType::District:
		return XWText::Fmt(TEXT("Production.AtTile"),
			TEXT("Name"), FText::FromString(GetDistrictTypeName(DistrictType)), TEXT("Tile"), XWText::Int(TargetTile));

	case EProductionItemType::Building:
	{
		const FBuildingDef* Def = XWBuilding::Find(BuildingId);
		return Def ? Def->DisplayName : BuildingId.ToString();
	}

	case EProductionItemType::Wonder:
	{
		const FWonderDef* Def = XWWonder::Find(BuildingId);
		return XWText::Fmt(TEXT("Production.Wonder"), TEXT("Name"), FText::FromString(Def ? Def->DisplayName : BuildingId.ToString()), TEXT("Tile"), XWText::Int(TargetTile));
	}
	case EProductionItemType::Repair:
	{
		const FImprovementDef* Def = XWImprovements::Find(BuildingId);
		return XWText::Fmt(TEXT("Production.Repair"), TEXT("Name"), FText::FromString(Def ? Def->DisplayName : BuildingId.ToString()), TEXT("Tile"), XWText::Int(TargetTile));
	}
	default:
		return XWText::Fmt(TEXT("Production.NotImplemented"), TEXT("Name"), FText::FromString(GetProductionItemTypeName(Type)));
	}
}

namespace XWProduction
{

FProductionItem MakeDistrictItem(EDistrictType Type, int32 TargetTile)
{
	FProductionItem Item;
	Item.Type = EProductionItemType::District;
	Item.DistrictType = Type;
	Item.TargetTile = TargetTile;

	// ⚠️⚠️ 占位成本。文明6 的区域成本随时代与已建区域数增长，
	//    我们还没有时代系统（M4），先用固定值。
	Item.ProductionCost = 60.0f;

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
		Item.ProductionCost = Def->ProductionCost;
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

	case EProductionItemType::Wonder:
		return A.BuildingId == B.BuildingId;

	case EProductionItemType::Repair:
		return A.TargetTile == B.TargetTile;

	default:
		return false;
	}
}

void GetReservedTiles(const FCityRegistry& Cities, TSet<int32>& Out)
{
	Out.Reset();
	TArray<FCityHandle> All;
	Cities.GetAllCities(All);
	for (FCityHandle Handle : All)
	{
		const FCity* City = Cities.Find(Handle);
		if (!City) { continue; }
		for (const FProductionItem& Item : City->ProductionQueue)
		{
			if ((Item.Type == EProductionItemType::District || Item.Type == EProductionItemType::Wonder) && Item.TargetTile != INDEX_NONE)
			{
				Out.Add(Item.TargetTile);
			}
		}
	}
}

bool IsTileReserved(const FCityRegistry& Cities, int32 TileIndex)
{
	if (TileIndex == INDEX_NONE) { return false; }
	TArray<FCityHandle> All;
	Cities.GetAllCities(All);
	for (FCityHandle Handle : All)
	{
		const FCity* City = Cities.Find(Handle);
		if (!City) { continue; }
		for (const FProductionItem& Item : City->ProductionQueue)
		{
			if ((Item.Type == EProductionItemType::District || Item.Type == EProductionItemType::Wonder) && Item.TargetTile == TileIndex)
			{
				return true;
			}
		}
	}
	return false;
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

		// ⚠️ 2026-09-22：原本这里查「神迹轨解锁了没有」—— 轨道已整个删除。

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
			CityHandle, Item.TargetTile, Item.DistrictType,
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

		// ⭐ 2026-09-26：要求城市临河的楼（水磨）—— 看市中心那一格挨不挨着河。
		//    ⚠️ `bRequiresRiver` 字段早就在，注释写着「建造条件判定现成」，实际没人读过。
		const FBuildingDef* Def = XWBuilding::Find(Item.BuildingId);
		if (Def && Def->bRequiresRiver
			&& (!Grid.IsValidIndex(City->CenterTile)
				|| !Map.GetTile(City->CenterTile).IsAdjacentToRiver()))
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

	// 在建占格（2026-10-07）：别的区域、构筑神迹已经排了这一格（哪座城排的都算）
	if (Item.Type == EProductionItemType::District && IsTileReserved(Cities, Item.TargetTile))
	{
		return EProductionResult::TileReserved;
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
	FCity* City = Cities.Find(CityHandle);
	FProductionItem& Added = City->ProductionQueue.Add_GetRef(Item);
	if (Added.Type == EProductionItemType::Building)   // 信条 · 炉城：入队时定价，已在队里的不改（ER-6-11g d）
	{
		const float Percent = XWCreeds::GetEffect(Entities, City->Civilization, TEXT("BuildingCostPercent"));
		Added.ProductionCost *= FMath::Max(0.0f, 1.0f + Percent / 100.0f);
	}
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
			Cities, Map, Grid, Params).IsSet();

	case EProductionItemType::Building:
		return Districts.AddBuilding(Item.TargetDistrict, Item.BuildingId);

	case EProductionItemType::Wonder:
	case EProductionItemType::Repair:
		return true;   // 世界层落地（见 FProductionTickResult::FinishedWonders / FinishedRepairs）

	default:
		return false;
	}
}

FProductionTickResult TickProduction(FCityHandle CityHandle, float Production,
	FCityRegistry& Cities, FDistrictRegistry& Districts,
	const FWorldMap& Map, const FHexGrid& Grid, const FDistrictParams& Params)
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

		// 神迹 · 相邻建区域加速（ER-4-5c）：区域建在神迹相邻格上，投入的生产力按比例放大
		const float Multiplier = (Head.Type == EProductionItemType::District
			&& XWLandmarks::IsNextTo(Map, Grid, Head.TargetTile, ELandmarkEffect::AdjacentDistrictProduction, /*bIncludeSelf*/ false))
			? 1.0f + XWParams::Get<FLandmarkParams>().AdjacentDistrictProductionPercent / 100.0f : 1.0f;

		const float Needed = Head.GetRemaining();
		const float Invested = FMath::Min(Remaining * Multiplier, Needed);
		Head.AccumulatedProduction += Invested;
		Remaining -= Invested / Multiplier;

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

		// --- 完成 ---
		const FProductionItem Finished = Head;

		// ⭐ M8.3-8：⚠️ 记在 `RemoveAt` **之前** —— `Head` 是队列里那一项的引用
		Note.bCompleted = true;
		Result.Investments.Add(MoveTemp(Note));

		City->ProductionQueue.RemoveAt(0);

		if (Finished.Type == EProductionItemType::Wonder)
		{
			Result.FinishedWonders.Add(Finished);   // 世界层落地
		}
		else if (Finished.Type == EProductionItemType::Repair)
		{
			Result.FinishedRepairs.Add(Finished);   // 世界层落地（d4-c2）
		}
		else if (Realize(CityHandle, Finished, Cities, Districts, Map, Grid, Params))
		{
			Result.CompletedCount += 1;
			Result.CompletedDescriptions.Add(Finished.Describe());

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
		// 构筑神迹金币、信仰都能买（玩家介入 A-8c，2026-10-07 用户定，全部文明）；只能买排进队列、选好格子的那座（指令层查）
		if (Item.Type == EProductionItemType::Wonder) { return true; }
		// 金币 → 建筑、单位
		// ⚠️ 2026-09-22：原先还排除「神迹轨的东西」—— 轨道已删。
		// ⭐ 2026-09-26：城墙不能用金币买（`bNoGoldPurchase`，文明6 原规则）
		if (Item.Type == EProductionItemType::Building)
		{
			const FBuildingDef* Def = XWBuilding::Find(Item.BuildingId);
			return Def && !Def->bNoGoldPurchase;
		}
		return Item.Type == EProductionItemType::Unit;

	case EPurchaseCurrency::Faith:
		if (Item.Type == EProductionItemType::Wonder) { return true; }   // 构筑神迹（A-8c）
		// 信仰 → 宗教建筑、神迹工程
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

bool IsSameShelfItem(const FProductionItem& A, const FProductionItem& B)
{
	return A.Type == B.Type && A.BuildingId == B.BuildingId && A.DistrictType == B.DistrictType
		&& A.TargetTile == B.TargetTile && A.TargetDistrict == B.TargetDistrict;
}

bool Shelve(FCity& City, int32 Index)
{
	if (!City.ProductionQueue.IsValidIndex(Index)) { return false; }
	const FProductionItem Item = City.ProductionQueue[Index];
	City.ProductionQueue.RemoveAt(Index);
	City.ShelvedProduction.RemoveAll([&Item](const FProductionItem& S) { return IsSameShelfItem(S, Item); });
	if (Item.AccumulatedProduction > 0.0f) { City.ShelvedProduction.Add(Item); }   // 一点没投的不用存
	return true;
}

void RestoreShelved(FCity& City)
{
	if (City.ProductionQueue.Num() == 0 || City.ShelvedProduction.Num() == 0) { return; }
	FProductionItem& Last = City.ProductionQueue.Last();
	const int32 At = City.ShelvedProduction.IndexOfByPredicate([&Last](const FProductionItem& S) { return IsSameShelfItem(S, Last); });
	if (At == INDEX_NONE) { return; }
	Last.AccumulatedProduction = FMath::Min(City.ShelvedProduction[At].AccumulatedProduction, Last.ProductionCost);
	City.ShelvedProduction.RemoveAt(At);
}

float GetShelvedProgress(const FCity& City, const FProductionItem& Item)
{
	const FProductionItem* S = City.ShelvedProduction.FindByPredicate([&Item](const FProductionItem& X) { return IsSameShelfItem(X, Item); });
	return S ? S->AccumulatedProduction : 0.0f;
}

float GetPurchasePrice(const FProductionItem& Item, EPurchaseCurrency Currency, const FDistrictParams& Params)
{
	// 文明6 的购买价 = 生产力 × 固定倍率（civilopedia：建造者 50 → 200 金币，大教堂 190 → 380 信仰）；倍率在参数表（A-8c）
	const float Remaining = Item.GetRemaining();

	switch (Currency)
	{
	case EPurchaseCurrency::Gold:     return Remaining * Params.PurchaseGoldPerProduction;
	case EPurchaseCurrency::Faith:    return Remaining * Params.PurchaseFaithPerProduction;
	case EPurchaseCurrency::Divinity: return Remaining * Params.PurchaseDivinityPerProduction;
	default:                          return 0.0f;
	}
}

EProductionResult CanPurchase(FCityHandle CityHandle, const FProductionItem& Item,
	EPurchaseCurrency Currency,
	const FCityRegistry& Cities, const FDistrictRegistry& Districts, const FEntityRegistry& Entities,
	const FWorldMap& Map, const FHexGrid& Grid, const FDistrictParams& Params,
	const FProgressTreeSet& Trees)
{
	const FCity* City = Cities.Find(CityHandle);
	if (!City)
	{
		return EProductionResult::InvalidCity;
	}

	const FCivilization* Civ = Entities.FindCivilization(City->Civilization);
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

	const float Price = GetPurchasePrice(Item, Currency, Params);
	if (Civ->Treasury.Get(Yield) < Price)
	{
		return EProductionResult::NotEnoughCurrency;
	}
	return EProductionResult::Ok;
}

EProductionResult Purchase(FCityHandle CityHandle, const FProductionItem& Item,
	EPurchaseCurrency Currency,
	FCityRegistry& Cities, FDistrictRegistry& Districts, FEntityRegistry& Entities,
	const FWorldMap& Map, const FHexGrid& Grid, const FDistrictParams& Params,
	const FProgressTreeSet& Trees)
{
	const EProductionResult Check = CanPurchase(CityHandle, Item, Currency, Cities, Districts, Entities, Map, Grid, Params, Trees);
	if (Check != EProductionResult::Ok)
	{
		return Check;
	}
	FCity* City = Cities.Find(CityHandle);
	const EYieldType Yield =
		(Currency == EPurchaseCurrency::Gold)  ? EYieldType::Gold  :
		(Currency == EPurchaseCurrency::Faith) ? EYieldType::Faith : EYieldType::Divinity;
	const float Price = GetPurchasePrice(Item, Currency, Params);

	// ⚠️ 购买是**直接完成**，不是加速（文明6 的规则）
	if (!Realize(CityHandle, Item, Cities, Districts, Map, Grid, Params))
	{
		return EProductionResult::ItemNotBuildable;
	}

	// ⚠️ 扣钱放在**成功之后** —— 失败了不能白扣。
	//    反过来写的话，一次失败的购买会静默地烧掉玩家的国库。
	FCivilization* Civ = Entities.FindCivilization(City->Civilization);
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
