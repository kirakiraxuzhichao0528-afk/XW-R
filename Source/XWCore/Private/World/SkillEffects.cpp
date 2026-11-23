// Copyright Epic Games, Inc. All Rights Reserved.

#include "World/SkillEffects.h"
#include "Core/XWText.h"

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
		float Attr[static_cast<int32>(EAttribute::Num)] = {};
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
			const FNeutralSkillDef* Skill = XWNeutralSkills::FindAny(D.Id);   // 神赐术式的被动也收
			const bool bBoon = XWSkillEffects::IsBoonId(D.Id) || XWSkillEffects::IsAffixId(D.Id);   // 恩赐（Boon.*）、装备词条（Affix.*）：不是术式，一律当被动收
			if ((!bBoon && (!Skill || Skill->Kind != ESkillKind::Passive))) { continue; }
			FPassiveCache& C = Cache.Add(D.Id);
			for (const FEffectOp& Op : D.Ops)
			{
				// 写了回合的、施加状态、触发器（含带监听的）：进入战斗时装上
				const bool bTimed = Op.Count > 1 || Op.Verb == EEffectVerb::ApplyStatus
					|| Op.Verb == EEffectVerb::AddTrigger || Op.ListenEvent != 0xFF
					|| EnumHasAnyFlags(Op.Flags, EOpFlags::PersistToEnd);   // 维持到脱离交战的（如千疮铁骨的减伤）
				if (bTimed) { C.EntryOps.Add(Op); continue; }
				if (Op.Verb == EEffectVerb::ModifyAttribute && Op.Target == EOpTarget::Self)
				{
					EAttribute A;
					if (XWData::FindEnumByName(Op.Tag.ToString(), &GetAttributeId, A)) { C.Attr[static_cast<int32>(A)] += Op.Magnitude; }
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

	/** 第一个空着的条件位（一条指令最多两个）；都占了返回 nullptr */
	FOpCondition* FreeCondSlot(FEffectOp& Op)
	{
		return !Op.Cond[0].IsSet() ? &Op.Cond[0] : !Op.Cond[1].IsSet() ? &Op.Cond[1] : nullptr;
	}

	/** 指令里认不出的键报错（挡手滑写错的键名） */
	void CheckOpKeys(const FJsonObject& O, const FString& Where, TArray<FString>& OutErrors)
	{
		static const TSet<FString> Known = { TEXT("Verb"), TEXT("Target"), TEXT("Value"), TEXT("Turns"), TEXT("Status"), TEXT("Attribute"), TEXT("Range"),
			TEXT("DamageType"), TEXT("Strategy"), TEXT("Scaling"), TEXT("Contested"), TEXT("Listen"), TEXT("Then"),
			TEXT("Chance"), TEXT("If"), TEXT("OnSuccess"), TEXT("OnTick"), TEXT("TickChance"),
			TEXT("Uses"), TEXT("UntilCasterNextTurn"), TEXT("IgnoreDefense"), TEXT("DecayPerHit"),
			TEXT("Stacks"), TEXT("StackCap"), TEXT("AddStacks"), TEXT("UntilDisengaged"), TEXT("HpLine"),
			TEXT("Percent"), TEXT("CountMisses"), TEXT("IgnoreEvasion"), TEXT("OnPicked"),
			TEXT("PickRange"), TEXT("SameSkillOnly"), TEXT("DamageSkillsOnly"),
			TEXT("TwoBranches"), TEXT("Unlimited"), TEXT("HitChance"), TEXT("MinAttackRange"), TEXT("Skill"),
			TEXT("PickLowest"), TEXT("ActorIsVictim"), TEXT("ByHigherStrInt"), TEXT("RandomEnemy"), TEXT("HitCount"),
			TEXT("OfTriggerDamage"), TEXT("GrowPerRound"), TEXT("ChanceGrowEvery"), TEXT("ChanceGrow"),
			TEXT("DomainAura"), TEXT("TriggerChance"), TEXT("MissGrow"), TEXT("FromRound"), TEXT("UntilRound"),
			TEXT("OncePerRound"), TEXT("Times"), TEXT("Branches"), TEXT("Undispellable") };
		for (const TPair<FString, TSharedPtr<FJsonValue>>& F : O.Values)
		{
			if (!Known.Contains(F.Key)) { OutErrors.Add(FString::Printf(TEXT("%s unknown key \"%s\""), *Where, *F.Key)); }
		}
	}

	/** 动作、目标、数值、回合、状态 / 属性 / 距离、伤害类型、策略、缩放、对抗、监听 */
	void ParseOpBasics(const FJsonObject& O, const FString& Where, FEffectOp& Op, TArray<FString>& OutErrors)
	{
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
		if (O.TryGetNumberField(TEXT("Value"), Number)) { Op.Magnitude = static_cast<float>(Number); }
		const TArray<TSharedPtr<FJsonValue>>* RateRange = nullptr;
		if (O.TryGetArrayField(TEXT("Value"), RateRange) && RateRange->Num() == 2)   // 区间：每次均匀掷
		{
			Op.Magnitude = static_cast<float>((*RateRange)[0]->AsNumber());
			Op.MagnitudeMax = static_cast<float>((*RateRange)[1]->AsNumber());
		}
		if (O.TryGetNumberField(TEXT("Turns"), Number)) { Op.Count = static_cast<int32>(Number); }

		// Tag：状态名 / 属性名 / 距离种类，三选一
		int32 Tags = 0;
		if (O.TryGetStringField(TEXT("Status"), Text)) { Op.Tag = FName(*Text); ++Tags; }
		if (O.TryGetStringField(TEXT("Attribute"), Text))
		{
			EAttribute A;
			if (!XWData::FindEnumByName(Text, &GetAttributeId, A) && Text != TEXT("AllAttributes")) { OutErrors.Add(FString::Printf(TEXT("%s unknown attribute \"%s\" (Strength / Endurance / Intelligence / Agility / AllAttributes)"), *Where, *Text)); }
			Op.Tag = FName(*Text);   // 状态名就是属性 Id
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
			OutErrors.Add(FString::Printf(TEXT("%s unknown DamageType \"%s\" (All / BasicAttack / ActiveSkill / PursuitSkill / Physical / Strategy / DamageOverTime / Counter / Bleed / Burn)"), *Where, *Text));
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
			else if (!IsBattleEventDispatched(Event)) { OutErrors.Add(FString::Printf(TEXT("%s Listen \"%s\" is never dispatched in battle, the trigger would never fire"), *Where, *Text)); }
			else { Op.ListenEvent = static_cast<uint8>(Event); }
		}
	}

	/** If 里的条件键认不认得 */
	void CheckConditionKeys(const TSharedPtr<FJsonObject>* CondObj, const FString& Where, TArray<FString>& OutErrors)
	{
		static const TSet<FString> CondKeys = { TEXT("Status"), TEXT("SameSkill"), TEXT("Not"), TEXT("Damage"), TEXT("NotYetTriggered"), TEXT("RepeatIs"), TEXT("TargetSide"),
			TEXT("FromBattleRound"), TEXT("FirstBattleRounds"), TEXT("TargetDivinityBelow"), TEXT("TargetDivinityAtLeast"), TEXT("EveryNth"), TEXT("SourceWithin"),
			TEXT("HitThisCastAtLeast"), TEXT("Branch"), TEXT("AttackRangeAbove"), TEXT("ChosenIntLower"), TEXT("ChosenHasStatus"), TEXT("TargetHasActed"), TEXT("TargetIntLower"),
			TEXT("StacksOf"), TEXT("AtLeast"), TEXT("OnSelf"), TEXT("OtherAgiLower"), TEXT("SelfDivinityBelow"), TEXT("OtherRatioLower"), TEXT("TriggerSkillPrepared"),
			TEXT("ChosenAtLeast"), TEXT("NotSelf"), TEXT("SourceHasStatus"), TEXT("SelfMoraleAtLeast"), TEXT("TargetMoraleLower"), TEXT("MoraleHighestAlly") };
		for (const TPair<FString, TSharedPtr<FJsonValue>>& F : (*CondObj)->Values)
		{
			if (!CondKeys.Contains(F.Key)) { OutErrors.Add(FString::Printf(TEXT("%s unknown key in If: \"%s\""), *Where, *F.Key)); }
		}
	}

	/** If 里的一个条件，占一个空着的条件位。例：{"Status": 名, "SameSkill": true, "Not": true}：目标身上有（没有）这个状态；{"Damage": "BasicAttack"}：触发它的那一下是这类伤害 */
	void ParseOneCondition(const TSharedPtr<FJsonObject>* CondObj, const FString& Where, FEffectOp& Op, TArray<FString>& OutErrors)
	{
		FOpCondition* C = FreeCondSlot(Op);
		FString StatusName, HitName;
		EDamageFilter HitKind;
		bool bNotYet = false;
		double Nth = 0.0;
		FString Side;
		if (!C) { OutErrors.Add(Where + TEXT(" condition slots full (at most two)")); }
		else if ((*CondObj)->TryGetNumberField(TEXT("FromBattleRound"), Nth)) { C->Kind = EOpCondition::RoundAtLeast; C->Value = static_cast<float>(Nth); }
		else if ((*CondObj)->TryGetNumberField(TEXT("EveryNth"), Nth)) { C->Kind = EOpCondition::EveryNth; C->Value = static_cast<float>(Nth); }
		else if ((*CondObj)->TryGetNumberField(TEXT("HitThisCastAtLeast"), Nth)) { C->Kind = EOpCondition::HitThisCastAtLeast; C->Value = static_cast<float>(Nth); }
		else if ((*CondObj)->TryGetNumberField(TEXT("Branch"), Nth)) { C->Kind = EOpCondition::BranchIs; C->Value = static_cast<float>(Nth); (*CondObj)->TryGetBoolField(TEXT("Not"), C->bNegate); }   // 写 Not = 不是这一支（N 选 2 = 掷一支不给）
		else if ((*CondObj)->TryGetNumberField(TEXT("AttackRangeAbove"), Nth)) { C->Kind = EOpCondition::AttackRangeAbove; C->Value = static_cast<float>(Nth); (*CondObj)->TryGetBoolField(TEXT("Not"), C->bNegate); }
		else if ((*CondObj)->TryGetBoolField(TEXT("ChosenIntLower"), bNotYet) && bNotYet) { C->Kind = EOpCondition::ChosenIntLower; }
		else if ((*CondObj)->TryGetBoolField(TEXT("TargetHasActed"), bNotYet) && bNotYet) { C->Kind = EOpCondition::TargetHasActed; }   // 目标这回合已经行动过（如凝视寂灭野）
		else if ((*CondObj)->TryGetBoolField(TEXT("TargetIntLower"), bNotYet) && bNotYet) { C->Kind = EOpCondition::TargetIntLower; }   // 目标智力比施法者低（如千创不朽庭）
		else if ((*CondObj)->TryGetNumberField(TEXT("SelfDivinityBelow"), Nth))   // 施法者自己的神性低于上限的比例（如绝境反扑）
		{
			C->Kind = EOpCondition::SelfTroopsBelowRatio;
			C->Value = static_cast<float>(Nth);
			(*CondObj)->TryGetBoolField(TEXT("Not"), C->bNegate);
		}
		else if ((*CondObj)->TryGetBoolField(TEXT("OtherRatioLower"), bNotYet))   // 「被伤害者」神性比例比施法者低（如伺机猎杀）
		{
			C->Kind = EOpCondition::OtherRatioLower;
			C->bNegate = !bNotYet;
		}
		else if ((*CondObj)->TryGetBoolField(TEXT("TriggerSkillPrepared"), bNotYet) && bNotYet) { C->Kind = EOpCondition::TriggerSkillPrepared; }   // 如战术大师
		else if ((*CondObj)->TryGetBoolField(TEXT("NotSelf"), bNotYet) && bNotYet) { C->Kind = EOpCondition::NotSelf; }   // 如远射高塔：「友军」不含自己
		else if ((*CondObj)->TryGetNumberField(TEXT("SelfMoraleAtLeast"), Nth)) { C->Kind = EOpCondition::SelfMoraleAtLeast; C->Value = static_cast<float>(Nth); (*CondObj)->TryGetBoolField(TEXT("Not"), C->bNegate); }   // 心气
		else if ((*CondObj)->TryGetBoolField(TEXT("TargetMoraleLower"), bNotYet)) { C->Kind = EOpCondition::TargetMoraleLower; C->bNegate = !bNotYet; }   // 写 false = 目标心气不比施法者低
		else if ((*CondObj)->TryGetBoolField(TEXT("MoraleHighestAlly"), bNotYet) && bNotYet) { C->Kind = EOpCondition::MoraleHighestAlly; }
		else if ((*CondObj)->TryGetNumberField(TEXT("ChosenAtLeast"), Nth))   // 选中至少 N 个目标（如战戟风暴）
		{
			C->Kind = EOpCondition::ChosenAtLeast;
			C->Value = static_cast<float>(Nth);
			(*CondObj)->TryGetBoolField(TEXT("Not"), C->bNegate);
		}
		else if ((*CondObj)->TryGetBoolField(TEXT("OtherAgiLower"), bNotYet))   // 「被伤害者」敏捷比施法者低（如迅者噬血场）
		{
			C->Kind = EOpCondition::OtherAgiLower;
			C->bNegate = !bNotYet;
		}
		else if ((*CondObj)->TryGetStringField(TEXT("StacksOf"), Side))   // 某状态至少 N 层：{"StacksOf": 名, "AtLeast": N, "OnSelf": true 看施法者}
		{
			bool bOnSelf = false;
			(*CondObj)->TryGetBoolField(TEXT("OnSelf"), bOnSelf);
			C->Kind = bOnSelf ? EOpCondition::SelfStacksAtLeast : EOpCondition::StacksAtLeast;
			C->Tag = FName(*Side);
			if (!(*CondObj)->TryGetNumberField(TEXT("AtLeast"), Nth)) { OutErrors.Add(Where + TEXT(" StacksOf needs AtLeast")); }
			C->Value = static_cast<float>(Nth);
			(*CondObj)->TryGetBoolField(TEXT("Not"), C->bNegate);
		}
		else if ((*CondObj)->TryGetStringField(TEXT("ChosenHasStatus"), Side)) { C->Kind = EOpCondition::ChosenHasStatus; C->Tag = FName(*Side); }
		else if ((*CondObj)->TryGetStringField(TEXT("SourceHasStatus"), Side)) { C->Kind = EOpCondition::SourceHasStatus; C->Tag = FName(*Side); }   // 伤害来源身上有（如挑衅之盾）
		else if ((*CondObj)->TryGetNumberField(TEXT("SourceWithin"), Nth)) { C->Kind = EOpCondition::SourceWithin; C->Value = static_cast<float>(Nth); }
		else if ((*CondObj)->TryGetNumberField(TEXT("FirstBattleRounds"), Nth)) { C->Kind = EOpCondition::RoundAtMost; C->Value = static_cast<float>(Nth); }
		else if ((*CondObj)->TryGetNumberField(TEXT("TargetDivinityBelow"), Nth)) { C->Kind = EOpCondition::TroopsBelowRatio; C->Value = static_cast<float>(Nth); }
		else if ((*CondObj)->TryGetNumberField(TEXT("TargetDivinityAtLeast"), Nth)) { C->Kind = EOpCondition::TroopsBelowRatio; C->Value = static_cast<float>(Nth); C->bNegate = true; }
		else if ((*CondObj)->TryGetNumberField(TEXT("RepeatIs"), Nth))
		{
			C->Kind = EOpCondition::RepeatIs;   // 随机挑人的第几下
			C->Value = static_cast<float>(Nth);
		}
		else if ((*CondObj)->TryGetStringField(TEXT("TargetSide"), Side))
		{
			if (Side != TEXT("Enemy") && Side != TEXT("Ally")) { OutErrors.Add(FString::Printf(TEXT("%s condition target side must be Enemy or Ally, got \"%s\""), *Where, *Side)); }
			C->Kind = EOpCondition::TargetIsEnemy;   // 目标是敌人 / 友方
			C->bNegate = Side == TEXT("Ally");
		}
		else if ((*CondObj)->TryGetBoolField(TEXT("NotYetTriggered"), bNotYet))
		{
			// 这个触发器还没触发过（true）/ 已经触发过（false）（如千疮铁骨的第一次受伤）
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

	/** 几率与 If 条件（占指令的两个条件位） */
	void ParseOpConditions(const FJsonObject& O, const FString& Where, FEffectOp& Op, TArray<FString>& OutErrors)
	{
		double Number = 0.0;
		if (O.TryGetNumberField(TEXT("Chance"), Number))
		{
			FOpCondition* C = FreeCondSlot(Op);
			if (!C) { OutErrors.Add(Where + TEXT(" condition slots full (at most two)")); }
			else { C->Kind = EOpCondition::Chance; C->Value = static_cast<float>(Number); }
		}
		// If 写一个对象 = 一个条件；写成数组 = 最多两个条件（与关系，各占一个条件位；如诡术大师「叠满 3 层且掷到这一支」）
		TArray<TSharedPtr<FJsonObject>> CondObjs;
		{
			const TSharedPtr<FJsonObject>* One = nullptr;
			const TArray<TSharedPtr<FJsonValue>>* Many = nullptr;
			if (O.TryGetObjectField(TEXT("If"), One)) { CondObjs.Add(*One); }
			else if (O.TryGetArrayField(TEXT("If"), Many))
			{
				for (const TSharedPtr<FJsonValue>& V : *Many)
				{
					const TSharedPtr<FJsonObject>* Obj = nullptr;
					if (V.IsValid() && V->TryGetObject(Obj)) { CondObjs.Add(*Obj); }
					else { OutErrors.Add(Where + TEXT(" If array must hold objects")); }
				}
			}
		}
		for (const TSharedPtr<FJsonObject>& CondHeld : CondObjs)
		{
			const TSharedPtr<FJsonObject>* CondObj = &CondHeld;
			CheckConditionKeys(CondObj, Where, OutErrors);
			ParseOneCondition(CondObj, Where, Op, OutErrors);
		}
	}

	/** 次数、标志、叠层、增长、回合条件这些修饰 */
	void ParseOpModifiers(const FJsonObject& O, const FString& Where, FEffectOp& Op, TArray<FString>& OutErrors)
	{
		FString Text;
		double Number = 0.0;
		bool bFlag = false;
		if (O.TryGetNumberField(TEXT("TickChance"), Number)) { Op.TickChance = static_cast<float>(Number); }
		if (O.TryGetNumberField(TEXT("Uses"), Number)) { Op.Uses = static_cast<int32>(Number); }   // 最多触发几次 / 免几次 / 作用几下
		const TArray<TSharedPtr<FJsonValue>>* UsesRange = nullptr;
		if (O.TryGetArrayField(TEXT("Uses"), UsesRange) && UsesRange->Num() == 2)   // [最少, 最多]：掷骰
		{
			Op.Uses = static_cast<int32>((*UsesRange)[0]->AsNumber());
			Op.UsesMax = static_cast<int32>((*UsesRange)[1]->AsNumber());
		}
		if (O.TryGetBoolField(TEXT("Percent"), bFlag) && bFlag) { Op.Source = EMagnitudeSource::PercentOfAttribute; }   // 目标自己那一项的百分比
		if (O.TryGetBoolField(TEXT("CountMisses"), bFlag) && bFlag) { Op.Flags |= EOpFlags::CountMisses; }
		if (O.TryGetBoolField(TEXT("IgnoreEvasion"), bFlag) && bFlag) { Op.Flags |= EOpFlags::IgnoreEvasion; }   // 这一下不吃规避
		if (O.TryGetNumberField(TEXT("PickRange"), Number)) { Op.PickRange = static_cast<int32>(Number); }
		if (O.TryGetBoolField(TEXT("SameSkillOnly"), bFlag) && bFlag) { Op.Flags |= EOpFlags::SameSkillOnly; }
		if (O.TryGetBoolField(TEXT("DamageSkillsOnly"), bFlag) && bFlag) { Op.Flags |= EOpFlags::DamageSkillsOnly; }
		if (O.TryGetBoolField(TEXT("TwoBranches"), bFlag) && bFlag) { Op.Flags |= EOpFlags::TwoBranches; }
		if (O.TryGetNumberField(TEXT("Branches"), Number))   // N 选 1（如诡术大师、混沌加护）：N 存在触发器用不上的 AddStacks 里
		{
			if (Number < 3.0) { OutErrors.Add(Where + TEXT(" Branches must be at least 3 (use TwoBranches for 2)")); }
			Op.Flags |= EOpFlags::TwoBranches;
			Op.AddStacks = static_cast<int32>(Number);
		}
		if (O.TryGetBoolField(TEXT("Unlimited"), bFlag) && bFlag) { Op.Uses = -1; }
		if (O.TryGetNumberField(TEXT("HitChance"), Number)) { Op.TickChance = static_cast<float>(Number); }
		if (O.TryGetNumberField(TEXT("MinAttackRange"), Number)) { Op.PickRange = static_cast<int32>(Number); }
		if (O.TryGetStringField(TEXT("Skill"), Text)) { Op.Tag = FName(*Text); }   // 发动术式：写 Id
		if (O.TryGetBoolField(TEXT("PickLowest"), bFlag) && bFlag) { Op.MaxStacks |= 1; }   // 让友方出手的模式位（存在 MaxStacks）
		if (O.TryGetBoolField(TEXT("ActorIsVictim"), bFlag) && bFlag) { Op.MaxStacks |= 2; }
		if (O.TryGetBoolField(TEXT("ByHigherStrInt"), bFlag) && bFlag) { Op.MaxStacks |= 4; }
		if (O.TryGetBoolField(TEXT("RandomEnemy"), bFlag) && bFlag) { Op.MaxStacks |= 8; }
		if (O.TryGetNumberField(TEXT("HitCount"), Number)) { Op.Uses = static_cast<int32>(Number); }
		if (O.TryGetBoolField(TEXT("Stacks"), bFlag) && bFlag) { Op.MaxStacks = 9999; }   // 叠层不封顶
		if (O.TryGetNumberField(TEXT("StackCap"), Number)) { Op.MaxStacks = static_cast<int32>(Number); }
		if (O.TryGetNumberField(TEXT("AddStacks"), Number)) { Op.AddStacks = static_cast<int32>(Number); }
		if (O.TryGetBoolField(TEXT("UntilDisengaged"), bFlag) && bFlag) { Op.Flags |= EOpFlags::PersistToEnd; }
		const TArray<TSharedPtr<FJsonValue>>* Lines = nullptr;
		if (O.TryGetArrayField(TEXT("HpLine"), Lines)) { for (const TSharedPtr<FJsonValue>& L : *Lines) { Op.HpLines.Add(static_cast<float>(L->AsNumber())); } }
		if (O.TryGetBoolField(TEXT("UntilCasterNextTurn"), bFlag) && bFlag) { Op.Flags |= EOpFlags::UntilSourceTurn; }
		if (O.TryGetBoolField(TEXT("IgnoreDefense"), bFlag) && bFlag) { Op.Flags |= EOpFlags::IgnoreDefense; }
		if (O.TryGetBoolField(TEXT("Undispellable"), bFlag) && bFlag) { Op.Flags |= EOpFlags::Undispellable; }   // 不能被清除（如威压咆哮）
		if (O.TryGetNumberField(TEXT("DecayPerHit"), Number)) { Op.DecayPerHit = static_cast<float>(Number); }
		// 领域用：数值按触发那一下伤害的比例；数值每交战回合涨；几率每生效 N 次涨
		if (O.TryGetBoolField(TEXT("OfTriggerDamage"), bFlag) && bFlag) { Op.Source = EMagnitudeSource::PercentOfTriggerDamage; }
		if (O.TryGetNumberField(TEXT("GrowPerRound"), Number)) { Op.Growth = EValueGrowth::PerRound; Op.GrowthTarget = EGrowthTarget::Magnitude; Op.GrowthStep = static_cast<float>(Number); }
		if (O.TryGetNumberField(TEXT("ChanceGrowEvery"), Number))
		{
			Op.Growth = EValueGrowth::PerNTriggers;
			Op.GrowthTarget = EGrowthTarget::Probability;
			Op.GrowthEvery = FMath::Max(1, static_cast<int32>(Number));
			if (O.TryGetNumberField(TEXT("ChanceGrow"), Number)) { Op.GrowthStep = static_cast<float>(Number); }
			else { OutErrors.Add(Where + TEXT(" ChanceGrowEvery needs ChanceGrow")); }
		}
		// 触发器自己的几率（一掷定这一次全部）；没触发的回合几率涨、触发后清零
		if (O.TryGetNumberField(TEXT("TriggerChance"), Number)) { Op.TickChance = static_cast<float>(Number); }
		// 交战第几回合起 / 前几回合：和 If 同占条件位，要和别的条件一起写时用（如千创不朽庭）
		double FromRound = 0.0, UntilRound = 0.0;
		if (O.TryGetNumberField(TEXT("FromRound"), FromRound) && O.TryGetNumberField(TEXT("UntilRound"), UntilRound))
		{
			// 两个都写：合成一条「第 From ~ Until 回合」，只占一个条件位（如穷追猎场）
			FOpCondition* C = FreeCondSlot(Op);
			if (!C) { OutErrors.Add(Where + TEXT(" condition slots full (at most two)")); }
			else { C->Kind = EOpCondition::RoundBetween; C->Value = static_cast<float>(FMath::RoundToInt(FromRound) * 100 + FMath::RoundToInt(UntilRound)); }
		}
		else for (const TCHAR* Key : { TEXT("FromRound"), TEXT("UntilRound") })
		{
			if (!O.TryGetNumberField(Key, Number)) { continue; }
			FOpCondition* C = FreeCondSlot(Op);
			if (!C) { OutErrors.Add(Where + TEXT(" condition slots full (at most two)")); continue; }
			C->Kind = FCString::Strcmp(Key, TEXT("FromRound")) == 0 ? EOpCondition::RoundAtLeast : EOpCondition::RoundAtMost;
			C->Value = static_cast<float>(Number);
		}
		// 触发器每回合限一次；次数（普攻连几下、花掉几层）
		if (O.TryGetBoolField(TEXT("OncePerRound"), bFlag) && bFlag) { Op.CountUnit = ETriggerCountUnit::PerRound; }
		if (O.TryGetNumberField(TEXT("Times"), Number)) { Op.Count = static_cast<int32>(Number); }
		if (O.TryGetNumberField(TEXT("MissGrow"), Number)) { Op.Growth = EValueGrowth::PerMiss; Op.GrowthTarget = EGrowthTarget::Probability; Op.GrowthStep = static_cast<float>(Number); }
	}

	/**
	 * 一条指令（JSON 对象，键是英文，名单在 `CheckOpKeys`；认不出的键直接报错）。
	 * OnSuccess / OnTick / OnPicked 是成了之后的子指令，Then 是触发后的指令；都只套一层。
	 */
	bool ParseOp(const FJsonObject& O, const FString& Where, FEffectOp& Op, TArray<FString>& OutErrors, bool bAllowTrigger, bool bAllowSubOps = true)
	{
		const int32 Before = OutErrors.Num();
		CheckOpKeys(O, Where, OutErrors);
		ParseOpBasics(O, Where, Op, OutErrors);
		ParseOpConditions(O, Where, Op, OutErrors);
		ParseOpModifiers(O, Where, Op, OutErrors);
		for (const TCHAR* Key : { TEXT("OnSuccess"), TEXT("OnTick"), TEXT("OnPicked") })
		{
			const TArray<TSharedPtr<FJsonValue>>* Then = nullptr;
			if (!O.TryGetArrayField(Key, Then)) { continue; }
			if (!bAllowSubOps) { OutErrors.Add(FString::Printf(TEXT("%s sub-ops cannot contain %s"), *Where, Key)); continue; }
			for (int32 I = 0; I < Then->Num(); ++I)
			{
				FEffectOp Sub;
				ParseOp(*(*Then)[I]->AsObject(), FString::Printf(TEXT("%s %s #%d"), *Where, Key, I + 1), Sub, OutErrors, /*bAllowTrigger*/ false, /*bAllowSubOps*/ false);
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
				ParseOp(*(*Subs)[I]->AsObject(), FString::Printf(TEXT("%s after trigger #%d"), *Where, I + 1), Sub, OutErrors, /*bAllowTrigger*/ false, /*bAllowSubOps*/ true);   // 触发后的指令也能带「成了之后」（如千创不朽庭），但不能再套一层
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
			static const TSet<FString> KnownSkillKeys = { TEXT("Ops"), TEXT("Prepare"), TEXT("TargetCount"), TEXT("Note"), TEXT("NoBasicAttack") };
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
				if (O->TryGetNumberField(TEXT("Prepare"), Number)) { D.Prepare = static_cast<int32>(Number); }
				const TArray<TSharedPtr<FJsonValue>>* Count = nullptr;
				if (O->TryGetArrayField(TEXT("TargetCount"), Count) && Count->Num() == 2)
				{
					D.TargetsMin = static_cast<int32>((*Count)[0]->AsNumber());
					D.TargetsMax = static_cast<int32>((*Count)[1]->AsNumber());
				}
				else if (O->TryGetNumberField(TEXT("TargetCount"), Number)) { D.TargetsMin = D.TargetsMax = static_cast<int32>(Number); }
				if (D.TargetsMin < 1 || D.TargetsMax < D.TargetsMin) { OutErrors.Add(Where + TEXT(" TargetCount must be N or [min, max], at least 1")); }
				O->TryGetBoolField(TEXT("NoBasicAttack"), D.bNoBasicAttack);   // 装着就不能普攻（如千刃红莲阵）

				const TArray<TSharedPtr<FJsonValue>>* Ops = nullptr;
				if (O->TryGetArrayField(TEXT("Ops"), Ops))
				{
					for (int32 I = 0; I < Ops->Num(); ++I)
					{
						FEffectOp Op;
						ParseOp(*(*Ops)[I]->AsObject(), FString::Printf(TEXT("%s effect #%d"), *Where, I + 1), Op, OutErrors, /*bAllowTrigger*/ true);
						bool bAura = false;   // 领域的常驻效果
						if ((*Ops)[I]->AsObject()->TryGetBoolField(TEXT("DomainAura"), bAura) && bAura) { D.DomainAuraOps.Add(I); }
						D.Ops.Add(MoveTemp(Op));
					}
				}
				if (D.Ops.Num() == 0) { OutErrors.Add(Where + TEXT(" has no Ops")); }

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
					if (XWSignatureSkills::FindGodSkill(D.Id)) { continue; }   // 神赐术式
					if (IsBoonId(D.Id) || IsAffixId(D.Id)) { continue; }   // 恩赐、装备词条：不对术式表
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
				for (const FSignatureSkillDef& Sig : XWSignatureSkills::GetAll())   // 每条神赐术式、神赐领域也要有（可以只写待接）
				{
					if (Sig.IsReservedForPathway() && !Have.Contains(Sig.Id))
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

bool IsBoonId(FName Id)
{
	return Id.ToString().StartsWith(TEXT("Boon."));
}

bool IsAffixId(FName Id)
{
	return Id.ToString().StartsWith(TEXT("Affix."));
}

FString GetAffixText(FName Id)
{
	return XWText::Str(*(Id.ToString() + TEXT(".Text")));
}

float GetPassiveAttributeBonus(const FName* Slots, int32 Num, EAttribute Attribute)
{
	float Sum = 0.0f;
	for (int32 I = 0; I < Num; ++I)
	{
		if (const FPassiveCache* C = FindPassive(Slots[I])) { Sum += C->Attr[static_cast<int32>(Attribute)]; }
	}
	return Sum;
}

float GetPassiveDamageMultiplier(const FName* Slots, int32 Num, bool bDealt, EDamageFilter Kind, EDamageFilter Source)
{
	return GetPassiveDamageMultiplier(Slots, Num, bDealt, Kind, Source, [](const FOpCondition&) { return true; });
}

float GetPassiveDamageMultiplier(const FName* Slots, int32 Num, bool bDealt, EDamageFilter Kind, EDamageFilter Source, TFunctionRef<bool(const FOpCondition& Cond)> CondHolds)
{
	float Additive = 0.0f;
	const EEffectVerb Want = bDealt ? EEffectVerb::ModifyDamageDealt : EEffectVerb::ModifyDamageTaken;
	for (int32 I = 0; I < Num; ++I)
	{
		const FPassiveCache* C = FindPassive(Slots[I]);
		if (!C) { continue; }
		for (const FEffectOp& Op : C->DamageOps)
		{
			if (Op.Verb != Want || !DamageFilterMatches(Op.Filter, Kind, Source)) { continue; }
			if (Op.Cond[0].IsSet() && !CondHolds(Op.Cond[0])) { continue; }   // 写了条件的（装备词条）：这一下成立才算
			Additive += Op.Magnitude;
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
