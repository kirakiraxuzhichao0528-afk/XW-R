// Copyright Epic Games, Inc. All Rights Reserved.

#include "World/Obedience.h"

#include "Core/XWData.h"
#include "Core/XWParams.h"
#include "Core/XWText.h"
#include "Entity/Personality.h"
#include "World/Network.h"
#include "World/ProtagonistAbilities.h"
#include "World/XWWorld.h"

namespace XWObedience
{
namespace
{
	const TCHAR* DefFile = TEXT("Obedience.csv");

	TMap<ECommandVerb, float>& Dangers()
	{
		static TMap<ECommandVerb, float> Map;
		return Map;
	}

	void Load(TArray<FString>& OutErrors)
	{
		static const TArray<FString> Required = { TEXT("Verb"), TEXT("Danger") };
		FXWCsvTable T;
		TMap<ECommandVerb, float> Out;
		if (!XWData::LoadCsv(DefFile, Required, T, OutErrors)) { Dangers().Reset(); return; }
		const int32 VerbCol = T.FindColumn(TEXT("Verb")), DangerCol = T.FindColumn(TEXT("Danger"));
		for (int32 Row = 0; Row < T.Rows.Num(); ++Row)
		{
			ECommandVerb Verb;
			if (!XWData::FindEnumByName(T.Get(Row, VerbCol).TrimStartAndEnd(), &GetCommandVerbId, Verb)) { OutErrors.Add(T.Where(Row, TEXT("Verb")) + TEXT(" unknown command verb")); continue; }
			float Danger = 0.0f;
			if (!XWData::ParseFloat(T, Row, DangerCol, Danger, OutErrors)) { continue; }
			if (Out.Contains(Verb)) { OutErrors.Add(T.Where(Row, TEXT("Verb")) + TEXT(" duplicate")); continue; }
			Out.Add(Verb, Danger);
		}
		Dangers() = MoveTemp(Out);
	}

	FXWDataTableRegistrar GObedienceTable(TEXT("Obedience"), [](TArray<FString>& OutErrors) { Load(OutErrors); });

	const FObedienceParams& Params() { return XWParams::Get<FObedienceParams>(); }
}

float GetDanger(ECommandVerb Verb)
{
	const float* Danger = Dangers().Find(Verb);
	return Danger ? *Danger : -1.0f;
}

FObedienceVerdict Judge(const FXWWorld& World, FPersonHandle Actor, ECommandVerb Verb)
{
	FObedienceVerdict V;
	V.Danger = GetDanger(Verb);
	const FPerson* P = World.GetEntities().FindPerson(Actor);
	if (V.Danger < 0.0f || !P || P->bProtagonist || P->IsMonster() || !World.IsPlayerControlled(P->Civilization)) { V.Danger = FMath::Max(0.0f, V.Danger); return V; }

	const FObedienceParams& Pa = Params();
	const FNetNode Me = FNetNode::Of(Actor);
	const FPersonHandle Ruler = World.GetRulerOf(P->Civilization);
	const FPersonHandle Protagonist = XWProtagonist::FindProtagonist(World);
	const FCivilization* Civ = World.GetEntities().FindCivilization(P->Civilization);
	const float Loyalty = Ruler == Actor ? 100.0f : (Ruler.IsSet() ? XWNetwork::Get(World, Me, TEXT("Loyalty"), FNetNode::Of(Ruler)) : 0.0f);
	const float Trust = Protagonist.IsSet() ? XWNetwork::Get(World, Me, TEXT("Trust"), FNetNode::Of(Protagonist)) : 0.0f;
	const float Faith = Civ && Civ->PrimaryGod.IsSet() ? XWNetwork::Get(World, Me, TEXT("Faith"), FNetNode::Of(Civ->PrimaryGod)) : 0.0f;
	const float Willing = (Pa.LoyaltyWeight * Loyalty + Pa.TrustWeight * Trust + Pa.FaithWeight * Faith)
		* XWPersonality::GetTrait(P->Personality, EPersonalityTrait::Deference);
	V.Score = Willing - V.Danger;
	V.Answer = V.Score >= Pa.ObeyLine ? EObedience::Obey : V.Score >= Pa.BargainLine ? EObedience::Bargain : V.Score >= Pa.DelayLine ? EObedience::Delay : EObedience::Refuse;
	if (V.Answer == EObedience::Obey) { return V; }

	// 理由：本来够、是危险度拖下来的 → 太危险；否则取差得最多的那一项
	if (Willing >= Pa.ObeyLine) { V.Reason = TEXT("TooDangerous"); }
	else
	{
		const TPair<FName, float> Gaps[] = {
			{ TEXT("Disloyal"), Pa.LoyaltyWeight * (100.0f - Loyalty) },
			{ TEXT("Distrust"), Pa.TrustWeight * (100.0f - Trust) },
			{ TEXT("NoFaith"), Pa.FaithWeight * (100.0f - Faith) } };
		const TPair<FName, float>* Worst = &Gaps[0];
		for (const TPair<FName, float>& G : Gaps) { if (G.Value > Worst->Value) { Worst = &G; } }
		V.Reason = Worst->Key;
	}
	const FText Reason = XWText::Get(*(FString(TEXT("Obedience.Reason.")) + V.Reason.ToString()));
	V.Text = XWText::Fmt(V.Answer == EObedience::Refuse ? TEXT("Obedience.Refuse") : TEXT("Obedience.Delay"),
		TEXT("Name"), FText::FromString(P->Name), TEXT("Reason"), Reason);
	return V;
}

void NoteDisobeyed(FXWWorld& World, FPersonHandle Actor, const FObedienceVerdict& Verdict)
{
	const FPersonHandle Protagonist = XWProtagonist::FindProtagonist(World);
	if (!Protagonist.IsSet() || Verdict.Answer == EObedience::Obey) { return; }
	const FObedienceParams& Pa = Params();
	FRelationWriteOptions Options;
	Options.Reason = TEXT("Disobeyed");
	XWNetwork::Add(World, FNetNode::Of(Protagonist), TEXT("Trust"), FNetNode::Of(Actor),
		-(Verdict.Answer == EObedience::Refuse ? Pa.TrustLossOnRefuse : Pa.TrustLossOnDelay), Options);
}
}
