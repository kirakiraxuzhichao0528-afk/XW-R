// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

// 敕令的两份 .cpp（Edicts.cpp 表与过审、EdictActions.cpp 检查与执行）共用的几个小工具。
// 原来各写一份放在各自的匿名命名空间里，合并编译（unity）时同名重复定义编不过（第一版落地 L3 收尾查出）。

#include "CoreMinimal.h"
#include "Core/XWParams.h"
#include "Core/XWText.h"
#include "Entity/EntityRegistry.h"
#include "World/Edicts.h"
#include "World/XWWorld.h"

namespace XWEdicts
{
namespace Shared
{
	inline const FEdictParams& Params() { return XWParams::Get<FEdictParams>(); }

	inline FCivilizationHandle CivOfIssuer(const FXWWorld& World, const FXWCommand& C)
	{
		const FPerson* P = World.GetEntities().FindPerson(C.Issuer);
		return P ? P->Civilization : FCivilizationHandle();
	}

	/** 只有主角下、来源是玩家或场景的才走敕令（别国 AI 照旧直接下原指令，L8c 再接） */
	inline bool IsPlayerEdict(const FXWWorld& World, const FXWCommand& C)
	{
		return (C.Source == ECommandSource::Player || C.Source == ECommandSource::Scenario) && C.Issuer.IsSet() && C.Issuer == World.GetProtagonist();
	}

	inline FCommandResult Make(bool bOk, const TCHAR* Code, const FString& Text)
	{
		FCommandResult R;
		R.bOk = bOk;
		R.Code = Code;
		R.Text = Text;
		return R;
	}

	inline FCommandResult Ok() { return Make(true, TEXT("Ok"), XWText::Str(TEXT("Command.Ok"))); }
}
}
