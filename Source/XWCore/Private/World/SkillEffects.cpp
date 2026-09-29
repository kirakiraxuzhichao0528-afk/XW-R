// Copyright Epic Games, Inc. All Rights Reserved.

#include "World/SkillEffects.h"

#include "Core/XWData.h"
#include "Dom/JsonObject.h"
#include "Entity/AttributeTypes.h"
#include "Entity/StatusTable.h"
#include "World/BattleEffects.h"
#include "World/NeutralSkillPool.h"

namespace XWSkillEffects
{

namespace
{
	const TCHAR* File = TEXT("SkillEffects.json");

	TArray<FSkillEffectDef>& Storage() { static TArray<FSkillEffectDef> Table; return Table; }
	bool& Loaded() { static bool b = false; return b; }

	/**
	 * 一条指令。键全是中文：
	 *   动作 · 目标 · 数值 · 回合 · 状态 · 属性 · 距离 · 伤害类型 · 策略 · 缩放 · 对抗 · 监听 · 触发后
	 * 认不出的键直接报错（挡手滑写错的键名）。
	 */
	bool ParseOp(const FJsonObject& O, const FString& Where, FEffectOp& Op, TArray<FString>& OutErrors, bool bAllowTrigger)
	{
		static const TSet<FString> Known = { TEXT("动作"), TEXT("目标"), TEXT("数值"), TEXT("回合"), TEXT("状态"), TEXT("属性"), TEXT("距离"),
			TEXT("伤害类型"), TEXT("策略"), TEXT("缩放"), TEXT("对抗"), TEXT("监听"), TEXT("触发后") };
		const int32 Before = OutErrors.Num();
		for (const TPair<FString, TSharedPtr<FJsonValue>>& F : O.Values)
		{
			if (!Known.Contains(F.Key)) { OutErrors.Add(FString::Printf(TEXT("%s 不认识的键「%s」"), *Where, *F.Key)); }
		}

		FString Text;
		if (!O.TryGetStringField(TEXT("动作"), Text) || !XWData::FindEnumByName(Text, &GetEffectVerbName, Op.Verb))
		{
			OutErrors.Add(FString::Printf(TEXT("%s 动作「%s」认不出（要写 GetEffectVerbName 的中文名，如「造成伤害」）"), *Where, *Text));
		}
		if (O.TryGetStringField(TEXT("目标"), Text) && !XWData::FindEnumByName(Text, &GetOpTargetName, Op.Target))
		{
			OutErrors.Add(FString::Printf(TEXT("%s 目标「%s」认不出（如「敌军单体」「我军群体」「自己」「攻击目标」「相邻」）"), *Where, *Text));
		}
		double Number = 0.0;
		if (O.TryGetNumberField(TEXT("数值"), Number)) { Op.Magnitude = (float)Number; }
		if (O.TryGetNumberField(TEXT("回合"), Number)) { Op.Count = (int32)Number; }

		// Tag：状态名 / 属性名 / 距离种类，三选一
		int32 Tags = 0;
		if (O.TryGetStringField(TEXT("状态"), Text)) { Op.Tag = FName(*Text); ++Tags; }
		if (O.TryGetStringField(TEXT("属性"), Text))
		{
			EAttribute A;
			if (!XWData::FindEnumByName(Text, &GetAttributeName, A)) { OutErrors.Add(FString::Printf(TEXT("%s 属性「%s」认不出"), *Where, *Text)); }
			Op.Tag = FName(*Text);
			++Tags;
		}
		if (O.TryGetStringField(TEXT("距离"), Text))
		{
			if (Text == TEXT("攻击距离")) { Op.Tag = TEXT("AttackRange"); }
			else if (Text == TEXT("术式距离")) { Op.Tag = TEXT("SkillRange"); }
			else { OutErrors.Add(FString::Printf(TEXT("%s 距离「%s」只能写「攻击距离」或「术式距离」"), *Where, *Text)); }
			++Tags;
		}
		if (Tags > 1) { OutErrors.Add(Where + TEXT(" 状态 / 属性 / 距离只能写一个")); }

		if (O.TryGetStringField(TEXT("伤害类型"), Text) && !XWData::FindEnumByName(Text, &GetDamageFilterName, Op.Filter))
		{
			OutErrors.Add(FString::Printf(TEXT("%s 伤害类型「%s」认不出（全部 / 普攻 / 主动术式 / 追击术式 / 攻击 / 策略 / 持续伤害）"), *Where, *Text));
		}
		bool bFlag = false;
		if (O.TryGetBoolField(TEXT("策略"), bFlag) && bFlag) { Op.Flags |= EOpFlags::IsStrategy; }
		if (O.TryGetStringField(TEXT("缩放"), Text) && !XWData::FindEnumByName(Text, &GetScalingAttributeName, Op.Scaling))
		{
			OutErrors.Add(FString::Printf(TEXT("%s 缩放「%s」认不出（力量 / 耐力 / 智力 / 敏捷）"), *Where, *Text));
		}
		O.TryGetBoolField(TEXT("对抗"), Op.bContested);
		if (Op.bContested && Op.Scaling == EScalingAttribute::None) { OutErrors.Add(Where + TEXT(" 写了对抗但没写缩放")); }

		if (O.TryGetStringField(TEXT("监听"), Text))
		{
			EBattleEvent Event;
			if (!XWData::FindEnumByName(Text, &GetBattleEventName, Event)) { OutErrors.Add(FString::Printf(TEXT("%s 监听「%s」认不出（如「普攻完成」「伤害之后」）"), *Where, *Text)); }
			else { Op.ListenEvent = (uint8)Event; }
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
			static const TSet<FString> KnownSkillKeys = { TEXT("效果"), TEXT("准备"), TEXT("目标数"), TEXT("相邻"), TEXT("待接"), TEXT("备注") };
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
				O->TryGetBoolField(TEXT("相邻"), D.bAdjacent);
				O->TryGetStringField(TEXT("待接"), D.Pending);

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
				if (D.Ops.Num() == 0 && D.Pending.IsEmpty()) { OutErrors.Add(Where + TEXT(" 没有效果，也没写待接")); }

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
	}

	FXWDataTableRegistrar GTable(TEXT("SkillEffects"), [](TArray<FString>& OutErrors) { Load(OutErrors); });

	/** 跨表：json 的每个 Id 都是已换算的中立术式；已换算的每一条都要有 json */
	struct FCheck
	{
		FCheck()
		{
			XWData::RegisterCheck(TEXT("SkillEffects 引用"), [](TArray<FString>& OutErrors)
			{
				TSet<FName> Have;
				for (const FSkillEffectDef& D : GetAll())
				{
					Have.Add(D.Id);
					const FNeutralSkillDef* Skill = XWNeutralSkills::Find(D.Id);
					if (!Skill) { OutErrors.Add(FString::Printf(TEXT("%s「%s」不在 NeutralSkills.csv 里"), File, *D.Id.ToString())); }
					else if (!Skill->IsConverted()) { OutErrors.Add(FString::Printf(TEXT("%s「%s」（%s）在 csv 里还没换算"), File, *D.Id.ToString(), *Skill->Name)); }
				}
				for (const FNeutralSkillDef& Skill : XWNeutralSkills::GetAll())
				{
					if (Skill.IsConverted() && !Have.Contains(Skill.Id))
					{
						OutErrors.Add(FString::Printf(TEXT("%s 缺「%s」（%s）的效果"), File, *Skill.Name, *Skill.Id.ToString()));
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

} // namespace XWSkillEffects
