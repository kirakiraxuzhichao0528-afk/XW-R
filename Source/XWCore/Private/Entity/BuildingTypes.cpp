// Copyright Epic Games, Inc. All Rights Reserved.

#include "Entity/BuildingTypes.h"

#include "Core/XWData.h"
#include "Core/XWText.h"

const TCHAR* GetBuildingResultName(EBuildingPlacementResult Result)
{
	switch (Result)
	{
	case EBuildingPlacementResult::Ok:                  return XWText::Ptr(TEXT("Enum.EBuildingPlacementResult.Ok"));
	case EBuildingPlacementResult::UnknownBuilding:     return XWText::Ptr(TEXT("Enum.EBuildingPlacementResult.UnknownBuilding"));
	case EBuildingPlacementResult::InvalidDistrict:     return XWText::Ptr(TEXT("Enum.EBuildingPlacementResult.InvalidDistrict"));
	case EBuildingPlacementResult::WrongDistrictType:   return XWText::Ptr(TEXT("Enum.EBuildingPlacementResult.WrongDistrictType"));
	case EBuildingPlacementResult::AlreadyBuilt:        return XWText::Ptr(TEXT("Enum.EBuildingPlacementResult.AlreadyBuilt"));
	case EBuildingPlacementResult::MissingPrerequisite: return XWText::Ptr(TEXT("Enum.EBuildingPlacementResult.MissingPrerequisite"));
	case EBuildingPlacementResult::NeedsSystem:         return XWText::Ptr(TEXT("Enum.EBuildingPlacementResult.NeedsSystem"));
	default:                                            return XWText::Ptr(TEXT("Enum.EBuildingPlacementResult.Default"));
	}
}

namespace XWBuilding
{

namespace
{
	const TCHAR* BuildingFile = TEXT("Buildings.csv");

	TArray<FBuildingDef>& BuildingStorage()
	{
		static TArray<FBuildingDef> Table;
		return Table;
	}

	bool& BuildingLoaded()
	{
		static bool bLoaded = false;
		return bLoaded;
	}

	/** 读 `Buildings.csv`（2026-09-26 起数据驱动，ER-6-10D D-2；原来写死在这个文件里，靠 Git 兜底） */
	void LoadBuildings(TArray<FString>& OutErrors)
	{
		static const TArray<FString> Required = { TEXT("Id"), TEXT("District"), TEXT("Prerequisite"), TEXT("Effects"),
			TEXT("SpecialistSlots"), TEXT("Craft"), TEXT("ProductionCost"), TEXT("GoldMaintenance"), TEXT("NoGoldPurchase"),
			TEXT("NeighborYields"), TEXT("Tags"), TEXT("Slot"), TEXT("SlotFor"),
			TEXT("UniqueTo"), TEXT("Replaces"), TEXT("Nudge") };

		TArray<FString> Districts;
		for (int32 Index = 0; Index < (int32)EDistrictType::Num; ++Index) { Districts.Add(GetDistrictTypeId((EDistrictType)Index)); }

		TArray<FBuildingDef> Out;
		FXWCsvTable T;
		XWData::LoadCsv(BuildingFile, Required, T, OutErrors);
		auto C = [&T](const TCHAR* Name) { return T.FindColumn(Name); };
		auto IdCell = [&T](int32 Row, int32 Col) { const FString& V = T.Get(Row, Col); return V.IsEmpty() ? FName(NAME_None) : FName(*V); };

		TSet<FName> Ids;
		for (int32 Row = 0; Row < T.Rows.Num(); ++Row)
		{
			const int32 ErrorsBefore = OutErrors.Num();
			FBuildingDef D;
			D.Id = IdCell(Row, C(TEXT("Id")));
			if (D.Id.IsNone()) { OutErrors.Add(T.Where(Row, TEXT("Id")) + TEXT(" is empty")); }
			else if (Ids.Contains(D.Id)) { OutErrors.Add(FString::Printf(TEXT("%s duplicate \"%s\""), *T.Where(Row, TEXT("Id")), *D.Id.ToString())); }
			D.DisplayName = XWData::Text(TEXT("Buildings"), D.Id.ToString(), TEXT("Name"), &OutErrors);

			int32 District = 0;
			if (XWData::ParseChoice(T, Row, C(TEXT("District")), Districts, District, OutErrors)) { D.RequiredDistrict = (EDistrictType)District; }
			D.Prerequisite = IdCell(Row, C(TEXT("Prerequisite")));
			D.Effects = T.Get(Row, C(TEXT("Effects"))).TrimStartAndEnd();
			D.Craft = IdCell(Row, C(TEXT("Craft")));

			XWData::ParseYieldsCell(T, Row, C(TEXT("NeighborYields")), D.NeighborYields, OutErrors);

			XWData::ParseIntOrZero(T, Row, C(TEXT("SpecialistSlots")), D.SpecialistSlots, OutErrors);
			XWData::ParseFloatOrZero(T, Row, C(TEXT("ProductionCost")), D.ProductionCost, OutErrors);
			XWData::ParseFloatOrZero(T, Row, C(TEXT("GoldMaintenance")), D.GoldMaintenance, OutErrors);
			XWData::ParseBoolCell(T, Row, C(TEXT("NoGoldPurchase")), D.bNoGoldPurchase, OutErrors);
			XWData::ParseIdList(T, Row, TEXT("Tags"), D.Tags);
			D.Slot = IdCell(Row, C(TEXT("Slot")));
			D.SlotFor = IdCell(Row, C(TEXT("SlotFor")));
			if (!D.Slot.IsNone() && D.Slot != TEXT("Religion") && D.Slot != TEXT("Polity") && D.Slot != TEXT("Domain"))
			{
				OutErrors.Add(T.Where(Row, TEXT("Slot")) + TEXT(" must be Religion / Polity / Domain"));
			}
			D.UniqueTo = IdCell(Row, C(TEXT("UniqueTo")));
			D.Replaces = IdCell(Row, C(TEXT("Replaces")));
			D.Nudge = T.Get(Row, C(TEXT("Nudge"))).TrimStartAndEnd();
			if (D.UniqueTo.IsNone() != D.Replaces.IsNone())
			{
				OutErrors.Add(T.Where(Row, TEXT("Replaces")) + TEXT(" UniqueTo and Replaces must be filled together"));
			}

			if (OutErrors.Num() == ErrorsBefore)
			{
				Ids.Add(D.Id);
				Out.Add(MoveTemp(D));
			}
		}

		// 表内引用：前置建筑要在表里；神的特色替换的要是同区域的通用楼，一条途径同一种只替换一次
		TSet<FString> Replaced;
		for (const FBuildingDef& D : Out)
		{
			if (!D.Replaces.IsNone())
			{
				const FBuildingDef* Base = Out.FindByPredicate([&D](const FBuildingDef& B) { return B.Id == D.Replaces; });
				if (!Base || !Base->UniqueTo.IsNone() || Base->RequiredDistrict != D.RequiredDistrict)
				{
					OutErrors.Add(FString::Printf(TEXT("%s building \"%s\" replaces \"%s\" which is not a generic building of the same district"), BuildingFile, *D.Id.ToString(), *D.Replaces.ToString()));
				}
				bool bAlready = false;
				Replaced.Add(D.UniqueTo.ToString() + TEXT("/") + D.Replaces.ToString(), &bAlready);
				if (bAlready) { OutErrors.Add(FString::Printf(TEXT("%s pathway \"%s\" replaces \"%s\" twice"), BuildingFile, *D.UniqueTo.ToString(), *D.Replaces.ToString())); }
			}
			if (!D.Prerequisite.IsNone() && !Ids.Contains(D.Prerequisite))
			{
				OutErrors.Add(FString::Printf(TEXT("%s building \"%s\" prerequisite \"%s\" is not in the table"), BuildingFile, *D.Id.ToString(), *D.Prerequisite.ToString()));
			}
		}

		BuildingStorage() = MoveTemp(Out);
		BuildingLoaded() = true;
	}

	FXWDataTableRegistrar GBuildingTable(TEXT("Buildings"), [](TArray<FString>& OutErrors) { LoadBuildings(OutErrors); });
	FXWTextRefreshRegistrar GBuildingText([]() { for (FBuildingDef& D : BuildingStorage()) { D.DisplayName = XWData::Text(TEXT("Buildings"), D.Id.ToString(), TEXT("Name")); } });   // 切语言时重填显示文字（日语版 T-7）

}

const TArray<FBuildingDef>& GetAll()
{
	if (!BuildingLoaded())
	{
		TArray<FString> Errors;
		LoadBuildings(Errors);
		XWData::LogErrors(TEXT("Buildings"), Errors);
	}
	return BuildingStorage();
}

bool IsKind(FName Id, FName Kind)
{
	if (Id == Kind) { return true; }
	if (Id.IsNone() || Kind.IsNone()) { return false; }
	const FBuildingDef* Def = Find(Id);
	return Def && Def->Replaces == Kind;
}

const FBuildingDef* Find(FName Id)
{
	if (Id.IsNone())
	{
		return nullptr;
	}

	for (const FBuildingDef& Def : GetAll())
	{
		if (Def.Id == Id)
		{
			return &Def;
		}
	}
	return nullptr;
}

FName ResolveFor(FName Pathway, FName BuildingId)
{
	if (BuildingId.IsNone() || Pathway.IsNone()) { return BuildingId; }
	for (const FBuildingDef& Other : GetAll())
	{
		if (Other.UniqueTo == Pathway && Other.Replaces == BuildingId) { return Other.Id; }
	}
	return BuildingId;
}

} // namespace XWBuilding
