// Copyright Epic Games, Inc. All Rights Reserved.

#include "World/Domains.h"

#include "Algo/StableSort.h"
#include "Entity/EntityRegistry.h"
#include "World/BattleEffects.h"
#include "World/BattleState.h"
#include "World/Combat.h"
#include "World/EffectExecutor.h"
#include "World/Relations.h"
#include "World/SignatureSkills.h"
#include "World/SkillEffects.h"
#include "World/Spatial.h"
#include "World/WorldEvents.h"
#include "World/XWWorld.h"

namespace XWDomains
{

namespace
{
	/** 领域挂出去的常驻效果都带这个标签（另带 `Domain.Op.<第几条>` 认是哪一条指令） */
	const FName TagAura(TEXT("Domain.Aura"));

	FName OpTag(int32 Index) { return FName(*FString::Printf(TEXT("Domain.Op.%d"), Index)); }

	/** 能维持几个交战回合：表里的 Duration 与 `Combat.DomainMaxRounds`（8）取小的；都没有 = 一直到收起（4e-2b2 用户定） */
	int32 MaxRounds(const FXWWorld& World, const FSignatureSkillDef& Domain)
	{
		const int32 Cap = World.CombatParams.DomainMaxRounds;
		if (Domain.Duration == INDEX_NONE) { return Cap > 0 ? Cap : INDEX_NONE; }
		return Cap > 0 ? FMath::Min(Domain.Duration, Cap) : Domain.Duration;
	}

	bool IsEngaged(const FXWWorld& World, const FPerson& P)
	{
		return P.LastEngagedTurn != INDEX_NONE
			&& World.GetCurrentTurn() - P.LastEngagedTurn < FMath::Max(1, World.CombatParams.DisengageTurns);
	}

	/**
	 * 常驻的那几条：效果表里写了 `DomainAura` 的（加属性、加减伤、改距离、要按站位挂的状态……；4e-2b1 起显式写），
	 * 以及挂在别人身上的触发器。其余（带回合数的状态、伤害、恢复、自己的触发器）展开时跑一次
	 */
	bool IsAuraOp(const FSkillEffectDef& FX, int32 Index)
	{
		if (FX.DomainAuraOps.Contains(Index)) { return true; }
		const FEffectOp& Op = FX.Ops[Index];
		return (Op.Verb == EEffectVerb::AddTrigger || Op.ListenEvent != 0xFF) && Op.Target != EOpTarget::Self;
	}

	/** 常驻指令上写的回合条件（第几回合起 / 前几回合）按展开的人的交战回合过不过（噩梦将临；4e-2b1） */
	bool RoundConditionsPass(const FEffectOp& Op, int32 Round)
	{
		for (const FOpCondition& C : Op.Cond)
		{
			if (C.Kind == EOpCondition::RoundAtLeast && Round < (int32)C.Value) { return false; }
			if (C.Kind == EOpCondition::RoundAtMost && Round > (int32)C.Value) { return false; }
		}
		return true;
	}

	FEffectContext MakeContext(FXWWorld& World, FPersonHandle Holder, const FSignatureSkillDef& Domain)
	{
		FEffectContext Ctx;
		Ctx.World = &World;
		Ctx.Effects = &World.Effects;
		Ctx.Params = &World.CombatParams;
		Ctx.Caster = Holder;
		Ctx.SkillId = Domain.Id;
		Ctx.SkillRange = Domain.Range;
		Ctx.Round = XWBattleState::GetEngagedRound(World, Holder);
		return Ctx;
	}

	/** 展开的人周围（表里的距离、断崖距离）站着的人；bEnemies 选敌对的，否则选同一边的（含他自己）。格号序 */
	void InRange(const FXWWorld& World, FPersonHandle Holder, int32 Range, bool bEnemies, TArray<FPersonHandle>& Out)
	{
		Out.Reset();
		const FPerson* Me = World.GetEntities().FindPerson(Holder);
		if (!Me || !Me->IsOnMap()) { return; }
		TArray<int32> Spiral;
		World.GetGrid().GetSpiral(Me->TileIndex, FMath::Max(0, Range), Spiral);
		Spiral.Sort();
		for (int32 T : Spiral)
		{
			const int32 D = XWSpatial::GetDistance(World, Me->TileIndex, T, ESpatialDistance::Cliff);
			if (D == INDEX_NONE || D > Range) { continue; }
			for (FPersonHandle H : World.GetOccupancy().GetPeopleAt(T))
			{
				const FPerson* P = World.GetEntities().FindPerson(H);
				if (!P || !P->IsStanding()) { continue; }
				const bool bHostile = H != Holder && XWRelations::AreHostile(World, *Me, *P);
				if (bHostile == bEnemies) { Out.Add(H); }
			}
		}
	}

	/** 这条常驻指令该挂在谁身上：走执行器挑人（领域：范围内全部；「属性最高的那一个」等照原文挑一个） */
	void AuraTargets(FXWWorld& World, FPersonHandle Holder, const FSignatureSkillDef& Domain, const FEffectOp& Op, TArray<FPersonHandle>& Out)
	{
		XWEffectExec::ResolveTargets(Op, MakeContext(World, Holder, Domain), Out);
	}

	void NoteDomain(FXWWorld& World, FPersonHandle Holder, FName DomainId, bool bDeployed)
	{
		FWorldEvent E;
		E.Kind = bDeployed ? EWorldEventKind::DomainDeployed : EWorldEventKind::DomainRetracted;
		E.Person = Holder;
		E.Id = DomainId;
		XWEvents::Note(World, MoveTemp(E));
	}

	/** 收起：挂出去的常驻效果、「叠到收起」的效果、自己的触发器去掉；带回合数的照常到期 */
	void Retract(FXWWorld& World, FPersonHandle Holder, FName DomainId)
	{
		World.Effects.Remove([Holder, DomainId](const FEffectInstance& E)
		{
			return E.Source == Holder && E.SourceSkill == DomainId
				&& (E.Tags.Contains(TagAura) || E.RemainingRounds == -1);
		});
		NoteDomain(World, Holder, DomainId, false);
	}

	/** 展开：一次性的指令对范围内跑一次、自己的触发器装上，再重算常驻效果 */
	void Deploy(FXWWorld& World, FPersonHandle Holder)
	{
		const FSignatureSkillDef* Domain = GetDomainOf(World, Holder);
		const FSkillEffectDef* FX = Domain ? XWSkillEffects::Find(Domain->Id) : nullptr;
		if (!Domain || !FX || !IsDeployed(World, Holder)) { return; }
		NoteDomain(World, Holder, Domain->Id, true);
		TArray<FEffectOp> Once;
		for (int32 I = 0; I < FX->Ops.Num(); ++I)
		{
			if (IsAuraOp(*FX, I)) { continue; }
			FEffectOp Use = FX->Ops[I];
			if (Use.Verb == EEffectVerb::AddTrigger || Use.ListenEvent != 0xFF) { Use.Flags |= EOpFlags::PersistToEnd; }   // 自己的触发器挂到收起
			Once.Add(MoveTemp(Use));
		}
		if (Once.Num() > 0) { XWEffectExec::Run(Once, MakeContext(World, Holder, *Domain)); }   // 挑人走执行器的领域规则：范围内全部
		Refresh(World);
	}

	/** 世界事件：进入交战展开，离开交战收起 */
	void OnEvent(FXWWorld& World, const FWorldEvent& Event)
	{
		if (Event.Kind == EWorldEventKind::EnteredBattle) { Deploy(World, Event.Person); }
		else if (Event.Kind == EWorldEventKind::LeftBattle)
		{
			// 到回合数已经收起过的不再收一次（交战回合按最后交手那一回合算）
			const FPerson* P = World.GetEntities().FindPerson(Event.Person);
			const FSignatureSkillDef* Domain = GetDomainOf(World, Event.Person);
			if (!P || !Domain) { return; }
			const int32 LastRound = P->LastEngagedTurn - P->EngagedSinceTurn + 1;
			const int32 Rounds = MaxRounds(World, *Domain);
			if (Rounds == INDEX_NONE || LastRound <= Rounds) { Retract(World, Event.Person, Domain->Id); }
		}
	}

	FXWEventListenerRegistrar GListen(&OnEvent, nullptr);
}

const FSignatureSkillDef* GetDomainOf(const FXWWorld& World, FPersonHandle Person)
{
	const FPerson* P = World.GetEntities().FindPerson(Person);
	if (!P) { return nullptr; }
	for (FName Id : P->SkillSlots)
	{
		const FSignatureSkillDef* Def = Id.IsNone() ? nullptr : XWSignatureSkills::Find(Id);
		if (Def && Def->Kind == ESkillKind::Domain) { return Def; }
	}
	return nullptr;
}

int32 GetMaxRounds(const FXWWorld& World, const FSignatureSkillDef& Domain)
{
	return MaxRounds(World, Domain);
}

bool IsDeployed(const FXWWorld& World, FPersonHandle Person)
{
	const FPerson* P = World.GetEntities().FindPerson(Person);
	const FSignatureSkillDef* Domain = GetDomainOf(World, Person);
	if (!P || !Domain || !P->IsOnMap() || !P->IsStanding() || !IsEngaged(World, *P)) { return false; }
	const int32 Rounds = MaxRounds(World, *Domain);
	return Rounds == INDEX_NONE || XWBattleState::GetEngagedRound(World, Person) <= Rounds;
}

void BeginRound(FXWWorld& World)
{
	// 到回合数的收起（交战回合刚过了它的那一回合；表里的 Duration 与最多 8 回合取小的）
	TArray<TPair<FPersonHandle, FName>> Expired;
	World.GetEntities().ForEachPerson([&World, &Expired](FPersonHandle H, const FPerson& P)
	{
		const FSignatureSkillDef* Domain = GetDomainOf(World, H);
		const int32 Rounds = Domain ? MaxRounds(World, *Domain) : INDEX_NONE;
		if (Rounds != INDEX_NONE && IsEngaged(World, P) && XWBattleState::GetEngagedRound(World, H) == Rounds + 1)
		{
			Expired.Emplace(H, Domain->Id);
		}
	});
	for (const TPair<FPersonHandle, FName>& E : Expired) { Retract(World, E.Key, E.Value); }
	// 数值随回合变的常驻效果（大潮压境：每回合少 1/8；4e-2b1）：去掉，下面按这一回合重挂
	World.Effects.Remove([](const FEffectInstance& E)
	{
		if (!E.Tags.Contains(TagAura)) { return false; }
		const FSkillEffectDef* FX = XWSkillEffects::Find(E.SourceSkill);
		if (!FX) { return false; }
		for (int32 I = 0; I < FX->Ops.Num(); ++I)
		{
			if (FX->Ops[I].Growth == EValueGrowth::PerRound && E.Tags.Contains(OpTag(I))) { return true; }
		}
		return false;
	});
	Refresh(World);
}

void Refresh(FXWWorld& World)
{
	// 槽里已经没有这个领域了（主教改信掉回司祭、卸下神赐，第 4 步 4e-3）：它挂出去的常驻效果、叠到收起的效果、自己的触发器一并收起
	TArray<TPair<FPersonHandle, FName>> Orphans;
	for (const FEffectInstance& E : World.Effects.GetAll())
	{
		if (!E.Tags.Contains(TagAura) && E.RemainingRounds != -1) { continue; }
		const FSignatureSkillDef* Def = XWSignatureSkills::Find(E.SourceSkill);
		if (!Def || Def->Kind != ESkillKind::Domain || !Def->IsReservedForPathway()) { continue; }
		if (GetDomainOf(World, E.Source) != Def) { Orphans.AddUnique(TPair<FPersonHandle, FName>(E.Source, E.SourceSkill)); }
	}
	for (const TPair<FPersonHandle, FName>& O : Orphans) { Retract(World, O.Key, O.Value); }

	// 该有的：每个展开着的领域 × 每条常驻指令 × 范围内对得上边的人
	struct FWant { FPersonHandle Holder; const FSignatureSkillDef* Domain; int32 Op; FPersonHandle Target; };
	TArray<FWant> Wants;
	World.GetEntities().ForEachPerson([&World, &Wants](FPersonHandle H, const FPerson&)
	{
		if (!IsDeployed(World, H)) { return; }
		const FSignatureSkillDef* Domain = GetDomainOf(World, H);
		const FSkillEffectDef* FX = XWSkillEffects::Find(Domain->Id);
		if (!FX) { return; }
		TArray<FPersonHandle> Targets;
		const int32 Round = XWBattleState::GetEngagedRound(World, H);
		for (int32 I = 0; I < FX->Ops.Num(); ++I)
		{
			if (!IsAuraOp(*FX, I) || !RoundConditionsPass(FX->Ops[I], Round)) { continue; }
			AuraTargets(World, H, *Domain, FX->Ops[I], Targets);
			for (FPersonHandle T : Targets) { Wants.Add({ H, Domain, I, T }); }
		}
	});

	// 不该有的去掉（领域收起了、人走出范围了）
	World.Effects.Remove([&Wants](const FEffectInstance& E)
	{
		if (!E.Tags.Contains(TagAura)) { return false; }
		return !Wants.ContainsByPredicate([&E](const FWant& W)
		{
			return W.Holder == E.Source && W.Domain->Id == E.SourceSkill && W.Target == E.Owner && E.Tags.Contains(OpTag(W.Op));
		});
	});

	// 缺的补上（已经挂着的不动，叠的层数留着）
	for (const FWant& W : Wants)
	{
		const FName Tag = OpTag(W.Op);
		const bool bHave = World.Effects.GetAll().ContainsByPredicate([&W, Tag](const FEffectInstance& E)
		{
			return E.Source == W.Holder && E.SourceSkill == W.Domain->Id && E.Owner == W.Target && E.Tags.Contains(TagAura) && E.Tags.Contains(Tag);
		});
		if (bHave) { continue; }
		const FSkillEffectDef* FX = XWSkillEffects::Find(W.Domain->Id);
		FEffectOp Op = FX->Ops[W.Op];
		Op.Flags |= EOpFlags::PersistToEnd;
		TSet<int32> Before;
		for (const FEffectInstance& E : World.Effects.GetAll()) { Before.Add(E.Id); }
		FEffectContext Ctx = MakeContext(World, W.Holder, *W.Domain);
		Ctx.ChosenTargets = { W.Target };
		XWEffectExec::Run({ Op }, Ctx);
		TArray<int32> Added;
		for (const FEffectInstance& E : World.Effects.GetAll())
		{
			if (!Before.Contains(E.Id) && E.Owner == W.Target && E.Source == W.Holder) { Added.Add(E.Id); }
		}
		if (Added.Num() == 0)   // 叠进了已有的那一份（同一来源、同一组）：认它
		{
			for (const FEffectInstance& E : World.Effects.GetAll())
			{
				if (E.Owner == W.Target && E.Source == W.Holder && E.SourceSkill == W.Domain->Id && !E.Tags.Contains(TagAura)) { Added.Add(E.Id); }
			}
		}
		for (int32 Id : Added)
		{
			if (FEffectInstance* E = World.Effects.FindMutable(Id)) { E->Tags.AddUnique(TagAura); E->Tags.AddUnique(Tag); }
		}
	}
}

} // namespace XWDomains
