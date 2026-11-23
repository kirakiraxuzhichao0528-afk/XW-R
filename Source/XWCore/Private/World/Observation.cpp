// Copyright Epic Games, Inc. All Rights Reserved.

// 观察层：一个人、一座城、一个文明这回合看得到的局面与候选（JSON 在 ObservationJson.cpp，可做的事在 ObservationActions.cpp）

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
#include "World/ObservationActions.h"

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

	/**
	 * 一片区域：见过的格（地形等取认知地图）、见过的城（城中心见过就算）、正看着的格上的人（普通人、城主共用）。
	 * Viewer = 从谁的立场判断敌不敌对、按谁的文明裁剪情报；Skip = 不列的人（自己）
	 */
	void ObserveArea(const FXWWorld& World, const FPerson& Viewer, FPersonHandle Skip, const TArray<int32>& Area,
		TArray<FObservedTile>& OutTiles, TArray<FObservedPerson>& OutPeople, TArray<FObservedCity>& OutCities)
	{
		const FCivilizationKnowledge* Knowledge = World.GetKnowledge(Viewer.Civilization);
		const FCivilization* MyCiv = World.GetEntities().FindCivilization(Viewer.Civilization);
		if (!Knowledge || !MyCiv) { return; }
		TSet<FCityHandle> SeenCities;
		for (int32 T : Area)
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
			OutTiles.Add(Tile);

			// 见过的城：城中心见过就算
			if (XWCityDefense::IsCityCenter(World, T))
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
					const bool bOwn = City->Civilization == Viewer.Civilization;
					C.bPopulationKnown = bOwn || IntelOn(World, Viewer.Civilization, City->Civilization) >= EIntelLayer::Domestic;
					C.Population = C.bPopulationKnown ? City->Citizens.Num() : 0;
					OutCities.Add(C);
				}
			}

			// 正看着的格上的人
			if (!Tile.bVisible) { continue; }
			for (FPersonHandle Other : World.GetOccupancy().GetPeopleAt(T))
			{
				if (Other == Skip) { continue; }
				const FPerson* O = World.GetEntities().FindPerson(Other);
				if (!O) { continue; }
				FObservedPerson Seen;
				Seen.Handle = Other;
				Seen.Name = O->Name;
				Seen.Civilization = O->Civilization;
				Seen.Tile = T;
				Seen.bHostile = XWRelations::AreHostile(World, Viewer, *O);
				Seen.bDowned = O->IsIncapacitated();
				Seen.bMonster = O->IsMonster();
				const bool bOwn = O->Civilization.IsSet() && O->Civilization == Viewer.Civilization;
				const EIntelLayer Intel = bOwn ? EIntelLayer::Omen : IntelOn(World, Viewer.Civilization, O->Civilization);
				Seen.bRankKnown = Intel >= EIntelLayer::Surface;
				Seen.Rank = Seen.bRankKnown ? O->Rank : ESequenceRank::Mortal;
				Seen.bDivinityKnown = Intel >= EIntelLayer::Domestic;
				Seen.Divinity = Seen.bDivinityKnown ? O->GetHeldDivinity() : 0.0f;
				OutPeople.Add(Seen);
			}
		}
	}

	// --- 最近发生的事：按身份过滤 ---

	/** 打斗与破坏：看得见的就知道 */
	bool IsLocalAct(EWorldEventKind Kind)
	{
		switch (Kind)
		{
		case EWorldEventKind::Attacked:
		case EWorldEventKind::Downed:
		case EWorldEventKind::Rescued:
		case EWorldEventKind::Executed:
		case EWorldEventKind::CityAttacked:
		case EWorldEventKind::ImprovementPillaged:
			return true;
		default:
			return false;
		}
	}

	/** 神的变化：全世界都知道 */
	bool IsWorldWide(const FWorldEvent& E)
	{
		if (E.Kind != EWorldEventKind::Chronicle) { return false; }
		return XWChronicle::GetKindInfo(static_cast<EChronicleKind>(E.ChronicleKind)).bWorldWide;   // 种类表的「谁知道」
	}

	void EventsForPerson(const FXWWorld& World, FPersonHandle Me, const FPerson& P, TArray<FWorldEvent>& Out)
	{
		const FCivilizationKnowledge* Knowledge = World.GetKnowledge(P.Civilization);
		for (const FWorldEvent& E : World.RecentEvents)
		{
			const bool bMine = E.Person == Me || E.Other == Me;
			const bool bSeen = IsLocalAct(E.Kind) && Knowledge && World.GetGrid().IsValidIndex(E.Tile) && Knowledge->IsVisible(E.Tile);
			if (bMine || bSeen || IsWorldWide(E)) { Out.Add(E); }
		}
	}

	void EventsForCity(const FXWWorld& World, FCityHandle CityHandle, const FCity& City, TArray<FWorldEvent>& Out)
	{
		const FCivilizationKnowledge* Knowledge = World.GetKnowledge(City.Civilization);
		for (const FWorldEvent& E : World.RecentEvents)
		{
			const bool bMine = E.City == CityHandle || E.OtherCity == CityHandle;
			const bool bNear = IsLocalAct(E.Kind) && Knowledge && World.GetGrid().IsValidIndex(E.Tile) && Knowledge->IsVisible(E.Tile)
				&& World.GetGrid().GetDistance(City.CenterTile, E.Tile) <= World.AIParams.CityObsRadius;
			if (bMine || bNear || IsWorldWide(E)) { Out.Add(E); }
		}
	}

	void EventsForCiv(const FXWWorld& World, FCivilizationHandle Me, const TArray<FCivilizationHandle>& Known, TArray<FWorldEvent>& Out)
	{
		auto KnownAtSurface = [&World, &Known, Me](FCivilizationHandle C)
		{
			return C.IsSet() && Known.Contains(C) && XWDiplomacy::GetIntelLevel(World, Me, C) >= EIntelLayer::Surface;
		};
		for (const FWorldEvent& E : World.RecentEvents)
		{
			bool bShow = false;
			switch (E.Kind)
			{
			case EWorldEventKind::ResearchDone:
			case EWorldEventKind::DealOffered:
			case EWorldEventKind::DealAccepted:
			case EWorldEventKind::DealBroken:
			case EWorldEventKind::AgreementExpired:
			case EWorldEventKind::DelegationArrived:
				bShow = E.Civ == Me || E.OtherCiv == Me;
				break;
			case EWorldEventKind::Built:
			{
				const FCity* City = World.GetCities().Find(E.City);
				bShow = City && City->Civilization == Me;
				break;
			}
			case EWorldEventKind::CityFounded:
				bShow = E.Civ == Me || KnownAtSurface(E.Civ);
				break;
			case EWorldEventKind::Chronicle:
				bShow = E.Civ == Me || E.OtherCiv == Me || IsWorldWide(E) || KnownAtSurface(E.Civ) || KnownAtSurface(E.OtherCiv);
				break;
			default:
				break;
			}
			if (bShow) { Out.Add(E); }
		}
	}

	bool PeaceOffered(const FXWWorld& World, FCivilizationHandle By, FCivilizationHandle Target)
	{
		const FDiplomaticTie* Tie = XWRelations::FindTie(World.GetEntities(), By, Target);
		return Tie && Tie->State == static_cast<uint8>(EDiplomaticState::War) && Tie->PeaceOfferTurn != INDEX_NONE
			&& World.GetCurrentTurn() - Tie->PeaceOfferTurn <= World.DiplomacyParams.PeaceOfferTurns;
	}

	void SortedStockpile(const FCivilization& Civ, TArray<TPair<FName, float>>& Out)
	{
		for (const TPair<FName, float>& S : Civ.ResourceStockpile)
		{
			const FResourceDefinition* Def = S.Value > 0.0f ? XWResources::Find(S.Key) : nullptr;
			if (Def && (Def->Class == EResourceClass::Luxury || Def->Class == EResourceClass::Strategic)) { Out.Add({ S.Key, S.Value }); }
		}
		Out.Sort([](const TPair<FName, float>& A, const TPair<FName, float>& B) { return A.Key.LexicalLess(B.Key); });   // 存量表是哈希表：排个序，确定
	}
}

FPersonObservation ObservePerson(const FXWWorld& World, FPersonHandle Handle)
{
	XW_DIAG_SCOPE("Observe::Person");   // 长跑的分阶段计时
	const XWModifiers::FGetCacheScope ModifierCache;   // 看局面不改世界：同一对象同一项加成只算一次（性能）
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
	for (int32 A = 0; A < static_cast<int32>(EAttribute::Num); ++A) { Me.Attributes[A] = P->GetEffectiveAttribute(static_cast<EAttribute>(A)); }
	for (int32 I = 0; I < FPerson::EquipSlotCount; ++I) { Me.Equipment[I] = P->EquipSlots[I]; }
	for (int32 I = 0; I < FPerson::SkillSlotCount; ++I) { Me.Skills[I] = P->SkillSlots[I]; }
	Me.MovementLeft = P->MovementLeft;
	Me.MaxMovement = P->MaxMovement;
	Me.AttacksLeft = P->AttacksLeft;
	Me.bIncapacitated = P->IsIncapacitated();
	Me.Tile = P->IsOnMap() ? P->TileIndex : INDEX_NONE;
	Me.City = P->IsOnMap() ? FCityHandle() : World.GetCities().GetCityOf(Handle);
	Me.PreachCity = P->PreachCity;
	Me.PreachTurns = P->PreachTurns;
	for (const FLeafSite& Site : World.Exploration.Leaves) { if (Site.Explorer == Handle) { Me.ExploreTile = Site.Tile; } }
	for (const FTradeRoute& Route : World.TradeRoutes) { if (Route.Merchant == Handle) { Me.TradeTarget = Route.TargetCity; } }
	const int32 Zone = XWBattleState::FindZoneOf(World, Handle);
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
	EventsForPerson(World, Handle, *P, Out.Events);
	if (Center == INDEX_NONE || !Knowledge || !MyCiv)   // 没文明的人没有认知地图：只知道自己
	{
		ListPersonActions(World, Handle, *P, Out);
		return Out;
	}

	TArray<int32> Disk;
	World.GetGrid().GetSpiral(Center, World.AIParams.ObsRadius, Disk);
	Disk.Sort();   // 按格序，确定
	ObserveArea(World, *P, Handle, Disk, Out.Tiles, Out.People, Out.Cities);
	ListPersonActions(World, Handle, *P, Out);
	return Out;
}

FCityObservation ObserveCity(const FXWWorld& World, FCityHandle CityHandle)
{
	XW_DIAG_SCOPE("Observe::City");   // 长跑的分阶段计时
	const XWModifiers::FGetCacheScope ModifierCache;   // 看局面不改世界：同一对象同一项加成只算一次（性能）
	FCityObservation Out;
	Out.Turn = World.GetCurrentTurn();
	Out.City = CityHandle;
	const FCity* City = World.GetCities().Find(CityHandle);
	if (!City) { return Out; }

	// 下令的人：在任的城主；空缺或出城时是王（同指令层的权限）
	if (XWGovernor::IsGovernorPresent(CityHandle, World)) { Out.Issuer = XWGovernor::GetGovernor(World, *City); }
	else if (City->Civilization.IsSet())
	{
		const FPersonHandle King = XWGovernor::GetMonarch(World, City->Civilization);
		if (World.GetEntities().FindPerson(King)) { Out.Issuer = King; Out.bIssuerIsKing = true; }
	}

	// --- 本城 ---
	Out.Population = City->GetPopulation();
	Out.Food = City->FoodStockpile;
	Out.FoodNeeded = XWCityGrowth::GetFoodRequiredForNextPop(Out.Population, World.GrowthParams,
		XWModifiers::Get(World, FModifierTarget::OfCity(CityHandle), TEXT("GrowthFoodPct")).Percent);
	Out.Housing = City->Housing;
	{
		const FDefectionPoll Poll = XWLoyalty::Poll(CityHandle, World);   // 倒戈
		const FCivilization* To = World.GetEntities().FindCivilization(Poll.LeaningTo);
		Out.LeaningTo = To ? To->Name : FString();
		Out.DefectShare = Poll.Share;
		Out.ResistShare = XWLoyalty::GetGarrison(CityHandle, World).GetResistShare();   // 抵抗
	}
	const FCityMorale Morale = XWSerenity::ComputeCityMorale(CityHandle, World);   // 民心
	Out.Morale = Morale.Value;
	Out.SerenityLevel = GetSerenityLevelName(Morale.Level);
	Out.Yields = XWCityYields::ComputeCityYields(World, CityHandle);
	if (World.GetEntities().FindCivilization(City->Civilization)) { Out.Treasury = XWHoldings::GetAll(World, FHolder::OfCity(CityHandle)); }   // 本城的库（首都 = 国库）
	Out.Queue = City->ProductionQueue;
	Out.Projects = City->Projects;
	World.GetDistricts().GetDistrictsOf(CityHandle, Out.Districts);
	Out.bWalls = XWCityDefense::GetWallReduction(World, CityHandle) > 0.0f;
	Out.Defender = XWCityDefense::GetDefender(World, CityHandle);
	Out.Shooter = XWCityDefense::GetShooter(World, CityHandle);
	Out.bCanShoot = XWCityDefense::CanShoot(World, CityHandle);
	XWItems::GetStoredIn(World, CityHandle, Out.Vault);
	for (FPersonHandle H : City->Citizens)
	{
		const FPerson* P = World.GetEntities().FindPerson(H);
		if (!P) { continue; }
		FObservedCitizen C;
		C.Handle = H;
		C.Name = P->Name;
		C.Rank = P->Rank;
		C.Divinity = P->GetHeldDivinity();
		if (const int32* Work = City->WorkAssignments.Find(H)) { C.WorkTile = *Work; }
		C.SpecialistAt = World.GetDistricts().GetSpecialistDistrict(H);
		Out.Citizens.Add(C);
	}

	// --- 周围：城中心 CityObsRadius 格 + 本城所有的格；敌我从下令的人的立场看（没有就用一个市民） ---
	const FPerson* Viewer = World.GetEntities().FindPerson(Out.Issuer);
	if (!Viewer && City->Citizens.Num() > 0) { Viewer = World.GetEntities().FindPerson(City->Citizens[0]); }
	if (Viewer)
	{
		TArray<int32> Area;
		World.GetGrid().GetSpiral(City->CenterTile, World.AIParams.CityObsRadius, Area);
		for (int32 T : City->OwnedTiles) { Area.AddUnique(T); }
		Area.Sort();   // 按格序，确定
		ObserveArea(World, *Viewer, FPersonHandle(), Area, Out.Tiles, Out.People, Out.Cities);
	}
	// 最近发生的事；王这回合下了什么（指令日志里这回合王下的文明指令，和替这座城代下的城指令）
	EventsForCity(World, CityHandle, *City, Out.Events);
	const FPersonHandle King = City->Civilization.IsSet() ? XWGovernor::GetMonarch(World, City->Civilization) : FPersonHandle();
	if (King.IsSet())
	{
		const FString CityText = FString::Printf(TEXT("%d.%d"), CityHandle.Index, CityHandle.Generation);
		for (const FCommandLogEntry& Entry : World.CommandLog)
		{
			if (Entry.Turn != World.GetCurrentTurn() || Entry.Issuer != King) { continue; }
			bool bTake = Entry.Role == ECommandRole::Civilization;
			if (!bTake && Entry.Role == ECommandRole::City)
			{
				TSharedPtr<FJsonObject> Parsed;
				FString Target;
				bTake = FJsonSerializer::Deserialize(TJsonReaderFactory<>::Create(Entry.Command), Parsed) && Parsed.IsValid()
					&& Parsed->TryGetStringField(TEXT("City"), Target) && Target == CityText;
			}
			if (bTake) { Out.KingOrders.Add(Entry); }
		}
	}
	if (Out.Issuer.IsSet()) { ListCityActions(World, *City, Out); }
	return Out;
}

/** 认识的别国各一份：关系、盟约、情报层裁剪后的国力与内情 */
void ObserveOtherCivs(const FXWWorld& World, FCivilizationHandle CivHandle, const FEntityRegistry& Entities, const TArray<FCivilizationHandle>& Known, FCivObservation& Out)
{
	const FCivilizationKnowledge* Knowledge = World.GetKnowledge(CivHandle);
	for (FCivilizationHandle Other : Known)
	{
		const FCivilization* Them = Entities.FindCivilization(Other);
		FObservedCiv O;
		O.Handle = Other;
		O.Intel = XWDiplomacy::GetIntelLevel(World, CivHandle, Other);
		if (const FDiplomaticTie* Tie = XWRelations::FindTie(Entities, CivHandle, Other)) { O.State = Tie->State; O.TruceUntil = Tie->TruceUntil; O.bWeDeclared = Tie->bDeclaredByUs; }
		O.bWeOfferPeace = PeaceOffered(World, CivHandle, Other);
		O.bTheyOfferPeace = PeaceOffered(World, Other, CivHandle);
		O.MyOpinion = XWDiplomacy::ComputeOpinion(World, CivHandle, Other);
		O.MyFaithFriction = XWDiplomacy::GetFaithFriction(World, CivHandle, Other);
		TArray<FCityHandle> TheirCities;
		World.GetCities().GetCitiesOf(Other, TheirCities);
		for (FCityHandle H : TheirCities)
		{
			const FCity* City = World.GetCities().Find(H);
			if (City && Knowledge && Knowledge->IsExplored(City->CenterTile)) { O.SeenCities.Add(H); }
		}
		O.bTradeRoute = XWDiplomacy::HasTradeRouteBetween(World, CivHandle, Other);
		O.bDelegationSent = XWDiplomacy::HasDelegation(World, CivHandle, Other);
		O.bDelegationReceived = XWDiplomacy::HasDelegation(World, Other, CivHandle);
		if (O.Intel >= EIntelLayer::Surface)
		{
			O.King = XWGovernor::GetMonarch(World, Other);
			O.God = Them->PrimaryGod;
			O.TheirOpinion = XWDiplomacy::ComputeOpinion(World, Other, CivHandle);
			O.CityCount = TheirCities.Num();
			for (FCivilizationHandle Third : Known)
			{
				if (Third == Other) { continue; }
				if (const FDiplomaticTie* Tie = XWRelations::FindTie(Entities, Other, Third)) { O.ThirdParties.Add({ Third, Tie->State }); }
			}
		}
		if (O.Intel >= EIntelLayer::Domestic)
		{
			O.Treasury = XWHoldings::GetAll(World, FHolder::Treasury(Other));
			for (int32 T = 0; T < static_cast<int32>(EProgressTree::Num); ++T) { O.Research.Add(Them->Progress.GetCurrentResearch(static_cast<EProgressTree>(T))); }
			for (FCityHandle H : O.SeenCities) { O.CityPopulations.Add({ H, World.GetCities().Find(H)->GetPopulation() }); }
			SortedStockpile(*Them, O.Stockpile);
			for (FCityHandle H : TheirCities)
			{
				TArray<FItemHandle> Stored;
				XWItems::GetStoredIn(World, H, Stored);
				for (FItemHandle Item : Stored) { if (XWDiplomacy::CanTradeItem(World, Item, Other)) { O.TradableItems.Add(Item); } }
			}
		}
		Out.Others.Add(MoveTemp(O));
	}
}

FCivObservation ObserveCivilization(const FXWWorld& World, FCivilizationHandle CivHandle)
{
	XW_DIAG_SCOPE("Observe::Civ");   // 长跑的分阶段计时
	const XWModifiers::FGetCacheScope ModifierCache;   // 看局面不改世界：同一对象同一项加成只算一次（性能）
	FCivObservation Out;
	Out.Turn = World.GetCurrentTurn();
	Out.Civ = CivHandle;
	const FEntityRegistry& Entities = World.GetEntities();
	const FCivilization* Civ = Entities.FindCivilization(CivHandle);
	if (!Civ) { return Out; }
	const FPersonHandle King = XWGovernor::GetMonarch(World, CivHandle);
	if (Entities.FindPerson(King)) { Out.Issuer = King; }

	// --- 本文明 ---
	Out.Treasury = XWHoldings::GetAll(World, FHolder::Treasury(CivHandle));
	Out.Yields = XWCityYields::ComputeCivilizationYields(World, CivHandle);
	Out.WarWeariness = XWDiplomacy::GetWarWeariness(World, CivHandle);   // 本国的人悲痛 + 绝望的平均
	Out.Era = static_cast<int32>(XWEra::GetEra(World));   // 全世界共用的时代
	for (int32 T = 0; T < static_cast<int32>(EProgressTree::Num); ++T)
	{
		const FName Node = Civ->Progress.GetCurrentResearch(static_cast<EProgressTree>(T));
		Out.Research.Add(Node);
		Out.ResearchInvested.Add(Node.IsNone() ? 0.0f : Civ->Progress.GetInvested(Node));
	}
	Out.Blueprints = Civ->SkillBlueprints;
	SortedStockpile(*Civ, Out.Stockpile);
	TArray<FCityHandle> Cities;
	World.GetCities().GetCitiesOf(CivHandle, Cities);
	for (FCityHandle H : Cities)
	{
		const FCity* City = World.GetCities().Find(H);
		if (!City) { continue; }
		FCitySummary S;
		S.Handle = H;
		S.Population = City->GetPopulation();
		{
			const FDefectionPoll Poll = XWLoyalty::Poll(H, World);
			const FCivilization* To = World.GetEntities().FindCivilization(Poll.LeaningTo);
			S.LeaningTo = To ? To->Name : FString();
			S.DefectShare = Poll.Share;
		}
		S.SerenityLevel = GetSerenityLevelName(XWSerenity::ComputeCityMorale(H, World).Level);
		S.bEngaged = XWCityDefense::IsEngaged(World, H);
		if (City->ProductionQueue.Num() > 0) { S.QueueHead = City->ProductionQueue[0].Describe(); }
		Out.Cities.Add(S);
	}
	Out.RankCounts.Init(0, static_cast<int32>(ESequenceRank::Num));
	for (FPersonHandle H : Civ->People)
	{
		const FPerson* P = Entities.FindPerson(H);
		if (!P) { continue; }
		++Out.RankCounts[static_cast<int32>(P->Rank)];
		if (P->Rank != ESequenceRank::Mortal) { Out.NonMortals.Add(H); }
	}

	// --- 外交：只列认识的国家，按情报层裁剪 ---
	TArray<FCivilizationHandle> Known;
	XWDiplomacy::GetKnownCivilizations(World, CivHandle, Known);
	ObserveOtherCivs(World, CivHandle, Entities, Known, Out);

	// 协议与提议（协议记在给出方，提议记在提议方）
	XWDiplomacy::GetAgreements(World, CivHandle, Out.AgreementsGiven);   // 协议在关系网络、提议是文书
	TArray<FCivilizationHandle> All;
	Entities.GetAllCivilizations(All);
	for (FCivilizationHandle Other : All)
	{
		const FCivilization* Them = Entities.FindCivilization(Other);
		if (Other == CivHandle || !Them) { continue; }
		TArray<FDealAgreement> TheirAgreements;
		XWDiplomacy::GetAgreements(World, Other, TheirAgreements);
		for (const FDealAgreement& A : TheirAgreements) { if (A.Receiver == CivHandle) { Out.AgreementsReceived.Add({ Other, A }); } }
		FDealOffer Offer;
		if (XWDiplomacy::FindDealOffer(World, Other, CivHandle, Offer) && World.GetCurrentTurn() - Offer.Turn <= World.DiplomacyParams.DealOfferTurns) { Out.OffersToMe.Add({ Other, Offer }); }
		FDealOffer Mine;
		if (XWDiplomacy::FindDealOffer(World, CivHandle, Other, Mine) && World.GetCurrentTurn() - Mine.Turn <= World.DiplomacyParams.DealOfferTurns) { Out.OffersFromMe.Add({ Other, Mine }); }
	}

	EventsForCiv(World, CivHandle, Known, Out.Events);
	if (Out.Issuer.IsSet()) { ListCivActions(World, *Civ, Out); }
	return Out;
}

} // namespace XWObserve
