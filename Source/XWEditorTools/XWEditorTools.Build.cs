// Copyright Epic Games, Inc. All Rights Reserved.

using UnrealBuildTool;

/**
 * 只在编辑器里加载的工具模块（AI 第 g4 步，2026-10-06）。打包游戏不带。
 * 第一个工具：规则兜底的可视化行为树（菜单「工具 → 虚无之前：AI 行为树」），读写 Content/XW/Data/AI/*.json。
 */
public class XWEditorTools : ModuleRules
{
	public XWEditorTools(ReadOnlyTargetRules Target) : base(Target)
	{
		PCHUsage = PCHUsageMode.UseExplicitOrSharedPCHs;

		PrivateDependencyModuleNames.AddRange(new string[]
		{
			"Core",
			"CoreUObject",
			"Engine",
			"InputCore",
			"Slate",
			"SlateCore",
			"UnrealEd",
			"GraphEditor",
			"ToolMenus",
			"Json",
			"ApplicationCore",   // 剪贴板（g4c 复制粘贴）
			"XWCore",
			"XW"                 // 美术测试关卡的命令行工具要摆 AXWArtTestHex（2026-10-14）
		});
	}
}
