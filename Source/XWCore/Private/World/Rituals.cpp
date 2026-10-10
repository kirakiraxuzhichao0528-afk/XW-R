// Copyright Epic Games, Inc. All Rights Reserved.

#include "World/Rituals.h"

#include "Core/XWData.h"
#include "Entity/EntityRegistry.h"
#include "Entity/GodRegistry.h"
#include "Entity/SequenceTable.h"
#include "Progress/CivilizationProgress.h"
#include "World/BattleZones.h"
#include "World/Combat.h"
#include "World/Diplomacy.h"
#include "World/Governor.h"
#include "World/Commands.h"
#include "World/Experience.h"
#include "World/Monsters.h"
#include "World/ReasonPool.h"
#include "World/ResourceTypes.h"
#include "World/XWWorld.h"

const TCHAR* GetRitualVictimName(ERitualVictim Kind)
{
	switch (Kind)
	{
	case ERitualVictim::DownedEnemy:        return TEXT("倒下的敌人");
	case ERitualVictim::DownedRogue:        return TEXT("倒下的失控者");
	case ERitualVictim::DownedMonster:      return TEXT("倒下的怪物");
	case ERitualVictim::DownedUnaffiliated: return TEXT("倒下的无归属的人");
	case ERitualVictim::OwnPerson:          return TEXT("本国的人");
	default:                                return TEXT("未知");
	}
}

const TCHAR* GetPrayerKindName(EPrayerKind Kind)
{
	switch (Kind)
	{
	case EPrayerKind::Yield:    return TEXT("产出");
	case EPrayerKind::Growth:   return TEXT("增长");
	case EPrayerKind::Serenity: return TEXT("安宁");
	default:                    return TEXT("未知");
	}
}

const TCHAR* GetRitualRewardName(ERitualReward Kind)
{
	switch (Kind)
	{
	case ERitualReward::Treasury: return TEXT("国库神性");
	case ERitualReward::Prayer:   return TEXT("城市加成");
	default:                      return TEXT("未知");
	}
}

namespace XWRituals
{

namespace
{
	const TCHAR* File = TEXT("Rituals.csv");

	TArray<FRitualDef>& Storage() { static TArray<FRitualDef> Table; return Table; }
	bool& Loaded() { static bool b = false; return b; }

	void Load(TArray<FString>& OutErrors)
	{
		static const TArray<FString> Required = { TEXT("Id"), TEXT("Name"), TEXT("Unlock"), TEXT("Coefficient"), TEXT("Victims"), TEXT("GodDivinityShare"), TEXT("Reward") };
		TArray<FRitualDef> Out;
		FXWCsvTable T;
		XWData::LoadCsv(File, Required, T, OutErrors);
		for (int32 Row = 0; Row < T.Rows.Num(); ++Row)
		{
			const int32 Before = OutErrors.Num();
			FRitualDef D;
			D.Id = XWData::ParseIdCell(T, Row, TEXT("Id"));
			D.Name = T.Get(Row, T.FindColumn(TEXT("Name")));
			D.Unlock = XWData::ParseIdCell(T, Row, TEXT("Unlock"));
			XWData::ParseFloat(T, Row, T.FindColumn(TEXT("Coefficient")), D.Coefficient, OutErrors);
			XWData::ParseEnumList(T, Row, TEXT("Victims"), &GetRitualVictimName, D.Victims, OutErrors);
			XWData::ParseFloat(T, Row, T.FindColumn(TEXT("GodDivinityShare")), D.GodDivinityShare, OutErrors);
			XWData::ParseEnumCell(T, Row, TEXT("Reward"), &GetRitualRewardName, D.Reward, OutErrors);
			if (OutErrors.Num() != Before) { continue; }
			if (D.Id.IsNone() || D.Name.IsEmpty()) { OutErrors.Add(T.Where(Row) + TEXT(" 缺 Id 或 Name")); continue; }
			if (D.GodDivinityShare < 0.0f || D.GodDivinityShare > 1.0f) { OutErrors.Add(T.Where(Row, TEXT("GodDivinityShare")) + TEXT(" 要在 0~1")); continue; }
			Out.Add(MoveTemp(D));
		}
		Storage() = MoveTemp(Out);
		Loaded() = true;
	}

	FXWDataTableRegistrar GTable(TEXT("Rituals"), [](TArray<FString>& OutErrors) { Load(OutErrors); });

	FCommandResult Result(bool bOk, const TCHAR* Code, const FString& Text)
	{
		FCommandResult R;
		R.bOk = bOk;
		R.Code = Code;
		R.Text = Text;
		return R;
	}

	int32 TurnsFor(const FXWWorld& World, float Divinity)
	{
		return 1 + FMath::CeilToInt(Divinity / FMath::Max(1.0f, World.RitualParams.TurnsPerDivinity));
	}

	float PerTurnFor(const FXWWorld& World, const FRitualDef& Def, float Divinity)
	{
		return Divinity * World.RitualParams.CostPerDivinity * Def.Coefficient;
	}

	FString NameOf(const FXWWorld& World, FPersonHandle H)
	{
		const FPerson* P = World.GetEntities().FindPerson(H);
		return P ? P->Name : FString(TEXT("?"));
	}

	/**
	 * 仪式完成（血饲 D-2a / 祈愿 D-2b）：理性归本文明的神（犹格进犹格池），神性按比例给神、其余进国库；
	 * 祈愿再给目标城加成；祭品随后死去（怪物走「怪物死了」，掉落给主持者的文明；主角会门后归来）
	 */
	void CompleteRitual(FXWWorld& World, const FRitualRun& Run, const FRitualDef& Def)
	{
		FPerson* Victim = World.GetEntities().FindPerson(Run.Victim);
		FCivilization* Civ = World.GetEntities().FindCivilization(Run.Civ);
		if (!Victim || !Civ) { return; }
		const FGodHandle GodHandle = World.FindGodOf(Run.Civ);
		FGod* God = World.GetGods().Find(GodHandle);
		const bool bYog = GodHandle.IsSet() && GodHandle == World.GetGods().FindPlayerGod();

		const float Reason = Victim->ReasonCapacity;
		if (God && !bYog && Reason > 0.0f)   // 别的神：理性加到神身上（犹格的理性就是犹格池，下面死的时候照常回池）
		{
			God->Reason += Reason;
			Victim->ReasonCapacity = 0.0f;
		}
		const float ToGod = Run.VictimDivinity * Def.GodDivinityShare;
		const float ToTreasury = Run.VictimDivinity - ToGod;
		if (God) { God->Divinity += ToGod; }
		Civ->Treasury.Values[(int32)EYieldType::Divinity] += ToTreasury;
		Victim->BoundReason = 0.0f;   // 不再散落在地图上
		Victim->WoundedTroops = 0.0f;

		const FString VictimName = Victim->Name;
		FString Extra;
		if (Def.Reward == ERitualReward::Prayer)   // 祈愿（D-2b）：目标城加成，新的盖掉旧的
		{
			if (FCity* City = World.GetCities().Find(Run.TargetCity))
			{
				const FRitualParams& P = World.RitualParams;
				const int32 Turns = FMath::RoundToInt(P.PrayerBaseTurns) + FMath::CeilToInt(Run.VictimDivinity / FMath::Max(1.0f, P.PrayerTurnsPerDivinity));
				City->PrayerKind = FMath::Clamp(Run.Choice, 0, (int32)EPrayerKind::Num - 1);
				City->PrayerUntil = World.GetCurrentTurn() + Turns - 1;
				Extra = FString::Printf(TEXT("；「%s」得到祈愿「%s」到第 %d 回合"), *City->Name, GetPrayerKindName((EPrayerKind)City->PrayerKind), City->PrayerUntil);
			}
		}
		UE_LOG(LogTemp, Log, TEXT("[XW] 「%s」的「%s」主持%s，献了「%s」：理性 %.0f 归%s，神性 %.0f 给神、%.0f 进国库%s"),
			*Civ->Name, *NameOf(World, Run.Host), *Def.Name, *VictimName, Reason, God ? *God->Name : TEXT("?"), ToGod, ToTreasury, *Extra);
		if (Victim->IsMonster())
		{
			XWExperience::OnMonsterSlain(World, Run.Victim, Run.Host);
			XWMonsters::Slay(World, Run.Victim, Run.Host);
		}
		else
		{
			World.KillPerson(Run.Victim, Run.Host);
		}
	}
}

const TArray<FRitualDef>& GetAll()
{
	if (!Loaded())
	{
		TArray<FString> Errors;
		Load(Errors);
		XWData::LogErrors(TEXT("Rituals"), Errors);
	}
	return Storage();
}

const FRitualDef* Find(FName Id)
{
	return GetAll().FindByPredicate([Id](const FRitualDef& D) { return D.Id == Id; });
}

ERitualVictim ClassifyVictim(const FXWWorld& World, FCivilizationHandle Civ, FPersonHandle Handle)
{
	const FPerson* P = World.GetEntities().FindPerson(Handle);
	if (!P) { return ERitualVictim::Num; }
	if (P->Civilization == Civ && Civ.IsSet()) { return ERitualVictim::OwnPerson; }
	if (!P->IsOnMap() || !P->IsIncapacitated()) { return ERitualVictim::Num; }   // 别人只能献倒下的
	if (P->IsMonster()) { return ERitualVictim::DownedMonster; }
	if (P->bRogue) { return ERitualVictim::DownedRogue; }
	if (!P->Civilization.IsSet()) { return ERitualVictim::DownedUnaffiliated; }
	return ERitualVictim::DownedEnemy;
}

float GetVictimDivinity(const FXWWorld& World, FPersonHandle Handle)
{
	const FPerson* P = World.GetEntities().FindPerson(Handle);
	if (!P) { return 0.0f; }
	return P->IsMonster() ? P->MonsterMaxBlood : P->GetDivinityCeiling();
}

bool IsVictim(const FXWWorld& World, FPersonHandle Person)
{
	return World.Rituals.ContainsByPredicate([Person](const FRitualRun& R) { return R.Victim == Person; });
}

bool IsVictimOfCiv(const FXWWorld& World, FPersonHandle Person, FCivilizationHandle Civ)
{
	return World.Rituals.ContainsByPredicate([Person, Civ](const FRitualRun& R) { return R.Victim == Person && R.Civ == Civ; });
}

bool IsHost(const FXWWorld& World, FPersonHandle Person)
{
	return World.Rituals.ContainsByPredicate([Person](const FRitualRun& R) { return R.Host == Person; });
}

FCityHandle GetDeciderCity(const FXWWorld& World, FPersonHandle Host)
{
	const FPerson* P = World.GetEntities().FindPerson(Host);
	if (!P || !P->Civilization.IsSet()) { return FCityHandle(); }
	const FCity* City = World.GetCities().Find(P->FromCity);
	return City && City->Civilization == P->Civilization ? P->FromCity : FCityHandle();
}

FPersonHandle GetOrderer(const FXWWorld& World, FPersonHandle Host)
{
	const FPerson* P = World.GetEntities().FindPerson(Host);
	if (!P || !P->Civilization.IsSet()) { return FPersonHandle(); }
	const FCityHandle City = GetDeciderCity(World, Host);
	if (City.IsSet() && XWGovernor::IsGovernorPresent(City, World)) { return World.GetCities().Find(City)->Governor; }
	const FPersonHandle King = XWDiplomacy::GetKing(World, P->Civilization);
	return World.GetEntities().FindPerson(King) ? King : FPersonHandle();
}

bool EstimateCost(const FXWWorld& World, FPersonHandle Victim, FName RitualId, int32& OutTurns, float& OutPerTurn)
{
	const FRitualDef* Def = Find(RitualId);
	if (!Def) { return false; }
	const float D = GetVictimDivinity(World, Victim);
	OutTurns = TurnsFor(World, D);
	OutPerTurn = PerTurnFor(World, *Def, D);
	return true;
}

void GatherCandidates(const FXWWorld& World, FCivilizationHandle CivHandle, FCityHandle Decider, FPersonHandle Issuer, TArray<FXWCommand>& Out)
{
	const FCivilization* Civ = World.GetEntities().FindCivilization(CivHandle);
	if (!Civ || !Issuer.IsSet()) { return; }
	TArray<const FRitualDef*> Open;
	for (const FRitualDef& D : GetAll()) { if (Civ->Progress.HasResearched(D.Unlock)) { Open.Add(&D); } }
	if (Open.Num() == 0) { return; }
	TArray<FCityHandle> OwnCities;
	World.GetCities().GetCitiesOf(CivHandle, OwnCities);
	World.GetEntities().ForEachPerson([&](FPersonHandle VictimHandle, const FPerson& V)
	{
		if (!V.IsOnMap() || !V.IsIncapacitated() || IsVictim(World, VictimHandle)) { return; }
		const ERitualVictim Kind = ClassifyVictim(World, CivHandle, VictimHandle);
		if (Kind == ERitualVictim::Num || Kind == ERitualVictim::OwnPerson) { return; }   // AI 不献本国的人（D-2c，用户定）
		TArray<int32> Tiles;
		World.GetGrid().GetNeighbors(V.TileIndex, Tiles);
		Tiles.Insert(V.TileIndex, 0);
		for (int32 T : Tiles)
		{
			for (FPersonHandle HostHandle : World.GetOccupancy().GetPeopleAt(T))
			{
				const FPerson* H = World.GetEntities().FindPerson(HostHandle);
				if (HostHandle == VictimHandle || !H || H->Civilization != CivHandle || !H->IsStanding() || H->bRogue || H->IsMonster()) { continue; }
				if (GetDeciderCity(World, HostHandle) != Decider || IsHost(World, HostHandle)) { continue; }
				for (const FRitualDef* D : Open)
				{
					if (!D->Victims.Contains(Kind)) { continue; }
					FXWCommand C;
					C.Verb = ECommandVerb::Sacrifice;
					C.Issuer = Issuer;
					C.Actor = HostHandle;
					C.Source = ECommandSource::Rule;
					C.Target = VictimHandle;
					C.Id = D->Id;
					C.City = Decider;
					if (D->Reward != ERitualReward::Prayer) { Out.Add(C); continue; }
					FCityHandle Near;
					int32 Best = MAX_int32;
					for (FCityHandle CH : OwnCities)
					{
						const FCity* City = World.GetCities().Find(CH);
						const int32 Dist = City ? World.GetGrid().GetDistance(City->CenterTile, H->TileIndex) : MAX_int32;
						if (Dist < Best) { Best = Dist; Near = CH; }
					}
					if (!Near.IsSet()) { continue; }
					C.TargetCity = Near;
					for (int32 K = 0; K < (int32)EPrayerKind::Num; ++K) { C.Slot = K; Out.Add(C); }
				}
			}
		}
	});
}

EPrayerKind GetPrayer(const FXWWorld& World, FCityHandle CityHandle)
{
	const FCity* City = World.GetCities().Find(CityHandle);
	if (!City || City->PrayerKind == INDEX_NONE || City->PrayerUntil < World.GetCurrentTurn()) { return EPrayerKind::Num; }
	return (EPrayerKind)FMath::Clamp(City->PrayerKind, 0, (int32)EPrayerKind::Num - 1);
}

FCommandResult CheckStart(const FXWWorld& World, FPersonHandle HostHandle, FPersonHandle VictimHandle, FName RitualId, FCityHandle TargetCity, int32 Choice)
{
	const FRitualDef* Def = Find(RitualId);
	if (!Def) { return Result(false, TEXT("UnknownRitual"), TEXT("没有这种仪式")); }
	const FPerson* Host = World.GetEntities().FindPerson(HostHandle);
	if (!Host || !Host->Civilization.IsSet() || !Host->BelievedGod.IsSet()) { return Result(false, TEXT("NoFaith"), TEXT("主持者要是本文明有信仰的人")); }
	const FCivilization* Civ = World.GetEntities().FindCivilization(Host->Civilization);
	if (!Civ || !Civ->Progress.HasResearched(Def->Unlock)) { return Result(false, TEXT("NotUnlocked"), FString::Printf(TEXT("还没研究出「%s」"), *Def->Unlock.ToString())); }
	if (!Host->IsOnMap() || !Host->IsStanding()) { return Result(false, TEXT("NotOnMap"), TEXT("主持者要站在地图上")); }
	if (XWBattle::FindZoneOf(World, HostHandle) != INDEX_NONE) { return Result(false, TEXT("InBattle"), TEXT("交战中不能主持")); }
	if (World.Rituals.ContainsByPredicate([HostHandle](const FRitualRun& R) { return R.Host == HostHandle; })) { return Result(false, TEXT("Busy"), TEXT("他已经在主持一场仪式")); }
	const FPerson* Victim = World.GetEntities().FindPerson(VictimHandle);
	if (!Victim || VictimHandle == HostHandle) { return Result(false, TEXT("NoVictim"), TEXT("没有这个祭品")); }
	if (IsVictim(World, VictimHandle)) { return Result(false, TEXT("Taken"), TEXT("他已经在别的仪式里")); }
	const ERitualVictim Kind = ClassifyVictim(World, Host->Civilization, VictimHandle);
	if (Kind == ERitualVictim::Num || !Def->Victims.Contains(Kind)) { return Result(false, TEXT("BadVictim"), FString::Printf(TEXT("%s不能献这个"), *Def->Name)); }
	if (!Victim->IsOnMap() || World.GetGrid().GetDistance(Host->TileIndex, Victim->TileIndex) > 1) { return Result(false, TEXT("NotNear"), TEXT("主持者要站在祭品格上或挨着（本国城里的人先出城）")); }
	if (Def->Reward == ERitualReward::Prayer)   // 祈愿：本国的城、三种加成之一（D-2b）
	{
		const FCity* City = World.GetCities().Find(TargetCity);
		if (!City || City->Civilization != Host->Civilization) { return Result(false, TEXT("NoCity"), TEXT("祈愿要选一座本国的城")); }
		if (Choice < 0 || Choice >= (int32)EPrayerKind::Num) { return Result(false, TEXT("BadChoice"), TEXT("加成要选产出、增长或安宁")); }
	}
	const float PerTurn = PerTurnFor(World, *Def, GetVictimDivinity(World, VictimHandle));
	if (Civ->GetTreasury(EYieldType::Divinity) < PerTurn) { return Result(false, TEXT("NoDivinity"), FString::Printf(TEXT("国库神性不够（每回合要 %.0f）"), PerTurn)); }
	return Result(true, TEXT("Ok"), TEXT("可以"));
}

FCommandResult Start(FXWWorld& World, FPersonHandle HostHandle, FPersonHandle VictimHandle, FName RitualId, FCityHandle TargetCity, int32 Choice)
{
	const FCommandResult Check = CheckStart(World, HostHandle, VictimHandle, RitualId, TargetCity, Choice);
	if (!Check.bOk) { return Check; }
	const FRitualDef* Def = Find(RitualId);
	FPerson* Host = World.GetEntities().FindPerson(HostHandle);
	const FPerson* Victim = World.GetEntities().FindPerson(VictimHandle);
	FCivilization* Civ = World.GetEntities().FindCivilization(Host->Civilization);

	FRitualRun Run;
	Run.Ritual = RitualId;
	Run.Host = HostHandle;
	Run.Victim = VictimHandle;
	Run.Civ = Host->Civilization;
	Run.HostTile = Host->TileIndex;
	Run.VictimTile = Victim->TileIndex;
	Run.HostEngagedAtStart = Host->LastEngagedTurn;
	Run.StartTurn = World.GetCurrentTurn();
	Run.VictimDivinity = GetVictimDivinity(World, VictimHandle);
	Run.TurnsTotal = TurnsFor(World, Run.VictimDivinity);
	Run.PerTurn = PerTurnFor(World, *Def, Run.VictimDivinity);
	Run.TurnsDone = 1;   // 开始这一回合算第 1 回合，先付
	Run.TargetCity = TargetCity;
	Run.Choice = Choice;
	Civ->Treasury.Values[(int32)EYieldType::Divinity] -= Run.PerTurn;
	Host->MovementLeft = 0.0f;
	Host->AttacksLeft = 0;
	World.Rituals.Add(Run);
	UE_LOG(LogTemp, Log, TEXT("[XW] 「%s」开始主持%s，献「%s」：共 %d 回合、每回合国库神性 −%.0f"), *Host->Name, *Def->Name, *Victim->Name, Run.TurnsTotal, Run.PerTurn);
	return Result(true, TEXT("Ok"), FString::Printf(TEXT("%s开始了：共 %d 回合，每回合国库神性 −%.0f"), *Def->Name, Run.TurnsTotal, Run.PerTurn));
}

void Tick(FXWWorld& World)
{
	TArray<FRitualRun> Runs = MoveTemp(World.Rituals);
	World.Rituals.Reset();
	for (FRitualRun& Run : Runs)
	{
		const FRitualDef* Def = Find(Run.Ritual);
		const FPerson* Host = World.GetEntities().FindPerson(Run.Host);
		const FPerson* Victim = World.GetEntities().FindPerson(Run.Victim);
		FCivilization* Civ = World.GetEntities().FindCivilization(Run.Civ);
		FString Why;
		if (!Def || !Civ) { Why = TEXT("仪式或文明不在了"); }
		else if (!Host || !Host->IsOnMap() || !Host->IsStanding()) { Why = TEXT("主持者倒下或不在了"); }
		else if (Host->TileIndex != Run.HostTile) { Why = TEXT("主持者走开了"); }
		else if (Host->LastEngagedTurn != Run.HostEngagedAtStart) { Why = TEXT("主持者进入了战斗"); }
		else if (!Victim || !Victim->IsOnMap() || Victim->TileIndex != Run.VictimTile) { Why = TEXT("祭品被救走、被处决或不在原地了"); }
		else if (Def->Reward == ERitualReward::Prayer
			&& (!World.GetCities().Find(Run.TargetCity) || World.GetCities().Find(Run.TargetCity)->Civilization != Run.Civ)) { Why = TEXT("祈愿的城不在本国手里了"); }
		else if (Run.TurnsDone < Run.TurnsTotal && Civ->GetTreasury(EYieldType::Divinity) < Run.PerTurn) { Why = TEXT("国库神性付不起"); }
		if (!Why.IsEmpty())
		{
			UE_LOG(LogTemp, Log, TEXT("[XW] 「%s」主持的%s作废了：%s（已花的不退）"), *NameOf(World, Run.Host), Def ? *Def->Name : TEXT("仪式"), *Why);
			continue;
		}
		if (Run.TurnsDone < Run.TurnsTotal)
		{
			Civ->Treasury.Values[(int32)EYieldType::Divinity] -= Run.PerTurn;
			++Run.TurnsDone;
		}
		if (Run.TurnsDone < Run.TurnsTotal) { World.Rituals.Add(Run); continue; }
		CompleteRitual(World, Run, *Def);
		XWBattle::AdvanceAll(World);
	}
}

void AddGroundLoot(FXWWorld& World, int32 Tile, FName Resource, int32 Count)
{
	if (Tile == INDEX_NONE || Resource.IsNone() || Count <= 0) { return; }
	FGroundLoot* Pile = World.GroundLoot.FindByPredicate([Tile](const FGroundLoot& L) { return L.Tile == Tile; });
	if (!Pile) { Pile = &World.GroundLoot.AddDefaulted_GetRef(); Pile->Tile = Tile; }
	const int32 I = Pile->Resources.Find(Resource);
	if (I == INDEX_NONE) { Pile->Resources.Add(Resource); Pile->Counts.Add(Count); }
	else { Pile->Counts[I] += Count; }
}

void TickGroundLoot(FXWWorld& World)
{
	for (int32 I = World.GroundLoot.Num() - 1; I >= 0; --I)
	{
		const FGroundLoot& Pile = World.GroundLoot[I];
		FCivilization* Civ = nullptr;
		FString Finder;
		for (FPersonHandle H : World.GetOccupancy().GetPeopleAt(Pile.Tile))   // 谁先站上去归谁（同一格按占格顺序）
		{
			const FPerson* P = World.GetEntities().FindPerson(H);
			if (!P || P->IsMonster() || P->bRogue || !P->IsStanding()) { continue; }
			Civ = World.GetEntities().FindCivilization(P->Civilization);
			if (Civ) { Finder = P->Name; break; }
		}
		if (!Civ) { continue; }
		FString Got;
		for (int32 R = 0; R < Pile.Resources.Num(); ++R)
		{
			Civ->ResourceStockpile.FindOrAdd(Pile.Resources[R]) += (float)Pile.Counts[R];
			const FResourceDefinition* Def = XWResources::Find(Pile.Resources[R]);
			Got += FString::Printf(TEXT("%s%s %d"), Got.IsEmpty() ? TEXT("") : TEXT("、"), Def ? *Def->DisplayName : *Pile.Resources[R].ToString(), Pile.Counts[R]);
		}
		UE_LOG(LogTemp, Log, TEXT("[XW] 「%s」在第 %d 格捡到 %s，归「%s」"), *Finder, Pile.Tile, *Got, *Civ->Name);
		World.GroundLoot.RemoveAt(I);
	}
}

} // namespace XWRituals
