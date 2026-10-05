// Copyright Epic Games, Inc. All Rights Reserved.

#include "LLM/XWModelTurn.h"

#include "World/XWWorld.h"

void FXWModelTurn::Begin(FXWWorld& World, TFunction<void(const FRuleSkip&)> OnDone)
{
	// g2：还不问大模型，谁都不管，当场结束；g3 起这里分批发请求，全部回来或超时再回调
	bRunning = true;
	const FRuleSkip Skip;
	bRunning = false;
	OnDone(Skip);
}
