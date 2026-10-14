// Copyright Epic Games, Inc. All Rights Reserved.

#include "Progress/PolicyContent.h"

#include "Core/XWData.h"
#include "Progress/ProgressTree.h"

namespace XWPolicy
{

namespace
{
	const TCHAR* PolicyFile = TEXT("Policies.json");

	TArray<FGovernmentDef>& GovStorage() { static TArray<FGovernmentDef> T; return T; }
	TArray<FPolicyCardDef>& CardStorage() { static TArray<FPolicyCardDef> T; return T; }
	bool& PolicyLoaded() { static bool b = false; return b; }

	template <typename TEnum>
	bool ParseEnumName(const FString& Text, int32 Count, const TCHAR* (*NameOf)(TEnum), TEnum& Out)
	{
		for (int32 Index = 0; Index < Count; ++Index)
		{
			if (Text == NameOf((TEnum)Index)) { Out = (TEnum)Index; return true; }
		}
		return false;
	}

	void ParseEffects(const FJsonObject& O, const TCHAR* Field, const FString& Where,
		TArray<FPolicyEffect>& Out, TArray<FString>& OutErrors)
	{
		const TArray<TSharedPtr<FJsonValue>>* List = nullptr;
		if (!O.TryGetArrayField(Field, List)) { return; }
		for (const TSharedPtr<FJsonValue>& V : *List)
		{
			const TSharedPtr<FJsonObject>* EO = nullptr;
			FString Type, Yield, ScaleBy;
			double Value = 0.0;
			FPolicyEffect E;
			if (!V->TryGetObject(EO) || !(*EO)->TryGetStringField(TEXT("type"), Type)
				|| !ParseEnumName<EPolicyEffectType>(Type, (int32)EPolicyEffectType::Num, &GetPolicyEffectTypeId, E.Type))
			{
				OutErrors.Add(FString::Printf(TEXT("%s %s has a bad type \"%s\""), *Where, Field, *Type));
				continue;
			}
			if ((*EO)->TryGetNumberField(TEXT("value"), Value)) { E.Value = (float)Value; }
			if ((*EO)->TryGetStringField(TEXT("yield"), Yield) && !Yield.IsEmpty()
				&& !ParseEnumName<EYieldType>(Yield, (int32)EYieldType::Num, &GetYieldId, E.Yield))
			{
				OutErrors.Add(FString::Printf(TEXT("%s %s has a bad yield \"%s\""), *Where, Field, *Yield));
			}
			if ((*EO)->TryGetStringField(TEXT("scaleBy"), ScaleBy)
				&& !ParseEnumName<EScalingAttribute>(ScaleBy, (int32)EScalingAttribute::Num, &GetScalingAttributeId, E.ScaleBy))
			{
				OutErrors.Add(FString::Printf(TEXT("%s %s has a bad scaleBy \"%s\""), *Where, Field, *ScaleBy));
			}
			Out.Add(E);
		}
	}

	/** 读 `Policies.json`（2026-09-26 起数据驱动，ER-6-10D D-3；原来写死在这个文件里，靠 Git 兜底） */
	void LoadPolicies(TArray<FString>& OutErrors)
	{
		TArray<FGovernmentDef> Govs;
		TArray<FPolicyCardDef> Cards;
		TSharedPtr<FJsonObject> Root;
		if (XWData::LoadJson(PolicyFile, Root, OutErrors))
		{
			const TArray<TSharedPtr<FJsonValue>>* List = nullptr;
			TSet<FName> Ids;

			if (Root->TryGetArrayField(TEXT("governments"), List))
			{
				for (int32 Index = 0; Index < List->Num(); ++Index)
				{
					const TSharedPtr<FJsonObject>* GO = nullptr;
					if (!(*List)[Index]->TryGetObject(GO)) { continue; }
					const FJsonObject& O = **GO;
					FGovernmentDef G;
					FString Text;
					O.TryGetStringField(TEXT("id"), Text);
					G.Id = FName(*Text);
					const FString Where = FString::Printf(TEXT("%s government \"%s\""), PolicyFile, *Text);
					const int32 Before = OutErrors.Num();
					if (Text.IsEmpty() || Ids.Contains(G.Id)) { OutErrors.Add(Where + TEXT(" id empty or duplicate")); }
					G.DisplayName = XWData::Text(TEXT("Governments"), G.Id.ToString(), TEXT("Name"), &OutErrors);
					double Number = 0.0;
					if (O.TryGetNumberField(TEXT("tier"), Number)) { G.Tier = (int32)Number; }
					G.CapitalLordTitle = XWData::Text(TEXT("Governments"), G.Id.ToString(), TEXT("CapitalLordTitle"));
					G.OtherLordTitle = XWData::Text(TEXT("Governments"), G.Id.ToString(), TEXT("OtherLordTitle"));
					ParseEffects(O, TEXT("capitalLordEffects"), Where, G.CapitalLordEffects, OutErrors);
					ParseEffects(O, TEXT("otherLordEffects"), Where, G.OtherLordEffects, OutErrors);
					if (O.TryGetStringField(TEXT("succession"), Text)
						&& !ParseEnumName<ESuccessionRule>(Text, (int32)ESuccessionRule::Num, &GetSuccessionRuleId, G.Succession))
					{
						OutErrors.Add(Where + FString::Printf(TEXT(" bad succession \"%s\""), *Text));
					}
					const TSharedPtr<FJsonObject>* Slots = nullptr;
					if (O.TryGetObjectField(TEXT("slots"), Slots))
					{
						for (int32 I = 0; I < (int32)EPolicySlotType::Num; ++I)
						{
							if ((*Slots)->TryGetNumberField(GetPolicySlotTypeId((EPolicySlotType)I), Number)) { G.SlotCounts[I] = (int32)Number; }
						}
					}
					G.Legacy = XWData::Text(TEXT("Governments"), G.Id.ToString(), TEXT("Legacy"));
					// 神权政体（E-3a）：只给神令槽，写明对应哪个 AI 政体；AI 政体只给王令 / 城令槽
					O.TryGetBoolField(TEXT("theocracy"), G.bTheocracy);
					if (O.TryGetStringField(TEXT("counterpart"), Text)) { G.Counterpart = FName(*Text); }
					if (G.bTheocracy && G.Counterpart.IsNone()) { OutErrors.Add(Where + TEXT(" a theocracy needs counterpart (the matching AI government)")); }
					for (int32 I = 0; I < (int32)EPolicySlotType::Num; ++I)
					{
						if (G.SlotCounts[I] > 0 && IsDecreeSlot((EPolicySlotType)I) != G.bTheocracy)
						{
							OutErrors.Add(Where + FString::Printf(TEXT(" bad slot \"%s\": a theocracy only has Agrarian / Learning / Mystic, an AI government only Royal / City"), GetPolicySlotTypeName((EPolicySlotType)I)));
						}
					}
					if (OutErrors.Num() == Before) { Ids.Add(G.Id); Govs.Add(MoveTemp(G)); }
				}
			}

			if (Root->TryGetArrayField(TEXT("cards"), List))
			{
				for (int32 Index = 0; Index < List->Num(); ++Index)
				{
					const TSharedPtr<FJsonObject>* CO = nullptr;
					if (!(*List)[Index]->TryGetObject(CO)) { continue; }
					const FJsonObject& O = **CO;
					FPolicyCardDef C;
					FString Text;
					O.TryGetStringField(TEXT("id"), Text);
					C.Id = FName(*Text);
					const FString Where = FString::Printf(TEXT("%s policy \"%s\""), PolicyFile, *Text);
					const int32 Before = OutErrors.Num();
					if (Text.IsEmpty() || Ids.Contains(C.Id)) { OutErrors.Add(Where + TEXT(" id empty or duplicate")); }
					C.DisplayName = XWData::Text(TEXT("Policies"), C.Id.ToString(), TEXT("Name"), &OutErrors);
					if (!O.TryGetStringField(TEXT("slot"), Text)
						|| !ParseEnumName<EPolicySlotType>(Text, (int32)EPolicySlotType::Num, &GetPolicySlotTypeId, C.Slot)
						|| IsDecreeSlot(C.Slot))
					{
						OutErrors.Add(Where + FString::Printf(TEXT(" slot must be Royal / City, got \"%s\""), *Text));
					}
					C.Effect = XWData::Text(TEXT("Policies"), C.Id.ToString(), TEXT("Effect"));
					ParseEffects(O, TEXT("effects"), Where, C.Effects, OutErrors);
					O.TryGetBoolField(TEXT("awaitingSystem"), C.bAwaitingSystem);
					double Number = 1.0;
					if (O.TryGetNumberField(TEXT("baseWeight"), Number)) { C.BaseWeight = (float)Number; }
					if (OutErrors.Num() == Before) { Ids.Add(C.Id); Cards.Add(MoveTemp(C)); }
				}
			}
		}

		for (const FGovernmentDef& G : Govs)   // 对应的 AI 政体要在表里、而且不是神权政体
		{
			if (!G.bTheocracy) { continue; }
			const FGovernmentDef* C = Govs.FindByPredicate([&G](const FGovernmentDef& X) { return X.Id == G.Counterpart; });
			if (!C || C->bTheocracy) { OutErrors.Add(FString::Printf(TEXT("%s theocracy \"%s\" counterpart \"%s\" is not an AI government in the table"), PolicyFile, *G.Id.ToString(), *G.Counterpart.ToString())); }
		}

		GovStorage() = MoveTemp(Govs);
		CardStorage() = MoveTemp(Cards);
		PolicyLoaded() = true;
	}

	FXWDataTableRegistrar GPolicyTable(TEXT("Policies"), [](TArray<FString>& OutErrors) { LoadPolicies(OutErrors); });
	FXWTextRefreshRegistrar GPolicyText([]()   // 切语言时重填显示文字（日语版 T-7）
	{
		for (FGovernmentDef& G : GovStorage())
		{
			const FString Id = G.Id.ToString();
			G.DisplayName = XWData::Text(TEXT("Governments"), Id, TEXT("Name"));
			G.CapitalLordTitle = XWData::Text(TEXT("Governments"), Id, TEXT("CapitalLordTitle"));
			G.OtherLordTitle = XWData::Text(TEXT("Governments"), Id, TEXT("OtherLordTitle"));
			G.Legacy = XWData::Text(TEXT("Governments"), Id, TEXT("Legacy"));
		}
		for (FPolicyCardDef& C : CardStorage())
		{
			C.DisplayName = XWData::Text(TEXT("Policies"), C.Id.ToString(), TEXT("Name"));
			C.Effect = XWData::Text(TEXT("Policies"), C.Id.ToString(), TEXT("Effect"));
		}
	});

	void EnsurePolicies()
	{
		if (PolicyLoaded()) { return; }
		TArray<FString> Errors;
		LoadPolicies(Errors);
		XWData::LogErrors(TEXT("Policies"), Errors);
	}
}

const TArray<FGovernmentDef>& GetGovernments()
{
	EnsurePolicies();
	return GovStorage();
}

const TArray<FPolicyCardDef>& GetPolicyCards()
{
	EnsurePolicies();
	return CardStorage();
}

const FGovernmentDef* FindGovernment(FName Id)
{
	static const TMap<FName, int32> Index = []()
	{
		TMap<FName, int32> Map;
		const TArray<FGovernmentDef>& All = GetGovernments();
		for (int32 i = 0; i < All.Num(); ++i)
		{
			Map.Add(All[i].Id, i);
		}
		return Map;
	}();

	const int32* Found = Index.Find(Id);
	return Found ? &GetGovernments()[*Found] : nullptr;
}

const FPolicyCardDef* FindCard(FName Id)
{
	static const TMap<FName, int32> Index = []()
	{
		TMap<FName, int32> Map;
		const TArray<FPolicyCardDef>& All = GetPolicyCards();
		for (int32 i = 0; i < All.Num(); ++i)
		{
			Map.Add(All[i].Id, i);
		}
		return Map;
	}();

	const int32* Found = Index.Find(Id);
	return Found ? &GetPolicyCards()[*Found] : nullptr;
}

} // namespace XWPolicy

// 登记给星位图的跨表校验（解耦 J5）：星位图不回头调政体
namespace
{
	bool GovernmentExistsForProgress(FName Id) { return XWPolicy::FindGovernment(Id) != nullptr; }
	bool PolicyCardExistsForProgress(FName Id) { return XWPolicy::FindCard(Id) != nullptr; }

	FXWUnlockTargetRegistrar GGovernmentUnlockTarget(EUnlockType::Government, &GovernmentExistsForProgress);
	FXWUnlockTargetRegistrar GPolicyCardUnlockTarget(EUnlockType::PolicyCard, &PolicyCardExistsForProgress);
}
