// Copyright Epic Games, Inc. All Rights Reserved.

#include "World/ResourceTypes.h"
#include "Progress/CivilizationProgress.h"
#include "Core/XWData.h"
#include "Core/XWText.h"
#include "World/XWWorld.h"
#include "World/Modifiers.h"
#include "Entity/EntityRegistry.h"

const TCHAR* GetResourceClassName(EResourceClass Class)
{
	switch (Class)
	{
	case EResourceClass::Bonus:       return XWText::Ptr(TEXT("Enum.EResourceClass.Bonus"));
	case EResourceClass::Appeasement: return XWText::Ptr(TEXT("Enum.EResourceClass.Appeasement"));
	case EResourceClass::Strategic:   return XWText::Ptr(TEXT("Enum.EResourceClass.Strategic"));
	case EResourceClass::Luxury:      return XWText::Ptr(TEXT("Enum.EResourceClass.Luxury"));
	default:                          return TEXT("?");
	}
}

/** 英文 Id（日语版 T-1a）：数据表、JSON 里认这个；显示名用 GetResourceClassName */
const TCHAR* GetResourceClassId(EResourceClass Value)
{
	switch (Value)
	{
	case EResourceClass::Bonus: return TEXT("Bonus");
	case EResourceClass::Appeasement: return TEXT("Appeasement");
	case EResourceClass::Strategic: return TEXT("Strategic");
	case EResourceClass::Luxury: return TEXT("Luxury");
	default: return TEXT("?");
	}
}

namespace XWResources
{

namespace
{
	const TCHAR* ResourceFile = TEXT("Resources.csv");

	TArray<FResourceDefinition>& ResourceStorage() { static TArray<FResourceDefinition> T; return T; }
	bool& ResourceLoaded() { static bool b = false; return b; }

	template <typename TEnum>
	bool FindByName(const FString& Text, int32 Count, const TCHAR* (*NameOf)(TEnum), TEnum& Out)
	{
		for (int32 Index = 0; Index < Count; ++Index)
		{
			if (Text == NameOf((TEnum)Index)) { Out = (TEnum)Index; return true; }
		}
		return false;
	}

	/** 「平原+丘陵」「沙漠+泛滥平原」「森林」→ FResourcePlacement（地形、起伏不写 = 不限；地貌不写 = 必须没有地貌） */
	bool ParsePlacement(const FString& Text, FResourcePlacement& Out)
	{
		Out = FResourcePlacement();
		TArray<FString> Parts;
		Text.ParseIntoArray(Parts, TEXT("+"), true);
		for (FString Part : Parts)
		{
			Part.TrimStartAndEndInline();
			if (FindByName<ETerrainType>(Part, (int32)ETerrainType::Num, &GetTerrainId, Out.Terrain)) { continue; }
			if (FindByName<EElevationType>(Part, (int32)EElevationType::Num, &GetElevationId, Out.Elevation)) { continue; }
			if (FindByName<EFeatureType>(Part, (int32)EFeatureType::Num, &GetFeatureId, Out.Feature)) { continue; }
			return false;
		}
		return Parts.Num() > 0;
	}

	/** 读 `Resources.csv`（2026-09-26 起数据驱动，ER-6-10D D-4；原来写死在这个文件里，靠 Git 兜底） */
	void LoadResources(TArray<FString>& OutErrors)
	{
		static const TArray<FString> Required = { TEXT("Id"), TEXT("Class"), TEXT("Weight"), TEXT("Yields"),
			TEXT("StockpilePerTurn"), TEXT("RevealedBy"), TEXT("Serenity"),
			TEXT("Terrains"), TEXT("Features"), TEXT("Elevations"), TEXT("Placements") };
		TArray<FString> Classes;
		for (int32 Index = 0; Index < (int32)EResourceClass::Num; ++Index) { Classes.Add(GetResourceClassId((EResourceClass)Index)); }

		TArray<FResourceDefinition> Out;
		FXWCsvTable T;
		XWData::LoadCsv(ResourceFile, Required, T, OutErrors);
		auto C = [&T](const TCHAR* Name) { return T.FindColumn(Name); };

		TSet<FName> Ids;
		for (int32 Row = 0; Row < T.Rows.Num(); ++Row)
		{
			const int32 Before = OutErrors.Num();
			FResourceDefinition D;
			const FString& Id = T.Get(Row, C(TEXT("Id")));
			D.Name = FName(*Id);
			if (Id.IsEmpty() || Ids.Contains(D.Name)) { OutErrors.Add(FString::Printf(TEXT("%s empty or duplicate \"%s\""), *T.Where(Row, TEXT("Id")), *Id)); }
			D.DisplayName = XWData::Text(TEXT("Resources"), Id, TEXT("Name"), &OutErrors);
			int32 Class = 0;
			if (XWData::ParseChoice(T, Row, C(TEXT("Class")), Classes, Class, OutErrors)) { D.Class = (EResourceClass)Class; }
			XWData::ParseFloat(T, Row, C(TEXT("Weight")), D.Weight, OutErrors);
			XWData::ParseYieldsCell(T, Row, C(TEXT("Yields")), D.Yields, OutErrors);
			XWData::ParseFloatOrZero(T, Row, C(TEXT("StockpilePerTurn")), D.StockpilePerTurn, OutErrors);
			const FString& Reveal = T.Get(Row, C(TEXT("RevealedBy")));
			D.RevealedBy = Reveal.IsEmpty() ? FName(NAME_None) : FName(*Reveal);
			XWData::ParseFloatOrZero(T, Row, C(TEXT("Serenity")), D.Serenity, OutErrors);

			TArray<FString> List;
			XWData::SplitList(T.Get(Row, C(TEXT("Terrains"))), List);
			for (const FString& Name : List)
			{
				ETerrainType V;
				if (FindByName<ETerrainType>(Name, (int32)ETerrainType::Num, &GetTerrainId, V)) { D.AllowedTerrains.Add(V); }
				else { OutErrors.Add(FString::Printf(TEXT("%s no terrain \"%s\""), *T.Where(Row, TEXT("Terrains")), *Name)); }
			}
			XWData::SplitList(T.Get(Row, C(TEXT("Features"))), List);
			for (const FString& Name : List)
			{
				EFeatureType V;
				if (FindByName<EFeatureType>(Name, (int32)EFeatureType::Num, &GetFeatureId, V)) { D.AllowedFeatures.Add(V); }
				else { OutErrors.Add(FString::Printf(TEXT("%s no feature \"%s\""), *T.Where(Row, TEXT("Features")), *Name)); }
			}
			XWData::SplitList(T.Get(Row, C(TEXT("Elevations"))), List);
			for (const FString& Name : List)
			{
				EElevationType V;
				if (FindByName<EElevationType>(Name, (int32)EElevationType::Num, &GetElevationId, V)) { D.AllowedElevations.Add(V); }
				else { OutErrors.Add(FString::Printf(TEXT("%s no elevation \"%s\""), *T.Where(Row, TEXT("Elevations")), *Name)); }
			}
			XWData::SplitList(T.Get(Row, C(TEXT("Placements"))), List);
			for (const FString& Text : List)
			{
				FResourcePlacement P;
				if (ParsePlacement(Text, P)) { D.Placements.Add(P); }
				else { OutErrors.Add(FString::Printf(TEXT("%s bad placement \"%s\" (write terrain+elevation+feature)"), *T.Where(Row, TEXT("Placements")), *Text)); }
			}

			if (OutErrors.Num() == Before) { Ids.Add(D.Name); Out.Add(MoveTemp(D)); }
		}

		// RevealedBy 的跨表校验在星位图那边（`ProgressContent.cpp`，资源表不回头调星位图）；后面时代的写 Later
		ResourceStorage() = MoveTemp(Out);
		ResourceLoaded() = true;
	}

	FXWDataTableRegistrar GResourceTable(TEXT("Resources"), [](TArray<FString>& OutErrors) { LoadResources(OutErrors); });
	FXWTextRefreshRegistrar GResourceText([]() { for (FResourceDefinition& D : ResourceStorage()) { D.DisplayName = XWData::Text(TEXT("Resources"), D.Name.ToString(), TEXT("Name")); } });   // 切语言时重填显示文字（日语版 T-7）
}

const TArray<FResourceDefinition>& GetAll()
{
	if (!ResourceLoaded())
	{
		TArray<FString> Errors;
		LoadResources(Errors);
		XWData::LogErrors(TEXT("Resources"), Errors);
	}
	return ResourceStorage();
}

/**
 * ⚠️ 派生索引，不进存档 —— 与地块占位索引、相邻缓存、解锁反向索引同一套处理。
 */
FName GetLaterRevealId()
{
	static const FName Later(TEXT("Later"));
	return Later;
}

bool IsVisibleTo(const FResourceDefinition& Def, const FCivilizationProgress* Viewer)
{
	if (!Viewer || Def.RevealedBy.IsNone())
	{
		return true;
	}
	if (Def.RevealedBy == GetLaterRevealId())   // 后面时代的资源：还没有星，谁都看不见（L2c）
	{
		return false;
	}
	return Viewer->HasResearched(Def.RevealedBy);
}

const FResourceDefinition* Find(FResourceId Id)
{
	const TArray<FResourceDefinition>& All = GetAll();
	return All.IsValidIndex(Id.AsInt()) ? &All[Id.AsInt()] : nullptr;
}

const FResourceDefinition* Find(FName Name)
{
	static const TMap<FName, int32> Index = []()
	{
		TMap<FName, int32> Map;
		const TArray<FResourceDefinition>& All = GetAll();
		for (int32 i = 0; i < All.Num(); ++i)
		{
			Map.Add(All[i].Name, i);
		}
		return Map;
	}();

	const int32* Found = Index.Find(Name);
	return Found ? &GetAll()[*Found] : nullptr;
}

FResourceId FindId(FName Name)
{
	const TArray<FResourceDefinition>& All = GetAll();
	for (int32 i = 0; i < All.Num(); ++i)
	{
		if (All[i].Name == Name)
		{
			return FResourceId(static_cast<int16>(i));
		}
	}
	return FResourceId();
}

void AddGroundLoot(FXWWorld& World, int32 Tile, FName Resource, int32 Count)
{
	if (Tile == INDEX_NONE || Resource.IsNone() || Count <= 0) { return; }
	FGroundLoot* Pile = World.GroundLoot.FindByPredicate([Tile](const FGroundLoot& L) { return L.Tile == Tile; });
	if (!Pile) { Pile = &World.GroundLoot.AddDefaulted_GetRef(); Pile->Tile = Tile; }
	const int32 I = Pile->Resources.Find(Resource);
	if (I == INDEX_NONE) { Pile->Resources.Add(Resource); Pile->Counts.Add(Count); }
	else { Pile->Counts[I] += Count; }
}

void TickGroundLoot(FXWWorld& World)
{
	for (int32 I = World.GroundLoot.Num() - 1; I >= 0; --I)
	{
		const FGroundLoot& Pile = World.GroundLoot[I];
		FCivilization* Civ = nullptr;
		FString Finder;
		for (FPersonHandle H : World.GetOccupancy().GetPeopleAt(Pile.Tile))   // 谁先站上去归谁（同一格按占格顺序）
		{
			const FPerson* P = World.GetEntities().FindPerson(H);
			if (!P || P->IsMonster() || !P->IsStanding()) { continue; }
			Civ = World.GetEntities().FindCivilization(P->Civilization);
			if (Civ) { Finder = P->Name; break; }
		}
		if (!Civ) { continue; }
		FString Got;
		for (int32 R = 0; R < Pile.Resources.Num(); ++R)
		{
			Civ->ResourceStockpile.FindOrAdd(Pile.Resources[R]) += (float)Pile.Counts[R];
			const FResourceDefinition* Def = Find(Pile.Resources[R]);
			Got += FString::Printf(TEXT("%s%s %d"), Got.IsEmpty() ? TEXT("") : *XWText::Str(TEXT("Common.ListSep")), Def ? *Def->DisplayName : *Pile.Resources[R].ToString(), Pile.Counts[R]);
		}
		UE_LOG(LogTemp, Log, TEXT("[XW] %s at tile %d picked up %s for %s"), *Finder, Pile.Tile, *Got, *Civ->Name);
		World.GroundLoot.RemoveAt(I);
	}
}

} // namespace XWResources

namespace
{
	/** 加成条件「资源」（2.0 落地 B6-15，星「深井矿冶」读）：这一格有这种资源；由资源表登记，效果骨架不回头调这里 */
	bool ResourceTileHas(const FTile& Tile, FName Name)
	{
		const FResourceDefinition* Def = Tile.Resource.IsValid() ? XWResources::Find(Tile.Resource) : nullptr;
		return Def && Def->Name == Name;
	}

	bool ResourceCondHas(const FXWWorld& World, const FModifierTarget& Subject, FName Name)
	{
		return Subject.Tile != INDEX_NONE && ResourceTileHas(World.GetMap().GetTile(Subject.Tile), Name);
	}

	bool ResourceNameExists(FName Name) { return XWResources::Find(Name) != nullptr; }

	FXWModifierConditionRegistrar GResourceCond(TEXT("Resource"), &ResourceCondHas, ModifierRangeBit(EModifierScope::Tile), true, &ResourceNameExists, &ResourceTileHas);
}
