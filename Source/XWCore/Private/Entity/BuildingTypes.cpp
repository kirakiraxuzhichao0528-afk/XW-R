// Copyright Epic Games, Inc. All Rights Reserved.

#include "Entity/BuildingTypes.h"

#include "Core/XWData.h"
#include "World/ResourceTypes.h"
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
	case EBuildingPlacementResult::MutexConflict:       return XWText::Ptr(TEXT("Enum.EBuildingPlacementResult.MutexConflict"));
	default:                                            return XWText::Ptr(TEXT("Enum.EBuildingPlacementResult.Default"));
	}
}

const TCHAR* GetBuildingAbilityName(EBuildingAbility Ability)
{
	switch (Ability)
	{
	case EBuildingAbility::None:         return XWText::Ptr(TEXT("Enum.EBuildingAbility.None"));
	default:                             return XWText::Ptr(TEXT("Enum.EBuildingAbility.Default"));
	}
}

/** 英文 Id（日语版 T-1a）：数据表、JSON 里认这个；显示名用 GetBuildingAbilityName */
const TCHAR* GetBuildingAbilityId(EBuildingAbility Value)
{
	switch (Value)
	{
	case EBuildingAbility::None: return TEXT("None");
	default: return TEXT("?");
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
		static const TArray<FString> Required = { TEXT("Id"), TEXT("District"), TEXT("Prerequisite"),
			TEXT("MutexGroup"), TEXT("Abilities"), TEXT("Points"), TEXT("Yields"), TEXT("Housing"), TEXT("SpecialistSlots"),
			TEXT("Serenity"), TEXT("LoyaltyPerTurn"), TEXT("CultureAtFullLoyalty"), TEXT("StorageSlots"), TEXT("EffectRange"),
			TEXT("RangedYields"), TEXT("RangedSerenity"), TEXT("ProductionCost"), TEXT("GoldMaintenance"), TEXT("PowerCost"),
			TEXT("PowerOutput"), TEXT("PowerPerFuel"), TEXT("FuelResource"), TEXT("PoweredYields"), TEXT("PoweredSerenity"),
			TEXT("PoweredRangedSerenity"), TEXT("TradeRouteCapacity"), TEXT("GovernorBonus"), TEXT("StrategicCapacityBonus"),
			TEXT("DivinityRecoveryBonus"), TEXT("AngelSlots"), TEXT("SquadCap"), TEXT("RequiresRiver"), TEXT("MaxCraftTier"),
			TEXT("NoGoldPurchase"), TEXT("WallDamageReductionPercent"), TEXT("CharmingNeighborYields"),
			TEXT("BreathtakingNeighborYields"), TEXT("SkillGrades") };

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
			D.MutexGroup = IdCell(Row, C(TEXT("MutexGroup")));
			D.FuelResource = IdCell(Row, C(TEXT("FuelResource")));

			TArray<FString> List;
			XWData::SplitList(T.Get(Row, C(TEXT("Abilities"))), List);
			for (const FString& Name : List)
			{
				bool bFound = false;
				for (int32 Index = 0; Index < (int32)EBuildingAbility::Num; ++Index)
				{
					if (Name == GetBuildingAbilityId((EBuildingAbility)Index)) { D.Abilities.Add((EBuildingAbility)Index); bFound = true; break; }
				}
				if (!bFound) { OutErrors.Add(FString::Printf(TEXT("%s no ability \"%s\""), *T.Where(Row, TEXT("Abilities")), *Name)); }
			}
			XWData::SplitList(T.Get(Row, C(TEXT("Points"))), List);
			for (const FString& Item : List)
			{
				FString PointId, Number;
				if (!Item.Split(TEXT(" "), &PointId, &Number, ESearchCase::CaseSensitive, ESearchDir::FromEnd) || !Number.IsNumeric())
				{
					OutErrors.Add(FString::Printf(TEXT("%s must be \"<point Id> <value>\", got \"%s\""), *T.Where(Row, TEXT("Points")), *Item));
					continue;
				}
				D.PointsPerTurn.Add({ FName(*PointId.TrimStartAndEnd()), FCString::Atof(*Number) });
			}

			XWData::ParseYieldsCell(T, Row, C(TEXT("Yields")), D.Yields, OutErrors);
			XWData::ParseYieldsCell(T, Row, C(TEXT("RangedYields")), D.RangedYields, OutErrors);
			XWData::ParseYieldsCell(T, Row, C(TEXT("PoweredYields")), D.PoweredYields, OutErrors);
			XWData::ParseYieldsCell(T, Row, C(TEXT("CharmingNeighborYields")), D.CharmingNeighborYields, OutErrors);
			XWData::ParseYieldsCell(T, Row, C(TEXT("BreathtakingNeighborYields")), D.BreathtakingNeighborYields, OutErrors);

			XWData::ParseFloatOrZero(T, Row, C(TEXT("Housing")), D.Housing, OutErrors);
			XWData::ParseIntOrZero(T, Row, C(TEXT("SpecialistSlots")), D.SpecialistSlots, OutErrors);
			XWData::ParseFloatOrZero(T, Row, C(TEXT("Serenity")), D.Serenity, OutErrors);
			XWData::ParseFloatOrZero(T, Row, C(TEXT("LoyaltyPerTurn")), D.LoyaltyPerTurn, OutErrors);
			XWData::ParseFloatOrZero(T, Row, C(TEXT("CultureAtFullLoyalty")), D.CultureAtFullLoyalty, OutErrors);
			XWData::ParseIntOrZero(T, Row, C(TEXT("StorageSlots")), D.StorageSlots, OutErrors);
			XWData::ParseIntOrZero(T, Row, C(TEXT("EffectRange")), D.EffectRange, OutErrors);
			XWData::ParseFloatOrZero(T, Row, C(TEXT("RangedSerenity")), D.RangedSerenity, OutErrors);
			XWData::ParseFloatOrZero(T, Row, C(TEXT("ProductionCost")), D.ProductionCost, OutErrors);
			XWData::ParseFloatOrZero(T, Row, C(TEXT("GoldMaintenance")), D.GoldMaintenance, OutErrors);
			XWData::ParseIntOrZero(T, Row, C(TEXT("PowerCost")), D.PowerCost, OutErrors);
			XWData::ParseIntOrZero(T, Row, C(TEXT("PowerOutput")), D.PowerOutput, OutErrors);
			XWData::ParseIntOrZero(T, Row, C(TEXT("PowerPerFuel")), D.PowerPerFuel, OutErrors);
			XWData::ParseFloatOrZero(T, Row, C(TEXT("PoweredSerenity")), D.PoweredSerenity, OutErrors);
			XWData::ParseFloatOrZero(T, Row, C(TEXT("PoweredRangedSerenity")), D.PoweredRangedSerenity, OutErrors);
			XWData::ParseIntOrZero(T, Row, C(TEXT("TradeRouteCapacity")), D.TradeRouteCapacity, OutErrors);
			XWData::ParseFloatOrZero(T, Row, C(TEXT("GovernorBonus")), D.GovernorBonus, OutErrors);
			XWData::ParseIntOrZero(T, Row, C(TEXT("StrategicCapacityBonus")), D.StrategicCapacityBonus, OutErrors);
			XWData::ParseFloatOrZero(T, Row, C(TEXT("DivinityRecoveryBonus")), D.DivinityRecoveryBonus, OutErrors);
			XWData::ParseIntOrZero(T, Row, C(TEXT("AngelSlots")), D.AngelSlots, OutErrors);
			XWData::ParseIntOrZero(T, Row, C(TEXT("SquadCap")), D.SquadCap, OutErrors);
			XWData::ParseBoolCell(T, Row, C(TEXT("RequiresRiver")), D.bRequiresRiver, OutErrors);
			int32 Tier = 0;
			if (XWData::ParseIntOrZero(T, Row, C(TEXT("MaxCraftTier")), Tier, OutErrors)) { D.MaxCraftTier = (uint8)FMath::Clamp(Tier, 0, 255); }
			XWData::ParseBoolCell(T, Row, C(TEXT("NoGoldPurchase")), D.bNoGoldPurchase, OutErrors);
			XWData::ParseFloatOrZero(T, Row, C(TEXT("WallDamageReductionPercent")), D.WallDamageReductionPercent, OutErrors);
			XWData::ParseEnumList(T, Row, TEXT("SkillGrades"), &GetSkillGradeId, D.SkillGrades, OutErrors);

			if (OutErrors.Num() == ErrorsBefore)
			{
				Ids.Add(D.Id);
				Out.Add(MoveTemp(D));
			}
		}

		// 表内引用：前置建筑要在表里
		for (const FBuildingDef& D : Out)
		{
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

	/** 跨表：燃料资源要在资源表里 */
	struct FBuildingCheckRegistrar
	{
		FBuildingCheckRegistrar()
		{
			XWData::RegisterCheck(TEXT("Buildings references"), [](TArray<FString>& OutErrors)
			{
				for (const FBuildingDef& D : BuildingStorage())
				{
					if (!D.FuelResource.IsNone() && !XWResources::Find(D.FuelResource))
					{
						OutErrors.Add(FString::Printf(TEXT("%s building \"%s\" fuel \"%s\" is not in the resource table"), BuildingFile, *D.Id.ToString(), *D.FuelResource.ToString()));
					}
				}
			});
		}
	} GBuildingCheck;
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

void GetBuildingsFor(EDistrictType District, TArray<FName>& OutIds)
{
	OutIds.Reset();

	// ⚠️ 按表的顺序遍历，不按哈希 —— 保证 UI 与 AI 每次看到的顺序相同
	for (const FBuildingDef& Def : GetAll())
	{
		if (Def.RequiredDistrict == District)
		{
			OutIds.Add(Def.Id);
		}
	}
}

} // namespace XWBuilding
