// Copyright Epic Games, Inc. All Rights Reserved.

#include "UI/SXWDealTable.h"

#include "UI/SXWDiploPanel.h"
#include "UI/XWLens.h"
#include "UI/XWStyle.h"
#include "UI/XWWidgets.h"

#include "Entity/EntityRegistry.h"
#include "World/Observation.h"
#include "World/XWWorld.h"

#include "Widgets/Layout/SBorder.h"
#include "Widgets/Layout/SBox.h"
#include "Widgets/Layout/SScrollBox.h"
#include "Widgets/SBoxPanel.h"
#include "Widgets/SOverlay.h"
#include "Widgets/Text/STextBlock.h"
#include "Core/XWText.h"


FString FXWDealTableData::Signature() const
{
	FString S = Title + LeaderLine + Note + Attitude + SubmitWhy + (bCanSubmit ? TEXT("1") : TEXT("0")) + (bIncoming ? TEXT("i") : TEXT("")) + (bDemand ? TEXT("d") : TEXT(""));
	for (const TArray<FXWDealRow>* List : { &GiveRows, &WantRows, &GivePool, &WantPool })
	{
		S += TEXT("|");
		for (const FXWDealRow& R : *List) { S += R.Label + R.Step + TEXT("/"); }
	}
	return S;
}

namespace
{
	FString DealFirstChar(const FString& S) { return S.IsEmpty() ? FString(TEXT("?")) : S.Left(1); }

	/** 能放的一行写什么：「金币（有 120）」；数量不知道写「数量不知道」 */
	FString PoolLabel(const FXWWorld& World, const FDealItem& D)
	{
		switch ((EDealItemKind)D.Kind)
		{
		case EDealItemKind::Gold:
			return D.Amount < 0.0f ? XWText::Str(TEXT("DealTable.GoldUnknown")) : XWText::Fmt(TEXT("DealTable.GoldHave"), TEXT("Amount"), XWText::Num(D.Amount));
		case EDealItemKind::GoldPerTurn:
			return D.Amount < 0.0f ? XWText::Str(TEXT("DealTable.GoldPerTurnUnknown")) : XWText::Fmt(TEXT("DealTable.GoldPerTurnHave"), TEXT("Amount"), XWText::Num(D.Amount));
		case EDealItemKind::Resource:
		{
			FDealItem One = D;
			One.Amount = 1.0f;
			const FString Name = XWDiplomacy::DescribeDealItem(World, One);
			return XWText::Fmt(TEXT("DealTable.ResourceHave"), TEXT("Name"), FText::FromString(Name.LeftChop(3)), TEXT("Amount"), XWText::Num(D.Amount));   // 去掉「 ×1」
		}
		default:
			return XWDiplomacy::DescribeDealItem(World, D);
		}
	}

	FString StepOf(const FDealItem& D)
	{
		switch ((EDealItemKind)D.Kind)
		{
		case EDealItemKind::Gold:        return TEXT("+10");
		case EDealItemKind::GoldPerTurn: return TEXT("+1");
		case EDealItemKind::Resource:    return XWText::Str(TEXT("DealTable.StepUnit"));
		default:                         return XWText::Str(TEXT("DealTable.StepPlace"));
		}
	}

	bool SameThing(const FDealItem& A, const FDealItem& B)
	{
		return A.Kind == B.Kind && A.Id == B.Id && A.Item == B.Item && A.City == B.City;
	}
}

void XWDealTable::GetPool(const FXWWorld& World, FCivilizationHandle Viewer, FCivilizationHandle Partner, bool bMine, TArray<FDealItem>& Out)
{
	Out.Reset();
	const FCivObservation Obs = XWObserve::ObserveCivilization(World, Viewer);
	const FDealParts* Parts = Obs.DealParts.FindByPredicate([Partner](const FDealParts& P) { return P.Partner == Partner; });
	if (!Parts) { return; }
	for (const FDealItem& D : bMine ? Parts->CanGive : Parts->CanAsk)
	{
		if (((EDealItemKind)D.Kind == EDealItemKind::Gold || (EDealItemKind)D.Kind == EDealItemKind::GoldPerTurn || (EDealItemKind)D.Kind == EDealItemKind::Resource) && D.Amount == 0.0f) { continue; }   // 拿不出的不列
		Out.Add(D);
	}
}

bool XWDealTable::AddFromPool(const FXWWorld& World, FCivilizationHandle Viewer, FXWDealTableState& State, bool bMine, int32 PoolIndex)
{
	if (State.bIncoming || (State.bDemand && bMine)) { return false; }
	TArray<FDealItem> Pool;
	GetPool(World, Viewer, State.Partner, bMine, Pool);
	if (!Pool.IsValidIndex(PoolIndex)) { return false; }
	const FDealItem& P = Pool[PoolIndex];
	TArray<FDealItem>& Side = bMine ? State.Gives : State.Wants;
	const EDealItemKind Kind = (EDealItemKind)P.Kind;
	const float Step = Kind == EDealItemKind::Gold ? 10.0f : 1.0f;
	FDealItem* Existing = Side.FindByPredicate([&P](const FDealItem& D) { return SameThing(D, P); });
	if (Kind == EDealItemKind::Gold || Kind == EDealItemKind::GoldPerTurn || Kind == EDealItemKind::Resource)
	{
		const float Have = Existing ? Existing->Amount : 0.0f;
		float Next = Have + Step;
		if (P.Amount >= 0.0f) { Next = FMath::Min(Next, FMath::FloorToFloat(P.Amount)); }   // 不超过拿得出的
		if (Next <= Have) { return false; }
		if (Existing) { Existing->Amount = Next; }
		else { FDealItem D = P; D.Amount = Next; Side.Add(D); }
		return true;
	}
	if (Existing) { return false; }
	FDealItem D = P;
	D.Amount = 0.0f;
	Side.Add(D);
	return true;
}

void XWDealTable::RemoveAt(FXWDealTableState& State, bool bMine, int32 Index)
{
	if (State.bIncoming) { return; }
	TArray<FDealItem>& Side = bMine ? State.Gives : State.Wants;
	if (Side.IsValidIndex(Index)) { Side.RemoveAt(Index); }
}

bool XWDealTable::LoadIncoming(const FXWWorld& World, FCivilizationHandle Viewer, FCivilizationHandle Partner, FXWDealTableState& State)
{
	const FCivilization* Them = World.GetEntities().FindCivilization(Partner);
	const FDealOffer* Offer = Them ? Them->DealOffers.Find(Viewer) : nullptr;
	if (!Offer) { return false; }
	State = FXWDealTableState();
	State.Partner = Partner;
	State.bIncoming = true;
	State.bDemand = Offer->bDemand;
	State.Gives = Offer->Wants;   // 它要的 = 我们给
	State.Wants = Offer->Gives;   // 它给的 = 我们要
	return true;
}

void XWDealTable::Reverse(FXWDealTableState& State)
{
	State.bIncoming = false;   // 它要的已经在「我们给」、它给的在「我们要」，改成我方提议
	State.bDemand = false;
}

FString XWDealTable::DealWhy(EDealResult Result)
{
	switch (Result)
	{
	case EDealResult::Ok:              return XWText::Str(TEXT("DealTable.WhyOk"));
	case EDealResult::BadCivilization: return XWText::Str(TEXT("DealTable.WhyBadCiv"));
	case EDealResult::NoKing:          return XWText::Str(TEXT("DealTable.WhyNoKing"));
	case EDealResult::NoTradeRoute:    return XWText::Str(TEXT("DealTable.WhyNoRoute"));
	case EDealResult::Empty:           return XWText::Str(TEXT("DealTable.WhyEmpty"));
	case EDealResult::NotHostile:      return XWText::Str(TEXT("DealTable.WhyNotHostile"));
	case EDealResult::BadItem:         return XWText::Str(TEXT("DealTable.WhyBadItem"));
	case EDealResult::HasBlueprint:    return XWText::Str(TEXT("DealTable.WhyHasBlueprint"));
	case EDealResult::NoRoom:          return XWText::Str(TEXT("DealTable.WhyNoRoom"));
	case EDealResult::NoOffer:         return XWText::Str(TEXT("DealTable.WhyNoOffer"));
	case EDealResult::OneCityOnly:     return XWText::Str(TEXT("DealTable.WhyOneCity"));
	default:                           return XWText::Str(TEXT("DealTable.WhyOther"));
	}
}

FString XWDealTable::Attitude(const FXWWorld& World, FCivilizationHandle Viewer, const FXWDealTableState& State, bool* OutCanSubmit, FString* OutWhy)
{
	if (OutCanSubmit) { *OutCanSubmit = false; }
	if (State.bIncoming)
	{
		const FDealValuation V = XWDiplomacy::EvaluateDeal(World, Viewer, State.Partner, State.Wants, State.Gives, false);   // 站在我们这边：收到 = 我们要的
		return XWText::Fmt(V.Received >= V.Given ? TEXT("DiploPanel.ValueGain") : TEXT("DiploPanel.ValueLoss"), TEXT("Received"), XWText::Num(V.Received), TEXT("Given"), XWText::Num(V.Given), TEXT("Diff"), XWText::Num(FMath::Abs(V.Received - V.Given)));
	}
	if (State.Gives.Num() == 0 && State.Wants.Num() == 0) { if (OutWhy) { *OutWhy = XWText::Str(TEXT("DealTable.TableEmpty")); } return XWText::Str(TEXT("DealTable.TableEmpty")); }
	const EDealResult R = XWDiplomacy::CanProposeDeal(World, Viewer, State.Partner, State.Gives, State.Wants, State.bDemand);
	if (R != EDealResult::Ok)
	{
		if (OutWhy) { *OutWhy = DealWhy(R); }
		return XWText::Fmt(TEXT("DealTable.CannotPropose"), TEXT("Reason"), FText::FromString(DealWhy(R)));
	}
	if (OutCanSubmit) { *OutCanSubmit = true; }
	if (State.bDemand) { return XWText::Str(TEXT("DealTable.DemandUnlikely")); }
	const FDealValuation V = XWDiplomacy::EvaluateDeal(World, State.Partner, Viewer, State.Gives, State.Wants, false);
	if (V.bAccept) { return XWText::Str(TEXT("DealTable.WillAccept")); }
	return V.Shortfall() <= FMath::Max(10.0f, 0.25f * FMath::Max(V.Given, V.Received)) ? XWText::Str(TEXT("DealTable.ShortSome")) : XWText::Str(TEXT("DealTable.ShortMuch"));
}

void XWDealTable::Build(const FXWWorld& World, FCivilizationHandle Viewer, const FXWDealTableState& State, FXWDealTableData& Out)
{
	Out = FXWDealTableData();
	const FCivilization* Me = World.GetEntities().FindCivilization(Viewer);
	const FCivilization* Them = World.GetEntities().FindCivilization(State.Partner);
	if (!Me || !Them) { return; }
	Out.bValid = true;
	Out.bDemand = State.bDemand;
	Out.bIncoming = State.bIncoming;
	Out.Title = State.bIncoming ? XWText::Fmt(State.bDemand ? TEXT("DealTable.TitleIncomingDemand") : TEXT("DealTable.TitleIncomingDeal"), TEXT("Civ"), FText::FromString(Them->Name))
		: XWText::Fmt(State.bDemand ? TEXT("DealTable.TitleDemand") : TEXT("DealTable.TitleDeal"), TEXT("Civ"), FText::FromString(Them->Name));
	Out.MyName = Me->Name;
	Out.TheirName = Them->Name;
	Out.MyKing = World.GetCities().GetKingOf(Viewer);
	Out.TheirKing = World.GetCities().GetKingOf(State.Partner);
	const FPerson* MyKing = World.GetEntities().FindPerson(Out.MyKing);
	const FPerson* TheirKing = World.GetEntities().FindPerson(Out.TheirKing);
	Out.MyInitial = DealFirstChar(MyKing ? MyKing->Name : Me->Name);
	Out.TheirInitial = DealFirstChar(TheirKing ? TheirKing->Name : Them->Name);
	Out.MyColor = XWLens::GodColor(World.FindGodOf(Viewer));
	Out.TheirColor = XWLens::GodColor(World.FindGodOf(State.Partner));
	const EDiplomaticState Rel = XWRelations::GetState(World, Viewer, State.Partner);
	Out.TheirBorder = Rel == EDiplomaticState::War ? XWColors::CinnabarHi : Rel == EDiplomaticState::Guarded ? XWColors::Gold : XWColors::Paper;
	Out.LeaderLine = State.LeaderLine;
	Out.Note = State.Note;
	Out.Attitude = Attitude(World, Viewer, State, &Out.bCanSubmit, &Out.SubmitWhy);
	for (const FDealItem& D : State.Gives) { Out.GiveRows.Add({ XWDiplomacy::DescribeDealItem(World, D), FString() }); }
	for (const FDealItem& D : State.Wants) { Out.WantRows.Add({ XWDiplomacy::DescribeDealItem(World, D), FString() }); }
	if (State.bIncoming) { return; }
	TArray<FDealItem> Pool;
	if (!State.bDemand)
	{
		GetPool(World, Viewer, State.Partner, true, Pool);
		for (const FDealItem& D : Pool) { Out.GivePool.Add({ PoolLabel(World, D), StepOf(D) }); }
	}
	GetPool(World, Viewer, State.Partner, false, Pool);
	for (const FDealItem& D : Pool) { Out.WantPool.Add({ PoolLabel(World, D), StepOf(D) }); }
}

FString XWDealTable::Describe(const FXWDealTableData& D)
{
	FString S = D.Title + TEXT(" | ") + D.Attitude;
	if (!D.LeaderLine.IsEmpty()) { S += TEXT("\nthey say: ") + D.LeaderLine; }
	if (!D.Note.IsEmpty()) { S += TEXT("\nnote: ") + D.Note; }
	auto List = [&S](const TCHAR* Title, const TArray<FXWDealRow>& Rows)
	{
		for (int32 I = 0; I < Rows.Num(); ++I) { S += FString::Printf(TEXT("\n%s[%d] %s%s"), Title, I, *Rows[I].Label, Rows[I].Step.IsEmpty() ? TEXT("") : *(TEXT(" (") + Rows[I].Step + TEXT(")"))); }
	};
	List(TEXT("table/give"), D.GiveRows);
	List(TEXT("table/want"), D.WantRows);
	List(TEXT("pool/give"), D.GivePool);
	List(TEXT("pool/want"), D.WantPool);
	S += D.bIncoming ? TEXT("\nbuttons: accept / reject / edit") : FString::Printf(TEXT("\nsubmit: %s"), D.bCanSubmit ? TEXT("on") : *(TEXT("off: ") + D.SubmitWhy));
	return S;
}

// ---------------------------------------------------------------------------

void SXWDealTable::Construct(const FArguments& InArgs)
{
	DataGetter = InArgs._DataGetter;
	PortraitGetter = InArgs._PortraitGetter;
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
				SNew(SBox).WidthOverride(940.0f).MaxDesiredHeight(700.0f)
				[
					SNew(SScrollBox) + SScrollBox::Slot() [ SAssignNew(Body, SVerticalBox) ]
				]
			]
		]
	];
	Rebuild();
}

void SXWDealTable::Tick(const FGeometry& AllottedGeometry, const double InCurrentTime, const float InDeltaTime)
{
	SCompoundWidget::Tick(AllottedGeometry, InCurrentTime, InDeltaTime);
	const FXWDealTableData* D = DataGetter ? DataGetter() : nullptr;
	if (D && D->Signature() != BuiltSignature) { Rebuild(); }
}

FReply SXWDealTable::OnKeyDown(const FGeometry& MyGeometry, const FKeyEvent& InKeyEvent)
{
	if (InKeyEvent.GetKey() == EKeys::Escape) { OnClose.ExecuteIfBound(); return FReply::Handled(); }
	return SCompoundWidget::OnKeyDown(MyGeometry, InKeyEvent);
}

void SXWDealTable::Rebuild()
{
	if (!Body.IsValid()) { return; }
	Body->ClearChildren();
	const FXWDealTableData* D = DataGetter ? DataGetter() : nullptr;
	BuiltSignature = D ? D->Signature() : FString();
	if (!D || !D->bValid) { return; }
	auto Text = [](const FString& S, const FLinearColor& Color, EXWFontSize Size = EXWFontSize::Caption, bool bBold = false)
	{
		return SNew(STextBlock).Text(FText::FromString(S)).Font(FXWStyle::Font(Size, bBold)).ColorAndOpacity(Color).AutoWrapText(true);
	};

	// 头上：标题、关闭
	Body->AddSlot().AutoHeight()
	[
		SNew(SHorizontalBox)
		+ SHorizontalBox::Slot().FillWidth(1.0f).VAlign(VAlign_Center) [ Text(D->Title, XWColors::GoldHi, EXWFontSize::Title, true) ]
		+ SHorizontalBox::Slot().AutoWidth()
		[
			SNew(SXWButton).Kind(EXWButtonKind::Secondary).Text(XWText::Get(TEXT("DealTable.Close"))).OnClicked_Lambda([this]() { OnClose.ExecuteIfBound(); })
		]
	];
	// 两边头像，对方的话在他头像下面
	Body->AddSlot().AutoHeight().Padding(0.0f, 10.0f)
	[
		SNew(SHorizontalBox)
		+ SHorizontalBox::Slot().AutoWidth()
		[
			SNew(SVerticalBox)
			+ SVerticalBox::Slot().AutoHeight() [ XWMakePortrait(96.0f, D->MyKing, D->MyInitial, D->MyColor, XWColors::Gold, PortraitGetter) ]
			+ SVerticalBox::Slot().AutoHeight().Padding(0.0f, 4.0f) [ Text(D->MyName, XWColors::Paper, EXWFontSize::Body, true) ]
		]
		+ SHorizontalBox::Slot().FillWidth(1.0f).VAlign(VAlign_Center).Padding(20.0f, 0.0f)
		[
			SNew(SVerticalBox)
			+ SVerticalBox::Slot().AutoHeight() [ Text(D->Attitude, XWColors::GoldHi, EXWFontSize::Subtitle, true) ]
			+ SVerticalBox::Slot().AutoHeight().Padding(0.0f, 6.0f, 0.0f, 0.0f) [ Text(D->Note, XWColors::Paper) ]
		]
		+ SHorizontalBox::Slot().AutoWidth()
		[
			SNew(SVerticalBox)
			+ SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Right) [ XWMakePortrait(96.0f, D->TheirKing, D->TheirInitial, D->TheirColor, D->TheirBorder, PortraitGetter) ]
			+ SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Right).Padding(0.0f, 4.0f) [ Text(D->TheirName, XWColors::Paper, EXWFontSize::Body, true) ]
			+ SVerticalBox::Slot().AutoHeight().Padding(0.0f, 2.0f)
			[
				SNew(SBox).WidthOverride(260.0f) [ Text(D->LeaderLine.IsEmpty() ? FString() : XWText::Fmt(TEXT("DiploPanel.LeaderQuote"), TEXT("Line"), FText::FromString(D->LeaderLine)), XWColors::Gold) ]
			]
		]
	];
	Body->AddSlot().AutoHeight().Padding(0.0f, 4.0f) [ XWMakeDivider() ];

	// 两栏：桌上的（点了拿下）、能放的（点了加）
	auto Column = [this, D, &Text](bool bMine) -> TSharedRef<SWidget>
	{
		TSharedRef<SVerticalBox> Col = SNew(SVerticalBox);
		const TArray<FXWDealRow>& Rows = bMine ? D->GiveRows : D->WantRows;
		const TArray<FXWDealRow>& Pool = bMine ? D->GivePool : D->WantPool;
		Col->AddSlot().AutoHeight().Padding(0.0f, 0.0f, 0.0f, 4.0f) [ Text(bMine ? XWText::Str(TEXT("DealTable.WeGive")) : XWText::Str(TEXT("DealTable.WeWant")), XWColors::Gold, EXWFontSize::Subtitle, true) ];
		if (Rows.Num() == 0) { Col->AddSlot().AutoHeight() [ Text(XWText::Str(TEXT("DealTable.Empty")), XWColors::PaperDim) ]; }
		for (int32 I = 0; I < Rows.Num(); ++I)
		{
			const int32 Code = bMine ? 2 : 3;
			Col->AddSlot().AutoHeight().Padding(0.0f, 2.0f)
			[
				SNew(SHorizontalBox)
				+ SHorizontalBox::Slot().FillWidth(1.0f).VAlign(VAlign_Center) [ Text(Rows[I].Label, XWColors::Paper, EXWFontSize::Body) ]
				+ SHorizontalBox::Slot().AutoWidth()
				[
					SNew(SXWButton).Kind(EXWButtonKind::ListItem).FontSize(EXWFontSize::Caption).Text(XWText::Get(TEXT("DealTable.Remove"))).IsEnabled(!D->bIncoming)
					.OnClicked_Lambda([this, Code, I]() { OnAction.ExecuteIfBound(Code, I); })
				]
			];
		}
		if (Pool.Num() > 0)
		{
			Col->AddSlot().AutoHeight().Padding(0.0f, 10.0f, 0.0f, 4.0f) [ Text(bMine ? XWText::Str(TEXT("DealTable.OurPool")) : XWText::Str(TEXT("DealTable.TheirPool")), XWColors::PaperDim, EXWFontSize::Caption, true) ];
			for (int32 I = 0; I < Pool.Num(); ++I)
			{
				const int32 Code = bMine ? 0 : 1;
				Col->AddSlot().AutoHeight().Padding(0.0f, 1.0f)
				[
					SNew(SHorizontalBox)
					+ SHorizontalBox::Slot().FillWidth(1.0f).VAlign(VAlign_Center) [ Text(Pool[I].Label, XWColors::PaperDim) ]
					+ SHorizontalBox::Slot().AutoWidth()
					[
						SNew(SXWButton).Kind(EXWButtonKind::ListItem).FontSize(EXWFontSize::Caption).Text(FText::FromString(Pool[I].Step))
						.OnClicked_Lambda([this, Code, I]() { OnAction.ExecuteIfBound(Code, I); })
					]
				];
			}
		}
		return Col;
	};
	Body->AddSlot().AutoHeight()
	[
		SNew(SHorizontalBox)
		+ SHorizontalBox::Slot().FillWidth(1.0f).Padding(0.0f, 0.0f, 12.0f, 0.0f) [ Column(true) ]
		+ SHorizontalBox::Slot().FillWidth(1.0f).Padding(12.0f, 0.0f, 0.0f, 0.0f) [ Column(false) ]
	];

	// 底下按钮
	TSharedRef<SHorizontalBox> Buttons = SNew(SHorizontalBox);
	auto Button = [this, &Buttons](const FText& Label, int32 Code, bool bEnabled, const FString& Why, EXWButtonKind Kind)
	{
		Buttons->AddSlot().AutoWidth().Padding(0.0f, 0.0f, 8.0f, 0.0f)
		[
			SNew(SXWButton).Kind(Kind).Text(Label).IsEnabled(bEnabled).DisabledReason(FText::FromString(Why))
			.OnClicked_Lambda([this, Code]() { OnAction.ExecuteIfBound(Code, 0); })
		];
	};
	if (D->bIncoming)
	{
		Button(XWText::Get(TEXT("DealTable.Accept")), 20, true, FString(), EXWButtonKind::Primary);
		Button(XWText::Get(TEXT("DealTable.Reject")), 21, true, FString(), EXWButtonKind::Secondary);
		Button(XWText::Get(TEXT("DealTable.Revise")), 22, true, FString(), EXWButtonKind::Secondary);
	}
	else
	{
		Button(XWText::Get(TEXT("DealTable.Submit")), 10, D->bCanSubmit, D->SubmitWhy, EXWButtonKind::Primary);
		Button(XWText::Get(TEXT("DealTable.Fairer")), 11, D->bCanSubmit && !D->bDemand, D->bDemand ? XWText::Str(TEXT("DealTable.NoCounterOnDemand")) : D->SubmitWhy, EXWButtonKind::Secondary);
		Button(XWText::Get(TEXT("DealTable.Clear")), 12, D->GiveRows.Num() + D->WantRows.Num() > 0, FString(), EXWButtonKind::Secondary);
	}
	Body->AddSlot().AutoHeight().Padding(0.0f, 14.0f, 0.0f, 0.0f) [ Buttons ];
}

