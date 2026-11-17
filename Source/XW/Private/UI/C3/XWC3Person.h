// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Entity/EntityHandles.h"
#include "Fonts/SlateFontInfo.h"

class SWidget;

/**
 * C3 第 12 步：人物面板（规格-12，样张 c3-flow/20-人物面板 第四版）。
 *   只读面板框（left 112、top 134、1366 × 740）：页头（红缎带名字、氛围句、三个读数、关闭）、两个页签（才干 · 人心），
 *   左边常驻的身份栏（身份卡、角色词条、官与爵、今年），右边一列折叠块；族谱弹层压在上面一层（弹卡层）。
 *   五种状态：成年的本国人、12 岁以前、别国的人、已故、主角自己。局内只读：对人能做的只在右键菜单（权能与召见、跳转）。
 * 游戏流程没接：只从开发命令与新界面里的人名链接打开（入口切换在 10b 与第 26 步）。
 */
namespace XWC3Person
{
	enum class EPage : uint8 { Talent, Heart };

	/** 打开一个人的人物面板（压在面板层上；同一人已开着就只切页） */
	void Open(FPersonHandle Person, EPage Page = EPage::Talent);
	/** 打开他的面板再开族谱弹层 */
	void OpenFamily(FPersonHandle Person);

	/** 人的右键菜单（U13）：查看人物 ─ 听心声 · 召见 · 无处不在 ─ 在地图上显示；在 ScreenPos 处出 */
	void ShowMenu(FPersonHandle Person, const FVector2D& ScreenPos);
	/** 同一张菜单的部件（给 SLink 的 Menu 用） */
	TSharedRef<SWidget> MakeMenu(FPersonHandle Person);
	/** 人名链接：左键开他的人物面板、右键出人的菜单（已故的人只开面板） */
	TSharedRef<SWidget> NameLink(FPersonHandle Person, const FSlateFontInfo& Font);
	/** 名字（活人照显示名；故人照故人档案） */
	FText NameOf(FPersonHandle Person);

	/** 开发命令：XW.UI.Show Person [人] [Heart] · XW.UI.Show Family <人>（人 = 名字或 #下标，同 XW.Unit.Panel）；认得返回 true */
	bool DevShow(const TArray<FString>& Args);
}
