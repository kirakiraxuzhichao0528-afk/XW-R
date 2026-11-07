// Copyright Epic Games, Inc. All Rights Reserved.

/**
 * 神谕全屏页的话题 `oracle`（第一版落地 L9a-5；数据桥见 `UI/XWWebUI.h`，别的话题在 `XWWebTopics.cpp`）。
 * 只读世界：玩家的国那一座（神、摆着待挑的三条、手上的主线与支线、谎报还在判的那条）、能献上的、能派去办神谕的人。
 */

#include "UI/XWWebUI.h"

#include "Core/XWText.h"
#include "Entity/EntityRegistry.h"
#include "Entity/GodRegistry.h"
#include "Entity/LifeStage.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "World/Commands.h"
#include "World/Errands.h"
#include "World/Family.h"
#include "World/Items.h"
#include "World/Network.h"
#include "World/Oracles.h"
#include "World/Tarot.h"
#include "World/XWWorld.h"
#include "World/YogAbilities.h"

namespace XWWebOracleTopic
{
	FString WebHandle(int32 Index, int32 Generation) { return FString::Printf(TEXT("%d.%d"), Index, Generation); }

	/** 神谕的几个参数（期限几回合、花色要几点）只给界面显示用：规则层没公开 `FOracleParams`，从参数表 Oracle 段读一次 */
	float OracleParam(const TCHAR* Field, float Fallback)
	{
		static TMap<FString, float> Cache;
		if (Cache.Num() == 0)
		{
			TArray<FString> Lines;
			FFileHelper::LoadFileToStringArray(Lines, *(FPaths::ProjectContentDir() / TEXT("XW/Data/Params.csv")));
			for (const FString& L : Lines)
			{
				TArray<FString> Cells;
				L.ParseIntoArray(Cells, TEXT(","), false);
				if (Cells.Num() >= 3 && Cells[0] == TEXT("Oracle")) { Cache.Add(Cells[1], FCString::Atof(*Cells[2])); }
			}
			Cache.Add(TEXT("_"), 0.0f);   // 读过了（表缺也不再读）
		}
		const float* V = Cache.Find(Field);
		return V ? *V : Fallback;
	}

	int32 TurnsForTier(int32 Tier)
	{
		static const TCHAR* Fields[] = { TEXT("TierTurns1"), TEXT("TierTurns2"), TEXT("TierTurns3"), TEXT("TierTurns4") };
		return FMath::RoundToInt(OracleParam(Fields[FMath::Clamp(Tier, 1, 4) - 1], 8.0f));
	}



	FString GodNameOf(const FXWWorld& World, FGodHandle H)
	{
		const FGod* God = World.GetGods().Find(H);
		return God ? God->Name : XWText::Str(TEXT("Oracle.God"));
	}


	TSharedRef<FJsonObject> Probe(const FXWWorld& World, FXWCommand C, FPersonHandle King)
	{
		C.Source = ECommandSource::Player;
		C.Issuer = King;
		const FCommandResult R = XWCommand::Check(World, C);
		const TSharedRef<FJsonObject> O = MakeShared<FJsonObject>();
		O->SetBoolField(TEXT("ok"), R.bOk);
		O->SetStringField(TEXT("why"), R.bOk ? FString() : R.Text);
		return O;
	}

	TSharedPtr<FJsonObject> BuildWebOracle(const FXWWorld& World, FCivilizationHandle Civ)
	{
		(void)Civ;
		const TSharedRef<FJsonObject> O = MakeShared<FJsonObject>();
		O->SetBoolField(TEXT("voice"), XWYogAbilities::IsInnerVoiceOn(World));
		return O;   // 模板神谕 2026-11-07 删（D1-7）：手上的、三选一、办神谕、欺瞒、能献上的都不给了，神谕牌 C1 再画
	}

	FXWWebTopicRegistrar GOracleTopic(TEXT("oracle"), &BuildWebOracle);
}
