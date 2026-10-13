// Copyright Epic Games, Inc. All Rights Reserved.

#include "World/EquipmentTypes.h"
#include "World/AppeasementKinds.h"

#include "Core/XWData.h"
#include "World/ImprovementTypes.h"
#include "World/ResourceTypes.h"

const TCHAR* GetEquipSlotName(EEquipSlot Slot)
{
	static const TCHAR* Names[] = { TEXT("主手"), TEXT("副手"), TEXT("防具") };
	return (int32)Slot < UE_ARRAY_COUNT(Names) ? Names[(int32)Slot] : TEXT("?");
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
		if (Cell.IsEmpty()) { OutErrors.Add(T.Where(Row, TEXT("Bonus")) + TEXT(" 没填")); return; }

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
				OutErrors.Add(FString::Printf(TEXT("%s 加值要写成「敏捷 1.9 · 力量 0.9」，这一段写的是「%s」"), *T.Where(Row, TEXT("Bonus")), *Part));
				continue;
			}
			Out[(int32)Attr] += FCString::Atof(*Number);
		}
	}

	void LoadEquipment(TArray<FString>& OutErrors)
	{
		static const TArray<FString> Required = { TEXT("Id"), TEXT("Name"), TEXT("Slot"), TEXT("Hands"), TEXT("Weapon"),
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
			D.Name = Cell(Row, TEXT("Name"));
			if (D.Id.IsNone() || Ids.Contains(D.Id)) { OutErrors.Add(T.Where(Row, TEXT("Id")) + TEXT(" 没填或重复")); }
			if (D.Name.IsEmpty() || Names.Contains(D.Name)) { OutErrors.Add(T.Where(Row, TEXT("Name")) + TEXT(" 没填或重复")); }

			XWData::ParseEnumCell(T, Row, TEXT("Slot"), &GetEquipSlotId, D.Slot, OutErrors);

			// 主手专有栏：主手必填，别的槽必空
			const bool bMain = D.Slot == EEquipSlot::MainHand;
			const TCHAR* MainOnly[] = { TEXT("Hands"), TEXT("Weapon"), TEXT("Range"), TEXT("MaxArmorTier") };
			for (const TCHAR* Column : MainOnly)
			{
				if (bMain == Cell(Row, Column).IsEmpty())
				{
					OutErrors.Add(T.Where(Row, Column) + (bMain ? TEXT(" 主手要填") : TEXT(" 只有主手能填")));
				}
			}
			if (bMain)
			{
				const FString& Hands = Cell(Row, TEXT("Hands"));
				if (Hands != HandsId(false) && Hands != HandsId(true)) { OutErrors.Add(T.Where(Row, TEXT("Hands")) + TEXT(" must be One / Two")); }
				D.bTwoHanded = Hands == HandsId(true);
				XWData::ParseEnumCell(T, Row, TEXT("Weapon"), &GetSkillWeaponId, D.Weapon, OutErrors);
				if (D.Weapon == ESkillWeapon::Any) { OutErrors.Add(T.Where(Row, TEXT("Weapon")) + TEXT(" 武器要落在突袭 / 阵战 / 远射之一，不能填「全」")); }
				if (!Cell(Row, TEXT("Range")).IsEmpty() && XWData::ParseInt(T, Row, C(TEXT("Range")), D.Range, OutErrors) && D.Range <= 0)
				{
					OutErrors.Add(T.Where(Row, TEXT("Range")) + TEXT(" 射程要大于 0"));
				}
				if (!Cell(Row, TEXT("MaxArmorTier")).IsEmpty()) { XWData::ParseInt(T, Row, C(TEXT("MaxArmorTier")), D.MaxArmorTier, OutErrors); }
			}

			// 防具专有栏
			const bool bArmor = D.Slot == EEquipSlot::Armor;
			if (bArmor == Cell(Row, TEXT("ArmorTier")).IsEmpty())
			{
				OutErrors.Add(T.Where(Row, TEXT("ArmorTier")) + (bArmor ? TEXT(" 防具要填") : TEXT(" 只有防具能填")));
			}
			if (bArmor)
			{
				if (!Cell(Row, TEXT("ArmorTier")).IsEmpty() && XWData::ParseInt(T, Row, C(TEXT("ArmorTier")), D.ArmorTier, OutErrors) && D.ArmorTier <= 0)
				{
					OutErrors.Add(T.Where(Row, TEXT("ArmorTier")) + TEXT(" 防具档要大于 0"));
				}
			}

			ParseBonus(T, Row, D.Bonus, OutErrors);
			XWData::ParseInt(T, Row, C(TEXT("Appeasements")), D.Appeasements, OutErrors);
			XWData::ParseInt(T, Row, C(TEXT("StrategicUnits")), D.StrategicUnits, OutErrors);
			XWData::ParseInt(T, Row, C(TEXT("LuxuryUnits")), D.LuxuryUnits, OutErrors);
			XWData::ParseFloat(T, Row, C(TEXT("GoldCost")), D.GoldCost, OutErrors);
			if (D.Appeasements <= 0) { OutErrors.Add(T.Where(Row, TEXT("Appeasements")) + TEXT(" 至少 1 件（品级取最低那件）")); }
			XWData::ParseIdList(T, Row, TEXT("AppeasementKinds"), D.AppeasementKindIds);
			for (FName KindId : D.AppeasementKindIds)
			{
				const FAppeasementKindDef* Kind = XWAppeasementKinds::Find(KindId);
				D.AppeasementKinds.Add(Kind ? Kind->Name : KindId.ToString());
			}
			if (D.AppeasementKindIds.Num() != D.Appeasements) { OutErrors.Add(T.Where(Row, TEXT("AppeasementKinds")) + TEXT(" 种类个数要和 Appeasements 一样")); }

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
		static const TArray<FString> Required = { TEXT("Improvement"), TEXT("Name"), TEXT("BiasAttribute"),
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
			D.Name = T.Get(Row, C(TEXT("Name")));
			if (D.Improvement.IsNone() || Improvements.Contains(D.Improvement)) { OutErrors.Add(T.Where(Row, TEXT("Improvement")) + TEXT(" 没填或重复")); }
			if (D.Name.IsEmpty()) { OutErrors.Add(T.Where(Row, TEXT("Name")) + TEXT(" 没填")); }
			XWData::ParseEnumCell(T, Row, TEXT("BiasAttribute"), &GetAttributeId, D.BiasAttribute, OutErrors, /*bAllowEmpty=*/true);
			XWData::ParseFloatOrZero(T, Row, C(TEXT("BiasPercent")), D.BiasPercent, OutErrors);
			XWData::ParseFloatOrZero(T, Row, C(TEXT("SpreadPercent")), D.SpreadPercent, OutErrors);
			if ((D.BiasAttribute == EAttribute::Num) != (D.BiasPercent == 0.0f))
			{
				OutErrors.Add(T.Where(Row, TEXT("BiasPercent")) + TEXT(" 倾向的维度和百分比要么都填、要么都空"));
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

	/** 配这种资源的改良（`Improvements.csv` 的 ImprovedResources） */
	void ImprovementsOf(FName Resource, TArray<FName>& Out)
	{
		Out.Reset();
		for (const FImprovementDef& Imp : XWImprovements::GetAll())
		{
			if (Imp.Improves(Resource)) { Out.Add(Imp.Id); }
		}
	}

	/** 跨表：套的改良要在改良表里；每种奇珍正好配一种改良，且那种改良有套 */
	struct FEquipmentCheck
	{
		FEquipmentCheck()
		{
			XWData::RegisterCheck(TEXT("EquipmentSets 引用"), [](TArray<FString>& OutErrors)
			{
				// 装备要的安抚物种类要在种类表里（ER-6-11g pre-3）
				for (const FEquipmentDef& E : GetAll())
				{
					for (FName K : E.AppeasementKindIds)
					{
						if (!XWAppeasementKinds::Find(K)) { OutErrors.Add(FString::Printf(TEXT("Equipment.csv「%s」要的安抚物种类「%s」不在 AppeasementKinds.csv 里"), *E.Name, *K.ToString())); }
					}
				}
				for (const FEquipmentSetDef& D : SetStorage())
				{
					if (!XWImprovements::Find(D.Improvement))
					{
						OutErrors.Add(FString::Printf(TEXT("%s 套「%s」的改良「%s」不在改良表里"), SetFile, *D.Name, *D.Improvement.ToString()));
					}
				}
				TArray<FName> Imps;
				for (const FResourceDefinition& Res : XWResources::GetAll())
				{
					if (Res.Class != EResourceClass::Luxury) { continue; }
					ImprovementsOf(Res.Name, Imps);
					if (Imps.Num() != 1)
					{
						OutErrors.Add(FString::Printf(TEXT("Improvements.csv 奇珍「%s」要正好配一种改良，现在配了 %d 种"), *Res.DisplayName, Imps.Num()));
					}
					else if (!FindSet(Imps[0]))
					{
						OutErrors.Add(FString::Printf(TEXT("%s 奇珍「%s」的改良「%s」没有套"), SetFile, *Res.DisplayName, *Imps[0].ToString()));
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
