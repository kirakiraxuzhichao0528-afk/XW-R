// Copyright Epic Games, Inc. All Rights Reserved.

#include "World/Institutions.h"
#include "Core/XWDiag.h"

#include "Core/XWData.h"
#include "Core/XWText.h"
#include "Entity/EntityRegistry.h"
#include "Progress/CivilizationProgress.h"
#include "Progress/ProgressTree.h"
#include "World/Chronicle.h"
#include "World/Network.h"
#include "World/WorldEvents.h"
#include "World/Regime.h"
#include "World/XWWorld.h"

namespace XWInstitutions
{

namespace
{
	const TCHAR* OrganOfKind = TEXT("OrganOf");

	TArray<FInstitutionDef>& Rows() { static TArray<FInstitutionDef> A; return A; }
	bool& Loaded() { static bool bValue = false; return bValue; }

	void Load(TArray<FString>& OutErrors)
	{
		TArray<FInstitutionDef> Out;
		FXWCsvTable T;
		if (XWData::LoadCsv(TEXT("Institutions.csv"), { TEXT("Id"), TEXT("Tier"), TEXT("Unlock"), TEXT("Line"), TEXT("Replaces"), TEXT("PolicySlots"), TEXT("CentralizationAdd"), TEXT("CourtSegment") }, T, OutErrors))
		{
			for (int32 Row = 0; Row < T.Rows.Num(); ++Row)
			{
				FInstitutionDef& D = Out.AddDefaulted_GetRef();
				D.Id = FName(T.Get(Row, T.FindColumn(TEXT("Id"))));
				D.Tier = FCString::Atoi(*T.Get(Row, T.FindColumn(TEXT("Tier"))));
				D.Unlock = FName(T.Get(Row, T.FindColumn(TEXT("Unlock"))));
				D.Line = FName(T.Get(Row, T.FindColumn(TEXT("Line"))));
				TArray<FString> Items;
				XWData::SplitList(T.Get(Row, T.FindColumn(TEXT("Replaces"))), Items);
				for (const FString& I : Items) { D.Replaces.Add(FName(I.TrimStartAndEnd())); }
				D.PolicySlots = FCString::Atoi(*T.Get(Row, T.FindColumn(TEXT("PolicySlots"))));
				D.CentralizationAdd = FCString::Atof(*T.Get(Row, T.FindColumn(TEXT("CentralizationAdd"))));
				Items.Reset();
				XWData::SplitList(T.Get(Row, T.FindColumn(TEXT("CourtSegment"))), Items);
				for (const FString& I : Items) { D.CourtSegments.Add(FName(I.TrimStartAndEnd())); }
				D.DisplayName = XWData::Text(TEXT("Institutions"), D.Id.ToString(), TEXT("Name"), &OutErrors);
				if (D.Id.IsNone() || D.Unlock.IsNone()) { OutErrors.Add(T.Where(Row, TEXT("Id")) + TEXT(" missing Id or Unlock")); }
			}
			for (const FInstitutionDef& D : Out)
			{
				for (FName R : D.Replaces) { if (!Out.ContainsByPredicate([R](const FInstitutionDef& X) { return X.Id == R; })) { OutErrors.Add(FString::Printf(TEXT("Institutions.csv: %s replaces unknown %s"), *D.Id.ToString(), *R.ToString())); } }
			}
		}
		Rows() = MoveTemp(Out);
		Loaded() = true;
	}

	FXWDataTableRegistrar GTable(TEXT("Institutions"), [](TArray<FString>& OutErrors) { Load(OutErrors); });
	bool UnlockExists(FName Id) { return GetAll().ContainsByPredicate([Id](const FInstitutionDef& D) { return D.Unlock == Id; }); }
	FString UnlockName(FName Id)   // 这颗星立起来的机构名（同一阶几部用顿号一类的分隔连起来）
	{
		TArray<FString> Names;
		for (const FInstitutionDef& D : GetAll()) { if (D.Unlock == Id) { Names.Add(D.DisplayName); } }
		return FString::Join(Names, *XWText::Str(TEXT("StarChart.EffectsSep")));
	}
	FXWUnlockTargetRegistrar GUnlockTarget(EUnlockType::Institution, &UnlockExists, &UnlockName);   // 星上的机构解锁要对得上表；名字给星位图

	FXWTextRefreshRegistrar GText([]() { for (FInstitutionDef& D : Rows()) { D.DisplayName = XWData::Text(TEXT("Institutions"), D.Id.ToString(), TEXT("Name")); } });

	void Ensure()
	{
		if (!Loaded()) { TArray<FString> E; Load(E); XWData::LogErrors(TEXT("Institutions"), E); }
	}

	/** 哪个立着的机构接替了它（没有返回 nullptr） */
	const FInstitutionDef* SupersededBy(const FXWWorld& World, FCivilizationHandle Civ, FName Id)
	{
		for (const FInstitutionDef& D : GetAll())
		{
			if (D.Replaces.Contains(Id) && IsFounded(World, Civ, D.Id)) { return &D; }
		}
		return nullptr;
	}

}

const TArray<FInstitutionDef>& GetAll()
{
	Ensure();
	return Rows();
}

const FInstitutionDef* Find(FName Id)
{
	return GetAll().FindByPredicate([Id](const FInstitutionDef& D) { return D.Id == Id; });
}

int32 GetOrganization(const FXWWorld& World, FCivilizationHandle Civ, FName Institution)
{
	return XWRegime::GetOrganization(World, Civ, Institution);
}

bool IsFounded(const FXWWorld& World, FCivilizationHandle Civ, FName Institution)
{
	return GetOrganization(World, Civ, Institution) != INDEX_NONE;
}

bool WasFounded(const FXWWorld& World, FCivilizationHandle Civ, FName Institution)
{
	return IsFounded(World, Civ, Institution) || SupersededBy(World, Civ, Institution) != nullptr;
}

bool IsUnlocked(const FXWWorld& World, FCivilizationHandle Civ, const FInstitutionDef& Def)
{
	const FCivilization* C = World.GetEntities().FindCivilization(Civ);
	return C && XWProgress::IsUnlocked(EUnlockType::Institution, Def.Unlock, C->Progress, World.GetTrees());
}

bool Found(FXWWorld& World, FCivilizationHandle Civ, FName Institution, FName Reason)
{
	const FInstitutionDef* Def = Find(Institution);
	const FCivilization* C = World.GetEntities().FindCivilization(Civ);
	if (!Def || !C || IsFounded(World, Civ, Institution) || SupersededBy(World, Civ, Institution)) { return false; }
	const FString Name = XWText::Fmt(TEXT("Institutions.OrgName"), TEXT("Civ"), FText::FromString(C->Name), TEXT("Inst"), FText::FromString(Def->DisplayName));
	const FNetNode Org = XWNetwork::CreateOrganization(World, Institution, Name, World.GetRulerOf(Civ));
	XWNetwork::SetLabel(World, Org, OrganOfKind, FNetNode::Of(Civ), true, Reason);
	FString OldNames;
	for (FName R : Def->Replaces)
	{
		const int32 OldOrg = GetOrganization(World, Civ, R);
		if (OldOrg == INDEX_NONE) { continue; }
		if (FNetOrganization* O = XWNetwork::FindOrganizationMutable(World, FNetNode::OfOrganization(OldOrg))) { O->bEnded = true; }
		if (const FInstitutionDef* RD = Find(R)) { OldNames += (OldNames.IsEmpty() ? TEXT("") : XWText::Str(TEXT("Common.ListSep"))) + RD->DisplayName; }
	}
	FChronicleEntry Entry;
	Entry.Kind = EChronicleKind::InstitutionFounded;
	Entry.Civ = Civ;
	Entry.Id = Institution;
	Entry.OtherName = Def->DisplayName;
	Entry.SubjectName = OldNames;
	Entry.Count = OldNames.IsEmpty() ? 0 : 1;
	XWChronicle::Note(World, MoveTemp(Entry));
	return true;
}

float GetCentralization(const FXWWorld& World, FCivilizationHandle Civ)
{
	float Total = World.RegimeParams.BaseCentralization;
	for (const FInstitutionDef& D : GetAll()) { if (WasFounded(World, Civ, D.Id)) { Total += D.CentralizationAdd; } }
	return FMath::Clamp(Total, 0.0f, 1.0f);
}

int32 GetExtraPolicySlots(const FXWWorld& World, FCivilizationHandle Civ)
{
	int32 Total = 0;
	for (const FInstitutionDef& D : GetAll()) { if (WasFounded(World, Civ, D.Id)) { Total += D.PolicySlots; } }
	return Total;
}

void FoundUnlocked(FXWWorld& World, FCivilizationHandle Civ, FName Reason)
{
	XWRegime::EnsureOrganization(World, Civ);   // 不挂机构的官（武官、总督、使节）挂在本国朝廷上
	for (const FInstitutionDef& D : GetAll())   // 表序：低阶先立，接替关系才对
	{
		if (!IsFounded(World, Civ, D.Id) && IsUnlocked(World, Civ, D) && !SupersededBy(World, Civ, D.Id)) { Found(World, Civ, D.Id, Reason); }
	}
}

void TickTurn(FXWWorld& World)
{
	TArray<FCivilizationHandle> Civs;
	World.GetEntities().ForEachCivilization([&Civs](FCivilizationHandle H, const FCivilization&) { Civs.Add(H); });
	for (FCivilizationHandle Civ : Civs)
	{
		if (!World.GetCities().GetCapitalOf(Civ).IsSet()) { continue; }   // 还没建国（没有首都）
		FoundUnlocked(World, Civ, TEXT("BureauBuilt"));
	}
}

namespace
{
	struct FDutyRow { FName Institution; FName Duty; int32 Count = 1; };
	TArray<FDutyRow>& DutyRows() { static TArray<FDutyRow> A; return A; }
	bool& DutiesLoaded() { static bool bValue = false; return bValue; }
	TMap<FName, FDutyHandler>& Handlers() { static TMap<FName, FDutyHandler> M; return M; }
	FDoerResolver& Resolver() { static FDoerResolver R = nullptr; return R; }

	void LoadDuties(TArray<FString>& OutErrors)
	{
		TArray<FDutyRow> Out;
		FXWCsvTable T;
		if (XWData::LoadCsv(TEXT("InstitutionDuties.csv"), { TEXT("Institution"), TEXT("Duty"), TEXT("Count") }, T, OutErrors))
		{
			for (int32 Row = 0; Row < T.Rows.Num(); ++Row)
			{
				FDutyRow& D = Out.AddDefaulted_GetRef();
				D.Institution = FName(T.Get(Row, T.FindColumn(TEXT("Institution"))));
				D.Duty = FName(T.Get(Row, T.FindColumn(TEXT("Duty"))));
				D.Count = FCString::Atoi(*T.Get(Row, T.FindColumn(TEXT("Count"))));
				if (D.Institution != TEXT("Assignee") && !Rows().ContainsByPredicate([&D](const FInstitutionDef& X) { return X.Id == D.Institution; })) { OutErrors.Add(T.Where(Row, TEXT("Institution")) + TEXT(" unknown institution")); }
				XWData::Text(TEXT("InstitutionDuties"), D.Duty.ToString(), TEXT("Name"), &OutErrors);
			}
		}
		DutyRows() = MoveTemp(Out);
		DutiesLoaded() = true;
	}

	FXWDataTableRegistrar GDuties(TEXT("InstitutionDuties"), [](TArray<FString>& OutErrors) { Ensure(); LoadDuties(OutErrors); });
}

bool IsDutyTakenOver(const FXWWorld& World, FCivilizationHandle Civ, FName Duty)
{
	for (const FDutyRow& D : DutyRows())   // 机构立了还要有人（主事，空缺时品最高的官）才算接手；立了没人时原来指派的人照办
	{
		if (D.Duty == Duty && D.Institution != TEXT("Assignee") && IsFounded(World, Civ, D.Institution) && Resolver() && Resolver()(World, Civ, D.Institution).IsSet()) { return true; }
	}
	return false;
}

void RegisterDuty(FName Duty, FDutyHandler Handler) { Handlers().Add(Duty, Handler); }
void SetDoerResolver(FDoerResolver InResolver) { Resolver() = InResolver; }

FPersonHandle GetAssignee(const FXWWorld& World, FCivilizationHandle Civ, FName Duty)
{
	TArray<FNetNode> Holders;
	XWNetwork::FindSubjectsToward(World, FNetNode::Of(Civ), Duty, Holders);
	for (const FNetNode& N : Holders)
	{
		const FPersonHandle H = N.AsPerson();
		const FPerson* P = World.GetEntities().FindPerson(H);
		if (P && P->Civilization == Civ && XWNetwork::HasLabel(World, N, Duty, FNetNode::Of(Civ))) { return H; }
	}
	return FPersonHandle();
}

bool HasDutyDoer(const FXWWorld& World, FCivilizationHandle Civ, FName Duty)
{
	return IsDutyTakenOver(World, Civ, Duty) || GetAssignee(World, Civ, Duty).IsSet();   // 接手的机构有人，或指派了专人（机构立了没人时专人照办）
}

FPersonHandle GetDutyDoer(const FXWWorld& World, FCivilizationHandle Civ, FName Duty, int32* OutCount)
{
	if (!DutiesLoaded()) { TArray<FString> E; LoadDuties(E); XWData::LogErrors(TEXT("InstitutionDuties"), E); }
	const bool bTaken = IsDutyTakenOver(World, Civ, Duty);
	for (const FDutyRow& D : DutyRows())   // 表序，同 TickYear
	{
		if (D.Duty != Duty) { continue; }
		FPersonHandle Doer;
		if (D.Institution == TEXT("Assignee")) { if (!bTaken) { Doer = GetAssignee(World, Civ, Duty); } }
		else if (IsFounded(World, Civ, D.Institution) && Resolver()) { Doer = Resolver()(World, Civ, D.Institution); }
		if (Doer.IsSet()) { if (OutCount) { *OutCount = D.Count; } return Doer; }
	}
	return FPersonHandle();
}

FPersonHandle GetDoer(const FXWWorld& World, FCivilizationHandle Civ, FName Institution)
{
	return Resolver() ? Resolver()(World, Civ, Institution) : FPersonHandle();
}

void GetDuties(FName Institution, TArray<FName>& Out)
{
	if (!DutiesLoaded()) { TArray<FString> E; LoadDuties(E); XWData::LogErrors(TEXT("InstitutionDuties"), E); }
	for (const FDutyRow& D : DutyRows()) { if (D.Institution == Institution) { Out.AddUnique(D.Duty); } }
}

namespace
{
	/** 首都派工、首都营建要人在首都；出了首都这一年这两件停 */
	bool AssigneeCanWork(const FXWWorld& World, FCivilizationHandle Civ, FName Duty, FPersonHandle Who)
	{
		if (Duty != TEXT("Duty.CapitalLabor") && Duty != TEXT("Duty.CapitalBuild")) { return true; }
		const FPerson* P = World.GetEntities().FindPerson(Who);
		return P && !P->IsOnMap() && World.GetCities().GetCityOf(Who) == World.GetCities().GetCapitalOf(Civ);
	}

	/** 接手的机构有了人（立了还没人时不撤）：撤掉原来指派的人的职守，发「机构接手」（神谕「托管给机构」听它） */
	void HandOver(FXWWorld& World, FCivilizationHandle Civ, FName Duty)
	{
		for (;;)
		{
			const FPersonHandle Who = GetAssignee(World, Civ, Duty);
			if (!Who.IsSet()) { return; }
			XWNetwork::SetLabel(World, FNetNode::Of(Who), Duty, FNetNode::Of(Civ), false, TEXT("DutyTakenOver"));
			FWorldEvent E;
			E.Kind = EWorldEventKind::DutyTakenOver;
			E.Civ = Civ;
			E.Person = Who;
			E.Id = Duty;
			XWEvents::Note(World, MoveTemp(E));
		}
	}
}

void TickYear(FXWWorld& World)
{
	if (!DutiesLoaded()) { TArray<FString> E; LoadDuties(E); XWData::LogErrors(TEXT("InstitutionDuties"), E); }
	if (!Resolver()) { return; }
	TArray<FCivilizationHandle> Civs;
	World.GetEntities().ForEachCivilization([&Civs](FCivilizationHandle H, const FCivilization&) { Civs.Add(H); });
	for (FCivilizationHandle Civ : Civs)
	{
		if (!World.GetCities().GetCapitalOf(Civ).IsSet()) { continue; }
		TSet<FName> Done;
		for (const FDutyRow& D : DutyRows())   // 表序：确定。Assignee 行在表头，接手的机构有了人的先撤职守
		{
			if (D.Institution == TEXT("Assignee") && IsDutyTakenOver(World, Civ, D.Duty)) { HandOver(World, Civ, D.Duty); }
		}
		for (const FDutyRow& D : DutyRows())
		{
			const FDutyHandler* H = Handlers().Find(D.Duty);
			if (!H || Done.Contains(D.Duty)) { continue; }
			FPersonHandle Doer;
			if (D.Institution == TEXT("Assignee"))   // 指派专人：没立接手的机构时由他办
			{
				if (IsDutyTakenOver(World, Civ, D.Duty)) { continue; }
				Doer = GetAssignee(World, Civ, D.Duty);
				if (!Doer.IsSet() || !AssigneeCanWork(World, Civ, D.Duty, Doer)) { if (Handlers().Contains(D.Duty)) { XWDiag::Count(TEXT("Duty"), FName(*(D.Duty.ToString() + TEXT(".NoAssignee"))), Civ.Index); } continue; }
			}
			else
			{
				if (!IsFounded(World, Civ, D.Institution)) { continue; }
				Doer = Resolver()(World, Civ, D.Institution);
				if (!Doer.IsSet()) { XWDiag::Count(TEXT("Duty"), FName(*(D.Duty.ToString() + TEXT(".NoHead"))), Civ.Index); continue; }   // 机构立了没人：这件事今年没人办（诊断：两个入口梳理 T9 查量）
			}
			Done.Add(D.Duty);
			(*H)(World, Civ, Doer, D.Count);
		}
	}
}

} // namespace XWInstitutions
