// Copyright Epic Games, Inc. All Rights Reserved.

#include "World/Chronicle.h"
#include "World/WorldEvents.h"

#include "Entity/CityRegistry.h"
#include "Entity/CivilizationTypes.h"
#include "Entity/EntityRegistry.h"
#include "Entity/GodRegistry.h"
#include "Entity/PersonTypes.h"
#include "World/XWWorld.h"

const TCHAR* GetChronicleKindName(EChronicleKind Kind)
{
	switch (Kind)
	{
	case EChronicleKind::CityFounded:       return TEXT("建城");
	case EChronicleKind::CityCaptured:      return TEXT("城易主");
	case EChronicleKind::CivilizationBorn:  return TEXT("文明诞生");
	case EChronicleKind::CivilizationFell:  return TEXT("文明覆灭");
	case EChronicleKind::GodAscended:       return TEXT("晋升古神");
	case EChronicleKind::GodFell:           return TEXT("神死");
	case EChronicleKind::BarrierLifted:     return TEXT("屏障撤去");
	case EChronicleKind::QuasiGodRose:     return TEXT("准神");
	case EChronicleKind::QuasiGodAscended: return TEXT("登临神位");
	case EChronicleKind::StrategyChanged:   return TEXT("改主意");
	case EChronicleKind::WarDeclared:       return TEXT("宣战");
	case EChronicleKind::PeaceMade:         return TEXT("议和");
	default:                                return TEXT("?");
	}
}

int32 FChronicle::CountOf(EChronicleKind Kind) const
{
	int32 Count = 0;
	for (const FChronicleEntry& Entry : Entries)
	{
		Count += (Entry.Kind == Kind) ? 1 : 0;
	}
	return Count;
}

namespace XWChronicle
{

void Note(FXWWorld& World, FChronicleEntry&& Entry)
{
	Entry.Turn = World.GetCurrentTurn();

	// --- ⚠️⚠️ **名字当场快照** ---
	//
	//   ⭐ 调用方可以只给句柄，⚠️ 由这里补名字 ——
	//      ⭐⭐ 因为过了这一刻，那个实体就可能不存在了。
	if (Entry.SubjectName.IsEmpty())
	{
		if (Entry.God.IsSet())
		{
			if (const FGod* God = World.GetGods().Find(Entry.God))
			{
				Entry.SubjectName = God->Name;
			}
		}
		else if (Entry.City.IsSet())
		{
			if (const FCity* City = World.GetCities().Find(Entry.City))
			{
				Entry.SubjectName = City->Name;
			}
		}
		else if (Entry.Person.IsSet())
		{
			if (const FPerson* Person = World.GetEntities().FindPerson(Entry.Person))
			{
				Entry.SubjectName = Person->Name;
			}
		}
		else if (Entry.Civ.IsSet())
		{
			if (const FCivilization* Civ = World.GetEntities().FindCivilization(Entry.Civ))
			{
				Entry.SubjectName = Civ->Name;
			}
		}
	}

	if (Entry.OtherName.IsEmpty() && Entry.OtherCiv.IsSet())
	{
		if (const FCivilization* Other =
			World.GetEntities().FindCivilization(Entry.OtherCiv))
		{
			Entry.OtherName = Other->Name;
		}
	}

	{
		FWorldEvent E;   // 最近发生的事（AI b5）：大事转一份
		E.Kind = EWorldEventKind::Chronicle;
		E.ChronicleKind = (uint8)Entry.Kind;
		E.Civ = Entry.Civ;
		E.OtherCiv = Entry.OtherCiv;
		E.Person = Entry.Person;
		E.City = Entry.City;
		E.God = Entry.God;
		E.SubjectName = Entry.SubjectName;
		E.OtherName = Entry.OtherName;
		E.Amount = Entry.Amount;
		E.Count = Entry.Count;
		XWEvents::Note(World, MoveTemp(E));
	}
	World.GetChronicle().Record(MoveTemp(Entry));
}


} // namespace XWChronicle
