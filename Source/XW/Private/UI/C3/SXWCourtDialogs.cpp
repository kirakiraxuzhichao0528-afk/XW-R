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
#include "Widgets/SOverlay.h"
#include "Widgets/Text/STextBlock.h"
#include "World/Commands.h"
#include "World/CourtDay.h"
#include "World/Documents.h"
#include "World/Edicts.h"
#include "World/Oracles.h"
#include "World/XWWorld.h"

namespace XWC3DialogsImpl
{
	const FSlateBrush* White() { return FCoreStyle::Get().GetBrush("WhiteBrush"); }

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

	/** 结束临世：散朝（指令 EndCourt），收起确认与外壳，出年份横幅 */
	void DoEnd()
	{
		FXWCommand C;
		C.Verb = ECommandVerb::EndCourt;
		const FCommandResult R = XWC3Court::Issue(C);
		UE_LOG(LogTemp, Log, TEXT("[XW.UI] EndCourt: %s %s"), *R.Code, *R.Text);
		if (TSharedPtr<SXWLayerHost> H = SXWLayerHost::Get(false))
		{
			H->Pop(SXWLayerHost::ELayer::Modal);
			H->Pop(SXWLayerHost::ELayer::Page);
		}
		if (R.bOk) { XWC3CourtDialogs::ShowBanner(); }
	}

	/** E3：停 3 秒自己淡出，或左键关 */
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
			SetRenderOpacity(Age < 3.0 ? 1.f : FMath::Clamp(1.f - (float)(Age - 3.0) / 0.6f, 0.f, 1.f));
			if (Age > 3.6) { Close(); }
		}
		virtual FReply OnMouseButtonDown(const FGeometry&, const FPointerEvent& E) override
		{
			if (E.GetEffectingButton() == EKeys::LeftMouseButton) { Close(); return FReply::Handled(); }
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

		auto Reading = [](const TSharedRef<SWidget>& Icon, const FText& Value, const FLinearColor& VC, const FText& Name)
		{
			return SNew(SVerticalBox)
				+ SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Center)[Icon]
				+ SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Center).Padding(0.f, 14.f, 0.f, 0.f)[Label(Value, Kai(ESize::H3, true), VC)]
				+ SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Center).Padding(0.f, 4.f, 0.f, 0.f)[Label(Name, Sans(ESize::S), Dim)];
		};
		FSlateFontInfo TitleF = Kai(ESize::H1, true);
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
				+ SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Center)[Label(XWTheme::Fmt(TEXT("UI.Court.CourtNo"), TEXT("N"), XWText::Int(No)), TitleF, Cream)]
				+ SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Center).Padding(0.f, 22.f, 0.f, 26.f)[SNew(SBox).WidthOverride(340.f).HeightOverride(1.f)[SNew(SImage).Image(White()).ColorAndOpacity(FSlateColor(FLinearColor::FromSRGBColor(FColor(0x5b, 0x4a, 0x3a))))]]
				+ SVerticalBox::Slot().AutoHeight()
				[
					SNew(SHorizontalBox)
					+ SHorizontalBox::Slot().FillWidth(1.f)[Reading(Medallion(TEXT("menu/listen"), Red), Card ? XWText::Get(bDone ? TEXT("UI.Court.Done") : TEXT("UI.Court.NotDone")) : FText::FromString(TEXT("-")), bDone ? Gold : Bad, XWText::Get(TEXT("UI.Court.LastOracle")))]
					+ SHorizontalBox::Slot().FillWidth(1.f)[Reading(Medallion(TEXT("icon/g-docs"), Cream), XWText::Int(Book.Num()), Cream, XWText::Get(TEXT("UI.Court.Petitions")))]
					+ SHorizontalBox::Slot().FillWidth(1.f)[Reading(Medallion(TEXT("seal/wax"), FLinearColor::White), XWText::Int(Urgent), Urgent > 0 ? Bad : Cream, XWText::Get(TEXT("UI.Court.Urgent")))]
				]
				+ SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Center).Padding(0.f, 30.f, 0.f, 0.f)
				[SNew(SButtonC3).Kind(EButton::FoldMain).Text(XWText::Get(TEXT("UI.Court.Enter"))).OnClicked(FSimpleDelegate::CreateLambda(Enter))]
				+ SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Center).Padding(0.f, 6.f, 0.f, 0.f)
				[SNew(SButtonC3).Kind(EButton::FoldDark).Text(XWText::Get(TEXT("UI.Court.MapFirst"))).OnClicked(FSimpleDelegate::CreateLambda(Later))]
			]
		];
		Host->Push(SXWLayerHost::ELayer::Card,
			SNew(SKeyed).OnEnter(FSimpleDelegate::CreateLambda(Enter))
			[
				SNew(SOverlay)
				+ SOverlay::Slot()[SNew(SBorder).BorderImage(White()).BorderBackgroundColor(Dark)]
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
								+ SVerticalBox::Slot().AutoHeight()[Label(XWC3Court::ShortName(C), Kai(ESize::XL, true), Cream)]
								+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 2.f, 0.f, 0.f)[Label(XWC3Court::WhoAsks(C), Sans(ESize::XS), Dim)]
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

		FSlateFontInfo TitleF = Kai(ESize::H2, true);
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
		for (const FDocCase& C : W->Documents.Cases)
		{
			if (C.Civ != Civ || C.bWithheld) { continue; }
			if (C.IsOpen() || C.ClosedTurn == Turn) { ++Total; }
			if (C.Status == ECaseStatus::Decided && C.ClosedTurn == Turn) { ++Handled; }
		}
		const FOracleCard* Card = XWOracles::GetCurrentCard(*W);
		const bool bDone = Card && Card->Status == EOracleCardStatus::Done;

		auto Read = [](const FString& Icon, const FText& InText)
		{
			return SNew(SBorder).BorderImage(White()).BorderBackgroundColor(Ink).Padding(1.5f)
			[
				SNew(SBorder).BorderImage(White()).BorderBackgroundColor(XWTheme::Panel).Padding(FMargin(12.f, 8.f, 18.f, 8.f))
				[
					SNew(SHorizontalBox)
					+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(0.f, 0.f, 10.f, 0.f)[Medallion(Icon, Gold, 34.f)]
					+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)[Label(InText, Sans(ESize::L), Cream)]
				]
			];
		};
		FSlateFontInfo BigF = Kai(ESize::H1, true);
		BigF.Size = 52.f;
		BigF.LetterSpacing = 320;
		FSlateFontInfo SubF = Kai(ESize::XL);
		SubF.LetterSpacing = 220;
		Host->Push(SXWLayerHost::ELayer::Card,
			SNew(SBannerHost)
			[
				SNew(SOverlay)
				+ SOverlay::Slot()[SNew(SBorder).BorderImage(White()).BorderBackgroundColor(FLinearColor::Transparent)]   // 左键哪里都关
				+ SOverlay::Slot().HAlign(HAlign_Center).VAlign(VAlign_Center).Padding(FMargin(0.f, 0.f, 0.f, 120.f))
				[
					SNew(SVerticalBox)
					+ SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Center)
					[
						SNew(SBox).WidthOverride(736.f).HeightOverride(124.f)
						[
							SNew(SBorder).BorderImage(Image(TEXT("ribbon/banner"))).Padding(FMargin(0.f, 0.f, 0.f, 28.f)).HAlign(HAlign_Center).VAlign(VAlign_Center)
							[Label(XWTheme::Fmt(TEXT("UI.Court.YearN"), TEXT("N"), XWText::Int(Year)), BigF, Cream)]
						]
					]
					+ SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Center).Padding(0.f, 10.f, 0.f, 18.f)[Label(XWText::Get(TEXT("UI.Court.CourtOver")), SubF, Dim)]
					+ SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Center)
					[
						SNew(SHorizontalBox)
						+ SHorizontalBox::Slot().AutoWidth().Padding(8.f, 0.f)[Read(TEXT("icon/g-docs"), XWTheme::Fmt(TEXT("UI.Court.BannerHandled"), TEXT("N"), XWText::Int(Handled), TEXT("Total"), XWText::Int(Total)))]
						+ SHorizontalBox::Slot().AutoWidth().Padding(8.f, 0.f)[Read(TEXT("icon/g-secret"), XWTheme::Fmt(TEXT("UI.Court.BannerEdicts"), TEXT("N"), XWText::Int(W->Court.EdictsUsed)))]
						+ SHorizontalBox::Slot().AutoWidth().Padding(8.f, 0.f)[Read(TEXT("icon/g-summon"), XWTheme::Fmt(TEXT("UI.Court.BannerSummons"), TEXT("N"), XWText::Int(W->Court.SummonsUsed)))]
						+ SHorizontalBox::Slot().AutoWidth().Padding(8.f, 0.f)[Read(TEXT("menu/listen"), XWTheme::Fmt(TEXT("UI.Court.BannerOracle"), TEXT("State"), XWText::Get(bDone ? TEXT("UI.Court.Done") : TEXT("UI.Court.OracleActive"))))]
					]
				]
				+ SOverlay::Slot().HAlign(HAlign_Left).VAlign(VAlign_Bottom).Padding(FMargin(24.f, 0.f, 0.f, 18.f))
				[Keys({ { XWText::Get(TEXT("UI.Key.Left")), XWText::Get(TEXT("UI.Court.CloseBanner")) } })]
			]);
	}
}
