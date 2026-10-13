// Copyright Epic Games, Inc. All Rights Reserved.

#include "World/Observation.h"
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
#include "Entity/GodTypes.h"
#include "Progress/CivilizationProgress.h"
#include "Progress/PolicyContent.h"
#include "Progress/ProgressTree.h"
#include "Vision/CivilizationKnowledge.h"
#include "World/BattleZones.h"
#include "World/CityBorders.h"
#include "World/CityDefense.h"
#include "World/CityGrowth.h"
#include "World/Crafting.h"
#include "World/AIRules.h"
#include "World/Creeds.h"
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
#include "World/Treasure.h"
#include "World/UnitActions.h"
#include "World/XWWorld.h"
#include "Core/XWText.h"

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
				Seen.bHostile = XWDiplomacy::AreHostile(World, Viewer, *O);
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

	/** 列候选的共用部分：造指令、过检查、记没过的原因 */
	class FListerBase
	{
	protected:
		FListerBase(const FXWWorld& InWorld, FPersonHandle InIssuer, TArray<FXWCommand>& InActions, TArray<FObservedUnavailable>& InUnavailable)
			: World(InWorld), Issuer(InIssuer), Actions(InActions), Unavailables(InUnavailable) {}

		const FXWWorld& World;
		FPersonHandle Issuer;
		TArray<FXWCommand>& Actions;
		TArray<FObservedUnavailable>& Unavailables;

		/** 一个动词的候选：过了几条、没过的原因（第一条单独留着；按代码数次数） */
		struct FTry
		{
			int32 Passed = 0;
			bool bFailed = false;
			FCommandResult FirstFail;
			TArray<FCommandResult> Reasons;
			TArray<int32> Counts;
		};

		FXWCommand Make(ECommandVerb Verb) const
		{
			FXWCommand C;
			C.Verb = Verb;
			C.Issuer = Issuer;
			C.Source = ECommandSource::Rule;
			return C;
		}

		/** 过检查；bAdd = 过了就进 Actions（部件类的只探不加） */
		bool Try(const FXWCommand& C, FTry& T, bool bAdd = true)
		{
			const FCommandResult R = XWCommand::Check(World, C);
			if (R.bOk)
			{
				if (bAdd) { Actions.Add(C); }
				++T.Passed;
				return true;
			}
			if (!T.bFailed) { T.bFailed = true; T.FirstFail = R; }
			const int32 I = T.Reasons.IndexOfByPredicate([&R](const FCommandResult& X) { return X.Code == R.Code; });
			if (I == INDEX_NONE) { T.Reasons.Add(R); T.Counts.Add(1); }
			else { ++T.Counts[I]; }
			return false;
		}

		/** 一条都没过：记原因。bUseFirstFail = false 时用固定说法（候选太杂，第一条的原因没代表性） */
		void Close(ECommandVerb Verb, const FTry& T, const FString& EmptyCode, const FString& EmptyText, bool bUseFirstFail = true)
		{
			if (T.Passed > 0) { return; }
			if (T.bFailed && bUseFirstFail) { Unavailables.Add({ Verb, T.FirstFail.Code, T.FirstFail.Text }); }
			else { Unavailables.Add({ Verb, EmptyCode, EmptyText }); }
		}

		/** 一条都没过：原因取出现最多的那个（并列取先出现的）；城的候选多而杂时用 */
		void CloseMostCommon(ECommandVerb Verb, const FTry& T, const FString& EmptyCode, const FString& EmptyText)
		{
			if (T.Passed > 0) { return; }
			int32 Best = INDEX_NONE;
			for (int32 I = 0; I < T.Counts.Num(); ++I) { if (Best == INDEX_NONE || T.Counts[I] > T.Counts[Best]) { Best = I; } }
			if (Best != INDEX_NONE) { Unavailables.Add({ Verb, T.Reasons[Best].Code, T.Reasons[Best].Text }); }
			else { Unavailables.Add({ Verb, EmptyCode, EmptyText }); }
		}

		int32 Distance(int32 A, int32 B) const { return World.GetGrid().GetDistance(A, B); }

		/** 献祭（玩家介入 D-2c）：这个下令范围里的候选（Decider = 出发城；空 = 王管的人） */
		void ListSacrifice(FCivilizationHandle Civ, FCityHandle Decider)
		{
			TArray<FXWCommand> Candidates;
			XWRituals::GatherCandidates(World, Civ, Decider, Issuer, Candidates);
			if (Candidates.Num() == 0) { return; }
			FTry T;
			for (const FXWCommand& C : Candidates) { Try(C, T); }
			CloseMostCommon(ECommandVerb::Sacrifice, T, TEXT(""), TEXT(""));
		}
	};

	/**
	 * 能做的事（AI 第 b2 步）：每个动词列候选指令，逐条过 `XWCommand::Check`，过了的进 Actions；
	 * 一条都没过、又不是明显无关的，进 Unavailable（原因取第一条候选的失败原因，或没有候选时的固定说法）。
	 * ⚠️ 候选只从观察到的东西里出（见过的格、看得见的人、见过的城），不读真相。
	 */
	class FActionLister : public FListerBase
	{
	public:
		FActionLister(const FXWWorld& InWorld, FPersonHandle InHandle, const FPerson& InPerson, FPersonObservation& InOut)
			: FListerBase(InWorld, InHandle, InOut.Actions, InOut.Unavailable), Handle(InHandle), P(InPerson), Out(InOut) {}

		void Run()
		{
			if (P.IsIncapacitated())
			{
				Out.Unavailable.Add({ ECommandVerb::Num, TEXT("Incapacitated"), XWText::Str(TEXT("Obs.Incapacitated")) });
				return;
			}
			if (P.IsOnMap()) { ListOnMap(); }
			else if (Out.Self.City.IsSet()) { ListInCity(); }
			ListAnywhere();
		}

	private:
		FPersonHandle Handle;
		const FPerson& P;
		FPersonObservation& Out;

		int32 MyTile() const { return P.TileIndex; }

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
				Out.Unavailable.Add({ ECommandVerb::Move, TEXT("NoMovementLeft"), XWText::Str(TEXT("Obs.NoMovementLeft")) });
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
			Close(ECommandVerb::Move, T, TEXT("Unreachable"), XWText::Str(TEXT("Obs.Unreachable")), false);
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
			Close(ECommandVerb::Attack, T, TEXT("NoTargetInRange"), XWText::Fmt(TEXT("Obs.NoTargetInRange"), TEXT("Range"), XWText::Int(Range)));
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
			Close(ECommandVerb::Improve, T, TEXT("NothingToBuild"), XWText::Str(TEXT("Obs.NothingToBuild")), false);
		}

		void ListTileActions()
		{
			TArray<EUnitAction> Available;
			XWUnitAction::GetAvailable(Handle, World, Available);
			FTry T;
			for (EUnitAction A : Available)
			{
				FXWCommand C = Make(ECommandVerb::TileAction);
				C.Id = FName(GetUnitActionId(A));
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
				Close(ECommandVerb::Specialist, T, TEXT("NoDistrict"), XWText::Str(TEXT("Obs.NoDistrict")));
			}

			// 离岗：在当专家才相关
			if (World.GetDistricts().GetSpecialistDistrict(Issuer).IsSet())
			{
				FTry T;
				Try(Make(ECommandVerb::LeaveSpecialist), T);
				Close(ECommandVerb::LeaveSpecialist, T, TEXT(""), TEXT(""));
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
				Out.Unavailable.Add({ ECommandVerb::SlotSkill, TEXT("NothingToSlot"), XWText::Str(TEXT("Obs.NothingToSlot")) });
			}

			// 卸：装着的槽，每个一条（非凡者槽 1 的神赐术式由检查拦下）
			FTry T;
			for (int32 Slot = 0; Slot < FPerson::SkillSlotCount; ++Slot)
			{
				if (P.SkillSlots[Slot].IsNone()) { continue; }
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

	/**
	 * 城主能做的事（AI 第 b3 步）：13 个城的动词。排区域、排构筑神迹、打造只给部件；
	 * 没过的原因取出现最多的那个（城的候选多而杂，第一条的原因没代表性）。
	 */
	class FCityActionLister : public FListerBase
	{
	public:
		FCityActionLister(const FXWWorld& InWorld, const FCity& InCity, FCityObservation& InOut)
			: FListerBase(InWorld, InOut.Issuer, InOut.Actions, InOut.Unavailable), City(InCity), Out(InOut) {}

		void Run()
		{
			ListDistricts();
			ListBuildings();
			ListWonders();
			ListRepairs();
			ListPurchases();
			ListProjects();
			ListBuyTiles();
			ListCityAttack();
			ListRaze();
			ListUnrest();
			ListTradeRoutes();
			ListSacrifice(City.Civilization, Out.City);
		}

	private:
		const FCity& City;
		FCityObservation& Out;
		/** 这回合能排的建筑：Id + 所在区域的格（购买也从这里出） */
		TArray<TPair<FName, int32>> Buildable;

		FXWCommand MakeCity(ECommandVerb Verb) const
		{
			FXWCommand C = Make(Verb);
			C.City = Out.City;
			return C;
		}

		TArray<int32> OwnedSorted() const
		{
			TArray<int32> Tiles = City.OwnedTiles;
			Tiles.Sort();
			return Tiles;
		}

		void ListDistricts()
		{
			// 部件：每种区域能放的格（区域只能放在工作范围里）
			FTry T;
			const TArray<int32> Owned = OwnedSorted();
			for (int32 Type = 0; Type < (int32)EDistrictType::Num; ++Type)
			{
				if ((EDistrictType)Type == EDistrictType::CityCenter) { continue; }
				FPlacementParts Parts;
				Parts.DistrictType = (EDistrictType)Type;
				for (int32 Tile : Owned)
				{
					if (Distance(City.CenterTile, Tile) > World.DistrictParams.MaxDistanceFromCenter) { continue; }
					FXWCommand C = MakeCity(ECommandVerb::EnqueueDistrict);
					C.Id = FName(GetDistrictTypeId((EDistrictType)Type));
					C.Tile = Tile;
					if (Try(C, T, false)) { Parts.Tiles.Add(Tile); }
				}
				if (Parts.Tiles.Num() > 0) { Out.DistrictSites.Add(MoveTemp(Parts)); }
			}
			CloseMostCommon(ECommandVerb::EnqueueDistrict, T, TEXT("NothingToPlace"), XWText::Str(TEXT("Obs.NothingToPlace")));
		}

		void ListBuildings()
		{
			// 本城每个区域 × 属于这种区域的建筑，每样一条
			FTry T;
			TArray<FDistrictHandle> Districts;
			World.GetDistricts().GetDistrictsOf(Out.City, Districts);
			for (FDistrictHandle DH : Districts)
			{
				const FDistrict* D = World.GetDistricts().Find(DH);
				if (!D) { continue; }
				for (const FBuildingDef& Def : XWBuilding::GetAll())
				{
					if (Def.RequiredDistrict != D->Type) { continue; }
					FXWCommand C = MakeCity(ECommandVerb::EnqueueBuilding);
					C.Id = Def.Id;
					C.Tile = D->TileIndex;
					if (Try(C, T)) { Buildable.Add({ Def.Id, D->TileIndex }); }
				}
			}
			CloseMostCommon(ECommandVerb::EnqueueBuilding, T, TEXT("NothingToBuild"), XWText::Str(TEXT("Obs.NothingToBuild2")));
		}

		void ListWonders()
		{
			// 部件：每个神迹能放的格；一个都排不了就无关
			const TArray<int32> Owned = OwnedSorted();
			for (const FWonderDef& Def : XWWonder::GetAll())
			{
				FTry T;
				FPlacementParts Parts;
				Parts.Wonder = Def.Id;
				for (int32 Tile : Owned)
				{
					FXWCommand C = MakeCity(ECommandVerb::EnqueueWonder);
					C.Id = Def.Id;
					C.Tile = Tile;
					if (Try(C, T, false)) { Parts.Tiles.Add(Tile); }
				}
				if (Parts.Tiles.Num() > 0) { Out.WonderSites.Add(MoveTemp(Parts)); }
			}
		}

		void ListRepairs()
		{
			// 本城被破坏的改良，每格一条；没有就无关
			const FCivilizationKnowledge* Knowledge = World.GetKnowledge(City.Civilization);
			if (!Knowledge) { return; }
			FTry T;
			for (int32 Tile : OwnedSorted())
			{
				const FTile& Seen = Knowledge->GetBelievedMap().GetTile(Tile);
				if (!Seen.Improvement.IsValid() || !Seen.bImprovementPillaged) { continue; }
				FXWCommand C = MakeCity(ECommandVerb::EnqueueRepair);
				C.Tile = Tile;
				Try(C, T);
			}
			if (T.bFailed) { CloseMostCommon(ECommandVerb::EnqueueRepair, T, TEXT(""), TEXT("")); }
		}

		void ListPurchases()
		{
			// 队列里排着的区域 / 建筑 + 这回合能排的建筑，× 能用的货币；价钱按整项算（同真执行）
			struct FItemRef { FName Id; int32 Tile; FProductionItem Item; };
			TArray<FItemRef> Items;
			for (const FProductionItem& Q : City.ProductionQueue)
			{
				if (Q.Type == EProductionItemType::District)
				{
					Items.Add({ FName(GetDistrictTypeId(Q.DistrictType)), Q.TargetTile, XWProduction::MakeDistrictItem(Q.DistrictType, Q.TargetTile) });
				}
				else if (Q.Type == EProductionItemType::Building)
				{
					const FDistrict* D = World.GetDistricts().Find(Q.TargetDistrict);
					if (D) { Items.Add({ Q.BuildingId, D->TileIndex, XWProduction::MakeBuildingItem(Q.BuildingId, Q.TargetDistrict) }); }
				}
				else if (Q.Type == EProductionItemType::Wonder)   // 排着的构筑神迹也能买（A-8c）：按剩余生产力算价
				{
					Items.Add({ Q.BuildingId, Q.TargetTile, Q });
				}
			}
			// 玩家的城（A-8c，用户定甲）：一次只排一项挡住了「这回合能排的建筑」，买东西不该被它挡——本城每个区域上的建筑都试一遍
			if (World.IsPlayerControlled(City.Civilization))
			{
				TArray<FDistrictHandle> Districts;
				World.GetDistricts().GetDistrictsOf(Out.City, Districts);
				for (FDistrictHandle DH : Districts)
				{
					const FDistrict* D = World.GetDistricts().Find(DH);
					if (!D) { continue; }
					for (const FBuildingDef& Def : XWBuilding::GetAll())
					{
						if (Def.RequiredDistrict != D->Type || Buildable.Contains(TPair<FName, int32>(Def.Id, D->TileIndex))) { continue; }
						Buildable.Add({ Def.Id, D->TileIndex });
					}
				}
			}
			for (const TPair<FName, int32>& B : Buildable)
			{
				if (Items.ContainsByPredicate([&B](const FItemRef& X) { return X.Id == B.Key && X.Tile == B.Value; })) { continue; }
				Items.Add({ B.Key, B.Value, XWProduction::MakeBuildingItem(B.Key, World.GetDistricts().GetDistrictAt(B.Value)) });
			}
			FTry T;
			for (const FItemRef& Ref : Items)
			{
				for (int32 Currency = 0; Currency <= (int32)EPurchaseCurrency::Divinity; ++Currency)
				{
					if (!XWProduction::IsPurchasableWith(Ref.Item, (EPurchaseCurrency)Currency)) { continue; }   // 购买域外的不算候选
					FXWCommand C = MakeCity(ECommandVerb::Purchase);
					C.Id = Ref.Id;
					C.Tile = Ref.Tile;
					C.Slot = Currency;
					if (Try(C, T)) { Out.ActionCosts.Add(Out.Actions.Num() - 1, XWProduction::GetPurchasePrice(Ref.Item, (EPurchaseCurrency)Currency, World.DistrictParams)); }
				}
			}
			if (T.bFailed) { CloseMostCommon(ECommandVerb::Purchase, T, TEXT(""), TEXT("")); }
		}

		void ListProjects()
		{
			// 挂：没在做的项目每个一条；打造给部件
			FTry T;
			for (const FProjectDef& Def : XWProject::GetAll())
			{
				if (City.Projects.ContainsByPredicate([&Def](const FActiveProject& A) { return A.ProjectId == Def.Id; })) { continue; }
				FXWCommand C = MakeCity(ECommandVerb::StartProject);
				C.Id = Def.Id;
				if (Def.ResultId == XWCrafting::EquipmentResultId) { ListCraft(C, T); }
				else { Try(C, T); }
			}
			if (!Out.Craft.bListed) { CloseMostCommon(ECommandVerb::StartProject, T, TEXT("NothingToStart"), XWText::Str(TEXT("Obs.NothingToStart"))); }

			// 停：在做的项目每个一条
			FTry Stop;
			for (const FActiveProject& A : City.Projects)
			{
				FXWCommand C = MakeCity(ECommandVerb::StopProject);
				C.Id = A.ProjectId;
				Try(C, Stop);
			}
			if (Stop.bFailed) { Close(ECommandVerb::StopProject, Stop, TEXT(""), TEXT("")); }
		}

		void ListCraft(const FXWCommand& C, FTry& T)
		{
			// 不带单子先查：卡在单子上（BadCraftOrder）就是能挂；别的原因算进挂项目的原因
			if (XWCommand::Check(World, C).Code != TEXT("BadCraftOrder")) { Try(C, T, false); return; }
			FDistrictHandle District;
			XWProject::CanStart(World, Out.City, C.Id, &District);
			FCraftParts& Parts = Out.Craft;
			Parts.bListed = true;
			Parts.Project = C.Id;
			Parts.BaseTier = XWCrafting::GetBaseTier(World, District);
			const FCivilization* Civ = World.GetEntities().FindCivilization(City.Civilization);
			if (!Civ) { return; }
			for (const FEquipmentDef& Def : XWEquipment::GetAll())
			{
				if (XWProgress::IsUnlocked(EUnlockType::Equipment, Def.Id, Civ->Progress, World.GetTrees())) { Parts.Equipment.Add(Def.Id); }
			}
			TArray<FItemHandle> Stored;
			XWItems::GetStoredIn(World, World.GetCities().GetCapitalOf(City.Civilization), Stored);
			for (FItemHandle H : Stored)
			{
				const FItemInstance* It = World.Items.Find(H);
				const FItemDef* Def = It ? XWItems::FindDef(It->DefId) : nullptr;
				if (Def && Def->Category == XWItems::GetAppeasementCategory()) { Parts.Appeasements.Add(H); }
			}
			for (const TPair<FName, float>& Stock : Civ->ResourceStockpile)
			{
				const FResourceDefinition* Def = Stock.Value > 0.0f ? XWResources::Find(Stock.Key) : nullptr;
				if (!Def) { continue; }
				if (Def->Class == EResourceClass::Luxury && XWEquipment::FindSetForResource(Stock.Key)) { Parts.Luxuries.Add(Stock.Key); }
				else if (Def->Class == EResourceClass::Strategic) { Parts.Strategics.Add(Stock.Key); }
			}
			Parts.Luxuries.Sort(FNameLexicalLess());   // 存量表是哈希表：排个序，确定
			Parts.Strategics.Sort(FNameLexicalLess());
		}

		void ListBuyTiles()
		{
			// 周围能买的格（有价钱的），每格一条；一格都买不了就无关
			FTry T;
			for (const FObservedTile& X : Out.Tiles)
			{
				const float Cost = XWBorders::GetTileGoldCost(World, Out.City, X.Tile);
				if (Cost < 0.0f) { continue; }
				Out.TilePrices.Add(X.Tile, Cost);
				FXWCommand C = MakeCity(ECommandVerb::BuyTile);
				C.Tile = X.Tile;
				if (Try(C, T)) { Out.ActionCosts.Add(Out.Actions.Num() - 1, Cost); }
			}
			if (T.bFailed) { CloseMostCommon(ECommandVerb::BuyTile, T, TEXT(""), TEXT("")); }
		}

		void ListCityAttack()
		{
			// 看得见站着的敌人才相关；候选 = 有敌人的格
			TArray<int32> Tiles;
			for (const FObservedPerson& O : Out.People) { if (O.bHostile && !O.bDowned) { Tiles.AddUnique(O.Tile); } }
			if (Tiles.Num() == 0) { return; }
			Tiles.Sort();
			FTry T;
			for (int32 Tile : Tiles)
			{
				FXWCommand C = MakeCity(ECommandVerb::CityAttack);
				C.Tile = Tile;
				Try(C, T);
			}
			CloseMostCommon(ECommandVerb::CityAttack, T, TEXT(""), TEXT(""));
		}

		void ListRaze()
		{
			// 只在占下的那一回合相关
			if (City.CapturedTurn != World.GetCurrentTurn()) { return; }
			FTry T;
			Try(MakeCity(ECommandVerb::Raze), T);
			Close(ECommandVerb::Raze, T, TEXT(""), TEXT(""));
			FTry L;
			Try(MakeCity(ECommandVerb::Liberate), L);
			Close(ECommandVerb::Liberate, L, TEXT(""), TEXT(""));
		}

		void ListUnrest()
		{
			// 只在信仰动荡时相关
			if (!City.UnrestGod.IsSet()) { return; }
			for (ECommandVerb Verb : { ECommandVerb::Purge, ECommandVerb::Migrate })
			{
				FTry T;
				Try(MakeCity(Verb), T);
				Close(Verb, T, TEXT(""), TEXT(""));
			}
		}

		void ListTradeRoutes()
		{
			// 本文明见过城中心的别的城 × 要不要渗透（只对别国的城）
			const FCivilizationKnowledge* Knowledge = World.GetKnowledge(City.Civilization);
			if (!Knowledge) { return; }
			TArray<FCityHandle> All;
			World.GetCities().GetAllCities(All);
			FTry T;
			for (FCityHandle H : All)   // 注册表序，确定
			{
				const FCity* Other = World.GetCities().Find(H);
				if (H == Out.City || !Other || !Knowledge->IsExplored(Other->CenterTile)) { continue; }
				const int32 Variants = Other->Civilization != City.Civilization ? 2 : 1;
				for (int32 V = 0; V < Variants; ++V)
				{
					FXWCommand C = MakeCity(ECommandVerb::OpenTradeRoute);
					C.TargetCity = H;
					C.bFlag = V == 1;
					Try(C, T);
				}
			}
			if (T.bFailed) { CloseMostCommon(ECommandVerb::OpenTradeRoute, T, TEXT(""), TEXT("")); }
		}
	};


	// --- 最近发生的事：按身份过滤（AI b5，用户 2026-10-04 定） ---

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
		case EWorldEventKind::RogueSpawned:
			return true;
		default:
			return false;
		}
	}

	/** 神的变化：全世界都知道 */
	bool IsWorldWide(const FWorldEvent& E)
	{
		if (E.Kind != EWorldEventKind::Chronicle) { return false; }
		return XWChronicle::GetKindInfo((EChronicleKind)E.ChronicleKind).bWorldWide;   // 种类表的「谁知道」（编年史重构 C1）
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
			case EWorldEventKind::UnrestStarted:
			case EWorldEventKind::UnrestEnded:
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

	/** 文明 Me 认识的别国（注册表序）：见过它的城中心或人，或已有交战 / 代表团 / 商路 / 协议 / 提议（用户 2026-10-04 定乙） */
	void GetKnownCivs(const FXWWorld& World, FCivilizationHandle Me, TArray<FCivilizationHandle>& Out)
	{
		const FEntityRegistry& Entities = World.GetEntities();
		const FCivilization* Mine = Entities.FindCivilization(Me);
		const FCivilizationKnowledge* Knowledge = World.GetKnowledge(Me);
		if (!Mine) { return; }
		TSet<FCivilizationHandle> Remembered;
		if (Knowledge)
		{
			for (int32 T = 0; T < World.GetGrid().GetTileCount(); ++T)
			{
				const FLastKnownOccupant& Memory = Knowledge->GetLastKnownOccupant(T);
				if (Memory.bHasKnowledge && Memory.Civilization.IsSet()) { Remembered.Add(Memory.Civilization); }
			}
		}
		TArray<FCivilizationHandle> All;
		Entities.GetAllCivilizations(All);
		for (FCivilizationHandle Other : All)
		{
			const FCivilization* Civ = Entities.FindCivilization(Other);
			if (Other == Me || !Civ) { continue; }
			TArray<FCityHandle> Cities;
			World.GetCities().GetCitiesOf(Other, Cities);
			if (Civ->People.Num() == 0 && Cities.Num() == 0) { continue; }   // 覆灭了
			bool bKnown = Remembered.Contains(Other);
			if (!bKnown && Knowledge)
			{
				for (FPersonHandle H : Civ->People)
				{
					const FPerson* P = Entities.FindPerson(H);
					if (P && P->IsOnMap() && Knowledge->IsVisible(P->TileIndex)) { bKnown = true; break; }
				}
				for (FCityHandle H : Cities)
				{
					const FCity* City = World.GetCities().Find(H);
					if (City && Knowledge->IsExplored(City->CenterTile)) { bKnown = true; break; }
				}
			}
			if (!bKnown)
			{
				const FDiplomaticTie* Tie = XWDiplomacy::FindTie(Entities, Me, Other);
				bKnown = (Tie && Tie->State == (uint8)EDiplomaticState::War)
					|| Mine->DelegationsSent.Contains(Other) || Civ->DelegationsSent.Contains(Me)
					|| XWDiplomacy::HasTradeRouteBetween(World, Me, Other)
					|| Mine->Agreements.ContainsByPredicate([Other](const FDealAgreement& A) { return A.Receiver == Other; })
					|| Civ->Agreements.ContainsByPredicate([Me](const FDealAgreement& A) { return A.Receiver == Me; })
					|| Mine->DealOffers.Contains(Other) || Civ->DealOffers.Contains(Me);
			}
			if (bKnown) { Out.Add(Other); }
		}
	}

	bool PeaceOffered(const FXWWorld& World, FCivilizationHandle By, FCivilizationHandle Target)
	{
		const FDiplomaticTie* Tie = XWDiplomacy::FindTie(World.GetEntities(), By, Target);
		return Tie && Tie->State == (uint8)EDiplomaticState::War && Tie->PeaceOfferTurn != INDEX_NONE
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

	/**
	 * 王能做的事（AI 第 b4 步）：选研究、选信条、图纸提前、答复交易、外交逐条列；插政令、提交易给部件。
	 * 外交按每个认识的国家列，下不了的记在那个国家的块里（关系不对、对方没提的不记）。
	 */
	class FCivActionLister : public FListerBase
	{
	public:
		FCivActionLister(const FXWWorld& InWorld, const FCivilization& InCiv, FCivObservation& InOut)
			: FListerBase(InWorld, InOut.Issuer, InOut.Actions, InOut.Unavailable), Civ(InCiv), Out(InOut) {}

		void Run()
		{
			ListResearch();
			ListPolicies();
			ListCreeds();
			ListBlueprints();
			ListDiplomacy();
			ListDealAnswers();
			ListDealParts();
			ListDirections();
			ListSacrifice(Out.Civ, FCityHandle());
		}

	private:
		const FCivilization& Civ;
		FCivObservation& Out;

		void ListResearch()
		{
			FTry T;
			for (const FProgressNode& Node : World.GetTrees().GetAllNodes())
			{
				if (Civ.Progress.HasResearched(Node.Id) || Civ.Progress.GetCurrentResearch(Node.Tree) == Node.Id) { continue; }
				FXWCommand C = Make(ECommandVerb::SetResearch);
				C.Id = Node.Id;
				Try(C, T);
			}
			CloseMostCommon(ECommandVerb::SetResearch, T, TEXT("NothingToResearch"), XWText::Str(TEXT("Obs.NothingToResearch")));
		}

		void ListPolicies()
		{
			// 部件：每个槽能插哪些卡（插着的那张不算）
			if (Civ.Policies.Slots.Num() == 0) { return; }
			FTry T;
			for (int32 Slot = 0; Slot < Civ.Policies.Slots.Num(); ++Slot)
			{
				FPolicySlotParts Parts;
				Parts.Slot = Slot;
				for (const FPolicyCardDef& Card : XWPolicy::GetPolicyCards())
				{
					if (Civ.Policies.Slots[Slot].Card == Card.Id) { continue; }
					FXWCommand C = Make(ECommandVerb::SlotPolicy);
					C.Id = Card.Id;
					C.Slot = Slot;
					if (Try(C, T, false)) { Parts.Cards.Add(Card.Id); }
				}
				if (Parts.Cards.Num() > 0) { Out.PolicyParts.Add(MoveTemp(Parts)); }
			}
			if (Out.PolicyParts.Num() == 0) { CloseMostCommon(ECommandVerb::SlotPolicy, T, TEXT("NothingToSlot"), XWText::Str(TEXT("Obs.NothingToSlot2"))); }
		}

		void ListCreeds()
		{
			FTry T;
			for (const FCreedDef& Def : XWCreeds::GetAll())
			{
				FXWCommand C = Make(ECommandVerb::ChooseCreed);
				C.Id = Def.Id;
				Try(C, T);
			}
			CloseMostCommon(ECommandVerb::ChooseCreed, T, TEXT("NothingToChoose"), XWText::Str(TEXT("Obs.NothingToChoose")));
		}

		/** 定方针（g5d）：方针表每条一个候选（`Ids` 只放这一条）；大模型最多选「方针最多几条」条，读答案时拼成一条令 */
		void ListDirections()
		{
			FTry T;
			for (const XWAIRules::FDirectionDef& Def : XWAIRules::GetDirections())
			{
				FXWCommand C = Make(ECommandVerb::SetDirection);
				C.Ids = { Def.Id };
				Try(C, T);
			}
		}

		void ListBlueprints()
		{
			// 没解开的图纸，排第一的那张不列（已经在最前面）
			bool bFirst = true;
			FTry T;
			for (const FSkillBlueprint& B : Civ.SkillBlueprints)
			{
				if (B.bUnlocked) { continue; }
				if (bFirst) { bFirst = false; continue; }
				FXWCommand C = Make(ECommandVerb::PrioritizeBlueprint);
				C.Id = B.Skill;
				Try(C, T);
			}
			if (T.bFailed) { CloseMostCommon(ECommandVerb::PrioritizeBlueprint, T, TEXT(""), TEXT("")); }
		}

		void ListDiplomacy()
		{
			static const ECommandVerb Verbs[] = { ECommandVerb::Guard, ECommandVerb::LiftGuard, ECommandVerb::FormalWar, ECommandVerb::SurpriseWar,
				ECommandVerb::HolyWar, ECommandVerb::ProposePeace, ECommandVerb::AcceptPeace, ECommandVerb::RejectPeace, ECommandVerb::SendDelegation };
			for (FObservedCiv& Other : Out.Others)
			{
				for (ECommandVerb Verb : Verbs)
				{
					FXWCommand C = Make(Verb);
					C.TargetCiv = Other.Handle;
					const FCommandResult R = XWCommand::Check(World, C);
					if (R.bOk) { Actions.Add(C); }
					else if (R.Code != TEXT("WrongState") && R.Code != TEXT("NoOffer")) { Other.Blocked.Add({ Verb, R.Code, R.Text }); }
				}
			}
		}

		void ListDealAnswers()
		{
			for (const TPair<FCivilizationHandle, FDealOffer>& Offer : Out.OffersToMe)
			{
				for (bool bAccept : { true, false })
				{
					FXWCommand C = Make(ECommandVerb::AnswerDeal);
					C.TargetCiv = Offer.Key;
					C.bFlag = bAccept;
					const FCommandResult R = XWCommand::Check(World, C);
					if (R.bOk) { Actions.Add(C); }
					else
					{
						const FCivilization* From = World.GetEntities().FindCivilization(Offer.Key);
						Unavailables.Add({ ECommandVerb::AnswerDeal, R.Code, XWText::Fmt(bAccept ? TEXT("Obs.AcceptOffer") : TEXT("Obs.RejectOffer"), TEXT("Civ"), FText::FromString(From ? From->Name : FString()), TEXT("Reason"), FText::FromString(R.Text)) });
					}
				}
			}
		}

		void ListDealParts()
		{
			// 部件：和有商路的国家，我能给的、我能要的。对方的家底 L3 才知道（用户 2026-10-04 定甲）
			const FEntityRegistry& Entities = World.GetEntities();
			bool bAnyPartner = false;
			for (const FObservedCiv& Other : Out.Others)
			{
				if (!Other.bTradeRoute) { continue; }
				bAnyPartner = true;
				const FCivilization* Them = Entities.FindCivilization(Other.Handle);
				if (!Them) { continue; }
				FDealParts Parts;
				Parts.Partner = Other.Handle;
				AddSide(Out.Civ, Civ, /*bKnowAll*/ true, Parts.CanGive);
				AddSide(Other.Handle, *Them, Other.Intel >= EIntelLayer::Domestic, Parts.CanAsk);
				// 犹格文明不收城（玩家介入 A-1）：收方是它的那一侧不列城
				auto IsCity = [](const FDealItem& D) { return (EDealItemKind)D.Kind == EDealItemKind::City; };
				if (World.IsOneCityCivilization(Other.Handle)) { Parts.CanGive.RemoveAll(IsCity); }
				if (World.IsOneCityCivilization(Out.Civ)) { Parts.CanAsk.RemoveAll(IsCity); }
				Out.DealParts.Add(MoveTemp(Parts));
			}
			if (!bAnyPartner && Out.Others.Num() > 0)
			{
				Unavailables.Add({ ECommandVerb::ProposeDeal, TEXT("NoTradeRoute"), XWText::Str(TEXT("Obs.NoTradeRoute")) });
			}
		}

		/** 一方能拿出来的东西；bKnowAll = false 时只列不用知道家底的项，数量写 -1（不知道） */
		void AddSide(FCivilizationHandle Giver, const FCivilization& G, bool bKnowAll, TArray<FDealItem>& Out2) const
		{
			auto Add = [&Out2](EDealItemKind Kind, float Amount, FName Id = NAME_None, FItemHandle Item = FItemHandle(), FCityHandle City = FCityHandle())
			{
				FDealItem D;
				D.Kind = (uint8)Kind;
				D.Amount = Amount;
				D.Id = Id;
				D.Item = Item;
				D.City = City;
				Out2.Add(D);
			};
			Add(EDealItemKind::Gold, bKnowAll ? FMath::FloorToFloat(G.Treasury.Get(EYieldType::Gold)) : -1.0f);
			Add(EDealItemKind::GoldPerTurn, bKnowAll ? FMath::FloorToFloat(World.ComputeCivilizationYields(Giver).Get(EYieldType::Gold)) : -1.0f);
			Add(EDealItemKind::NoPreachPromise, 0.0f);
			Add(EDealItemKind::OpenBorders, 0.0f);
			// 城：首都不能交；对方的只列我见过的
			const FCivilizationKnowledge* Knowledge = World.GetKnowledge(Out.Civ);
			TArray<FCityHandle> Cities;
			World.GetCities().GetCitiesOf(Giver, Cities);
			for (FCityHandle H : Cities)
			{
				const FCity* City = World.GetCities().Find(H);
				if (!City || City->bIsCapital) { continue; }
				if (Giver != Out.Civ && (!Knowledge || !Knowledge->IsExplored(City->CenterTile))) { continue; }
				Add(EDealItemKind::City, 0.0f, NAME_None, FItemHandle(), H);
			}
			if (!bKnowAll) { return; }
			TArray<TPair<FName, float>> Stock;
			SortedStockpile(G, Stock);
			for (const TPair<FName, float>& S : Stock) { Add(EDealItemKind::Resource, FMath::FloorToFloat(S.Value), S.Key); }
			for (FCityHandle H : Cities)
			{
				TArray<FItemHandle> Stored;
				XWItems::GetStoredIn(World, H, Stored);
				for (FItemHandle Item : Stored) { if (XWDiplomacy::CanTradeItem(World, Item, Giver)) { Add(EDealItemKind::Item, 1.0f, NAME_None, Item); } }
			}
			for (const FSkillBlueprint& B : G.SkillBlueprints) { if (B.bUnlocked) { Add(EDealItemKind::Blueprint, 0.0f, B.Skill); } }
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
	EventsForPerson(World, Handle, *P, Out.Events);
	if (Center == INDEX_NONE || !Knowledge || !MyCiv)   // 没文明的人没有认知地图：只知道自己
	{
		FActionLister(World, Handle, *P, Out).Run();
		return Out;
	}

	TArray<int32> Disk;
	World.GetGrid().GetSpiral(Center, World.AIParams.ObsRadius, Disk);
	Disk.Sort();   // 按格序，确定
	ObserveArea(World, *P, Handle, Disk, Out.Tiles, Out.People, Out.Cities);
	FActionLister(World, Handle, *P, Out).Run();
	return Out;
}

FCityObservation ObserveCity(const FXWWorld& World, FCityHandle CityHandle)
{
	FCityObservation Out;
	Out.Turn = World.GetCurrentTurn();
	Out.City = CityHandle;
	const FCity* City = World.GetCities().Find(CityHandle);
	if (!City) { return Out; }

	// 下令的人：在任的城主；空缺或出城时是王（同指令层的权限，C-1b）
	if (XWGovernor::IsGovernorPresent(CityHandle, World)) { Out.Issuer = City->Governor; }
	else if (City->Civilization.IsSet())
	{
		const FPersonHandle King = XWDiplomacy::GetKing(World, City->Civilization);
		if (World.GetEntities().FindPerson(King)) { Out.Issuer = King; Out.bIssuerIsKing = true; }
	}

	// --- 本城 ---
	Out.Population = City->GetPopulation();
	Out.Food = City->FoodStockpile;
	Out.FoodNeeded = XWCityGrowth::GetFoodRequiredForNextPop(Out.Population, World.GrowthParams,
		XWCreeds::GetEffect(World, City->Civilization, TEXT("GrowthFoodPercent")));
	Out.Housing = City->Housing;
	Out.Loyalty = City->Loyalty;
	Out.LoyaltyLevel = GetLoyaltyLevelName(GetLoyaltyLevel(City->Loyalty));
	const FCitySerenity Serenity = XWSerenity::ComputeCitySerenity(CityHandle, World);
	Out.SerenitySurplus = Serenity.GetSurplus();
	Out.SerenityLevel = GetSerenityLevelName(Serenity.GetLevel());
	Out.Yields = World.ComputeCityYields(CityHandle);
	if (const FCivilization* Civ = World.GetEntities().FindCivilization(City->Civilization)) { Out.Treasury = Civ->Treasury; }
	Out.Queue = City->ProductionQueue;
	Out.Projects = City->Projects;
	World.GetDistricts().GetDistrictsOf(CityHandle, Out.Districts);
	Out.bWalls = XWCityDefense::GetWallReduction(World, CityHandle) > 0.0f;
	Out.Defender = XWCityDefense::GetDefender(World, CityHandle);
	Out.Shooter = XWCityDefense::GetShooter(World, CityHandle);
	Out.bCanShoot = XWCityDefense::CanShoot(World, CityHandle);
	Out.UnrestGod = City->UnrestGod;
	Out.UnrestTurn = City->UnrestTurn;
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
	const FPersonHandle King = City->Civilization.IsSet() ? XWDiplomacy::GetKing(World, City->Civilization) : FPersonHandle();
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
	if (Out.Issuer.IsSet()) { FCityActionLister(World, *City, Out).Run(); }
	return Out;
}

FCivObservation ObserveCivilization(const FXWWorld& World, FCivilizationHandle CivHandle)
{
	FCivObservation Out;
	Out.Turn = World.GetCurrentTurn();
	Out.Civ = CivHandle;
	const FEntityRegistry& Entities = World.GetEntities();
	const FCivilization* Civ = Entities.FindCivilization(CivHandle);
	if (!Civ) { return Out; }
	const FPersonHandle King = XWDiplomacy::GetKing(World, CivHandle);
	if (Entities.FindPerson(King)) { Out.Issuer = King; }

	// --- 本文明 ---
	Out.Treasury = Civ->Treasury;
	Out.Yields = World.ComputeCivilizationYields(CivHandle);
	Out.WarWeariness = Civ->WarWeariness;
	Out.Era = Civ->Progress.Era;
	for (int32 T = 0; T < (int32)EProgressTree::Num; ++T)
	{
		const FName Node = Civ->Progress.GetCurrentResearch((EProgressTree)T);
		Out.Research.Add(Node);
		Out.ResearchInvested.Add(Node.IsNone() ? 0.0f : Civ->Progress.GetInvested(Node));
	}
	Out.Government = Civ->Policies.Government;
	Out.PolicySlots = Civ->Policies.Slots;
	for (int32 Layer = 1; Layer <= 7; ++Layer)
	{
		if (const FCreedDef* Creed = XWCreeds::GetChosen(World, CivHandle, Layer)) { Out.Creeds.Add(Creed->Id); }
	}
	Out.Directions = Civ->Directions;
	Out.DirectionTurn = Civ->DirectionTurn;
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
		S.LoyaltyLevel = GetLoyaltyLevelName(GetLoyaltyLevel(City->Loyalty));
		S.SerenityLevel = GetSerenityLevelName(XWSerenity::ComputeCitySerenity(H, World).GetLevel());
		S.bUnrest = City->UnrestGod.IsSet();
		S.bEngaged = XWCityDefense::IsEngaged(World, H);
		if (City->ProductionQueue.Num() > 0) { S.QueueHead = City->ProductionQueue[0].Describe(); }
		Out.Cities.Add(S);
	}
	Out.RankCounts.Init(0, (int32)ESequenceRank::Num);
	for (FPersonHandle H : Civ->People)
	{
		const FPerson* P = Entities.FindPerson(H);
		if (!P) { continue; }
		++Out.RankCounts[(int32)P->Rank];
		if (P->Rank != ESequenceRank::Mortal) { Out.Elites.Add(H); }
	}

	// --- 外交：只列认识的国家，按情报层裁剪 ---
	TArray<FCivilizationHandle> Known;
	GetKnownCivs(World, CivHandle, Known);
	const FCivilizationKnowledge* Knowledge = World.GetKnowledge(CivHandle);
	for (FCivilizationHandle Other : Known)
	{
		const FCivilization* Them = Entities.FindCivilization(Other);
		FObservedCiv O;
		O.Handle = Other;
		O.Intel = XWDiplomacy::GetIntelLevel(World, CivHandle, Other);
		if (const FDiplomaticTie* Tie = XWDiplomacy::FindTie(Entities, CivHandle, Other)) { O.State = Tie->State; O.TruceUntil = Tie->TruceUntil; O.bWeDeclared = Tie->bDeclaredByUs; }
		O.bWeOfferPeace = PeaceOffered(World, CivHandle, Other);
		O.bTheyOfferPeace = PeaceOffered(World, Other, CivHandle);
		O.MyOpinion = XWDiplomacy::ComputeOpinion(World, CivHandle, Other);
		O.MyFaithFriction = XWDiplomacy::GetFaithFriction(Entities, CivHandle, Other);
		TArray<FCityHandle> TheirCities;
		World.GetCities().GetCitiesOf(Other, TheirCities);
		for (FCityHandle H : TheirCities)
		{
			const FCity* City = World.GetCities().Find(H);
			if (City && Knowledge && Knowledge->IsExplored(City->CenterTile)) { O.SeenCities.Add(H); }
		}
		O.bTradeRoute = XWDiplomacy::HasTradeRouteBetween(World, CivHandle, Other);
		O.bDelegationSent = Civ->DelegationsSent.Contains(Other);
		O.bDelegationReceived = Them->DelegationsSent.Contains(CivHandle);
		if (O.Intel >= EIntelLayer::Surface)
		{
			O.King = XWDiplomacy::GetKing(World, Other);
			O.God = Them->PrimaryGod;
			O.TheirOpinion = XWDiplomacy::ComputeOpinion(World, Other, CivHandle);
			O.CityCount = TheirCities.Num();
			for (FCivilizationHandle Third : Known)
			{
				if (Third == Other) { continue; }
				if (const FDiplomaticTie* Tie = XWDiplomacy::FindTie(Entities, Other, Third)) { O.ThirdParties.Add({ Third, Tie->State }); }
			}
		}
		if (O.Intel >= EIntelLayer::Domestic)
		{
			O.Treasury = Them->Treasury;
			for (int32 T = 0; T < (int32)EProgressTree::Num; ++T) { O.Research.Add(Them->Progress.GetCurrentResearch((EProgressTree)T)); }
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

	// 协议与提议（协议记在给出方，提议记在提议方）
	Out.AgreementsGiven = Civ->Agreements;
	TArray<FCivilizationHandle> All;
	Entities.GetAllCivilizations(All);
	for (FCivilizationHandle Other : All)
	{
		const FCivilization* Them = Entities.FindCivilization(Other);
		if (Other == CivHandle || !Them) { continue; }
		for (const FDealAgreement& A : Them->Agreements) { if (A.Receiver == CivHandle) { Out.AgreementsReceived.Add({ Other, A }); } }
		const FDealOffer* Offer = Them->DealOffers.Find(CivHandle);
		if (Offer && World.GetCurrentTurn() - Offer->Turn <= World.DiplomacyParams.DealOfferTurns) { Out.OffersToMe.Add({ Other, *Offer }); }
		const FDealOffer* Mine = Civ->DealOffers.Find(Other);
		if (Mine && World.GetCurrentTurn() - Mine->Turn <= World.DiplomacyParams.DealOfferTurns) { Out.OffersFromMe.Add({ Other, *Mine }); }
	}

	EventsForCiv(World, CivHandle, Known, Out.Events);
	if (Out.Issuer.IsSet()) { FCivActionLister(World, *Civ, Out).Run(); }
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
	/** 指令里一个 Id 的中文名：按指令种类先猜是哪张表，再挨个表查；查不到返回空串（g5b：给大模型列候选要看得懂） */
	FString IdDisplayName(const FXWWorld& World, const FXWCommand& C, FName Id)
	{
		if (C.Verb == ECommandVerb::SetDirection) { if (const XWAIRules::FDirectionDef* D = XWAIRules::FindDirection(Id)) { return D->Name; } }
		if (C.Verb == ECommandVerb::Improve) { if (const FImprovementDef* D = XWImprovements::Find(Id)) { return D->DisplayName; } }
		if (C.Verb == ECommandVerb::Trial) { if (const FLandmarkDef* D = XWLandmarks::Find(Id)) { return D->DisplayName; } }
		if (C.Verb == ECommandVerb::EnqueueDistrict || C.Verb == ECommandVerb::Purchase)
		{
			for (int32 T = 0; T < (int32)EDistrictType::Num; ++T)
			{
				if (Id == FName(GetDistrictTypeId((EDistrictType)T))) { return GetDistrictTypeName((EDistrictType)T); }
			}
		}
		if (C.Verb == ECommandVerb::SlotSkill || C.Verb == ECommandVerb::PrioritizeBlueprint)
		{
			const FString Skill = SkillName(Id);
			if (Skill != Id.ToString()) { return Skill; }
		}
		if (const FProgressNode* N = World.GetTrees().FindNode(Id)) { return N->DisplayName; }
		if (const FWonderDef* D = XWWonder::Find(Id)) { return D->DisplayName; }
		if (const FBuildingDef* D = XWBuilding::Find(Id)) { return D->DisplayName; }
		if (const FProjectDef* D = XWProject::Find(Id)) { return D->DisplayName; }
		if (const FCreedDef* D = XWCreeds::Find(Id)) { return D->Name; }
		if (const FPolicyCardDef* D = XWPolicy::FindCard(Id)) { return D->DisplayName; }
		if (const FEquipmentDef* D = XWEquipment::Find(Id)) { return D->Name; }
		if (const FResourceDefinition* D = XWResources::Find(Id)) { return D->DisplayName; }
		if (const FImprovementDef* D = XWImprovements::Find(Id)) { return D->DisplayName; }
		return FString();
	}

	FString IdText(const FXWWorld& World, const FXWCommand& C, FName Id)
	{
		const FString Name = IdDisplayName(World, C, Id);
		return Name.IsEmpty() ? Id.ToString() : FString::Printf(TEXT("%s（%s）"), *Name, *Id.ToString());
	}

	/** 献祭（D-2c）：谁主持、献谁、哪种仪式、花多少、得什么 */
	FString DescribeSacrifice(const FXWWorld& World, const FXWCommand& C)
	{
		const FRitualDef* Def = XWRituals::Find(C.Id);
		FString VictimText = PersonName(World, C.Target);
		const FItemInstance* Item = World.Items.Find(C.Item);
		if (Item)   // 供奉（D-3a）
		{
			const FItemDef* ItemDef = XWItems::FindDef(Item->DefId);
			VictimText = ItemDef ? ItemDef->DisplayName : Item->DefId.ToString();
			if (ItemDef && ItemDef->Category == XWItems::GetAppeasementCategory()) { VictimText += FString::Printf(TEXT("（%s）"), GetAppeasementTierName((EAppeasementTier)Item->Tier)); }
		}
		else if (const FPerson* V = World.GetEntities().FindPerson(C.Target), *HostP = World.GetEntities().FindPerson(C.Actor.IsSet() ? C.Actor : C.Issuer);
			V && HostP && V->Civilization.IsSet() && V->Civilization == HostP->Civilization)
		{
			VictimText = TEXT("本国的 ") + VictimText;
		}
		FString S = FString::Printf(TEXT("献祭 由 %s 主持，献 %s，%s"), *PersonName(World, C.Actor.IsSet() ? C.Actor : C.Issuer), *VictimText, Def ? *Def->Name : *C.Id.ToString());
		if (const FPerson* HostP = World.GetEntities().FindPerson(C.Actor.IsSet() ? C.Actor : C.Issuer); HostP && XWOracles::WouldAdvance(World, HostP->Civilization, C)) { S += TEXT("（合神谕）"); }   // D-3d
		int32 Turns = 0;
		float PerTurn = 0.0f;
		if (XWRituals::EstimateCost(World, C, Turns, PerTurn))
		{
			S += FString::Printf(TEXT("（%d 回合，国库神性共 %.0f）"), Turns, Turns * PerTurn);
		}
		if (Def && Def->Reward == ERitualReward::Prayer)
		{
			S += FString::Printf(TEXT(" → %s 加成「%s」"), *CityName(World, C.TargetCity), GetPrayerKindName((EPrayerKind)FMath::Clamp(C.Slot, 0, (int32)EPrayerKind::Num - 1)));
		}
		else if (Def && Item)
		{
			S += FString::Printf(TEXT(" → 理性 %.0f 归神，国库神性得 %.0f"), Item->StoredReason, Item->StoredReason * Def->RewardCoefficient);
		}
		else if (Def)
		{
			S += FString::Printf(TEXT(" → 国库神性回 %.0f"), XWRituals::GetVictimDivinity(World, C.Target) * (1.0f - Def->GodDivinityShare) * Def->RewardCoefficient);
		}
		return S;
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
		if (C.Slot != INDEX_NONE) { S += FString::Printf(TEXT(" 槽 %d"), C.Slot + 1); }
		if (C.TargetCity.IsSet()) { S += TEXT(" → ") + CityName(World, C.TargetCity); }   // 开商路、传教等：去哪座城
		if (C.TargetCiv.IsSet()) { S += TEXT(" 对 ") + CivName(World, C.TargetCiv); }   // 外交：对哪国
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
			O->SetStringField(TEXT("civilization"), Seen.bMonster ? FString(TEXT("怪物")) : CivName(World, Seen.Civilization));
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

	FString NameAndId(const FString& Name, FName Id) { return FString::Printf(TEXT("%s（%s）"), *Name, *Id.ToString()); }

	/** 最近发生的事：结构化参数原样给，种类写中文名 */
	TArray<TSharedPtr<FJsonValue>> EventsJson(const FXWWorld& World, const TArray<FWorldEvent>& Events)
	{
		TArray<TSharedPtr<FJsonValue>> A;
		for (const FWorldEvent& E : Events)
		{
			TSharedRef<FJsonObject> O = MakeShared<FJsonObject>();
			O->SetNumberField(TEXT("turn"), E.Turn);
			O->SetStringField(TEXT("kind"), E.Kind == EWorldEventKind::Chronicle ? FString(GetChronicleKindName((EChronicleKind)E.ChronicleKind)) : FString(GetWorldEventKindName(E.Kind)));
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

	return Write(Root, bPretty);
}

FString ToJson(const FXWWorld& World, const FCityObservation& Obs, bool bPretty)
{
	TSharedRef<FJsonObject> Root = MakeShared<FJsonObject>();
	Root->SetNumberField(TEXT("turn"), Obs.Turn);
	const FCity* City = World.GetCities().Find(Obs.City);

	// 本城
	TSharedRef<FJsonObject> Me = MakeShared<FJsonObject>();
	if (City)
	{
		Me->SetStringField(TEXT("name"), City->Name);
		Me->SetStringField(TEXT("civilization"), CivName(World, City->Civilization));
		Me->SetStringField(TEXT("oracle"), XWOracles::DescribeHand(World, City->Civilization));   // 本国手上的神谕（D-3d）
		if (City->bIsCapital) { Me->SetBoolField(TEXT("capital"), true); }
		Me->SetField(TEXT("tile"), TileValue(World, City->CenterTile));
		Me->SetStringField(TEXT("governor"), PersonName(World, City->Governor));
	}
	Me->SetStringField(TEXT("issuer"), PersonName(World, Obs.Issuer));
	if (Obs.bIssuerIsKing) { Me->SetBoolField(TEXT("issuerIsKing"), true); }
	Me->SetNumberField(TEXT("population"), Obs.Population);
	Me->SetNumberField(TEXT("food"), Round1(Obs.Food));
	Me->SetNumberField(TEXT("foodNeeded"), Round1(Obs.FoodNeeded));
	Me->SetNumberField(TEXT("housing"), Round1(Obs.Housing));
	Me->SetNumberField(TEXT("loyalty"), Round1(Obs.Loyalty));
	Me->SetStringField(TEXT("loyaltyLevel"), Obs.LoyaltyLevel);
	Me->SetNumberField(TEXT("serenitySurplus"), Round1(Obs.SerenitySurplus));
	Me->SetStringField(TEXT("serenityLevel"), Obs.SerenityLevel);
	TSharedRef<FJsonObject> Yields = MakeShared<FJsonObject>();
	for (int32 Y = 0; Y < (int32)EYieldType::Num; ++Y) { Yields->SetNumberField(GetYieldName((EYieldType)Y), Round1(Obs.Yields.Get((EYieldType)Y))); }
	Me->SetObjectField(TEXT("yields"), Yields);
	TSharedRef<FJsonObject> Treasury = MakeShared<FJsonObject>();
	for (EYieldType Y : { EYieldType::Gold, EYieldType::Faith, EYieldType::Divinity }) { Treasury->SetNumberField(GetYieldName(Y), Round1(Obs.Treasury.Get(Y))); }
	Me->SetObjectField(TEXT("treasury"), Treasury);
	TArray<TSharedPtr<FJsonValue>> Queue;
	for (const FProductionItem& Item : Obs.Queue)
	{
		TSharedRef<FJsonObject> O = MakeShared<FJsonObject>();
		O->SetStringField(TEXT("item"), Item.Describe());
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
		O->SetStringField(TEXT("district"), GetDistrictTypeName(D->Type));
		O->SetField(TEXT("tile"), TileValue(World, D->TileIndex));
		TArray<TSharedPtr<FJsonValue>> A;
		for (const FDistrictBuilding& B : D->Buildings)
		{
			const FBuildingDef* Def = XWBuilding::Find(B.Id);
			A.Add(MakeShared<FJsonValueString>(Def ? NameAndId(Def->DisplayName, B.Id) : B.Id.ToString()));
		}
		O->SetArrayField(TEXT("buildings"), A);
		A.Reset();
		for (FPersonHandle H : D->Specialists) { A.Add(MakeShared<FJsonValueString>(PersonName(World, H))); }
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
	if (Obs.UnrestGod.IsSet())
	{
		TSharedRef<FJsonObject> O = MakeShared<FJsonObject>();
		const FGod* God = World.GetGods().Find(Obs.UnrestGod);
		O->SetStringField(TEXT("god"), God ? God->Name : FString());
		O->SetNumberField(TEXT("since"), Obs.UnrestTurn);
		Me->SetObjectField(TEXT("unrest"), O);
	}
	TArray<TSharedPtr<FJsonValue>> Vault;
	for (FItemHandle H : Obs.Vault) { Vault.Add(MakeShared<FJsonValueString>(FString::Printf(TEXT("%s（%s）"), *XWItems::Describe(World, H), *HandleText(H.Index, H.Generation)))); }
	Me->SetArrayField(TEXT("vault"), Vault);
	Root->SetObjectField(TEXT("city"), Me);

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
		if (const FDistrict* D = World.GetDistricts().Find(C.SpecialistAt)) { O->SetStringField(TEXT("specialistAt"), GetDistrictTypeName(D->Type)); }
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

	// 组合的部件：决策方挑好再下令
	TArray<TSharedPtr<FJsonValue>> Sites;
	for (const FPlacementParts& Parts : Obs.DistrictSites)
	{
		TSharedRef<FJsonObject> O = MakeShared<FJsonObject>();
		O->SetStringField(TEXT("district"), NameAndId(GetDistrictTypeName(Parts.DistrictType), FName(GetDistrictTypeId(Parts.DistrictType))));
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
		O->SetNumberField(TEXT("baseTier"), Parts.BaseTier);
		TArray<TSharedPtr<FJsonValue>> A;
		for (FName Id : Parts.Equipment)
		{
			const FEquipmentDef* Def = XWEquipment::Find(Id);
			if (!Def) { continue; }
			TSharedRef<FJsonObject> E = MakeShared<FJsonObject>();
			E->SetStringField(TEXT("equipment"), NameAndId(Def->Name, Id));
			E->SetNumberField(TEXT("appeasements"), Def->Appeasements);
			if (Def->AppeasementKinds.Num() > 0) { E->SetStringField(TEXT("appeasementKinds"), FString::Join(Def->AppeasementKinds, TEXT(" | "))); }
			E->SetNumberField(TEXT("luxuryUnits"), Def->LuxuryUnits);
			E->SetNumberField(TEXT("strategicUnits"), Def->StrategicUnits);
			E->SetNumberField(TEXT("gold"), Round1(XWCrafting::GetGoldCost(Id)));
			A.Add(MakeShared<FJsonValueObject>(E));
		}
		O->SetArrayField(TEXT("equipment"), A);
		A.Reset();
		for (FItemHandle H : Parts.Appeasements) { A.Add(MakeShared<FJsonValueString>(FString::Printf(TEXT("%s（%s）"), *XWItems::Describe(World, H), *HandleText(H.Index, H.Generation)))); }
		O->SetArrayField(TEXT("appeasements"), A);
		const FCivilization* Civ = City ? World.GetEntities().FindCivilization(City->Civilization) : nullptr;
		for (const TPair<const TCHAR*, const TArray<FName>*>& Side : { TPair<const TCHAR*, const TArray<FName>*>(TEXT("luxuries"), &Parts.Luxuries), TPair<const TCHAR*, const TArray<FName>*>(TEXT("strategics"), &Parts.Strategics) })
		{
			A.Reset();
			for (FName Id : *Side.Value)
			{
				const FResourceDefinition* Def = XWResources::Find(Id);
				A.Add(MakeShared<FJsonValueString>(FString::Printf(TEXT("%s（%s）× %.0f"), Def ? *Def->DisplayName : *Id.ToString(), *Id.ToString(), Civ ? Civ->GetStockpile(Id) : 0.0f)));
			}
			O->SetArrayField(Side.Key, A);
		}
		Root->SetObjectField(TEXT("craft"), O);
	}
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
		for (int32 I = 0; I < (int32)EOpinionSource::Num; ++I)
		{
			if (B.Contributions[I] != 0.0f) { Parts->SetNumberField(GetOpinionSourceName((EOpinionSource)I), Round1(B.Contributions[I])); }
		}
		O->SetObjectField(TEXT("parts"), Parts);
		return O;
	}

	TSharedRef<FJsonObject> YieldsJson(const FYields& Y, bool bTreasuryOnly)
	{
		TSharedRef<FJsonObject> O = MakeShared<FJsonObject>();
		if (bTreasuryOnly)
		{
			for (EYieldType T : { EYieldType::Gold, EYieldType::Faith, EYieldType::Divinity }) { O->SetNumberField(GetYieldName(T), Round1(Y.Get(T))); }
		}
		else
		{
			for (int32 T = 0; T < (int32)EYieldType::Num; ++T) { O->SetNumberField(GetYieldName((EYieldType)T), Round1(Y.Get((EYieldType)T))); }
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
			A.Add(MakeShared<FJsonValueString>(FString::Printf(TEXT("%s（%s）× %.0f"), Def ? *Def->DisplayName : *S.Key.ToString(), *S.Key.ToString(), S.Value)));
		}
		return A;
	}

	FString ItemText(const FXWWorld& World, FItemHandle H)
	{
		return FString::Printf(TEXT("%s（%s）"), *XWItems::Describe(World, H), *HandleText(H.Index, H.Generation));
	}

	TSharedRef<FJsonObject> DealItemJson(const FXWWorld& World, const FDealItem& D)
	{
		TSharedRef<FJsonObject> O = MakeShared<FJsonObject>();
		const EDealItemKind Kind = (EDealItemKind)D.Kind;
		O->SetStringField(TEXT("kind"), GetDealItemKindId(Kind));
		if (Kind == EDealItemKind::Gold || Kind == EDealItemKind::GoldPerTurn || Kind == EDealItemKind::Resource)
		{
			if (D.Amount < 0.0f) { O->SetStringField(TEXT("amount"), TEXT("不知道")); }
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
		O->SetStringField(TEXT("kind"), GetDealItemKindId((EDealItemKind)A.Kind));
		if (A.Amount != 0.0f) { O->SetNumberField(TEXT("amount"), A.Amount); }
		O->SetNumberField(TEXT("untilTurn"), A.UntilTurn);
		return O;
	}
}

FString ToJson(const FXWWorld& World, const FCivObservation& Obs, bool bPretty)
{
	TSharedRef<FJsonObject> Root = MakeShared<FJsonObject>();
	Root->SetNumberField(TEXT("turn"), Obs.Turn);
	const FCivilization* Civ = World.GetEntities().FindCivilization(Obs.Civ);

	// 本文明
	TSharedRef<FJsonObject> Me = MakeShared<FJsonObject>();
	if (Civ)
	{
		Me->SetStringField(TEXT("name"), Civ->Name);
		Me->SetStringField(TEXT("god"), GodName(World, Civ->PrimaryGod));
		Me->SetStringField(TEXT("oracle"), XWOracles::DescribeHand(World, Obs.Civ));   // 手上的神谕（D-3d）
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
		O->SetStringField(TEXT("tree"), GetProgressTreeName((EProgressTree)T));
		O->SetStringField(TEXT("node"), NodeName(World, Obs.Research[T]));
		O->SetNumberField(TEXT("invested"), Round1(Obs.ResearchInvested[T]));
		Research.Add(MakeShared<FJsonValueObject>(O));
	}
	Me->SetArrayField(TEXT("research"), Research);
	const FGovernmentDef* Gov = XWPolicy::FindGovernment(Obs.Government);
	Me->SetStringField(TEXT("government"), Gov ? NameAndId(Gov->DisplayName, Obs.Government) : Obs.Government.ToString());
	TArray<TSharedPtr<FJsonValue>> Slots;
	for (int32 I = 0; I < Obs.PolicySlots.Num(); ++I)
	{
		TSharedRef<FJsonObject> O = MakeShared<FJsonObject>();
		O->SetNumberField(TEXT("slot"), I);
		O->SetStringField(TEXT("type"), GetPolicySlotTypeName(Obs.PolicySlots[I].Type));
		const FPolicyCardDef* Card = XWPolicy::FindCard(Obs.PolicySlots[I].Card);
		O->SetStringField(TEXT("card"), Card ? NameAndId(Card->DisplayName, Card->Id) : FString());
		Slots.Add(MakeShared<FJsonValueObject>(O));
	}
	Me->SetArrayField(TEXT("policies"), Slots);
	TArray<TSharedPtr<FJsonValue>> Creeds;
	for (FName Id : Obs.Creeds)
	{
		const FCreedDef* Def = XWCreeds::Find(Id);
		Creeds.Add(MakeShared<FJsonValueString>(Def ? NameAndId(Def->Name, Id) : Id.ToString()));
	}
	Me->SetArrayField(TEXT("creeds"), Creeds);
	{
		TArray<FString> Names;
		for (FName Id : Obs.Directions)
		{
			const XWAIRules::FDirectionDef* Def = XWAIRules::FindDirection(Id);
			Names.Add(Def ? NameAndId(Def->Name, Id) : Id.ToString());
		}
		Me->SetStringField(TEXT("directions"), Names.Num() > 0
			? FString::Printf(TEXT("%s（第 %d 回合定）"), *FString::Join(Names, TEXT("、")), Obs.DirectionTurn) : FString(TEXT("还没定")));
	}
	TArray<TSharedPtr<FJsonValue>> Blueprints;
	for (const FSkillBlueprint& B : Obs.Blueprints)
	{
		Blueprints.Add(MakeShared<FJsonValueString>(FString::Printf(TEXT("%s%s"), *NameAndId(SkillName(B.Skill), B.Skill), B.bUnlocked ? TEXT("（已解开）") : TEXT(""))));
	}
	Me->SetArrayField(TEXT("blueprints"), Blueprints);
	Me->SetArrayField(TEXT("stockpile"), StockJson(Obs.Stockpile));
	TArray<TSharedPtr<FJsonValue>> Cities;
	for (const FCitySummary& S : Obs.Cities)
	{
		TSharedRef<FJsonObject> O = MakeShared<FJsonObject>();
		const FCity* City = World.GetCities().Find(S.Handle);
		O->SetStringField(TEXT("name"), CityName(World, S.Handle));
		if (City) { O->SetStringField(TEXT("governor"), PersonName(World, City->Governor)); }
		O->SetNumberField(TEXT("population"), S.Population);
		O->SetStringField(TEXT("loyaltyLevel"), S.LoyaltyLevel);
		O->SetStringField(TEXT("serenityLevel"), S.SerenityLevel);
		if (S.bUnrest) { O->SetBoolField(TEXT("unrest"), true); }
		if (S.bEngaged) { O->SetBoolField(TEXT("engaged"), true); }
		if (!S.QueueHead.IsEmpty()) { O->SetStringField(TEXT("building"), S.QueueHead); }
		Cities.Add(MakeShared<FJsonValueObject>(O));
	}
	Me->SetArrayField(TEXT("cities"), Cities);
	TSharedRef<FJsonObject> Ranks = MakeShared<FJsonObject>();
	for (int32 R = 0; R < Obs.RankCounts.Num(); ++R) { if (Obs.RankCounts[R] > 0) { Ranks->SetNumberField(GetSequenceRankName((ESequenceRank)R), Obs.RankCounts[R]); } }
	Me->SetObjectField(TEXT("people"), Ranks);
	TArray<TSharedPtr<FJsonValue>> Elites;
	for (FPersonHandle H : Obs.Elites)
	{
		const FPerson* P = World.GetEntities().FindPerson(H);
		if (!P) { continue; }
		TSharedRef<FJsonObject> O = MakeShared<FJsonObject>();
		O->SetStringField(TEXT("name"), P->Name);
		O->SetStringField(TEXT("rank"), GetSequenceRankName(P->Rank));
		if (P->IsOnMap()) { O->SetField(TEXT("tile"), TileValue(World, P->TileIndex)); }
		else { O->SetStringField(TEXT("inCity"), CityName(World, World.GetCities().GetCityOf(H))); }
		Elites.Add(MakeShared<FJsonValueObject>(O));
	}
	Me->SetArrayField(TEXT("elites"), Elites);
	Root->SetObjectField(TEXT("civilization"), Me);

	// 别国
	TArray<TSharedPtr<FJsonValue>> Others;
	for (const FObservedCiv& C : Obs.Others)
	{
		TSharedRef<FJsonObject> O = MakeShared<FJsonObject>();
		O->SetStringField(TEXT("name"), CivName(World, C.Handle));
		O->SetStringField(TEXT("intel"), GetIntelLayerName(C.Intel));
		O->SetStringField(TEXT("relation"), GetDiplomaticStateName((EDiplomaticState)C.State));
		if (C.TruceUntil != INDEX_NONE && C.TruceUntil >= Obs.Turn) { O->SetNumberField(TEXT("truceUntil"), C.TruceUntil); }
		if (C.bTheyOfferPeace) { O->SetBoolField(TEXT("theyOfferPeace"), true); }
		if (C.bWeOfferPeace) { O->SetBoolField(TEXT("weOfferPeace"), true); }
		if (C.State == (uint8)EDiplomaticState::War) { O->SetBoolField(TEXT("weDeclared"), C.bWeDeclared); }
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
				X->SetStringField(TEXT("relation"), GetDiplomaticStateName((EDiplomaticState)T.Value));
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

	// 协议与提议
	TArray<TSharedPtr<FJsonValue>> Agreements;
	for (const FDealAgreement& A : Obs.AgreementsGiven)
	{
		TSharedRef<FJsonObject> O = AgreementJson(World, A.Receiver, A);
		O->SetStringField(TEXT("direction"), TEXT("我给出"));
		Agreements.Add(MakeShared<FJsonValueObject>(O));
	}
	for (const TPair<FCivilizationHandle, FDealAgreement>& P : Obs.AgreementsReceived)
	{
		TSharedRef<FJsonObject> O = AgreementJson(World, P.Key, P.Value);
		O->SetStringField(TEXT("direction"), TEXT("给我的"));
		Agreements.Add(MakeShared<FJsonValueObject>(O));
	}
	Root->SetArrayField(TEXT("agreements"), Agreements);
	Root->SetArrayField(TEXT("offersToMe"), OffersJson(World, Obs.OffersToMe));
	Root->SetArrayField(TEXT("offersFromMe"), OffersJson(World, Obs.OffersFromMe));

	Root->SetArrayField(TEXT("actions"), ActionsJson(World, Obs.Actions, nullptr));
	Root->SetArrayField(TEXT("unavailable"), UnavailableJson(Obs.Unavailable));
	Root->SetArrayField(TEXT("events"), EventsJson(World, Obs.Events));

	// 组合的部件
	TArray<TSharedPtr<FJsonValue>> PolicyParts;
	for (const FPolicySlotParts& Parts : Obs.PolicyParts)
	{
		TSharedRef<FJsonObject> O = MakeShared<FJsonObject>();
		O->SetNumberField(TEXT("slot"), Parts.Slot);
		TArray<TSharedPtr<FJsonValue>> A;
		for (FName Id : Parts.Cards)
		{
			const FPolicyCardDef* Card = XWPolicy::FindCard(Id);
			A.Add(MakeShared<FJsonValueString>(Card ? NameAndId(Card->DisplayName, Id) : Id.ToString()));
		}
		O->SetArrayField(TEXT("cards"), A);
		PolicyParts.Add(MakeShared<FJsonValueObject>(O));
	}
	Root->SetArrayField(TEXT("policySlots"), PolicyParts);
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

FString DescribeCommand(const FXWWorld& World, const FXWCommand& Command)
{
	return Describe(World, Command);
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

FString DescribeItem(const FXWWorld& World, FItemHandle Item)
{
	return ItemText(World, Item);
}

} // namespace XWObserve

namespace XWObserve
{
	void GetKnownCivilizations(const FXWWorld& World, FCivilizationHandle Me, TArray<FCivilizationHandle>& Out)
	{
		GetKnownCivs(World, Me, Out);
	}
}
