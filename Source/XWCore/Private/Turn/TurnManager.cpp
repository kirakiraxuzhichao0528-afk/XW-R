// Copyright Epic Games, Inc. All Rights Reserved.

#include "Turn/TurnManager.h"
#include "Core/XWText.h"

const TCHAR* GetTurnPhaseId(ETurnPhase Phase)
{
	switch (Phase)
	{
	case ETurnPhase::TurnBegin:              return TEXT("TurnBegin");
	case ETurnPhase::GlobalResolution:       return TEXT("GlobalResolution");
	case ETurnPhase::CivilizationResolution: return TEXT("CivilizationResolution");
	case ETurnPhase::EventCheck:             return TEXT("EventCheck");
	case ETurnPhase::PlayerAction:           return TEXT("PlayerAction");
	case ETurnPhase::AIAction:               return TEXT("AIAction");
	case ETurnPhase::TurnEnd:                return TEXT("TurnEnd");
	default:                                 return TEXT("Unknown");
	}
}

const TCHAR* GetTurnPhaseName(ETurnPhase Phase)
{
	switch (Phase)
	{
	case ETurnPhase::TurnBegin:              return XWText::Ptr(TEXT("Enum.ETurnPhase.TurnBegin"));
	case ETurnPhase::GlobalResolution:       return XWText::Ptr(TEXT("Enum.ETurnPhase.GlobalResolution"));
	case ETurnPhase::CivilizationResolution: return XWText::Ptr(TEXT("Enum.ETurnPhase.CivilizationResolution"));
	case ETurnPhase::EventCheck:             return XWText::Ptr(TEXT("Enum.ETurnPhase.EventCheck"));
	case ETurnPhase::PlayerAction:           return XWText::Ptr(TEXT("Enum.ETurnPhase.PlayerAction"));
	case ETurnPhase::AIAction:               return XWText::Ptr(TEXT("Enum.ETurnPhase.AIAction"));
	case ETurnPhase::TurnEnd:                return XWText::Ptr(TEXT("Enum.ETurnPhase.TurnEnd"));
	default:                                 return XWText::Ptr(TEXT("Enum.ETurnPhase.Default"));
	}
}

// ---------------------------------------------------------------------------

FTurnManager::FTurnManager()
{
	Reset();
}

void FTurnManager::Reset()
{
	CurrentTurn = 0;
	CurrentPhase = ETurnPhase::TurnBegin;
	bGameStarted = false;
	bPlayerActionsSubmitted = false;

	PendingEffects.Reset();
	NextSequenceNumber = 0;

	// ⚠️ 不清委托与处理器 —— 那些是订阅者在启动时注册的，
	//    重开一局不该把它们冲掉。
}

void FTurnManager::StartGame()
{
	CurrentTurn = 1;
	CurrentPhase = ETurnPhase::TurnBegin;
	bGameStarted = true;
	bPlayerActionsSubmitted = false;

	// 第一个阶段要主动跑一次，否则 ① 会被跳过 ——
	// AdvancePhase 的语义是"离开当前阶段、进入并执行下一个"
	ExecutePhase(CurrentPhase);
}

FOnTurnPhase& FTurnManager::OnPhase(ETurnPhase Phase)
{
	check(Phase != ETurnPhase::Num);
	return PhaseDelegates[(int32)Phase];
}

bool FTurnManager::IsWaitingForPlayer() const
{
	return bGameStarted
		&& CurrentPhase == ETurnPhase::PlayerAction
		&& !bPlayerActionsSubmitted
		&& !bAutoAdvancePlayerPhase;
}

void FTurnManager::SubmitPlayerActions()
{
	bPlayerActionsSubmitted = true;
}

bool FTurnManager::AdvancePhase()
{
	if (!bGameStarted)
	{
		return false;
	}

	if (IsWaitingForPlayer())
	{
		return false;
	}

	// 离开玩家操作阶段时，把提交标记复位，下一回合还要再等一次
	if (CurrentPhase == ETurnPhase::PlayerAction)
	{
		bPlayerActionsSubmitted = false;
	}

	const int32 NextPhaseIndex = (int32)CurrentPhase + 1;
	if (NextPhaseIndex >= (int32)ETurnPhase::Num)
	{
		// ⑦ 之后回到下一回合的 ①
		++CurrentTurn;
		CurrentPhase = ETurnPhase::TurnBegin;
	}
	else
	{
		CurrentPhase = static_cast<ETurnPhase>(NextPhaseIndex);
	}

	ExecutePhase(CurrentPhase);
	return true;
}

void FTurnManager::ExecutePhase(ETurnPhase Phase)
{
	// 顺序有讲究：**先跑到期的延迟效果，再广播阶段通知**。
	//
	// 因为延迟效果代表"上一回合就该发生的事"（仪式完成、效果到期），
	// 逻辑上先于本阶段的新计算。反过来的话，本回合的结算会读到
	// 尚未生效的旧状态。
	RunDueEffects(Phase);

	PhaseDelegates[(int32)Phase].Broadcast(CurrentTurn, Phase);
}

void FTurnManager::RunDueEffects(ETurnPhase Phase)
{
	if (PendingEffects.Num() == 0)
	{
		return;
	}

	// 挑出本回合本阶段到期的
	TArray<FDelayedEffect> DueEffects;
	for (int32 Index = PendingEffects.Num() - 1; Index >= 0; --Index)
	{
		const FDelayedEffect& Effect = PendingEffects[Index];
		if (Effect.TriggerTurn == CurrentTurn && Effect.TriggerPhase == Phase)
		{
			DueEffects.Add(Effect);
			PendingEffects.RemoveAt(Index, EAllowShrinking::No);
		}
	}

	if (DueEffects.Num() == 0)
	{
		return;
	}

	// ★ 按入队序号排序 —— 保证执行顺序完全确定。
	//   倒序摘取会打乱顺序，所以这里必须重新排。
	DueEffects.Sort([](const FDelayedEffect& A, const FDelayedEffect& B)
	{
		return A.SequenceNumber < B.SequenceNumber;
	});

	for (const FDelayedEffect& Effect : DueEffects)
	{
		if (const FDelayedEffectHandler* Handler = EffectHandlers.Find(Effect.EffectType))
		{
			Handler->ExecuteIfBound(Effect);
		}
		else
		{
			// 没有处理器 = 要么忘了注册，要么存档来自旧版本。
			// 静默丢弃会让"仪式凭空消失"，所以出个声。
			UE_LOG(LogTemp, Warning,
				TEXT("[TurnManager] Delayed effect \"%s\" has no registered handler; dropped"),
				*Effect.EffectType.ToString());
		}
	}
}

void FTurnManager::RegisterEffectHandler(FName EffectType, FDelayedEffectHandler Handler)
{
	EffectHandlers.Add(EffectType, MoveTemp(Handler));
}

void FTurnManager::ScheduleEffect(FDelayedEffect Effect, int32 DelayTurns,
	ETurnPhase TriggerPhase)
{
	Effect.TriggerTurn = CurrentTurn + FMath::Max(0, DelayTurns);
	Effect.TriggerPhase = TriggerPhase;
	Effect.SequenceNumber = NextSequenceNumber++;

	// 同回合排在已经过去的阶段上 = 永远不会触发。
	// 这多半是调用方算错了延迟，出个声比静默吞掉好。
	if (Effect.TriggerTurn == CurrentTurn && TriggerPhase <= CurrentPhase)
	{
		UE_LOG(LogTemp, Warning,
			TEXT("[TurnManager] Effect \"%s\" was queued for a phase already passed this turn (%s <= current %s); it will not fire"),
			*Effect.EffectType.ToString(),
			GetTurnPhaseId(TriggerPhase), GetTurnPhaseId(CurrentPhase));
	}

	PendingEffects.Add(MoveTemp(Effect));
}

int32 FTurnManager::RunUntilBlocked(int32 MaxPhases)
{
	int32 Advanced = 0;
	while (Advanced < MaxPhases && AdvancePhase())
	{
		++Advanced;
	}
	return Advanced;
}

int32 FTurnManager::RunTurns(int32 TurnCount)
{
	if (!bGameStarted || TurnCount <= 0)
	{
		return 0;
	}

	const int32 StartTurn = CurrentTurn;
	const int32 TargetTurn = StartTurn + TurnCount;

	// 上界防死循环：每回合最多 7 个阶段，留一倍余量
	const int32 MaxPhases = TurnCount * (int32)ETurnPhase::Num * 2 + 16;

	int32 PhasesRun = 0;
	while (CurrentTurn < TargetTurn && PhasesRun < MaxPhases)
	{
		if (!AdvancePhase())
		{
			break;   // 卡住了（多半是没开 bAutoAdvancePlayerPhase）
		}
		++PhasesRun;
	}

	return CurrentTurn - StartTurn;
}

FArchive& operator<<(FArchive& Ar, FTurnManager& Manager)
{
	Ar << Manager.CurrentTurn;

	uint8 PhaseRaw = static_cast<uint8>(Manager.CurrentPhase);
	Ar << PhaseRaw;
	if (Ar.IsLoading()) { Manager.CurrentPhase = static_cast<ETurnPhase>(PhaseRaw); }

	Ar << Manager.bGameStarted;
	Ar << Manager.bPlayerActionsSubmitted;
	Ar << Manager.PendingEffects;
	Ar << Manager.NextSequenceNumber;

	// ⚠️ 委托与处理器不进存档 —— 它们是代码，由启动时重新注册。
	//    队列里排着的效果是数据，所以能跨存档存活。

	return Ar;
}
