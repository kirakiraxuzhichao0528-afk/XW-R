// Copyright Epic Games, Inc. All Rights Reserved.

using UnrealBuildTool;

public class XWCore : ModuleRules
{
	public XWCore(ReadOnlyTargetRules Target) : base(Target)
	{
		PCHUsage = PCHUsageMode.UseExplicitOrSharedPCHs;

		// ============================================================
		// 【架构约束】XWCore 是纯模拟层，只依赖 Core / CoreUObject。
		//
		//   ★ 绝不添加 "Engine" 依赖 ★
		//
		// 这条约束把「规则层与表现层彻底分离」从自觉变成编译期强制：
		// 本模块碰不到 AActor / UWorld，因此可以脱离游戏运行，
		// 用 Automation Test 批量跑（例如连生一万张地图做统计验证）。
		//
		// 详见 docs/技术方案-实施记录.md 「全局 · 工程结构」
		// ============================================================
		PublicDependencyModuleNames.AddRange(new string[]
		{
			"Core",
			"CoreUObject"
		});

		PrivateDependencyModuleNames.AddRange(new string[] { });
	}
}
