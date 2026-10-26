// Copyright Epic Games, Inc. All Rights Reserved.

using UnrealBuildTool;

/**
 * 只在编辑器里加载的工具模块（AI 第 g4 步，2026-10-06）。打包游戏不带。
 * 现在只有美术测试关卡的命令行工具；行为树面板 2026-10-26 删了（第一版落地 L8c3，用户定）。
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
			"Json",
			"XWCore",
			"XW"                 // 美术测试关卡的命令行工具要摆 AXWArtTestHex（2026-10-14）
		});
	}
}
