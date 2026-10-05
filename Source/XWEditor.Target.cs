// Copyright Epic Games, Inc. All Rights Reserved.

using UnrealBuildTool;
using System.Collections.Generic;

public class XWEditorTarget : TargetRules
{
	public XWEditorTarget( TargetInfo Target) : base(Target)
	{
		Type = TargetType.Editor;
		DefaultBuildSettings = BuildSettingsVersion.V6;
		IncludeOrderVersion = EngineIncludeOrderVersion.Unreal5_7;
		ExtraModuleNames.Add("XW");
		ExtraModuleNames.Add("XWEditorTools");   // 只在编辑器里的工具（AI g4：可视化行为树）
	}
}
