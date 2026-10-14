// Copyright Epic Games, Inc. All Rights Reserved.

#include "World/NeutralSkillPool.h"
#include "World/EffectHost.h"

#include "Core/XWData.h"

namespace XWNeutralSkills
{

const TCHAR* GetFileName()
{
	return TEXT("NeutralSkills.csv");
}

namespace
{
	TArray<FNeutralSkillDef>& Storage()
	{
		static TArray<FNeutralSkillDef> Table;
		return Table;
	}

	bool& Loaded()
	{
		static bool bLoaded = false;
		return bLoaded;
	}

	/** 读表 + 校验；出错的行不收 */
	void Load(TArray<FString>& OutErrors)
	{
		static const TArray<FString> Required = { TEXT("Id"), TEXT("SourceName"), TEXT("Grade"),
			TEXT("Kind"), TEXT("Weapon"), TEXT("Range"), TEXT("Notes") };   // 名字、目标、发动率、效果、吃什么属性在文字表 NeutralSkills.<Id>.*（日语版 T-7b）

		TArray<FNeutralSkillDef> Out;
		FXWCsvTable Table;
		XWData::LoadCsv(GetFileName(), Required, Table, OutErrors);

		const int32 CId = Table.FindColumn(TEXT("Id"));
		const int32 CRange = Table.FindColumn(TEXT("Range"));

		TSet<FName> Ids;
		TSet<FString> Names;
		for (int32 Row = 0; Row < Table.Rows.Num(); ++Row)
		{
			const int32 ErrorsBefore = OutErrors.Num();
			FNeutralSkillDef Def;

			const FString& Id = Table.Get(Row, CId);
			if (!Id.StartsWith(TEXT("Skill.")) || !Id.Mid(6).IsNumeric())
			{
				OutErrors.Add(FString::Printf(TEXT("%s must be Skill.<number>, got \"%s\""), *Table.Where(Row, TEXT("Id")), *Id));
			}
			Def.Id = FName(*Id);
			if (Ids.Contains(Def.Id)) { OutErrors.Add(FString::Printf(TEXT("%s duplicate number \"%s\""), *Table.Where(Row, TEXT("Id")), *Id)); }
			if (XWSignatureSkills::Find(Def.Id))
			{
				OutErrors.Add(FString::Printf(TEXT("%s \"%s\" collides with the signature pool"), *Table.Where(Row, TEXT("Id")), *Id));
			}

			Def.Name = XWData::Text(TEXT("NeutralSkills"), Def.Id.ToString(), TEXT("Name"));
			if (Def.Name.IsEmpty()) { OutErrors.Add(FString::Printf(TEXT("%s is empty"), *Table.Where(Row, TEXT("Name")))); }
			else if (Names.Contains(Def.Name)) { OutErrors.Add(FString::Printf(TEXT("%s duplicate name \"%s\""), *Table.Where(Row, TEXT("Name")), *Def.Name)); }

			XWData::ParseEnumCell(Table, Row, TEXT("Grade"), &GetSkillGradeId, Def.Grade, OutErrors);
			XWData::ParseEnumCell(Table, Row, TEXT("Kind"), &GetSkillKindId, Def.Kind, OutErrors, /*bAllowEmpty=*/true);
			XWData::ParseEnumList(Table, Row, TEXT("Weapon"), &GetSkillWeaponId, Def.Weapons, OutErrors);
			if (!Table.Get(Row, CRange).IsEmpty())
			{
				XWData::ParseInt(Table, Row, CRange, Def.Range, OutErrors);
			}

			Def.SourceName = Table.Get(Row, Table.FindColumn(TEXT("SourceName")));
			Def.Target = XWData::Text(TEXT("NeutralSkills"), Def.Id.ToString(), TEXT("Target"));
			Def.Chance = XWData::Text(TEXT("NeutralSkills"), Def.Id.ToString(), TEXT("Chance"));
			Def.Effect = XWData::Text(TEXT("NeutralSkills"), Def.Id.ToString(), TEXT("Effect"));
			Def.Scaling = XWData::Text(TEXT("NeutralSkills"), Def.Id.ToString(), TEXT("Scaling"));
			Def.Notes = Table.Get(Row, Table.FindColumn(TEXT("Notes")));

			// 已换算（Kind 填了）就要填满；领域是圣徒的，中立池不收
			if (Def.IsConverted())
			{
				if (Def.Kind == ESkillKind::Domain)
				{
					OutErrors.Add(FString::Printf(TEXT("%s the neutral pool takes no Domain skills"), *Table.Where(Row, TEXT("Kind"))));
				}
				if (Table.Get(Row, Table.FindColumn(TEXT("Weapon"))).IsEmpty()) { OutErrors.Add(FString::Printf(TEXT("%s required when Kind is set"), *Table.Where(Row, TEXT("Weapon")))); }
				if (Def.Target.IsEmpty()) { OutErrors.Add(FString::Printf(TEXT("%s: text table needs NeutralSkills.%s.Target when Kind is set"), *Table.Where(Row), *Def.Id.ToString())); }
				if (Def.Effect.IsEmpty()) { OutErrors.Add(FString::Printf(TEXT("%s: text table needs NeutralSkills.%s.Effect when Kind is set"), *Table.Where(Row), *Def.Id.ToString())); }
			}

			if (OutErrors.Num() == ErrorsBefore)
			{
				Ids.Add(Def.Id);
				Names.Add(Def.Name);
				Out.Add(MoveTemp(Def));
			}
		}

		Storage() = MoveTemp(Out);
		Loaded() = true;
	}

	FXWDataTableRegistrar GRegistrar(TEXT("NeutralSkills"), [](TArray<FString>& OutErrors) { Load(OutErrors); });
	FXWTextRefreshRegistrar GText([]() { for (FNeutralSkillDef& D : Storage()) { D.Name = XWData::Text(TEXT("NeutralSkills"), D.Id.ToString(), TEXT("Name")); D.Target = XWData::Text(TEXT("NeutralSkills"), D.Id.ToString(), TEXT("Target")); D.Chance = XWData::Text(TEXT("NeutralSkills"), D.Id.ToString(), TEXT("Chance")); D.Effect = XWData::Text(TEXT("NeutralSkills"), D.Id.ToString(), TEXT("Effect")); D.Scaling = XWData::Text(TEXT("NeutralSkills"), D.Id.ToString(), TEXT("Scaling")); } });   // 切语言时重填显示文字（日语版 T-7）
}

const TArray<FNeutralSkillDef>& GetAll()
{
	if (!Loaded())
	{
		TArray<FString> Errors;
		Load(Errors);
		XWData::LogErrors(TEXT("NeutralSkills"), Errors);
	}
	return Storage();
}

const FNeutralSkillDef* Find(FName Id)
{
	for (const FNeutralSkillDef& Def : GetAll())
	{
		if (Def.Id == Id) { return &Def; }
	}
	return nullptr;
}

const FNeutralSkillDef* FindAny(FName Id)
{
	if (const FNeutralSkillDef* D = Find(Id)) { return D; }
	return XWSignatureSkills::FindGodSkill(Id);
}

void GetConverted(ESkillGrade Grade, TArray<const FNeutralSkillDef*>& Out)
{
	Out.Reset();
	for (const FNeutralSkillDef& Def : GetAll())
	{
		if (Def.Grade == Grade && Def.IsConverted()) { Out.Add(&Def); }
	}
}

} // namespace XWNeutralSkills

// 登记给效果（解耦 J7）：效果查术式的类型、名字，不回头调术式
namespace
{
	FXWEffectSkillLookupRegistrar GEffectSkillLookup(&XWNeutralSkills::FindAny);
}
