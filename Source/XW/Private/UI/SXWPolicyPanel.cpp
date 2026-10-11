// Copyright Epic Games, Inc. All Rights Reserved.

#include "UI/SXWPolicyPanel.h"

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

#define LOCTEXT_NAMESPACE "XWPolicyPanel"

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
			else if (Name == TEXT("OracleDeadlineBonus")) { Parts.Add(FString::Printf(TEXT("%+d 回合"), FMath::RoundToInt(V))); }
			else if (Name == TEXT("AbilityCooldownDelta")) { Parts.Add(FString::Printf(TEXT("%+d 回合"), (int32)V)); }
			else { Parts.Add(FString::Printf(TEXT("%+.1f"), V)); }
		}
		return FString::Join(Parts, TEXT("、"));
	}

	bool IsProtagonistInCapital(const FXWWorld& World, FCivilizationHandle Civ)
	{
		const FCity* Capital = World.GetCities().Find(World.GetCities().GetCapitalOf(Civ));
		const FPerson* Lord = Capital && Capital->Governor.IsSet() ? World.GetEntities().FindPerson(Capital->Governor) : nullptr;
		return Lord && Lord->bProtagonist && Capital->Citizens.Contains(Capital->Governor);
	}
}

FXWCommand XWPolicyPanel::MakeSlotCommand(const FXWWorld& World, FCivilizationHandle Civ, FName Decree, int32 SlotIndex)
{
	FXWCommand C;
	C.Verb = ECommandVerb::SlotPolicy;
	C.Issuer = XWDiplomacy::GetKing(World, Civ);
	C.Source = ECommandSource::Player;
	C.Id = Decree;
	C.Slot = SlotIndex;
	return C;
}

FXWCommand XWPolicyPanel::MakeGovernmentCommand(const FXWWorld& World, FCivilizationHandle Civ, FName Government)
{
	FXWCommand C;
	C.Verb = ECommandVerb::SetGovernment;
	C.Issuer = XWDiplomacy::GetKing(World, Civ);
	C.Source = ECommandSource::Player;
	C.Id = Government;
	return C;
}

FXWCommand XWPolicyPanel::MakeCreedCommand(const FXWWorld& World, FCivilizationHandle Civ, FName Creed)
{
	FXWCommand C;
	C.Verb = ECommandVerb::ChooseCreed;
	C.Issuer = XWDiplomacy::GetKing(World, Civ);
	C.Source = ECommandSource::Player;
	C.Id = Creed;
	return C;
}

FString XWPolicyPanel::CreedTopBarText(const FXWWorld& World, FCivilizationHandle Civ)
{
	for (const FCreedDef& D : XWCreeds::GetAll())
	{
		if (XWCreeds::CanChoose(World, Civ, D.Id) == ECreedResult::Ok) { return TEXT("信条：可选"); }
	}
	return TEXT("信条");
}

FString XWPolicyPanel::TopBarText(const FXWWorld& World, FCivilizationHandle CivHandle)
{
	const FCivilization* Civ = World.GetEntities().FindCivilization(CivHandle);
	if (!Civ || Civ->Policies.Government.IsNone()) { return TEXT("政令"); }
	if (Civ->Policies.bFreeSwapWindow) { return TEXT("政令：可免费换"); }
	for (const FPolicySlot& Slot : Civ->Policies.Slots)   // 有空槽、而且有解锁了没插的同类神令
	{
		if (!IsDecreeSlot(Slot.Type) || !Slot.Card.IsNone()) { continue; }
		for (const FDecreeDef& D : XWDecrees::GetAll())
		{
			if (D.Category == Slot.Type && !Civ->Policies.IsCardSlotted(D.Id)
				&& XWProgress::IsUnlocked(EUnlockType::DivineDecree, D.Id, Civ->Progress, World.GetTrees()))
			{
				return TEXT("政令：有空槽");
			}
		}
	}
	return TEXT("政令");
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
	Out.Header = FString::Printf(TEXT("政令 · %s · 国库金币 %.0f"),
		Gov ? *(Gov->DisplayName + (Gov->bTheocracy ? TEXT("（神权）") : TEXT(""))) : TEXT("还没有政体"), Civ->GetTreasury(EYieldType::Gold));
	if (!Gov) { Out.Notice = TEXT("研完律令后，下一次研究结算时自动换上第一个神权政体"); }
	else
	{
		Out.PriceLine = P.bFreeSwapWindow ? FString(TEXT("免费换卡窗口开着：这回合换神令、换政体都免费"))
			: FString::Printf(TEXT("往空槽插神令免费；换掉插着的、换政体每次 %.0f 金币"), SwapCost);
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
		V.Card = D ? D->Name : FString(TEXT("空"));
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
			C.Lines.Add(FString::Printf(TEXT("按主角%s ×%.2f → 实际 %s"), GetDecreeScaleName(D.ScaleBy), Scale, *ActualValues(D, Scale)));
			const int32 Elsewhere = P.Slots.IndexOfByPredicate([&D](const FPolicySlot& X) { return X.Card == D.Id; });
			const bool bUnlocked = XWProgress::IsUnlocked(EUnlockType::DivineDecree, D.Id, Civ->Progress, World.GetTrees());
			if (Elsewhere == SlotIndex) { C.bCurrent = true; C.Button = TEXT("插在这个槽"); }
			else if (Elsewhere != INDEX_NONE) { C.Button = FString::Printf(TEXT("插在槽 %d"), Elsewhere); C.Why = TEXT("已经插在别的槽，同一张不能插两份"); }
			else
			{
				C.Cost = S.Card.IsNone() ? 0.0f : SwapCost;
				C.Button = C.Cost > 0.0f ? FString::Printf(TEXT("插进这个槽（%.0f 金币）"), C.Cost) : FString(TEXT("插进这个槽（免费）"));
				if (!bUnlocked)
				{
					const FString Node = UnlockingNodeName(World, EUnlockType::DivineDecree, D.Id);
					C.Why = Node.IsEmpty() ? FString(TEXT("还没解锁")) : FString::Printf(TEXT("要先研究「%s」"), *Node);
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
		C.Title = FString::Printf(TEXT("%s · %d 级"), *G.DisplayName, G.Tier);
		if (const FGovernmentDef* AI = XWPolicy::FindGovernment(G.Counterpart)) { C.Lines.Add(FString::Printf(TEXT("对应 AI 政体：%s"), *AI->DisplayName)); }
		TArray<FString> SlotParts;
		for (int32 T = 0; T < (int32)EPolicySlotType::Num; ++T) { if (G.SlotCounts[T] > 0) { SlotParts.Add(FString::Printf(TEXT("%s %d"), GetPolicySlotTypeName((EPolicySlotType)T), G.SlotCounts[T])); } }
		C.Lines.Add(TEXT("神令槽：") + FString::Join(SlotParts, TEXT(" · ")));
		C.Lines.Add(G.Legacy);
		C.Lines.Add(FString::Printf(TEXT("继承：%s"), GetSuccessionRuleName(G.Succession)));
		if (G.Id == P.Government)
		{
			C.bCurrent = true;
			C.Button = TEXT("现行");
			C.Lines.Add(IsProtagonistInCapital(World, CivHandle) ? FString::Printf(TEXT("%s加成现在生效（主角在首都）"), *G.CapitalLordTitle)
				: FString::Printf(TEXT("%s加成现在不生效（主角不在首都）"), *G.CapitalLordTitle));
		}
		else
		{
			C.Cost = P.Government.IsNone() ? 0.0f : SwapCost;
			C.Button = C.Cost > 0.0f ? FString::Printf(TEXT("采用（%.0f 金币）"), C.Cost) : FString(TEXT("采用（免费）"));
			if (!XWProgress::IsUnlocked(EUnlockType::Government, G.Counterpart, Civ->Progress, World.GetTrees()))
			{
				const FString Node = UnlockingNodeName(World, EUnlockType::Government, G.Counterpart);
				C.Why = Node.IsEmpty() ? FString(TEXT("还没解锁")) : FString::Printf(TEXT("要先研究「%s」"), *Node);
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
		Out.Header = FString::Printf(TEXT("信条 · %s的信条树 · 国库信仰 %.0f"), God ? *God->Name : TEXT("（没有主神）"), Faith);
		Out.PriceLine = TEXT("每层三选一，选定不能换");
		Out.Notice = God ? FString() : FString(TEXT("文明没有主神，点不了信条"));
		const FName Path = XWCreeds::GetPathwayOf(World, CivHandle);
		for (int32 Layer = 1; Layer <= XWCreeds::LayerCount; ++Layer)
		{
			FXWCreedLayerView L;
			L.Layer = Layer;
			ECreedResult Why = ECreedResult::Ok;
			L.bUnlocked = XWCreeds::IsLayerUnlocked(World, CivHandle, Layer, &Why);
			const FString Need = Layer == 1 ? FString::Printf(TEXT("要契约神谕、国库信仰 ≥ %.0f"), XWCreeds::FirstLayerFaith)
				: FString::Printf(TEXT("要本国有人到过%s"), GetSequenceRankName((ESequenceRank)FMath::Min(Layer - 1, (int32)ESequenceRank::QuasiGod)));
			FString State = TEXT("已解锁");
			if (!L.bUnlocked)
			{
				State = Why == ECreedResult::NoCovenant ? FString(TEXT("还没研究契约神谕"))
					: Why == ECreedResult::NotEnoughFaith ? FString::Printf(TEXT("国库信仰 %.0f / %.0f"), Faith, XWCreeds::FirstLayerFaith)
					: Why == ECreedResult::RankNotReached ? FString(TEXT("本国还没人到过"))
					: FString(GetCreedResultName(Why));
			}
			const FCreedDef* Chosen = XWCreeds::GetChosen(World, CivHandle, Layer);
			TArray<const FCreedDef*> Defs;
			for (const FCreedDef& D : XWCreeds::GetAll()) { if (D.Pathway == Path && D.Layer == Layer) { Defs.Add(&D); } }
			Defs.Sort([](const FCreedDef& A, const FCreedDef& B) { return A.Direction < B.Direction; });
			L.Title = FString::Printf(TEXT("层 %d · %s · %s%s"), Layer, *Need, *State, Defs.Num() == 0 ? TEXT(" · 这一层还没有内容") : TEXT(""));
			for (const FCreedDef* D : Defs)
			{
				FXWPolicyChoice C;
				C.Id = D->Id;
				C.Title = FString::Printf(TEXT("%s · %s"), GetCreedDirectionName(D->Direction), *D->Name);
				C.Lines.Add(D->Description);
				C.Button = TEXT("选这条");
				if (Chosen == D) { C.bCurrent = true; C.Button = TEXT("已选"); }
				else if (Chosen) { C.Why = FString::Printf(TEXT("这一层已选「%s」"), *Chosen->Name); }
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
							SNew(SXWButton).Kind(EXWButtonKind::Secondary).Text(LOCTEXT("Close", "关闭（Esc）")).OnClicked_Lambda([this]() { OnClose.ExecuteIfBound(); })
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

	static const TCHAR* const Tabs[] = { TEXT("神令"), TEXT("政体"), TEXT("信条") };
	for (int32 T = 0; T < UE_ARRAY_COUNT(Tabs); ++T)
	{
		TabRow->AddSlot().AutoWidth().Padding(0.0f, 0.0f, 6.0f, 0.0f)
		[
			SNew(SXWButton).Kind(EXWButtonKind::ListItem).Text(FText::FromString(Tabs[T])).bSelected(D->Page == T)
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
		if (D->Slots.Num() == 0) { if (D->Notice.IsEmpty()) { Line(TEXT("现在的政体没有神令槽"), XWColors::PaperDim); } return; }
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
			Line(FString::Printf(TEXT("能插进「%s」槽的神令："), *D->Slots[D->SelectedSlot].Category), XWColors::Gold, true);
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

#undef LOCTEXT_NAMESPACE
