// Copyright Epic Games, Inc. All Rights Reserved.

#include "UI/SXWPolicyPanel.h"
#include "World/Governor.h"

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
#include "World/Creeds.h"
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


FString FXWPolicyPanelData::Signature() const
{
	FString S = FString::FromInt(Page) + Header + PriceLine + Notice;
	auto Add = [&S](const TArray<FXWPolicyChoice>& List)
	{
		for (const FXWPolicyChoice& C : List) { S += C.Title + FString::Join(C.Lines, TEXT("/")) + C.Button + C.Why + (C.bEnabled ? TEXT("1") : TEXT("0")); }
	};
	Add(Regimes);
	for (const FXWCreedLayerView& L : Creeds) { S += L.Title; Add(L.Choices); }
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

	/** 这一个体制的君主 / 城主 / 首的称谓（职位表的一级） */
	FString OfficeLine(const FRegimeDef& Def)
	{
		TArray<FString> Parts;
		for (int32 Seat = 0; Seat < (int32)ERegimeSeat::Num; ++Seat)
		{
			if (const FRegimeOfficeDef* O = XWRegime::FindOffice(Def.Id, (ERegimeSeat)Seat))
			{
				const TCHAR* Key = Seat == (int32)ERegimeSeat::Monarch ? TEXT("PolicyPanel.SeatMonarch") : Seat == (int32)ERegimeSeat::Governor ? TEXT("PolicyPanel.SeatGovernor") : TEXT("PolicyPanel.SeatHead");
				Parts.Add(XWText::Fmt(Key, TEXT("Office"), FText::FromString(O->DisplayName)));
			}
		}
		return FString::Join(Parts, *XWText::Str(TEXT("Common.ListSep")));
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

FXWCommand XWPolicyPanel::MakeCreedCommand(const FXWWorld& World, FCivilizationHandle Civ, FName Creed)
{
	FXWCommand C;
	C.Verb = ECommandVerb::ChooseCreed;
	C.Issuer = World.GetKingOf(Civ);
	C.Source = ECommandSource::Player;
	C.Id = Creed;
	return C;
}

FString XWPolicyPanel::CreedTopBarText(const FXWWorld& World, FCivilizationHandle Civ)
{
	for (const FCreedDef& D : XWCreeds::GetAll())
	{
		if (XWCreeds::CanChoose(World, Civ, D.Id) == ECreedResult::Ok) { return XWText::Str(TEXT("PolicyPanel.TopCreedAvailable")); }
	}
	return XWText::Str(TEXT("PolicyPanel.TopCreed"));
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

	// --- 政体页、宗教体制页（5b）---
	if (Out.Page < 2)
	{
		const ERegimeKind Kind = (ERegimeKind)Out.Page;
		const FRegimeDef* Now = XWRegime::GetCurrent(World, CivHandle, Kind);
		const int32 Cooldown = XWRegime::GetCooldownLeft(World, CivHandle, Kind);
		Out.Header = XWText::Fmt(TEXT("PolicyPanel.RegimeHeader"), TEXT("Kind"), FText::FromString(GetRegimeKindName(Kind)),
			TEXT("Name"), FText::FromString(Now ? Now->DisplayName : XWText::Str(TEXT("PolicyPanel.NoRegime"))));
		Out.PriceLine = Cooldown > 0 ? XWText::Fmt(TEXT("PolicyPanel.RegimeCooling"), TEXT("Turns"), XWText::Int(Cooldown))
			: XWText::Fmt(TEXT("PolicyPanel.RegimeRule"), TEXT("Turns"), XWText::Int(World.RegimeParams.SwitchCooldownTurns));
		if (!Now) { Out.Notice = XWText::Str(Kind == ERegimeKind::Polity ? TEXT("PolicyPanel.FirstPolityNotice") : TEXT("PolicyPanel.FirstFaithNotice")); }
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
						: XWText::Fmt(TEXT("PolicyPanel.NeedEra"), TEXT("Era"), FText::FromString(GetEraName(Def.Era)));
				}
				else
				{
					const FCommandResult R = XWCommand::Check(World, MakeRegimeCommand(World, CivHandle, Def.Id));
					if (R.bOk) { C.bEnabled = true; } else { C.Why = R.Text; }
				}
			}
			Out.Regimes.Add(MoveTemp(C));
		}
	}

	// --- 信条（E-3c）：本国主神那棵树，七层 ---
	if (Out.Page == 2)
	{
		const FGod* God = World.GetGods().Find(Civ->PrimaryGod);
		const float Faith = Civ->GetTreasury(EYieldType::Faith);
		Out.Header = XWText::Fmt(TEXT("PolicyPanel.CreedHeader"), TEXT("God"), FText::FromString(God ? God->Name : XWText::Str(TEXT("DiploPanel.NoGod"))), TEXT("Faith"), XWText::Num(Faith));
		Out.PriceLine = XWText::Str(TEXT("PolicyPanel.CreedRule"));
		Out.Notice = God ? FString() : XWText::Str(TEXT("PolicyPanel.CreedNoGod"));
		const FName Path = XWCreeds::GetPathwayOf(World, CivHandle);
		for (int32 Layer = 1; Layer <= XWCreeds::LayerCount; ++Layer)
		{
			FXWCreedLayerView L;
			L.Layer = Layer;
			ECreedResult Why = ECreedResult::Ok;
			L.bUnlocked = XWCreeds::IsLayerUnlocked(World, CivHandle, Layer, &Why);
			const FString Need = Layer == 1 ? XWText::Fmt(TEXT("PolicyPanel.LayerNeedFirst"), TEXT("Faith"), XWText::Num(XWCreeds::FirstLayerFaith))
				: XWText::Fmt(TEXT("PolicyPanel.LayerNeedRank"), TEXT("Rank"), FText::FromString(GetSequenceRankName((ESequenceRank)FMath::Min(Layer - 1, (int32)ESequenceRank::QuasiGod))));
			FString State = XWText::Str(TEXT("PolicyPanel.Unlocked"));
			if (!L.bUnlocked)
			{
				State = Why == ECreedResult::NoCovenant ? XWText::Str(TEXT("PolicyPanel.NoCovenant"))
					: Why == ECreedResult::NotEnoughFaith ? XWText::Fmt(TEXT("PolicyPanel.FaithProgress"), TEXT("Faith"), XWText::Num(Faith), TEXT("Need"), XWText::Num(XWCreeds::FirstLayerFaith))
					: Why == ECreedResult::RankNotReached ? XWText::Str(TEXT("PolicyPanel.RankNotReached"))
					: FString(GetCreedResultName(Why));
			}
			const FCreedDef* Chosen = XWCreeds::GetChosen(World, CivHandle, Layer);
			TArray<const FCreedDef*> Defs;
			for (const FCreedDef& D : XWCreeds::GetAll()) { if (D.Pathway == Path && D.Layer == Layer) { Defs.Add(&D); } }
			Defs.Sort([](const FCreedDef& A, const FCreedDef& B) { return A.Direction < B.Direction; });
			L.Title = XWText::Fmt(TEXT("PolicyPanel.LayerTitle"), TEXT("Layer"), XWText::Int(Layer), TEXT("Need"), FText::FromString(Need), TEXT("State"), FText::FromString(State), TEXT("Empty"), FText::FromString(Defs.Num() == 0 ? TEXT(" · ") + XWText::Str(TEXT("PolicyPanel.LayerEmpty")) : FString()));
			for (const FCreedDef* D : Defs)
			{
				FXWPolicyChoice C;
				C.Id = D->Id;
				C.Title = FString::Printf(TEXT("%s · %s"), GetCreedDirectionName(D->Direction), *D->Name);
				C.Lines.Add(D->Description);
				C.Button = XWText::Str(TEXT("PolicyPanel.Choose"));
				if (Chosen == D) { C.bCurrent = true; C.Button = XWText::Str(TEXT("PolicyPanel.Chosen")); }
				else if (Chosen) { C.Why = XWText::Fmt(TEXT("PolicyPanel.LayerChosen"), TEXT("Creed"), FText::FromString(Chosen->Name)); }
				else if (!L.bUnlocked) { C.Why = State; }
				else
				{
					const FCommandResult R = XWCommand::Check(World, MakeCreedCommand(World, CivHandle, D->Id));
					if (R.bOk) { C.bEnabled = true; } else { C.Why = R.Text; }
				}
				L.Choices.Add(MoveTemp(C));
			}
			Out.Creeds.Add(MoveTemp(L));
		}
	}
}

// ---------------------------------------------------------------------------

void SXWPolicyPanel::Construct(const FArguments& InArgs)
{
	DataGetter = InArgs._DataGetter;
	OnClose = InArgs._OnClose;
	OnPage = InArgs._OnPage;
	OnRegime = InArgs._OnRegime;
	OnCreed = InArgs._OnCreed;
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

	static const TCHAR* const Tabs[] = { TEXT("PolicyPanel.TabPolity"), TEXT("PolicyPanel.TabFaith"), TEXT("PolicyPanel.TabCreeds") };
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

	if (D->Page < 2)   // 政体页、宗教体制页
	{
		for (int32 I = 0; I < D->Regimes.Num(); ++I) { Card(D->Regimes[I], [this, I]() { OnRegime.ExecuteIfBound(I); }); }
	}
	else   // 信条页（E-3c）
	{
		for (int32 L = 0; L < D->Creeds.Num(); ++L)
		{
			const FXWCreedLayerView& Layer = D->Creeds[L];
			Body->AddSlot().AutoHeight().Padding(0.0f, 8.0f, 0.0f, 4.0f)
			[
				SNew(STextBlock).Text(FText::FromString(Layer.Title)).Font(FXWStyle::Font(EXWFontSize::Body, true))
				.ColorAndOpacity(Layer.bUnlocked ? XWColors::Gold : XWColors::PaperDim).AutoWrapText(true)
			];
			for (int32 I = 0; I < Layer.Choices.Num(); ++I) { Card(Layer.Choices[I], [this, L, I]() { OnCreed.ExecuteIfBound(L, I); }); }
		}
	}
}

