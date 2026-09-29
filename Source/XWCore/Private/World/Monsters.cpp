// Copyright Epic Games, Inc. All Rights Reserved.

#include "World/Monsters.h"

#include "Core/XWData.h"
#include "Entity/EntityRegistry.h"
#include "Entity/PersonTypes.h"
#include "Movement/MovementRules.h"
#include "World/ImprovementTypes.h"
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
					}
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

} // namespace XWMonsters
