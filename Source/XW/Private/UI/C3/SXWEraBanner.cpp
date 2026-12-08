// Copyright Epic Games, Inc. All Rights Reserved.

#include "UI/C3/SXWEraBanner.h"

#include "UI/C3/SXWLayerHost.h"
#include "UI/C3/XWC3Court.h"
#include "UI/C3/XWC3Portrait.h"
#include "UI/C3/XWC3Widgets.h"
#include "UI/C3/XWTheme.h"

#include "Core/XWParams.h"
#include "Core/XWText.h"
#include "Entity/EntityRegistry.h"
#include "Entity/PersonTypes.h"
#include "Entity/SequenceTable.h"
#include "Framework/Application/SlateApplication.h"
#include "Progress/ProgressTree.h"
#include "Styling/CoreStyle.h"
#include "Widgets/Images/SImage.h"
#include "Widgets/Input/SButton.h"
#include "Widgets/Layout/SBorder.h"
#include "Widgets/Layout/SBox.h"
#include "Rendering/DrawElements.h"
#include "Rendering/SlateRenderer.h"
#include "Widgets/SBoxPanel.h"
#include "Widgets/SLeafWidget.h"
#include "Widgets/SOverlay.h"
#include "World/CourtDay.h"
#include "World/Era.h"
#include "World/XWWorld.h"
#include "Game/XWGameLog.h"

namespace XWC3EraImpl
{
	using namespace XWTheme;
	using namespace XWC3;

	const FXWWorld* W() { return XWC3Court::World(); }
	TSet<int32>& Shown() { static TSet<int32> V; return V; }   // 这一局出过横幅的时代（界面自己记，不进存档）
	bool& Open() { static bool bValue = false; return bValue; }
	FSimpleDelegate& Closed() { static FSimpleDelegate V; return V; }

	FText EraName(EEra E) { return Fmt(TEXT("UI.Era.Name"), TEXT("Era"), FText::FromString(GetEraName(E))); }

	void Close()
	{
		if (!Open()) { return; }
		Open() = false;
		if (TSharedPtr<SXWLayerHost> H = SXWLayerHost::Get(false)) { H->Pop(SXWLayerHost::ELayer::Modal); }
		const FSimpleDelegate D = Closed();
		Closed().Unbind();
		D.ExecuteIfBound();
	}

	/** 中间一圈淡紫（规格 A：全屏压暗，中间一圈淡紫）：放射渐变，中心神紫、边缘透明，没有矩形边 */
	class SGlow : public SLeafWidget
	{
	public:
		SLATE_BEGIN_ARGS(SGlow) {}
		SLATE_END_ARGS()
		void Construct(const FArguments&) {}
		virtual FVector2D ComputeDesiredSize(float) const override { return FVector2D(1600.0, 900.0); }
		virtual int32 OnPaint(const FPaintArgs&, const FGeometry& Geo, const FSlateRect&, FSlateWindowElementList& Out, int32 Layer, const FWidgetStyle&, bool) const override
		{
			if (!FSlateApplication::IsInitialized()) { return Layer; }
			const FVector2f S = FVector2f(Geo.GetLocalSize());
			const FVector2f C = S * 0.5f;
			const FVector2f R(S.X * 0.42f, S.Y * 0.62f);   // 椭圆，横向铺开
			const FSlateResourceHandle Res = FSlateApplication::Get().GetRenderer()->GetResourceHandle(*FCoreStyle::Get().GetBrush("WhiteBrush"));
			const FSlateRenderTransform& Xf = Geo.GetAccumulatedRenderTransform();
			const FColor Mid = FLinearColor(God.R, God.G, God.B, 0.20f).ToFColor(true);
			const FColor Rim = FLinearColor(God.R, God.G, God.B, 0.f).ToFColor(true);
			constexpr int32 N = 64;
			TArray<FSlateVertex> Verts;
			TArray<SlateIndex> Indices;
			Verts.Add(FSlateVertex::Make<ESlateVertexRounding::Disabled>(Xf, C, FVector2f(0.5f, 0.5f), Mid));
			for (int32 I = 0; I < N; ++I)
			{
				const float A = 2.f * PI * I / N;
				Verts.Add(FSlateVertex::Make<ESlateVertexRounding::Disabled>(Xf, C + FVector2f(FMath::Cos(A) * R.X, FMath::Sin(A) * R.Y), FVector2f(0.5f, 0.5f), Rim));
				Indices.Add(0); Indices.Add((SlateIndex)(1 + I)); Indices.Add((SlateIndex)(1 + (I + 1) % N));
			}
			FSlateDrawElement::MakeCustomVerts(Out, Layer, Res, Verts, Indices, nullptr, 0, 0);
			return Layer;
		}
	};

	/** 胶囊读数（15 的 .pill） */
	TSharedRef<SWidget> Pill(const FText& T)
	{
		return SNew(SBorder).BorderImage(FCoreStyle::Get().GetBrush("WhiteBrush")).BorderBackgroundColor(FSlateColor(Panel2)).Padding(FMargin(18.f, 5.f))
			[Label(T, Sans(ESize::M, true), GoldLight)];
	}

	/** 一个人：头像框 + 名 + 阶（人死了框用暗色） */
	TSharedRef<SWidget> Herald(FPersonHandle Who, const FString& Name, bool bAlive, const FText& Rank)
	{
		return SNew(SBox).WidthOverride(150.f)
		[
			SNew(SVerticalBox)
			+ SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Center)[XWC3Portrait::Make(Who, bAlive ? TEXT("pframe") : TEXT("pframedim"), Dim, 80.f, !bAlive)]
			+ SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Center).Padding(0.f, 6.f, 0.f, 0.f)[Label(FText::FromString(Name), Kai(ESize::B, true), bAlive ? Cream : Dim)]
			+ SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Center)[Label(Rank, Sans(ESize::S), Dim)]
		];
	}

	class SBanner : public SCompoundWidget
	{
	public:
		SLATE_BEGIN_ARGS(SBanner) {}
			SLATE_ARGUMENT(EEra, Era)
		SLATE_END_ARGS()

		virtual bool SupportsKeyboardFocus() const override { return true; }
		virtual FReply OnKeyDown(const FGeometry&, const FKeyEvent& E) override
		{
			if (E.GetKey() == EKeys::Enter || E.GetKey() == EKeys::SpaceBar || E.GetKey() == EKeys::Escape) { Close(); return FReply::Handled(); }
			return FReply::Unhandled();
		}
		virtual FReply OnMouseButtonDown(const FGeometry&, const FPointerEvent& E) override
		{
			if (E.GetEffectingButton() == EKeys::LeftMouseButton) { Close(); return FReply::Handled(); }   // 左键空处
			return FReply::Handled();
		}

		void Construct(const FArguments& A)
		{
			const FXWWorld* Wd = W();
			const EEra Era = A._Era;
			XWEra::FEraArrival Arr;
			const bool bArr = Wd && XWEra::GetArrival(*Wd, Era, Arr);
			const int32 Entered = Wd ? Wd->Era.EnteredTurn[static_cast<int32>(Era)] : INDEX_NONE;
			const int32 Year = Wd && Entered != INDEX_NONE ? XWCourtDay::GetCalendarOfTurn(*Wd, Entered).Year : 1;

			// A6 让世界走进这个时代的人
			TSharedRef<SHorizontalBox> People = SNew(SHorizontalBox);
			const FText RankName = bArr && Arr.Rank != ESequenceRank::Num ? FText::FromString(GetSequenceRankName(Arr.Rank)) : FText::GetEmpty();
			if (Wd && Era != EEra::Ancient)
			{
				const TArray<FPersonHandle>& Reached = Wd->Era.Reached[static_cast<int32>(Era)];
				const int32 N = Era == EEra::Gods ? Reached.Num() : FMath::Min(Reached.Num(), XWParams::Get<FEraParams>().EntryCount);
				for (int32 I = 0; I < FMath::Min(N, 4); ++I)
				{
					const FPerson* P = Wd->GetEntities().FindPerson(Reached[I]);
					const FString Name = P ? P->Name : (Arr.Heralds.IsValidIndex(I) ? Arr.Heralds[I] : FString());
					if (Name.IsEmpty()) { continue; }
					People->AddSlot().AutoWidth().Padding(14.f, 0.f)[Herald(Reached[I], Name, P != nullptr, Era == EEra::Gods ? FText::FromString(GetSequenceRankName(ESequenceRank::QuasiGod)) : RankName)];
				}
			}
			const FText PeopleTitle = Era == EEra::Gods ? XWText::Get(TEXT("UI.Era.GodsTitle")) : Fmt(TEXT("UI.Era.FirstTitle"), TEXT("Rank"), RankName);

			// A7 下一个时代
			FText NextLine = XWText::Get(TEXT("UI.Era.Last"));
			EEra Next = EEra::Num;
			int32 Have = 0, Need = 0;
			const bool bNext = Wd && XWEra::GetNextProgress(*Wd, Next, Have, Need);
			if (bNext)
			{
				NextLine = Next == EEra::Gods
					? Fmt(TEXT("UI.Era.NextGods"), TEXT("Era"), EraName(Next), TEXT("N"), XWText::Int(FMath::Max(0, Need - Have)))
					: Fmt(TEXT("UI.Era.Next"), TEXT("Era"), EraName(Next), TEXT("N"), XWText::Int(FMath::Max(0, Need - Have)), TEXT("Rank"), FText::FromString(GetSequenceRankName(XWEra::GetEntryRank(Next))));
			}

			// A8 这个时代的星
			int32 Stars = 0;
			if (Wd) { for (const FProgressNode& Node : Wd->GetTrees().GetAllNodes()) { if (Node.Era == FName(GetEraId(Era))) { ++Stars; } } }

			const FString FlavorKey = FString(TEXT("UI.Era.Flavor.")) + GetEraId(Era);
			FSlateFontInfo Kind = Sans(ESize::L);
			Kind.LetterSpacing = 1000;
			FSlateFontInfo Big = Kai(ESize::Heading1, true);
			Big.Size = 84;
			Big.LetterSpacing = 260;
			FSlateFontInfo Flav = Kai(ESize::L);

			ChildSlot
			[
				SNew(SOverlay)
				+ SOverlay::Slot()[SNew(SImage).Image(FCoreStyle::Get().GetBrush("WhiteBrush")).ColorAndOpacity(FSlateColor(FLinearColor(0.02f, 0.01f, 0.03f, 0.88f)))]
				+ SOverlay::Slot()[SNew(SGlow).Visibility(EVisibility::HitTestInvisible)]
				+ SOverlay::Slot().HAlign(HAlign_Center).VAlign(VAlign_Center)
				[
					SNew(SVerticalBox)
					+ SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Center)[Label(XWText::Get(TEXT("UI.Era.Kind")), Kind, Dim)]
					+ SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Center).Padding(0.f, 12.f, 0.f, 0.f)[Label(EraName(Era), Big, Cream)]
					+ SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Center).Padding(0.f, 10.f, 0.f, 0.f)
					[SNew(SBox).Visibility(XWText::Has(*FlavorKey) ? EVisibility::Visible : EVisibility::Collapsed)[Label(XWText::Get(*FlavorKey), Flav, GodLight, true, 760.f)]]
					+ SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Center).Padding(0.f, 16.f, 0.f, 0.f)[Pill(Fmt(TEXT("UI.Era.Year"), TEXT("N"), XWText::Int(Year)))]
					+ SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Center).Padding(0.f, 30.f, 0.f, 10.f)
					[SNew(SBox).Visibility(Era != EEra::Ancient && People->NumSlots() > 0 ? EVisibility::Visible : EVisibility::Collapsed)[Label(PeopleTitle, Sans(ESize::S), Dim)]]   // 一个名字都没有（开发命令切时代）就不出标题
					+ SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Center)[People]
					+ SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Center).Padding(0.f, 24.f, 0.f, 0.f)[Label(NextLine, Sans(ESize::M), XWTheme::Text)]
					+ SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Center).Padding(0.f, 8.f, 0.f, 0.f)
					[
						SNew(SHorizontalBox)
						+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)[Label(Fmt(TEXT("UI.Era.Stars"), TEXT("N"), XWText::Int(Stars)), Sans(ESize::M), XWTheme::Text)]
						+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(10.f, 0.f, 0.f, 0.f)
						[SNew(SLink).Text(XWText::Get(TEXT("UI.Era.StarChart"))).Font(Sans(ESize::M)).OnClicked(FSimpleDelegate::CreateStatic(&XWC3Court::OpenStarChart))]
					]
					+ SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Center).Padding(0.f, 30.f, 0.f, 0.f)
					[SNew(SButtonC3).Kind(EButton::Main).Width(200.f).Text(XWText::Get(TEXT("UI.Era.Continue"))).OnClicked(FSimpleDelegate::CreateStatic(&Close))]
				]
				+ SOverlay::Slot().HAlign(HAlign_Left).VAlign(VAlign_Bottom).Padding(FMargin(40.f, 0.f, 0.f, 30.f))
				[Keys({ { FText::FromString(TEXT("Enter")), XWText::Get(TEXT("UI.Era.Continue")) } })]
			];
		}
	};

	void Push(EEra Era, FSimpleDelegate OnClosed)
	{
		TSharedPtr<SXWLayerHost> Host = SXWLayerHost::Get(true);
		if (!Host.IsValid()) { OnClosed.ExecuteIfBound(); return; }
		if (Open()) { Host->Pop(SXWLayerHost::ELayer::Modal); }
		Open() = true;
		Closed() = OnClosed;
		TSharedRef<SBanner> B = SNew(SBanner).Era(Era);
		Host->Push(SXWLayerHost::ELayer::Modal, B);
		FSlateApplication::Get().SetKeyboardFocus(B);
	}
}

namespace XWC3EraBanner
{
	using namespace XWC3EraImpl;

	bool IsDue(int32 Turn)
	{
		const FXWWorld* Wd = W();
		if (!Wd) { return false; }
		const EEra Era = XWEra::GetEra(*Wd);
		const int32 Entered = Wd->Era.EnteredTurn[static_cast<int32>(Era)];
		// 进新时代的那一年：结算里进的记的是这一年或刚翻到的下一年（进的回合就是现在）
		return Era != EEra::Ancient && !Shown().Contains(static_cast<int32>(Era)) && Entered != INDEX_NONE && (Entered == Turn || Entered == Turn + 1);
	}

	void Show(FSimpleDelegate OnClosed)
	{
		const FXWWorld* Wd = W();
		if (!Wd) { OnClosed.ExecuteIfBound(); return; }
		const EEra Era = XWEra::GetEra(*Wd);
		Shown().Add(static_cast<int32>(Era));
		Push(Era, OnClosed);
	}

	void ShowDev(const FString& Name)
	{
		const FXWWorld* Wd = W();
		if (!Wd) { return; }
		EEra Era = XWEra::GetEra(*Wd);
		for (int32 I = 0; I < static_cast<int32>(EEra::Num); ++I) { if (Name.Equals(GetEraId(static_cast<EEra>(I)), ESearchCase::IgnoreCase)) { Era = static_cast<EEra>(I); } }
		if (Wd->Era.EnteredTurn[static_cast<int32>(Era)] == INDEX_NONE) { UE_LOG(LogXW, Display, TEXT("[XW.UI] era %s not entered yet"), GetEraId(Era)); return; }
		Push(Era, FSimpleDelegate());
	}

	bool IsOpen() { return Open(); }
}
