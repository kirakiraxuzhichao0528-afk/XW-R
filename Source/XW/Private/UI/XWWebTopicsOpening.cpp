// Copyright Epic Games, Inc. All Rights Reserved.

// 开局两步的话题 `capital` / `child`（第一版落地 L9a-15 O3），说明见头文件

#include "UI/XWWebTopicsOpening.h"

#include "Core/XWText.h"
#include "UI/SXWAdamChildPicker.h"
#include "UI/SXWCapitalPicker.h"

namespace XWWebOpeningTopicImpl
{
	/** 和普通人比的百分位：一句话 + 档（top 百里挑一、high 少见、mid），口径同 Slate 选人卡 */
	void Percentile(const TSharedRef<FJsonObject>& O, float Pct)
	{
		const float P = Pct * 100.0f;
		O->SetStringField(TEXT("pct"), P >= 99.0f ? XWText::Fmt(TEXT("AdamChildPicker.PctTop"), TEXT("Percent"), XWText::Num(FMath::FloorToInt(P * 10.0f) / 10.0f, 1))
			: XWText::Fmt(P >= 90.0f ? TEXT("AdamChildPicker.PctHigh") : TEXT("AdamChildPicker.PctMid"), TEXT("Percent"), XWText::Int(FMath::FloorToInt(P))));
		O->SetStringField(TEXT("tier"), P >= 99.0f ? TEXT("top") : P >= 90.0f ? TEXT("high") : TEXT("mid"));
		O->SetNumberField(TEXT("frac"), Pct);
	}
}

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

TSharedPtr<FJsonObject> XWWebOpeningTopic::BuildChild(bool bOpen, bool bLater, const TArray<FXWChildCandidate>& Candidates, int32 Pick)
{
	using namespace XWWebOpeningTopicImpl;
	const TSharedRef<FJsonObject> O = MakeShared<FJsonObject>();
	O->SetBoolField(TEXT("valid"), bOpen && Candidates.Num() > 0);
	if (!bOpen || Candidates.Num() == 0) { return O; }
	O->SetBoolField(TEXT("later"), bLater);
	O->SetNumberField(TEXT("pick"), Pick);
	O->SetNumberField(TEXT("maxLen"), MaxChildName);
	TArray<TSharedPtr<FJsonValue>> List;
	for (const FXWChildCandidate& C : Candidates)
	{
		const TSharedRef<FJsonObject> E = MakeShared<FJsonObject>();
		E->SetStringField(TEXT("name"), C.Name);
		E->SetStringField(TEXT("who"), XWText::Fmt(TEXT("AdamChildPicker.GenderAge"), TEXT("Gender"), FText::FromString(C.Gender), TEXT("Age"), XWText::Int(C.Age)));
		E->SetStringField(TEXT("reason"), XWText::Fmt(TEXT("AdamChildPicker.Reason"), TEXT("Reason"), XWText::Num(C.ReasonCapacity)));
		const TSharedRef<FJsonObject> R = MakeShared<FJsonObject>();
		Percentile(R, C.ReasonPercentile);
		E->SetObjectField(TEXT("reasonPct"), R);
		TArray<TSharedPtr<FJsonValue>> Attrs;
		for (int32 A = 0; A < C.AttributeNames.Num(); ++A)
		{
			const TSharedRef<FJsonObject> V = MakeShared<FJsonObject>();
			V->SetStringField(TEXT("name"), C.AttributeNames[A]);
			V->SetStringField(TEXT("growth"), XWText::Num(C.Growth.IsValidIndex(A) ? C.Growth[A] : 0.0f, 2).ToString());
			V->SetNumberField(TEXT("bar"), FMath::Clamp((C.Growth.IsValidIndex(A) ? C.Growth[A] : 0.0f) / 3.5f, 0.0f, 1.0f));   // 条长：同 Slate 选人卡（满格 3.5）
			Percentile(V, C.GrowthPercentile.IsValidIndex(A) ? C.GrowthPercentile[A] : 0.0f);
			Attrs.Add(MakeShared<FJsonValueObject>(V));
		}
		E->SetArrayField(TEXT("attrs"), Attrs);
		List.Add(MakeShared<FJsonValueObject>(E));
	}
	O->SetArrayField(TEXT("candidates"), List);
	return O;
}
