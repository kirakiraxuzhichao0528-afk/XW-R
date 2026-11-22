// Copyright Epic Games, Inc. All Rights Reserved.

#include "UI/C3/SXWAllGates.h"

#include "World/Holdings.h"
#include "UI/C3/SXWHud.h"
#include "UI/C3/SXWLayerHost.h"
#include "UI/C3/XWC3Court.h"
#include "UI/C3/XWC3Widgets.h"
#include "UI/C3/XWTheme.h"

#include "Core/XWText.h"
#include "Engine/World.h"
#include "Entity/EntityRegistry.h"
#include "Game/XWDemoPlayerController.h"
#include "Styling/CoreStyle.h"
#include "UI/XWMapHighlights.h"
#include "Brushes/SlateRoundedBoxBrush.h"
#include "Widgets/Images/SImage.h"
#include "Widgets/Layout/SBorder.h"
#include "Widgets/Layout/SBox.h"
#include "Widgets/SBoxPanel.h"
#include "Widgets/SOverlay.h"
#include "World/Commands.h"
#include "World/Network.h"
#include "World/Ultimates.h"
#include "World/XWWorld.h"
#include "World/Sequence.h"
#include "Game/XWGameLog.h"

namespace XWC3AllGatesImpl
{
	bool& Active() { static bool bValue = false; return bValue; }
	int32& Step() { static int32 V = 1; return V; }
	int32& TileA() { static int32 V = INDEX_NONE; return V; }
	int32& TileB() { static int32 V = INDEX_NONE; return V; }
	const FName RingId(TEXT("C3.AllGates"));
	const FName RingAId(TEXT("C3.AllGatesA"));
	const FName RingBId(TEXT("C3.AllGatesB"));

	void Refresh();

	TSharedPtr<FXWMapHighlights> Highlights()
	{
		UWorld* W = GWorld;
		AXWDemoPlayerController* PC = W ? Cast<AXWDemoPlayerController>(W->GetFirstPlayerController()) : nullptr;
		return PC ? PC->GetMapHighlightsPtr() : TSharedPtr<FXWMapHighlights>();
	}

	int32 Radius()
	{
		const FXWWorld* W = XWC3Court::World();
		const FUltimateDef* D = W ? XWUltimates::FindForPath(XWSequence::GetPathwayOf(*W, W->GetProtagonist())) : nullptr;
		return D ? D->Radius : 3;
	}

	/** 这一片行不行（同 `Check` 里的「整片」：不出地图、不进带子；第二片还要离第一片够远）；不行写原因键 */
	bool Whole(int32 Center, int32 Other, const TCHAR*& Why)
	{
		const FXWWorld* W = XWC3Court::World();
		Why = nullptr;
		if (!W || !W->GetGrid().IsValidIndex(Center)) { Why = TEXT("UI.AllGates.OffMap"); return false; }
		const int32 R = Radius();
		TArray<int32> Disk;
		W->GetGrid().GetSpiral(Center, R, Disk);
		if (Disk.Num() != 1 + 3 * R * (R + 1)) { Why = TEXT("UI.AllGates.OffMap"); return false; }
		for (int32 T : Disk) { if (!W->GetGrid().IsValidIndex(T) || W->GetMap().IsArenaTile(T)) { Why = TEXT("UI.AllGates.Band"); return false; } }
		if (Other != INDEX_NONE && W->GetGrid().GetDistance(Center, Other) <= 2 * R) { Why = TEXT("UI.AllGates.Overlap"); return false; }
		return true;
	}

	void Ring(FName Id, int32 Center, const FLinearColor& Col)
	{
		const FXWWorld* W = XWC3Court::World();
		TSharedPtr<FXWMapHighlights> H = Highlights();
		if (!W || !H.IsValid()) { return; }
		if (Center == INDEX_NONE || !W->GetGrid().IsValidIndex(Center)) { H->ClearRange(Id); return; }
		TArray<int32> Disk;
		W->GetGrid().GetSpiral(Center, Radius(), Disk);
		Disk.RemoveAll([W](int32 T) { return !W->GetGrid().IsValidIndex(T); });
		H->SetRange(Id, Disk, Col);
	}

	void ClearRings()
	{
		if (TSharedPtr<FXWMapHighlights> H = Highlights()) { H->ClearRange(RingId); H->ClearRange(RingAId); H->ClearRange(RingBId); }
	}

	FText NameOf(const FXWWorld& W, FNetNode N) { return N.IsSet() ? FText::FromString(XWNetwork::GetNodeName(W, N)) : FText::GetEmpty(); }

	/** 预览卡一边 */
	TSharedRef<SWidget> SideRows(const FXWWorld& W, const TCHAR* HeadKey, const XWUltimates::FSwapSide& S)
	{
		using namespace XWTheme;
		using namespace XWC3;
		FString Cities;
		for (FCityHandle C : S.Cities) { const FCity* P = W.GetCities().Find(C); if (P) { Cities += (Cities.IsEmpty() ? TEXT("") : TEXT(" · ")) + P->Name; } }
		FString Gods;
		for (FGodHandle G : S.Gods) { const FGod* P = W.GetGods().Find(G); if (P) { Gods += (Gods.IsEmpty() ? TEXT("") : TEXT(" · ")) + P->Name; } }
		TSharedRef<SVerticalBox> V = SNew(SVerticalBox)
			+ SVerticalBox::Slot().AutoHeight()[Label(XWText::Get(HeadKey), Kai(ESize::L, true), GodLight)]
			+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 2.f)[Label(XWTheme::Fmt(TEXT("UI.AllGates.LandSea"), TEXT("Land"), XWText::Int(S.Land), TEXT("Sea"), XWText::Int(S.Sea), TEXT("People"), XWText::Int(S.People)), Sans(ESize::S), XWTheme::Text, true, 320.f)];
		if (!Cities.IsEmpty()) { V->AddSlot().AutoHeight().Padding(0.f, 2.f)[Label(XWTheme::Fmt(TEXT("UI.AllGates.Cities"), TEXT("Names"), FText::FromString(Cities)), Sans(ESize::S), Cream, true, 320.f)]; }
		if (!Gods.IsEmpty()) { V->AddSlot().AutoHeight().Padding(0.f, 2.f)[Label(XWTheme::Fmt(TEXT("UI.AllGates.Gods"), TEXT("Names"), FText::FromString(Gods)), Sans(ESize::S), GodLight, true, 320.f)]; }
		return V;
	}

	void Fire()
	{
		const FXWWorld* W = XWC3Court::World();
		if (!W || TileA() == INDEX_NONE || TileB() == INDEX_NONE) { return; }
		XWUltimates::FSwapPreview P;
		XWUltimates::PreviewSwap(*W, W->GetProtagonist(), TileA(), TileB(), P);
		FXWCommand C;
		C.Verb = ECommandVerb::Ultimate;
		C.Actor = W->GetProtagonist();
		C.Tile = TileA();
		C.Tiles = { TileB() };
		const FCommandResult R = XWC3Court::Issue(C);
		UE_LOG(LogXW, Log, TEXT("[XW.UI] all gates %d <-> %d: %s %s"), C.Tile, C.Tiles[0], *R.Code, *R.Text);
		if (!R.bOk) { return; }
		const int32 A = C.Tile;
		XWC3Hud::PushFeed(XWText::Get(TEXT("UI.AllGates.FeedSwap")), A);   // 世界动向两条（U5）
		XWC3Hud::PushFeed(XWTheme::Fmt(TEXT("UI.AllGates.FeedGrievance"), TEXT("N"), XWText::Int(P.GrievanceCivs), TEXT("G"), XWText::Int(FMath::RoundToInt(P.Grievance))), INDEX_NONE);
		XWC3AllGates::Cancel();
	}

	/** 模式条的框（样张 30 .ustrip）：面板底、3px 墨框、内 2px 线、下沉投影 */
	class SStripFrame : public SCompoundWidget
	{
	public:
		SLATE_BEGIN_ARGS(SStripFrame) {}
			SLATE_DEFAULT_SLOT(FArguments, Content)
		SLATE_END_ARGS()
		void Construct(const FArguments& A) { ChildSlot.Padding(FMargin(26.f, 10.f))[A._Content.Widget]; }
		virtual int32 OnPaint(const FPaintArgs& Args, const FGeometry& Geo, const FSlateRect& Cull, FSlateWindowElementList& Out, int32 Layer, const FWidgetStyle& Style, bool bParentEnabled) const override
		{
			using namespace XWTheme;
			const FVector2f S = FVector2f(Geo.GetLocalSize());
			XWC3::PaintRect(Out, Layer, Geo, FVector2f(0.f, 10.f), S, Shadow);
			XWC3::PaintRect(Out, Layer + 1, Geo, FVector2f::ZeroVector, S, FLinearColor::FromSRGBColor(FColor(23, 19, 26, 235)));
			XWC3::PaintFrame(Out, Layer + 1, Geo, FVector2f::ZeroVector, S, Ink, 3.f, Line, 2.f);
			return SCompoundWidget::OnPaint(Args, Geo, Cull, Out, Layer + 2, Style, bParentEnabled);
		}
	};

	/** 模式条左边的紫色斜角标签（样张 30 .ustrip .rb：两头往里切 7%） */
	class SModeTag : public SCompoundWidget
	{
	public:
		SLATE_BEGIN_ARGS(SModeTag) {}
			SLATE_DEFAULT_SLOT(FArguments, Content)
		SLATE_END_ARGS()
		void Construct(const FArguments& A) { ChildSlot[SNew(SBox).HeightOverride(40.f).VAlign(VAlign_Center).Padding(FMargin(34.f, 0.f))[A._Content.Widget]]; }
		virtual int32 OnPaint(const FPaintArgs& Args, const FGeometry& Geo, const FSlateRect& Cull, FSlateWindowElementList& Out, int32 Layer, const FWidgetStyle& Style, bool bParentEnabled) const override
		{
			const FVector2f S = FVector2f(Geo.GetLocalSize());
			const float K = S.X * 0.07f;
			XWC3::PaintPolygon(Out, Layer, Geo, { FVector2f(0.f, 0.f), FVector2f(S.X, 0.f), FVector2f(S.X - K, S.Y * 0.5f), FVector2f(S.X, S.Y), FVector2f(0.f, S.Y), FVector2f(K, S.Y * 0.5f) },
				FLinearColor::FromSRGBColor(FColor(0x5a, 0x3f, 0xb0)));
			return SCompoundWidget::OnPaint(Args, Geo, Cull, Out, Layer + 1, Style, bParentEnabled);
		}
	};

	/** 一步：圆里写序号 + 步名；走过的暗紫实心、现在的亮紫实心、没到的空心细框（样张 30 .st） */
	TSharedRef<SWidget> StepChip(int32 N, const FText& Name, int32 Current)
	{
		using namespace XWTheme;
		using namespace XWC3;
		static const FSlateRoundedBoxBrush Done(FLinearColor::FromSRGBColor(FColor(0x4a, 0x3a, 0x7a)), 11.f, FLinearColor::FromSRGBColor(FColor(0x4a, 0x3a, 0x7a)), 1.5f);
		static const FSlateRoundedBoxBrush Now(FLinearColor::FromSRGBColor(FColor(0x7b, 0x5a, 0xe0)), 11.f, FLinearColor::FromSRGBColor(FColor(0x7b, 0x5a, 0xe0)), 1.5f);
		static const FSlateRoundedBoxBrush Todo(FLinearColor::Transparent, 11.f, FLinearColor::FromSRGBColor(FColor(0x5b, 0x4a, 0x3a)), 1.5f);
		const bool bDone = N < Current, bNow = N == Current;
		return SNew(SHorizontalBox)
			+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(0.f, 0.f, 6.f, 0.f)
			[
				SNew(SBox).WidthOverride(22.f).HeightOverride(22.f)
				[
					SNew(SBorder).BorderImage(bDone ? &Done : bNow ? &Now : &Todo).HAlign(HAlign_Center).VAlign(VAlign_Center).Padding(0.f)
					[Label(FText::AsNumber(N), Sans(ESize::ExtraSmall, true), bNow || bDone ? Cream : Dim)]
				]
			]
			+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)[Label(Name, Sans(ESize::L, bNow), bNow ? Cream : bDone ? XWTheme::Text : Dim)];
	}

	class SAllGates : public SCompoundWidget
	{
	public:
		SLATE_BEGIN_ARGS(SAllGates) {}
		SLATE_END_ARGS()
		static TWeakPtr<SAllGates>& Live() { static TWeakPtr<SAllGates> V; return V; }
		void Construct(const FArguments&)
		{
			ChildSlot
			[
				SNew(SOverlay).Visibility(EVisibility::SelfHitTestInvisible)
				+ SOverlay::Slot().HAlign(HAlign_Center).VAlign(VAlign_Top).Padding(FMargin(0.f, 120.f, 0.f, 0.f))[SAssignNew(Strip, SBox)]
				+ SOverlay::Slot().HAlign(HAlign_Right).VAlign(VAlign_Center).Padding(FMargin(0.f, 0.f, 120.f, 0.f))[SAssignNew(Card, SBox)]
			];
			Rebuild();
		}
		virtual bool SupportsKeyboardFocus() const override { return true; }
		virtual FReply OnKeyDown(const FGeometry& Geo, const FKeyEvent& E) override
		{
			if (E.GetKey() == EKeys::Escape) { XWC3AllGates::Cancel(); return FReply::Handled(); }
			if (E.GetKey() == EKeys::Enter && Step() == 3) { Fire(); return FReply::Handled(); }
			return FReply::Unhandled();
		}
		virtual void Tick(const FGeometry& Geo, const double Now, const float Dt) override
		{
			SCompoundWidget::Tick(Geo, Now, Dt);
			if (Step() == 3) { return; }
			TSharedPtr<FXWMapHighlights> H = Highlights();
			const int32 Hover = H.IsValid() ? H->Hover : INDEX_NONE;
			if (Hover == LastHover) { return; }
			LastHover = Hover;
			const TCHAR* Why = nullptr;
			const bool bOk = Hover != INDEX_NONE && Whole(Hover, Step() == 2 ? TileA() : INDEX_NONE, Why);
			Ring(RingId, Hover, bOk ? FLinearColor(0.61f, 0.48f, 0.94f, 0.45f) : FLinearColor(0.94f, 0.17f, 0.24f, 0.40f));
			HoverWhy = Hover == INDEX_NONE || bOk ? FText::GetEmpty() : XWText::Get(Why);
			Rebuild();
		}
		void Rebuild()
		{
			using namespace XWTheme;
			using namespace XWC3;
			// 模式条照样张 30 .ustrip：紫色斜角标签 + 三步（圆序号、短线连着）+ 取消提示，外框墨边（巡检 F4）
			FSlateFontInfo TagFont = Kai(ESize::ExtraLarge, true);
			TagFont.Size = 20;
			TagFont.LetterSpacing = 200;
			TSharedRef<SHorizontalBox> Steps = SNew(SHorizontalBox)
				+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(0.f, 0.f, 16.f, 0.f)[SNew(SModeTag)[Label(XWText::Get(TEXT("UI.Powers.AllGates")), TagFont, Cream)]];
			const TCHAR* Keys3[] = { TEXT("UI.AllGates.StepName1"), TEXT("UI.AllGates.StepName2"), TEXT("UI.AllGates.StepName3") };
			for (int32 I = 0; I < 3; ++I)
			{
				if (I > 0) { Steps->AddSlot().AutoWidth().VAlign(VAlign_Center).Padding(16.f, 0.f)[SNew(SBox).WidthOverride(30.f).HeightOverride(1.f)[SNew(SImage).Image(FCoreStyle::Get().GetBrush("WhiteBrush")).ColorAndOpacity(FSlateColor(FLinearColor::FromSRGBColor(FColor(0x5b, 0x4a, 0x3a))))]]; }
				Steps->AddSlot().AutoWidth().VAlign(VAlign_Center)[StepChip(I + 1, XWText::Get(Keys3[I]), Step())];
			}
			if (Step() < 3) { Steps->AddSlot().AutoWidth().VAlign(VAlign_Center).Padding(24.f, 0.f, 0.f, 0.f)[Label(XWText::Get(TEXT("UI.AllGates.CancelHint")), Sans(ESize::M), Dim)]; }
			TSharedRef<SVerticalBox> StripBox = SNew(SVerticalBox)
				+ SVerticalBox::Slot().AutoHeight()[SNew(SStripFrame)[Steps]];
			if (!HoverWhy.IsEmpty()) { StripBox->AddSlot().AutoHeight().HAlign(HAlign_Center).Padding(0.f, 6.f, 0.f, 0.f)[Label(HoverWhy, Sans(ESize::S, true), Bad)]; }
			Strip->SetContent(StripBox);
			Card->SetContent(Step() == 3 ? MakeCard() : MakeIntro());
		}
	private:
		TSharedPtr<SBox> Strip;
		TSharedPtr<SBox> Card;
		int32 LastHover = -2;
		FText HoverWhy;

		/** 选片时右边的说明卡（样张 11 万门归一；巡检 F3：放大招前要看得到花费与代价） */
		TSharedRef<SWidget> MakeIntro()
		{
			using namespace XWTheme;
			using namespace XWC3;
			const FXWWorld* W = XWC3Court::World();
			if (!W) { return SNullWidget::NullWidget; }
			const FUltimateDef* U = XWUltimates::FindForPath(XWSequence::GetPathwayOf(*W, W->GetProtagonist()));
			const int32 Cost = U ? FMath::RoundToInt(U->Cost) : 0;
			const int32 Radius = U ? U->Radius : 0;
			const int32 Have = FMath::RoundToInt(XWHoldings::Get(*W, FHolder::Treasury(XWC3Court::YogCiv()), EYieldType::Divinity));
			TSharedRef<SVerticalBox> V = SNew(SVerticalBox)
				+ SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Center)[RibbonTitle(XWText::Get(TEXT("UI.Powers.AllGates")), true)]
				+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 12.f, 0.f, 0.f)[Label(XWTheme::Fmt(TEXT("UI.AllGates.IntroRange"), TEXT("R"), XWText::Int(Radius)), Sans(ESize::M), XWTheme::Text, true, 320.f)]
				+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 6.f, 0.f, 0.f)[Label(XWText::Get(TEXT("UI.AllGates.IntroSwap")), Sans(ESize::M), XWTheme::Text, true, 320.f)]
				+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 12.f, 0.f, 4.f)[Label(XWText::Get(TEXT("UI.AllGates.Cost")), Kai(ESize::L, true), Gold)]
				+ SVerticalBox::Slot().AutoHeight()[Label(XWTheme::Fmt(TEXT("UI.AllGates.IntroCost"), TEXT("N"), XWText::Int(Cost), TEXT("Have"), XWText::Int(Have)), Sans(ESize::S), Have >= Cost ? GodLight : Bad, true, 320.f)]
				+ SVerticalBox::Slot().AutoHeight()[Label(XWText::Get(TEXT("UI.AllGates.IntroPrice")), Sans(ESize::S), Bad, true, 320.f)]
				+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 10.f, 0.f, 0.f)[Label(XWText::Get(TEXT("UI.AllGates.IntroUnstoppable")), Kai(ESize::M, true), GodText)];
			return SNew(SBox).WidthOverride(380.f)[SNew(SPanelC3).Kind(EPanel::God).bDash(true).Padding(FMargin(28.f, 36.f, 28.f, 34.f))[V]];   // 下边多留，不压角花
		}

		TSharedRef<SWidget> MakeCard()
		{
			using namespace XWTheme;
			using namespace XWC3;
			const FXWWorld* W = XWC3Court::World();
			XWUltimates::FSwapPreview P;
			if (!W || !XWUltimates::PreviewSwap(*W, W->GetProtagonist(), TileA(), TileB(), P)) { return SNullWidget::NullWidget; }
			const EUltimateResult R = XWUltimates::Check(*W, W->GetProtagonist(), TileA(), TileB());
			const bool bOk = R == EUltimateResult::Ok;
			const FText Why = bOk ? FText::GetEmpty() : XWText::Get(*(TEXT("UI.AllGates.Why.") + FString(GetUltimateResultId(R))));
			TSharedRef<SVerticalBox> V = SNew(SVerticalBox)
				+ SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Center)[RibbonTitle(XWText::Get(TEXT("UI.AllGates.Preview")), true)]
				+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 12.f, 0.f, 0.f)[SideRows(*W, TEXT("UI.AllGates.SideA"), P.A)]
				+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 10.f, 0.f, 0.f)[SideRows(*W, TEXT("UI.AllGates.SideB"), P.B)]
				+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 12.f, 0.f, 4.f)[Label(XWText::Get(TEXT("UI.AllGates.Cost")), Kai(ESize::L, true), Gold)]
				+ SVerticalBox::Slot().AutoHeight()[Label(XWTheme::Fmt(TEXT("UI.AllGates.CostDivinity"), TEXT("A"), XWText::Int(FMath::RoundToInt(P.DivinityBefore)), TEXT("B"), XWText::Int(FMath::RoundToInt(P.DivinityAfter))), Sans(ESize::S), GodLight)]
				+ SVerticalBox::Slot().AutoHeight()[Label(XWTheme::Fmt(TEXT("UI.AllGates.CostGrievance"), TEXT("N"), XWText::Int(P.GrievanceCivs), TEXT("G"), XWText::Int(FMath::RoundToInt(P.Grievance))), Sans(ESize::S), Bad, true, 320.f)];
			if (P.bMythic) { V->AddSlot().AutoHeight()[Label(XWText::Get(TEXT("UI.AllGates.Mythic")), Sans(ESize::S), GodText)]; }
			V->AddSlot().AutoHeight().Padding(0.f, 6.f, 0.f, 0.f)[Label(Why, Sans(ESize::S, true), Bad, true, 320.f)];
			V->AddSlot().AutoHeight().HAlign(HAlign_Center).Padding(0.f, 12.f, 0.f, 0.f)
			[
				SNew(SHorizontalBox)
				+ SHorizontalBox::Slot().AutoWidth().Padding(0.f, 0.f, 12.f, 0.f)[SNew(SButtonC3).Kind(EButton::Second).Width(140.f).Text(XWText::Get(TEXT("UI.AllGates.Redo"))).OnClicked(FSimpleDelegate::CreateLambda([]() { Step() = 1; TileA() = TileB() = INDEX_NONE; ClearRings(); Refresh(); }))]
				+ SHorizontalBox::Slot().AutoWidth()[SNew(SButtonC3).Kind(EButton::God).Width(160.f).Text(XWText::Get(TEXT("UI.AllGates.Fire"))).bEnabled(bOk).Why(Why).OnClicked(FSimpleDelegate::CreateStatic(&Fire))]
			];
			V->AddSlot().AutoHeight().HAlign(HAlign_Center).Padding(0.f, 8.f, 0.f, 0.f)[Keys({ { FText::FromString(TEXT("Enter")), XWText::Get(TEXT("UI.AllGates.Fire")) }, { FText::FromString(TEXT("Esc")), XWText::Get(TEXT("UI.AllGates.KeyCancel")) } })];
			return SNew(SBox).WidthOverride(380.f)[SNew(SPanelC3).Kind(EPanel::God).bDash(true).Padding(FMargin(22.f, 36.f, 22.f, 16.f))[V]];
		}
	};

	void Refresh() { if (TSharedPtr<SAllGates> S = SAllGates::Live().Pin()) { S->Rebuild(); } }
}

namespace XWC3AllGates
{
	using namespace XWC3AllGatesImpl;

	void Begin()
	{
		TSharedPtr<SXWLayerHost> Host = SXWLayerHost::Get(true);
		if (!Host.IsValid()) { return; }
		if (Active()) { Cancel(); }
		Active() = true;
		Step() = 1;
		TileA() = TileB() = INDEX_NONE;
		TSharedRef<SAllGates> S = SNew(SAllGates);
		SAllGates::Live() = S;
		Host->Push(SXWLayerHost::ELayer::Card, S, /*bDim*/ false);
	}

	bool IsActive() { return Active(); }

	void Cancel()
	{
		if (!Active()) { return; }
		Active() = false;
		ClearRings();
		if (TSharedPtr<SXWLayerHost> H = SXWLayerHost::Get(false)) { H->Pop(SXWLayerHost::ELayer::Card); }
		SAllGates::Live().Reset();
	}

	void OnMapClicked(int32 Tile)
	{
		if (!Active() || Step() == 3) { return; }
		const TCHAR* Why = nullptr;
		if (!Whole(Tile, Step() == 2 ? TileA() : INDEX_NONE, Why)) { return; }
		if (Step() == 1) { TileA() = Tile; Ring(RingAId, Tile, FLinearColor(0.78f, 0.70f, 1.0f, 0.30f)); Step() = 2; }
		else { TileB() = Tile; Ring(RingBId, Tile, FLinearColor(0.78f, 0.70f, 1.0f, 0.30f)); if (TSharedPtr<FXWMapHighlights> H = Highlights()) { H->ClearRange(RingId); } Step() = 3; }
		Refresh();
	}

	void DevOpen(int32 A, int32 B)
	{
		Begin();
		if (A != INDEX_NONE) { OnMapClicked(A); }
		if (B != INDEX_NONE) { OnMapClicked(B); }
	}
}
