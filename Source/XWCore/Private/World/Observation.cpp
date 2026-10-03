// Copyright Epic Games, Inc. All Rights Reserved.

#include "World/Observation.h"

#include "Dom/JsonObject.h"
#include "Entity/AttributeTypes.h"
#include "Entity/CityRegistry.h"
#include "Entity/EntityRegistry.h"
#include "Entity/PersonTypes.h"
#include "Policies/CondensedJsonPrintPolicy.h"
#include "Policies/PrettyJsonPrintPolicy.h"
#include "Serialization/JsonSerializer.h"
#include "Serialization/JsonWriter.h"
#include "Vision/CivilizationKnowledge.h"
#include "World/BattleZones.h"
#include "World/Diplomacy.h"
#include "World/ImprovementTypes.h"
#include "World/Items.h"
#include "World/LandmarkTypes.h"
#include "World/NeutralSkillPool.h"
#include "World/ResourceTypes.h"
#include "World/TradeRoutes.h"
#include "World/Treasure.h"
#include "World/XWWorld.h"

namespace XWObserve
{

namespace
{
	/** 对方的内情能看到哪一层：本文明全看（L5）；没文明的人、怪物当 L1 */
	EIntelLayer IntelOn(const FXWWorld& World, FCivilizationHandle Viewer, FCivilizationHandle Target)
	{
		if (!Viewer.IsSet() || !Target.IsSet()) { return EIntelLayer::Geography; }
		return XWDiplomacy::GetIntelLevel(World, Viewer, Target);
	}
}

FPersonObservation ObservePerson(const FXWWorld& World, FPersonHandle Handle)
{
	FPersonObservation Out;
	Out.Turn = World.GetCurrentTurn();
	const FPerson* P = World.GetEntities().FindPerson(Handle);
	if (!P) { return Out; }

	// --- 自己 ---
	FObservedSelf& Me = Out.Self;
	Me.Handle = Handle;
	Me.Name = P->Name;
	Me.Civilization = P->Civilization;
	Me.Rank = P->Rank;
	Me.Divinity = P->GetHeldDivinity();
	Me.DivinityCeiling = P->GetDivinityCeiling();
	for (int32 A = 0; A < (int32)EAttribute::Num; ++A) { Me.Attributes[A] = P->GetEffectiveAttribute((EAttribute)A); }
	for (int32 I = 0; I < 3; ++I) { Me.Equipment[I] = P->EquipSlots[I]; }
	for (int32 I = 0; I < 4; ++I) { Me.Skills[I] = P->SkillSlots[I]; }
	Me.MovementLeft = P->MovementLeft;
	Me.MaxMovement = P->MaxMovement;
	Me.AttacksLeft = P->AttacksLeft;
	Me.bIncapacitated = P->IsIncapacitated();
	Me.Tile = P->IsOnMap() ? P->TileIndex : INDEX_NONE;
	Me.City = P->IsOnMap() ? FCityHandle() : World.GetCities().GetCityOf(Handle);
	Me.PreachCity = P->PreachCity;
	Me.PreachTurns = P->PreachTurns;
	for (const FTreasureSite& Site : World.TreasureSites) { if (Site.Explorer == Handle) { Me.ExploreTile = Site.Tile; } }
	for (const FTradeRoute& Route : World.TradeRoutes) { if (Route.Merchant == Handle) { Me.TradeTarget = Route.TargetCity; } }
	const int32 Zone = XWBattle::FindZoneOf(World, Handle);
	Me.bInBattle = Zone != INDEX_NONE;
	if (Me.bInBattle)
	{
		Me.bMyTurn = XWBattle::IsTurnOf(World, Handle);
		Me.BattleOrder = World.BattleZones[Zone].Order;
	}

	// --- 周围：以自己为圆心，在城里就以城中心 ---
	int32 Center = Me.Tile;
	if (Center == INDEX_NONE)
	{
		const FCity* City = World.GetCities().Find(Me.City);
		Center = City ? City->CenterTile : INDEX_NONE;
	}
	const FCivilizationKnowledge* Knowledge = World.GetKnowledge(P->Civilization);
	const FCivilization* MyCiv = World.GetEntities().FindCivilization(P->Civilization);
	if (Center == INDEX_NONE || !Knowledge || !MyCiv) { return Out; }   // 没文明的人没有认知地图：只知道自己

	TArray<int32> Disk;
	World.GetGrid().GetSpiral(Center, World.AIParams.ObsRadius, Disk);
	Disk.Sort();   // 按格序，确定
	TSet<FCityHandle> SeenCities;
	for (int32 T : Disk)
	{
		if (!Knowledge->IsExplored(T)) { continue; }
		FObservedTile Tile;
		Tile.Tile = T;
		Tile.bVisible = Knowledge->IsVisible(T);
		Tile.Seen = Knowledge->GetBelievedMap().GetTile(T);
		Tile.Terrace = World.GetMap().GetTerrace(T);
		if (const FResourceDefinition* R = Knowledge->GetPerceivedResource(T, MyCiv->Progress)) { Tile.Resource = R->Name; }
		const FCity* Owner = World.GetCities().Find(World.GetCities().GetTileOwner(T));
		if (Tile.bVisible && Owner) { Tile.Owner = Owner->Civilization; }
		if (!Tile.bVisible)
		{
			const FLastKnownOccupant& Memory = Knowledge->GetLastKnownOccupant(T);
			if (Memory.bHasKnowledge) { Tile.RememberedCount = Memory.PersonCount; Tile.RememberedCivilization = Memory.Civilization; }
		}
		Out.Tiles.Add(Tile);

		// 见过的城：城中心见过就算
		if (World.IsCityCenter(T))
		{
			const FCityHandle CityHandle = World.GetCities().GetTileOwner(T);
			const FCity* City = World.GetCities().Find(CityHandle);
			if (City && !SeenCities.Contains(CityHandle))
			{
				SeenCities.Add(CityHandle);
				FObservedCity C;
				C.Handle = CityHandle;
				C.Name = City->Name;
				C.Civilization = City->Civilization;
				C.Tile = T;
				const bool bOwn = City->Civilization == P->Civilization;
				C.bPopulationKnown = bOwn || IntelOn(World, P->Civilization, City->Civilization) >= EIntelLayer::Domestic;
				C.Population = C.bPopulationKnown ? City->Citizens.Num() : 0;
				Out.Cities.Add(C);
			}
		}

		// 正看着的格上的人
		if (!Tile.bVisible) { continue; }
		for (FPersonHandle Other : World.GetOccupancy().GetPeopleAt(T))
		{
			if (Other == Handle) { continue; }
			const FPerson* O = World.GetEntities().FindPerson(Other);
			if (!O) { continue; }
			FObservedPerson Seen;
			Seen.Handle = Other;
			Seen.Name = O->Name;
			Seen.Civilization = O->Civilization;
			Seen.Tile = T;
			Seen.bHostile = XWDiplomacy::AreHostile(World, *P, *O);
			Seen.bDowned = O->IsIncapacitated();
			Seen.bMonster = O->IsMonster();
			const bool bOwn = O->Civilization.IsSet() && O->Civilization == P->Civilization;
			const EIntelLayer Intel = bOwn ? EIntelLayer::Omen : IntelOn(World, P->Civilization, O->Civilization);
			Seen.bRankKnown = Intel >= EIntelLayer::Surface;
			Seen.Rank = Seen.bRankKnown ? O->Rank : ESequenceRank::Mortal;
			Seen.bDivinityKnown = Intel >= EIntelLayer::Domestic;
			Seen.Divinity = Seen.bDivinityKnown ? O->GetHeldDivinity() : 0.0f;
			Out.People.Add(Seen);
		}
	}
	return Out;
}

// --- JSON ---------------------------------------------------------------------

namespace
{
	FString HandleText(int32 Index, int32 Generation) { return FString::Printf(TEXT("%d.%d"), Index, Generation); }

	TSharedRef<FJsonValue> TileValue(const FXWWorld& World, int32 Tile)
	{
		const FHexOffset O = World.GetGrid().ToOffset(Tile);
		TArray<TSharedPtr<FJsonValue>> A = { MakeShared<FJsonValueNumber>(O.Col), MakeShared<FJsonValueNumber>(O.Row) };
		return MakeShared<FJsonValueArray>(A);
	}

	FString CivName(const FXWWorld& World, FCivilizationHandle Civ)
	{
		const FCivilization* C = World.GetEntities().FindCivilization(Civ);
		return C ? C->Name : FString();
	}

	FString CityName(const FXWWorld& World, FCityHandle City)
	{
		const FCity* C = World.GetCities().Find(City);
		return C ? C->Name : FString();
	}

	FString PersonName(const FXWWorld& World, FPersonHandle Person)
	{
		const FPerson* P = World.GetEntities().FindPerson(Person);
		return P ? P->Name : FString();
	}
}

FString ToJson(const FXWWorld& World, const FPersonObservation& Obs, bool bPretty)
{
	TSharedRef<FJsonObject> Root = MakeShared<FJsonObject>();
	Root->SetNumberField(TEXT("turn"), Obs.Turn);

	// 自己
	const FObservedSelf& Me = Obs.Self;
	TSharedRef<FJsonObject> Self = MakeShared<FJsonObject>();
	Self->SetStringField(TEXT("name"), Me.Name);
	Self->SetStringField(TEXT("handle"), HandleText(Me.Handle.Index, Me.Handle.Generation));
	Self->SetStringField(TEXT("civilization"), CivName(World, Me.Civilization));
	Self->SetStringField(TEXT("rank"), GetSequenceRankName(Me.Rank));
	Self->SetNumberField(TEXT("divinity"), Me.Divinity);
	Self->SetNumberField(TEXT("divinityCeiling"), Me.DivinityCeiling);
	TSharedRef<FJsonObject> Attr = MakeShared<FJsonObject>();
	for (int32 A = 0; A < (int32)EAttribute::Num; ++A) { Attr->SetNumberField(GetAttributeName((EAttribute)A), FMath::RoundToFloat(Me.Attributes[A] * 10.0f) / 10.0f); }
	Self->SetObjectField(TEXT("attributes"), Attr);
	TArray<TSharedPtr<FJsonValue>> Equip;
	for (FItemHandle Item : Me.Equipment)
	{
		const FItemInstance* I = World.Items.Find(Item);
		const FItemDef* Def = I ? XWItems::FindDef(I->DefId) : nullptr;
		Equip.Add(MakeShared<FJsonValueString>(Def ? Def->DisplayName : FString()));
	}
	Self->SetArrayField(TEXT("equipment"), Equip);   // 主手 · 副手 · 防具
	TArray<TSharedPtr<FJsonValue>> Skills;
	for (FName Skill : Me.Skills)
	{
		const FNeutralSkillDef* Def = Skill.IsNone() ? nullptr : XWNeutralSkills::FindAny(Skill);
		Skills.Add(MakeShared<FJsonValueString>(Def ? Def->Name : FString()));
	}
	Self->SetArrayField(TEXT("skills"), Skills);
	Self->SetNumberField(TEXT("movementLeft"), Me.MovementLeft);
	Self->SetNumberField(TEXT("maxMovement"), Me.MaxMovement);
	Self->SetNumberField(TEXT("attacksLeft"), Me.AttacksLeft);
	if (Me.bIncapacitated) { Self->SetBoolField(TEXT("downed"), true); }
	if (Me.Tile != INDEX_NONE) { Self->SetField(TEXT("tile"), TileValue(World, Me.Tile)); }
	if (Me.City.IsSet()) { Self->SetStringField(TEXT("inCity"), CityName(World, Me.City)); }
	if (Me.PreachCity.IsSet())
	{
		TSharedRef<FJsonObject> A = MakeShared<FJsonObject>();
		A->SetStringField(TEXT("city"), CityName(World, Me.PreachCity));
		A->SetNumberField(TEXT("turns"), Me.PreachTurns);
		Self->SetObjectField(TEXT("preaching"), A);
	}
	if (Me.ExploreTile != INDEX_NONE) { Self->SetField(TEXT("exploring"), TileValue(World, Me.ExploreTile)); }
	if (Me.TradeTarget.IsSet()) { Self->SetStringField(TEXT("tradingTo"), CityName(World, Me.TradeTarget)); }
	if (Me.bInBattle)
	{
		TSharedRef<FJsonObject> B = MakeShared<FJsonObject>();
		B->SetBoolField(TEXT("myTurn"), Me.bMyTurn);
		TArray<TSharedPtr<FJsonValue>> Order;
		for (FPersonHandle H : Me.BattleOrder) { Order.Add(MakeShared<FJsonValueString>(PersonName(World, H))); }
		B->SetArrayField(TEXT("order"), Order);
		Self->SetObjectField(TEXT("battle"), B);
	}
	Root->SetObjectField(TEXT("self"), Self);

	// 周围的格
	TArray<TSharedPtr<FJsonValue>> Tiles;
	for (const FObservedTile& T : Obs.Tiles)
	{
		TSharedRef<FJsonObject> O = MakeShared<FJsonObject>();
		O->SetField(TEXT("tile"), TileValue(World, T.Tile));
		O->SetStringField(TEXT("seen"), T.bVisible ? TEXT("正看着") : TEXT("记忆中"));
		O->SetStringField(TEXT("terrain"), GetTerrainName(T.Seen.Terrain));
		if (!T.Seen.IsWater())
		{
			O->SetStringField(TEXT("elevation"), GetElevationName(T.Seen.Elevation));
			O->SetNumberField(TEXT("tier"), T.Terrace.Tier);
			if (T.Terrace.HasSlope()) { O->SetNumberField(TEXT("slopeTowards"), T.Terrace.SlopeDir); }
		}
		if (T.Seen.Feature != EFeatureType::None) { O->SetStringField(TEXT("feature"), GetFeatureName(T.Seen.Feature)); }
		if (T.Seen.RiverEdges != 0) { O->SetBoolField(TEXT("river"), true); }
		if (!T.Resource.IsNone()) { O->SetStringField(TEXT("resource"), T.Resource.ToString()); }
		if (const FImprovementDef* Imp = XWImprovements::Find(T.Seen.Improvement))
		{
			O->SetStringField(TEXT("improvement"), Imp->DisplayName);
			if (T.Seen.bImprovementPillaged) { O->SetBoolField(TEXT("pillaged"), true); }
		}
		if (const FLandmarkDef* Landmark = XWLandmarks::Find(T.Seen.Landmark)) { O->SetStringField(TEXT("landmark"), Landmark->DisplayName); }
		if (T.Owner.IsSet()) { O->SetStringField(TEXT("owner"), CivName(World, T.Owner)); }
		if (T.RememberedCount > 0)
		{
			O->SetNumberField(TEXT("rememberedPeople"), T.RememberedCount);
			O->SetStringField(TEXT("rememberedCivilization"), CivName(World, T.RememberedCivilization));
		}
		Tiles.Add(MakeShared<FJsonValueObject>(O));
	}
	Root->SetArrayField(TEXT("tiles"), Tiles);

	// 看得见的人
	TArray<TSharedPtr<FJsonValue>> People;
	for (const FObservedPerson& Seen : Obs.People)
	{
		TSharedRef<FJsonObject> O = MakeShared<FJsonObject>();
		O->SetStringField(TEXT("name"), Seen.Name);
		O->SetStringField(TEXT("handle"), HandleText(Seen.Handle.Index, Seen.Handle.Generation));
		O->SetStringField(TEXT("civilization"), Seen.bMonster ? FString(TEXT("怪物")) : CivName(World, Seen.Civilization));
		O->SetField(TEXT("tile"), TileValue(World, Seen.Tile));
		O->SetBoolField(TEXT("hostile"), Seen.bHostile);
		if (Seen.bDowned) { O->SetBoolField(TEXT("downed"), true); }
		if (Seen.bRankKnown) { O->SetStringField(TEXT("rank"), GetSequenceRankName(Seen.Rank)); }
		if (Seen.bDivinityKnown) { O->SetNumberField(TEXT("divinity"), Seen.Divinity); }
		People.Add(MakeShared<FJsonValueObject>(O));
	}
	Root->SetArrayField(TEXT("people"), People);

	// 见过的城
	TArray<TSharedPtr<FJsonValue>> Cities;
	for (const FObservedCity& C : Obs.Cities)
	{
		TSharedRef<FJsonObject> O = MakeShared<FJsonObject>();
		O->SetStringField(TEXT("name"), C.Name);
		O->SetStringField(TEXT("civilization"), CivName(World, C.Civilization));
		O->SetField(TEXT("tile"), TileValue(World, C.Tile));
		if (C.bPopulationKnown) { O->SetNumberField(TEXT("population"), C.Population); }
		Cities.Add(MakeShared<FJsonValueObject>(O));
	}
	Root->SetArrayField(TEXT("cities"), Cities);

	FString Out;
	if (bPretty)
	{
		const TSharedRef<TJsonWriter<TCHAR, TPrettyJsonPrintPolicy<TCHAR>>> Writer = TJsonWriterFactory<TCHAR, TPrettyJsonPrintPolicy<TCHAR>>::Create(&Out);
		FJsonSerializer::Serialize(Root, Writer);
	}
	else
	{
		const TSharedRef<TJsonWriter<TCHAR, TCondensedJsonPrintPolicy<TCHAR>>> Writer = TJsonWriterFactory<TCHAR, TCondensedJsonPrintPolicy<TCHAR>>::Create(&Out);
		FJsonSerializer::Serialize(Root, Writer);
	}
	return Out;
}

} // namespace XWObserve
