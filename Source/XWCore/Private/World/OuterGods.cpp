// Copyright Epic Games, Inc. All Rights Reserved.

#include "World/OuterGods.h"
#include "Core/XWParams.h"
#include "World/ReasonPool.h"
#include "World/Era.h"
#include "World/Serenity.h"
#include "World/Stances.h"
#include "World/WorldMap.h"
#include "World/CombatStats.h"

#include "World/CivilizationBirth.h"
#include "World/Chronicle.h"
#include "Entity/CityRegistry.h"
#include "Entity/EntityRegistry.h"
#include "Entity/GodRegistry.h"
#include "Entity/PersonTypes.h"
// ⚠️ `Movement/MapOccupancy.h` 与 `Movement/MovementRules.h` 已移除
//    （2026-09-19）：只有找谈崩落脚点那段用得到，⭐ 而那段随化身删了。
#include "World/Pantheon.h"
#include "World/XWWorld.h"
#include "Core/XWText.h"

const TCHAR* GetBarrierLiftReasonId(EBarrierLiftReason Reason)
{
	switch (Reason)
	{
	case EBarrierLiftReason::None:          return TEXT("None");
	case EBarrierLiftReason::Time:          return TEXT("Time");
	case EBarrierLiftReason::YogMadness:    return TEXT("YogMadness");
	default:                                return TEXT("Unknown");
	}
}

const TCHAR* GetBarrierLiftReasonName(EBarrierLiftReason Reason)
{
	switch (Reason)
	{
	case EBarrierLiftReason::None:          return XWText::Ptr(TEXT("Enum.EBarrierLiftReason.None"));
	case EBarrierLiftReason::Time:          return XWText::Ptr(TEXT("Enum.EBarrierLiftReason.Time"));
	case EBarrierLiftReason::YogMadness:    return XWText::Ptr(TEXT("Enum.EBarrierLiftReason.YogMadness"));
	default:                                return XWText::Ptr(TEXT("Enum.EBarrierLiftReason.Default"));
	}
}

namespace XWOuterGods
{

bool Arrive(FGodHandle GodHandle, FXWWorld& World)
{
	FGod* God = World.GetGods().Find(GodHandle);
	if (!God || God->Presence != EGodPresence::Beyond) { return false; }

	// 屏障立着、撤了都只挂到天上（用户定：神不落地）；交涉 2026-11-07 删（D1-3，世界构造第十三节）
	God->Presence = EGodPresence::Star;
	return true;
}



// ---------------------------------------------------------------------------
// ⭐⭐ 犹格的屏障（M6.6-R）
// ---------------------------------------------------------------------------

bool IsBarrierUp(const FXWWorld& World)
{
	return World.YogBarrier.bActive;
}

void LiftBarriers(FXWWorld& World, EBarrierLiftReason Reason, bool bBoth)
{
	FYogBarrier& Barrier = World.YogBarrier;
	const bool bInnerNow = Barrier.bActive;
	const bool bOuterNow = bBoth && !Barrier.bOuterLifted;
	if (!bInnerNow && !bOuterNow) { return; }
	const int32 Turn = World.GetTurnManager().GetCurrentTurn();
	if (bInnerNow)
	{
		Barrier.bActive = false;
		Barrier.bLifted = true;
		Barrier.LiftedTurn = Turn;
		Barrier.bOuterOpen = true;   // 内层撤去的那一刻外层开一道口
	}
	if (bOuterNow) { Barrier.bOuterLifted = true; }
	// 措辞是撤去，不是破碎：犹格的主动决策（失智那一次除外，日志照样写撤去）
	UE_LOG(LogTemp, Log, TEXT("[XW] Turn %d: Yog lifted the %s barrier (%s)."), Turn, bOuterNow ? TEXT("inner and outer") : TEXT("inner"), GetBarrierLiftReasonId(Reason));
	FChronicleEntry Entry;
	Entry.Kind = EChronicleKind::BarrierLifted;
	Entry.SubjectName = GetBarrierLiftReasonName(Reason);
	Entry.Count = bOuterNow ? 2 : 1;   // 撤了几层
	XWChronicle::Note(World, MoveTemp(Entry));
}

bool TickBarrier(FXWWorld& World)
{
	// 两层屏障（2.0 落地 B0-6）：到第 InnerBarrierLiftYear 年（一回合一年）内层撤去、外层开一道口；原「首位准神诞生就撤」删了（主角开局就是准神）
	if (!World.YogBarrier.bActive) { return false; }
	if (World.GetTurnManager().GetCurrentTurn() < XWParams::Get<FReasonPoolParams>().InnerBarrierLiftYear) { return false; }
	LiftBarriers(World, EBarrierLiftReason::Time, false);
	return true;
}

int32 CountAwakeOnEarth(const FXWWorld& World)
{
	TArray<FGodHandle> Gods;
	World.GetGods().GetAllGods(Gods);
	int32 N = 0;
	for (FGodHandle H : Gods)
	{
		const FGod* God = World.GetGods().Find(H);
		if (God && !God->bIsPlayerGod && God->Presence == EGodPresence::Earth && God->State == EGodState::Outer) { ++N; }
	}
	return N;
}

void TickEndings(FXWWorld& World)
{
	if (World.bGameOver) { return; }
	const FReasonPoolParams& P = XWParams::Get<FReasonPoolParams>();
	auto End = [&World](FName Cause, EChronicleKind Kind, const FString& Who)
	{
		World.bGameOver = true;
		World.EndingCause = Cause;
		World.EndingWho = Who;
		World.EndingSlayer.Reset();
		FChronicleEntry Entry;
		Entry.Kind = Kind;
		Entry.SubjectName = Who;
		XWChronicle::Note(World, MoveTemp(Entry));
		UE_LOG(LogTemp, Display, TEXT("[XW] World's end: %s; game over"), *Cause.ToString());
	};
	// B0-5 犹格失智：理性（就是池子余额，`SyncPlayerGodReason` 刚同步过）低于理智线；不显示犹格理性的数（用户定）
	TArray<FGodHandle> Gods;
	World.GetGods().GetAllGods(Gods);
	for (FGodHandle H : Gods)
	{
		const FGod* God = World.GetGods().Find(H);
		if (!God || !God->bIsPlayerGod || God->IsLucid(P.SanityLine)) { continue; }
		LiftBarriers(World, EBarrierLiftReason::YogMadness, true);
		End(TEXT("YogMadness"), EChronicleKind::YogMadness, God->Name);
		return;
	}
	// B0-7 阿撒托斯苏醒：同时活在地上的外神到 WakeCount 位（消灭的、古神不算）
	if (P.WakeCount > 0 && CountAwakeOnEarth(World) >= P.WakeCount)
	{
		End(TEXT("AzathothWakes"), EChronicleKind::AzathothWakes, FString());
	}
}
int32 TickApproach(FXWWorld& World)
{
	const FOuterGodParams& Params = World.OuterGodParams;

	const float Speed = Params.BaseApproachPerTurn;   // 响动推速 2026-11-07 删（D1-1）

	// ⚠️ 先收集句柄再处理 —— ⭐ `Arrive` 会造人、会改注册表，
	//    在遍历里改是自找麻烦。⚠️ 按槽位顺序，确定性。
	TArray<FGodHandle> Handles;
	World.GetGods().GetAllGods(Handles);

	TArray<FGodHandle> Arriving;

	for (FGodHandle Handle : Handles)
	{
		FGod* God = World.GetGods().Find(Handle);
		if (!God || God->Presence != EGodPresence::Beyond) { continue; }
		if (!God->IsAlive()) { continue; }

		const float Distance = God->GetPantheonDistance();

		if (Distance <= Params.ArrivalDistance)
		{
			Arriving.Add(Handle);
			continue;
		}

		// ⭐⭐ 「逼近」= **星图坐标朝原点移动** —— ⚠️ 不另造一套距离（M6.1）
		const float NewDistance = FMath::Max(0.0f, Distance - Speed);
		if (Distance > KINDA_SMALL_NUMBER)
		{
			God->PantheonPosition *= (NewDistance / Distance);
		}

		if (NewDistance <= Params.ArrivalDistance)
		{
			Arriving.Add(Handle);
		}
	}

	for (FGodHandle Handle : Arriving)
	{
		Arrive(Handle, World);
	}

	return Arriving.Num();
}


} // namespace XWOuterGods
