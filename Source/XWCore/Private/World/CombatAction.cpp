// Copyright Epic Games, Inc. All Rights Reserved.
//
// 出手（规格 07「出手」）：主动术式 → 普攻 → 追击，挨打的一方当场援护 / 反击，普攻完成派发触发器；
// 伤害统一走 ComputeHit / ApplyHit（术式伤害也一样），持续效果每回合跳一次。

#include "World/Adam.h"
#include "World/Aptitude.h"
#include "World/Combat.h"
#include "World/EffectHost.h"
#include "World/Domains.h"
#include "World/Modifiers.h"
#include "World/Spatial.h"
#include "World/Bonds.h"
#include "World/Romance.h"
#include "World/Morale.h"
#include "World/BattleState.h"
#include "World/WorldEvents.h"

#include "Entity/EntityRegistry.h"
#include "Entity/StatusTable.h"
#include "Movement/MapOccupancy.h"
#include "World/BattleZones.h"
#include "World/CityDefense.h"
#include "World/Missionary.h"
#include "World/CombatStats.h"
#include "World/EffectExecutor.h"
#include "World/Equipping.h"
#include "World/LandmarkTypes.h"
#include "World/ImprovementTypes.h"
#include "World/NeutralSkillPool.h"
#include "World/SkillEffects.h"
#include "World/SignatureSkills.h"
#include "World/SkillSlots.h"
#include "World/XWWorld.h"
#include "Core/XWLog.h"

namespace XWCombat
{

namespace
{
	const FName TagPrepare(TEXT("Prepare"));
	const FName TagTaunt(TEXT("Taunt"));
	const FName TagGuard(TEXT("Guard"));
	const FName TagCounter(TEXT("Counter"));
	const FName TagBleed(TEXT("Bleed"));
	const FName TagRegen(TEXT("Regen"));
	const FName TagBerserk(TEXT("Berserk"));
	const FName TagCombo(TEXT("Combo"));
	const FName TagFirstBattle(TEXT("Mark.FirstBattle"));
	const FName TagBlock(TEXT("Block"));   // 卸力
	const FName TagIgnite(TEXT("Mark.Ignite"));   // 烙罪祭火坛
	const FName TagNextIgnoreDodge(TEXT("Mark.NextIgnoreDodge"));   // 必中追猎：自己下一次造成伤害不吃规避
	const FName TagUntargetable(TEXT("Untargetable"));   // 隐身术：不能被选为普攻、主动、追击的目标
	const FName TagSkipPrepare(TEXT("SkipPrepare"));   // 凯歌战场：要准备的主动术式按数值的几率跳过准备
	const FName TagSplash(TEXT("Splash"));   // 分兵：普攻后对攻击目标相邻的敌人各打一下（长枪林阵）

	/** 预估伤害（比持续伤害强弱、界面预览）时不派发「伤害之前」 */
	bool GPreviewing = false;

	bool Standing(const FXWWorld& World, FPersonHandle H)
	{
		const FPerson* P = World.GetEntities().FindPerson(H);
		return P && P->IsOnMap() && P->IsStanding();
	}

	/** 能挨打：站在地图上的，或是在城里当守军、还站得起来的 */
	bool CanBeHit(const FXWWorld& World, FPersonHandle H)
	{
		const FPerson* P = World.GetEntities().FindPerson(H);
		return P && P->IsStanding() && (P->IsOnMap() || World.GetCities().GetCityOf(H).IsSet());
	}

	/** 这个人此刻站在哪格：城里的人算市中心 */
	int32 EffectiveTile(const FXWWorld& World, FPersonHandle H)
	{
		const FPerson* P = World.GetEntities().FindPerson(H);
		if (!P) { return INDEX_NONE; }
		if (P->IsOnMap()) { return P->TileIndex; }
		const FCity* City = World.GetCities().Find(World.GetCities().GetCityOf(H));
		return City ? City->CenterTile : INDEX_NONE;
	}

	int32 EffectiveTile(const FXWWorld& World, FPersonHandle H);
	/**
	 * 打得到要多远：空间骨架的断崖距离——格距 + 两端高度层差 N ≥ 2 时多算 N − 1；站在高处不加射程。
	 */
	int32 Reach(const FXWWorld& World, int32 From, int32 To)
	{
		return (From != INDEX_NONE && To != INDEX_NONE) ? XWSpatial::GetDistance(World, From, To, ESpatialDistance::Cliff) : MAX_int32;
	}

	int32 Distance(const FXWWorld& World, FPersonHandle A, FPersonHandle B)
	{
		return Reach(World, EffectiveTile(World, A), EffectiveTile(World, B));
	}

	/** 身上的控制状态关掉了这项权利吗（状态定义表的 RestrictedRight：NoActive / NoBasicAttack / NoCounter） */
	bool IsRestricted(const FXWWorld& World, FPersonHandle H, const TCHAR* Right)
	{
		for (const FEffectInstance& E : World.Effects.GetAll())
		{
			if (E.Owner != H) { continue; }
			for (FName Tag : E.Tags)
			{
				const FStatusDef* Def = XWStatusTable::Find(Tag);
				if (Def && FString(Def->RestrictedRight).Contains(Right)) { return true; }
			}
		}
		return false;
	}

	/** 这个人身上某标签的第一条实例（按挂上的先后） */
	const FEffectInstance* FindOn(const FXWWorld& World, FPersonHandle H, FName Tag)
	{
		for (const FEffectInstance& E : World.Effects.GetAll())
		{
			if (E.Owner == H && E.Tags.Contains(Tag)) { return &E; }
		}
		return nullptr;
	}

	/** 烙罪祭火坛：记「谁已经打过被点着的人第一下」的键 */
	FName IgniteKey(FPersonHandle Attacker) { return FName(TEXT("Used"), Attacker.Index + 1); }

	/** B 身上有 A 这一边（施加者和 A 不敌对、A 和 B 敌对）点着的标记，A 这一回合还没打过他第一下 → 那条标记 */
	const FEffectInstance* FindIgnite(const FXWWorld& World, FPersonHandle A, FPersonHandle B)
	{
		const FPerson* PA = World.GetEntities().FindPerson(A);
		const FPerson* PB = World.GetEntities().FindPerson(B);
		if (!PA || !PB || A == B || !AreHostile(World, *PA, *PB)) { return nullptr; }
		for (const FEffectInstance& E : World.Effects.GetAll())
		{
			if (E.Owner != B || !E.Tags.Contains(TagIgnite) || E.Snapshot.Contains(IgniteKey(A))) { continue; }
			const FPerson* S = World.GetEntities().FindPerson(E.Source);
			if (S && !AreHostile(World, *PA, *S)) { return &E; }
		}
		return nullptr;
	}

	/** A 打 B 的第一下：用掉 A 的这一下，返回 true = 这一下不吃规避 */
	bool UseIgniteFirstHit(FXWWorld& World, FPersonHandle A, FPersonHandle B)
	{
		const FEffectInstance* E = FindIgnite(World, A, B);
		if (!E) { return false; }
		if (FEffectInstance* W = World.Effects.FindMutable(E->Id)) { W->Snapshot.Add(IgniteKey(A), 1.0f); }
		return true;
	}

	FEffectContext MakeContext(FXWWorld& World, FPersonHandle Caster)
	{
		FEffectContext Ctx;
		Ctx.World = &World;
		Ctx.Effects = &World.Effects;
		Ctx.Params = &World.CombatParams;
		Ctx.Caster = Caster;
		Ctx.Round = XWBattleState::GetEngagedRound(World, Caster);   // 交战第几回合
		return Ctx;
	}

	/** 装着的、已换算、已写效果、不是待接的术式 */
	struct FSlotSkill { const FNeutralSkillDef* Skill; const FSkillEffectDef* FX; };
	void GetSlotSkills(const FXWWorld& World, FPersonHandle Handle, const FPerson& P, ESkillKind Kind, TArray<FSlotSkill>& Out)
	{
		for (int32 I = 0; I < FPerson::SkillSlotCount; ++I)
		{
			const FNeutralSkillDef* Skill = XWNeutralSkills::FindAny(P.SkillSlots[I]);
			const FSkillEffectDef* FX = Skill ? XWSkillEffects::Find(Skill->Id) : nullptr;
			if (!Skill || !FX || Skill->Kind != Kind) { continue; }
			Out.Add({ Skill, FX });
		}
	}

	/** 术式的指令（原样拷一份） */
	TArray<FEffectOp> ProjectedOps(const FSlotSkill& S)
	{
		TArray<FEffectOp> Ops = S.FX->Ops;
		return Ops;
	}

	bool Roll(FXWWorld& World, float Chance)
	{
		if (World.bDebugSkillsAlwaysFire || Chance >= 1.0f) { return true; }
		return World.GetRandom(EXWRandom::Combat).FRand() < Chance;
	}

	/** 术式要不要挑目标、挑敌方还是友方；治疗类（恢复兵力 / 休整）另说 */
	void ClassifySkill(const FSkillEffectDef& FX, bool& bNeedsTargets, bool& bEnemies, bool& bHeal)
	{
		bNeedsTargets = false; bEnemies = false; bHeal = false;
		for (const FEffectOp& Op : FX.Ops)
		{
			if (Op.Target == EOpTarget::EnemySingle || Op.Target == EOpTarget::EnemyGroup
				|| Op.Target == EOpTarget::AllySingle || Op.Target == EOpTarget::AllyGroup)
			{
				bNeedsTargets = true;
				// 有任何一条打敌人就按敌人挑；友方那一边由执行器从距离内补（敌我混合目标）
				bEnemies = bEnemies || Op.Target == EOpTarget::EnemySingle || Op.Target == EOpTarget::EnemyGroup;
			}
			if (Op.Verb == EEffectVerb::Heal || (Op.Verb == EEffectVerb::ApplyStatus && Op.Tag == TagRegen)) { bHeal = true; }
		}
	}

	/**
	 * 挑术式目标：距离 = csv 的距离 + 身上的「术式距离」修正。预填的格子有效就用（取前 N 个）；
	 * 一个都不能用就兜底：敌方挑最近的；治疗挑伤兵池最多的友方；护卫挑施术者最在乎的友方（`XWBonds::GetCare`，都不在乎再按远近）；
	 * 增益挑最近的友方（自己排最后）。N 按「目标数」掷。
	 */
	void PickSkillTargets(FXWWorld& World, FPersonHandle Actor, int32 Origin, const FNeutralSkillDef& Skill, const FSkillEffectDef& FX,
		const TArray<int32>& Tiles, bool bEnemies, bool bHeal, TArray<FPersonHandle>& Out)
	{
		Out.Reset();
		const FPerson* Me = World.GetEntities().FindPerson(Actor);
		if (!Me || Origin == INDEX_NONE) { return; }
		const int32 Range = FMath::Max(0, (Skill.Range == INDEX_NONE ? GetAttackRange(World, Actor) : Skill.Range)
			+ World.Effects.GetRangeBonus(Actor, TEXT("SkillRange")));
		auto Valid = [&World, Actor, Me, Range, bEnemies, Origin](FPersonHandle H)
		{
			const FPerson* P = World.GetEntities().FindPerson(H);
			if (!P || !P->IsOnMap() || !P->IsStanding()) { return false; }
			if (Reach(World, Origin, P->TileIndex) > Range && !(bEnemies && IgniteReachable(World, Actor, H))) { return false; }   // 烙罪祭火坛：领域范围内无视距离
			if (H != Actor && World.Effects.HasStatus(H, TagUntargetable)) { return false; }   // 隐身术
			const bool bHostile = H != Actor && AreHostile(World, *Me, *P);
			return bHostile == bEnemies;
		};
		const int32 Want = FX.TargetsMin == FX.TargetsMax ? FX.TargetsMin : World.GetRandom(EXWRandom::Combat).RandRange(FX.TargetsMin, FX.TargetsMax);

		for (int32 T : Tiles)
		{
			// 预填市中心格：敌方术式打这座城的承受守军（距离按市中心算）
			const FCityHandle City = XWCityDefense::GetCityAtCenter(World, T);
			if (City.IsSet())
			{
				const FPersonHandle Defender = XWCityDefense::GetDefender(World, City);
				if (bEnemies && Defender.IsSet() && Out.Num() < Want && XWCityDefense::IsHostileTo(World, Actor, City)
					&& Reach(World, Origin, T) <= Range)
				{
					Out.AddUnique(Defender);
				}
				continue;
			}
			for (FPersonHandle H : World.GetOccupancy().GetPeopleAt(T))
			{
				if (Out.Num() < Want && Valid(H)) { Out.AddUnique(H); }
			}
		}
		if (Out.Num() > 0) { return; }

		// 兜底
		TArray<int32> Disk;
		World.GetGrid().GetSpiral(Origin, Range, Disk);
		TArray<FPersonHandle> Pool;
		for (int32 T : Disk) { for (FPersonHandle H : World.GetOccupancy().GetPeopleAt(T)) { if (Valid(H)) { Pool.AddUnique(H); } } }
		if (bEnemies)   // 烙罪祭火坛：被点着的敌人超出距离也算候选
		{
			for (const FEffectInstance& E : World.Effects.GetAll())
			{
				if (E.Tags.Contains(TagIgnite) && Valid(E.Owner)) { Pool.AddUnique(E.Owner); }
			}
		}
		const FHexGrid& Grid = World.GetGrid();
		const bool bGuard = !bEnemies && FX.Ops.ContainsByPredicate([](const FEffectOp& Op) { return Op.Verb == EEffectVerb::ApplyStatus && Op.Tag == TagGuard; });
		TMap<FPersonHandle, float> Care;   // 护卫：施术者对每个候选的在乎度（排序前算好）
		if (bGuard) { for (FPersonHandle H : Pool) { Care.Add(H, H == Actor ? -1.0f : XWBonds::GetCare(World, Actor, H)); } }
		Pool.Sort([&World, &Grid, &Care, Me, Actor, bEnemies, bHeal, bGuard, Origin](const FPersonHandle& A, const FPersonHandle& B)
		{
			const FPerson* PA = World.GetEntities().FindPerson(A);
			const FPerson* PB = World.GetEntities().FindPerson(B);
			if (!bEnemies && bHeal && PA->WoundedTroops != PB->WoundedTroops) { return PA->WoundedTroops > PB->WoundedTroops; }
			if (bGuard && Care[A] != Care[B]) { return Care[A] > Care[B]; }
			if (!bEnemies && !bHeal && ((A == Actor) != (B == Actor))) { return B == Actor; }   // 增益：别人优先，自己最后
			const int32 DA = Reach(World, Origin, PA->TileIndex), DB = Reach(World, Origin, PB->TileIndex);
			return DA != DB ? DA < DB : PA->TileIndex < PB->TileIndex;
		});
		for (int32 I = 0; I < Pool.Num() && Out.Num() < Want; ++I) { Out.Add(Pool[I]); }
	}

	/** 暴走的候选：距离内站着的人，敌我都算，不含自己（城里的不算） */
	void RampagePool(const FXWWorld& World, FPersonHandle Actor, int32 Origin, int32 Range, TArray<FPersonHandle>& Out)
	{
		Out.Reset();
		if (Origin == INDEX_NONE) { return; }
		TArray<int32> Disk;
		World.GetGrid().GetSpiral(Origin, Range, Disk);
		for (int32 T : Disk)
		{
			for (FPersonHandle H : World.GetOccupancy().GetPeopleAt(T))
			{
				const FPerson* P = World.GetEntities().FindPerson(H);
				if (H != Actor && P && P->IsOnMap() && P->IsStanding() && Reach(World, Origin, T) <= Range) { Out.AddUnique(H); }
			}
		}
	}

	/** 暴走随机挑一个（场景可用 `DebugOpRoll` 固定） */
	int32 RampagePick(FXWWorld& World, int32 Num)
	{
		if (Num <= 1) { return 0; }
		if (World.DebugOpRoll >= 0.0f) { return FMath::Clamp(FMath::FloorToInt(World.DebugOpRoll * Num), 0, Num - 1); }
		return World.GetRandom(EXWRandom::Combat).RandRange(0, Num - 1);
	}

	/** 这条术式的准备标记（乱击：掷中后挂上，下一次出手直接打出） */
	int32 FindPrepared(const FXWWorld& World, FPersonHandle Actor, FName SkillId)
	{
		for (const FEffectInstance& E : World.Effects.GetAll())
		{
			if (E.Owner == Actor && E.SourceSkill == SkillId && E.Tags.Contains(TagPrepare)) { return E.Id; }
		}
		return INDEX_NONE;
	}

	void LogFired(const FXWWorld& World, FPersonHandle Actor, const FNeutralSkillDef& Skill, const FRunReport& R)
	{
		const FPerson* P = World.GetEntities().FindPerson(Actor);
		UE_LOG(LogXWCore, Log, TEXT("[XW.CombatAction] %s casts %s: %s"), P ? *P->Name : TEXT("?"), *Skill.Name, *R.ToString());
	}
}

bool IgniteReachable(const FXWWorld& World, FPersonHandle Actor, FPersonHandle Target)
{
	const FEffectInstance* E = FindIgnite(World, Actor, Target);
	if (!E) { return false; }
	const FNeutralSkillDef* Domain = XWNeutralSkills::FindAny(E->SourceSkill);   // 点火的那个领域（一人几个领域）
	if (!Domain || !XWDomains::IsDeployed(World, E->Source, Domain->Id)) { return false; }
	return Distance(World, E->Source, Actor) <= Domain->Range && Distance(World, E->Source, Target) <= Domain->Range;
}

int32 GetAttackRange(const FXWWorld& World, FPersonHandle Person)
{
	return FMath::Max(1, XWEquip::GetWeaponRange(World, Person) + World.Effects.GetRangeBonus(Person, TEXT("AttackRange")));
}

float PreviewHit(FXWWorld& World, FPersonHandle A, FPersonHandle B, float Rate, bool bStrategy, EDamageFilter Source)
{
	const FCombatParams& P = World.CombatParams;
	TGuardValue<bool> Quiet(GPreviewing, true);
	return ComputeHit(World, A, B, Rate, bStrategy, (P.BaseDamageRollMin + P.BaseDamageRollMax) * 0.5f, Source);
}

namespace
{
	/** 被动常驻伤害修正的条件（装备词条）：状态看持有人自己，神性比例看这一下的对方 */
	bool PassiveCondHolds(const FXWWorld& World, FPersonHandle Owner, const FPerson& Other, const FOpCondition& C)
	{
		switch (C.Kind)
		{
		case EOpCondition::TargetHasStatus: return World.Effects.HasStatus(Owner, C.Tag) != C.bNegate;
		case EOpCondition::TroopsBelowRatio:
		{
			const float Ceiling = Other.GetDivinityCeiling();
			return (Ceiling > 0.0f && Other.GetHeldDivinity() / Ceiling < C.Value) != C.bNegate;
		}
		default: return true;   // 别的条件被动常驻修正不看
		}
	}
}

/** 造成 / 受到伤害之前（王旗不倒之城）：读四维之前派发，这一下就吃到；打人的收「造成之前」，挨打的收「受到之前」 */
static void DispatchBeforeDamage(FXWWorld& World, FPersonHandle A, FPersonHandle B, bool bStrategy, EDamageFilter Source)
{
	if (!GPreviewing && World.GetEntities().FindPerson(A) && World.GetEntities().FindPerson(B))
	{
		FEffectContext Before = MakeContext(World, A);
		Before.TriggerSource = A;
		Before.TriggerTarget = B;
		Before.bTriggerStrategy = bStrategy;
		Before.TriggerHitSource = Source;
		World.Effects.Dispatch(World, EBattleEvent::BeforeDealDamage, A, &Before);
		if (World.GetEntities().FindPerson(B)) { World.Effects.Dispatch(World, EBattleEvent::BeforeDamage, B, &Before); }
	}
}

/** 挨打的人脚下与城墙：神迹「防御 ±N」、改良的 `DamageTakenPct`、城防减伤与民兵首领 */
static float ApplyDefenderGround(FXWWorld& World, FPersonHandle A, FPersonHandle B, const FPerson& Defender, float Damage)
{
	// 神迹 · 在此防御：挨打的人站在带「防御 ±N」的神迹格上
	if (Defender.IsOnMap())
	{
		if (const FLandmarkDef* Landmark = XWLandmarks::FindAt(World.GetMap(), Defender.TileIndex))
		{
			const float Points = XWLandmarks::GetDefensePoints(*Landmark);
			if (Points != 0.0f) { Damage *= FMath::Max(0.0f, 1.0f - Points * World.LandmarkParams.DefensePercentPerPoint / 100.0f); }
		}
		// 改良 · 哨堡：挨打的人站在带 `DamageTakenPct` 的改良上（被破坏的不算），谁站上去都算
		if (const FImprovementDef* Imp = XWImprovements::Find(World.GetMap().GetTile(Defender.TileIndex).GetWorkingImprovement()))
		{
			if (Imp->DamageTakenPct != 0.0f) { Damage *= FMath::Max(0.0f, 1.0f + Imp->DamageTakenPct / 100.0f); }
		}
	}

	// 城防：挨打的人在城里 → 吃城防减伤（星给），减去攻方的攻城忽视（减到 0 为止）
	if (!Defender.IsOnMap())
	{
		const FCityHandle City = World.GetCities().GetCityOf(B);
		if (City.IsSet())
		{
			const float Reduction = FMath::Max(0.0f, XWCityDefense::GetWallReduction(World, City) - XWCityDefense::GetSiegeIgnore(World, A));
			Damage *= 1.0f - Reduction;
			if (XWCityDefense::IsMilitia(World, City, B)) { Damage *= 1.0f - XWCityDefense::GetMilitiaReduction(World, City); }   // 民兵首领：城里凡人越多越难打倒
		}
	}
	return Damage;
}

float ComputeHit(FXWWorld& World, FPersonHandle A, FPersonHandle B, float Rate, bool bStrategy, float FixedRoll,
	EDamageFilter Source, bool bIgnoreDefense, FName FromSkill)
{
	DispatchBeforeDamage(World, A, B, bStrategy, Source);
	const FPerson* PA = World.GetEntities().FindPerson(A);
	const FPerson* PB = World.GetEntities().FindPerson(B);
	if (!PA || !PB) { return 0.0f; }

	// 四维吃身上的修正（点数）：复制一份把修正加进装备加值那一栏，走同一个面板入口
	auto WithEffects = [&World](FPersonHandle H, const FPerson& P)
	{
		FPerson Copy = P;
		for (int32 I = 0; I < static_cast<int32>(EAttribute::Num); ++I)
		{
			float Flat = 0.0f, Percent = 0.0f;
			World.Effects.GetAttributeBonus(H, static_cast<EAttribute>(I), Flat, Percent);
			Copy.EquipBonus[I] += Flat;
		}
		return Copy;
	};
	const FCombatParams& Params = World.CombatParams;
	FPerson CA = WithEffects(A, *PA), CB = WithEffects(B, *PB);
	if (bStrategy)
	{
		// 策略伤害：攻方力量换成智力、守方耐力换成智力，其余不变。
		// 调装备加值那一栏，让「有效力量 / 有效耐力」正好等于有效智力——神话形态这些面板倍率照样乘
		auto Swap = [](FPerson& P, EAttribute To)
		{
			P.EquipBonus[static_cast<int32>(To)] += P.GetEffectiveAttribute(EAttribute::Intelligence) - P.GetEffectiveAttribute(To);
		};
		Swap(CA, EAttribute::Strength);
		Swap(CB, EAttribute::Endurance);
	}
	const FCombatStats Mine = XWCombat::GetStatsIn(World, A, CA);   // 兵力夹在乘过「神性上限」的上限里（来源是角色词条）
	FCombatStats Theirs = XWCombat::GetStatsIn(World, B, CB);
	if (bIgnoreDefense) { Theirs.Defense = 0.0f; }   // 这一下无视防御（断钢无念一闪）
	else   // 攻击无视对方一部分耐力（统帅号令）、策略无视对方一部分智力（装备词条）：读打人那一方身上的「无视属性」
	{
		const float Pen = bStrategy ? World.Effects.GetIgnoreAttributeRatio(A, EAttribute::Intelligence, EDamageFilter::Strategy)
			: World.Effects.GetIgnoreAttributeRatio(A, EAttribute::Endurance, EDamageFilter::Physical);
		if (Pen > 0.0f) { Theirs.Defense *= 1.0f - Pen; }
	}
	float Damage = XWCombatStats::ComputeAttackDamage(Mine, Theirs, Params, FixedRoll >= 0.0f ? FixedRoll : RollBaseDamage(World), Rate);

	const EDamageFilter Kind = bStrategy ? EDamageFilter::Strategy : EDamageFilter::Physical;
	Damage *= World.Effects.GetModifierMultiplier(A, EEffectCategory::DamageModifier, EEffectDirection::Dealt, Kind, Source, FromSkill)
		* XWSkillEffects::GetPassiveDamageMultiplier(PA->SkillSlots, FPerson::SkillSlotCount, /*bDealt*/ true, Kind, Source)
		* XWSkillEffects::GetPassiveDamageMultiplier(PA->Boons.GetData(), PA->Boons.Num(), /*bDealt*/ true, Kind, Source)   // 恩赐
		* XWSkillEffects::GetPassiveDamageMultiplier(PA->GearAffixes.GetData(), PA->GearAffixes.Num(), /*bDealt*/ true, Kind, Source,
			[&World, A, PB](const FOpCondition& C) { return PassiveCondHolds(World, A, *PB, C); })   // 装备词条
		* XWSkillEffects::GetPassiveDamageMultiplier(PA->MutationAffixes.GetData(), PA->MutationAffixes.Num(), /*bDealt*/ true, Kind, Source,
			[&World, A, PB](const FOpCondition& C) { return PassiveCondHolds(World, A, *PB, C); });   // 天使的异化
	Damage *= XWMorale::GetDamageFactor(World, A);   // 振奋：身边有人振奋，加伤几回合
	Damage *= XWAptitude::GetSchoolMatch(World, A, FromSkill);   // 配装：武器的流派和这条术式的流派对上 +10%
	if (World.Effects.HasStatus(A, TagFirstBattle))   // 第一场战斗：出发城骑士团驻所 + 熟手教官
	{
		Damage *= 1.0f + XWModifiers::Get(World, FModifierTarget::OfPerson(A), TEXT("FirstBattleDamagePct")).Percent / 100.0f;
	}
	if (!PA->IsMonster())   // 角色词条：打怪物 `MonsterDamagePct`；打守城的人（他在城里或站在城中心）`CityAttackDamagePct`
	{
		const TCHAR* Versus = PB->IsMonster() ? TEXT("MonsterDamagePct")
			: (World.GetCities().GetCityOf(B).IsSet() || XWCityDefense::IsCityCenter(World, PB->TileIndex)) ? TEXT("CityAttackDamagePct") : nullptr;
		if (Versus) { Damage *= FMath::Max(0.0f, 1.0f + XWModifiers::Get(World, FModifierTarget::OfPerson(A), Versus).Percent / 100.0f); }
	}
	Damage *= World.Effects.GetModifierMultiplier(B, EEffectCategory::DamageModifier, EEffectDirection::Taken, Kind, Source, FromSkill)
		* XWSkillEffects::GetPassiveDamageMultiplier(PB->SkillSlots, FPerson::SkillSlotCount, /*bDealt*/ false, Kind, Source)
		* XWSkillEffects::GetPassiveDamageMultiplier(PB->Boons.GetData(), PB->Boons.Num(), /*bDealt*/ false, Kind, Source)
		* XWSkillEffects::GetPassiveDamageMultiplier(PB->GearAffixes.GetData(), PB->GearAffixes.Num(), /*bDealt*/ false, Kind, Source,
			[&World, B, PA](const FOpCondition& C) { return PassiveCondHolds(World, B, *PA, C); })   // 装备词条
		* XWSkillEffects::GetPassiveDamageMultiplier(PB->MutationAffixes.GetData(), PB->MutationAffixes.Num(), /*bDealt*/ false, Kind, Source,
			[&World, B, PA](const FOpCondition& C) { return PassiveCondHolds(World, B, *PA, C); });   // 天使的异化

	Damage = ApplyDefenderGround(World, A, B, *PB, Damage);
	return FMath::Max(0.0f, Damage);
}

void MarkEngaged(FXWWorld& World, FPersonHandle Person)
{
	FPerson* P = World.GetEntities().FindPerson(Person);
	if (!P) { return; }
	const int32 Turn = World.GetCurrentTurn();
	const bool bWasEngaged = P->LastEngagedTurn != INDEX_NONE && Turn - P->LastEngagedTurn < FMath::Max(1, World.CombatParams.DisengageTurns);
	P->LastEngagedTurn = Turn;
	if (bWasEngaged) { return; }
	P->EngagedSinceTurn = Turn;   // 交战第 1 回合
	if (!P->IsMonster())
	{
		FWorldEvent Enter;
		Enter.Kind = EWorldEventKind::EnteredBattle;
		Enter.Person = Person;
		XWEvents::Note(World, MoveTemp(Enter));
		P = World.GetEntities().FindPerson(Person);
	}

	// 进入战斗：被动里写了回合的效果施加（先驱：先手 2 回合）；被动的触发器装上；恩赐、装备词条同样
	TArray<FName> Slots(P->SkillSlots, FPerson::SkillSlotCount);
	Slots.Append(P->Boons);
	Slots.Append(P->GearAffixes);   // 装备词条
	Slots.Append(P->MutationAffixes);   // 天使的异化
	for (FName Id : Slots)
	{
		TArray<FEffectOp> Ops;
		XWSkillEffects::GetBattleEntryOps(Id, Ops);
		if (Ops.Num() == 0) { continue; }

		bool bHasTrigger = false;   // 已经装着就不重复装
		for (const FEffectInstance& E : World.Effects.GetAll())
		{
			if (E.Owner == Person && E.SourceSkill == Id && E.Category == EEffectCategory::Trigger) { bHasTrigger = true; break; }
		}
		TArray<FEffectOp> Use;
		for (const FEffectOp& Op : Ops)
		{
			if (Op.Verb == EEffectVerb::AddTrigger || Op.ListenEvent != 0xFF)
			{
				if (bHasTrigger) { continue; }
				FEffectOp Kept = Op;
				Kept.Flags |= EOpFlags::PersistToEnd;   // 被动的触发器一直挂着
				Use.Add(MoveTemp(Kept));
			}
			else
			{
				Use.Add(Op);
			}
		}
		FEffectContext EntryCtx = MakeContext(World, Person);
		EntryCtx.SkillId = Id;
		EntryCtx.HealScale = XWAptitude::GetSchoolMatch(World, Person, Id);   // 配装：恢复也乘
		if (const FNeutralSkillDef* Def = XWNeutralSkills::FindAny(Id); Def && Def->Range != INDEX_NONE) { EntryCtx.SkillRange = Def->Range; }   // 被动给友方挂状态按术式距离
		XWEffectExec::Run(Use, EntryCtx);
	}
}

/** 规避：扣一次，这一下作废——不掉神性、不派发「伤害之后」，双方照样算交战。返回是否规避掉了 */
static bool TryEvade(FXWWorld& World, FPersonHandle A, FPersonHandle B, const FPerson& Victim, float Damage, bool bIgnoreEvade)
{
	if (Damage > 0.0f && !bIgnoreEvade && World.Effects.ConsumeEvade(World, B))   // 无视免伤的不吃规避（关西连锋第一下）
	{
		UE_LOG(LogXWCore, Log, TEXT("[XW.CombatAction] %s evaded a hit"), *Victim.Name);
		MarkEngaged(World, A);
		MarkEngaged(World, B);
		FWorldEvent Evade;   // 只为飘字记
		Evade.Kind = EWorldEventKind::Evaded;
		Evade.Person = B;
		Evade.Other = A;
		XWEvents::Note(World, MoveTemp(Evade));
		{   // 规避之后（词条「轻身」）
			FEffectContext Dodged = MakeContext(World, A);
			Dodged.TriggerSource = A;
			Dodged.TriggerTarget = B;
			World.Effects.Dispatch(World, EBattleEvent::Evaded, B, &Dodged);
		}
		return true;
	}
	return false;
}

/**
 * 伤害之后：对挨打的人派发，他身上监听「伤害之后」的触发器跑；「伤害来源」= 打他的人。
 * 再对打人的那一个派发「伤害已落下」；卸力被消耗了再对挨打的人派发「状态被消耗」
 */
static void DispatchAfterDamage(FXWWorld& World, FPersonHandle A, FPersonHandle B, float Damage, bool bStrategy, EDamageFilter Source, bool bBlocked)
{
	FEffectContext Ctx = MakeContext(World, A);
	Ctx.TriggerSource = A;
	Ctx.TriggerTarget = B;
	Ctx.TriggerDamage = Damage;
	Ctx.bTriggerStrategy = bStrategy;
	Ctx.TriggerHitSource = Source;
	if (const FPerson* V = World.GetEntities().FindPerson(B))   // 血线：这一下前后的神性比例
	{
		const float Ceiling = V->GetDivinityCeiling();
		if (Ceiling > 0.0f)
		{
			Ctx.TriggerHpRatioAfter = V->GetHeldDivinity() / Ceiling;
			Ctx.TriggerHpRatioBefore = FMath::Min(1.0f, (V->GetHeldDivinity() + Damage) / Ceiling);
		}
	}
	World.Effects.Dispatch(World, EBattleEvent::AfterDamage, B, &Ctx);
	// 伤害已落下（黄衣回音剧场）：对打人的那一个派发，他身上监听它的触发器跑
	if (World.GetEntities().FindPerson(A)) { World.Effects.Dispatch(World, EBattleEvent::DamageApplied, A, &Ctx); }
	if (bBlocked && World.GetEntities().FindPerson(B))
	{
		FEffectContext Used = Ctx;
		Used.TriggerSource = A;
		Used.TriggerTarget = B;
		World.Effects.Dispatch(World, EBattleEvent::StatusConsumed, B, &Used);
	}
}

bool ApplyHit(FXWWorld& World, FPersonHandle A, FPersonHandle B, float Damage, bool bStrategy, EDamageFilter Source, bool bIgnoreEvade, float* OutDealt)
{
	if (OutDealt) { *OutDealt = 0.0f; }
	FPerson* Victim = World.GetEntities().FindPerson(B);
	if (!Victim) { return false; }

	// 烙罪祭火坛：被点着的人，点他那一边的人这一回合主动术式或普攻打他的第一下不吃规避
	if (Damage > 0.0f && (Source == EDamageFilter::ActiveSkill || Source == EDamageFilter::BasicAttack) && UseIgniteFirstHit(World, A, B)) { bIgnoreEvade = true; }
	// 必中追猎：打人的一方身上有「下一次伤害无视闪避」，这一下不吃规避，标记用掉
	if (Damage > 0.0f && A != B && World.Effects.HasStatus(A, TagNextIgnoreDodge))
	{
		bIgnoreEvade = true;
		World.Effects.Remove([A](const FEffectInstance& E) { return E.Owner == A && E.Tags.Contains(TagNextIgnoreDodge); });
	}
	if (TryEvade(World, A, B, *Victim, Damage, bIgnoreEvade)) { return false; }
	// 卸力（不熄薪火堂）：身上有就消耗一层，这一下伤害按它的值减；消耗之后对他派发「状态被消耗」
	bool bBlocked = false;
	if (Damage > 0.0f)
	{
		for (const FEffectInstance& E : World.Effects.GetAll())
		{
			if (E.Owner == B && E.Tags.Contains(TagBlock)) { Damage *= FMath::Clamp(1.0f - E.Magnitude, 0.0f, 1.0f); bBlocked = true; break; }
		}
		if (bBlocked) { World.Effects.ConsumeStacks(B, TagBlock, 1); }
	}
	if (OutDealt) { *OutDealt = Damage; }
	const FPerson* Attacker = World.GetEntities().FindPerson(A);
	const bool bByYog = Attacker && Attacker->Civilization.IsSet() && World.IsPlayerControlled(Attacker->Civilization);   // 开国者的注视保护不算
	bool bDowned = ApplyDamage(*Victim, Damage, World.CombatParams, bByYog);
	if (bDowned && XWAdam::TryRescueHero(World, B)) { bDowned = false; }   // 主角要倒下：在囚的亚当把神性灌给他，救一次
	if (Damage > 0.0f)
	{
		// 最近发生的事：在城里挨打的是守军 = 城防挨打
		FWorldEvent Hit;
		Hit.City = Victim->IsOnMap() ? FCityHandle() : World.GetCities().GetCityOf(B);
		Hit.Kind = Hit.City.IsSet() ? EWorldEventKind::CityAttacked : EWorldEventKind::Attacked;
		Hit.Person = B;
		Hit.Other = A;
		Hit.Amount = Damage;
		XWEvents::Note(World, MoveTemp(Hit));
	}
	if (bDowned && !Victim->IsMonster())
	{
		FWorldEvent Down;
		Down.Kind = EWorldEventKind::Downed;
		Down.Person = B;
		Down.Other = A;
		XWEvents::Note(World, MoveTemp(Down));
	}
	if (bDowned)   // 怪物也倒下：满回合才死，可被处决、被献祭
	{
		Victim->DownedTurn = World.GetCurrentTurn();
	}
	MarkEngaged(World, A);
	MarkEngaged(World, B);
	World.PendingHits.Emplace(A, B);
	if (bDowned) { XWCityDefense::CaptureIfEmptied(World, A, B); }   // 打倒的是城的最后一个候选 → 当场占城

	// 带次数的修正扣一次、递减的减伤退一截
	if (Damage > 0.0f)
	{
		const EDamageFilter Kind = bStrategy ? EDamageFilter::Strategy : EDamageFilter::Physical;
		World.Effects.ConsumeCountedModifiers(A, EEffectDirection::Dealt, Kind, Source);
		World.Effects.ConsumeCountedModifiers(B, EEffectDirection::Taken, Kind, Source);
		World.Effects.DecayOnHit(B, Kind, Source);
	}

	if (Damage > 0.0f && World.GetEntities().FindPerson(B))
	{
		DispatchAfterDamage(World, A, B, Damage, bStrategy, Source, bBlocked);
	}
	return bDowned;
}

void FlushHits(FXWWorld& World)
{
	ResolveMonsterDeaths(World);   // 打空的怪物先死
	TArray<TPair<FPersonHandle, FPersonHandle>> Hits = MoveTemp(World.PendingHits);
	World.PendingHits.Reset();
	for (const TPair<FPersonHandle, FPersonHandle>& Hit : Hits)
	{
		if (!World.GetEntities().FindPerson(Hit.Key) || !World.GetEntities().FindPerson(Hit.Value)) { continue; }   // 死了的不进区域
		XWBattle::OnEngaged(World, Hit.Key, Hit.Value);
	}
	XWBattle::AdvanceAll(World);
}

/** 一次完整的普攻：援护 → 伤害 → 普攻完成 → 反击 → 追击（`Act` 和术式动作「普攻」共用） */
static void DoBasicAttack(FXWWorld& World, FPersonHandle ActorHandle, FPersonHandle Target, int32 Origin, FActReport& Report)
{
	if (!CanBeHit(World, Target) || !CanBeHit(World, ActorHandle)) { return; }
	FPersonHandle Victim = Target;
	// 护卫：被保护者挨普攻时，护卫者站着、离他 `Combat.GuardDistance` 以内（断崖距离）、和攻方敌对，就改打护卫者
	if (const FEffectInstance* Cover = FindOn(World, Target, TagGuard);
		Cover && Standing(World, Target) && Cover->Source != ActorHandle && Standing(World, Cover->Source) && Distance(World, Cover->Source, Target) <= World.CombatParams.GuardDistance
		&& AreHostile(World, *World.GetEntities().FindPerson(ActorHandle), *World.GetEntities().FindPerson(Cover->Source)))
	{
		Victim = Cover->Source;
		Report.CoveredBy = Victim;
	}

	const float Damage = ComputeHit(World, ActorHandle, Victim, 1.0f, /*bStrategy*/ false);
	float Dealt = 0.0f;
	const bool bDowned = ApplyHit(World, ActorHandle, Victim, Damage, false, EDamageFilter::BasicAttack, false, &Dealt);
	const FPerson* V = World.GetEntities().FindPerson(Victim);
	UE_LOG(LogXWCore, Log, TEXT("[XW.CombatAction] %s attacks %s (range %d): %s%s%s"), *World.GetEntities().FindPerson(ActorHandle)->Name, *V->Name,
		Distance(World, ActorHandle, Victim), Dealt > 0.0f || Damage <= 0.0f ? *FString::Printf(TEXT("%.1f damage"), Dealt) : TEXT("evaded"),
		Report.CoveredBy.IsSet() ? TEXT(" (blocked by cover)") : TEXT(""), bDowned ? TEXT(", downed") : TEXT(""));
	Report.Attack.Target = Victim;
	Report.Attack.Damage = Dealt;   // 战报记实际落下的（被规避 = 0）
	Report.Attack.bDowned = bDowned;

	// 普攻完成：派发触发器（横扫：打攻击目标周围的敌人）
	FEffectContext Ctx = MakeContext(World, ActorHandle);
	Ctx.AttackTarget = Victim;
	Ctx.TriggerSource = ActorHandle;
	Ctx.TriggerTarget = Victim;
	World.Effects.Dispatch(World, EBattleEvent::BasicAttackCompleted, ActorHandle, &Ctx);

	// 分兵（长枪林阵）：身上有「分兵」就对攻击目标相邻的敌人各打一下，伤害率 = 状态的数值
	if (const FEffectInstance* Splash = FindOn(World, ActorHandle, TagSplash); Splash && Splash->Magnitude > 0.0f && CanBeHit(World, ActorHandle))
	{
		FEffectOp Hit;
		Hit.Verb = EEffectVerb::Damage;
		Hit.Target = EOpTarget::Adjacent;
		Hit.Magnitude = Splash->Magnitude;
		FEffectContext SplashCtx = Ctx;
		SplashCtx.HitSource = EDamageFilter::BasicAttack;
		XWEffectExec::Run({ Hit }, SplashCtx);
	}

	// 反击：挨打的人身上有反击、还站着、自己射程够得着攻方
	if (const FEffectInstance* Counter = FindOn(World, Victim, TagCounter);
		Counter && CanBeHit(World, Victim) && CanBeHit(World, ActorHandle) && !IsRestricted(World, Victim, TEXT("NoCounter")))
	{
		// 城里的守军从市中心算射程
		const int32 VRange = GetAttackRange(World, Victim);
		const FPerson* VP = World.GetEntities().FindPerson(Victim);
		const FPerson* AP = World.GetEntities().FindPerson(ActorHandle);
		const int32 VTile = EffectiveTile(World, Victim);
		if (Reach(World, VTile, Origin) <= VRange)
		{
			const float Rate = Counter->Magnitude > 0.0f ? Counter->Magnitude : 1.0f;
			const float CounterHit = ComputeHit(World, Victim, ActorHandle, Rate, false, -1.0f, EDamageFilter::Counter);   // 反击单独一类
			const bool bCounterDowned = ApplyHit(World, Victim, ActorHandle, CounterHit, false, EDamageFilter::Counter, false, &Report.CounterDamage);   // 被规避记 0
			UE_LOG(LogXWCore, Log, TEXT("[XW.CombatAction] %s counters %s: %.1f damage%s"), *VP->Name, *AP->Name, Report.CounterDamage, bCounterDowned ? TEXT(", downed") : TEXT(""));
		}
	}

	// ④ 追击：普攻打中、攻击目标还站着
	TArray<FSlotSkill> Pursuits;
	if (const FPerson* Me = World.GetEntities().FindPerson(ActorHandle); Me && Me->IsStanding()) { GetSlotSkills(World, ActorHandle, *Me, ESkillKind::Pursuit, Pursuits); }
	for (const FSlotSkill& S : Pursuits)
	{
		if (!CanBeHit(World, Victim)) { continue; }
		{
			// 试图发动追击：掷之前对出手的人派发；「伤害来源」= 他本人
			FEffectContext TryCtx = MakeContext(World, ActorHandle);
			TryCtx.TriggerSource = ActorHandle;
			TryCtx.TriggerTarget = Victim;
			World.Effects.Dispatch(World, EBattleEvent::PursuitAttempted, ActorHandle, &TryCtx);
			if (!Standing(World, ActorHandle) || !CanBeHit(World, Victim)) { break; }
		}
		if (!Roll(World, GetFireChance(World, ActorHandle, *S.Skill, /*bConsume*/ true))) { continue; }
		FEffectContext PCtx = MakeContext(World, ActorHandle);
		PCtx.AttackTarget = Victim;
		PCtx.SkillId = S.Skill->Id;
		PCtx.HealScale = XWAptitude::GetSchoolMatch(World, ActorHandle, S.Skill->Id);
		PCtx.HitSource = EDamageFilter::PursuitSkill;
		PCtx.CastHits = MakeShared<TMap<FPersonHandle, int32>>();
		const FRunReport R = XWEffectExec::Run(ProjectedOps(S), PCtx);
		Report.Fired.Add(S.Skill->Id);
		LogFired(World, ActorHandle, *S.Skill, R);
		{
			// 追击术式发动后：对施法者派发
			FEffectContext FiredCtx = MakeContext(World, ActorHandle);
			FiredCtx.TriggerSource = ActorHandle;
			FiredCtx.TriggerTarget = Victim;
			World.Effects.Dispatch(World, EBattleEvent::PursuitFired, ActorHandle, &FiredCtx);
			if (!Standing(World, ActorHandle)) { break; }
		}
	}
}

/** 以某人为施法者当场发动一条术式，数值 × Scale（CastSkillAs 是 1，回响万门廊重放 0.5） */
static int32 CastSkillScaled(FXWWorld& World, FPersonHandle Caster, FName SkillId, FPersonHandle Forced, float Scale)
{
	const FNeutralSkillDef* Skill = XWNeutralSkills::FindAny(SkillId);
	const FSkillEffectDef* FX = Skill ? XWSkillEffects::Find(Skill->Id) : nullptr;
	if (!Skill || !FX || !Standing(World, Caster)) { return 0; }
	const int32 Origin = EffectiveTile(World, Caster);
	bool bNeedsTargets, bEnemies, bHeal;
	ClassifySkill(*FX, bNeedsTargets, bEnemies, bHeal);
	TArray<FPersonHandle> Chosen;
	if (Forced.IsSet()) { Chosen.Add(Forced); }
	else if (bNeedsTargets)
	{
		PickSkillTargets(World, Caster, Origin, *Skill, *FX, TArray<int32>(), bEnemies, bHeal, Chosen);
		if (Chosen.Num() == 0) { return 0; }
	}
	FEffectContext Ctx = MakeContext(World, Caster);
	Ctx.ChosenTargets = Chosen;
	Ctx.SkillId = Skill->Id;
	Ctx.HealScale = XWAptitude::GetSchoolMatch(World, Caster, Skill->Id);
	Ctx.SkillRange = FMath::Max(0, (Skill->Range == INDEX_NONE ? GetAttackRange(World, Caster) : Skill->Range) + World.Effects.GetRangeBonus(Caster, TEXT("SkillRange")));
	Ctx.HitSource = Skill->Kind == ESkillKind::Pursuit ? EDamageFilter::PursuitSkill : EDamageFilter::ActiveSkill;
	Ctx.CastHits = MakeShared<TMap<FPersonHandle, int32>>();
	Ctx.EffectScale = Scale;
	TArray<FEffectOp> Ops = FX->Ops;
	const FRunReport R = XWEffectExec::Run(Ops, Ctx);
	LogFired(World, Caster, *Skill, R);
	return R.Executed;
}

int32 CastSkillAs(FXWWorld& World, FPersonHandle Caster, FName SkillId, FPersonHandle Forced)
{
	return CastSkillScaled(World, Caster, SkillId, Forced, 1.0f);
}

int32 RecastScaled(FXWWorld& World, FPersonHandle Caster, FName SkillId, float Scale)
{
	const FPerson* P = World.GetEntities().FindPerson(Caster);
	UE_LOG(LogXWCore, Log, TEXT("[XW.CombatAction] %s recasts %s at %.0f%%"), P ? *P->Name : TEXT("?"), *SkillId.ToString(), Scale * 100.0f);
	return CastSkillScaled(World, Caster, SkillId, FPersonHandle(), Scale);
}

static void TickDot(FXWWorld& World, const FEffectInstance& E, bool bStrategy);

bool TickNow(FXWWorld& World, int32 EffectId)
{
	const FEffectInstance* Found = World.Effects.FindById(EffectId);
	bool bStrategy = false;
	if (!Found || Found->Tags.Num() == 0 || !XWStatusTable::IsDamageOverTime(Found->Tags[0], &bStrategy) || !Standing(World, Found->Owner)) { return false; }
	const FEffectInstance Copy = *Found;
	TickDot(World, Copy, bStrategy);
	return true;
}

/** 想发动主动术式（掷之前；乱梦迷魂宫）：对施法者派发；人还站着返回 true */
static bool DispatchActiveRolled(FXWWorld& World, FPersonHandle Actor)
{
	FEffectContext Ctx = MakeContext(World, Actor);
	Ctx.TriggerSource = Actor;
	Ctx.TriggerTarget = Actor;
	World.Effects.Dispatch(World, EBattleEvent::ActiveSkillRolled, Actor, &Ctx);
	const FPerson* P = World.GetEntities().FindPerson(Actor);
	return P && P->IsStanding();
}

void DispatchRoundBegin(FXWWorld& World)
{
	TArray<FPersonHandle> Owners;
	for (const FEffectInstance& E : World.Effects.GetAll())
	{
		if (E.Trigger == EBattleEvent::RoundBegin) { Owners.AddUnique(E.Owner); }
	}
	const int32 Turn = World.GetCurrentTurn();
	for (FPersonHandle H : Owners)
	{
		const FPerson* P = World.GetEntities().FindPerson(H);
		if (!P || !P->IsStanding() || P->LastEngagedTurn == INDEX_NONE || Turn - P->LastEngagedTurn >= FMath::Max(1, World.CombatParams.DisengageTurns)) { continue; }
		FEffectContext Ctx = MakeContext(World, H);
		Ctx.TriggerSource = H;
		Ctx.TriggerTarget = H;
		World.Effects.Dispatch(World, EBattleEvent::RoundBegin, H, &Ctx);
	}
}

void DispatchRoundEnd(FXWWorld& World)
{
	TArray<FPersonHandle> Owners;
	for (const FEffectInstance& E : World.Effects.GetAll())
	{
		if (E.Trigger == EBattleEvent::RoundEnd) { Owners.AddUnique(E.Owner); }
	}
	const int32 Turn = World.GetCurrentTurn();
	for (FPersonHandle H : Owners)
	{
		const FPerson* P = World.GetEntities().FindPerson(H);
		if (!P || !P->IsStanding() || P->LastEngagedTurn == INDEX_NONE || Turn - P->LastEngagedTurn >= FMath::Max(1, World.CombatParams.DisengageTurns)) { continue; }
		FEffectContext Ctx = MakeContext(World, H);
		Ctx.TriggerSource = H;
		Ctx.TriggerTarget = H;
		World.Effects.Dispatch(World, EBattleEvent::RoundEnd, H, &Ctx);
	}
}

float GetFireChance(FXWWorld& World, FPersonHandle Person, const FNeutralSkillDef& Skill, bool bConsume)
{
	const float Base = XWSkillEffects::GetChance(Skill);
	if (Base >= 1.0f) { return 1.0f; }
	bool bHasDamage = false;
	if (const FSkillEffectDef* FX = XWSkillEffects::Find(Skill.Id))
	{
		for (const FEffectOp& Op : FX->Ops) { if (Op.Verb == EEffectVerb::Damage || Op.Verb == EEffectVerb::BasicAttack || Op.Verb == EEffectVerb::PickRandom) { bHasDamage = true; } }
	}
	return FMath::Min(1.0f, Base + World.Effects.GetSkillChanceBonus(Person, Skill.Id, Skill.Kind, bHasDamage, bConsume));
}

float PerformBasicAttack(FXWWorld& World, FPersonHandle Attacker, FPersonHandle Target)
{
	FActReport Local;
	DoBasicAttack(World, Attacker, Target, EffectiveTile(World, Attacker), Local);
	return Local.Attack.Damage;
}

/** 出手前半段的检查：人在、城出手资格、在地图上、站着、轮到自己、还有攻击次数（`Act` / `CanAct` 共用） */
static EAttackResult CheckActorReady(const FXWWorld& World, FPersonHandle ActorHandle, const FActOrder& Order)
{
	const FPerson* Actor = World.GetEntities().FindPerson(ActorHandle);
	if (!Actor) { return EAttackResult::NoAttacker; }
	if (Order.AsCity.IsSet())
	{
		// 城出手：动手的必须是这座城的出手守军、城能出手（城防减伤大于 0、本回合没打过）
		if (XWCityDefense::GetShooter(World, Order.AsCity) != ActorHandle || !XWCityDefense::CanShoot(World, Order.AsCity)) { return EAttackResult::CityCannotShoot; }
	}
	else if (!Actor->IsOnMap()) { return EAttackResult::NotOnMap; }
	if (!Actor->IsStanding()) { return EAttackResult::Incapacitated; }
	if (!XWBattle::IsTurnOf(World, ActorHandle)) { return EAttackResult::NotYourTurn; }
	if (Actor->AttacksLeft <= 0) { return EAttackResult::NoAttacksLeft; }
	return EAttackResult::Ok;
}

/** 普攻那一格的检查：目标是谁、敌不敌对、射程、断崖（`Act` / `CanAct` 共用）。bAllowFriendly = 暴走可以打友军 */
static EAttackResult CheckBasicTarget(const FXWWorld& World, FPersonHandle ActorHandle, int32 Origin, int32 Range, int32 Tile,
	bool bAsCity, bool bAllowFriendly, FPersonHandle& OutTarget)
{
	OutTarget = FPersonHandle();
	if (!World.GetGrid().IsValidIndex(Tile)) { return EAttackResult::NoTarget; }
	const FCityHandle City = XWCityDefense::GetCityAtCenter(World, Tile);
	if (City.IsSet() && bAsCity) { return EAttackResult::NoTarget; }   // 城不打别的城
	if (City.IsSet())
	{
		// 打市中心 = 打这座城的守军
		if (!XWCityDefense::IsHostileTo(World, ActorHandle, City)) { return EAttackResult::NotHostile; }
		OutTarget = XWCityDefense::GetDefender(World, City);
		if (!OutTarget.IsSet()) { return EAttackResult::CityDefenseEmpty; }
	}
	else
	{
		for (FPersonHandle H : World.GetOccupancy().GetPeopleAt(Tile))
		{
			if (H != ActorHandle && Standing(World, H)) { OutTarget = H; break; }
		}
	}
	const FPerson* Actor = World.GetEntities().FindPerson(ActorHandle);
	const FPerson* T = World.GetEntities().FindPerson(OutTarget);
	if (!T) { return EAttackResult::NoTarget; }
	if (OutTarget != ActorHandle && World.Effects.HasStatus(OutTarget, TagUntargetable)) { return EAttackResult::NoTarget; }   // 隐身术
	if (!City.IsSet() && !AreHostile(World, *Actor, *T) && !bAllowFriendly) { return EAttackResult::NotHostile; }
	if (Reach(World, Origin, Tile) > Range && !IgniteReachable(World, ActorHandle, OutTarget))   // 格距够、隔着断崖够不着的单独报，给玩家看原因；烙罪祭火坛领域范围内无视距离
	{
		return World.GetGrid().GetDistance(Origin, Tile) <= Range ? EAttackResult::CliffBlocked : EAttackResult::OutOfRange;
	}
	return EAttackResult::Ok;
}

EAttackResult CanAct(const FXWWorld& World, FPersonHandle ActorHandle, const FActOrder& Order)
{
	const EAttackResult Ready = CheckActorReady(World, ActorHandle, Order);
	if (Ready != EAttackResult::Ok || Order.AttackTile == INDEX_NONE) { return Ready; }
	const FPerson* Actor = World.GetEntities().FindPerson(ActorHandle);
	bool bCanBasic = !IsRestricted(World, ActorHandle, TEXT("NoBasicAttack"));
	for (const FName& SlotSkill : Actor->SkillSlots)
	{
		if (const FSkillEffectDef* FX = XWSkillEffects::Find(SlotSkill); FX && FX->bNoBasicAttack) { bCanBasic = false; }
	}
	if (!bCanBasic || FindOn(World, ActorHandle, TagTaunt) || FindOn(World, ActorHandle, TagBerserk)) { return EAttackResult::Ok; }   // 不普攻 / 目标会被改：只查前半段
	FPersonHandle Target;
	return CheckBasicTarget(World, ActorHandle, EffectiveTile(World, ActorHandle), GetAttackRange(World, ActorHandle), Order.AttackTile, Order.AsCity.IsSet(), false, Target);
}

/** 先把普攻目标核对清楚（给了却打不了就整次作废，什么都不做）：挑衅优先，暴走随机挑；返回 Ok 才往下走 */
static EAttackResult ResolveBasicTarget(FXWWorld& World, FPersonHandle ActorHandle, const FActOrder& Order, int32 Origin, int32 Range,
	bool bCanBasic, bool bAsCity, bool bRampage, FPersonHandle& Target)
{
	bool bTaunted = false;
	if (Order.AttackTile != INDEX_NONE && bCanBasic)
	{
		int32 Tile = Order.AttackTile;
		// 挑衅：挑衅者还站着、在射程里，就只能打他（暴走时也是挑衅优先）
		if (const FEffectInstance* Taunt = FindOn(World, ActorHandle, TagTaunt);
			Taunt && Standing(World, Taunt->Source) && Distance(World, ActorHandle, Taunt->Source) <= Range)
		{
			Tile = World.GetEntities().FindPerson(Taunt->Source)->TileIndex;
			bTaunted = true;
		}
		else if (bRampage)
		{
			// 暴走：射程内随机一个人（敌我都可能，不含自己），他指定的作废
			TArray<FPersonHandle> Pool;
			RampagePool(World, ActorHandle, Origin, Range, Pool);
			if (Pool.Num() == 0) { return EAttackResult::NoTarget; }
			Tile = World.GetEntities().FindPerson(Pool[RampagePick(World, Pool.Num())])->TileIndex;
		}
		if (const EAttackResult Check = CheckBasicTarget(World, ActorHandle, Origin, Range, Tile, bAsCity, bRampage && !bTaunted, Target); Check != EAttackResult::Ok) { return Check; }   // 暴走可以打友军
	}
	return EAttackResult::Ok;
}

/** 一条主动术式：挑目标 → 准备好的直接打出、否则掷几率（要准备的挂准备标记）→ 发动、派发「主动术式发动后」。返回 true = 施法者倒了，后面的不再放 */
static bool RunActiveSkill(FXWWorld& World, FPersonHandle ActorHandle, const FPerson* Actor, const FSlotSkill& S, const FActOrder& Order,
	int32 Origin, int32 Range, FPersonHandle Target, bool bRampage, bool bCanActive, FActReport& Report, bool& bDidSomething)
{
	bool bNeedsTargets, bEnemies, bHeal;
	ClassifySkill(*S.FX, bNeedsTargets, bEnemies, bHeal);
	TArray<FPersonHandle> Chosen;
	const int32 SkillRange = FMath::Max(0, (S.Skill->Range == INDEX_NONE ? Range : S.Skill->Range) + World.Effects.GetRangeBonus(ActorHandle, TEXT("SkillRange")));
	if (bNeedsTargets && bEnemies && bRampage)
	{
		// 暴走：伤害 / 减益术式的目标从距离内所有人里随机挑（敌我都可能）
		TArray<FPersonHandle> Pool;
		RampagePool(World, ActorHandle, Origin, SkillRange, Pool);
		const int32 Want = S.FX->TargetsMin == S.FX->TargetsMax ? S.FX->TargetsMin : World.GetRandom(EXWRandom::Combat).RandRange(S.FX->TargetsMin, S.FX->TargetsMax);
		while (Pool.Num() > 0 && Chosen.Num() < Want) { const int32 K = RampagePick(World, Pool.Num()); Chosen.Add(Pool[K]); Pool.RemoveAt(K); }
		if (Chosen.Num() == 0) { return false; }
	}
	else if (bNeedsTargets)
	{
		PickSkillTargets(World, ActorHandle, Origin, *S.Skill, *S.FX, Order.SkillTiles, bEnemies, bHeal, Chosen);
		if (Chosen.Num() == 0) { return false; }   // 距离内没目标：不掷
	}
	bDidSomething = true;

	const int32 PreparedId = FindPrepared(World, ActorHandle, S.Skill->Id);
	bool bFire = PreparedId != INDEX_NONE;
	if (bFire)
	{
		World.Effects.Remove([PreparedId](const FEffectInstance& E) { return E.Id == PreparedId; });
	}
	else if (bCanActive && DispatchActiveRolled(World, ActorHandle) && Roll(World, GetFireChance(World, ActorHandle, *S.Skill, /*bConsume*/ true)))
	{
		const FEffectInstance* Skip = S.FX->Prepare > 0 ? FindOn(World, ActorHandle, TagSkipPrepare) : nullptr;
		if (S.FX->Prepare > 0 && !(Skip && Roll(World, Skip->Magnitude)))   // 跳过准备（凯歌战场）：掷中就当场放
		{
			FEffectInstance Mark;
			Mark.Owner = Mark.Source = ActorHandle;
			Mark.SourceSkill = S.Skill->Id;
			Mark.Tags.Add(TagPrepare);
			Mark.bBeneficial = true;
			Mark.RemainingRounds = S.FX->Prepare + 1;   // 挂上那回合 + 准备的回合
			World.Effects.Apply(MoveTemp(Mark));
			Report.Prepared.Add(S.Skill->Id);
			UE_LOG(LogXWCore, Log, TEXT("[XW.CombatAction] %s prepares %s"), *Actor->Name, *S.Skill->Name);
		}
		else
		{
			bFire = true;
		}
	}
	if (!bFire) { return false; }

	FEffectContext Ctx = MakeContext(World, ActorHandle);
	Ctx.ChosenTargets = Chosen;
	Ctx.AttackTarget = Target;
	Ctx.SkillId = S.Skill->Id;
	Ctx.HealScale = XWAptitude::GetSchoolMatch(World, ActorHandle, S.Skill->Id);
	Ctx.bAnySide = bRampage && bEnemies;
	Ctx.SkillRange = SkillRange;
	Ctx.CastHits = MakeShared<TMap<FPersonHandle, int32>>();   // 这次发动里谁被打中几次
	const FRunReport R = XWEffectExec::Run(ProjectedOps(S), Ctx);
	Report.Fired.Add(S.Skill->Id);
	LogFired(World, ActorHandle, *S.Skill, R);

	// 主动术式发动后：对施法者派发
	World.Effects.MarkSkillFired(ActorHandle, S.Skill->Id);   // 挑中的那条真的发动了（千门洞开处）
	FEffectContext FiredCtx = MakeContext(World, ActorHandle);
	FiredCtx.TriggerSource = ActorHandle;
	FiredCtx.TriggerTarget = ActorHandle;
	FiredCtx.TriggerSkill = S.Skill->Id;   // 发动的是哪条（回响万门廊重放）
	World.Effects.Dispatch(World, EBattleEvent::ActiveSkillFired, ActorHandle, &FiredCtx);
	return !Standing(World, ActorHandle);
}

EAttackResult Act(FXWWorld& World, FPersonHandle ActorHandle, const FActOrder& Order, FActReport* OutReport)
{
	FActReport Local;
	FActReport& Report = OutReport ? *OutReport : Local;
	Report = FActReport();
	World.MonsterDeathNotes.Reset();
	XWMissionary::Interrupt(World, ActorHandle, TEXT("Attacked"));   // 传教中出手就打断

	if (const EAttackResult Ready = CheckActorReady(World, ActorHandle, Order); Ready != EAttackResult::Ok) { return Ready; }
	XWDomains::Refresh(World);   // 领域的常驻效果按出手前的站位重算
	const FPerson* Actor = World.GetEntities().FindPerson(ActorHandle);
	const bool bAsCity = Order.AsCity.IsSet();
	World.Effects.ExpireAt(EExpireAnchor::SourceTurnBegin, ActorHandle);   // 「到施法者下次行动前」的效果到此为止
	{
		// 行动开始：他身上监听它的触发器跑（不动明王：每回合行动时挂减伤）
		FEffectContext TurnCtx = MakeContext(World, ActorHandle);
		TurnCtx.TriggerSource = ActorHandle;   // 「伤害来源」「被伤害者」都是他本人（锦驹惊敌：他行动时掷混乱）
		TurnCtx.TriggerTarget = ActorHandle;
		World.Effects.Dispatch(World, EBattleEvent::ActorTurnBegin, ActorHandle, &TurnCtx);
		Actor = World.GetEntities().FindPerson(ActorHandle);
		if (!Actor || !Actor->IsStanding()) { return EAttackResult::Incapacitated; }
	}

	const int32 Origin = EffectiveTile(World, ActorHandle);   // 城出手从市中心算
	bool bCanBasic = !IsRestricted(World, ActorHandle, TEXT("NoBasicAttack"));
	for (const FName& SlotSkill : Actor->SkillSlots)   // 装着「不能普攻」的术式（千刃红莲阵）
	{
		if (const FSkillEffectDef* FX = XWSkillEffects::Find(SlotSkill); FX && FX->bNoBasicAttack) { bCanBasic = false; }
	}
	const bool bCanActive = !IsRestricted(World, ActorHandle, TEXT("NoActive"));
	const int32 Range = GetAttackRange(World, ActorHandle);

	// --- ① 先把普攻目标核对清楚（给了却打不了就整次作废，什么都不做）---
	FPersonHandle Target;
	const bool bRampage = FindOn(World, ActorHandle, TagBerserk) != nullptr;   // 暴走
	if (const EAttackResult Basic = ResolveBasicTarget(World, ActorHandle, Order, Origin, Range, bCanBasic, bAsCity, bRampage, Target); Basic != EAttackResult::Ok) { return Basic; }

	// --- ② 主动术式 ---
	bool bDidSomething = Target.IsSet();
	TArray<FSlotSkill> Actives;
	GetSlotSkills(World, ActorHandle, *Actor, ESkillKind::Active, Actives);
	for (const FSlotSkill& S : Actives)
	{
		if (RunActiveSkill(World, ActorHandle, Actor, S, Order, Origin, Range, Target, bRampage, bCanActive, Report, bDidSomething)) { break; }
	}

	if (!bDidSomething) { return EAttackResult::NothingToDo; }
	const FCityHandle TargetCity = Target.IsSet() ? World.GetCities().GetCityOf(Target) : FCityHandle();

	// --- ③ 普攻（目标可能已被主动术式打倒）---
	if (Target.IsSet())
	{
		DoBasicAttack(World, ActorHandle, Target, Origin, Report);
		// 连击：身上有连击、目标还站着，对同一目标再普攻一次（第二下照样接追击）
		if (FindOn(World, ActorHandle, TagCombo) && CanBeHit(World, Target) && CanBeHit(World, ActorHandle))
		{
			DoBasicAttack(World, ActorHandle, Target, Origin, Report);
		}
	}

	World.Effects.SpendSkillBoosts(ActorHandle);   // 指定术式的加成这次行动用完（千门洞开处）

	// --- ⑤ 用掉这次出手 ---
	if (FPerson* Me = World.GetEntities().FindPerson(ActorHandle))
	{
		Me->AttacksLeft = FMath::Max(0, Me->AttacksLeft - 1);
		Me->MovementLeft = 0.0f;   // 出手后剩余移动力清零（文明6）
	}
	if (const FCity* Taken = World.GetCities().Find(TargetCity);
		Taken && Taken->CapturedTurn == World.GetCurrentTurn() && Taken->Civilization == World.GetEntities().FindPerson(ActorHandle)->Civilization)
	{
		Report.Captured = TargetCity;
	}
	if (bAsCity)
	{
		if (FCity* City = World.GetCities().Find(Order.AsCity)) { City->LastShotTurn = World.GetCurrentTurn(); }
		MarkEngaged(World, ActorHandle);   // 城出过手 = 城进入战斗
	}
	FlushHits(World);
	return EAttackResult::Ok;
}

void ExpireDisengaged(FXWWorld& World)
{
	// 维持到脱离交战的效果：挂在谁身上，谁脱离交战就移除（被动触发器也一起卸下，再进入交战重装）
	const int32 Turn = World.GetCurrentTurn();
	const int32 Window = FMath::Max(1, World.CombatParams.DisengageTurns);
	// 这一回合刚脱离交战的人（AI b5：离开交战）
	TArray<FPersonHandle> Left;
	World.GetEntities().ForEachPerson([Turn, Window, &Left](FPersonHandle H, const FPerson& P)
	{
		if (!P.IsMonster() && P.LastEngagedTurn != INDEX_NONE && Turn - P.LastEngagedTurn == Window) { Left.Add(H); }
	});
	for (FPersonHandle H : Left)
	{
		FWorldEvent E;
		E.Kind = EWorldEventKind::LeftBattle;
		E.Person = H;
		XWEvents::Note(World, MoveTemp(E));
	}
	// 第一场战斗打完：骑士团驻所给的标记去掉
	World.Effects.Remove([&Left](const FEffectInstance& E) { return Left.Contains(E.Owner) && E.Tags.Contains(TagFirstBattle); });
	World.Effects.Remove([&World, Turn, Window](const FEffectInstance& E)
	{
		// 只认真正写了「维持到脱离交战」的（没有回合数）；带回合数的（如准备标记，默认锚点也是 BattleEnd）不动
		if (E.ExpireAnchor != EExpireAnchor::BattleEnd || E.RemainingRounds != -1) { return false; }
		const FPerson* P = World.GetEntities().FindPerson(E.Owner);
		if (!P) { return true; }
		return P->LastEngagedTurn == INDEX_NONE || Turn - P->LastEngagedTurn >= Window;
	});
}

/** 持续伤害跳一次（回合末照常跳、劫火燎原野「当场跳一次」共用） */
static void TickDot(FXWWorld& World, const FEffectInstance& E, bool bStrategy)
{
	// 持续伤害（动摇按攻击，恐慌 / 燃烧 / 妖术按策略）：施加者按伤害率打一下（施加者不在了就不跳）；算受到伤害
	if (!World.GetEntities().FindPerson(E.Source)) { return; }
	if (E.Probability < 1.0f)   // 每跳几率（奇计迭火）
	{
		const float Roll = World.DebugOpRoll >= 0.0f ? World.DebugOpRoll : World.GetRandom(EXWRandom::Combat).GetFraction();
		if (Roll >= E.Probability) { return; }
	}
	const float Damage = ComputeHit(World, E.Source, E.Owner, E.Magnitude, bStrategy, -1.0f, EDamageFilter::DamageOverTime, false, E.SourceSkill);   // 带上挂它的术式（同源修正）
	ApplyHit(World, E.Source, E.Owner, Damage, bStrategy, EDamageFilter::DamageOverTime, E.Snapshot.Contains(TEXT("IgnoreEvasion")));
	UE_LOG(LogXWCore, Log, TEXT("[XW.CombatAction] %s %s, loses %.1f divinity"), *World.GetEntities().FindPerson(E.Owner)->Name, *E.Tags[0].ToString(), Damage);
	if (E.SubOps.Num() > 0)   // 每跳之后（天罚咒蚀：施加者捞回）
	{
		FEffectContext Ctx = MakeContext(World, E.Source);
		Ctx.SkillId = E.SourceSkill;
		Ctx.TriggerSource = E.Source;
		Ctx.TriggerTarget = E.Owner;
		Ctx.TriggerDamage = Damage;
		XWEffectExec::Run(E.SubOps, Ctx);
	}
}

void TickPeriodic(FXWWorld& World)
{
	// 先抄一份：跳的过程中可能有人倒下 / 死
	TArray<FEffectInstance> Ticking;
	for (const FEffectInstance& E : World.Effects.GetAll())
	{
		const bool bDot = E.Tags.Num() > 0 && XWStatusTable::IsDamageOverTime(E.Tags[0]);
		if (bDot || E.Tags.Contains(TagRegen)) { Ticking.Add(E); }
	}
	for (const FEffectInstance& E : Ticking)
	{
		if (!Standing(World, E.Owner)) { continue; }
		bool bStrategy = false;
		if (E.Tags.Num() > 0 && XWStatusTable::IsDamageOverTime(E.Tags[0], &bStrategy))
		{
			TickDot(World, E, bStrategy);
		}
		else
		{
			// 休整：按恢复率从伤兵池捞回（施加者不在了就按自己算）
			FEffectOp Heal;
			Heal.Verb = EEffectVerb::Heal;
			Heal.Target = EOpTarget::AllySingle;
			Heal.Magnitude = E.Magnitude;
			const FPersonHandle Caster = World.GetEntities().FindPerson(E.Source) ? E.Source : E.Owner;
			FEffectContext Ctx = MakeContext(World, Caster);
			Ctx.ChosenTargets.Add(E.Owner);
			XWEffectExec::Run({ Heal }, Ctx);
		}
	}
	ResolveMonsterDeaths(World);   // 持续伤害打空的怪物
	World.PendingHits.Reset();   // 结算时的持续伤害不进队列（下回合开头重新分区域）
}

} // namespace XWCombat

// 登记给效果：效果指令打人、问攻击距离、借术发动都走这里，效果不回头调战斗
namespace
{
	XWEffectHost::FCombatHost MakeEffectCombatHost()
	{
		XWEffectHost::FCombatHost Host;
		Host.GetAttackRange = &XWCombat::GetAttackRange;
		Host.ComputeHit = &XWCombat::ComputeHit;
		Host.PreviewHit = &XWCombat::PreviewHit;
		Host.ApplyHit = &XWCombat::ApplyHit;
		Host.PerformBasicAttack = &XWCombat::PerformBasicAttack;
		Host.CastSkillAs = &XWCombat::CastSkillAs;
		Host.RecastScaled = &XWCombat::RecastScaled;
		Host.TickNow = &XWCombat::TickNow;
		return Host;
	}

	FXWEffectCombatHostRegistrar GEffectCombatHost(MakeEffectCombatHost());
}
