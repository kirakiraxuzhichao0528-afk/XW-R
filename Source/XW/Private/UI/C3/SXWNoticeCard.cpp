// Copyright Epic Games, Inc. All Rights Reserved.

#include "UI/C3/SXWNoticeCard.h"

#include "UI/C3/SXWLayerHost.h"
#include "UI/C3/XWC3Widgets.h"
#include "UI/C3/XWTheme.h"

#include "Core/XWText.h"
#include "Engine/World.h"
#include "Framework/Application/SlateApplication.h"
#include "Game/XWDemoPlayerController.h"
#include "Styling/CoreStyle.h"
#include "UI/XWNoticeText.h"
#include "Widgets/Images/SImage.h"
#include "Widgets/Layout/SBox.h"
#include "Widgets/Layout/SScrollBox.h"
#include "Widgets/SBoxPanel.h"
#include "Widgets/SOverlay.h"

namespace XWC3NoticeImpl
{
	using namespace XWTheme;
	using namespace XWC3;

	bool& Open() { static bool bValue = false; return bValue; }
	FSimpleDelegate& OnClose() { static FSimpleDelegate V; return V; }

	void Dismiss()
	{
		const FSimpleDelegate D = OnClose();
		D.ExecuteIfBound();
	}

	class SCard : public SCompoundWidget
	{
	public:
		SLATE_BEGIN_ARGS(SCard) {}
			SLATE_ARGUMENT(FText, Title)
			SLATE_ARGUMENT(FText, Body)
			SLATE_ARGUMENT(int32, Index)
			SLATE_ARGUMENT(int32, Total)
		SLATE_END_ARGS()

		virtual bool SupportsKeyboardFocus() const override { return true; }
		virtual FReply OnKeyDown(const FGeometry&, const FKeyEvent& E) override
		{
			if (E.GetKey() == EKeys::Enter || E.GetKey() == EKeys::Escape) { Dismiss(); return FReply::Handled(); }
			return FReply::Unhandled();
		}

		void Construct(const FArguments& A)
		{
			FSlateFontInfo BodyF = Sans(ESize::B);
			const FText Count = A._Total > 1 ? Fmt(TEXT("UI.Notice.Count"), TEXT("I"), XWText::Int(A._Index), TEXT("N"), XWText::Int(A._Total)) : FText::GetEmpty();
			ChildSlot
			[
				SNew(SOverlay)
				+ SOverlay::Slot()[SNew(SImage).Image(FCoreStyle::Get().GetBrush("WhiteBrush")).ColorAndOpacity(FSlateColor(Dark))]
				+ SOverlay::Slot().HAlign(HAlign_Center).VAlign(VAlign_Center)
				[
					SNew(SBox).WidthOverride(560.f).MaxDesiredHeight(420.f)
					[
						SNew(SPanelC3).Title(A._Title).Padding(FMargin(34.f, 50.f, 34.f, 18.f))
						[
							SNew(SVerticalBox)
							+ SVerticalBox::Slot().FillHeight(1.f)
							[SNew(SScrollBox) + SScrollBox::Slot().HAlign(HAlign_Center)[Label(A._Body, BodyF, XWTheme::Text, true, 480.f)]]
							+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 18.f, 0.f, 0.f)
							[
								SNew(SHorizontalBox)
								+ SHorizontalBox::Slot().FillWidth(1.f).VAlign(VAlign_Center)[Label(Count, Sans(ESize::ExtraSmall), Dim)]
								+ SHorizontalBox::Slot().AutoWidth()[SNew(SButtonC3).Kind(EButton::Second).Width(140.f).Text(XWText::Get(TEXT("UI.Notice.Close"))).OnClicked(FSimpleDelegate::CreateStatic(&Dismiss))]
							]
						]
					]
				]
				+ SOverlay::Slot().HAlign(HAlign_Left).VAlign(VAlign_Bottom).Padding(FMargin(40.f, 0.f, 0.f, 30.f))
				[Keys({ { FText::FromString(TEXT("Enter")), XWText::Get(TEXT("UI.Notice.Close")) } })]
			];
		}
	};
}

namespace XWC3Notice
{
	using namespace XWC3NoticeImpl;

	void Show(const FText& Title, const FText& Body, int32 Index, int32 Total, FSimpleDelegate InOnClose)
	{
		TSharedPtr<SXWLayerHost> Host = SXWLayerHost::Get(true);
		if (!Host.IsValid()) { InOnClose.ExecuteIfBound(); return; }
		if (Open()) { Host->Pop(SXWLayerHost::ELayer::Modal); }
		Open() = true;
		OnClose() = InOnClose;
		TSharedRef<SCard> C = SNew(SCard).Title(Title).Body(Body).Index(Index).Total(Total);
		Host->Push(SXWLayerHost::ELayer::Modal, C);
		FSlateApplication::Get().SetKeyboardFocus(C);
	}

	void Close()
	{
		if (!Open()) { return; }
		Open() = false;
		OnClose().Unbind();
		if (TSharedPtr<SXWLayerHost> H = SXWLayerHost::Get(false)) { H->Pop(SXWLayerHost::ELayer::Modal); }
	}

	bool IsOpen() { return Open(); }

	void ShowDev(const FString& NoticeId)
	{
		UWorld* Wd = GWorld;
		AXWDemoPlayerController* PC = Wd ? Cast<AXWDemoPlayerController>(Wd->GetFirstPlayerController()) : nullptr;
		if (!PC) { return; }
		FXWNoticeArgs Args;   // 演示值（占位符照名字填）
		Args.Subject = TEXT("Subject");
		Args.Other = TEXT("Other");
		Args.Count = 3;
		Args.Amount = 120.f;
		PC->ShowNotice(NoticeId, Args);
	}

	void ShowStoryDev(const FString& StoryId)
	{
		UWorld* Wd = GWorld;
		if (AXWDemoPlayerController* PC = Wd ? Cast<AXWDemoPlayerController>(Wd->GetFirstPlayerController()) : nullptr) { PC->PlayStory(StoryId, FStoryBinding(), true); }
	}
}
