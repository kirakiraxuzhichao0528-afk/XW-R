// Copyright Epic Games, Inc. All Rights Reserved.

#include "UI/SXWTrialPanel.h"

#include "UI/XWStyle.h"
#include "UI/XWWidgets.h"

#include "Entity/CivilizationTypes.h"
#include "Entity/EntityRegistry.h"
#include "Entity/PersonTypes.h"
#include "World/AppeasementKinds.h"
#include "World/ItemTypes.h"
#include "World/Items.h"
#include "World/Exploration.h"
#include "World/LandmarkTypes.h"
#include "World/NeutralSkillPool.h"
#include "World/WorldMap.h"
#include "World/XWWorld.h"

#include "Widgets/Layout/SBorder.h"
#include "Widgets/Layout/SBox.h"
#include "Widgets/Layout/SScrollBox.h"
#include "Widgets/SBoxPanel.h"
#include "Widgets/SOverlay.h"
#include "Widgets/Text/STextBlock.h"
#include "Core/XWText.h"


FString FXWTrialData::Signature() const
{
	FString S = Title + Stage + ChanceText + Fail + Reward + Why + (bCanTry ? TEXT("1") : TEXT("0"));
	for (const FXWTrialMember& M : Members) { S += M.Label + (M.bSelected ? TEXT("*") : TEXT("")) + (M.bCanPick ? TEXT("") : TEXT("x")); }
	return S;
}

// 第一版落地 L5d：闯关弹窗改成「派一队去探这座神迹」（只换了后面接的规则：探索点、章节、守卫；版式没动，界面重做见界面卡）
namespace
{
	/** 同伴最多几个（一队 Exploration.MaxTeam 人，含打开的人） */
	int32 TrialMaxCompanions() { return FMath::Max(0, XWExploration::GetParams().MaxTeam - 1); }

	/** 候选：本国站着的、在这一处上或挨着的人（打开的人除外、在办别的差事的除外），按四维平均从高到低、同分按句柄序 */
	void TrialCandidates(const FXWWorld& World, const FPerson& Leader, FPersonHandle LeaderHandle, const FExploreSite& Site, TArray<FPersonHandle>& Out)
	{
		Out.Reset();
		const FCivilization* Civ = World.GetEntities().FindCivilization(Leader.Civilization);
		if (!Civ) { return; }
		for (FPersonHandle H : Civ->People)
		{
			const FPerson* P = World.GetEntities().FindPerson(H);
			if (H == LeaderHandle || !P || P->IsMonster() || P->IsIncapacitated() || !P->IsOnMap() || !XWExploration::IsAt(World, Site, P->TileIndex) || XWErrands::IsBusy(World, H)) { continue; }
			Out.Add(H);
		}
		auto Avg = [](const FPerson& P) { return (P.GetEffectiveAttribute(EAttribute::Strength) + P.GetEffectiveAttribute(EAttribute::Endurance) + P.GetEffectiveAttribute(EAttribute::Intelligence) + P.GetEffectiveAttribute(EAttribute::Agility)) / 4.0f; };
		Out.Sort([&World, &Avg](const FPersonHandle& A, const FPersonHandle& B)
		{
			const float VA = Avg(*World.GetEntities().FindPerson(A));
			const float VB = Avg(*World.GetEntities().FindPerson(B));
			return VA != VB ? VA > VB : A.Index < B.Index;
		});
	}
}

void XWTrialPanel::ListNear(const FXWWorld& World, FPersonHandle Person, TArray<FName>& Out)
{
	Out.Reset();
	const FPerson* P = World.GetEntities().FindPerson(Person);
	if (!P || !P->IsOnMap()) { return; }
	for (const FExploreSite& Site : World.Exploration.Sites)   // 本国发现了的神迹、站在上面或挨着
	{
		if (Site.Kind == EExploreSiteKind::Wonder && XWExploration::IsKnownBy(Site, P->Civilization) && XWExploration::IsAt(World, Site, P->TileIndex)) { Out.Add(Site.Landmark); }
	}
}

void XWTrialPanel::AutoPick(const FXWWorld& World, FXWTrialState& State)
{
	State.Companions.Reset();
	const FPerson* P = World.GetEntities().FindPerson(State.Person);
	const FExploreSite* Site = XWExploration::FindWonderSite(World, State.Landmark);
	if (!P || !Site) { return; }
	TArray<FPersonHandle> Can;
	TrialCandidates(World, *P, State.Person, *Site, Can);
	for (FPersonHandle H : Can)
	{
		if (State.Companions.Num() >= TrialMaxCompanions()) { break; }
		State.Companions.Add(H);
	}
}

FXWCommand XWTrialPanel::MakeCommand(const FXWTrialState& State)
{
	FXWCommand C;
	C.Verb = ECommandVerb::ExploreSite;
	C.Issuer = State.Person;
	C.Id = State.Landmark;
	C.People = State.Companions;
	return C;
}

void XWTrialPanel::Build(const FXWWorld& World, const FXWTrialState& State, FXWTrialData& Out)
{
	Out = FXWTrialData();
	const FPerson* P = World.GetEntities().FindPerson(State.Person);
	const FLandmarkDef* Def = XWLandmarks::Find(State.Landmark);
	const FExploreSite* Site = XWExploration::FindWonderSite(World, State.Landmark);
	if (!P || !Def || !Site) { return; }
	Out.bValid = true;
	const int32 Chapters = XWExploration::GetChapterCount(*Site);
	const int32 Chapter = FMath::Min(XWExploration::GetProgress(*Site, P->Civilization).Chapter, Chapters - 1);
	Out.Title = XWText::Fmt(TEXT("ExplorePanel.Title"), TEXT("Landmark"), FText::FromString(Def->DisplayName), TEXT("Difficulty"), XWText::Int(Site->Difficulty), TEXT("Chapter"), XWText::Int(Chapter + 1), TEXT("Chapters"), XWText::Int(Chapters));
	Out.Stage = XWText::Fmt(TEXT("ExplorePanel.Stage"), TEXT("Turns"), XWText::Int(XWExploration::GetParams().ChapterTurns), TEXT("Minus"), XWText::Num(XWExploration::GetParams().DifficultyStep * Site->Difficulty));

	auto Row = [&World](FPersonHandle H, bool bLeader, bool bSelected)
	{
		const FPerson* Q = World.GetEntities().FindPerson(H);
		FXWTrialMember M;
		M.Person = H;
		M.bLeader = bLeader;
		M.bSelected = bSelected;
		const float Avg = (Q->GetEffectiveAttribute(EAttribute::Strength) + Q->GetEffectiveAttribute(EAttribute::Endurance) + Q->GetEffectiveAttribute(EAttribute::Intelligence) + Q->GetEffectiveAttribute(EAttribute::Agility)) / 4.0f;
		M.Label = XWText::Fmt(TEXT("ExplorePanel.Member"), TEXT("Name"), FText::FromString(Q->Name), TEXT("Self"), FText::FromString(bLeader ? XWText::Str(TEXT("TrialPanel.Self")) : FString()), TEXT("Value"), XWText::Num(Avg), TEXT("Divinity"), XWText::Num(Q->GetHeldDivinity()));
		return M;
	};
	Out.Members.Add(Row(State.Person, true, true));
	TArray<FPersonHandle> Can;
	TrialCandidates(World, *P, State.Person, *Site, Can);
	for (FPersonHandle H : Can) { Out.Members.Add(Row(H, false, State.Companions.Contains(H))); }

	TArray<FPersonHandle> Team = { State.Person };
	Team.Append(State.Companions);
	Out.Chance = XWExploration::EstimateChance(World, Site->Id, Team);
	Out.ChanceText = XWText::Fmt(TEXT("ExplorePanel.Chance"), TEXT("Percent"), XWText::Num(Out.Chance * 100.0f), TEXT("Count"), XWText::Int(Team.Num()));
	Out.Fail = XWText::Fmt(TEXT("ExplorePanel.Fail"), TEXT("Amount"), XWText::Num(XWExploration::GetParams().BadDivinityPerDifficulty * Site->Difficulty));
	TArray<FString> Gifts;
	for (const FLandmarkInstance& Inst : World.GetGenResult().Landmarks)
	{
		if (Inst.DefId != State.Landmark) { continue; }
		for (FName Skill : Inst.RewardSkills)
		{
			const FNeutralSkillDef* SkillDef = XWNeutralSkills::Find(Skill);
			Gifts.Add(XWText::Fmt(TEXT("TrialPanel.RewardSkill"), TEXT("Grade"), FText::FromString(SkillDef ? GetSkillGradeName(SkillDef->Grade) : TEXT("?")), TEXT("Skill"), FText::FromString(SkillDef ? SkillDef->Name : Skill.ToString())));
		}
		break;
	}
	Out.Reward = XWText::Fmt(TEXT("ExplorePanel.Reward"), TEXT("Gifts"), FText::FromString(Gifts.Num() > 0 ? FString::Join(Gifts, *XWText::Str(TEXT("Common.ListSep"))) : XWText::Str(TEXT("TrialPanel.NoReward"))));

	const EExploreSiteResult R = XWExploration::CanStart(World, Site->Id, State.Person, State.Companions);
	Out.bCanTry = R == EExploreSiteResult::Ok;
	Out.Why = Out.bCanTry ? FString() : FString(GetExploreSiteResultName(R));
}

FString XWTrialPanel::Describe(const FXWTrialData& D)
{
	if (!D.bValid) { return TEXT("trial dialog is not open"); }
	FString S = D.Title + TEXT("\n") + D.Stage;
	for (int32 I = 0; I < D.Members.Num(); ++I)
	{
		const FXWTrialMember& M = D.Members[I];
		S += FString::Printf(TEXT("\n[%d]%s %s%s"), I, M.bSelected ? TEXT("*") : TEXT(" "), *M.Label, M.bCanPick ? TEXT("") : *(TEXT(" (off: ") + M.Why + TEXT(")")));
	}
	S += TEXT("\n") + D.ChanceText + TEXT("\n") + D.Fail + TEXT("\nreward: ") + D.Reward;
	S += D.bCanTry ? FString(TEXT("\nattempt: on")) : TEXT("\nattempt: off: ") + D.Why;
	return S;
}

// ---------------------------------------------------------------------------

void SXWTrialPanel::Construct(const FArguments& InArgs)
{
	DataGetter = InArgs._DataGetter;
	OnClose = InArgs._OnClose;
	OnAction = InArgs._OnAction;
	ChildSlot
	[
		SNew(SOverlay)
		+ SOverlay::Slot() [ SNew(SBorder).BorderImage(FXWStyle::Get().GetBrush(FXWStyle::BrushDim)) ]
		+ SOverlay::Slot().HAlign(HAlign_Center).VAlign(VAlign_Center).Padding(FMargin(40.0f, 70.0f, 40.0f, 40.0f))
		[
			SNew(SXWPanel)
			.Padding(FMargin(20.0f, 14.0f))
			[
				SNew(SBox).WidthOverride(640.0f).MaxDesiredHeight(620.0f)
				[
					SNew(SScrollBox) + SScrollBox::Slot() [ SAssignNew(Body, SVerticalBox) ]
				]
			]
		]
	];
	Rebuild();
}

void SXWTrialPanel::Tick(const FGeometry& AllottedGeometry, const double InCurrentTime, const float InDeltaTime)
{
	SCompoundWidget::Tick(AllottedGeometry, InCurrentTime, InDeltaTime);
	const FXWTrialData* D = DataGetter ? DataGetter() : nullptr;
	if (D && D->Signature() != BuiltSignature) { Rebuild(); }
}

FReply SXWTrialPanel::OnKeyDown(const FGeometry& MyGeometry, const FKeyEvent& InKeyEvent)
{
	if (InKeyEvent.GetKey() == EKeys::Escape) { OnClose.ExecuteIfBound(); return FReply::Handled(); }
	return SCompoundWidget::OnKeyDown(MyGeometry, InKeyEvent);
}

void SXWTrialPanel::Rebuild()
{
	if (!Body.IsValid()) { return; }
	Body->ClearChildren();
	const FXWTrialData* D = DataGetter ? DataGetter() : nullptr;
	BuiltSignature = D ? D->Signature() : FString();
	if (!D || !D->bValid) { return; }
	auto Line = [this](const FString& Text, const FLinearColor& Color, EXWFontSize Size = EXWFontSize::Caption)
	{
		Body->AddSlot().AutoHeight().Padding(0.0f, 2.0f)
		[
			SNew(STextBlock).Text(FText::FromString(Text)).Font(FXWStyle::Font(Size)).ColorAndOpacity(Color).AutoWrapText(true)
		];
	};
	auto Section = [this](const FText& Title)
	{
		Body->AddSlot().AutoHeight().Padding(0.0f, 10.0f, 0.0f, 4.0f)
		[
			SNew(STextBlock).Text(Title).Font(FXWStyle::Font(EXWFontSize::Subtitle, true)).ColorAndOpacity(XWColors::Gold)
		];
	};

	Body->AddSlot().AutoHeight()
	[
		SNew(SHorizontalBox)
		+ SHorizontalBox::Slot().FillWidth(1.0f).VAlign(VAlign_Center)
		[
			SNew(STextBlock).Text(FText::FromString(D->Title)).Font(FXWStyle::Font(EXWFontSize::Title, true)).ColorAndOpacity(XWColors::GoldHi).AutoWrapText(true)
		]
		+ SHorizontalBox::Slot().AutoWidth()
		[
			SNew(SXWButton).Kind(EXWButtonKind::Secondary).Text(XWText::Get(TEXT("TrialPanel.Cancel"))).OnClicked_Lambda([this]() { OnClose.ExecuteIfBound(); })
		]
	];
	Line(D->Stage, XWColors::PaperDim);

	Section(XWText::Get(TEXT("TrialPanel.Team")));
	for (int32 I = 0; I < D->Members.Num(); ++I)
	{
		const FXWTrialMember& M = D->Members[I];
		const FText Label = M.bLeader ? XWText::Get(TEXT("TrialPanel.Leader")) : M.bSelected ? XWText::Get(TEXT("TrialPanel.Picked")) : XWText::Get(TEXT("TrialPanel.Pick"));
		Body->AddSlot().AutoHeight().Padding(0.0f, 2.0f)
		[
			SNew(SHorizontalBox)
			+ SHorizontalBox::Slot().FillWidth(1.0f).VAlign(VAlign_Center)
			[
				SNew(STextBlock).Text(FText::FromString(M.bCanPick ? M.Label : M.Label + XWText::Fmt(TEXT("PersonPanel.SlotNote"), TEXT("Note"), FText::FromString(M.Why)))).Font(FXWStyle::Font(EXWFontSize::Body))
				.ColorAndOpacity(M.bSelected ? XWColors::Paper : XWColors::PaperDim).AutoWrapText(true)
			]
			+ SHorizontalBox::Slot().AutoWidth()
			[
				SNew(SXWButton).Kind(EXWButtonKind::ListItem).FontSize(EXWFontSize::Caption).Text(Label).IsEnabled(!M.bLeader && M.bCanPick).bSelected(M.bSelected)
				.DisabledReason(FText::FromString(M.bLeader ? XWText::Str(TEXT("TrialPanel.LeaderFixed")) : M.Why))
				.OnClicked_Lambda([this, I]() { OnAction.ExecuteIfBound(0, I); })
			]
		];
	}

	Section(XWText::Get(TEXT("TrialPanel.Odds")));
	Line(D->ChanceText, XWColors::GoldHi, EXWFontSize::Body);
	Line(D->Fail, XWColors::Paper);
	Line(XWText::Fmt(TEXT("TrialPanel.RewardLine"), TEXT("Reward"), FText::FromString(D->Reward)), XWColors::Paper);
	if (!D->Why.IsEmpty()) { Line(D->Why, XWColors::CinnabarHi); }
	Body->AddSlot().AutoHeight().Padding(0.0f, 10.0f, 0.0f, 0.0f).HAlign(HAlign_Left)
	[
		SNew(SXWButton).Kind(EXWButtonKind::Primary).FontSize(EXWFontSize::Caption).Text(XWText::Get(TEXT("TrialPanel.Try"))).IsEnabled(D->bCanTry).DisabledReason(FText::FromString(D->Why))
		.OnClicked_Lambda([this]() { OnAction.ExecuteIfBound(10, 0); })
	];
}

