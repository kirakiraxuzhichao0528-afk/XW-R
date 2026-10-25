// Copyright Epic Games, Inc. All Rights Reserved.

#include "World/Equipping.h"
#include "World/WorldEvents.h"
#include "World/Monsters.h"

#include "Entity/CityRegistry.h"
#include "Entity/CivilizationTypes.h"
#include "Entity/EntityRegistry.h"
#include "Entity/PersonTypes.h"
#include "World/Items.h"
#include "World/XWWorld.h"
#include "Core/XWText.h"

namespace XWEquip
{

namespace
{
	/** 在本文明的城里，或站在本文明某座城周围一格（ER-6-11d d3-0：市中心不能站了） */
	bool IsInOwnCity(const FXWWorld& World, FPersonHandle Handle, const FPerson& Person)
	{
		if (!Person.Civilization.IsSet()) { return false; }
		const FCity* Home = World.GetCities().Find(World.GetCities().GetCityOf(Handle));
		if (Home && Home->Civilization == Person.Civilization) { return true; }
		if (Person.IsOnMap())
		{
			TArray<FCityHandle> Own;
			World.GetCities().GetCitiesOf(Person.Civilization, Own);
			for (FCityHandle H : Own)
			{
				const FCity* C = World.GetCities().Find(H);
				if (C && World.GetGrid().GetDistance(C->CenterTile, Person.TileIndex) <= 1) { return true; }
			}
		}
		return false;
	}

	/** 脱下某槽放回原处：自己的回身上，国库的回首都库（不查在不在城里，内部用；补完 C3b-0） */
	void TakeOff(FXWWorld& World, FPersonHandle Handle, EEquipSlot Slot)
	{
		FPerson* Person = World.GetEntities().FindPerson(Handle);
		if (!Person) { return; }
		FItemHandle& Worn = Person->EquipSlots[(int32)Slot];
		if (!Worn.IsSet()) { return; }
		const FCityHandle Vault = World.GetCities().GetCapitalOf(Person->Civilization);
		const FItemHandle Item = Worn;
		Worn = FItemHandle();
		const FItemInstance* It = World.Items.Find(Item);
		if (It && It->Owner == Handle && XWItems::MoveTo(World, Item, FItemLocation::HeldBy(Handle))) { return; }   // 自己的回身上
		if (!Vault.IsSet() || !XWItems::MoveTo(World, Item, FItemLocation::InCity(Vault)))
		{
			// 没有首都（文明没城了）：掉在脚下 / 城心，照死亡同一条路
			const int32 Tile = Person->IsOnMap() ? Person->TileIndex : INDEX_NONE;
			if (Tile == INDEX_NONE || !XWItems::MoveTo(World, Item, FItemLocation::OnTile(Tile))) { XWItems::Destroy(World, Item); }
		}
	}
}

const TCHAR* GetResultName(EEquipResult Result)
{
	switch (Result)
	{
	case EEquipResult::Ok:              return XWText::Ptr(TEXT("Enum.EEquipResult.Ok"));
	case EEquipResult::NoPerson:        return XWText::Ptr(TEXT("Enum.EEquipResult.NoPerson"));
	case EEquipResult::NoCivilization:  return XWText::Ptr(TEXT("Enum.EEquipResult.NoCivilization"));
	case EEquipResult::NotInOwnCity:    return XWText::Ptr(TEXT("Enum.EEquipResult.NotInOwnCity"));
	case EEquipResult::NoItem:          return XWText::Ptr(TEXT("Enum.EEquipResult.NoItem"));
	case EEquipResult::NotEquipment:    return XWText::Ptr(TEXT("Enum.EEquipResult.NotEquipment"));
	case EEquipResult::NotInVault:      return XWText::Ptr(TEXT("Enum.EEquipResult.NotInVault"));
	default:                            return XWText::Ptr(TEXT("Enum.EEquipResult.Default"));
	}
}

const FEquipmentDef* GetWorn(const FXWWorld& World, FPersonHandle Handle, EEquipSlot Slot)
{
	const FPerson* Person = World.GetEntities().FindPerson(Handle);
	if (!Person) { return nullptr; }
	const FItemInstance* It = World.Items.Find(Person->EquipSlots[(int32)Slot]);
	return It ? XWEquipment::Find(It->DefId) : nullptr;
}

namespace { XWEquip::FNaturalRange& NaturalRange() { static XWEquip::FNaturalRange Lookup = nullptr; return Lookup; } }

void SetNaturalRange(FNaturalRange Lookup) { NaturalRange() = Lookup; }

int32 GetWeaponRange(const FXWWorld& World, FPersonHandle Person)
{
	if (const int32 Natural = NaturalRange() ? NaturalRange()(World, Person) : 0; Natural > 0) { return Natural; }   // 怪物用天生武器（d4-a；怪物登记，2026-10-26 拆环）
	const FEquipmentDef* Weapon = GetWorn(World, Person, EEquipSlot::Weapon);
	return Weapon ? Weapon->Range : 1;
}

EEquipResult CanEquip(const FXWWorld& World, FPersonHandle Handle, FItemHandle ItemHandle)
{
	const FPerson* Person = World.GetEntities().FindPerson(Handle);
	if (!Person) { return EEquipResult::NoPerson; }

	const FItemInstance* It = World.Items.Find(ItemHandle);
	if (!It) { return EEquipResult::NoItem; }
	const FEquipmentDef* Def = XWEquipment::Find(It->DefId);
	if (!Def) { return EEquipResult::NotEquipment; }
	const bool bOwn = It->Where.Place == EItemPlace::Held && It->Where.Person == Handle;   // 自己身上带的：在哪都能穿（补完 C3b-0）
	if (!bOwn)
	{
		if (!Person->Civilization.IsSet()) { return EEquipResult::NoCivilization; }
		if (!IsInOwnCity(World, Handle, *Person)) { return EEquipResult::NotInOwnCity; }
		const FCityHandle Vault = World.GetCities().GetCapitalOf(Person->Civilization);
		if (It->Where.Place != EItemPlace::City || It->Where.City != Vault) { return EEquipResult::NotInVault; }
	}

	if ((int32)Def->Slot >= (int32)EEquipSlot::Num) { return EEquipResult::NotEquipment; }
	return EEquipResult::Ok;   // 任何武器都能穿任何防具（第 4 步 4c）
}

EEquipResult Equip(FXWWorld& World, FPersonHandle Handle, FItemHandle ItemHandle)
{
	const EEquipResult Result = CanEquip(World, Handle, ItemHandle);
	if (Result != EEquipResult::Ok) { return Result; }

	const FEquipmentDef* Def = XWEquipment::Find(World.Items.Find(ItemHandle)->DefId);
	TakeOff(World, Handle, Def->Slot);   // 同槽旧的回首都库

	FPerson* Person = World.GetEntities().FindPerson(Handle);
	XWItems::MoveTo(World, ItemHandle, FItemLocation::EquippedBy(Handle));
	Person->EquipSlots[(int32)Def->Slot] = ItemHandle;

	// 换了主手：配不上的防具脱回去
	RecomputeBonus(World, Handle);
	return EEquipResult::Ok;
}

EEquipResult CanUnequip(const FXWWorld& World, FPersonHandle Handle, EEquipSlot Slot)
{
	const FPerson* Person = World.GetEntities().FindPerson(Handle);
	if (!Person) { return EEquipResult::NoPerson; }
	if ((int32)Slot < 0 || (int32)Slot >= (int32)EEquipSlot::Num || !Person->EquipSlots[(int32)Slot].IsSet()) { return EEquipResult::NoItem; }
	const FItemInstance* Worn = World.Items.Find(Person->EquipSlots[(int32)Slot]);
	if ((!Worn || Worn->Owner != Handle) && !IsInOwnCity(World, Handle, *Person)) { return EEquipResult::NotInOwnCity; }   // 自己的在哪都能脱（回身上）
	return EEquipResult::Ok;
}

EEquipResult Unequip(FXWWorld& World, FPersonHandle Handle, EEquipSlot Slot)
{
	if (const EEquipResult Check = CanUnequip(World, Handle, Slot); Check != EEquipResult::Ok) { return Check; }
	TakeOff(World, Handle, Slot);
	RecomputeBonus(World, Handle);
	return EEquipResult::Ok;
}

void RecomputeBonus(FXWWorld& World, FPersonHandle Handle)
{
	FPerson* Person = World.GetEntities().FindPerson(Handle);
	if (!Person) { return; }
	for (float& V : Person->EquipBonus) { V = 0.0f; }
	Person->GearAffixes.Reset();
	for (FItemHandle H : Person->EquipSlots)
	{
		if (const FItemInstance* It = World.Items.Find(H))
		{
			for (int32 A = 0; A < (int32)EAttribute::Num; ++A) { Person->EquipBonus[A] += It->EquipmentBonus[A]; }
			Person->GearAffixes.Append(It->Affixes);   // 词条（6g-2）
		}
	}
}

int32 TickPickup(FXWWorld& World)
{
	// 先收「地上有东西的格」
	TMap<int32, TArray<FItemHandle>> Loose;
	World.Items.ForEach([&World, &Loose](FItemHandle H, const FItemInstance& It)
	{
		if (It.Where.Place != EItemPlace::Tile) { return; }
		const FItemDef* Def = XWItems::FindDef(It.DefId);
		if (Def && Def->Category == XWItems::GetTraitCategory()) { return; }   // 特质有自己的「容纳」规则
		Loose.FindOrAdd(It.Where.Tile).Add(H);
	});
	if (Loose.Num() == 0) { return 0; }

	int32 Picked = 0;
	TArray<FPersonHandle> People;
	World.GetEntities().GetAllPeople(People);   // ⚠️ 注册表序 —— 确定性：同一格先到先得
	for (FPersonHandle Handle : People)
	{
		const FPerson* Person = World.GetEntities().FindPerson(Handle);
		if (!Person || !Person->IsOnMap() || !Person->Civilization.IsSet()) { continue; }
		TArray<FItemHandle>* Here = Loose.Find(Person->TileIndex);
		if (!Here || Here->Num() == 0) { continue; }

		// 传回他文明离这一格最近的城（同距离按注册表序）
		TArray<FCityHandle> Cities;
		World.GetCities().GetCitiesOf(Person->Civilization, Cities);
		FCityHandle Nearest; int32 Best = MAX_int32;
		for (FCityHandle C : Cities)
		{
			const FCity* City = World.GetCities().Find(C);
			const int32 D = City ? World.GetGrid().GetDistance(City->CenterTile, Person->TileIndex) : MAX_int32;
			if (D < Best) { Best = D; Nearest = C; }
		}
		if (!Nearest.IsSet()) { continue; }

		for (FItemHandle H : *Here)
		{
			if (XWItems::MoveTo(World, H, FItemLocation::InCity(Nearest)))
			{
				++Picked;
				UE_LOG(LogTemp, Log, TEXT("[XW] %s picked up %s, sent back to %s"), *Person->Name,
					*XWItems::Describe(World, H), *World.GetCities().Find(Nearest)->Name);
				FWorldEvent E;
				E.Kind = EWorldEventKind::PickedUp;
				E.Person = Handle;
				E.City = Nearest;
				E.Tile = Person->TileIndex;
				E.OtherName = XWItems::Describe(World, H);
				XWEvents::Note(World, MoveTemp(E));
				Person = World.GetEntities().FindPerson(Handle);
			}
		}
		Here->Reset();
	}
	return Picked;
}

} // namespace XWEquip
