// Copyright Epic Games, Inc. All Rights Reserved.

#include "Entity/BuildingTypes.h"

#include "Core/XWData.h"
#include "Core/XWText.h"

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
		static const TArray<FString> Required = { TEXT("Id"), TEXT("Line"), TEXT("Level"), TEXT("MinPop"), TEXT("Effects"),
			TEXT("WorkerSlots"), TEXT("WorkerYields"), TEXT("Craft"), TEXT("ProductionCost"), TEXT("GoldMaintenance"), TEXT("NoGoldPurchase"),
			TEXT("Placement"), TEXT("Only"), TEXT("Tags") };
		static const TArray<FString> Onlys = { TEXT("Capital"), TEXT("FiefSeat") };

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

			D.Line = IdCell(Row, C(TEXT("Line")));
			if (D.Line.IsNone()) { OutErrors.Add(T.Where(Row, TEXT("Line")) + TEXT(" is empty")); }
			XWData::ParseIntOrZero(T, Row, C(TEXT("Level")), D.Level, OutErrors);
			if (D.Level < 1) { OutErrors.Add(T.Where(Row, TEXT("Level")) + TEXT(" must be 1 or more")); }
			XWData::ParseIntOrZero(T, Row, C(TEXT("MinPop")), D.MinPop, OutErrors);
			D.Effects = T.Get(Row, C(TEXT("Effects"))).TrimStartAndEnd();
			D.Craft = IdCell(Row, C(TEXT("Craft")));
			XWData::ParseIntOrZero(T, Row, C(TEXT("WorkerSlots")), D.WorkerSlots, OutErrors);
			XWData::ParseYieldsCell(T, Row, C(TEXT("WorkerYields")), D.WorkerYields, OutErrors);
			XWData::ParseFloatOrZero(T, Row, C(TEXT("ProductionCost")), D.ProductionCost, OutErrors);
			XWData::ParseFloatOrZero(T, Row, C(TEXT("GoldMaintenance")), D.GoldMaintenance, OutErrors);
			XWData::ParseBoolCell(T, Row, C(TEXT("NoGoldPurchase")), D.bNoGoldPurchase, OutErrors);
			D.Placement = T.Get(Row, C(TEXT("Placement"))).TrimStartAndEnd();
			D.Only = IdCell(Row, C(TEXT("Only")));
			if (!D.Only.IsNone() && !Onlys.Contains(D.Only.ToString())) { OutErrors.Add(T.Where(Row, TEXT("Only")) + TEXT(" must be Capital or FiefSeat")); }
			XWData::ParseIdList(T, Row, TEXT("Tags"), D.Tags);

			if (OutErrors.Num() == ErrorsBefore)
			{
				Ids.Add(D.Id);
				Out.Add(MoveTemp(D));
			}
		}

		// 一条线的级要从 1 连着往上，不重号
		TMap<FName, TArray<int32>> Levels;
		for (const FBuildingDef& D : Out) { Levels.FindOrAdd(D.Line).Add(D.Level); }
		TArray<FName> Lines;
		Levels.GetKeys(Lines);
		Lines.Sort(FNameLexicalLess());   // 报错按线名排
		for (FName Line : Lines)
		{
			TArray<int32>& Got = Levels[Line];
			Got.Sort();
			for (int32 I = 0; I < Got.Num(); ++I)
			{
				if (Got[I] != I + 1) { OutErrors.Add(FString::Printf(TEXT("%s line \"%s\" levels must be 1, 2, 3 without gaps or repeats"), BuildingFile, *Line.ToString())); break; }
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
	return Id == Kind;   // 神的特色替换 2026-11-08 删（D3-1），只认自己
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

const FBuildingDef* FindLevel(FName Line, int32 Level)
{
	if (Line.IsNone()) { return nullptr; }
	for (const FBuildingDef& Def : GetAll())
	{
		if (Def.Line == Line && Def.Level == Level) { return &Def; }
	}
	return nullptr;
}

const FBuildingDef* FindNext(FName Id)
{
	const FBuildingDef* Def = Find(Id);
	return Def ? FindLevel(Def->Line, Def->Level + 1) : nullptr;
}

FString GetDistrictName(const FDistrict& District)
{
	const FBuildingDef* Def = XWBuilding::Find(District.Building);
	return Def ? Def->DisplayName : District.Building.ToString();
}

} // namespace XWBuilding
