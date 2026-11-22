// Copyright Epic Games, Inc. All Rights Reserved.

#include "World/SkillSlots.h"
#include "World/SignatureSkills.h"

#include "Core/XWData.h"
#include "Core/XWParams.h"
#include "Entity/CivilizationTypes.h"
#include "Entity/EntityRegistry.h"
#include "Entity/PersonTypes.h"
#include "World/NeutralSkillPool.h"
#include "World/SkillResearch.h"
#include "World/XWWorld.h"
#include "Core/XWText.h"
#include "Core/XWLog.h"

namespace XWSkillSlots
{

namespace
{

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
	case ESkillSlotResult::NotUnlocked:    return TEXT("NotUnlocked");
	case ESkillSlotResult::EmptySlot:      return TEXT("EmptySlot");
	case ESkillSlotResult::DomainNeedsBishop: return TEXT("DomainNeedsBishop");
	case ESkillSlotResult::Sealed:         return TEXT("Sealed");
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
	case ESkillSlotResult::NotUnlocked:    return XWText::Ptr(TEXT("Enum.ESkillSlotResult.NotUnlocked"));
	case ESkillSlotResult::EmptySlot:      return XWText::Ptr(TEXT("Enum.ESkillSlotResult.EmptySlot"));
	case ESkillSlotResult::DomainNeedsBishop: return XWText::Ptr(TEXT("Enum.ESkillSlotResult.DomainNeedsBishop"));
	case ESkillSlotResult::Sealed:         return XWText::Ptr(TEXT("Enum.ESkillSlotResult.Sealed"));
	default:                               return XWText::Ptr(TEXT("Enum.ESkillSlotResult.Default"));
	}
}

ESkillSlotResult CanEquip(const FXWWorld& World, FPersonHandle PersonHandle, int32 Slot, FName Skill)
{
	const FPerson* Person = World.GetEntities().FindPerson(PersonHandle);
	if (!Person) { return ESkillSlotResult::NoPerson; }
	if (Slot < 0 || Slot >= FPerson::SkillSlotCount) { return ESkillSlotResult::BadSlot; }
	if (Person->bSkillsSealed) { return ESkillSlotResult::Sealed; }   // 主角的禁制（2.0 落地 B1-4）：解封前一条都装不上
	if (Slot >= GetSequenceConstructSlots(Person->Rank)) { return ESkillSlotResult::SlotClosed; }   // 凡人没有槽；信徒 1 · 司祭 2（重做落地 3c，序列表）
	if (!XWSignatureSkills::GetGodSkillPathway(Person->SkillSlots[Slot]).IsNone()) { return ESkillSlotResult::NotMortal; }   // 这一格是神赐术式，不能换

	const FCivilization* Civ = World.GetEntities().FindCivilization(Person->Civilization);
	if (!Civ) { return ESkillSlotResult::NoCivilization; }

	const FNeutralSkillDef* Def = XWNeutralSkills::Find(Skill);
	if (!Def || !Def->IsConverted()) { return ESkillSlotResult::UnknownSkill; }
	if (Def->Kind == ESkillKind::Domain && Person->Rank < ESequenceRank::Bishop) { return ESkillSlotResult::DomainNeedsBishop; }   // 构筑领域（第 4 步 4f-3）；掉回司祭时每回合的槽位校验把它卸下
	if (!XWSkillResearch::Knows(*Civ, Skill)) { return ESkillSlotResult::NotUnlocked; }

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
	// 神赐术式：选定了就不能卸（卸了也装不回去；用户 2026-10-04 定）
	if (!XWSignatureSkills::GetGodSkillPathway(Person->SkillSlots[Slot]).IsNone()) { return ESkillSlotResult::NotMortal; }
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
		// 神赐术式不经装卸，不卸（兵种不符只是不发动；3c-2 定在主教的神赐槽）
		if (!XWSignatureSkills::GetGodSkillPathway(Skill).IsNone()) { continue; }

		const ESkillSlotResult Result = CanEquip(World, Handle, Slot, Skill);
		if (Result == ESkillSlotResult::Ok) { continue; }
		if (World.bDebugKeepSkillSlots && Result == ESkillSlotResult::SlotClosed) { continue; }   // 场景写死的槽：关着的槽也不卸（测试用，c5c）

		Person->SkillSlots[Slot] = NAME_None;
		++Removed;
		const FNeutralSkillDef* Def = XWNeutralSkills::Find(Skill);
		UE_LOG(LogXWCore, Log, TEXT("[XW.SkillSlots] %s slot %d skill %s removed: %s"),
			*Person->Name, Slot + 1, Def ? *Def->Name : *Skill.ToString(), GetResultId(Result));
	}
	return Removed;
}

int32 TickValidate(FXWWorld& World)
{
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

