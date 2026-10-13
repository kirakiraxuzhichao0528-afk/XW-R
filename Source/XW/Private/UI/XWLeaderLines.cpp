// Copyright Epic Games, Inc. All Rights Reserved.

#include "UI/XWLeaderLines.h"

#include "Core/XWData.h"
#include "Entity/CivilizationTypes.h"
#include "Entity/EntityRegistry.h"
#include "World/Diplomacy.h"
#include "World/XWWorld.h"
#include "Core/XWText.h"

namespace
{
	struct FLine
	{
		FString Moment;
		FString Mood;
		FString Text;
	};

	TArray<FLine>& Lines() { static TArray<FLine> T; return T; }
	bool& Loaded() { static bool b = false; return b; }

	void Load(TArray<FString>& OutErrors)
	{
		TArray<FLine> Out;
		FXWCsvTable T;
		XWData::LoadCsv(TEXT("LeaderLines.csv"), { TEXT("Moment"), TEXT("Mood"), TEXT("Text") }, T, OutErrors);
		const int32 MomentCol = T.FindColumn(TEXT("Moment")), MoodCol = T.FindColumn(TEXT("Mood")), TextCol = T.FindColumn(TEXT("Text"));
		for (int32 Row = 0; Row < T.Rows.Num(); ++Row)
		{
			FLine L{ T.Get(Row, MomentCol).TrimStartAndEnd(), T.Get(Row, MoodCol).TrimStartAndEnd(), T.Get(Row, TextCol).TrimStartAndEnd() };
			if (L.Moment.IsEmpty() || L.Text.IsEmpty()) { OutErrors.Add(T.Where(Row) + TEXT(" moment and text must not be empty")); continue; }
			if (L.Mood != TEXT("Friendly") && L.Mood != TEXT("Neutral") && L.Mood != TEXT("Hostile") && L.Mood != TEXT("Any")) { OutErrors.Add(T.Where(Row, TEXT("Mood")) + TEXT(" must be Friendly / Neutral / Hostile / Any")); continue; }
			Out.Add(MoveTemp(L));
		}
		Lines() = MoveTemp(Out);
		Loaded() = true;
	}

	FXWDataTableRegistrar GTable(TEXT("LeaderLines"), [](TArray<FString>& OutErrors) { Load(OutErrors); });
}

FString XWLeaderLines::Pick(const FXWWorld& World, const FString& Moment, FCivilizationHandle Speaker, FCivilizationHandle Listener)
{
	if (!Loaded())
	{
		TArray<FString> Errors;
		Load(Errors);
		XWData::LogErrors(TEXT("LeaderLines"), Errors);
	}
	const FCivilization* S = World.GetEntities().FindCivilization(Speaker);
	const FCivilization* L = World.GetEntities().FindCivilization(Listener);
	if (!S) { return FString(); }
	const float Opinion = XWDiplomacy::GetOpinion(World, Speaker, Listener);
	const FString Mood = Opinion >= World.DiplomacyParams.OpinionFriendlyLine ? TEXT("Friendly") : Opinion <= World.DiplomacyParams.OpinionHostileLine ? TEXT("Hostile") : TEXT("Neutral");
	TArray<const FLine*> Pool;
	for (const FLine& Line : Lines()) { if (Line.Moment == Moment && Line.Mood == Mood) { Pool.Add(&Line); } }
	if (Pool.Num() == 0) { for (const FLine& Line : Lines()) { if (Line.Moment == Moment && Line.Mood == TEXT("Any")) { Pool.Add(&Line); } } }
	if (Pool.Num() == 0) { return FString(); }
	const uint32 Hash = HashCombine(HashCombine(GetTypeHash(Speaker), ::GetTypeHash(World.GetCurrentTurn())), GetTypeHash(Moment));
	FString Text = Pool[Hash % (uint32)Pool.Num()]->Text;
	const FPerson* King = World.GetEntities().FindPerson(XWDiplomacy::GetKing(World, Speaker));
	Text.ReplaceInline(TEXT("{King}"), King ? *King->Name : *XWText::Str(TEXT("DiploPanel.FallbackKing")));
	Text.ReplaceInline(TEXT("{Civ}"), *S->Name);
	Text.ReplaceInline(TEXT("{Us}"), L ? *L->Name : *XWText::Str(TEXT("DiploPanel.FallbackUs")));
	return Text;
}
