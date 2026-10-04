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

const TCHAR* GetOracleResultName(EOracleResult Result)
{
	switch (Result)
	{
	case EOracleResult::Ok:                return TEXT("神谕降下了");
	case EOracleResult::InvalidGod:        return TEXT("没有这位神");
	case EOracleResult::InvalidListener:   return TEXT("没有这个倾听者");
	case EOracleResult::GodFallen:         return TEXT("陨落的神不再说话");
	case EOracleResult::NoSacrificeWindow: return TEXT("现在不是献祭的时候");
	case EOracleResult::NotEnoughReason:   return TEXT("倾听者的理性不足以承受");
	case EOracleResult::NeedsAppeasement:  return TEXT("这一次还需要一件安抚物");
	case EOracleResult::NotElder:          return TEXT("它还说不出人话");
	case EOracleResult::NoCivilization:    return TEXT("无主之神没有可以下达的文明");
	default:                               return TEXT("未知原因");
	}
}

namespace XWDivineState
{

bool IsSacrificeWindow(const FXWWorld& World)
{
	// ⏳⏳ **占位**（2026-09-01 用户定）—— 真正的献祭系统在 M11。
	//
	// ⚠️ 标在这里是为了 M11 开工时有人知道该替换掉它。
	//    ⭐ 不标的话，一个占位实现会安安静静地一直留着，
	//       而"它其实是假的"这件事只存在于某个人的记忆里。
	const int32 Every = FMath::Max(1, World.DivineStateParams.SacrificeWindowEvery);
	return (World.GetCurrentTurn() % Every) == 0;
}

/**
 * ============================================================================
 * ⭐⭐ 语言五阶的台词库（M6.2-2，2026-09-04 用户定）
 * ============================================================================
 *
 * ⚠️⚠️ **前四阶都不需要 LLM** —— 固定台词库足够。
 *    ⭐ 这正是「神的理性程度 = 它的语言能力」那条设计省下的推理预算：
 *       推理成本随驯化度增长，而不是一开始就满负荷。
 * ============================================================================
 */

/** 档 0–1 ⭐ 只会嘶吼 —— ⚠️ **这不是语言**，没有内容可以被理解 */
static const TArray<FString>& GetRoars()
{
	static const TArray<FString> Lines = {
		TEXT("（一声嘶鸣。不出自任何一副喉咙。）"),
		TEXT("（低频的震动，从地底下顶上来。牙齿开始发麻。）"),
		TEXT("（像是很多张嘴同时吸气，然后什么都没有说出来。）"),
		TEXT("（一段尖啸。它持续的时间比你记得的要长。）"),
	};
	return Lines;
}

/**
 * 档 2–3 ⭐ 字符一样的话语。
 *
 * ⚠️⚠️ **这不是噪音**（2026-09-04 用户更正，我先前读错成"对人类伤害严重"）——
 *    ⭐ **神的话本身是有意义的，只是从人类视角看是一串字符。**
 *
 * ⏳ 所以每一条都留了"它有结构"的痕迹（重复、成组、像个名字）——
 *    ⚠️ 将来「解读那串字符」要能成为一种能力；写成乱码就把那条路堵死了。
 */
static const TArray<FString>& GetGlyphs()
{
	static const TArray<FString> Lines = {
		TEXT("〆〄〶〷〄〆　—— 同样的六个字反复出现，像一个名字。"),
		TEXT("〷〷〄　〷〷〆　〷〷〶　—— 前两个字始终不变，后一个每次都换。"),
		TEXT("〄〆〶〷〄〆〶〷　—— 四个一组，一共两组。它在数什么。"),
		TEXT("〶〷〄……〶〷〄……〶〷〆　—— 最后一组被改动了。"),
	};
	return Lines;
}

/** 档 4–5 简单的几个单词 —— 能听出指向，听不出理由 */
static const TArray<FString>& GetWords()
{
	static const TArray<FString> Lines = {
		TEXT("北。走。别停。"),
		TEXT("水。下面。有。"),
		TEXT("烧掉。全部。"),
		TEXT("门。开。不要。"),
	};
	return Lines;
}

/** 档 6–7 短句 —— 能听出理由了 */
static const TArray<FString>& GetShortSentences()
{
	static const TArray<FString> Lines = {
		TEXT("你们建得太快了。太吵。"),
		TEXT("我以前不是这样说话的。我以前不说话。"),
		TEXT("往北边去。那里有一样东西在等，我说不清是什么。"),
		TEXT("别再喂我了。不，收回这句话 —— 继续喂。"),
	};
	return Lines;
}

FString GetGodUtterance(const FGod& God, FRandomStream& Stream)
{
	// ⭐ 语言来自**清醒度档位**，不是状态 —— 九档比三态细。
	const EGodSpeech Speech = GetGodSpeechForTier(God.GetLucidityTier());

	auto Pick = [&Stream](const TArray<FString>& Lines)
	{
		return Lines[Stream.RandRange(0, Lines.Num() - 1)];
	};

	switch (Speech)
	{
	case EGodSpeech::Glyphs:        return Pick(GetGlyphs());
	case EGodSpeech::Words:         return Pick(GetWords());
	case EGodSpeech::ShortSentence: return Pick(GetShortSentences());

	case EGodSpeech::Conversation:
		// ⏳ 古神要接**倾向人格的 LLM**（M10），不是神格 LLM。
		//    ⚠️ 这里先给一句占位，但**必须看得出它与前四阶是两回事** ——
		//       否则测不出档位在起作用。
		return FString::Printf(
			TEXT("（%s 直视着你）说吧，我在听 —— ⏳ 真正的对话在 M10 接入。"),
			*God.Name);

	default:                        return Pick(GetRoars());
	}
}

int32 AscendToElder(FGodHandle GodHandle, FXWWorld& World)
{
	FGod* God = World.GetGods().Find(GodHandle);
	if (!God || God->State == EGodState::Elder || God->State == EGodState::Fallen)
	{
		return 0;
	}

	// ⚠️⚠️ **自爆过的神再也上不来**（2026-09-04 用户定）——
	//    ⭐ 「古神」不是一个能反复进出的状态，是**一条只能走一次的路**。
	if (!God->CanBecomeElder())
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

	// ⭐⭐ M8.5：进编年史 —— ⚠️ 靶子里的「古神」，也是特质分化的那一刻
	{
		FChronicleEntry Entry;
		Entry.Kind = EChronicleKind::GodAscended;
		Entry.God = GodHandle;
		Entry.SubjectName = God->Name;
		XWChronicle::Note(World, MoveTemp(Entry));
	}
	God->bHasBeenElder = true;

	// ⚠️⚠️ 这里原本把 `Presence` 推到 `Walking` 并造出化身 ——
	//    ⭐ 2026-09-19 用户定「神没有化身了」，整段删除。
	//    ⚠️ 于是**晋升古神不再改变它在哪儿**：它仍旧挂在天上（`Star`）。
	//       ⭐ 清醒度与位置本来就是两条正交的尺子，现在只是位置那条不动了。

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

		// ⚠️⚠️ **没有理性也不会陨落**（用户定）。
		//
		//   ⭐ 理性是**被驯化的程度**，不是生命值。
		//      一个零理性的旧日不是快死了 —— 它只是**完全没被驯化**，
		//      而那正是它最危险的状态。
		//
		//   ⚠️ 于是陨落**只有一个来源**：自爆倒计时（见下）。
		//      ⏳ 别的陨落条件等 M6.7「神格更替」再加。

		// --- ⚠️⚠️ **自爆后的死亡倒计时**（2026-09-04 用户定）---
		//
		//   > 「再次成为旧日是种自爆，会有死亡倒计时。」
		//
		//   ⭐ 倒计时**先于**状态判定跑：一位正在死的神，
		//      就算这回合理性又涨回去了，也救不回来。
		if (Read->bBurnedOut && Read->DeathCountdown > 0)
		{
			FGod* God = World.GetGods().Find(Handle);
			--God->DeathCountdown;

			if (God->DeathCountdown <= 0)
			{
				God->State = EGodState::Fallen;
				++Changed;
				continue;
			}
		}

		// ⭐⭐ 状态由**清醒度档位**决定 —— 比值 1.0（档 8）才是古神。
		//    ⚠️ 门槛是**浮动**的：神性回涨会把它推回上一档。
		EGodState After = GetGodStateForTier(Read->GetLucidityTier());

		// ⚠️⚠️ **自爆过的神再也回不到古神** —— 比值再高也没用。
		//    ⭐ 「古神」不是能反复进出的状态，是一条只能走一次的路。
		if (After == EGodState::Elder && !Read->CanBecomeElder())
		{
			After = EGodState::Outer;
		}

		if (After == Before) { continue; }

		if (After == EGodState::Elder)
		{
			// ⭐⭐ 上到顶档才成为古神，而**特质在那一刻分化出来**
			AscendToElder(Handle, World);
		}
		else
		{
			FGod* God = World.GetGods().Find(Handle);

			// ⭐ **退档不收回特质**：它已经分化出去了，
			//    而且很可能正被某位准神容纳着（M6.5）。
			//    ⭐ 分出去的东西收不回来，这正是"抢夺特质"值钱的原因。

			// --- ⚠️⚠️ **从古神跌下来 = 自爆**（用户定）---
			//
			//   > 「再次成为旧日是种自爆，会有死亡倒计时。」
			//
			//   ⭐ 没有中间态之后这条变得很干脆：**古神一退就是旧日**。
			//      ⚠️ 我先前那个"跌到有限理性还能爬回来"的梯度，
			//         是搭在一个**并不存在的档位**上的（用户 2026-09-04 更正）。
			//
			//   ⭐⭐ L5-3 的「吞噬大量神性、与外神同归于尽」那个事件雏形，
			//      **就是这条规则的一次主动使用**，不需要另造机制。
			if (After == EGodState::Outer && God->bHasBeenElder && !God->bBurnedOut)
			{
				God->bBurnedOut = true;
				God->DeathCountdown = FMath::Max(1, Params.BurnoutCountdownTurns);

				UE_LOG(LogTemp, Warning,
					TEXT("[XW] %s 从古神跌回旧日 —— 自爆，还剩 %d 回合。"),
					*God->Name, God->DeathCountdown);
			}

			God->State = After;
		}

		++Changed;
	}

	return Changed;
}

EOracleResult Converse(FGodHandle GodHandle, FPersonHandle ListenerHandle,
	FXWWorld& World, FString& OutText)
{
	OutText.Reset();

	const FGod* God = World.GetGods().Find(GodHandle);
	if (!God) { return EOracleResult::InvalidGod; }
	if (God->State == EGodState::Fallen) { return EOracleResult::GodFallen; }

	if (!World.GetEntities().FindPerson(ListenerHandle))
	{
		return EOracleResult::InvalidListener;
	}

	// ⚠️⚠️ **只有古神能对话**（2026-09-04 用户定：对话是个人的闲聊）。
	//
	//   ⭐ 旧日不是"台词写得少"，是**它说不出人话** ——
	//      这里返回 `NotElder` 而**不是**给一句疯话：
	//   ⚠️ 给疯话的话，「理性程度 = 语言能力」那条设计就被悄悄抹平了 ——
	//      调用方会以为"跟谁都能聊，只是内容不同"，而那不是设计的意思。
	if (God->State != EGodState::Elder)
	{
		return EOracleResult::NotElder;
	}

	// ⭐⭐ **古神就在那儿** —— 不需要献祭窗口，也不用谁付理性。
	OutText = GetGodUtterance(*God, World.GetSimulationStream());
	return EOracleResult::Ok;
}

FOracleOutcome SpeakOracle(FGodHandle GodHandle, FPersonHandle ListenerHandle,
	FXWWorld& World)
{
	FOracleOutcome Out;

	FGod* God = World.GetGods().Find(GodHandle);
	if (!God)
	{
		Out.Result = EOracleResult::InvalidGod;
		return Out;
	}
	if (God->State == EGodState::Fallen)
	{
		Out.Result = EOracleResult::GodFallen;
		return Out;
	}

	// ⚠️⚠️ **神谕是下给整个文明的** —— 无主之神没有下达的对象。
	//    ⭐ 这不是"没人听"，是**这道任务没有承接者**。
	if (!God->PrimaryBeliever.IsSet())
	{
		Out.Result = EOracleResult::NoCivilization;
		return Out;
	}

	FPerson* Listener = World.GetEntities().FindPerson(ListenerHandle);
	if (!Listener)
	{
		Out.Result = EOracleResult::InvalidListener;
		return Out;
	}

	const FDivineStateParams& Params = World.DivineStateParams;

	// ⚠️⚠️ **旧日和古神都要付**（2026-09-04 用户更正）——
	//    ⭐ 免费的是**闲聊**（`Converse`），不是神谕。
	//       我先前实现成"古神免费"，把两件事混成了一件。

	// ⏳ 占位的献祭窗口（M11 换成真的）
	if (!IsSacrificeWindow(World))
	{
		Out.Result = EOracleResult::NoSacrificeWindow;
		return Out;
	}

	// ⚠️ 每隔几次还要一件安抚物
	const bool bNeedsItem = Params.OracleAppeasementEvery > 0
		&& ((God->OracleCount + 1) % Params.OracleAppeasementEvery) == 0;

	// ⚠️⚠️ 2026-09-22：背包已删 —— ⭐ 原先要求**倾听者身上背着**一件，
	//    ⭐⭐ 现在改成从**他文明的库**（首都国库）里取一件。
	//    ⚠️ 只认安抚物那一类：库里还有特质，⭐ 烧掉特质不是这里该干的事。
	TArray<FItemHandle> Vault;
	{
		const FCityHandle Capital = Listener->Civilization.IsSet()
			? World.GetCities().GetCapitalOf(Listener->Civilization)
			: FCityHandle();

		if (Capital.IsSet())
		{
			TArray<FItemHandle> Stock;
			XWItems::GetStoredIn(World, Capital, Stock);
			for (FItemHandle Each : Stock)
			{
				const FItemInstance* It = World.Items.Find(Each);
				const FItemDef* ItDef = It ? XWItems::FindDef(It->DefId) : nullptr;
				if (ItDef && ItDef->Category == XWItems::GetAppeasementCategory())
				{
					Vault.Add(Each);
				}
			}
		}
	}

	if (bNeedsItem && Vault.Num() == 0)
	{
		Out.Result = EOracleResult::NeedsAppeasement;
		return Out;
	}

	// --- ⚠️⚠️ **2026-09-19 语义反转后，倾听的代价改了记账对象** ---
	//
	//   ⭐ 一个人的理性就是他的盒子大小（`ReasonCapacity`），
	//      于是倾听扣的是**盒子本身**：
	//      ⭐⭐ 听过神说话的人，此后能容纳的神性**永久变少**。
	//
	//   ⚠️ 那笔理性**全额回犹格池，神一点都拿不到** ——
	//      ⏳ 神的理性要靠献祭，而那还没做。🔗 H-5。
	//
	//   ⭐ 「听神说话本身就在把世界推向疯狂」这条**没变**：
	//      那笔理性离开了活人，回到了那个正在发疯的池子里。
	//
	//   ⏳⏳ **「扣盒子」是我按新语义推的，不是用户明说的** ——
	//      ⚠️ 备选是"倾听改为消耗神性"或"倾听免费"。
	//      ⭐ 没做成免费，是因为那等于把神谕**不报错地关掉**。
	const float Listen = Params.OracleReasonCost;

	if (Listener->ReasonCapacity < Listen)
	{
		Out.Result = EOracleResult::NotEnoughReason;
		return Out;
	}

	World.GetReasonPool().MoveIntoField(Listener->ReasonCapacity, -Listen);   // float 减法的舍入差额也退回池子
	World.GetReasonPool().Deposit(Listen);

	// ⚠️ 盒子缩小之后，可能已经装不下体内现有的神性了 ——
	//    ⭐ 这不该静默：它正是"为了听一句话把自己听崩"的那个瞬间。
	if (Listener->BoundReason > Listener->ReasonCapacity)
	{
		UE_LOG(LogTemp, Warning,
			TEXT("[XW] %s 听完神谕后理性容量降到 %.1f，而体内已有 %.1f 神性 —— 已超载。"),
			*Listener->Name, Listener->ReasonCapacity, Listener->BoundReason);
	}

	if (bNeedsItem)
	{
		// ⚠️ 安抚物凝固的理性也要还回去 —— 否则它会永远消失在账外。
		// ⭐ M7.6 起走 `XWItems::Destroy` —— ⚠️ 它自己会归还，不用手抄一遍。
		XWItems::Destroy(World, Vault.Last());
	}

	++God->OracleCount;

	// --- ⭐ 产物：说了什么 + 下给谁 + 什么性质的任务 ---
	Out.Result = EOracleResult::Ok;
	Out.Text = GetGodUtterance(*God, World.GetSimulationStream());
	Out.TargetCivilization = God->PrimaryBeliever;
	Out.Disposition = GetOracleDispositionForTier(God->GetLucidityTier());

	// ⏳⏳ **任务载荷是占位的** —— 真正的任务系统在 M11。
	//    ⭐ 但性质三档在这里就已经**分出来了**，M11 接上去就行。
	static const TCHAR* Briefs[(int32)EOracleDisposition::Num] = {
		TEXT("⏳ 去杀。去烧。去把边界推到看不见的地方。"),
		TEXT("⏳ 往那个方向走，别问为什么 —— 我也说不全。"),
		TEXT("⏳ 这件事要做，但**别惊动天上的东西**。慢一点，安静一点。"),
	};
	Out.TaskBrief = Briefs[(int32)Out.Disposition];

	return Out;
}

void GetAvailableTraits(const FXWWorld& World, TArray<FItemHandle>& OutTraits)
{
	// ⭐ M7.6：可抢 = 没人容纳、没人拿着、也不在任何城里
	XWItems::GetLooseTraits(World, OutTraits);
}

} // namespace XWDivineState
