// Copyright Epic Games, Inc. All Rights Reserved.

#include "UI/SXWBargainCard.h"

#include "UI/XWStyle.h"
#include "UI/XWWidgets.h"

#include "Entity/CivilizationTypes.h"
#include "Entity/EntityRegistry.h"
#include "Entity/PersonTypes.h"
#include "World/Commands.h"
#include "World/Obedience.h"
#include "World/XWWorld.h"
#include "Core/XWText.h"

#include "Widgets/Layout/SBorder.h"
#include "Widgets/Layout/SBox.h"
#include "Widgets/SBoxPanel.h"
#include "Widgets/SOverlay.h"
#include "Widgets/Text/STextBlock.h"
#include "World/Family.h"

void XWBargainCard::Build(const FXWWorld& World, FPersonHandle Person, FXWBargainCardData& Out)
{
	Out = FXWBargainCardData();
	const FPendingBargain* B = World.PendingBargains.Find(Person);
	const FPerson* P = World.GetEntities().FindPerson(Person);
	if (!B || !P || B->Turn != World.GetCurrentTurn()) { return; }
	Out.bValid = true;
	Out.Person = Person;
	FXWCommand Original;
	FString Error;
	const FString Order = XWCommand::FromJson(World, B->Command, Original, Error) ? FString(GetCommandVerbName(Original.Verb)) : FString(TEXT("?"));
	Out.Title = XWText::Fmt(TEXT("Bargain.Title"), TEXT("Name"), FText::FromString(XWFamily::GetDisplayName(World, Person)), TEXT("Order"), FText::FromString(Order));
	Out.Text = B->Text;
	const FCivilization* Civ = World.GetEntities().FindCivilization(P->Civilization);
	for (const FBargainTerm& T : B->Terms)
	{
		switch (T.Kind)
		{
		case EBargainTerm::Reward:
			Out.Terms.Add(XWText::Fmt(TEXT("Bargain.TermReward"), TEXT("Divinity"), XWText::Num(T.Divinity), TEXT("Have"), XWText::Num(Civ ? XWHoldings::Get(World, FHolder::Treasury(P->Civilization), EYieldType::Divinity) : 0.0f)));
			break;
		case EBargainTerm::Companion:
		{
			const FPerson* C = World.GetEntities().FindPerson(T.Companion);
			Out.Terms.Add(XWText::Fmt(TEXT("Bargain.TermCompanion"), TEXT("Name"), FText::FromString(C ? C->Name : FString(TEXT("?")))));
			break;
		}
		case EBargainTerm::Favor:   Out.Terms.Add(XWText::Str(TEXT("Bargain.TermFavor"))); break;
		case EBargainTerm::Promise: Out.Terms.Add(XWText::Str(TEXT("Bargain.TermPromise"))); break;
		case EBargainTerm::Gift:    Out.Terms.Add(XWText::Fmt(TEXT("Bargain.TermGift"), TEXT("Name"), FText::FromString(XWObedience::GetGiftName(World, T)))); break;
		default: break;
		}
	}
	FXWCommand Answer;   // 答应得了吗：照指令层的检查（付得起、原指令还做得了）
	Answer.Verb = ECommandVerb::AnswerBargain;
	Answer.Source = ECommandSource::Player;
	Answer.Issuer = World.GetKingOf(P->Civilization);
	Answer.Target = Person;
	Answer.bFlag = true;
	const FCommandResult Check = XWCommand::Check(World, Answer);
	Out.bCanAccept = Check.bOk;
	Out.AcceptReason = Check.bOk ? FString() : Check.Text;
}

FPersonHandle XWBargainCard::FindPending(const FXWWorld& World, FCivilizationHandle Civ)
{
	FPersonHandle Best;
	for (const TPair<FPersonHandle, FPendingBargain>& Pair : World.PendingBargains)
	{
		const FPerson* P = World.GetEntities().FindPerson(Pair.Key);
		if (!P || P->Civilization != Civ || Pair.Value.Turn != World.GetCurrentTurn()) { continue; }
		if (!Best.IsSet() || Pair.Key.Index < Best.Index) { Best = Pair.Key; }   // 句柄序 —— 一次一张
	}
	return Best;
}

void SXWBargainCard::Construct(const FArguments& InArgs)
{
	DataGetter = InArgs._DataGetter;
	OnAnswer = InArgs._OnAnswer;
	TFunction<const FXWBargainCardData*()> Get = DataGetter;
	auto Text = [Get](TFunction<FString(const FXWBargainCardData&)> F) { return [Get, F]() { const FXWBargainCardData* D = Get ? Get() : nullptr; return FText::FromString(D && D->bValid ? F(*D) : FString()); }; };

	ChildSlot
	[
		SNew(SOverlay)
		+ SOverlay::Slot()
		[
			SNew(SBorder).BorderImage(FXWStyle::Get().GetBrush(FXWStyle::BrushDim))
		]
		+ SOverlay::Slot().HAlign(HAlign_Center).VAlign(VAlign_Center)
		[
			SNew(SBox)
			.WidthOverride(560.0f)
			[
				SNew(SXWPanel)
				.Padding(FMargin(32.0f, 24.0f))
				[
					SNew(SVerticalBox)
					+ SVerticalBox::Slot().AutoHeight()
					[
						SNew(STextBlock).Text_Lambda(Text([](const FXWBargainCardData& D) { return D.Title; })).Font(FXWStyle::Font(EXWFontSize::Title, true)).ColorAndOpacity(XWColors::GoldHi).AutoWrapText(true)
					]
					+ SVerticalBox::Slot().AutoHeight().Padding(0.0f, 10.0f) [ XWMakeDivider() ]
					+ SVerticalBox::Slot().AutoHeight()
					[
						SNew(STextBlock).Text_Lambda(Text([](const FXWBargainCardData& D) { return D.Text; })).Font(FXWStyle::Font(EXWFontSize::Body)).ColorAndOpacity(XWColors::Paper).AutoWrapText(true)
					]
					+ SVerticalBox::Slot().AutoHeight().Padding(0.0f, 12.0f, 0.0f, 0.0f)
					[
						SNew(STextBlock).Text(XWText::Get(TEXT("Bargain.TermsHead"))).Font(FXWStyle::Font(EXWFontSize::Caption, true)).ColorAndOpacity(XWColors::Gold)
					]
					+ SVerticalBox::Slot().AutoHeight().Padding(8.0f, 4.0f, 0.0f, 0.0f)
					[
						SNew(STextBlock).Text_Lambda(Text([](const FXWBargainCardData& D) { return FString::Join(D.Terms, TEXT("\n")); })).Font(FXWStyle::Font(EXWFontSize::Caption)).ColorAndOpacity(XWColors::Paper).AutoWrapText(true)
					]
					+ SVerticalBox::Slot().AutoHeight().Padding(0.0f, 18.0f, 0.0f, 0.0f).HAlign(HAlign_Center)
					[
						SNew(SHorizontalBox)
						+ SHorizontalBox::Slot().AutoWidth().Padding(0.0f, 0.0f, 12.0f, 0.0f)
						[
							SNew(SXWButton).Kind(EXWButtonKind::Primary).Text(XWText::Get(TEXT("Bargain.Accept")))
							.IsEnabled_Lambda([Get]() { const FXWBargainCardData* D = Get ? Get() : nullptr; return D && D->bValid && D->bCanAccept; })
							.DisabledReason_Lambda([Get]() { const FXWBargainCardData* D = Get ? Get() : nullptr; return FText::FromString(D ? D->AcceptReason : FString()); })
							.OnClicked_Lambda([this]() { OnAnswer.ExecuteIfBound(true); })
						]
						+ SHorizontalBox::Slot().AutoWidth()
						[
							SNew(SXWButton).Kind(EXWButtonKind::Secondary).Text(XWText::Get(TEXT("Bargain.Decline")))
							.OnClicked_Lambda([this]() { OnAnswer.ExecuteIfBound(false); })
						]
					]
				]
			]
		]
	];
}
