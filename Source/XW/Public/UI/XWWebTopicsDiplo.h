// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Entity/EntityHandles.h"
#include "Dom/JsonObject.h"

class FXWWorld;
struct FXWDiploPanelData;

/**
 * 外交页的话题 `diplo`（第一版落地 L9a-9；界面卡 UI.DiploPanel，数据桥见 `UI/XWWebUI.h`）。
 * 看哪一国（`DiploCiv`）在控制器手里，由控制器登记成本局话题：左列认识的国（照领袖条），中间选中的那国照 `XWDiploPanel::Build`（`Data`），
 * 关系值另拆成逐项来源（`XWDiplomacy::ComputeOpinion`）给网页画条。按钮照 Slate 外交面板的序号走（`diplo.act`：0 起是指令、100 起答议和、200 起看交易）；
 * 用户定 B3 乙：谈判桌点「交易」才打开（还是 Slate 谈判桌，压在网页层之上）。
 */
namespace XWWebDiploTopic
{
	XW_API TSharedPtr<FJsonObject> Build(const FXWWorld& World, FCivilizationHandle Civ, FCivilizationHandle Target, const FXWDiploPanelData& Data);
}
