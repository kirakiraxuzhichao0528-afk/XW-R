// Copyright Epic Games, Inc. All Rights Reserved.

#include "World/XWWorld.h"
#include "Core/XWLog.h"
#include "Core/XWParams.h"
#include "Entity/BuildingTypes.h"
#include "Progress/CivilizationProgress.h"
#include "World/BuildingPosts.h"
#include "World/BuildingTiles.h"
#include "World/Chronicle.h"
#include "World/CityGrowth.h"
#include "World/CityYields.h"
#include "World/CivilizationBirth.h"
#include "World/Errands.h"
#include "World/Governor.h"
#include "World/ImprovementTypes.h"
#include "World/Loyalty.h"
#include "World/Modifiers.h"
#include "World/Offices.h"
#include "World/Serenity.h"
#include "World/WorldEvents.h"
#include "World/WorldVision.h"

// ---------------------------------------------------------------------------
// 城市与产出
// ---------------------------------------------------------------------------

/**
 * 这座城**领土上的改良设施**一共给多少住房（读 `FImprovementDef::Housing`）。
 *
 * 农场 / 牧场 / 营地 / 种植园 / 渔船各 0.5（文明6 真值）。
 */
static float GetCityImprovementHousing(const FXWWorld& World, FCityHandle City)
{
	const FCity* CityData = World.GetCities().Find(City);
	if (!CityData)
	{
		return 0.0f;
	}

	float Total = 0.0f;
	for (int32 TileIndex : CityData->OwnedTiles)
	{
		const FTile& Tile = World.GetMap().GetTile(TileIndex);
		if (!Tile.GetWorkingImprovement().IsValid())   // 被破坏的不算
		{
			continue;
		}
		if (const FImprovementDef* Def = XWImprovements::Find(Tile.Improvement))
		{
			Total += Def->Housing;
		}
	}
	return Total;
}

float XWCityGrowth::ComputeCityHousing(const FXWWorld& World, FCityHandle CityHandle)
{
	const FCity* CityData = World.GetCities().Find(CityHandle);
	if (!CityData) { return 0.0f; }
	// ⚠️ 宫殿的住房也在建筑那一份里 —— 别再单独加一次
	float Housing = CityData->BaseHousing
		+ XWModifiers::Apply(World, FModifierTarget::OfCity(CityHandle), TEXT("Housing"), 0.0f)   // 建筑（走效果骨架）
		+ GetCityImprovementHousing(World, CityHandle);   // 构筑神迹的住房（也走效果骨架，在上面那一项里）

	return Housing;
}

void XWBuildingPosts::RefreshPostSlots(FXWWorld& World)
{
	TMap<FDistrictHandle, int32> Extra;
	World.GetCities().ForEachCity([&World, &Extra](FCityHandle CityHandle, const FCity&)
	{
		TArray<FDistrictHandle> Ds;
		World.GetDistricts().GetDistrictsOf(CityHandle, Ds);
		for (FDistrictHandle D : Ds)
		{
			const FDistrict* District = World.GetDistricts().Find(D);
			if (!District) { continue; }
			const FName Effect(*(FString(TEXT("PostSlots.")) + District->GetLine().ToString()));
			if (!XWModifiers::FindEffect(Effect)) { continue; }   // 没有工作位的线（粮仓、王座等）效果表里没有这一行
			const int32 N = FMath::RoundToInt(XWModifiers::Get(World, FModifierTarget::OfCity(CityHandle), Effect).Apply(0.0f));
			if (N != 0) { Extra.Add(D, N); }
		}
	});
	World.GetDistricts().SetExtraSlots(MoveTemp(Extra));
}

void XWCityYields::ReassignCitizensNow(FXWWorld& World, FCityHandle City)
{
	TSet<FPersonHandle> Away;   // 在办历练的人不耕地
	XWErrands::GetOccupied(World, Away);
	XWOffices::GetSeated(World, Away);   // 当官的人不耕地：当官就是他今年的工作
	TSet<int32> HomeWorkable;   // 哈斯塔的人能耕本国的山
	XWBuildingTiles::GetHomeWorkable(World, City, HomeWorkable);
	XWCityYields::AutoAssignCitizens(City, World.GetCities(), World.GetEntities(), World.GetMap(), World.GetGrid(), World.CityParams,
		FYieldTable::GetPlaceholder(), World.GrowthParams, &World.GetDistricts(), &Away, &HomeWorkable);
}

/** 在楼里工作的人（不超过工作位）：每人加这一级楼的 `WorkerYields`，再加效果骨架给每个专家的产出 */
static void AddBuildingWorkerYields(const FXWWorld& World, FCityHandle City, FYields& Total)
{
	int32 Working = 0;   // 在楼里工作的人（不超过工作位）
	TArray<FDistrictHandle> Ds;
	World.GetDistricts().GetDistrictsOf(City, Ds);
	for (FDistrictHandle D : Ds)
	{
		const FDistrict* District = World.GetDistricts().Find(D);
		const FBuildingDef* Def = District ? XWBuilding::Find(District->Building) : nullptr;
		if (!Def) { continue; }
		const int32 Here = FMath::Min(District->Workers.Num(), World.GetDistricts().GetSpecialistSlots(D));
		for (int32 I = 0; I < Here; ++I) { Total += Def->WorkerYields; }
		Working += Here;
	}
	for (int32 Y = 0; Working > 0 && Y < static_cast<int32>(EYieldType::Num); ++Y)   // 效果骨架：每个专家的产出（教义 · 梦见石城的匠人）
	{
		Total.Values[Y] += Working * XWModifiers::Apply(World, FModifierTarget::OfCity(City), FName(*(FString(TEXT("SpecialistYield.")) + GetYieldId(static_cast<EYieldType>(Y)))), 0.0f);
	}
}

/** 安宁度的产出修正：太平 / 安宁加所有产出，不安以下扣非食物产出；开关关着时不动 */
static void ApplySerenityYields(const FXWWorld& World, FCityHandle City, FYields& Total)
{
	if (World.SerenityParams.bEffectsEnabled)
	{
		const FSerenityEffect Effect = GetSerenityEffect(XWSerenity::ComputeCityMorale(City, World).Level);   // 民心分档

		for (int32 Axis = 0; Axis < static_cast<int32>(EYieldType::Num); ++Axis)
		{
			float Multiplier = Effect.AllYieldMultiplier;
			if (static_cast<EYieldType>(Axis) != EYieldType::Food)
			{
				Multiplier *= Effect.NonFoodMultiplier;
			}
			Total.Values[Axis] *= Multiplier;
		}
	}
}

FYields XWCityYields::ComputeCityYields(const FXWWorld& World, FCityHandle City)
{
	// 非 const：相邻加成走缓存，读一次可能要重算并写回。
	//    这是"逻辑上只读、物理上会改缓存"的典型场景。
	FDistrictRegistry& MutableDistricts = const_cast<FDistrictRegistry&>(World.GetDistricts());

	// 资源显示：地块产出按这座城所属文明看得见的资源算
	const FCivilizationProgress* Viewer = nullptr;
	if (const FCity* Owner = World.GetCities().Find(City))
	{
		if (const FCivilization* OwnerCiv = World.GetEntities().FindCivilization(Owner->Civilization))
		{
			Viewer = &OwnerCiv->Progress;
		}
	}

	FYields Total = XWCityYields::ComputeCityYields(
		City, World.GetCities(), World.GetMap(), FYieldTable::GetPlaceholder(), World.GrowthParams, Viewer);

	// --- 城心：每座城的基础金币（楼的基础产出写在楼表 Effects 里）---
	Total.Values[static_cast<int32>(EYieldType::Gold)] += World.DistrictParams.CityCenterGold;

	// --- 建筑（走效果骨架：`Buildings.csv` 的 Effects，含旧日方尖碑「全城不分心 +1 文化」）---
	Total += XWModifiers::GetYields(World, FModifierTarget::OfCity(City));

	// --- 在楼里工作的人：每人加这一级楼的 `WorkerYields` ---
	AddBuildingWorkerYields(World, City, Total);

	// --- 有人干活的格从效果骨架拿的格产出（本神教义「海岸、湖泊格 +食物」这类，提供方是体制的方略与教义）---
	//   地块自己的产出（地形、改良、改良表的 Effects）在 `FYieldTable::ComputeTileYields` 里已经算了；这里只加提供方给格的条目
	if (const FCity* WorkedCity = World.GetCities().Find(City))
	{
		TArray<FPersonHandle> Workers;   // 按人排再累加（CS-10-01：浮点累加的先后固定，读档前后一样）
		WorkedCity->WorkAssignments.GetKeys(Workers);
		Workers.Sort();
		for (FPersonHandle Worker : Workers)
		{
			const int32 Tile = WorkedCity->WorkAssignments[Worker];
			if (!World.GetGrid().IsValidIndex(Tile)) { continue; }
			for (int32 Axis = 0; Axis < static_cast<int32>(EYieldType::Num); ++Axis)
			{
				Total.Values[Axis] += XWModifiers::Apply(World, FModifierTarget::OfTile(Tile),
					FName(*(FString(TEXT("TileYield.")) + GetYieldId(static_cast<EYieldType>(Axis)))), 0.0f);
			}
		}
	}

	// --- 产出百分比（效果 `YieldPct.<产出>`：神谕反噬、怀柔、神迹……）：加法各项算完以后，同一种产出的百分比相加、整体乘一次，最小 0；
	//     在金币折算与民心倍率之前（产出卡「修正的先后」、效果卡「叠加」）---
	{
		const FYields Pct = XWModifiers::GetYieldPercents(World, FModifierTarget::OfCity(City));
		for (int32 Y = 0; Y < static_cast<int32>(EYieldType::Num); ++Y) { if (Pct.Values[Y] != 0.0f) { Total.Values[Y] = FMath::Max(0.0f, Total.Values[Y] * (1.0f + Pct.Values[Y] / 100.0f)); } }
	}

	// --- 金币产出 × `Revenue.GoldYieldScale`（个人收入分走一部分，补回国库；在安宁度修正之前）---
	Total.Values[static_cast<int32>(EYieldType::Gold)] *= XWParams::Get<FRevenueParams>().GoldYieldScale;

	// --- 安宁度的产出修正 ---
	//
	//   ⚠️ **必须放在最后** —— 它是个**百分比**，乘的是上面所有来源的总和。
	//      放中间就只乘到一部分，而那种错在读数上看不出来。
	//
	//   ⚠️ 两种修正的**形态不同**，不能合成一个数：
	//      太平 / 安宁加的是**所有产出**（含食物）；
	//      不安以下扣的是**非食物产出** —— 食物那一侧由**增长**修正管。
	//
	//   `bEffectsEnabled` 关着时安宁度照算、读数照打，但一个数都不动。见 `Serenity.h`。
	ApplySerenityYields(World, City, Total);

	// --- 忠诚度的产出惩罚 ---
	if (const FCity* LoyaltyCity = World.GetCities().Find(City))
	{
		// 抵抗：全部产出 ×（1 − 系数 × 抵抗者占比）。触碰 `C0-14`：该搬进效果骨架城一级的加成
		if (const float Resist = XWLoyalty::GetGarrison(City, World).GetResistShare(); Resist > 0.0f)
		{
			for (float& Value : Total.Values) { Value *= FMath::Max(0.0f, 1.0f - World.LoyaltyParams.ResistYieldPenalty * Resist); }
		}
	}

	return Total;
}

using FYieldSourceAdder = TFunctionRef<void(FName Kind, FName Id, const FString& Name, int32 Count, const FYields& V)>;

/** 产出来源拆分：效果骨架的点数类一笔一笔记到来源上，百分比类合起来的那一截记 Other */
static void ExplainModifierYields(const FXWWorld& World, const FModifierTarget& Target, FYieldSourceAdder Add)
{
	for (int32 Y = 0; Y < static_cast<int32>(EYieldType::Num); ++Y)
	{
		const FName Effect(*(FString(TEXT("Yield.")) + GetYieldId(static_cast<EYieldType>(Y))));
		const float Truth = XWModifiers::Get(World, Target, Effect).Apply(0.0f);
		const FModifierEffectDef* Def = XWModifiers::FindEffect(Effect);
		float Listed = 0.0f;
		if (Def && Def->Stack == EModifierStack::Flat)
		{
			TArray<FModifierHit> Hits;
			XWModifiers::GetActiveHits(World, Target, Effect, Hits);
			for (const FModifierHit& H : Hits)
			{
				FYields V;
				V.Set(static_cast<EYieldType>(Y), H.Entry.Value);
				Add(H.SourceKind, H.SourceId, H.SourceName, 0, V);
				Listed += H.Entry.Value;
			}
		}
		if (!FMath::IsNearlyEqual(Truth, Listed, 0.001f)) { FYields V; V.Set(static_cast<EYieldType>(Y), Truth - Listed); Add(TEXT("Other"), NAME_None, FString(), 0, V); }
	}
}

/** 产出来源拆分：在楼里工作的人（不超过工作位），每人另加的 */
static void ExplainWorkerYields(const FXWWorld& World, FCityHandle CityHandle, const FModifierTarget& Target, FYieldSourceAdder Add)
{
	int32 Working = 0;
	TArray<FDistrictHandle> Ds;
	World.GetDistricts().GetDistrictsOf(CityHandle, Ds);
	for (FDistrictHandle D : Ds)
	{
		const FDistrict* District = World.GetDistricts().Find(D);
		const FBuildingDef* Def = District ? XWBuilding::Find(District->Building) : nullptr;
		if (!Def) { continue; }
		const int32 Here = FMath::Min(District->Workers.Num(), World.GetDistricts().GetSpecialistSlots(D));
		FYields V;
		for (int32 I = 0; I < Here; ++I) { V += Def->WorkerYields; }
		Add(TEXT("Building"), Def->Id, Def->DisplayName, Here, V);
		Working += Here;
	}
	FYields V;
	for (int32 Y = 0; Working > 0 && Y < static_cast<int32>(EYieldType::Num); ++Y)
	{
		V.Values[Y] = Working * XWModifiers::Apply(World, Target, FName(*(FString(TEXT("SpecialistYield.")) + GetYieldId(static_cast<EYieldType>(Y)))), 0.0f);
	}
	if (!V.IsZero()) { Add(TEXT("Specialist"), NAME_None, FString(), Working, V); }
}

// 一座城的产出按来源拆开（城市面板，只读）：放在这里挨着 ComputeCityYields，两边的次序一起改
void XWCityYields::Explain(const FXWWorld& World, FCityHandle CityHandle, TArray<FCityYieldSource>& Out)
{
	// 照 XWCityYields::ComputeCityYields 的次序一段一段记；那边改了这里跟着改
	Out.Reset();
	const FCity* City = World.GetCities().Find(CityHandle);
	if (!City) { return; }
	FYields Total;
	auto Add = [&Out, &Total](FName Kind, FName Id, const FString& Name, int32 Count, const FYields& V)
	{
		FCityYieldSource* S = Out.FindByPredicate([Kind, Id](const FCityYieldSource& X) { return X.Kind == Kind && X.Id == Id; });
		if (!S) { S = &Out.AddDefaulted_GetRef(); S->Kind = Kind; S->Id = Id; S->Name = Name; }
		S->Count += Count;
		S->Values += V;
		Total += V;
	};
	// 耕地与市中心（地块自己的产出，按本国看得见的资源）
	const FCivilization* Civ = World.GetEntities().FindCivilization(City->Civilization);
	Add(TEXT("Tiles"), NAME_None, FString(), City->WorkAssignments.Num(),
		ComputeCityYields(CityHandle, World.GetCities(), World.GetMap(), FYieldTable::GetPlaceholder(), World.GrowthParams, Civ ? &Civ->Progress : nullptr));
	// 城心金币
	{
		FYields V;
		V.Set(EYieldType::Gold, World.DistrictParams.CityCenterGold);
		Add(TEXT("Center"), NAME_None, FString(), 0, V);
	}
	// 效果骨架：点数类一笔一笔记到来源上，百分比类合起来的那一截记 Other
	const FModifierTarget Target = FModifierTarget::OfCity(CityHandle);
	ExplainModifierYields(World, Target, Add);
	// 在楼里工作的人（不超过工作位），每人另加的
	ExplainWorkerYields(World, CityHandle, Target, Add);
	// 有人耕的格从加成拿的格产出
	{
		FYields V;
		TArray<FPersonHandle> Workers;   // 按人排再累加（CS-10-01：浮点累加的先后固定，读档前后一样）
		City->WorkAssignments.GetKeys(Workers);
		Workers.Sort();
		for (FPersonHandle Worker : Workers)
		{
			const int32 Tile = City->WorkAssignments[Worker];
			if (!World.GetGrid().IsValidIndex(Tile)) { continue; }
			for (int32 Y = 0; Y < static_cast<int32>(EYieldType::Num); ++Y)
			{
				V.Values[Y] += XWModifiers::Apply(World, FModifierTarget::OfTile(Tile), FName(*(FString(TEXT("TileYield.")) + GetYieldId(static_cast<EYieldType>(Y)))), 0.0f);
			}
		}
		if (!V.IsZero()) { Add(TEXT("TileBonus"), NAME_None, FString(), 0, V); }
	}
	// 产出百分比：让总数变了多少，记进 Other（百分比类合起来的那一截）
	{
		const FYields Pct = XWModifiers::GetYieldPercents(World, FModifierTarget::OfCity(CityHandle));
		FYields V;
		for (int32 Y = 0; Y < static_cast<int32>(EYieldType::Num); ++Y) { if (Pct.Values[Y] != 0.0f) { V.Values[Y] = FMath::Max(0.0f, Total.Values[Y] * (1.0f + Pct.Values[Y] / 100.0f)) - Total.Values[Y]; } }
		if (!V.IsZero()) { Add(TEXT("Other"), NAME_None, FString(), 0, V); }
	}
	// 金币折算（数值统一调的倍数）：摊进前面每一个来源的金币里，不单列一行（玩家看不懂「折算」是什么）
	{
		const float Scale = XWParams::Get<FRevenueParams>().GoldYieldScale;
		for (FCityYieldSource& S : Out) { S.Values.Set(EYieldType::Gold, S.Values.Get(EYieldType::Gold) * Scale); }
		Total.Set(EYieldType::Gold, Total.Get(EYieldType::Gold) * Scale);
	}
	// 民心那一档、抵抗：记它们让总数变了多少
	if (World.SerenityParams.bEffectsEnabled)
	{
		const ESerenityLevel Level = XWSerenity::ComputeCityMorale(CityHandle, World).Level;
		const FSerenityEffect Fx = GetSerenityEffect(Level);
		FYields V;
		for (int32 Y = 0; Y < static_cast<int32>(EYieldType::Num); ++Y)
		{
			const float M = Fx.AllYieldMultiplier * (static_cast<EYieldType>(Y) != EYieldType::Food ? Fx.NonFoodMultiplier : 1.0f);
			V.Values[Y] = Total.Values[Y] * (M - 1.0f);
		}
		if (!V.IsZero()) { Add(TEXT("Morale"), FName(GetSerenityLevelId(Level)), FString(), 0, V); }
	}
	if (const float Resist = XWLoyalty::GetGarrison(CityHandle, World).GetResistShare(); Resist > 0.0f)
	{
		const float M = FMath::Max(0.0f, 1.0f - World.LoyaltyParams.ResistYieldPenalty * Resist);
		FYields V;
		for (int32 Y = 0; Y < static_cast<int32>(EYieldType::Num); ++Y) { V.Values[Y] = Total.Values[Y] * (M - 1.0f); }
		if (!V.IsZero()) { Add(TEXT("Resist"), NAME_None, FString(), 0, V); }
	}
}

FYields XWCityYields::ComputeCivilizationYields(const FXWWorld& World, FCivilizationHandle Civ)
{
	FYields Total;

	TArray<FCityHandle> CivCities;
	World.GetCities().GetCitiesOf(Civ, CivCities);
	for (FCityHandle City : CivCities)
	{
		Total += XWCityYields::ComputeCityYields(World, City);
	}

	return Total;
}

/**
 * 建城后整理**城市中心**那一格（函数名沿用，不再装宫殿）。
 */
static void GrantCityCenterAndPalace(FXWWorld& World, FCityHandle City)
{
	// 城心不记一格楼：王座是首都本身（`XWBuildingTiles::CityHasBuilding`、`BuildingModifiers` 认首都），
	// 这里只把城心原来的地貌清掉（火山留着）
	const FCity* CityData = World.GetCities().Find(City);
	if (CityData && World.GetMap().GetTile(CityData->CenterTile).Feature != EFeatureType::None && World.GetMap().GetTile(CityData->CenterTile).Feature != EFeatureType::Volcano)
	{
		World.GetMapMutable().SetFeature(CityData->CenterTile, EFeatureType::None);
	}
}

// ---------------------------------------------------------------------------
// 区域
// ---------------------------------------------------------------------------

FCityHandle XWCivBirth::FoundCityAt(FXWWorld& World, int32 TileIndex, FCivilizationHandle Civ,
	const FString& CityName, FPersonHandle Founder)
{
	// --- 建城闸（Q-064）---
	//
	//   律令之前不能建第二座城 —— 查社会树「律令」上的
	//      「FoundMoreCities」解锁。**第一座城永远放行**（开国者建首都时文明已经存在）。
	{
		TArray<FCityHandle> Existing;
		World.GetCities().GetCitiesOf(Civ, Existing);

		if (Existing.Num() > 0)
		{
			const FCivilization* CivData = World.GetEntities().FindCivilization(Civ);
			if (!CivData || !XWProgress::IsUnlocked(EUnlockType::Other,
				TEXT("FoundMoreCities"), CivData->Progress, World.GetTrees()))
			{
				UE_LOG(LogXWCore, Log,
					TEXT("[XW.World] %s has not researched Code of Laws; cannot found more cities (has %d)."),
					CivData ? *CivData->Name : TEXT("?"), Existing.Num());
				return FCityHandle();
			}
		}
	}

	const FCityHandle City = World.GetCities().FoundCity(TileIndex, Civ, World.GetEntities(), World.GetOccupancyMutable(),
		World.GetMap(), World.GetGrid(), World.CityParams, CityName);

	if (City.IsSet())
	{
		GrantCityCenterAndPalace(World, City);

		// --- 建城的人就是第一任城主（Q-064）---
		//
		//   ⚠️ 必须在这里设，不要留给调用方 —— 城主是城的固有属性，
		//      后续开拓者建城走的也是这一条，不该有第二处写法。
		if (FCity* NewCity = World.GetCities().Find(City))
		{
			NewCity->FoundedTurn = World.GetCurrentTurn();
		}

		if (Founder.IsSet())
		{
			if (FCity* NewCity = World.GetCities().Find(City))
			{
				// 建城的人当场就是城主
				XWGovernor::SetGovernor(World, City, Founder, TEXT("Founded"));
			}
			if (FPerson* F = World.GetEntities().FindPerson(Founder); F && !F->BirthCity.IsSet()) { F->BirthCity = City; }   // 建城的人没有出生的城就记这座
		}

		// 新城不自带安抚物

		// 建城者离开了地图，视野随之改变
		XWVision::RefreshKnowledge(World, Civ);

		{
			FChronicleEntry Entry;   // 编年史：不转 AI 事件，下面已经有「建城」事件
			Entry.Kind = EChronicleKind::CityFounded;
			Entry.City = City;
			Entry.Civ = Civ;
			Entry.Person = Founder;
			Entry.SubjectName = CityName;
			if (const FPerson* F = World.GetEntities().FindPerson(Founder)) { Entry.OtherName = F->Name; }
			if (const FPerson* D = World.GetEntities().FindPerson(XWErrands::GetDelegateOf(World, Founder))) { Entry.AgentName = D->Name; }   // 机构经手派的：「某某奉命」
			if (const FCity* C = World.GetCities().Find(City)) { Entry.Tile = C->CenterTile; }
			XWChronicle::Note(World, MoveTemp(Entry), false);
		}

		FWorldEvent Founded;   // 最近发生的事
		Founded.Kind = EWorldEventKind::CityFounded;
		Founded.City = City;
		Founded.Civ = Civ;
		Founded.Person = Founder;
		Founded.SubjectName = CityName;
		XWEvents::Note(World, MoveTemp(Founded));
		const FPerson* By = World.GetEntities().FindPerson(Founder);
		const FCivilization* CivData = World.GetEntities().FindCivilization(Civ);
		UE_LOG(LogXWCore, Log, TEXT("[XW.World] turn %d: %s founded %s at tile %d (%s)"), World.GetCurrentTurn(), By ? *By->Name : TEXT("-"), *CityName, TileIndex, CivData ? *CivData->Name : TEXT("-"));   // 所有建城都过这里（派人建城、始祖建国、开局首都）
	}

	return City;
}
