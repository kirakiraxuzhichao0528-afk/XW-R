// Copyright Epic Games, Inc. All Rights Reserved.

#include "UI/SXWPolicyPanel.h"
#include "World/Governor.h"
#include "World/Offices.h"
#include "Entity/LifeStage.h"

#include "UI/XWStyle.h"
#include "UI/XWWidgets.h"

#include "Entity/CityRegistry.h"
#include "Entity/CivilizationTypes.h"
#include "Entity/EntityRegistry.h"
#include "Progress/CivilizationProgress.h"
#include "Progress/ProgressTree.h"
#include "Entity/GodRegistry.h"
#include "Entity/GodTypes.h"
#include "Entity/SequenceTable.h"
#include "World/Commands.h"
#include "World/Regime.h"
#include "World/Diplomacy.h"
#include "World/XWWorld.h"
#include "World/YieldTypes.h"

#include "Widgets/Layout/SBorder.h"
#include "Widgets/Layout/SBox.h"
#include "Widgets/Layout/SScrollBox.h"
#include "Widgets/SBoxPanel.h"
#include "Widgets/SOverlay.h"
#include "Widgets/Text/STextBlock.h"
#include "Core/XWData.h"
#include "Core/XWText.h"
#include "Core/XWParams.h"
#include "World/Family.h"
#include "World/Memorials.h"
#include "World/Commands.h"


FString FXWPolicyPanelData::Signature() const
{
	FString S = FString::FromInt(Page) + Header + PriceLine + Notice;
	auto Add = [&S](const TArray<FXWPolicyChoice>& List)
	{
		for (const FXWPolicyChoice& C : List) { S += C.Title + FString::Join(C.Lines, TEXT("/")) + C.Button + C.Why + (C.bEnabled ? TEXT("1") : TEXT("0")); }
	};
	Add(Officers);
	S += ReplaceTitle;
	Add(Candidates);
	for (const FXWMemorialView& M : Memorials) { S += FString::FromInt(M.Id) + M.Title + M.Said + M.Inner + (M.bCanApprove ? TEXT("1") : TEXT("0")); }
	return S;
}

namespace
{
	/** 这个人管着本国哪座城的名字（没有返回空） */
	FString GovernedCityName(const FXWWorld& World, FCivilizationHandle Civ, FPersonHandle H)
	{
		TArray<FCityHandle> Cs;
		World.GetCities().GetCitiesOf(Civ, Cs);
		for (FCityHandle C : Cs) { const FCity* City = World.GetCities().Find(C); if (City && XWGovernor::GetGovernor(World, *City) == H) { return City->Name; } }
		return FString();
	}

	FString NameOf(const FXWWorld& World, FPersonHandle H) { return World.GetEntities().FindPerson(H) ? XWFamily::GetDisplayName(World, H) : FString(); }

	/** 政体页：本国的职位一行一个（一级、二级、三级），二三级能换人；正在换人时列候选（5l） */
	void BuildOfficers(const FXWWorld& World, FCivilizationHandle CivHandle, const FRegimeDef& Polity, const FXWPolicySelection& Sel, FXWPolicyPanelData& Out)
	{
		auto AddRow = [&](FPersonHandle H, int32 Grade, const FString& OfficeName, bool bReplaceable)
		{
			FXWPolicyChoice C;
			C.Person = H;
			C.Title = XWText::Fmt(TEXT("PolicyPanel.OfficerTitle"), TEXT("Tier"), XWText::Int(Grade), TEXT("Office"), FText::FromString(OfficeName), TEXT("Name"), FText::FromString(NameOf(World, H)));
			const FString City = GovernedCityName(World, CivHandle, H);
			if (!City.IsEmpty()) { C.Lines.Add(XWText::Fmt(TEXT("PolicyPanel.OfficerCity"), TEXT("City"), FText::FromString(City))); }
			C.bCurrent = Sel.ReplaceHolder == H;
			if (bReplaceable)
			{
				C.Button = XWText::Str(C.bCurrent ? TEXT("PolicyPanel.Replacing") : TEXT("PolicyPanel.Replace"));
				C.bEnabled = !C.bCurrent;
			}
			Out.Officers.Add(MoveTemp(C));
		};
		if (const FPersonHandle K = World.GetRulerOf(CivHandle); K.IsSet()) { AddRow(K, 0, XWText::Str(TEXT("Offices.King.Name")), false); }
		for (const FOfficeDef& O : XWOffices::GetAll())   // 2.0 落地 B7：官职表序（机构、品），只列立了的机构
		{
			if (!XWOffices::IsOfficeOpen(World, CivHandle, O)) { continue; }
			TArray<FPersonHandle> Holders;
			XWOffices::GetHolders(World, CivHandle, O.Id, Holders);
			for (FPersonHandle H : Holders) { AddRow(H, O.Grade, O.DisplayName, true); }
		}
		if (Out.Officers.Num() == 0) { return; }

		// 换人：本国的成年凡人，按力量 + 智力从高到低，最多 30 个
		const FPerson* Old = World.GetEntities().FindPerson(Sel.ReplaceHolder);
		const FOfficeDef* OldOffice = Old ? XWOffices::GetOffice(World, Sel.ReplaceHolder) : nullptr;
		if (!OldOffice) { return; }
		Out.ReplaceTitle = XWText::Fmt(TEXT("PolicyPanel.ReplaceTitle"), TEXT("Office"), FText::FromString(OldOffice->DisplayName), TEXT("Name"), FText::FromString(Old->Name));
		const FCivilization* Civ = World.GetEntities().FindCivilization(CivHandle);
		TArray<TPair<float, FPersonHandle>> Ranked;
		for (FPersonHandle H : Civ ? Civ->People : TArray<FPersonHandle>())
		{
			if (XWOffices::CanReplace(World, Sel.ReplaceHolder, H) != EReplaceOfficerResult::Ok) { continue; }
			const FPerson* P = World.GetEntities().FindPerson(H);
			Ranked.Emplace(P->GetEffectiveAttribute(EAttribute::Strength) + P->GetEffectiveAttribute(EAttribute::Intelligence), H);
		}
		Ranked.StableSort([](const TPair<float, FPersonHandle>& A, const TPair<float, FPersonHandle>& B) { return A.Key > B.Key; });
		for (int32 I = 0; I < Ranked.Num() && I < 30; ++I)
		{
			const FPersonHandle H = Ranked[I].Value;
			const FPerson* P = World.GetEntities().FindPerson(H);
			FXWPolicyChoice C;
			C.Person = H;
			C.Title = XWFamily::GetDisplayName(World, H);
			const FOfficeDef* Now = XWOffices::GetOffice(World, H);
			const FString City = GovernedCityName(World, CivHandle, H);
			C.Lines.Add(XWText::Fmt(TEXT("PolicyPanel.CandidateLine"), TEXT("Strength"), XWText::Num(P->GetEffectiveAttribute(EAttribute::Strength)), TEXT("Intelligence"), XWText::Num(P->GetEffectiveAttribute(EAttribute::Intelligence)),
				TEXT("Age"), XWText::Int(P->Age), TEXT("Now"), FText::FromString(Now ? Now->DisplayName : !City.IsEmpty() ? XWText::Fmt(TEXT("PolicyPanel.OfficerCity"), TEXT("City"), FText::FromString(City)) : XWText::Str(TEXT("PolicyPanel.NoOffice")))));
			C.Button = XWText::Str(TEXT("PolicyPanel.Appoint"));
			const FCommandResult R = XWCommand::Check(World, XWPolicyPanel::MakeReplaceCommand(World, CivHandle, Sel.ReplaceHolder, H));
			if (R.bOk) { C.bEnabled = true; } else { C.Why = R.Text; }
			Out.Candidates.Add(MoveTemp(C));
		}
	}

}

FXWCommand XWPolicyPanel::MakeReplaceCommand(const FXWWorld& World, FCivilizationHandle Civ, FPersonHandle Old, FPersonHandle New)
{
	FXWCommand C;
	C.Verb = ECommandVerb::ReplaceOfficer;
	C.Issuer = World.GetKingOf(Civ);
	C.Source = ECommandSource::Player;
	C.Target = New;
	C.People = { Old };
	return C;
}


FString XWPolicyPanel::TopBarText(const FXWWorld& World, FCivilizationHandle CivHandle)
{
	return XWText::Str(TEXT("PolicyPanel.TopRegime"));   // 政体固定一套（D2-7），不再提示「可选」
}

void XWPolicyPanel::Build(const FXWWorld& World, FCivilizationHandle CivHandle, const FXWPolicySelection& Sel, FXWPolicyPanelData& Out)
{
	Out = FXWPolicyPanelData();
	const FCivilization* Civ = World.GetEntities().FindCivilization(CivHandle);
	if (!Civ) { return; }
	Out.bValid = true;
	Out.Page = Sel.Page;

	// --- 政体页（5b；宗教体制 5e 拆了）---
	if (Out.Page == 0)
	{
		const ERegimeKind Kind = (ERegimeKind)Out.Page;
		const FRegimeDef* Now = XWRegime::GetCurrent(World, CivHandle, Kind);
		Out.Header = XWText::Fmt(TEXT("PolicyPanel.RegimeHeader"), TEXT("Kind"), FText::FromString(GetRegimeKindName(Kind)),
			TEXT("Name"), FText::FromString(Now ? Now->DisplayName : XWText::Str(TEXT("PolicyPanel.NoRegime"))));   // 政体固定一套、不能换（D2-7）：只列职位
		if (Now) { BuildOfficers(World, CivHandle, *Now, Sel, Out); }   // 本国的职位与手动任命（5l）
	}

	if (Out.Page == 3)   // 奏章页（第一版落地 L3c）：急奏在前，再按递上的先后
	{
		TArray<const FMemorial*> List;
		XWMemorials::GetPending(World, CivHandle, List);
		List.StableSort([](const FMemorial& A, const FMemorial& B) { return A.bUrgent && !B.bUrgent; });
		for (const FMemorial* M : List)
		{
			FXWMemorialView& V = Out.Memorials.AddDefaulted_GetRef();
			V.Id = M->Id;
			const FPerson* Author = World.GetEntities().FindPerson(M->Author);
			FString Tags;
			if (M->bUrgent) { Tags += XWText::Str(TEXT("PolicyPanel.MemoUrgent")); }
			if (M->bSecret) { Tags += XWText::Str(TEXT("PolicyPanel.MemoSecret")); }
			if (M->Status == EMemorialStatus::Held) { Tags += XWText::Str(TEXT("PolicyPanel.MemoHeld")); }
			if (const FPerson* D = World.GetEntities().FindPerson(XWMemorials::GetDelegateFor(World, *M))) { Tags += XWText::Fmt(TEXT("PolicyPanel.MemoDelegated"), TEXT("Name"), FText::FromString(D->Name)); }
			V.Title = XWText::Fmt(TEXT("PolicyPanel.MemoTitle"), TEXT("Form"), FText::FromString(GetMemorialFormName(M->Form)), TEXT("Author"), FText::FromString(Author ? Author->Name : FString(TEXT("?"))), TEXT("Tags"), FText::FromString(Tags));
			V.Said = XWMemorials::RenderSaid(World, *M);
			V.bInnerRead = M->bInnerRead;
			if (M->bInnerRead) { V.Inner = XWText::Fmt(TEXT("PolicyPanel.MemoInnerLine"), TEXT("Inner"), FText::FromString(XWMemorials::RenderInner(World, *M))); }
			const FMemorialCauseDef* Cause = XWMemorials::FindCause(M->Cause);
			V.bReadOnly = Cause && Cause->bReadOnly;
			FXWCommand C;
			C.Verb = ECommandVerb::Rescript;
			C.Issuer = World.GetRulerOf(CivHandle);
			C.Source = ECommandSource::Player;
			C.Slot = M->Id;
			C.Id = V.bReadOnly ? FName(TEXT("Read")) : FName(TEXT("Approve"));
			const FCommandResult R = XWCommand::Check(World, C);
			V.bCanApprove = R.bOk;
			V.ApproveWhy = R.bOk ? FString() : R.Text;
		}
	}

}

// ---------------------------------------------------------------------------

