// Copyright Epic Games, Inc. All Rights Reserved.

#include "UI/C3/SXWPetitionPaper.h"

#include "UI/C3/SXWLayerHost.h"
#include "UI/C3/XWC3Court.h"
#include "UI/C3/XWC3Widgets.h"
#include "UI/C3/XWTheme.h"

#include "Core/XWText.h"
#include "Styling/CoreStyle.h"
#include "Widgets/Images/SImage.h"
#include "Widgets/Input/SButton.h"
#include "Widgets/Layout/SBox.h"
#include "Widgets/Layout/SScrollBox.h"
#include "Widgets/SBoxPanel.h"
#include "Widgets/SOverlay.h"
#include "World/Documents.h"
#include "World/Family.h"
#include "World/Memorials.h"
#include "World/Offices.h"
#include "World/YogAbilities.h"
#include "World/XWWorld.h"
#include "Game/XWGameLog.h"

namespace XWC3Petition
{
	void Show(int32 Thread)
	{
		using namespace XWTheme;
		using namespace XWC3;
		TSharedPtr<SXWLayerHost> Host = SXWLayerHost::Get(true);
		const FXWWorld* W = XWC3Court::World();
		const FDocCase* Case = W ? XWDocs::FindCase(*W, Thread) : nullptr;
		if (!Host.IsValid() || !Case) { UE_LOG(LogXW, Warning, TEXT("[XW.UI] petition %d not found"), Thread); return; }

		auto Sep = []() { return SNew(SBox).HeightOverride(1.f)[SNew(SImage).Image(FCoreStyle::Get().GetBrush("WhiteBrush")).ColorAndOpacity(FSlateColor(Line2))]; };
		auto Who = [W](FPersonHandle P)
		{
			const FOfficeDef* O = P.IsSet() ? XWOffices::GetOffice(*W, P) : nullptr;
			FString S = P.IsSet() ? XWFamily::GetDisplayName(*W, P) : XWText::Get(TEXT("UI.Court.Nobody")).ToString();
			if (O) { S += TEXT(" · ") + XWText::Get(*(TEXT("Offices.") + O->Id.ToString() + TEXT(".Name"))).ToString(); }
			return FText::FromString(S);
		};
		TSharedRef<SVerticalBox> Body = SNew(SVerticalBox);
		// 一卷里的奏章：按先后一本一段；看过心声的人下一行紫色心声
		FPersonHandle Prev;   // 同一人接连几本只在第一本前写「呈报人」
		for (int32 Id : Case->Memorials)
		{
			const FMemorial* M = XWMemorials::Find(*W, Id);
			if (!M) { continue; }
			const bool bNewAuthor = !Prev.IsSet() || M->Author != Prev;
			Prev = M->Author;
			if (bNewAuthor) { Body->AddSlot().AutoHeight().Padding(0.f, 6.f, 0.f, 2.f)[Label(XWTheme::Fmt(TEXT("UI.Memorials.ReporterLine"), TEXT("Who"), Who(M->Author)), Sans(ESize::S), Dim)]; }
			Body->AddSlot().AutoHeight()[Label(FText::FromString(XWMemorials::RenderSaid(*W, *M)), Sans(ESize::L), XWTheme::Text, true, 620.f)];
			if (XWYogAbilities::IsRevealed(*W, M->Author))
			{
				Body->AddSlot().AutoHeight().Padding(0.f, 4.f, 0.f, 0.f)
				[Label(XWTheme::Fmt(TEXT("UI.Memorials.Inner"), TEXT("Text"), FText::FromString(XWMemorials::RenderInner(*W, *M))), XWTheme::VoiceFont(XWTheme::ESize::M), God, true, 620.f)];
			}
		}
		// 内殿执事长那一段、负责人与建议
		if (const FDocument* B = Case->Brief != INDEX_NONE ? XWDocs::Find(*W, Case->Brief) : nullptr)
		{
			Body->AddSlot().AutoHeight().Padding(0.f, 12.f, 0.f, 8.f)[Sep()];
			Body->AddSlot().AutoHeight()[Label(XWText::Get(TEXT("UI.Memorials.Brief")), Sans(ESize::S), Dim)];
			Body->AddSlot().AutoHeight().Padding(0.f, 2.f, 0.f, 0.f)[Label(FText::FromString(XWDocs::RenderSaid(*W, *B)), Sans(ESize::L), XWTheme::Text, true, 620.f)];
		}
		Body->AddSlot().AutoHeight().Padding(0.f, 12.f, 0.f, 8.f)[Sep()];
		const FText Owner = Case->Owner.IsSet() ? Who(Case->Owner) : XWText::Get(TEXT("UI.Memorials.Nobody"));
		Body->AddSlot().AutoHeight()[Label(FText::FromString(XWText::Get(TEXT("UI.Memorials.Owner")).ToString() + TEXT("  ") + Owner.ToString()), Sans(ESize::M), Cream)];
		if (!Case->Suggest.IsNone())
		{
			Body->AddSlot().AutoHeight().Padding(0.f, 4.f, 0.f, 0.f)
			[Label(XWTheme::Fmt(XWOffices::GetHead(*W, XWC3Court::YogCiv(), FName(TEXT("Inst.Chamberlain"))).IsSet() ? TEXT("UI.Memorials.Suggest") : TEXT("UI.Memorials.SuggestYog"), TEXT("Act"), XWText::Get(*(TEXT("CaseActions.") + Case->Suggest.ToString() + TEXT(".Name")))), Sans(ESize::M), Gold)];
		}

		const FText Subject = XWC3Court::SubjectName(*Case);
		const FText Title = Subject.IsEmpty() ? XWC3Court::ShortName(*Case) : FText::FromString(XWC3Court::ShortName(*Case).ToString() + TEXT(" · ") + Subject.ToString());
		auto Close = []() { if (TSharedPtr<SXWLayerHost> H = SXWLayerHost::Get(false)) { H->Pop(SXWLayerHost::ELayer::Card); } };
		Host->Push(SXWLayerHost::ELayer::Card,
			SNew(SOverlay)
			+ SOverlay::Slot()[SNew(SButton).ButtonStyle(&FCoreStyle::Get().GetWidgetStyle<FButtonStyle>("NoBorder")).OnClicked_Lambda([Close]() { Close(); return FReply::Handled(); })]   // 点别处关
			+ SOverlay::Slot().HAlign(HAlign_Center).VAlign(VAlign_Center)
			[
				SNew(SBox).WidthOverride(720.f).MaxDesiredHeight(760.f)
				[
					SNew(SPanelC3).Title(Title).bDash(true).Padding(FMargin(40.f, 46.f, 40.f, 20.f))
					[
						SNew(SVerticalBox)
						+ SVerticalBox::Slot().FillHeight(1.f)[SNew(SScrollBox) + SScrollBox::Slot()[Body]]
						+ SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Center).Padding(0.f, 16.f, 0.f, 0.f)
						[SNew(SButtonC3).Kind(EButton::Second).Text(XWText::Get(TEXT("UI.Memorials.Close"))).OnClicked(FSimpleDelegate::CreateLambda(Close))]
					]
				]
			]);
	}
}
