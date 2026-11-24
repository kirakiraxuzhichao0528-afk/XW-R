// Copyright Epic Games, Inc. All Rights Reserved.

using UnrealBuildTool;

public class XWCore : ModuleRules
{
	public XWCore(ReadOnlyTargetRules Target) : base(Target)
	{
		PCHUsage = PCHUsageMode.UseExplicitOrSharedPCHs;
		// 浮点设置和引擎共享 PCH 不同，只能用本模块自己的 PCH（不设的话 UBT 整个模块关掉 PCH）
		PrivatePCHHeaderFile = "Private/XWCorePCH.h";

		// 浮点按精确语义编（不用 /fp:fast）：模拟要确定，结果不能随 Unity 分组、拆文件、内联而变（代码规范 CS-10）
		FPSemantics = FPSemanticsMode.Precise;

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
			"CoreUObject",
			// 数据表外置要读 Json；Json 只依赖 Core（+ RapidJSON），不违反上面那条约束
			"Json"
		});

		PrivateDependencyModuleNames.AddRange(new string[] { });
	}
}
