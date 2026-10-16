// Copyright Epic Games, Inc. All Rights Reserved.

#include "World/SkillEffects.h"

#include "Core/XWData.h"
#include "Dom/JsonObject.h"
#include "Entity/AttributeTypes.h"
#include "Entity/StatusTable.h"
#include "World/BattleEffects.h"
#include "World/NeutralSkillPool.h"
#include "World/SignatureSkills.h"
#include "World/SkillSlots.h"
#include "Core/XWParams.h"

namespace XWSkillEffects
{

namespace
{
	const TCHAR* File = TEXT("SkillEffects.json");

	TArray<FSkillEffectDef>& Storage() { static TArray<FSkillEffectDef> Table; return Table; }
	bool& Loaded() { static bool b = false; return b; }

	/** 被动术式的常驻指令（按术式 Id）。两张表任一重读都要作废 —— 在跨表检查里清 */
	struct FPassiveCache
	{
		float Attr[(int32)EAttribute::Num] = {};
		TArray<FEffectOp> DamageOps;   // 修改造成 / 受到的伤害，常驻
		TArray<FEffectOp> EntryOps;    // 写了回合的：进入战斗时施加
	};
	TMap<FName, FPassiveCache>& PassiveCache() { static TMap<FName, FPassiveCache> M; return M; }
	bool& PassiveCacheBuilt() { static bool b = false; return b; }

	void BuildPassiveCache()
	{
		TMap<FName, FPassiveCache>& Cache = PassiveCache();
		Cache.Reset();
		for (const FSkillEffectDef& D : Storage())
		{
			const FNeutralSkillDef* Skill = XWNeutralSkills::FindAny(D.Id);   // 神赐术式的被动也收（ER-6-11g c3b）
			if (!Skill || Skill->Kind != ESkillKind::Passive || !D.Pending.IsEmpty()) { continue; }
			FPassiveCache& C = Cache.Add(D.Id);
			for (const FEffectOp& Op : D.Ops)
			{
				// 写了回合的、施加状态、触发器（含带监听的）：进入战斗时装上
				const bool bTimed = Op.Count > 1 || Op.Verb == EEffectVerb::ApplyStatus
					|| Op.Verb == EEffectVerb::AddTrigger || Op.ListenEvent != 0xFF
					|| (Op.Flags & EOpFlags::PersistToEnd) != 0;   // 维持到脱离交战的（千疮铁骨的减伤；c3c）
				if (bTimed) { C.EntryOps.Add(Op); continue; }
				if (Op.Verb == EEffectVerb::ModifyAttribute && Op.Target == EOpTarget::Self)
				{
					EAttribute A;
					if (XWData::FindEnumByName(Op.Tag.ToString(), &GetAttributeId, A)) { C.Attr[(int32)A] += Op.Magnitude; }
				}
				else if (Op.Verb == EEffectVerb::ModifyDamageDealt || Op.Verb == EEffectVerb::ModifyDamageTaken)
				{
					C.DamageOps.Add(Op);
				}
			}
		}
		PassiveCacheBuilt() = true;
	}

	const FPassiveCache* FindPassive(FName Id)
	{
		if (Id.IsNone()) { return nullptr; }
		if (!PassiveCacheBuilt()) { GetAll(); BuildPassiveCache(); }
		return PassiveCache().Find(Id);
	}

	/**
	 * 一条指令。键全是中文：
	 *   动作 · 目标 · 数值 · 回合 · 状态 · 属性 · 距离 · 伤害类型 · 策略 · 缩放 · 对抗 · 监听 · 触发后
	 * 认不出的键直接报错（挡手滑写错的键名）。
	 */
	bool ParseOp(const FJsonObject& O, const FString& Where, FEffectOp& Op, TArray<FString>& OutErrors, bool bAllowTrigger)
	{
		static const TSet<FString> Known = { TEXT("Verb"), TEXT("Target"), TEXT("Value"), TEXT("Turns"), TEXT("Status"), TEXT("Attribute"), TEXT("Range"),
			TEXT("DamageType"), TEXT("Strategy"), TEXT("Scaling"), TEXT("Contested"), TEXT("Listen"), TEXT("Then"),
			TEXT("Chance"), TEXT("If"), TEXT("OnSuccess"), TEXT("OnTick"), TEXT("TickChance"),
			TEXT("Uses"), TEXT("UntilCasterNextTurn"), TEXT("IgnoreDefense"), TEXT("DecayPerHit"),
			TEXT("Stacks"), TEXT("StackCap"), TEXT("AddStacks"), TEXT("UntilDisengaged"), TEXT("HpLine"),
			TEXT("Percent"), TEXT("CountMisses"), TEXT("IgnoreEvasion"), TEXT("OnPicked"),
			TEXT("PickRange"), TEXT("SameSkillOnly"), TEXT("DamageSkillsOnly"),
			TEXT("TwoBranches"), TEXT("Unlimited"), TEXT("HitChance"), TEXT("MinAttackRange"), TEXT("Skill"),
			TEXT("PickLowest"), TEXT("ActorIsVictim"), TEXT("ByHigherStrInt"), TEXT("RandomEnemy"), TEXT("HitCount") };
		const int32 Before = OutErrors.Num();
		for (const TPair<FString, TSharedPtr<FJsonValue>>& F : O.Values)
		{
			if (!Known.Contains(F.Key)) { OutErrors.Add(FString::Printf(TEXT("%s unknown key \"%s\""), *Where, *F.Key)); }
		}

		FString Text;
		if (!O.TryGetStringField(TEXT("Verb"), Text) || !XWData::FindEnumByName(Text, &GetEffectVerbId, Op.Verb))
		{
			OutErrors.Add(FString::Printf(TEXT("%s unknown Verb \"%s\" (an EEffectVerb Id, e.g. Damage)"), *Where, *Text));
		}
		if (O.TryGetStringField(TEXT("Target"), Text) && !XWData::FindEnumByName(Text, &GetOpTargetId, Op.Target))
		{
			OutErrors.Add(FString::Printf(TEXT("%s unknown Target \"%s\" (e.g. EnemySingle, AllyGroup, Self, AttackTarget, Adjacent)"), *Where, *Text));
		}
		double Number = 0.0;
		if (O.TryGetNumberField(TEXT("Value"), Number)) { Op.Magnitude = (float)Number; }
		const TArray<TSharedPtr<FJsonValue>>* RateRange = nullptr;
		if (O.TryGetArrayField(TEXT("Value"), RateRange) && RateRange->Num() == 2)   // 区间：每次均匀掷（c5b）
		{
			Op.Magnitude = (float)(*RateRange)[0]->AsNumber();
			Op.MagnitudeMax = (float)(*RateRange)[1]->AsNumber();
		}
		if (O.TryGetNumberField(TEXT("Turns"), Number)) { Op.Count = (int32)Number; }

		// Tag：状态名 / 属性名 / 距离种类，三选一
		int32 Tags = 0;
		if (O.TryGetStringField(TEXT("Status"), Text)) { Op.Tag = FName(*Text); ++Tags; }
		if (O.TryGetStringField(TEXT("Attribute"), Text))
		{
			EAttribute A;
			if (!XWData::FindEnumByName(Text, &GetAttributeId, A) && Text != TEXT("AllAttributes")) { OutErrors.Add(FString::Printf(TEXT("%s unknown attribute \"%s\" (Strength / Endurance / Intelligence / Agility / AllAttributes)"), *Where, *Text)); }
			Op.Tag = FName(*Text);   // 状态名就是属性 Id（日语版 T-1d）
			++Tags;
		}
		if (O.TryGetStringField(TEXT("Range"), Text))
		{
			if (Text == TEXT("AttackRange") || Text == TEXT("SkillRange")) { Op.Tag = FName(*Text); }
			else { OutErrors.Add(FString::Printf(TEXT("%s range \"%s\" must be AttackRange or SkillRange"), *Where, *Text)); }
			++Tags;
		}
		if (Tags > 1) { OutErrors.Add(Where + TEXT(" only one of Status / Attribute / Range")); }

		if (O.TryGetStringField(TEXT("DamageType"), Text) && !XWData::FindEnumByName(Text, &GetDamageFilterId, Op.Filter))
		{
			OutErrors.Add(FString::Printf(TEXT("%s unknown DamageType \"%s\" (All / BasicAttack / ActiveSkill / PursuitSkill / Physical / Strategy / DamageOverTime)"), *Where, *Text));
		}
		bool bFlag = false;
		if (O.TryGetBoolField(TEXT("Strategy"), bFlag) && bFlag) { Op.Flags |= EOpFlags::IsStrategy; }
		if (O.TryGetStringField(TEXT("Scaling"), Text) && !XWData::FindEnumByName(Text, &GetScalingAttributeId, Op.Scaling))
		{
			OutErrors.Add(FString::Printf(TEXT("%s unknown Scaling \"%s\" (Strength / Endurance / Intelligence / Agility)"), *Where, *Text));
		}
		O.TryGetBoolField(TEXT("Contested"), Op.bContested);
		if (Op.bContested && Op.Scaling == EScalingAttribute::None) { OutErrors.Add(Where + TEXT(" Contested without Scaling")); }

		if (O.TryGetStringField(TEXT("Listen"), Text))
		{
			EBattleEvent Event;
			if (!XWData::FindEnumByName(Text, &GetBattleEventId, Event)) { OutErrors.Add(FString::Printf(TEXT("%s unknown Listen \"%s\" (e.g. BasicAttackCompleted, AfterDamage)"), *Where, *Text)); }
			else { Op.ListenEvent = (uint8)Event; }
		}
		// ER-6-11g c2：几率 / 条件（占指令的两个条件位）、每跳几率
		auto FreeCond = [&Op]() -> FOpCondition* { return !Op.Cond[0].IsSet() ? &Op.Cond[0] : !Op.Cond[1].IsSet() ? &Op.Cond[1] : nullptr; };
		if (O.TryGetNumberField(TEXT("Chance"), Number))
		{
			FOpCondition* C = FreeCond();
			if (!C) { OutErrors.Add(Where + TEXT(" condition slots full (at most two)")); }
			else { C->Kind = EOpCondition::Chance; C->Value = (float)Number; }
		}
		const TSharedPtr<FJsonObject>* CondObj = nullptr;
		if (O.TryGetObjectField(TEXT("If"), CondObj))
		{
			// {"状态":"燃烧","本术式":true,"取反":true}：目标身上有（没有）这个状态；{"伤害":"普攻"}：触发它的那一下是这类伤害（ER-6-11g c3a）
			static const TSet<FString> CondKeys = { TEXT("Status"), TEXT("SameSkill"), TEXT("Not"), TEXT("Damage"), TEXT("NotYetTriggered"), TEXT("RepeatIs"), TEXT("TargetSide"),
				TEXT("FromBattleRound"), TEXT("FirstBattleRounds"), TEXT("TargetDivinityBelow"), TEXT("TargetDivinityAtLeast"), TEXT("EveryNth"), TEXT("SourceWithin"),
				TEXT("HitThisCastAtLeast"), TEXT("Branch"), TEXT("AttackRangeAbove"), TEXT("ChosenIntLower"), TEXT("ChosenHasStatus") };
			for (const TPair<FString, TSharedPtr<FJsonValue>>& F : (*CondObj)->Values)
			{
				if (!CondKeys.Contains(F.Key)) { OutErrors.Add(FString::Printf(TEXT("%s unknown key in If: \"%s\""), *Where, *F.Key)); }
			}
			FOpCondition* C = FreeCond();
			FString StatusName, HitName;
			EDamageFilter HitKind;
			bool bNotYet = false;
			double Nth = 0.0;
			FString Side;
			if (!C) { OutErrors.Add(Where + TEXT(" condition slots full (at most two)")); }
			else if ((*CondObj)->TryGetNumberField(TEXT("FromBattleRound"), Nth)) { C->Kind = EOpCondition::RoundAtLeast; C->Value = (float)Nth; }   // c5b
			else if ((*CondObj)->TryGetNumberField(TEXT("EveryNth"), Nth)) { C->Kind = EOpCondition::EveryNth; C->Value = (float)Nth; }   // c5c
			else if ((*CondObj)->TryGetNumberField(TEXT("HitThisCastAtLeast"), Nth)) { C->Kind = EOpCondition::HitThisCastAtLeast; C->Value = (float)Nth; }   // c6
			else if ((*CondObj)->TryGetNumberField(TEXT("Branch"), Nth)) { C->Kind = EOpCondition::BranchIs; C->Value = (float)Nth; }
			else if ((*CondObj)->TryGetNumberField(TEXT("AttackRangeAbove"), Nth)) { C->Kind = EOpCondition::AttackRangeAbove; C->Value = (float)Nth; (*CondObj)->TryGetBoolField(TEXT("Not"), C->bNegate); }
			else if ((*CondObj)->TryGetBoolField(TEXT("ChosenIntLower"), bNotYet) && bNotYet) { C->Kind = EOpCondition::ChosenIntLower; }
			else if ((*CondObj)->TryGetStringField(TEXT("ChosenHasStatus"), Side)) { C->Kind = EOpCondition::ChosenHasStatus; C->Tag = FName(*Side); }
			else if ((*CondObj)->TryGetNumberField(TEXT("SourceWithin"), Nth)) { C->Kind = EOpCondition::SourceWithin; C->Value = (float)Nth; }
			else if ((*CondObj)->TryGetNumberField(TEXT("FirstBattleRounds"), Nth)) { C->Kind = EOpCondition::RoundAtMost; C->Value = (float)Nth; }
			else if ((*CondObj)->TryGetNumberField(TEXT("TargetDivinityBelow"), Nth)) { C->Kind = EOpCondition::TroopsBelowRatio; C->Value = (float)Nth; }
			else if ((*CondObj)->TryGetNumberField(TEXT("TargetDivinityAtLeast"), Nth)) { C->Kind = EOpCondition::TroopsBelowRatio; C->Value = (float)Nth; C->bNegate = true; }
			else if ((*CondObj)->TryGetNumberField(TEXT("RepeatIs"), Nth))
			{
				C->Kind = EOpCondition::RepeatIs;   // 随机挑人的第几下（c5a）
				C->Value = (float)Nth;
			}
			else if ((*CondObj)->TryGetStringField(TEXT("TargetSide"), Side))
			{
				if (Side != TEXT("Enemy") && Side != TEXT("Ally")) { OutErrors.Add(FString::Printf(TEXT("%s condition target side must be Enemy or Ally, got \"%s\""), *Where, *Side)); }
				C->Kind = EOpCondition::TargetIsEnemy;   // 目标是敌人 / 友方（c5a）
				C->bNegate = Side == TEXT("Ally");
			}
			else if ((*CondObj)->TryGetBoolField(TEXT("NotYetTriggered"), bNotYet))
			{
				// 这个触发器还没触发过（true）/ 已经触发过（false）（千疮铁骨的第一次受伤；ER-6-11g c3c）
				C->Kind = EOpCondition::CumulativeCount;
				C->Value = 1.0f;
				C->bNegate = bNotYet;
			}
			else if ((*CondObj)->TryGetStringField(TEXT("Damage"), HitName))
			{
				if (!XWData::FindEnumByName(HitName, &GetDamageFilterId, HitKind)) { OutErrors.Add(FString::Printf(TEXT("%s unknown Damage in If: \"%s\""), *Where, *HitName)); }
				C->Kind = EOpCondition::TriggerDamageIs;
				C->Tag = FName(*HitName);
				(*CondObj)->TryGetBoolField(TEXT("Not"), C->bNegate);
			}
			else if (!(*CondObj)->TryGetStringField(TEXT("Status"), StatusName)) { OutErrors.Add(Where + TEXT(" If needs Status or Damage")); }
			else
			{
				C->Kind = EOpCondition::TargetHasStatus;
				C->Tag = FName(*StatusName);
				(*CondObj)->TryGetBoolField(TEXT("SameSkill"), C->bSameSkill);
				(*CondObj)->TryGetBoolField(TEXT("Not"), C->bNegate);
			}
		}
		if (O.TryGetNumberField(TEXT("TickChance"), Number)) { Op.TickChance = (float)Number; }
		if (O.TryGetNumberField(TEXT("Uses"), Number)) { Op.Uses = (int32)Number; }   // 最多触发几次 / 免几次 / 作用几下（ER-6-11g c3a；c3c 起存 Uses）
		const TArray<TSharedPtr<FJsonValue>>* UsesRange = nullptr;
		if (O.TryGetArrayField(TEXT("Uses"), UsesRange) && UsesRange->Num() == 2)   // [最少, 最多]：掷骰（c4）
		{
			Op.Uses = (int32)(*UsesRange)[0]->AsNumber();
			Op.UsesMax = (int32)(*UsesRange)[1]->AsNumber();
		}
		if (O.TryGetBoolField(TEXT("Percent"), bFlag) && bFlag) { Op.Source = EMagnitudeSource::PercentOfAttribute; }   // 目标自己那一项的百分比（c4）
		if (O.TryGetBoolField(TEXT("CountMisses"), bFlag) && bFlag) { Op.Flags |= EOpFlags::CountMisses; }
		if (O.TryGetBoolField(TEXT("IgnoreEvasion"), bFlag) && bFlag) { Op.Flags |= EOpFlags::IgnoreEvasion; }   // 这一下不吃规避（c5a）
		if (O.TryGetNumberField(TEXT("PickRange"), Number)) { Op.PickRange = (int32)Number; }   // c5b
		if (O.TryGetBoolField(TEXT("SameSkillOnly"), bFlag) && bFlag) { Op.Flags |= EOpFlags::SameSkillOnly; }
		if (O.TryGetBoolField(TEXT("DamageSkillsOnly"), bFlag) && bFlag) { Op.Flags |= EOpFlags::DamageSkillsOnly; }
		// c6
		if (O.TryGetBoolField(TEXT("TwoBranches"), bFlag) && bFlag) { Op.Flags |= EOpFlags::TwoBranches; }
		if (O.TryGetBoolField(TEXT("Unlimited"), bFlag) && bFlag) { Op.Uses = -1; }
		if (O.TryGetNumberField(TEXT("HitChance"), Number)) { Op.TickChance = (float)Number; }
		if (O.TryGetNumberField(TEXT("MinAttackRange"), Number)) { Op.PickRange = (int32)Number; }
		if (O.TryGetStringField(TEXT("Skill"), Text)) { Op.Tag = FName(*Text); }   // 发动术式：写 Id
		if (O.TryGetBoolField(TEXT("PickLowest"), bFlag) && bFlag) { Op.MaxStacks |= 1; }   // 让友方出手的模式位（存在 MaxStacks）
		if (O.TryGetBoolField(TEXT("ActorIsVictim"), bFlag) && bFlag) { Op.MaxStacks |= 2; }
		if (O.TryGetBoolField(TEXT("ByHigherStrInt"), bFlag) && bFlag) { Op.MaxStacks |= 4; }
		if (O.TryGetBoolField(TEXT("RandomEnemy"), bFlag) && bFlag) { Op.MaxStacks |= 8; }
		if (O.TryGetNumberField(TEXT("HitCount"), Number)) { Op.Uses = (int32)Number; }
		if (O.TryGetBoolField(TEXT("Stacks"), bFlag) && bFlag) { Op.MaxStacks = 9999; }   // 叠层不封顶（c3c）
		if (O.TryGetNumberField(TEXT("StackCap"), Number)) { Op.MaxStacks = (int32)Number; }
		if (O.TryGetNumberField(TEXT("AddStacks"), Number)) { Op.AddStacks = (int32)Number; }
		if (O.TryGetBoolField(TEXT("UntilDisengaged"), bFlag) && bFlag) { Op.Flags |= EOpFlags::PersistToEnd; }
		const TArray<TSharedPtr<FJsonValue>>* Lines = nullptr;
		if (O.TryGetArrayField(TEXT("HpLine"), Lines)) { for (const TSharedPtr<FJsonValue>& L : *Lines) { Op.HpLines.Add((float)L->AsNumber()); } }
		if (O.TryGetBoolField(TEXT("UntilCasterNextTurn"), bFlag) && bFlag) { Op.Flags |= EOpFlags::UntilSourceTurn; }
		if (O.TryGetBoolField(TEXT("IgnoreDefense"), bFlag) && bFlag) { Op.Flags |= EOpFlags::IgnoreDefense; }
		if (O.TryGetNumberField(TEXT("DecayPerHit"), Number)) { Op.DecayPerHit = (float)Number; }   // ER-6-11g c3b
		for (const TCHAR* Key : { TEXT("OnSuccess"), TEXT("OnTick"), TEXT("OnPicked") })
		{
			const TArray<TSharedPtr<FJsonValue>>* Then = nullptr;
			if (!O.TryGetArrayField(Key, Then)) { continue; }
			if (!bAllowTrigger) { OutErrors.Add(FString::Printf(TEXT("%s sub-ops cannot contain %s"), *Where, Key)); continue; }
			for (int32 I = 0; I < Then->Num(); ++I)
			{
				FEffectOp Sub;
				ParseOp(*(*Then)[I]->AsObject(), FString::Printf(TEXT("%s %s #%d"), *Where, Key, I + 1), Sub, OutErrors, /*bAllowTrigger*/ false);
				Op.SubOps.Add(MoveTemp(Sub));
			}
		}

		const TArray<TSharedPtr<FJsonValue>>* Subs = nullptr;
		if (O.TryGetArrayField(TEXT("Then"), Subs))
		{
			if (!bAllowTrigger) { OutErrors.Add(Where + TEXT(" a trigger cannot contain another trigger")); }
			for (int32 I = 0; I < Subs->Num(); ++I)
			{
				FEffectOp Sub;
				ParseOp(*(*Subs)[I]->AsObject(), FString::Printf(TEXT("%s after trigger #%d"), *Where, I + 1), Sub, OutErrors, /*bAllowTrigger*/ false);
				Op.SubOps.Add(MoveTemp(Sub));
			}
		}
		return OutErrors.Num() == Before;
	}

	void Load(TArray<FString>& OutErrors)
	{
		TArray<FSkillEffectDef> Out;
		TSharedPtr<FJsonObject> Root;
		if (XWData::LoadJson(File, Root, OutErrors))
		{
			static const TSet<FString> KnownSkillKeys = { TEXT("Ops"), TEXT("Prepare"), TEXT("TargetCount"), TEXT("Pending"), TEXT("SiegeIgnore"), TEXT("Note"), TEXT("NoBasicAttack") };
			for (const TPair<FString, TSharedPtr<FJsonValue>>& Entry : Root->Values)
			{
				if (Entry.Key.StartsWith(TEXT("#"))) { continue; }   // 「#说明」之类的注释键
				const TSharedPtr<FJsonObject> O = Entry.Value->AsObject();
				const FString Where = FString::Printf(TEXT("%s \"%s\""), File, *Entry.Key);
				if (!O.IsValid()) { OutErrors.Add(Where + TEXT(" is not an object")); continue; }
				const int32 Before = OutErrors.Num();
				for (const TPair<FString, TSharedPtr<FJsonValue>>& F : O->Values)
				{
					if (!KnownSkillKeys.Contains(F.Key)) { OutErrors.Add(FString::Printf(TEXT("%s unknown key \"%s\""), *Where, *F.Key)); }
				}

				FSkillEffectDef D;
				D.Id = FName(*Entry.Key);
				double Number = 0.0;
				if (O->TryGetNumberField(TEXT("Prepare"), Number)) { D.Prepare = (int32)Number; }
				const TArray<TSharedPtr<FJsonValue>>* Count = nullptr;
				if (O->TryGetArrayField(TEXT("TargetCount"), Count) && Count->Num() == 2)
				{
					D.TargetsMin = (int32)(*Count)[0]->AsNumber();
					D.TargetsMax = (int32)(*Count)[1]->AsNumber();
				}
				else if (O->TryGetNumberField(TEXT("TargetCount"), Number)) { D.TargetsMin = D.TargetsMax = (int32)Number; }
				if (D.TargetsMin < 1 || D.TargetsMax < D.TargetsMin) { OutErrors.Add(Where + TEXT(" TargetCount must be N or [min, max], at least 1")); }
				O->TryGetStringField(TEXT("Pending"), D.Pending);
				if (O->TryGetNumberField(TEXT("SiegeIgnore"), Number)) { D.SiegeIgnorePercent = (float)Number; }
				O->TryGetBoolField(TEXT("NoBasicAttack"), D.bNoBasicAttack);   // 装着就不能普攻（千刃红莲阵；c5c）

				const TArray<TSharedPtr<FJsonValue>>* Ops = nullptr;
				if (O->TryGetArrayField(TEXT("Ops"), Ops))
				{
					for (int32 I = 0; I < Ops->Num(); ++I)
					{
						FEffectOp Op;
						ParseOp(*(*Ops)[I]->AsObject(), FString::Printf(TEXT("%s effect #%d"), *Where, I + 1), Op, OutErrors, /*bAllowTrigger*/ true);
						D.Ops.Add(MoveTemp(Op));
					}
				}
				if (D.Ops.Num() == 0 && D.Pending.IsEmpty() && D.SiegeIgnorePercent <= 0.0f) { OutErrors.Add(Where + TEXT(" has no Ops and no Pending")); }

				if (OutErrors.Num() == Before)
				{
					FString Why;
					if (!ValidateEffectOps(D.Ops, Why)) { OutErrors.Add(Where + TEXT(" ") + Why); }
					else if (!XWStatusTable::ValidateStatusTags(D.Ops, Why)) { OutErrors.Add(Where + TEXT(" ") + Why); }
				}
				if (OutErrors.Num() == Before) { Out.Add(MoveTemp(D)); }
			}
		}
		Storage() = MoveTemp(Out);
		Loaded() = true;
		PassiveCacheBuilt() = false;
	}

	FXWDataTableRegistrar GTable(TEXT("SkillEffects"), [](TArray<FString>& OutErrors) { Load(OutErrors); });

	/** 跨表：json 的每个 Id 都是已换算的中立术式；已换算的每一条都要有 json */
	struct FCheck
	{
		FCheck()
		{
			XWData::RegisterCheck(TEXT("SkillEffects references"), [](TArray<FString>& OutErrors)
			{
				PassiveCacheBuilt() = false;   // 术式表或效果表重读过，被动缓存作废
				TSet<FName> Have;
				for (const FSkillEffectDef& D : GetAll())
				{
					Have.Add(D.Id);
					if (XWSignatureSkills::FindGodSkill(D.Id)) { continue; }   // 神赐术式（ER-6-11g c1）
					const FNeutralSkillDef* Skill = XWNeutralSkills::Find(D.Id);
					if (!Skill) { OutErrors.Add(FString::Printf(TEXT("%s \"%s\" is not in NeutralSkills.csv and is not a god skill"), File, *D.Id.ToString())); }
					else if (!Skill->IsConverted()) { OutErrors.Add(FString::Printf(TEXT("%s \"%s\" (%s) is not converted in the csv yet"), File, *D.Id.ToString(), *Skill->Name)); }
				}
				for (const FNeutralSkillDef& Skill : XWNeutralSkills::GetAll())
				{
					if (Skill.IsConverted() && !Have.Contains(Skill.Id))
					{
						OutErrors.Add(FString::Printf(TEXT("%s missing effects for \"%s\" (%s)"), File, *Skill.Name, *Skill.Id.ToString()));
					}
				}
				for (const FSignatureSkillDef& Sig : XWSignatureSkills::GetAll())   // 每条神赐术式也要有（可以只写待接）
				{
					if (Sig.IsReservedForPathway() && Sig.Kind != ESkillKind::Domain && !Have.Contains(Sig.Id))
					{
						OutErrors.Add(FString::Printf(TEXT("%s missing effects for god skill \"%s\" (%s)"), File, *Sig.Name, *Sig.Id.ToString()));
					}
				}
			});
		}
	} GCheck;
}

const TArray<FSkillEffectDef>& GetAll()
{
	if (!Loaded())
	{
		TArray<FString> Errors;
		Load(Errors);
		XWData::LogErrors(TEXT("SkillEffects"), Errors);
	}
	return Storage();
}

const FSkillEffectDef* Find(FName SkillId)
{
	for (const FSkillEffectDef& D : GetAll())
	{
		if (D.Id == SkillId) { return &D; }
	}
	return nullptr;
}

float GetChance(const FNeutralSkillDef& Skill)
{
	FString Text = Skill.Chance.TrimStartAndEnd();
	Text.RemoveFromEnd(TEXT("%"));
	FString Low, High;
	if (Text.Split(TEXT("~"), &Low, &High)) { Text = High.TrimStartAndEnd(); }   // 范围取上限（100% 档）
	if (Text.IsEmpty() || !Text.IsNumeric()) { return 1.0f; }
	return FMath::Clamp(FCString::Atof(*Text) / 100.0f, 0.0f, 1.0f);
}

void ScaleOps(TArray<FEffectOp>& Ops, float Ratio)
{
	// 数值是「率」的状态：持续伤害、周期恢复、反击伤害率
	static const TSet<FName> RateStatuses = { TEXT("Waver"), TEXT("Panic"), TEXT("Burn"), TEXT("Hex"), TEXT("Rest"), TEXT("FirstAid"), TEXT("Counter"), TEXT("MindAssault") };
	for (FEffectOp& Op : Ops)
	{
		switch (Op.Verb)
		{
		case EEffectVerb::Damage:
		case EEffectVerb::Heal:
		case EEffectVerb::ModifyAttribute:
		case EEffectVerb::ModifyDamageDealt:
		case EEffectVerb::ModifyDamageTaken:
		case EEffectVerb::ModifyHealingTaken:
		case EEffectVerb::IgnoreAttribute:
		case EEffectVerb::DetonateStatus:
		case EEffectVerb::Counter:
		case EEffectVerb::ModifySkillChance:
		case EEffectVerb::ModifySkillRate:
		case EEffectVerb::AllyAttack:
			Op.Magnitude *= Ratio;
			Op.MagnitudeMax *= Ratio;
			break;
		case EEffectVerb::ApplyStatus:
		{
			// 状态组（负面组.十种）里有持续伤害，组的数值也缩（c5a）
			const FStatusDef* Def = XWStatusTable::Find(Op.Tag);
			if (RateStatuses.Contains(Op.Tag) || (Def && Def->Kind == EStatusKind::Group)) { Op.Magnitude *= Ratio; }
			break;
		}
		default:
			break;
		}
		for (FOpCondition& Cond : Op.Cond)   // 概率也 × ratio（规格 05「三档投射」）
		{
			if (Cond.Kind == EOpCondition::Chance) { Cond.Value *= Ratio; }
		}
		if (Op.TickChance < 1.0f) { Op.TickChance *= Ratio; }   // 只有写了几率的才乘（规格 05「必发」不乘投射）；原来没写的 1.0 也乘成 0.5，初阶的持续伤害只有一半回合真的跳、规避只有一半几率生效（2026-10-17 换随机数时暴露）
		if (Op.SubOps.Num() > 0) { ScaleOps(Op.SubOps, Ratio); }
	}
}

float GetPassiveRatio(FName SkillId, ESequenceRank Rank)
{
	if (XWSignatureSkills::GetGodSkillPathway(SkillId).IsNone()) { return 1.0f; }
	const FSkillSlotParams& P = XWParams::Get<FSkillSlotParams>();
	const int32 Count = UE_ARRAY_COUNT(P.GodSkillProjection);
	return P.GodSkillProjection[FMath::Clamp((int32)Rank - (int32)ESequenceRank::LowExtraordinary, 0, Count - 1)];
}

float GetPassiveAttributeBonus(const FName* Slots, int32 Num, EAttribute Attribute, ESequenceRank Rank, uint8 WeaponOffMask)
{
	float Sum = 0.0f;
	for (int32 I = 0; I < Num; ++I)
	{
		if (I < 8 && (WeaponOffMask & (1 << I))) { continue; }   // 主手兵种不符：常驻加成不算（c5c）
		if (const FPassiveCache* C = FindPassive(Slots[I])) { Sum += C->Attr[(int32)Attribute] * GetPassiveRatio(Slots[I], Rank); }
	}
	return Sum;
}

float GetProjectedChance(const FNeutralSkillDef& Skill, float Ratio)
{
	const float Base = GetChance(Skill);
	return Base >= 1.0f ? 1.0f : Base * Ratio;
}

float GetPassiveDamageMultiplier(const FName* Slots, int32 Num, bool bDealt, EDamageFilter Kind, EDamageFilter Source, ESequenceRank Rank, uint8 WeaponOffMask)
{
	float Additive = 0.0f;
	const EEffectVerb Want = bDealt ? EEffectVerb::ModifyDamageDealt : EEffectVerb::ModifyDamageTaken;
	for (int32 I = 0; I < Num; ++I)
	{
		const FPassiveCache* C = FindPassive(Slots[I]);
		if (!C || (I < 8 && (WeaponOffMask & (1 << I)))) { continue; }   // 主手兵种不符：常驻加成不算（c5c）
		const float Ratio = GetPassiveRatio(Slots[I], Rank);
		for (const FEffectOp& Op : C->DamageOps)
		{
			if (Op.Verb == Want && (Op.Filter == EDamageFilter::All || Op.Filter == Kind || (Source != EDamageFilter::Num && Op.Filter == Source))) { Additive += Op.Magnitude * Ratio; }
		}
	}
	return 1.0f + Additive;
}

void GetBattleEntryOps(FName SkillId, TArray<FEffectOp>& Out)
{
	Out.Reset();
	if (const FPassiveCache* C = FindPassive(SkillId)) { Out = C->EntryOps; }
}

} // namespace XWSkillEffects
