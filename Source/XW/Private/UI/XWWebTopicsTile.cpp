// Copyright Epic Games, Inc. All Rights Reserved.

// 「看这一格」小卡的话题 `tile`（第一版落地 L9a-14 补），说明见头文件

#include "UI/XWWebTopicsTile.h"
#include "Entity/DistrictRegistry.h"
#include "Entity/LifeStage.h"

#include "Core/XWData.h"
#include "Core/XWText.h"
#include "Entity/CityRegistry.h"
#include "Entity/EntityRegistry.h"
#include "Vision/CivilizationKnowledge.h"
#include "World/Errands.h"
#include "World/Exploration.h"
#include "World/Family.h"
#include "World/ImprovementTypes.h"
#include "World/Improving.h"
#include "World/ResourceTypes.h"
#include "World/XWWorld.h"
#include "World/YieldTypes.h"

TSharedPtr<FJsonObject> XWWebTileTopic::Build(const FXWWorld& World, FCivilizationHandle Civ, int32 Tile, FVector2f At)
{
	const TSharedRef<FJsonObject> O = MakeShared<FJsonObject>();
	const bool bValid = World.GetGrid().IsValidIndex(Tile);
	O->SetBoolField(TEXT("valid"), bValid);
	if (!bValid) { return O; }
	O->SetNumberField(TEXT("tile"), Tile);
	O->SetNumberField(TEXT("atX"), At.X);
	O->SetNumberField(TEXT("atY"), At.Y);
	const FHexOffset Off = World.GetGrid().ToOffset(Tile);
	O->SetStringField(TEXT("title"), XWText::Fmt(TEXT("MapMenu.TileName"), TEXT("Col"), XWText::Int(Off.Col), TEXT("Row"), XWText::Int(Off.Row)));
	const FCivilizationKnowledge* Knowledge = Civ.IsSet() ? World.GetKnowledge(Civ) : nullptr;
	const bool bExplored = !Knowledge || Knowledge->IsExplored(Tile);
	const bool bVisible = !Knowledge || Knowledge->IsVisible(Tile);
	O->SetBoolField(TEXT("explored"), bExplored);
	if (!bExplored) { return O; }

	const FTile& T = World.GetMap().GetTile(Tile);
	const FCivilization* C = Civ.IsSet() ? World.GetEntities().FindCivilization(Civ) : nullptr;
	const FCivilizationProgress* Progress = C ? &C->Progress : nullptr;
	TArray<FString> Terrain = { GetTerrainName(T.Terrain), GetElevationName(T.Elevation) };
	if (T.Feature != EFeatureType::None) { Terrain.Add(GetFeatureName(T.Feature)); }
	O->SetStringField(TEXT("terrain"), FString::Join(Terrain, TEXT(" · ")));
	O->SetStringField(TEXT("yields"), XWData::FormatYields(FYieldTable::GetPlaceholder().ComputeTileYields(World.GetMap(), Tile, Progress)));
	if (T.Resource.IsValid())
	{
		const FResourceDefinition* Def = XWResources::Find(T.Resource);
		if (Def && XWResources::IsVisibleTo(*Def, Progress)) { O->SetStringField(TEXT("resource"), Def->DisplayName); }
	}
	TArray<FString> Water;
	if (FCityRegistry::HasFreshWaterAt(Tile, World.GetMap(), World.GetGrid())) { Water.Add(XWText::Str(TEXT("Demo.FreshWater"))); }
	if (FCityRegistry::IsCoastalAt(Tile, World.GetMap(), World.GetGrid())) { Water.Add(XWText::Str(TEXT("Demo.Coastal"))); }
	O->SetStringField(TEXT("water"), FString::Join(Water, *XWText::Str(TEXT("Common.ListSep"))));

	// 改良（被破坏的标出来）与工地（照地图上「在建 n / 3」）
	if (const FImprovementDef* Imp = T.Improvement.IsValid() ? XWImprovements::Find(T.Improvement) : nullptr)
	{
		O->SetStringField(TEXT("improvement"), T.bImprovementPillaged ? XWText::Fmt(TEXT("Web.Tile.Pillaged"), TEXT("Item"), FText::FromString(Imp->DisplayName)) : Imp->DisplayName);
	}
	const FName Quick = XWImprove::GetQuickWorkKind();
	for (const FErrand& E : World.Errands.List)
	{
		if (E.Status != EErrandStatus::Active || E.Kind == Quick || !XWImprove::IsTileWorkKind(E.Kind) || E.TargetTile != Tile) { continue; }
		const FImprovementDef* Def = XWImprovements::Find(E.Goal);
		const int32 Stage = FMath::Clamp(FMath::FloorToInt(E.Progress / 100.0f * 3.0f) + 1, 1, 3);
		O->SetStringField(TEXT("work"), XWText::Fmt(TEXT("MapLabel.Work"), TEXT("Item"), FText::FromString(Def ? Def->DisplayName : E.Goal.ToString()), TEXT("Stage"), XWText::Int(Stage)));
		break;
	}

	// 归属：哪座城、哪一国
	if (const FCity* City = World.GetCities().Find(World.GetCities().GetTileOwner(Tile)))
	{
		const FCivilization* Owner = World.GetEntities().FindCivilization(City->Civilization);
		O->SetStringField(TEXT("owner"), Owner ? City->Name + TEXT(" · ") + Owner->Name : City->Name);
		O->SetBoolField(TEXT("mine"), City->Civilization == Civ);
		// 岗位（L9c 神授）：本国城的地块 / 有专家岗的区域：现在谁在干、城里能挑的人；挑了就派过去并锁岗
		const FCityHandle CityHandle = World.GetCities().GetTileOwner(Tile);
		const FDistrictHandle DH = World.GetDistricts().GetDistrictAt(Tile);
		const bool bDistrict = DH.IsSet() && World.GetDistricts().GetSpecialistSlots(DH) > 0;
		if (City->Civilization == Civ && Tile != City->CenterTile && (bDistrict || !World.GetMap().GetTile(Tile).IsWater()))
		{
			const TSharedRef<FJsonObject> Post = MakeShared<FJsonObject>();
			Post->SetStringField(TEXT("kind"), bDistrict ? TEXT("district") : TEXT("tile"));
			Post->SetStringField(TEXT("city"), FString::Printf(TEXT("%d.%d"), CityHandle.Index, CityHandle.Generation));
			Post->SetStringField(TEXT("at"), FString::Printf(TEXT("[%d,%d]"), Off.Col, Off.Row));
			TArray<TSharedPtr<FJsonValue>> Now, People;
			auto PersonJson = [&World](FPersonHandle H, const FPerson& P)
			{
				const TSharedRef<FJsonObject> E = MakeShared<FJsonObject>();
				E->SetStringField(TEXT("h"), FString::Printf(TEXT("%d.%d"), H.Index, H.Generation));
				E->SetStringField(TEXT("name"), P.Name);
				E->SetBoolField(TEXT("locked"), P.bPostLocked);
				return MakeShared<FJsonValueObject>(E);
			};
			for (FPersonHandle H : City->Citizens)
			{
				const FPerson* P = World.GetEntities().FindPerson(H);
				if (!P || P->bProtagonist || !XWLifeStage::IsAdult(*P)) { continue; }
				const int32* W = City->WorkAssignments.Find(H);
				const bool bHere = bDistrict ? World.GetDistricts().GetSpecialistDistrict(H) == DH : (W && *W == Tile);
				(bHere ? Now : People).Add(PersonJson(H, *P));
			}
			Post->SetArrayField(TEXT("now"), Now);
			Post->SetArrayField(TEXT("people"), People);
			O->SetObjectField(TEXT("post"), Post);
		}
	}

	// 站着谁（看得见时）
	if (bVisible)
	{
		TArray<TSharedPtr<FJsonValue>> People;
		for (FPersonHandle H : World.GetOccupancy().GetPeopleAt(Tile))
		{
			const FPerson* P = World.GetEntities().FindPerson(H);
			if (!P) { continue; }
			const TSharedRef<FJsonObject> E = MakeShared<FJsonObject>();
			E->SetStringField(TEXT("name"), XWFamily::GetDisplayName(World, H));
			E->SetBoolField(TEXT("mine"), P->Civilization == Civ);
			E->SetBoolField(TEXT("down"), P->IsIncapacitated());
			People.Add(MakeShared<FJsonValueObject>(E));
		}
		O->SetArrayField(TEXT("people"), People);
	}

	// 本国知道的探索点
	if (const FExploreSite* Site = XWExploration::FindSiteAt(World, Tile); Site && XWExploration::IsKnownBy(*Site, Civ))
	{
		O->SetStringField(TEXT("site"), XWExploration::Describe(World, *Site));
		O->SetBoolField(TEXT("siteDone"), Site->bDone);
	}
	return O;
}
