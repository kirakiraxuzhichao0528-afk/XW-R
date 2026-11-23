// Copyright Epic Games, Inc. All Rights Reserved.

#include "UI/C3/SXWDiplomacyPage.h"

#include "UI/C3/SXWBattleView.h"
#include "UI/C3/SXWChroniclePanel.h"
#include "UI/C3/SXWLayerHost.h"
#include "UI/C3/XWC3Court.h"
#include "UI/C3/XWC3Widgets.h"
#include "UI/C3/XWTheme.h"

#include "Core/XWText.h"
#include "Fonts/FontMeasure.h"
#include "Framework/Application/SlateApplication.h"
#include "Rendering/SlateRenderer.h"
#include "Rendering/DrawElements.h"
#include "Styling/CoreStyle.h"
#include "Widgets/Images/SImage.h"
#include "Widgets/Input/SButton.h"
#include "Widgets/Layout/SBox.h"
#include "Widgets/Layout/SScrollBox.h"
#include "Widgets/SBoxPanel.h"
#include "Widgets/SLeafWidget.h"
#include "Widgets/SOverlay.h"
#include "World/AIDecisions.h"
#include "World/AIRules.h"
#include "World/Captives.h"
#include "World/Chronicle.h"
#include "World/CourtDay.h"
#include "World/Diplomacy.h"
#include "World/Family.h"
#include "World/GodKingdom.h"
#include "World/Network.h"
#include "World/Pacts.h"
#include "World/Relations.h"
#include "World/XWWorld.h"
#include "World/Governor.h"
#include "World/Sequence.h"
#include "Vision/CivilizationKnowledge.h"
#include "Entity/GodTypes.h"

namespace XWC3DiploImpl
{
	using namespace XWTheme;
	using namespace XWC3;
	using XWC3Diplomacy::ETab;

	struct FWarKey
	{
		FCivilizationHandle A;   // 本国在打的：A = 本国
		FCivilizationHandle B;
		bool bOurs = false;
		bool bTruce = false;      // 停战中（只在本国那组）
		int32 TruceUntil = INDEX_NONE;
	};

	struct FState
	{
		ETab Tab = ETab::Nations;
		FCivilizationHandle Civ;
		FWarKey War;
	};
	FState& S() { static FState V; return V; }
	void Refresh();

	// ---------- 读世界的小函数 ----------

	const FXWWorld* W() { return XWC3Court::World(); }
	FCivilizationHandle Me() { return XWC3Court::YogCiv(); }
	int32 Now() { return W() ? W()->GetCurrentTurn() : 0; }

	FText Year(int32 Turn) { return Fmt(TEXT("UI.Diplo.Year"), TEXT("N"), XWText::Int(W() ? XWCourtDay::GetCalendarOfTurn(*W(), Turn).Year : Turn)); }

	FText CivName(FCivilizationHandle H)
	{
		const FCivilization* C = W() ? W()->GetEntities().FindCivilization(H) : nullptr;
		return C ? FText::FromString(C->Name) : XWText::Get(TEXT("UI.Diplo.Unknown"));
	}
	FText GodName(FGodHandle H)
	{
		const FGod* G = W() && H.IsSet() ? W()->GetGods().Find(H) : nullptr;
		return G ? FText::FromString(G->Name) : XWText::Get(TEXT("UI.Diplo.Unknown"));
	}
	FText PersonName(FPersonHandle H) { return W() && H.IsSet() ? FText::FromString(XWFamily::GetDisplayName(*W(), H)) : XWText::Get(TEXT("UI.Diplo.Unknown")); }
	FText CityName(FCityHandle H)
	{
		const FCity* C = W() && H.IsSet() ? W()->GetCities().Find(H) : nullptr;
		return C ? FText::FromString(C->Name) : XWText::Get(TEXT("UI.Diplo.Unknown"));
	}
	bool IsAlive(FCivilizationHandle H)
	{
		if (!W() || !W()->GetEntities().FindCivilization(H)) { return false; }
		TArray<FCityHandle> Cities;
		W()->GetCities().GetCitiesOf(H, Cities);
		return Cities.Num() > 0;
	}

	EIntelLayer Intel(FCivilizationHandle H) { return W() ? XWDiplomacy::GetIntelLevel(*W(), Me(), H) : EIntelLayer::Geography; }
	bool Knows2(FCivilizationHandle H) { return static_cast<int32>(Intel(H)) >= static_cast<int32>(EIntelLayer::Surface); }   // L2 起才知道王、实力、关系

	/** 情报五层的词 */
	FText IntelWord(EIntelLayer L)
	{
		static const TCHAR* Keys[] = { TEXT("UI.Diplo.Intel1"), TEXT("UI.Diplo.Intel2"), TEXT("UI.Diplo.Intel3"), TEXT("UI.Diplo.Intel4"), TEXT("UI.Diplo.Intel5") };
		return XWText::Get(Keys[FMath::Clamp(static_cast<int32>(L), 0, 4)]);
	}
	/** 实力五档（它 ÷ 本国，1.5 · 1.1 · 0.9 · 0.67） */
	float PowerRatio(FCivilizationHandle H)
	{
		const float Mine = W() ? XWPacts::GetPower(*W(), Me()) : 0.f;
		const float Theirs = W() ? XWPacts::GetPower(*W(), H) : 0.f;
		return Mine > 0.f ? Theirs / Mine : 1.f;
	}
	FText PowerWord(float R)
	{
		return XWText::Get(R >= 1.5f ? TEXT("UI.Diplo.Power5") : R >= 1.1f ? TEXT("UI.Diplo.Power4") : R >= 0.9f ? TEXT("UI.Diplo.Power3") : R >= 0.67f ? TEXT("UI.Diplo.Power2") : TEXT("UI.Diplo.Power1"));
	}
	/** 它对本国的态度（「戒备」写成「警惕」，和三档关系的戒备分开） */
	FText ApproachWord(EAIApproach A)
	{
		switch (A)
		{
		case EAIApproach::Friendly: return XWText::Get(TEXT("UI.Diplo.ApproachFriendly"));
		case EAIApproach::Guarded:  return XWText::Get(TEXT("UI.Diplo.ApproachGuarded"));
		case EAIApproach::Hostile:  return XWText::Get(TEXT("UI.Diplo.ApproachHostile"));
		case EAIApproach::Afraid:   return XWText::Get(TEXT("UI.Diplo.ApproachAfraid"));
		default:                    return XWText::Get(TEXT("UI.Diplo.ApproachNeutral"));
		}
	}
	FLinearColor ApproachColor(EAIApproach A) { return A == EAIApproach::Friendly ? Good : A == EAIApproach::Hostile ? Bad : A == EAIApproach::Guarded ? Gold : XWTheme::Text; }

	bool AtWar(FCivilizationHandle A, FCivilizationHandle B) { return W() && XWRelations::IsAtWar(W()->GetEntities(), A, B); }
	const FDiplomaticTie* Tie(FCivilizationHandle A, FCivilizationHandle B) { return W() ? XWRelations::FindTie(W()->GetEntities(), A, B) : nullptr; }
	bool InTruce(FCivilizationHandle A, FCivilizationHandle B) { const FDiplomaticTie* T = Tie(A, B); return T && T->TruceUntil != INDEX_NONE && T->TruceUntil > Now(); }
	bool Allies(FCivilizationHandle A, FCivilizationHandle B) { return W() && XWPacts::AreAllies(*W(), A, B); }

	/** 它对本国的待答来书（交易、索要、结盟、和亲）：一条一个键与回合 */
	struct FPending { FText What; int32 Turn = 0; };
	void Pending(FCivilizationHandle H, TArray<FPending>& Out)
	{
		const FXWWorld* Wd = W();
		if (!Wd) { return; }
		TArray<TPair<FCivilizationHandle, FDealOffer>> Offers;
		XWDiplomacy::GetDealOffers(*Wd, Me(), false, Offers);
		for (const TPair<FCivilizationHandle, FDealOffer>& O : Offers)
		{
			if (O.Key != H) { continue; }
			Out.Add({ XWText::Get(O.Value.bDemand ? TEXT("UI.Diplo.LetterDemand") : TEXT("UI.Diplo.LetterTrade")), O.Value.Turn });
		}
		if (const FRelationTie* T = XWNetwork::FindTie(*Wd, FNetNode::Of(H), FNetNode::Of(Me())))
		{
			if (T->GetCount(TEXT("PactAllianceOffer")) > Now()) { Out.Add({ XWText::Get(TEXT("UI.Diplo.LetterAlliance")), T->LastTurn }); }
			if (T->GetCount(TEXT("PactMarriageOffer")) > Now()) { Out.Add({ XWText::Get(TEXT("UI.Diplo.LetterMarriage")), T->LastTurn }); }
		}
	}

	// ---------- 小部件 ----------

	/** 签：小框 + 字 */
	TSharedRef<SWidget> Tag(const FText& Txt, const FLinearColor& Col, bool bFill = false)
	{
		return SNew(SBorder).BorderImage(FCoreStyle::Get().GetBrush("WhiteBrush")).BorderBackgroundColor(FSlateColor(bFill ? RedDark : Ink2)).Padding(FMargin(7.f, 1.f))
			[Label(Txt, Sans(ESize::ExtraSmall, true), Col)];
	}
	/** 名词虚线（U8）：一句解释取百科的一句话 */
	TSharedRef<SWidget> Term(const TCHAR* Name)
	{
		const FString K = FString(TEXT("UI.Diplo.Term.")) + Name;
		const FText T = XWText::Get(*K);
		const FText Tip = XWText::Get(*(K + TEXT(".Tip")));
		return SNew(STerm).Text(T).Tip([T, Tip](int32) { FTipContent C; C.Title = T; C.Rows.Add(Label(Tip, Sans(ESize::M), XWTheme::Text, true, 270.f)); return C; });
	}
	/** 一行能点的（列表的一行）：选中的红底、左边一道朱 */
	TSharedRef<SWidget> Clickable(const TSharedRef<SWidget>& Content, bool bSelected, FSimpleDelegate OnClick, TFunction<TSharedRef<SWidget>()> Menu = nullptr)
	{
		return SNew(SButton).ButtonStyle(&FCoreStyle::Get().GetWidgetStyle<FButtonStyle>("NoBorder")).ContentPadding(0.f)
			.OnClicked_Lambda([OnClick]() { OnClick.ExecuteIfBound(); return FReply::Handled(); })
			[
				SNew(SOverlay)
				+ SOverlay::Slot()[SNew(SImage).Image(FCoreStyle::Get().GetBrush("WhiteBrush")).ColorAndOpacity(FSlateColor(bSelected ? RedTab : FLinearColor(0.f, 0.f, 0.f, 0.f)))]
				+ SOverlay::Slot().HAlign(HAlign_Left)[SNew(SBox).WidthOverride(bSelected ? 3.f : 0.f)[SNew(SImage).Image(FCoreStyle::Get().GetBrush("WhiteBrush")).ColorAndOpacity(FSlateColor(XWTheme::Red))]]
				+ SOverlay::Slot().Padding(FMargin(12.f, 8.f))[Content]
			];
	}
	/** 一行「名字 · 值」（块里的细节） */
	TSharedRef<SWidget> Line(const FText& Name, const TSharedRef<SWidget>& Value)
	{
		return SNew(SHorizontalBox)
			+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Top).Padding(0.f, 3.f, 12.f, 3.f)[SNew(SBox).WidthOverride(120.f)[Label(Name, Sans(ESize::S), Dim)]]
			+ SHorizontalBox::Slot().FillWidth(1.f).VAlign(VAlign_Top).Padding(0.f, 3.f)[Value];
	}
	TSharedRef<SWidget> TextV(const FText& T, const FLinearColor& Col = XWTheme::Text) { return Label(T, Sans(ESize::M), Col, true, 640.f); }
	TSharedRef<SWidget> Summary(const TArray<FText>& Parts)
	{
		TSharedRef<SHorizontalBox> Row = SNew(SHorizontalBox);
		for (const FText& P : Parts) { Row->AddSlot().AutoWidth().Padding(0.f, 0.f, 16.f, 0.f)[Label(P, Sans(ESize::S), Dim)]; }
		return Row;
	}

	/** 小关系图（D3）：本国在中间，认识的国围一圈；交战红粗、戒备或待答金、盟友绿、其余暗；未接触一条灰线到「？」；别国之间在打的淡红；左键一国 = 选中 */
	class SRelGraph : public SLeafWidget
	{
	public:
		SLATE_BEGIN_ARGS(SRelGraph) {}
		SLATE_END_ARGS()
		struct FNode { FCivilizationHandle Civ; FVector2f Pos; FText Name; };
		TArray<FNode> Nodes;
		bool bFog = false;
		void Construct(const FArguments&) {}
		virtual FVector2D ComputeDesiredSize(float) const override { return FVector2D(380.0, 250.0); }
		FVector2f Center(const FGeometry& G) const { return FVector2f(G.GetLocalSize().X * 0.5f, G.GetLocalSize().Y * 0.5f); }
		void Layout(const TArray<FCivilizationHandle>& Known)
		{
			Nodes.Reset();
			const int32 N = Known.Num() + (bFog ? 1 : 0);
			for (int32 i = 0; i < Known.Num(); ++i)
			{
				const float A = -PI / 2.f + 2.f * PI * static_cast<float>(i) / FMath::Max(1, N);
				Nodes.Add({ Known[i], FVector2f(FMath::Cos(A) * 150.f, FMath::Sin(A) * 86.f), CivName(Known[i]) });
			}
		}
		FVector2f FogPos() const
		{
			const int32 N = Nodes.Num() + 1;
			const float A = -PI / 2.f + 2.f * PI * static_cast<float>(N - 1) / FMath::Max(1, N);
			return FVector2f(FMath::Cos(A) * 150.f, FMath::Sin(A) * 86.f);
		}
		virtual int32 OnPaint(const FPaintArgs& Args, const FGeometry& Geo, const FSlateRect& Cull, FSlateWindowElementList& Out, int32 Layer, const FWidgetStyle& Style, bool bParentEnabled) const override
		{
			const FVector2f C = Center(Geo);
			const FVector2f Sz = FVector2f(Geo.GetLocalSize());
			PaintRect(Out, Layer, Geo, FVector2f(0.f, 0.f), Sz, Ink2);
			PaintFrame(Out, Layer, Geo, FVector2f(0.f, 0.f), Sz, Line2, 1.5f, FLinearColor::Transparent, 0.f);
			// 样张 23 .mini：一圈大椭圆虚线环（各国排在环上），本国在正中
			{
				const int32 Seg = 72;
				for (int32 i = 0; i < Seg; i += 2)
				{
					const float A0 = 2.f * PI * static_cast<float>(i) / Seg, A1 = 2.f * PI * static_cast<float>(i + 1) / Seg;
					TArray<FVector2f> Arc = { C + FVector2f(FMath::Cos(A0) * 150.f, FMath::Sin(A0) * 86.f), C + FVector2f(FMath::Cos(A1) * 150.f, FMath::Sin(A1) * 86.f) };
					FSlateDrawElement::MakeLines(Out, Layer, Geo.ToPaintGeometry(), Arc, ESlateDrawEffect::None, FLinearColor(Gold.R, Gold.G, Gold.B, 0.28f), true, 1.f);
				}
			}
			auto LineTo = [&](const FVector2f& A, const FVector2f& B, const FLinearColor& Col, float Thick)
			{
				TArray<FVector2f> Pts = { A, B };
				FSlateDrawElement::MakeLines(Out, Layer + 1, Geo.ToPaintGeometry(), Pts, ESlateDrawEffect::None, Col, true, Thick);
			};
			const FXWWorld* Wd = W();
			// 别国之间在打的（两方都认识）
			if (Wd)
			{
				for (const FWarRecord& R : Wd->Pacts.Wars)
				{
					const FNode* A = Nodes.FindByPredicate([&R](const FNode& X) { return X.Civ == R.By; });
					const FNode* B = Nodes.FindByPredicate([&R](const FNode& X) { return X.Civ == R.Target; });
					if (A && B) { LineTo(C + A->Pos, C + B->Pos, FLinearColor(XWTheme::Red.R, XWTheme::Red.G, XWTheme::Red.B, 0.35f), 1.5f); }
				}
			}
			for (const FNode& N : Nodes)
			{
				TArray<FPending> P; Pending(N.Civ, P);
				const bool bWar = AtWar(Me(), N.Civ);
				const bool bAlly = Allies(Me(), N.Civ);
				const EDiplomaticState St = Wd ? XWRelations::GetState(*Wd, Me(), N.Civ) : EDiplomaticState::Peace;
				const FLinearColor Col = bWar ? XWTheme::Red : bAlly ? Good : (St == EDiplomaticState::Guarded || P.Num() > 0) ? Gold : Line3;
				LineTo(C, C + N.Pos, Col, bWar ? 3.f : 1.5f);
			}
			if (bFog) { LineTo(C, C + FogPos(), Line2, 1.f); }
			// 各国圆徽：圆托（选中的红托、本国紫托）+ 国名头一个字；名字写在圆徽下面、居中
			const FSlateFontInfo F = Sans(ESize::ExtraSmall, true);
			const FSlateFontInfo FI = Kai(ESize::B, true);
			const TSharedRef<FSlateFontMeasure> Measure = FSlateApplication::Get().GetRenderer()->GetFontMeasureService();
			auto Crest = [&](const FVector2f& P, float R, const TCHAR* Ring, const FLinearColor& Edge, const FText& Name, const FText& Initial)
			{
				FSlateDrawElement::MakeBox(Out, Layer + 2, Geo.ToPaintGeometry(FVector2f(R * 2.f, R * 2.f), FSlateLayoutTransform(P - FVector2f(R, R))), Image(Ring), ESlateDrawEffect::None, Edge);
				const FVector2f IS = FVector2f(Measure->Measure(Initial, FI));
				FSlateDrawElement::MakeText(Out, Layer + 3, Geo.ToPaintGeometry(IS, FSlateLayoutTransform(P - IS * 0.5f)), Initial, FI, ESlateDrawEffect::None, Cream);
				const FVector2f NS = FVector2f(Measure->Measure(Name, F));
				FSlateDrawElement::MakeText(Out, Layer + 3, Geo.ToPaintGeometry(NS, FSlateLayoutTransform(P + FVector2f(-NS.X * 0.5f, R + 2.f))), Name, F, ESlateDrawEffect::None, Cream);
			};
			auto First = [](const FText& Tx) { const FString Str = Tx.ToString(); return FText::FromString(Str.Left(1)); };
			const FText MeName = CivName(Me());
			Crest(C, 21.f, TEXT("seal/medgod"), FLinearColor::White, MeName, First(MeName));
			for (const FNode& N : Nodes)
			{
				const bool bSel = N.Civ == S().Civ;
				Crest(C + N.Pos, 16.f, bSel ? TEXT("seal/medal") : TEXT("seal/medring"), FLinearColor::White, N.Name, First(N.Name));
			}
			if (bFog) { Crest(C + FogPos(), 14.f, TEXT("seal/medring"), FLinearColor(0.45f, 0.42f, 0.45f, 1.f), FText::GetEmpty(), FText::FromString(TEXT("?"))); }
			return Layer + 4;
		}
		virtual FReply OnMouseButtonDown(const FGeometry& Geo, const FPointerEvent& E) override
		{
			const FVector2f L = FVector2f(Geo.AbsoluteToLocal(E.GetScreenSpacePosition()));
			const FVector2f C = Center(Geo);
			for (const FNode& N : Nodes)
			{
				if (FVector2f::Distance(L, C + N.Pos) > 18.f) { continue; }
				if (E.GetEffectingButton() == EKeys::RightMouseButton)
				{
					if (TSharedPtr<SXWLayerHost> H = SXWLayerHost::Get(false)) { H->ShowMenu(XWC3Diplomacy::CivMenu(N.Civ), E.GetScreenSpacePosition()); }
				}
				else { S().Civ = N.Civ; Refresh(); }
				return FReply::Handled();
			}
			return FReply::Unhandled();
		}
		virtual FCursorReply OnCursorQuery(const FGeometry&, const FPointerEvent&) const override { return FCursorReply::Cursor(EMouseCursor::Hand); }
	};

	/** 小关系图下面的线色图例（样张 23 .lgd） */
	TSharedRef<SWidget> GraphLegend()
	{
		const FSlateBrush* WhiteB = FCoreStyle::Get().GetBrush("WhiteBrush");
		TSharedRef<SHorizontalBox> H = SNew(SHorizontalBox);
		struct FL { FLinearColor Col; float Thick; const TCHAR* Key; };
		const FL Items[] = { { XWTheme::Red, 3.f, TEXT("UI.Diplo.LegendWar") }, { Gold, 1.5f, TEXT("UI.Diplo.LegendWary") }, { Good, 1.5f, TEXT("UI.Diplo.LegendAlly") }, { Line3, 1.5f, TEXT("UI.Diplo.LegendOther") } };
		for (const FL& I : Items)
		{
			H->AddSlot().AutoWidth().VAlign(VAlign_Center).Padding(0.f, 0.f, 6.f, 0.f)[SNew(SBox).WidthOverride(18.f).HeightOverride(I.Thick)[SNew(SImage).Image(WhiteB).ColorAndOpacity(FSlateColor(I.Col))]];
			H->AddSlot().AutoWidth().VAlign(VAlign_Center).Padding(0.f, 0.f, 14.f, 0.f)[Label(XWText::Get(I.Key), Sans(ESize::ExtraSmall), Dim)];
		}
		return H;
	}

	// ---------- 诸国页 ----------

	/** 认识的国，排序：交战 > 有待答来书 > 戒备 > 其余（U7）；同档按认识先后（登记序） */
	void KnownSorted(TArray<FCivilizationHandle>& Out)
	{
		Out.Reset();
		if (!W()) { return; }
		XWDiplomacy::GetKnownCivilizations(*W(), Me(), Out);
		Out.RemoveAll([](FCivilizationHandle H) { return H == Me() || !IsAlive(H); });
		auto Rank = [](FCivilizationHandle H)
		{
			if (AtWar(Me(), H)) { return 0; }
			TArray<FPending> P; Pending(H, P);
			if (P.Num() > 0) { return 1; }
			if (W() && XWRelations::GetState(*W(), Me(), H) == EDiplomaticState::Guarded) { return 2; }
			return 3;
		};
		Out.StableSort([&Rank](FCivilizationHandle A, FCivilizationHandle B) { return Rank(A) < Rank(B); });
	}
	bool HasUnknown()
	{
		if (!W()) { return false; }
		TArray<FCivilizationHandle> All;
		W()->GetEntities().GetAllCivilizations(All);
		for (FCivilizationHandle H : All) { if (H != Me() && IsAlive(H) && !XWDiplomacy::Knows(*W(), Me(), H)) { return true; } }
		return false;
	}

	/** 关系签（交战中 · 停战中 · 盟友 · 附庸 / 宗主，有才出；三档关系的戒备不单独签） */
	TSharedPtr<SWidget> RelationTag(FCivilizationHandle H)
	{
		const FXWWorld* Wd = W();
		if (!Wd) { return nullptr; }
		if (AtWar(Me(), H))
		{
			const FCivilizationHandle Civ = H;
			TSharedRef<SWidget> T = Tag(XWText::Get(TEXT("UI.Diplo.TagWar")), Cream, true);
			TSharedRef<SWidget> Btn = SNew(SButton).ButtonStyle(&FCoreStyle::Get().GetWidgetStyle<FButtonStyle>("NoBorder")).ContentPadding(0.f)
				.OnClicked_Lambda([Civ]() { S().Tab = ETab::Wars; S().War = { Me(), Civ, true }; Refresh(); return FReply::Handled(); })[T];
			return WithTip(Btn, [Civ](int32)
			{
				FTipContent C;
				const FXWWorld* Wd2 = W();
				const FWarRecord* R = Wd2 ? XWPacts::FindWar(*Wd2, Me(), Civ) : nullptr;
				if (!R && Wd2) { R = XWPacts::FindWar(*Wd2, Civ, Me()); }
				C.Title = Fmt(TEXT("UI.Diplo.WarWith"), TEXT("Civ"), CivName(Civ));
				if (R)
				{
					C.Rows.Add(Label(Fmt(TEXT("UI.Diplo.WarSince"), TEXT("Year"), Year(R->StartTurn), TEXT("Who"), XWText::Get(R->By == Me() ? TEXT("UI.Diplo.ByUs") : TEXT("UI.Diplo.ByThem"))), Sans(ESize::M), XWTheme::Text));
				}
				const int32 Since = R ? R->StartTurn : (Tie(Me(), Civ) ? Tie(Me(), Civ)->SinceTurn : Now());
				C.Rows.Add(Label(Fmt(TEXT("UI.Diplo.PeaceFrom"), TEXT("Year"), Year(Since + (Wd2 ? Wd2->DiplomacyParams.PeaceMinTurns : 1))), Sans(ESize::M), XWTheme::Text));
				C.Rows.Add(Label(XWText::Get(TEXT("UI.Diplo.GoWars")), Sans(ESize::S), Dim));
				return C;
			});
		}
		if (InTruce(Me(), H)) { return Tag(XWText::Get(TEXT("UI.Diplo.TagTruce")), Gold); }
		if (Allies(Me(), H)) { return Tag(XWText::Get(TEXT("UI.Diplo.TagAlly")), Good); }
		if (XWPacts::GetSuzerain(*Wd, H) == Me()) { return Tag(XWText::Get(TEXT("UI.Diplo.TagVassal")), Good); }
		if (XWPacts::GetSuzerain(*Wd, Me()) == H) { return Tag(XWText::Get(TEXT("UI.Diplo.TagSuzerain")), Gold); }
		return nullptr;
	}

	TSharedRef<SWidget> CivRow(FCivilizationHandle H)
	{
		const FXWWorld* Wd = W();
		const FCivilization* C = Wd ? Wd->GetEntities().FindCivilization(H) : nullptr;
		const EIntelLayer L = Intel(H);
		const bool bL2 = Knows2(H);
		TArray<FPending> P; Pending(H, P);
		TSharedRef<SHorizontalBox> Tags = SNew(SHorizontalBox);
		if (TSharedPtr<SWidget> R = RelationTag(H)) { Tags->AddSlot().AutoWidth().Padding(4.f, 0.f, 0.f, 0.f)[R.ToSharedRef()]; }
		if (P.Num() > 0) { Tags->AddSlot().AutoWidth().Padding(4.f, 0.f, 0.f, 0.f)[Tag(Fmt(TEXT("UI.Diplo.TagPending"), TEXT("N"), XWText::Int(P.Num())), Gold)]; }
		if (bL2 && Wd) { const EAIApproach A = XWAIDecisions::GetApproach(*Wd, H, Me()); Tags->AddSlot().AutoWidth().Padding(4.f, 0.f, 0.f, 0.f)[Tag(ApproachWord(A), ApproachColor(A))]; }
		const float Ratio = PowerRatio(H);
		TSharedRef<SWidget> PowerW = bL2 ? WithTip(Label(Fmt(TEXT("UI.Diplo.PowerLine"), TEXT("Word"), PowerWord(Ratio)), Sans(ESize::S), Dim), [Ratio](int32)
			{ FTipContent T; T.Title = XWText::Get(TEXT("UI.Diplo.PowerTitle")); T.Rows.Add(Label(Fmt(TEXT("UI.Diplo.PowerRatio"), TEXT("X"), FText::AsNumber(FMath::RoundToFloat(Ratio * 10.f) / 10.f)), Sans(ESize::M), XWTheme::Text)); return T; })
			: Label(Fmt(TEXT("UI.Diplo.PowerLine"), TEXT("Word"), XWText::Get(TEXT("UI.Diplo.Unknown"))), Sans(ESize::S), Dim);
		TSharedRef<SWidget> Content = SNew(SVerticalBox)
			+ SVerticalBox::Slot().AutoHeight()
			[
				SNew(SHorizontalBox)
				+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)[Label(CivName(H), Kai(ESize::L, true), Cream)]
				+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(8.f, 0.f, 0.f, 0.f)[Tag(Fmt(TEXT("UI.Diplo.IntelTag"), TEXT("Word"), IntelWord(L)), Dim)]
				+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(4.f, 0.f, 0.f, 0.f)[SNew(SBox).Visibility(C && C->bInGoldDebt && bL2 ? EVisibility::Visible : EVisibility::Collapsed)[Tag(XWText::Get(TEXT("UI.Diplo.TagDebt")), Bad)]]
				+ SHorizontalBox::Slot().FillWidth(1.f)
				+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)[Tags]
			]
			+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 3.f, 0.f, 0.f)
			[
				SNew(SHorizontalBox)
				+ SHorizontalBox::Slot().AutoWidth().Padding(0.f, 0.f, 16.f, 0.f)[Label(Fmt(TEXT("UI.Diplo.GodLine"), TEXT("God"), C ? GodName(C->PrimaryGod) : XWText::Get(TEXT("UI.Diplo.Unknown"))), Sans(ESize::S), Dim)]
				+ SHorizontalBox::Slot().AutoWidth()[PowerW]
			];
		const FCivilizationHandle Civ = H;
		return Clickable(Content, S().Civ == H, FSimpleDelegate::CreateLambda([Civ]() { S().Civ = Civ; Refresh(); }));
	}

	/** D8 关系（恩、怨、来源一律「对方对本国」；信仰摩擦三格写本国这一边） */
	TSharedRef<SWidget> RelationBlock(FCivilizationHandle H)
	{
		const FXWWorld* Wd = W();
		if (!Wd || !Knows2(H))
		{
			return SNew(SFold).bSummaryLeft(true).Title(XWText::Get(TEXT("UI.Diplo.Relation"))).bOpen(true).Summary(Label(XWText::Get(TEXT("UI.Diplo.Unknown")), Sans(ESize::S), Dim))
				[TextV(XWText::Get(TEXT("UI.Diplo.IntelTooLow")), Dim)];
		}
		const FOpinionBreakdown B = XWDiplomacy::ComputeOpinion(*Wd, H, Me());
		const EAIApproach A = XWAIDecisions::GetApproach(*Wd, H, Me());
		const FText Head = Fmt(B.Grievance > B.Goodwill ? TEXT("UI.Diplo.RelHeadWorse") : TEXT("UI.Diplo.RelHeadBetter"), TEXT("Approach"), ApproachWord(A));
		TSharedRef<SVerticalBox> Body = SNew(SVerticalBox);
		// 秤：恩一边、怨一边
		const float Max = FMath::Max3(B.Goodwill, B.Grievance, 1.f);
		Body->AddSlot().AutoHeight().Padding(0.f, 2.f, 0.f, 8.f)
		[
			SNew(SHorizontalBox)
			+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(0.f, 0.f, 8.f, 0.f)[Term(TEXT("Goodwill"))]
			+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)[Bar(B.Goodwill / Max, Good, 200.f)]
			+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(6.f, 0.f, 24.f, 0.f)[Label(XWText::Int(FMath::RoundToInt(B.Goodwill)), Sans(ESize::M, true), Good)]
			+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(0.f, 0.f, 8.f, 0.f)[Term(TEXT("Grievance"))]
			+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)[Bar(B.Grievance / Max, XWTheme::Red, 200.f)]
			+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(6.f, 0.f, 0.f, 0.f)[Label(XWText::Int(FMath::RoundToInt(B.Grievance)), Sans(ESize::M, true), Bad)]
		];
		// 记账的来源（对方对本国），岁月淡忘并成一笔
		if (const FRelationTie* T = XWNetwork::FindTie(*Wd, FNetNode::Of(H), FNetNode::Of(Me())))
		{
			float Cooling = 0.f;
			for (int32 i = T->Recent.Num() - 1; i >= 0; --i)
			{
				const FRelationSource& Src = T->Recent[i];
				if (Src.Kind != FName(TEXT("Goodwill")) && Src.Kind != FName(TEXT("Grievance"))) { continue; }
				const float D = Src.Kind == FName(TEXT("Grievance")) ? -Src.Delta : Src.Delta;
				if (Src.Reason == FName(TEXT("Cooling"))) { Cooling += D; continue; }
				const FString Key = TEXT("Enum.EOpinionSource.") + Src.Reason.ToString();
				const FText Name = XWText::Has(*Key) ? XWText::Get(*Key) : FText::FromName(Src.Reason);
				const int32 N = FMath::RoundToInt(D);
				Body->AddSlot().AutoHeight()[Line(Year(Src.Turn), SNew(SHorizontalBox)
					+ SHorizontalBox::Slot().FillWidth(1.f)[Label(Name, Sans(ESize::M), XWTheme::Text)]
					+ SHorizontalBox::Slot().AutoWidth()[Label(FText::FromString(N >= 0 ? FString::Printf(TEXT("+%d"), N) : FString::Printf(TEXT("−%d"), -N)), Sans(ESize::M, true), N >= 0 ? Good : Bad)])];
			}
			if (FMath::Abs(Cooling) >= 0.5f)
			{
				const int32 N = FMath::RoundToInt(Cooling);
				Body->AddSlot().AutoHeight()[Line(XWText::Get(TEXT("UI.Diplo.Cooling")), Label(FText::FromString(N >= 0 ? FString::Printf(TEXT("+%d"), N) : FString::Printf(TEXT("−%d"), -N)), Sans(ESize::M, true), Dim))];
			}
		}
		// 现状（现算、不记账）
		for (int32 i = static_cast<int32>(EOpinionSource::AtWar); i < static_cast<int32>(EOpinionSource::Num); ++i)
		{
			const float V = B.Contributions[i];
			if (FMath::Abs(V) < 0.5f) { continue; }
			const FString Key = TEXT("Enum.EOpinionSource.") + FString(GetOpinionSourceId(static_cast<EOpinionSource>(i)));
			const int32 N = FMath::RoundToInt(V);
			Body->AddSlot().AutoHeight()[Line(XWText::Get(TEXT("UI.Diplo.Current")), SNew(SHorizontalBox)
				+ SHorizontalBox::Slot().FillWidth(1.f)[Label(XWText::Get(*Key), Sans(ESize::M), XWTheme::Text)]
				+ SHorizontalBox::Slot().AutoWidth()[Label(FText::FromString(N >= 0 ? FString::Printf(TEXT("+%d"), N) : FString::Printf(TEXT("−%d"), -N)), Sans(ESize::M, true), N >= 0 ? Good : Bad)])];
		}
		// 信仰摩擦三格（本国这一边）
		const XWDiplomacy::FFaithFrictionParts Fp = XWDiplomacy::GetFaithFrictionParts(*Wd, Me(), H);
		const FCivilization* C = Wd->GetEntities().FindCivilization(H);
		Body->AddSlot().AutoHeight().Padding(0.f, 8.f, 0.f, 0.f)[Term(TEXT("Friction"))];
		Body->AddSlot().AutoHeight()[Line(Fmt(TEXT("UI.Diplo.FrictionBelievers"), TEXT("God"), C ? GodName(C->PrimaryGod) : FText::GetEmpty()), Label(FText::FromString(FString::Printf(TEXT("%d%%"), FMath::RoundToInt(Fp.Share * 100.f))), Sans(ESize::M, true), XWTheme::Text))];
		Body->AddSlot().AutoHeight()[Line(XWText::Get(TEXT("UI.Diplo.FrictionPreachers")), Label(Fmt(TEXT("UI.Diplo.People"), TEXT("N"), XWText::Int(Fp.Preachers)), Sans(ESize::M, true), XWTheme::Text))];
		Body->AddSlot().AutoHeight()[Line(XWText::Get(TEXT("UI.Diplo.Term.GodFeud")), Label(XWText::Get(Fp.bGodFeud ? TEXT("UI.Diplo.Yes") : TEXT("UI.Diplo.No")), Sans(ESize::M, true), Fp.bGodFeud ? Bad : XWTheme::Text))];
		return SNew(SFold).bSummaryLeft(true).Title(XWText::Get(TEXT("UI.Diplo.Relation"))).bOpen(true)
			.Summary(Summary({ Head, Fmt(TEXT("UI.Diplo.RelSummary"), TEXT("G"), XWText::Int(FMath::RoundToInt(B.Goodwill)), TEXT("R"), XWText::Int(FMath::RoundToInt(B.Grievance))) }))
			[Body];
	}

	/** D9 往来（往年一行从两国关系值的来源笔里挑往来类的事由） */
	TSharedRef<SWidget> DealingsBlock(FCivilizationHandle H)
	{
		const FXWWorld* Wd = W();
		TSharedRef<SVerticalBox> Body = SNew(SVerticalBox);
		TArray<FPending> P; Pending(H, P);
		for (const FPending& X : P)
		{
			Body->AddSlot().AutoHeight()[Line(Year(X.Turn), SNew(SHorizontalBox)
				+ SHorizontalBox::Slot().AutoWidth().Padding(0.f, 0.f, 8.f, 0.f)[Tag(XWText::Get(TEXT("UI.Diplo.Letter")), Gold)]
				+ SHorizontalBox::Slot().FillWidth(1.f)[Label(X.What, Sans(ESize::M, true), Gold)])];
		}
		static const TCHAR* Dealings[] = { TEXT("TradedWithUs"), TEXT("DemandedFromUs"), TEXT("RejectedDemand"), TEXT("MarriageTie"), TEXT("Aided"), TEXT("Taught"), TEXT("Embargoed"), TEXT("LoanUnpaid"), TEXT("BrokeDeal"), TEXT("GiftedUs") };
		int32 Recent = 0;
		const int32 Since = Now() - 3 * FMath::Max(1, 1);
		auto AddFrom = [&](FCivilizationHandle From, FCivilizationHandle To)
		{
			const FRelationTie* T = Wd ? XWNetwork::FindTie(*Wd, FNetNode::Of(From), FNetNode::Of(To)) : nullptr;
			if (!T) { return; }
			for (int32 i = T->Recent.Num() - 1; i >= 0; --i)
			{
				const FRelationSource& Src = T->Recent[i];
				bool bDeal = false;
				for (const TCHAR* D : Dealings) { if (Src.Reason == FName(D)) { bDeal = true; break; } }
				if (!bDeal || Src.Turn < Since) { continue; }
				++Recent;
				const float D = Src.Kind == FName(TEXT("Grievance")) ? -Src.Delta : Src.Delta;
				const int32 N = FMath::RoundToInt(D);
				Body->AddSlot().AutoHeight()[Line(Year(Src.Turn), SNew(SHorizontalBox)
					+ SHorizontalBox::Slot().FillWidth(1.f)[Label(XWText::Get(*(TEXT("Enum.EOpinionSource.") + Src.Reason.ToString())), Sans(ESize::M), XWTheme::Text)]
					+ SHorizontalBox::Slot().AutoWidth()[Label(FText::FromString(N >= 0 ? FString::Printf(TEXT("+%d"), N) : FString::Printf(TEXT("−%d"), -N)), Sans(ESize::M, true), N >= 0 ? Good : Bad)])];
			}
		};
		AddFrom(H, Me());
		if (P.Num() == 0 && Recent == 0) { Body->AddSlot().AutoHeight()[TextV(XWText::Get(TEXT("UI.Diplo.NoDealings")), Dim)]; }
		TArray<FText> Sum;
		Sum.Add(P.Num() > 0 ? Fmt(TEXT("UI.Diplo.DealHeadPending"), TEXT("N"), XWText::Int(P.Num())) : XWText::Get(TEXT("UI.Diplo.DealHeadNone")));
		Sum.Add(Fmt(TEXT("UI.Diplo.DealRecent"), TEXT("N"), XWText::Int(Recent)));
		return SNew(SFold).bSummaryLeft(true).Title(XWText::Get(TEXT("UI.Diplo.Dealings"))).bOpen(false).Summary(Summary(Sum))[Body];
	}

	/** D10 使节与盟约 */
	TSharedRef<SWidget> PactsBlock(FCivilizationHandle H)
	{
		const FXWWorld* Wd = W();
		TSharedRef<SVerticalBox> Body = SNew(SVerticalBox);
		TArray<FText> Heads;
		if (!Wd) { return SNew(SFold).bSummaryLeft(true).Title(XWText::Get(TEXT("UI.Diplo.Pacts")))[Body]; }
		const FPersonHandle Ours = XWDiplomacy::GetEnvoy(*Wd, Me(), H);
		const FPersonHandle Theirs = XWDiplomacy::GetEnvoy(*Wd, H, Me());
		const FCityHandle TheirCap = Wd->GetCities().GetCapitalOf(H);
		const FCityHandle OurCap = Wd->GetCities().GetCapitalOf(Me());
		if (Ours.IsSet() && Theirs.IsSet()) { Heads.Add(XWText::Get(TEXT("UI.Diplo.EnvoyBoth"))); }
		Body->AddSlot().AutoHeight()[Line(XWText::Get(TEXT("UI.Diplo.EnvoyOurs")), TextV(Ours.IsSet() ? Fmt(TEXT("UI.Diplo.EnvoyAt"), TEXT("Who"), PersonName(Ours), TEXT("City"), CityName(TheirCap)) : XWText::Get(TEXT("UI.Diplo.None"))))];
		Body->AddSlot().AutoHeight()[Line(XWText::Get(TEXT("UI.Diplo.EnvoyTheirs")), TextV(Theirs.IsSet() ? Fmt(TEXT("UI.Diplo.EnvoyAt"), TEXT("Who"), PersonName(Theirs), TEXT("City"), CityName(OurCap)) : XWText::Get(TEXT("UI.Diplo.None"))))];
		// 本国被它扣着的人（含被扣的使节）
		if (const FCivilization* Mine = Wd->GetEntities().FindCivilization(Me()))
		{
			for (FPersonHandle P : Mine->People)
			{
				if (XWCaptives::GetCaptor(*Wd, P) != H) { continue; }
				Body->AddSlot().AutoHeight()[Line(XWText::Get(TEXT("UI.Diplo.Held")), TextV(Fmt(TEXT("UI.Diplo.HeldIn"), TEXT("Who"), PersonName(P), TEXT("City"), CityName(XWCaptives::GetPrison(*Wd, P))), Bad))];
				if (Heads.Num() == 0) { Heads.Add(XWText::Get(TEXT("UI.Diplo.Held"))); }
			}
		}
		if (Allies(Me(), H)) { Heads.Insert(XWText::Get(TEXT("UI.Diplo.TagAlly")), 0); Body->AddSlot().AutoHeight()[Line(XWText::Get(TEXT("UI.Diplo.Alliance")), TextV(XWText::Get(TEXT("UI.Diplo.Yes")), Good))]; }
		if (XWPacts::GetSuzerain(*Wd, H) == Me()) { Heads.Add(XWText::Get(TEXT("UI.Diplo.TagVassal"))); Body->AddSlot().AutoHeight()[Line(XWText::Get(TEXT("UI.Diplo.Term.Vassal")), TextV(XWText::Get(TEXT("UI.Diplo.TheyAreVassal"))))]; }
		if (XWPacts::GetSuzerain(*Wd, Me()) == H) { Heads.Add(XWText::Get(TEXT("UI.Diplo.TagSuzerain"))); Body->AddSlot().AutoHeight()[Line(XWText::Get(TEXT("UI.Diplo.Term.Vassal")), TextV(XWText::Get(TEXT("UI.Diplo.WeAreVassal"))))]; }
		if (XWPacts::IsEmbargoed(*Wd, Me(), H)) { Heads.Add(XWText::Get(TEXT("UI.Diplo.Embargo"))); Body->AddSlot().AutoHeight()[Line(XWText::Get(TEXT("UI.Diplo.Embargo")), TextV(XWText::Get(TEXT("UI.Diplo.Yes")), Bad))]; }
		// 协议（两个方向）
		auto Agreements = [&](FCivilizationHandle Giver, FCivilizationHandle Receiver, const TCHAR* WhoKey)
		{
			TArray<FDealAgreement> Ags;
			XWDiplomacy::GetAgreements(*Wd, Giver, Ags);
			for (const FDealAgreement& Ag : Ags)
			{
				if (Ag.Receiver != Receiver) { continue; }
				const FString Id = GetDealItemKindId(static_cast<EDealItemKind>(Ag.Kind));
				const FString K = TEXT("UI.Diplo.Agreement.") + Id;
				Body->AddSlot().AutoHeight()[Line(XWText::Get(WhoKey), TextV(Fmt(TEXT("UI.Diplo.AgreementUntil"), TEXT("What"), XWText::Has(*K) ? XWText::Get(*K) : FText::FromString(Id), TEXT("Year"), Year(Ag.UntilTurn))))];
			}
		};
		Agreements(Me(), H, TEXT("UI.Diplo.WeGive"));
		Agreements(H, Me(), TEXT("UI.Diplo.TheyGive"));
		const bool bOpenOurs = XWDiplomacy::HasAgreement(*Wd, Me(), H, EDealItemKind::OpenBorders);
		const bool bOpenTheirs = XWDiplomacy::HasAgreement(*Wd, H, Me(), EDealItemKind::OpenBorders);
		Body->AddSlot().AutoHeight()[Line(XWText::Get(TEXT("UI.Diplo.Borders")), TextV(XWText::Get(bOpenOurs || bOpenTheirs ? TEXT("UI.Diplo.BordersOpen") : TEXT("UI.Diplo.BordersClosed"))))];
		if (Heads.Num() == 0) { Heads.Add(XWText::Get(TEXT("UI.Diplo.PactsNone"))); }
		return SNew(SFold).bSummaryLeft(true).Title(XWText::Get(TEXT("UI.Diplo.Pacts"))).bOpen(false).Summary(Summary({ Heads[0] }))[Body];
	}

	/** D11 神与准神 */
	TSharedRef<SWidget> GodBlock(FCivilizationHandle H)
	{
		const FXWWorld* Wd = W();
		const FCivilization* C = Wd ? Wd->GetEntities().FindCivilization(H) : nullptr;
		const FGod* G = C && C->PrimaryGod.IsSet() ? Wd->GetGods().Find(C->PrimaryGod) : nullptr;
		const FPersonHandle Q = Wd ? XWGodKingdom::GetKingdomGod(*Wd, H) : FPersonHandle();
		TSharedRef<SVerticalBox> Body = SNew(SVerticalBox);
		FText State = XWText::Get(TEXT("UI.Diplo.Unknown"));
		if (G)
		{
			const TCHAR* K = G->State == EGodState::Elder ? TEXT("UI.Diplo.GodElder") : G->State == EGodState::Outer ? TEXT("UI.Diplo.GodOld") : TEXT("UI.Diplo.GodFallen");
			State = Fmt(TEXT("UI.Diplo.GodState"), TEXT("Kind"), XWText::Get(K), TEXT("Where"), XWText::Get(G->Presence == EGodPresence::Earth ? TEXT("UI.Diplo.OnEarth") : TEXT("UI.Diplo.InSky")));
		}
		Body->AddSlot().AutoHeight()[Line(XWText::Get(TEXT("UI.Diplo.MainGod")), TextV(Fmt(TEXT("UI.Diplo.GodWithState"), TEXT("God"), G ? FText::FromString(G->Name) : XWText::Get(TEXT("UI.Diplo.Unknown")), TEXT("State"), State)))];
		Body->AddSlot().AutoHeight()[Line(XWText::Get(TEXT("UI.Diplo.Term.QuasiGod")), TextV(Q.IsSet() ? PersonName(Q) : XWText::Get(TEXT("UI.Diplo.None"))))];
		if (const FUltimateDef* U = Wd && Q.IsSet() ? XWUltimates::FindForPath(XWSequence::GetPathwayOf(*Wd, Q)) : nullptr)   // 准神的终极权能叫什么
		{
			Body->AddSlot().AutoHeight()[Line(XWText::Get(TEXT("UI.Diplo.UltimateName")), TextV(XWText::Get(*FString::Printf(TEXT("Ultimates.%s.Name"), *U->Id.ToString()))))];
		}
		// 放过大招没有：编年史里 UltimateCast、施放的人是它的
		if (Wd)
		{
			for (const FChronicleEntry& E : Wd->GetChronicle().GetEntries())
			{
				if (E.Kind != EChronicleKind::UltimateCast || E.Civ != H) { continue; }
				Body->AddSlot().AutoHeight()[Line(Year(E.Turn), TextV(Fmt(TEXT("UI.Diplo.UltimateCast"), TEXT("Who"), PersonName(E.Person), TEXT("Name"), FText::FromString(E.OtherName))))];   // 大招名
			}
		}
		const FText Head = Q.IsSet() ? Fmt(TEXT("UI.Diplo.HasQuasi"), TEXT("Who"), PersonName(Q)) : XWText::Get(TEXT("UI.Diplo.NoQuasi"));
		return SNew(SFold).bSummaryLeft(true).Title(XWText::Get(TEXT("UI.Diplo.Gods"))).bOpen(false).Summary(Summary({ Head, Fmt(TEXT("UI.Diplo.GodLine"), TEXT("God"), G ? FText::FromString(G->Name) : XWText::Get(TEXT("UI.Diplo.Unknown"))) }))[Body];
	}

	/** D7 抬头 */
	TSharedRef<SWidget> CivHeader(FCivilizationHandle H)
	{
		const FXWWorld* Wd = W();
		const FCivilization* C = Wd ? Wd->GetEntities().FindCivilization(H) : nullptr;
		const bool bL2 = Knows2(H);
		const FPersonHandle King = Wd && bL2 ? XWGovernor::GetMonarch(*Wd, H) : FPersonHandle();
		const FCityHandle Cap = Wd && bL2 ? Wd->GetCities().GetCapitalOf(H) : FCityHandle();
		const XWDiplomacy::FIntelSources Src = Wd ? XWDiplomacy::GetIntelSources(*Wd, Me(), H) : XWDiplomacy::FIntelSources();
		TArray<FString> Parts;
		if (Src.bCapital) { Parts.Add(XWText::Get(TEXT("UI.Diplo.SrcCapital")).ToString()); }
		if (Src.bEnvoy) { Parts.Add(XWText::Get(TEXT("UI.Diplo.SrcEnvoy")).ToString()); }
		if (Src.bTradeRoute) { Parts.Add(XWText::Get(TEXT("UI.Diplo.SrcTrade")).ToString()); }
		if (static_cast<int32>(Src.Granted) > static_cast<int32>(EIntelLayer::Geography)) { Parts.Add(XWText::Get(TEXT("UI.Diplo.SrcGranted")).ToString()); }
		const FText Sources = Parts.Num() > 0 ? FText::FromString(FString::Join(Parts, TEXT(" · "))) : XWText::Get(TEXT("UI.Diplo.SrcNone"));
		TSharedRef<SHorizontalBox> Top = SNew(SHorizontalBox)
			+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)[Label(CivName(H), Kai(ESize::Heading3, true), Cream)];
		if (TSharedPtr<SWidget> R = RelationTag(H)) { Top->AddSlot().AutoWidth().VAlign(VAlign_Center).Padding(12.f, 0.f, 0.f, 0.f)[R.ToSharedRef()]; }
		return SNew(SVerticalBox)
			+ SVerticalBox::Slot().AutoHeight()[Top]
			+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 4.f, 0.f, 0.f)
			[Label(Fmt(TEXT("UI.Diplo.HeaderLine"), TEXT("King"), bL2 && King.IsSet() ? PersonName(King) : XWText::Get(TEXT("UI.Diplo.Unknown")), TEXT("Capital"), bL2 && Cap.IsSet() ? CityName(Cap) : XWText::Get(TEXT("UI.Diplo.Unknown")), TEXT("God"), C ? GodName(C->PrimaryGod) : XWText::Get(TEXT("UI.Diplo.Unknown"))), Sans(ESize::M), XWTheme::Text)]
			+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 2.f, 0.f, 10.f)
			[
				SNew(SHorizontalBox)
				+ SHorizontalBox::Slot().AutoWidth().Padding(0.f, 0.f, 6.f, 0.f)[Term(TEXT("Intel"))]
				+ SHorizontalBox::Slot().AutoWidth()[Label(Fmt(TEXT("UI.Diplo.IntelFrom"), TEXT("Word"), IntelWord(Intel(H)), TEXT("From"), Sources), Sans(ESize::S), Dim)]
			];
	}

	TSharedRef<SWidget> NationsPage()
	{
		TArray<FCivilizationHandle> Known;
		KnownSorted(Known);
		if (!S().Civ.IsSet() || !Known.Contains(S().Civ)) { S().Civ = Known.Num() > 0 ? Known[0] : FCivilizationHandle(); }
		TSharedRef<SRelGraph> Graph = SNew(SRelGraph);
		Graph->bFog = HasUnknown();
		Graph->Layout(Known);
		TSharedRef<SVerticalBox> List = SNew(SVerticalBox);
		for (FCivilizationHandle H : Known) { List->AddSlot().AutoHeight().Padding(0.f, 0.f, 0.f, 2.f)[CivRow(H)]; }
		if (Graph->bFog) { List->AddSlot().AutoHeight().Padding(12.f, 8.f)[Label(XWText::Get(TEXT("UI.Diplo.Fog")), Sans(ESize::S), Line3)]; }
		if (Known.Num() == 0) { List->AddSlot().AutoHeight().Padding(12.f, 4.f)[Label(XWText::Get(TEXT("UI.Diplo.NoneKnown")), Sans(ESize::S), Dim)]; }   // 空状态：小字、贴着小图
		TSharedRef<SVerticalBox> Right = SNew(SVerticalBox);
		if (!S().Civ.IsSet())   // 没有认识的国：右边不留整块空白，写一句说明
		{
			Right->AddSlot().AutoHeight().Padding(0.f, 40.f, 0.f, 0.f).HAlign(HAlign_Center)[Label(XWText::Get(TEXT("UI.Diplo.NoneKnown")), Kai(ESize::ExtraLarge), Dim)];
			Right->AddSlot().AutoHeight().Padding(0.f, 8.f, 0.f, 0.f).HAlign(HAlign_Center)[Label(XWText::Get(TEXT("UI.Diplo.NoneKnownHint")), Sans(ESize::S), Dim)];
		}
		if (S().Civ.IsSet())
		{
			const FCivilizationHandle H = S().Civ;
			Right->AddSlot().AutoHeight()[CivHeader(H)];
			Right->AddSlot().AutoHeight().Padding(0.f, 0.f, 0.f, 6.f)[RelationBlock(H)];
			Right->AddSlot().AutoHeight().Padding(0.f, 0.f, 0.f, 6.f)[DealingsBlock(H)];
			Right->AddSlot().AutoHeight().Padding(0.f, 0.f, 0.f, 6.f)[PactsBlock(H)];
			Right->AddSlot().AutoHeight()[GodBlock(H)];
		}
		return SNew(SHorizontalBox)
			+ SHorizontalBox::Slot().AutoWidth()
			[
				SNew(SBox).WidthOverride(400.f)
				[
					SNew(SVerticalBox)
					+ SVerticalBox::Slot().AutoHeight()[Graph]
					+ SVerticalBox::Slot().AutoHeight().Padding(4.f, 6.f, 0.f, 8.f)[GraphLegend()]
					+ SVerticalBox::Slot().FillHeight(1.f)[SNew(SScrollBox) + SScrollBox::Slot()[List]]
				]
			]
			+ SHorizontalBox::Slot().FillWidth(1.f).Padding(18.f, 0.f, 0.f, 0.f)[SNew(SScrollBox) + SScrollBox::Slot()[Right]];
	}

	// ---------- 战事页 ----------

	const FWarRecord* FindRecord(FCivilizationHandle A, FCivilizationHandle B)
	{
		if (!W()) { return nullptr; }
		const FWarRecord* R = XWPacts::FindWar(*W(), A, B);
		return R ? R : XWPacts::FindWar(*W(), B, A);
	}
	void WarLists(TArray<FWarKey>& Ours, TArray<FWarKey>& Truces, TArray<FWarKey>& Others)
	{
		const FXWWorld* Wd = W();
		if (!Wd) { return; }
		TArray<FCivilizationHandle> Known;
		XWDiplomacy::GetKnownCivilizations(*Wd, Me(), Known);
		for (FCivilizationHandle H : Known)
		{
			if (H == Me()) { continue; }
			if (AtWar(Me(), H)) { Ours.Add({ Me(), H, true }); }
			else if (InTruce(Me(), H)) { FWarKey K{ Me(), H, true, true }; K.TruceUntil = Tie(Me(), H)->TruceUntil; Truces.Add(K); }
		}
		for (const FWarRecord& R : Wd->Pacts.Wars)
		{
			if (R.By == Me() || R.Target == Me()) { continue; }
			if (!XWDiplomacy::Knows(*Wd, Me(), R.By) || !XWDiplomacy::Knows(*Wd, Me(), R.Target)) { continue; }
			Others.Add({ R.By, R.Target, false });
		}
	}

	/** 战果一词（对比条一边是宣战方离目标还差多少） */
	void ScoreWord(const FWarRecord* R, float& OutShare, FText& OutWord, FText& OutApprox)
	{
		OutShare = 0.5f; OutWord = XWText::Get(TEXT("UI.Diplo.ScoreEven")); OutApprox = FText::GetEmpty();
		const FXWWorld* Wd = W();
		if (!R || !Wd) { return; }
		const FWarGoalDef* Def = XWPacts::FindGoalDef(static_cast<EWarGoalKind>(R->Kind));
		const float Need = Def ? FMath::Max(1.f, Def->Score) : 50.f;
		const float Score = XWPacts::GetWarScore(*Wd, R->By, R->Target);
		const float ByShare = FMath::Clamp(Score / Need, 0.f, 1.f);
		const bool bWeDeclared = R->By == Me();
		const bool bThirdParty = R->By != Me() && R->Target != Me();
		OutShare = (bWeDeclared || bThirdParty) ? ByShare : 1.f - ByShare;
		OutWord = XWText::Get(OutShare >= 2.f / 3.f ? TEXT("UI.Diplo.ScoreAhead") : OutShare < 1.f / 3.f ? TEXT("UI.Diplo.ScoreBehind") : TEXT("UI.Diplo.ScoreEven"));
		OutApprox = Fmt(TEXT("UI.Diplo.ScoreApprox"), TEXT("Score"), XWText::Int(FMath::RoundToInt(Score)), TEXT("Need"), XWText::Int(FMath::RoundToInt(Need)));
	}

	FText GoalText(const FWarRecord* R)
	{
		if (!R || R->Kind >= static_cast<uint8>(EWarGoalKind::Num)) { return XWText::Get(TEXT("UI.Diplo.NoGoal")); }
		const FString K = FString(TEXT("WarGoals.")) + GetWarGoalKindId(static_cast<EWarGoalKind>(R->Kind)) + TEXT(".Name");
		FText What = XWText::Get(*K);
		if (static_cast<EWarGoalKind>(R->Kind) == EWarGoalKind::City && R->City.IsSet()) { What = FText::Format(FText::FromString(TEXT("{0} · {1}")), What, CityName(R->City)); }
		if (static_cast<EWarGoalKind>(R->Kind) == EWarGoalKind::Person && R->Person.IsSet()) { What = FText::Format(FText::FromString(TEXT("{0} · {1}")), What, PersonName(R->Person)); }
		if (static_cast<EWarGoalKind>(R->Kind) == EWarGoalKind::Gold) { What = FText::Format(FText::FromString(TEXT("{0} · {1}")), What, XWText::Int(FMath::RoundToInt(R->Amount))); }
		const bool bTaken = W() && XWPacts::IsGoalTaken(*W(), *R);
		return Fmt(TEXT("UI.Diplo.GoalLine"), TEXT("Goal"), What, TEXT("State"), XWText::Get(bTaken ? TEXT("UI.Diplo.GoalTaken") : TEXT("UI.Diplo.GoalNotTaken")));
	}

	/** 厌战一词（线 = 规则兜底的议和线） */
	FText WearinessWord(float V, float& OutLine)
	{
		OutLine = XWAIRules::GetThreshold(TEXT("PeaceWarWeariness"));
		return XWText::Get(V >= OutLine ? TEXT("UI.Diplo.Weary3") : V >= OutLine * 0.5f ? TEXT("UI.Diplo.Weary2") : TEXT("UI.Diplo.Weary1"));
	}

	/** 阶段点（戒备不写年份） */
	TSharedRef<SWidget> Stages(int32 Current, const TArray<FText>& Years)
	{
		static const TCHAR* Keys[] = { TEXT("UI.Diplo.StageGuard"), TEXT("UI.Diplo.StageDeclare"), TEXT("UI.Diplo.StageWar"), TEXT("UI.Diplo.StagePeace"), TEXT("UI.Diplo.StageTruce") };
		TSharedRef<SHorizontalBox> Row = SNew(SHorizontalBox);
		for (int32 i = 0; i < 5; ++i)
		{
			const FLinearColor Col = i < Current ? RedDeep : i == Current ? XWTheme::Red : Line3;
			Row->AddSlot().FillWidth(1.f).HAlign(HAlign_Center)
			[
				SNew(SVerticalBox)
				+ SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Center)[SNew(SBox).WidthOverride(12.f).HeightOverride(12.f)[SNew(SImage).Image(FCoreStyle::Get().GetBrush("WhiteBrush")).ColorAndOpacity(FSlateColor(Col))]]
				+ SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Center).Padding(0.f, 4.f, 0.f, 0.f)[Label(XWText::Get(Keys[i]), Sans(ESize::S, i == Current), i <= Current ? Cream : Dim)]
				+ SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Center)[Label(Years.IsValidIndex(i) ? Years[i] : FText::GetEmpty(), Sans(ESize::ExtraSmall), Dim)]
			];
		}
		return Row;
	}

	FText WarTitle(const FWarKey& K) { return Fmt(TEXT("UI.Diplo.WarTitle"), TEXT("A"), CivName(K.A), TEXT("B"), CivName(K.B)); }

	TSharedRef<SWidget> WarRow(const FWarKey& K)
	{
		const FWarRecord* R = FindRecord(K.A, K.B);
		const bool bSel = S().War.A == K.A && S().War.B == K.B;
		FText Sub;
		if (K.bTruce) { Sub = Fmt(TEXT("UI.Diplo.TruceUntil"), TEXT("Year"), Year(K.TruceUntil)); }
		else if (R) { Sub = Fmt(TEXT("UI.Diplo.WarSince"), TEXT("Year"), Year(R->StartTurn), TEXT("Who"), XWText::Get(R->By == Me() ? TEXT("UI.Diplo.ByUs") : TEXT("UI.Diplo.ByThem"))); }
		TSharedRef<SWidget> Content = SNew(SVerticalBox)
			+ SVerticalBox::Slot().AutoHeight()
			[
				SNew(SHorizontalBox)
				+ SHorizontalBox::Slot().FillWidth(1.f)[Label(K.bOurs ? Fmt(TEXT("UI.Diplo.WarWith"), TEXT("Civ"), CivName(K.B)) : WarTitle(K), Kai(ESize::B, true), Cream)]
				+ SHorizontalBox::Slot().AutoWidth()[SNew(SBox).Visibility(K.bOurs && !K.bTruce ? EVisibility::Visible : EVisibility::Collapsed)[Tag(XWText::Get(TEXT("UI.Diplo.TagWar")), Cream, true)]]
			]
			+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 2.f, 0.f, 0.f)[Label(Sub, Sans(ESize::S), Dim)];
		if (K.bTruce) { return SNew(SBox).Padding(FMargin(12.f, 8.f))[Content]; }
		const FWarKey Copy = K;
		return Clickable(Content, bSel, FSimpleDelegate::CreateLambda([Copy]() { S().War = Copy; Refresh(); }));
	}

	// D16 这场仗的编年史有几条（本国可知的、两国之间的战事条目）
	int32 WarChronicleCount(const FXWWorld* Wd, const FWarKey& K)
	{
		int32 Count = 0;
		if (Wd)
		{
			for (const FChronicleEntry& E : Wd->GetChronicle().GetEntries())
			{
				const bool bPair = (E.Civ == K.A && E.OtherCiv == K.B) || (E.Civ == K.B && E.OtherCiv == K.A);
				if (bPair && XWChronicle::IsWar(E.Kind) && XWChronicle::IsVisibleTo(E, Me())) { ++Count; }
			}
		}
		return Count;
	}

	TSharedRef<SWidget> WarDetail(const FWarKey& K)
	{
		const FXWWorld* Wd = W();
		const FWarRecord* R = FindRecord(K.A, K.B);
		TSharedRef<SVerticalBox> Right = SNew(SVerticalBox);
		// D17：别国之间那一场按两方里低的那一层裁剪
		const bool bLimited = !K.bOurs && (!Knows2(K.A) || !Knows2(K.B));
		const FDiplomaticTie* T = Tie(K.A, K.B);
		FText Line1;
		if (R)
		{
			Line1 = Fmt(TEXT("UI.Diplo.WarHeaderLine"), TEXT("Year"), Year(R->StartTurn), TEXT("Who"), K.bOurs ? XWText::Get(R->By == Me() ? TEXT("UI.Diplo.ByUs") : TEXT("UI.Diplo.ByThem")) : CivName(R->By),
				TEXT("Surprise"), XWText::Get(T && T->bSurprise ? TEXT("UI.Diplo.Surprise") : TEXT("UI.Diplo.NotSurprise")), TEXT("Holy"), XWText::Get(T && T->bHolyWar ? TEXT("UI.Diplo.Holy") : TEXT("UI.Diplo.NotHoly")));
		}
		Right->AddSlot().AutoHeight()[Label(K.bOurs ? Fmt(TEXT("UI.Diplo.WarWith"), TEXT("Civ"), CivName(K.B)) : WarTitle(K), Kai(ESize::Heading3, true), Cream)];
		Right->AddSlot().AutoHeight().Padding(0.f, 4.f, 0.f, 10.f)[Label(Line1, Sans(ESize::M), XWTheme::Text)];
		if (bLimited)
		{
			Right->AddSlot().AutoHeight()[TextV(XWText::Get(TEXT("UI.Diplo.IntelTooLow")), Dim)];
			return Right;
		}
		// D14 目标与战果
		float Share; FText Word, Approx;
		ScoreWord(R, Share, Word, Approx);
		TSharedRef<SVerticalBox> Goal = SNew(SVerticalBox);
		Goal->AddSlot().AutoHeight()[Line(XWText::Get(TEXT("UI.Diplo.Goal")), TextV(GoalText(R)))];
		Goal->AddSlot().AutoHeight().Padding(0.f, 6.f)[Line(XWText::Get(TEXT("UI.Diplo.Term.Score")),
			CompareBar(K.bOurs ? CivName(Me()) : CivName(K.A), K.bOurs ? CivName(K.B) : CivName(K.B), Share, Word, Approx, 360.f))];
		int32 Stage = 2;
		TArray<FText> Years = { FText::GetEmpty(), R ? Year(R->StartTurn) : FText::GetEmpty(), FText::GetEmpty(), R && Wd ? Year(R->StartTurn + Wd->DiplomacyParams.PeaceMinTurns) : FText::GetEmpty(), FText::GetEmpty() };
		if (K.bOurs)
		{
			float LineV = 0.f;
			const float V = Wd ? XWDiplomacy::GetWarWeariness(*Wd, Me()) : 0.f;
			const FText WW = WearinessWord(V, LineV);
			const int32 Vi = FMath::RoundToInt(V);
			Goal->AddSlot().AutoHeight()[Line(XWText::Get(TEXT("UI.Diplo.Term.Weariness")), WithTip(Label(WW, Sans(ESize::M, true), XWTheme::Text), [Vi](int32) { FTipContent C; C.Title = XWText::Get(TEXT("UI.Diplo.Term.Weariness")); C.Rows.Add(Label(XWText::Int(Vi), Sans(ESize::M), XWTheme::Text)); return C; }))];
			const FDiplomaticTie* OurTie = Tie(Me(), K.B);
			const FDiplomaticTie* TheirTie = Tie(K.B, Me());
			FText Offer = XWText::Get(TEXT("UI.Diplo.PeaceNone"));
			if (OurTie && OurTie->PeaceOfferTurn != INDEX_NONE) { Offer = Fmt(TEXT("UI.Diplo.PeaceOffered"), TEXT("Who"), CivName(Me()), TEXT("Year"), Year(OurTie->PeaceOfferTurn)); }
			else if (TheirTie && TheirTie->PeaceOfferTurn != INDEX_NONE) { Offer = Fmt(TEXT("UI.Diplo.PeaceOffered"), TEXT("Who"), CivName(K.B), TEXT("Year"), Year(TheirTie->PeaceOfferTurn)); }
			Goal->AddSlot().AutoHeight()[Line(XWText::Get(TEXT("UI.Diplo.StagePeace")), TextV(Fmt(TEXT("UI.Diplo.PeaceLine"), TEXT("Year"), Years[3], TEXT("Offer"), Offer, TEXT("Truce"), XWText::Int(Wd ? Wd->DiplomacyParams.TruceTurns : 0))))];
		}
		Goal->AddSlot().AutoHeight().Padding(0.f, 10.f, 0.f, 0.f)[Stages(Stage, Years)];
		Right->AddSlot().AutoHeight().Padding(0.f, 0.f, 0.f, 6.f)[SNew(SFold).bSummaryLeft(true).Title(XWText::Get(TEXT("UI.Diplo.GoalAndScore"))).bOpen(true).Summary(Summary({ Word, GoalText(R) }))[Goal]];
		// D15 盟友与附庸
		TSharedRef<SVerticalBox> Al = SNew(SVerticalBox);
		bool bAnyAlly = false;
		if (Wd)
		{
			TArray<FCivilizationHandle> All;
			Wd->GetEntities().GetAllCivilizations(All);
			auto Side = [&](FCivilizationHandle Of, FCivilizationHandle Enemy, const TCHAR* WhoKey)
			{
				for (FCivilizationHandle X : All)
				{
					if (X == Of || X == Enemy || !IsAlive(X) || !Allies(Of, X)) { continue; }
					const FWarRecord* WX = FindRecord(X, Enemy);
					const bool bIn = AtWar(X, Enemy);
					bAnyAlly |= bIn;
					Al->AddSlot().AutoHeight()[Line(XWText::Get(WhoKey), TextV(bIn ? Fmt(TEXT("UI.Diplo.AllyJoined"), TEXT("Civ"), CivName(X), TEXT("Year"), WX ? Year(WX->StartTurn) : FText::GetEmpty()) : Fmt(TEXT("UI.Diplo.AllyNotJoined"), TEXT("Civ"), CivName(X))))];
				}
				for (FCivilizationHandle X : All)
				{
					if (X == Of || !IsAlive(X) || XWPacts::GetSuzerain(*Wd, X) != Of || !AtWar(X, Enemy)) { continue; }
					Al->AddSlot().AutoHeight()[Line(XWText::Get(TEXT("UI.Diplo.Term.Vassal")), TextV(Fmt(TEXT("UI.Diplo.VassalFollows"), TEXT("Civ"), CivName(X))))];
				}
			};
			Side(K.A, K.B, K.bOurs ? TEXT("UI.Diplo.OurAllies") : TEXT("UI.Diplo.SideA"));
			Side(K.B, K.A, K.bOurs ? TEXT("UI.Diplo.TheirAllies") : TEXT("UI.Diplo.SideB"));
			for (const FAllyCall& Call : Wd->Pacts.Calls)
			{
				if (Call.Called != Me() || !K.bOurs) { continue; }
				Al->AddSlot().AutoHeight()[Line(XWText::Get(TEXT("UI.Diplo.Call")), TextV(Fmt(TEXT("UI.Diplo.CallLine"), TEXT("Civ"), CivName(Call.Ally), TEXT("Year"), Year(Call.Turn)), Gold))];
			}
		}
		Right->AddSlot().AutoHeight().Padding(0.f, 0.f, 0.f, 6.f)[SNew(SFold).bSummaryLeft(true).Title(XWText::Get(TEXT("UI.Diplo.Allies"))).bOpen(false)
			.Summary(Summary({ XWText::Get(bAnyAlly ? TEXT("UI.Diplo.AlliesIn") : TEXT("UI.Diplo.AlliesNone")) }))[Al]];
		// D16 这场仗的编年史：条数与编年史「战事 · 只看这两国」一致（本国可知的、两国之间的战事条目）
		int32 Count = WarChronicleCount(Wd, K);
		XWC3Chronicle::FFocus Pair; Pair.CivA = K.A; Pair.CivB = K.B;
		Right->AddSlot().AutoHeight().Padding(0.f, 4.f, 0.f, 0.f)
		[
			SNew(SHorizontalBox)
			+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)[Label(XWText::Get(TEXT("UI.Diplo.WarChronicle")), Kai(ESize::B, true), Cream)]
			+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(14.f, 0.f, 0.f, 0.f)
			[SNew(SLink).Text(Fmt(TEXT("UI.Diplo.OpenChronicle"), TEXT("N"), XWText::Int(Count))).Font(Sans(ESize::M))
				.OnClicked(FSimpleDelegate::CreateLambda([Pair]() { XWC3Chronicle::Open(XWC3Chronicle::EFilter::War, Pair); }))]
			+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(18.f, 0.f, 0.f, 0.f)   // 观战：这一年两国交过手才有
			[SNew(SBox).Visibility(XWC3Battle::HasPair(K.A, K.B) ? EVisibility::Visible : EVisibility::Collapsed)
				[SNew(SLink).Text(XWText::Get(TEXT("UI.Diplo.WatchBattle"))).Font(Sans(ESize::M)).OnClicked(FSimpleDelegate::CreateLambda([A = K.A, B = K.B]() { XWC3Battle::OpenPair(A, B); }))]]
		];
		return Right;
	}

	TSharedRef<SWidget> WarsPage()
	{
		TArray<FWarKey> Ours, Truces, Others;
		WarLists(Ours, Truces, Others);
		auto Same = [](const FWarKey& A, const FWarKey& B) { return A.A == B.A && A.B == B.B; };
		const bool bValid = Ours.ContainsByPredicate([&](const FWarKey& K) { return Same(K, S().War); }) || Others.ContainsByPredicate([&](const FWarKey& K) { return Same(K, S().War); });
		if (!bValid) { S().War = Ours.Num() > 0 ? Ours[0] : Others.Num() > 0 ? Others[0] : FWarKey(); }
		TSharedRef<SVerticalBox> List = SNew(SVerticalBox);
		// 三组的块头与别的折叠块同一种（名 + 后面紧跟「N 场」/「无」）
		auto Group = [&](const TCHAR* NameKey, const TArray<FWarKey>& Ks)
		{
			TSharedRef<SVerticalBox> G = SNew(SVerticalBox);
			for (const FWarKey& K : Ks) { G->AddSlot().AutoHeight().Padding(0.f, 0.f, 0.f, 2.f)[WarRow(K)]; }
			if (Ks.Num() == 0) { G->AddSlot().AutoHeight().Padding(12.f, 6.f)[Label(XWText::Get(TEXT("UI.Diplo.None")), Sans(ESize::S), Dim)]; }
			const FText Sum = Ks.Num() > 0 ? Fmt(TEXT("UI.Diplo.WarCount"), TEXT("N"), XWText::Int(Ks.Num())) : XWText::Get(TEXT("UI.Diplo.None"));
			List->AddSlot().AutoHeight().Padding(0.f, 0.f, 0.f, 6.f)[SNew(SFold).bSummaryLeft(true).Title(XWText::Get(NameKey)).Summary(Label(Sum, Sans(ESize::S), Dim)).bOpen(Ks.Num() > 0)[G]];
		};
		Group(TEXT("UI.Diplo.GroupOursName"), Ours);
		Group(TEXT("UI.Diplo.GroupTruce"), Truces);
		Group(TEXT("UI.Diplo.GroupOthersName"), Others);
		TSharedRef<SWidget> Detail = S().War.A.IsSet() ? WarDetail(S().War) : Label(XWText::Get(TEXT("UI.Diplo.NoWar")), Sans(ESize::M), Dim);
		const FSlateBrush* WhiteB = FCoreStyle::Get().GetBrush("WhiteBrush");
		return SNew(SHorizontalBox)
			+ SHorizontalBox::Slot().AutoWidth()
			[
				SNew(SBox).WidthOverride(400.f)
				[
					SNew(SVerticalBox)
					+ SVerticalBox::Slot().FillHeight(1.f)[SNew(SScrollBox) + SScrollBox::Slot()[List]]
					// 脚注在左栏最底、上面一道细线（样张 .foot2）
					+ SVerticalBox::Slot().AutoHeight()[SNew(SBox).HeightOverride(1.f)[SNew(SImage).Image(WhiteB).ColorAndOpacity(FSlateColor(Line2))]]
					+ SVerticalBox::Slot().AutoHeight().Padding(12.f, 10.f)[Label(XWText::Get(TEXT("UI.Diplo.OthersNote")), Sans(ESize::ExtraSmall), Dim, true, 370.f)]
				]
			]
			+ SHorizontalBox::Slot().FillWidth(1.f).Padding(18.f, 0.f, 0.f, 0.f)[SNew(SScrollBox) + SScrollBox::Slot()[Detail]];
	}

	// ---------- 面板 ----------

	class SDiplomacyPage : public SCompoundWidget
	{
	public:
		SLATE_BEGIN_ARGS(SDiplomacyPage) {}
		SLATE_END_ARGS()
		static TWeakPtr<SDiplomacyPage>& Live() { static TWeakPtr<SDiplomacyPage> V; return V; }
		void Construct(const FArguments&)
		{
			ChildSlot
			[
				SNew(SOverlay)
				+ SOverlay::Slot()[SNew(SImage).Image(FCoreStyle::Get().GetBrush("WhiteBrush")).ColorAndOpacity(FSlateColor(Dark))]
				+ SOverlay::Slot()[SAssignNew(Body, SBox)]   // ReadPane 自己摆进 1600 x 900 设计框（left 112、top 134）
			];
			Rebuild();
		}
		virtual bool SupportsKeyboardFocus() const override { return true; }
		virtual FReply OnKeyDown(const FGeometry&, const FKeyEvent& E) override
		{
			if (E.GetKey() == EKeys::Left || E.GetKey() == EKeys::Right) { S().Tab = S().Tab == ETab::Nations ? ETab::Wars : ETab::Nations; Rebuild(); return FReply::Handled(); }
			if (E.GetKey() == EKeys::Escape) { Close(); return FReply::Handled(); }
			return FReply::Unhandled();
		}
		static void Close()
		{
			if (TSharedPtr<SXWLayerHost> H = SXWLayerHost::Get(false)) { H->Pop(SXWLayerHost::ELayer::Panel); }
			Live().Reset();
		}
		void Rebuild()
		{
			const FXWWorld* Wd = W();
			if (!Wd) { Body->SetContent(SNullWidget::NullWidget); return; }
			TArray<FCivilizationHandle> Known;
			KnownSorted(Known);
			int32 Wars = 0, Allied = 0;
			for (FCivilizationHandle H : Known) { Wars += AtWar(Me(), H) ? 1 : 0; Allied += Allies(Me(), H) ? 1 : 0; }
			// 只读面板框统一：缎带框内左上、氛围句同一行；页头读数格（交战数红）与关闭；两个半宽页签带图标与数目；键位行在框外左下
			FReadPaneArgs A;
			A.Title = XWText::Get(TEXT("UI.Diplo.Title"));
			A.Sub = XWText::Get(TEXT("UI.Diplo.Flavor"));
			FIconCell CK; CK.Icon = TEXT("nav/diplomacy"); CK.Label = XWText::Get(TEXT("UI.Diplo.CellKnown")); CK.Value = XWText::Int(Known.Num());
			FIconCell CW; CW.Icon = TEXT("alert/war"); CW.Label = XWText::Get(TEXT("UI.Diplo.CellWar")); CW.Value = XWText::Int(Wars); if (Wars > 0) { CW.ValueColor = Bad; }
			FIconCell CA; CA.Icon = TEXT("icon/ic-shield"); CA.Label = XWText::Get(TEXT("UI.Diplo.CellAlly")); CA.Value = XWText::Int(Allied);
			A.Reads = { IconCell(CK), IconCell(CW), IconCell(CA) };
			A.Tabs = { XWText::Get(TEXT("UI.Diplo.TabNationsName")), XWText::Get(TEXT("UI.Diplo.TabWars")) };
			A.TabIcons = { TEXT("nav/diplomacy"), TEXT("alert/war") };
			A.TabCounts = { XWText::Int(Known.Num()), XWText::Int(Wars) };
			A.TabCountRed = { false, Wars > 0 };
			A.Tab = S().Tab == ETab::Nations ? 0 : 1;
			A.OnTab = [](int32 I) { S().Tab = I == 0 ? ETab::Nations : ETab::Wars; Refresh(); };
			A.OnClose = FSimpleDelegate::CreateStatic(&SDiplomacyPage::Close);
			A.KeyRow = { { FText::FromString(TEXT("\u2190 \u2192")), XWText::Get(TEXT("UI.Diplo.KeyTabs")) }, { XWText::Get(TEXT("UI.Diplo.KeyLeft")), XWText::Get(TEXT("UI.Diplo.KeyLeftDo")) }, { XWText::Get(TEXT("UI.Diplo.KeyRight")), XWText::Get(TEXT("UI.Diplo.KeyRightDo")) }, { FText::FromString(TEXT("Esc")), XWText::Get(TEXT("UI.Diplo.Close")) } };
			A.Body = S().Tab == ETab::Nations ? NationsPage() : WarsPage();
			Body->SetContent(ReadPane(A));
		}
	private:
		TSharedPtr<SBox> Body;
	};

	void Refresh()
	{
		if (TSharedPtr<SDiplomacyPage> P = SDiplomacyPage::Live().Pin()) { P->Rebuild(); }
	}
}

namespace XWC3Diplomacy
{
	using namespace XWC3DiploImpl;

	void Open(ETab Tab, FCivilizationHandle Civ)
	{
		TSharedPtr<SXWLayerHost> Host = SXWLayerHost::Get(true);
		if (!W() || !Host.IsValid()) { return; }
		S().Tab = Tab;
		if (Civ.IsSet())
		{
			S().Civ = Civ;
			if (Tab == ETab::Wars) { S().War = { Me(), Civ, true }; }
		}
		if (SDiplomacyPage::Live().IsValid()) { Refresh(); return; }
		TSharedRef<SDiplomacyPage> P = SNew(SDiplomacyPage);
		SDiplomacyPage::Live() = P;
		Host->Push(SXWLayerHost::ELayer::Panel, P);
	}

	void OpenDev(ETab Tab, int32 CivIndex)
	{
		FCivilizationHandle Civ;
		if (const FXWWorld* Wd = W())
		{
			if (CivIndex != INDEX_NONE)
			{
				TArray<FCivilizationHandle> All;
				Wd->GetEntities().GetAllCivilizations(All);
				for (FCivilizationHandle H : All) { if (H.Index == CivIndex) { Civ = H; break; } }
			}
		}
		S().Civ = FCivilizationHandle();
		S().War = FWarKey();
		Open(Tab, Civ);
	}

	void DevHoverWar()
	{
		// 停在第一个「交战中」签的悬停上：选中第一国（交战的排最前），悬停框直接出在签下面不好定位，所以在页面右上出同一张悬停卡
		Open(ETab::Nations);
		TArray<FCivilizationHandle> Known;
		KnownSorted(Known);
		for (FCivilizationHandle H : Known)
		{
			if (!AtWar(Me(), H)) { continue; }
			S().Civ = H;
			Refresh();
			return;
		}
	}

	TSharedRef<SWidget> CivMenu(FCivilizationHandle Civ)
	{
		using namespace XWTheme;
		using namespace XWC3;
		const FXWWorld* Wd = W();
		const FCivilization* C = Wd ? Wd->GetEntities().FindCivilization(Civ) : nullptr;
		const FText Approach = Wd && Civ != Me() && Knows2(Civ) ? ApproachWord(XWAIDecisions::GetApproach(*Wd, Civ, Me())) : FText::GetEmpty();
		const FText Head = Approach.IsEmpty()
			? FText::Format(FText::FromString(TEXT("{0} · {1}")), CivName(Civ), C ? GodName(C->PrimaryGod) : FText::GetEmpty())
			: FText::Format(FText::FromString(TEXT("{0} · {1} · {2}")), CivName(Civ), C ? GodName(C->PrimaryGod) : FText::GetEmpty(), Approach);
		TArray<FMenuItem> Items;
		FMenuItem View; View.Icon = TEXT("person"); View.Text = XWText::Get(TEXT("UI.Diplo.MenuView"));
		View.OnClicked = FSimpleDelegate::CreateLambda([Civ]() { Open(ETab::Nations, Civ); });
		Items.Add(View);
		const FCity* Cap = Wd ? Wd->GetCities().Find(Wd->GetCities().GetCapitalOf(Civ)) : nullptr;
		const FCivilizationKnowledge* K = Wd ? Wd->GetKnowledge(Me()) : nullptr;
		const bool bCap = Cap && K && K->IsExplored(Cap->CenterTile);
		FMenuItem Loc; Loc.Icon = TEXT("locate"); Loc.Text = XWText::Get(TEXT("UI.Diplo.MenuCapital")); Loc.bSeparatorBefore = true; Loc.bEnabled = bCap;
		if (!bCap) { Loc.Note = XWText::Get(TEXT("UI.Diplo.CapitalUnknown")); }
		const int32 Tile = Cap ? Cap->CenterTile : INDEX_NONE;
		Loc.OnClicked = FSimpleDelegate::CreateLambda([Tile]() { XWC3Court::FocusTile(Tile); });
		Items.Add(Loc);
		FMenuItem Chr; Chr.Icon = TEXT("listen"); Chr.Text = XWText::Get(TEXT("UI.Diplo.MenuChronicle"));
		Chr.OnClicked = FSimpleDelegate::CreateLambda([Civ]() { XWC3Chronicle::FFocus F; F.CivA = Civ; XWC3Chronicle::Open(XWC3Chronicle::EFilter::All, F); });
		Items.Add(Chr);
		return ContextMenu(Label(Head, Kai(ESize::S, true), Cream), Items);
	}

	TSharedRef<SWidget> CivLink(FCivilizationHandle Civ, bool bBig)
	{
		using namespace XWTheme;
		using namespace XWC3;
		return SNew(SLink).Text(CivName(Civ)).Font(bBig ? Kai(ESize::L, true) : Sans(ESize::B))
			.OnClicked(FSimpleDelegate::CreateLambda([Civ]() { Open(ETab::Nations, Civ); }))
			.Menu([Civ]() { return CivMenu(Civ); });
	}
}
