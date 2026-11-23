// Copyright Epic Games, Inc. All Rights Reserved.

// 观察层：局面转成给大模型看的 JSON（一个人、一座城、一个文明），交易条目的说明

#include "World/Observation.h"
#include "Core/XWDiag.h"
#include "World/Modifiers.h"
#include "World/Era.h"
#include "World/BattleState.h"
#include "World/Governor.h"
#include "World/AppeasementTypes.h"
#include "World/ItemTypes.h"

#include "Dom/JsonObject.h"
#include "Entity/AttributeTypes.h"
#include "Entity/CityRegistry.h"
#include "Entity/EntityRegistry.h"
#include "Entity/PersonTypes.h"
#include "Policies/CondensedJsonPrintPolicy.h"
#include "Policies/PrettyJsonPrintPolicy.h"
#include "Serialization/JsonSerializer.h"
#include "Serialization/JsonWriter.h"
#include "Entity/BuildingTypes.h"
#include "Entity/DistrictRegistry.h"
#include "World/BuildingTiles.h"
#include "Entity/GodTypes.h"
#include "Progress/CivilizationProgress.h"
#include "World/Policies.h"
#include "World/Regime.h"
#include "Progress/ProgressTree.h"
#include "Vision/CivilizationKnowledge.h"
#include "World/BattleZones.h"
#include "World/CityBorders.h"
#include "World/CityDefense.h"
#include "World/CityGrowth.h"
#include "World/Crafting.h"
#include "World/AIRules.h"
#include "World/EquipmentTypes.h"
#include "World/Improving.h"
#include "World/Loyalty.h"
#include "World/ProductionQueue.h"
#include "World/Projects.h"
#include "World/Serenity.h"
#include "World/Wonders.h"
#include "World/Chronicle.h"
#include "World/Combat.h"
#include "World/Diplomacy.h"
#include "World/Relations.h"
#include "World/ImprovementTypes.h"
#include "World/Items.h"
#include "World/LandmarkTypes.h"
#include "World/NeutralSkillPool.h"
#include "World/ResourceTypes.h"
#include "World/SequencePromotion.h"
#include "World/SignatureSkills.h"
#include "World/SkillResearch.h"
#include "World/SkillSlots.h"
#include "World/TradeRoutes.h"
#include "World/Exploration.h"
#include "World/Captives.h"
#include "World/Morale.h"
#include "World/UnitActions.h"
#include "World/XWWorld.h"
#include "World/CityYields.h"
#include "World/Sequence.h"
#include "Core/XWText.h"

namespace XWObserve
{

namespace
{
	FString HandleText(int32 Index, int32 Generation) { return FString::Printf(TEXT("%d.%d"), Index, Generation); }

	/** 「名字（Id）」（文字表 `Prompt.Obs.Paren`） */
	FString ObsParen(const FString& Name, const FString& Id)
	{
		return XWText::StrF(TEXT("Prompt.Obs.Paren"), FFormatNamedArguments{ { TEXT("Name"), FText::FromString(Name) }, { TEXT("Id"), FText::FromString(Id) } });
	}

	/** 「名字（Id）× 数量」 */
	FString ObsParenCount(const FString& Name, const FString& Id, float Count) { return ObsParen(Name, Id) + FString::Printf(TEXT("\xD7 %.0f"), Count); }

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

	FString ItemName(const FXWWorld& World, FItemHandle Item)
	{
		const FItemInstance* I = World.Items.Find(Item);
		const FItemDef* Def = I ? XWItems::FindDef(I->DefId) : nullptr;
		return Def ? Def->DisplayName : FString();
	}

	FString SkillName(FName Skill)
	{
		const FNeutralSkillDef* Def = Skill.IsNone() ? nullptr : XWNeutralSkills::FindAny(Skill);
		return Def ? Def->Name : Skill.ToString();
	}

	/** 候选指令的一句中文说明（给大模型看；下令用同一个对象里的字段） */
	/** 指令里一个 Id 的中文名：按指令种类先猜是哪张表，再挨个表查；查不到返回空串（给大模型列候选要看得懂） */
	FString IdDisplayName(const FXWWorld& World, const FXWCommand& C, FName Id)
	{
		if (C.Verb == ECommandVerb::Improve) { if (const FImprovementDef* D = XWImprovements::Find(Id)) { return D->DisplayName; } }
		if (C.Verb == ECommandVerb::ExploreSite) { if (const FLandmarkDef* D = XWLandmarks::Find(Id)) { return D->DisplayName; } }
		if (C.Verb == ECommandVerb::SlotSkill)
		{
			const FString Skill = SkillName(Id);
			if (Skill != Id.ToString()) { return Skill; }
		}
		if (const FProgressNode* N = World.GetTrees().FindNode(Id)) { return N->DisplayName; }
		if (const FWonderDef* D = XWWonder::Find(Id)) { return D->DisplayName; }
		if (const FBuildingDef* D = XWBuilding::Find(Id)) { return D->DisplayName; }
		if (const FProjectDef* D = XWProject::Find(Id)) { return D->DisplayName; }
		if (const FRegimeDef* D = XWRegime::Find(Id)) { return D->DisplayName; }
		if (const FEquipmentDef* D = XWEquipment::Find(Id)) { return D->Name; }
		if (const FResourceDefinition* D = XWResources::Find(Id)) { return D->DisplayName; }
		if (const FImprovementDef* D = XWImprovements::Find(Id)) { return D->DisplayName; }
		return FString();
	}

	FString IdText(const FXWWorld& World, const FXWCommand& C, FName Id)
	{
		const FString Name = IdDisplayName(World, C, Id);
		return Name.IsEmpty() ? Id.ToString() : ObsParen(*Name, *Id.ToString());
	}

	/** 献上：献谁 / 献什么，当场完成，理性全额归神 */
	FString DescribeSacrifice(const FXWWorld& World, const FXWCommand& C)
	{
		FString VictimText = PersonName(World, C.Target);
		if (const FItemInstance* Item = World.Items.Find(C.Item))
		{
			const FItemDef* ItemDef = XWItems::FindDef(Item->DefId);
			VictimText = ItemDef ? ItemDef->DisplayName : Item->DefId.ToString();
		}
		return XWText::StrF(TEXT("Prompt.Obs.Sacrifice"), FFormatNamedArguments{ { TEXT("Victim"), FText::FromString(VictimText) } });
	}

	FString Describe(const FXWWorld& World, const FXWCommand& C)
	{
		if (C.Verb == ECommandVerb::Sacrifice) { return DescribeSacrifice(World, C); }
		FString S = GetCommandVerbName(C.Verb);
		if (World.GetGrid().IsValidIndex(C.Tile))
		{
			const FHexOffset O = World.GetGrid().ToOffset(C.Tile);
			S += FString::Printf(TEXT(" [%d, %d]"), O.Col, O.Row);
		}
		if (C.Target.IsSet()) { S += TEXT(" ") + PersonName(World, C.Target); }
		if (C.City.IsSet()) { S += TEXT(" ") + CityName(World, C.City); }
		if (C.Item.IsSet()) { S += TEXT(" ") + ItemName(World, C.Item); }
		if (!C.Id.IsNone()) { S += TEXT(" ") + IdText(World, C, C.Id); }
		for (FName Extra : C.Ids) { if (!Extra.IsNone()) { S += TEXT(" ") + IdText(World, C, Extra); } }   // 打造：装备、奇珍
		if (C.Slot != INDEX_NONE) { S += XWText::StrF(TEXT("Prompt.Obs.Slot"), FFormatNamedArguments{ { TEXT("N"), XWText::Int(C.Slot + 1) } }); }
		if (C.TargetCity.IsSet()) { S += TEXT(" → ") + CityName(World, C.TargetCity); }   // 开商路、传教等：去哪座城
		if (C.TargetCiv.IsSet()) { S += XWText::StrF(TEXT("Prompt.Obs.ToCiv"), FFormatNamedArguments{ { TEXT("Civ"), FText::FromString(CivName(World, C.TargetCiv)) } }); }   // 外交：对哪国
		return S;
	}

	float Round1(float V) { return FMath::RoundToFloat(V * 10.0f) / 10.0f; }

	/** 周围的格；Prices 不空时给能买的格标价钱 */
	TArray<TSharedPtr<FJsonValue>> TilesJson(const FXWWorld& World, const TArray<FObservedTile>& InTiles, const TMap<int32, float>* Prices)
	{
		TArray<TSharedPtr<FJsonValue>> Tiles;
		for (const FObservedTile& T : InTiles)
		{
			TSharedRef<FJsonObject> O = MakeShared<FJsonObject>();
			O->SetField(TEXT("tile"), TileValue(World, T.Tile));
			O->SetStringField(TEXT("seen"), XWText::Str(T.bVisible ? TEXT("Prompt.Obs.Visible") : TEXT("Prompt.Obs.Remembered")));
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
			if (const float* Price = Prices ? Prices->Find(T.Tile) : nullptr) { O->SetNumberField(TEXT("buyPrice"), Round1(*Price)); }
			Tiles.Add(MakeShared<FJsonValueObject>(O));
		}
		return Tiles;
	}

	/** 看得见的人；From 是格时给离那一格多远 */
	TArray<TSharedPtr<FJsonValue>> PeopleJson(const FXWWorld& World, const TArray<FObservedPerson>& InPeople, int32 From)
	{
		TArray<TSharedPtr<FJsonValue>> People;
		for (const FObservedPerson& Seen : InPeople)
		{
			TSharedRef<FJsonObject> O = MakeShared<FJsonObject>();
			O->SetStringField(TEXT("name"), Seen.Name);
			O->SetStringField(TEXT("handle"), HandleText(Seen.Handle.Index, Seen.Handle.Generation));
			O->SetStringField(TEXT("civilization"), Seen.bMonster ? XWText::Str(TEXT("Prompt.Obs.Monster")) : CivName(World, Seen.Civilization));
			O->SetField(TEXT("tile"), TileValue(World, Seen.Tile));
			if (From != INDEX_NONE) { O->SetNumberField(TEXT("distance"), World.GetGrid().GetDistance(From, Seen.Tile)); }
			O->SetBoolField(TEXT("hostile"), Seen.bHostile);
			if (Seen.bDowned) { O->SetBoolField(TEXT("downed"), true); }
			if (Seen.bRankKnown) { O->SetStringField(TEXT("rank"), GetSequenceRankName(Seen.Rank)); }
			if (Seen.bDivinityKnown) { O->SetNumberField(TEXT("divinity"), Seen.Divinity); }
			People.Add(MakeShared<FJsonValueObject>(O));
		}
		return People;
	}

	TArray<TSharedPtr<FJsonValue>> CitiesJson(const FXWWorld& World, const TArray<FObservedCity>& InCities)
	{
		TArray<TSharedPtr<FJsonValue>> Cities;
		for (const FObservedCity& C : InCities)
		{
			TSharedRef<FJsonObject> O = MakeShared<FJsonObject>();
			O->SetStringField(TEXT("name"), C.Name);
			O->SetStringField(TEXT("civilization"), CivName(World, C.Civilization));
			O->SetField(TEXT("tile"), TileValue(World, C.Tile));
			if (C.bPopulationKnown) { O->SetNumberField(TEXT("population"), C.Population); }
			Cities.Add(MakeShared<FJsonValueObject>(O));
		}
		return Cities;
	}

	/** 能做的事：每条都能原样下令（去掉下令人与来源，下令方自己填）；Costs 不空时给要花的钱 */
	TArray<TSharedPtr<FJsonValue>> ActionsJson(const FXWWorld& World, const TArray<FXWCommand>& InActions, const TMap<int32, float>* Costs)
	{
		TArray<TSharedPtr<FJsonValue>> Actions;
		for (int32 I = 0; I < InActions.Num(); ++I)
		{
			const FXWCommand& C = InActions[I];
			TSharedRef<FJsonObject> O = XWCommand::ToJsonObject(World, C);
			O->RemoveField(TEXT("Issuer"));
			O->RemoveField(TEXT("Source"));
			O->SetStringField(TEXT("desc"), Describe(World, C));
			if (const float* Cost = Costs ? Costs->Find(I) : nullptr) { O->SetNumberField(TEXT("cost"), Round1(*Cost)); }
			Actions.Add(MakeShared<FJsonValueObject>(O));
		}
		return Actions;
	}

	TArray<TSharedPtr<FJsonValue>> UnavailableJson(const TArray<FObservedUnavailable>& InUnavailable)
	{
		TArray<TSharedPtr<FJsonValue>> Unavailable;
		for (const FObservedUnavailable& U : InUnavailable)
		{
			TSharedRef<FJsonObject> O = MakeShared<FJsonObject>();
			O->SetStringField(TEXT("verb"), U.Verb == ECommandVerb::Num ? FString(TEXT("All")) : FString(GetCommandVerbId(U.Verb)));
			O->SetStringField(TEXT("code"), U.Code);
			O->SetStringField(TEXT("why"), U.Text);
			Unavailable.Add(MakeShared<FJsonValueObject>(O));
		}
		return Unavailable;
	}

	FString Write(const TSharedRef<FJsonObject>& Root, bool bPretty)
	{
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

	TArray<TSharedPtr<FJsonValue>> TileList(const FXWWorld& World, const TArray<int32>& Tiles)
	{
		TArray<TSharedPtr<FJsonValue>> A;
		for (int32 T : Tiles) { A.Add(TileValue(World, T)); }
		return A;
	}

	FString NameAndId(const FString& Name, FName Id) { return ObsParen(Name, Id.ToString()); }

	/** 最近发生的事：结构化参数原样给，种类写中文名 */
	TArray<TSharedPtr<FJsonValue>> EventsJson(const FXWWorld& World, const TArray<FWorldEvent>& Events)
	{
		TArray<TSharedPtr<FJsonValue>> A;
		for (const FWorldEvent& E : Events)
		{
			TSharedRef<FJsonObject> O = MakeShared<FJsonObject>();
			O->SetNumberField(TEXT("turn"), E.Turn);
			O->SetStringField(TEXT("kind"), E.Kind == EWorldEventKind::Chronicle ? FString(GetChronicleKindName(static_cast<EChronicleKind>(E.ChronicleKind))) : FString(GetWorldEventKindName(E.Kind)));
			if (!E.SubjectName.IsEmpty()) { O->SetStringField(TEXT("subject"), E.SubjectName); }
			if (!E.OtherName.IsEmpty()) { O->SetStringField(TEXT("other"), E.OtherName); }
			if (E.City.IsSet()) { O->SetStringField(TEXT("city"), CityName(World, E.City)); }
			if (E.OtherCity.IsSet()) { O->SetStringField(TEXT("otherCity"), CityName(World, E.OtherCity)); }
			if (World.GetGrid().IsValidIndex(E.Tile)) { O->SetField(TEXT("tile"), TileValue(World, E.Tile)); }
			if (!E.Id.IsNone()) { O->SetStringField(TEXT("id"), E.Id.ToString()); }
			if (E.Amount != 0.0f) { O->SetNumberField(TEXT("amount"), Round1(E.Amount)); }
			if (E.Count != 0) { O->SetNumberField(TEXT("count"), E.Count); }
			A.Add(MakeShared<FJsonValueObject>(O));
		}
		return A;
	}
}

/** 一个人的观察 JSON：自己（名字、序列、神性、四维、装备、术式、行动力、处境） */
void PersonJsonSelf(const FXWWorld& World, const FPersonObservation& Obs, const TSharedRef<FJsonObject>& Root)
{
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
	for (int32 A = 0; A < static_cast<int32>(EAttribute::Num); ++A) { Attr->SetNumberField(GetAttributeName(static_cast<EAttribute>(A)), FMath::RoundToFloat(Me.Attributes[A] * 10.0f) / 10.0f); }
	Self->SetObjectField(TEXT("attributes"), Attr);
	TArray<TSharedPtr<FJsonValue>> Equip;
	for (FItemHandle Item : Me.Equipment)
	{
		const FItemInstance* I = World.Items.Find(Item);
		const FItemDef* Def = I ? XWItems::FindDef(I->DefId) : nullptr;
		Equip.Add(MakeShared<FJsonValueString>(Def ? Def->DisplayName : FString()));
	}
	Self->SetArrayField(TEXT("equipment"), Equip);   // 武器 · 防具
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
}

FString ToJson(const FXWWorld& World, const FPersonObservation& Obs, bool bPretty)
{
	TSharedRef<FJsonObject> Root = MakeShared<FJsonObject>();
	Root->SetNumberField(TEXT("turn"), Obs.Turn);

	PersonJsonSelf(World, Obs, Root);

	Root->SetArrayField(TEXT("tiles"), TilesJson(World, Obs.Tiles, nullptr));
	Root->SetArrayField(TEXT("people"), PeopleJson(World, Obs.People, INDEX_NONE));
	Root->SetArrayField(TEXT("cities"), CitiesJson(World, Obs.Cities));
	Root->SetArrayField(TEXT("actions"), ActionsJson(World, Obs.Actions, nullptr));
	Root->SetArrayField(TEXT("unavailable"), UnavailableJson(Obs.Unavailable));
	Root->SetArrayField(TEXT("events"), EventsJson(World, Obs.Events));

	// 组合的部件：决策方挑好再下令
	if (Obs.Promote.bListed)
	{
		TSharedRef<FJsonObject> O = MakeShared<FJsonObject>();
		TArray<TSharedPtr<FJsonValue>> A;
		for (FCityHandle C : Obs.Promote.Cities) { A.Add(MakeShared<FJsonValueString>(CityName(World, C))); }
		O->SetArrayField(TEXT("cities"), A);
		A.Reset();
		for (FName S : Obs.Promote.GodSkills) { A.Add(MakeShared<FJsonValueString>(ObsParen(*SkillName(S), *S.ToString()))); }
		O->SetArrayField(TEXT("godSkills"), A);
		A.Reset();
		for (FItemHandle H : Obs.Promote.Appeasements) { A.Add(MakeShared<FJsonValueString>(ObsParen(*ItemName(World, H), *HandleText(H.Index, H.Generation)))); }
		O->SetArrayField(TEXT("appeasements"), A);
		O->SetNumberField(TEXT("appeasementCount"), Obs.Promote.AppeasementCount);
		Root->SetObjectField(TEXT("promote"), O);
	}
	if (Obs.SlotSkills.Num() > 0)
	{
		TArray<TSharedPtr<FJsonValue>> Slots;
		for (const FSlotSkillParts& Parts : Obs.SlotSkills)
		{
			TSharedRef<FJsonObject> O = MakeShared<FJsonObject>();
			O->SetNumberField(TEXT("slot"), Parts.Slot);
			TArray<TSharedPtr<FJsonValue>> A;
			for (FName S : Parts.Skills) { A.Add(MakeShared<FJsonValueString>(ObsParen(*SkillName(S), *S.ToString()))); }
			O->SetArrayField(TEXT("skills"), A);
			Slots.Add(MakeShared<FJsonValueObject>(O));
		}
		Root->SetArrayField(TEXT("slotSkill"), Slots);
	}
	if (Obs.Trials.Num() > 0)
	{
		TArray<TSharedPtr<FJsonValue>> Trials;
		for (const FTrialParts& Parts : Obs.Trials)
		{
			TSharedRef<FJsonObject> O = MakeShared<FJsonObject>();
			O->SetStringField(TEXT("landmark"), Parts.Landmark.ToString());
			TArray<TSharedPtr<FJsonValue>> A;
			for (FPersonHandle H : Parts.Partners) { A.Add(MakeShared<FJsonValueString>(PersonName(World, H))); }
			O->SetArrayField(TEXT("partners"), A);
			Trials.Add(MakeShared<FJsonValueObject>(O));
		}
		Root->SetArrayField(TEXT("trial"), Trials);
	}

	return Write(Root, bPretty);
}

/** 城的观察 JSON：组合的部件（区域选址、神迹选址、打造），决策方挑好再下令 */
void CityJsonParts(const FXWWorld& World, const FCityObservation& Obs, const FCity* City, const TSharedRef<FJsonObject>& Root)
{
	// 组合的部件：决策方挑好再下令
	TArray<TSharedPtr<FJsonValue>> Sites;
	for (const FPlacementParts& Parts : Obs.DistrictSites)
	{
		TSharedRef<FJsonObject> O = MakeShared<FJsonObject>();
		const FBuildingDef* Def = XWBuilding::Find(Parts.Building);
		O->SetStringField(TEXT("building"), NameAndId(Def ? Def->DisplayName : Parts.Building.ToString(), Parts.Building));
		O->SetArrayField(TEXT("tiles"), TileList(World, Parts.Tiles));
		Sites.Add(MakeShared<FJsonValueObject>(O));
	}
	Root->SetArrayField(TEXT("districtSites"), Sites);
	Sites.Reset();
	for (const FPlacementParts& Parts : Obs.WonderSites)
	{
		TSharedRef<FJsonObject> O = MakeShared<FJsonObject>();
		const FWonderDef* Def = XWWonder::Find(Parts.Wonder);
		O->SetStringField(TEXT("wonder"), Def ? NameAndId(Def->DisplayName, Parts.Wonder) : Parts.Wonder.ToString());
		O->SetArrayField(TEXT("tiles"), TileList(World, Parts.Tiles));
		Sites.Add(MakeShared<FJsonValueObject>(O));
	}
	if (Sites.Num() > 0) { Root->SetArrayField(TEXT("wonderSites"), Sites); }
	if (Obs.Craft.bListed)
	{
		const FCraftParts& Parts = Obs.Craft;
		TSharedRef<FJsonObject> O = MakeShared<FJsonObject>();
		O->SetStringField(TEXT("project"), Parts.Project.ToString());
		TArray<TSharedPtr<FJsonValue>> A;
		for (FName Id : Parts.Equipment)
		{
			const FEquipmentDef* Def = XWEquipment::Find(Id);
			if (!ensureMsgf(Def, TEXT("[XW.Observation] Unknown equipment %s"), *Id.ToString())) { continue; }
			TSharedRef<FJsonObject> E = MakeShared<FJsonObject>();
			E->SetStringField(TEXT("equipment"), NameAndId(Def->Name, Id));
			E->SetNumberField(TEXT("appeasements"), Def->Appeasements);
			E->SetStringField(TEXT("appeasementLeadAttributes"), XWEquipment::DescribePieces(*Def, TEXT(" | ")));   // 每件安抚物要的首项属性
			E->SetNumberField(TEXT("luxuryUnits"), Def->LuxuryUnits);
			E->SetNumberField(TEXT("strategicUnits"), Def->StrategicUnits);
			E->SetNumberField(TEXT("gold"), Round1(XWCrafting::GetGoldCost(Id)));
			A.Add(MakeShared<FJsonValueObject>(E));
		}
		O->SetArrayField(TEXT("equipment"), A);
		A.Reset();
		for (FItemHandle H : Parts.Appeasements) { A.Add(MakeShared<FJsonValueString>(ObsParen(*XWItems::Describe(World, H), *HandleText(H.Index, H.Generation)))); }
		O->SetArrayField(TEXT("appeasements"), A);
		const FCivilization* Civ = City ? World.GetEntities().FindCivilization(City->Civilization) : nullptr;
		for (const TPair<const TCHAR*, const TArray<FName>*>& Side : { TPair<const TCHAR*, const TArray<FName>*>(TEXT("luxuries"), &Parts.Luxuries), TPair<const TCHAR*, const TArray<FName>*>(TEXT("strategics"), &Parts.Strategics) })
		{
			A.Reset();
			for (FName Id : *Side.Value)
			{
				const FResourceDefinition* Def = XWResources::Find(Id);
				A.Add(MakeShared<FJsonValueString>(ObsParenCount(Def ? *Def->DisplayName : *Id.ToString(), *Id.ToString(), Civ ? Civ->GetStockpile(Id) : 0.0f)));
			}
			O->SetArrayField(Side.Key, A);
		}
		Root->SetObjectField(TEXT("craft"), O);
	}
}

/** 城的观察 JSON：本城（产出、国库、队列、项目、区域、城防、城库） */
void CityJsonSelf(const FXWWorld& World, const FCityObservation& Obs, const FCity* City, const TSharedRef<FJsonObject>& Root)
{
	// 本城
	TSharedRef<FJsonObject> Me = MakeShared<FJsonObject>();
	if (City)
	{
		Me->SetStringField(TEXT("name"), City->Name);
		Me->SetStringField(TEXT("civilization"), CivName(World, City->Civilization));
		if (City->bIsCapital) { Me->SetBoolField(TEXT("capital"), true); }
		Me->SetField(TEXT("tile"), TileValue(World, City->CenterTile));
		Me->SetStringField(TEXT("governor"), PersonName(World, XWGovernor::GetGovernor(World, *City)));
	}
	Me->SetStringField(TEXT("issuer"), PersonName(World, Obs.Issuer));
	if (Obs.bIssuerIsKing) { Me->SetBoolField(TEXT("issuerIsKing"), true); }
	Me->SetNumberField(TEXT("population"), Obs.Population);
	Me->SetNumberField(TEXT("food"), Round1(Obs.Food));
	Me->SetNumberField(TEXT("foodNeeded"), Round1(Obs.FoodNeeded));
	Me->SetNumberField(TEXT("housing"), Round1(Obs.Housing));
	if (!Obs.LeaningTo.IsEmpty())   // 倒戈：有人倒向别国才写
	{
		Me->SetStringField(TEXT("leaningTo"), Obs.LeaningTo);
		Me->SetNumberField(TEXT("defectShare"), Round1(Obs.DefectShare * 100.0f));
	}
	if (Obs.ResistShare > 0.0f) { Me->SetNumberField(TEXT("resistShare"), Round1(Obs.ResistShare * 100.0f)); }   // 抵抗者占比
	Me->SetNumberField(TEXT("morale"), Round1(Obs.Morale));
	Me->SetStringField(TEXT("moraleLevel"), Obs.SerenityLevel);
	TSharedRef<FJsonObject> Yields = MakeShared<FJsonObject>();
	for (int32 Y = 0; Y < static_cast<int32>(EYieldType::Num); ++Y) { Yields->SetNumberField(GetYieldName(static_cast<EYieldType>(Y)), Round1(Obs.Yields.Get(static_cast<EYieldType>(Y)))); }
	Me->SetObjectField(TEXT("yields"), Yields);
	TSharedRef<FJsonObject> Treasury = MakeShared<FJsonObject>();
	for (EYieldType Y : { EYieldType::Gold, EYieldType::Divinity }) { Treasury->SetNumberField(GetYieldName(Y), Round1(Obs.Treasury.Get(Y))); }
	Me->SetObjectField(TEXT("treasury"), Treasury);
	TArray<TSharedPtr<FJsonValue>> Queue;
	for (const FProductionItem& Item : Obs.Queue)
	{
		TSharedRef<FJsonObject> O = MakeShared<FJsonObject>();
		O->SetStringField(TEXT("item"), XWProduction::DescribeProduction(Obs.City, Item));
		O->SetNumberField(TEXT("progress"), Round1(Item.AccumulatedProduction));
		O->SetNumberField(TEXT("cost"), Round1(Item.ProductionCost));
		Queue.Add(MakeShared<FJsonValueObject>(O));
	}
	Me->SetArrayField(TEXT("queue"), Queue);
	TArray<TSharedPtr<FJsonValue>> Projects;
	for (const FActiveProject& A : Obs.Projects)
	{
		TSharedRef<FJsonObject> O = MakeShared<FJsonObject>();
		const FProjectDef* Def = XWProject::Find(A.ProjectId);
		O->SetStringField(TEXT("project"), Def ? NameAndId(Def->DisplayName, A.ProjectId) : A.ProjectId.ToString());
		O->SetNumberField(TEXT("turnsDone"), A.TurnsDone);
		if (!A.Target.IsNone()) { O->SetStringField(TEXT("crafting"), A.Target.ToString()); }
		Projects.Add(MakeShared<FJsonValueObject>(O));
	}
	Me->SetArrayField(TEXT("projects"), Projects);
	TArray<TSharedPtr<FJsonValue>> Districts;
	for (FDistrictHandle DH : Obs.Districts)
	{
		const FDistrict* D = World.GetDistricts().Find(DH);
		if (!D) { continue; }
		TSharedRef<FJsonObject> O = MakeShared<FJsonObject>();
		O->SetStringField(TEXT("district"), XWBuilding::GetDistrictName(*D));
		O->SetField(TEXT("tile"), TileValue(World, D->TileIndex));
		if (const FBuildingDef* Def = XWBuilding::Find(D->Building)) { O->SetStringField(TEXT("building"), NameAndId(Def->DisplayName, D->Building)); O->SetNumberField(TEXT("level"), Def->Level); }
		TArray<TSharedPtr<FJsonValue>> A;
		for (FPersonHandle H : D->Workers) { A.Add(MakeShared<FJsonValueString>(PersonName(World, H))); }
		if (A.Num() > 0) { O->SetArrayField(TEXT("specialists"), A); }
		Districts.Add(MakeShared<FJsonValueObject>(O));
	}
	Me->SetArrayField(TEXT("districts"), Districts);
	TSharedRef<FJsonObject> Defense = MakeShared<FJsonObject>();
	Defense->SetBoolField(TEXT("walls"), Obs.bWalls);
	Defense->SetStringField(TEXT("defender"), PersonName(World, Obs.Defender));
	Defense->SetStringField(TEXT("shooter"), PersonName(World, Obs.Shooter));
	Defense->SetBoolField(TEXT("canShoot"), Obs.bCanShoot);
	Me->SetObjectField(TEXT("defense"), Defense);
	TArray<TSharedPtr<FJsonValue>> Vault;
	for (FItemHandle H : Obs.Vault) { Vault.Add(MakeShared<FJsonValueString>(ObsParen(*XWItems::Describe(World, H), *HandleText(H.Index, H.Generation)))); }
	Me->SetArrayField(TEXT("vault"), Vault);
	Root->SetObjectField(TEXT("city"), Me);
}

FString ToJson(const FXWWorld& World, const FCityObservation& Obs, bool bPretty)
{
	TSharedRef<FJsonObject> Root = MakeShared<FJsonObject>();
	Root->SetNumberField(TEXT("turn"), Obs.Turn);
	const FCity* City = World.GetCities().Find(Obs.City);

	CityJsonSelf(World, Obs, City, Root);

	// 市民
	TArray<TSharedPtr<FJsonValue>> Citizens;
	for (const FObservedCitizen& C : Obs.Citizens)
	{
		TSharedRef<FJsonObject> O = MakeShared<FJsonObject>();
		O->SetStringField(TEXT("name"), C.Name);
		O->SetStringField(TEXT("handle"), HandleText(C.Handle.Index, C.Handle.Generation));
		O->SetStringField(TEXT("rank"), GetSequenceRankName(C.Rank));
		O->SetNumberField(TEXT("divinity"), Round1(C.Divinity));
		if (C.WorkTile != INDEX_NONE) { O->SetField(TEXT("works"), TileValue(World, C.WorkTile)); }
		if (const FDistrict* D = World.GetDistricts().Find(C.SpecialistAt)) { O->SetStringField(TEXT("specialistAt"), XWBuilding::GetDistrictName(*D)); }
		Citizens.Add(MakeShared<FJsonValueObject>(O));
	}
	Root->SetArrayField(TEXT("citizens"), Citizens);

	Root->SetArrayField(TEXT("tiles"), TilesJson(World, Obs.Tiles, &Obs.TilePrices));
	Root->SetArrayField(TEXT("people"), PeopleJson(World, Obs.People, City ? City->CenterTile : INDEX_NONE));
	Root->SetArrayField(TEXT("cities"), CitiesJson(World, Obs.Cities));
	Root->SetArrayField(TEXT("actions"), ActionsJson(World, Obs.Actions, &Obs.ActionCosts));
	Root->SetArrayField(TEXT("unavailable"), UnavailableJson(Obs.Unavailable));
	Root->SetArrayField(TEXT("events"), EventsJson(World, Obs.Events));
	TArray<TSharedPtr<FJsonValue>> KingOrders;
	for (const FCommandLogEntry& Entry : Obs.KingOrders)
	{
		TSharedRef<FJsonObject> O = MakeShared<FJsonObject>();
		O->SetStringField(TEXT("verb"), GetCommandVerbId(Entry.Verb));
		O->SetBoolField(TEXT("ok"), Entry.Result.bOk);
		if (!Entry.Result.bOk) { O->SetStringField(TEXT("code"), Entry.Result.Code); O->SetStringField(TEXT("why"), Entry.Result.Text); }
		TSharedPtr<FJsonObject> Parsed;
		if (FJsonSerializer::Deserialize(TJsonReaderFactory<>::Create(Entry.Command), Parsed) && Parsed.IsValid()) { O->SetObjectField(TEXT("command"), Parsed); }
		KingOrders.Add(MakeShared<FJsonValueObject>(O));
	}
	Root->SetArrayField(TEXT("kingOrders"), KingOrders);

	CityJsonParts(World, Obs, City, Root);
	return Write(Root, bPretty);
}

namespace
{
	FString GodName(const FXWWorld& World, FGodHandle God)
	{
		const FGod* G = World.GetGods().Find(God);
		return G ? G->Name : FString();
	}

	TSharedRef<FJsonObject> OpinionJson(const FXWWorld& World, const FOpinionBreakdown& B)
	{
		TSharedRef<FJsonObject> O = MakeShared<FJsonObject>();
		O->SetNumberField(TEXT("total"), Round1(B.Total));
		O->SetStringField(TEXT("level"), XWDiplomacy::GetOpinionLevelName(World, B.Total));
		TSharedRef<FJsonObject> Parts = MakeShared<FJsonObject>();
		if (B.Goodwill != 0.0f) { Parts->SetNumberField(TEXT("Goodwill"), Round1(B.Goodwill)); }   // 恩、怨
		if (B.Grievance != 0.0f) { Parts->SetNumberField(TEXT("Grievance"), Round1(-B.Grievance)); }
		for (int32 I = 0; I < static_cast<int32>(EOpinionSource::Num); ++I)
		{
			if (B.Contributions[I] != 0.0f) { Parts->SetNumberField(GetOpinionSourceName(static_cast<EOpinionSource>(I)), Round1(B.Contributions[I])); }
		}
		O->SetObjectField(TEXT("parts"), Parts);
		return O;
	}

	TSharedRef<FJsonObject> YieldsJson(const FYields& Y, bool bTreasuryOnly)
	{
		TSharedRef<FJsonObject> O = MakeShared<FJsonObject>();
		if (bTreasuryOnly)
		{
			for (EYieldType T : { EYieldType::Gold, EYieldType::Divinity }) { O->SetNumberField(GetYieldName(T), Round1(Y.Get(T))); }
		}
		else
		{
			for (int32 T = 0; T < static_cast<int32>(EYieldType::Num); ++T) { O->SetNumberField(GetYieldName(static_cast<EYieldType>(T)), Round1(Y.Get(static_cast<EYieldType>(T)))); }
		}
		return O;
	}

	FString NodeName(const FXWWorld& World, FName Node)
	{
		if (Node.IsNone()) { return FString(); }
		const FProgressNode* Def = World.GetTrees().FindNode(Node);
		return Def ? NameAndId(Def->DisplayName, Node) : Node.ToString();
	}

	TArray<TSharedPtr<FJsonValue>> StockJson(const TArray<TPair<FName, float>>& Stock)
	{
		TArray<TSharedPtr<FJsonValue>> A;
		for (const TPair<FName, float>& S : Stock)
		{
			const FResourceDefinition* Def = XWResources::Find(S.Key);
			A.Add(MakeShared<FJsonValueString>(ObsParenCount(Def ? *Def->DisplayName : *S.Key.ToString(), *S.Key.ToString(), S.Value)));
		}
		return A;
	}

	FString ItemText(const FXWWorld& World, FItemHandle H)
	{
		return ObsParen(*XWItems::Describe(World, H), *HandleText(H.Index, H.Generation));
	}

	TSharedRef<FJsonObject> DealItemJson(const FXWWorld& World, const FDealItem& D)
	{
		TSharedRef<FJsonObject> O = MakeShared<FJsonObject>();
		const EDealItemKind Kind = static_cast<EDealItemKind>(D.Kind);
		O->SetStringField(TEXT("kind"), GetDealItemKindId(Kind));
		if (Kind == EDealItemKind::Gold || Kind == EDealItemKind::GoldPerTurn || Kind == EDealItemKind::Resource)
		{
			if (D.Amount < 0.0f) { O->SetStringField(TEXT("amount"), XWText::Str(TEXT("Prompt.Obs.Unknown"))); }
			else { O->SetNumberField(TEXT("amount"), D.Amount); }
		}
		if (!D.Id.IsNone())
		{
			const FResourceDefinition* Res = Kind == EDealItemKind::Resource ? XWResources::Find(D.Id) : nullptr;
			O->SetStringField(TEXT("id"), Res ? NameAndId(Res->DisplayName, D.Id) : Kind == EDealItemKind::Blueprint ? NameAndId(SkillName(D.Id), D.Id) : D.Id.ToString());
		}
		if (D.Item.IsSet()) { O->SetStringField(TEXT("item"), ItemText(World, D.Item)); }
		if (D.City.IsSet()) { O->SetStringField(TEXT("city"), CityName(World, D.City)); }
		return O;
	}

	TArray<TSharedPtr<FJsonValue>> DealItemsJson(const FXWWorld& World, const TArray<FDealItem>& Items)
	{
		TArray<TSharedPtr<FJsonValue>> A;
		for (const FDealItem& D : Items) { A.Add(MakeShared<FJsonValueObject>(DealItemJson(World, D))); }
		return A;
	}

	TArray<TSharedPtr<FJsonValue>> OffersJson(const FXWWorld& World, const TArray<TPair<FCivilizationHandle, FDealOffer>>& Offers)
	{
		TArray<TSharedPtr<FJsonValue>> A;
		for (const TPair<FCivilizationHandle, FDealOffer>& P : Offers)
		{
			TSharedRef<FJsonObject> O = MakeShared<FJsonObject>();
			O->SetStringField(TEXT("with"), CivName(World, P.Key));
			O->SetNumberField(TEXT("turn"), P.Value.Turn);
			if (P.Value.bDemand) { O->SetBoolField(TEXT("demand"), true); }
			O->SetArrayField(TEXT("gives"), DealItemsJson(World, P.Value.Gives));
			O->SetArrayField(TEXT("wants"), DealItemsJson(World, P.Value.Wants));
			A.Add(MakeShared<FJsonValueObject>(O));
		}
		return A;
	}

	TSharedRef<FJsonObject> AgreementJson(const FXWWorld& World, FCivilizationHandle With, const FDealAgreement& A)
	{
		TSharedRef<FJsonObject> O = MakeShared<FJsonObject>();
		O->SetStringField(TEXT("with"), CivName(World, With));
		O->SetStringField(TEXT("kind"), GetDealItemKindId(static_cast<EDealItemKind>(A.Kind)));
		if (A.Amount != 0.0f) { O->SetNumberField(TEXT("amount"), A.Amount); }
		O->SetNumberField(TEXT("untilTurn"), A.UntilTurn);
		return O;
	}
}

/** 文明的观察 JSON：别国（各国的关系、情报、国力与可见的内情） */
void CivJsonOthers(const FXWWorld& World, const FCivObservation& Obs, const TSharedRef<FJsonObject>& Root)
{
	// 别国
	TArray<TSharedPtr<FJsonValue>> Others;
	for (const FObservedCiv& C : Obs.Others)
	{
		TSharedRef<FJsonObject> O = MakeShared<FJsonObject>();
		O->SetStringField(TEXT("name"), CivName(World, C.Handle));
		O->SetStringField(TEXT("intel"), GetIntelLayerName(C.Intel));
		O->SetStringField(TEXT("relation"), GetDiplomaticStateName(static_cast<EDiplomaticState>(C.State)));
		if (C.TruceUntil != INDEX_NONE && C.TruceUntil >= Obs.Turn) { O->SetNumberField(TEXT("truceUntil"), C.TruceUntil); }
		if (C.bTheyOfferPeace) { O->SetBoolField(TEXT("theyOfferPeace"), true); }
		if (C.bWeOfferPeace) { O->SetBoolField(TEXT("weOfferPeace"), true); }
		if (C.State == static_cast<uint8>(EDiplomaticState::War)) { O->SetBoolField(TEXT("weDeclared"), C.bWeDeclared); }
		O->SetObjectField(TEXT("myOpinion"), OpinionJson(World, C.MyOpinion));
		if (C.MyFaithFriction != 0.0f) { O->SetNumberField(TEXT("myFaithFriction"), Round1(C.MyFaithFriction)); }
		TArray<TSharedPtr<FJsonValue>> A;
		for (FCityHandle H : C.SeenCities) { A.Add(MakeShared<FJsonValueString>(CityName(World, H))); }
		O->SetArrayField(TEXT("seenCities"), A);
		if (C.bTradeRoute) { O->SetBoolField(TEXT("tradeRoute"), true); }
		if (C.bDelegationSent) { O->SetBoolField(TEXT("delegationSent"), true); }
		if (C.bDelegationReceived) { O->SetBoolField(TEXT("delegationReceived"), true); }
		if (C.Blocked.Num() > 0) { O->SetArrayField(TEXT("blocked"), UnavailableJson(C.Blocked)); }
		if (C.Intel >= EIntelLayer::Surface)
		{
			O->SetStringField(TEXT("king"), PersonName(World, C.King));
			O->SetStringField(TEXT("god"), GodName(World, C.God));
			O->SetObjectField(TEXT("theirOpinion"), OpinionJson(World, C.TheirOpinion));
			O->SetNumberField(TEXT("cityCount"), C.CityCount);
			TArray<TSharedPtr<FJsonValue>> Thirds;
			for (const TPair<FCivilizationHandle, uint8>& T : C.ThirdParties)
			{
				TSharedRef<FJsonObject> X = MakeShared<FJsonObject>();
				X->SetStringField(TEXT("with"), CivName(World, T.Key));
				X->SetStringField(TEXT("relation"), GetDiplomaticStateName(static_cast<EDiplomaticState>(T.Value)));
				Thirds.Add(MakeShared<FJsonValueObject>(X));
			}
			O->SetArrayField(TEXT("relations"), Thirds);
		}
		if (C.Intel >= EIntelLayer::Domestic)
		{
			O->SetObjectField(TEXT("treasury"), YieldsJson(C.Treasury, true));
			TArray<TSharedPtr<FJsonValue>> R;
			for (FName N : C.Research) { if (!N.IsNone()) { R.Add(MakeShared<FJsonValueString>(NodeName(World, N))); } }
			O->SetArrayField(TEXT("research"), R);
			TSharedRef<FJsonObject> Pops = MakeShared<FJsonObject>();
			for (const TPair<FCityHandle, int32>& P : C.CityPopulations) { Pops->SetNumberField(CityName(World, P.Key), P.Value); }
			O->SetObjectField(TEXT("cityPopulations"), Pops);
			O->SetArrayField(TEXT("stockpile"), StockJson(C.Stockpile));
			TArray<TSharedPtr<FJsonValue>> Items;
			for (FItemHandle H : C.TradableItems) { Items.Add(MakeShared<FJsonValueString>(ItemText(World, H))); }
			O->SetArrayField(TEXT("tradableItems"), Items);
		}
		Others.Add(MakeShared<FJsonValueObject>(O));
	}
	Root->SetArrayField(TEXT("others"), Others);
}

/** 文明的观察 JSON：本文明（国库、产出、研究、图纸、存量、城、各阶人数） */
void CivJsonSelf(const FXWWorld& World, const FCivObservation& Obs, const FCivilization* Civ, const TSharedRef<FJsonObject>& Root)
{
	// 本文明
	TSharedRef<FJsonObject> Me = MakeShared<FJsonObject>();
	if (Civ)
	{
		Me->SetStringField(TEXT("name"), Civ->Name);
		Me->SetStringField(TEXT("god"), GodName(World, Civ->PrimaryGod));
		Me->SetStringField(TEXT("capital"), CityName(World, World.GetCities().GetCapitalOf(Obs.Civ)));
	}
	Me->SetStringField(TEXT("king"), PersonName(World, Obs.Issuer));
	Me->SetNumberField(TEXT("era"), Obs.Era);
	Me->SetObjectField(TEXT("treasury"), YieldsJson(Obs.Treasury, true));
	Me->SetObjectField(TEXT("yields"), YieldsJson(Obs.Yields, false));
	Me->SetNumberField(TEXT("warWeariness"), Round1(Obs.WarWeariness));
	TArray<TSharedPtr<FJsonValue>> Research;
	for (int32 T = 0; T < Obs.Research.Num(); ++T)
	{
		TSharedRef<FJsonObject> O = MakeShared<FJsonObject>();
		O->SetStringField(TEXT("tree"), GetProgressTreeName(static_cast<EProgressTree>(T)));
		O->SetStringField(TEXT("node"), NodeName(World, Obs.Research[T]));
		O->SetNumberField(TEXT("invested"), Round1(Obs.ResearchInvested[T]));
		Research.Add(MakeShared<FJsonValueObject>(O));
	}
	Me->SetArrayField(TEXT("research"), Research);
	TArray<TSharedPtr<FJsonValue>> Blueprints;
	for (const FSkillBlueprint& B : Obs.Blueprints)
	{
		Blueprints.Add(MakeShared<FJsonValueString>(NameAndId(SkillName(B.Skill), B.Skill)));   // 拿到就会，不标「已解开」
	}
	Me->SetArrayField(TEXT("blueprints"), Blueprints);
	Me->SetArrayField(TEXT("stockpile"), StockJson(Obs.Stockpile));
	TArray<TSharedPtr<FJsonValue>> Cities;
	for (const FCitySummary& S : Obs.Cities)
	{
		TSharedRef<FJsonObject> O = MakeShared<FJsonObject>();
		const FCity* City = World.GetCities().Find(S.Handle);
		O->SetStringField(TEXT("name"), CityName(World, S.Handle));
		if (City) { O->SetStringField(TEXT("governor"), PersonName(World, XWGovernor::GetGovernor(World, *City))); }
		O->SetNumberField(TEXT("population"), S.Population);
		if (!S.LeaningTo.IsEmpty())
		{
			O->SetStringField(TEXT("leaningTo"), S.LeaningTo);
			O->SetNumberField(TEXT("defectShare"), Round1(S.DefectShare * 100.0f));
		}
		O->SetStringField(TEXT("moraleLevel"), S.SerenityLevel);
		if (S.bEngaged) { O->SetBoolField(TEXT("engaged"), true); }
		if (!S.QueueHead.IsEmpty()) { O->SetStringField(TEXT("building"), S.QueueHead); }
		Cities.Add(MakeShared<FJsonValueObject>(O));
	}
	Me->SetArrayField(TEXT("cities"), Cities);
	TSharedRef<FJsonObject> Ranks = MakeShared<FJsonObject>();
	for (int32 R = 0; R < Obs.RankCounts.Num(); ++R) { if (Obs.RankCounts[R] > 0) { Ranks->SetNumberField(GetSequenceRankName(static_cast<ESequenceRank>(R)), Obs.RankCounts[R]); } }
	Me->SetObjectField(TEXT("people"), Ranks);
	TArray<TSharedPtr<FJsonValue>> NonMortals;
	for (FPersonHandle H : Obs.NonMortals)
	{
		const FPerson* P = World.GetEntities().FindPerson(H);
		if (!P) { continue; }
		TSharedRef<FJsonObject> O = MakeShared<FJsonObject>();
		O->SetStringField(TEXT("name"), P->Name);
		O->SetStringField(TEXT("rank"), GetSequenceRankName(P->Rank));
		if (P->IsOnMap()) { O->SetField(TEXT("tile"), TileValue(World, P->TileIndex)); }
		else { O->SetStringField(TEXT("inCity"), CityName(World, World.GetCities().GetCityOf(H))); }
		NonMortals.Add(MakeShared<FJsonValueObject>(O));
	}
	Me->SetArrayField(TEXT("nonMortals"), NonMortals);
	Root->SetObjectField(TEXT("civilization"), Me);
}

FString ToJson(const FXWWorld& World, const FCivObservation& Obs, bool bPretty)
{
	TSharedRef<FJsonObject> Root = MakeShared<FJsonObject>();
	Root->SetNumberField(TEXT("turn"), Obs.Turn);
	const FCivilization* Civ = World.GetEntities().FindCivilization(Obs.Civ);

	CivJsonSelf(World, Obs, Civ, Root);

	CivJsonOthers(World, Obs, Root);

	// 协议与提议
	TArray<TSharedPtr<FJsonValue>> Agreements;
	for (const FDealAgreement& A : Obs.AgreementsGiven)
	{
		TSharedRef<FJsonObject> O = AgreementJson(World, A.Receiver, A);
		O->SetStringField(TEXT("direction"), XWText::Str(TEXT("Prompt.Obs.Given")));
		Agreements.Add(MakeShared<FJsonValueObject>(O));
	}
	for (const TPair<FCivilizationHandle, FDealAgreement>& P : Obs.AgreementsReceived)
	{
		TSharedRef<FJsonObject> O = AgreementJson(World, P.Key, P.Value);
		O->SetStringField(TEXT("direction"), XWText::Str(TEXT("Prompt.Obs.Received")));
		Agreements.Add(MakeShared<FJsonValueObject>(O));
	}
	Root->SetArrayField(TEXT("agreements"), Agreements);
	Root->SetArrayField(TEXT("offersToMe"), OffersJson(World, Obs.OffersToMe));
	Root->SetArrayField(TEXT("offersFromMe"), OffersJson(World, Obs.OffersFromMe));

	Root->SetArrayField(TEXT("actions"), ActionsJson(World, Obs.Actions, nullptr));
	Root->SetArrayField(TEXT("unavailable"), UnavailableJson(Obs.Unavailable));
	Root->SetArrayField(TEXT("events"), EventsJson(World, Obs.Events));

	// 组合的部件
	TArray<TSharedPtr<FJsonValue>> DealParts;
	for (const FDealParts& Parts : Obs.DealParts)
	{
		TSharedRef<FJsonObject> O = MakeShared<FJsonObject>();
		O->SetStringField(TEXT("with"), CivName(World, Parts.Partner));
		O->SetArrayField(TEXT("canGive"), DealItemsJson(World, Parts.CanGive));
		O->SetArrayField(TEXT("canAsk"), DealItemsJson(World, Parts.CanAsk));
		DealParts.Add(MakeShared<FJsonValueObject>(O));
	}
	Root->SetArrayField(TEXT("dealParts"), DealParts);
	return Write(Root, bPretty);
}

FString DescribeDealItem(const FXWWorld& World, const FDealItem& Item)
{
	const TSharedRef<FJsonObject> O = DealItemJson(World, Item);
	FString Out = O->GetStringField(TEXT("kind"));
	FString Text;
	double Amount = 0.0;
	if (O->TryGetNumberField(TEXT("amount"), Amount)) { Out += FString::Printf(TEXT(" %g"), Amount); }
	else if (O->TryGetStringField(TEXT("amount"), Text)) { Out += TEXT(" ") + Text; }
	for (const TCHAR* Key : { TEXT("id"), TEXT("item"), TEXT("city") })
	{
		if (O->TryGetStringField(Key, Text)) { Out += TEXT(" ") + Text; }
	}
	return Out;
}

} // namespace XWObserve
