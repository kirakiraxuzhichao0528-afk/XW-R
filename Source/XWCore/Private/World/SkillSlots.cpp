// Copyright Epic Games, Inc. All Rights Reserved.

#include "World/SkillSlots.h"
#include "World/SignatureSkills.h"

#include "Core/XWData.h"
#include "Core/XWParams.h"
#include "Entity/CivilizationTypes.h"
#include "Entity/EntityRegistry.h"
#include "Entity/PersonTypes.h"
#include "World/Equipping.h"
#include "World/NeutralSkillPool.h"
#include "World/SkillResearch.h"
#include "World/XWWorld.h"
#include "Core/XWText.h"

namespace XWSkillSlots
{

namespace
{
	/** 凡人槽能装的最高等级；没填对 = Num（开局检查会报） */
	ESkillGrade MortalMaxGrade(const FSkillSlotParams& Params)
	{
		ESkillGrade Grade = ESkillGrade::Num;
		XWData::FindEnumByName(Params.MortalMaxGrade.ToString(), &GetSkillGradeId, Grade);
		return Grade;
	}

	struct FSkillSlotCheck
	{
		FSkillSlotCheck()
		{
			XWData::RegisterCheck(TEXT("SkillSlot parameters"), [](TArray<FString>& OutErrors)
			{
				if (MortalMaxGrade(XWParams::Get<FSkillSlotParams>()) == ESkillGrade::Num)
				{
					OutErrors.Add(FString::Printf(TEXT("Params.csv SkillSlot.MortalMaxGrade must be D / C / B / A / S, got \"%s\""),
						*XWParams::Get<FSkillSlotParams>().MortalMaxGrade.ToString()));
				}
			});
		}
	} GSkillSlotCheck;
}

const TCHAR* GetResultId(ESkillSlotResult Result)
{
	switch (Result)
	{
	case ESkillSlotResult::Ok:             return TEXT("Ok");
	case ESkillSlotResult::NoPerson:       return TEXT("NoPerson");
	case ESkillSlotResult::NoCivilization: return TEXT("NoCivilization");
	case ESkillSlotResult::BadSlot:        return TEXT("BadSlot");
	case ESkillSlotResult::SlotClosed:     return TEXT("SlotClosed");
	case ESkillSlotResult::NotMortal:      return TEXT("NotMortal");
	case ESkillSlotResult::UnknownSkill:   return TEXT("UnknownSkill");
	case ESkillSlotResult::GradeTooHigh:   return TEXT("GradeTooHigh");
	case ESkillSlotResult::NotUnlocked:    return TEXT("NotUnlocked");
	case ESkillSlotResult::WrongWeapon:    return TEXT("WrongWeapon");
	case ESkillSlotResult::EmptySlot:      return TEXT("EmptySlot");
	default:                               return TEXT("Unknown");
	}
}

const TCHAR* GetResultName(ESkillSlotResult Result)
{
	switch (Result)
	{
	case ESkillSlotResult::Ok:             return XWText::Ptr(TEXT("Enum.ESkillSlotResult.Ok"));
	case ESkillSlotResult::NoPerson:       return XWText::Ptr(TEXT("Enum.ESkillSlotResult.NoPerson"));
	case ESkillSlotResult::NoCivilization: return XWText::Ptr(TEXT("Enum.ESkillSlotResult.NoCivilization"));
	case ESkillSlotResult::BadSlot:        return XWText::Ptr(TEXT("Enum.ESkillSlotResult.BadSlot"));
	case ESkillSlotResult::SlotClosed:     return XWText::Ptr(TEXT("Enum.ESkillSlotResult.SlotClosed"));
	case ESkillSlotResult::NotMortal:      return XWText::Ptr(TEXT("Enum.ESkillSlotResult.NotMortal"));
	case ESkillSlotResult::UnknownSkill:   return XWText::Ptr(TEXT("Enum.ESkillSlotResult.UnknownSkill"));
	case ESkillSlotResult::GradeTooHigh:   return XWText::Ptr(TEXT("Enum.ESkillSlotResult.GradeTooHigh"));
	case ESkillSlotResult::NotUnlocked:    return XWText::Ptr(TEXT("Enum.ESkillSlotResult.NotUnlocked"));
	case ESkillSlotResult::WrongWeapon:    return XWText::Ptr(TEXT("Enum.ESkillSlotResult.WrongWeapon"));
	case ESkillSlotResult::EmptySlot:      return XWText::Ptr(TEXT("Enum.ESkillSlotResult.EmptySlot"));
	default:                               return XWText::Ptr(TEXT("Enum.ESkillSlotResult.Default"));
	}
}

ESkillSlotResult CanEquip(const FXWWorld& World, FPersonHandle PersonHandle, int32 Slot, FName Skill)
{
	const FPerson* Person = World.GetEntities().FindPerson(PersonHandle);
	if (!Person) { return ESkillSlotResult::NoPerson; }
	if (Slot < 0 || Slot >= FPerson::SkillSlotCount) { return ESkillSlotResult::BadSlot; }
	if (Slot != 0) { return ESkillSlotResult::SlotClosed; }
	if (Person->Rank != ESequenceRank::Mortal) { return ESkillSlotResult::NotMortal; }

	const FCivilization* Civ = World.GetEntities().FindCivilization(Person->Civilization);
	if (!Civ) { return ESkillSlotResult::NoCivilization; }

	const FNeutralSkillDef* Def = XWNeutralSkills::Find(Skill);
	if (!Def || !Def->IsConverted()) { return ESkillSlotResult::UnknownSkill; }
	if ((int32)Def->Grade > (int32)MortalMaxGrade(World.SkillSlotParams)) { return ESkillSlotResult::GradeTooHigh; }
	if (!XWSkillResearch::Knows(*Civ, Skill)) { return ESkillSlotResult::NotUnlocked; }

	// 兵种门槛（规格 08：兵种只看主手武器）
	if (!WeaponFits(World, PersonHandle, *Def)) { return ESkillSlotResult::WrongWeapon; }

	return ESkillSlotResult::Ok;
}

ESkillSlotResult Equip(FXWWorld& World, FPersonHandle PersonHandle, int32 Slot, FName Skill)
{
	const ESkillSlotResult Result = CanEquip(World, PersonHandle, Slot, Skill);
	if (Result == ESkillSlotResult::Ok)
	{
		World.GetEntities().FindPerson(PersonHandle)->SkillSlots[Slot] = Skill;
	}
	return Result;
}

ESkillSlotResult CanUnequip(const FXWWorld& World, FPersonHandle PersonHandle, int32 Slot)
{
	const FPerson* Person = World.GetEntities().FindPerson(PersonHandle);
	if (!Person) { return ESkillSlotResult::NoPerson; }
	if (Slot < 0 || Slot >= FPerson::SkillSlotCount) { return ESkillSlotResult::BadSlot; }
	if (Person->SkillSlots[Slot].IsNone()) { return ESkillSlotResult::EmptySlot; }
	// 非凡者槽 1 的神赐术式：晋升时选定，不能卸（卸了也装不回去；用户 2026-10-04 定）
	if (Slot == 0 && Person->Rank != ESequenceRank::Mortal && !XWSignatureSkills::GetGodSkillPathway(Person->SkillSlots[Slot]).IsNone()) { return ESkillSlotResult::NotMortal; }
	return ESkillSlotResult::Ok;
}

bool Unequip(FXWWorld& World, FPersonHandle PersonHandle, int32 Slot)
{
	if (CanUnequip(World, PersonHandle, Slot) != ESkillSlotResult::Ok) { return false; }
	World.GetEntities().FindPerson(PersonHandle)->SkillSlots[Slot] = NAME_None;
	return true;
}

int32 ValidatePerson(FXWWorld& World, FPersonHandle Handle)
{
	int32 Removed = 0;
	for (int32 Slot = 0; Slot < FPerson::SkillSlotCount; ++Slot)
	{
		FPerson* Person = World.GetEntities().FindPerson(Handle);
		if (!Person || Person->IsMonster()) { return Removed; }   // 怪物的战法按物种表装，不查门槛（d4-a）
		const FName Skill = Person->SkillSlots[Slot];
		if (Skill.IsNone()) { continue; }
		// 非凡者槽 1 的神赐术式：晋升时选定，不卸（兵种不符只是不发动）
		if (Slot == 0 && Person->Rank != ESequenceRank::Mortal && !XWSignatureSkills::GetGodSkillPathway(Skill).IsNone()) { continue; }

		const ESkillSlotResult Result = CanEquip(World, Handle, Slot, Skill);
		if (Result == ESkillSlotResult::Ok) { continue; }
		if (World.bDebugKeepSkillSlots && Result == ESkillSlotResult::SlotClosed) { continue; }   // 场景写死的槽：关着的槽也不卸（测试用，c5c）

		Person->SkillSlots[Slot] = NAME_None;
		++Removed;
		const FNeutralSkillDef* Def = XWNeutralSkills::Find(Skill);
		UE_LOG(LogTemp, Log, TEXT("[XW] %s slot %d skill %s removed: %s"),
			*Person->Name, Slot + 1, Def ? *Def->Name : *Skill.ToString(), GetResultId(Result));
	}
	return Removed;
}

bool WeaponFits(const FXWWorld& World, FPersonHandle PersonHandle, const FNeutralSkillDef& Skill)
{
	if (Skill.Weapons.Contains(ESkillWeapon::Any)) { return true; }
	const FEquipmentDef* Main = XWEquip::GetWorn(World, PersonHandle, EEquipSlot::MainHand);
	return Main && Skill.Weapons.Contains(Main->Weapon);
}

float GetProjection(const FXWWorld& World, FPersonHandle PersonHandle, FName Skill)
{
	const FPerson* Person = World.GetEntities().FindPerson(PersonHandle);
	if (!Person || XWSignatureSkills::GetGodSkillPathway(Skill).IsNone()) { return 1.0f; }
	const int32 Index = (int32)Person->Rank - (int32)ESequenceRank::LowExtraordinary;
	const int32 Count = UE_ARRAY_COUNT(World.SkillSlotParams.GodSkillProjection);
	return World.SkillSlotParams.GodSkillProjection[FMath::Clamp(Index, 0, Count - 1)];
}

void RefreshWeaponFlags(FXWWorld& World, FPersonHandle Handle)
{
	FPerson* Person = World.GetEntities().FindPerson(Handle);
	if (!Person) { return; }
	uint8 Mask = 0;
	for (int32 I = 0; I < FPerson::SkillSlotCount && I < 8; ++I)
	{
		const FName Skill = Person->SkillSlots[I];
		if (Skill.IsNone() || XWSignatureSkills::GetGodSkillPathway(Skill).IsNone() || World.bDebugIgnoreSkillWeapon) { continue; }
		const FNeutralSkillDef* Def = XWSignatureSkills::FindGodSkill(Skill);
		if (Def && !WeaponFits(World, Handle, *Def)) { Mask |= (uint8)(1 << I); }
	}
	Person->SkillWeaponOff = Mask;
}

int32 TickValidate(FXWWorld& World)
{
	{
		// 每回合刷一次兵种不符（c5c）：场景里槽是写死的，这一步照样跑
		TArray<FPersonHandle> All;
		World.GetEntities().ForEachPerson([&All](FPersonHandle H, const FPerson& P) { if (!P.SkillSlots[0].IsNone()) { All.Add(H); } });
		for (FPersonHandle H : All) { RefreshWeaponFlags(World, H); }
	}
	if (World.bDebugKeepSkillSlots) { return 0; }   // 场景测试写死的槽不卸（游戏里永远是 false）

	TArray<FPersonHandle> Handles;
	World.GetEntities().ForEachPerson([&Handles](FPersonHandle Handle, const FPerson& Person)
	{
		for (const FName& Slot : Person.SkillSlots)
		{
			if (!Slot.IsNone()) { Handles.Add(Handle); break; }
		}
	});

	int32 Removed = 0;
	for (FPersonHandle Handle : Handles)   // ⚠️ 注册表序 —— 确定性
	{
		Removed += ValidatePerson(World, Handle);
	}
	return Removed;
}

} // namespace XWSkillSlots

// 听装备变了（解耦 J7）：装备不回头调术式
namespace
{
	void OnEquipChangedForSkillSlots(FXWWorld& World, FPersonHandle Person, XWEquip::EEquipChange Change)
	{
		switch (Change)
		{
		case XWEquip::EEquipChange::Recomputed:      XWSkillSlots::RefreshWeaponFlags(World, Person); break;
		case XWEquip::EEquipChange::MainHandChanged: XWSkillSlots::ValidatePerson(World, Person); break;
		}
	}

	FXWEquipListenerRegistrar GSkillSlotsEquipListener(&OnEquipChangedForSkillSlots);
}
