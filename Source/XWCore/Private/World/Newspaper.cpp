// Copyright Epic Games, Inc. All Rights Reserved.

#include "World/Newspaper.h"

#include "Core/XWParams.h"
#include "Core/XWText.h"
#include "Story/StoryEngine.h"
#include "World/Chronicle.h"
#include "World/XWWorld.h"

namespace XWNewspaper
{

int32 GetPublishedCount(const FXWWorld& World)
{
	const int32 Period = FMath::Max(1, XWParams::Get<FNewspaperParams>().PeriodTurns);
	return FMath::Max(0, World.GetCurrentTurn() - 1) / Period;   // 第 Period 回合走完、进入第 Period + 1 回合时出第一期
}

bool BuildIssue(const FXWWorld& World, int32 Number, FNewspaperIssue& Out)
{
	Out = FNewspaperIssue();
	if (Number < 1 || Number > GetPublishedCount(World)) { return false; }
	const FNewspaperParams& P = XWParams::Get<FNewspaperParams>();
	const int32 Period = FMath::Max(1, P.PeriodTurns);
	Out.Number = Number;
	Out.FirstTurn = (Number - 1) * Period + 1;
	Out.LastTurn = Number * Period;

	TArray<FNewspaperItem> All;
	for (const FChronicleEntry& E : World.GetChronicle().GetEntries())   // 全部文明都报（玩法流程第 17 章）
	{
		if (E.Turn < Out.FirstTurn || E.Turn > Out.LastTurn) { continue; }
		FNewspaperItem& Item = All.AddDefaulted_GetRef();
		Item.Turn = E.Turn;
		Item.Importance = XWChronicle::GetImportance(E);
		Item.Text = XWChronicle::Describe(E);
	}
	for (const FStoryRecord& R : World.StoryState.Records)
	{
		if (R.Turn < Out.FirstTurn || R.Turn > Out.LastTurn || R.Summary.IsEmpty()) { continue; }
		FNewspaperItem& Item = All.AddDefaulted_GetRef();
		Item.Turn = R.Turn;
		Item.Importance = 1;
		Item.bStory = true;
		FFormatNamedArguments Args;
		Args.Add(TEXT("Turn"), XWText::Int(R.Turn));
		Args.Add(TEXT("Civ"), FText::FromString(R.CivName));
		Args.Add(TEXT("Summary"), FText::FromString(R.Summary));
		Item.Text = XWText::StrF(R.CivName.IsEmpty() ? TEXT("Newspaper.StoryItemNoCiv") : TEXT("Newspaper.StoryItem"), Args);
	}
	Out.Candidates = All.Num();
	All.StableSort([](const FNewspaperItem& A, const FNewspaperItem& B)
	{
		return A.Importance != B.Importance ? A.Importance > B.Importance : A.Turn < B.Turn;
	});
	if (All.Num() > FMath::Max(0, P.MaxItems)) { All.SetNum(FMath::Max(0, P.MaxItems)); }
	Out.Items = MoveTemp(All);
	return true;
}

} // namespace XWNewspaper
