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

	// ⚠️ 不清委托 —— 那些是订阅者在启动时注册的，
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
	PhaseDelegates[(int32)Phase].Broadcast(CurrentTurn, Phase);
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
	// ⚠️ 委托不进存档 —— 它们是代码，由启动时重新注册。

	return Ar;
}
