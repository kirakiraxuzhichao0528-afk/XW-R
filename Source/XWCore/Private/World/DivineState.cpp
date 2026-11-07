// Copyright Epic Games, Inc. All Rights Reserved.

#include "World/DivineState.h"
#include "World/Items.h"

#include "World/Chronicle.h"
#include "Entity/CityRegistry.h"
#include "Entity/EntityRegistry.h"
#include "Entity/GodRegistry.h"
#include "Math/RandomStream.h"
#include "World/Items.h"
#include "World/XWWorld.h"
#include "World/ReasonPool.h"
#include "Core/XWParams.h"

namespace XWDivineState
{

int32 AscendToElder(FGodHandle GodHandle, FXWWorld& World)
{
	FGod* God = World.GetGods().Find(GodHandle);
	if (!God || God->State == EGodState::Elder || God->State == EGodState::Fallen)
	{
		return 0;
	}

	// ⚠️⚠️ **还没降临的神晋不了古神**（M6.6）。
	//    ⭐ 「被信仰直到变成古神**行走于大地**」是同一句话的两半：
	//       没到场的东西没有信徒，也就没有那条路。
	if (God->Presence == EGodPresence::Beyond)
	{
		return 0;
	}

	God->State = EGodState::Elder;

	{
		FChronicleEntry Entry;   // 旧日变古神进编年史（第一版落地 L8a，编年史 5g 重定；原 C1 定的「不要」作废）
		Entry.Kind = EChronicleKind::ElderAscended;
		Entry.God = GodHandle;
		XWChronicle::Note(World, MoveTemp(Entry));
		God = World.GetGods().Find(GodHandle);   // 记编年史会转世界事件，听的人可能动神表：重新取
		if (!God) { return 0; }
	}

	// ⚠️⚠️ 这里原本把 `Presence` 推到 `Walking` 并造出化身 ——
	//    ⭐ 2026-09-19 用户定「神没有化身了」，整段删除。
	//    ⚠️ 于是**晋升古神不再改变它在哪儿**：它仍旧挂在天上（`Star`）。

	const FDivineStateParams& Params = World.DivineStateParams;

	// --- ⭐⭐ 分化出特质 ---
	//
	//   ⚠️⚠️ **这是准神唯一的来源**：天使必须容纳一份特质才能晋升，
	//      而特质只在这一刻产生。
	//      ⭐ 所以「放外神进来 = +1 个席位」其实是一张**期票** ——
	//         你还得把它驯化成古神，席位才兑现。
	//
	// ⚠️⚠️ **只补差额，不重新分化一批**。
	//    门槛是浮动的（M6.2-2），所以一位神会**反复升降**；
	//    ⭐ 每次上来都分化一批的话，只要来回抖几次，
	//       "特质有限"这条就废了 —— 而且**不会报错**，
	//       只会让准神的名额悄悄变多。
	// ⚠️ 按内容表里的 def 造 —— ⭐ 名字与途径都在 def 上，实例不必重复存
	int32 Existing = 0;
	World.Items.ForEach(
		[&Existing, &World, GodHandle](FItemHandle Handle, const FItemInstance& Item)
		{
			if (Item.SourceGod == GodHandle && XWItems::IsTrait(World, Handle))
			{
				++Existing;
			}
		});

	const int32 Count = FMath::Max(0, FMath::Max(1, Params.TraitsPerGod) - Existing);
	for (int32 Index = 0; Index < Count; ++Index)
	{
		const FName DefId = FName(*FString::Printf(TEXT("Trait.%s.%d"),
			*God->Pathway.ToString(), Index));

		// --- ⭐⭐ 默认存进**那位神所信文明的首都**（M7.5）---
		//
		//   ⚠️ 不存的话，特质**一诞生就无主可抢** ——
		//      ⭐ 那位神的信徒反倒要去抢自己的东西，读起来不对。
		//   ⭐ 无主之神分化的特质**没有归处** —— ⚠️ 那才是真的可抢。
		FItemLocation Where;
		{
			TArray<FCityHandle> Owned;
			World.GetCities().GetCitiesOf(God->PrimaryBeliever, Owned);

			for (FCityHandle Each : Owned)   // ⚠️ 按槽位序 —— 确定性
			{
				const FCity* City = World.GetCities().Find(Each);
				if (City && City->bIsCapital) { Where = FItemLocation::InCity(Each); break; }
			}

			if (Where.Place == EItemPlace::Nowhere && Owned.Num() > 0)
			{
				Where = FItemLocation::InCity(Owned[0]);
			}
		}

		const FItemHandle Handle = XWItems::Create(World, DefId, Where);
		if (FItemInstance* Item = World.Items.Find(Handle))
		{
			Item->SourceGod = GodHandle;
		}
	}

	// ⭐⭐ 晋升古神只做两件事：改 `State`、分化特质。
	//    ⚠️ 它**不改变神在哪儿** —— 神始终挂在天上。

	return Count;
}

int32 TickGodStates(FXWWorld& World)
{
	const FDivineStateParams& Params = World.DivineStateParams;

	TArray<FGodHandle> Handles;
	World.GetGods().GetAllGods(Handles);

	int32 Changed = 0;

	// ⚠️ 按槽位顺序 —— 确定性
	for (FGodHandle Handle : Handles)
	{
		const FGod* Read = World.GetGods().Find(Handle);
		if (!Read || Read->State == EGodState::Fallen) { continue; }

		// ⚠️⚠️ **犹格不走这条状态机** —— 它是玩家自己，不是被模拟的神（L1-0）。
		//    ⭐ 把玩家也丢进"理性/神性"里算，它会因为没有神性而永远是古神，
		//       看起来是对的，但那是**碰巧对**，不是设计。
		if (Read->bIsPlayerGod) { continue; }

		const EGodState Before = Read->State;
		if (Before == EGodState::Elder) { continue; }   // 一旦变了古神不能倒退（第一版落地 L5c，用户定）

		// ⚠️⚠️ **没有理性也不会陨落**（用户定）。
		//
		//   ⭐ 理性是**被驯化的程度**，不是生命值。
		//      一个零理性的旧日不是快死了 —— 它只是**完全没被驯化**，
		//      而那正是它最危险的状态。
		//
		//   ⚠️ 现在状态机里没有陨落的来源（古神跌回旧日也不会，2026-10-11 用户定）。
		//      ⏳ 陨落条件等 M6.7「神格更替」再加。

		// 状态只看理性到没到理智线（2026-11-07 起，D1-2）：到了成为古神并分化特质；第一版落地 L5c 起不再跌回旧日
		const EGodState After = Read->IsLucid(XWParams::Get<FReasonPoolParams>().SanityLine) ? EGodState::Elder : EGodState::Outer;

		if (After == Before) { continue; }

		if (After == EGodState::Elder)
		{
			// ⭐⭐ 理性到理智线成为古神，**特质在那一刻分化出来**（只补差额）
			AscendToElder(Handle, World);
		}
		else
		{
			FGod* God = World.GetGods().Find(Handle);

			// ⭐ **退档不收回特质**：它已经分化出去了，
			//    而且很可能正被某位准神容纳着（M6.5）。
			//    ⭐ 分出去的东西收不回来，这正是"抢夺特质"值钱的原因。

			God->State = After;
		}

		++Changed;
	}

	return Changed;
}

void TickYearSameFront(FXWWorld& World)
{
	// 同一阵线（第一版落地 L5c）：主信古神的人对犹格文明认同每年 +
	FCivilizationHandle Yog;
	TArray<FCivilizationHandle> Civs;
	World.GetEntities().GetAllCivilizations(Civs);
	for (FCivilizationHandle C : Civs) { if (World.IsPlayerControlled(C)) { Yog = C; break; } }
	if (!Yog.IsSet()) { return; }
	const float Amount = World.DiplomacyParams.SameFrontIdentityPerYear;
	TArray<FPersonHandle> People;
	World.GetEntities().GetAllPeople(People);   // 注册表序：确定
	for (FPersonHandle H : People)
	{
		const FPerson* P = World.GetEntities().FindPerson(H);
		const FGod* G = P ? World.GetGods().Find(P->MainGod) : nullptr;
		if (!G || G->State != EGodState::Elder || G->bIsPlayerGod || P->Civilization == Yog) { continue; }
		XWNetwork::Add(World, FNetNode::Of(H), TEXT("Identification"), FNetNode::Of(Yog), Amount, TEXT("SameFront"));
	}
}

} // namespace XWDivineState
