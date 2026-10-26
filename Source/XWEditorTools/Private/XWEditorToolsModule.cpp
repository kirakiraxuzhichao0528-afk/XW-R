// Copyright Epic Games, Inc. All Rights Reserved.

#include "Modules/ModuleManager.h"

/**
 * 编辑器工具模块：只在编辑器里加载，打包游戏不带。
 * 现在只有美术测试关卡的命令行工具（`ArtTest/`）；规则兜底的行为树面板 2026-10-26 删了（用户定：没用到过，第一版落地 L8c3）
 */
class FXWEditorToolsModule : public IModuleInterface
{
};

IMPLEMENT_MODULE(FXWEditorToolsModule, XWEditorTools)
