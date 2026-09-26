// Copyright Epic Games, Inc. All Rights Reserved.

#include "World/SignatureSkills.h"

#include "Core/XWData.h"
#include "Entity/GodTypes.h"

const TCHAR* GetSkillGradeName(ESkillGrade Grade)
{
	static const TCHAR* Names[] = { TEXT("D"), TEXT("C"), TEXT("B"), TEXT("A"), TEXT("S") };
	return (int32)Grade < UE_ARRAY_COUNT(Names) ? Names[(int32)Grade] : TEXT("?");
}

const TCHAR* GetSkillKindName(ESkillKind Kind)
{
	static const TCHAR* Names[] = { TEXT("主动"), TEXT("被动"), TEXT("追击"), TEXT("领域") };
	return (int32)Kind < UE_ARRAY_COUNT(Names) ? Names[(int32)Kind] : TEXT("?");
}

const TCHAR* GetSkillWeaponName(ESkillWeapon Weapon)
{
	static const TCHAR* Names[] = { TEXT("突袭"), TEXT("阵战"), TEXT("远射"), TEXT("全") };
	return (int32)Weapon < UE_ARRAY_COUNT(Names) ? Names[(int32)Weapon] : TEXT("?");
}

namespace XWSignatureSkills
{

const TCHAR* GetFileName()
{
	return TEXT("SignatureSkills.csv");
}

namespace
{
	TArray<FSignatureSkillDef>& Storage()
	{
		static TArray<FSignatureSkillDef> Table;
		return Table;
	}

	bool& Loaded()
	{
		static bool bLoaded = false;
		return bLoaded;
	}

	/** 读表 + 校验；出错的行不收（硬失败不回退：不拿代码里的东西顶上） */
	void Load(TArray<FString>& OutErrors)
	{
		static const TArray<FString> Required = { TEXT("Id"), TEXT("Name"), TEXT("SourceName"), TEXT("Grade"),
			TEXT("Kind"), TEXT("Weapon"), TEXT("Range"), TEXT("Duration"), TEXT("Target"), TEXT("Chance"), TEXT("Effect"),
			TEXT("Scaling"), TEXT("Pathway"), TEXT("Notes") };
		static const TArray<FString> Grades = { TEXT("D"), TEXT("C"), TEXT("B"), TEXT("A"), TEXT("S") };
		static const TArray<FString> Kinds = { TEXT("主动"), TEXT("被动"), TEXT("追击"), TEXT("领域") };
		static const TArray<FString> Weapons = { TEXT("突袭"), TEXT("阵战"), TEXT("远射"), TEXT("全") };

		TArray<FSignatureSkillDef> Out;
		FXWCsvTable Table;
		XWData::LoadCsv(GetFileName(), Required, Table, OutErrors);

		const int32 CId = Table.FindColumn(TEXT("Id")), CName = Table.FindColumn(TEXT("Name"));
		const int32 CSource = Table.FindColumn(TEXT("SourceName")), CGrade = Table.FindColumn(TEXT("Grade"));
		const int32 CKind = Table.FindColumn(TEXT("Kind")), CWeapon = Table.FindColumn(TEXT("Weapon"));
		const int32 CRange = Table.FindColumn(TEXT("Range")), CTarget = Table.FindColumn(TEXT("Target"));
		const int32 CDuration = Table.FindColumn(TEXT("Duration"));
		const int32 CChance = Table.FindColumn(TEXT("Chance")), CEffect = Table.FindColumn(TEXT("Effect"));
		const int32 CScaling = Table.FindColumn(TEXT("Scaling")), CPathway = Table.FindColumn(TEXT("Pathway"));
		const int32 CNotes = Table.FindColumn(TEXT("Notes"));

		TSet<FName> Ids;
		TSet<FString> Names;
		for (int32 Row = 0; Row < Table.Rows.Num(); ++Row)
		{
			const int32 ErrorsBefore = OutErrors.Num();
			FSignatureSkillDef Def;

			const FString& Id = Table.Get(Row, CId);
			if (!Id.StartsWith(TEXT("Skill.")) || !Id.Mid(6).IsNumeric())
			{
				OutErrors.Add(FString::Printf(TEXT("%s 要写成 Skill.<率土编号>，写的是「%s」"), *Table.Where(Row, TEXT("Id")), *Id));
			}
			Def.Id = FName(*Id);
			if (Ids.Contains(Def.Id)) { OutErrors.Add(FString::Printf(TEXT("%s 编号重复「%s」"), *Table.Where(Row, TEXT("Id")), *Id)); }

			Def.Name = Table.Get(Row, CName);
			if (Def.Name.IsEmpty()) { OutErrors.Add(FString::Printf(TEXT("%s 没填"), *Table.Where(Row, TEXT("Name")))); }
			else if (Names.Contains(Def.Name)) { OutErrors.Add(FString::Printf(TEXT("%s 名字重复「%s」"), *Table.Where(Row, TEXT("Name")), *Def.Name)); }

			int32 Choice = 0;
			if (XWData::ParseChoice(Table, Row, CGrade, Grades, Choice, OutErrors)) { Def.Grade = (ESkillGrade)Choice; }
			if (XWData::ParseChoice(Table, Row, CKind, Kinds, Choice, OutErrors)) { Def.Kind = (ESkillKind)Choice; }
			if (XWData::ParseChoice(Table, Row, CWeapon, Weapons, Choice, OutErrors)) { Def.Weapon = (ESkillWeapon)Choice; }

			if (!Table.Get(Row, CRange).IsEmpty())
			{
				XWData::ParseInt(Table, Row, CRange, Def.Range, OutErrors);
			}
			if (!Table.Get(Row, CDuration).IsEmpty())
			{
				if (Def.Kind != ESkillKind::Domain)
				{
					OutErrors.Add(FString::Printf(TEXT("%s 只有领域能填持续回合"), *Table.Where(Row, TEXT("Duration"))));
				}
				XWData::ParseInt(Table, Row, CDuration, Def.Duration, OutErrors);
			}

			const FString& Pathway = Table.Get(Row, CPathway);
			if (!Pathway.IsEmpty())
			{
				Def.Pathway = FName(*Pathway);
				if (!XWPantheonContent::FindPathway(Def.Pathway))
				{
					OutErrors.Add(FString::Printf(TEXT("%s 没有途径「%s」"), *Table.Where(Row, TEXT("Pathway")), *Pathway));
				}
			}

			Def.SourceName = Table.Get(Row, CSource);
			Def.Target = Table.Get(Row, CTarget);
			Def.Chance = Table.Get(Row, CChance);
			Def.Effect = Table.Get(Row, CEffect);
			Def.Scaling = Table.Get(Row, CScaling);
			Def.Notes = Table.Get(Row, CNotes);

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

	FXWDataTableRegistrar GRegistrar(TEXT("SignatureSkills"), [](TArray<FString>& OutErrors) { Load(OutErrors); });
}

const TArray<FSignatureSkillDef>& GetAll()
{
	if (!Loaded())
	{
		TArray<FString> Errors;
		Load(Errors);
		XWData::LogErrors(TEXT("SignatureSkills"), Errors);
	}
	return Storage();
}

const FSignatureSkillDef* Find(FName Id)
{
	for (const FSignatureSkillDef& Def : GetAll())
	{
		if (Def.Id == Id) { return &Def; }
	}
	return nullptr;
}

} // namespace XWSignatureSkills
