// Copyright Epic Games, Inc. All Rights Reserved.

#include "World/Monsters.h"
#include "World/Aging.h"
#include "World/BattleState.h"
#include "World/WorldEvents.h"
#include "World/Relations.h"
#include "Core/XWParams.h"

#include "Core/XWData.h"
#include "Entity/CityRegistry.h"
#include "Entity/EntityRegistry.h"
#include "Movement/MapOccupancy.h"
#include "World/CityDefense.h"
#include "World/Combat.h"
#include "Entity/PersonTypes.h"
#include "Movement/MovementRules.h"
#include "Entity/CivilizationTypes.h"
#include "World/ImprovementTypes.h"
#include "World/ResourceTypes.h"
#include "Entity/DistrictRegistry.h"
#include "Vision/CivilizationKnowledge.h"
#include "World/DivinityFlow.h"
#include "World/NeutralSkillPool.h"
#include "World/Experience.h"
#include "World/XWWorld.h"
#include "Core/XWText.h"

const TCHAR* GetMonsterHabitatName(EMonsterHabitat Habitat)
{
	switch (Habitat)
	{
	case EMonsterHabitat::Woods:    return XWText::Ptr(TEXT("Enum.EMonsterHabitat.Woods"));
	case EMonsterHabitat::Plains:   return XWText::Ptr(TEXT("Enum.EMonsterHabitat.Plains"));
	case EMonsterHabitat::Hills:    return XWText::Ptr(TEXT("Enum.EMonsterHabitat.Hills"));
	case EMonsterHabitat::Anywhere: return XWText::Ptr(TEXT("Enum.EMonsterHabitat.Anywhere"));
	case EMonsterHabitat::Guardian: return XWText::Ptr(TEXT("Enum.EMonsterHabitat.Guardian"));   // 只在探索点旁当守卫，巢穴刷不出（第一版落地 L5d，原古冢）
	default:                        return XWText::Ptr(TEXT("Enum.EMonsterHabitat.Default"));
	}
}

/** 英文 Id（日语版 T-1a）：数据表、JSON 里认这个；显示名用 GetMonsterHabitatName */
const TCHAR* GetMonsterHabitatId(EMonsterHabitat Value)
{
	switch (Value)
	{
	case EMonsterHabitat::Woods: return TEXT("Woods");
	case EMonsterHabitat::Plains: return TEXT("Plains");
	case EMonsterHabitat::Hills: return TEXT("Hills");
	case EMonsterHabitat::Anywhere: return TEXT("Anywhere");
	case EMonsterHabitat::Guardian: return TEXT("Guardian");
	default: return TEXT("?");
	}
}

namespace XWMonsters
{

namespace
{
	const TCHAR* File = TEXT("Monsters.csv");

	TArray<FMonsterDef>& Storage() { static TArray<FMonsterDef> Table; return Table; }
	bool& Loaded() { static bool b = false; return b; }

	void Load(TArray<FString>& OutErrors)
	{
		static const TArray<FString> Required = {
			TEXT("Id"), TEXT("Tier"), TEXT("Range"),
			TEXT("Strength"), TEXT("Endurance"), TEXT("Intelligence"), TEXT("Agility"),
			TEXT("Blood"), TEXT("Skill"), TEXT("LuxurySet"), TEXT("Habitat") };
		static const TCHAR* AttrColumns[4] = { TEXT("Strength"), TEXT("Endurance"), TEXT("Intelligence"), TEXT("Agility") };

		TArray<FMonsterDef> Out;
		FXWCsvTable T;
		XWData::LoadCsv(File, Required, T, OutErrors);

		TSet<FName> Ids;
		TSet<FString> Names;
		for (int32 Row = 0; Row < T.Rows.Num(); ++Row)
		{
			const int32 Before = OutErrors.Num();
			FMonsterDef D;
			D.Id = XWData::ParseIdCell(T, Row, TEXT("Id"));
			D.Name = XWData::Text(TEXT("Monsters"), D.Id.ToString(), TEXT("Name"), &OutErrors);
			XWData::ParseInt(T, Row, T.FindColumn(TEXT("Tier")), D.Tier, OutErrors);
			XWData::ParseInt(T, Row, T.FindColumn(TEXT("Range")), D.Range, OutErrors);
			for (int32 A = 0; A < 4; ++A) { XWData::ParseFloat(T, Row, T.FindColumn(AttrColumns[A]), D.Attributes[A], OutErrors); }
			XWData::ParseFloat(T, Row, T.FindColumn(TEXT("Blood")), D.Blood, OutErrors);
			D.Skill = XWData::ParseIdCell(T, Row, TEXT("Skill"));
			D.LuxurySet = XWData::ParseIdCell(T, Row, TEXT("LuxurySet"));
			XWData::ParseEnumCell(T, Row, TEXT("Habitat"), &GetMonsterHabitatId, D.Habitat, OutErrors);
			if (OutErrors.Num() != Before) { continue; }

			if (D.Id.IsNone() || Ids.Contains(D.Id)) { OutErrors.Add(T.Where(Row, TEXT("Id")) + TEXT(" empty or duplicate")); continue; }
			if (D.Name.IsEmpty() || Names.Contains(D.Name)) { OutErrors.Add(T.Where(Row, TEXT("Name")) + TEXT(" empty or duplicate")); continue; }
			if (D.Tier < 1 || D.Tier > 4) { OutErrors.Add(T.Where(Row, TEXT("Tier")) + TEXT(" must be 1~4")); continue; }
			if (D.Range < 1) { OutErrors.Add(T.Where(Row, TEXT("Range")) + TEXT(" at least 1")); continue; }
			if (D.Blood <= 0.0f) { OutErrors.Add(T.Where(Row, TEXT("Blood")) + TEXT(" must be > 0")); continue; }
			Ids.Add(D.Id);
			Names.Add(D.Name);
			Out.Add(D);
		}

		Storage() = MoveTemp(Out);
		Loaded() = true;
	}

	FXWDataTableRegistrar GTable(TEXT("Monsters"), [](TArray<FString>& OutErrors) { Load(OutErrors); });
	FXWTextRefreshRegistrar GText([]() { for (FMonsterDef& D : Storage()) { D.Name = XWData::Text(TEXT("Monsters"), D.Id.ToString(), TEXT("Name")); } });   // 切语言时重填显示文字（日语版 T-7）

	// --- 掉落表 ---

	const TCHAR* DropFile = TEXT("MonsterDrops.csv");
	TArray<FMonsterDropDef>& DropStorage() { static TArray<FMonsterDropDef> Table; return Table; }
	bool& DropLoaded() { static bool b = false; return b; }

	void LoadDrops(TArray<FString>& OutErrors)
	{
		static const TArray<FString> Required = { TEXT("Tier"), TEXT("LuxuryCount"), TEXT("LuxuryChance"), TEXT("StrategicCount"), TEXT("StrategicChance") };
		TArray<FMonsterDropDef> Out;
		FXWCsvTable T;
		XWData::LoadCsv(DropFile, Required, T, OutErrors);
		TSet<int32> Seen;
		for (int32 Row = 0; Row < T.Rows.Num(); ++Row)
		{
			const int32 Before = OutErrors.Num();
			FMonsterDropDef D;
			XWData::ParseInt(T, Row, T.FindColumn(TEXT("Tier")), D.Tier, OutErrors);
			XWData::ParseIntOrZero(T, Row, T.FindColumn(TEXT("LuxuryCount")), D.LuxuryCount, OutErrors);
			XWData::ParseFloatOrZero(T, Row, T.FindColumn(TEXT("LuxuryChance")), D.LuxuryChance, OutErrors);
			XWData::ParseIntOrZero(T, Row, T.FindColumn(TEXT("StrategicCount")), D.StrategicCount, OutErrors);
			XWData::ParseFloatOrZero(T, Row, T.FindColumn(TEXT("StrategicChance")), D.StrategicChance, OutErrors);
			if (OutErrors.Num() != Before) { continue; }
			if (D.Tier < 1 || D.Tier > 4 || Seen.Contains(D.Tier)) { OutErrors.Add(T.Where(Row, TEXT("Tier")) + TEXT(" must be 1~4 and unique")); continue; }
			if (D.LuxuryCount < 0 || D.StrategicCount < 0) { OutErrors.Add(T.Where(Row) + TEXT(" units must not be negative")); continue; }
			if (D.LuxuryChance < 0.0f || D.LuxuryChance > 100.0f || D.StrategicChance < 0.0f || D.StrategicChance > 100.0f)
			{
				OutErrors.Add(T.Where(Row) + TEXT(" chance must be 0~100"));
				continue;
			}
			D.LuxuryChance /= 100.0f;
			D.StrategicChance /= 100.0f;
			Seen.Add(D.Tier);
			Out.Add(D);
		}
		for (int32 Tier = 1; Tier <= 4; ++Tier)
		{
			if (!Seen.Contains(Tier)) { OutErrors.Add(FString::Printf(TEXT("%s missing tier %d"), DropFile, Tier)); }
		}
		DropStorage() = MoveTemp(Out);
		DropLoaded() = true;
	}

	FXWDataTableRegistrar GDropTable(TEXT("MonsterDrops"), [](TArray<FString>& OutErrors) { LoadDrops(OutErrors); });

	// --- 巢穴刷哪一档（第一版落地 L5d，用户定：按这局过了多少年，越久越强；原按时代表 MonsterTierWeights） ---

	struct FNestTierRow { int32 FromYear = 0; TArray<float> Weights; };
	TArray<FNestTierRow>& NestTierStorage() { static TArray<FNestTierRow> T; return T; }
	bool& NestTierLoaded() { static bool b = false; return b; }

	void LoadNestTiers(TArray<FString>& OutErrors)
	{
		static const TArray<FString> Required = { TEXT("FromYear"), TEXT("Weights") };
		FXWCsvTable T;
		XWData::LoadCsv(TEXT("NestTiers.csv"), Required, T, OutErrors);
		TArray<FNestTierRow> Out;
		for (int32 Row = 0; Row < T.Rows.Num(); ++Row)
		{
			FNestTierRow R;
			if (!XWData::ParseInt(T, Row, T.FindColumn(TEXT("FromYear")), R.FromYear, OutErrors)) { continue; }
			TArray<FString> Items;
			XWData::SplitList(T.Get(Row, T.FindColumn(TEXT("Weights"))), Items);
			for (const FString& I : Items) { R.Weights.Add(FMath::Max(0.0f, FCString::Atof(*I))); }
			if (R.Weights.Num() != 3) { OutErrors.Add(T.Where(Row, TEXT("Weights")) + TEXT(" needs 3 weights (tier 1 | 2 | 3; tier 4 only guards exploration sites)")); continue; }
			if (Out.Num() > 0 ? R.FromYear <= Out.Last().FromYear : R.FromYear != 0) { OutErrors.Add(T.Where(Row, TEXT("FromYear")) + TEXT(" must start at 0 and go up")); continue; }
			Out.Add(MoveTemp(R));
		}
		NestTierStorage() = MoveTemp(Out);
		NestTierLoaded() = true;
	}

	TArray<XWMonsters::FStationaryCheck>& StationaryChecks() { static TArray<XWMonsters::FStationaryCheck> T; return T; }

	FXWDataTableRegistrar GNestTierTable(TEXT("NestTiers"), [](TArray<FString>& OutErrors) { LoadNestTiers(OutErrors); });

	/** 这局过了 Years 年，巢穴刷怪的三档权重 */
	const TArray<float>* NestWeightsAt(int32 Years)
	{
		if (!NestTierLoaded()) { TArray<FString> Errors; LoadNestTiers(Errors); XWData::LogErrors(TEXT("NestTiers"), Errors); }
		const FNestTierRow* Best = nullptr;
		for (const FNestTierRow& R : NestTierStorage()) { if (R.FromYear <= Years) { Best = &R; } }
		return Best ? &Best->Weights : nullptr;
	}

	/** 这种改良能改良的奇珍（资源表序） */
	void GetLuxuriesOf(FName Improvement, TArray<FName>& Out)
	{
		Out.Reset();
		const FImprovementDef* Imp = XWImprovements::Find(Improvement);
		if (!Imp) { return; }
		for (const FResourceDefinition& R : XWResources::GetAll())
		{
			if (R.Class == EResourceClass::Luxury && Imp->Improves(R.Name)) { Out.Add(R.Name); }
		}
	}

	/** 跨表：战法要是已换算的中立术式、奇珍套要是改良表里的改良 */
	struct FCheck
	{
		FCheck()
		{
			XWData::RegisterCheck(TEXT("Monsters references"), [](TArray<FString>& OutErrors)
			{
				for (const FMonsterDef& D : GetAll())
				{
					const FNeutralSkillDef* Skill = D.Skill.IsNone() ? nullptr : XWNeutralSkills::Find(D.Skill);
					if (!D.Skill.IsNone() && (!Skill || !Skill->IsConverted()))
					{
						OutErrors.Add(FString::Printf(TEXT("%s %s skill \"%s\" is not in NeutralSkills.csv or not converted yet"), File, *D.Name, *D.Skill.ToString()));
					}
					if (D.LuxurySet.IsNone() || !XWImprovements::Find(D.LuxurySet))
					{
						OutErrors.Add(FString::Printf(TEXT("%s %s luxury set \"%s\" is not in Improvements.csv"), File, *D.Name, *D.LuxurySet.ToString()));
						continue;
					}
					TArray<FName> Lux;
					GetLuxuriesOf(D.LuxurySet, Lux);
					if (Lux.Num() == 0) { OutErrors.Add(FString::Printf(TEXT("%s %s luxury set \"%s\" improves no luxury"), File, *D.Name, *D.LuxurySet.ToString())); }
				}
			});
		}
	} GCheck;
}

const TArray<FMonsterDef>& GetAll()
{
	if (!Loaded())
	{
		TArray<FString> Errors;
		Load(Errors);
		XWData::LogErrors(TEXT("Monsters"), Errors);
	}
	return Storage();
}

const FMonsterDef* Find(FName Id)
{
	for (const FMonsterDef& D : GetAll())
	{
		if (D.Id == Id) { return &D; }
	}
	return nullptr;
}

const FMonsterDef* FindFor(const FXWWorld& World, FPersonHandle Handle)
{
	const FPerson* Person = World.GetEntities().FindPerson(Handle);
	return Person && Person->IsMonster() ? Find(Person->MonsterSpecies) : nullptr;
}

FPersonHandle Spawn(FXWWorld& World, FName Species, int32 Tile)
{
	const FMonsterDef* Def = Find(Species);
	if (!Def || !World.GetGrid().IsValidIndex(Tile) || World.IsCityCenter(Tile)) { return FPersonHandle(); }

	FPerson Monster;
	Monster.Name = Def->Name;
	Monster.MonsterSpecies = Def->Id;
	Monster.MonsterMaxBlood = Def->Blood;
	Monster.Rank = ESequenceRank::Mortal;
	Monster.ReasonCapacity = 0.0f;   // 没有理性：不从犹格划走，不进守恒账
	Monster.BoundReason = Def->Blood;
	for (int32 A = 0; A < (int32)EAttribute::Num; ++A)
	{
		Monster.Attributes.Values[A] = Def->Attributes[A];
		Monster.Attributes.Growth[A] = 1.0f;
	}
	for (FName& Slot : Monster.SkillSlots) { Slot = NAME_None; }
	Monster.SkillSlots[0] = Def->Skill;
	Monster.AttacksLeft = World.CombatParams.AttacksPerTurn;
	Monster.MovementLeft = Monster.MaxMovement;

	const FPersonHandle Handle = World.GetEntities().AddUnaffiliatedPerson(MoveTemp(Monster));
	if (!Handle.IsSet()) { return FPersonHandle(); }
	if (!XWMovement::IsStandable(World.GetMap(), Tile, World.GetMovementParamsFor(Handle))
		|| !World.CanStandAt(Handle, Tile) || !World.PlacePersonAt(Handle, Tile))
	{
		World.GetEntities().RemovePerson(Handle);
		return FPersonHandle();
	}

	FPerson* Placed = World.GetEntities().FindPerson(Handle);
	Placed->Name = FString::Printf(TEXT("%s·%d"), *Def->Name, Handle.Index);
	UE_LOG(LogTemp, Log, TEXT("[XW] %s appeared at tile %d (blood %.0f)"), *Placed->Name, Tile, Def->Blood);
	return Handle;
}

int32 TickRecovery(FXWWorld& World)
{
	const int32 Turn = World.GetCurrentTurn();
	const int32 Window = FMath::Max(1, World.CombatParams.DisengageTurns);
	const float Percent = FMath::Max(0.0f, World.CombatParams.MonsterRecoverPercent) / 100.0f;
	int32 Count = 0;
	World.GetEntities().ForEachPersonMutable([Turn, Window, Percent, &Count](FPersonHandle, FPerson& Person)
	{
		if (!Person.IsMonster() || !Person.IsOnMap() || Person.IsIncapacitated()) { return; }
		if (Person.LastEngagedTurn != INDEX_NONE && Turn - Person.LastEngagedTurn < Window) { return; }   // 交战期间不回
		const float Room = Person.MonsterMaxBlood - Person.GetHeldDivinity();
		if (Room <= 0.0f) { return; }
		Person.BoundReason += FMath::Min(Room, Person.MonsterMaxBlood * Percent);
		++Count;
	});
	return Count;
}

const FMonsterDropDef* FindDrop(int32 Tier)
{
	if (!DropLoaded())
	{
		TArray<FString> Errors;
		LoadDrops(Errors);
		XWData::LogErrors(TEXT("MonsterDrops"), Errors);
	}
	for (const FMonsterDropDef& D : DropStorage()) { if (D.Tier == Tier) { return &D; } }
	return nullptr;
}

FString Slay(FXWWorld& World, FPersonHandle MonsterHandle, FPersonHandle Killer)
{
	const FPerson* Monster = World.GetEntities().FindPerson(MonsterHandle);
	if (!Monster || !Monster->IsMonster()) { return FString(); }
	const FMonsterDef* Def = Find(Monster->MonsterSpecies);
	FString Note = FString::Printf(TEXT("%s died"), *Monster->Name);

	// --- 掉落：击杀者有文明才掉（失控者、没文明的人、没有击杀者都不掉）---
	const FPerson* By = World.GetEntities().FindPerson(Killer);
	FCivilization* Civ = By ? World.GetEntities().FindCivilization(By->Civilization) : nullptr;
	const FMonsterDropDef* Drop = Def ? FindDrop(Def->Tier) : nullptr;

	// 巢母死了 = 清巢（d4-d）：巢穴消失，已放出的怪变成自由的；击杀者文明拿双倍掉落 + 金币
	int32 DropMultiplier = 1;
	for (int32 N = World.MonsterNests.Num() - 1; N >= 0; --N)
	{
		if (World.MonsterNests[N].Mother != MonsterHandle) { continue; }
		Note += FString::Printf(TEXT(" | nest at tile %d cleared"), World.MonsterNests[N].Tile);
		World.MonsterNests.RemoveAt(N);
		if (Civ)
		{
			DropMultiplier = FMath::Max(1, World.MonsterParams.ClearDropMultiplier);
			const FCityHandle Home = World.GetCities().GetCityOf(Killer).IsSet() ? World.GetCities().GetCityOf(Killer) : By->FromCity;   // 进清剿的人出发的那座城（L4-1）
			const FCity* HomeCity = World.GetCities().Find(Home);
			XWHoldings::Earn(World, HomeCity && HomeCity->Civilization == By->Civilization ? FHolder::OfCity(Home) : FHolder::Treasury(By->Civilization), EYieldType::Gold, World.MonsterParams.ClearGold, TEXT("NestCleared"));
			Note += FString::Printf(TEXT(" | %s got %.0f gold"), *Civ->Name, World.MonsterParams.ClearGold);
		}
	}

	if (Drop)
	{
		FRandomStream& Stream = World.GetRandom(EXWRandom::Monsters);   // ⚠️ 世界随机流 —— 确定性
		TArray<TPair<FName, int32>> Got;
		auto Add = [&Got](FName Id) { for (TPair<FName, int32>& G : Got) { if (G.Key == Id) { ++G.Value; return; } } Got.Emplace(Id, 1); };
		if (Drop->LuxuryCount > 0 && Stream.FRand() < Drop->LuxuryChance)
		{
			TArray<FName> Lux;
			GetLuxuriesOf(Def->LuxurySet, Lux);
			for (int32 I = 0; I < Drop->LuxuryCount * DropMultiplier && Lux.Num() > 0; ++I) { Add(Lux[Stream.RandRange(0, Lux.Num() - 1)]); }
		}
		if (Drop->StrategicCount > 0 && Stream.FRand() < Drop->StrategicChance)
		{
			TArray<FName> Seen;
			for (const FResourceDefinition& R : XWResources::GetAll())
			{
				if (R.Class == EResourceClass::Strategic && (!Civ || XWResources::IsVisibleTo(R, &Civ->Progress))) { Seen.Add(R.Name); }   // 掉在地上的：哪种都可能
			}
			for (int32 I = 0; I < Drop->StrategicCount * DropMultiplier && Seen.Num() > 0; ++I) { Add(Seen[Stream.RandRange(0, Seen.Num() - 1)]); }
		}
		FString Items;
		for (const TPair<FName, int32>& G : Got)
		{
			if (Civ) { Civ->ResourceStockpile.FindOrAdd(G.Key) += (float)G.Value; }
			else { XWResources::AddGroundLoot(World, Monster->TileIndex, G.Key, G.Value); }   // 没有文明的击杀者（D-2a）：留在那一格，谁先站上去归谁
			const FResourceDefinition* R = XWResources::Find(G.Key);
			Items += FString::Printf(TEXT("%s%s %d"), Items.IsEmpty() ? TEXT("") : TEXT(", "), R ? *R->DisplayName : *G.Key.ToString(), G.Value);
		}
		Note += Civ ? FString::Printf(TEXT(" | %s got %s"), *Civ->Name, Items.IsEmpty() ? TEXT("(no drops)") : *Items)
			: FString::Printf(TEXT(" | dropped at tile %d: %s"), Monster->TileIndex, Items.IsEmpty() ? TEXT("(no drops)") : *Items);
	}

	UE_LOG(LogTemp, Log, TEXT("[XW] %s"), *Note);
	World.MonsterDeathNotes.Add(Note);
	World.KillPerson(MonsterHandle, Killer);   // 怪物的神性消散（KillPerson 里跳过散落）
	return Note;
}

namespace
{
	/** Radius 格内能打的目标格：站着的敌对战斗人员、城防没空的城的市中心；按（距离，格号）排 */
	void GatherTargets(const FXWWorld& World, FPersonHandle Self, int32 Radius, TArray<int32>& Out)
	{
		Out.Reset();
		const FPerson* Me = World.GetEntities().FindPerson(Self);
		if (!Me || Radius <= 0) { return; }
		const FHexGrid& Grid = World.GetGrid();
		TArray<int32> Disk;
		Grid.GetSpiral(Me->TileIndex, Radius, Disk);
		for (int32 T : Disk)
		{
			if (T == Me->TileIndex) { continue; }
			const FCityHandle City = XWCityDefense::GetCityAtCenter(World, T);
			if (City.IsSet())
			{
				if (XWCityDefense::IsHostileTo(World, Self, City) && XWCityDefense::GetDefender(World, City).IsSet()) { Out.Add(T); }
				continue;
			}
			for (FPersonHandle H : World.GetOccupancy().GetPeopleAt(T))
			{
				const FPerson* P = World.GetEntities().FindPerson(H);
				if (P && P->IsStanding() && XWRelations::AreHostile(World, *Me, *P) && !XWBattleState::IsNonCombatant(World, H)) { Out.Add(T); break; }
			}
		}
		const int32 From = Me->TileIndex;
		Out.Sort([&Grid, From](int32 A, int32 B)
		{
			const int32 DA = Grid.GetDistance(From, A), DB = Grid.GetDistance(From, B);
			return DA != DB ? DA < DB : A < B;
		});
	}

	bool TryAttack(FXWWorld& World, FPersonHandle Self)
	{
		TArray<int32> Targets;
		GatherTargets(World, Self, XWCombat::GetAttackRange(World, Self), Targets);
		for (int32 T : Targets)   // 最近的打不到（断崖）就换下一个
		{
			if (XWCombat::Attack(World, Self, T) == EAttackResult::Ok) { return true; }
		}
		return false;
	}

	/** 朝 Goals 里的格（按给的顺序）走：能到就一格一格按移动力走；bAdjacent = 走到目标旁边而不是站上去 */
	bool WalkToward(FXWWorld& World, FPersonHandle Self, const TArray<int32>& Goals, bool bAdjacent)
	{
		const FHexGrid& Grid = World.GetGrid();
		const FMovementCostParams Move = World.GetMovementParamsFor(Self);
		for (int32 Target : Goals)
		{
			const int32 From = World.GetEntities().FindPerson(Self)->TileIndex;
			TArray<int32> Stops;
			if (bAdjacent) { Grid.GetNeighbors(Target, Stops); } else { Stops.Add(Target); }
			Stops.RemoveAll([&World, Self, &Move](int32 T)
			{
				return World.IsCityCenter(T) || !XWMovement::IsStandable(World.GetMap(), T, Move) || !World.CanStandAt(Self, T);
			});
			Stops.Sort([&Grid, From](int32 A, int32 B)
			{
				const int32 DA = Grid.GetDistance(From, A), DB = Grid.GetDistance(From, B);
				return DA != DB ? DA < DB : A < B;
			});
			for (int32 Goal : Stops)
			{
				const FPathResult Path = World.PlanPath(Self, Goal, /*bRespectMovementBudget*/ false, /*bAvoidBlocked*/ true);
				if (!Path.bSuccess || Path.GetStepCount() == 0) { continue; }
				bool bMoved = false;
				for (int32 Step = 1; Step < Path.Tiles.Num(); ++Step)
				{
					if (!World.MovePersonTo(Self, Path.Tiles[Step])) { break; }
					bMoved = true;
					if (World.GetEntities().FindPerson(Self)->MovementLeft <= 0.0f) { break; }
				}
				if (bMoved) { return true; }
			}
		}
		return false;
	}
}

bool Pillage(FXWWorld& World, int32 Tile, FPersonHandle By)
{
	if (!World.GetGrid().IsValidIndex(Tile)) { return false; }
	const FTile& T = World.GetMap().GetTile(Tile);
	if (!T.GetWorkingImprovement().IsValid()) { return false; }
	World.GetMapMutable().SetImprovementPillaged(Tile, true);
	const FImprovementDef* Def = XWImprovements::Find(T.Improvement);
	const FPerson* P = World.GetEntities().FindPerson(By);
	UE_LOG(LogTemp, Log, TEXT("[XW] %s pillaged tile %d (%s)"), P ? *P->Name : TEXT("?"), Tile, Def ? *Def->DisplayName : TEXT("improvement"));
	{
		FWorldEvent E;   // 最近发生的事（AI b5）
		E.Kind = EWorldEventKind::ImprovementPillaged;
		E.Other = By;
		E.Tile = Tile;
		E.City = World.GetCities().GetTileOwner(Tile);
		E.Id = Def ? Def->Id : NAME_None;
		XWEvents::Note(World, MoveTemp(E));
	}
	return true;
}

namespace
{
	/** 斥候（d4-d）：不打人。看见城就回巢；回到巢穴旁边就报信（巢穴转入袭击，自己变成袭击者）；否则在巢穴附近随机游荡 */
	bool ScoutAct(FXWWorld& World, FPersonHandle Self, int32 NestIndex)
	{
		const FMonsterParams& Params = World.MonsterParams;
		const FHexGrid& Grid = World.GetGrid();
		auto Here = [&World, Self]() { return World.GetEntities().FindPerson(Self)->TileIndex; };
		auto Report = [&World, Self](int32 N)
		{
			FMonsterNest& Nest = World.MonsterNests[N];
			Nest.bRaiding = true;
			Nest.Target = Nest.SeenCity;
			Nest.bScoutReturning = false;
			Nest.Scout = FPersonHandle();
			Nest.Raiders.Add(Self);
			Nest.LastSpawnTurn = World.GetCurrentTurn();   // 从报信这一回合起算放怪间隔
			const FCity* City = World.GetCities().Find(Nest.Target);
			UE_LOG(LogTemp, Log, TEXT("[XW] Nest at tile %d: scout reported, raiding %s"), Nest.Tile, City ? *City->Name : TEXT("?"));
		};

		FMonsterNest& Nest = World.MonsterNests[NestIndex];
		if (!Nest.bScoutReturning)
		{
			// 看见城了吗（最近的，格号小的优先）
			TArray<FCityHandle> All;
			World.GetCities().GetAllCities(All);
			int32 BestDist = MAX_int32;
			for (FCityHandle H : All)
			{
				const FCity* City = World.GetCities().Find(H);
				if (!City) { continue; }
				if (World.GetCurrentTurn() < World.YogStartParams.GraceTurns && World.IsPlayerControlled(City->Civilization)) { continue; }   // 开局宽限（L8a，用户定乙）：前几回合不盯犹格的城
				const int32 D = Grid.GetDistance(Here(), City->CenterTile);
				if (D <= Params.ScoutSight && D < BestDist) { BestDist = D; Nest.SeenCity = H; }
			}
			if (BestDist != MAX_int32) { Nest.bScoutReturning = true; }
		}

		if (World.MonsterNests[NestIndex].bScoutReturning)
		{
			const int32 NestTile = World.MonsterNests[NestIndex].Tile;
			if (Grid.GetDistance(Here(), NestTile) <= 1) { Report(NestIndex); return true; }
			WalkToward(World, Self, { NestTile }, /*bAdjacent*/ true);
			if (Grid.GetDistance(Here(), World.MonsterNests[NestIndex].Tile) <= 1) { Report(NestIndex); }
			return true;
		}

		// 游荡：巢穴 ScoutWanderRadius 格内随机挑一格能站的空地走过去
		TArray<int32> Disk, Spots;
		Grid.GetSpiral(World.MonsterNests[NestIndex].Tile, FMath::Max(1, Params.ScoutWanderRadius), Disk);
		const FMovementCostParams Move = World.GetMovementParamsFor(Self);
		for (int32 T : Disk)
		{
			if (T != Here() && !World.IsCityCenter(T) && XWMovement::IsStandable(World.GetMap(), T, Move) && World.CanStandAt(Self, T)) { Spots.Add(T); }
		}
		if (Spots.Num() == 0) { return false; }
		const int32 Goal = Spots[World.GetRandom(EXWRandom::Monsters).RandRange(0, Spots.Num() - 1)];
		return WalkToward(World, Self, { Goal }, /*bAdjacent*/ false);
	}
}

bool Act(FXWWorld& World, FPersonHandle Self)
{
	const FPerson* Me = World.GetEntities().FindPerson(Self);
	if (!Me || !Me->IsMonster() || !Me->IsOnMap() || !Me->IsStanding()) { return false; }

	// 登记了不走动的（探索点的守卫，第一版落地 L5d，原古冢守墓者）：只打射程内（同巢母）
	for (FStationaryCheck Check : StationaryChecks()) { if (Check(World, Self)) { return TryAttack(World, Self); } }

	// 巢穴里的角色（d4-d）：巢母不动、只打射程内；斥候不打人
	const int32 NestIndex = FindNestOf(World, Self);
	if (NestIndex != INDEX_NONE)
	{
		const FMonsterNest& Nest = World.MonsterNests[NestIndex];
		if (Nest.Mother == Self) { return TryAttack(World, Self); }
		if (Nest.Scout == Self) { return ScoutAct(World, Self, NestIndex); }
	}

	// ① 射程内有目标就打
	if (TryAttack(World, Self)) { return true; }

	// ② 追击半径内有目标：走到旁边再打
	const int32 Radius = World.CombatParams.MonsterChaseRadius;
	TArray<int32> Targets;
	GatherTargets(World, Self, Radius, Targets);
	if (Targets.Num() > 0 && WalkToward(World, Self, Targets, /*bAdjacent*/ true))
	{
		if (!World.GetEntities().FindPerson(Self)) { return true; }
		if (TryAttack(World, Self)) { return true; }
		return Pillage(World, World.GetEntities().FindPerson(Self)->TileIndex, Self) || true;
	}

	// ③ 没打到人：站在完好的改良上就破坏；否则去半径内最近的完好改良，到了就破坏
	const int32 Here = World.GetEntities().FindPerson(Self)->TileIndex;
	if (Pillage(World, Here, Self)) { return true; }
	TArray<int32> Disk, Spots;
	World.GetGrid().GetSpiral(Here, Radius, Disk);
	for (int32 T : Disk)
	{
		if (T != Here && World.GetMap().GetTile(T).GetWorkingImprovement().IsValid()) { Spots.Add(T); }
	}
	const FHexGrid& Grid = World.GetGrid();
	Spots.Sort([&Grid, Here](int32 A, int32 B)
	{
		const int32 DA = Grid.GetDistance(Here, A), DB = Grid.GetDistance(Here, B);
		return DA != DB ? DA < DB : A < B;
	});
	if (Spots.Num() > 0 && WalkToward(World, Self, Spots, /*bAdjacent*/ false))
	{
		Pillage(World, World.GetEntities().FindPerson(Self)->TileIndex, Self);
		return true;
	}

	// ④ 袭击者（d4-d）：朝目标城走
	const int32 RaidNest = FindNestOf(World, Self);
	if (RaidNest != INDEX_NONE && World.MonsterNests[RaidNest].bRaiding)
	{
		if (const FCity* City = World.GetCities().Find(World.MonsterNests[RaidNest].Target))
		{
			return WalkToward(World, Self, { City->CenterTile }, /*bAdjacent*/ true);
		}
	}
	return false;
}

// ---------------------------------------------------------------------------
// 巢穴（d4-d）
// ---------------------------------------------------------------------------

EMonsterHabitat GetHabitatAt(const FXWWorld& World, int32 Tile)
{
	const FTile& T = World.GetMap().GetTile(Tile);
	if (T.Feature == EFeatureType::Forest || T.Feature == EFeatureType::Rainforest || T.Feature == EFeatureType::Marsh) { return EMonsterHabitat::Woods; }
	if (T.Elevation == EElevationType::Hills) { return EMonsterHabitat::Hills; }
	if (T.Terrain == ETerrainType::Plains || T.Terrain == ETerrainType::Grassland)
	{
		const FResourceId Horses = XWResources::FindId(TEXT("Horses"));
		TArray<int32> Disk;
		World.GetGrid().GetSpiral(Tile, FMath::Max(0, World.MonsterParams.HorseRadius), Disk);
		for (int32 D : Disk) { if (Horses.IsValid() && World.GetMap().GetTile(D).Resource == Horses) { return EMonsterHabitat::Plains; } }
	}
	return EMonsterHabitat::Anywhere;
}

void AddStationaryCheck(FStationaryCheck Check)
{
	if (Check) { StationaryChecks().Add(Check); }
}

FName PickSpecies(FXWWorld& World, EMonsterHabitat Habitat, bool bScout, int32 MaxTier)
{
	const FMonsterParams& P = World.MonsterParams;
	FRandomStream& Stream = World.GetRandom(EXWRandom::Monsters);
	int32 Tier = 1;
	if (!bScout)
	{
		// 掷档的权重按这局过了多少年（`NestTiers.csv`，第一版落地 L5d；原按时代表 MonsterTierWeights）
		static const TArray<float> Fallback = { 1.0f };
		const TArray<float>* Found = NestWeightsAt(World.GetCurrentTurn() / FMath::Max(1, XWParams::Get<FAgingParams>().TurnsPerYear));
		const TArray<float>& W = Found ? *Found : Fallback;
		const float W1 = W.IsValidIndex(0) ? FMath::Max(0.0f, W[0]) : 1.0f;
		const float W2 = MaxTier >= 2 && W.IsValidIndex(1) ? FMath::Max(0.0f, W[1]) : 0.0f;
		const float W3 = MaxTier >= 3 && W.IsValidIndex(2) ? FMath::Max(0.0f, W[2]) : 0.0f;
		const float Roll = Stream.FRand() * FMath::Max(W1 + W2 + W3, KINDA_SMALL_NUMBER);
		Tier = Roll < W1 ? 1 : (Roll < W1 + W2 ? 2 : 3);
	}
	for (; Tier >= 1; --Tier)
	{
		TArray<FName> Pool;
		for (const FMonsterDef& D : GetAll())
		{
			if (D.Tier == Tier && D.Id != P.MotherSpecies && (D.Habitat == Habitat || D.Habitat == EMonsterHabitat::Anywhere)) { Pool.Add(D.Id); }
		}
		if (Pool.Num() > 0) { return Pool[Stream.RandRange(0, Pool.Num() - 1)]; }
	}
	return NAME_None;
}

int32 FindNestOf(const FXWWorld& World, FPersonHandle Monster)
{
	for (int32 N = 0; N < World.MonsterNests.Num(); ++N)
	{
		const FMonsterNest& Nest = World.MonsterNests[N];
		if (Nest.Mother == Monster || Nest.Scout == Monster || Nest.Raiders.Contains(Monster)) { return N; }
	}
	return INDEX_NONE;
}

namespace
{
	/** 在巢穴旁边一格放一只（能站的空地，格号序里用模拟流挑） */
	FPersonHandle SpawnNear(FXWWorld& World, int32 NestTile, FName Species)
	{
		if (Species.IsNone()) { return FPersonHandle(); }
		TArray<int32> Around;
		World.GetGrid().GetNeighbors(NestTile, Around);
		Around.Sort();
		TArray<int32> Free;
		for (int32 T : Around)
		{
			if (!World.IsCityCenter(T) && XWMovement::IsStandable(World.GetMap(), T, World.MovementParams) && World.GetOccupancy().GetPeopleAt(T).Num() == 0) { Free.Add(T); }
		}
		if (Free.Num() == 0) { return FPersonHandle(); }
		return Spawn(World, Species, Free[World.GetRandom(EXWRandom::Monsters).RandRange(0, Free.Num() - 1)]);
	}
}

int32 ForceRaid(FXWWorld& World, int32 NestIndex, FCityHandle Target, int32 Extra)
{
	if (!World.MonsterNests.IsValidIndex(NestIndex)) { return 0; }
	{
		FMonsterNest& Nest = World.MonsterNests[NestIndex];
		Nest.bRaiding = true;
		Nest.bScoutReturning = false;
		Nest.Target = Target;
	}
	int32 Spawned = 0;
	for (int32 I = 0; I < Extra; ++I)
	{
		const FMonsterNest& Nest = World.MonsterNests[NestIndex];
		const FPersonHandle Raider = SpawnNear(World, Nest.Tile, PickSpecies(World, Nest.Habitat, /*bScout*/ false));
		if (!Raider.IsSet()) { break; }
		World.MonsterNests[NestIndex].Raiders.Add(Raider);
		++Spawned;
	}
	return Spawned;
}

int32 CreateNest(FXWWorld& World, int32 Tile)
{
	FMonsterNest Nest;
	Nest.Tile = Tile;
	Nest.Habitat = GetHabitatAt(World, Tile);
	Nest.Mother = Spawn(World, World.MonsterParams.MotherSpecies, Tile);
	if (!Nest.Mother.IsSet()) { return INDEX_NONE; }
	Nest.Scout = SpawnNear(World, Tile, PickSpecies(World, Nest.Habitat, /*bScout*/ true));
	Nest.LastSpawnTurn = World.GetCurrentTurn();
	UE_LOG(LogTemp, Log, TEXT("[XW] Nest appeared at tile %d (%s)"), Tile, GetMonsterHabitatId(Nest.Habitat));
	return World.MonsterNests.Add(MoveTemp(Nest));
}

int32 SpawnNests(FXWWorld& World, int32 Count)
{
	const FMonsterParams& P = World.MonsterParams;
	const FHexGrid& Grid = World.GetGrid();
	TArray<FCivilizationHandle> Civs;
	World.GetEntities().GetAllCivilizations(Civs);
	TArray<FCityHandle> Cities;
	World.GetCities().GetAllCities(Cities);
	TArray<int32> PeopleTiles;   // 地图上的人（不算怪物）：巢穴要离他们够远
	World.GetEntities().ForEachPerson([&PeopleTiles](FPersonHandle, const FPerson& Person)
	{
		if (Person.IsOnMap() && !Person.IsMonster()) { PeopleTiles.Add(Person.TileIndex); }
	});

	int32 Made = 0;
	for (int32 I = 0; I < Count; ++I)
	{
		TArray<int32> Candidates;
		for (int32 T = 0; T < World.GetMap().GetTileCount(); ++T)
		{
			const FTile& Tile = World.GetMap().GetTile(T);
			if (Tile.IsWater() || Tile.Landmark.IsValid() || World.IsCityCenter(T) || World.GetDistricts().HasDistrictAt(T)) { continue; }
			if (!XWMovement::IsStandable(World.GetMap(), T, World.MovementParams) || World.GetOccupancy().GetPeopleAt(T).Num() > 0) { continue; }
			bool bOk = true;
			for (FCivilizationHandle Civ : Civs)
			{
				const FCivilizationKnowledge* K = World.GetKnowledge(Civ);
				if (K && K->IsVisible(T)) { bOk = false; break; }
			}
			for (int32 C = 0; bOk && C < Cities.Num(); ++C)
			{
				const FCity* City = World.GetCities().Find(Cities[C]);
				if (City && Grid.GetDistance(T, City->CenterTile) < P.NestMinCityDistance) { bOk = false; }
			}
			for (int32 N = 0; bOk && N < World.MonsterNests.Num(); ++N)
			{
				if (Grid.GetDistance(T, World.MonsterNests[N].Tile) < P.NestMinSpacing) { bOk = false; }
			}
			for (int32 N = 0; bOk && N < PeopleTiles.Num(); ++N)
			{
				if (Grid.GetDistance(T, PeopleTiles[N]) < P.NestMinPersonDistance) { bOk = false; }
			}
			if (bOk) { Candidates.Add(T); }
		}
		if (Candidates.Num() == 0) { break; }
		const int32 Tile = Candidates[World.GetRandom(EXWRandom::Monsters).RandRange(0, Candidates.Num() - 1)];
		if (CreateNest(World, Tile) != INDEX_NONE) { ++Made; }
	}
	return Made;
}

void TickNests(FXWWorld& World)
{
	const FMonsterParams& P = World.MonsterParams;
	const int32 Turn = World.GetCurrentTurn();

	// ① 清掉死了的成员；目标城没了就回到侦察
	for (FMonsterNest& Nest : World.MonsterNests)
	{
		if (!World.GetEntities().FindPerson(Nest.Scout)) { Nest.Scout = FPersonHandle(); Nest.bScoutReturning = false; }
		Nest.Raiders.RemoveAll([&World](FPersonHandle H) { return !World.GetEntities().FindPerson(H); });
		if (Nest.bRaiding && !World.GetCities().Find(Nest.Target)) { Nest.bRaiding = false; Nest.Target = FCityHandle(); }
	}

	// ② 刷巢穴：到了 FirstNestTurn 放开局那批，之后每 NestInterval 回合补一个
	if (World.NextNestTurn == INDEX_NONE)
	{
		if (Turn >= P.FirstNestTurn)
		{
			SpawnNests(World, FMath::Min(P.InitialNests, P.MaxNests));
			World.NextNestTurn = Turn + FMath::Max(1, P.NestInterval);
		}
	}
	else if (Turn >= World.NextNestTurn)
	{
		if (World.MonsterNests.Num() < P.MaxNests) { SpawnNests(World, 1); }
		World.NextNestTurn = Turn + FMath::Max(1, P.NestInterval);
	}

	// ③ 放怪：侦察中没斥候就补一只；袭击中按间隔放袭击者（在场 ≤ NestMaxMembers，斥候算、巢母不算）
	for (int32 N = 0; N < World.MonsterNests.Num(); ++N)
	{
		FMonsterNest& Nest = World.MonsterNests[N];
		if (Turn - Nest.LastSpawnTurn < FMath::Max(1, P.RaidSpawnInterval)) { continue; }
		const int32 Members = Nest.Raiders.Num() + (Nest.Scout.IsSet() ? 1 : 0);
		if (Members >= P.NestMaxMembers) { continue; }
		if (!Nest.bRaiding)
		{
			if (Nest.Scout.IsSet()) { continue; }
			const FPersonHandle Scout = SpawnNear(World, Nest.Tile, PickSpecies(World, Nest.Habitat, /*bScout*/ true));
			if (Scout.IsSet()) { World.MonsterNests[N].Scout = Scout; World.MonsterNests[N].LastSpawnTurn = Turn; }
			continue;
		}
		const FPersonHandle Raider = SpawnNear(World, Nest.Tile, PickSpecies(World, Nest.Habitat, /*bScout*/ false));
		if (Raider.IsSet()) { World.MonsterNests[N].Raiders.Add(Raider); World.MonsterNests[N].LastSpawnTurn = Turn; }
	}
}

int32 ResolveDeaths(FXWWorld& World)
{
	// 玩家介入 D-2a（原 B-12）起怪物也倒下：神性打空不再当场死，满回合死、被处决、被献祭时才走 `Slay`。
	// 这里只清掉旧的待死名单（读老存档时可能还有）
	World.PendingMonsterDeaths.Reset();
	return 0;
}

bool IsNestMother(const FXWWorld& World, FPersonHandle Person)
{
	return Person.IsSet() && World.MonsterNests.ContainsByPredicate([Person](const FMonsterNest& N) { return N.Mother == Person; });
}

} // namespace XWMonsters

// 登记给战斗（解耦 J7）：轮到怪物、怪物被杀、休整、结算打空的怪物，战斗不回头调怪物
namespace
{
	XWCombat::FCombatMonsterHooks MakeCombatMonsterHooks()
	{
		XWCombat::FCombatMonsterHooks Hooks;
		Hooks.Act = &XWMonsters::Act;
		Hooks.Slay = &XWMonsters::Slay;
		Hooks.TickRecovery = &XWMonsters::TickRecovery;
		Hooks.ResolveDeaths = &XWMonsters::ResolveDeaths;
		return Hooks;
	}

	FXWCombatMonsterHooksRegistrar GCombatMonsterHooks(MakeCombatMonsterHooks());
}
