// Copyright Epic Games, Inc. All Rights Reserved.

#include "World/Decrees.h"

#include "Core/XWData.h"
#include "Entity/CityRegistry.h"
#include "Entity/EntityRegistry.h"
#include "Progress/ProgressTree.h"
#include "World/CombatStats.h"
#include "World/Creeds.h"
#include "World/XWWorld.h"
#include "Core/XWText.h"

const TCHAR* GetDecreeScaleName(EDecreeScale Scale)
{
	switch (Scale)
	{
	case EDecreeScale::Strength:     return XWText::Ptr(TEXT("Enum.EDecreeScale.Strength"));
	case EDecreeScale::Endurance:    return XWText::Ptr(TEXT("Enum.EDecreeScale.Endurance"));
	case EDecreeScale::Intelligence: return XWText::Ptr(TEXT("Enum.EDecreeScale.Intelligence"));
	case EDecreeScale::Average:      return XWText::Ptr(TEXT("Enum.EDecreeScale.Average"));
	default:                         return TEXT("?");
	}
}

/** 英文 Id（日语版 T-1a）：数据表、JSON 里认这个；显示名用 GetDecreeScaleName */
const TCHAR* GetDecreeScaleId(EDecreeScale Value)
{
	switch (Value)
	{
	case EDecreeScale::Strength: return TEXT("Strength");
	case EDecreeScale::Endurance: return TEXT("Endurance");
	case EDecreeScale::Intelligence: return TEXT("Intelligence");
	case EDecreeScale::Average: return TEXT("Average");
	default: return TEXT("?");
	}
}

namespace XWDecrees
{

namespace
{
	const TCHAR* File = TEXT("DivineDecrees.csv");

	/** 神令自己的效果名（规则在用到它的系统里）；信条已接的效果名另由 `XWCreeds::IsKnownEffect` 认 */
	const TArray<FName>& OwnEffects()
	{
		static const TArray<FName> Names = {
			TEXT("CapitalDivinity"), TEXT("BelieverProduction"), TEXT("BelieverDivinity"), TEXT("RitualCostPercent"),
			TEXT("OracleDeadlineBonus"), TEXT("OracleRewardPercent"), TEXT("AbilityCooldownDelta") };
		return Names;
	}

	/** 信条里只经 `GetEffect(FEntityRegistry&)` 读的效果（生产队列那里没有 World），神令接不进去 */
	bool IsEntitiesOnlyEffect(FName Effect) { return Effect == FName(TEXT("BuildingCostPercent")); }

	TArray<FDecreeDef>& Storage() { static TArray<FDecreeDef> Table; return Table; }
	bool& Loaded() { static bool b = false; return b; }

	void Load(TArray<FString>& OutErrors)
	{
		static const TArray<FString> Required = { TEXT("Id"), TEXT("Category"), TEXT("Effect"), TEXT("Value"), TEXT("ScaleBy") };

		TArray<FDecreeDef> Out;
		FXWCsvTable T;
		XWData::LoadCsv(File, Required, T, OutErrors);

		TSet<FName> Ids;
		TSet<FString> Names;
		for (int32 Row = 0; Row < T.Rows.Num(); ++Row)
		{
			const int32 Before = OutErrors.Num();
			FDecreeDef D;
			D.Id = XWData::ParseIdCell(T, Row, TEXT("Id"));
			D.Name = XWData::Text(TEXT("DivineDecrees"), D.Id.ToString(), TEXT("Name"), &OutErrors);
			D.Text = XWData::Text(TEXT("DivineDecrees"), D.Id.ToString(), TEXT("Text"));
			XWData::ParseEnumCell(T, Row, TEXT("Category"), &GetPolicySlotTypeId, D.Category, OutErrors);
			XWData::ParseEnumCell(T, Row, TEXT("ScaleBy"), &GetDecreeScaleId, D.ScaleBy, OutErrors);
			TArray<FString> EffectCells, ValueCells;
			T.Get(Row, T.FindColumn(TEXT("Effect"))).ParseIntoArray(EffectCells, TEXT("|"), true);
			T.Get(Row, T.FindColumn(TEXT("Value"))).ParseIntoArray(ValueCells, TEXT("|"), true);
			if (EffectCells.Num() == 0 || EffectCells.Num() != ValueCells.Num())
			{
				OutErrors.Add(T.Where(Row, TEXT("Value")) + TEXT(" Effect must not be empty and the value count must match Effect (separated by |)"));
				continue;
			}
			for (int32 i = 0; i < EffectCells.Num(); ++i)
			{
				const FName E(*EffectCells[i].TrimStartAndEnd());
				const FString V = ValueCells[i].TrimStartAndEnd();
				if (!V.IsNumeric()) { OutErrors.Add(T.Where(Row, TEXT("Value")) + FString::Printf(TEXT(" \"%s\" is not a number"), *V)); break; }
				if (!(OwnEffects().Contains(E) || (XWCreeds::IsKnownEffect(E) && !IsEntitiesOnlyEffect(E))))
				{
					OutErrors.Add(T.Where(Row, TEXT("Effect")) + FString::Printf(TEXT(" unknown effect \"%s\""), *E.ToString()));
					break;
				}
				D.Effects.Add(E);
				D.Values.Add(FCString::Atof(*V));
			}
			if (OutErrors.Num() != Before) { continue; }
			if (!IsDecreeSlot(D.Category)) { OutErrors.Add(T.Where(Row, TEXT("Category")) + TEXT(" must be Agrarian / Learning / Mystic")); continue; }
			if (D.Id.IsNone() || Ids.Contains(D.Id)) { OutErrors.Add(T.Where(Row, TEXT("Id")) + TEXT(" empty or duplicate")); continue; }
			if (D.Name.IsEmpty() || Names.Contains(D.Name)) { OutErrors.Add(T.Where(Row, TEXT("Name")) + TEXT(" empty or duplicate")); continue; }
			Ids.Add(D.Id);
			Names.Add(D.Name);
			Out.Add(MoveTemp(D));
		}

		Storage() = MoveTemp(Out);
		Loaded() = true;
	}

	FXWDataTableRegistrar GTable(TEXT("DivineDecrees"), [](TArray<FString>& OutErrors) { Load(OutErrors); });
	FXWTextRefreshRegistrar GText([]() { for (FDecreeDef& D : Storage()) { D.Name = XWData::Text(TEXT("DivineDecrees"), D.Id.ToString(), TEXT("Name")); D.Text = XWData::Text(TEXT("DivineDecrees"), D.Id.ToString(), TEXT("Text")); } });   // 切语言时重填显示文字（日语版 T-7）

	/** 这个文明插着神令没有（AI 文明一张都没有，早退，不去找主角） */
	bool HasAnyDecree(const FCivilization& Civ)
	{
		for (const FPolicySlot& Slot : Civ.Policies.Slots) { if (IsDecreeSlot(Slot.Type) && !Slot.Card.IsNone()) { return true; } }
		return false;
	}

	const FPerson* FindProtagonistOf(const FXWWorld& World, FCivilizationHandle Civ)
	{
		const FPerson* Found = nullptr;
		World.GetEntities().ForEachPerson([&Found, Civ](FPersonHandle, const FPerson& P)
		{
			if (!Found && P.bProtagonist && P.Civilization == Civ) { Found = &P; }
		});
		return Found;
	}
}

const TArray<FDecreeDef>& GetAll()
{
	if (!Loaded())
	{
		TArray<FString> Errors;
		Load(Errors);
		XWData::LogErrors(TEXT("DivineDecrees"), Errors);
	}
	return Storage();
}

const FDecreeDef* Find(FName IdOrName)
{
	const FString Text = IdOrName.ToString();
	for (const FDecreeDef& D : GetAll())
	{
		if (D.Id == IdOrName || D.Name == Text) { return &D; }
	}
	return nullptr;
}

float GetScale(const FXWWorld& World, FCivilizationHandle Civ, EDecreeScale ScaleBy)
{
	const FPerson* P = FindProtagonistOf(World, Civ);
	if (!P) { return 0.0f; }
	const FCombatParams& Params = World.CombatParams;
	float Value = 0.0f;
	switch (ScaleBy)
	{
	case EDecreeScale::Strength:     Value = P->Attributes.Get(EAttribute::Strength); break;
	case EDecreeScale::Endurance:    Value = P->Attributes.Get(EAttribute::Endurance); break;
	case EDecreeScale::Intelligence: Value = P->Attributes.Get(EAttribute::Intelligence); break;
	default:
		for (int32 A = 0; A < (int32)EAttribute::Num; ++A) { Value += P->Attributes.Get((EAttribute)A); }
		Value /= (float)EAttribute::Num;
		break;
	}
	return FMath::Clamp(1.0f + (Value - Params.AttributeScaleBaseline) * Params.AttributeScaleRate, Params.AttributeScaleMin, Params.AttributeScaleMax);
}

float GetEffect(const FXWWorld& World, FCivilizationHandle CivHandle, FName Effect)
{
	const FCivilization* Civ = World.GetEntities().FindCivilization(CivHandle);
	if (!Civ || !HasAnyDecree(*Civ)) { return 0.0f; }
	float Sum = 0.0f;
	for (const FPolicySlot& Slot : Civ->Policies.Slots)
	{
		if (!IsDecreeSlot(Slot.Type) || Slot.Card.IsNone()) { continue; }
		const FDecreeDef* Def = Find(Slot.Card);
		if (!Def) { continue; }
		for (int32 i = 0; i < Def->Effects.Num(); ++i)
		{
			if (Def->Effects[i] == Effect) { Sum += Def->Values[i] * GetScale(World, CivHandle, Def->ScaleBy); }
		}
	}
	if (Effect.ToString().EndsWith(TEXT("Percent"))) { Sum = FMath::Max(Sum, PercentFloor); }
	return Sum;
}

int32 CountBelievers(const FXWWorld& World, FCityHandle CityHandle)
{
	const FCity* City = World.GetCities().Find(CityHandle);
	const FCivilization* Civ = City ? World.GetEntities().FindCivilization(City->Civilization) : nullptr;
	if (!Civ || !Civ->PrimaryGod.IsSet()) { return 0; }
	int32 Count = 0;
	for (FPersonHandle H : City->Citizens)
	{
		const FPerson* P = World.GetEntities().FindPerson(H);
		if (P && P->BelievedGod == Civ->PrimaryGod) { ++Count; }
	}
	return Count;
}

} // namespace XWDecrees

// 登记给星位图的跨表校验（解耦 J5）：星位图不回头调神令
namespace
{
	bool DecreeExistsForProgress(FName Id) { return XWDecrees::Find(Id) != nullptr; }

	FXWUnlockTargetRegistrar GDecreeUnlockTarget(EUnlockType::DivineDecree, &DecreeExistsForProgress);
}

// 登记给信条（解耦 J8）：同名效果并进 `XWCreeds::GetEffect(World, …)`，信条不回头调神令
namespace
{
	FXWCreedEffectSourceRegistrar GDecreeCreedEffectSource(&XWDecrees::GetEffect);
}
