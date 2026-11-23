// Copyright Epic Games, Inc. All Rights Reserved.

#include "World/EquipmentTypes.h"
#include "World/NeutralSkillPool.h"
#include "World/AppeasementKinds.h"

#include "Core/XWData.h"
#include "Progress/ProgressTree.h"
#include "World/ResourceTypes.h"
#include "Core/XWText.h"
#include "World/Items.h"
#include "World/AppeasementTypes.h"
#include "Entity/AttributeTypes.h"
#include "World/SkillEffects.h"

const TCHAR* GetEquipSlotName(EEquipSlot Slot)
{
	static const TCHAR* Names[] = { TEXT("Enum.EEquipSlot.Weapon"), TEXT("Enum.EEquipSlot.Armor") };
	return static_cast<int32>(Slot) < UE_ARRAY_COUNT(Names) ? XWText::Ptr(Names[static_cast<int32>(Slot)]) : TEXT("?");
}

/** 英文 Id：数据表、JSON 里认这个；显示名用 GetEquipSlotName */
const TCHAR* GetEquipSlotId(EEquipSlot Value)
{
	switch (Value)
	{
	case EEquipSlot::Weapon: return TEXT("Weapon");
	case EEquipSlot::Armor: return TEXT("Armor");
	default: return TEXT("?");
	}
}

const TCHAR* GetGearClassId(EGearClass Class)
{
	switch (Class)
	{
	case EGearClass::Melee:   return TEXT("Melee");
	case EGearClass::Polearm: return TEXT("Polearm");
	case EGearClass::Ranged:  return TEXT("Ranged");
	case EGearClass::Focus:   return TEXT("Focus");
	default:                  return TEXT("?");
	}
}

const TCHAR* GetGearClassName(EGearClass Class)
{
	return Class < EGearClass::Num ? XWText::Ptr(*(FString(TEXT("Enum.EGearClass.")) + GetGearClassId(Class))) : TEXT("?");
}

const TCHAR* GetGearTierName(EGearTier Tier)
{
	static const TCHAR* Names[] = { TEXT("Enum.EGearTier.Common"), TEXT("Enum.EGearTier.Perfect"), TEXT("Enum.EGearTier.Mythic") };
	return static_cast<int32>(Tier) < UE_ARRAY_COUNT(Names) ? XWText::Ptr(Names[static_cast<int32>(Tier)]) : TEXT("?");
}

const TCHAR* GetGearTierId(EGearTier Tier)
{
	static const TCHAR* Ids[] = { TEXT("Common"), TEXT("Perfect"), TEXT("Mythic") };
	return static_cast<int32>(Tier) < UE_ARRAY_COUNT(Ids) ? Ids[static_cast<int32>(Tier)] : TEXT("?");
}

EGearTier GetGearTierOf(EAppeasementTier Tier)
{
	return static_cast<EGearTier>(FMath::Clamp(static_cast<int32>(Tier) / 2, 0, static_cast<int32>(EGearTier::Num) - 1));   // 两档一组
}

namespace XWEquipment
{

namespace
{
	const TCHAR* EquipmentFile = TEXT("Equipment.csv");

	TArray<FEquipmentDef>& Storage() { static TArray<FEquipmentDef> Table; return Table; }
	bool& Loaded() { static bool b = false; return b; }

	/** 「敏捷 1.9 · 力量 0.9」→ Bonus[]；可为负 */
	void ParseBonus(const FXWCsvTable& T, int32 Row, float (&Out)[static_cast<int32>(EAttribute::Num)], TArray<FString>& OutErrors)
	{
		const FString& Cell = T.Get(Row, T.FindColumn(TEXT("Bonus")));
		if (Cell.IsEmpty()) { OutErrors.Add(T.Where(Row, TEXT("Bonus")) + TEXT(" is empty")); return; }

		TArray<FString> Parts;
		Cell.ParseIntoArray(Parts, TEXT("·"), true);
		for (FString Part : Parts)
		{
			Part.TrimStartAndEndInline();
			FString Name, Number;
			Part.Split(TEXT(" "), &Name, &Number, ESearchCase::CaseSensitive, ESearchDir::FromEnd);
			Name.TrimStartAndEndInline();
			Number.TrimStartAndEndInline();
			EAttribute Attr;
			if (!XWData::FindEnumByName(Name, &GetAttributeId, Attr) || Number.IsEmpty() || !Number.IsNumeric())
			{
				OutErrors.Add(FString::Printf(TEXT("%s bonus must be written like \"Agility 1.9 · Strength 0.9\", this part is \"%s\""), *T.Where(Row, TEXT("Bonus")), *Part));
				continue;
			}
			Out[static_cast<int32>(Attr)] += FCString::Atof(*Number);
		}
	}

	void LoadEquipment(TArray<FString>& OutErrors)
	{
		static const TArray<FString> Required = { TEXT("Id"), TEXT("Slot"), TEXT("Class"), TEXT("Range"), TEXT("Tags"), TEXT("Bonus"),
			TEXT("Appeasements"), TEXT("StrategicUnits"), TEXT("LuxuryUnits"), TEXT("GoldCost"), TEXT("Affixes2"), TEXT("Affixes3"),
			TEXT("Era"), TEXT("School"), TEXT("StrategicResource") };

		TArray<FEquipmentDef> Out;
		FXWCsvTable T;
		XWData::LoadCsv(EquipmentFile, Required, T, OutErrors);
		auto C = [&T](const TCHAR* Name) { return T.FindColumn(Name); };
		auto Cell = [&T, &C](int32 Row, const TCHAR* Name) -> const FString& { return T.Get(Row, C(Name)); };

		TSet<FName> Ids;
		TSet<FString> Names;
		for (int32 Row = 0; Row < T.Rows.Num(); ++Row)
		{
			const int32 Before = OutErrors.Num();
			FEquipmentDef D;
			D.Id = FName(*Cell(Row, TEXT("Id")));
			D.Name = XWData::Text(TEXT("Equipment"), D.Id.ToString(), TEXT("Name"), &OutErrors);
			if (D.Id.IsNone() || Ids.Contains(D.Id)) { OutErrors.Add(T.Where(Row, TEXT("Id")) + TEXT(" empty or duplicate")); }
			if (D.Name.IsEmpty() || Names.Contains(D.Name)) { OutErrors.Add(T.Where(Row, TEXT("Name")) + TEXT(" empty or duplicate")); }

			XWData::ParseEnumCell(T, Row, TEXT("Slot"), &GetEquipSlotId, D.Slot, OutErrors);
			if (D.Slot == EEquipSlot::Weapon) { XWData::ParseEnumCell(T, Row, TEXT("Class"), &GetGearClassId, D.GearClass, OutErrors); }   // 武器擅长四类
			else if (!Cell(Row, TEXT("Class")).IsEmpty()) { OutErrors.Add(T.Where(Row, TEXT("Class")) + TEXT(" armor has no class (leave it empty)")); }
			D.School = FName(*Cell(Row, TEXT("School")));
			if (!XWNeutralSkills::IsSchoolId(D.School) || D.School == TEXT("General")) { OutErrors.Add(FString::Printf(TEXT("%s must be Assault / Bulwark / Swift / Stratagem, got \"%s\""), *T.Where(Row, TEXT("School")), *D.School.ToString())); }
			D.Era = FName(*Cell(Row, TEXT("Era")));
			if (D.Era != TEXT("Ancient") && D.Era != TEXT("Classical") && D.Era != TEXT("Steam")) { OutErrors.Add(T.Where(Row, TEXT("Era")) + TEXT(" must be Ancient / Classical / Steam")); }
			D.StrategicResource = FName(*Cell(Row, TEXT("StrategicResource")));   // 是不是战略资源由打造那边查（Crafting.cpp）
			if (D.StrategicResource.IsNone()) { OutErrors.Add(T.Where(Row, TEXT("StrategicResource")) + TEXT(" required")); }

			// 距离档只给武器，1 ~ 3
			const bool bWeapon = D.Slot == EEquipSlot::Weapon;
			if (bWeapon == Cell(Row, TEXT("Range")).IsEmpty())
			{
				OutErrors.Add(T.Where(Row, TEXT("Range")) + (bWeapon ? TEXT(" required for Weapon") : TEXT(" only Weapon may set it")));
			}
			else if (bWeapon && XWData::ParseInt(T, Row, C(TEXT("Range")), D.Range, OutErrors) && (D.Range < 1 || D.Range > 3))
			{
				OutErrors.Add(T.Where(Row, TEXT("Range")) + TEXT(" range must be 1 / 2 / 3"));
			}

			// 属性标签：1 ~ 2 个，打造按它要安抚物
			XWData::ParseEnumList(T, Row, TEXT("Tags"), &GetAttributeId, D.Tags, OutErrors);
			if (D.Tags.Num() < 1 || D.Tags.Num() > 2) { OutErrors.Add(T.Where(Row, TEXT("Tags")) + TEXT(" needs 1 or 2 attribute tags")); }

			ParseBonus(T, Row, D.Bonus, OutErrors);
			XWData::ParseInt(T, Row, C(TEXT("Appeasements")), D.Appeasements, OutErrors);
			XWData::ParseInt(T, Row, C(TEXT("StrategicUnits")), D.StrategicUnits, OutErrors);
			XWData::ParseInt(T, Row, C(TEXT("LuxuryUnits")), D.LuxuryUnits, OutErrors);
			XWData::ParseFloat(T, Row, C(TEXT("GoldCost")), D.GoldCost, OutErrors);
			if (D.Appeasements <= 0) { OutErrors.Add(T.Where(Row, TEXT("Appeasements")) + TEXT(" at least 1 piece")); }
			for (const TPair<const TCHAR*, TArray<FName>*>& Pool : { TPair<const TCHAR*, TArray<FName>*>(TEXT("Affixes2"), &D.AffixPool2), TPair<const TCHAR*, TArray<FName>*>(TEXT("Affixes3"), &D.AffixPool3) })
			{
				TArray<FString> AffixIds;
				Cell(Row, Pool.Key).ParseIntoArray(AffixIds, TEXT("|"));
				for (FString& Affix : AffixIds) { Affix.TrimStartAndEndInline(); if (!Affix.IsEmpty()) { Pool.Value->AddUnique(FName(*Affix)); } }
				if (Pool.Value->Num() == 0) { OutErrors.Add(T.Where(Row, Pool.Key) + TEXT(" affix pool is empty")); }
			}

			if (OutErrors.Num() == Before)
			{
				Ids.Add(D.Id);
				Names.Add(D.Name);
				Out.Add(MoveTemp(D));
			}
		}

		Storage() = MoveTemp(Out);
		Loaded() = true;
	}

	FXWDataTableRegistrar GEquipmentTable(TEXT("Equipment"), [](TArray<FString>& OutErrors) { LoadEquipment(OutErrors); });

	/** 跨表：词条池里写的都是 `SkillEffects.json` 里的 `Affix.*` */
	struct FAffixCheck
	{
		FAffixCheck()
		{
			XWData::RegisterCheck(TEXT("Equipment affix pools"), [](TArray<FString>& OutErrors)
			{
				for (const FEquipmentDef& D : Storage())
				{
					for (FName Id : D.AffixPool2) { if (!XWSkillEffects::IsAffixId(Id) || !XWSkillEffects::Find(Id)) { OutErrors.Add(FString::Printf(TEXT("%s %s affix \"%s\" is not an Affix.* in SkillEffects.json"), EquipmentFile, *D.Id.ToString(), *Id.ToString())); } }
					for (FName Id : D.AffixPool3) { if (!XWSkillEffects::IsAffixId(Id) || !XWSkillEffects::Find(Id)) { OutErrors.Add(FString::Printf(TEXT("%s %s affix \"%s\" is not an Affix.* in SkillEffects.json"), EquipmentFile, *D.Id.ToString(), *Id.ToString())); } }
				}
			});
		}
	} GAffixCheck;
	FXWTextRefreshRegistrar GEquipmentText([]() { for (FEquipmentDef& D : Storage()) { D.Name = XWData::Text(TEXT("Equipment"), D.Id.ToString(), TEXT("Name")); } });   // 切语言时重填显示文字

}

EAttribute GetPieceAttribute(const FEquipmentDef& Def, int32 Piece)
{
	if (Def.Tags.Num() == 0 || Piece < 0) { return EAttribute::Num; }
	return Def.Tags[FMath::Min(Piece, Def.Tags.Num() - 1)];
}

FString DescribePieces(const FEquipmentDef& Def, const FString& Sep)
{
	TArray<FString> Parts;
	for (int32 I = 0; I < Def.Appeasements; ++I)
	{
		const EAttribute A = GetPieceAttribute(Def, I);
		Parts.Add(A == EAttribute::Num ? FString(TEXT("?")) : FString(GetAttributeName(A)));
	}
	return FString::Join(Parts, *Sep);
}

EAttribute GetLeadAttribute(FName AppeasementKindId)
{
	const FAppeasementKindDef* Kind = XWAppeasementKinds::Find(AppeasementKindId);
	return Kind && Kind->Attributes.Num() > 0 ? Kind->Attributes[0] : EAttribute::Num;
}

const TArray<FEquipmentDef>& GetAll()
{
	if (!Loaded())
	{
		TArray<FString> Errors;
		LoadEquipment(Errors);
		XWData::LogErrors(TEXT("Equipment"), Errors);
	}
	return Storage();
}

const FEquipmentDef* Find(FName Id)
{
	for (const FEquipmentDef& D : GetAll()) { if (D.Id == Id) { return &D; } }
	return nullptr;
}

EAttribute GetMainAttribute(const FEquipmentDef& Def)
{
	return GetPieceAttribute(Def, 0);
}

} // namespace XWEquipment

// ---------------------------------------------------------------------------
// 登记进道具内容表：道具不回头调装备
// ---------------------------------------------------------------------------

namespace
{
	// 装备：一件一行，从 `Equipment.csv` 长出来
	void AppendEquipmentItemDefs(TArray<FItemDef>& Out)
	{
		for (const FEquipmentDef& Equipment : XWEquipment::GetAll())
		{
			FItemDef& Def = Out.AddDefaulted_GetRef();
			Def.Id = Equipment.Id;
			Def.DisplayName = Equipment.Name;
			Def.Category = XWItems::GetEquipmentCategory();
			Def.bStorable = true;
			Def.bDroppable = true;
			Def.bContainable = false;
			Def.SlotCost = 1;
		}
	}

	// 面板全名：「匕首（精制）敏捷 3.0 力量 2.4」，后面跟词条的效果
	bool DescribeEquipmentItem(const FXWWorld&, const FItemInstance& Item, const FItemDef& Def, FString& Out)
	{
		if (Def.Category != XWItems::GetEquipmentCategory()) { return false; }

		Out = XWText::Fmt(TEXT("Item.Equipment"), TEXT("Name"), FText::FromString(Def.DisplayName), TEXT("Tier"), FText::FromString(GetGearTierName(static_cast<EGearTier>(Item.Tier))));
		for (int32 A = 0; A < static_cast<int32>(EAttribute::Num); ++A)
		{
			if (Item.EquipmentBonus[A] != 0.0f) { Out += FString::Printf(TEXT(" %s %.1f"), GetAttributeName(static_cast<EAttribute>(A)), Item.EquipmentBonus[A]); }
		}
		for (FName Affix : Item.Affixes) { Out += XWText::Str(TEXT("Common.ListSep")) + XWSkillEffects::GetAffixText(Affix); }   // 词条：直接写效果
		return true;
	}

	FXWItemKindRegistrar GEquipmentItems(2, &AppendEquipmentItemDefs, &DescribeEquipmentItem);
}

// 登记给星位图的跨表校验：星位图不回头调装备
namespace
{
	bool EquipmentExistsForProgress(FName Id) { return XWEquipment::Find(Id) != nullptr; }

	FXWUnlockTargetRegistrar GEquipmentUnlockTarget(EUnlockType::Equipment, &EquipmentExistsForProgress);
}
