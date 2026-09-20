// Copyright Epic Games, Inc. All Rights Reserved.

#include "World/OuterGods.h"

#include "World/Chronicle.h"
#include "Entity/CityRegistry.h"
#include "Entity/EntityRegistry.h"
#include "Entity/GodRegistry.h"
#include "Entity/PersonTypes.h"
// ⚠️ `Movement/MapOccupancy.h` 与 `Movement/MovementRules.h` 已移除
//    （2026-09-19）：只有找谈崩落脚点那段用得到，⭐ 而那段随化身删了。
#include "World/Clamor.h"
#include "World/Pantheon.h"
#include "World/XWWorld.h"

const TCHAR* GetYogPowerUseName(EYogPowerUse Use)
{
	switch (Use)
	{
	case EYogPowerUse::Banish: return TEXT("驱逐");
	default:                   return TEXT("未知用途");
	}
}

const TCHAR* GetBarrierLiftReasonName(EBarrierLiftReason Reason)
{
	switch (Reason)
	{
	case EBarrierLiftReason::None:          return TEXT("还立着");
	case EBarrierLiftReason::FirstElderGod: return TEXT("首位古神诞生");
	case EBarrierLiftReason::FallbackEra:   return TEXT("兜底时代到了");
	default:                                return TEXT("未知原因");
	}
}

const TCHAR* GetExpulsionName(EExpulsion Kind)
{
	switch (Kind)
	{
	case EExpulsion::Banish:    return TEXT("驱逐");
	case EExpulsion::Intercept: return TEXT("拦截");
	default:                    return TEXT("未知手段");
	}
}

const TCHAR* GetExpulsionResultName(EExpulsionResult Result)
{
	switch (Result)
	{
	case EExpulsionResult::Done:          return TEXT("成功");
	case EExpulsionResult::NoSuchGod:     return TEXT("没有这位神");
	case EExpulsionResult::NotUnlocked:   return TEXT("实力不够");
	case EExpulsionResult::NoYogPower:    return TEXT("犹格之力已用尽");
	case EExpulsionResult::WrongPresence: return TEXT("它不在能被这么处置的位置上");
	case EExpulsionResult::NoAttackers:   return TEXT("没带人去");
	case EExpulsionResult::AttackFailed:  return TEXT("打输了 —— 它还站在那儿");
	default:                              return TEXT("未知结果");
	}
}


namespace XWOuterGods
{

/** ⭐ 可替换的判定器 —— ⏳ 空的话走下面的占位实现 */
static FNegotiationJudge GNegotiationJudge;

void SetNegotiationJudge(FNegotiationJudge Judge)
{
	GNegotiationJudge = MoveTemp(Judge);
}

float GetClamorScale(const FGod& God, const FOuterGodParams& Params)
{
	switch (God.Presence)
	{
	case EGodPresence::Beyond:
		// ⚠️ 还在地图之外 —— ⭐ 它还没开始吵。
		//    （⏳ 「逼近本身也让人不安」是个好设计，但那是**征兆**，
		//       该有自己的来源项，不该混进"神的存在"里。）
		return 0.0f;

	case EGodPresence::Star:
	default:
		// ⭐ 挂在天上 —— ⚠️⚠️ 2026-09-19 起这是唯一的"到了"。
		//
		//   ⏳⏳ `StarClamorRatio` **没有参照物**：⭐ 它是个折扣，
		//      ⚠️ 但没有"全额"可打折 —— 现在只是"一个小于 1 的系数"，
		//      **数值待重定**。🔗 H-1
		//   ⚠️ 别擅自改成 1.0：那会把整条响动曲线抬起来，是平衡改动。
		return FMath::Clamp(Params.StarClamorRatio, 0.0f, 1.0f);
	}
}

int32 CountAngelKings(const FXWWorld& World)
{
	int32 Count = 0;
	World.GetEntities().ForEachPerson(
		[&Count](FPersonHandle, const FPerson& Person)
		{
			if (Person.Rank == ESequenceRank::AngelKing) { ++Count; }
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
		//    天使之王，⚠️ 而它能做的只有驱逐。
		//    ⭐ 所以驱逐不看天使之王数量，只看犹格之力还剩几次。
		return true;

	case EExpulsion::Intercept:
		return CountAngelKings(World) >= Params.AngelKingsToIntercept;

	default:
		return false;
	}
}

/**
 * ⭐ 这位新神与**场上已有的神**平均有多合得来。
 *
 * ⚠️⚠️ 刻意**不用与犹格的耦合度**：犹格万能兼容，那个数恒为 1 ——
 *    ⭐ 用它的话判定看上去在算，其实是个常数。
 *
 * ⭐ 用「邻居合不合得来」还有一层意思：
 *    这地方已经住着一群东西，新来的那位要不要留下，
 *    ⚠️ 一半取决于**它和它们处不处得来**，而不只是它和你。
 */
static float AverageCouplingWithField(FGodHandle NewcomerHandle, const FXWWorld& World)
{
	const FGod* Newcomer = World.GetGods().Find(NewcomerHandle);
	if (!Newcomer) { return 0.5f; }

	float Sum = 0.0f;
	int32 Count = 0;

	World.GetGods().ForEachGod(
		[&](FGodHandle Handle, const FGod& Other)
		{
			if (Handle == NewcomerHandle) { return; }

			// ⚠️ 犹格不算（恒为 1，会把平均值顶上去）；
			//    ⚠️ 场外的和已陨落的也不算 —— 它们不在"这地方"。
			if (Other.bIsPlayerGod) { return; }
			if (Other.Presence == EGodPresence::Beyond) { return; }
			if (!Other.IsAlive()) { return; }

			Sum += XWPantheon::GetCoupling(*Newcomer, Other, World.PantheonParams);
			++Count;
		});

	// ⚠️ 场上一位神都没有时返回中性值 —— ⭐ 不是 0：
	//    0 会让"世界空无一人"变成最难谈的局面，那说不通。
	return (Count > 0) ? (Sum / (float)Count) : 0.5f;
}

/** ⏳ 占位判定（2026-09-05 用户定：先做占位 + 留接口） */
static FNegotiationOutcome DefaultJudge(FGodHandle GodHandle, FXWWorld& World)
{
	FNegotiationOutcome Outcome;

	const FGod* God = World.GetGods().Find(GodHandle);
	if (!God) { return Outcome; }

	const FOuterGodParams& Params = World.OuterGodParams;

	const float Lucidity = FMath::Clamp(God->GetLucidity(), 0.0f, 1.0f);
	const float Coupling = AverageCouplingWithField(GodHandle, World);

	// ⚠️ 阈值为 0 的参数配置下不要除零 —— ⭐ 那种配置是允许的（关掉响动）
	const float Threshold = FMath::Max(World.ClamorParams.Threshold, KINDA_SMALL_NUMBER);
	const float ClamorRatio = World.Clamor.GetLevel() / Threshold;

	const float Raw =
		  Params.NegotiateBase
		+ Params.NegotiateLucidityWeight * Lucidity
		+ Params.NegotiateCouplingWeight * (Coupling - 0.5f)
		- Params.NegotiateClamorWeight   * ClamorRatio;

	Outcome.Chance = FMath::Clamp(Raw,
		Params.NegotiateMinChance, Params.NegotiateMaxChance);

	// ⚠️ 用模拟流 —— ⭐ 同种子必出同一局
	Outcome.Roll = World.GetSimulationStream().GetFraction();
	Outcome.bAccepted = (Outcome.Roll < Outcome.Chance);

	// ⭐ 把三项分别写出来 —— ⚠️ 只给一个成功率的话，
	//    调参的人看不出到底是"它太疯"还是"世界太吵"。
	Outcome.Note = FString::Printf(
		TEXT("⏳占位判定：清醒 %.2f / 邻居耦合 %.2f / 响动 %.2f → 成功率 %.0f%%（掷 %.2f）"),
		Lucidity, Coupling, ClamorRatio, Outcome.Chance * 100.0f, Outcome.Roll);

	return Outcome;
}

FNegotiationOutcome Negotiate(FGodHandle God, FXWWorld& World)
{
	// ⭐ 装了判定器就用它 —— ⏳ M10 接 LLM 时只换这一处
	if (GNegotiationJudge)
	{
		return GNegotiationJudge(God, World);
	}
	return DefaultJudge(God, World);
}

FNegotiationOutcome Arrive(FGodHandle GodHandle, FXWWorld& World)
{
	FNegotiationOutcome Outcome;

	FGod* God = World.GetGods().Find(GodHandle);
	if (!God || God->Presence != EGodPresence::Beyond) { return Outcome; }

	// --- ⭐⭐ 屏障立着的时候，**不谈** ---
	//
	//   > 用户原话：「把外神**阻拦在天空**，算是新手保护期」
	//
	//   ⭐ 「阻拦在天空」字面上就是星辰态：到得了，落不了地。
	//   ⚠️ 所以屏障做的事 = **无条件强制谈成**，而不是"谈判加成"。
	//
	//   ⭐⭐ 这也是前期唯一说得通的做法：刚到的外神清醒度**恒为 0**
	//      （从没人信过它），⚠️ 真去谈，八成会崩。
	if (IsBarrierUp(World))
	{
		God->Presence = EGodPresence::Star;
		God->bDefiant = false;

		Outcome.bAccepted = true;
		Outcome.Chance = 1.0f;
		Outcome.Note = FString::Printf(
			TEXT("⭐ 犹格的屏障挡住了 %s —— 它只能挂在天空（⚠️ 未经交涉）"),
			*God->Name);
		return Outcome;
	}

	Outcome = Negotiate(GodHandle, World);

	// ⚠️ Negotiate 可能改动世界（判定器是外部装的），所以重新取一次
	God = World.GetGods().Find(GodHandle);
	if (!God) { return Outcome; }

	// ⚠️⚠️ **谈成谈崩，它都只能挂在天上**（用户定：神不落地）。
	//
	//   ⚠️⚠️ **两条路只差一个 `bDefiant` 标记** ——
	//      ⏳ 谈崩**没有后果**，待重新设计。🔗 H-2
	//      ⭐ 标记本身照旧记下来：它还有两个消费者 ——
	//         响动里的「拒绝交涉」那一项，以及「驱逐之后它会回来，
	//         而回来的是同一位神」。
	God->Presence = EGodPresence::Star;
	God->bDefiant = !Outcome.bAccepted;

	return Outcome;
}


// ---------------------------------------------------------------------------
// ⭐⭐ 犹格的屏障（M6.6-R）
// ---------------------------------------------------------------------------

bool IsBarrierUp(const FXWWorld& World)
{
	return World.YogBarrier.bActive;
}

/** ⭐ 全球最高时代 —— ⚠️ 屏障是犹格立的，看的是**世界整体**走到哪儿了 */
static int32 GetHighestEra(const FXWWorld& World)
{
	int32 Highest = 0;
	World.GetEntities().ForEachCivilization(
		[&Highest](FCivilizationHandle, const FCivilization& Civ)
		{
			Highest = FMath::Max(Highest, Civ.Progress.Era);
		});
	return Highest;
}

bool TickBarrier(FXWWorld& World)
{
	FYogBarrier& Barrier = World.YogBarrier;
	if (!Barrier.bActive) { return false; }

	EBarrierLiftReason Reason = EBarrierLiftReason::None;

	// --- ⭐⭐ 主触发：首位古神诞生 ---
	//
	//   用户给的理由：这时地面有能力抗衡外神了 ——
	//   ⭐ **犹格 + 古神 + 即将到来的天使之王**。
	World.GetGods().ForEachGod(
		[&Reason](FGodHandle, const FGod& God)
		{
			if (Reason != EBarrierLiftReason::None) { return; }

			// ⚠️ 犹格本来就是古神 —— ⭐ 它不算数，
			//    否则屏障第一回合就撤了，而且不会有人发现是这个原因。
			if (God.bIsPlayerGod) { return; }

			if (God.State == EGodState::Elder)
			{
				Reason = EBarrierLiftReason::FirstElderGod;
			}
		});

	// --- ⏳ 兜底：全球最高时代到了 ---
	//
	//   ⚠️⚠️ 没有这一条的话，一局里要是没人被养到古神，
	//      **屏障永不撤、外神永远进不来** —— ⭐ 局面卡死且不报错。
	if (Reason == EBarrierLiftReason::None
		&& GetHighestEra(World) >= (int32)Barrier.FallbackEra)
	{
		Reason = EBarrierLiftReason::FallbackEra;
	}

	if (Reason == EBarrierLiftReason::None) { return false; }

	Barrier.bActive = false;
	Barrier.bLifted = true;
	Barrier.LiftedTurn = World.GetTurnManager().GetCurrentTurn();

	// ⚠️⚠️ 措辞是**撤去**，不是破碎（用户定）——
	//    ⭐ 这是犹格的一次主动决策：**堵不如疏**。
	//       ⭐ 它正好把世界观里那句「犹格**默许**极少数外神降临地球」落到了实处。
	UE_LOG(LogTemp, Log,
		TEXT("[XW] ⭐⭐ 第 %d 回合，犹格**撤去**了屏障（%s）—— 堵不如疏。"),
		Barrier.LiftedTurn, GetBarrierLiftReasonName(Reason));

	// ⭐⭐ M8.5：进编年史 —— ⚠️ 这是全局节奏的分界点
	{
		FChronicleEntry Entry;
		Entry.Kind = EChronicleKind::BarrierLifted;
		Entry.SubjectName = GetBarrierLiftReasonName(Reason);
		XWChronicle::Note(World, MoveTemp(Entry));
	}

	return true;
}

int32 TickApproach(FXWWorld& World)
{
	const FOuterGodParams& Params = World.OuterGodParams;

	// ⭐⭐ 响动推高逼近速度 —— ⚠️ 世界越吵，外神来得越快
	const float Threshold = FMath::Max(World.ClamorParams.Threshold, KINDA_SMALL_NUMBER);
	const float ClamorRatio = FMath::Max(0.0f, World.Clamor.GetLevel() / Threshold);
	const float Speed = Params.BaseApproachPerTurn
		* (1.0f + Params.ClamorApproachScale * ClamorRatio);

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


/**
 * ⭐⭐ 打一场「人对神」的仗，⚠️ 打赢了就让它陨落。
 *
 * ⭐ 弑神者 = **打出最后一击的那个人**（2026-09-07 用户认可）——
 *    ⚠️ `FCombatBlow` 每一下都记了攻击者，⭐ 现成，不用另存。
 *
 * ⚠️⚠️ 顺序要紧：**先 `ReleaseOnFall`，再 `KillPerson`** ——
 *    ⭐ 释放读的是 `God->Divinity`，⚠️ 而替身死了之后神性的去处就变了。
 *
 * 【⚠️⚠️ 2026-09-19：唯一的调用方是「拦截」】
 *
 *   ⭐ 原先还有「消灭」——打它站在地上的化身。⚠️ 化身删除后那条路整个没了。
 *   ⭐⭐ 现在传进来的 `TargetHandle` 只可能是 `Intercept` 造的**临时场外替身**：
 *      一个 `Rank = God` 的 `FPerson`，不碰地图、不占格、打完就删。
 *   ⏳ 神的新死法待设计（用户 2026-09-19：「神会死，会有其他的设计」）——
 *      ⚠️ 到时候这个函数大概率要跟着换，别把它当成稳定接口。
 *
 * @return 打赢了没有
 */
static bool SlayGod(FGodHandle GodHandle, FPersonHandle TargetHandle,
	const TArray<FPersonHandle>& Attackers, FXWWorld& World)
{
	TArray<FPersonHandle> Defenders;
	Defenders.Add(TargetHandle);

	const FBattleResult Battle =
		XWCombat::ResolveBattleBetween(World, Attackers, Defenders);

	if (!Battle.bResolved || !Battle.bAttackerWon) { return false; }

	// --- ⭐⭐ 弑神者 = 最后一击 ---
	FPersonHandle Slayer;
	for (int32 Index = Battle.Blows.Num() - 1; Index >= 0; --Index)
	{
		const FCombatBlow& Blow = Battle.Blows[Index];
		if (Blow.Defender == TargetHandle && Blow.bDowned)
		{
			Slayer = Blow.Attacker;
			break;
		}
	}

	// ⚠️ 兜底：⭐ 没找到"击倒"那一下就取最后一次挥击的人
	if (!Slayer.IsSet() && Battle.Blows.Num() > 0)
	{
		Slayer = Battle.Blows.Last().Attacker;
	}

	// --- ⭐⭐ 那 1/3 神性第一次真的发出去 ---
	//
	//   ⚠️⚠️ `ReleaseOnFall` 的 `Slayer` 参数从 M6.7 起就留着，
	//      ⭐ 而**没有任何生产代码传过它** —— 那 1/3 一直并入散落。
	XWDivinityLedger::ReleaseOnFall(GodHandle, World, Slayer);

	// ⭐ 化身死了 —— ⚠️ 它身上要是带着特质，会转给弑神者
	World.KillPerson(TargetHandle, Slayer);

	if (FGod* God = World.GetGods().Find(GodHandle))
	{
		// ⚠️ 神**陨落**，不是删掉 —— ⭐ 神是一等实体，陨落也是一种在场
		God->State = EGodState::Fallen;

		const FPerson* Killer = World.GetEntities().FindPerson(Slayer);
		UE_LOG(LogTemp, Log,
			TEXT("[XW] ⭐⭐⭐ %s **陨落了** —— 弑神者：%s。"),
			*God->Name, Killer ? *Killer->Name : TEXT("（无）"));

		// ⭐⭐⭐ M8.5：进编年史 —— ⚠️ 靶子里的「神死」，历史里最重的一条
		{
			FChronicleEntry Entry;
			Entry.Kind = EChronicleKind::GodFell;
			Entry.God = GodHandle;
			Entry.SubjectName = God->Name;
			Entry.Person = Slayer;
			Entry.OtherName = Killer ? Killer->Name : FString();
			Entry.Amount = God->Divinity;
			XWChronicle::Note(World, MoveTemp(Entry));
		}
	}

	return true;
}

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

		// ⚠️⚠️ **整局九次**（用户定）—— ⭐ 而且这本账不只驱逐在用
		if (!World.YogPower.CanSpend()) { return EExpulsionResult::NoYogPower; }
		++World.YogPower.Used;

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

		// ⚠️ 动用神力是要付账的 —— ⭐ 走「动用神力」那一项
		World.Clamor.Level.Value += Params.BanishClamor;
		World.Clamor.PeakLevel = FMath::Max(World.Clamor.PeakLevel,
			World.Clamor.Level.Value);

		return EExpulsionResult::Done;
	}

	// ⚠️⚠️ **没有「杀死一位神」这个手段** —— ⭐ 驱逐赶得走它，但赶不掉它。
	//    ⏳ 神会死，但会是另一套设计。🔗 H-4

	case EExpulsion::Intercept:
	{
		// ⭐⭐ 拦截 = **在地球外解决** —— ⚠️ 所以它必须还在场外
		if (God->Presence != EGodPresence::Beyond)
		{
			return EExpulsionResult::WrongPresence;
		}

		if (Attackers.Num() == 0) { return EExpulsionResult::NoAttackers; }

		// --- ⭐⭐ **抽象战**（2026-09-07 用户定：甲）---
		//
		//   ⚠️⚠️ 地球外**没有地图、没有格子** —— ⭐ 所以这一场不能走
		//      按格子收人的 `ResolveBattle`。
		//   ⭐ 造一个**临时的场外化身**，直接丢给 `ResolveBattleBetween`，
		//      ⚠️ 全程不碰地图、不碰占位索引。
		//   ⚠️ 它的理性是 0（只有容量），⭐ 所以造/删都不动犹格的池子。
		FPerson Phantom;
		Phantom.Name = God->Name;
		Phantom.Rank = ESequenceRank::God;
		Phantom.ReasonCapacity = God->Reason;
		Phantom.State = EPersonState::InCity;   // ⚠️ 不落地 —— 它在天上

		// --- ⭐⭐⭐ 2026-09-20：**把神的面板真的搬上来**（🔗 H-54）---
		//
		//   ⚠️⚠️ 在这之前这两行**不存在** —— ⭐ 替身的四维默认全 0、
		//      神性默认 `FPerson::BoundReason = 10`，于是：
		//
		//      力量 0  →  `ComputeAttackDamage` 第一行 `return 0`  →  **零伤害**
		//      耐力 0  →  完全不减伤
		//      神性 10 →  兵力 10，⚠️ 主伤害那一头也几乎没有
		//
		//      ⭐⭐ 合起来就是那句「**2100 血、零伤害的靶子**」。
		//
		//   ⭐ 现在两样都从 `FGod` 上取：四维是按途径份额算的
		//      （克苏鲁智力型、达贡耐力型…），神性是内容表给的 6000~9000。
		Phantom.Attributes = God->Attributes;

		// ⚠️ 兵力 = 神性（H-52），⭐ 而 `GetStatsFor` 还会与
		//    `GetDivinityCeilingForRank(God)` 取小 —— ⭐⭐ 那一档已经
		//    放开到 9000，所以这里**不会再被静默砍到 2100**。
		Phantom.BoundReason = God->Divinity;

		const FPersonHandle PhantomHandle =
			World.GetEntities().AddUnaffiliatedPerson(MoveTemp(Phantom));

		if (!PhantomHandle.IsSet()) { return EExpulsionResult::AttackFailed; }

		const bool bWon = SlayGod(GodHandle, PhantomHandle, Attackers, World);

		// ⚠️ 打输了要把临时化身**收回去**，⭐ 别在世界上留一个幽灵
		//    （打赢的话 `SlayGod` 已经把它 `KillPerson` 掉了）
		if (!bWon)
		{
			World.GetEntities().RemovePerson(PhantomHandle);
			return EExpulsionResult::AttackFailed;
		}

		return EExpulsionResult::Done;
	}

	default:
		return EExpulsionResult::WrongPresence;
	}
}


int32 TickGodHunt(FXWWorld& World)
{
	if (!World.bAIGodHunt) { return 0; }

	const FOuterGodParams& Params = World.OuterGodParams;

	// --- ⭐ 先收齐这一回合**打得动神**的人 ---
	//
	//   ⏳ 判据极简（占位）：⭐ 天使之王与天使 —— ⚠️ 凡人堆再多也没用，
	//      而让凡人送死会把长跑变成一场屠杀。
	//   ⚠️ 按槽位序遍历 —— ⭐ 确定性。
	TArray<FPersonHandle> Hunters;
	World.GetEntities().ForEachPerson(
		[&Hunters](FPersonHandle Handle, const FPerson& Person)
		{
			if (!Person.IsStanding() || Person.bRogue) { return; }
			if (Person.IsAvatar()) { return; }   // ⚠️ 神不打神

			if (Person.Rank >= ESequenceRank::Angel) { Hunters.Add(Handle); }
		});

	if (Hunters.Num() == 0) { return 0; }

	// --- ⭐ 目标：⚠️ 按槽位序 ---
	//
	//   ⭐ 神都在天上，⚠️ 所以对付它们**只剩拦截这一条**。
	TArray<FGodHandle> Targets;
	World.GetGods().ForEachGod(
		[&Targets](FGodHandle Handle, const FGod& God)
		{
			if (God.bIsPlayerGod) { return; }
			if (God.State == EGodState::Fallen) { return; }

			// ⚠️ 有信徒的神**不打** —— ⭐ 那是别人的神，
			//    ⏳ 打它属于宗教战争，🔗 那要等 L6 外交。
			if (God.BelieverCivilization.IsSet()) { return; }

			if (God.Presence != EGodPresence::Beyond
				|| !God.PantheonPosition.IsNearlyZero())
			{
				Targets.Add(Handle);
			}
		});

	int32 Slain = 0;

	for (FGodHandle Handle : Targets)
	{
		const FGod* God = World.GetGods().Find(Handle);
		if (!God || God->State == EGodState::Fallen) { continue; }

		// ⚠️⚠️ **只剩拦截**（2026-09-19，见上面那段说明）。
		//    ⭐ 而拦截**只能打场外的神** —— 已经到了天上的够不着。
		//    ⏳ 「怎么对付一位挂在天上的神」随神的新死法一起设计。
		if (God->Presence != EGodPresence::Beyond) { continue; }

		const EExpulsion Kind = EExpulsion::Intercept;

		if (!IsUnlocked(Kind, World)) { continue; }

		// --- ⏳ 打得过才打（占位）---
		//
		//   ⚠️ 用**攻击力总和**粗略比。
		//   ⚠️⚠️ 打输了是要死人的（`SlayGod` 走真演算器）——
		//      ⭐ 所以这条线宁可保守。
		float MyPower = 0.0f;
		for (FPersonHandle Who : Hunters)
		{
			if (const FPerson* Person = World.GetEntities().FindPerson(Who))
			{
				MyPower += XWCombat::GetStatsFor(*Person, World.CombatParams).Attack;
			}
		}

		// ⚠️⚠️ 这个数与新尺子（猎手的力量 ≈ 1~35）**差一个数量级** ——
		//    ⭐⭐ 于是这条判据实际是「**永远猎不了神**」。
		//    ⚠️ 真打起来更糟：神的临时替身没有四维，是个 2100 血、**零伤害**的靶子。
		//    🔗 H-54（神的战斗面板）。⚠️ 这条路现在根本不跑 —— 猎神要 AI。
		const float TheirPower = GetGodCombatPowerPlaceholder();

		// --- ⭐⭐⭐ M8.3-7：收编 ⑦ 猎神 —— ⚠️ 与开战同一个判据 ---
		//
		//   ⭐ 中性战略下线还是 `GodHuntPowerRatio`（1.2）；
		//      ⭐⭐ 备战时敢打 —— ⚠️ 而靶子里的「神死 ≥ 3」只有这条路。
		//
		//   ⏳ 猎神队是**跨文明**收的（所有文明的天使以上），
		//      ⚠️ 所以这里拿**第一个猎手的文明**当决策方 —— ⭐ 占位，
		//      🔗 真正的「谁发起这场狩猎」要等 L6 外交。
		FCivilizationHandle HuntCiv;
		if (const FPerson* Lead = World.GetEntities().FindPerson(Hunters[0]))
		{
			HuntCiv = Lead->Civilization;
		}

		// ⚠️ 判据只有**纯战力比** —— ⭐「该不该猎」那个决定要 AI（🔗 H-53）。
		(void)HuntCiv;
		if (TheirPower > 0.0f
			&& MyPower < TheirPower * Params.GodHuntPowerRatio)
		{
			continue;
		}

		if (Expel(Handle, Kind, World, Hunters) == EExpulsionResult::Done)
		{
			++Slain;
		}

		// ⚠️ 一回合只打一位 —— ⭐ 打完这一场，队伍多半已经残了
		break;
	}

	return Slain;
}

} // namespace XWOuterGods
