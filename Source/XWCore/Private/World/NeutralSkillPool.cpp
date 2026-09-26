// Copyright Epic Games, Inc. All Rights Reserved.

#include "World/NeutralSkillPool.h"

#include "Core/XWData.h"

namespace XWNeutralSkills
{

namespace
{
	const TCHAR* FileName = TEXT("NeutralSkills.csv");

	TArray<FNeutralSkillRef>& Storage()
	{
		static TArray<FNeutralSkillRef> Table;
		return Table;
	}

	bool& Loaded()
	{
		static bool bLoaded = false;
		return bLoaded;
	}

	/** 读表 + 校验（2026-09-26 起数据驱动，H-13；原来写死在这个文件里，靠 Git 兜底） */
	void Load(TArray<FString>& OutErrors)
	{
		static const TArray<FString> Required = { TEXT("Id"), TEXT("Name"), TEXT("Grade"), TEXT("Notes") };
		static const TArray<FString> Grades = { TEXT("A"), TEXT("S") };   // 与 ENeutralSkillGrade 同序

		TArray<FNeutralSkillRef> Out;
		FXWCsvTable Table;
		XWData::LoadCsv(FileName, Required, Table, OutErrors);

		const int32 CId = Table.FindColumn(TEXT("Id")), CName = Table.FindColumn(TEXT("Name"));
		const int32 CGrade = Table.FindColumn(TEXT("Grade"));

		TSet<FName> Ids;
		for (int32 Row = 0; Row < Table.Rows.Num(); ++Row)
		{
			const int32 ErrorsBefore = OutErrors.Num();
			FNeutralSkillRef Ref;
			const FString& Id = Table.Get(Row, CId);
			if (!Id.StartsWith(TEXT("Skill.")) || !Id.Mid(6).IsNumeric())
			{
				OutErrors.Add(FString::Printf(TEXT("%s 要写成 Skill.<率土编号>，写的是「%s」"), *Table.Where(Row, TEXT("Id")), *Id));
			}
			Ref.Id = FName(*Id);
			if (Ids.Contains(Ref.Id)) { OutErrors.Add(FString::Printf(TEXT("%s 编号重复「%s」"), *Table.Where(Row, TEXT("Id")), *Id)); }
			Ref.Name = Table.Get(Row, CName);
			int32 Grade = 0;
			if (XWData::ParseChoice(Table, Row, CGrade, Grades, Grade, OutErrors)) { Ref.Grade = (ENeutralSkillGrade)Grade; }

			if (OutErrors.Num() == ErrorsBefore)
			{
				Ids.Add(Ref.Id);
				Out.Add(MoveTemp(Ref));
			}
		}

		Storage() = MoveTemp(Out);
		Loaded() = true;
	}

	FXWDataTableRegistrar GRegistrar(TEXT("NeutralSkills"), [](TArray<FString>& OutErrors) { Load(OutErrors); });
}

const TArray<FNeutralSkillRef>& GetAll()
{
	if (!Loaded())
	{
		TArray<FString> Errors;
		Load(Errors);
		XWData::LogErrors(TEXT("NeutralSkills"), Errors);
	}
	return Storage();
}

const FNeutralSkillRef* Find(FName Id)
{
	for (const FNeutralSkillRef& Ref : GetAll())
	{
		if (Ref.Id == Id) { return &Ref; }
	}
	return nullptr;
}

} // namespace XWNeutralSkills
