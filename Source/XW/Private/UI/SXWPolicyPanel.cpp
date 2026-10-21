// Copyright Epic Games, Inc. All Rights Reserved.

#include "UI/SXWPolicyPanel.h"
#include "World/Governor.h"

#include "UI/XWStyle.h"
#include "UI/XWWidgets.h"

#include "Entity/CityRegistry.h"
#include "Entity/CivilizationTypes.h"
#include "Entity/EntityRegistry.h"
#include "Progress/CivilizationProgress.h"
#include "Progress/PolicyContent.h"
#include "Progress/PolicySystem.h"
#include "Progress/ProgressTree.h"
#include "Entity/GodRegistry.h"
#include "Entity/GodTypes.h"
#include "Entity/SequenceTable.h"
#include "World/Commands.h"
#include "World/Creeds.h"
#include "World/Decrees.h"
#include "World/Diplomacy.h"
#include "World/XWWorld.h"
#include "World/YieldTypes.h"

#include "Widgets/Layout/SBorder.h"
#include "Widgets/Layout/SBox.h"
#include "Widgets/Layout/SScrollBox.h"
#include "Widgets/Layout/SWrapBox.h"
#include "Widgets/SBoxPanel.h"
#include "Widgets/SOverlay.h"
#include "Widgets/Text/STextBlock.h"
#include "Core/XWText.h"


FString FXWPolicyPanelData::Signature() const
{
	FString S = FString::FromInt(Page) + Header + PriceLine + Notice + FString::FromInt(SelectedSlot);
	for (const FXWPolicySlotView& V : Slots) { S += V.Category + V.Card; }
	auto Add = [&S](const TArray<FXWPolicyChoice>& List)
	{
		for (const FXWPolicyChoice& C : List) { S += C.Title + FString::Join(C.Lines, TEXT("/")) + C.Button + C.Why + (C.bEnabled ? TEXT("1") : TEXT("0")); }
	};
	Add(Decrees);
	Add(Governments);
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

	/** 神令的实际值：底数 × 缩放；百分比类封顶 −50%，神谕期限四舍五入，冷却向零取整 */
	FString ActualValues(const FDecreeDef& D, float Scale)
	{
		TArray<FString> Parts;
		for (int32 I = 0; I < D.Effects.Num(); ++I)
		{
			const FString Name = D.Effects[I].ToString();
			float V = D.Values[I] * Scale;
			if (Name.EndsWith(TEXT("Percent"))) { Parts.Add(FString::Printf(TEXT("%+.0f%%"), FMath::Max(V, XWDecrees::PercentFloor))); }
			else if (Name == TEXT("OracleDeadlineBonus")) { Parts.Add(XWText::Fmt(TEXT("PolicyPanel.TurnsDelta"), TEXT("Turns"), FText::FromString(FString::Printf(TEXT("%+d"), FMath::RoundToInt(V))))); }
			else if (Name == TEXT("AbilityCooldownDelta")) { Parts.Add(XWText::Fmt(TEXT("PolicyPanel.TurnsDelta"), TEXT("Turns"), FText::FromString(FString::Printf(TEXT("%+d"), (int32)V)))); }
			else { Parts.Add(FString::Printf(TEXT("%+.1f"), V)); }
		}
		return FString::Join(Parts, *XWText::Str(TEXT("Common.ListSep")));
	}

	bool IsProtagonistInCapital(const FXWWorld& World, FCivilizationHandle Civ)
	{
		const FCity* Capital = World.GetCities().Find(World.GetCities().GetCapitalOf(Civ));
		const FPerson* Lord = Capital && XWGovernor::GetGovernor(World, *Capital).IsSet() ? World.GetEntities().FindPerson(XWGovernor::GetGovernor(World, *Capital)) : nullptr;
		return Lord && Lord->bProtagonist && Capital->Citizens.Contains(XWGovernor::GetGovernor(World, *Capital));
	}
}

FXWCommand XWPolicyPanel::MakeSlotCommand(const FXWWorld& World, FCivilizationHandle Civ, FName Decree, int32 SlotIndex)
{
	FXWCommand C;
	C.Verb = ECommandVerb::SlotPolicy;
	C.Issuer = World.GetKingOf(Civ);
	C.Source = ECommandSource::Player;
	C.Id = Decree;
	C.Slot = SlotIndex;
	return C;
}

FXWCommand XWPolicyPanel::MakeGovernmentCommand(const FXWWorld& World, FCivilizationHandle Civ, FName Government)
{
	FXWCommand C;
	C.Verb = ECommandVerb::SetGovernment;
	C.Issuer = World.GetKingOf(Civ);
	C.Source = ECommandSource::Player;
	C.Id = Government;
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
	const FCivilization* Civ = World.GetEntities().FindCivilization(CivHandle);
	if (!Civ || Civ->Policies.Government.IsNone()) { return XWText::Str(TEXT("PolicyPanel.TopPolicy")); }
	if (Civ->Policies.bFreeSwapWindow) { return XWText::Str(TEXT("PolicyPanel.TopPolicyFree")); }
	for (const FPolicySlot& Slot : Civ->Policies.Slots)   // 有空槽、而且有解锁了没插的同类神令
	{
		if (!IsDecreeSlot(Slot.Type) || !Slot.Card.IsNone()) { continue; }
		for (const FDecreeDef& D : XWDecrees::GetAll())
		{
			if (D.Category == Slot.Type && !Civ->Policies.IsCardSlotted(D.Id)
				&& XWProgress::IsUnlocked(EUnlockType::DivineDecree, D.Id, Civ->Progress, World.GetTrees()))
			{
				return XWText::Str(TEXT("PolicyPanel.TopPolicyEmptySlot"));
			}
		}
	}
	return XWText::Str(TEXT("PolicyPanel.TopPolicy"));
}

void XWPolicyPanel::Build(const FXWWorld& World, FCivilizationHandle CivHandle, const FXWPolicySelection& Sel, FXWPolicyPanelData& Out)
{
	Out = FXWPolicyPanelData();
	const FCivilization* Civ = World.GetEntities().FindCivilization(CivHandle);
	if (!Civ) { return; }
	Out.bValid = true;
	Out.Page = Sel.Page;
	const FCivilizationPolicies& P = Civ->Policies;
	const FGovernmentDef* Gov = XWPolicy::FindGovernment(P.Government);
	const float SwapCost = XWPolicy::GetSwapCost(P, Civ->Progress, World.PolicyParams, false);
	Out.Header = XWText::Fmt(TEXT("PolicyPanel.Header"), TEXT("Government"),
		FText::FromString(Gov ? Gov->DisplayName + (Gov->bTheocracy ? XWText::Str(TEXT("PolicyPanel.Theocracy")) : FString()) : XWText::Str(TEXT("PolicyPanel.NoGovernment"))), TEXT("Gold"), XWText::Num(Civ->GetTreasury(EYieldType::Gold)));
	if (!Gov) { Out.Notice = XWText::Str(TEXT("PolicyPanel.FirstGovernmentNotice")); }
	else
	{
		Out.PriceLine = P.bFreeSwapWindow ? XWText::Str(TEXT("PolicyPanel.FreeSwap"))
			: XWText::Fmt(TEXT("PolicyPanel.SwapCost"), TEXT("Gold"), XWText::Num(SwapCost));
	}

	// --- 神令槽 ---
	for (int32 I = 0; I < P.Slots.Num(); ++I)
	{
		const FPolicySlot& S = P.Slots[I];
		if (!IsDecreeSlot(S.Type)) { continue; }
		FXWPolicySlotView V;
		V.Index = I;
		V.Category = GetPolicySlotTypeName(S.Type);
		const FDecreeDef* D = S.Card.IsNone() ? nullptr : XWDecrees::Find(S.Card);
		V.bEmpty = D == nullptr;
		V.Card = D ? D->Name : XWText::Str(TEXT("CityPanel.Empty"));
		Out.Slots.Add(V);
	}
	Out.SelectedSlot = Out.Slots.IndexOfByPredicate([&Sel](const FXWPolicySlotView& V) { return V.Index == Sel.Slot; });
	if (Out.SelectedSlot == INDEX_NONE) { Out.SelectedSlot = Out.Slots.IndexOfByPredicate([](const FXWPolicySlotView& V) { return V.bEmpty; }); }
	if (Out.SelectedSlot == INDEX_NONE && Out.Slots.Num() > 0) { Out.SelectedSlot = 0; }

	// --- 选中的槽能挑的神令：已解锁的在前，锁着的在后 ---
	if (Out.Slots.IsValidIndex(Out.SelectedSlot))
	{
		const int32 SlotIndex = Out.Slots[Out.SelectedSlot].Index;
		const FPolicySlot& S = P.Slots[SlotIndex];
		TArray<FXWPolicyChoice> Locked;
		for (const FDecreeDef& D : XWDecrees::GetAll())
		{
			if (D.Category != S.Type) { continue; }
			FXWPolicyChoice C;
			C.Id = D.Id;
			C.Title = D.Name;
			const float Scale = XWDecrees::GetScale(World, CivHandle, D.ScaleBy);
			C.Lines.Add(D.Text);
			C.Lines.Add(XWText::Fmt(TEXT("PolicyPanel.Scaled"), TEXT("By"), FText::FromString(GetDecreeScaleName(D.ScaleBy)), TEXT("Scale"), XWText::Num(Scale, 2), TEXT("Values"), FText::FromString(ActualValues(D, Scale))));
			const int32 Elsewhere = P.Slots.IndexOfByPredicate([&D](const FPolicySlot& X) { return X.Card == D.Id; });
			const bool bUnlocked = XWProgress::IsUnlocked(EUnlockType::DivineDecree, D.Id, Civ->Progress, World.GetTrees());
			if (Elsewhere == SlotIndex) { C.bCurrent = true; C.Button = XWText::Str(TEXT("PolicyPanel.InThisSlot")); }
			else if (Elsewhere != INDEX_NONE) { C.Button = XWText::Fmt(TEXT("PolicyPanel.InSlot"), TEXT("Slot"), XWText::Int(Elsewhere)); C.Why = XWText::Str(TEXT("PolicyPanel.InOtherSlot")); }
			else
			{
				C.Cost = S.Card.IsNone() ? 0.0f : SwapCost;
				C.Button = C.Cost > 0.0f ? XWText::Fmt(TEXT("PolicyPanel.InsertCost"), TEXT("Gold"), XWText::Num(C.Cost)) : XWText::Str(TEXT("PolicyPanel.InsertFree"));
				if (!bUnlocked)
				{
					const FString Node = UnlockingNodeName(World, EUnlockType::DivineDecree, D.Id);
					C.Why = Node.IsEmpty() ? XWText::Str(TEXT("PolicyPanel.Locked")) : XWText::Fmt(TEXT("PolicyPanel.NeedResearch"), TEXT("Node"), FText::FromString(Node));
				}
				else
				{
					const FCommandResult R = XWCommand::Check(World, MakeSlotCommand(World, CivHandle, D.Id, SlotIndex));
					if (R.bOk) { C.bEnabled = true; } else { C.Why = R.Text; }
				}
			}
			(bUnlocked ? Out.Decrees : Locked).Add(MoveTemp(C));
		}
		Out.Decrees.Append(MoveTemp(Locked));
	}

	// --- 神权政体 ---
	for (const FGovernmentDef& G : XWPolicy::GetGovernments())
	{
		if (!G.bTheocracy) { continue; }
		FXWPolicyChoice C;
		C.Id = G.Id;
		C.Title = XWText::Fmt(TEXT("PolicyPanel.GovernmentTitle"), TEXT("Name"), FText::FromString(G.DisplayName), TEXT("Tier"), XWText::Int(G.Tier));
		if (const FGovernmentDef* AI = XWPolicy::FindGovernment(G.Counterpart)) { C.Lines.Add(XWText::Fmt(TEXT("PolicyPanel.Counterpart"), TEXT("Name"), FText::FromString(AI->DisplayName))); }
		TArray<FString> SlotParts;
		for (int32 T = 0; T < (int32)EPolicySlotType::Num; ++T) { if (G.SlotCounts[T] > 0) { SlotParts.Add(FString::Printf(TEXT("%s %d"), GetPolicySlotTypeName((EPolicySlotType)T), G.SlotCounts[T])); } }
		C.Lines.Add(XWText::Fmt(TEXT("PolicyPanel.DecreeSlots"), TEXT("Slots"), FText::FromString(FString::Join(SlotParts, TEXT(" · ")))));
		C.Lines.Add(G.Legacy);
		C.Lines.Add(XWText::Fmt(TEXT("PolicyPanel.Succession"), TEXT("Rule"), FText::FromString(GetSuccessionRuleName(G.Succession))));
		if (G.Id == P.Government)
		{
			C.bCurrent = true;
			C.Button = XWText::Str(TEXT("PolicyPanel.Current"));
			C.Lines.Add(IsProtagonistInCapital(World, CivHandle) ? XWText::Fmt(TEXT("PolicyPanel.LordActive"), TEXT("Title"), FText::FromString(G.CapitalLordTitle))
				: XWText::Fmt(TEXT("PolicyPanel.LordInactive"), TEXT("Title"), FText::FromString(G.CapitalLordTitle)));
		}
		else
		{
			C.Cost = P.Government.IsNone() ? 0.0f : SwapCost;
			C.Button = C.Cost > 0.0f ? XWText::Fmt(TEXT("PolicyPanel.AdoptCost"), TEXT("Gold"), XWText::Num(C.Cost)) : XWText::Str(TEXT("PolicyPanel.AdoptFree"));
			if (!XWProgress::IsUnlocked(EUnlockType::Government, G.Counterpart, Civ->Progress, World.GetTrees()))
			{
				const FString Node = UnlockingNodeName(World, EUnlockType::Government, G.Counterpart);
				C.Why = Node.IsEmpty() ? XWText::Str(TEXT("PolicyPanel.Locked")) : XWText::Fmt(TEXT("PolicyPanel.NeedResearch"), TEXT("Node"), FText::FromString(Node));
			}
			else
			{
				const FCommandResult R = XWCommand::Check(World, MakeGovernmentCommand(World, CivHandle, G.Id));
				if (R.bOk) { C.bEnabled = true; } else { C.Why = R.Text; }
			}
		}
		Out.Governments.Add(MoveTemp(C));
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
	OnSlot = InArgs._OnSlot;
	OnDecree = InArgs._OnDecree;
	OnGovernment = InArgs._OnGovernment;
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

	static const TCHAR* const Tabs[] = { TEXT("PolicyPanel.TabDecrees"), TEXT("PolicyPanel.TabGovernment"), TEXT("PolicyPanel.TabCreeds") };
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

	if (D->Page == 0)   // 神令页
	{
		if (D->Slots.Num() == 0) { if (D->Notice.IsEmpty()) { Line(XWText::Str(TEXT("PolicyPanel.NoDecreeSlots")), XWColors::PaperDim); } return; }
		TSharedRef<SWrapBox> SlotRow = SNew(SWrapBox).UseAllottedSize(true).InnerSlotPadding(FVector2D(6.0f, 6.0f));
		for (int32 I = 0; I < D->Slots.Num(); ++I)
		{
			const FXWPolicySlotView& V = D->Slots[I];
			SlotRow->AddSlot()
			[
				SNew(SXWButton).Kind(EXWButtonKind::ListItem).Text(FText::FromString(FString::Printf(TEXT("%s · %s"), *V.Category, *V.Card))).bSelected(I == D->SelectedSlot)
				.OnClicked_Lambda([this, I]() { OnSlot.ExecuteIfBound(I); })
			];
		}
		Body->AddSlot().AutoHeight().Padding(0.0f, 6.0f) [ SlotRow ];
		if (D->Slots.IsValidIndex(D->SelectedSlot))
		{
			Line(XWText::Fmt(TEXT("PolicyPanel.SlotOptions"), TEXT("Category"), FText::FromString(D->Slots[D->SelectedSlot].Category)), XWColors::Gold, true);
		}
		for (int32 I = 0; I < D->Decrees.Num(); ++I) { Card(D->Decrees[I], [this, I]() { OnDecree.ExecuteIfBound(I); }); }
	}
	else if (D->Page == 1)   // 政体页
	{
		for (int32 I = 0; I < D->Governments.Num(); ++I) { Card(D->Governments[I], [this, I]() { OnGovernment.ExecuteIfBound(I); }); }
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

