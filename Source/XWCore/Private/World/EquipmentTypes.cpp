// Copyright Epic Games, Inc. All Rights Reserved.

#include "World/EquipmentTypes.h"
#include "World/AppeasementKinds.h"

#include "Core/XWData.h"
#include "World/ImprovementTypes.h"
#include "Progress/ProgressTree.h"
#include "World/ResourceTypes.h"
#include "Core/XWText.h"
#include "World/Items.h"
#include "World/AppeasementTypes.h"
#include "Entity/AttributeTypes.h"

const TCHAR* GetEquipSlotName(EEquipSlot Slot)
{
	static const TCHAR* Names[] = { TEXT("Enum.EEquipSlot.Weapon"), TEXT("Enum.EEquipSlot.Armor") };
	return (int32)Slot < UE_ARRAY_COUNT(Names) ? XWText::Ptr(Names[(int32)Slot]) : TEXT("?");
}

/** 英文 Id（日语版 T-1a）：数据表、JSON 里认这个；显示名用 GetEquipSlotName */
const TCHAR* GetEquipSlotId(EEquipSlot Value)
{
	switch (Value)
	{
	case EEquipSlot::Weapon: return TEXT("Weapon");
	case EEquipSlot::Armor: return TEXT("Armor");
	default: return TEXT("?");
	}
}

namespace XWEquipment
{

namespace
{
	const TCHAR* EquipmentFile = TEXT("Equipment.csv");
	const TCHAR* SetFile = TEXT("EquipmentSets.csv");

	TArray<FEquipmentDef>& Storage() { static TArray<FEquipmentDef> Table; return Table; }
	TArray<FEquipmentSetDef>& SetStorage() { static TArray<FEquipmentSetDef> Table; return Table; }
	bool& Loaded() { static bool b = false; return b; }
	bool& SetsLoaded() { static bool b = false; return b; }

	/** 「敏捷 1.9 · 力量 0.9」→ Bonus[]；可为负 */
	void ParseBonus(const FXWCsvTable& T, int32 Row, float (&Out)[(int32)EAttribute::Num], TArray<FString>& OutErrors)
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
			Out[(int32)Attr] += FCString::Atof(*Number);
		}
	}

	void LoadEquipment(TArray<FString>& OutErrors)
	{
		static const TArray<FString> Required = { TEXT("Id"), TEXT("Slot"), TEXT("Range"), TEXT("Tags"), TEXT("Bonus"),
			TEXT("Appeasements"), TEXT("StrategicUnits"), TEXT("LuxuryUnits"), TEXT("GoldCost") };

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

			// 距离档只给武器，1 ~ 3（第 4 步 4b / 4c）
			const bool bWeapon = D.Slot == EEquipSlot::Weapon;
			if (bWeapon == Cell(Row, TEXT("Range")).IsEmpty())
			{
				OutErrors.Add(T.Where(Row, TEXT("Range")) + (bWeapon ? TEXT(" required for Weapon") : TEXT(" only Weapon may set it")));
			}
			else if (bWeapon && XWData::ParseInt(T, Row, C(TEXT("Range")), D.Range, OutErrors) && (D.Range < 1 || D.Range > 3))
			{
				OutErrors.Add(T.Where(Row, TEXT("Range")) + TEXT(" range must be 1 / 2 / 3"));
			}

			// 属性标签（4c）：1 ~ 2 个，打造按它要安抚物
			XWData::ParseEnumList(T, Row, TEXT("Tags"), &GetAttributeId, D.Tags, OutErrors);
			if (D.Tags.Num() < 1 || D.Tags.Num() > 2) { OutErrors.Add(T.Where(Row, TEXT("Tags")) + TEXT(" needs 1 or 2 attribute tags")); }

			ParseBonus(T, Row, D.Bonus, OutErrors);
			XWData::ParseInt(T, Row, C(TEXT("Appeasements")), D.Appeasements, OutErrors);
			XWData::ParseInt(T, Row, C(TEXT("StrategicUnits")), D.StrategicUnits, OutErrors);
			XWData::ParseInt(T, Row, C(TEXT("LuxuryUnits")), D.LuxuryUnits, OutErrors);
			XWData::ParseFloat(T, Row, C(TEXT("GoldCost")), D.GoldCost, OutErrors);
			if (D.Appeasements <= 0) { OutErrors.Add(T.Where(Row, TEXT("Appeasements")) + TEXT(" at least 1 piece (tier from the lowest piece)")); }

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

	void LoadSets(TArray<FString>& OutErrors)
	{
		static const TArray<FString> Required = { TEXT("Improvement"), TEXT("BiasAttribute"),
			TEXT("BiasPercent"), TEXT("SpreadPercent") };

		TArray<FEquipmentSetDef> Out;
		FXWCsvTable T;
		XWData::LoadCsv(SetFile, Required, T, OutErrors);
		auto C = [&T](const TCHAR* Name) { return T.FindColumn(Name); };

		TSet<FName> Improvements;
		for (int32 Row = 0; Row < T.Rows.Num(); ++Row)
		{
			const int32 Before = OutErrors.Num();
			FEquipmentSetDef D;
			D.Improvement = FName(*T.Get(Row, C(TEXT("Improvement"))));
			D.Name = XWData::Text(TEXT("EquipmentSets"), D.Improvement.ToString(), TEXT("Name"), &OutErrors);
			if (D.Improvement.IsNone() || Improvements.Contains(D.Improvement)) { OutErrors.Add(T.Where(Row, TEXT("Improvement")) + TEXT(" empty or duplicate")); }
			if (D.Name.IsEmpty()) { OutErrors.Add(T.Where(Row, TEXT("Name")) + TEXT(" is empty")); }
			XWData::ParseEnumCell(T, Row, TEXT("BiasAttribute"), &GetAttributeId, D.BiasAttribute, OutErrors, /*bAllowEmpty=*/true);
			XWData::ParseFloatOrZero(T, Row, C(TEXT("BiasPercent")), D.BiasPercent, OutErrors);
			XWData::ParseFloatOrZero(T, Row, C(TEXT("SpreadPercent")), D.SpreadPercent, OutErrors);
			if ((D.BiasAttribute == EAttribute::Num) != (D.BiasPercent == 0.0f))
			{
				OutErrors.Add(T.Where(Row, TEXT("BiasPercent")) + TEXT(" bias attribute and percent must both be set or both be empty"));
			}
			if (OutErrors.Num() == Before)
			{
				Improvements.Add(D.Improvement);
				Out.Add(MoveTemp(D));
			}
		}

		SetStorage() = MoveTemp(Out);
		SetsLoaded() = true;
	}

	FXWDataTableRegistrar GEquipmentTable(TEXT("Equipment"), [](TArray<FString>& OutErrors) { LoadEquipment(OutErrors); });
	FXWDataTableRegistrar GSetTable(TEXT("EquipmentSets"), [](TArray<FString>& OutErrors) { LoadSets(OutErrors); });
	FXWTextRefreshRegistrar GSetText([]() { for (FEquipmentSetDef& D : SetStorage()) { D.Name = XWData::Text(TEXT("EquipmentSets"), D.Improvement.ToString(), TEXT("Name")); } });
	FXWTextRefreshRegistrar GEquipmentText([]() { for (FEquipmentDef& D : Storage()) { D.Name = XWData::Text(TEXT("Equipment"), D.Id.ToString(), TEXT("Name")); } });   // 切语言时重填显示文字（日语版 T-7）

	/** 配这种资源的改良（`Improvements.csv` 的 ImprovedResources） */
	void ImprovementsOf(FName Resource, TArray<FName>& Out)
	{
		Out.Reset();
		for (const FImprovementDef& Imp : XWImprovements::GetAll())
		{
			if (Imp.Improves(Resource) && Imp.Replaces.IsNone()) { Out.Add(Imp.Id); }   // 神的特色不另成一套（3d-7）
		}
	}

	/** 跨表：套的改良要在改良表里；每种奇珍正好配一种改良，且那种改良有套 */
	struct FEquipmentCheck
	{
		FEquipmentCheck()
		{
			XWData::RegisterCheck(TEXT("EquipmentSets references"), [](TArray<FString>& OutErrors)
			{
				for (const FEquipmentSetDef& D : SetStorage())
				{
					if (!XWImprovements::Find(D.Improvement))
					{
						OutErrors.Add(FString::Printf(TEXT("%s set %s improvement \"%s\" is not in the improvement table"), SetFile, *D.Name, *D.Improvement.ToString()));
					}
				}
				TArray<FName> Imps;
				for (const FResourceDefinition& Res : XWResources::GetAll())
				{
					if (Res.Class != EResourceClass::Luxury) { continue; }
					ImprovementsOf(Res.Name, Imps);
					if (Imps.Num() != 1)
					{
						OutErrors.Add(FString::Printf(TEXT("Improvements.csv luxury \"%s\" must map to exactly one improvement, has %d"), *Res.DisplayName, Imps.Num()));
					}
					else if (!FindSet(Imps[0]))
					{
						OutErrors.Add(FString::Printf(TEXT("%s luxury \"%s\" improvement \"%s\" has no set"), SetFile, *Res.DisplayName, *Imps[0].ToString()));
					}
				}
			});
		}
	} GEquipmentCheck;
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

const TArray<FEquipmentSetDef>& GetSets()
{
	if (!SetsLoaded())
	{
		TArray<FString> Errors;
		LoadSets(Errors);
		XWData::LogErrors(TEXT("EquipmentSets"), Errors);
	}
	return SetStorage();
}

const FEquipmentSetDef* FindSet(FName Improvement)
{
	for (const FEquipmentSetDef& D : GetSets()) { if (D.Improvement == Improvement) { return &D; } }
	return nullptr;
}

const FEquipmentSetDef* FindSetForResource(FName Resource)
{
	TArray<FName> Imps;
	ImprovementsOf(Resource, Imps);
	return Imps.Num() == 1 ? FindSet(Imps[0]) : nullptr;
}

} // namespace XWEquipment

// ---------------------------------------------------------------------------
// 登记进道具内容表（解耦 J4）：道具不回头调装备
// ---------------------------------------------------------------------------

namespace
{
	// 装备：一件一行，从 `Equipment.csv` 长出来（ER-6-11c）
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
			Def.bUnique = false;
			Def.SlotCost = 1;
		}
	}

	// 面板全名（ER-6-11c）：「织造手斧（普通·越级 1）力 1.4 耐 1.1」
	bool DescribeEquipmentItem(const FXWWorld&, const FItemInstance& Item, const FItemDef& Def, FString& Out)
	{
		if (Def.Category != XWItems::GetEquipmentCategory()) { return false; }

		const FEquipmentSetDef* Set = XWEquipment::FindSet(Item.EquipmentSet);
		Out = XWText::Fmt(TEXT("Item.Equipment"), TEXT("Set"), FText::FromString(Set ? Set->Name : FString()), TEXT("Name"), FText::FromString(Def.DisplayName),
			TEXT("Tier"), FText::FromString(GetAppeasementTierName((EAppeasementTier)Item.Tier)),
			TEXT("Over"), FText::FromString(Item.OvertierPieces > 0 ? XWText::Fmt(TEXT("Item.Overtier"), TEXT("Count"), XWText::Int(Item.OvertierPieces)) : FString()));
		for (int32 A = 0; A < (int32)EAttribute::Num; ++A)
		{
			if (Item.EquipmentBonus[A] != 0.0f) { Out += FString::Printf(TEXT(" %s %.1f"), GetAttributeName((EAttribute)A), Item.EquipmentBonus[A]); }
		}
		return true;
	}

	FXWItemKindRegistrar GEquipmentItems(2, &AppendEquipmentItemDefs, &DescribeEquipmentItem);
}

// 登记给星位图的跨表校验（解耦 J5）：星位图不回头调装备
namespace
{
	bool EquipmentExistsForProgress(FName Id) { return XWEquipment::Find(Id) != nullptr; }

	FXWUnlockTargetRegistrar GEquipmentUnlockTarget(EUnlockType::Equipment, &EquipmentExistsForProgress);
}
