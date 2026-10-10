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

// ⚠️ 2026-09-27（ER-6-11a d）：`GrantSkillsForRank` / `GetKnownSkills` 随 `FPerson::Skills` 作废删除（用户定）；
//    术式改由人身上的槽位装，见 `World/SkillSlots.h`。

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

	// 门之钥不受精神污染（知·归一之心·万呓不侵，玩家介入 C-1b）
	if (const FPerson* Person = World.GetEntities().FindPerson(PersonHandle); Person && Person->bProtagonist) { return false; }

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
