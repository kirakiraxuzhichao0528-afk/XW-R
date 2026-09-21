// Copyright Epic Games, Inc. All Rights Reserved.

#include "World/Chronicle.h"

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
	case EChronicleKind::AngelKingRose:     return TEXT("天使之王");
	case EChronicleKind::AngelKingAscended: return TEXT("登临神位");
	case EChronicleKind::MassRogue:         return TEXT("大规模失控");
	case EChronicleKind::StrategyChanged:   return TEXT("改主意");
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

	World.GetChronicle().Record(MoveTemp(Entry));
}

bool ShouldNoteMassRogue(
	TMap<FCityHandle, int32>& Peaks,
	FCityHandle City,
	int32 Count,
	int32 Threshold,
	int32& OutPrevPeak)
{
	OutPrevPeak = 0;

	if (!City.IsSet()) { return false; }

	// --- ⭐ 低于阈值 → 这一轮结束了 ---
	//
	//   ⚠️⚠️ 这一句**必须无条件执行** —— ⭐ 不能写成「有峰值才清」之外的形状：
	//      ⭐⭐ 「一轮结束」是这条规则里唯一让下次暴发能重新记的出口。
	if (Count < Threshold)
	{
		Peaks.Remove(City);
		return false;
	}

	int32* Peak = Peaks.Find(City);

	// --- ⭐⭐ 新一轮暴发 ---
	if (!Peak)
	{
		Peaks.Add(City, Count);
		return true;   // ⚠️ OutPrevPeak 留 0 —— ⭐ 文案据此走「首发」那句
	}

	// --- ⚠️ 没创新高就不记 ---
	//
	//   ⭐ 比的是**本轮峰值**：⚠️ `5 → 3 → 4` 里的 4 不算更严重。
	if (Count <= *Peak) { return false; }

	// --- ⭐⭐ 恶化 ---
	OutPrevPeak = *Peak;
	*Peak = Count;
	return true;
}

} // namespace XWChronicle
