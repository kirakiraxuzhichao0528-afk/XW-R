// Copyright Epic Games, Inc. All Rights Reserved.

#include "World/DivinityFlow.h"

#include "Core/XWParams.h"
#include "Entity/EntityRegistry.h"
#include "Entity/GodRegistry.h"
#include "Entity/PersonTypes.h"
#include "World/XWWorld.h"

namespace XWDivinityFlow
{

const FDivinityFlowParams& GetParams() { return XWParams::Get<FDivinityFlowParams>(); }

float GetGodCap(const FGod& God)
{
	const float Base = God.BaseCap > 0.0f ? God.BaseCap : God.Divinity;
	if (God.bIsPlayerGod) { return Base; }   // 犹格的理性就是池子，不按它涨
	return Base + FMath::Max(0.0f, God.Reason) * GetParams().GodReasonToCap;
}

void TickGods(FXWWorld& World)
{
	const FDivinityFlowParams& P = GetParams();

	// 主信每位神的活人数（信徒供奉）
	TMap<FGodHandle, int32> Believers;
	World.GetEntities().ForEachPerson([&Believers](FPersonHandle, const FPerson& Person)
	{
		if (!Person.IsMonster() && Person.MainGod.IsSet()) { ++Believers.FindOrAdd(Person.MainGod); }
	});

	World.GetGods().ForEachGodMutable([&P, &Believers](FGodHandle Handle, FGod& God)
	{
		if (God.bIsPlayerGod || !God.IsAlive()) { return; }
		if (God.BaseCap <= 0.0f) { God.BaseCap = God.Divinity; }   // 老的造神路径没写出生上限：开局的神性就是它
		if (God.Divinity <= 0.0f)
		{
			God.State = EGodState::Fallen;   // 神性降到 0 就陨落（已关的挂起）；收尾在 `ReapFallenGods`
			UE_LOG(LogTemp, Log, TEXT("[XW] %s's divinity reached 0: fallen"), *God.Name);
			return;
		}
		const float Cap = GetGodCap(God);
		const int32* N = Believers.Find(Handle);
		const float Regen = Cap * P.GodRegenPct + (N ? *N : 0) * P.GodOfferingPerBeliever;
		God.Divinity = FMath::Min(Cap, God.Divinity + Regen);
	});
}

float ReleaseOnFall(FGodHandle GodHandle, FXWWorld& World)
{
	FGod* God = World.GetGods().Find(GodHandle);
	if (!God || God->bDivinityReleased) { return 0.0f; }   // 只做一次：没有这道闸，每回合扫到它就再放一遍

	God->bDivinityReleased = true;
	const float Total = God->Divinity;
	God->Divinity = 0.0f;   // 神性消散，归于阿撒托斯

	// 它吸收的理性回理性之树（犹格池）；犹格自己的理性就是池子，不动
	float Reason = 0.0f;
	if (!God->bIsPlayerGod && God->Reason > 0.0f)
	{
		Reason = God->Reason;
		God->Reason = 0.0f;
		World.GetReasonPool().Deposit(Reason);
	}
	UE_LOG(LogTemp, Log, TEXT("[XW] %s fell: %.1f divinity dissipated, %.1f reason returned to the tree"), *God->Name, Total, Reason);
	return Total;
}

} // namespace XWDivinityFlow
