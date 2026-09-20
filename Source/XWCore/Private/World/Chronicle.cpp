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

FString Describe(const FChronicleEntry& Entry)
{
	// ⚠️⚠️ 这里是**显示层** —— ⭐ 存的是参数，句子只在这儿出现。
	//    🔗 M10 会有另一个拼法：⭐⭐ 让那位神用它自己的语气讲同一件事。
	//
	// ⭐ 用的全是 `SubjectName` / `OtherName` 这些**当场快照**下来的名字 ——
	//    ⚠️ 句柄早就可能指向空了（神陨落、文明解散、人死掉）。
	switch (Entry.Kind)
	{
	case EChronicleKind::CityFounded:
		return FString::Printf(TEXT("⭐ 「%s」建起了「%s」。"),
			*Entry.SubjectName, *Entry.OtherName);

	case EChronicleKind::CityCaptured:
		return FString::Printf(
			TEXT("⭐⭐ 「%s」被「%s」攻下了 —— 城里的 %d 个人跟着换了主人。"),
			*Entry.SubjectName, *Entry.OtherName, Entry.Count);

	case EChronicleKind::CivilizationBorn:
		return FString::Printf(TEXT("⭐ 一批人信奉了 %s —— 「%s」由此诞生，收编 %d 人。"),
			*Entry.OtherName, *Entry.SubjectName, Entry.Count);

	case EChronicleKind::CivilizationFell:
		return FString::Printf(TEXT("⚠️ 「%s」的人死完了 —— 它的神开始在天空游荡。"),
			*Entry.SubjectName);

	case EChronicleKind::GodAscended:
		return FString::Printf(
			TEXT("⭐⭐ %s 追平了自己的理性 —— 它成了**古神**，从此听得懂人话。"),
			*Entry.SubjectName);

	case EChronicleKind::GodFell:
		return Entry.OtherName.IsEmpty()
			? FString::Printf(TEXT("⭐⭐⭐ %s **陨落了**，散出 %.0f 神性。"),
				*Entry.SubjectName, Entry.Amount)
			: FString::Printf(
				TEXT("⭐⭐⭐ %s **陨落了** —— 弑神者：%s，散出 %.0f 神性。"),
				*Entry.SubjectName, *Entry.OtherName, Entry.Amount);

	case EChronicleKind::BarrierLifted:
		return FString::Printf(TEXT("⭐⭐ 犹格撤去了屏障（%s）—— 堵不如疏。"),
			*Entry.SubjectName);

	case EChronicleKind::AngelKingRose:
		return FString::Printf(
			TEXT("⭐⭐ 「%s」的 %s 容纳了一份特质，成为**天使之王**。"),
			*Entry.OtherName, *Entry.SubjectName);

	case EChronicleKind::AngelKingAscended:
		return FString::Printf(
			TEXT("⭐⭐⭐ 天使之王「%s」**登临神位** —— 汲取神性 %.0f。"),
			*Entry.SubjectName, Entry.Amount);

	case EChronicleKind::MassRogue:
		// ⭐⭐ M8.5-6：⚠️ `Amount` = 上一次的峰值，⭐ **首发是 0** ——
		//    ⚠️⚠️ 两句话必须分开：⭐ 不然读的人分不出
		//       「又疯了一批」和「一直在疯」。
		return (Entry.Amount <= 0.0f)
			? FString::Printf(TEXT("⚠️⚠️ 「%s」同时疯了 %d 个人。"),
				*Entry.SubjectName, Entry.Count)
			: FString::Printf(
				TEXT("⚠️⚠️ 「%s」更乱了 —— 同时失控的人从 %.0f 涨到 %d。"),
				*Entry.SubjectName, Entry.Amount, Entry.Count);

	case EChronicleKind::StrategyChanged:
		// ⭐ SubjectName = 文明；⚠️ OtherName = 「旧战略 → 新战略：原因」
		//    ⭐⭐ 战略层自己最清楚那句话怎么说，⚠️ 编年史不重新发明一遍
		return FString::Printf(TEXT("⭐ 「%s」改了主意 —— %s"),
			*Entry.SubjectName, *Entry.OtherName);

	default:
		return TEXT("？");
	}
}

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
