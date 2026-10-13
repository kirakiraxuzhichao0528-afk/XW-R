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
#include "World/LandmarkTrials.h"
#include "World/LandmarkTypes.h"
#include "World/NeutralSkillPool.h"
#include "World/SignatureSkills.h"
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

namespace
{
	/** 闯关同伴最多几个（队伍 3 人，含打开的人） */
	constexpr int32 TrialMaxCompanions = 2;

	/** 这个人站在这个神迹格上或挨着 → 那一格；否则 INDEX_NONE（与闯关判定同一口径） */
	int32 TrialNearTile(const FXWWorld& World, const FPerson& P, FName Landmark)
	{
		if (!P.IsOnMap() || P.TileIndex == INDEX_NONE) { return INDEX_NONE; }
		auto Is = [&World, Landmark](int32 Tile) { const FLandmarkDef* Def = XWLandmarks::FindAt(World.GetMap(), Tile); return Def && Def->Id == Landmark; };
		if (Is(P.TileIndex)) { return P.TileIndex; }
		TArray<int32> Neighbors;
		World.GetGrid().GetNeighbors(P.TileIndex, Neighbors);
		for (int32 N : Neighbors) { if (Is(N)) { return N; } }
		return INDEX_NONE;
	}

	/** 候选：本国站着的、在神迹格上或挨着的人（打开的人除外），按这一维从高到低、同分按句柄序 */
	void TrialCandidates(const FXWWorld& World, const FPerson& Leader, FPersonHandle LeaderHandle, FName Landmark, EAttribute Attr, TArray<FPersonHandle>& Out)
	{
		Out.Reset();
		const FCivilization* Civ = World.GetEntities().FindCivilization(Leader.Civilization);
		if (!Civ) { return; }
		for (FPersonHandle H : Civ->People)
		{
			const FPerson* P = World.GetEntities().FindPerson(H);
			if (H == LeaderHandle || !P || P->IsMonster() || P->IsIncapacitated() || TrialNearTile(World, *P, Landmark) == INDEX_NONE) { continue; }
			Out.Add(H);
		}
		Out.Sort([&World, Attr](const FPersonHandle& A, const FPersonHandle& B)
		{
			const float VA = World.GetEntities().FindPerson(A)->GetEffectiveAttribute(Attr);
			const float VB = World.GetEntities().FindPerson(B)->GetEffectiveAttribute(Attr);
			return VA != VB ? VA > VB : A.Index < B.Index;
		});
	}

	FString TrialKindName(FName Kind)
	{
		const FItemDef* Def = XWItems::FindDef(Kind);
		return Def ? Def->DisplayName : Kind.ToString();
	}
}

void XWTrialPanel::ListNear(const FXWWorld& World, FPersonHandle Person, TArray<FName>& Out)
{
	Out.Reset();
	const FPerson* P = World.GetEntities().FindPerson(Person);
	if (!P) { return; }
	for (const FLandmarkDef& Def : XWLandmarks::GetAll())
	{
		if (TrialNearTile(World, *P, Def.Id) != INDEX_NONE) { Out.Add(Def.Id); }
	}
}

void XWTrialPanel::AutoPick(const FXWWorld& World, FXWTrialState& State)
{
	State.Companions.Reset();
	const FPerson* P = World.GetEntities().FindPerson(State.Person);
	if (!P) { return; }
	const EAttribute Attr = XWLandmarkTrials::GetStageAttribute(State.Landmark, XWLandmarkTrials::GetProgress(World, P->Civilization, State.Landmark));
	TArray<FPersonHandle> Can;
	TrialCandidates(World, *P, State.Person, State.Landmark, Attr, Can);
	for (FPersonHandle H : Can)
	{
		if (State.Companions.Num() >= TrialMaxCompanions) { break; }
		if (World.GetEntities().FindPerson(H)->AttacksLeft > 0) { State.Companions.Add(H); }   // 这回合行动过的不挑
	}
}

FXWCommand XWTrialPanel::MakeCommand(const FXWTrialState& State)
{
	FXWCommand C;
	C.Verb = ECommandVerb::Trial;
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
	const int32 Tier = XWLandmarkTrials::GetTier(State.Landmark);
	if (!P || !Def || Tier <= 0) { return; }
	Out.bValid = true;
	const FCivilization* Civ = World.GetEntities().FindCivilization(P->Civilization);
	const int32 StageCount = Tier + 1;
	const int32 Stage = FMath::Min(XWLandmarkTrials::GetProgress(World, P->Civilization, State.Landmark), StageCount - 1);
	const EAttribute Attr = XWLandmarkTrials::GetStageAttribute(State.Landmark, Stage);
	Out.Title = FString::Printf(TEXT("闯关：%s · %d 档 · 第 %d / %d 关"), *Def->DisplayName, Tier, Stage + 1, StageCount);
	const float Minus = World.LandmarkTrialParams.ThresholdPerTier * (float)(Tier - 1);
	Out.Stage = FString::Printf(TEXT("这一关判%s：按队里%s最高的人算%s；每多一个同伴成功率 +%.0f%%（封顶 95%%）"), GetAttributeName(Attr), GetAttributeName(Attr),
		Minus > 0.0f ? *FString::Printf(TEXT("，先减 %.0f"), Minus) : TEXT(""), World.LandmarkTrialParams.CompanionBonus);

	// 队伍：打开的人固定在第一行，候选按这一维从高到低
	auto Row = [&World, Attr](FPersonHandle H, bool bLeader, bool bSelected)
	{
		const FPerson* Q = World.GetEntities().FindPerson(H);
		FXWTrialMember M;
		M.Person = H;
		M.bLeader = bLeader;
		M.bSelected = bSelected;
		M.Label = FString::Printf(TEXT("%s%s · %s %.0f · 神性 %.0f"), *Q->Name, bLeader ? TEXT("（他自己）") : TEXT(""), GetAttributeName(Attr), Q->GetEffectiveAttribute(Attr), Q->GetHeldDivinity());
		if (Q->AttacksLeft <= 0) { M.bCanPick = false; M.Why = TEXT("这回合已经行动过"); }
		return M;
	};
	Out.Members.Add(Row(State.Person, true, true));
	TArray<FPersonHandle> Can;
	TrialCandidates(World, *P, State.Person, State.Landmark, Attr, Can);
	for (FPersonHandle H : Can) { Out.Members.Add(Row(H, false, State.Companions.Contains(H))); }

	// 成功率、代价、奖励
	TArray<FPersonHandle> Team = { State.Person };
	Team.Append(State.Companions);
	Out.Chance = XWLandmarkTrials::GetChance(World, Team, State.Landmark, Stage);
	Out.ChanceText = FString::Printf(TEXT("成功率 %.0f%%（%d 人）"), Out.Chance * 100.0f, Team.Num());
	Out.Fail = FString::Printf(TEXT("没过：队里每人掉 %.0f 神性进伤兵池（最少留 1，不会倒下），进度不丢，下回合再试。闯关的人这回合的行动都用完"),
		World.LandmarkTrialParams.FailDivinityPerTier * (float)Tier);
	TArray<FString> Gifts;
	if (const FLandmarkTrialReward* Reward = Civ ? XWLandmarkTrials::FindReward(Civ->Progress.Era, Tier) : nullptr)
	{
		const int32 Tile = TrialNearTile(World, *P, State.Landmark);
		FName Kind = Tile != INDEX_NONE ? XWAppeasementKinds::FindForTile(World.GetMap().GetTile(Tile)) : NAME_None;
		if (Kind.IsNone()) { Kind = FName(TEXT("Appeasement.Generic")); }
		if (Reward->Appeasements > 0) { Gifts.Add(FString::Printf(TEXT("安抚物「%s」%d 件（每件 %.0f%% 是优秀）"), *TrialKindName(Kind), Reward->Appeasements, Reward->FineChance)); }
		if (Reward->Blueprints > 0) { Gifts.Add(FString::Printf(TEXT("本国还没有的 D 级构筑术式图纸 %d 张"), Reward->Blueprints)); }
	}
	for (const FLandmarkInstance& Inst : World.GetGenResult().Landmarks)
	{
		if (Inst.DefId != State.Landmark) { continue; }
		for (FName Skill : Inst.RewardSkills)
		{
			const FSignatureSkillDef* SkillDef = XWSignatureSkills::Find(Skill);
			Gifts.Add(FString::Printf(TEXT("%s 级术式「%s」"), SkillDef ? GetSkillGradeName(SkillDef->Grade) : TEXT("?"), SkillDef ? *SkillDef->Name : *Skill.ToString()));
		}
		break;
	}
	Out.Reward = FString::Printf(TEXT("全部 %d 关过完才给，先通关的文明拿走、神迹随即关闭：%s"), StageCount, Gifts.Num() > 0 ? *FString::Join(Gifts, TEXT("、")) : TEXT("这个时代没有奖励"));

	const ELandmarkTrialResult R = XWLandmarkTrials::CanAttempt(World, Team, State.Landmark);
	Out.bCanTry = R == ELandmarkTrialResult::Ok;
	Out.Why = Out.bCanTry ? FString() : FString(GetLandmarkTrialResultName(R));
}

FString XWTrialPanel::Describe(const FXWTrialData& D)
{
	if (!D.bValid) { return TEXT("闯关弹窗没开"); }
	FString S = D.Title + TEXT("\n") + D.Stage;
	for (int32 I = 0; I < D.Members.Num(); ++I)
	{
		const FXWTrialMember& M = D.Members[I];
		S += FString::Printf(TEXT("\n[%d]%s %s%s"), I, M.bSelected ? TEXT("★") : TEXT("　"), *M.Label, M.bCanPick ? TEXT("") : *(TEXT("（灰：") + M.Why + TEXT("）")));
	}
	S += TEXT("\n") + D.ChanceText + TEXT("\n") + D.Fail + TEXT("\n通关奖励：") + D.Reward;
	S += D.bCanTry ? FString(TEXT("\n闯这一关：能点")) : TEXT("\n闯这一关：灰：") + D.Why;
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
				SNew(STextBlock).Text(FText::FromString(M.bCanPick ? M.Label : M.Label + TEXT("（") + M.Why + TEXT("）"))).Font(FXWStyle::Font(EXWFontSize::Body))
				.ColorAndOpacity(M.bSelected ? XWColors::Paper : XWColors::PaperDim).AutoWrapText(true)
			]
			+ SHorizontalBox::Slot().AutoWidth()
			[
				SNew(SXWButton).Kind(EXWButtonKind::ListItem).FontSize(EXWFontSize::Caption).Text(Label).IsEnabled(!M.bLeader && M.bCanPick).bSelected(M.bSelected)
				.DisabledReason(FText::FromString(M.bLeader ? FString(TEXT("打开的人固定在队里")) : M.Why))
				.OnClicked_Lambda([this, I]() { OnAction.ExecuteIfBound(0, I); })
			]
		];
	}

	Section(XWText::Get(TEXT("TrialPanel.Odds")));
	Line(D->ChanceText, XWColors::GoldHi, EXWFontSize::Body);
	Line(D->Fail, XWColors::Paper);
	Line(TEXT("通关奖励：") + D->Reward, XWColors::Paper);
	if (!D->Why.IsEmpty()) { Line(D->Why, XWColors::CinnabarHi); }
	Body->AddSlot().AutoHeight().Padding(0.0f, 10.0f, 0.0f, 0.0f).HAlign(HAlign_Left)
	[
		SNew(SXWButton).Kind(EXWButtonKind::Primary).FontSize(EXWFontSize::Caption).Text(XWText::Get(TEXT("TrialPanel.Try"))).IsEnabled(D->bCanTry).DisabledReason(FText::FromString(D->Why))
		.OnClicked_Lambda([this]() { OnAction.ExecuteIfBound(10, 0); })
	];
}

