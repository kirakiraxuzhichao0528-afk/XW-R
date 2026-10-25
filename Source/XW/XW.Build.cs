// Copyright Epic Games, Inc. All Rights Reserved.

using UnrealBuildTool;

public class XW : ModuleRules
{
	public XW(ReadOnlyTargetRules Target) : base(Target)
	{
		PCHUsage = PCHUsageMode.UseExplicitOrSharedPCHs;
	
		// XWCore = 纯模拟层（网格、地图、生成管线）。本模块是它的表现层。
		// 依赖方向单向：XW → XWCore，反向绝不允许。
		PublicDependencyModuleNames.AddRange(new string[] { "Core", "CoreUObject", "Engine", "InputCore", "EnhancedInput", "XWCore", "ProceduralMeshComponent" });

		// MF.1（2026-09-16）：游戏内界面用 Slate C++ 写（用户定，不用 UMG 蓝图）。
		//   ⚠️ 放 Public：UI/ 下的公共头文件直接暴露 SCompoundWidget 等 Slate 类型。
		PublicDependencyModuleNames.AddRange(new string[] { "Slate", "SlateCore" });

		// EngineSettings：读 UGeneralProjectSettings::ProjectVersion 显示版本号
		// Json：MF.6 存「上次的开局设置」（Saved/XW/LastNewGame.json）
		PrivateDependencyModuleNames.AddRange(new string[] { "EngineSettings", "Json" });

		// AppFramework（2026-09-19）：`SColorPicker` / `OpenColorPicker` 在这个模块。
		//   ⭐ 发色用完整色轮（用户定）。
		//   ⚠️ 它是**运行时模块**不是编辑器模块，打包后链得上；
		//      ⏳ 但取色器在**非编辑器环境**里的表现本轮没验证过。
		PrivateDependencyModuleNames.Add("AppFramework");

		// HTTP（2026-10-05，AI g1）：大模型接入走 OpenAI 兼容的 HTTP 接口（LLM/XWLLMClient）。
		//   XWCore 不依赖 Engine，网络调用只放本模块。
		PrivateDependencyModuleNames.Add("HTTP");

		// ImageCore（2026-10-14）：美术测试关卡运行时读 PNG（Render/XWArtTestHex）
		PrivateDependencyModuleNames.Add("ImageCore");

		// WebBrowser（2026-10-25，L9a 试验）：网页界面层 `UI/SXWWebLayer`，UE 自带的网页控件（CEF / Chromium）；RHI、RenderCore 取 GPU 与各线程的帧时间
		PrivateDependencyModuleNames.AddRange(new string[] { "WebBrowser", "RHI", "RenderCore" });

		// CM2D（2026-09-18）：2D 纸娃娃角色。部件是 PaperSprite，换装靠 SetSprite —— 443 件
		// 部件的像素尺寸各不相同，PaperSprite 自带各自的尺寸与居中 pivot，换图时几何自动跟上。
		//   ⚠️ 放 Public：CharacterMaker2D/ 下的公共头文件在 UPROPERTY 里暴露 UPaperSprite。
		PublicDependencyModuleNames.Add("Paper2D");

		// Uncomment if you are using online features
		// PrivateDependencyModuleNames.Add("OnlineSubsystem");

		// To include OnlineSubsystemSteam, add it to the plugins section in your uproject file with the Enabled attribute set to true
	}
}
