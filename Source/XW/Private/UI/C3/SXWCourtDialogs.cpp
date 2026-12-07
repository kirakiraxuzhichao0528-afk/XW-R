// Copyright Epic Games, Inc. All Rights Reserved.

#include "UI/C3/SXWCourtDialogs.h"

#include "UI/C3/SXWCourtShell.h"
#include "UI/C3/SXWLayerHost.h"
#include "UI/C3/XWC3Court.h"
#include "UI/C3/XWC3Widgets.h"
#include "UI/C3/XWTheme.h"
#include "Core/XWParams.h"
#include "Core/XWText.h"
#include "Framework/Application/SlateApplication.h"
#include "Styling/CoreStyle.h"
#include "Widgets/Images/SImage.h"
#include "Widgets/Layout/SBorder.h"
#include "Widgets/Layout/SBox.h"
#include "Widgets/SBoxPanel.h"
#include "Widgets/SLeafWidget.h"
#include "Widgets/SOverlay.h"
#include "Widgets/Text/STextBlock.h"
#include "World/Commands.h"
#include "World/CourtDay.h"
#include "World/Documents.h"
#include "World/Edicts.h"
#include "World/Oracles.h"
#include "World/XWWorld.h"
#include "Game/XWGameLog.h"

namespace XWC3DialogsImpl
{
	const FSlateBrush* White() { return FCoreStyle::Get().GetBrush("WhiteBrush"); }
	// 进临世卡上写的祈愿数（第几次临世、几份）：横幅「已处理 N / 共 M」的分母照它，不把这回合开临世前就按默认结掉的算进去
	int32& EntryCourtNo() { static int32 V = INDEX_NONE; return V; }
	int32& EntryBook() { static int32 V = 0; return V; }

	/** 一个会接键的壳：Enter 走 OnEnter（Esc 交给层宿主按层关） */
	class SKeyed : public SCompoundWidget
	{
	public:
		SLATE_BEGIN_ARGS(SKeyed) {}
			SLATE_DEFAULT_SLOT(FArguments, Content)
			SLATE_EVENT(FSimpleDelegate, OnEnter)
		SLATE_END_ARGS()
		void Construct(const FArguments& A) { OnEnter = A._OnEnter; ChildSlot[A._Content.Widget]; }
		virtual FReply OnKeyDown(const FGeometry&, const FKeyEvent& E) override
		{
			if (E.GetKey() == EKeys::Enter && OnEnter.IsBound()) { OnEnter.Execute(); return FReply::Handled(); }
			return FReply::Unhandled();
		}
	private:
		FSimpleDelegate OnEnter;
	};

	/** 金边圆托里一个图标（E1 的读数） */
	TSharedRef<SWidget> Medallion(const FString& Icon, const FLinearColor& Tint, float Size = 70.f)
	{
		return SNew(SBox).WidthOverride(Size).HeightOverride(Size)
		[
			SNew(SOverlay)
			+ SOverlay::Slot()[SNew(SImage).Image(XWTheme::Image(TEXT("seal/medring")))]
			+ SOverlay::Slot().Padding(Size * 0.27f)[SNew(SImage).Image(XWTheme::Image(Icon)).ColorAndOpacity(FSlateColor(Tint))]
		];
	}

	/**
	 * 进入临世提醒的背景件（样张 01 的 .rays 与 .ring）：卡后一圈紫色放射光（每 15° 一道 4° 宽、alpha .10，由中心向外渐隐）
	 * 和一圈符文环（r 430 实线、r 405 虚线、八个方位各一个小符号，整体透明度 .35）。没有它卡后只有压暗的地图
	 */
	class SEntryHalo : public SLeafWidget
	{
	public:
		SLATE_BEGIN_ARGS(SEntryHalo) {}
		SLATE_END_ARGS()
		void Construct(const FArguments&) {}
		virtual FVector2D ComputeDesiredSize(float) const override { return FVector2D(1600.0, 900.0); }
		virtual int32 OnPaint(const FPaintArgs&, const FGeometry& Geo, const FSlateRect&, FSlateWindowElementList& Out, int32 Layer, const FWidgetStyle&, bool) const override
		{
			const FVector2f S = FVector2f(Geo.GetLocalSize());
			const float K = S.Y / 900.f;
			const FVector2f C = S * 0.5f;
			// 放射光：径向分 14 圈，内圈（r < 165）满 .10，到 r 551 渐隐到 0
			const int32 Rings = 14;
			for (int32 W = 0; W < 24; ++W)
			{
				const float A0 = FMath::DegreesToRadians(W * 15.f), A1 = FMath::DegreesToRadians(W * 15.f + 4.f);
				const FVector2f D0(FMath::Cos(A0), FMath::Sin(A0)), D1(FMath::Cos(A1), FMath::Sin(A1));
				for (int32 R = 0; R < Rings; ++R)
				{
					const float R0 = 551.f * R / Rings, R1 = 551.f * (R + 1) / Rings;
					const float Mid = (R0 + R1) * 0.5f;
					const float Alpha = 0.10f * FMath::Clamp(1.f - (Mid - 165.f) / (551.f - 165.f), 0.f, 1.f);
					if (Alpha <= 0.f) { continue; }
					XWC3::PaintPolygon(Out, Layer, Geo, { C + D0 * R0 * K, C + D0 * R1 * K, C + D1 * R1 * K, C + D1 * R0 * K }, XWTheme::God.CopyWithNewOpacity(Alpha));
				}
			}
			// 符文环
			const FLinearColor RingC = XWTheme::God.CopyWithNewOpacity(0.35f);
			TArray<FVector2f> Circle;
			for (int32 I = 0; I <= 128; ++I) { const float A = I * UE_TWO_PI / 128.f; Circle.Add(C + FVector2f(FMath::Cos(A), FMath::Sin(A)) * 430.f * K); }
			FSlateDrawElement::MakeLines(Out, Layer, Geo.ToPaintGeometry(), Circle, ESlateDrawEffect::None, RingC, true, 2.f);
			for (int32 I = 0; I < 108; ++I)   // 虚线圈：短段 3、空 12
			{
				const float A = I * UE_TWO_PI / 108.f;
				const float B = A + 3.f / 405.f;
				TArray<FVector2f> Dash = { C + FVector2f(FMath::Cos(A), FMath::Sin(A)) * 405.f * K, C + FVector2f(FMath::Cos(B), FMath::Sin(B)) * 405.f * K };
				FSlateDrawElement::MakeLines(Out, Layer, Geo.ToPaintGeometry(), Dash, ESlateDrawEffect::None, RingC, true, 1.f);
			}
			for (int32 I = 0; I < 8; ++I)   // 八个方位的小符号（字体里没有卢恩字母，用两三笔画出来）
			{
				const float A = I * UE_TWO_PI / 8.f - UE_HALF_PI;
				const FVector2f P = C + FVector2f(FMath::Cos(A), FMath::Sin(A)) * 418.f * K;
				const float H = 9.f * K;
				TArray<FVector2f> Stem = { P + FVector2f(0.f, -H), P + FVector2f(0.f, H) };
				TArray<FVector2f> Arm = (I % 2 == 0)
					? TArray<FVector2f>{ P + FVector2f(0.f, -H), P + FVector2f(H * 0.7f, -H * 0.3f), P + FVector2f(0.f, H * 0.2f) }
					: TArray<FVector2f>{ P + FVector2f(-H * 0.6f, -H * 0.5f), P + FVector2f(0.f, 0.f), P + FVector2f(H * 0.6f, -H * 0.5f) };
				FSlateDrawElement::MakeLines(Out, Layer, Geo.ToPaintGeometry(), Stem, ESlateDrawEffect::None, RingC, true, 1.6f);
				FSlateDrawElement::MakeLines(Out, Layer, Geo.ToPaintGeometry(), Arm, ESlateDrawEffect::None, RingC, true, 1.6f);
			}
			return Layer;
		}
	};

	/** 标题两侧的卷草（样张 01 .flour：80 × 22，一道线收成小卷、尾端小三角、外端红点）；bRight = 右边那一个（镜像） */
	class SFlourish : public SLeafWidget
	{
	public:
		SLATE_BEGIN_ARGS(SFlourish) : _bRight(false) {}
			SLATE_ARGUMENT(bool, bRight)
		SLATE_END_ARGS()
		void Construct(const FArguments& A) { bRight = A._bRight; }
		virtual FVector2D ComputeDesiredSize(float) const override { return FVector2D(80.0, 22.0); }
		virtual int32 OnPaint(const FPaintArgs&, const FGeometry& Geo, const FSlateRect&, FSlateWindowElementList& Out, int32 Layer, const FWidgetStyle&, bool) const override
		{
			auto P = [this](float X, float Y) { return FVector2f(bRight ? 80.f - X : X, Y); };
			const FPaintGeometry G = Geo.ToPaintGeometry();
			TArray<FVector2f> Line0 = { P(78.f, 11.f), P(26.f, 11.f) };
			FSlateDrawElement::MakeLines(Out, Layer, G, Line0, ESlateDrawEffect::None, XWTheme::Dim, true, 1.6f);
			FSlateDrawElement::MakeCubicBezierSpline(Out, Layer, G, P(26.f, 11.f), P(17.f, 11.f), P(14.f, 2.f), P(22.f, 2.f), 1.6f, ESlateDrawEffect::None, XWTheme::Dim);
			FSlateDrawElement::MakeCubicBezierSpline(Out, Layer, G, P(22.f, 2.f), P(30.f, 2.f), P(29.f, 11.f), P(21.f, 11.f), 1.6f, ESlateDrawEffect::None, XWTheme::Dim);
			TArray<FVector2f> Tri = { P(14.f, 11.f), P(8.f, 6.f), P(8.f, 16.f), P(14.f, 11.f) };
			FSlateDrawElement::MakeLines(Out, Layer, G, Tri, ESlateDrawEffect::None, XWTheme::Dim, true, 1.6f);
			TArray<FVector2f> Dot;
			for (int32 I = 0; I < 12; ++I) { const float A = I * UE_TWO_PI / 12.f; Dot.Add(P(6.f, 11.f) + FVector2f(FMath::Cos(A), FMath::Sin(A)) * 2.5f); }
			XWC3::PaintPolygon(Out, Layer, Geo, Dot, XWTheme::RedDeep);
			return Layer;
		}
	private:
		bool bRight = false;
	};

	/** 标题下的分隔（样张 01 .divider：360 × 18，两段线、正中红菱、两侧金点） */
	class SEntryDivider : public SLeafWidget
	{
	public:
		SLATE_BEGIN_ARGS(SEntryDivider) {}
		SLATE_END_ARGS()
		void Construct(const FArguments&) {}
		virtual FVector2D ComputeDesiredSize(float) const override { return FVector2D(360.0, 18.0); }
		virtual int32 OnPaint(const FPaintArgs&, const FGeometry& Geo, const FSlateRect&, FSlateWindowElementList& Out, int32 Layer, const FWidgetStyle&, bool) const override
		{
			const FLinearColor L = FLinearColor::FromSRGBColor(FColor(0x5b, 0x4a, 0x3a));
			XWC3::PaintRect(Out, Layer, Geo, FVector2f(10.f, 8.25f), FVector2f(140.f, 1.5f), L);
			XWC3::PaintRect(Out, Layer, Geo, FVector2f(210.f, 8.25f), FVector2f(140.f, 1.5f), L);
			XWC3::PaintPolygon(Out, Layer, Geo, { FVector2f(180.f, 1.f), FVector2f(188.f, 9.f), FVector2f(180.f, 17.f), FVector2f(172.f, 9.f) }, XWTheme::RedDeep);
			for (const float X : { 160.f, 200.f })
			{
				TArray<FVector2f> Dot;
				for (int32 I = 0; I < 12; ++I) { const float A = I * UE_TWO_PI / 12.f; Dot.Add(FVector2f(X, 9.f) + FVector2f(FMath::Cos(A), FMath::Sin(A)) * 2.5f); }
				XWC3::PaintPolygon(Out, Layer, Geo, Dot, XWTheme::Gold);
			}
			return Layer;
		}
	};

	/** 读数之间的小菱形（样张 01 .sep：10 × 10、#5b4a3a） */
	class SSepDiamond : public SLeafWidget
	{
	public:
		SLATE_BEGIN_ARGS(SSepDiamond) {}
		SLATE_END_ARGS()
		void Construct(const FArguments&) {}
		virtual FVector2D ComputeDesiredSize(float) const override { return FVector2D(10.0, 10.0); }
		virtual int32 OnPaint(const FPaintArgs&, const FGeometry& Geo, const FSlateRect&, FSlateWindowElementList& Out, int32 Layer, const FWidgetStyle&, bool) const override
		{
			XWC3::PaintPolygon(Out, Layer, Geo, { FVector2f(5.f, 0.f), FVector2f(10.f, 5.f), FVector2f(5.f, 10.f), FVector2f(0.f, 5.f) }, FLinearColor::FromSRGBColor(FColor(0x5b, 0x4a, 0x3a)));
			return Layer;
		}
	};

	/** 结束临世：散朝（指令 EndCourt），收起确认与外壳，出年份横幅 */
	void DoEnd()
	{
		FXWCommand C;
		C.Verb = ECommandVerb::EndCourt;
		const FCommandResult R = XWC3Court::Issue(C);
		UE_LOG(LogXW, Log, TEXT("[XW.UI] EndCourt: %s %s"), *R.Code, *R.Text);
		if (TSharedPtr<SXWLayerHost> H = SXWLayerHost::Get(false))
		{
			H->Pop(SXWLayerHost::ELayer::Modal);
			H->Pop(SXWLayerHost::ELayer::Page);
		}
		if (R.bOk) { XWC3CourtDialogs::ShowBanner(); }
	}

	/** E3：停 3 秒自己淡出，或左键、Enter、Esc、空格关（键吃掉，不漏给主界面去结束这一年） */
	class SBannerHost : public SCompoundWidget
	{
	public:
		SLATE_BEGIN_ARGS(SBannerHost) {}
			SLATE_DEFAULT_SLOT(FArguments, Content)
		SLATE_END_ARGS()
		void Construct(const FArguments& A) { ChildSlot[A._Content.Widget]; Born = FSlateApplication::Get().GetCurrentTime(); }
		virtual void Tick(const FGeometry& Geo, const double Now, const float Dt) override
		{
			SCompoundWidget::Tick(Geo, Now, Dt);
			const double Age = Now - Born;
			SetRenderOpacity(Age < 3.0 ? 1.f : FMath::Clamp(1.f - static_cast<float>(Age - 3.0) / 0.6f, 0.f, 1.f));
			if (Age > 3.6) { Close(); }
		}
		virtual FReply OnMouseButtonDown(const FGeometry&, const FPointerEvent& E) override
		{
			if (E.GetEffectingButton() == EKeys::LeftMouseButton) { Close(); return FReply::Handled(); }
			return FReply::Unhandled();
		}
		virtual FReply OnKeyDown(const FGeometry&, const FKeyEvent& E) override
		{
			if (E.GetKey() == EKeys::Enter || E.GetKey() == EKeys::Escape || E.GetKey() == EKeys::SpaceBar) { Close(); return FReply::Handled(); }
			return FReply::Unhandled();
		}
	private:
		double Born = 0.0;
		bool bClosed = false;
		void Close()
		{
			if (bClosed) { return; }
			bClosed = true;
			if (TSharedPtr<SXWLayerHost> H = SXWLayerHost::Get(false)) { H->Pop(SXWLayerHost::ELayer::Card); }
		}
	};
}

namespace XWC3CourtDialogs
{
	void ShowEntry()
	{
		using namespace XWTheme;
		using namespace XWC3;
		using namespace XWC3DialogsImpl;
		TSharedPtr<SXWLayerHost> Host = SXWLayerHost::Get(true);
		const FXWWorld* W = XWC3Court::World();
		if (!Host.IsValid() || !W) { return; }
		// 要开的是第几次：在临世里就是这一次，不在就是下一次
		const int32 No = XWCourtDay::IsInCourt(*W) ? W->Court.CourtNo : W->Court.CourtNo + 1;
		const FOracleCard* Card = XWOracles::GetCurrentCard(*W);
		const bool bDone = Card && Card->Status == EOracleCardStatus::Done;
		TArray<const FDocCase*> Book;
		XWC3Court::Book(Book);
		int32 Urgent = 0;
		for (const FDocCase* C : Book) { if (C->bSudden) { ++Urgent; } }
		EntryCourtNo() = No;
		EntryBook() = Book.Num();

		auto Reading = [](const TSharedRef<SWidget>& Icon, const FText& Value, const FLinearColor& VC, const FText& Name)
		{
			return SNew(SVerticalBox)
				+ SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Center)[Icon]
				+ SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Center).Padding(0.f, 14.f, 0.f, 0.f)[Label(Value, Kai(ESize::Heading3, true), VC)]
				+ SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Center).Padding(0.f, 4.f, 0.f, 0.f)[Label(Name, Sans(ESize::S), Dim)];
		};
		FSlateFontInfo TitleF = Kai(ESize::Heading1, true);
		TitleF.Size = 40.f;
		TitleF.LetterSpacing = 250;
		auto Enter = []()
		{
			if (TSharedPtr<SXWLayerHost> H = SXWLayerHost::Get(false)) { H->Pop(SXWLayerHost::ELayer::Card); }
			SXWCourtShell::Open(false);
		};
		auto Later = []() { if (TSharedPtr<SXWLayerHost> H = SXWLayerHost::Get(false)) { H->Pop(SXWLayerHost::ELayer::Card); } };

		TSharedRef<SWidget> Box = SNew(SBox).WidthOverride(596.f)
		[
			SNew(SPanelC3).bDash(true).Padding(FMargin(40.f, 86.f, 40.f, 30.f))
			[
				SNew(SVerticalBox)
				+ SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Center)   // 标题两侧卷草带红点（样张 01）
				[
					SNew(SHorizontalBox)
					+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(0.f, 0.f, 12.f, 0.f)[SNew(SFlourish)]
					+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)[Label(XWTheme::Fmt(TEXT("UI.Court.CourtNo"), TEXT("N"), XWText::Int(No)), TitleF, Cream)]
					+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(12.f, 0.f, 0.f, 0.f)[SNew(SFlourish).bRight(true)]
				]
				+ SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Center).Padding(0.f, 18.f, 0.f, 22.f)[SNew(SEntryDivider)]   // 菱形分隔：两段线、正中红菱、两侧金点
				+ SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Center)
				[
					SNew(SHorizontalBox)
					+ SHorizontalBox::Slot().AutoWidth()[SNew(SBox).WidthOverride(130.f)[Reading(Medallion(TEXT("menu/listen"), Red), Card ? XWText::Get(bDone ? TEXT("UI.Court.Done") : TEXT("UI.Court.NotDone")) : FText::FromString(TEXT("-")), bDone ? Gold : Bad, XWText::Get(TEXT("UI.Court.LastOracle")))]]
					+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Top).Padding(12.f, 30.f, 12.f, 0.f)[SNew(SSepDiamond)]
					+ SHorizontalBox::Slot().AutoWidth()[SNew(SBox).WidthOverride(130.f)[Reading(Medallion(TEXT("icon/g-docs"), Cream), XWText::Int(Book.Num()), Cream, XWText::Get(TEXT("UI.Court.Petitions")))]]
					+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Top).Padding(12.f, 30.f, 12.f, 0.f)[SNew(SSepDiamond)]
					+ SHorizontalBox::Slot().AutoWidth()[SNew(SBox).WidthOverride(130.f)[Reading(Medallion(TEXT("seal/wax"), FLinearColor::White), XWText::Int(Urgent), Urgent > 0 ? Bad : Cream, XWText::Get(TEXT("UI.Court.Urgent")))]]
				]
				+ SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Center).Padding(0.f, 30.f, 0.f, 0.f)
				[SNew(SButtonC3).Kind(EButton::FoldMain).Text(XWText::Get(TEXT("UI.Court.Enter"))).OnClicked(FSimpleDelegate::CreateLambda(Enter))]
				+ SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Center).Padding(0.f, 22.f, 0.f, 0.f)   // 拉开：红缎带的折尾往下伸约 10，间隔太小两钮会挤成一团
				[SNew(SButtonC3).Kind(EButton::FoldDark).Text(XWText::Get(TEXT("UI.Court.MapFirst"))).OnClicked(FSimpleDelegate::CreateLambda(Later))]
			]
		];
		Host->Push(SXWLayerHost::ELayer::Card,
			SNew(SKeyed).OnEnter(FSimpleDelegate::CreateLambda(Enter))
			[
				SNew(SOverlay)
				+ SOverlay::Slot()[SNew(SBorder).BorderImage(White()).BorderBackgroundColor(Dark)]
				+ SOverlay::Slot()[SNew(SEntryHalo).Visibility(EVisibility::HitTestInvisible)]   // 卡后一圈放射光与符文环
				+ SOverlay::Slot().HAlign(HAlign_Center).VAlign(VAlign_Center)
				[
					SNew(SOverlay)
					+ SOverlay::Slot().Padding(FMargin(0.f, 60.f, 0.f, 0.f))[Box]
					+ SOverlay::Slot().HAlign(HAlign_Center).VAlign(VAlign_Top)[Picture(TEXT("deco/emblem_open"), 150.f)]
				]
				+ SOverlay::Slot().HAlign(HAlign_Left).VAlign(VAlign_Bottom).Padding(FMargin(24.f, 0.f, 0.f, 18.f))
				[Keys({ { FText::FromString(TEXT("Enter")), XWText::Get(TEXT("UI.Court.Enter")) }, { FText::FromString(TEXT("Esc")), XWText::Get(TEXT("UI.Court.MapFirst")) } })]
			]);
	}

	void ShowEndConfirm()
	{
		using namespace XWTheme;
		using namespace XWC3;
		using namespace XWC3DialogsImpl;
		TSharedPtr<SXWLayerHost> Host = SXWLayerHost::Get(true);
		const FXWWorld* W = XWC3Court::World();
		if (!Host.IsValid() || !W || !XWCourtDay::IsInCourt(*W)) { return; }
		TArray<const FDocCase*> Book;
		XWC3Court::Book(Book);
		if (Book.Num() == 0) { DoEnd(); return; }   // 没有未处理的直接走横幅

		TSharedRef<SVerticalBox> Rows = SNew(SVerticalBox);
		constexpr int32 MaxRows = 5;
		for (int32 I = 0; I < Book.Num() && I < MaxRows; ++I)
		{
			const FDocCase& C = *Book[I];
			bool bBad = false;
			const FText Result = XWC3Court::IgnoreLine(C, bBad);
			Rows->AddSlot().AutoHeight().Padding(0.f, 0.f, 0.f, 8.f)
			[
				SNew(SBorder).BorderImage(White()).BorderBackgroundColor(Line2).Padding(1.5f)
				[
					SNew(SBorder).BorderImage(White()).BorderBackgroundColor(Ink2).Padding(FMargin(12.f, 0.f, 18.f, 0.f))
					[
						SNew(SBox).HeightOverride(66.f)
						[
							SNew(SHorizontalBox)
							+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(0.f, 0.f, 18.f, 0.f)[Medallion(TEXT("icon/") + XWC3Court::KindIcon(C), Cream, 44.f)]
							+ SHorizontalBox::Slot().FillWidth(0.42f).VAlign(VAlign_Center)
							[
								SNew(SVerticalBox)
								+ SVerticalBox::Slot().AutoHeight()[Label(XWC3Court::ShortName(C), Kai(ESize::ExtraLarge, true), Cream)]
								+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 2.f, 0.f, 0.f)[Label(XWC3Court::WhoAsks(C), Sans(ESize::ExtraSmall), Dim)]
							]
							+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(10.f, 0.f, 18.f, 0.f)[Label(FText::FromString(TEXT("\u2192")), Sans(ESize::B), Dim)]
							+ SHorizontalBox::Slot().FillWidth(0.58f).VAlign(VAlign_Center)[Label(Result, Sans(ESize::B), bBad ? Bad : Gold, true)]
						]
					]
				]
			];
		}
		if (Book.Num() > MaxRows) { Rows->AddSlot().AutoHeight().HAlign(HAlign_Center)[Label(XWTheme::Fmt(TEXT("UI.Court.MoreRows"), TEXT("N"), XWText::Int(Book.Num() - MaxRows)), Sans(ESize::S), Dim)]; }

		const FEdictParams& P = XWParams::Get<FEdictParams>();
		const int32 EdictsLeft = FMath::Max(0, P.CourtUses - W->Court.EdictsUsed);
		const int32 SummonsLeft = FMath::Max(0, P.SummonsPerCourt - W->Court.SummonsUsed);
		bool bStarEmpty = false;
		XWC3Court::NextStars(bStarEmpty);
		TSharedRef<SVerticalBox> Notes = SNew(SVerticalBox);
		if (EdictsLeft > 0 || SummonsLeft > 0)
		{
			Notes->AddSlot().AutoHeight().Padding(0.f, 2.f)[Label(XWTheme::Fmt(TEXT("UI.Court.UnusedVoid"), TEXT("Edicts"), XWText::Int(EdictsLeft), TEXT("Summons"), XWText::Int(SummonsLeft)), Sans(ESize::M), XWTheme::Text)];
		}
		if (bStarEmpty) { Notes->AddSlot().AutoHeight().Padding(0.f, 2.f)[Label(XWText::Get(TEXT("UI.Court.StarRule")), Sans(ESize::M), XWTheme::Text)]; }

		FSlateFontInfo TitleF = Kai(ESize::Heading2, true);
		TitleF.Size = 34.f;
		TitleF.LetterSpacing = 300;
		auto Cancel = []() { if (TSharedPtr<SXWLayerHost> H = SXWLayerHost::Get(false)) { H->Pop(SXWLayerHost::ELayer::Modal); } };
		Host->ShowModal(
			SNew(SKeyed).OnEnter(FSimpleDelegate::CreateLambda([]() { DoEnd(); }))
			[
				SNew(SOverlay)
				+ SOverlay::Slot().Padding(FMargin(0.f, 56.f, 0.f, 0.f))
				[
					SNew(SBox).WidthOverride(712.f)
					[
						SNew(SPanelC3).bDash(true).Padding(FMargin(44.f, 78.f, 44.f, 26.f))
						[
							SNew(SVerticalBox)
							+ SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Center)[Label(XWText::Get(TEXT("UI.Court.End")), TitleF, Cream)]
							+ SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Center).Padding(0.f, 10.f, 0.f, 16.f)[Label(XWTheme::Fmt(TEXT("UI.Court.EndLead"), TEXT("N"), XWText::Int(Book.Num())), Sans(ESize::L), Cream)]
							+ SVerticalBox::Slot().AutoHeight()[Rows]
							+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 10.f, 0.f, 0.f)[Notes]
							+ SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Center).Padding(0.f, 20.f, 0.f, 0.f)
							[
								SNew(SHorizontalBox)
								+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Top).Padding(0.f, 0.f, 20.f, 0.f)[SNew(SButtonC3).Kind(EButton::FoldDark).Width(220.f).Text(XWText::Get(TEXT("UI.Common.Cancel"))).OnClicked(FSimpleDelegate::CreateLambda(Cancel))]
								+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Top)[SNew(SButtonC3).Kind(EButton::FoldMain).Width(290.f).Text(XWText::Get(TEXT("UI.Common.Confirm"))).OnClicked(FSimpleDelegate::CreateLambda([]() { DoEnd(); }))]
							]
						]
					]
				]
				+ SOverlay::Slot().HAlign(HAlign_Center).VAlign(VAlign_Top)[Picture(TEXT("deco/emblem_closed"), 112.f)]
			]);
	}

	void ShowBanner()
	{
		using namespace XWTheme;
		using namespace XWC3;
		using namespace XWC3DialogsImpl;
		TSharedPtr<SXWLayerHost> Host = SXWLayerHost::Get(true);
		const FXWWorld* W = XWC3Court::World();
		if (!Host.IsValid() || !W) { return; }
		const int32 Year = XWCourtDay::GetYearBeforeCourt(*W) + 1;
		// 这次临世的祈愿：处理了几份 / 一共几份。临世占这一回合：这回合结的（处理了的 + 按默认走向结的）加上还开着、在册里的
		// （案的 Court 是开案那年在第几朝，不是在哪次临世里处理，不能拿来数）
		int32 Handled = 0, Total = 0;
		const FCivilizationHandle Civ = XWC3Court::YogCiv();
		const int32 Turn = W->GetCurrentTurn();
		int32 StillOpen = 0;
		for (const FDocCase& C : W->Documents.Cases)
		{
			if (C.Civ != Civ || C.bWithheld) { continue; }
			if (C.IsOpen() || C.ClosedTurn == Turn) { ++Total; }
			if (C.IsOpen()) { ++StillOpen; }
			if (C.Status == ECaseStatus::Decided && C.ClosedTurn == Turn) { ++Handled; }
		}
		if (EntryCourtNo() == W->Court.CourtNo) { Total = FMath::Max(EntryBook(), Handled + StillOpen); }   // 走过进临世卡：分母是进来时册里的份数（临世里新递上来的也算）
		const FOracleCard* Card = XWOracles::GetCurrentCard(*W);
		const bool bDone = Card && Card->Status == EOracleCardStatus::Done;

		// 读数格（样张 09 .chip）：名字是正文色，数字金色粗体
		auto Read = [](const FString& Icon, const FText& Name, const FText& Value, const FText& Tail, const FLinearColor& ValueC)
		{
			FSlateFontInfo VF = Sans(ESize::Heading3, true);
			return SNew(SBorder).BorderImage(White()).BorderBackgroundColor(Ink).Padding(1.5f)
			[
				SNew(SBorder).BorderImage(White()).BorderBackgroundColor(FLinearColor::FromSRGBColor(FColor(0x0e, 0x0a, 0x11)).CopyWithNewOpacity(0.92f)).Padding(FMargin(10.f, 6.f, 20.f, 6.f))
				[
					SNew(SHorizontalBox)
					+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(0.f, 0.f, 10.f, 0.f)[Medallion(Icon, Gold, 38.f)]
					+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(0.f, 0.f, 8.f, 0.f)[Label(Name, Sans(ESize::L), XWTheme::Text)]
					+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)[Label(Value, VF, ValueC)]
					+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(4.f, 0.f, 0.f, 0.f)[Label(Tail, Sans(ESize::L), XWTheme::Text)]
				]
			];
		};
		FSlateFontInfo BigF = Kai(ESize::Heading1, true);
		BigF.Size = 52.f;
		BigF.LetterSpacing = 320;
		FSlateFontInfo SubF = Kai(ESize::ExtraLarge);
		SubF.LetterSpacing = 220;
		Host->Push(SXWLayerHost::ELayer::Card,
			SNew(SBannerHost)
			[
				SNew(SOverlay)
				+ SOverlay::Slot()[SNew(SBorder).BorderImage(White()).BorderBackgroundColor(FLinearColor(0.031f, 0.02f, 0.039f, 0.35f))]   // 左键哪里都关；压一层薄暗（样张 09 rgba(8,5,10,.35)），横幅下的亮地块、城名牌不抢字
				+ SOverlay::Slot().HAlign(HAlign_Center).VAlign(VAlign_Center).Padding(FMargin(0.f, 0.f, 0.f, 120.f))
				[
					SNew(SVerticalBox)
					+ SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Center)
					[
						SNew(SBox).WidthOverride(736.f).HeightOverride(124.f)
						[
							SNew(SBorder).BorderImage(Image(TEXT("ribbon/banner"))).Padding(FMargin(0.f, 0.f, 0.f, 18.f)).HAlign(HAlign_Center).VAlign(VAlign_Center)   // 字落在正面中线（不垫底边字顶会越过上细线）
							[Label(XWTheme::Fmt(TEXT("UI.Court.YearN"), TEXT("N"), XWText::Int(Year)), BigF, Cream)]
						]
					]
					+ SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Center).Padding(0.f, 10.f, 0.f, 18.f)   // 副标题：正文色、垫暗底（几乎不透明：压在亮地块、地图城名牌上都看得清，同下面的读数格）
					[
						SNew(SBorder).BorderImage(White()).BorderBackgroundColor(FLinearColor(0.031f, 0.02f, 0.039f, 0.94f)).Padding(FMargin(22.f, 4.f))
						[Label(XWText::Get(TEXT("UI.Court.CourtOver")), SubF, XWTheme::Text)]
					]
					+ SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Center)
					[
						SNew(SHorizontalBox)
						+ SHorizontalBox::Slot().AutoWidth().Padding(8.f, 0.f)[Read(TEXT("icon/g-docs"), XWText::Get(TEXT("UI.Court.BannerHandledL")), XWText::Int(Handled), FText::FromString(FString(TEXT("/ ")) + XWText::Int(Total).ToString()), Gold)]
						+ SHorizontalBox::Slot().AutoWidth().Padding(8.f, 0.f)[Read(TEXT("icon/g-secret"), XWText::Get(TEXT("UI.Court.BannerEdictsL")), XWText::Int(W->Court.EdictsUsed), FText::GetEmpty(), Gold)]
						+ SHorizontalBox::Slot().AutoWidth().Padding(8.f, 0.f)[Read(TEXT("icon/g-summon"), XWText::Get(TEXT("UI.Court.BannerSummonsL")), XWText::Int(W->Court.SummonsUsed), FText::GetEmpty(), Gold)]
						+ SHorizontalBox::Slot().AutoWidth().Padding(8.f, 0.f)[Read(TEXT("menu/listen"), XWText::Get(TEXT("UI.Court.BannerOracleL")), XWText::Get(bDone ? TEXT("UI.Court.Done") : TEXT("UI.Court.OracleActive")), FText::GetEmpty(), bDone ? Gold : Dim)]
					]
				]
				+ SOverlay::Slot().HAlign(HAlign_Left).VAlign(VAlign_Bottom).Padding(FMargin(24.f, 0.f, 0.f, 18.f))
				[Keys({ { XWText::Get(TEXT("UI.Key.Left")), XWText::Get(TEXT("UI.Court.CloseBanner")) } })]
			]);
	}
}
