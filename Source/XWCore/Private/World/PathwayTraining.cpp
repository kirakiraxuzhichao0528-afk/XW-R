// Copyright Epic Games, Inc. All Rights Reserved.

#include "World/PathwayTraining.h"

#include "World/Sequence.h"
#include "Entity/DistrictRegistry.h"
#include "Entity/EntityRegistry.h"
#include "Entity/GodRegistry.h"
#include "World/Pantheon.h"
#include "World/XWWorld.h"

// ⭐⭐ 2026-09-21：`GetGraceResultName` / `TickTraining` / `BatheInGrace` /
//    `XWPathway::CanBreakThrough` 四个函数**整组删除**（养成废除）。
//    ⚠️ 晋升现在只看「理性容量 ≥ 神性阶梯门槛 + 当前神性 ≥ 门槛」，
//    ⭐ 判定在 `XWSequence::CanBreakThrough`，那边是唯一的一处。
//    ⏳ 新的晋升条件（收集素材 → 调配药品 → 服下）待设计，见头文件。

namespace XWPathway
{

int32 GrantSkillsForRank(FPersonHandle PersonHandle, ESequenceRank Rank,
	FXWWorld& World)
{
	FPerson* Person = World.GetEntities().FindPerson(PersonHandle);
	if (!Person) { return 0; }

	const FPathwayDef* Def = XWPantheonContent::FindPathway(World.GetPathwayOf(PersonHandle));
	if (!Def) { return 0; }

	// ⭐⭐ 四个槽里途径自己出的只有两个 —— ⚠️ 槽 2/3 是中立池，不由途径发。
	//
	//   ⚠️ 主技能在**初阶**就拿到，中/高阶**不再授一遍** ——
	//      ⭐ 长的是强度（`GetSignatureSkillRatio()`），不是数量。
	const FSkillDef* Granting = nullptr;

	if (Rank == ESequenceRank::LowExtraordinary)
	{
		Granting = &Def->SignatureSkill;
	}
	else if (Rank == ESequenceRank::Angel)
	{
		Granting = &Def->Domain;   // ⚠️ 领域只有天使阶及以上才有
	}

	// ⚠️ 其余各级不发术式，⭐ 那是**合法的**，不是漏配：
	//    中/高阶长强度，圣徒长异化（占宝物位），准神长神话形态（占形态位）。
	if (!Granting || !Granting->IsValid()) { return 0; }

	// ⚠️ 已经有的不重复给
	if (Person->Skills.Contains(Granting->Id)) { return 0; }

	Person->Skills.Add(Granting->Id);
	return 1;
}

void GetKnownSkills(FPersonHandle PersonHandle, const FXWWorld& World,
	TArray<FSkillDef>& OutSkills)
{
	OutSkills.Reset();

	const FPerson* Person = World.GetEntities().FindPerson(PersonHandle);
	const FPathwayDef* Def =
		XWPantheonContent::FindPathway(World.GetPathwayOf(PersonHandle));
	if (!Person || !Def) { return; }

	// ⚠️ 按槽位顺序列出 —— ⭐ 确定性，而且读起来就是那张四槽位表
	const FSkillDef* Slots[] = { &Def->SignatureSkill, &Def->Domain };

	for (const FSkillDef* Skill : Slots)
	{
		if (Skill->IsValid() && Person->Skills.Contains(Skill->Id))
		{
			OutSkills.Add(*Skill);
		}
	}
}

/** ⭐ 这条途径属于哪位神 —— 半疯判定要拿两位神来比 */
static const FGod* FindGodByPathway(const FXWWorld& World, FName Pathway)
{
	const FGod* Found = nullptr;
	World.GetGods().ForEachGod(
		[&Found, Pathway](FGodHandle, const FGod& God)
		{
			if (!Found && God.Pathway == Pathway) { Found = &God; }
		});
	return Found;
}

bool WouldMaddenBy(FPersonHandle PersonHandle, FName SourcePathway,
	const FXWWorld& World)
{
	const FName Own = World.GetPathwayOf(PersonHandle);

	// ⚠️ 没有途径 / 容纳的就是本途径的东西 —— 都不会半疯
	if (Own.IsNone() || SourcePathway.IsNone() || Own == SourcePathway)
	{
		return false;
	}

	const FGod* Host = FindGodByPathway(World, Own);
	const FGod* Foreign = FindGodByPathway(World, SourcePathway);
	if (!Host || !Foreign) { return false; }

	// ⭐⭐ **复用 M6.1 的神谱耦合度** —— ⚠️ 绝不另造第二套距离。
	//    ⭐ 犹格万能兼容那条特例也在里面（`GetCoupling` 显式返回 1）。
	return XWPantheon::WouldMadden(*Host, *Foreign, World.PantheonParams);
}

bool ContainFrom(FPersonHandle PersonHandle, FName SourcePathway, FXWWorld& World)
{
	FPerson* Person = World.GetEntities().FindPerson(PersonHandle);
	if (!Person) { return false; }

	if (!WouldMaddenBy(PersonHandle, SourcePathway, World)) { return false; }

	// ⚠️ 已经半疯的不再叠加 —— ⭐ 但**保留第一次的来源**：
	//    ⏳ M10 的人格提示要靠它，改成最后一次会让"他是怎么疯的"变得模糊。
	if (Person->bMaddened) { return true; }

	Person->bMaddened = true;
	Person->MaddenedBy = SourcePathway;

	// ⏳⏳ 到此为止 —— **半疯没有任何机械后果**（用户 2026-09-04 定：
	//    效果是"LLM 人格变得疯狂偏执，但还可以有限交流"，M10 接）。
	//    ⚠️ 所以这里既不扣理性、也不动 `bRogue`：
	//    ⭐ 半疯与失控**是两回事** —— 失控是不再当容器，半疯是还能说话，
	//       只是说的话不对劲。
	return true;
}

} // namespace XWPathway
