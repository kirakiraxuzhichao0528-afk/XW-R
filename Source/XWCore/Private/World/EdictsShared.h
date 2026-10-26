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

	/**
	 * 王下的令走敕令：主角（来源玩家或场景）；别国的王（来源规则兜底或大模型，下令的就是本国的王；第一版落地 L8c5：AI 复用玩家这边的系统）。
	 * 开发命令、本国别的人下的不走
	 */
	inline bool IsKingEdict(const FXWWorld& World, const FXWCommand& C)
	{
		if (!C.Issuer.IsSet()) { return false; }
		if (C.Issuer == World.GetProtagonist()) { return C.Source == ECommandSource::Player || C.Source == ECommandSource::Scenario; }
		if (C.Source != ECommandSource::Rule && C.Source != ECommandSource::Model) { return false; }
		const FCivilizationHandle Civ = CivOfIssuer(World, C);
		return Civ.IsSet() && World.GetRulerOf(Civ) == C.Issuer;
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
