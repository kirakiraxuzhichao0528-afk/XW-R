// Copyright Epic Games, Inc. All Rights Reserved.

#include "World/EffectExecutor.h"
#include "World/Network.h"
#include "World/EffectHost.h"
#include "Algo/StableSort.h"
#include "World/Spatial.h"
#include "World/BattleState.h"
#include "World/Relations.h"
#include "World/NeutralSkillPool.h"
#include "World/SkillEffects.h"
#include "Core/XWData.h"

#include "Entity/EntityRegistry.h"
#include "Entity/PersonTypes.h"
#include "Entity/StatusTable.h"
#include "World/BattleEffects.h"
#include "World/BattleZones.h"
#include "Movement/MapOccupancy.h"
#include "World/Combat.h"
#include "World/CombatStats.h"
#include "World/XWWorld.h"
#include "Entity/GodTypes.h"

FString FRunReport::ToString() const
{
	return FString::Printf(
		TEXT("executed %d | condition failed %d | no target %d | not wired %d | damage %.1f | healing %.1f"),
		Executed, ConditionFailed, NoTarget, NotWired, TotalDamage, TotalHealing);
}

namespace XWEffectExec
{

namespace
{
	/** ⭐ 还站着吗 —— ⚠️ 倒下的人不进任何目标表 */
	bool IsStanding(const FXWWorld& World, FPersonHandle H)
	{
		const FPerson* P = World.GetEntities().FindPerson(H);
		return P && !P->bIncapacitated;
	}

	/**
	 * 距离内的格，由近到远（第 4 步 4b）：距离按空间骨架的断崖距离（格距 + 两端层差 N ≥ 2 多算 N − 1），
	 * 和战斗的射程同一套；同样远的按螺旋序（确定性）。
	 */
	void ReachDisk(const FXWWorld& World, int32 Center, int32 Range, TArray<int32>& Out)
	{
		TArray<int32> Spiral;
		World.GetGrid().GetSpiral(Center, FMath::Max(0, Range), Spiral);
		TArray<TPair<int32, int32>> Hits;
		for (int32 T : Spiral)
		{
			const int32 D = XWSpatial::GetDistance(World, Center, T, ESpatialDistance::Cliff);
			if (D != INDEX_NONE && D <= Range) { Hits.Add({ D, T }); }
		}
		Algo::StableSortBy(Hits, [](const TPair<int32, int32>& H) { return H.Key; });
		Out.Reset();
		for (const TPair<int32, int32>& H : Hits) { Out.Add(H.Value); }
	}

	/** 施法者 Radius 以内站着的人（格号序，确定性）；bEnemies 选敌对的，否则选同一边的（含施法者自己） */
	void CollectNearby(const FXWWorld& World, FPersonHandle Caster, int32 Radius, bool bEnemies, TArray<FPersonHandle>& Out)
	{
		const FPerson* Me = World.GetEntities().FindPerson(Caster);
		if (!Me || !Me->IsOnMap()) { return; }
		TArray<int32> Disk;
		ReachDisk(World, Me->TileIndex, Radius, Disk);
		Disk.Sort();
		for (int32 T : Disk)
		{
			for (FPersonHandle H : World.GetOccupancy().GetPeopleAt(T))
			{
				const FPerson* P = World.GetEntities().FindPerson(H);
				if (!P || P->bIncapacitated) { continue; }
				const bool bHostile = H != Caster && XWRelations::AreHostile(World, *Me, *P);
				if (bHostile == bEnemies) { Out.Add(H); }
			}
		}
	}

	/** 选中的目标里按敌我筛（保持选中顺序） */
	void FilterChosen(const FEffectContext& Ctx, bool bEnemies, TArray<FPersonHandle>& Out)
	{
		const FPerson* Me = Ctx.World->GetEntities().FindPerson(Ctx.Caster);
		if (!Me) { return; }
		for (FPersonHandle H : Ctx.ChosenTargets)
		{
			const FPerson* P = Ctx.World->GetEntities().FindPerson(H);
			if (!P || P->bIncapacitated) { continue; }
			const bool bHostile = H != Ctx.Caster && XWRelations::AreHostile(*Ctx.World, *Me, *P);
			if (bHostile == bEnemies || (bEnemies && Ctx.bAnySide && H != Ctx.Caster)) { Out.AddUnique(H); }   // 暴走：敌我都算（c4）
		}
	}

	/**
	 * 敌我混合目标的友方那一边（ER-6-11g c4，用户定）：术式挑的是敌人、这条却写我军时，从术式距离内补——
	 * 单体 = 最近的另一个友方（没有就自己），群体 = 距离内所有友方（含自己）。
	 */
	void AlliesInRange(const FEffectContext& Ctx, bool bSingle, TArray<FPersonHandle>& Out)
	{
		const FXWWorld& World = *Ctx.World;
		const FPerson* Me = World.GetEntities().FindPerson(Ctx.Caster);
		if (!Me || !Me->IsOnMap()) { if (Me) { Out.Add(Ctx.Caster); } return; }
		const int32 Range = Ctx.SkillRange != INDEX_NONE ? Ctx.SkillRange : XWEffectHost::GetAttackRange(World, Ctx.Caster);
		TArray<int32> Disk;
		ReachDisk(World, Me->TileIndex, Range, Disk);   // 由近到远
		for (int32 T : Disk)
		{
			for (FPersonHandle H : World.GetOccupancy().GetPeopleAt(T))
			{
				const FPerson* P = World.GetEntities().FindPerson(H);
				if (!P || !P->IsStanding() || XWRelations::AreHostile(*Ctx.World, *Me, *P)) { continue; }
				if (bSingle && H == Ctx.Caster) { continue; }
				Out.AddUnique(H);
				if (bSingle) { return; }
			}
		}
		if (bSingle && Out.Num() == 0) { Out.Add(Ctx.Caster); }
		if (!bSingle) { Out.AddUnique(Ctx.Caster); }
	}

	/** 护卫（c5c）：被保护者挨追击时，护卫者站着、离他 `Combat.GuardDistance` 以内（断崖距离）、和打人的敌对，就改打护卫者 */
	FPersonHandle CoverRedirect(const FXWWorld& World, FPersonHandle Attacker, FPersonHandle Target)
	{
		static const FName Guard(TEXT("Guard"));
		const FPerson* A = World.GetEntities().FindPerson(Attacker);
		const FPerson* T = World.GetEntities().FindPerson(Target);
		if (!A || !T || !T->IsOnMap()) { return Target; }
		for (const FEffectInstance& E : World.Effects.GetAll())
		{
			if (E.Owner != Target || !E.Tags.Contains(Guard) || E.Source == Attacker || E.Source == Target) { continue; }
			const FPerson* G = World.GetEntities().FindPerson(E.Source);
			if (G && G->IsOnMap() && G->IsStanding() && XWSpatial::GetDistance(World, G->TileIndex, T->TileIndex, ESpatialDistance::Cliff) <= World.CombatParams.GuardDistance && XWRelations::AreHostile(World, *A, *G))
			{
				return E.Source;
			}
		}
		return Target;
	}

	/** 随机挑人的候选（ER-6-11g c5a）：术式距离内站着的人；bAnyOne = 自己以外任意一人，bAllies = 自己以外的友方（L5e 补：原来写「我军」也挑成了敌人），否则只要敌人（暴走时敌我都算） */
	void RandomPool(const FEffectContext& Ctx, bool bAnyOne, TArray<FPersonHandle>& Out, int32 PickRange = 0, bool bAllies = false)
	{
		const FXWWorld& World = *Ctx.World;
		const FPerson* Me = World.GetEntities().FindPerson(Ctx.Caster);
		if (!Me || !Me->IsOnMap()) { return; }
		const FNeutralSkillDef* Def = XWEffectHost::FindSkill(Ctx.SkillId);
		const int32 DomainRange = Def && Def->Kind == ESkillKind::Domain ? Def->Range : INDEX_NONE;   // 领域里随机挑人按领域距离（烙罪祭火坛；4e-2b2）
		const int32 Range = PickRange > 0 ? PickRange : Ctx.SkillRange != INDEX_NONE ? Ctx.SkillRange
			: DomainRange != INDEX_NONE ? DomainRange : XWEffectHost::GetAttackRange(World, Ctx.Caster);
		TArray<int32> Disk;
		ReachDisk(World, Me->TileIndex, Range, Disk);
		for (int32 T : Disk)
		{
			for (FPersonHandle H : World.GetOccupancy().GetPeopleAt(T))
			{
				const FPerson* P = World.GetEntities().FindPerson(H);
				if (!P || H == Ctx.Caster || !P->IsStanding()) { continue; }
				const bool bHostile = XWRelations::AreHostile(*Ctx.World, *Me, *P);
				if (bAllies ? !bHostile : (bAnyOne || Ctx.bAnySide || bHostile)) { Out.AddUnique(H); }
			}
		}
	}

	/** 没有选好的目标时（触发器、被动）：施法者攻击距离内最近的 N 个敌人（ER-6-11g c3c，用户定） */
	void NearestEnemies(const FEffectContext& Ctx, int32 Want, TArray<FPersonHandle>& Out, int32 RangeOverride = 0)
	{
		const FXWWorld& World = *Ctx.World;
		const FPerson* Me = World.GetEntities().FindPerson(Ctx.Caster);
		if (!Me || !Me->IsOnMap()) { return; }
		TArray<int32> Disk;
		ReachDisk(World, Me->TileIndex, RangeOverride > 0 ? RangeOverride : XWEffectHost::GetAttackRange(World, Ctx.Caster), Disk);   // 由近到远（c6 可指定距离）
		for (int32 T : Disk)
		{
			for (FPersonHandle H : World.GetOccupancy().GetPeopleAt(T))
			{
				const FPerson* P = World.GetEntities().FindPerson(H);
				if (Out.Num() < Want && P && H != Ctx.Caster && P->IsStanding() && XWRelations::AreHostile(*Ctx.World, *Me, *P)) { Out.AddUnique(H); }
			}
		}
	}

	/** 「最高 / 最低的那一个」在多大范围里挑：领域按领域距离（4e-2b1），其余按战斗区域 */
	int32 PickRadius(const FEffectContext& Ctx)
	{
		const FNeutralSkillDef* Def = XWEffectHost::FindSkill(Ctx.SkillId);
		if (Def && Def->Kind == ESkillKind::Domain && Def->Range != INDEX_NONE) { return Def->Range; }
		return Ctx.World->CombatParams.ZoneRadius;
	}

	bool IsFormationTarget(EOpTarget T)
	{
		return T == EOpTarget::EnemyFront || T == EOpTarget::EnemyMiddle || T == EOpTarget::EnemyBack;
	}

	EAttribute AttrFromTag(FName Tag)
	{
		if (Tag == TEXT("Strength")) { return EAttribute::Strength; }
		if (Tag == TEXT("Endurance")) { return EAttribute::Endurance; }
		if (Tag == TEXT("Intelligence")) { return EAttribute::Intelligence; }
		if (Tag == TEXT("Agility")) { return EAttribute::Agility; }
		return EAttribute::Num;   // ⭐ AllAttributes（四维）或别的 → 四项一起
	}
}


// ---------------------------------------------------------------------------
// ⭐⭐ 目标解析（13 种）
// ---------------------------------------------------------------------------
static void ResolveTargetsImpl(const FEffectOp& Op, const FEffectContext& Ctx,
	TArray<FPersonHandle>& Out)
{
	Out.Reset();
	if (!Ctx.IsValid()) { return; }

	const FXWWorld& World = *Ctx.World;

	// 领域（第 4 步 4e-2a，用户定）：原文「N 个友方 / 敌人」一律范围内全部——以展开的人为中心、表里的距离（断崖距离）
	if (Ctx.ChosenTargets.Num() == 0 && (Op.Target == EOpTarget::AllyGroup || Op.Target == EOpTarget::AllySingle
		|| Op.Target == EOpTarget::EnemyGroup || Op.Target == EOpTarget::EnemySingle))
	{
		const FNeutralSkillDef* Def = XWEffectHost::FindSkill(Ctx.SkillId);
		if (Def && Def->Kind == ESkillKind::Domain && Def->Range != INDEX_NONE)
		{
			CollectNearby(World, Ctx.Caster, Op.PickRange > 0 ? Op.PickRange : Def->Range, Op.Target == EOpTarget::EnemyGroup || Op.Target == EOpTarget::EnemySingle, Out);   // 写了挑人距离的按它（迅者噬血场「距离 2 内」；4e-2b2）
			return;
		}
	}

	switch (Op.Target)
	{
	case EOpTarget::Self:
		if (IsStanding(World, Ctx.Caster)) { Out.Add(Ctx.Caster); }
		break;

	case EOpTarget::AllyGroup:
	case EOpTarget::EnemyGroup:
		FilterChosen(Ctx, Op.Target == EOpTarget::EnemyGroup, Out);
		if (Out.Num() == 0 && Op.Target == EOpTarget::EnemyGroup && Ctx.ChosenTargets.Num() == 0) { NearestEnemies(Ctx, 2, Out, Op.PickRange); }
		if (Out.Num() == 0 && Op.Target == EOpTarget::AllyGroup && Ctx.ChosenTargets.Num() > 0) { AlliesInRange(Ctx, false, Out); }   // 敌我混合（c4）
		if (Out.Num() == 0 && Op.Target == EOpTarget::AllyGroup && Ctx.ChosenTargets.Num() == 0 && Ctx.SkillRange != INDEX_NONE) { AlliesInRange(Ctx, false, Out); }   // 被动给友方挂（c5c）
		break;

	case EOpTarget::AllySingle:
	case EOpTarget::EnemySingle:
	{
		TArray<FPersonHandle> Pool;
		FilterChosen(Ctx, Op.Target == EOpTarget::EnemySingle, Pool);
		if (Pool.Num() == 0 && Op.Target == EOpTarget::EnemySingle && Ctx.ChosenTargets.Num() == 0) { NearestEnemies(Ctx, 1, Pool, Op.PickRange); }
		if (Pool.Num() == 0 && Op.Target == EOpTarget::AllySingle && Ctx.ChosenTargets.Num() > 0) { AlliesInRange(Ctx, true, Pool); }   // 敌我混合（c4）
		if (Pool.Num() > 0) { Out.Add(Pool[0]); }
		break;
	}

	case EOpTarget::AttackTarget:
		if (IsStanding(World, Ctx.AttackTarget)) { Out.Add(Ctx.AttackTarget); }
		break;

	case EOpTarget::FarthestEnemy:
	case EOpTarget::NearestEnemy:
	case EOpTarget::BeyondAttackRange:
	{
		// 最远的敌人（焚仓火计）/ 最近的敌人（贴身斩，4f-1）/ 攻击距离外最近两个敌人（雪刃近身）（c6）
		const FPerson* Me = World.GetEntities().FindPerson(Ctx.Caster);
		if (!Me || !Me->IsOnMap()) { break; }
		const int32 Range = Op.PickRange > 0 ? Op.PickRange : Ctx.SkillRange != INDEX_NONE ? Ctx.SkillRange : XWEffectHost::GetAttackRange(World, Ctx.Caster);
		const int32 Inner = Op.Target == EOpTarget::BeyondAttackRange ? XWEffectHost::GetAttackRange(World, Ctx.Caster) : 0;
		TArray<int32> Disk;
		ReachDisk(World, Me->TileIndex, Range, Disk);   // 由近到远
		TArray<FPersonHandle> Pool;
		for (int32 T : Disk)
		{
			if (XWSpatial::GetDistance(World, Me->TileIndex, T, ESpatialDistance::Cliff) <= Inner) { continue; }
			for (FPersonHandle H : World.GetOccupancy().GetPeopleAt(T))
			{
				const FPerson* P = World.GetEntities().FindPerson(H);
				if (P && H != Ctx.Caster && P->IsStanding() && XWRelations::AreHostile(World, *Me, *P)) { Pool.AddUnique(H); }
			}
		}
		if (Op.Target == EOpTarget::FarthestEnemy) { if (Pool.Num() > 0) { Out.Add(Pool.Last()); } }
		else if (Op.Target == EOpTarget::NearestEnemy) { if (Pool.Num() > 0) { Out.Add(Pool[0]); } }
		else { for (int32 I = 0; I < Pool.Num() && I < 2; ++I) { Out.Add(Pool[I]); } }
		break;
	}

	case EOpTarget::TriggerSource:
		if (IsStanding(World, Ctx.TriggerSource)) { Out.Add(Ctx.TriggerSource); }
		break;

	case EOpTarget::TriggerTarget:
		if (IsStanding(World, Ctx.TriggerTarget)) { Out.Add(Ctx.TriggerTarget); }
		break;

	case EOpTarget::Adjacent:
	{
		// 攻击目标（或被伤害者）相邻格上的敌人，不含他本人（用户 2026-09-29 定：横扫打攻击目标周围）
		// 相邻按空间骨架：隔着断崖（层差 ≥ 2）的不算（第 4 步 4b）
		const FPersonHandle Center = Ctx.TriggerTarget.IsSet() ? Ctx.TriggerTarget : Ctx.AttackTarget;
		const FPerson* C = World.GetEntities().FindPerson(Center);
		const FPerson* Me = World.GetEntities().FindPerson(Ctx.Caster);
		if (!C || !Me || !C->IsOnMap()) { break; }
		TArray<int32> Around;
		World.GetGrid().GetNeighbors(C->TileIndex, Around);
		Around.RemoveAll([&World, C](int32 T) { return XWSpatial::GetDistance(World, C->TileIndex, T, ESpatialDistance::Adjacent) == INDEX_NONE; });
		Around.Sort();
		for (int32 T : Around)
		{
			for (FPersonHandle H : World.GetOccupancy().GetPeopleAt(T))
			{
				const FPerson* P = World.GetEntities().FindPerson(H);
				if (P && !P->bIncapacitated && H != Center && H != Ctx.Caster && XWRelations::AreHostile(World, *Me, *P)) { Out.Add(H); }
			}
		}
		break;
	}

	case EOpTarget::AllyHighestAttribute:
	{
		// 某项属性最高的友方，不含自己（统帅号令；4f-2）
		const EAttribute A = AttrFromTag(Op.Tag);
		if (A == EAttribute::Num) { break; }
		TArray<FPersonHandle> Pool;
		CollectNearby(World, Ctx.Caster, PickRadius(Ctx), /*bEnemies*/ false, Pool);
		FPersonHandle Best;
		float BestValue = -FLT_MAX;
		for (FPersonHandle H : Pool)
		{
			if (H == Ctx.Caster) { continue; }
			const float V = World.GetEntities().FindPerson(H)->GetEffectiveAttribute(A);
			if (V > BestValue) { BestValue = V; Best = H; }
		}
		if (Best.IsSet()) { Out.Add(Best); }
		break;
	}

	case EOpTarget::HighestAttribute:
	{
		const EAttribute A = AttrFromTag(Op.Tag);
		if (A == EAttribute::Num) { break; }
		TArray<FPersonHandle> Pool;
		CollectNearby(World, Ctx.Caster, PickRadius(Ctx), /*bEnemies*/ true, Pool);   // ⚠️ 只在敌方里挑
		FPersonHandle Best;
		float BestValue = -FLT_MAX;
		for (FPersonHandle H : Pool)
		{
			const float V = World.GetEntities().FindPerson(H)->GetEffectiveAttribute(A);
			if (V > BestValue) { BestValue = V; Best = H; }
		}
		if (Best.IsSet()) { Out.Add(Best); }
		break;
	}

	case EOpTarget::LowestAttribute:
	{
		// 某项属性最低的敌人（弱点猎杀；L5e）
		const EAttribute A = AttrFromTag(Op.Tag);
		if (A == EAttribute::Num) { break; }
		TArray<FPersonHandle> Pool;
		CollectNearby(World, Ctx.Caster, PickRadius(Ctx), /*bEnemies*/ true, Pool);
		FPersonHandle Best;
		float BestValue = FLT_MAX;
		for (FPersonHandle H : Pool)
		{
			const float V = World.GetEntities().FindPerson(H)->GetEffectiveAttribute(A);
			if (V < BestValue) { BestValue = V; Best = H; }
		}
		if (Best.IsSet()) { Out.Add(Best); }
		break;
	}

	case EOpTarget::HighestTroops:
	{
		// 神性最高的敌人（千钧石缚庭；4e-2b1）
		TArray<FPersonHandle> Pool;
		CollectNearby(World, Ctx.Caster, PickRadius(Ctx), /*bEnemies*/ true, Pool);
		FPersonHandle Best;
		float BestValue = -FLT_MAX;
		for (FPersonHandle H : Pool)
		{
			const float V = World.GetEntities().FindPerson(H)->GetHeldDivinity();
			if (V > BestValue) { BestValue = V; Best = H; }
		}
		if (Best.IsSet()) { Out.Add(Best); }
		break;
	}

	case EOpTarget::LowestTroops:
	{
		TArray<FPersonHandle> Pool;
		CollectNearby(World, Ctx.Caster, PickRadius(Ctx), /*bEnemies*/ false, Pool);   // ⚠️ 只在我方里挑
		FPersonHandle Best;
		float BestValue = FLT_MAX;
		for (FPersonHandle H : Pool)
		{
			const float V = World.GetEntities().FindPerson(H)->GetHeldDivinity();
			if (V < BestValue) { BestValue = V; Best = H; }
		}
		if (Best.IsSet()) { Out.Add(Best); }
		break;
	}

	case EOpTarget::LowestTroopsRatio:
	{
		// 神性占上限比例最低的友方（定命审判庭；4e-2b2）
		TArray<FPersonHandle> Pool;
		CollectNearby(World, Ctx.Caster, PickRadius(Ctx), /*bEnemies*/ false, Pool);
		FPersonHandle Best;
		float BestValue = FLT_MAX;
		for (FPersonHandle H : Pool)
		{
			const FPerson* P = World.GetEntities().FindPerson(H);
			const float Ceiling = P->GetDivinityCeiling();
			const float V = Ceiling > 0.0f ? P->GetHeldDivinity() / Ceiling : 1.0f;
			if (V < BestValue) { BestValue = V; Best = H; }
		}
		if (Best.IsSet()) { Out.Add(Best); }
		break;
	}

	default:   // 前 / 中 / 后军：没有编队了（`Run` 计入没接线）
		break;
	}
}


void ResolveTargets(const FEffectOp& Op, const FEffectContext& Ctx,
	TArray<FPersonHandle>& Out)
{
	ResolveTargetsImpl(Op, Ctx, Out);
	// 不能被选为目标（隐身术；第 4 步 4f-2）：主动、追击术式挑不到别人身上的
	if (Ctx.Effects && (Ctx.HitSource == EDamageFilter::ActiveSkill || Ctx.HitSource == EDamageFilter::PursuitSkill))
	{
		Out.RemoveAll([&Ctx](FPersonHandle H) { return H != Ctx.Caster && Ctx.Effects->HasStatus(H, TEXT("Untargetable")); });
	}
}

// ---------------------------------------------------------------------------
// ⭐⭐ 条件判定（10 种，⚠️ 两个**与**关系）
// ---------------------------------------------------------------------------
namespace
{
	FMoraleReader& MoraleReader() { static FMoraleReader R = nullptr; return R; }
	float MoraleOf(const FXWWorld& World, FPersonHandle H) { return MoraleReader() ? MoraleReader()(World, H) : 50.0f; }

	bool EvalOne(const FOpCondition& C, const FEffectOp& Op, const FEffectContext& Ctx,
		FPersonHandle Target)
	{
		if (!C.IsSet()) { return true; }

		bool bPass = false;
		const FXWWorld& World = *Ctx.World;

		switch (C.Kind)
		{
		case EOpCondition::Chance:
			// ⚠️⚠️ **必须走世界随机流** —— ⭐ 否则同种子跑出两种结果（场景可固定：`DebugOpRoll`）
		{
			// 几率随生效次数涨（万蜕重生宫：每生效 3 次 +5%；第 4 步 4e-2a）：按这个触发器已经触发过几次
			float Chance = C.Value;
			if (Op.Growth == EValueGrowth::PerNTriggers && Op.GrowthTarget == EGrowthTarget::Probability && Op.GrowthEvery > 0)
			{
				Chance += (Ctx.TriggerFireCount / Op.GrowthEvery) * Op.GrowthStep;
			}
			bPass = (World.DebugOpRoll >= 0.0f ? World.DebugOpRoll : Ctx.World->GetRandom(EXWRandom::Effects).GetFraction()) < Chance;
		}
			break;

		case EOpCondition::RoundAtLeast:
			bPass = Ctx.Round >= (int32)C.Value;
			break;

		case EOpCondition::RoundAtMost:
			bPass = Ctx.Round <= (int32)C.Value;
			break;

		case EOpCondition::RoundBetween:
			bPass = Ctx.Round >= (int32)C.Value / 100 && Ctx.Round <= (int32)C.Value % 100;   // 穷追猎场（4f-3）
			break;

		case EOpCondition::NotSelf:
			bPass = Target != Ctx.Caster;   // 远射高塔（4f-3）
			break;

		case EOpCondition::TargetHasStatus:
			if (C.bSameSkill)
			{
				// 只认同一施法者用同一条术式挂上的（「本术式的燃烧」；ER-6-11g c2）
				for (const FEffectInstance& E : Ctx.Effects->GetAll())
				{
					if (E.Owner == Target && E.Tags.Contains(C.Tag) && E.Source == Ctx.Caster && E.SourceSkill == Ctx.SkillId) { bPass = true; break; }
				}
			}
			else
			{
				bPass = Ctx.Effects->HasStatus(Target, C.Tag);
			}
			break;

		case EOpCondition::SelfHasStatus:
			bPass = Ctx.Effects->HasStatus(Ctx.Caster, C.Tag);
			break;

		case EOpCondition::SourceHasStatus:
			bPass = Ctx.TriggerSource.IsSet() && Ctx.Effects->HasStatus(Ctx.TriggerSource, C.Tag);   // 伤害来源身上有（挑衅之盾；L5e）
			break;

		case EOpCondition::AttributeHighest:
		{
			const EAttribute A = AttrFromTag(C.Tag);
			if (A == EAttribute::Num) { break; }
			const FPerson* Me = World.GetEntities().FindPerson(Ctx.Caster);
			if (!Me) { break; }

			// 施法者 ZoneRadius 格内所有站着的人里最高（ER-6-11d d2-c）
			bPass = true;
			TArray<FPersonHandle> Pool;
			CollectNearby(World, Ctx.Caster, World.CombatParams.ZoneRadius, /*bEnemies*/ true, Pool);
			CollectNearby(World, Ctx.Caster, World.CombatParams.ZoneRadius, /*bEnemies*/ false, Pool);
			for (FPersonHandle H : Pool)
			{
				if (H != Ctx.Caster && World.GetEntities().FindPerson(H)->GetEffectiveAttribute(A) >= Me->GetEffectiveAttribute(A)) { bPass = false; }
			}
			break;
		}

		case EOpCondition::TroopsBelowRatio:
		{
			const FPerson* P = World.GetEntities().FindPerson(
				Target.IsSet() ? Target : Ctx.Caster);
			if (!P) { break; }
			const float Ceiling = P->GetDivinityCeiling();
			bPass = Ceiling > 0.0f && (P->GetHeldDivinity() / Ceiling) < C.Value;
			break;
		}

		case EOpCondition::TargetHasActed:
			// 本回合出过手或空过（ER-6-11d d2-c：读出手队列的口径）
			bPass = XWBattleState::HasActed(World, Target);
			break;

		case EOpCondition::HitThisCastAtLeast:
		{
			const int32* N = Ctx.CastHits.IsValid() ? Ctx.CastHits->Find(Target) : nullptr;
			bPass = N && *N >= (int32)C.Value;   // 这次发动里被打中至少 N 次（c6）
			break;
		}

		case EOpCondition::BranchIs:
			bPass = Ctx.Branch == (int32)C.Value;   // 二选一（c6）
			break;

		case EOpCondition::AttackRangeAbove:
			bPass = XWEffectHost::GetAttackRange(World, Ctx.Caster) > (int32)C.Value;   // 自身攻击距离（c6）
			break;

		case EOpCondition::TargetIntLower:
		{
			auto Int = [&World](FPersonHandle H)
			{
				const FPerson* P = World.GetEntities().FindPerson(H);
				float Flat = 0.0f, Percent = 0.0f;
				World.Effects.GetAttributeBonus(H, EAttribute::Intelligence, Flat, Percent);
				return P ? P->GetEffectiveAttribute(EAttribute::Intelligence) + Flat : 0.0f;
			};
			bPass = Int(Target) < Int(Ctx.Caster);
			break;
		}

		case EOpCondition::ChosenIntLower:
		case EOpCondition::ChosenHasStatus:
		{
			// 这次术式选中的第一个目标（三环连计「连环目标」；c6）
			const FPersonHandle First = Ctx.ChosenTargets.Num() > 0 ? Ctx.ChosenTargets[0] : FPersonHandle();
			if (!First.IsSet()) { break; }
			if (C.Kind == EOpCondition::ChosenHasStatus) { bPass = Ctx.Effects->HasStatus(First, C.Tag); break; }
			auto Int = [&World](FPersonHandle H)
			{
				const FPerson* P = World.GetEntities().FindPerson(H);
				float Flat = 0.0f, Percent = 0.0f;
				World.Effects.GetAttributeBonus(H, EAttribute::Intelligence, Flat, Percent);
				return P ? P->GetEffectiveAttribute(EAttribute::Intelligence) + Flat : 0.0f;
			};
			bPass = Int(First) < Int(Ctx.Caster);
			break;
		}

		case EOpCondition::StacksAtLeast:
		case EOpCondition::SelfStacksAtLeast:
			// 至少 N 层（烙罪祭火坛、千叠浪回廊、迅者噬血场；4e-2b2）
			bPass = Ctx.Effects->GetStacks(C.Kind == EOpCondition::SelfStacksAtLeast ? Ctx.Caster : Target, C.Tag) >= (int32)C.Value;
			break;

		case EOpCondition::SelfTroopsBelowRatio:
		{
			// 施法者自己的神性比例（绝境反扑；4f-2）
			const FPerson* P = World.GetEntities().FindPerson(Ctx.Caster);
			const float Ceiling = P ? P->GetDivinityCeiling() : 0.0f;
			bPass = Ceiling > 0.0f && (P->GetHeldDivinity() / Ceiling) < C.Value;
			break;
		}

		case EOpCondition::OtherRatioLower:
		{
			// 「被伤害者」的神性比例比施法者低（伺机猎杀；4f-2）
			auto Ratio = [&World](FPersonHandle H)
			{
				const FPerson* P = World.GetEntities().FindPerson(H);
				const float Ceiling = P ? P->GetDivinityCeiling() : 0.0f;
				return Ceiling > 0.0f ? P->GetHeldDivinity() / Ceiling : 1.0f;
			};
			bPass = Ctx.TriggerTarget.IsSet() && Ratio(Ctx.TriggerTarget) < Ratio(Ctx.Caster);
			break;
		}

		case EOpCondition::TriggerSkillPrepared:
		{
			// 触发它的主动术式要准备（战术大师；4f-2）
			const FSkillEffectDef* FX = XWSkillEffects::Find(Ctx.TriggerSkill);
			bPass = FX && FX->Prepare > 0;
			break;
		}

		case EOpCondition::ChosenAtLeast:
			bPass = Ctx.ChosenTargets.Num() >= (int32)C.Value;   // 战戟风暴（4f-2）
			break;

		case EOpCondition::OtherAgiLower:
		{
			// 「被伤害者」的敏捷比施法者低（迅者噬血场；4e-2b2）
			auto Agi = [&World](FPersonHandle H)
			{
				const FPerson* P = World.GetEntities().FindPerson(H);
				float Flat = 0.0f, Percent = 0.0f;
				World.Effects.GetAttributeBonus(H, EAttribute::Agility, Flat, Percent);
				return P ? P->GetEffectiveAttribute(EAttribute::Agility) + Flat : 0.0f;
			};
			bPass = Ctx.TriggerTarget.IsSet() && Agi(Ctx.TriggerTarget) < Agi(Ctx.Caster);
			break;
		}

		case EOpCondition::EveryNth:
			bPass = C.Value >= 1.0f && (Ctx.TriggerFireCount + 1) % FMath::Max(1, (int32)C.Value) == 0;   // 第 N、2N…次（c5c）
			break;

		case EOpCondition::SourceWithin:
		{
			const FPerson* Src = World.GetEntities().FindPerson(Ctx.TriggerSource);
			const FPerson* Me = World.GetEntities().FindPerson(Ctx.Caster);
			bPass = Src && Me && Src->IsOnMap() && Me->IsOnMap() && XWSpatial::GetDistance(World, Src->TileIndex, Me->TileIndex, ESpatialDistance::Cliff) <= (int32)C.Value;
			break;
		}

		case EOpCondition::RepeatIs:
			bPass = Ctx.RepeatIndex == (int32)C.Value;   // 随机挑人的第几下（c5a）
			break;

		case EOpCondition::TargetIsEnemy:
		{
			const FPerson* Me = World.GetEntities().FindPerson(Ctx.Caster);
			const FPerson* P = World.GetEntities().FindPerson(Target);
			bPass = Me && P && Target != Ctx.Caster && XWRelations::AreHostile(World, *Me, *P);
			break;
		}

		case EOpCondition::TriggerDamageIs:
		{
			// 触发它的那一下是某类伤害（ER-6-11g c3a）：攻击 / 策略看类型，其余看来源
			EDamageFilter Want = EDamageFilter::Num;
			XWData::FindEnumByName(C.Tag.ToString(), &GetDamageFilterId, Want);
			if (Ctx.TriggerHitSource == EDamageFilter::Num) { bPass = false; }
			else if (Want == EDamageFilter::Physical) { bPass = !Ctx.bTriggerStrategy; }
			else if (Want == EDamageFilter::Strategy) { bPass = Ctx.bTriggerStrategy; }
			else { bPass = Want == EDamageFilter::All || Ctx.TriggerHitSource == Want; }
			break;
		}

		case EOpCondition::SelfMoraleAtLeast:   // 心气（第一版落地 L7b）
			bPass = MoraleOf(World, Ctx.Caster) >= C.Value;
			break;

		case EOpCondition::TargetMoraleLower:
			bPass = Target.IsSet() && MoraleOf(World, Target) < MoraleOf(World, Ctx.Caster);
			break;

		case EOpCondition::MoraleHighestAlly:
		{
			TArray<FPersonHandle> Pool;
			CollectNearby(World, Ctx.Caster, World.CombatParams.ZoneRadius, /*bEnemies*/ false, Pool);
			Pool.AddUnique(Ctx.Caster);
			bPass = Target.IsSet();
			const float Mine = Target.IsSet() ? MoraleOf(World, Target) : 0.0f;
			for (FPersonHandle H : Pool) { if (H != Target && MoraleOf(World, H) > Mine) { bPass = false; } }
			break;
		}

		case EOpCondition::CumulativeCount:
			// ⭐ R29 接上了：`Dispatch` 跑触发器时会把该实例的 `FireCount`
			//    填进 `Ctx.TriggerFireCount`。
			// ⚠️ 非触发器上下文里它恒为 0 —— ⭐ 那时这条条件确实不该过。
			bPass = Ctx.TriggerFireCount >= (int32)C.Value;
			break;

		default:
			bPass = true;
			break;
		}

		return C.bNegate ? !bPass : bPass;
	}
}

void SetMoraleReader(FMoraleReader Reader) { MoraleReader() = Reader; }

bool EvaluateConditions(const FEffectOp& Op, const FEffectContext& Ctx,
	FPersonHandle Target)
{
	// ⚠️ 两个条件是**与**关系（用户 2026-09-20 定：不做「或」）
	for (const FOpCondition& C : Op.Cond)
	{
		if (!EvalOne(C, Op, Ctx, Target)) { return false; }
	}
	return true;
}


// ---------------------------------------------------------------------------
// ⭐⭐ 数值解析（5 种来源 + 旧 H-61 缩放）
// ---------------------------------------------------------------------------
float ResolveMagnitude(const FEffectOp& Op, const FEffectContext& Ctx,
	FPersonHandle Target, EScalingAttribute Scaling)
{
	const FXWWorld& World = *Ctx.World;
	const FPerson* Caster = World.GetEntities().FindPerson(Ctx.Caster);
	const FPerson* Victim = World.GetEntities().FindPerson(Target);

	// 数值随交战回合涨（黄衣回音剧场：每回合 +5%；第 4 步 4e-2a）：按施法者的交战回合，第 1 回合不涨
	float Magnitude = Op.Growth == EValueGrowth::PerRound && Op.GrowthTarget == EGrowthTarget::Magnitude
		? Op.Magnitude + Op.GrowthStep * FMath::Max(0, Ctx.Round - 1) : Op.Magnitude;
	if (Magnitude * Op.Magnitude < 0.0f) { Magnitude = 0.0f; }   // 每回合递减到 0 为止，不反过来（怒潮倒灌渊；4e-2b1）
	float Base = Magnitude;

	switch (Op.Source)
	{
	case EMagnitudeSource::Literal:
		break;

	case EMagnitudeSource::PercentOfTriggerDamage:
		Base = Ctx.TriggerDamage * Magnitude;
		break;

	case EMagnitudeSource::PercentOfMaxTroops:
		if (Victim) { Base = Victim->GetDivinityCeiling() * Op.Magnitude; }
		break;

	case EMagnitudeSource::PercentOfCurrentTroops:
		if (Victim) { Base = Victim->GetHeldDivinity() * Op.Magnitude; }
		break;

	case EMagnitudeSource::PercentOfAttribute:
	{
		// ⭐ 「智力 +25%」这类：⚠️ 基数是**目标自己的**那一项属性
		const EAttribute A = AttrFromTag(Op.Tag);
		if (Victim && A != EAttribute::Num)
		{
			Base = Victim->GetEffectiveAttribute(A) * Op.Magnitude;
		}
		break;
	}

	default:
		break;
	}

	// --- ⭐⭐⭐ 旧 H-61 的属性缩放 —— ⚠️ 这是 `GetAttributeScale()` **第一个调用方** ---
	//
	//   ⭐ R20 落它的时候零调用，⚠️ 当时就写明「调它的是效果执行体」。
	//   ⚠️ 对抗 vs 无对抗按**数值正负**分：⭐ 负数 = 在削对面 = 对抗类。
	// ⭐ d2-b 起指令自己带缩放（「削弱部分：力量（对抗）」只缩放其中一条）；没带才用调用方给的整条缩放
	if (Op.Scaling != EScalingAttribute::None)
	{
		Scaling = Op.Scaling;
	}
	if (Scaling != EScalingAttribute::None && Caster)
	{
		const bool bContested = Op.Scaling != EScalingAttribute::None
			? (Op.bContested && Victim && Target != Ctx.Caster)
			: ((Base < 0.0f) && Victim && (Target != Ctx.Caster));

		const float Scale = bContested
			? XWCombatStats::GetContestedScale(Caster->Attributes, Victim->Attributes,
				Scaling, *Ctx.Params)
			: XWCombatStats::GetAttributeScale(Caster->Attributes, Scaling, *Ctx.Params);

		Base *= Scale;
	}

	return Base * Ctx.EffectScale;   // 重放的效果倍率（回响万门廊 0.5；4e-2b2）
}


// ---------------------------------------------------------------------------
// ⭐⭐⭐ 动词执行
// ---------------------------------------------------------------------------
namespace
{
	/** ⭐ 造一个效果实例的公共部分 */
	FEffectInstance MakeInstance(const FEffectOp& Op, const FEffectContext& Ctx,
		FPersonHandle Owner, EEffectCategory Category, float Magnitude)
	{
		FEffectInstance E;
		E.Source = Ctx.Caster;
		E.SourceSkill = Ctx.SkillId;   // ER-6-11g c2
		E.Owner = Owner;
		E.Category = Category;
		E.Magnitude = Magnitude;
		E.StackGroup = Op.StackGroup.IsNone() ? Op.Tag : Op.StackGroup;
		// 增益 / 减益按施加者算（ER-6-11d d2-c）：自己或同一边挂的是增益，敌方挂的是减益；指令标了 Beneficial 也算增益
		const FPerson* From = Ctx.World->GetEntities().FindPerson(Ctx.Caster);
		const FPerson* To = Ctx.World->GetEntities().FindPerson(Owner);
		const bool bByEnemy = From && To && Owner != Ctx.Caster && XWRelations::AreHostile(*Ctx.World, *From, *To);
		E.bBeneficial = (Op.Flags & EOpFlags::Beneficial) != 0 || !bByEnemy;

		if (!Op.Tag.IsNone()) { E.Tags.Add(Op.Tag); }
		if (Op.Flags & EOpFlags::Undispellable) { E.Snapshot.Add(TEXT("Undispellable"), 1.0f); }   // 净化、驱散清不掉（威压咆哮；L5e）
		E.Snapshot.Add(TEXT("AppliedTurn"), (float)Ctx.World->GetCurrentTurn());   // 哪一回合挂上的：同一回合队友重复施加算冲突（L9c 术式搭配）

		// ⭐ 持续：`PersistToEnd` 覆盖 `Count`
		if (Op.Flags & EOpFlags::PersistToEnd)
		{
			E.ExpireAnchor = EExpireAnchor::BattleEnd;
			E.RemainingRounds = -1;
		}
		else
		{
			E.ExpireAnchor = EExpireAnchor::RoundEnd;
			E.RemainingRounds = Op.Count;
		}

		// 到施法者下次行动前（回合数照样兜底；ER-6-11g c3b 起状态与修正也能写）
		if (Op.Flags & EOpFlags::UntilSourceTurn)
		{
			E.ExpireAnchor = EExpireAnchor::SourceTurnBegin;
			E.AnchorUnit = Ctx.Caster;
		}

		return E;
	}

	/** 次数（ER-6-11g c4）：写了 `[最少, 最多]` 就掷骰（场景可用 `DebugOpRoll` 固定），否则就是 Uses */
	int32 RollUses(const FEffectOp& Op, FXWWorld& World)
	{
		if (Op.UsesMax <= Op.Uses) { return Op.Uses; }
		const int32 Span = Op.UsesMax - Op.Uses + 1;
		const int32 Pick = World.DebugOpRoll >= 0.0f ? FMath::Clamp(FMath::FloorToInt(World.DebugOpRoll * Span), 0, Span - 1)
			: World.GetRandom(EXWRandom::Effects).RandRange(0, Span - 1);
		return Op.Uses + Pick;
	}

	/** 来源类型（ER-6-11g c3b 叠加规则）：领域 / 被动 / 主动 / 追击各一类；没有术式的（场景直挂）算 Num */
	ESkillKind SourceClassOf(FName SkillId)
	{
		const FNeutralSkillDef* D = XWEffectHost::FindSkill(SkillId);
		return D ? D->Kind : ESkillKind::Num;
	}

	/**
	 * 叠加规则（ER-6-11g c3b，用户定）：同一人身上、同一类来源、同种效果（类别 + 标签 + 伤害类型都一样）只留一份——
	 * 数值绝对值大的留下，一样大就刷新回合（次数取大）；不同类来源（领域 / 被动 / 主动 / 追击）之间同名也叠。不分施法者。
	 * 持续伤害走自己的规则（c2），触发器不走这里。
	 * @return true = 新的照常挂上；false = 新的不挂（被刷新进旧的，或比旧的弱）
	 */
	bool ResolveStacking(FBattleEffects& Effects, const FEffectInstance& New, bool& bOutRefreshed)
	{
		bOutRefreshed = false;

		// 叠层（ER-6-11g c3c）：同一人、同一条术式、同种 → 加层到上限、刷新回合；不走下面的「只留一份」
		if (const float* Cap = New.Snapshot.Find(TEXT("MaxStacks")))
		{
			TArray<FName> NewTagsS = New.Tags;
			NewTagsS.Sort(FNameLexicalLess());
			for (const FEffectInstance& Old : Effects.GetAll())
			{
				if (Old.Owner != New.Owner || Old.SourceSkill != New.SourceSkill || Old.Category != New.Category || Old.Filter != New.Filter) { continue; }
				TArray<FName> OldTagsS = Old.Tags;
				OldTagsS.Sort(FNameLexicalLess());
				if (OldTagsS != NewTagsS) { continue; }
				if (FEffectInstance* W = Effects.FindMutable(Old.Id))
				{
					const float* Add = New.Snapshot.Find(TEXT("AddStacks"));
					W->StackCount = FMath::Min((int32)*Cap, W->StackCount + (Add ? (int32)*Add : 1));
					W->RemainingRounds = New.RemainingRounds;
				}
				bOutRefreshed = true;
				return false;
			}
			return true;
		}

		const ESkillKind NewClass = SourceClassOf(New.SourceSkill);
		TArray<FName> NewTags = New.Tags;
		NewTags.Sort(FNameLexicalLess());
		for (const FEffectInstance& Old : Effects.GetAll())
		{
			if (Old.Owner != New.Owner || Old.Category != New.Category || Old.Filter != New.Filter) { continue; }
			TArray<FName> OldTags = Old.Tags;
			OldTags.Sort(FNameLexicalLess());
			if (OldTags != NewTags || SourceClassOf(Old.SourceSkill) != NewClass) { continue; }

			const float A = FMath::Abs(New.Magnitude), B = FMath::Abs(Old.Magnitude);
			if (A > B + KINDA_SMALL_NUMBER)
			{
				const int32 OldId = Old.Id;
				Effects.Remove([OldId](const FEffectInstance& E) { return E.Id == OldId; });
				return true;
			}
			if (FMath::IsNearlyEqual(A, B))
			{
				if (FEffectInstance* W = Effects.FindMutable(Old.Id))
				{
					W->RemainingRounds = New.RemainingRounds;
					W->RemainingEffects = FMath::Max(W->RemainingEffects, New.RemainingEffects);
					W->Source = New.Source;
					W->ExpireAnchor = New.ExpireAnchor;
					W->AnchorUnit = New.AnchorUnit;
				}
				bOutRefreshed = true;
				return false;
			}
			return false;
		}
		return true;
	}

	EEffectCategory CategoryOf(EEffectVerb Verb)
	{
		switch (Verb)
		{
		case EEffectVerb::ModifyAttribute:      return EEffectCategory::AttributeModifier;
		case EEffectVerb::ModifyDamageDealt:
		case EEffectVerb::ModifyDamageTaken:
		case EEffectVerb::IgnoreAttribute:      return EEffectCategory::DamageModifier;
		case EEffectVerb::ModifyHealingTaken:   return EEffectCategory::HealingModifier;
		case EEffectVerb::AddTrigger:           return EEffectCategory::Trigger;
		case EEffectVerb::ModifyRange:
		case EEffectVerb::ModifyStatusDuration: return EEffectCategory::RuleOverride;
		default:                                return EEffectCategory::Marker;
		}
	}

	/** ⭐ 施加状态时，按状态定义表决定它落进哪一类 */
	EEffectCategory CategoryOfStatus(FName Tag)
	{
		const FStatusDef* S = XWStatusTable::Find(Tag);
		if (!S) { return EEffectCategory::Marker; }

		switch (S->Kind)
		{
		case EStatusKind::Control:      return EEffectCategory::ActionRestriction;
		case EStatusKind::DamageState:  return EEffectCategory::Periodic;
		case EStatusKind::ActionOutput: return EEffectCategory::Interceptor;
		default:                        return EEffectCategory::Marker;
		}
	}

	/** ⭐⭐ 跑一条 op 对一个目标 */
	void RunOnTarget(const FEffectOp& Op, const FEffectContext& Ctx,
		FPersonHandle Target, EScalingAttribute Scaling, FRunReport& Report)
	{
		FXWWorld& World = *Ctx.World;
		const float Value = ResolveMagnitude(Op, Ctx, Target, Scaling);

		switch (Op.Verb)
		{
		// =============== ⭐ 接线了的 ===============
		case EEffectVerb::Damage:
		{
			// ⭐ ER-6-11d d2-d：和普攻走同一条路——四维吃修正、造成 / 受到的伤害吃修正与被动、双方进入战斗
			if (!World.GetEntities().FindPerson(Ctx.Caster) || !World.GetEntities().FindPerson(Target)) { ++Report.NoTarget; return; }
			// ⚠️ `Op.Magnitude` 是**伤害率**（150% 写成 1.5），不是伤害值
			const bool bStrategy = (Op.Flags & EOpFlags::IsStrategy) != 0;
			if (Target == Ctx.Caster) { ++Report.NoTarget; return; }   // 术式伤害不打自己（独断江天打友方那一下；c5b）
			if (Ctx.HitSource == EDamageFilter::PursuitSkill)   // 援护也拦追击（c5c，用户定）
			{
				Target = CoverRedirect(World, Ctx.Caster, Target);
			}
			float Rate = Op.Magnitude;
			if (Op.MagnitudeMax > Op.Magnitude)   // 伤害率随机区间（凌霄盛怒斩；c5b）
			{
				const float Roll = World.DebugOpRoll >= 0.0f ? World.DebugOpRoll : World.GetRandom(EXWRandom::Effects).GetFraction();
				Rate = FMath::Lerp(Op.Magnitude, Op.MagnitudeMax, Roll);
			}
			if (!Ctx.SkillId.IsNone()) { Rate += Ctx.Effects->GetSkillRateBonus(Ctx.Caster, Ctx.SkillId, bStrategy); }   // 本术式伤害率加成（独断江天）
			Rate *= Ctx.EffectScale;   // 重放的效果倍率（回响万门廊；4e-2b2）
			// 写了「伤害类型：持续伤害」的这一下按持续伤害算（烈焰爆裂当场受一次燃烧；4f-2）
			const EDamageFilter HitSource = Op.Filter == EDamageFilter::DamageOverTime ? EDamageFilter::DamageOverTime : Ctx.HitSource;
			const float Damage = XWEffectHost::ComputeHit(World, Ctx.Caster, Target, Rate, bStrategy, -1.0f, HitSource,
				(Op.Flags & EOpFlags::IgnoreDefense) != 0, Ctx.SkillId);
			float Dealt = 0.0f;
			XWEffectHost::ApplyHit(World, Ctx.Caster, Target, Damage, bStrategy, HitSource, (Op.Flags & EOpFlags::IgnoreEvasion) != 0, &Dealt);
			if (Ctx.CastHits.IsValid()) { ++Ctx.CastHits->FindOrAdd(Target); }   // 这次发动里打中几次（c6）
			Report.TotalDamage += Dealt;   // 被规避记 0（旧 H-151）
			++Report.Executed;
			return;
		}

		case EEffectVerb::ModifySkillChance:
		case EEffectVerb::ModifySkillRate:
		{
			// 发动率 / 本术式伤害率加成（ER-6-11g c5b）：挂成效果实例，出手 / 伤害时去读
			FEffectInstance E = MakeInstance(Op, Ctx, Target, EEffectCategory::RuleOverride, Value);
			E.Tags.Reset();
			E.Tags.Add(Op.Verb == EEffectVerb::ModifySkillChance ? FName(TEXT("SkillChance")) : FName(TEXT("SkillRate")));
			E.Filter = Op.Filter;
			if (Op.Flags & EOpFlags::SameSkillOnly) { E.Snapshot.Add(TEXT("SameSkill"), 1.0f); }
			if (Op.Flags & EOpFlags::DamageSkillsOnly) { E.Snapshot.Add(TEXT("DamageOnly"), 1.0f); }
			if (!Ctx.PickedSkill.IsNone()) { E.Tags.Add(Ctx.PickedSkill); E.Snapshot.Add(TEXT("ForSkill"), 1.0f); }   // 只对挑中的那条（千门洞开处；4e-2b2）
			if (Op.Uses > 0) { E.RemainingEffects = RollUses(Op, World); }
			if (Op.MaxStacks > 0) { E.Snapshot.Add(TEXT("MaxStacks"), (float)Op.MaxStacks); E.StackCount = FMath::Min(Op.MaxStacks, FMath::Max(1, Op.AddStacks)); E.Snapshot.Add(TEXT("AddStacks"), (float)FMath::Max(1, Op.AddStacks)); }
			bool bRefreshed = false;
			if (!ResolveStacking(*Ctx.Effects, E, bRefreshed)) { if (bRefreshed) { ++Report.Executed; } else { ++Report.ConditionFailed; } return; }
			Ctx.Effects->Apply(MoveTemp(E));
			++Report.Executed;
			return;
		}

		case EEffectVerb::BasicAttack:
		{
			// 普攻（ER-6-11g c4）：一次完整的普攻，和平时出手的普攻同一套；双方有一个倒下就不算（千叠浪回廊连击不白扣层；4e-2b2）
			const FPerson* AttackerP = World.GetEntities().FindPerson(Ctx.Caster);
			const FPerson* TargetP = World.GetEntities().FindPerson(Target);
			if (!AttackerP || !TargetP || !AttackerP->IsStanding() || !TargetP->IsStanding()) { ++Report.NoTarget; return; }
			Report.TotalDamage += XWEffectHost::PerformBasicAttack(World, Ctx.Caster, Target);
			++Report.Executed;
			return;
		}

		case EEffectVerb::Counter:
		{
			// 反击（ER-6-11g c3c）：按攻击算，来源 = 反击（写了「反击」的修正管它，写「普攻」的不管，也不接追击）
			if (!World.GetEntities().FindPerson(Ctx.Caster) || !World.GetEntities().FindPerson(Target)) { ++Report.NoTarget; return; }
			const float Damage = XWEffectHost::ComputeHit(World, Ctx.Caster, Target, Op.Magnitude, false, -1.0f, EDamageFilter::Counter);
			float Dealt = 0.0f;
			XWEffectHost::ApplyHit(World, Ctx.Caster, Target, Damage, false, EDamageFilter::Counter, false, &Dealt);
			Report.TotalDamage += Dealt;
			++Report.Executed;
			return;
		}

		case EEffectVerb::Heal:
		{
			FPerson* P = World.GetEntities().FindPerson(Target);
			if (!P) { ++Report.NoTarget; return; }

			// --- ⭐⭐⭐ 恢复**只从伤兵池取**（用户 2026-09-20 更正）---
			//
			//   ⚠️⚠️ 我原来写的是「神性上限的一成 × 恢复率」—— ⭐ 那是**凭空造血**。
			//      用户原话：「**率土是只能恢复伤病，没有其他上限限制**」。
			//
			//   ⭐⭐ 这条更正把 旧 H-67 从「基数拍脑袋」变成了一条**结构规则**：
			//      **上限就是伤兵池本身**，不需要另外设一个封顶。
			//      ⚠️ 池子空了就一点也回不来 —— ⭐ 而那正是阶段 5 那套
			//         「伤兵每战斗回合 ×0.87 会烂掉」想要的压力：
			//         ⭐⭐ **拖得越久，能救回来的越少。**
			//
			//   ⭐⭐ R30 把基数也定了（🔗 旧 H-67 结案）：
			//      **恢复量 = 恢复率 × 施法者当前兵力 × `HealBaseRatio`**
			//      ⚠️ 基数是**当前**兵力不是上限 —— ⭐ 率土就是这样：
			//         打残了再治，治得就少。推导过程见 `CombatStats.h`。
			const float Pool = P->WoundedTroops;
			if (Pool <= 0.0f)
			{
				// ⚠️ 没有伤兵 = 没得恢复 —— ⭐ 这不是失败，是**规则**
				++Report.ConditionFailed;
				return;
			}

			// ⚠️⚠️ 基数要读**兵力的权威口径**（`FCombatStats::Troops`）——
			//    ⭐ R30 我这里读的是裸字段，⚠️ 那时兵力还由血量喂，
			//       两者对不上，结果恢复恒为 0。
			//    ⭐⭐ 旧 H-52 之后两者已经是同一个数，⚠️ 但仍走 `GetStatsFor`：
			//       它还会算失控、神话形态那些倍率。
			const FPerson* Healer = World.GetEntities().FindPerson(Ctx.Caster);
			const float CasterTroops = Healer
				? XWCombatStats::GetStatsFor(*Healer, *Ctx.Params).Troops : 0.0f;

			float Amount = CasterTroops * Ctx.Params->HealBaseRatio * Op.Magnitude * Ctx.EffectScale;   // 重放的效果倍率（4e-2b2）

			// ⭐ 「受到的恢复效果提高」在这里参与（鳃与蹼·抖擞）
			Amount *= Ctx.Effects->GetModifierMultiplier(Target,
				EEffectCategory::HealingModifier, EEffectDirection::Taken);

			// ⚠️⚠️ 两道闸：① 不能超过池子 ② 不能超过神性上限
			Amount = FMath::Min(Amount, Pool);
			const float Before = P->GetHeldDivinity();
			const float Room = FMath::Max(0.0f, P->GetDivinityCeiling() - Before);
			Amount = FMath::Min(Amount, Room);

			P->WoundedTroops -= Amount;
			P->BoundReason = Before + Amount;

			Report.TotalHealing += Amount;
			++Report.Executed;
			return;
		}

		case EEffectVerb::ApplyStatus:
		{
			// ⭐⭐ 状态组 → 从组里随机抽一个（⚠️ 走世界随机流）
			FName Tag = Op.Tag;
			if (const FStatusDef* S = XWStatusTable::Find(Tag);
				S && S->Kind == EStatusKind::Group && S->Members.Num() > 0)
			{
				const int32 Num = S->Members.Num();
				const int32 Pick = World.DebugOpRoll >= 0.0f   // 场景可固定（ER-6-11g c4）
					? FMath::Clamp(FMath::FloorToInt(World.DebugOpRoll * Num), 0, Num - 1)
					: World.GetRandom(EXWRandom::Effects).RandRange(0, Num - 1);
				Tag = S->Members[Pick];
			}

			// ⭐ 即时类（看破 = 清增益、镇静 = 清减益）不留实例，当场清（ER-6-11d d2-c）
			if (const FStatusDef* Def = XWStatusTable::Find(Tag); Def && Def->bInstant)
			{
				if (Tag == TEXT("Dispel") || Tag == TEXT("Cleanse"))
				{
					const bool bClearBeneficial = (Tag == TEXT("Dispel"));
					Ctx.Effects->Remove([Target, bClearBeneficial](const FEffectInstance& E)
					{
						return E.Owner == Target && E.bBeneficial == bClearBeneficial && !E.Snapshot.Contains(TEXT("Undispellable"));
					});
					++Report.Executed;
				}
				else
				{
					++Report.NotWired;   // 其余即时类（急救的条件恢复等）还没接
				}
				return;
			}

			// 只免某一种（`Immune.<状态名>`，狂战之怒免缴械；第 4 步 4f-2）
			if (Ctx.Effects->HasStatus(Target, FName(*(FString(TEXT("Immune.")) + Tag.ToString()))))
			{
				++Report.ConditionFailed;
				return;
			}

			// ⚠️⚠️ 洞察只挡表里声明的那五个 —— ⭐ 不是「所有负面」
			if (XWStatusTable::IsWardedByControlImmune(Tag)
				&& Ctx.Effects->HasStatus(Target, TEXT("ControlImmune")))
			{
				++Report.ConditionFailed;
				return;
			}

			// 被挂控制之前（定命审判庭；4e-2b2）：对要挨控制的人派发，他身上的触发器可以挡掉这次
			if (const FStatusDef* Kind = XWStatusTable::Find(Tag); Kind && Kind->Kind == EStatusKind::Control)
			{
				FEffectContext Before = Ctx;
				Before.TriggerSource = Ctx.Caster;
				Before.TriggerTarget = Target;
				Before.TriggerStatus = Tag;
				Before.TriggerHitSource = EDamageFilter::Num;
				Before.CancelApply = MakeShared<bool>(false);
				Ctx.Effects->Dispatch(World, EBattleEvent::ControlAboutToApply, Target, &Before);
				if (*Before.CancelApply) { ++Report.ConditionFailed; return; }
				const FPerson* Still = World.GetEntities().FindPerson(Target);
				if (!Still || !Still->IsStanding()) { ++Report.NoTarget; return; }
			}

			FEffectInstance E = MakeInstance(Op, Ctx, Target,
				CategoryOfStatus(Tag), Value);
			E.Tags.Reset();
			E.Tags.Add(Tag);
			E.StackGroup = Tag;
			E.Layer = Op.Layer;
			E.Filter = Op.Filter;

			// --- 持续伤害（ER-6-11g c2）：一个人身上同一种只留一份 ---
			//   同一施加者再挂：替换；不同施加者：比换算后的每跳伤害，新的更高才覆盖，否则不生效
			bool bStrategyDot = false;
			if (XWStatusTable::IsDamageOverTime(Tag, &bStrategyDot))
			{
				E.Probability = Op.TickChance;
				E.SubOps = Op.SubOps;   // 每跳之后
				if (Op.Flags & EOpFlags::IgnoreEvasion) { E.Snapshot.Add(TEXT("IgnoreEvasion"), 1.0f); }   // 每跳无视免伤（蚀心毒沼狱；4e-2b1）
				for (const FEffectInstance& Old : Ctx.Effects->GetAll())
				{
					if (Old.Owner != Target || !Old.Tags.Contains(Tag)) { continue; }
					if (Old.Source != Ctx.Caster && World.GetEntities().FindPerson(Old.Source))
					{
						const float OldHit = XWEffectHost::PreviewHit(World, Old.Source, Target, Old.Magnitude, bStrategyDot, EDamageFilter::DamageOverTime);
						const float NewHit = XWEffectHost::PreviewHit(World, Ctx.Caster, Target, Value, bStrategyDot, EDamageFilter::DamageOverTime);
						if (NewHit <= OldHit) { ++Report.ConditionFailed; return; }
					}
					break;
				}
				Ctx.Effects->Remove([Target, Tag](const FEffectInstance& Old) { return Old.Owner == Target && Old.Tags.Contains(Tag); });
			}

			// ⭐ 「停滞」：自身施加的控制效果持续 +1 回合（R29 接上了）
			if (E.RemainingRounds > 0
				&& XWStatusTable::Find(Tag)
				&& XWStatusTable::Find(Tag)->Kind == EStatusKind::Control)
			{
				E.RemainingRounds += Ctx.Effects->GetStatusDurationBonus(Ctx.Caster, Ctx.HitSource == EDamageFilter::PursuitSkill);   // 追击术式发动时出手方记的是追击（6g-2）
			}

			if (Op.Uses > 0) { E.RemainingEffects = RollUses(Op, World); }   // 次数（规避：免几次；ER-6-11g c3b；c4 可掷骰）
			if (Tag == TEXT("Dodge"))   // 每下几率、不限次数、只在攻击距离大于某值时有效（雪刃近身；c6）
			{
				if (Op.TickChance < 1.0f) { E.Probability = Op.TickChance; }
				if (Op.Uses < 0) { E.Snapshot.Add(TEXT("Unlimited"), 1.0f); }
				if (Op.PickRange > 0) { E.Snapshot.Add(TEXT("RangeAbove"), (float)Op.PickRange); }
			}
			if (Op.MaxStacks > 0) { E.Snapshot.Add(TEXT("MaxStacks"), (float)Op.MaxStacks); E.StackCount = FMath::Min(Op.MaxStacks, FMath::Max(1, Op.AddStacks)); E.Snapshot.Add(TEXT("AddStacks"), (float)FMath::Max(1, Op.AddStacks)); }

			// 叠加规则（c3b）：持续伤害上面已按 c2 处理
			if (!XWStatusTable::IsDamageOverTime(Tag))
			{
				bool bRefreshed = false;
				if (!ResolveStacking(*Ctx.Effects, E, bRefreshed))
				{
					if (bRefreshed) { ++Report.Executed; } else { ++Report.ConditionFailed; }
					return;
				}
			}

			Ctx.Effects->Apply(MoveTemp(E));
			++Report.Executed;
			{
				// 状态挂上之后（劫火燎原野；4e-2b2）：对挂上的人派发，带上状态名
				FEffectContext After = Ctx;
				After.TriggerSource = Ctx.Caster;
				After.TriggerTarget = Target;
				After.TriggerStatus = Tag;
				After.TriggerHitSource = EDamageFilter::Num;
				After.CancelApply.Reset();
				Ctx.Effects->Dispatch(World, EBattleEvent::StatusApplied, Target, &After);
			}
			return;
		}

		case EEffectVerb::RemoveStatus:
		{
			// ⚠️ 参照 §3-十二：净化**不阻止再施加**，只删已有的
			const bool bHarmful = (Op.Tag == TEXT("Harmful"));
			Ctx.Effects->Remove([&](const FEffectInstance& E)
			{
				if (E.Owner != Target) { return false; }
				if (bHarmful) { return !E.bBeneficial && !E.Snapshot.Contains(TEXT("Undispellable")); }
				return E.Tags.Contains(Op.Tag);
			});
			++Report.Executed;
			return;
		}

		case EEffectVerb::ConsumeStatus:
		{
			// ⭐ 「花掉」N 层 —— ⚠️ 与移除不同
			Ctx.Effects->ConsumeStacks(Target, Op.Tag, Op.Count);
			++Report.Executed;
			return;
		}

		case EEffectVerb::ModifyAttribute:
		case EEffectVerb::ModifyDamageDealt:
		case EEffectVerb::ModifyDamageTaken:
		case EEffectVerb::ModifyHealingTaken:
		case EEffectVerb::IgnoreAttribute:
		case EEffectVerb::ModifyRange:
		case EEffectVerb::ModifyStatusDuration:
		{
			// ⭐ 这一批都是**常驻修正** —— 挂成效果实例，由各计算链去读（R29 接上了）。
			FEffectInstance E = MakeInstance(Op, Ctx, Target,
				CategoryOf(Op.Verb), Value);

			E.Layer = Op.Layer;
			E.Filter = Op.Filter;

			// ⚠️⚠️ **方向必须写进去** —— ⭐ 不写的话「造成的伤害 +10%」
			//    和「受到的伤害 +10%」在读取口看来一模一样。
			if (Op.Flags & EOpFlags::SameSkillOnly) { E.Snapshot.Add(TEXT("SameSkill"), 1.0f); }   // 只认同一条术式打出的伤害（不熄薪火堂；4e-2b1）
			if (!Ctx.PickedSkill.IsNone()) { E.Tags.Add(Ctx.PickedSkill); E.Snapshot.Add(TEXT("ForSkill"), 1.0f); }   // 只对挑中的那条术式（千门洞开处；4e-2b2）
			if (Op.Verb == EEffectVerb::ModifyDamageDealt)
			{
				E.Tags.Add(TEXT("Dealt"));
			}
			else if (Op.Verb == EEffectVerb::ModifyDamageTaken
				  || Op.Verb == EEffectVerb::ModifyHealingTaken)
			{
				E.Tags.Add(TEXT("Taken"));
			}
			else if (Op.Verb == EEffectVerb::IgnoreAttribute)
			{
				E.Tags.Add(TEXT("IgnoreAttribute"));
			}
			else if (Op.Verb == EEffectVerb::ModifyStatusDuration)
			{
				E.Tags.Add(TEXT("StatusDuration"));
			}

			if (Op.Flags & EOpFlags::SetInsteadOfAdd)
			{
				E.Tags.Add(TEXT("SetInsteadOfAdd"));
			}

			if (Op.Uses > 0) { E.RemainingEffects = RollUses(Op, World); }   // 作用几下就没（ER-6-11g c3b；c4 可掷骰）
			if (Op.MaxStacks > 0) { E.Snapshot.Add(TEXT("MaxStacks"), (float)Op.MaxStacks); E.StackCount = FMath::Min(Op.MaxStacks, FMath::Max(1, Op.AddStacks)); E.Snapshot.Add(TEXT("AddStacks"), (float)FMath::Max(1, Op.AddStacks)); }   // 叠层（c3c）
			if (Op.DecayPerHit > 0.0f) { E.Snapshot.Add(TEXT("Decay"), FMath::Abs(E.Magnitude) * Op.DecayPerHit); }

			// 被挂上属性下降之后（蚀骨恐惧；L5e）：新挂上或刷新都算挂上，每种属性各派发一次（四维一起降算四次）
			auto NoteLowered = [&]()
			{
				if (Op.Verb != EEffectVerb::ModifyAttribute || Value >= 0.0f) { return; }
				static const FName Four[] = { TEXT("Strength"), TEXT("Endurance"), TEXT("Intelligence"), TEXT("Agility") };
				const bool bAll = AttrFromTag(Op.Tag) == EAttribute::Num;
				for (int32 I = 0; I < (bAll ? 4 : 1); ++I)
				{
					if (!IsStanding(World, Target)) { return; }
					FEffectContext After = Ctx;
					After.TriggerSource = Ctx.Caster;
					After.TriggerTarget = Target;
					After.TriggerStatus = bAll ? Four[I] : Op.Tag;
					After.TriggerHitSource = EDamageFilter::Num;
					After.CancelApply.Reset();
					Ctx.Effects->Dispatch(World, EBattleEvent::AttributeLowered, Target, &After);
				}
			};

			{
				bool bRefreshed = false;
				if (!ResolveStacking(*Ctx.Effects, E, bRefreshed))
				{
					if (bRefreshed) { ++Report.Executed; NoteLowered(); } else { ++Report.ConditionFailed; }
					return;
				}
			}

			Ctx.Effects->Apply(MoveTemp(E));
			++Report.Executed;
			NoteLowered();
			return;
		}

		case EEffectVerb::AddTrigger:
		{
			FEffectInstance E = MakeInstance(Op, Ctx, Target,
				EEffectCategory::Trigger, Value);
			E.Trigger = (EBattleEvent)Op.ListenEvent;
			E.SubOps = Op.SubOps;
			// 最多触发几次（`次数`；ER-6-11g c3a 起不再借用回合数）；没写 = 不限
			E.RemainingTriggers = (Op.Uses > 0) ? RollUses(Op, World) : -1;
			if (Op.Flags & EOpFlags::CountMisses) { E.Snapshot.Add(TEXT("CountMisses"), 1.0f); }   // 没掷中也扣次数（c4）
			if (Op.Flags & EOpFlags::TwoBranches) { E.Snapshot.Add(TEXT("TwoBranches"), Op.AddStacks >= 3 ? (float)Op.AddStacks : 1.0f); }   // 二选一（c6）；N 选 1 记 N（L5e）
			if (Op.TickChance < 1.0f) { E.Probability = Op.TickChance; }   // 触发器自己的几率（4e-2b1）
			if (Op.Growth == EValueGrowth::PerMiss) { E.Snapshot.Add(TEXT("MissGrow"), Op.GrowthStep); }   // 没触发几率涨、触发后清零
			E.Filter = Op.Filter;   // 只认某类伤害触发（劫火燎原野只认持续伤害；4e-2b2）
			if (Op.CountUnit == ETriggerCountUnit::PerRound) { E.Snapshot.Add(TEXT("OncePerRound"), 1.0f); }   // 每回合限一次（4e-2b2）
			for (int32 L = 0; L < Op.HpLines.Num(); ++L)   // 血线（c3c）：每条线记下来，跌破过的另记
			{
				E.Snapshot.Add(FName(*FString::Printf(TEXT("Line%d"), L)), Op.HpLines[L]);
			}
			if (Op.Flags & EOpFlags::UntilSourceTurn)   // 到施法者下次行动前（回合数照样兜底）
			{
				E.ExpireAnchor = EExpireAnchor::SourceTurnBegin;
				E.AnchorUnit = Ctx.Caster;
			}

			Ctx.Effects->Apply(MoveTemp(E));
			++Report.Executed;
			return;
		}

		// =============== ⭐⭐⭐ R29 接上的三个 ===============

		case EEffectVerb::ExtraAction:
		{
			// ⭐ 记账，⚠️ 由**主循环**去消费 —— 执行器不该自己再跑一轮行动。
			if (Ctx.PendingExtraActions == nullptr) { ++Report.NotWired; return; }

			int32& Owed = Ctx.PendingExtraActions->FindOrAdd(Target);
			Owed += FMath::Max(1, Op.Count);
			++Report.Executed;
			return;
		}

		case EEffectVerb::Recast:
		{
			// ⚠️⚠️ **禁同名**（用户 2026-09-20 定）——
			//    ⭐ 原文「除自身外」指的是**这一次施法的人**，不是这条术式；
			//       两个犹格·索托斯途径的人对打时 A 能选中 B 的同名主技能，B 那条再选回 A，
			//    ⭐⭐ **无限递归**。所以按名字排。
			if (!Ctx.CastSkill || Ctx.ActiveSkillPool.Num() == 0)
			{
				++Report.NotWired;
				return;
			}

			TArray<const FSkillDef*> Pool;
			for (const FSkillDef* S : Ctx.ActiveSkillPool)
			{
				if (S && S->Name != Op.SourceSkillName) { Pool.Add(S); }
			}
			if (Pool.Num() == 0) { ++Report.NoTarget; return; }

			// ⚠️ 随机**必须走世界随机流**
			const int32 Pick = World.GetRandom(EXWRandom::Effects).RandRange(0, Pool.Num() - 1);

			// ⚠️⚠️ 复刻出来的那一条**不再往下复刻** —— ⭐ 清空池子断掉链条。
			//    参照 §3-十三：递归边界是**战斗规则**，不能靠深度限制兜。
			FEffectContext SubCtx = Ctx;
			SubCtx.ActiveSkillPool.Reset();

			Report.Add(Ctx.CastSkill(*Pool[Pick], SubCtx));
			++Report.Executed;
			return;
		}

		case EEffectVerb::DetonateStatus:
		{
			// ⭐ 「立即引爆剩余燃烧」= 把那条持续伤害**没烧完的部分**一次打完，
			//    ⚠️ 然后移除它。
			// ER-6-11g c2：术式发动时只引爆本术式的那份；伤害走正常结算（策略类按智力、城墙、增减伤、交战都算）
			if (!World.GetEntities().FindPerson(Target) || !World.GetEntities().FindPerson(Ctx.Caster)) { ++Report.NoTarget; return; }
			const float Remaining = Ctx.SkillId.IsNone()
				? Ctx.Effects->DetonateRemaining(Target, Op.Tag)
				: Ctx.Effects->DetonateRemaining(Target, Op.Tag, Ctx.Caster, Ctx.SkillId);
			if (Remaining <= 0.0f) { ++Report.ConditionFailed; return; }

			bool bStrategyDot = false;
			XWStatusTable::IsDamageOverTime(Op.Tag, &bStrategyDot);
			const float Damage = XWEffectHost::ComputeHit(World, Ctx.Caster, Target, Remaining, bStrategyDot, -1.0f, EDamageFilter::DamageOverTime, false, Ctx.SkillId);
			float Dealt = 0.0f;
			XWEffectHost::ApplyHit(World, Ctx.Caster, Target, Damage, bStrategyDot, EDamageFilter::DamageOverTime, false, &Dealt);
			Report.TotalDamage += Dealt;
			++Report.Executed;
			return;
		}

		case EEffectVerb::TickStatus:
		{
			// 当场跳一次（劫火燎原野；4e-2b2）：目标身上这种持续伤害立刻多结算一跳，剩余回合不变
			const FName Want = Op.Tag.IsNone() ? Ctx.TriggerStatus : Op.Tag;
			if (Want.IsNone() || !XWStatusTable::IsDamageOverTime(Want)) { ++Report.ConditionFailed; return; }
			int32 Id = INDEX_NONE;
			for (const FEffectInstance& E : Ctx.Effects->GetAll())
			{
				if (E.Owner == Target && E.Tags.Contains(Want)) { Id = E.Id; break; }
			}
			if (Id == INDEX_NONE || !XWEffectHost::TickNow(World, Id)) { ++Report.NoTarget; return; }
			++Report.Executed;
			return;
		}

		case EEffectVerb::AddTerror:
		{
			// 恐惧（第一版落地 L7b）：写进关系网络的心境，心气现算跟着变；到底的判定由战斗的心气在下一下打中时做
			if (!World.GetEntities().FindPerson(Target)) { ++Report.NoTarget; return; }
			XWNetwork::Add(World, FNetNode::Of(Target), TEXT("Terror"), FNetNode::MakeSelf(), Op.Magnitude, TEXT("Skill"));
			++Report.Executed;
			return;
		}

		case EEffectVerb::PayTroops:
		{
			// 付出神性（舍身击、血战；第 4 步 4f-1）：照挨打的分法进伤兵池，不吃增减伤，最少留 1 点、不会因此倒下
			FPerson* P = World.GetEntities().FindPerson(Target);
			if (!P || !Ctx.Params) { ++Report.NoTarget; return; }
			const float Held = P->GetHeldDivinity();
			const float Cost = FMath::Min(Held * Op.Magnitude, Held - 1.0f);
			if (Cost <= 0.0f) { ++Report.ConditionFailed; return; }
			P->BoundReason = Held - Cost;
			P->WoundedTroops += Cost * FMath::Clamp(Ctx.Params->WoundedRatio, 0.0f, 1.0f);
			++Report.Executed;
			return;
		}

		case EEffectVerb::BlockStatus:
			// 挡掉（定命审判庭；4e-2b2）：只在「被挂控制之前」里有用
			if (!Ctx.CancelApply.IsValid()) { ++Report.NotWired; return; }
			*Ctx.CancelApply = true;
			++Report.Executed;
			return;

		case EEffectVerb::RecastFired:
		{
			// 重放（回响万门廊；4e-2b2）：目标以施法者身份把刚发动的那条再发动一次（不掷几率、跳过准备），数值 × 这条的数值
			if (Ctx.TriggerSkill.IsNone() || !World.GetEntities().FindPerson(Target)) { ++Report.NoTarget; return; }
			if (XWEffectHost::RecastScaled(World, Target, Ctx.TriggerSkill, Op.Magnitude > 0.0f ? Op.Magnitude : 1.0f) > 0) { ++Report.Executed; }
			else { ++Report.NoTarget; }
			return;
		}

		default:
			++Report.NotWired;
			return;
		}
	}
}

FRunReport Run(const TArray<FEffectOp>& Ops, const FEffectContext& Ctx,
	EScalingAttribute Scaling)
{
	FRunReport Report;
	if (!Ctx.IsValid()) { return Report; }

	for (const FEffectOp& Op : Ops)
	{
		// --- ⭐⭐⭐ 旧 H-70：带节点的**非触发器** op 要**挂起来**，不当场跑 ---
		//
		//   ⚠️⚠️ 缺口 ⑧ 当初的解法是给 op 加一个 `ListenEvent` 说明
		//      「每回合」挂哪个节点 —— ⭐ 字段加了，
		//      ⚠️ 但 R28 之前**执行器只在 `AddTrigger` 上读它**。
		//   ⭐⭐ 后果：「不沉渊之城」那条「**每回合** 80% 几率恢复」
		//      会在施放当时**一次性**执行。
		//   ⚠️ 这类错特别难发现 —— 照样有日志、照样有数字，**只是次数不对**。
		if (Op.Verb != EEffectVerb::AddTrigger && Op.ListenEvent != 0xFF)
		{
			// ⭐ 包成一个触发器：⚠️ 子指令上**必须清掉** `ListenEvent`，
			//    否则每次触发又会再包一层。
			FEffectOp Inner = Op;
			Inner.ListenEvent = 0xFF;

			FEffectOp Wrapper;
			Wrapper.Verb = EEffectVerb::AddTrigger;
			Wrapper.Target = EOpTarget::Self;
			Wrapper.ListenEvent = Op.ListenEvent;
			Wrapper.SubOps.Add(MoveTemp(Inner));
			Wrapper.Flags = EOpFlags::PersistToEnd;

			TArray<FPersonHandle> Holder;
			ResolveTargets(Wrapper, Ctx, Holder);
			for (FPersonHandle H : Holder)
			{
				RunOnTarget(Wrapper, Ctx, H, Scaling, Report);
			}
			continue;
		}

		if (IsFormationTarget(Op.Target)) { ++Report.NotWired; continue; }   // 没有编队了（d2-c）

		// 让两个敌人互打（纷争诅咒；第 4 步 4f-2）：距离内神性最多的敌人攻击神性最少的，后者再策略攻击前者
		if (Op.Verb == EEffectVerb::EnemyDuel)
		{
			FXWWorld& W = *Ctx.World;
			if (!EvaluateConditions(Op, Ctx, Ctx.Caster)) { ++Report.ConditionFailed; continue; }
			TArray<FPersonHandle> Pool;
			CollectNearby(W, Ctx.Caster, PickRadius(Ctx), /*bEnemies*/ true, Pool);
			FPersonHandle Most, Least;
			float MostValue = -FLT_MAX, LeastValue = FLT_MAX;
			for (FPersonHandle H : Pool)
			{
				const float V = W.GetEntities().FindPerson(H)->GetHeldDivinity();
				if (V > MostValue) { MostValue = V; Most = H; }
				if (V < LeastValue) { LeastValue = V; Least = H; }
			}
			if (!Most.IsSet() || !Least.IsSet() || Most == Least) { ++Report.NoTarget; continue; }
			auto Hit = [&W, &Ctx, &Op, &Report](FPersonHandle From, FPersonHandle To, bool bStrategy)
			{
				const FPerson* F = W.GetEntities().FindPerson(From);
				const FPerson* T = W.GetEntities().FindPerson(To);
				if (!F || !T || !F->IsStanding() || !T->IsStanding()) { return; }
				const float Damage = XWEffectHost::ComputeHit(W, From, To, Op.Magnitude * Ctx.EffectScale, bStrategy, -1.0f, Ctx.HitSource);
				float Dealt = 0.0f;
				XWEffectHost::ApplyHit(W, From, To, Damage, bStrategy, Ctx.HitSource, false, &Dealt);
				Report.TotalDamage += Dealt;
			};
			Hit(Most, Least, false);
			Hit(Least, Most, true);
			++Report.Executed;
			continue;
		}

		// 让友方出手（ER-6-11g c5c）：挑属性最高的另一个友方，由他打他攻击距离内最近的两个敌人
		if (Op.Verb == EEffectVerb::AllyAttack)
		{
			// 模式（存在 MaxStacks 的位里；c6）：1 = 挑属性最低的，2 = 出手者就是「被伤害者」，4 = 按他力 / 智较高的打攻击或策略，8 = 打随机敌人
			FXWWorld& W = *Ctx.World;
			if (!EvaluateConditions(Op, Ctx, Ctx.TriggerTarget.IsSet() ? Ctx.TriggerTarget : Ctx.Caster)) { ++Report.ConditionFailed; continue; }
			const int32 Mode = Op.MaxStacks;
			const EAttribute Attr = AttrFromTag(Op.Tag);
			FPersonHandle Best;
			if (Mode & 2) { Best = Ctx.TriggerTarget; }
			else
			{
				FEffectContext Pick = Ctx;
				if (Op.PickRange > 0) { Pick.SkillRange = Op.PickRange; }
				TArray<FPersonHandle> Allies;
				AlliesInRange(Pick, false, Allies);
				float BestValue = 0.0f;
				for (FPersonHandle H : Allies)
				{
					if (H == Ctx.Caster) { continue; }   // 不含自己（用户定）
					const FPerson* P = W.GetEntities().FindPerson(H);
					if (!P) { continue; }
					const float V = Attr != EAttribute::Num ? P->GetEffectiveAttribute(Attr) : 0.0f;
					if (!Best.IsSet() || ((Mode & 1) ? V < BestValue : V > BestValue)) { BestValue = V; Best = H; }
				}
			}
			const FPerson* Actor = W.GetEntities().FindPerson(Best);
			if (!Actor || !Actor->IsStanding()) { ++Report.NoTarget; continue; }
			const bool bStrategy = (Mode & 4) && Actor->GetEffectiveAttribute(EAttribute::Intelligence) > Actor->GetEffectiveAttribute(EAttribute::Strength);
			FEffectContext AllyCtx = Ctx;
			AllyCtx.Caster = Best;
			AllyCtx.ChosenTargets.Reset();
			const int32 Want = Op.Uses > 0 ? Op.Uses : 2;
			TArray<FPersonHandle> Foes;
			if (Mode & 8)
			{
				TArray<FPersonHandle> Pool;
				NearestEnemies(AllyCtx, 99, Pool);
				while (Pool.Num() > 0 && Foes.Num() < Want)
				{
					const int32 K = W.DebugOpRoll >= 0.0f ? FMath::Clamp(FMath::FloorToInt(W.DebugOpRoll * Pool.Num()), 0, Pool.Num() - 1) : W.GetRandom(EXWRandom::Effects).RandRange(0, Pool.Num() - 1);
					Foes.Add(Pool[K]);
					Pool.RemoveAt(K);
				}
			}
			else { NearestEnemies(AllyCtx, Want, Foes); }
			for (FPersonHandle F : Foes)
			{
				float AllyRate = Op.Magnitude;   // 区间每下掷（御风逐猎场 120%~180%；4e-2b1）
				if (Op.MagnitudeMax > Op.Magnitude) { AllyRate = FMath::Lerp(Op.Magnitude, Op.MagnitudeMax, W.DebugOpRoll >= 0.0f ? W.DebugOpRoll : W.GetRandom(EXWRandom::Effects).GetFraction()); }
				const float Damage = XWEffectHost::ComputeHit(W, Best, F, AllyRate * Ctx.EffectScale, bStrategy, -1.0f, EDamageFilter::ActiveSkill);
				float Dealt = 0.0f;
				XWEffectHost::ApplyHit(W, Best, F, Damage, bStrategy, EDamageFilter::ActiveSkill, false, &Dealt);
				Report.TotalDamage += Dealt;
				if (Ctx.CastHits.IsValid()) { ++Ctx.CastHits->FindOrAdd(F); }   // 这次发动里打中几次（恩威并施；c6）
			}
			++Report.Executed;
			continue;
		}

		// 借术（c6）：距离内自己以外所有人（敌我）身上已接好的主动术式里随机抽一条（不含同名），当场发动
		if (Op.Verb == EEffectVerb::Borrow)
		{
			FXWWorld& W = *Ctx.World;
			const FPerson* Me = W.GetEntities().FindPerson(Ctx.Caster);
			if (!Me || !Me->IsOnMap() || !EvaluateConditions(Op, Ctx, Ctx.Caster)) { ++Report.ConditionFailed; continue; }
			const FNeutralSkillDef* Self = XWEffectHost::FindSkill(Ctx.SkillId);
			TArray<int32> Disk;
			ReachDisk(W, Me->TileIndex, Op.PickRange > 0 ? Op.PickRange : (Ctx.SkillRange != INDEX_NONE ? Ctx.SkillRange : 3), Disk);   // 没写距离按最远射程 3（4b，原 5）
			TArray<FName> Pool;
			for (int32 T : Disk)
			{
				for (FPersonHandle H : W.GetOccupancy().GetPeopleAt(T))
				{
					const FPerson* P = W.GetEntities().FindPerson(H);
					if (!P || H == Ctx.Caster || !P->IsStanding()) { continue; }
					for (const FName& Id : P->SkillSlots)
					{
						const FNeutralSkillDef* D = XWEffectHost::FindSkill(Id);
						const FSkillEffectDef* FX = D ? XWSkillEffects::Find(D->Id) : nullptr;
						if (!D || !FX || D->Kind != ESkillKind::Active || !FX->Pending.IsEmpty() || (Self && D->Name == Self->Name)) { continue; }
						Pool.AddUnique(D->Id);
					}
				}
			}
			if (Pool.Num() == 0) { ++Report.NoTarget; continue; }
			const int32 K = W.DebugOpRoll >= 0.0f ? FMath::Clamp(FMath::FloorToInt(W.DebugOpRoll * Pool.Num()), 0, Pool.Num() - 1) : W.GetRandom(EXWRandom::Effects).RandRange(0, Pool.Num() - 1);
			UE_LOG(LogTemp, Log, TEXT("[XW] %s borrows %s"), *Me->Name, *XWEffectHost::FindSkill(Pool[K])->Name);
			if (XWEffectHost::CastSkillAs(W, Ctx.Caster, Pool[K], FPersonHandle()) > 0) { ++Report.Executed; } else { ++Report.NoTarget; }
			continue;
		}

		// 发动术式（c6）：对这条指令的目标发动 Tag 那条术式（三环连计）
		if (Op.Verb == EEffectVerb::CastSkill)
		{
			TArray<FPersonHandle> On;
			ResolveTargets(Op, Ctx, On);
			if (On.Num() == 0) { ++Report.NoTarget; continue; }
			for (FPersonHandle T : On)
			{
				if (!EvaluateConditions(Op, Ctx, T)) { ++Report.ConditionFailed; continue; }
				if (XWEffectHost::CastSkillAs(*Ctx.World, Ctx.Caster, Op.Tag, T) > 0) { ++Report.Executed; } else { ++Report.NoTarget; }
			}
			continue;
		}

		// 挑友方术式（千门洞开处；4e-2b2）：领域距离内友方（含自己）装着的主动术式里随机挑几条，对每条跑子指令；
		// 上一次挑的有一条真的发动了就多挑一条，上一次挑的加成在这里一并去掉
		if (Op.Verb == EEffectVerb::PickAllySkills)
		{
			FXWWorld& W = *Ctx.World;
			if (!EvaluateConditions(Op, Ctx, Ctx.Caster)) { ++Report.ConditionFailed; continue; }
			bool bWiden = false;
			Ctx.Effects->Remove([&Ctx, &bWiden](const FEffectInstance& E)
			{
				if (E.Source != Ctx.Caster || E.SourceSkill != Ctx.SkillId || !E.Snapshot.Contains(TEXT("ForSkill"))) { return false; }
				bWiden = bWiden || E.Snapshot.Contains(TEXT("Fired"));
				return true;
			});
			const int32 Want = FMath::Max(1, Op.Uses) + (bWiden ? 1 : 0);
			TArray<FPersonHandle> Allies;
			CollectNearby(W, Ctx.Caster, Op.PickRange > 0 ? Op.PickRange : PickRadius(Ctx), /*bEnemies*/ false, Allies);
			TArray<TPair<FPersonHandle, FName>> Pool;   // 格号序 × 槽序（确定性）
			for (FPersonHandle H : Allies)
			{
				const FPerson* P = W.GetEntities().FindPerson(H);
				if (!P) { continue; }
				for (const FName& Id : P->SkillSlots)
				{
					const FNeutralSkillDef* D = Id.IsNone() ? nullptr : XWEffectHost::FindSkill(Id);
					const FSkillEffectDef* FX = D ? XWSkillEffects::Find(D->Id) : nullptr;
					if (!D || !FX || D->Kind != ESkillKind::Active || !FX->Pending.IsEmpty()) { continue; }
					Pool.Add({ H, D->Id });
				}
			}
			if (Pool.Num() == 0) { ++Report.NoTarget; continue; }
			for (int32 N = 0; N < Want && Pool.Num() > 0; ++N)
			{
				const int32 K = W.DebugOpRoll >= 0.0f ? FMath::Clamp(FMath::FloorToInt(W.DebugOpRoll * Pool.Num()), 0, Pool.Num() - 1)
					: W.GetRandom(EXWRandom::Effects).RandRange(0, Pool.Num() - 1);
				FEffectContext Sub = Ctx;
				Sub.TriggerSource = Ctx.Caster;
				Sub.TriggerTarget = Pool[K].Key;
				Sub.PickedSkill = Pool[K].Value;
				Report.Add(Run(Op.SubOps, Sub, Scaling));
				Pool.RemoveAt(K);
			}
			++Report.Executed;
			continue;
		}

		// 对范围内每个人各跑一次（迅者噬血场；4e-2b2）：领域距离（或挑人距离）内自己以外站着的人，敌我都算，以他为「被伤害者」
		if (Op.Verb == EEffectVerb::ForEachInRange)
		{
			if (!EvaluateConditions(Op, Ctx, Ctx.Caster)) { ++Report.ConditionFailed; continue; }
			const int32 R = Op.PickRange > 0 ? Op.PickRange : PickRadius(Ctx);
			TArray<FPersonHandle> Pool;
			CollectNearby(*Ctx.World, Ctx.Caster, R, /*bEnemies*/ true, Pool);
			CollectNearby(*Ctx.World, Ctx.Caster, R, /*bEnemies*/ false, Pool);
			Pool.Remove(Ctx.Caster);
			for (FPersonHandle H : Pool)
			{
				FEffectContext Sub = Ctx;
				Sub.TriggerSource = Ctx.Caster;
				Sub.TriggerTarget = H;
				Report.Add(Run(Op.SubOps, Sub, Scaling));
			}
			++Report.Executed;
			continue;
		}

		// 随机挑人（ER-6-11g c5a）：每次在术式距离内各自挑一个，对他跑子指令
		if (Op.Verb == EEffectVerb::PickRandom)
		{
			FXWWorld& W = *Ctx.World;
			if (!EvaluateConditions(Op, Ctx, Ctx.Caster)) { ++Report.ConditionFailed; continue; }   // 随机挑人自己的条件（交战第 4 回合起；c5b）
			const int32 Times = Op.Uses > 0 ? RollUses(Op, W) : 1;
			for (int32 R = 0; R < Times; ++R)
			{
				TArray<FPersonHandle> Pool;
				RandomPool(Ctx, Op.Target == EOpTarget::AnyOther, Pool, Op.PickRange, Op.Target == EOpTarget::AllyGroup || Op.Target == EOpTarget::AllySingle);
				if (Pool.Num() == 0) { ++Report.NoTarget; break; }
				const int32 Pick = W.DebugOpRoll >= 0.0f ? FMath::Clamp(FMath::FloorToInt(W.DebugOpRoll * Pool.Num()), 0, Pool.Num() - 1)
					: W.GetRandom(EXWRandom::Effects).RandRange(0, Pool.Num() - 1);
				FEffectContext Sub = Ctx;
				Sub.TriggerSource = Ctx.Caster;
				Sub.TriggerTarget = Pool[Pick];
				Sub.RepeatIndex = R + 1;
				Report.Add(Run(Op.SubOps, Sub, Scaling));
				++Report.Executed;
			}
			continue;
		}

		TArray<FPersonHandle> Targets;
		ResolveTargets(Op, Ctx, Targets);

		if (Targets.Num() == 0) { ++Report.NoTarget; continue; }

		// ⭐ `Count` 在伤害类上是**次数**，在状态类上是**回合数** ——
		//    ⚠️ 只有伤害要重复跑。
		// 普攻写了次数（千叠浪回廊连击；4e-2b2）：每次重新核对条件，过不了就停
		const int32 Repeats = (Op.Verb == EEffectVerb::Damage || Op.Verb == EEffectVerb::BasicAttack)
			? FMath::Max(1, Op.Count) : 1;
		bool bStopRepeats = false;

		for (int32 R = 0; R < Repeats; ++R)
		{
			// ⭐ `IndependentTargets`：每次重新选一遍目标
			if (R > 0 && (Op.Flags & EOpFlags::IndependentTargets))
			{
				ResolveTargets(Op, Ctx, Targets);
				if (Targets.Num() == 0) { ++Report.NoTarget; break; }
			}

			if (bStopRepeats) { break; }
			for (FPersonHandle T : Targets)
			{
				if (!EvaluateConditions(Op, Ctx, T))
				{
					++Report.ConditionFailed;
					if (Op.Verb == EEffectVerb::BasicAttack) { bStopRepeats = true; }
					continue;
				}
				const int32 Before = Report.Executed;
				RunOnTarget(Op, Ctx, T, Scaling, Report);

				// 成功之后（ER-6-11g c2）：造成伤害 / 引爆 / 恢复对这个人生效了，接着跑子指令；「被伤害者」「相邻」从他算起
				if (Report.Executed > Before && Op.SubOps.Num() > 0
					&& (Op.Verb == EEffectVerb::Damage || Op.Verb == EEffectVerb::DetonateStatus || Op.Verb == EEffectVerb::Heal || Op.Verb == EEffectVerb::BasicAttack))
				{
					FEffectContext Sub = Ctx;
					Sub.TriggerSource = Ctx.Caster;
					Sub.TriggerTarget = T;
					Report.Add(Run(Op.SubOps, Sub, Scaling));
				}
			}
		}
	}

	return Report;
}

} // namespace XWEffectExec
