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
	static const TCHAR* Names[] = { TEXT("Enum.EEquipSlot.MainHand"), TEXT("Enum.EEquipSlot.OffHand"), TEXT("Enum.EEquipSlot.Armor") };
	return (int32)Slot < UE_ARRAY_COUNT(Names) ? XWText::Ptr(Names[(int32)Slot]) : TEXT("?");
}

/** 英文 Id（日语版 T-1a）：数据表、JSON 里认这个；显示名用 GetEquipSlotName */
const TCHAR* GetEquipSlotId(EEquipSlot Value)
{
	switch (Value)
	{
	case EEquipSlot::MainHand: return TEXT("MainHand");
	case EEquipSlot::OffHand: return TEXT("OffHand");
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

	const TCHAR* HandsId(bool bTwo) { return bTwo ? TEXT("Two") : TEXT("One"); }   // Hands 列的取值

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
		static const TArray<FString> Required = { TEXT("Id"), TEXT("Slot"), TEXT("Hands"), TEXT("Weapon"),
			TEXT("Range"), TEXT("MaxArmorTier"), TEXT("ArmorTier"), TEXT("Bonus"), TEXT("Appeasements"), TEXT("AppeasementKinds"),
			TEXT("StrategicUnits"), TEXT("LuxuryUnits"), TEXT("GoldCost") };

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

			// 主手专有栏：主手必填，别的槽必空
			const bool bMain = D.Slot == EEquipSlot::MainHand;
			const TCHAR* MainOnly[] = { TEXT("Hands"), TEXT("Weapon"), TEXT("Range"), TEXT("MaxArmorTier") };
			for (const TCHAR* Column : MainOnly)
			{
				if (bMain == Cell(Row, Column).IsEmpty())
				{
					OutErrors.Add(T.Where(Row, Column) + (bMain ? TEXT(" required for MainHand") : TEXT(" only MainHand may set it")));
				}
			}
			if (bMain)
			{
				const FString& Hands = Cell(Row, TEXT("Hands"));
				if (Hands != HandsId(false) && Hands != HandsId(true)) { OutErrors.Add(T.Where(Row, TEXT("Hands")) + TEXT(" must be One / Two")); }
				D.bTwoHanded = Hands == HandsId(true);
				XWData::ParseEnumCell(T, Row, TEXT("Weapon"), &GetSkillWeaponId, D.Weapon, OutErrors);
				if (D.Weapon == ESkillWeapon::Any) { OutErrors.Add(T.Where(Row, TEXT("Weapon")) + TEXT(" weapon must be Raid / Melee / Ranged, not Any")); }
				if (!Cell(Row, TEXT("Range")).IsEmpty() && XWData::ParseInt(T, Row, C(TEXT("Range")), D.Range, OutErrors) && D.Range <= 0)
				{
					OutErrors.Add(T.Where(Row, TEXT("Range")) + TEXT(" range must be > 0"));
				}
				if (!Cell(Row, TEXT("MaxArmorTier")).IsEmpty()) { XWData::ParseInt(T, Row, C(TEXT("MaxArmorTier")), D.MaxArmorTier, OutErrors); }
			}

			// 防具专有栏
			const bool bArmor = D.Slot == EEquipSlot::Armor;
			if (bArmor == Cell(Row, TEXT("ArmorTier")).IsEmpty())
			{
				OutErrors.Add(T.Where(Row, TEXT("ArmorTier")) + (bArmor ? TEXT(" required for Armor") : TEXT(" only Armor may set it")));
			}
			if (bArmor)
			{
				if (!Cell(Row, TEXT("ArmorTier")).IsEmpty() && XWData::ParseInt(T, Row, C(TEXT("ArmorTier")), D.ArmorTier, OutErrors) && D.ArmorTier <= 0)
				{
					OutErrors.Add(T.Where(Row, TEXT("ArmorTier")) + TEXT(" armor tier must be > 0"));
				}
			}

			ParseBonus(T, Row, D.Bonus, OutErrors);
			XWData::ParseInt(T, Row, C(TEXT("Appeasements")), D.Appeasements, OutErrors);
			XWData::ParseInt(T, Row, C(TEXT("StrategicUnits")), D.StrategicUnits, OutErrors);
			XWData::ParseInt(T, Row, C(TEXT("LuxuryUnits")), D.LuxuryUnits, OutErrors);
			XWData::ParseFloat(T, Row, C(TEXT("GoldCost")), D.GoldCost, OutErrors);
			if (D.Appeasements <= 0) { OutErrors.Add(T.Where(Row, TEXT("Appeasements")) + TEXT(" at least 1 piece (tier from the lowest piece)")); }
			XWData::ParseIdList(T, Row, TEXT("AppeasementKinds"), D.AppeasementKindIds);
			for (FName KindId : D.AppeasementKindIds)
			{
				const FAppeasementKindDef* Kind = XWAppeasementKinds::Find(KindId);
				D.AppeasementKinds.Add(Kind ? Kind->Name : KindId.ToString());
			}
			if (D.AppeasementKindIds.Num() != D.Appeasements) { OutErrors.Add(T.Where(Row, TEXT("AppeasementKinds")) + TEXT(" kind count must equal Appeasements")); }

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
				// 装备要的安抚物种类要在种类表里（ER-6-11g pre-3）
				for (const FEquipmentDef& E : GetAll())
				{
					for (FName K : E.AppeasementKindIds)
					{
						if (!XWAppeasementKinds::Find(K)) { OutErrors.Add(FString::Printf(TEXT("Equipment.csv %s needs appeasement kind \"%s\" which is not in AppeasementKinds.csv"), *E.Name, *K.ToString())); }
					}
				}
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
