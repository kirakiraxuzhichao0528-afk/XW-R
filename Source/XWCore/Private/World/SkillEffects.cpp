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
		static const TSet<FString> Known = { TEXT("动作"), TEXT("目标"), TEXT("数值"), TEXT("回合"), TEXT("状态"), TEXT("属性"), TEXT("距离"),
			TEXT("伤害类型"), TEXT("策略"), TEXT("缩放"), TEXT("对抗"), TEXT("监听"), TEXT("触发后"),
			TEXT("几率"), TEXT("条件"), TEXT("成功后"), TEXT("每跳后"), TEXT("每跳几率"),
			TEXT("次数"), TEXT("到施法者下次行动前"), TEXT("无视防御"), TEXT("每受一次少"),
			TEXT("叠层"), TEXT("叠层上限"), TEXT("加几层"), TEXT("直到脱离交战"), TEXT("血线"),
			TEXT("百分比"), TEXT("没掷中也算次数"), TEXT("无视免伤"), TEXT("对挑中的人"),
			TEXT("挑人距离"), TEXT("只算本术式"), TEXT("只算带伤害的"),
			TEXT("二选一"), TEXT("不限次数"), TEXT("每下几率"), TEXT("攻击距离大于时才有效"), TEXT("术式"),
			TEXT("挑最低的"), TEXT("出手者是被伤害者"), TEXT("按力智较高"), TEXT("打随机敌人"), TEXT("打几个") };
		const int32 Before = OutErrors.Num();
		for (const TPair<FString, TSharedPtr<FJsonValue>>& F : O.Values)
		{
			if (!Known.Contains(F.Key)) { OutErrors.Add(FString::Printf(TEXT("%s 不认识的键「%s」"), *Where, *F.Key)); }
		}

		FString Text;
		if (!O.TryGetStringField(TEXT("动作"), Text) || !XWData::FindEnumByName(Text, &GetEffectVerbId, Op.Verb))
		{
			OutErrors.Add(FString::Printf(TEXT("%s 动作「%s」认不出（要写 GetEffectVerbName 的中文名，如「造成伤害」）"), *Where, *Text));
		}
		if (O.TryGetStringField(TEXT("目标"), Text) && !XWData::FindEnumByName(Text, &GetOpTargetId, Op.Target))
		{
			OutErrors.Add(FString::Printf(TEXT("%s 目标「%s」认不出（如「敌军单体」「我军群体」「自己」「攻击目标」「相邻」）"), *Where, *Text));
		}
		double Number = 0.0;
		if (O.TryGetNumberField(TEXT("数值"), Number)) { Op.Magnitude = (float)Number; }
		const TArray<TSharedPtr<FJsonValue>>* RateRange = nullptr;
		if (O.TryGetArrayField(TEXT("数值"), RateRange) && RateRange->Num() == 2)   // 区间：每次均匀掷（c5b）
		{
			Op.Magnitude = (float)(*RateRange)[0]->AsNumber();
			Op.MagnitudeMax = (float)(*RateRange)[1]->AsNumber();
		}
		if (O.TryGetNumberField(TEXT("回合"), Number)) { Op.Count = (int32)Number; }

		// Tag：状态名 / 属性名 / 距离种类，三选一
		int32 Tags = 0;
		if (O.TryGetStringField(TEXT("状态"), Text)) { Op.Tag = FName(*Text); ++Tags; }
		if (O.TryGetStringField(TEXT("属性"), Text))
		{
			EAttribute A;
			if (!XWData::FindEnumByName(Text, &GetAttributeId, A) && Text != TEXT("AllAttributes")) { OutErrors.Add(FString::Printf(TEXT("%s unknown attribute \"%s\" (Strength / Endurance / Intelligence / Agility / AllAttributes)"), *Where, *Text)); }
			Op.Tag = FName(*Text);   // 状态名就是属性 Id（日语版 T-1d）
			++Tags;
		}
		if (O.TryGetStringField(TEXT("距离"), Text))
		{
			if (Text == TEXT("AttackRange") || Text == TEXT("SkillRange")) { Op.Tag = FName(*Text); }
			else { OutErrors.Add(FString::Printf(TEXT("%s range \"%s\" must be AttackRange or SkillRange"), *Where, *Text)); }
			++Tags;
		}
		if (Tags > 1) { OutErrors.Add(Where + TEXT(" 状态 / 属性 / 距离只能写一个")); }

		if (O.TryGetStringField(TEXT("伤害类型"), Text) && !XWData::FindEnumByName(Text, &GetDamageFilterId, Op.Filter))
		{
			OutErrors.Add(FString::Printf(TEXT("%s 伤害类型「%s」认不出（全部 / 普攻 / 主动术式 / 追击术式 / 攻击 / 策略 / 持续伤害）"), *Where, *Text));
		}
		bool bFlag = false;
		if (O.TryGetBoolField(TEXT("策略"), bFlag) && bFlag) { Op.Flags |= EOpFlags::IsStrategy; }
		if (O.TryGetStringField(TEXT("缩放"), Text) && !XWData::FindEnumByName(Text, &GetScalingAttributeId, Op.Scaling))
		{
			OutErrors.Add(FString::Printf(TEXT("%s 缩放「%s」认不出（力量 / 耐力 / 智力 / 敏捷）"), *Where, *Text));
		}
		O.TryGetBoolField(TEXT("对抗"), Op.bContested);
		if (Op.bContested && Op.Scaling == EScalingAttribute::None) { OutErrors.Add(Where + TEXT(" 写了对抗但没写缩放")); }

		if (O.TryGetStringField(TEXT("监听"), Text))
		{
			EBattleEvent Event;
			if (!XWData::FindEnumByName(Text, &GetBattleEventId, Event)) { OutErrors.Add(FString::Printf(TEXT("%s 监听「%s」认不出（如「普攻完成」「伤害之后」）"), *Where, *Text)); }
			else { Op.ListenEvent = (uint8)Event; }
		}
		// ER-6-11g c2：几率 / 条件（占指令的两个条件位）、每跳几率
		auto FreeCond = [&Op]() -> FOpCondition* { return !Op.Cond[0].IsSet() ? &Op.Cond[0] : !Op.Cond[1].IsSet() ? &Op.Cond[1] : nullptr; };
		if (O.TryGetNumberField(TEXT("几率"), Number))
		{
			FOpCondition* C = FreeCond();
			if (!C) { OutErrors.Add(Where + TEXT(" 条件位满了（最多两个）")); }
			else { C->Kind = EOpCondition::Chance; C->Value = (float)Number; }
		}
		const TSharedPtr<FJsonObject>* CondObj = nullptr;
		if (O.TryGetObjectField(TEXT("条件"), CondObj))
		{
			// {"状态":"燃烧","本术式":true,"取反":true}：目标身上有（没有）这个状态；{"伤害":"普攻"}：触发它的那一下是这类伤害（ER-6-11g c3a）
			static const TSet<FString> CondKeys = { TEXT("状态"), TEXT("本术式"), TEXT("取反"), TEXT("伤害"), TEXT("还没触发过"), TEXT("第几下"), TEXT("目标是"),
				TEXT("交战第几回合起"), TEXT("交战前几回合"), TEXT("目标神性低于"), TEXT("目标神性不低于"), TEXT("每第几次"), TEXT("伤害来源距离不超过"),
				TEXT("本次被打中至少"), TEXT("分支"), TEXT("攻击距离大于"), TEXT("连环目标智力低于自己"), TEXT("连环目标处于") };
			for (const TPair<FString, TSharedPtr<FJsonValue>>& F : (*CondObj)->Values)
			{
				if (!CondKeys.Contains(F.Key)) { OutErrors.Add(FString::Printf(TEXT("%s 条件里不认识的键「%s」"), *Where, *F.Key)); }
			}
			FOpCondition* C = FreeCond();
			FString StatusName, HitName;
			EDamageFilter HitKind;
			bool bNotYet = false;
			double Nth = 0.0;
			FString Side;
			if (!C) { OutErrors.Add(Where + TEXT(" 条件位满了（最多两个）")); }
			else if ((*CondObj)->TryGetNumberField(TEXT("交战第几回合起"), Nth)) { C->Kind = EOpCondition::RoundAtLeast; C->Value = (float)Nth; }   // c5b
			else if ((*CondObj)->TryGetNumberField(TEXT("每第几次"), Nth)) { C->Kind = EOpCondition::EveryNth; C->Value = (float)Nth; }   // c5c
			else if ((*CondObj)->TryGetNumberField(TEXT("本次被打中至少"), Nth)) { C->Kind = EOpCondition::HitThisCastAtLeast; C->Value = (float)Nth; }   // c6
			else if ((*CondObj)->TryGetNumberField(TEXT("分支"), Nth)) { C->Kind = EOpCondition::BranchIs; C->Value = (float)Nth; }
			else if ((*CondObj)->TryGetNumberField(TEXT("攻击距离大于"), Nth)) { C->Kind = EOpCondition::AttackRangeAbove; C->Value = (float)Nth; (*CondObj)->TryGetBoolField(TEXT("取反"), C->bNegate); }
			else if ((*CondObj)->TryGetBoolField(TEXT("连环目标智力低于自己"), bNotYet) && bNotYet) { C->Kind = EOpCondition::ChosenIntLower; }
			else if ((*CondObj)->TryGetStringField(TEXT("连环目标处于"), Side)) { C->Kind = EOpCondition::ChosenHasStatus; C->Tag = FName(*Side); }
			else if ((*CondObj)->TryGetNumberField(TEXT("伤害来源距离不超过"), Nth)) { C->Kind = EOpCondition::SourceWithin; C->Value = (float)Nth; }
			else if ((*CondObj)->TryGetNumberField(TEXT("交战前几回合"), Nth)) { C->Kind = EOpCondition::RoundAtMost; C->Value = (float)Nth; }
			else if ((*CondObj)->TryGetNumberField(TEXT("目标神性低于"), Nth)) { C->Kind = EOpCondition::TroopsBelowRatio; C->Value = (float)Nth; }
			else if ((*CondObj)->TryGetNumberField(TEXT("目标神性不低于"), Nth)) { C->Kind = EOpCondition::TroopsBelowRatio; C->Value = (float)Nth; C->bNegate = true; }
			else if ((*CondObj)->TryGetNumberField(TEXT("第几下"), Nth))
			{
				C->Kind = EOpCondition::RepeatIs;   // 随机挑人的第几下（c5a）
				C->Value = (float)Nth;
			}
			else if ((*CondObj)->TryGetStringField(TEXT("目标是"), Side))
			{
				if (Side != TEXT("Enemy") && Side != TEXT("Ally")) { OutErrors.Add(FString::Printf(TEXT("%s condition target side must be Enemy or Ally, got \"%s\""), *Where, *Side)); }
				C->Kind = EOpCondition::TargetIsEnemy;   // 目标是敌人 / 友方（c5a）
				C->bNegate = Side == TEXT("Ally");
			}
			else if ((*CondObj)->TryGetBoolField(TEXT("还没触发过"), bNotYet))
			{
				// 这个触发器还没触发过（true）/ 已经触发过（false）（千疮铁骨的第一次受伤；ER-6-11g c3c）
				C->Kind = EOpCondition::CumulativeCount;
				C->Value = 1.0f;
				C->bNegate = bNotYet;
			}
			else if ((*CondObj)->TryGetStringField(TEXT("伤害"), HitName))
			{
				if (!XWData::FindEnumByName(HitName, &GetDamageFilterId, HitKind)) { OutErrors.Add(FString::Printf(TEXT("%s 条件的伤害「%s」认不出"), *Where, *HitName)); }
				C->Kind = EOpCondition::TriggerDamageIs;
				C->Tag = FName(*HitName);
				(*CondObj)->TryGetBoolField(TEXT("取反"), C->bNegate);
			}
			else if (!(*CondObj)->TryGetStringField(TEXT("状态"), StatusName)) { OutErrors.Add(Where + TEXT(" 条件要写「状态」或「伤害」")); }
			else
			{
				C->Kind = EOpCondition::TargetHasStatus;
				C->Tag = FName(*StatusName);
				(*CondObj)->TryGetBoolField(TEXT("本术式"), C->bSameSkill);
				(*CondObj)->TryGetBoolField(TEXT("取反"), C->bNegate);
			}
		}
		if (O.TryGetNumberField(TEXT("每跳几率"), Number)) { Op.TickChance = (float)Number; }
		if (O.TryGetNumberField(TEXT("次数"), Number)) { Op.Uses = (int32)Number; }   // 最多触发几次 / 免几次 / 作用几下（ER-6-11g c3a；c3c 起存 Uses）
		const TArray<TSharedPtr<FJsonValue>>* UsesRange = nullptr;
		if (O.TryGetArrayField(TEXT("次数"), UsesRange) && UsesRange->Num() == 2)   // [最少, 最多]：掷骰（c4）
		{
			Op.Uses = (int32)(*UsesRange)[0]->AsNumber();
			Op.UsesMax = (int32)(*UsesRange)[1]->AsNumber();
		}
		if (O.TryGetBoolField(TEXT("百分比"), bFlag) && bFlag) { Op.Source = EMagnitudeSource::PercentOfAttribute; }   // 目标自己那一项的百分比（c4）
		if (O.TryGetBoolField(TEXT("没掷中也算次数"), bFlag) && bFlag) { Op.Flags |= EOpFlags::CountMisses; }
		if (O.TryGetBoolField(TEXT("无视免伤"), bFlag) && bFlag) { Op.Flags |= EOpFlags::IgnoreEvasion; }   // 这一下不吃规避（c5a）
		if (O.TryGetNumberField(TEXT("挑人距离"), Number)) { Op.PickRange = (int32)Number; }   // c5b
		if (O.TryGetBoolField(TEXT("只算本术式"), bFlag) && bFlag) { Op.Flags |= EOpFlags::SameSkillOnly; }
		if (O.TryGetBoolField(TEXT("只算带伤害的"), bFlag) && bFlag) { Op.Flags |= EOpFlags::DamageSkillsOnly; }
		// c6
		if (O.TryGetBoolField(TEXT("二选一"), bFlag) && bFlag) { Op.Flags |= EOpFlags::TwoBranches; }
		if (O.TryGetBoolField(TEXT("不限次数"), bFlag) && bFlag) { Op.Uses = -1; }
		if (O.TryGetNumberField(TEXT("每下几率"), Number)) { Op.TickChance = (float)Number; }
		if (O.TryGetNumberField(TEXT("攻击距离大于时才有效"), Number)) { Op.PickRange = (int32)Number; }
		if (O.TryGetStringField(TEXT("术式"), Text)) { Op.Tag = FName(*Text); }   // 发动术式：写 Id
		if (O.TryGetBoolField(TEXT("挑最低的"), bFlag) && bFlag) { Op.MaxStacks |= 1; }   // 让友方出手的模式位（存在 MaxStacks）
		if (O.TryGetBoolField(TEXT("出手者是被伤害者"), bFlag) && bFlag) { Op.MaxStacks |= 2; }
		if (O.TryGetBoolField(TEXT("按力智较高"), bFlag) && bFlag) { Op.MaxStacks |= 4; }
		if (O.TryGetBoolField(TEXT("打随机敌人"), bFlag) && bFlag) { Op.MaxStacks |= 8; }
		if (O.TryGetNumberField(TEXT("打几个"), Number)) { Op.Uses = (int32)Number; }
		if (O.TryGetBoolField(TEXT("叠层"), bFlag) && bFlag) { Op.MaxStacks = 9999; }   // 叠层不封顶（c3c）
		if (O.TryGetNumberField(TEXT("叠层上限"), Number)) { Op.MaxStacks = (int32)Number; }
		if (O.TryGetNumberField(TEXT("加几层"), Number)) { Op.AddStacks = (int32)Number; }
		if (O.TryGetBoolField(TEXT("直到脱离交战"), bFlag) && bFlag) { Op.Flags |= EOpFlags::PersistToEnd; }
		const TArray<TSharedPtr<FJsonValue>>* Lines = nullptr;
		if (O.TryGetArrayField(TEXT("血线"), Lines)) { for (const TSharedPtr<FJsonValue>& L : *Lines) { Op.HpLines.Add((float)L->AsNumber()); } }
		if (O.TryGetBoolField(TEXT("到施法者下次行动前"), bFlag) && bFlag) { Op.Flags |= EOpFlags::UntilSourceTurn; }
		if (O.TryGetBoolField(TEXT("无视防御"), bFlag) && bFlag) { Op.Flags |= EOpFlags::IgnoreDefense; }
		if (O.TryGetNumberField(TEXT("每受一次少"), Number)) { Op.DecayPerHit = (float)Number; }   // ER-6-11g c3b
		for (const TCHAR* Key : { TEXT("成功后"), TEXT("每跳后"), TEXT("对挑中的人") })
		{
			const TArray<TSharedPtr<FJsonValue>>* Then = nullptr;
			if (!O.TryGetArrayField(Key, Then)) { continue; }
			if (!bAllowTrigger) { OutErrors.Add(FString::Printf(TEXT("%s 子指令里不能再写%s"), *Where, Key)); continue; }
			for (int32 I = 0; I < Then->Num(); ++I)
			{
				FEffectOp Sub;
				ParseOp(*(*Then)[I]->AsObject(), FString::Printf(TEXT("%s %s第 %d 条"), *Where, Key, I + 1), Sub, OutErrors, /*bAllowTrigger*/ false);
				Op.SubOps.Add(MoveTemp(Sub));
			}
		}

		const TArray<TSharedPtr<FJsonValue>>* Subs = nullptr;
		if (O.TryGetArrayField(TEXT("触发后"), Subs))
		{
			if (!bAllowTrigger) { OutErrors.Add(Where + TEXT(" 触发器里不能再挂触发器")); }
			for (int32 I = 0; I < Subs->Num(); ++I)
			{
				FEffectOp Sub;
				ParseOp(*(*Subs)[I]->AsObject(), FString::Printf(TEXT("%s 触发后第 %d 条"), *Where, I + 1), Sub, OutErrors, /*bAllowTrigger*/ false);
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
			static const TSet<FString> KnownSkillKeys = { TEXT("效果"), TEXT("准备"), TEXT("目标数"), TEXT("待接"), TEXT("攻城忽视"), TEXT("备注"), TEXT("不能普攻") };
			for (const TPair<FString, TSharedPtr<FJsonValue>>& Entry : Root->Values)
			{
				if (Entry.Key.StartsWith(TEXT("#"))) { continue; }   // 「#说明」之类的注释键
				const TSharedPtr<FJsonObject> O = Entry.Value->AsObject();
				const FString Where = FString::Printf(TEXT("%s「%s」"), File, *Entry.Key);
				if (!O.IsValid()) { OutErrors.Add(Where + TEXT(" 不是对象")); continue; }
				const int32 Before = OutErrors.Num();
				for (const TPair<FString, TSharedPtr<FJsonValue>>& F : O->Values)
				{
					if (!KnownSkillKeys.Contains(F.Key)) { OutErrors.Add(FString::Printf(TEXT("%s 不认识的键「%s」"), *Where, *F.Key)); }
				}

				FSkillEffectDef D;
				D.Id = FName(*Entry.Key);
				double Number = 0.0;
				if (O->TryGetNumberField(TEXT("准备"), Number)) { D.Prepare = (int32)Number; }
				const TArray<TSharedPtr<FJsonValue>>* Count = nullptr;
				if (O->TryGetArrayField(TEXT("目标数"), Count) && Count->Num() == 2)
				{
					D.TargetsMin = (int32)(*Count)[0]->AsNumber();
					D.TargetsMax = (int32)(*Count)[1]->AsNumber();
				}
				else if (O->TryGetNumberField(TEXT("目标数"), Number)) { D.TargetsMin = D.TargetsMax = (int32)Number; }
				if (D.TargetsMin < 1 || D.TargetsMax < D.TargetsMin) { OutErrors.Add(Where + TEXT(" 目标数要写 N 或 [最少, 最多]，且至少 1")); }
				O->TryGetStringField(TEXT("待接"), D.Pending);
				if (O->TryGetNumberField(TEXT("攻城忽视"), Number)) { D.SiegeIgnorePercent = (float)Number; }
				O->TryGetBoolField(TEXT("不能普攻"), D.bNoBasicAttack);   // 装着就不能普攻（千刃红莲阵；c5c）

				const TArray<TSharedPtr<FJsonValue>>* Ops = nullptr;
				if (O->TryGetArrayField(TEXT("效果"), Ops))
				{
					for (int32 I = 0; I < Ops->Num(); ++I)
					{
						FEffectOp Op;
						ParseOp(*(*Ops)[I]->AsObject(), FString::Printf(TEXT("%s 效果第 %d 条"), *Where, I + 1), Op, OutErrors, /*bAllowTrigger*/ true);
						D.Ops.Add(MoveTemp(Op));
					}
				}
				if (D.Ops.Num() == 0 && D.Pending.IsEmpty() && D.SiegeIgnorePercent <= 0.0f) { OutErrors.Add(Where + TEXT(" 没有效果，也没写待接")); }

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
			XWData::RegisterCheck(TEXT("SkillEffects 引用"), [](TArray<FString>& OutErrors)
			{
				PassiveCacheBuilt() = false;   // 术式表或效果表重读过，被动缓存作废
				TSet<FName> Have;
				for (const FSkillEffectDef& D : GetAll())
				{
					Have.Add(D.Id);
					if (XWSignatureSkills::FindGodSkill(D.Id)) { continue; }   // 神赐术式（ER-6-11g c1）
					const FNeutralSkillDef* Skill = XWNeutralSkills::Find(D.Id);
					if (!Skill) { OutErrors.Add(FString::Printf(TEXT("%s「%s」不在 NeutralSkills.csv 里，也不是神赐术式"), File, *D.Id.ToString())); }
					else if (!Skill->IsConverted()) { OutErrors.Add(FString::Printf(TEXT("%s「%s」（%s）在 csv 里还没换算"), File, *D.Id.ToString(), *Skill->Name)); }
				}
				for (const FNeutralSkillDef& Skill : XWNeutralSkills::GetAll())
				{
					if (Skill.IsConverted() && !Have.Contains(Skill.Id))
					{
						OutErrors.Add(FString::Printf(TEXT("%s 缺「%s」（%s）的效果"), File, *Skill.Name, *Skill.Id.ToString()));
					}
				}
				for (const FSignatureSkillDef& Sig : XWSignatureSkills::GetAll())   // 每条神赐术式也要有（可以只写待接）
				{
					if (Sig.IsReservedForPathway() && Sig.Kind != ESkillKind::Domain && !Have.Contains(Sig.Id))
					{
						OutErrors.Add(FString::Printf(TEXT("%s 缺神赐术式「%s」（%s）的效果"), File, *Sig.Name, *Sig.Id.ToString()));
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
		Op.TickChance *= Ratio;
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
