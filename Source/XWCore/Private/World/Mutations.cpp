// Copyright Epic Games, Inc. All Rights Reserved.

#include "World/Mutations.h"

#include "Core/XWData.h"
#include "Core/XWText.h"
#include "Entity/EntityRegistry.h"
#include "Entity/PersonTypes.h"
#include "World/SkillEffects.h"
#include "World/XWWorld.h"
#include "Core/XWDiag.h"

namespace XWMutation
{

namespace
{
	const TCHAR* File = TEXT("Mutations.csv");

	TArray<FMutationDef>& Storage() { static TArray<FMutationDef> Table; return Table; }
	bool& Loaded() { static bool b = false; return b; }

	void Load(TArray<FString>& OutErrors)
	{
		static const TArray<FString> Required = { TEXT("Pathway"), TEXT("Effects"), TEXT("Affix2"), TEXT("Affix3") };
		TArray<FMutationDef> Out;
		FXWCsvTable T;
		XWData::LoadCsv(File, Required, T, OutErrors);
		auto Cell = [&T](int32 Row, const TCHAR* Name) { return T.Get(Row, T.FindColumn(Name)).TrimStartAndEnd(); };

		TSet<FName> Seen;
		for (int32 Row = 0; Row < T.Rows.Num(); ++Row)
		{
			const int32 Before = OutErrors.Num();
			FMutationDef D;
			D.Pathway = FName(*Cell(Row, TEXT("Pathway")));
			D.Name = XWData::Text(TEXT("Mutations"), D.Pathway.ToString(), TEXT("Name"), &OutErrors);
			if (D.Pathway.IsNone() || Seen.Contains(D.Pathway)) { OutErrors.Add(T.Where(Row, TEXT("Pathway")) + TEXT(" empty or duplicate")); }
			FString Error;
			if (!XWModifiers::ParseEntries(Cell(Row, TEXT("Effects")), D.Effects, Error)) { OutErrors.Add(T.Where(Row, TEXT("Effects")) + TEXT(" ") + Error); }
			D.Affix2 = FName(*Cell(Row, TEXT("Affix2")));
			D.Affix3 = FName(*Cell(Row, TEXT("Affix3")));
			if (OutErrors.Num() == Before)
			{
				Seen.Add(D.Pathway);
				Out.Add(MoveTemp(D));
			}
		}
		Storage() = MoveTemp(Out);
		Loaded() = true;
	}

	FXWDataTableRegistrar GTable(TEXT("Mutations"), [](TArray<FString>& OutErrors) { Load(OutErrors); });
	FXWTextRefreshRegistrar GText([]() { for (FMutationDef& D : Storage()) { D.Name = XWData::Text(TEXT("Mutations"), D.Pathway.ToString(), TEXT("Name")); } });

	/** 跨表：四维只写人的效果；词条都是 `SkillEffects.json` 里的 `Affix.*` */
	struct FCheck
	{
		FCheck()
		{
			XWData::RegisterCheck(TEXT("Mutations references"), [](TArray<FString>& OutErrors)
			{
				for (const FMutationDef& D : Storage())
				{
					for (const FModifierEntry& E : D.Effects)
					{
						const FModifierEffectDef* Effect = XWModifiers::FindEffect(E.Effect);
						if (!Effect || Effect->Scope != EModifierScope::Person) { OutErrors.Add(FString::Printf(TEXT("%s %s effect \"%s\" must be a person effect"), File, *D.Pathway.ToString(), *E.Effect.ToString())); }
					}
					for (FName Affix : { D.Affix2, D.Affix3 })
					{
						if (!XWSkillEffects::IsAffixId(Affix) || !XWSkillEffects::Find(Affix)) { OutErrors.Add(FString::Printf(TEXT("%s %s affix \"%s\" is not an Affix.* in SkillEffects.json"), File, *D.Pathway.ToString(), *Affix.ToString())); }
					}
				}
			});
		}
	} GCheck;

	/** 效果骨架的提供方：身上有异化的人拿到那一行的四维 */
	void Provide(const FXWWorld& World, const FModifierTarget& Target, const FModifierQuery& Query, TArray<FModifierHit>& Out)
	{
		XW_DIAG_SCOPE("Mod: Mutations");   // 性能取样（L9c 加成提速）
		if (Target.Scope != EModifierScope::Person) { return; }
		const FPerson* P = World.GetEntities().FindPerson(Target.Person);
		const FMutationDef* Def = P && !P->Mutation.IsNone() ? Find(P->Mutation) : nullptr;
		if (!Def) { return; }
		for (const FModifierEntry& E : Def->Effects)
		{
			if (!Query.Wants(E.Effect)) { continue; }
			FModifierHit& Hit = Out.AddDefaulted_GetRef();
			Hit.SourceKind = TEXT("Mutation");
			Hit.SourceId = Def->Pathway;
			if (Query.bNames) { Hit.SourceName = Def->Name; }
			Hit.Entry = E;
		}
	}
	FXWModifierProviderRegistrar GProvider(&Provide);
}

const TArray<FMutationDef>& GetAll()
{
	if (!Loaded())
	{
		TArray<FString> Errors;
		Load(Errors);
		XWData::LogErrors(TEXT("Mutations"), Errors);
	}
	return Storage();
}

const FMutationDef* Find(FName Pathway)
{
	for (const FMutationDef& D : GetAll()) { if (D.Pathway == Pathway) { return &D; } }
	return nullptr;
}

FString Describe(const FMutationDef& Def)
{
	const FString Sep = XWText::Str(TEXT("Common.ListSep"));
	return XWText::Fmt(TEXT("Mutation.Line"), TEXT("Name"), FText::FromString(Def.Name), TEXT("Effects"), FText::FromString(XWModifiers::DescribeEntries(Def.Effects, Sep)),
		TEXT("Affixes"), FText::FromString(XWSkillEffects::GetAffixText(Def.Affix2) + Sep + XWSkillEffects::GetAffixText(Def.Affix3)));
}

} // namespace XWMutation
