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

