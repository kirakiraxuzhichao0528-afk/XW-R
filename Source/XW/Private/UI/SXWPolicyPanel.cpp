// Copyright Epic Games, Inc. All Rights Reserved.

#include "UI/SXWPolicyPanel.h"
#include "World/Governor.h"
#include "World/Church.h"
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
	Add(Regimes);
	for (const FXWMethodGroupView& L : Methods) { S += L.Title; Add(L.Choices); }
	Add(Officers);
	S += ReplaceTitle;
	Add(Candidates);
	S += FString::Join(ChurchLines, TEXT("/"));
	for (const FXWChurchSectView& V : Sects) { S += V.Title + FString::Join(V.Lines, TEXT("/")); }
	for (const FXWMemorialView& M : Memorials) { S += FString::FromInt(M.Id) + M.Title + M.Said + M.Inner + (M.bCanApprove ? TEXT("1") : TEXT("0")); }
	return S;
}

namespace
{
	/** 解锁这一项的节点名；没有节点挂着返回空 */
	FString UnlockingNodeName(const FXWWorld& World, EUnlockType Type, FName Id)
	{
		const FName Node = World.GetTrees().FindUnlockingNode(Type, Id);
		const FProgressNode* N = Node.IsNone() ? nullptr : World.GetTrees().FindNode(Node);
		return N ? N->DisplayName : FString();
	}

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
		TArray<const FRegimeOfficeDef*> Offices;
		XWRegime::GetOffices(Polity.Id, Offices);
		Offices.StableSort([](const FRegimeOfficeDef& A, const FRegimeOfficeDef& B) { return A.Tier < B.Tier; });
		for (const FRegimeOfficeDef* O : Offices)
		{
			TArray<FPersonHandle> Holders;
			if (O->Tier == 1) { const FPersonHandle K = World.GetRulerOf(CivHandle); if (K.IsSet()) { Holders.Add(K); } }
			else { XWOffices::GetHolders(World, CivHandle, O->Office, Holders); }
			for (FPersonHandle H : Holders)
			{
				FXWPolicyChoice C;
				C.Person = H;
				C.Title = XWText::Fmt(TEXT("PolicyPanel.OfficerTitle"), TEXT("Tier"), XWText::Int(O->Tier), TEXT("Office"), FText::FromString(O->DisplayName), TEXT("Name"), FText::FromString(NameOf(World, H)));
				const FString City = GovernedCityName(World, CivHandle, H);
				if (!City.IsEmpty()) { C.Lines.Add(XWText::Fmt(TEXT("PolicyPanel.OfficerCity"), TEXT("City"), FText::FromString(City))); }
				if (O->Tier == 3) { C.Lines.Add(XWText::Fmt(TEXT("PolicyPanel.OfficerSuperior"), TEXT("Name"), FText::FromString(NameOf(World, XWOffices::GetSuperior(World, H))))); }
				TArray<FPersonHandle> Subs;
				XWOffices::GetSubordinates(World, H, Subs);
				if (Subs.Num() > 0)
				{
					TArray<FString> Names;
					for (FPersonHandle S : Subs) { Names.Add(NameOf(World, S)); }
					C.Lines.Add(XWText::Fmt(TEXT("PolicyPanel.OfficerSubs"), TEXT("Names"), FText::FromString(FString::Join(Names, *XWText::Str(TEXT("Common.ListSep"))))));
				}
				C.bCurrent = Sel.ReplaceHolder == H;
				if (O->Tier >= 2)
				{
					C.Button = XWText::Str(C.bCurrent ? TEXT("PolicyPanel.Replacing") : TEXT("PolicyPanel.Replace"));
					C.bEnabled = !C.bCurrent;
				}
				Out.Officers.Add(MoveTemp(C));
			}
		}
		if (Out.Officers.Num() == 0) { return; }

		// 换人：本国的成年凡人（三级只从上级所在的城），按力量 + 智力从高到低，最多 30 个
		const FPerson* Old = World.GetEntities().FindPerson(Sel.ReplaceHolder);
		const FRegimeOfficeDef* OldOffice = Old ? XWOffices::GetOffice(World, Sel.ReplaceHolder) : nullptr;
		if (!OldOffice || OldOffice->Tier < 2) { return; }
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
			const FRegimeOfficeDef* Now = XWOffices::GetOffice(World, H);
			const FString City = GovernedCityName(World, CivHandle, H);
			C.Lines.Add(XWText::Fmt(TEXT("PolicyPanel.CandidateLine"), TEXT("Strength"), XWText::Num(P->GetEffectiveAttribute(EAttribute::Strength)), TEXT("Intelligence"), XWText::Num(P->GetEffectiveAttribute(EAttribute::Intelligence)),
				TEXT("Age"), XWText::Int(P->Age), TEXT("Now"), FText::FromString(Now ? Now->DisplayName : !City.IsEmpty() ? XWText::Fmt(TEXT("PolicyPanel.OfficerCity"), TEXT("City"), FText::FromString(City)) : XWText::Str(TEXT("PolicyPanel.NoOffice")))));
			C.Button = XWText::Str(TEXT("PolicyPanel.Appoint"));
			const FCommandResult R = XWCommand::Check(World, XWPolicyPanel::MakeReplaceCommand(World, CivHandle, Sel.ReplaceHolder, H));
			if (R.bOk) { C.bEnabled = true; } else { C.Why = R.Text; }
			Out.Candidates.Add(MoveTemp(C));
		}
	}

	/** 教会页（5l）：国教、教会首领、成员，各派的人数、信仰度、两级 */
	void BuildChurch(const FXWWorld& World, FCivilizationHandle CivHandle, const FCivilization& Civ, FXWPolicyPanelData& Out)
	{
		const int32 Church = XWChurch::GetStateChurch(World, CivHandle);
		if (Church == INDEX_NONE)
		{
			Out.Header = XWText::Str(TEXT("PolicyPanel.ChurchNone"));
			Out.Notice = XWText::Fmt(TEXT("PolicyPanel.ChurchHow"), TEXT("Faith"), XWText::Num(XWParams::Get<FChurchParams>().FoundFaith));
			return;
		}
		const FName Doctrine = XWChurch::GetStateDoctrine(World, CivHandle);
		Out.Header = XWText::Fmt(TEXT("PolicyPanel.ChurchHeader"), TEXT("Name"), FText::FromString(XWChurch::GetChurchName(World, Church)),
			TEXT("Doctrine"), FText::FromString(Doctrine.IsNone() ? XWText::Str(TEXT("PolicyPanel.ChurchNoSect")) : XWChurch::GetDoctrineName(Doctrine)));
		const FString Head = NameOf(World, XWChurch::GetChurchHead(World, Church));
		Out.ChurchLines.Add(XWText::Fmt(TEXT("PolicyPanel.ChurchHead"), TEXT("Name"), FText::FromString(Head.IsEmpty() ? XWText::Str(TEXT("PolicyPanel.Vacant")) : Head)));
		int32 Others = 0;
		for (FPersonHandle H : Civ.People)
		{
			const FPerson* P = World.GetEntities().FindPerson(H);
			if (P && !P->IsMonster() && P->MainGod.IsSet() && P->MainGod != Civ.PrimaryGod) { ++Others; }
		}
		Out.ChurchLines.Add(XWText::Fmt(TEXT("PolicyPanel.ChurchMembers"), TEXT("Members"), XWText::Int(XWChurch::CountMembers(World, Church)), TEXT("Others"), XWText::Int(Others)));
		TArray<FSectView> Sects;
		XWChurch::GetSects(World, Church, Sects);
		if (Sects.Num() == 0) { Out.ChurchLines.Add(XWText::Str(TEXT("PolicyPanel.ChurchNoSectYet"))); }
		for (const FSectView& S : Sects)
		{
			FXWChurchSectView& V = Out.Sects.AddDefaulted_GetRef();
			V.bStrongest = S.bStrongest;
			V.Title = XWText::Fmt(S.bStrongest ? TEXT("PolicyPanel.SectTitleStrongest") : TEXT("PolicyPanel.SectTitle"), TEXT("Name"), FText::FromString(S.Name),
				TEXT("Members"), XWText::Int(S.Members.Num()), TEXT("Faith"), XWText::Num(S.FaithSum));
			const FString SectHead = NameOf(World, S.Head);
			V.Lines.Add(XWText::Fmt(TEXT("PolicyPanel.SectHead"), TEXT("Name"), FText::FromString(SectHead.IsEmpty() ? XWText::Str(TEXT("PolicyPanel.Vacant")) : SectHead)));
			TArray<FString> Aides;
			for (FPersonHandle A : S.Aides) { Aides.Add(NameOf(World, A)); }
			V.Lines.Add(XWText::Fmt(TEXT("PolicyPanel.SectAides"), TEXT("Names"), FText::FromString(Aides.Num() > 0 ? FString::Join(Aides, *XWText::Str(TEXT("Common.ListSep"))) : XWText::Str(TEXT("PolicyPanel.Vacant")))));
		}
	}

	/** 这一个体制的职位，按三级列（5f） */
	FString OfficeLine(const FRegimeDef& Def)
	{
		TArray<const FRegimeOfficeDef*> Offices;
		XWRegime::GetOffices(Def.Id, Offices);
		TArray<FString> Parts;
		for (int32 Tier = 1; Tier <= 3; ++Tier)
		{
			TArray<FString> Names;
			for (const FRegimeOfficeDef* O : Offices) { if (O->Tier == Tier) { Names.Add(O->DisplayName); } }
			if (Names.Num() > 0) { Parts.Add(XWText::Fmt(TEXT("PolicyPanel.OfficeTier"), TEXT("Tier"), XWText::Int(Tier), TEXT("Offices"), FText::FromString(FString::Join(Names, *XWText::Str(TEXT("Common.ListSep")))))); }
		}
		return FString::Join(Parts, TEXT(" · "));
	}
}

FXWCommand XWPolicyPanel::MakeRegimeCommand(const FXWWorld& World, FCivilizationHandle Civ, FName Regime)
{
	FXWCommand C;
	C.Verb = ECommandVerb::SetRegime;
	C.Issuer = World.GetKingOf(Civ);
	C.Source = ECommandSource::Player;
	C.Id = Regime;
	return C;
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

FXWCommand XWPolicyPanel::MakeMethodCommand(const FXWWorld& World, FCivilizationHandle Civ, FName Method)
{
	FXWCommand C;
	C.Verb = ECommandVerb::ChooseMethod;
	C.Issuer = World.GetKingOf(Civ);
	C.Source = ECommandSource::Player;
	C.Id = Method;
	return C;
}

FString XWPolicyPanel::MethodTopBarText(const FXWWorld& World, FCivilizationHandle Civ)
{
	for (const FRegimeMethodDef& D : XWRegime::GetMethods())
	{
		if (!XWRegime::GetChosenInGroup(World, Civ, D) && XWRegime::CanChooseMethod(World, Civ, D.Id) == ERegimeMethodResult::Ok) { return XWText::Str(TEXT("PolicyPanel.TopMethodAvailable")); }
	}
	return XWText::Str(TEXT("PolicyPanel.TopMethod"));
}

FString XWPolicyPanel::TopBarText(const FXWWorld& World, FCivilizationHandle CivHandle)
{
	for (int32 K = 0; K < (int32)ERegimeKind::Num; ++K)   // 有一种还空着、又有能采用的
	{
		if (XWRegime::GetCurrent(World, CivHandle, (ERegimeKind)K)) { continue; }
		for (const FRegimeDef& Def : XWRegime::GetAll())
		{
			if (Def.Kind == (ERegimeKind)K && XWRegime::CanAdopt(World, CivHandle, Def.Id) == ERegimeChangeResult::Ok) { return XWText::Str(TEXT("PolicyPanel.TopRegimeAvailable")); }
		}
	}
	return XWText::Str(TEXT("PolicyPanel.TopRegime"));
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
		const int32 Cooldown = XWRegime::GetCooldownLeft(World, CivHandle, Kind);
		Out.Header = XWText::Fmt(TEXT("PolicyPanel.RegimeHeader"), TEXT("Kind"), FText::FromString(GetRegimeKindName(Kind)),
			TEXT("Name"), FText::FromString(Now ? Now->DisplayName : XWText::Str(TEXT("PolicyPanel.NoRegime"))));
		Out.PriceLine = Cooldown > 0 ? XWText::Fmt(TEXT("PolicyPanel.RegimeCooling"), TEXT("Turns"), XWText::Int(Cooldown))
			: XWText::Fmt(TEXT("PolicyPanel.RegimeRule"), TEXT("Turns"), XWText::Int(World.RegimeParams.SwitchCooldownTurns));
		if (!Now) { Out.Notice = XWText::Str(TEXT("PolicyPanel.FirstPolityNotice")); }
		for (const FRegimeDef& Def : XWRegime::GetAll())
		{
			if (Def.Kind != Kind) { continue; }
			FXWPolicyChoice C;
			C.Id = Def.Id;
			C.Title = XWText::Fmt(TEXT("PolicyPanel.RegimeTitle"), TEXT("Name"), FText::FromString(Def.DisplayName), TEXT("Era"), FText::FromString(GetEraName(Def.Era)));
			if (!Def.Summary.IsEmpty()) { C.Lines.Add(Def.Summary); }
			const FString Offices = OfficeLine(Def);
			if (!Offices.IsEmpty()) { C.Lines.Add(Offices); }
			if (!Def.Organization.IsNone())
			{
				C.Lines.Add(XWText::Fmt(TEXT("PolicyPanel.RegimeOrganization"), TEXT("Name"), FText::FromString(XWData::Text(TEXT("RegimeOrganizations"), Def.Organization.ToString(), TEXT("Name")))));
			}
			if (Def.bEntry) { C.Lines.Add(XWText::Str(TEXT("PolicyPanel.RegimeEntry"))); }
			if (Now && Now->Id == Def.Id)
			{
				C.bCurrent = true;
				C.Button = XWText::Str(TEXT("PolicyPanel.Current"));
			}
			else
			{
				C.Button = XWText::Str(TEXT("PolicyPanel.Adopt"));
				C.bConfirm = Now != nullptr;
				if (!XWRegime::IsUnlocked(World, CivHandle, Def))
				{
					const FString Node = UnlockingNodeName(World, EUnlockType::Regime, Def.Id);
					C.Why = !Node.IsEmpty() ? XWText::Fmt(TEXT("PolicyPanel.NeedResearch"), TEXT("Node"), FText::FromString(Node))
						: XWText::Str(TEXT("PolicyPanel.NoStar"));
				}
				else
				{
					const FCommandResult R = XWCommand::Check(World, MakeRegimeCommand(World, CivHandle, Def.Id));
					if (R.bOk) { C.bEnabled = true; } else { C.Why = R.Text; }
				}
			}
			Out.Regimes.Add(MoveTemp(C));
		}
		if (Now) { BuildOfficers(World, CivHandle, *Now, Sel, Out); }   // 本国的职位与手动任命（5l）
	}

	// --- 教会页（5l）---
	if (Out.Page == 2) { BuildChurch(World, CivHandle, *Civ, Out); }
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

	// --- 方略与圣训（5c；5e 起第 2 页）：本文明能选的每一组（种类 + 组 + 时代），表序 ---
	if (Out.Page == 1)
	{
		const FGod* God = World.GetGods().Find(Civ->PrimaryGod);
		Out.Header = XWText::Fmt(TEXT("PolicyPanel.MethodHeader"), TEXT("God"), FText::FromString(God ? God->Name : XWText::Str(TEXT("DiploPanel.NoGod"))));
		Out.PriceLine = XWText::Str(TEXT("PolicyPanel.MethodRule"));
		const FName Path = XWRegime::GetGodPathwayOf(World, CivHandle);
		for (const FRegimeMethodDef& D : XWRegime::GetMethods())
		{
			if ((!D.Pathway.IsNone() && D.Pathway != Path) || (!D.Regime.IsNone() && Civ->Regimes.Get(ERegimeKind::Polity) != D.Regime)) { continue; }   // 别的神、别的政体的不列
			const FString Era = GetEraName(D.Era);
			FXWMethodGroupView* Group = nullptr;
			for (FXWMethodGroupView& G : Out.Methods) { if (G.Choices.Num() > 0 && XWRegime::FindMethod(G.Choices[0].Id) && XWRegime::FindMethod(G.Choices[0].Id)->Group == D.Group && XWRegime::FindMethod(G.Choices[0].Id)->Era == D.Era && XWRegime::FindMethod(G.Choices[0].Id)->Kind == D.Kind) { Group = &G; } }
			const FRegimeMethodDef* Chosen = XWRegime::GetChosenInGroup(World, CivHandle, D);
			if (!Group)
			{
				Group = &Out.Methods.AddDefaulted_GetRef();
				const ERegimeMethodResult Open = XWRegime::CanChooseMethod(World, CivHandle, D.Id);
				Group->bUnlocked = Open == ERegimeMethodResult::Ok || Open == ERegimeMethodResult::Chosen;
				Group->Title = XWText::Fmt(TEXT("PolicyPanel.MethodGroupTitle"), TEXT("Kind"), FText::FromString(GetMethodKindName(D.Kind)),
					TEXT("Era"), FText::FromString(Era), TEXT("State"), FText::FromString(Chosen ? XWText::Fmt(TEXT("PolicyPanel.MethodChosen"), TEXT("Name"), FText::FromString(Chosen->DisplayName))
						: Group->bUnlocked ? XWText::Str(TEXT("PolicyPanel.Unlocked")) : FString(GetRegimeMethodResultName(Open))));
			}
			FXWPolicyChoice C;
			C.Id = D.Id;
			C.Title = D.DisplayName;
			C.Lines.Add(D.Description);
			C.Button = XWText::Str(TEXT("PolicyPanel.Choose"));
			if (Chosen == &D) { C.bCurrent = true; C.Button = XWText::Str(TEXT("PolicyPanel.Chosen")); }
			else
			{
				const FCommandResult R = XWCommand::Check(World, MakeMethodCommand(World, CivHandle, D.Id));
				if (R.bOk) { C.bEnabled = true; } else { C.Why = R.Text; }
			}
			Group->Choices.Add(MoveTemp(C));
		}
		if (Out.Methods.Num() == 0) { Out.Notice = XWText::Str(TEXT("PolicyPanel.MethodNone")); }
	}
}

// ---------------------------------------------------------------------------

void SXWPolicyPanel::Construct(const FArguments& InArgs)
{
	DataGetter = InArgs._DataGetter;
	OnClose = InArgs._OnClose;
	OnPage = InArgs._OnPage;
	OnRegime = InArgs._OnRegime;
	OnMethod = InArgs._OnMethod;
	OnOfficer = InArgs._OnOfficer;
	OnCandidate = InArgs._OnCandidate;
	OnMemorial = InArgs._OnMemorial;
	TFunction<const FXWPolicyPanelData*()> Get = DataGetter;

	ChildSlot
	[
		SNew(SOverlay)
		+ SOverlay::Slot() [ SNew(SBorder).BorderImage(FXWStyle::Get().GetBrush(FXWStyle::BrushDim)) ]
		+ SOverlay::Slot().HAlign(HAlign_Center).VAlign(VAlign_Center).Padding(FMargin(40.0f, 70.0f, 40.0f, 40.0f))
		[
			SNew(SXWPanel)
			.Padding(FMargin(20.0f, 14.0f))
			[
				SNew(SBox).WidthOverride(760.0f)
				[
					SNew(SVerticalBox)
					+ SVerticalBox::Slot().AutoHeight()
					[
						SNew(SHorizontalBox)
						+ SHorizontalBox::Slot().FillWidth(1.0f).VAlign(VAlign_Center)
						[
							SNew(STextBlock)
							.Text_Lambda([Get]() { const FXWPolicyPanelData* D = Get ? Get() : nullptr; return D ? FText::FromString(D->Header) : FText::GetEmpty(); })
							.Font(FXWStyle::Font(EXWFontSize::Title, true))
							.ColorAndOpacity(XWColors::GoldHi)
						]
						+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)
						[
							SNew(SXWButton).Kind(EXWButtonKind::Secondary).Text(XWText::Get(TEXT("PolicyPanel.Close"))).OnClicked_Lambda([this]() { OnClose.ExecuteIfBound(); })
						]
					]
					+ SVerticalBox::Slot().AutoHeight().Padding(0.0f, 6.0f, 0.0f, 0.0f) [ SAssignNew(TabRow, SHorizontalBox) ]
					+ SVerticalBox::Slot().AutoHeight().Padding(0.0f, 8.0f) [ XWMakeDivider() ]
					+ SVerticalBox::Slot().FillHeight(1.0f)
					[
						SNew(SBox).MaxDesiredHeight(620.0f)
						[
							SNew(SScrollBox) + SScrollBox::Slot() [ SAssignNew(Body, SVerticalBox) ]
						]
					]
				]
			]
		]
	];
	Rebuild();
}

void SXWPolicyPanel::Tick(const FGeometry& AllottedGeometry, const double InCurrentTime, const float InDeltaTime)
{
	SCompoundWidget::Tick(AllottedGeometry, InCurrentTime, InDeltaTime);
	const FXWPolicyPanelData* D = DataGetter ? DataGetter() : nullptr;
	if (D && D->Signature() != BuiltSignature) { Rebuild(); }
}

FReply SXWPolicyPanel::OnKeyDown(const FGeometry& MyGeometry, const FKeyEvent& InKeyEvent)
{
	if (InKeyEvent.GetKey() == EKeys::Escape) { OnClose.ExecuteIfBound(); return FReply::Handled(); }
	return SCompoundWidget::OnKeyDown(MyGeometry, InKeyEvent);
}

void SXWPolicyPanel::Rebuild()
{
	if (!TabRow.IsValid() || !Body.IsValid()) { return; }
	TabRow->ClearChildren();
	Body->ClearChildren();
	const FXWPolicyPanelData* D = DataGetter ? DataGetter() : nullptr;
	BuiltSignature = D ? D->Signature() : FString();
	if (!D || !D->bValid) { return; }

	static const TCHAR* const Tabs[] = { TEXT("PolicyPanel.TabPolity"), TEXT("PolicyPanel.TabMethods"), TEXT("PolicyPanel.TabChurch"), TEXT("PolicyPanel.TabMemorials") };
	for (int32 T = 0; T < UE_ARRAY_COUNT(Tabs); ++T)
	{
		TabRow->AddSlot().AutoWidth().Padding(0.0f, 0.0f, 6.0f, 0.0f)
		[
			SNew(SXWButton).Kind(EXWButtonKind::ListItem).Text(XWText::Get(Tabs[T])).bSelected(D->Page == T)
			.OnClicked_Lambda([this, T]() { OnPage.ExecuteIfBound(T); })
		];
	}

	auto Line = [this](const FString& Text, const FLinearColor& Color, bool bBold = false)
	{
		Body->AddSlot().AutoHeight().Padding(0.0f, 2.0f)
		[
			SNew(STextBlock).Text(FText::FromString(Text)).Font(FXWStyle::Font(EXWFontSize::Caption, bBold)).ColorAndOpacity(Color).AutoWrapText(true)
		];
	};
	auto Card = [this](const FXWPolicyChoice& C, TFunction<void()> OnClick)
	{
		TSharedRef<SVerticalBox> Box = SNew(SVerticalBox)
			+ SVerticalBox::Slot().AutoHeight()
			[
				SNew(STextBlock).Text(FText::FromString(C.Title)).Font(FXWStyle::Font(EXWFontSize::Body, true))
				.ColorAndOpacity(C.bCurrent ? XWColors::GoldHi : (C.bEnabled ? XWColors::Paper : XWColors::PaperDim)).AutoWrapText(true)
			];
		for (const FString& L : C.Lines)
		{
			Box->AddSlot().AutoHeight().Padding(0.0f, 2.0f, 0.0f, 0.0f)
			[
				SNew(STextBlock).Text(FText::FromString(L)).Font(FXWStyle::Font(EXWFontSize::Caption)).ColorAndOpacity(XWColors::Paper).AutoWrapText(true)
			];
		}
		Box->AddSlot().AutoHeight().Padding(0.0f, 4.0f, 0.0f, 0.0f).HAlign(HAlign_Left)
		[
			SNew(SXWButton).Kind(EXWButtonKind::Secondary).FontSize(EXWFontSize::Caption).Text(FText::FromString(C.Button)).IsEnabled(C.bEnabled)
			.DisabledReason(FText::FromString(C.Why))
			.OnClicked_Lambda([OnClick]() { OnClick(); })
		];
		if (!C.Why.IsEmpty())
		{
			Box->AddSlot().AutoHeight().Padding(8.0f, 0.0f, 0.0f, 0.0f)
			[
				SNew(STextBlock).Text(FText::FromString(C.Why)).Font(FXWStyle::Font(EXWFontSize::Caption)).ColorAndOpacity(XWColors::PaperDim).AutoWrapText(true)
			];
		}
		Body->AddSlot().AutoHeight().Padding(0.0f, 0.0f, 0.0f, 8.0f)
		[
			SNew(SBorder).BorderImage(FXWStyle::Get().GetBrush(FXWStyle::BrushPanel)).Padding(FMargin(10.0f, 8.0f)) [ Box ]
		];
	};

	if (!D->Notice.IsEmpty()) { Line(D->Notice, XWColors::PaperDim); }
	if (!D->PriceLine.IsEmpty()) { Line(D->PriceLine, XWColors::Gold); }

	auto Heading = [this](const FString& Text, const FLinearColor& Color)
	{
		Body->AddSlot().AutoHeight().Padding(0.0f, 8.0f, 0.0f, 4.0f)
		[
			SNew(STextBlock).Text(FText::FromString(Text)).Font(FXWStyle::Font(EXWFontSize::Body, true)).ColorAndOpacity(Color).AutoWrapText(true)
		];
	};

	if (D->Page == 0)   // 政体页
	{
		if (!D->ReplaceTitle.IsEmpty())   // 正在换人（5l）：候选在最上面
		{
			Heading(D->ReplaceTitle, XWColors::GoldHi);
			Body->AddSlot().AutoHeight().HAlign(HAlign_Left).Padding(0.0f, 0.0f, 0.0f, 6.0f)
			[
				SNew(SXWButton).Kind(EXWButtonKind::Secondary).FontSize(EXWFontSize::Caption).Text(XWText::Get(TEXT("PolicyPanel.CancelReplace"))).OnClicked_Lambda([this]() { OnOfficer.ExecuteIfBound(INDEX_NONE); })
			];
			if (D->Candidates.Num() == 0) { Line(XWText::Str(TEXT("PolicyPanel.NoCandidate")), XWColors::PaperDim); }
			for (int32 I = 0; I < D->Candidates.Num(); ++I) { Card(D->Candidates[I], [this, I]() { OnCandidate.ExecuteIfBound(I); }); }
		}
		if (D->Officers.Num() > 0)
		{
			Heading(XWText::Str(TEXT("PolicyPanel.OfficersHeading")), XWColors::Gold);
			for (int32 I = 0; I < D->Officers.Num(); ++I)
			{
				const FXWPolicyChoice& O = D->Officers[I];
				if (O.Button.IsEmpty())   // 一级：只看
				{
					Line(O.Title, XWColors::GoldHi, true);
					for (const FString& L : O.Lines) { Line(L, XWColors::Paper); }
					continue;
				}
				Card(O, [this, I]() { OnOfficer.ExecuteIfBound(I); });
			}
			Heading(XWText::Str(TEXT("PolicyPanel.RegimesHeading")), XWColors::Gold);
		}
		for (int32 I = 0; I < D->Regimes.Num(); ++I) { Card(D->Regimes[I], [this, I]() { OnRegime.ExecuteIfBound(I); }); }
	}
	else if (D->Page == 3)   // 奏章页（第一版落地 L3c）：说出口的话、读过的心声，准（阅）/ 驳 / 留中 / 看心声
	{
		if (D->Memorials.Num() == 0) { Line(XWText::Str(TEXT("PolicyPanel.MemoNone")), XWColors::PaperDim); }
		for (int32 I = 0; I < D->Memorials.Num(); ++I)
		{
			const FXWMemorialView& M = D->Memorials[I];
			TSharedRef<SVerticalBox> Box = SNew(SVerticalBox)
				+ SVerticalBox::Slot().AutoHeight() [ SNew(STextBlock).Text(FText::FromString(M.Title)).Font(FXWStyle::Font(EXWFontSize::Body, true)).ColorAndOpacity(XWColors::GoldHi).AutoWrapText(true) ]
				+ SVerticalBox::Slot().AutoHeight().Padding(0.0f, 2.0f, 0.0f, 0.0f) [ SNew(STextBlock).Text(FText::FromString(M.Said)).Font(FXWStyle::Font(EXWFontSize::Caption)).ColorAndOpacity(XWColors::Paper).AutoWrapText(true) ];
			if (!M.Inner.IsEmpty()) { Box->AddSlot().AutoHeight().Padding(0.0f, 2.0f, 0.0f, 0.0f) [ SNew(STextBlock).Text(FText::FromString(M.Inner)).Font(FXWStyle::Font(EXWFontSize::Caption)).ColorAndOpacity(XWColors::Gold).AutoWrapText(true) ]; }
			TSharedRef<SHorizontalBox> Buttons = SNew(SHorizontalBox);
			auto Button = [this, &Buttons, I](const TCHAR* Key, int32 Action, bool bEnabled, const FString& Why)
			{
				Buttons->AddSlot().AutoWidth().Padding(0.0f, 0.0f, 6.0f, 0.0f)
				[
					SNew(SXWButton).Kind(EXWButtonKind::Secondary).FontSize(EXWFontSize::Caption).Text(XWText::Get(Key)).IsEnabled(bEnabled).DisabledReason(FText::FromString(Why))
					.OnClicked_Lambda([this, I, Action]() { OnMemorial.ExecuteIfBound(I, Action); })
				];
			};
			Button(M.bReadOnly ? TEXT("PolicyPanel.MemoRead") : TEXT("PolicyPanel.MemoApprove"), 0, M.bCanApprove, M.ApproveWhy);
			if (!M.bReadOnly) { Button(TEXT("PolicyPanel.MemoReject"), 1, true, FString()); }
			Button(TEXT("PolicyPanel.MemoHold"), 2, true, FString());
			if (!M.bInnerRead) { Button(TEXT("PolicyPanel.MemoInner"), 3, true, FString()); }
			Box->AddSlot().AutoHeight().Padding(0.0f, 4.0f, 0.0f, 0.0f).HAlign(HAlign_Left) [ Buttons ];
			Body->AddSlot().AutoHeight().Padding(0.0f, 0.0f, 0.0f, 8.0f)
			[
				SNew(SBorder).BorderImage(FXWStyle::Get().GetBrush(FXWStyle::BrushPanel)).Padding(FMargin(10.0f, 8.0f)) [ Box ]
			];
		}
	}
	else if (D->Page == 2)   // 教会页（5l）
	{
		for (const FString& L : D->ChurchLines) { Line(L, XWColors::Paper); }
		for (const FXWChurchSectView& V : D->Sects)
		{
			Heading(V.Title, V.bStrongest ? XWColors::GoldHi : XWColors::Gold);
			for (const FString& L : V.Lines) { Line(L, XWColors::Paper); }
		}
	}
	else   // 方略与教义页（5c）
	{
		for (int32 L = 0; L < D->Methods.Num(); ++L)
		{
			const FXWMethodGroupView& Layer = D->Methods[L];
			Body->AddSlot().AutoHeight().Padding(0.0f, 8.0f, 0.0f, 4.0f)
			[
				SNew(STextBlock).Text(FText::FromString(Layer.Title)).Font(FXWStyle::Font(EXWFontSize::Body, true))
				.ColorAndOpacity(Layer.bUnlocked ? XWColors::Gold : XWColors::PaperDim).AutoWrapText(true)
			];
			for (int32 I = 0; I < Layer.Choices.Num(); ++I) { Card(Layer.Choices[I], [this, L, I]() { OnMethod.ExecuteIfBound(L, I); }); }
		}
	}
}

