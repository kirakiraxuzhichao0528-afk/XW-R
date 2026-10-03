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
#include "Entity/DistrictRegistry.h"
#include "Vision/CivilizationKnowledge.h"
#include "World/BattleZones.h"
#include "World/Combat.h"
#include "World/Diplomacy.h"
#include "World/ImprovementTypes.h"
#include "World/Items.h"
#include "World/LandmarkTypes.h"
#include "World/NeutralSkillPool.h"
#include "World/ResourceTypes.h"
#include "World/SequencePromotion.h"
#include "World/SignatureSkills.h"
#include "World/SkillSlots.h"
#include "World/TradeRoutes.h"
#include "World/Treasure.h"
#include "World/UnitActions.h"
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

	/**
	 * 能做的事（AI 第 b2 步）：每个动词列候选指令，逐条过 `XWCommand::Check`，过了的进 Actions；
	 * 一条都没过、又不是明显无关的，进 Unavailable（原因取第一条候选的失败原因，或没有候选时的固定说法）。
	 * ⚠️ 候选只从观察到的东西里出（见过的格、看得见的人、见过的城），不读真相。
	 */
	class FActionLister
	{
	public:
		FActionLister(const FXWWorld& InWorld, FPersonHandle InHandle, const FPerson& InPerson, FPersonObservation& InOut)
			: World(InWorld), Handle(InHandle), P(InPerson), Out(InOut) {}

		void Run()
		{
			if (P.IsIncapacitated())
			{
				Out.Unavailable.Add({ ECommandVerb::Num, TEXT("Incapacitated"), TEXT("倒下了，什么都做不了") });
				return;
			}
			if (P.IsOnMap()) { ListOnMap(); }
			else if (Out.Self.City.IsSet()) { ListInCity(); }
			ListAnywhere();
		}

	private:
		const FXWWorld& World;
		FPersonHandle Handle;
		const FPerson& P;
		FPersonObservation& Out;

		/** 一个动词的候选：过了几条、第一条没过的原因 */
		struct FTry
		{
			int32 Passed = 0;
			bool bFailed = false;
			FCommandResult FirstFail;
		};

		FXWCommand Make(ECommandVerb Verb) const
		{
			FXWCommand C;
			C.Verb = Verb;
			C.Issuer = Handle;
			C.Source = ECommandSource::Rule;
			return C;
		}

		bool Try(const FXWCommand& C, FTry& T)
		{
			const FCommandResult R = XWCommand::Check(World, C);
			if (R.bOk) { Out.Actions.Add(C); ++T.Passed; return true; }
			if (!T.bFailed) { T.bFailed = true; T.FirstFail = R; }
			return false;
		}

		/** 一条都没过：记原因。bUseFirstFail = false 时用固定说法（候选太杂，第一条的原因没代表性） */
		void Close(ECommandVerb Verb, const FTry& T, const FString& EmptyCode, const FString& EmptyText, bool bUseFirstFail = true)
		{
			if (T.Passed > 0) { return; }
			if (T.bFailed && bUseFirstFail) { Out.Unavailable.Add({ Verb, T.FirstFail.Code, T.FirstFail.Text }); }
			else { Out.Unavailable.Add({ Verb, EmptyCode, EmptyText }); }
		}

		int32 MyTile() const { return P.TileIndex; }
		int32 Distance(int32 A, int32 B) const { return World.GetGrid().GetDistance(A, B); }

		void ListOnMap()
		{
			ListMove();
			ListEnterCity();
			ListAttack();
			ListFallen();
			ListImprove();
			ListTileActions();
			ListExplore();
			ListTrials();
			ListPreach();
			ListFoundCity();
		}

		void ListMove()
		{
			FTry T;
			if (P.MovementLeft <= 0.0f)
			{
				Out.Unavailable.Add({ ECommandVerb::Move, TEXT("NoMovementLeft"), TEXT("这回合移动力用完了") });
				return;
			}
			const FCivilizationKnowledge* Knowledge = World.GetKnowledge(P.Civilization);
			TArray<int32> Disk;
			World.GetGrid().GetSpiral(MyTile(), FMath::Max(1, FMath::CeilToInt(P.MovementLeft)), Disk);
			Disk.Sort([this](int32 A, int32 B)   // 近的先列，同距离按格序（确定）
			{
				const int32 DA = Distance(MyTile(), A), DB = Distance(MyTile(), B);
				return DA != DB ? DA < DB : A < B;
			});
			const int32 Limit = FMath::Max(1, World.AIParams.MaxMoveCandidates);
			for (int32 Tile : Disk)
			{
				if (Tile == MyTile() || (Knowledge && !Knowledge->IsExplored(Tile))) { continue; }
				FXWCommand C = Make(ECommandVerb::Move);
				C.Tile = Tile;
				Try(C, T);
				if (T.Passed >= Limit) { break; }
			}
			Close(ECommandVerb::Move, T, TEXT("Unreachable"), TEXT("周围没有这回合走得到的格"), false);
		}

		void ListEnterCity()
		{
			// 挨着一座城（或站在市中心）才相关
			bool bNear = false;
			for (const FObservedCity& City : Out.Cities) { if (Distance(City.Tile, MyTile()) <= 1) { bNear = true; } }
			if (!bNear) { return; }
			FTry T;
			Try(Make(ECommandVerb::EnterCity), T);
			Close(ECommandVerb::EnterCity, T, TEXT(""), TEXT(""));
		}

		void ListAttack()
		{
			// 看得见敌人（站着的）才相关；候选 = 射程内有敌人的格、射程内别家的城
			bool bEnemySeen = false;
			const int32 Range = XWCombat::GetAttackRange(World, Handle);
			TArray<int32> Tiles;
			for (const FObservedPerson& O : Out.People)
			{
				if (!O.bHostile || O.bDowned) { continue; }
				bEnemySeen = true;
				if (Distance(O.Tile, MyTile()) <= Range) { Tiles.AddUnique(O.Tile); }
			}
			for (const FObservedCity& City : Out.Cities)
			{
				if (City.Civilization != P.Civilization && Distance(City.Tile, MyTile()) <= Range) { Tiles.AddUnique(City.Tile); }
			}
			if (!bEnemySeen && Tiles.Num() == 0) { return; }
			Tiles.Sort();
			FTry T;
			for (int32 Tile : Tiles)
			{
				FXWCommand C = Make(ECommandVerb::Attack);
				C.Tile = Tile;
				Try(C, T);
			}
			Close(ECommandVerb::Attack, T, TEXT("NoTargetInRange"), FString::Printf(TEXT("射程 %d 格内没有能打的目标"), Range));
		}

		void ListFallen()
		{
			// 同一格上倒下的人：敌人可以处决，自己人可以救（失控者谁都能救，交给检查判断）
			FTry Exec, Rescue;
			bool bHostileDown = false, bFriendlyDown = false;
			for (const FObservedPerson& O : Out.People)
			{
				if (!O.bDowned || O.Tile != MyTile()) { continue; }
				FXWCommand C = Make(ECommandVerb::ExecuteFallen);
				C.Target = O.Handle;
				if (O.bHostile) { bHostileDown = true; Try(C, Exec); }
				C.Verb = ECommandVerb::RescueFallen;
				if (!O.bHostile) { bFriendlyDown = true; }
				Try(C, Rescue);
			}
			if (bHostileDown) { Close(ECommandVerb::ExecuteFallen, Exec, TEXT(""), TEXT("")); }
			if (bFriendlyDown) { Close(ECommandVerb::RescueFallen, Rescue, TEXT(""), TEXT("")); }
		}

		void ListImprove()
		{
			// 站在本文明领土上才相关
			const FCity* Owner = World.GetCities().Find(World.GetCities().GetTileOwner(MyTile()));
			if (!Owner || !P.Civilization.IsSet() || Owner->Civilization != P.Civilization) { return; }
			FTry T;
			for (const FImprovementDef& Def : XWImprovements::GetAll())
			{
				FXWCommand C = Make(ECommandVerb::Improve);
				C.Id = Def.Id;
				Try(C, T);
			}
			Close(ECommandVerb::Improve, T, TEXT("NothingToBuild"), TEXT("这一格现在没有能建的改良"), false);
		}

		void ListTileActions()
		{
			TArray<EUnitAction> Actions;
			XWUnitAction::GetAvailable(Handle, World, Actions);
			FTry T;
			for (EUnitAction A : Actions)
			{
				FXWCommand C = Make(ECommandVerb::TileAction);
				C.Id = FName(GetUnitActionName(A));
				Try(C, T);
			}
			// 没有可做的就是无关（这一格没东西可砍可采）
		}

		void ListExplore()
		{
			// 站在本文明藏宝图指的那一格上才相关（图在本文明城里 = 本文明知道这一处）
			FTry T;
			bool bAny = false;
			for (const FTreasureSite& Site : World.TreasureSites)
			{
				if (Site.Tile != MyTile() || Site.Explorer == Handle) { continue; }
				const FItemInstance* Map = World.Items.Find(Site.Map);
				const FCity* Holder = (Map && Map->Where.Place == EItemPlace::City) ? World.GetCities().Find(Map->Where.City) : nullptr;
				if (!Holder || Holder->Civilization != P.Civilization) { continue; }
				bAny = true;
				FXWCommand C = Make(ECommandVerb::Explore);
				C.Item = Site.Map;
				Try(C, T);
			}
			if (bAny) { Close(ECommandVerb::Explore, T, TEXT(""), TEXT("")); }
		}

		void ListTrials()
		{
			// 站在神迹上或挨着才相关；候选只带自己，能一起闯的本文明的人放部件里
			FTry T;
			TArray<FName> Seen;
			for (const FObservedTile& Tile : Out.Tiles)
			{
				if (Distance(Tile.Tile, MyTile()) > 1) { continue; }
				const FLandmarkDef* Def = XWLandmarks::Find(Tile.Seen.Landmark);
				if (!Def || Seen.Contains(Def->Id)) { continue; }
				Seen.Add(Def->Id);
				FXWCommand C = Make(ECommandVerb::Trial);
				C.Id = Def->Id;
				Try(C, T);
				FTrialParts Parts;
				Parts.Landmark = Def->Id;
				for (const FObservedPerson& O : Out.People)
				{
					if (!O.bDowned && O.Civilization == P.Civilization && Distance(O.Tile, Tile.Tile) <= 1) { Parts.Partners.Add(O.Handle); }
				}
				Out.Trials.Add(MoveTemp(Parts));
			}
			if (Seen.Num() > 0) { Close(ECommandVerb::Trial, T, TEXT(""), TEXT("")); }
		}

		void ListPreach()
		{
			// 挨着别家的城才相关
			FTry T;
			bool bAny = false;
			for (const FObservedCity& City : Out.Cities)
			{
				if (City.Civilization == P.Civilization || Distance(City.Tile, MyTile()) > 1) { continue; }
				bAny = true;
				FXWCommand C = Make(ECommandVerb::Preach);
				C.City = City.Handle;
				Try(C, T);
			}
			if (bAny) { Close(ECommandVerb::Preach, T, TEXT(""), TEXT("")); }
		}

		void ListFoundCity()
		{
			// 有文明、站在领土外才相关
			if (!P.Civilization.IsSet() || P.bRogue || P.IsMonster() || World.GetCities().GetTileOwner(MyTile()).IsSet()) { return; }
			FTry T;
			Try(Make(ECommandVerb::FoundCity), T);
			Close(ECommandVerb::FoundCity, T, TEXT(""), TEXT(""));
		}

		void ListInCity()
		{
			const FCityHandle CityHandle = Out.Self.City;
			const FCity* City = World.GetCities().Find(CityHandle);
			if (!City) { return; }

			// 出城：城周围一圈，每格一条
			{
				FTry T;
				TArray<int32> Around;
				World.GetGrid().GetNeighbors(City->CenterTile, Around);
				Around.Sort();
				for (int32 Tile : Around)
				{
					FXWCommand C = Make(ECommandVerb::LeaveCity);
					C.Tile = Tile;
					Try(C, T);
				}
				if (T.Passed == 0) { Try(Make(ECommandVerb::LeaveCity), T); }   // 周围站不了：商人可以站市中心（不指定格）
				Close(ECommandVerb::LeaveCity, T, TEXT(""), TEXT(""));
			}

			// 当专家：这座城的区域，每个一条
			{
				FTry T;
				TArray<FDistrictHandle> Districts;
				World.GetDistricts().GetDistrictsOf(CityHandle, Districts);
				for (FDistrictHandle DH : Districts)
				{
					const FDistrict* D = World.GetDistricts().Find(DH);
					if (!D) { continue; }
					FXWCommand C = Make(ECommandVerb::Specialist);
					C.City = CityHandle;
					C.Tile = D->TileIndex;
					Try(C, T);
				}
				Close(ECommandVerb::Specialist, T, TEXT("NoDistrict"), TEXT("这座城没有能放专家的区域"));
			}
		}

		void ListAnywhere()
		{
			// 空过：在交战里才相关
			if (Out.Self.bInBattle)
			{
				FTry T;
				Try(Make(ECommandVerb::Pass), T);
				Close(ECommandVerb::Pass, T, TEXT(""), TEXT(""));
			}
			// 中止传教：在传教才相关
			if (P.PreachCity.IsSet())
			{
				FTry T;
				Try(Make(ECommandVerb::StopPreach), T);
				Close(ECommandVerb::StopPreach, T, TEXT(""), TEXT(""));
			}
			if (!P.Civilization.IsSet() || P.IsMonster()) { return; }   // 装备、术式、晋升都按文明算
			ListEquip();
			ListSkills();
			ListPromote();
		}

		void ListEquip()
		{
			// 穿：本文明各城库里的装备；库里没有就无关
			FTry T;
			TArray<FCityHandle> Own;
			World.GetCities().GetCitiesOf(P.Civilization, Own);
			for (FCityHandle CityHandle : Own)
			{
				TArray<FItemHandle> Stored;
				XWItems::GetStoredIn(World, CityHandle, Stored);
				for (FItemHandle H : Stored)
				{
					const FItemInstance* It = World.Items.Find(H);
					const FItemDef* Def = It ? XWItems::FindDef(It->DefId) : nullptr;
					if (!Def || Def->Category != XWItems::GetEquipmentCategory()) { continue; }
					FXWCommand C = Make(ECommandVerb::Equip);
					C.Item = H;
					Try(C, T);
				}
			}
			if (T.bFailed || T.Passed > 0) { Close(ECommandVerb::Equip, T, TEXT(""), TEXT("")); }

			// 脱：穿着的槽，每个一条
			FTry Off;
			for (int32 Slot = 0; Slot < (int32)EEquipSlot::Num; ++Slot)
			{
				if (!P.EquipSlots[Slot].IsSet()) { continue; }
				FXWCommand C = Make(ECommandVerb::Unequip);
				C.Slot = Slot;
				Try(C, Off);
			}
			if (Off.bFailed) { Close(ECommandVerb::Unequip, Off, TEXT(""), TEXT("")); }
		}

		void ListSkills()
		{
			// 装：每个槽能装哪些（部件；同一条可以出现在好几个槽）
			for (int32 Slot = 0; Slot < FPerson::SkillSlotCount; ++Slot)
			{
				FSlotSkillParts Parts;
				Parts.Slot = Slot;
				for (const FNeutralSkillDef& Def : XWNeutralSkills::GetAll())
				{
					if (Def.Id == P.SkillSlots[Slot]) { continue; }
					if (XWSkillSlots::CanEquip(World, Handle, Slot, Def.Id) == ESkillSlotResult::Ok) { Parts.Skills.Add(Def.Id); }
				}
				if (Parts.Skills.Num() > 0) { Out.SlotSkills.Add(MoveTemp(Parts)); }
			}
			if (Out.SlotSkills.Num() == 0)
			{
				Out.Unavailable.Add({ ECommandVerb::SlotSkill, TEXT("NothingToSlot"), TEXT("没有能装的术式（槽没开、图纸没解开或兵种不对）") });
			}

			// 卸：装着的槽，每个一条；非凡者槽 1 的神赐术式晋升时选定、不能换，不列
			FTry T;
			for (int32 Slot = 0; Slot < FPerson::SkillSlotCount; ++Slot)
			{
				if (P.SkillSlots[Slot].IsNone()) { continue; }
				if (Slot == 0 && P.Rank != ESequenceRank::Mortal && !XWSignatureSkills::GetGodSkillPathway(P.SkillSlots[Slot]).IsNone()) { continue; }
				FXWCommand C = Make(ECommandVerb::UnslotSkill);
				C.Slot = Slot;
				Try(C, T);
			}
			if (T.bFailed) { Close(ECommandVerb::UnslotSkill, T, TEXT(""), TEXT("")); }
		}

		void ListPromote()
		{
			// 部件：能晋升的城（不带术式、安抚物先查一遍，卡在「件数不对」以后的就是地点对了）+ 神赐术式 + 首都库的安抚物
			FPromoteParts& Parts = Out.Promote;
			TArray<FCityHandle> Own;
			World.GetCities().GetCitiesOf(P.Civilization, Own);
			FCommandResult Last;
			for (FCityHandle CityHandle : Own)
			{
				FXWCommand C = Make(ECommandVerb::Promote);
				C.City = CityHandle;
				const FCommandResult R = XWCommand::Check(World, C);
				Last = R;
				if (R.Code == TEXT("NoShrine") || R.Code == TEXT("NotAtShrine")) { continue; }
				if (R.Code == TEXT("InvalidPerson") || R.Code == TEXT("NoPathway") || R.Code == TEXT("AtMaxRank") || R.Code == TEXT("NotOpenYet"))
				{
					Out.Unavailable.Add({ ECommandVerb::Promote, R.Code, R.Text });   // 跟在哪无关，换城也一样
					return;
				}
				Parts.Cities.Add(CityHandle);
			}
			if (Parts.Cities.Num() == 0)
			{
				if (Own.Num() > 0) { Out.Unavailable.Add({ ECommandVerb::Promote, Last.Code, Last.Text }); }
				return;
			}
			Parts.bListed = true;
			TArray<const FNeutralSkillDef*> GodSkills;
			XWSignatureSkills::GetGodSkills(World.GetPathwayOf(Handle), GodSkills);
			for (const FNeutralSkillDef* Def : GodSkills) { Parts.GodSkills.Add(Def->Id); }
			TArray<FItemHandle> Stored;
			XWItems::GetStoredIn(World, World.GetCities().GetCapitalOf(P.Civilization), Stored);
			for (FItemHandle H : Stored)
			{
				const FItemInstance* It = World.Items.Find(H);
				const FItemDef* Def = It ? XWItems::FindDef(It->DefId) : nullptr;
				if (Def && Def->Category == XWItems::GetAppeasementCategory()) { Parts.Appeasements.Add(H); }
			}
			if (const FSequencePromotionDef* Cost = XWSequencePromotion::FindFor(P.Rank)) { Parts.AppeasementCount = Cost->Count; }
		}
	};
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
	if (Center == INDEX_NONE || !Knowledge || !MyCiv)   // 没文明的人没有认知地图：只知道自己
	{
		FActionLister(World, Handle, *P, Out).Run();
		return Out;
	}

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
	FActionLister(World, Handle, *P, Out).Run();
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
	FString Describe(const FXWWorld& World, const FXWCommand& C)
	{
		FString S = GetCommandVerbName(C.Verb);
		if (World.GetGrid().IsValidIndex(C.Tile))
		{
			const FHexOffset O = World.GetGrid().ToOffset(C.Tile);
			S += FString::Printf(TEXT(" [%d, %d]"), O.Col, O.Row);
		}
		if (C.Target.IsSet()) { S += TEXT(" ") + PersonName(World, C.Target); }
		if (C.City.IsSet()) { S += TEXT(" ") + CityName(World, C.City); }
		if (C.Item.IsSet()) { S += TEXT(" ") + ItemName(World, C.Item); }
		if (!C.Id.IsNone())
		{
			const FImprovementDef* Imp = C.Verb == ECommandVerb::Improve ? XWImprovements::Find(C.Id) : nullptr;
			const FLandmarkDef* Landmark = C.Verb == ECommandVerb::Trial ? XWLandmarks::Find(C.Id) : nullptr;
			S += TEXT(" ") + (Imp ? Imp->DisplayName : Landmark ? Landmark->DisplayName : C.Id.ToString());
		}
		if (C.Slot != INDEX_NONE) { S += FString::Printf(TEXT(" 槽 %d"), C.Slot + 1); }
		return S;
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

	// 能做的事：每条都能原样下令（去掉下令人与来源，下令方自己填）
	TArray<TSharedPtr<FJsonValue>> Actions;
	for (const FXWCommand& C : Obs.Actions)
	{
		TSharedRef<FJsonObject> O = XWCommand::ToJsonObject(World, C);
		O->RemoveField(TEXT("Issuer"));
		O->RemoveField(TEXT("Source"));
		O->SetStringField(TEXT("desc"), Describe(World, C));
		Actions.Add(MakeShared<FJsonValueObject>(O));
	}
	Root->SetArrayField(TEXT("actions"), Actions);

	TArray<TSharedPtr<FJsonValue>> Unavailable;
	for (const FObservedUnavailable& U : Obs.Unavailable)
	{
		TSharedRef<FJsonObject> O = MakeShared<FJsonObject>();
		O->SetStringField(TEXT("verb"), U.Verb == ECommandVerb::Num ? FString(TEXT("全部")) : FString(GetCommandVerbName(U.Verb)));
		O->SetStringField(TEXT("code"), U.Code);
		O->SetStringField(TEXT("why"), U.Text);
		Unavailable.Add(MakeShared<FJsonValueObject>(O));
	}
	Root->SetArrayField(TEXT("unavailable"), Unavailable);

	// 组合的部件：决策方挑好再下令
	if (Obs.Promote.bListed)
	{
		TSharedRef<FJsonObject> O = MakeShared<FJsonObject>();
		TArray<TSharedPtr<FJsonValue>> A;
		for (FCityHandle C : Obs.Promote.Cities) { A.Add(MakeShared<FJsonValueString>(CityName(World, C))); }
		O->SetArrayField(TEXT("cities"), A);
		A.Reset();
		for (FName S : Obs.Promote.GodSkills) { A.Add(MakeShared<FJsonValueString>(FString::Printf(TEXT("%s（%s）"), *SkillName(S), *S.ToString()))); }
		O->SetArrayField(TEXT("godSkills"), A);
		A.Reset();
		for (FItemHandle H : Obs.Promote.Appeasements) { A.Add(MakeShared<FJsonValueString>(FString::Printf(TEXT("%s（%s）"), *ItemName(World, H), *HandleText(H.Index, H.Generation)))); }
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
			for (FName S : Parts.Skills) { A.Add(MakeShared<FJsonValueString>(FString::Printf(TEXT("%s（%s）"), *SkillName(S), *S.ToString()))); }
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
