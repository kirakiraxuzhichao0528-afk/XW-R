// Copyright Epic Games, Inc. All Rights Reserved.

#include "World/PathwayTraining.h"

#include "World/Sequence.h"
#include "Entity/DistrictRegistry.h"
#include "Entity/EntityRegistry.h"
#include "Entity/GodRegistry.h"
#include "World/Pantheon.h"
#include "World/XWWorld.h"

const TCHAR* GetGraceResultName(EGraceResult Result)
{
	switch (Result)
	{
	case EGraceResult::Ok:                  return TEXT("沐浴了神恩");
	case EGraceResult::InvalidPerson:       return TEXT("没有这个人");
	case EGraceResult::NoPathway:           return TEXT("他没有途径（他的文明无主）");
	case EGraceResult::NotInUniqueDistrict: return TEXT("沐浴神恩必须在特色区域");
	case EGraceResult::NotEnoughProgress:   return TEXT("养成还不够");
	case EGraceResult::AlreadyBathed:       return TEXT("已经沐浴过了，等着突破");
	case EGraceResult::AtMaxRank:           return TEXT("已经到顶，没有下一级");
	default:                                return TEXT("未知原因");
	}
}

namespace XWPathway
{

int32 TickTraining(FXWWorld& World)
{
	const FPathwayTrainingParams& Params = World.PathwayTrainingParams;
	int32 Advanced = 0;

	TArray<FDistrictHandle> Handles;
	World.GetDistricts().GetAllDistricts(Handles);

	// ⚠️ 按槽位顺序 —— 确定性
	for (FDistrictHandle Handle : Handles)
	{
		const FDistrict* District = World.GetDistricts().Find(Handle);
		if (!District || District->Specialists.Num() == 0) { continue; }

		// ⭐⭐ **日常养成到处都能进行，特色区域只是更快**（用户 2026-09-04 定）。
		//
		//   ⚠️ 别写成"只有特色区域才涨" —— ⭐ 那会让还没建起特色区域的文明
		//      **完全无法培养**，而用户明确说了到处都能进行。
		//
		// ⭐ BD-1-4 起**建筑也能加速**：
		//
		//       倍率 = （特色区域 ? UniqueDistrictMultiplier : 1.0）
		//              + Σ 本区域各栋楼的 TrainingBonus      ← 加法
		//
		//   ⚠️ 加法而不是乘法 —— ⭐ 乘法会让特色区域上的楼价值翻三倍，
		//      而它们本该是**同一层**的两个来源。
		//   ⏳ BD-1 阶段全表 `TrainingBonus = 0`，⭐ 数学上与旧式完全等价。
		float Multiplier = District->IsUniqueDistrict()
			? Params.UniqueDistrictMultiplier
			: 1.0f;

		for (const FDistrictBuilding& Building : District->Buildings)
		{
			if (const FBuildingDef* Def = XWBuilding::Find(Building.Id))
			{
				Multiplier += Def->TrainingBonus;
			}
		}

		const float Rate = Params.ProgressPerTurn * Multiplier;

		for (FPersonHandle Who : District->Specialists)
		{
			FPerson* Person = World.GetEntities().FindPerson(Who);
			if (!Person) { continue; }

			// ⚠️ 没有途径的人（无主文明）不积累 —— 积累了也无处可用
			if (World.GetPathwayOf(Who).IsNone()) { continue; }

			Person->PathwayProgress += Rate;
			++Advanced;
		}
	}

	return Advanced;
}

EGraceResult BatheInGrace(FPersonHandle PersonHandle, FXWWorld& World)
{
	FPerson* Person = World.GetEntities().FindPerson(PersonHandle);
	if (!Person) { return EGraceResult::InvalidPerson; }

	if (World.GetPathwayOf(PersonHandle).IsNone()) { return EGraceResult::NoPathway; }

	// ⚠️ 已经是顶了就没有下一级可突破
	if (Person->Rank >= ESequenceRank::AngelKing) { return EGraceResult::AtMaxRank; }

	if (Person->bBathedInGrace) { return EGraceResult::AlreadyBathed; }

	// ⚠️⚠️ **沐浴神恩必须在特色区域**（用户 2026-09-04 定）。
	//
	//   ⭐ 这一条是「玩家能影响一个人的培养走向」的落点：
	//      ⚠️ 不是他自己长出来的，是**你把他放在哪儿**决定的。
	const FDistrictHandle At = World.GetDistricts().GetSpecialistDistrict(PersonHandle);
	const FDistrict* District = World.GetDistricts().Find(At);
	if (!District || !District->IsUniqueDistrict())
	{
		return EGraceResult::NotInUniqueDistrict;
	}

	if (Person->PathwayProgress < World.PathwayTrainingParams.GraceThreshold)
	{
		return EGraceResult::NotEnoughProgress;
	}

	// ⭐ 门开了 —— ⏳ 推门的那只手（突破）在 M6.5
	Person->PathwayProgress -= World.PathwayTrainingParams.GraceThreshold;
	Person->bBathedInGrace = true;

	// --- ⏳⏳ **试炼：占位地当场记过**（2026-09-08 补债）---
	//
	//   ⚠️⚠️ M6.5 说好「只做**完成过对应试炼**这个标记，⏳ 任务内容后面填」——
	//      ⭐ 标记（`FPerson::PassedTrials`）确实做了，
	//      ⭐⭐ 但**没有任何生产代码往里写** —— 只有测试写过。
	//
	//   ⚠️⚠️ 后果：`CanBreakThrough` 里那道试炼门**没有人开得了** ——
	//      ⭐ 于是序列链**在圣徒那一级就断了**：
	//         没有圣徒 → 没有天使 → 没有天使之王 → 猎神队凑不出战力 → 神死恒为 0。
	//      ⭐⭐ 这是第二十一次「系统不报错地关着」，⚠️ 而且是从 M6.5 就埋下的。
	//
	//   ⏳ 占位做法：**沐浴神恩即视为通过了下一级的试炼**。
	//      ⚠️ 它不是最终设计 —— 🔗 M11 的神谕任务上线后换成真任务，
	//      ⭐ 难度由神的态度决定（M6.2 的任务性质三档 / M10 的 LLM）。
	//      ⭐⭐ 但在那之前，**这道门必须是开得了的** ——
	//         否则整条序列体系在长跑里等于不存在。
	{
		const ESequenceRank Next =
			(ESequenceRank)((int32)Person->Rank + 1);
		const ETrial Trial = GetRequiredTrial(Next);
		if (Trial != ETrial::Num)
		{
			Person->PassedTrials.Add((uint8)Trial);
		}
	}

	return EGraceResult::Ok;
}

bool CanBreakThrough(FPersonHandle PersonHandle, const FXWWorld& World)
{
	const FPerson* Person = World.GetEntities().FindPerson(PersonHandle);
	if (!Person || !Person->bBathedInGrace) { return false; }
	if (Person->Rank >= ESequenceRank::AngelKing) { return false; }

	const FPathwayTrainingParams& Params = World.PathwayTrainingParams;

	// ⚠️ 神性看的是**体内承载的量**（≡ BoundReason），理性看当前持有
	return Person->GetHeldDivinity() >= Params.BreakthroughDivinity
		&& Person->ReasonCapacity >= Params.BreakthroughReason;
}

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

	// ⚠️ 其余各级不发战法，⭐ 那是**合法的**，不是漏配：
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
