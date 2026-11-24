// Copyright Epic Games, Inc. All Rights Reserved.

// 开发命令 · 战斗与交战、国策、派系、城建规划、传教与晋升、探索与地标、外交与交易
#include "Game/XWDevCommands.h"

#include "World/BattleLog.h"

namespace
{
	// --- XW.Attack / Attack.Targets / Execute / Rescue --------------
	/** 样例仗（截图核观战页、战果页用）：本国第一个在地图上的人旁边生一只怪，记一场两轮的仗进观战记录（只记录，不真打） */
	void BattleSample(const TArray<FString>& Args)
	{
		AXWDemoGameMode* Mode = XWDev::GetMode();
		if (!Mode) { return; }
		FXWWorld& World = *Mode->GetSimWorldForDev();
		const FCivilizationHandle Civ = XWDev::ParseCiv(World, {}, 0);
		FPersonHandle Ours;
		World.GetEntities().ForEachPerson([&](FPersonHandle H, const FPerson& P) { if (!Ours.IsSet() && P.Civilization == Civ && P.IsOnMap() && !P.IsMonster()) { Ours = H; } });
		const FPerson* OursP = World.GetEntities().FindPerson(Ours);
		if (!OursP || XWMonsters::GetAll().Num() == 0) { XW_DEV_LOG(TEXT("No person of civ #0 on the map, or no monster species")); return; }
		const FName Species = Args.Num() > 0 ? FName(*Args[0]) : XWMonsters::GetAll()[0].Id;
		TArray<int32> Around;
		World.GetGrid().GetNeighbors(OursP->TileIndex, Around);
		FPersonHandle Foe;
		for (int32 T : Around) { if (!Foe.IsSet()) { Foe = XWMonsters::Spawn(World, Species, T); } }
		if (!Foe.IsSet()) { XW_DEV_LOG(TEXT("No free tile next to %s"), *OursP->Name); return; }
		XWBattleLog::AddSample(World, Ours, Foe);
		XW_DEV_LOG(TEXT("Sample battle: %s against a %s"), *OursP->Name, *Species.ToString());
	}

	void AttackCmd(const TArray<FString>& Args)
	{
		AXWDemoGameMode* Mode = XWDev::GetMode();
		if (!Mode || Args.Num() < 2) { XW_DEV_LOG(TEXT("Usage: XW.Attack <person> <attack tile | -> [skill target tiles...] (- = active skill only)")); return; }
		FXWWorld& World = *Mode->GetSimWorldForDev();
		const FPersonHandle Who = XWDev::ParsePerson(World, Args, 0);
		if (!Who.IsSet() || !XWDev::RequireTurn(World, Who)) { return; }
		XWCombat::FActOrder Order;
		if (Args[1] != TEXT("-")) { Order.AttackTile = FCString::Atoi(*Args[1]); }
		for (int32 I = 2; I < Args.Num(); ++I) { Order.SkillTiles.Add(FCString::Atoi(*Args[I])); }
		XWCombat::FActReport Report;
		const EAttackResult Result = XWCombat::Act(World, Who, Order, &Report);
		auto SkillNames = [](const TArray<FName>& Ids)
		{
			FString Out;
			for (FName Id : Ids) { const FNeutralSkillDef* D = XWNeutralSkills::Find(Id); Out += (Out.IsEmpty() ? TEXT("") : TEXT(", ")) + (D ? D->Name : Id.ToString()); }
			return Out;
		};
		const FPerson* Target = World.GetEntities().FindPerson(Report.Attack.Target);
		FString Detail;
		if (Report.Fired.Num() > 0) { Detail += TEXT(" | fired ") + SkillNames(Report.Fired); }
		if (Report.Prepared.Num() > 0) { Detail += TEXT(" | prepared ") + SkillNames(Report.Prepared); }
		if (Target) { Detail += FString::Printf(TEXT(" | basic attack %s %.1f, divinity left %.1f%s"), *Target->Name, Report.Attack.Damage, Target->GetHeldDivinity(), Report.Attack.bDowned ? TEXT(", downed") : TEXT("")); }
		if (Report.CoveredBy.IsSet()) { Detail += TEXT(" (blocked by cover)"); }
		if (Report.CounterDamage > 0.0f) { Detail += FString::Printf(TEXT(" | countered %.1f"), Report.CounterDamage); }
		for (const FString& Note : World.MonsterDeathNotes) { Detail += TEXT(" | ") + Note; }   // 打死怪物与掉落
		if (const FCity* Taken = World.GetCities().Find(Report.Captured)) { Detail += FString::Printf(TEXT(" | defenses emptied, captured %s (can XW.City.Raze this turn)"), *Taken->Name); }
		XW_DEV_LOG(TEXT("%s attacks: %s%s"), *Args[0], XWCombat::GetAttackResultName(Result), *Detail);
		Mode->RefreshViewForDev();
	}

	void AttackTargets(const TArray<FString>& Args)
	{
		AXWDemoGameMode* Mode = XWDev::GetMode();
		if (!Mode || Args.Num() < 1) { XW_DEV_LOG(TEXT("Usage: XW.Attack.Targets <person> (lists enemies in and out of range)")); return; }
		const FXWWorld& World = *Mode->GetSimWorldForDev();
		const FPersonHandle Who = XWDev::ParsePerson(World, Args, 0);
		const FPerson* Me = World.GetEntities().FindPerson(Who);
		if (!Me) { return; }
		if (!Me->IsOnMap()) { XW_DEV_LOG(TEXT("%s is not on the map (people in a city do not attack)"), *Me->Name); return; }
		const int32 Range = XWEquip::GetWeaponRange(World, Who);
		const FHexGrid& Grid = World.GetGrid();
		TArray<int32> Disk;
		Grid.GetSpiral(Me->TileIndex, Range + 3, Disk);
		XW_DEV_LOG(TEXT("%s at tile %d, range %d, %d attacks this turn:"), *Me->Name, Me->TileIndex, Range, Me->AttacksLeft);
		int32 Shown = 0;
		for (int32 T : Disk)
		{
			for (FPersonHandle H : World.GetOccupancy().GetPeopleAt(T))
			{
				const FPerson* P = World.GetEntities().FindPerson(H);
				if (!P || H == Who || !XWCombat::AreHostile(World, *Me, *P)) { continue; }
				const int32 D = Grid.GetDistance(Me->TileIndex, T);
				const TCHAR* Why = !P->IsStanding() ? TEXT("downed (execute from the same tile)")
					: D > Range ? TEXT("out of range")
					: (Range <= 1 && FMath::Abs(World.GetMap().GetTerrace(T).Tier - World.GetMap().GetTerrace(Me->TileIndex).Tier) >= 2) ? TEXT("cliff, melee cannot reach")
					: TEXT("can attack");
				XW_DEV_LOG(TEXT("  tile %d %s distance %d: %s"), T, *P->Name, D, Why);
				++Shown;
			}
		}
		// 敌城：打市中心格 = 打承受守军
		TArray<FCityHandle> AllCities;
		World.GetCities().GetAllCities(AllCities);
		for (FCityHandle C : AllCities)
		{
			const FCity* City = World.GetCities().Find(C);
			if (!City || !XWCityDefense::IsHostileTo(World, Who, C)) { continue; }
			const int32 D = Grid.GetDistance(Me->TileIndex, City->CenterTile);
			if (D > Range + 3) { continue; }
			const FPerson* Def = World.GetEntities().FindPerson(XWCityDefense::GetDefender(World, C));
			XW_DEV_LOG(TEXT("  tile %d city %s distance %d: %s | wall reduction %.0f%%, you ignore %.0f%%"), City->CenterTile, *City->Name, D,
				!Def ? TEXT("defenses empty") : D > XWCombat::GetAttackRange(World, Who) ? *FString::Printf(TEXT("out of range (defender %s)"), *Def->Name) : *FString::Printf(TEXT("can attack (defender %s divinity %.1f)"), *Def->Name, Def->GetHeldDivinity()),
				XWCityDefense::GetWallReduction(World, C) * 100.0f, XWCityDefense::GetSiegeIgnore(World, Who) * 100.0f);
			++Shown;
		}
		if (Shown == 0) { XW_DEV_LOG(TEXT("  no enemies nearby")); }
	}

	void ExecuteCmd(const TArray<FString>& Args)
	{
		AXWDemoGameMode* Mode = XWDev::GetMode();
		if (!Mode || Args.Num() < 2) { XW_DEV_LOG(TEXT("Usage: XW.Execute <person> <downed person> (same tile)")); return; }
		FXWWorld& World = *Mode->GetSimWorldForDev();
		const FPersonHandle Who = XWDev::ParsePerson(World, Args, 0);
		const FPersonHandle Fallen = XWDev::ParsePerson(World, Args, 1);
		if (!Who.IsSet() || !Fallen.IsSet() || !XWDev::RequireTurn(World, Who)) { return; }
		XW_DEV_LOG(TEXT("%s executes %s: %s"), *Args[0], *Args[1], XWCombat::GetFallenActionResultName(XWCombat::ExecuteFallen(World, Who, Fallen)));
		Mode->RefreshViewForDev();
	}

	void RescueCmd(const TArray<FString>& Args)
	{
		AXWDemoGameMode* Mode = XWDev::GetMode();
		if (!Mode || Args.Num() < 2) { XW_DEV_LOG(TEXT("Usage: XW.Rescue <person> <downed person> (same tile)")); return; }
		FXWWorld& World = *Mode->GetSimWorldForDev();
		const FPersonHandle Who = XWDev::ParsePerson(World, Args, 0);
		const FPersonHandle Fallen = XWDev::ParsePerson(World, Args, 1);
		if (!Who.IsSet() || !Fallen.IsSet() || !XWDev::RequireTurn(World, Who)) { return; }
		FCityHandle To;
		const EFallenActionResult Result = XWCombat::RescueFallen(World, Who, Fallen, &To);
		const FCity* City = World.GetCities().Find(To);
		XW_DEV_LOG(TEXT("%s rescues %s: %s%s"), *Args[0], *Args[1], XWCombat::GetFallenActionResultName(Result),
			City ? *FString::Printf(TEXT(", sent back to %s"), *City->Name) : TEXT(""));
		Mode->RefreshViewForDev();
	}

	// --- XW.City.Raze ------------------------------------------------
	void CityRaze(const TArray<FString>& Args)
	{
		AXWDemoGameMode* Mode = XWDev::GetMode();
		if (!Mode || Args.Num() < 1) { XW_DEV_LOG(TEXT("Usage: XW.City.Raze <city> (only on the capture turn, not a capital)")); return; }
		FXWWorld& World = *Mode->GetSimWorldForDev();
		const FCityHandle CityHandle = XWDev::ParseCity(World, Args, 0);
		if (!CityHandle.IsSet()) { return; }
		XW_DEV_LOG(TEXT("Raze: %s"), XWCityDefense::GetRazeResultName(XWCityDefense::Raze(World, CityHandle)));
		Mode->RefreshViewForDev();
	}

	// --- XW.City.Attack ----------------------------------------------
	void CityAttack(const TArray<FString>& Args)
	{
		AXWDemoGameMode* Mode = XWDev::GetMode();
		if (!Mode || Args.Num() < 2) { XW_DEV_LOG(TEXT("Usage: XW.City.Attack <city> <tile> [skill target tiles...] (the city defender attacks from the center; needs walls, once per turn)")); return; }
		FXWWorld& World = *Mode->GetSimWorldForDev();
		const FCityHandle CityHandle = XWDev::ParseCity(World, Args, 0);
		const FCity* City = World.GetCities().Find(CityHandle);
		if (!City) { return; }
		const FPersonHandle Shooter = XWCityDefense::GetShooter(World, CityHandle);
		if (!Shooter.IsSet()) { XW_DEV_LOG(TEXT("City %s has no defender (defenses empty)"), *City->Name); return; }
		if (!XWDev::RequireTurn(World, Shooter)) { return; }
		XWCombat::FActOrder Order;
		Order.AsCity = CityHandle;
		Order.AttackTile = FCString::Atoi(*Args[1]);
		for (int32 I = 2; I < Args.Num(); ++I) { Order.SkillTiles.Add(FCString::Atoi(*Args[I])); }
		XWCombat::FActReport Report;
		const EAttackResult Result = XWCombat::Act(World, Shooter, Order, &Report);
		const FPerson* Target = World.GetEntities().FindPerson(Report.Attack.Target);
		XW_DEV_LOG(TEXT("City %s (defender %s) attacks: %s%s"), *City->Name, *World.GetEntities().FindPerson(Shooter)->Name, XWCombat::GetAttackResultName(Result),
			Target ? *FString::Printf(TEXT(" | hit %s %.1f, divinity left %.1f%s"), *Target->Name, Report.Attack.Damage, Target->GetHeldDivinity(), Report.Attack.bDowned ? TEXT(", downed") : TEXT("")) : TEXT(""));
		Mode->RefreshViewForDev();
	}

	// --- XW.Battle.Zones / Pass --------------------------------------
	void BattleZones(const TArray<FString>& Args)
	{
		AXWDemoGameMode* Mode = XWDev::GetMode();
		if (!Mode) { return; }
		const FXWWorld& World = *Mode->GetSimWorldForDev();
		if (World.BattleZones.Num() == 0) { XW_DEV_LOG(TEXT("No battle zones (nobody engaged)")); return; }

		TArray<FPersonHandle> People;
		World.GetEntities().GetAllPeople(People);
		for (int32 Z = 0; Z < World.BattleZones.Num(); ++Z)
		{
			const FBattleZone& Zone = World.BattleZones[Z];
			const FPerson* Now = World.GetEntities().FindPerson(XWBattle::GetCurrentActor(World, Z));
			XW_DEV_LOG(TEXT("zone %d | %d people | %s"), Z, Zone.Order.Num(),
				Now ? *FString::Printf(TEXT("now %s"), *Now->Name) : TEXT("round finished"));
			for (int32 I = 0; I < Zone.Order.Num(); ++I)
			{
				const FPerson* P = World.GetEntities().FindPerson(Zone.Order[I]);
				if (!P) { XW_DEV_LOG(TEXT("  %d. (gone)"), I + 1); continue; }
				float Total = 0.0f;
				for (int32 A = 0; A < static_cast<int32>(EAttribute::Num); ++A) { Total += P->GetEffectiveAttribute(static_cast<EAttribute>(A)); }
				const TCHAR* State = I < Zone.Cursor ? TEXT("acted") : I == Zone.Cursor ? TEXT("> acting") : TEXT("waiting");
				if (const FCity* City = World.GetCities().Find(Zone.CityAt(I)))
				{
					XW_DEV_LOG(TEXT("  %d. city %s (defender %s) | center tile %d | agility %.1f | %s"), I + 1, *City->Name, *P->Name, City->CenterTile,
						P->GetEffectiveAttribute(EAttribute::Agility), State);
					continue;
				}
				XW_DEV_LOG(TEXT("  %d. #%d %s | tile %d | agility %.1f | %s | attribute sum %.1f | divinity %.1f%s | %s"), I + 1, People.IndexOfByKey(Zone.Order[I]),
					*P->Name, P->TileIndex, P->GetEffectiveAttribute(EAttribute::Agility),
					GetSequenceRankName(P->Rank), Total, P->GetHeldDivinity(), P->IsIncapacitated() ? TEXT(" (downed)") : TEXT(""), State);
			}
		}
	}

	void BattlePass(const TArray<FString>& Args)
	{
		AXWDemoGameMode* Mode = XWDev::GetMode();
		if (!Mode || Args.Num() < 1) { XW_DEV_LOG(TEXT("Usage: XW.Battle.Pass <person | city name> (the person or city whose turn it is passes)")); return; }
		FXWWorld& World = *Mode->GetSimWorldForDev();
		{
			// 先按城名找（城也能轮到行动）
			TArray<FCityHandle> AllCities;
			World.GetCities().GetAllCities(AllCities);
			for (FCityHandle C : AllCities)
			{
				const FCity* City = World.GetCities().Find(C);
				if (City && City->Name == Args[0])
				{
					XW_DEV_LOG(TEXT("City %s passes: %s"), *City->Name, XWBattle::PassCity(World, C) ? TEXT("ok") : TEXT("not its turn"));
					Mode->RefreshViewForDev();
					return;
				}
			}
		}
		const FPersonHandle Who = XWDev::ParsePerson(World, Args, 0);
		if (!Who.IsSet()) { return; }
		if (XWBattleState::FindZoneOf(World, Who) == INDEX_NONE) { XW_DEV_LOG(TEXT("%s is not engaged; no need to pass"), *Args[0]); return; }
		if (!XWDev::RequireTurn(World, Who)) { return; }
		XWBattle::Pass(World, Who);
		const int32 Z = XWBattleState::FindZoneOf(World, Who);
		const FPerson* Now = World.GetEntities().FindPerson(XWBattle::GetCurrentActor(World, Z));
		XW_DEV_LOG(TEXT("%s passes | %s"), *Args[0], Now ? *FString::Printf(TEXT("now %s"), *Now->Name) : TEXT("this zone finished the round"));
		Mode->RefreshViewForDev();
	}

	/** XW.Policies（`XW.Policy` 是体制面板，国策用这条）：不带参数列主角国家的国策（立着的、在推的、能立的和为什么不能）；enact <Id> / revoke <Id> 以玩家下 */
	void Policy(const TArray<FString>& Args)
	{
		AXWDemoGameMode* Mode = XWDev::GetMode();
		if (!Mode) { return; }
		FXWWorld& World = *Mode->GetSimWorldForDev();
		const FCivilizationHandle Civ = XWYogStart::FindYogCivilization(World);
		if (Args.Num() >= 2 && (Args[0] == TEXT("enact") || Args[0] == TEXT("revoke")))
		{
			FXWCommand C;
			C.Issuer = World.GetProtagonist();
			C.Source = ECommandSource::Player;
			C.Verb = Args[0] == TEXT("enact") ? ECommandVerb::EnactPolicy : ECommandVerb::RevokePolicy;
			C.Id = FName(*Args[1]);
			const FCommandResult Result = Mode->IssuePlayerCommand(C, Civ);
			XW_DEV_LOG(TEXT("Policy: %s | %s"), *Result.Code, *Result.Text);
			Mode->RefreshViewForDev();
			return;
		}
		int32 Stage = 0, Blocked = 0;
		const FName Pushing = XWPolicies::GetPushing(World, Civ, &Stage, &Blocked);
		XW_DEV_LOG(TEXT("Slots %d used %d | pushing %s (stage %d, blocked %d)"), XWRegime::GetPolicySlots(World, Civ), XWPolicies::CountUsed(World, Civ), Pushing.IsNone() ? TEXT("-") : *Pushing.ToString(), Stage, Blocked);
		TArray<const FPolicyDef*> Enacted;
		XWPolicies::GetEnacted(World, Civ, Enacted);
		for (const FPolicyDef& Def : XWPolicies::GetAll())
		{
			const TCHAR* State = Enacted.Contains(&Def) ? TEXT("enacted") : GetPolicyResultId(XWPolicies::CanEnact(World, Civ, Def.Id));
			XW_DEV_LOG(TEXT("  %s %s [%s] %s: %s"), *Def.Id.ToString(), *Def.Group.ToString(), State, *Def.DisplayName, *Def.Description);
		}
	}

	/** XW.Faction：列各国的派系（头领、成员、实力、不满、拥立谁、反扑）；fill <组织 Id> 把不满拉满（下回合递联名上书） */
	void Faction(const TArray<FString>& Args)
	{
		AXWDemoGameMode* Mode = XWDev::GetMode();
		if (!Mode) { return; }
		FXWWorld& World = *Mode->GetSimWorldForDev();
		if (Args.Num() >= 2 && Args[0] == TEXT("fill"))
		{
			const int32 Org = FCString::Atoi(*Args[1]);
			const FFactionState* S = XWFactions::Find(World, Org);
			if (!S) { XW_DEV_LOG(TEXT("No faction %d"), Org); return; }
			XWFactions::SetDiscontent(World, Org, 100.0f);
			XW_DEV_LOG(TEXT("Faction %d discontent %.0f"), Org, XWFactions::GetDiscontent(World, Org));
			return;
		}
		for (const FFactionState& S : World.Factions.List)
		{
			const FCivilization* C = World.GetEntities().FindCivilization(S.Civ);
			const FPerson* Head = World.GetEntities().FindPerson(XWFactions::GetHead(World, S.Org));
			const FPerson* Claimant = World.GetEntities().FindPerson(S.Claimant);
			TArray<FPersonHandle> Members;
			XWFactions::GetMembers(World, S.Org, Members);
			TArray<FString> Names;
			for (FPersonHandle H : Members) { if (const FPerson* P = World.GetEntities().FindPerson(H)) { Names.Add(P->Name); } }
			XW_DEV_LOG(TEXT("#%d %s head %s | power %.2f discontent %.0f | claimant %s | backlash until %d | petition %d | %s"), S.Org, C ? *C->Name : TEXT("?"), Head ? *Head->Name : TEXT("-"),
				XWFactions::GetPower(World, S.Org), XWFactions::GetDiscontent(World, S.Org), Claimant ? *Claimant->Name : TEXT("-"), S.BacklashUntil, S.Petition, *FString::Join(Names, TEXT(", ")));
		}
	}

	/** XW.Plan：<城> = 看这座城的建城规划与献策那一份；<城> suggest = 城主现在会怎么排（不改）；<城> add <District|Building|Wonder> <Id> [格] = 插到最前；<城> adopt = 采纳献策；<城> clear */
	void Plan(const TArray<FString>& Args)
	{
		AXWDemoGameMode* Mode = XWDev::GetMode();
		if (!Mode || Args.Num() < 1) { XW_DEV_LOG(TEXT("Usage: XW.Plan <city> [suggest | add <District|Building|Wonder> <Id> [tile] | adopt | clear]")); return; }
		FXWWorld& World = *Mode->GetSimWorldForDev();
		const FCityHandle City = XWDev::ParseCity(World, Args, 0);
		if (!City.IsSet()) { return; }
		auto Print = [](const TCHAR* Label, const TArray<FCityPlanItem>& Items)
		{
			TArray<FString> Lines;
			for (const FCityPlanItem& I : Items) { Lines.Add(XWCityPlans::Describe(I)); }
			XW_DEV_LOG(TEXT("%s (%d): %s"), Label, Items.Num(), *FString::Join(Lines, TEXT(" > ")));
		};
		const FString Op = Args.Num() >= 2 ? Args[1] : FString();
		if (Op == TEXT("suggest")) { TArray<FCityPlanItem> Items; XWCityPlans::Suggest(World, City, Items); Print(TEXT("Suggested"), Items); return; }
		if (Op == TEXT("clear")) { XWCityPlans::Clear(World, City); XW_DEV_LOG(TEXT("Plan cleared")); return; }
		if (Op == TEXT("adopt")) { XW_DEV_LOG(TEXT("%s"), XWCityPlans::AdoptProposed(World, City) ? TEXT("Adopted") : TEXT("No proposal")); }
		if (Op == TEXT("add") && Args.Num() >= 4)
		{
			FCityPlanItem I;
			ECityPlanKind Kind = ECityPlanKind::Num;
			if (!XWData::FindEnumByName(Args[2], &GetCityPlanKindId, Kind)) { XW_DEV_LOG(TEXT("Kind must be District / Building / Wonder")); return; }
			I.Kind = Kind;
			I.Id = FName(*Args[3]);
			I.Tile = Args.Num() >= 5 ? FCString::Atoi(*Args[4]) : INDEX_NONE;
			if (!XWCityPlans::IsKnown(I)) { XW_DEV_LOG(TEXT("Unknown item (districts and wonders need a tile)")); return; }
			XWCityPlans::Insert(World, City, I, 0);
		}
		const FCityPlan* P = XWCityPlans::Find(World, City);
		Print(TEXT("Plan"), P ? P->Items : TArray<FCityPlanItem>());
		const FCityPlan* Q = XWCityPlans::FindProposed(World, City);
		if (Q) { Print(TEXT("Proposed"), Q->Items); }
	}

	// --- XW.Preach ------------------------------------------------------
	void PreachCmd(const TArray<FString>& Args)
	{
		AXWDemoGameMode* Mode = XWDev::GetMode();
		if (!Mode || Args.Num() < 2) { XW_DEV_LOG(TEXT("Usage: XW.Preach <person> <city> (stand next to another civ's city; takes Faith.MissionYears converted to turns; moving, attacking or entering battle interrupts)")); return; }
		FXWWorld& World = *Mode->GetSimWorldForDev();
		const FPersonHandle Who = XWDev::ParsePerson(World, Args, 0);
		if (!Who.IsSet()) { return; }
		const FCityHandle CityHandle = XWDev::ParseCity(World, Args, 1);
		if (!CityHandle.IsSet()) { return; }
		const EPreachResult Result = XWMissionary::Start(World, Who, CityHandle);
		XW_DEV_LOG(TEXT("Preach: %s | preach %.1f, %d turns"), GetPreachResultName(Result), XWMissionary::GetPreach(World, Who), XWMissionary::GetMissionTurns(World, Who));
		Mode->RefreshViewForDev();
	}

	// --- XW.Promote ------------------------------------------------------
	void PromoteCmd(const TArray<FString>& Args)
	{
		AXWDemoGameMode* Mode = XWDev::GetMode();
		if (!Mode || Args.Num() < 3)
		{
			XW_DEV_LOG(TEXT("Usage: XW.Promote <person> <city> <#appeasement...> [skill:<god skill Id>] (redo 3c-2c: a citizen of that city of this civ; Believer needs a main god, Priest 10 turns serving at a Holy Site, Bishop gazed by his main god and a god skill of the pathway; appeasements by #index from XW.Vault, first attribute = a primary attribute of the pathway, all kinds different)"));
			return;
		}
		FXWWorld& World = *Mode->GetSimWorldForDev();
		const FPersonHandle Who = XWDev::ParsePerson(World, Args, 0);
		if (!Who.IsSet()) { return; }
		const FCityHandle CityHandle = XWDev::ParseCity(World, Args, 1);
		if (!CityHandle.IsSet()) { return; }
		const FPerson* Person = World.GetEntities().FindPerson(Who);
		TArray<FItemHandle> Vault;
		XWDev::VaultOf(World, Person->Civilization, Vault);
		TArray<FItemHandle> Pieces;
		FName GodSkill;
		for (int32 i = 2; i < Args.Num(); ++i)
		{
			if (Args[i].StartsWith(TEXT("skill:"))) { GodSkill = FName(*Args[i].Mid(6)); continue; }   // 主教的神赐术式
			const int32 N = Args[i].StartsWith(TEXT("#")) ? FCString::Atoi(*Args[i].Mid(1)) : INDEX_NONE;
			if (!Vault.IsValidIndex(N)) { XW_DEV_LOG(TEXT("Capital vault has no %s (see XW.Vault for indexes)"), *Args[i]); return; }
			Pieces.Add(Vault[N]);
		}
		float Raw[static_cast<int32>(EAttribute::Num)];
		XWSequence::GetPromotionBonus(World, Who, Pieces, Raw);
		const float Chance = XWSequence::GetPromotionChance(World, Who, Pieces);
		const EBreakthroughResult Result = XWSequence::Promote(World, Who, CityHandle, GodSkill, Pieces);
		if (Result != EBreakthroughResult::Ok)
		{
			XW_DEV_LOG(TEXT("Promote: %s%s"), GetBreakthroughResultName(Result),
				Result == EBreakthroughResult::PromotionFailed ? *FString::Printf(TEXT(" (success %.1f%%, divinity left %.0f)"), Chance * 100.0f, World.GetEntities().FindPerson(Who)->GetHeldDivinity()) : TEXT(""));
			if (Result == EBreakthroughResult::PromotionFailed) { Mode->RefreshViewForDev(); }
			return;
		}
		Person = World.GetEntities().FindPerson(Who);
		FString Gains;
		for (int32 A = 0; A < static_cast<int32>(EAttribute::Num); ++A)
		{
			if (Raw[A] > 0.0f) { Gains += FString::Printf(TEXT(" %s+%.1f"), GetAttributeName(static_cast<EAttribute>(A)), Raw[A] * Person->Attributes.GetGrowth(static_cast<EAttribute>(A))); }
		}
		XW_DEV_LOG(TEXT("Promote: %s became %s (success %.1f%%) | %s | divinity %.0f, reason capacity %.0f"), *Person->Name, GetSequenceRankName(Person->Rank),
			Chance * 100.0f, *Gains, Person->GetHeldDivinity(), Person->ReasonCapacity);
		Mode->RefreshViewForDev();
	}

	// --- XW.Explore.* / XW.Landmark.List（神迹与探索点）-------------------------------------
	/** 神迹写 Id（NW.LoneEye）或中文名 */
	FName ParseLandmark(const FString& Arg)
	{
		if (XWLandmarks::Find(FName(*Arg))) { return FName(*Arg); }
		for (const FLandmarkDef& D : XWLandmarks::GetAll()) { if (D.DisplayName == Arg) { return D.Id; } }
		return NAME_None;
	}

	/** 探索点：写探索点的编号，或神迹 Id / 中文名 */
	int32 ParseSite(const FXWWorld& World, const FString& Arg)
	{
		if (Arg.IsNumeric()) { return XWExploration::FindSite(World, FCString::Atoi(*Arg)) ? FCString::Atoi(*Arg) : INDEX_NONE; }
		const FExploreSite* S = XWExploration::FindWonderSite(World, ParseLandmark(Arg));
		return S ? S->Id : INDEX_NONE;
	}

	void ExploreStartCmd(const TArray<FString>& Args)
	{
		AXWDemoGameMode* Mode = XWDev::GetMode();
		if (!Mode || Args.Num() < 2) { XW_DEV_LOG(TEXT("Usage: XW.Explore.Start <site (number, wonder Id or name)> <leader> [members...] (same civ; the civ must have found the site; they walk there)")); return; }
		FXWWorld& World = *Mode->GetSimWorldForDev();
		const int32 Site = ParseSite(World, Args[0]);
		if (Site == INDEX_NONE) { XW_DEV_LOG(TEXT("Unknown site %s (see XW.Explore.List)"), *Args[0]); return; }
		const FPersonHandle Leader = XWDev::ParsePerson(World, Args, 1);
		if (!Leader.IsSet()) { return; }
		TArray<FPersonHandle> Members;
		for (int32 i = 2; i < Args.Num(); ++i)
		{
			const FPersonHandle Who = XWDev::ParsePerson(World, Args, i);
			if (!Who.IsSet()) { return; }
			Members.Add(Who);
		}
		const EExploreSiteResult Check = XWExploration::CanStart(World, Site, Leader, Members);
		if (Check != EExploreSiteResult::Ok) { XW_DEV_LOG(TEXT("Explore: %s"), GetExploreSiteResultId(Check)); return; }
		const int32 Errand = XWExploration::Start(World, Site, Leader, Members, FNetNode::Of(Leader));
		XW_DEV_LOG(TEXT("Explore: errand %d started (the guardian fight starts when the team arrives; use XW.Turn.Step)"), Errand);
		Mode->RefreshViewForDev();
	}

	void ExploreWithdrawCmd(const TArray<FString>& Args)
	{
		AXWDemoGameMode* Mode = XWDev::GetMode();
		if (!Mode || Args.Num() < 1) { XW_DEV_LOG(TEXT("Usage: XW.Explore.Withdraw <site> (call the team back; the guardian stays)")); return; }
		FXWWorld& World = *Mode->GetSimWorldForDev();
		const bool bOk = XWExploration::Withdraw(World, ParseSite(World, Args[0]));
		XW_DEV_LOG(TEXT("Explore withdraw: %s"), bOk ? TEXT("ok") : TEXT("no team there"));
		Mode->RefreshViewForDev();
	}

	void ExploreRevealCmd(const TArray<FString>& Args)
	{
		AXWDemoGameMode* Mode = XWDev::GetMode();
		if (!Mode || Args.Num() < 1) { XW_DEV_LOG(TEXT("Usage: XW.Explore.Reveal <civ index> [site] (no site = all of them)")); return; }
		FXWWorld& World = *Mode->GetSimWorldForDev();
		TArray<FCivilizationHandle> Civs;
		World.GetEntities().GetAllCivilizations(Civs);
		const int32 CivIndex = FCString::Atoi(*Args[0]);
		if (!Civs.IsValidIndex(CivIndex)) { XW_DEV_LOG(TEXT("No civ #%d"), CivIndex); return; }
		int32 Count = 0;
		for (const FExploreSite& S : TArray<FExploreSite>(World.Exploration.Sites))
		{
			if (Args.Num() > 1 && S.Id != ParseSite(World, Args[1])) { continue; }
			if (XWExploration::Reveal(World, S.Id, Civs[CivIndex])) { ++Count; }
		}
		XW_DEV_LOG(TEXT("Revealed %d sites"), Count);
	}

	void ExploreListCmd(const TArray<FString>& Args)
	{
		AXWDemoGameMode* Mode = XWDev::GetMode();
		if (!Mode) { return; }
		const FXWWorld& World = *Mode->GetSimWorldForDev();
		XW_DEV_LOG(TEXT("%d exploration sites (dev view):"), World.Exploration.Sites.Num());
		for (const FExploreSite& S : World.Exploration.Sites)
		{
			const FHexOffset At = World.GetGrid().ToOffset(S.Tile);
			FString Known;
			for (FCivilizationHandle H : S.KnownBy)
			{
				const FCivilization* C = World.GetEntities().FindCivilization(H);
				Known += FString::Printf(TEXT(" %s"), C ? *C->Name : TEXT("?"));
			}
			XW_DEV_LOG(TEXT("  #%d %s %s, difficulty %d, tile (%d, %d), guardian blood %.0f%s%s, known by:%s"), S.Id, GetExploreSiteKindId(S.Kind), *S.Template.ToString(), S.Difficulty, At.Col, At.Row,
				XWExploration::GetGuardianBlood(World, S), S.bDone ? TEXT(", done") : TEXT(""), S.Errand != INDEX_NONE ? *FString::Printf(TEXT(", errand %d"), S.Errand) : TEXT(""), *Known);
		}
	}

	void LandmarkListCmd(const TArray<FString>& Args)
	{
		AXWDemoGameMode* Mode = XWDev::GetMode();
		if (!Mode) { return; }
		const FXWWorld& World = *Mode->GetSimWorldForDev();
		XW_DEV_LOG(TEXT("%d landmarks on this map (guardian tier and blood):"), World.GetGenResult().Landmarks.Num());
		for (const FLandmarkInstance& Inst : World.GetGenResult().Landmarks)
		{
			const FLandmarkDef* Def = XWLandmarks::Find(Inst.DefId);
			const FExploreSite* Site = XWExploration::FindWonderSite(World, Inst.DefId);
			const int32 Tier = Site ? Site->Difficulty : 0;
			FString Progress;
			if (Site && Site->bDone)   // 先探完的拿走术式，之后关闭
			{
				const FCivilization* Winner = World.GetEntities().FindCivilization(Site->DoneBy);
				Progress += FString::Printf(TEXT(", taken by %s and closed"), Winner ? *Winner->Name : TEXT("a fallen civilization"));
			}
			const FHexOffset At = Inst.Tiles.Num() > 0 ? World.GetGrid().ToOffset(Inst.Tiles[0]) : FHexOffset();
			XW_DEV_LOG(TEXT("  %s %s %s, difficulty %d, guardian blood %.0f, tile (%d, %d)%s"), *Inst.DefId.ToString(), Def ? *Def->DisplayName : TEXT("?"),
				Def ? GetLandmarkClassName(Def->Class) : TEXT("?"), Tier, Site ? XWExploration::GetGuardianBlood(World, *Site) : 0.0f, At.Col, At.Row, *Progress);
		}
	}

	// --- XW.Diplo.Show（外交）----------------------------------------------------
	void DiploShowCmd(const TArray<FString>& Args)
	{
		AXWDemoGameMode* Mode = XWDev::GetMode();
		if (!Mode) { return; }
		const FXWWorld& World = *Mode->GetSimWorldForDev();
		TArray<TPair<FCivilizationHandle, FString>> Civs;
		World.GetEntities().ForEachCivilization([&Civs](FCivilizationHandle H, const FCivilization& C) { Civs.Add({ H, C.Name }); });
		XW_DEV_LOG(TEXT("Relations between civilizations (unlisted pairs are at peace):"));
		int32 Shown = 0;
		for (int32 i = 0; i < Civs.Num(); ++i)
		{
			for (int32 j = i + 1; j < Civs.Num(); ++j)
			{
				const EDiplomaticState State = XWRelations::GetState(World, Civs[i].Key, Civs[j].Key);
				if (State == EDiplomaticState::Peace) { continue; }
				const FDiplomaticTie* A = XWRelations::FindTie(World.GetEntities(), Civs[i].Key, Civs[j].Key);
				const FDiplomaticTie* B = XWRelations::FindTie(World.GetEntities(), Civs[j].Key, Civs[i].Key);
				FString Extra = FString::Printf(TEXT(" (since turn %d)"), A->SinceTurn);
				if (A->TruceUntil != INDEX_NONE) { Extra += FString::Printf(TEXT(", truce until turn %d"), A->TruceUntil); }
				if (State == EDiplomaticState::War) { Extra += FString::Printf(TEXT(", war declared by %s%s"), A->bSurprise ? TEXT("surprise, ") : A->bHolyWar ? TEXT("holy war, ") : TEXT(""), A->bDeclaredByUs ? *Civs[i].Value : *Civs[j].Value); }
				if (A->PeaceOfferTurn != INDEX_NONE) { Extra += FString::Printf(TEXT(", %s proposed peace on turn %d"), *Civs[i].Value, A->PeaceOfferTurn); }
				if (B->PeaceOfferTurn != INDEX_NONE) { Extra += FString::Printf(TEXT(", %s proposed peace on turn %d"), *Civs[j].Value, B->PeaceOfferTurn); }
				XW_DEV_LOG(TEXT("  %s - %s: %s%s"), *Civs[i].Value, *Civs[j].Value, GetDiplomaticStateName(State), *Extra);
				++Shown;
			}
		}
		if (Shown == 0) { XW_DEV_LOG(TEXT("  (all at peace)")); }
		for (const TPair<FCivilizationHandle, FString>& C : Civs)
		{
			const FCivilization* Civ = World.GetEntities().FindCivilization(C.Key);
			const float Weariness = Civ ? XWDiplomacy::GetWarWeariness(World, C.Key) : 0.0f;
			if (Weariness > 0.0f) { XW_DEV_LOG(TEXT("  %s war weariness %.1f (grief + despair, average per person)"), *C.Value, Weariness); }
			for (const TPair<FCivilizationHandle, FString>& O : Civs)
			{
				const float F = XWDiplomacy::GetFaithFriction(World, C.Key, O.Key);
				if (F >= 0.01f) { XW_DEV_LOG(TEXT("  %s faith friction toward %s %.2f (%.0f guard, %.0f holy war)"), *C.Value, *O.Value, F, World.DiplomacyParams.FrictionGuardLine, World.DiplomacyParams.FrictionHolyWarLine); }
			}
		}
		XW_DEV_LOG(TEXT("Opinions (how A sees B; only non-zero parts):"));
		for (const TPair<FCivilizationHandle, FString>& C : Civs)
		{
			for (const TPair<FCivilizationHandle, FString>& O : Civs)
			{
				if (C.Key == O.Key) { continue; }
				const FOpinionBreakdown B = XWDiplomacy::ComputeOpinion(World, C.Key, O.Key);
				FString Items = FString::Printf(TEXT(" goodwill %.1f grievance %.1f"), B.Goodwill, B.Grievance);
				for (int32 I = 0; I < static_cast<int32>(EOpinionSource::Num); ++I)
				{
					if (FMath::Abs(B.Contributions[I]) >= 0.01f) { Items += FString::Printf(TEXT(" %s %+.1f"), GetOpinionSourceName(static_cast<EOpinionSource>(I)), B.Contributions[I]); }
				}
				const bool bDelegation = XWDiplomacy::HasDelegation(World, C.Key, O.Key);
				XW_DEV_LOG(TEXT("  %s -> %s %+.1f (%s)%s%s | intel %s"), *C.Value, *O.Value, B.Total, XWDiplomacy::GetOpinionLevelName(World, B.Total), *Items,
					bDelegation ? TEXT(" | delegation sent") : TEXT(""), GetIntelLayerName(XWDiplomacy::GetIntelLevel(World, C.Key, O.Key)));
				FDealOffer Offer;
				if (XWDiplomacy::FindDealOffer(World, C.Key, O.Key, Offer))
				{
					XW_DEV_LOG(TEXT("    pending %s: gives %d, wants %d (proposed turn %d)"), Offer.bDemand ? TEXT("demand") : TEXT("deal"), Offer.Gives.Num(), Offer.Wants.Num(), Offer.Turn);
				}
				TArray<FDealAgreement> Agreements;
				XWDiplomacy::GetAgreements(World, C.Key, Agreements);
				for (const FDealAgreement& Ag : Agreements)
				{
					if (Ag.Receiver == O.Key) { XW_DEV_LOG(TEXT("    agreement: %s %.0f until turn %d"), GetDealItemKindName(static_cast<EDealItemKind>(Ag.Kind)), Ag.Amount, Ag.UntilTurn); }
				}
			}
		}
	}

	/** 交易清单一项：金币=20 · 每回合金币=3 · 资源=Iron:2 · 物品=#n（给出方首都库序号） · 图纸=Skill.Id · 城=<城序号>[:留的人,…] · 承诺不传教 · 开放边境 */
	bool ParseDealItem(const FXWWorld& World, FCivilizationHandle Giver, const FString& Text, FDealItem& Out)
	{
		FString Key = Text, Value;
		Text.Split(TEXT("="), &Key, &Value);
		if (Key == TEXT("NoPreachPromise")) { Out.Kind = static_cast<uint8>(EDealItemKind::NoPreachPromise); return true; }
		if (Key == TEXT("OpenBorders")) { Out.Kind = static_cast<uint8>(EDealItemKind::OpenBorders); return true; }
		if (Key == TEXT("Gold") || Key == TEXT("GoldPerTurn"))
		{
			Out.Kind = static_cast<uint8>(Key == TEXT("Gold") ? EDealItemKind::Gold : EDealItemKind::GoldPerTurn);
			Out.Amount = FCString::Atof(*Value);
			return true;
		}
		if (Key == TEXT("Resource"))
		{
			FString Id, Amount;
			if (!Value.Split(TEXT(":"), &Id, &Amount)) { return false; }
			Out.Kind = static_cast<uint8>(EDealItemKind::Resource);
			Out.Id = FName(*Id);
			Out.Amount = FCString::Atof(*Amount);
			return true;
		}
		if (Key == TEXT("Blueprint")) { Out.Kind = static_cast<uint8>(EDealItemKind::Blueprint); Out.Id = FName(*Value); return true; }
		if (Key == TEXT("Item"))
		{
			TArray<FItemHandle> Vault;
			XWDev::VaultOf(World, Giver, Vault);
			const int32 N = Value.StartsWith(TEXT("#")) ? FCString::Atoi(*Value.Mid(1)) : INDEX_NONE;
			if (!Vault.IsValidIndex(N)) { return false; }
			Out.Kind = static_cast<uint8>(EDealItemKind::Item);
			Out.Item = Vault[N];
			return true;
		}
		if (Key == TEXT("City"))
		{
			FString CityText = Value, StayText;
			Value.Split(TEXT(":"), &CityText, &StayText);
			TArray<FCityHandle> Cities;
			World.GetCities().GetAllCities(Cities);
			const int32 N = FCString::Atoi(*CityText);
			if (!CityText.IsNumeric() || !Cities.IsValidIndex(N)) { return false; }
			Out.Kind = static_cast<uint8>(EDealItemKind::City);
			Out.City = Cities[N];
			TArray<FString> Names;
			StayText.ParseIntoArray(Names, TEXT(","));
			for (int32 I = 0; I < Names.Num(); ++I)
			{
				const FPersonHandle P = XWDev::ParsePerson(World, Names, I);
				if (!P.IsSet()) { return false; }
				Out.Stay.Add(P);
			}
			return true;
		}
		return false;
	}

	void DealCmdImpl(const TArray<FString>& Args, bool bFairerOnly);

	void DealCmd(const TArray<FString>& Args) { DealCmdImpl(Args, false); }

	void FairerCmd(const TArray<FString>& Args) { DealCmdImpl(Args, true); }

	/** 提交易（玩家的犹格文明提给 AI 时当场按估价答）；bFairerOnly = 不提，只看估价和「让这一交易更公平」的还价 */
	void DealCmdImpl(const TArray<FString>& Args, bool bFairerOnly)
	{
		AXWDemoGameMode* Mode = XWDev::GetMode();
		if (!Mode) { return; }
		if (Args.Num() < 3)
		{
			XW_DEV_LOG(TEXT("Usage: XW.Diplo.Deal <civ> <other civ> [demand] give <items...> want <items...>"));
			XW_DEV_LOG(TEXT("  items: Gold=20 · GoldPerTurn=3 · Resource=Iron:2 · Item=#n (giver capital vault index, see XW.Vault) · Blueprint=Skill.200097 · City=<city index>[:people who stay,...] · NoPreachPromise · OpenBorders"));
			return;
		}
		FXWWorld& World = *Mode->GetSimWorldForDev();
		const FCivilizationHandle By = XWDev::ParseCiv(World, Args, 0);
		const FCivilizationHandle Target = XWDev::ParseCiv(World, Args, 1);
		if (!By.IsSet() || !Target.IsSet()) { return; }
		TArray<FDealItem> Gives, Wants;
		TArray<FDealItem>* Side = &Gives;
		bool bDemand = false;
		for (int32 I = 2; I < Args.Num(); ++I)
		{
			if (Args[I] == TEXT("demand")) { bDemand = true; Side = &Wants; continue; }
			if (Args[I] == TEXT("give")) { Side = &Gives; continue; }
			if (Args[I] == TEXT("want")) { Side = &Wants; continue; }
			FDealItem Item;
			if (!ParseDealItem(World, Side == &Gives ? By : Target, Args[I], Item)) { XW_DEV_LOG(TEXT("Cannot parse: %s"), *Args[I]); return; }
			Side->Add(MoveTemp(Item));
		}
		if (bFairerOnly)
		{
			const FDealValuation V = XWDiplomacy::EvaluateDeal(World, Target, By, Gives, Wants, bDemand);
			XW_DEV_LOG(TEXT("Their valuation: %s\n  %s"), *V.Why, *FString::Join(V.Lines, TEXT("\n  ")));
			TArray<FDealItem> G2, W2;
			FString Why;
			const bool bOk = XWDiplomacy::MakeFairer(World, Target, By, Gives, Wants, bDemand, G2, W2, Why);
			TArray<FString> GN, WN;
			for (const FDealItem& D : G2) { GN.Add(XWDiplomacy::DescribeDealItem(World, D)); }
			for (const FDealItem& D : W2) { WN.Add(XWDiplomacy::DescribeDealItem(World, D)); }
			XW_DEV_LOG(TEXT("Make this deal fairer: %s | %s\n  give: %s\n  want: %s"), bOk ? TEXT("counter-offer") : TEXT("cannot meet"), *Why, *FString::Join(GN, TEXT(", ")), *FString::Join(WN, TEXT(", ")));
			return;
		}
		const EDealResult Proposed = XWDiplomacy::ProposeDeal(World, By, Target, Gives, Wants, bDemand);
		XW_DEV_LOG(TEXT("%s: %s"), bDemand ? TEXT("demand") : TEXT("propose"), GetDealResultName(Proposed));
		if (Proposed == EDealResult::Ok && World.IsPlayerControlled(By) && !World.IsPlayerControlled(Target))   // 玩家提的当场答
		{
			FDealValuation V;
			const FCommandResult R = XWRules::AnswerDealNow(World, Target, By, V);
			XW_DEV_LOG(TEXT("Immediate answer: %s (%s)\n  %s"), *R.Text, *V.Why, *FString::Join(V.Lines, TEXT("\n  ")));
		}
	}

	void DealAnswerCmd(const TArray<FString>& Args)
	{
		AXWDemoGameMode* Mode = XWDev::GetMode();
		if (!Mode) { return; }
		if (Args.Num() < 3 || (Args[2] != TEXT("accept") && Args[2] != TEXT("reject"))) { XW_DEV_LOG(TEXT("Usage: XW.Diplo.DealAnswer <civ> <proposer civ> <accept | reject>")); return; }
		FXWWorld& World = *Mode->GetSimWorldForDev();
		const FCivilizationHandle By = XWDev::ParseCiv(World, Args, 0);
		const FCivilizationHandle Proposer = XWDev::ParseCiv(World, Args, 1);
		if (!By.IsSet() || !Proposer.IsSet()) { return; }
		XW_DEV_LOG(TEXT("Answer deal: %s"), GetDealResultName(XWDiplomacy::AnswerDeal(World, By, Proposer, Args[2] == TEXT("accept"))));
	}

	XW_DEV_COMMAND(GXWDevBattleSample, "XW.Battle.Sample", "Records a sample two-round battle (one of civ #0 against a monster spawned next to them) in the battle log only, for screenshots of the battle and result pages. Usage: XW.Battle.Sample [monster species Id]", BattleSample)
	XW_DEV_COMMAND(GXWDevAttack, "XW.Attack", "Attacks the standing enemy on a tile. Usage: XW.Attack <person> <tile>", AttackCmd)
	XW_DEV_COMMAND(GXWDevAttackTargets, "XW.Attack.Targets", "Lists enemies near this person and whether they can be attacked. Usage: XW.Attack.Targets <person>", AttackTargets)
	XW_DEV_COMMAND(GXWDevExecute, "XW.Execute", "Executes a downed enemy on the same tile. Usage: XW.Execute <person> <downed person>", ExecuteCmd)
	XW_DEV_COMMAND(GXWDevRescue, "XW.Rescue", "Rescues a downed ally on the same tile to the nearest city. Usage: XW.Rescue <person> <downed person>", RescueCmd)
	XW_DEV_COMMAND(GXWDevCityRaze, "XW.City.Raze", "Razes a just-captured city (capture turn only, not a capital). Usage: XW.City.Raze <city>", CityRaze)
	XW_DEV_COMMAND(GXWDevCityAttack, "XW.City.Attack", "City strike (defender attacks from the center; needs walls; once per turn). Usage: XW.City.Attack <city> <tile> [skill target tiles...]", CityAttack)
	XW_DEV_COMMAND(GXWDevBattleZones, "XW.Battle.Zones", "Lists battle areas and action queues: who has acted, whose turn it is. Usage: XW.Battle.Zones", BattleZones)
	XW_DEV_COMMAND(GXWDevBattlePass, "XW.Battle.Pass", "The person whose battle turn it is passes. Usage: XW.Battle.Pass <person>", BattlePass)
	XW_DEV_COMMAND(GXWDevPlan, "XW.Plan", "City build plan (L4-8): <city> = plan and the governor's proposal; <city> suggest = how the governor would rank it now; <city> add <District|Building|Wonder> <Id> [tile] = insert first; <city> adopt; <city> clear", Plan)
	XW_DEV_COMMAND(GXWDevFaction, "XW.Faction", "Factions (L3d-5): no args = every civ's factions (head, members, power, discontent, claimant, backlash); fill <org Id> sets discontent to 100", Faction)
	XW_DEV_COMMAND(GXWDevPolicies, "XW.Policies", "Policies (L3d-2; XW.Policy is the regime panel): no args = the player's policies (enacted, pushing, or why not); enact <Id> / revoke <Id> issues it as the player (staged review when someone reviews)", Policy)
	XW_DEV_COMMAND(GXWDevPreach, "XW.Preach", "Preaches to another civ's city. Usage: XW.Preach <person> <city>", PreachCmd)
	XW_DEV_COMMAND(GXWDevPromote, "XW.Promote", "Promotes by consuming appeasements (mortal to initiate for now; one tier higher gives a perfect promotion) and chooses a god skill. Usage: XW.Promote <person> <city> <god skill> <#appeasement...>", PromoteCmd)
	XW_DEV_COMMAND(GXWDevExploreStart, "XW.Explore.Start", "Sends a team to explore a site (L5d). Usage: XW.Explore.Start <site> <leader> [members...]", ExploreStartCmd)
	XW_DEV_COMMAND(GXWDevExploreWithdraw, "XW.Explore.Withdraw", "Calls the exploring team back (the guardian stays). Usage: XW.Explore.Withdraw <site>", ExploreWithdrawCmd)
	XW_DEV_COMMAND(GXWDevExploreReveal, "XW.Explore.Reveal", "Lets a civ find exploration sites. Usage: XW.Explore.Reveal <civ index> [site]", ExploreRevealCmd)
	XW_DEV_COMMAND(GXWDevExploreList, "XW.Explore.List", "Lists exploration sites. Usage: XW.Explore.List", ExploreListCmd)
	XW_DEV_COMMAND(GXWDevLandmarkList, "XW.Landmark.List", "Lists landmarks on this map (tier, stages, trial progress per civ)", LandmarkListCmd)
	XW_DEV_COMMAND(GXWDevDiploShow, "XW.Diplo.Show", "Lists diplomacy between each pair of civs (peace / guard / war), truce, peace offers, war weariness, faith friction, opinion breakdown and delegations, intel level, pending deals and agreements", DiploShowCmd)
	XW_DEV_COMMAND(GXWDevDiploDeal, "XW.Diplo.Deal", "Proposes a deal / demand. Usage: XW.Diplo.Deal <civ> <other civ> [demand] give <items...> want <items...> (no args shows item syntax)", DealCmd)
	XW_DEV_COMMAND(GXWDevDiploFairer, "XW.Diplo.Fairer", "Deal valuation and counter (E-4a): does not propose; shows how the other side values it and how \"make this deal fairer\" would counter. Usage as XW.Diplo.Deal", FairerCmd)
	XW_DEV_COMMAND(GXWDevDiploDealAnswer, "XW.Diplo.DealAnswer", "Answers a deal. Usage: XW.Diplo.DealAnswer <civ> <proposer civ> <accept | reject>", DealAnswerCmd)
}
