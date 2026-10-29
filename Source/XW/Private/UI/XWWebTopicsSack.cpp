// Copyright Epic Games, Inc. All Rights Reserved.

/**
 * 城破处置的话题 `sack`（第一版落地 L9a-12；界面卡 UI.SackChoice，数据桥见 `UI/XWWebUI.h`）。
 * 本国这一回合刚攻下、还没处置的城（`XWCaptives::CanSack`）：网页一直订着，有就正中弹窗（用户定 B5 乙，选完才能做别的）。
 * 占领 = 不下令（照旧占着）；劫掠、屠城走敕令 Pillage / Massacre（TargetCity）；焚城走指令 Raze（City），不是首都、能焚才亮。
 * 玩家事件「城破待处置」（需求总表 G4）规则侧还没有，所以挡回合靠这个弹窗。
 */

#include "UI/XWWebUI.h"

#include "Entity/CityRegistry.h"
#include "Entity/CityTypes.h"
#include "Entity/CivilizationTypes.h"
#include "Entity/EntityRegistry.h"
#include "World/Captives.h"
#include "World/CityDefense.h"
#include "World/XWWorld.h"

namespace XWWebSackTopic
{
	TSharedPtr<FJsonObject> BuildWebSack(const FXWWorld& World, FCivilizationHandle Civ)
	{
		const TSharedRef<FJsonObject> O = MakeShared<FJsonObject>();
		TArray<FCityHandle> Own;
		World.GetCities().GetCitiesOf(Civ, Own);
		TArray<TSharedPtr<FJsonValue>> List;
		for (FCityHandle H : Own)
		{
			if (!XWCaptives::CanSack(World, H, Civ)) { continue; }
			const FCity* C = World.GetCities().Find(H);
			const TSharedRef<FJsonObject> E = MakeShared<FJsonObject>();
			E->SetStringField(TEXT("h"), FString::Printf(TEXT("%d.%d"), H.Index, H.Generation));
			E->SetStringField(TEXT("name"), C ? C->Name : FString());
			E->SetNumberField(TEXT("pop"), C ? C->GetPopulation() : 0);
			const XWCityDefense::ERazeResult R = XWCityDefense::CanRaze(World, H);
			E->SetBoolField(TEXT("canRaze"), R == XWCityDefense::ERazeResult::Ok);
			E->SetStringField(TEXT("razeWhy"), R == XWCityDefense::ERazeResult::Ok ? FString() : XWCityDefense::GetRazeResultName(R));
			E->SetNumberField(TEXT("turn"), World.GetCurrentTurn());
			List.Add(MakeShared<FJsonValueObject>(E));
		}
		O->SetArrayField(TEXT("cities"), List);
		return O;
	}

	FXWWebTopicRegistrar GSackTopic(TEXT("sack"), &BuildWebSack);
}
