// Copyright Epic Games, Inc. All Rights Reserved.

#include "World/Persona.h"

#include "Entity/CivilizationTypes.h"
#include "Entity/EntityRegistry.h"
#include "World/ReasonPool.h"
#include "World/XWWorld.h"
#include "Core/XWText.h"

const TCHAR* GetPersonaContestName(EPersonaContest Kind)
{
	switch (Kind)
	{
	case EPersonaContest::Temptation: return XWText::Ptr(TEXT("Enum.EPersonaContest.Temptation"));
	case EPersonaContest::Debate:     return XWText::Ptr(TEXT("Enum.EPersonaContest.Debate"));
	case EPersonaContest::Domination: return XWText::Ptr(TEXT("Enum.EPersonaContest.Domination"));
	default:                          return TEXT("?");
	}
}

namespace XWPersona
{

/** ⭐ 可替换的判定器 —— ⚠️ 空 = 用下面那套占位掷骰 */
static FPersonaJudge GJudge;

void SetJudge(FPersonaJudge Judge)
{
	GJudge = MoveTemp(Judge);
}

FPersonaStats GetStats(const FXWWorld& World, FPersonHandle Who)
{
	FPersonaStats Stats;

	const FPerson* Person = World.GetEntities().FindPerson(Who);
	if (!Person) { return Stats; }

	Stats.Reason = Person->ReasonCapacity;
	Stats.Divinity = Person->GetHeldDivinity();

	// ⚠️ 信仰是**文明级**的 —— ⭐ 一个人背后有多少信仰，就是他的文明有多少。
	//    ⏳ 占位：无归属的人信仰为 0（⚠️ 外神化身、流浪者都靠另两项）。
	if (const FCivilization* Civ =
		World.GetEntities().FindCivilization(Person->Civilization))
	{
		Stats.Faith = Civ->Treasury.Get(EYieldType::Faith);
	}

	// ⭐ 序列是**量级**，不是第四个数值 —— ⚠️ 它给三项一起乘
	Stats.RankScale = FMath::Pow(
		FMath::Max(1.0f, World.PersonaParams.RankScalePerRank),
		(float)(int32)Person->Rank);

	return Stats;
}

float Score(const FPersonaStats& Stats, EPersonaContest Kind,
	const FPersonaParams& Params)
{
	const int32 Row = FMath::Clamp((int32)Kind, 0, (int32)EPersonaContest::Num - 1);

	// ⚠️ 信仰要折算 —— ⭐ 它是文明级存量，量级和另两项差一个数量级
	const float Weighted =
		Params.Weights[Row][0] * Stats.Faith * Params.FaithScale
		+ Params.Weights[Row][1] * Stats.Reason
		+ Params.Weights[Row][2] * Stats.Divinity;

	return FMath::Max(0.0f, Weighted) * Stats.RankScale;
}

/** ⏳ 占位判定：加权比分 + 掷骰 */
static FPersonaOutcome DefaultJudge(FPersonHandle Challenger, FPersonHandle Defender,
	EPersonaContest Kind, FXWWorld& World)
{
	FPersonaOutcome Out;

	const FPersonaParams& Params = World.PersonaParams;

	const FPersonaStats A = GetStats(World, Challenger);
	const FPersonaStats B = GetStats(World, Defender);

	Out.ChallengerScore = Score(A, Kind, Params);
	Out.DefenderScore = Score(B, Kind, Params);

	// ⭐ 用比值而不是差值 —— ⚠️ 与伤害公式同一个理由：
	//    差值会让高分变成**硬免疫**，⭐ 而这个世界里没有免疫。
	const float Total = Out.ChallengerScore + Out.DefenderScore;
	Out.Chance = (Total > KINDA_SMALL_NUMBER)
		? Out.ChallengerScore / Total
		: 0.5f;

	// ⚠️ 兜底：再悬殊也不是零 —— ⭐ 与战斗的 MinDamageRatio 同一条规矩
	Out.Chance = FMath::Clamp(Out.Chance,
		Params.MinChance, 1.0f - Params.MinChance);

	// ⚠️ 走世界的模拟随机流 —— ⭐ 同种子必得同结果
	Out.Roll = World.GetRandom(EXWRandom::Persona).FRand();
	Out.bChallengerWon = (Out.Roll < Out.Chance);
	Out.bResolved = true;

	Out.Note = FString::Printf(TEXT("%s: %.1f vs %.1f (%.0f%%), roll %.2f -> %s"),
		GetPersonaContestName(Kind),
		Out.ChallengerScore, Out.DefenderScore, Out.Chance * 100.0f, Out.Roll,
		Out.bChallengerWon ? TEXT("challenger wins") : TEXT("defender wins"));

	return Out;
}

FPersonaOutcome Contest(FPersonHandle Challenger, FPersonHandle Defender,
	EPersonaContest Kind, FXWWorld& World)
{
	FPersonaOutcome Out;

	if (Challenger == Defender) { return Out; }

	const FPerson* A = World.GetEntities().FindPerson(Challenger);
	const FPerson* B = World.GetEntities().FindPerson(Defender);

	// ⚠️ 重伤的人**不参加辩论** —— ⭐ 他连站都站不起来
	if (!A || !B || !A->IsStanding() || !B->IsStanding()) { return Out; }

	// ⭐⭐ 判定走可替换的那一处 —— ⏳ M10 接 LLM 只换它
	Out = GJudge ? GJudge(Challenger, Defender, Kind, World)
				 : DefaultJudge(Challenger, Defender, Kind, World);

	if (!Out.bResolved) { return Out; }

	// --- ⭐⭐ 后果：输家掉一点理性 ---
	//
	//   ⚠️⚠️ 那笔理性**回犹格的池子**，不是凭空消失 ——
	//      ⭐ 与「听神说话」同一条规矩（M6.4）：
	//      ⭐⭐ 一场辩论输了，你的一部分清醒**回到了那个正在发疯的池子里**。
	//   ⏳ 这是这一版**唯一**的实际后果 —— ⚠️ 真正的后果（改宗、收编、
	//      人格转向）要等 LLM，🔗 M10。
	{
		const FPersonHandle LoserHandle = Out.bChallengerWon ? Defender : Challenger;

		if (FPerson* Loser = World.GetEntities().FindPerson(LoserHandle))
		{
			const float Loss = FMath::Min(Loser->ReasonCapacity,
				Loser->ReasonCapacity * FMath::Max(0.0f,
					World.PersonaParams.LoserReasonLoss));

			if (Loss > 0.0f)
			{
				World.GetReasonPool().MoveIntoField(Loser->ReasonCapacity, -Loss);   // float 减法的舍入差额也退回池子
				World.GetReasonPool().Deposit(Loss);
				Out.ReasonLost = Loss;
			}
		}
	}

	return Out;
}

} // namespace XWPersona
