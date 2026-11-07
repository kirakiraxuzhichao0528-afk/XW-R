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

int32 CountQuasiGods(const FXWWorld& World)
{
	int32 Count = 0;
	World.GetEntities().ForEachPerson(
		[&Count](FPersonHandle, const FPerson& Person)
		{
			if (Person.Rank == ESequenceRank::QuasiGod) { ++Count; }
		});
	return Count;
}

bool IsUnlocked(EExpulsion Kind, const FXWWorld& World)
{
	const FOuterGodParams& Params = World.OuterGodParams;

	switch (Kind)
	{
	case EExpulsion::Banish:
		// ⭐⭐ 驱逐**一开始就有** —— 用户定：前期只有主角一位不完整的
		//    准神，⚠️ 而它能做的只有驱逐。
		//    ⭐ 所以驱逐不看准神数量，只看犹格之力还剩几次。
		return true;

	case EExpulsion::Intercept:
		return CountQuasiGods(World) >= Params.QuasiGodsToIntercept;

	default:
		return false;
	}
}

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


// ⚠️ 2026-09-27（ER-6-11d d1-d）：`SlayGod`（拿旧 3v3 演算器打神的临时替身）删除。打神挂起（Q-044）：
//    以后做一张星空地图，照地面战斗的准则打，不设特别规则（用户定）。靠 Git 兜底。

EExpulsionResult Expel(FGodHandle GodHandle, EExpulsion Kind, FXWWorld& World,
	const TArray<FPersonHandle>& Attackers)
{
	FGod* God = World.GetGods().Find(GodHandle);
	if (!God) { return EExpulsionResult::NoSuchGod; }

	if (!IsUnlocked(Kind, World)) { return EExpulsionResult::NotUnlocked; }

	const FOuterGodParams& Params = World.OuterGodParams;

	switch (Kind)
	{
	case EExpulsion::Banish:
	{
		// ⚠️⚠️ **原先驱逐的是"站在地上"的神**，天上的星辰不必赶 ——
		//    ⭐ 2026-09-19 神不再落地，"站在地上"这个条件**没有了对象**。
		//
		//   ⏳ 用户 2026-09-19：「驱逐这个先不管」——
		//      ⚠️ 所以这里**没有重新设计**，只做了最小改动：把条件改判**星辰**，
		//         也就是"它已经到了"。⭐ 否则这个分支会永远返回「位置不对」，
		//         而它花的是「犹格之力整局九次」——⚠️⚠️ 一条主线机制
		//         就那样**不报错地关掉**了，正是这个项目栽过很多次的坑。
		//   ⚠️ 真正该定的是「神只能在天上时，驱逐还意味着什么」。
		if (God->Presence != EGodPresence::Star)
		{
			return EExpulsionResult::WrongPresence;
		}

		// 犹格之力（整局九次）2026-10-25 删了（Q-043：犹格不再直接动手）；驱逐降临以后怎么走以后和外神降临一起重做

		// ⭐⭐ 推回场外 —— ⚠️⚠️ **它会回来**（2026-09-05 用户定）。
		//    这不是驱逐失败，是这个机制的形状：
		//    ⭐ 前期你赶得走它一次，但赶不掉它。
		God->Presence = EGodPresence::Beyond;
		++God->BanishCount;

		const float Distance = God->GetPantheonDistance();
		if (Distance > KINDA_SMALL_NUMBER)
		{
			God->PantheonPosition *= (Params.BanishDistance / Distance);
		}
		else
		{
			// ⚠️ 正好落在原点上 —— ⭐ 给一个确定的方向，别留个零向量
			//    （零向量会让它**永远到达**，每回合触发一次降临）
			God->PantheonPosition = FVector(Params.BanishDistance, 0.0f, 0.0f);
		}

		return EExpulsionResult::Done;
	}

	// ⚠️⚠️ **没有「杀死一位神」这个手段** —— ⭐ 驱逐赶得走它，但赶不掉它。
	//    ⏳ 神会死，但会是另一套设计。🔗 已关的挂起

	case EExpulsion::Intercept:
	{
		// ⭐⭐ 拦截 = **在地球外解决** —— ⚠️ 所以它必须还在场外
		if (God->Presence != EGodPresence::Beyond)
		{
			return EExpulsionResult::WrongPresence;
		}

		if (Attackers.Num() == 0) { return EExpulsionResult::NoAttackers; }

		// ⚠️ 2026-09-27（ER-6-11d d1-d）：打神挂起（Q-044）—— 旧的「临时场外替身 + 3v3 演算器」随演算器退役删除；
		//    以后做星空地图，照地面战斗的准则打（用户定）。现在拦截不开打。
		(void)GodHandle;
		UE_LOG(LogTemp, Log, TEXT("[XW] Intercepted %s: god fights on hold (Q-044, waiting for the star map); no fight this time"), *God->Name);
		return EExpulsionResult::Suspended;
	}

	default:
		return EExpulsionResult::WrongPresence;
	}
}



} // namespace XWOuterGods
