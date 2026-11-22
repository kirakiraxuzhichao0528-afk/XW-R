// Copyright Epic Games, Inc. All Rights Reserved.

// 观察层：列候选（一个人、一座城、一个王这回合能做的事，过检查、记下不了的原因；AI 第 b4 步）

#include "World/ObservationActions.h"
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

		/** 献上（第一版落地 L5b）：王的候选，倒下的敌人与怪物、首都库里的东西（Decider 不空 = 城主，城主不献） */
		void ListSacrifice(FCivilizationHandle Civ, FCityHandle Decider)
		{
			TArray<FXWCommand> Candidates;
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
			// 俘获（第一版落地 L7b）：同一格倒下的敌人、身边投降的敌人或本国的逃犯
			FTry Capture;
			bool bCapturable = false;
			for (const FObservedPerson& O : Out.People)
			{
				const bool bHere = O.bDowned && O.bHostile && O.Tile == MyTile();
				const bool bNear = !O.bDowned && Distance(O.Tile, MyTile()) <= 1 && (XWMorale::IsSurrendered(World, O.Handle) || XWCaptives::IsFugitive(World, O.Handle));
				if (!bHere && !bNear) { continue; }
				FXWCommand C = Make(ECommandVerb::CaptureFallen);
				C.Target = O.Handle;
				bCapturable = true;
				Try(C, Capture);
			}
			if (bCapturable) { Close(ECommandVerb::CaptureFallen, Capture, TEXT(""), TEXT("")); }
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
			// 站在本文明宝图指的那一处落叶之地上才相关（图在本文明城里 = 本文明知道这一处）
			FTry T;
			bool bAny = false;
			for (const FLeafSite& Site : World.Exploration.Leaves)
			{
				if (Site.Tile != MyTile() || Site.Explorer == Handle || !Site.Map.IsSet()) { continue; }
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
			// 站在本国发现了的探索点上或挨着才相关（第一版落地 L5d，原闯神迹）；候选只带自己，能一起去的本文明的人放部件里
			FTry T;
			bool bAny = false;
			for (const FExploreSite& Site : World.Exploration.Sites)
			{
				if (Site.bDone || Site.Errand != INDEX_NONE || !XWExploration::IsKnownBy(Site, P.Civilization) || !XWExploration::IsAt(World, Site, MyTile())) { continue; }
				bAny = true;
				FXWCommand C = Make(ECommandVerb::ExploreSite);
				C.Tile = Site.Tile;
				Try(C, T);
				FTrialParts Parts;
				Parts.Landmark = Site.Landmark.IsNone() ? Site.Template : Site.Landmark;
				for (const FObservedPerson& O : Out.People)
				{
					if (!O.bDowned && O.Civilization == P.Civilization && O.Handle != Handle && XWExploration::IsAt(World, Site, O.Tile)) { Parts.Partners.Add(O.Handle); }
				}
				Out.Trials.Add(MoveTemp(Parts));
			}
			if (bAny) { Close(ECommandVerb::ExploreSite, T, TEXT(""), TEXT("")); }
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
			if (!P.Civilization.IsSet() || P.IsMonster() || World.GetCities().GetTileOwner(MyTile()).IsSet()) { return; }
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

			// 进楼工作（2.0 落地 B5：原「当专家」并进 WorkTile）：这座城的每格楼一条
			{
				FTry T;
				TArray<FDistrictHandle> Districts;
				World.GetDistricts().GetDistrictsOf(CityHandle, Districts);
				for (FDistrictHandle DH : Districts)
				{
					const FDistrict* D = World.GetDistricts().Find(DH);
					if (!D) { continue; }
					FXWCommand C = Make(ECommandVerb::WorkTile);
					C.City = CityHandle;
					C.Tile = D->TileIndex;
					Try(C, T);
				}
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
				if (R.Code == TEXT("NotAtShrine")) { continue; }
				if (R.Code == TEXT("InvalidPerson") || R.Code == TEXT("NoPathway") || R.Code == TEXT("AtMaxRank") || R.Code == TEXT("NotOpenYet")
					|| R.Code == TEXT("NoFaith") || R.Code == TEXT("NotServed") || R.Code == TEXT("NotGazed") || R.Code == TEXT("GazerNotBelieved"))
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
			XWSignatureSkills::GetGodSkills(XWSequence::GetPathwayOf(World, Handle), GodSkills);
			for (const FNeutralSkillDef* Def : GodSkills) { if (!XWSequence::GetGodSkillHolder(World, Def->Id).IsSet()) { Parts.GodSkills.Add(Def->Id); } }   // 有人持有的不列（5j）
			TArray<FItemHandle> Stored;
			XWItems::GetAvailableTo(World, Handle, Stored);   // 自己身上带的在前，再是首都国库（补完 C3b-0）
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
			ListPurchases();
			ListProjects();
			ListCityAttack();
			ListRaze();
			ListPacify();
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
			// 部件：这座城还没有的每条线，第一级能放的格（2.0 落地 B5：一格一栋）
			FTry T;
			const TArray<int32> Owned = OwnedSorted();
			for (const FBuildingDef& Def : XWBuilding::GetAll())
			{
				if (Def.Level != 1 || Def.Id == XWBuildingTiles::GetPalaceId()) { continue; }
				if (World.GetDistricts().FindLine(Out.City, Def.Line).IsSet()) { continue; }
				FPlacementParts Parts;
				Parts.Building = Def.Id;
				for (int32 Tile : Owned)
				{
					if (Distance(City.CenterTile, Tile) > World.DistrictParams.MaxDistanceFromCenter) { continue; }
					FXWCommand C = MakeCity(ECommandVerb::EnqueueBuilding);
					C.Id = Def.Id;
					C.Tile = Tile;
					if (Try(C, T, false)) { Parts.Tiles.Add(Tile); }
				}
				if (Parts.Tiles.Num() > 0) { Out.DistrictSites.Add(MoveTemp(Parts)); }
			}
			CloseMostCommon(ECommandVerb::EnqueueBuilding, T, TEXT("NothingToPlace"), XWText::Str(TEXT("Obs.NothingToPlace")));
		}

		void ListBuildings()
		{
			// 本城每格楼的下一级（原地升级），每样一条
			FTry T;
			TArray<FDistrictHandle> Districts;
			World.GetDistricts().GetDistrictsOf(Out.City, Districts);
			for (FDistrictHandle DH : Districts)
			{
				const FDistrict* D = World.GetDistricts().Find(DH);
				const FBuildingDef* Next = D ? XWBuilding::FindNext(D->Building) : nullptr;
				if (!Next) { continue; }
				FXWCommand C = MakeCity(ECommandVerb::EnqueueBuilding);
				C.Id = Next->Id;
				C.Tile = D->TileIndex;
				if (Try(C, T)) { Buildable.Add({ Next->Id, D->TileIndex }); }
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

		void ListPurchases()
		{
			// 队列里排着的区域 / 建筑 + 这回合能排的建筑，× 能用的货币；价钱按整项算（同真执行）
			struct FItemRef { FName Id; int32 Tile; FProductionItem Item; };
			TArray<FItemRef> Items;
			for (const FProductionItem& Q : City.ProductionQueue)
			{
				if (Q.Type == EProductionItemType::Building)
				{
					Items.Add({ Q.BuildingId, Q.TargetTile, XWProduction::MakeBuildingItem(Q.BuildingId, Q.TargetTile) });
				}
				else if (Q.Type == EProductionItemType::Wonder)   // 排着的构筑神迹也能买（A-8c）：按剩余生产力算价
				{
					Items.Add({ Q.BuildingId, Q.TargetTile, Q });
				}
			}
			// 玩家的城（A-8c，用户定甲）：一次只排一项挡住了「这回合能排的楼」，买东西不该被它挡——本城每格楼的下一级都试一遍
			if (World.IsPlayerControlled(City.Civilization))
			{
				TArray<FDistrictHandle> Districts;
				World.GetDistricts().GetDistrictsOf(Out.City, Districts);
				for (FDistrictHandle DH : Districts)
				{
					const FDistrict* D = World.GetDistricts().Find(DH);
					const FBuildingDef* Next = D ? XWBuilding::FindNext(D->Building) : nullptr;
					if (!Next || Buildable.Contains(TPair<FName, int32>(Next->Id, D->TileIndex))) { continue; }
					Buildable.Add({ Next->Id, D->TileIndex });
				}
			}
			for (const TPair<FName, int32>& B : Buildable)
			{
				if (Items.ContainsByPredicate([&B](const FItemRef& X) { return X.Id == B.Key && X.Tile == B.Value; })) { continue; }
				Items.Add({ B.Key, B.Value, XWProduction::MakeBuildingItem(B.Key, B.Value) });
			}
			FTry T;
			for (const FItemRef& Ref : Items)
			{
				for (int32 Currency = 0; Currency < (int32)EPurchaseCurrency::Num; ++Currency)   // 只有金币（D3-7）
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
				else if (Def.ResultId == XWSkillResearch::CopyResultId)   // 抄录图纸：能抄的每张一条（L9c T1）
				{
					TArray<FName> Skills;
					XWSkillResearch::GetCopyable(World, City.Civilization, Skills);
					for (FName Skill : Skills) { FXWCommand Copy = C; Copy.Ids = { Skill }; Try(Copy, T); }
				}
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
				if (Def->Class == EResourceClass::Luxury) { Parts.Luxuries.Add(Stock.Key); }
				else if (Def->Class == EResourceClass::Strategic) { Parts.Strategics.Add(Stock.Key); }
			}
			Parts.Luxuries.Sort(FNameLexicalLess());   // 存量表是哈希表：排个序，确定
			Parts.Strategics.Sort(FNameLexicalLess());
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

		void ListPacify()
		{
			// 攻下后能下令的那几年（5k）：怀柔 / 镇压 / 教化
			if (XWLoyalty::GetPacifyTurnsLeft(World, Out.City) <= 0) { return; }
			FTry T;
			for (const TCHAR* Kind : { TEXT("Conciliate"), TEXT("Suppress"), TEXT("Edify") })
			{
				FXWCommand C = MakeCity(ECommandVerb::PacifyCity);
				C.Id = Kind;
				Try(C, T);
			}
			Close(ECommandVerb::PacifyCity, T, TEXT(""), TEXT(""));
		}

		void ListTradeRoutes()
		{
			// 本文明见过城中心的别的城
			const FCivilizationKnowledge* Knowledge = World.GetKnowledge(City.Civilization);
			if (!Knowledge) { return; }
			TArray<FCityHandle> All;
			World.GetCities().GetAllCities(All);
			FTry T;
			for (FCityHandle H : All)   // 注册表序，确定
			{
				const FCity* Other = World.GetCities().Find(H);
				if (H == Out.City || !Other || !Knowledge->IsExplored(Other->CenterTile)) { continue; }
				FXWCommand C = MakeCity(ECommandVerb::OpenTradeRoute);
				C.TargetCity = H;
				Try(C, T);
			}
			if (T.bFailed) { CloseMostCommon(ECommandVerb::OpenTradeRoute, T, TEXT(""), TEXT("")); }
		}
	};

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
			ListDiplomacy();
			ListDealAnswers();
			ListDealParts();
			ListSacrifice(Out.Civ, FCityHandle());
		}

	private:
		const FCivilization& Civ;
		FCivObservation& Out;

		void ListResearch()
		{
			// 能研的星都列（抽牌 2.0 落地 B6-14 删）
			FTry T;
			for (int32 Tree = 0; Tree < (int32)EProgressTree::Num; ++Tree)
			{
				TArray<FName> Ids;
				World.GetTrees().GetNodesOf((EProgressTree)Tree, Ids);
				for (FName Id : Ids)
				{
					if (Civ.Progress.HasResearched(Id) || Civ.Progress.GetCurrentResearch((EProgressTree)Tree) == Id) { continue; }
					FXWCommand C = Make(ECommandVerb::SetResearch);
					C.Id = Id;
					Try(C, T);
				}
			}
			CloseMostCommon(ECommandVerb::SetResearch, T, TEXT("NothingToResearch"), XWText::Str(TEXT("Obs.NothingToResearch")));
		}

		/** 国策（L3d-2）：表里每条一个候选（规则兜底按 AIWeight 填槽） */
		void ListPolicies()
		{
			FTry T;
			for (const FPolicyDef& Def : XWPolicies::GetAll())
			{
				FXWCommand C = Make(ECommandVerb::EnactPolicy);
				C.Id = Def.Id;
				Try(C, T);
			}
			CloseMostCommon(ECommandVerb::EnactPolicy, T, TEXT("NothingToChoose"), XWText::Str(TEXT("Obs.NothingToChoose")));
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
			Add(EDealItemKind::Gold, bKnowAll ? FMath::FloorToFloat(XWHoldings::Get(World, FHolder::Treasury(Giver), EYieldType::Gold)) : -1.0f);
			Add(EDealItemKind::GoldPerTurn, bKnowAll ? FMath::FloorToFloat(XWCityYields::ComputeCivilizationYields(World, Giver).Get(EYieldType::Gold)) : -1.0f);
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
			// 奇珍与战略资源、物品、图纸不再列：货一律走集市与拍卖会（L9c 货物流通收拢 G1，用户定）
		}
	};
}

void ListPersonActions(const FXWWorld& World, FPersonHandle Handle, const FPerson& P, FPersonObservation& Out)
{
	FActionLister(World, Handle, P, Out).Run();
}

void ListCityActions(const FXWWorld& World, const FCity& City, FCityObservation& Out)
{
	FCityActionLister(World, City, Out).Run();
}

void ListCivActions(const FXWWorld& World, const FCivilization& Civ, FCivObservation& Out)
{
	FCivActionLister(World, Civ, Out).Run();
}

} // namespace XWObserve
