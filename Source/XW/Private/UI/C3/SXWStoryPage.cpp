// Copyright Epic Games, Inc. All Rights Reserved.

#include "UI/C3/SXWStoryPage.h"

#include "UI/C3/SXWLayerHost.h"
#include "UI/C3/XWC3Widgets.h"
#include "UI/C3/XWTheme.h"

#include "Brushes/SlateDynamicImageBrush.h"
#include "Core/XWText.h"
#include "Framework/Application/SlateApplication.h"
#include "Misc/Paths.h"
#include "Styling/CoreStyle.h"
#include "Widgets/Images/SImage.h"
#include "Widgets/Input/SButton.h"
#include "Widgets/Layout/SBorder.h"
#include "Widgets/Layout/SBox.h"
#include "Widgets/SBoxPanel.h"
#include "Widgets/SOverlay.h"

namespace XWC3StoryImpl
{
	using namespace XWTheme;
	using namespace XWC3;

	bool& Open() { static bool bValue = false; return bValue; }
	TFunction<void(int32)>& Choose() { static TFunction<void(int32)> V; return V; }
	FSimpleDelegate& Skip() { static FSimpleDelegate V; return V; }

	/** 剧情表写的图：有就读 `Content/XW/Text/Story/<路径>`，没有返回空，画剪影 */
	const FSlateBrush* StoryImage(const FString& Rel, const FVector2D& Size)
	{
		static TMap<FString, TUniquePtr<FSlateBrush>> Cache;
		if (Rel.IsEmpty()) { return nullptr; }
		if (const TUniquePtr<FSlateBrush>* Found = Cache.Find(Rel)) { return Found->Get(); }
		const FString File = FPaths::ConvertRelativePathToFull(FPaths::ProjectContentDir() / TEXT("XW/Text/Story") / Rel);
		TUniquePtr<FSlateBrush> Owned;
		if (FPaths::FileExists(File)) { Owned = MakeUnique<FSlateDynamicImageBrush>(FName(*File), Size); }
		FSlateBrush* B = Owned.Get();
		Cache.Add(Rel, MoveTemp(Owned));
		return B;
	}

	void Pick(int32 I) { const TFunction<void(int32)> F = Choose(); if (F) { F(I); } }
	void DoSkip() { const FSimpleDelegate D = Skip(); D.ExecuteIfBound(); }

	/** 段标胶囊（主线金、结局红） */
	TSharedRef<SWidget> SegTag(const FText& T, const FLinearColor& Col)
	{
		return SNew(SBorder).BorderImage(FCoreStyle::Get().GetBrush("WhiteBrush")).BorderBackgroundColor(FSlateColor(Col)).Padding(FMargin(10.f, 2.f))[Label(T, Sans(ESize::ExtraSmall, true), Ink)];
	}

	/** 一项选项：键帽数字 + 字；悬停左边紫竖条 */
	class SOptionRow : public SCompoundWidget
	{
	public:
		SLATE_BEGIN_ARGS(SOptionRow) {}
			SLATE_ARGUMENT(int32, Index)
			SLATE_ARGUMENT(FText, Text)
		SLATE_END_ARGS()
		void Construct(const FArguments& A)
		{
			const int32 I = A._Index;
			ChildSlot
			[
				SNew(SButton).ButtonStyle(&FCoreStyle::Get().GetWidgetStyle<FButtonStyle>("NoBorder")).ContentPadding(0.f)
				.OnClicked_Lambda([I]() { Pick(I); return FReply::Handled(); })
				[
					SNew(SOverlay)
					+ SOverlay::Slot().HAlign(HAlign_Left)
					[SNew(SBox).WidthOverride(3.f)[SNew(SImage).Image(FCoreStyle::Get().GetBrush("WhiteBrush")).ColorAndOpacity_Lambda([this]() { return FSlateColor(IsHovered() ? God : FLinearColor::Transparent); })]]
					+ SOverlay::Slot().Padding(FMargin(12.f, 5.f))
					[
						SNew(SHorizontalBox)
						+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(0.f, 0.f, 12.f, 0.f)
						[SNew(SBorder).BorderImage(FCoreStyle::Get().GetBrush("WhiteBrush")).BorderBackgroundColor(FSlateColor(Line3)).Padding(FMargin(8.f, 1.f))[Label(XWText::Int(I + 1), Sans(ESize::S, true), Cream)]]
						+ SHorizontalBox::Slot().FillWidth(1.f).VAlign(VAlign_Center)[Label(A._Text, Sans(ESize::B), Cream, true, 860.f)]
					]
				]
			];
		}
	};

	class SPage : public SCompoundWidget
	{
	public:
		SLATE_BEGIN_ARGS(SPage) {}
			SLATE_ARGUMENT(XWC3Story::FPageView, View)
		SLATE_END_ARGS()

		virtual bool SupportsKeyboardFocus() const override { return true; }
		virtual FReply OnKeyDown(const FGeometry&, const FKeyEvent& E) override
		{
			const FKey K = E.GetKey();
			if (K == EKeys::Enter || K == EKeys::SpaceBar) { if (NumOptions == 0) { Pick(-1); } return FReply::Handled(); }
			static const FKey Digits[] = { EKeys::One, EKeys::Two, EKeys::Three, EKeys::Four, EKeys::Five, EKeys::Six, EKeys::Seven, EKeys::Eight, EKeys::Nine };
			static const FKey Pad[] = { EKeys::NumPadOne, EKeys::NumPadTwo, EKeys::NumPadThree, EKeys::NumPadFour, EKeys::NumPadFive, EKeys::NumPadSix, EKeys::NumPadSeven, EKeys::NumPadEight, EKeys::NumPadNine };
			for (int32 I = 0; I < 9; ++I) { if ((K == Digits[I] || K == Pad[I]) && I < NumOptions) { Pick(I); return FReply::Handled(); } }
			return FReply::Unhandled();
		}

		void Construct(const FArguments& A)
		{
			const XWC3Story::FPageView& V = A._View;
			NumOptions = V.Options.Num();
			FSlateFontInfo WhoF = Kai(ESize::B, true);
			WhoF.LetterSpacing = 200;
			FSlateFontInfo BodyF = Kai(ESize::L);
			BodyF.Size = 19;

			// S4 文字框：名牌、段标与标题、正文、页数；S5 选项或主钮
			TSharedRef<SHorizontalBox> Head = SNew(SHorizontalBox);
			if (V.bMain) { Head->AddSlot().AutoWidth().VAlign(VAlign_Center).Padding(0.f, 0.f, 8.f, 0.f)[SegTag(XWText::Get(TEXT("UI.Story.Main")), Gold)]; }
			if (V.bEnding) { Head->AddSlot().AutoWidth().VAlign(VAlign_Center).Padding(0.f, 0.f, 8.f, 0.f)[SegTag(XWText::Get(TEXT("UI.Story.Ending")), Red)]; }
			Head->AddSlot().FillWidth(1.f).VAlign(VAlign_Center)[Label(V.Title, Sans(ESize::S), Dim)];
			Head->AddSlot().AutoWidth().VAlign(VAlign_Center)[Label(Fmt(TEXT("UI.Story.PageOf"), TEXT("N"), XWText::Int(V.Page), TEXT("M"), XWText::Int(V.Total)), Sans(ESize::S), Dim)];
			TSharedRef<SVerticalBox> Opts = SNew(SVerticalBox);
			for (int32 I = 0; I < V.Options.Num(); ++I) { Opts->AddSlot().AutoHeight().Padding(0.f, 2.f)[SNew(SOptionRow).Index(I).Text(V.Options[I])]; }
			// 底行：跳过（次钮）在主钮左边；页数单独留在页头，钮不再压字（实机试玩 P-03）
			TSharedRef<SHorizontalBox> Foot = SNew(SHorizontalBox);
			Foot->AddSlot().FillWidth(1.f)[SNullWidget::NullWidget];
			Foot->AddSlot().AutoWidth().VAlign(VAlign_Center)[SNew(SButtonC3).Kind(EButton::Second).Width(120.f).Text(XWText::Get(TEXT("UI.Story.Skip"))).OnClicked(FSimpleDelegate::CreateStatic(&DoSkip))];
			if (V.Options.Num() == 0)
			{
				Foot->AddSlot().AutoWidth().VAlign(VAlign_Center).Padding(14.f, 0.f, 0.f, 0.f)[SNew(SButtonC3).Kind(EButton::Main).Width(170.f).Text(V.Continue).OnClicked(FSimpleDelegate::CreateLambda([]() { Pick(-1); }))];
			}
			Opts->AddSlot().AutoHeight().Padding(0.f, V.Options.Num() > 0 ? 8.f : 0.f, 0.f, 0.f)[Foot];
			const FText Who = V.Speaker.IsEmpty() ? XWText::Get(TEXT("UI.Story.Narrator")) : V.Speaker;
			TSharedRef<SHorizontalBox> Inner = SNew(SHorizontalBox);
			if (V.bYog)
			{
				Inner->AddSlot().AutoWidth().VAlign(VAlign_Top).Padding(0.f, -6.f, 22.f, 0.f)[SNew(SBox).WidthOverride(90.f).HeightOverride(90.f)[SNew(SImage).Image(Image(TEXT("deco/yog")))]];
			}
			Inner->AddSlot().FillWidth(1.f)
			[
				SNew(SVerticalBox)
				+ SVerticalBox::Slot().AutoHeight()[Head]
				+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 8.f, 0.f, 10.f)[Label(V.Body, BodyF, Cream, true, V.bYog ? 920.f : 1020.f)]
				+ SVerticalBox::Slot().AutoHeight()[Opts]
			];
			TSharedRef<SWidget> Box = SNew(SOverlay)
				+ SOverlay::Slot().Padding(FMargin(0.f, 16.f, 0.f, 0.f))
				[
					SNew(SBorder).BorderImage(FCoreStyle::Get().GetBrush("WhiteBrush")).BorderBackgroundColor(FLinearColor::FromSRGBColor(FColor(0x5a, 0x3a, 0x9a))).Padding(2.f)
					[SNew(SBorder).BorderImage(FCoreStyle::Get().GetBrush("WhiteBrush")).BorderBackgroundColor(FLinearColor::FromSRGBColor(FColor(0x1a, 0x10, 0x22))).Padding(FMargin(26.f, 24.f, 30.f, 20.f))[Inner]]
				]
				+ SOverlay::Slot().HAlign(HAlign_Left).VAlign(VAlign_Top).Padding(FMargin(V.bYog ? 150.f : 30.f, 0.f, 0.f, 0.f))
				[
					SNew(SBox).HeightOverride(30.f).MinDesiredWidth(170.f)
					[SNew(SBorder).BorderImage(Ribbon(TEXT("ribbon/who"))).Padding(FMargin(22.f, 0.f)).VAlign(VAlign_Center).HAlign(HAlign_Center)[Label(Who, WhoF, Cream)]]
				];

			// S2 开场页的图 / S3 对话的立绘（犹格不出大立绘）
			TSharedRef<SWidget> Picture = SNullWidget::NullWidget;
			if (V.bOpening)
			{
				const FSlateBrush* B = StoryImage(V.Image, FVector2D(1200.f, 480.f));
				Picture = SNew(SBox).WidthOverride(1200.f).HeightOverride(480.f)
				[
					SNew(SBorder).BorderImage(FCoreStyle::Get().GetBrush("WhiteBrush")).BorderBackgroundColor(FSlateColor(Line)).Padding(1.f)
					[B ? StaticCastSharedRef<SWidget>(SNew(SImage).Image(B)) : StaticCastSharedRef<SWidget>(SNew(SImage).Image(FCoreStyle::Get().GetBrush("WhiteBrush")).ColorAndOpacity(FSlateColor(Ink2)))]
				];
			}
			else if (!V.bYog)
			{
				const FSlateBrush* B = StoryImage(V.Image, FVector2D(360.f, 480.f));
				Picture = B ? StaticCastSharedRef<SWidget>(SNew(SBox).WidthOverride(360.f).HeightOverride(480.f)[SNew(SImage).Image(B)]) : Portrait(TEXT("pframebig"), Dim, 360.f);
			}

			ChildSlot
			[
				SNew(SOverlay)
				+ SOverlay::Slot()[SNew(SImage).Image(FCoreStyle::Get().GetBrush("WhiteBrush")).ColorAndOpacity(FSlateColor(FLinearColor(0.02f, 0.015f, 0.03f, 1.f)))]
				+ SOverlay::Slot().HAlign(V.bOpening ? HAlign_Center : HAlign_Left).VAlign(VAlign_Top).Padding(FMargin(V.bOpening ? 0.f : 120.f, V.bOpening ? 70.f : 90.f, 0.f, 0.f))[Picture]
				+ SOverlay::Slot().HAlign(HAlign_Center).VAlign(VAlign_Bottom).Padding(FMargin(0.f, 0.f, 0.f, 60.f))[SNew(SBox).WidthOverride(1100.f)[Box]]
				+ SOverlay::Slot().HAlign(HAlign_Left).VAlign(VAlign_Bottom).Padding(FMargin(40.f, 0.f, 0.f, 20.f))
				[NumOptions > 0   // 有选项才写数字键；没选项时 Enter 就是主钮
					? Keys({ { XWText::Get(TEXT("UI.Story.KeyDigits")), XWText::Get(TEXT("UI.Story.KeyDigitsDo")) } })
					: Keys({ { FText::FromString(TEXT("Enter")), XWText::Get(TEXT("UI.Story.KeyContinue")) } })]
			];
		}
	private:
		int32 NumOptions = 0;
	};
}

namespace XWC3Story
{
	using namespace XWC3StoryImpl;

	void Show(const FPageView& View, TFunction<void(int32)> OnChoose, FSimpleDelegate OnSkip)
	{
		TSharedPtr<SXWLayerHost> Host = SXWLayerHost::Get(true);
		if (!Host.IsValid()) { return; }
		if (Open()) { Host->Pop(SXWLayerHost::ELayer::Modal); }
		Open() = true;
		Choose() = MoveTemp(OnChoose);
		Skip() = OnSkip;
		TSharedRef<SPage> P = SNew(SPage).View(View);
		Host->Push(SXWLayerHost::ELayer::Modal, P);
		FSlateApplication::Get().SetKeyboardFocus(P);
	}

	void Close()
	{
		if (!Open()) { return; }
		Open() = false;
		Choose() = nullptr;
		Skip().Unbind();
		if (TSharedPtr<SXWLayerHost> H = SXWLayerHost::Get(false)) { H->Pop(SXWLayerHost::ELayer::Modal); }
	}

	bool IsOpen() { return Open(); }
}
