// Copyright Epic Games, Inc. All Rights Reserved.

#include "World/DoctrineSites.h"

#include "Core/XWData.h"
#include "Core/XWParams.h"
#include "Core/XWText.h"
#include "Entity/BuildingTypes.h"
#include "Entity/CityRegistry.h"
#include "Entity/DistrictRegistry.h"
#include "Entity/EntityRegistry.h"
#include "World/Church.h"
#include "World/ImprovementTypes.h"
#include "World/Improving.h"
#include "World/Interests.h"
#include "World/Network.h"
#include "World/Stances.h"
#include "World/XWWorld.h"

const TCHAR* GetConvertSiteResultName(EConvertSiteResult Result)
{
	switch (Result)
	{
	case EConvertSiteResult::Ok:                return XWText::Ptr(TEXT("Enum.EConvertSiteResult.Ok"));
	case EConvertSiteResult::NoCity:            return XWText::Ptr(TEXT("Enum.EConvertSiteResult.NoCity"));
	case EConvertSiteResult::NoChurch:          return XWText::Ptr(TEXT("Enum.EConvertSiteResult.NoChurch"));
	case EConvertSiteResult::NothingToConvert:  return XWText::Ptr(TEXT("Enum.EConvertSiteResult.NothingToConvert"));
	case EConvertSiteResult::AlreadyConverting: return XWText::Ptr(TEXT("Enum.EConvertSiteResult.AlreadyConverting"));
	default:                                    return XWText::Ptr(TEXT("Enum.EConvertSiteResult.Default"));
	}
}

namespace XWDoctrineSites
{

namespace
{
	const FName NudgeReason(TEXT("DoctrineSite"));

	/** 引导的一条：Stance:<立场> · Mood:<心境> · Faith · Gaze · Craft:<技艺>，加多少 */
	struct FNudge
	{
		FName Kind;
		FName Name;
		float Delta = 0.0f;
	};

	bool ParseNudge(const FString& Text, TArray<FNudge>& Out, FString& OutError)
	{
		TArray<FString> Items;
		Text.ParseIntoArray(Items, TEXT(";"));
		for (FString Item : Items)
		{
			Item.TrimStartAndEndInline();
			if (Item.IsEmpty()) { continue; }
			FString Key, Number;
			if (!Item.Split(TEXT(" "), &Key, &Number, ESearchCase::CaseSensitive, ESearchDir::FromEnd) || !Number.TrimStartAndEnd().IsNumeric())
			{
				OutError = Item + TEXT(": write \"<kind> +<number>\"");
				return false;
			}
			FNudge N;
			N.Delta = FCString::Atof(*Number.TrimStartAndEnd());
			FString Kind = Key.TrimStartAndEnd(), Name;
			Kind.Split(TEXT(":"), &Kind, &Name);
			N.Kind = FName(*Kind);
			N.Name = FName(*Name);
			const bool bNamed = Kind == TEXT("Stance") || Kind == TEXT("Mood") || Kind == TEXT("Craft");
			const bool bPlain = Kind == TEXT("Faith") || Kind == TEXT("Gaze");
			if (!(bNamed && !Name.IsEmpty()) && !(bPlain && Name.IsEmpty()))
			{
				OutError = Item + TEXT(": kind must be Stance:<stance> / Mood:<mood> / Craft:<craft> / Faith / Gaze");
				return false;
			}
			Out.Add(N);
		}
		return true;
	}

	/** 解析过的引导（按原文缓存；读表时已经校验过） */
	const TArray<FNudge>& NudgesOf(const FString& Text)
	{
		static TMap<FString, TArray<FNudge>> Cache;
		if (const TArray<FNudge>* Hit = Cache.Find(Text)) { return *Hit; }
		TArray<FNudge> Parsed;
		FString Error;
		ParseNudge(Text, Parsed, Error);
		return Cache.Add(Text, MoveTemp(Parsed));
	}

	struct FNudgeCheckRegistrar
	{
		FNudgeCheckRegistrar()
		{
			XWData::RegisterCheck(TEXT("Doctrine site nudges"), [](TArray<FString>& OutErrors)
			{
				for (const FBuildingDef& B : XWBuilding::GetAll())
				{
					TArray<FNudge> Tmp;
					FString Error;
					if (!B.Nudge.IsEmpty() && !ParseNudge(B.Nudge, Tmp, Error)) { OutErrors.Add(FString::Printf(TEXT("Buildings.csv %s Nudge: %s"), *B.Id.ToString(), *Error)); }
					if (B.Slot == TEXT("Religion") && !XWChurch::IsDoctrine(B.SlotFor)) { OutErrors.Add(FString::Printf(TEXT("Buildings.csv %s SlotFor: a religion-slot building names a doctrine in Doctrines.csv"), *B.Id.ToString())); }
				}
				for (const FImprovementDef& I : XWImprovements::GetAll())
				{
					TArray<FNudge> Tmp;
					FString Error;
					if (!I.Nudge.IsEmpty() && !ParseNudge(I.Nudge, Tmp, Error)) { OutErrors.Add(FString::Printf(TEXT("Improvements.csv %s Nudge: %s"), *I.Id.ToString(), *Error)); }
					if (!I.Doctrine.IsNone() && !XWChurch::IsDoctrine(I.Doctrine)) { OutErrors.Add(FString::Printf(TEXT("Improvements.csv %s Doctrine: not in Doctrines.csv"), *I.Id.ToString())); }
				}
			});
		}
	};
	FNudgeCheckRegistrar GNudgeCheck;

	/** 给这座城里信国教主神的人加一遍 */
	void Apply(FXWWorld& World, const FCity& City, FGodHandle God, const FString& Text)
	{
		const TArray<FNudge>& List = NudgesOf(Text);
		if (List.Num() == 0) { return; }
		TArray<FPersonHandle> Citizens = City.Citizens;   // 加信仰度可能改信，先拷一份
		for (FPersonHandle H : Citizens)
		{
			const FPerson* P = World.GetEntities().FindPerson(H);
			if (!P || P->IsMonster() || P->MainGod != God) { continue; }
			for (const FNudge& N : List)
			{
				if (N.Kind == TEXT("Stance")) { XWNetwork::Add(World, FNetNode::Of(H), N.Name, FNetNode::Of(God), N.Delta, NudgeReason); }
				else if (N.Kind == TEXT("Mood")) { XWNetwork::Add(World, FNetNode::Of(H), N.Name, FNetNode::MakeSelf(), N.Delta, NudgeReason); }
				else if (N.Kind == TEXT("Faith")) { XWStances::AddFaith(World, H, God, N.Delta, NudgeReason); }
				else if (N.Kind == TEXT("Gaze")) { XWNetwork::Add(World, FNetNode::Of(God), TEXT("Gaze"), FNetNode::Of(H), N.Delta, NudgeReason); }
				else if (N.Kind == TEXT("Craft")) { XWInterests::AddProficiency(World, H, N.Name, FMath::RoundToInt(N.Delta)); }
			}
		}
	}

	/** 城里那栋宗教格的建筑（所在区域与它）；没有返回 nullptr */
	FDistrictBuilding* ReligionBuilding(FXWWorld& World, FCityHandle CityHandle)
	{
		TArray<FDistrictHandle> Ds;
		World.GetDistricts().GetDistrictsOf(CityHandle, Ds);
		for (FDistrictHandle H : Ds)
		{
			FDistrict* Di = World.GetDistricts().Find(H);
			for (FDistrictBuilding& B : Di ? Di->Buildings : TArray<FDistrictBuilding>())
			{
				const FBuildingDef* Def = XWBuilding::Find(B.Id);
				if (Def && Def->Slot == TEXT("Religion")) { return &B; }
			}
		}
		return nullptr;
	}

	const FBuildingDef* BuildingFor(FName Doctrine)
	{
		return XWBuilding::GetAll().FindByPredicate([Doctrine](const FBuildingDef& B) { return B.Slot == TEXT("Religion") && B.SlotFor == Doctrine; });
	}
}

EConvertSiteResult CanConvert(const FXWWorld& World, FCityHandle CityHandle)
{
	const FCity* City = World.GetCities().Find(CityHandle);
	if (!City) { return EConvertSiteResult::NoCity; }
	const FName Doctrine = XWChurch::GetStateDoctrine(World, City->Civilization);
	if (Doctrine.IsNone() || !BuildingFor(Doctrine)) { return EConvertSiteResult::NoChurch; }
	if (!City->SiteConvertTo.IsNone()) { return EConvertSiteResult::AlreadyConverting; }
	const FDistrictBuilding* B = ReligionBuilding(const_cast<FXWWorld&>(World), CityHandle);
	const FBuildingDef* Def = B ? XWBuilding::Find(B->Id) : nullptr;
	if (!Def || Def->SlotFor == Doctrine) { return EConvertSiteResult::NothingToConvert; }
	return EConvertSiteResult::Ok;
}

EConvertSiteResult Convert(FXWWorld& World, FCityHandle CityHandle)
{
	const EConvertSiteResult R = CanConvert(World, CityHandle);
	if (R != EConvertSiteResult::Ok) { return R; }
	FCity* City = World.GetCities().Find(CityHandle);
	City->SiteConvertTo = BuildingFor(XWChurch::GetStateDoctrine(World, City->Civilization))->Id;
	City->SiteConvertTurn = World.GetCurrentTurn() + XWParams::Get<FChurchParams>().SiteConvertTurns;
	return EConvertSiteResult::Ok;
}

void TickTurn(FXWWorld& World)
{
	TArray<FCityHandle> Cities;
	World.GetCities().GetAllCities(Cities);
	for (FCityHandle H : Cities)   // 注册表序：确定
	{
		FCity* City = World.GetCities().Find(H);
		if (!City) { continue; }
		if (!City->SiteConvertTo.IsNone() && World.GetCurrentTurn() >= City->SiteConvertTurn)
		{
			if (FDistrictBuilding* B = ReligionBuilding(World, H)) { B->Id = City->SiteConvertTo; }   // 原地换：在同一个区域、同一个位置
			City = World.GetCities().Find(H);
			City->SiteConvertTo = NAME_None;
			City->SiteConvertTurn = 0;
		}
		if (!World.IsPlayerControlled(City->Civilization) && CanConvert(World, H) == EConvertSiteResult::Ok) { Convert(World, H); }   // AI 一律改
	}
}

void TickYear(FXWWorld& World)
{
	TArray<FCityHandle> Cities;
	World.GetCities().GetAllCities(Cities);
	for (FCityHandle H : Cities)
	{
		const FCity* City = World.GetCities().Find(H);
		const FCivilization* Civ = City ? World.GetEntities().FindCivilization(City->Civilization) : nullptr;
		if (!Civ || !Civ->PrimaryGod.IsSet() || XWChurch::GetStateChurch(World, City->Civilization) == INDEX_NONE) { continue; }
		const FGodHandle God = Civ->PrimaryGod;   // 国教就是主神的教会
		const FCity Copy = *City;
		TArray<FDistrictHandle> Ds;
		World.GetDistricts().GetDistrictsOf(H, Ds);
		for (FDistrictHandle D : Ds)
		{
			const FDistrict* Di = World.GetDistricts().Find(D);
			for (const FDistrictBuilding& B : Di ? Di->Buildings : TArray<FDistrictBuilding>())
			{
				const FBuildingDef* Def = XWBuilding::Find(B.Id);
				if (Def && !Def->Nudge.IsEmpty()) { Apply(World, Copy, God, Def->Nudge); }
			}
		}
		TArray<int32> Tiles = Copy.OwnedTiles;
		Tiles.Sort();
		for (int32 T : Tiles)
		{
			const FImprovementDef* Def = XWImprovements::Find(World.GetMap().GetTile(T).GetWorkingImprovement());
			if (Def && !Def->Nudge.IsEmpty()) { Apply(World, Copy, God, Def->Nudge); }
		}
	}
}

void DescribePlaceStats(const FXWWorld& World, TArray<FString>& OutLines)
{
	TArray<const FImprovementDef*> Sites;
	for (const FImprovementDef& D : XWImprovements::GetAll()) { if (!D.Doctrine.IsNone()) { Sites.Add(&D); } }
	TArray<int32> SumFit, SumSpaced;
	SumFit.Init(0, Sites.Num());
	SumSpaced.Init(0, Sites.Num());
	int32 CityCount = 0;
	TArray<FCityHandle> Cities;
	World.GetCities().GetAllCities(Cities);
	for (FCityHandle H : Cities)
	{
		const FCity* City = World.GetCities().Find(H);
		if (!City) { continue; }
		++CityCount;
		TArray<int32> Tiles = City->OwnedTiles;
		Tiles.Sort();
		FString Line = FString::Printf(TEXT("%s (%d tiles):"), *City->Name, Tiles.Num());
		for (int32 I = 0; I < Sites.Num(); ++I)
		{
			const FImprovementDef& Def = *Sites[I];
			TArray<int32> Fit;
			for (int32 T : Tiles)
			{
				const FTile& Tile = World.GetMap().GetTile(T);
				if (Tile.IsWater() || T == City->CenterTile || World.GetDistricts().HasDistrictAt(T) || Tile.Landmark.IsValid()) { continue; }
				if (!Def.MatchesTerrain(Tile.Terrain, Tile.Feature, Tile.Elevation) || !XWImprove::CheckPlacement(World, Def, T)) { continue; }
				Fit.Add(T);
			}
			TArray<int32> Picked;   // 不相邻最多建几个（按格号贪心）
			for (int32 T : Fit) { if (!Picked.ContainsByPredicate([&World, T](int32 P) { return World.GetGrid().GetDistance(P, T) <= 1; })) { Picked.Add(T); } }
			SumFit[I] += Fit.Num();
			SumSpaced[I] += Picked.Num();
			Line += FString::Printf(TEXT(" %s %d/%d"), *Def.Id.ToString(), Fit.Num(), Picked.Num());
		}
		OutLines.Add(Line);
	}
	FString Avg = FString::Printf(TEXT("average over %d cities (fit/spaced):"), CityCount);
	for (int32 I = 0; I < Sites.Num(); ++I)
	{
		Avg += FString::Printf(TEXT(" %s %.1f/%.1f"), *Sites[I]->Id.ToString(), CityCount ? (float)SumFit[I] / CityCount : 0.0f, CityCount ? (float)SumSpaced[I] / CityCount : 0.0f);
	}
	OutLines.Add(Avg);
}

} // namespace XWDoctrineSites
