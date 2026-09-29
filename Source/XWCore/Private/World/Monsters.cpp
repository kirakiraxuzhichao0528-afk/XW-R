// Copyright Epic Games, Inc. All Rights Reserved.

#include "World/Monsters.h"

#include "Core/XWData.h"
#include "Entity/EntityRegistry.h"
#include "Entity/PersonTypes.h"
#include "Movement/MovementRules.h"
#include "Entity/CivilizationTypes.h"
#include "World/ImprovementTypes.h"
#include "World/ResourceTypes.h"
#include "World/NeutralSkillPool.h"
#include "World/XWWorld.h"

const TCHAR* GetMonsterHabitatName(EMonsterHabitat Habitat)
{
	switch (Habitat)
	{
	case EMonsterHabitat::Woods:    return TEXT("林沼");
	case EMonsterHabitat::Plains:   return TEXT("原野");
	case EMonsterHabitat::Hills:    return TEXT("丘陵");
	case EMonsterHabitat::Anywhere: return TEXT("各处");
	default:                        return TEXT("未知");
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
			TEXT("Id"), TEXT("Name"), TEXT("Tier"), TEXT("Weapon"), TEXT("Range"),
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
			D.Name = T.Get(Row, T.FindColumn(TEXT("Name")));
			XWData::ParseInt(T, Row, T.FindColumn(TEXT("Tier")), D.Tier, OutErrors);
			XWData::ParseEnumCell(T, Row, TEXT("Weapon"), &GetSkillWeaponName, D.Weapon, OutErrors);
			XWData::ParseInt(T, Row, T.FindColumn(TEXT("Range")), D.Range, OutErrors);
			for (int32 A = 0; A < 4; ++A) { XWData::ParseFloat(T, Row, T.FindColumn(AttrColumns[A]), D.Attributes[A], OutErrors); }
			XWData::ParseFloat(T, Row, T.FindColumn(TEXT("Blood")), D.Blood, OutErrors);
			D.Skill = XWData::ParseIdCell(T, Row, TEXT("Skill"));
			D.LuxurySet = XWData::ParseIdCell(T, Row, TEXT("LuxurySet"));
			XWData::ParseEnumCell(T, Row, TEXT("Habitat"), &GetMonsterHabitatName, D.Habitat, OutErrors);
			if (OutErrors.Num() != Before) { continue; }

			if (D.Id.IsNone() || Ids.Contains(D.Id)) { OutErrors.Add(T.Where(Row, TEXT("Id")) + TEXT(" 没填或重复")); continue; }
			if (D.Name.IsEmpty() || Names.Contains(D.Name)) { OutErrors.Add(T.Where(Row, TEXT("Name")) + TEXT(" 没填或重复")); continue; }
			if (D.Tier < 1 || D.Tier > 3) { OutErrors.Add(T.Where(Row, TEXT("Tier")) + TEXT(" 要在 1~3")); continue; }
			if (D.Weapon == ESkillWeapon::Any) { OutErrors.Add(T.Where(Row, TEXT("Weapon")) + TEXT(" 要填 突袭 / 阵战 / 远射")); continue; }
			if (D.Range < 1) { OutErrors.Add(T.Where(Row, TEXT("Range")) + TEXT(" 至少 1")); continue; }
			if (D.Blood <= 0.0f) { OutErrors.Add(T.Where(Row, TEXT("Blood")) + TEXT(" 要大于 0")); continue; }
			Ids.Add(D.Id);
			Names.Add(D.Name);
			Out.Add(D);
		}

		Storage() = MoveTemp(Out);
		Loaded() = true;
	}

	FXWDataTableRegistrar GTable(TEXT("Monsters"), [](TArray<FString>& OutErrors) { Load(OutErrors); });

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
			if (D.Tier < 1 || D.Tier > 3 || Seen.Contains(D.Tier)) { OutErrors.Add(T.Where(Row, TEXT("Tier")) + TEXT(" 要在 1~3、不能重复")); continue; }
			if (D.LuxuryCount < 0 || D.StrategicCount < 0) { OutErrors.Add(T.Where(Row) + TEXT(" 份数不能是负的")); continue; }
			if (D.LuxuryChance < 0.0f || D.LuxuryChance > 100.0f || D.StrategicChance < 0.0f || D.StrategicChance > 100.0f)
			{
				OutErrors.Add(T.Where(Row) + TEXT(" 几率要在 0~100"));
				continue;
			}
			D.LuxuryChance /= 100.0f;
			D.StrategicChance /= 100.0f;
			Seen.Add(D.Tier);
			Out.Add(D);
		}
		for (int32 Tier = 1; Tier <= 3; ++Tier)
		{
			if (!Seen.Contains(Tier)) { OutErrors.Add(FString::Printf(TEXT("%s 缺第 %d 档"), DropFile, Tier)); }
		}
		DropStorage() = MoveTemp(Out);
		DropLoaded() = true;
	}

	FXWDataTableRegistrar GDropTable(TEXT("MonsterDrops"), [](TArray<FString>& OutErrors) { LoadDrops(OutErrors); });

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
			XWData::RegisterCheck(TEXT("Monsters 引用"), [](TArray<FString>& OutErrors)
			{
				for (const FMonsterDef& D : GetAll())
				{
					const FNeutralSkillDef* Skill = D.Skill.IsNone() ? nullptr : XWNeutralSkills::Find(D.Skill);
					if (!D.Skill.IsNone() && (!Skill || !Skill->IsConverted()))
					{
						OutErrors.Add(FString::Printf(TEXT("%s「%s」的战法「%s」不在 NeutralSkills.csv 里或还没换算"), File, *D.Name, *D.Skill.ToString()));
					}
					if (D.LuxurySet.IsNone() || !XWImprovements::Find(D.LuxurySet))
					{
						OutErrors.Add(FString::Printf(TEXT("%s「%s」的奇珍套「%s」不在 Improvements.csv 里"), File, *D.Name, *D.LuxurySet.ToString()));
						continue;
					}
					TArray<FName> Lux;
					GetLuxuriesOf(D.LuxurySet, Lux);
					if (Lux.Num() == 0) { OutErrors.Add(FString::Printf(TEXT("%s「%s」的奇珍套「%s」改良不了任何奇珍"), File, *D.Name, *D.LuxurySet.ToString())); }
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

const FMonsterDef* Find(FName IdOrName)
{
	const FString Text = IdOrName.ToString();
	for (const FMonsterDef& D : GetAll())
	{
		if (D.Id == IdOrName || D.Name == Text) { return &D; }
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
	UE_LOG(LogTemp, Log, TEXT("[XW] 「%s」出现在第 %d 格（血 %.0f）"), *Placed->Name, Tile, Def->Blood);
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
	FString Note = FString::Printf(TEXT("「%s」死了"), *Monster->Name);

	// --- 掉落：击杀者有文明才掉（失控者、没文明的人、没有击杀者都不掉）---
	const FPerson* By = World.GetEntities().FindPerson(Killer);
	FCivilization* Civ = By && !By->bRogue ? World.GetEntities().FindCivilization(By->Civilization) : nullptr;
	const FMonsterDropDef* Drop = Def ? FindDrop(Def->Tier) : nullptr;
	if (Civ && Drop)
	{
		FRandomStream& Stream = World.GetSimulationStream();   // ⚠️ 世界随机流 —— 确定性
		TArray<TPair<FName, int32>> Got;
		auto Add = [&Got](FName Id) { for (TPair<FName, int32>& G : Got) { if (G.Key == Id) { ++G.Value; return; } } Got.Emplace(Id, 1); };
		if (Drop->LuxuryCount > 0 && Stream.FRand() < Drop->LuxuryChance)
		{
			TArray<FName> Lux;
			GetLuxuriesOf(Def->LuxurySet, Lux);
			for (int32 I = 0; I < Drop->LuxuryCount && Lux.Num() > 0; ++I) { Add(Lux[Stream.RandRange(0, Lux.Num() - 1)]); }
		}
		if (Drop->StrategicCount > 0 && Stream.FRand() < Drop->StrategicChance)
		{
			TArray<FName> Seen;
			for (const FResourceDefinition& R : XWResources::GetAll())
			{
				if (R.Class == EResourceClass::Strategic && XWResources::IsVisibleTo(R, &Civ->Progress)) { Seen.Add(R.Name); }
			}
			for (int32 I = 0; I < Drop->StrategicCount && Seen.Num() > 0; ++I) { Add(Seen[Stream.RandRange(0, Seen.Num() - 1)]); }
		}
		FString Items;
		for (const TPair<FName, int32>& G : Got)
		{
			Civ->ResourceStockpile.FindOrAdd(G.Key) += (float)G.Value;
			const FResourceDefinition* R = XWResources::Find(G.Key);
			Items += FString::Printf(TEXT("%s%s %d"), Items.IsEmpty() ? TEXT("") : TEXT("、"), R ? *R->DisplayName : *G.Key.ToString(), G.Value);
		}
		Note += FString::Printf(TEXT("｜「%s」拿到 %s"), *Civ->Name, Items.IsEmpty() ? TEXT("（没掉东西）") : *Items);
	}
	else
	{
		Note += TEXT("｜不掉落（打死它的不属于任何文明）");
	}

	UE_LOG(LogTemp, Log, TEXT("[XW] %s"), *Note);
	World.MonsterDeathNotes.Add(Note);
	World.KillPerson(MonsterHandle, Killer);   // 怪物的神性消散（KillPerson 里跳过散落）
	return Note;
}

int32 ResolveDeaths(FXWWorld& World)
{
	int32 Count = 0;
	TArray<TPair<FPersonHandle, FPersonHandle>> Pending = MoveTemp(World.PendingMonsterDeaths);
	World.PendingMonsterDeaths.Reset();
	for (const TPair<FPersonHandle, FPersonHandle>& P : Pending)
	{
		const FPerson* M = World.GetEntities().FindPerson(P.Key);
		if (!M || !M->IsMonster() || M->GetHeldDivinity() > 0.0f) { continue; }
		Slay(World, P.Key, P.Value);
		++Count;
	}

	// 没经过出手打空的（直接扣血、引爆这类）：没有击杀者，不掉
	TArray<FPersonHandle> Empty;
	World.GetEntities().ForEachPerson([&Empty](FPersonHandle H, const FPerson& Person)
	{
		if (Person.IsMonster() && Person.GetHeldDivinity() <= 0.0f) { Empty.Add(H); }
	});
	for (FPersonHandle H : Empty) { Slay(World, H, FPersonHandle()); ++Count; }
	return Count;
}

} // namespace XWMonsters
