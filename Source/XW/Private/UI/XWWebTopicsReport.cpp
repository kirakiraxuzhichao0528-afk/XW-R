// Copyright Epic Games, Inc. All Rights Reserved.

/**
 * 年报的话题 `report`（2.0 落地 C2-1、C2-2：能用的最小页面，好看的留给 C3；数据桥见 `UI/XWWebUI.h`）。
 * 推进一年以后看上一年：急报、大事、进展、知悉四栏（`XWYearReport::Build`，按回合现拼、不存）。
 */

#include "UI/XWWebUI.h"
#include "UI/C3/SXWHud.h"

#include "World/YearReport.h"
#include "World/XWWorld.h"

namespace XWWebReportTopic
{
	TSharedPtr<FJsonObject> BuildWebReport(const FXWWorld& World, FCivilizationHandle Civ)
	{
		const TSharedRef<FJsonObject> O = MakeShared<FJsonObject>();
		const int32 Year = World.GetCurrentTurn() - 1;
		O->SetNumberField(TEXT("turnNow"), World.GetCurrentTurn());
		O->SetNumberField(TEXT("year"), Year);
		TArray<FYearReportLine> Lines;
		if (Year >= 1 && !XWC3Hud::IsOpen()) { XWYearReport::Build(World, Civ, Year, Lines); }   // C3 10b-10：新年报接替，旧网页年报不再弹
		TArray<TSharedPtr<FJsonValue>> Arr;
		for (const FYearReportLine& L : Lines)
		{
			const TSharedRef<FJsonObject> J = MakeShared<FJsonObject>();
			J->SetStringField(TEXT("column"), GetYearReportColumnId(L.Column));
			J->SetStringField(TEXT("text"), L.Text);
			J->SetNumberField(TEXT("case"), L.Case);
			Arr.Add(MakeShared<FJsonValueObject>(J));
		}
		O->SetArrayField(TEXT("lines"), Arr);
		return O;
	}

	FXWWebTopicRegistrar GReportTopic(TEXT("report"), &BuildWebReport);
}
