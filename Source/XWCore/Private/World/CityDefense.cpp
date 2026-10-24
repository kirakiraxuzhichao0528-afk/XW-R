// Copyright Epic Games, Inc. All Rights Reserved.

#include "World/CityDefense.h"
#include "World/Offices.h"
#include "Entity/LifeStage.h"
#include "World/Relations.h"

#include "Entity/BuildingTypes.h"
#include "Entity/CityRegistry.h"
#include "Entity/DistrictRegistry.h"
#include "Entity/EntityRegistry.h"
#include "World/Governor.h"
#include "Progress/CivilizationProgress.h"
#include "Movement/MapOccupancy.h"
#include "Movement/MovementRules.h"
#include "World/Chronicle.h"
#include "World/Items.h"
#include "World/NeutralSkillPool.h"
#include "World/SkillEffects.h"
#include "World/WorldEvents.h"
#include "World/XWWorld.h"
#include "World/Modifiers.h"
#include "World/BuildingPosts.h"
#include "Core/XWText.h"

namespace
{
	/** 攻城开始（补完 C3c）：城里的人（不在地图上的市民）被和城敌对的人打了，城上记下开始的回合与攻方 */
	void OnSiegeEvent(FXWWorld& World, const FWorldEvent& Event)
	{
		if (Event.Kind != EWorldEventKind::Attacked) { return; }
		const FPerson* Victim = World.GetEntities().FindPerson(Event.Person);
		if (!Victim || Victim->IsOnMap()) { return; }
		const FCityHandle CityHandle = World.GetCities().GetCityOf(Event.Person);
		FCity* City = World.GetCities().Find(CityHandle);
		if (!City || !City->Civilization.IsSet() || !XWCityDefense::IsHostileTo(World, Event.Other, CityHandle)) { return; }
		if (City->SiegeStartTurn == INDEX_NONE) { City->SiegeStartTurn = World.GetCurrentTurn(); }
		const FPerson* Attacker = World.GetEntities().FindPerson(Event.Other);
		City->SiegeAttacker = Attacker && !Attacker->IsMonster() ? Attacker->Civilization : FCivilizationHandle();
	}

	FXWEventListenerRegistrar GSiegeListener(&OnSiegeEvent, nullptr);
}

namespace XWCityDefense
{

FCityHandle GetCityAtCenter(const FXWWorld& World, int32 Tile)
{
	if (!World.GetGrid().IsValidIndex(Tile)) { return FCityHandle(); }
	const FCityHandle Handle = World.GetCities().GetTileOwner(Tile);
	const FCity* City = World.GetCities().Find(Handle);
	return (City && City->CenterTile == Tile) ? Handle : FCityHandle();
}

namespace
{
	/** 城里站着的成年人（未成年不守城，2c），非凡者、凡人分开；按市民名单序 */
	void DefGatherStanding(const FXWWorld& World, const FCity& City, TArray<FPersonHandle>& OutExtraordinary, TArray<FPersonHandle>& OutMortals)
	{
		for (FPersonHandle H : City.Citizens)
		{
			const FPerson* P = World.GetEntities().FindPerson(H);
			if (!P || !P->IsStanding() || P->IsAvatar() || !XWLifeStage::IsAdult(*P)) { continue; }
			(P->Rank == ESequenceRank::Mortal ? OutMortals : OutExtraordinary).Add(H);
		}
	}

	/** 从这些人里挑 A + B 最高的；城墙的守卫岗位：在岗守卫优先，没有守卫再照旧挑（建筑岗位，3d-4） */
	FPersonHandle DefBestOf(const FXWWorld& World, FCityHandle City, TArray<FPersonHandle> Candidates, EAttribute A, EAttribute B, bool bGuardsFirst)
	{
		if (bGuardsFirst)   // 城墙的守卫岗位：在岗守卫优先当守军，没有守卫再照旧挑（建筑岗位，3d-4）
		{
			TArray<FPersonHandle> Guards;
			XWBuildingPosts::GetPostHolders(World, City, TEXT("Craft.Guard"), Guards);
			TArray<FPersonHandle> OnDuty = Candidates.FilterByPredicate([&Guards](FPersonHandle H) { return Guards.Contains(H); });
			if (OnDuty.Num() > 0) { Candidates = MoveTemp(OnDuty); }
		}
		FPersonHandle Best;
		float BestScore = -FLT_MAX;
		for (FPersonHandle H : Candidates)   // 相同取先登记的：严格大于才换
		{
			const FPerson* P = World.GetEntities().FindPerson(H);
			const float Score = P->GetEffectiveAttribute(A) + P->GetEffectiveAttribute(B);
			if (Score > BestScore) { BestScore = Score; Best = H; }
		}
		return Best;
	}
}

void GetCandidates(const FXWWorld& World, FCityHandle CityHandle, TArray<FPersonHandle>& Out)
{
	Out.Reset();
	const FCity* City = World.GetCities().Find(CityHandle);
	if (!City) { return; }
	TArray<FPersonHandle> Mortals;
	DefGatherStanding(World, *City, Out, Mortals);
	if (Out.Num() > 0 || Mortals.Num() == 0) { return; }   // 有站着的非凡者：只由非凡者守
	// 民兵首领（第一版落地 L2a-3，用户定甲）：一个站着的非凡者都没有，凡人推一个人出来守（耐 + 智最高，在岗守卫优先）；
	// 他倒下城就算打空（`CaptureIfEmptied`），城里别的凡人不上城 —— 打城不屠城
	Out.Add(DefBestOf(World, CityHandle, MoveTemp(Mortals), EAttribute::Endurance, EAttribute::Intelligence, true));
}

bool IsMilitia(const FXWWorld& World, FCityHandle CityHandle, FPersonHandle Person)
{
	const FPerson* P = World.GetEntities().FindPerson(Person);
	const FCity* City = World.GetCities().Find(CityHandle);
	if (!P || !City || P->Rank != ESequenceRank::Mortal || !City->Citizens.Contains(Person)) { return false; }
	TArray<FPersonHandle> Extraordinary, Mortals;
	DefGatherStanding(World, *City, Extraordinary, Mortals);
	return Extraordinary.Num() == 0;
}

float GetMilitiaReduction(const FXWWorld& World, FCityHandle CityHandle)
{
	const FCity* City = World.GetCities().Find(CityHandle);
	if (!City) { return 0.0f; }
	TArray<FPersonHandle> Extraordinary, Mortals;
	DefGatherStanding(World, *City, Extraordinary, Mortals);
	const float Percent = FMath::Min(World.CombatParams.MilitiaReductionMax, World.CombatParams.MilitiaReductionPerMortal * FMath::Max(0, Mortals.Num() - 1));
	return FMath::Clamp(Percent / 100.0f, 0.0f, 1.0f);
}

namespace
{
	FPersonHandle PickBest(const FXWWorld& World, FCityHandle City, EAttribute A, EAttribute B, bool bGuardsFirst = false)
	{
		TArray<FPersonHandle> Candidates;
		GetCandidates(World, City, Candidates);
		return DefBestOf(World, City, MoveTemp(Candidates), A, B, bGuardsFirst);
	}
}

FPersonHandle GetDefender(const FXWWorld& World, FCityHandle City)
{
	return PickBest(World, City, EAttribute::Endurance, EAttribute::Intelligence, true);
}

FPersonHandle GetShooter(const FXWWorld& World, FCityHandle City)
{
	return PickBest(World, City, EAttribute::Strength, EAttribute::Intelligence);
}

float GetWallReduction(const FXWWorld& World, FCityHandle City)
{
	// 城墙各级取最高（效果骨架的 Max 叠法，3d-3）
	float Best = XWModifiers::Apply(World, FModifierTarget::OfCity(City), TEXT("WallReduction"), 0.0f);
	// 信条 · 石基（ER-6-11f b2）：只对本来有城墙的城加 —— 有没有城墙决定城能不能出手
	if (Best > 0.0f)
	{
		Best += XWModifiers::Apply(World, FModifierTarget::OfCity(City), TEXT("WallReductionBonus"), 0.0f);   // 熟手守卫（建筑岗位，3d-4）
	}
	return FMath::Clamp(Best / 100.0f, 0.0f, 1.0f);
}

float GetSiegeIgnore(const FXWWorld& World, FPersonHandle Attacker)
{
	const FPerson* P = World.GetEntities().FindPerson(Attacker);
	if (!P) { return 0.0f; }
	float Percent = 0.0f;
	if (const FCivilization* Civ = World.GetEntities().FindCivilization(P->Civilization);
		Civ && XWProgress::IsUnlocked(EUnlockType::Other, TEXT("Siege"), Civ->Progress, World.GetTrees()))
	{
		Percent += World.CombatParams.SiegeIgnorePercent;   // 星位图「垒石」的攻城
	}
	for (int32 I = 0; I < FPerson::SkillSlotCount; ++I)
	{
		if (const FSkillEffectDef* FX = XWSkillEffects::Find(P->SkillSlots[I])) { Percent += FX->SiegeIgnorePercent; }   // 破垣
	}
	return FMath::Clamp(Percent / 100.0f, 0.0f, 1.0f);
}

bool IsHostileTo(const FXWWorld& World, FPersonHandle Attacker, FCityHandle CityHandle)
{
	const FPerson* P = World.GetEntities().FindPerson(Attacker);
	const FCity* City = World.GetCities().Find(CityHandle);
	if (!P || !City) { return false; }
	// 外交 w1：别国的人要和这座城的文明交战才算敌人；怪物、无文明的人照旧算
	return P->Civilization != City->Civilization
		&& (!P->Civilization.IsSet() || !City->Civilization.IsSet() || XWRelations::IsAtWar(World.GetEntities(), P->Civilization, City->Civilization));
}

bool CanShoot(const FXWWorld& World, FCityHandle CityHandle)
{
	const FCity* City = World.GetCities().Find(CityHandle);
	return City && City->LastShotTurn != World.GetCurrentTurn() && GetWallReduction(World, CityHandle) > 0.0f
		&& GetShooter(World, CityHandle).IsSet();
}

bool IsEngaged(const FXWWorld& World, FCityHandle CityHandle)
{
	const FCity* City = World.GetCities().Find(CityHandle);
	if (!City) { return false; }
	const int32 Window = FMath::Max(1, World.CombatParams.DisengageTurns);
	for (FPersonHandle H : City->Citizens)
	{
		const FPerson* P = World.GetEntities().FindPerson(H);
		if (P && P->LastEngagedTurn != INDEX_NONE && World.GetCurrentTurn() - P->LastEngagedTurn < Window) { return true; }
	}
	return false;
}

bool IsSurrounded(const FXWWorld& World, FCityHandle CityHandle)
{
	const FCity* City = World.GetCities().Find(CityHandle);
	if (!City) { return false; }
	TArray<int32> Around;
	World.GetGrid().GetNeighbors(City->CenterTile, Around);
	int32 Standable = 0;
	for (int32 T : Around)
	{
		if (!XWMovement::IsStandable(World.GetMap(), T, World.MovementParams)) { continue; }   // 水、山这类不算
		++Standable;
		bool bEnemyHere = false;
		for (FPersonHandle H : World.GetOccupancy().GetPeopleAt(T))
		{
			const FPerson* P = World.GetEntities().FindPerson(H);
			if (P && P->IsStanding() && IsHostileTo(World, H, CityHandle)) { bEnemyHere = true; break; }   // 外交 w1：看交战
		}
		if (!bEnemyHere) { return false; }
	}
	return Standable > 0;
}

int32 EvacuateLoyalists(FXWWorld& World, FCityHandle CityHandle)
{
	const FCity* City = World.GetCities().Find(CityHandle);
	if (!City || !World.IsPlayerControlled(City->Civilization)) { return 0; }
	const FCivilizationHandle Civ = City->Civilization;
	const TArray<FPersonHandle> People = City->Citizens;   // 名单序 —— 确定性
	int32 Left = 0;
	for (FPersonHandle H : People)
	{
		const FPerson* P = World.GetEntities().FindPerson(H);
		if (!P || P->IsMonster() || P->Civilization != Civ || (!P->bProtagonist && P->Rank == ESequenceRank::Mortal)) { continue; }
		if (World.LeaveCity(H) == ECityPassResult::Ok) { ++Left; }   // 出不了城的（周围站满了）留下，随城走
		else { UE_LOG(LogTemp, Warning, TEXT("[XW] %s could not leave %s before it changed hands"), *P->Name, *City->Name); }
	}
	return Left;
}

bool ChangeOwner(FXWWorld& World, FCityHandle CityHandle, FCivilizationHandle NewOwner)
{
	FCity* City = World.GetCities().Find(CityHandle);
	if (!City || !NewOwner.IsSet() || City->Civilization == NewOwner || !World.GetEntities().FindCivilization(NewOwner)) { return false; }
	const FCivilizationHandle OldOwner = City->Civilization;
	const bool bWasCapital = City->bIsCapital;

	EvacuateLoyalists(World, CityHandle);   // 犹格丢城：主角与犹格的非凡者先出城流亡，不跟着城走（L2d）
	City = World.GetCities().Find(CityHandle);

	// 市民跟着换文明：漏了的话「人属于甲、却在乙的城里」，按文明分组的统计（产出、守恒、认知）两边都算错且不报错
	const TArray<FPersonHandle> People = City->Citizens;
	for (FPersonHandle H : People) { World.GetEntities().ReassignPerson(H, NewOwner); }
	City->Civilization = NewOwner;
	City->SiegeStartTurn = INDEX_NONE;   // 城换了主人，这次攻城没守住（补完 C3c）
	City->SiegeAttacker = FCivilizationHandle();
	// 领土不用单独改：FCity::OwnedTiles 就是唯一真相
	World.RefreshKnowledge(OldOwner);
	World.RefreshKnowledge(NewOwner);

	// 首都：新文明本来没首都才让它当；原文明失去首都就取剩下最早建的城
	{
		TArray<FCityHandle> Mine;
		World.GetCities().GetCitiesOf(NewOwner, Mine);
		bool bNewHasCapital = false;
		for (FCityHandle H : Mine) { const FCity* C = World.GetCities().Find(H); if (H != CityHandle && C && C->bIsCapital) { bNewHasCapital = true; } }
		City->bIsCapital = !bNewHasCapital;
	}
	if (bWasCapital) { PickCapital(World, OldOwner); }
	XWGovernor::SyncMonarch(World, NewOwner);   // 君主坐镇首都（5b）
	XWGovernor::SyncMonarch(World, OldOwner);

	return true;
}

void PickCapital(FXWWorld& World, FCivilizationHandle Civ)
{
	TArray<FCityHandle> Theirs;
	World.GetCities().GetCitiesOf(Civ, Theirs);
	FCity* Best = nullptr;
	for (FCityHandle H : Theirs)   // 注册表序：同回合建的取先登记的
	{
		FCity* C = World.GetCities().Find(H);
		if (C && C->bIsCapital) { return; }
		if (C && (!Best || C->FoundedTurn < Best->FoundedTurn)) { Best = C; }
	}
	if (Best) { Best->bIsCapital = true; }
	XWGovernor::SyncMonarch(World, Civ);   // 君主坐镇首都（5b）
}

bool Capture(FXWWorld& World, FCityHandle CityHandle, FCivilizationHandle NewOwner, bool bConquest, bool bLiberation, FPersonHandle Conqueror)
{
	FCity* City = World.GetCities().Find(CityHandle);
	if (!City || !NewOwner.IsSet() || City->Civilization == NewOwner) { return false; }
	const FCivilizationHandle OldOwner = City->Civilization;
	const bool bWasCapital = City->bIsCapital;
	const FString CityName = City->Name;
	XWOffices::OnCityLost(World, CityHandle);   // 管这座城的武将谋臣撤职回首都，不跟着城走（5g）
	if (!ChangeOwner(World, CityHandle, NewOwner)) { return false; }

	City = World.GetCities().Find(CityHandle);
	if (bConquest)
	{
		City->CapturedTurn = World.GetCurrentTurn();
		City->PacifyKind = NAME_None;   // 新攻下一次，重新能下令（5k）
		City->PacifyUntil = 0;
		City->CapturedFrom = OldOwner;   // 解放不能还给被打的那一方（玩家介入 A-1）
	}
	{
		// 世界事件「城易主」（重做落地 1g，G4）：外交听它记关系值（攻下记「占了我的城」、解放记「解放了我的城」；叛离、迁徙让出不记）
		FWorldEvent E;
		E.Kind = EWorldEventKind::CityChangedHands;
		E.City = CityHandle;
		E.Civ = NewOwner;
		E.OtherCiv = OldOwner;
		E.Person = Conqueror;   // 第一个进城的人（战利品分他一份，L4-6）
		E.Id = bWasCapital ? FName(TEXT("Capital")) : NAME_None;
		E.Count = bLiberation ? 2 : bConquest ? 1 : 0;
		XWEvents::Note(World, MoveTemp(E));
	}

	const FCivilization* To = World.GetEntities().FindCivilization(NewOwner);
	const FCivilization* From = World.GetEntities().FindCivilization(OldOwner);
	if (bLiberation)
	{
		UE_LOG(LogTemp, Log, TEXT("[XW] %s liberated, returned to %s (from %s)"), *CityName, To ? *To->Name : TEXT("?"), From ? *From->Name : TEXT("?"));
		return true;
	}
	UE_LOG(LogTemp, Log, TEXT("[XW] %s captured by %s (formerly %s)"), *CityName, To ? *To->Name : TEXT("?"), From ? *From->Name : TEXT("?"));
	if (bConquest && World.IsOneCityCivilization(NewOwner))
	{
		UE_LOG(LogTemp, Log, TEXT("[XW] %s can only have one city: %s must be razed or liberated this turn; otherwise rules decide at turn end"), To ? *To->Name : TEXT("?"), *CityName);
	}

	FChronicleEntry Entry;
	Entry.Kind = EChronicleKind::CityCaptured;
	Entry.City = CityHandle;
	Entry.SubjectName = CityName;
	Entry.Civ = NewOwner;
	Entry.OtherCiv = OldOwner;
	XWChronicle::Note(World, MoveTemp(Entry));
	return true;
}

bool CaptureIfEmptied(FXWWorld& World, FPersonHandle Attacker, FPersonHandle Victim)
{
	const FPerson* V = World.GetEntities().FindPerson(Victim);
	const FPerson* A = World.GetEntities().FindPerson(Attacker);
	if (!V || !A || V->IsOnMap() || V->IsStanding() || !A->Civilization.IsSet()) { return false; }
	const FCityHandle City = World.GetCities().GetCityOf(Victim);
	// 民兵首领倒下（倒下的是凡人、城里没有站着的非凡者）也算打空：城里别的凡人不上城（L2a-3）
	const bool bMilitiaFell = City.IsSet() && V->Rank == ESequenceRank::Mortal && IsMilitia(World, City, Victim);
	if (!City.IsSet() || !IsHostileTo(World, Attacker, City) || (GetDefender(World, City).IsSet() && !bMilitiaFell)) { return false; }
	const FPersonHandle Conqueror = Attacker;
	if (!Capture(World, City, A->Civilization, /*bConquest*/ true, /*bLiberation*/ false, Conqueror)) { return false; }
	XWOffices::OnCityCaptured(World, City, Conqueror);   // 封建：诸侯王攻下的城归他的诸侯国（5i）
	return true;
}

const TCHAR* GetRazeResultName(ERazeResult Result)
{
	switch (Result)
	{
	case ERazeResult::Ok:              return XWText::Ptr(TEXT("Enum.ERazeResult.Ok"));
	case ERazeResult::NoCity:          return XWText::Ptr(TEXT("Enum.ERazeResult.NoCity"));
	case ERazeResult::Capital:         return XWText::Ptr(TEXT("Enum.ERazeResult.Capital"));
	case ERazeResult::NotJustCaptured: return XWText::Ptr(TEXT("Enum.ERazeResult.NotJustCaptured"));
	default:                           return XWText::Ptr(TEXT("Enum.ERazeResult.Default"));
	}
}

ERazeResult CanRaze(const FXWWorld& World, FCityHandle CityHandle)
{
	const FCity* City = World.GetCities().Find(CityHandle);
	if (!City) { return ERazeResult::NoCity; }
	if (City->bIsCapital) { return ERazeResult::Capital; }
	if (City->CapturedTurn != World.GetCurrentTurn()) { return ERazeResult::NotJustCaptured; }
	return ERazeResult::Ok;
}

const TCHAR* GetLiberateResultName(ELiberateResult Result)
{
	switch (Result)
	{
	case ELiberateResult::Ok:                     return XWText::Ptr(TEXT("Enum.ELiberateResult.Ok"));
	case ELiberateResult::NoCity:                 return XWText::Ptr(TEXT("Enum.ELiberateResult.NoCity"));
	case ELiberateResult::NotJustCaptured:        return XWText::Ptr(TEXT("Enum.ELiberateResult.NotJustCaptured"));
	case ELiberateResult::NotOneCityCivilization: return XWText::Ptr(TEXT("Enum.ELiberateResult.NotOneCityCivilization"));
	case ELiberateResult::NoOriginalOwner:        return XWText::Ptr(TEXT("Enum.ELiberateResult.NoOriginalOwner"));
	default:                                      return XWText::Ptr(TEXT("Enum.ELiberateResult.Default"));
	}
}

ELiberateResult CanLiberate(const FXWWorld& World, FCityHandle CityHandle)
{
	const FCity* City = World.GetCities().Find(CityHandle);
	if (!City) { return ELiberateResult::NoCity; }
	if (City->CapturedTurn != World.GetCurrentTurn()) { return ELiberateResult::NotJustCaptured; }
	if (!World.IsOneCityCivilization(City->Civilization)) { return ELiberateResult::NotOneCityCivilization; }
	const FCivilizationHandle Original = City->FoundingCivilization;
	if (!Original.IsSet() || !World.GetEntities().FindCivilization(Original) || Original == City->CapturedFrom || Original == City->Civilization)
	{
		return ELiberateResult::NoOriginalOwner;
	}
	return ELiberateResult::Ok;
}

ELiberateResult Liberate(FXWWorld& World, FCityHandle CityHandle)
{
	if (const ELiberateResult Check = CanLiberate(World, CityHandle); Check != ELiberateResult::Ok) { return Check; }
	const FCity* City = World.GetCities().Find(CityHandle);
	const FCivilizationHandle Liberator = City->Civilization;
	const FCivilizationHandle Original = City->FoundingCivilization;
	if (!Capture(World, CityHandle, Original, /*bConquest*/ false, /*bLiberation*/ true)) { return ELiberateResult::NoCity; }
	if (FCity* After = World.GetCities().Find(CityHandle)) { After->CapturedTurn = INDEX_NONE; }
	return ELiberateResult::Ok;
}

void TickSieges(FXWWorld& World)
{
	TArray<FCityHandle> All;
	World.GetCities().GetAllCities(All);
	for (FCityHandle H : All)   // 注册表序：确定
	{
		const FCity* City = World.GetCities().Find(H);
		if (!City || City->SiegeStartTurn == INDEX_NONE || IsEngaged(World, H)) { continue; }
		FChronicleEntry Entry;   // 人际听这一条：选人时还要读城上的开始回合，记完再清
		Entry.Kind = EChronicleKind::CityHeld;
		Entry.City = H;
		Entry.Civ = City->Civilization;
		Entry.OtherCiv = City->SiegeAttacker;
		Entry.Count = City->SiegeAttacker.IsSet() ? 1 : 0;
		XWChronicle::Note(World, MoveTemp(Entry));
		if (FCity* Mut = World.GetCities().Find(H))
		{
			Mut->SiegeStartTurn = INDEX_NONE;
			Mut->SiegeAttacker = FCivilizationHandle();
		}
	}
}

void TickPendingDisposal(FXWWorld& World)
{
	TArray<FCityHandle> All;
	World.GetCities().GetAllCities(All);
	for (FCityHandle H : All)   // 注册表序：确定
	{
		const FCity* City = World.GetCities().Find(H);
		if (!City || City->bIsCapital || City->CapturedTurn != World.GetCurrentTurn() || !World.IsOneCityCivilization(City->Civilization)) { continue; }
		if (CanLiberate(World, H) == ELiberateResult::Ok) { Liberate(World, H); }
		else { Raze(World, H); }
	}
}

ERazeResult Raze(FXWWorld& World, FCityHandle CityHandle)
{
	if (const ERazeResult Check = CanRaze(World, CityHandle); Check != ERazeResult::Ok) { return Check; }
	const FCity* City = World.GetCities().Find(CityHandle);
	const FString CityName = City->Name;
	const int32 Center = City->CenterTile;
	{
		FChronicleEntry Entry;   // 编年史：摧毁城（C1）
		Entry.Kind = EChronicleKind::CityRazed;
		Entry.Civ = City->Civilization;
		Entry.SubjectName = CityName;
		Entry.Tile = Center;
		XWChronicle::Note(World, MoveTemp(Entry));
	}

	// 城里的人：变成无文明的人，站到附近空格（最多 5 圈），找不到就算死亡
	TArray<FPersonHandle> People = City->Citizens;
	TArray<int32> Disk;
	World.GetGrid().GetSpiral(Center, 5, Disk);
	int32 Placed = 0, Lost = 0;
	for (FPersonHandle H : People)
	{
		World.GetCities().RemoveCitizen(CityHandle, H);
		World.GetEntities().ReassignPerson(H, FCivilizationHandle());
		const FMovementCostParams Move = World.GetMovementParamsFor(H);
		bool bOk = false;
		for (int32 T : Disk)
		{
			if (T == Center || !XWMovement::IsStandable(World.GetMap(), T, Move) || !World.CanStandAt(H, T)) { continue; }
			bOk = World.PlacePersonAt(H, T);
			if (bOk) { break; }
		}
		if (bOk) { ++Placed; } else { World.KillPerson(H); ++Lost; }
	}

	// 城库的东西掉在市中心（同忠诚度崩解）
	{
		TArray<FItemHandle> Stock;
		XWItems::GetStoredIn(World, CityHandle, Stock);
		for (FItemHandle Item : Stock)
		{
			if (!XWItems::MoveTo(World, Item, FItemLocation::OnTile(Center))) { XWItems::Destroy(World, Item); }
		}
	}
	{
		TArray<FDistrictHandle> Handles;
		World.GetDistricts().GetDistrictsOf(CityHandle, Handles);
		for (FDistrictHandle H : Handles) { World.GetDistricts().RemoveDistrict(H); }
	}
	World.GetCities().DestroyCity(CityHandle);
	UE_LOG(LogTemp, Log, TEXT("[XW] %s razed: %d people became unaffiliated nearby, %d found no place"), *CityName, Placed, Lost);
	return ERazeResult::Ok;
}

} // namespace XWCityDefense

namespace
{
	/** 加成条件「有驻军」（骨架-效果，2026-10-19）：这座城现在有守军；由城市攻防登记，骨架不回头调这里 */
	bool CityDefenseCondHasGarrison(const FXWWorld& World, const FModifierTarget& Subject, FName)
	{
		return XWCityDefense::GetDefender(World, Subject.City).IsSet();
	}

	FXWModifierConditionRegistrar GCityDefenseGarrisonCond(TEXT("HasGarrison"), &CityDefenseCondHasGarrison, ModifierRangeBit(EModifierScope::City), false);
}
