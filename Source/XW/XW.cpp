// Copyright Epic Games, Inc. All Rights Reserved.

#include "XW.h"
#include "Modules/ModuleManager.h"

#include "UI/XWStyle.h"

/**
 * MF.1（2026-09-16）：从 FDefaultGameModuleImpl 换成自己的模块类，只为了在关闭时注销样式表。
 *
 * ⚠️ 样式表**不在 StartupModule 里建**：它要加载 /Game 下的字体资产，而游戏模块启动时
 *    资产加载还没就绪。改为第一次 FXWStyle::Get() 时懒加载。
 */
class FXWGameModule : public FDefaultGameModuleImpl
{
public:
	virtual void ShutdownModule() override
	{
		FXWStyle::Shutdown();
	}
};

IMPLEMENT_PRIMARY_GAME_MODULE( FXWGameModule, XW, "XW" );
