// Copyright Epic Games, Inc. All Rights Reserved.

#include "World/Clamor.h"

#include "Entity/CityRegistry.h"
#include "Entity/DistrictRegistry.h"
#include "Entity/EntityRegistry.h"
#include "Entity/GodRegistry.h"
#include "World/Sequence.h"
#include "World/XWWorld.h"
#include "Core/XWText.h"

const TCHAR* GetClamorSourceName(EClamorSource Source)
{
	switch (Source)
	{
	case EClamorSource::Pantheon:        return XWText::Ptr(TEXT("Enum.EClamorSource.Pantheon"));
	case EClamorSource::Rogue:           return XWText::Ptr(TEXT("Enum.EClamorSource.Rogue"));
	case EClamorSource::QuasiGods:      return XWText::Ptr(TEXT("Enum.EClamorSource.QuasiGods"));
	case EClamorSource::OracleTasks:     return XWText::Ptr(TEXT("Enum.EClamorSource.OracleTasks"));
	case EClamorSource::GodPower:        return XWText::Ptr(TEXT("Enum.EClamorSource.GodPower"));
	case EClamorSource::Sacrifice:       return XWText::Ptr(TEXT("Enum.EClamorSource.Sacrifice"));
	case EClamorSource::Story:           return XWText::Ptr(TEXT("Enum.EClamorSource.Story"));
	case EClamorSource::Protagonist:     return XWText::Ptr(TEXT("Enum.EClamorSource.Protagonist"));
	default:                             return XWText::Ptr(TEXT("Enum.EClamorSource.Default"));
	}
}

bool IsClamorSourceLive(EClamorSource Source)
{
	// ⚠️⚠️ 这几项**现在恒为 0** —— 它们依赖的动作还不存在。
	//
	//   ⭐ 面板据此标出"还没接"：一个读 0 的来源摆在面板上，
	//      比它根本不存在要好 —— 前者是"还没接"，
	//      ⚠️ 后者是"没人记得有这回事"，而那正是这个项目挖出八个休眠件的成因。
	switch (Source)
	{
	case EClamorSource::OracleTasks: // 任务系统 M11
	case EClamorSource::Sacrifice:   // M11
		return false;

	// ⭐⭐ 这两项在 M6.5 接上了：
	//    准神真的有人当了；⭐ 而「动用神力」就是**准神展开神话形态**。
	case EClamorSource::QuasiGods:
	case EClamorSource::GodPower:
		return true;

	default:
		return true;
	}
}

namespace XWClamor
{

/**
 * ⭐ 神的存在本身就吵。
 *
 * ⚠️⚠️ 「神多 + 准神多 → 水位抬高」是 M6.1 就记下的老待办 ——
 *    ⭐ 这里终于接上。⚠️ 而它同时兑现了 L5-1 那句
 *       「准神上限是**天花板，不是预期值**」：
 *       ⭐ 真正拦住你的不是名额，是**你养不起那么多响动**。
 */
static float ComputePantheonClamor(const FXWWorld& World, const FClamorParams& Params)
{
	float Total = 0.0f;

	const FOuterGodParams& OuterParams = World.OuterGodParams;

	World.GetGods().ForEachGod(
		[&Total, &Params, &OuterParams](FGodHandle, const FGod& God)
		{
			// ⚠️ 犹格是玩家自己，不算进"吵醒阿撒托斯"的账
			if (God.bIsPlayerGod || !God.IsAlive()) { return; }

			// ⭐⭐ 它**在哪儿**决定它吵多大（M6.6）：
			//
			// ```
			// Beyond   ×0      ⚠️ 还没到
			// Star     ×0.35   ⭐ 挂在天上
			// ```
			// ⚠️⚠️ 原先还有 `Walking ×1`（落地行走），2026-09-19 随化身删除。
			//    ⏳ 于是 0.35 这个"折扣"**没有了参照物**，数值待重定。
			const float Scale = XWOuterGods::GetClamorScale(God, OuterParams);
			if (Scale <= 0.0f) { return; }

			Total += Params.PerLivingGod * Scale;

			// ⭐ 古神比沉睡的旧日吵得多。
			//
			// ⚠️ 这一项**不乘** `Scale` —— ⭐ 它说的是"清醒到什么程度"，
			//    而 Scale 说的是"在哪儿"，两条尺子别叠在一起。
			if (God.State == EGodState::Elder) { Total += Params.PerElderGod; }

			// ⚠️⚠️ **拒绝交涉**的外神（M6.6）——
			//    ⭐ 谈崩是要付账的，否则交涉不值得费劲。
			//
			// ⚠️ 原先还要求它**落地行走**，2026-09-19 那个条件没有了对象，
			//    ⭐ 现在只看标记本身。⏳ 谈崩的后果整体待重新设计。
			if (God.bDefiant)
			{
				Total += Params.PerDefiantGod;
			}
		});

	return Total;
}

/** ⭐ 失控者 —— 系统 B 已经在跑 */
static float ComputeRogueClamor(const FXWWorld& World, const FClamorParams& Params)
{
	int32 Count = 0;
	World.GetEntities().ForEachPerson(
		[&Count](FPersonHandle, const FPerson& Person)
		{
			if (Person.bRogue) { ++Count; }
		});

	return Count * Params.PerRogue;
}

/** ⭐ 准神 —— M6.5 起真的有人能当了 */
static float ComputeQuasiGodClamor(const FXWWorld& World, const FClamorParams& Params)
{
	int32 Count = 0;
	World.GetEntities().ForEachPerson(
		[&Count](FPersonHandle, const FPerson& Person)
		{
			if (Person.Rank == ESequenceRank::QuasiGod) { ++Count; }
		});

	return Count * Params.PerQuasiGod;
}

void TickClamor(FXWWorld& World)
{
	const FClamorParams& Params = World.ClamorParams;
	FClamor& Clamor = World.Clamor;

	Clamor.bAwakeningSignal = false;

	// --- ① 重算各来源 ---
	//
	//   ⚠️ **每回合全量重算，不做增量。**
	//      ⭐ 响动的来源是"当前世界有多少神迹、多少神、多少失控者"这类**存量**，
	//         增量维护要在十几处埋加减，⚠️ 漏一处就是永久偏差，而且不报错。
	float* By = Clamor.BySource;
	By[(int32)EClamorSource::Pantheon]        = ComputePantheonClamor(World, Params);
	By[(int32)EClamorSource::Rogue]           = ComputeRogueClamor(World, Params);
	By[(int32)EClamorSource::QuasiGods]      = ComputeQuasiGodClamor(World, Params);

	// ⭐⭐ 动用神力 = **准神展开神话形态** + **打架**（M6.5 / M7.3）。
	//    ⚠️ 形态那一半同时烧他自己的理性 —— 在 `XWSequence::TickMythicForms` 里。
	//
	//   ⚠️⚠️ 打架是**流量**，不是存量：⭐ 一场仗吵一回合，
	//      所以它攒在 `World.PendingCombatClamor` 上，⭐ 这里取走后清零。
	//      ⚠️ 直接写进 BySource 的话，下一回合全量重算会把它抹掉，
	//         ⭐ 而**地板**（历史最高 × FloorRatio）已经替它记住了 ——
	//            ⭐⭐ 一场神话形态的大战会**永久抬高世界的下限**。
	//
	//   ⏳ 分档（用户定）：圣徒以下微乎其微，圣徒/天使/准神也不多，
	//      ⭐⭐ **神话形态会比较多** —— 于是响动第一次有了「谁在打」的分辨率。
	By[(int32)EClamorSource::GodPower] =
		XWSequence::TickMythicForms(World) + World.PendingCombatClamor;
	World.PendingCombatClamor = 0.0f;
	By[(int32)EClamorSource::Story] = World.PendingStoryClamor;   // 剧情的后果（A-3g），同样是流量
	World.PendingStoryClamor = 0.0f;
	By[(int32)EClamorSource::Protagonist] = World.PendingProtagonistClamor;   // 主角的能力与归来（C-1c），同样是流量
	World.PendingProtagonistClamor = 0.0f;

	// ⏳ 其余两项（神谕任务 / 献祭）的动作还不存在 —— 保持 0。
	//    ⚠️ 别在这里写个假公式凑数：⭐ 那会让"它已经接上了"变成一句假话。

	float Inflow = 0.0f;
	for (float Value : Clamor.BySource) { Inflow += Value; }

	// --- ② 汇总 ---
	//
	//   ⚠️⚠️ **累积器的语义是"存量"而不是"流量"**：
	//      各来源算出来的是"此刻世界有多吵"，直接设值，不是往里加。
	//      ⭐ 累加的话，一个神迹建了十回合就会被算十次。
	Clamor.Level.Value = Inflow;

	// --- ③ 回落 ---
	//
	//   ⚠️ 回落放在汇总**之后** —— ⭐ 顺序反了的话，
	//      这一回合刚产生的响动会先被削一刀，
	//      表现为"建了神迹但水位没怎么涨"，而那很难查。
	//
	//   ⏳ 注意：来源是全量重算的，所以回落此刻只影响"平滑"而非"消减" ——
	//      ⚠️ 真正能压低水位的是**拆掉神迹、救回失控者**这类动作。
	//      ⭐ 这一点要在面板上说清楚，否则玩家会以为等着就能降。

	// --- ④ 记录历史最高，并夹住地板 ---
	//
	//   ⭐⭐ 「可以降低，但**永远回不到 0**」（L1-4；2026-09-04 用户定：甲）。
	//      ⚠️ 地板 = 历史最高 × FloorRatio ——
	//      ⭐ **吵过就再也静不下来**：每一次放纵都在永久抬高你的下限。
	Clamor.PeakLevel = FMath::Max(Clamor.PeakLevel, Clamor.Level.Value);
	Clamor.Level.Value = FMath::Max(Clamor.Level.Value, Clamor.GetFloor(Params));

	// --- ⑤ 持续越界 ---
	//
	//   ⚠️⚠️ 苏醒**不是累积总量触发**，是「**持续**高过阈值一段时间」（L1-4）。
	//      ⭐ 这个区别决定了玩家有没有"把水位压下去"这个可行目标 ——
	//         只增的进度条里，做什么都只是推迟。
	Clamor.Level.Threshold = Params.Threshold;
	Clamor.Level.DecayPerTurn = Params.DecayPerTurn;

	if (Clamor.Level.IsOver())
	{
		++Clamor.SustainedTurns;

		if (Clamor.SustainedTurns >= FMath::Max(1, Params.SustainedTurnsToSignal))
		{
			// ⏳ **只发信号，不做事**（2026-09-04 用户定）——
			//    ⚠️ 外神降临是 M6.6，阿撒托斯苏醒是结局（M12）。
			//    ⭐ 谁来接是后面的事，这里只保证信号真的发得出来。
			Clamor.bAwakeningSignal = true;
		}
	}
	else
	{
		// ⚠️ **连续**，所以一掉下去就清零 —— 不是累计
		Clamor.SustainedTurns = 0;
	}
}

float GetLoyaltyPressure(const FXWWorld& World)
{
	const FClamorParams& Params = World.ClamorParams;
	const float Threshold = FMath::Max(1.0f, Params.Threshold);

	// ⭐⭐ 「末日的低语让所有人都不安」（L1-4）——
	//    ⚠️ 这是 M5.4 留下的钩子，在 M6.4 之前**恒为 0**。
	//
	//   ⭐ 按水位相对阈值的比例给压力，而不是按绝对值：
	//      ⚠️ 按绝对值的话，调阈值会连带把忠诚度也调乱。
	return World.Clamor.GetLevel() / Threshold * Params.LoyaltyPressurePerThreshold;
}

} // namespace XWClamor
