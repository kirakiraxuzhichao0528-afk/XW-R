// Copyright Epic Games, Inc. All Rights Reserved.

#include "Core/XWData.h"
#include "Entity/CityRegistry.h"
#include "World/LandmarkTypes.h"
#include "World/Modifiers.h"
#include "World/XWWorld.h"
#include "Core/XWDiag.h"

/**
 * 天然神迹给城的加成（第一版落地 L5d，效果骨架的提供方「神迹」，来源种类 `Landmark`）：
 * 神迹表 `NaturalWonders.csv` 的 `Modifiers` 列（写法同建筑表的 Effects），领土里有这座神迹的城吃，占几格只算一次。
 * 原来写死在安宁、商路里的两条（白阶泉安宁、泪湖与金骸城通往别国的商路金币）搬到这里；读表放在效果这一层，神迹那边不回头调效果骨架
 */
namespace
{
	TMap<FName, TArray<FModifierEntry>>& LandmarkEntries() { static TMap<FName, TArray<FModifierEntry>> T; return T; }
	bool& LandmarkEntriesLoaded() { static bool b = false; return b; }

	void LoadLandmarkModifiers(TArray<FString>& OutErrors)
	{
		static const TArray<FString> Required = { TEXT("Id"), TEXT("Modifiers") };
		FXWCsvTable T;
		XWData::LoadCsv(TEXT("NaturalWonders.csv"), Required, T, OutErrors);
		TMap<FName, TArray<FModifierEntry>> Out;
		for (int32 Row = 0; Row < T.Rows.Num(); ++Row)
		{
			const FName Id = XWData::ParseIdCell(T, Row, TEXT("Id"));
			TArray<FModifierEntry> Entries;
			FString Error;
			if (!XWModifiers::ParseEntries(T.Get(Row, T.FindColumn(TEXT("Modifiers"))), Entries, Error)) { OutErrors.Add(T.Where(Row, TEXT("Modifiers")) + TEXT(" ") + Error); continue; }
			if (Entries.Num() > 0) { Out.Add(Id, MoveTemp(Entries)); }
		}
		LandmarkEntries() = MoveTemp(Out);
		LandmarkEntriesLoaded() = true;
	}

	FXWDataTableRegistrar GLandmarkModifierTable(TEXT("NaturalWondersModifiers"), [](TArray<FString>& OutErrors) { LoadLandmarkModifiers(OutErrors); });

	void ProvideLandmarkModifiers(const FXWWorld& World, const FModifierTarget& Target, const FModifierQuery& Query, TArray<FModifierHit>& Out)
	{
		XW_DIAG_SCOPE("Mod: Landmarks");   // 性能取样（L9c 加成提速）
		if (Target.Scope != EModifierScope::City) { return; }
		const FCity* City = World.GetCities().Find(Target.City);
		if (!City) { return; }
		if (!LandmarkEntriesLoaded()) { TArray<FString> Errors; LoadLandmarkModifiers(Errors); XWData::LogErrors(TEXT("NaturalWondersModifiers"), Errors); }
		TArray<const FLandmarkDef*, TInlineAllocator<4>> Seen;
		for (int32 T : City->OwnedTiles)   // 领土格序 —— 确定性
		{
			const FLandmarkDef* Def = XWLandmarks::FindAt(World.GetMap(), T);
			const TArray<FModifierEntry>* Entries = Def ? LandmarkEntries().Find(Def->Id) : nullptr;
			if (!Entries || Seen.Contains(Def)) { continue; }
			Seen.Add(Def);
			for (const FModifierEntry& E : *Entries)
			{
				if (!Query.Wants(E.Effect)) { continue; }
				FModifierHit& Hit = Out.AddDefaulted_GetRef();
				Hit.SourceKind = TEXT("Landmark");
				Hit.SourceId = Def->Id;
				if (Query.bNames) { Hit.SourceName = Def->DisplayName; }
				Hit.Entry = E;
			}
		}
	}

	FXWModifierProviderRegistrar GLandmarkModifiers(&ProvideLandmarkModifiers);
}
