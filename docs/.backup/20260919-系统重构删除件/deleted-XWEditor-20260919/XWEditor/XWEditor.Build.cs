// Copyright Epic Games, Inc. All Rights Reserved.

using UnrealBuildTool;

public class XWEditor : ModuleRules
{
	public XWEditor(ReadOnlyTargetRules Target) : base(Target)
	{
		PCHUsage = PCHUsageMode.UseExplicitOrSharedPCHs;

		// 仅编辑器模块。这里可以自由依赖 Engine / Slate / UnrealEd ——
		// 「不依赖 Engine」的约束只针对 XWCore（纯模拟层）。
		PublicDependencyModuleNames.AddRange(new string[]
		{
			"Core",
			"CoreUObject",
			"Engine",
			"XWCore",
			"XW"        // 面板要能往关卡里塞 AXWMapRenderer
		});

		PrivateDependencyModuleNames.AddRange(new string[]
		{
			"Slate",
			"SlateCore",
			"InputCore",
			"UnrealEd",
			"ToolMenus",
			"EditorStyle",
			"WorkspaceMenuStructure"
		});
		// ⚠️ 2026-09-16 去掉 "Landscape" 与 "ProceduralMeshComponent"：它们只服务于
		//    已废弃的 M0.6 大地图 Landscape 预览（Actor + 三个探针）。那五个文件同日
		//    删除后，本模块再无一处用到 —— 留着会让废弃路线看起来还在。
	}
}
