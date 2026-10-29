// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Entity/EntityHandles.h"
#include "Dom/JsonObject.h"

class FXWWorld;
struct FXWPersonPanelData;

/**
 * 人物面板的话题 `person`（第一版落地 L9a-6；界面卡 UI.PersonPanel，数据桥见 `UI/XWWebUI.h`）。
 * 选中的人在控制器手里，所以由控制器登记成本局话题（`SetLocalTopic`），这里只管拼 JSON：
 * 按钮、槽、关系页、家族页照 `XWPersonPanel::Build` 算好的（`Data`），再补网页要的结构（四维的数、性格、技艺、神性与神注视、他心里、人生、族谱）。
 * 别国的人没看面板时只推看得到的：身份、位置、序列（`XWYogAbilities::IsRevealed`）；「他心里」只看心声开关（用户定 P5 甲）。
 */
namespace XWWebPersonTopic
{
	XW_API TSharedPtr<FJsonObject> Build(const FXWWorld& World, FCivilizationHandle Civ, FPersonHandle Who, const FXWPersonPanelData& Data);
}
