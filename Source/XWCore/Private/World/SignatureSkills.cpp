// Copyright Epic Games, Inc. All Rights Reserved.

#include "World/SignatureSkills.h"

#include "Core/XWData.h"
#include "Entity/GodTypes.h"
#include "World/NeutralSkillPool.h"
#include "Core/XWText.h"
#include "Algo/StableSort.h"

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

	/** 神赐术式的构筑格式副本与各自的途径、打法（读表时一起重建） */
	TArray<FNeutralSkillDef>& GodSkills() { static TArray<FNeutralSkillDef> Table; return Table; }
	TArray<FName>& GodPathways() { static TArray<FName> Table; return Table; }
	TArray<FName>& GodPlaystyles() { static TArray<FName> Table; return Table; }

	/** 神赐打法（`Playstyles.csv`，第 4 步 4e-3）：行序 = 晋升弹窗里的顺序 */
	struct FPlaystyleRow { FName Id; FName Pathway; FName School; };   // 流派 2.0 落地 B6-18
	TArray<FPlaystyleRow>& Playstyles() { static TArray<FPlaystyleRow> Table; return Table; }

	void LoadPlaystyles(TArray<FString>& OutErrors)
	{
		static const TArray<FString> Required = { TEXT("Id"), TEXT("Pathway"), TEXT("School") };
		TArray<FPlaystyleRow> Out;
		FXWCsvTable Table;
		XWData::LoadCsv(TEXT("Playstyles.csv"), Required, Table, OutErrors);
		const int32 CId = Table.FindColumn(TEXT("Id")), CPathway = Table.FindColumn(TEXT("Pathway"));
		for (int32 Row = 0; Row < Table.Rows.Num(); ++Row)
		{
			FPlaystyleRow R;
			R.Id = FName(*Table.Get(Row, CId));
			R.Pathway = FName(*Table.Get(Row, CPathway));
			R.School = FName(*Table.Get(Row, Table.FindColumn(TEXT("School"))));
			if (!XWNeutralSkills::IsSchoolId(R.School)) { OutErrors.Add(FString::Printf(TEXT("%s unknown school \"%s\""), *Table.Where(Row, TEXT("School")), *R.School.ToString())); continue; }
			if (R.Id.IsNone() || Out.ContainsByPredicate([&R](const FPlaystyleRow& O) { return O.Id == R.Id; }))
			{
				OutErrors.Add(FString::Printf(TEXT("%s empty or duplicate playstyle"), *Table.Where(Row, TEXT("Id"))));
				continue;
			}
			if (!XWPantheonContent::FindPathway(R.Pathway)) { OutErrors.Add(FString::Printf(TEXT("%s no pathway \"%s\""), *Table.Where(Row, TEXT("Pathway")), *R.Pathway.ToString())); continue; }
			Out.Add(R);
		}
		Playstyles() = MoveTemp(Out);
	}

	int32 PlaystyleIndex(FName Id)
	{
		return Playstyles().IndexOfByPredicate([Id](const FPlaystyleRow& R) { return R.Id == Id; });
	}

	/** 每种打法正好 2 条术式 + 1 个领域，每条途径正好 3 种（术式卡「神赐池」） */
	void CheckPlaystyles(const TArray<FSignatureSkillDef>& Rows, TArray<FString>& OutErrors)
	{
		TMap<FName, int32> PerPathway;
		for (const FPlaystyleRow& P : Playstyles())
		{
			int32 Skills = 0, Domains = 0;
			for (const FSignatureSkillDef& D : Rows)
			{
				if (D.Playstyle != P.Id) { continue; }
				(D.Kind == ESkillKind::Domain ? Domains : Skills) += 1;
			}
			if (Skills != 2 || Domains != 1)
			{
				OutErrors.Add(FString::Printf(TEXT("playstyle %s has %d skills and %d domains (want 2 + 1)"), *P.Id.ToString(), Skills, Domains));
			}
			PerPathway.FindOrAdd(P.Pathway) += 1;
		}
		for (const TPair<FName, int32>& E : PerPathway)
		{
			if (E.Value != 3) { OutErrors.Add(FString::Printf(TEXT("pathway %s has %d playstyles (want 3)"), *E.Key.ToString(), E.Value)); }
		}
	}

	void BuildGodSkills()
	{
		TArray<FNeutralSkillDef>& Out = GodSkills();
		TArray<FName>& Paths = GodPathways();
		TArray<FName>& Styles = GodPlaystyles();
		Out.Reset();
		Paths.Reset();
		Styles.Reset();
		for (const FSignatureSkillDef& Def : Storage())
		{
			if (!Def.IsReservedForPathway()) { continue; }   // 神赐领域也收（第 4 步 4e-2a：效果查术式、挑人认领域）
			FNeutralSkillDef N;
			N.Id = Def.Id;
			N.Name = Def.Name;
			N.School = Def.School;
			N.Link = Def.Link;
			N.Grade = Def.Grade;
			N.Kind = Def.Kind;
			N.Range = Def.Range;
			N.Target = Def.Target;
			N.Chance = Def.Chance;
			N.Effect = Def.Effect;
			N.Scaling = Def.Scaling;
			N.Notes = Def.Notes;
			Out.Add(MoveTemp(N));
			Paths.Add(Def.Pathway);
			Styles.Add(Def.Playstyle);
		}
	}

	/** 读表 + 校验；出错的行不收（硬失败不回退：不拿代码里的东西顶上） */
	void Load(TArray<FString>& OutErrors)
	{
		static const TArray<FString> Required = { TEXT("Id"), TEXT("Grade"),
			TEXT("Kind"), TEXT("Range"), TEXT("Duration"),
			TEXT("Pathway"), TEXT("Playstyle"), TEXT("School"), TEXT("Link"), TEXT("Notes") };   // SourceName 2.0 落地 B6-18 删   // 名字、目标、发动率、效果、吃什么属性在文字表 SignatureSkills.<Id>.*（日语版 T-7b）
		// 格子里写英文 Id（日语版 T-1a）
		TArray<FString> Grades, Kinds;
		for (int32 I = 0; I < (int32)ESkillGrade::Num; ++I) { Grades.Add(GetSkillGradeId((ESkillGrade)I)); }
		for (int32 I = 0; I < (int32)ESkillKind::Num; ++I) { Kinds.Add(GetSkillKindId((ESkillKind)I)); }

		LoadPlaystyles(OutErrors);
		TArray<FSignatureSkillDef> Out;
		FXWCsvTable Table;
		XWData::LoadCsv(GetFileName(), Required, Table, OutErrors);

		const int32 CId = Table.FindColumn(TEXT("Id"));
		const int32 CGrade = Table.FindColumn(TEXT("Grade"));
		const int32 CKind = Table.FindColumn(TEXT("Kind"));
		const int32 CRange = Table.FindColumn(TEXT("Range"));
		const int32 CDuration = Table.FindColumn(TEXT("Duration"));
		const int32 CPathway = Table.FindColumn(TEXT("Pathway"));
		const int32 CPlaystyle = Table.FindColumn(TEXT("Playstyle"));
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

			// 打法（第 4 步 4e-3）：神赐必填、要是本途径的；不是神赐的不填
			const FString& Style = Table.Get(Row, CPlaystyle);
			if (!Style.IsEmpty())
			{
				Def.Playstyle = FName(*Style);
				const int32 StyleIndex = PlaystyleIndex(Def.Playstyle);
				if (StyleIndex == INDEX_NONE) { OutErrors.Add(FString::Printf(TEXT("%s no playstyle \"%s\""), *Table.Where(Row, TEXT("Playstyle")), *Style)); }
				else if (Playstyles()[StyleIndex].Pathway != Def.Pathway) { OutErrors.Add(FString::Printf(TEXT("%s playstyle \"%s\" is not of pathway \"%s\""), *Table.Where(Row, TEXT("Playstyle")), *Style, *Pathway)); }
			}
			else if (!Pathway.IsEmpty()) { OutErrors.Add(FString::Printf(TEXT("%s god skills need a playstyle"), *Table.Where(Row, TEXT("Playstyle")))); }

			Def.School = FName(*Table.Get(Row, Table.FindColumn(TEXT("School"))));   // 空 = 跟打法（B6-18）
			if (Def.School.IsNone() && !Def.Playstyle.IsNone() && PlaystyleIndex(Def.Playstyle) != INDEX_NONE) { Def.School = Playstyles()[PlaystyleIndex(Def.Playstyle)].School; }
			if (!Def.School.IsNone() && !XWNeutralSkills::IsSchoolId(Def.School)) { OutErrors.Add(FString::Printf(TEXT("%s unknown school \"%s\""), *Table.Where(Row, TEXT("School")), *Def.School.ToString())); }
			Def.Link = FName(*Table.Get(Row, Table.FindColumn(TEXT("Link"))));
			if (!Def.Link.IsNone() && !XWNeutralSkills::IsLinkId(Def.Link)) { OutErrors.Add(FString::Printf(TEXT("%s unknown link \"%s\""), *Table.Where(Row, TEXT("Link")), *Def.Link.ToString())); }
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

		CheckPlaystyles(Out, OutErrors);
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
		if (GodPathways()[I] == Pathway) { Out.Add(&All[I]); }   // 领域也在内（第 4 步 4e-3：晋升 9 选 1）
	}
	// 按打法的表序，每种打法先术式、后领域；同组照 CSV 顺序（稳定排序）
	Algo::StableSortBy(Out, [](const FNeutralSkillDef* S)
	{
		return PlaystyleIndex(GetGodSkillPlaystyle(S->Id)) * 2 + (S->Kind == ESkillKind::Domain ? 1 : 0);
	});
}

FName GetGodSkillPlaystyle(FName Id)
{
	if (Id.IsNone()) { return NAME_None; }
	GetAll();
	const TArray<FNeutralSkillDef>& All = GodSkills();
	for (int32 I = 0; I < All.Num(); ++I)
	{
		if (All[I].Id == Id) { return GodPlaystyles()[I]; }
	}
	return NAME_None;
}

FString GetPlaystyleName(FName Playstyle)
{
	return XWData::Text(TEXT("Playstyles"), Playstyle.ToString(), TEXT("Name"));
}

} // namespace XWSignatureSkills
