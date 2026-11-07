// Copyright Epic Games, Inc. All Rights Reserved.

// 开局的话题 `capital`（第一版落地 L9a-15 O3；选人卡 `child` 2026-11-07 删，D1-5），说明见头文件

#include "UI/XWWebTopicsOpening.h"

#include "Core/XWText.h"
#include "UI/SXWCapitalPicker.h"


TSharedPtr<FJsonObject> XWWebOpeningTopic::BuildCapital(bool bPicking, const FString& NextText, bool bConfirm, const FXWTileInfo& Info, const FString& DefaultName, const FVector2D& At, const FXWTileInfo& Hover, const FVector2D& HoverAt)
{
	const TSharedRef<FJsonObject> O = MakeShared<FJsonObject>();
	O->SetBoolField(TEXT("valid"), bPicking);
	if (!bPicking) { return O; }
	O->SetStringField(TEXT("next"), NextText);
	O->SetBoolField(TEXT("confirm"), bConfirm);
	if (!bConfirm && Hover.Tile != INDEX_NONE)   // 悬停卡（L9a-16，原 Slate SXWTileInfoCard）：鼠标停在哪一格，卡放在鼠标旁（视口比例）
	{
		const TSharedRef<FJsonObject> H = MakeShared<FJsonObject>();
		H->SetNumberField(TEXT("tile"), Hover.Tile);
		H->SetStringField(TEXT("terrain"), Hover.Terrain);
		H->SetStringField(TEXT("yields"), Hover.Yields);
		H->SetStringField(TEXT("resource"), Hover.Resource);
		H->SetStringField(TEXT("water"), Hover.Water);
		H->SetStringField(TEXT("score"), XWText::Num(Hover.Score, 1).ToString());
		H->SetNumberField(TEXT("rank"), Hover.Rank);
		H->SetStringField(TEXT("why"), Hover.WhyNot);
		H->SetNumberField(TEXT("x"), HoverAt.X);
		H->SetNumberField(TEXT("y"), HoverAt.Y);
		O->SetObjectField(TEXT("hover"), H);
	}
	if (!bConfirm) { return O; }
	const TSharedRef<FJsonObject> I = MakeShared<FJsonObject>();
	I->SetNumberField(TEXT("tile"), Info.Tile);
	I->SetStringField(TEXT("terrain"), Info.Terrain);
	I->SetStringField(TEXT("yields"), Info.Yields);
	I->SetStringField(TEXT("resource"), Info.Resource);
	I->SetStringField(TEXT("water"), Info.Water);
	I->SetStringField(TEXT("score"), XWText::Num(Info.Score, 1).ToString());
	I->SetNumberField(TEXT("rank"), Info.Rank);
	O->SetObjectField(TEXT("info"), I);
	O->SetStringField(TEXT("name"), DefaultName);
	O->SetNumberField(TEXT("maxLen"), MaxCityName);
	O->SetNumberField(TEXT("x"), At.X);
	O->SetNumberField(TEXT("y"), At.Y);
	return O;
}

