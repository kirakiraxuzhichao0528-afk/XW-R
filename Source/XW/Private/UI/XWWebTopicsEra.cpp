// Copyright Epic Games, Inc. All Rights Reserved.

/**
 * 时代的话题 `era`（第一版落地 L9a-13；界面卡 UI.Notice，数据桥见 `UI/XWWebUI.h`）。
 * 世界现在的时代、哪一回合进的、让世界走进这个时代的人（`XWEra::GetArrival` 的 Heralds）与那一阶。
 * 网页一直订着：进这个时代的回合就是这一回合时全屏布告一次（用户定 C2 甲）；读档到别的回合不弹。
 */

#include "UI/C3/SXWHud.h"
#include "UI/XWWebUI.h"

#include "Entity/SequenceTable.h"
#include "World/Era.h"
#include "World/XWWorld.h"

namespace XWWebEraTopic
{
	TSharedPtr<FJsonObject> BuildWebEra(const FXWWorld& World, FCivilizationHandle Civ)
	{
		const TSharedRef<FJsonObject> O = MakeShared<FJsonObject>();
		const EEra Era = XWEra::GetEra(World);
		O->SetStringField(TEXT("id"), GetEraId(Era));
		O->SetStringField(TEXT("name"), GetEraName(Era));
		O->SetNumberField(TEXT("turnNow"), World.GetCurrentTurn());
		XWEra::FEraArrival A;
		if (XWEra::GetArrival(World, Era, A) && !XWC3Hud::IsOpen())   // C3 第 21 步：新常驻层开着时出新的时代横幅，旧网页不再弹（21-6 甲）
		{
			O->SetNumberField(TEXT("turn"), A.Turn);
			O->SetStringField(TEXT("rank"), A.Rank != ESequenceRank::Num ? GetSequenceRankName(A.Rank) : TEXT(""));
			TArray<TSharedPtr<FJsonValue>> Heralds;
			for (const FString& H : A.Heralds) { Heralds.Add(MakeShared<FJsonValueString>(H)); }
			O->SetArrayField(TEXT("heralds"), Heralds);
		}
		return O;
	}

	FXWWebTopicRegistrar GEraTopic(TEXT("era"), &BuildWebEra);
}
