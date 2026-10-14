// Copyright Epic Games, Inc. All Rights Reserved.

#include "World/SignatureSkills.h"

#include "Core/XWData.h"
#include "Entity/GodTypes.h"
#include "World/NeutralSkillPool.h"
#include "Core/XWText.h"

const TCHAR* GetSkillGradeName(ESkillGrade Grade)
{
	static const TCHAR* Names[] = { TEXT("D"), TEXT("C"), TEXT("B"), TEXT("A"), TEXT("S") };
	return (int32)Grade < UE_ARRAY_COUNT(Names) ? Names[(int32)Grade] : TEXT("?");
}

/** 英文 Id（日语版 T-1a）：数据表、JSON 里认这个；显示名用 GetSkillGradeName */
const TCHAR* GetSkillGradeId(ESkillGrade Value)
{
	switch (Value)
	{
	case ESkillGrade::D: return TEXT("D");
	case ESkillGrade::C: return TEXT("C");
	case ESkillGrade::B: return TEXT("B");
	case ESkillGrade::A: return TEXT("A");
	case ESkillGrade::S: return TEXT("S");
	default: return TEXT("?");
	}
}

const TCHAR* GetSkillKindName(ESkillKind Kind)
{
	static const TCHAR* Names[] = { TEXT("Enum.ESkillKind.Active"), TEXT("Enum.ESkillKind.Passive"), TEXT("Enum.ESkillKind.Pursuit"), TEXT("Enum.ESkillKind.Domain") };
	return (int32)Kind < UE_ARRAY_COUNT(Names) ? XWText::Ptr(Names[(int32)Kind]) : TEXT("?");
}

/** 英文 Id（日语版 T-1a）：数据表、JSON 里认这个；显示名用 GetSkillKindName */
const TCHAR* GetSkillKindId(ESkillKind Value)
{
	switch (Value)
	{
	case ESkillKind::Active: return TEXT("Active");
	case ESkillKind::Passive: return TEXT("Passive");
	case ESkillKind::Pursuit: return TEXT("Pursuit");
	case ESkillKind::Domain: return TEXT("Domain");
	default: return TEXT("?");
	}
}

const TCHAR* GetSkillWeaponName(ESkillWeapon Weapon)
{
	static const TCHAR* Names[] = { TEXT("Enum.ESkillWeapon.Raid"), TEXT("Enum.ESkillWeapon.Melee"), TEXT("Enum.ESkillWeapon.Ranged"), TEXT("Enum.ESkillWeapon.Any") };
	return (int32)Weapon < UE_ARRAY_COUNT(Names) ? XWText::Ptr(Names[(int32)Weapon]) : TEXT("?");
}

/** 英文 Id（日语版 T-1a）：数据表、JSON 里认这个；显示名用 GetSkillWeaponName */
const TCHAR* GetSkillWeaponId(ESkillWeapon Value)
{
	switch (Value)
	{
	case ESkillWeapon::Raid: return TEXT("Raid");
	case ESkillWeapon::Melee: return TEXT("Melee");
	case ESkillWeapon::Ranged: return TEXT("Ranged");
	case ESkillWeapon::Any: return TEXT("Any");
	default: return TEXT("?");
	}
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

	/** 神赐术式的构筑格式副本与各自的途径（读表时一起重建） */
	TArray<FNeutralSkillDef>& GodSkills() { static TArray<FNeutralSkillDef> Table; return Table; }
	TArray<FName>& GodPathways() { static TArray<FName> Table; return Table; }

	void BuildGodSkills()
	{
		TArray<FNeutralSkillDef>& Out = GodSkills();
		TArray<FName>& Paths = GodPathways();
		Out.Reset();
		Paths.Reset();
		for (const FSignatureSkillDef& Def : Storage())
		{
			if (!Def.IsReservedForPathway() || Def.Kind == ESkillKind::Domain) { continue; }
			FNeutralSkillDef N;
			N.Id = Def.Id;
			N.Name = Def.Name;
			N.SourceName = Def.SourceName;
			N.Grade = Def.Grade;
			N.Kind = Def.Kind;
			N.Weapons.Add(Def.Weapon);
			N.Range = Def.Range;
			N.Target = Def.Target;
			N.Chance = Def.Chance;
			N.Effect = Def.Effect;
			N.Scaling = Def.Scaling;
			N.Notes = Def.Notes;
			Out.Add(MoveTemp(N));
			Paths.Add(Def.Pathway);
		}
	}

	/** 读表 + 校验；出错的行不收（硬失败不回退：不拿代码里的东西顶上） */
	void Load(TArray<FString>& OutErrors)
	{
		static const TArray<FString> Required = { TEXT("Id"), TEXT("SourceName"), TEXT("Grade"),
			TEXT("Kind"), TEXT("Weapon"), TEXT("Range"), TEXT("Duration"),
			TEXT("Pathway"), TEXT("Notes") };   // 名字、目标、发动率、效果、吃什么属性在文字表 SignatureSkills.<Id>.*（日语版 T-7b）
		// 格子里写英文 Id（日语版 T-1a）
		TArray<FString> Grades, Kinds, Weapons;
		for (int32 I = 0; I < (int32)ESkillGrade::Num; ++I) { Grades.Add(GetSkillGradeId((ESkillGrade)I)); }
		for (int32 I = 0; I < (int32)ESkillKind::Num; ++I) { Kinds.Add(GetSkillKindId((ESkillKind)I)); }
		for (int32 I = 0; I < (int32)ESkillWeapon::Num; ++I) { Weapons.Add(GetSkillWeaponId((ESkillWeapon)I)); }

		TArray<FSignatureSkillDef> Out;
		FXWCsvTable Table;
		XWData::LoadCsv(GetFileName(), Required, Table, OutErrors);

		const int32 CId = Table.FindColumn(TEXT("Id"));
		const int32 CSource = Table.FindColumn(TEXT("SourceName")), CGrade = Table.FindColumn(TEXT("Grade"));
		const int32 CKind = Table.FindColumn(TEXT("Kind")), CWeapon = Table.FindColumn(TEXT("Weapon"));
		const int32 CRange = Table.FindColumn(TEXT("Range"));
		const int32 CDuration = Table.FindColumn(TEXT("Duration"));
				const int32 CPathway = Table.FindColumn(TEXT("Pathway"));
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
				OutErrors.Add(FString::Printf(TEXT("%s must be Skill.<number>, got \"%s\""), *Table.Where(Row, TEXT("Id")), *Id));
			}
			Def.Id = FName(*Id);
			if (Ids.Contains(Def.Id)) { OutErrors.Add(FString::Printf(TEXT("%s duplicate number \"%s\""), *Table.Where(Row, TEXT("Id")), *Id)); }

			Def.Name = XWData::Text(TEXT("SignatureSkills"), Def.Id.ToString(), TEXT("Name"));
			if (Def.Name.IsEmpty()) { OutErrors.Add(FString::Printf(TEXT("%s is empty"), *Table.Where(Row, TEXT("Name")))); }
			else if (Names.Contains(Def.Name)) { OutErrors.Add(FString::Printf(TEXT("%s duplicate name \"%s\""), *Table.Where(Row, TEXT("Name")), *Def.Name)); }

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
					OutErrors.Add(FString::Printf(TEXT("%s only Domain skills take Duration"), *Table.Where(Row, TEXT("Duration"))));
				}
				XWData::ParseInt(Table, Row, CDuration, Def.Duration, OutErrors);
			}

			const FString& Pathway = Table.Get(Row, CPathway);
			if (!Pathway.IsEmpty())
			{
				Def.Pathway = FName(*Pathway);
				if (!XWPantheonContent::FindPathway(Def.Pathway))
				{
					OutErrors.Add(FString::Printf(TEXT("%s no pathway \"%s\""), *Table.Where(Row, TEXT("Pathway")), *Pathway));
				}
			}

			Def.SourceName = Table.Get(Row, CSource);
			Def.Target = XWData::Text(TEXT("SignatureSkills"), Def.Id.ToString(), TEXT("Target"));
			Def.Chance = XWData::Text(TEXT("SignatureSkills"), Def.Id.ToString(), TEXT("Chance"));
			Def.Effect = XWData::Text(TEXT("SignatureSkills"), Def.Id.ToString(), TEXT("Effect"));
			Def.Scaling = XWData::Text(TEXT("SignatureSkills"), Def.Id.ToString(), TEXT("Scaling"));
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
		BuildGodSkills();
	}

	FXWDataTableRegistrar GRegistrar(TEXT("SignatureSkills"), [](TArray<FString>& OutErrors) { Load(OutErrors); });
	// 切语言时重填显示文字（日语版 T-7b）：神赐术式的构筑副本跟着在原地重填，不重建
	FXWTextRefreshRegistrar GText([]()
	{
		for (FSignatureSkillDef& D : Storage()) { D.Name = XWData::Text(TEXT("SignatureSkills"), D.Id.ToString(), TEXT("Name")); D.Target = XWData::Text(TEXT("SignatureSkills"), D.Id.ToString(), TEXT("Target")); D.Chance = XWData::Text(TEXT("SignatureSkills"), D.Id.ToString(), TEXT("Chance")); D.Effect = XWData::Text(TEXT("SignatureSkills"), D.Id.ToString(), TEXT("Effect")); D.Scaling = XWData::Text(TEXT("SignatureSkills"), D.Id.ToString(), TEXT("Scaling")); }
		for (FNeutralSkillDef& N : GodSkills()) { N.Name = XWData::Text(TEXT("SignatureSkills"), N.Id.ToString(), TEXT("Name")); N.Target = XWData::Text(TEXT("SignatureSkills"), N.Id.ToString(), TEXT("Target")); N.Chance = XWData::Text(TEXT("SignatureSkills"), N.Id.ToString(), TEXT("Chance")); N.Effect = XWData::Text(TEXT("SignatureSkills"), N.Id.ToString(), TEXT("Effect")); N.Scaling = XWData::Text(TEXT("SignatureSkills"), N.Id.ToString(), TEXT("Scaling")); }
	});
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

const FNeutralSkillDef* FindGodSkill(FName Id)
{
	if (Id.IsNone()) { return nullptr; }
	GetAll();
	for (const FNeutralSkillDef& D : GodSkills())
	{
		if (D.Id == Id) { return &D; }
	}
	return nullptr;
}

FName GetGodSkillPathway(FName Id)
{
	if (Id.IsNone()) { return NAME_None; }
	GetAll();
	const TArray<FNeutralSkillDef>& All = GodSkills();
	for (int32 I = 0; I < All.Num(); ++I)
	{
		if (All[I].Id == Id) { return GodPathways()[I]; }
	}
	return NAME_None;
}

void GetGodSkills(FName Pathway, TArray<const FNeutralSkillDef*>& Out)
{
	Out.Reset();
	GetAll();
	const TArray<FNeutralSkillDef>& All = GodSkills();
	for (int32 I = 0; I < All.Num(); ++I)
	{
		if (GodPathways()[I] == Pathway) { Out.Add(&All[I]); }
	}
}

} // namespace XWSignatureSkills
