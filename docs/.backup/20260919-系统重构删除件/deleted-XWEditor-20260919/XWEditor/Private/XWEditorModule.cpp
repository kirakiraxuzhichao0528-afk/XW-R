// Copyright Epic Games, Inc. All Rights Reserved.

#include "Modules/ModuleManager.h"
#include "SMapGenDebugPanel.h"
#include "SWorldDebugPanel.h"
#include "ToolMenus.h"
#include "Widgets/Docking/SDockTab.h"
#include "WorkspaceMenuStructure.h"
#include "WorkspaceMenuStructureModule.h"

#define LOCTEXT_NAMESPACE "XWEditor"

/**
 * XWEditor —— 仅编辑器模块。
 *
 * 装了两个面板：地图生成调试、世界调试。
 * 入口都在 主菜单 → Tools 下。
 */
class FXWEditorModule : public IModuleInterface
{
public:
	virtual void StartupModule() override
	{
		FGlobalTabmanager::Get()
			->RegisterNomadTabSpawner(SMapGenDebugPanel::TabId,
				FOnSpawnTab::CreateRaw(this, &FXWEditorModule::SpawnMapGenTab))
			.SetDisplayName(LOCTEXT("MapGenTabTitle", "XW 地图批量统计"))
			.SetTooltipText(LOCTEXT("MapGenTabTooltip",
				"用默认参数连续生成 N 张地图并输出统计报告（调参与预览已迁到游戏开局向导第一页，MF.4）"))
			.SetGroup(WorkspaceMenu::GetMenuStructure().GetToolsCategory());

		FGlobalTabmanager::Get()
			->RegisterNomadTabSpawner(SWorldDebugPanel::TabId,
				FOnSpawnTab::CreateRaw(this, &FXWEditorModule::SpawnWorldTab))
			.SetDisplayName(LOCTEXT("WorldTabTitle", "XW 世界调试"))
			.SetTooltipText(LOCTEXT("WorldTabTooltip",
				"人物、回合、以及切换到各文明的视角查看它们眼中的世界"))
			.SetGroup(WorkspaceMenu::GetMenuStructure().GetToolsCategory());
	}

	virtual void ShutdownModule() override
	{
		if (FSlateApplication::IsInitialized())
		{
			FGlobalTabmanager::Get()->UnregisterNomadTabSpawner(SMapGenDebugPanel::TabId);
			FGlobalTabmanager::Get()->UnregisterNomadTabSpawner(SWorldDebugPanel::TabId);
		}
	}

private:
	TSharedRef<SDockTab> SpawnMapGenTab(const FSpawnTabArgs& Args)
	{
		return SNew(SDockTab)
			.TabRole(ETabRole::NomadTab)
			[
				SNew(SMapGenDebugPanel)
			];
	}

	TSharedRef<SDockTab> SpawnWorldTab(const FSpawnTabArgs& Args)
	{
		return SNew(SDockTab)
			.TabRole(ETabRole::NomadTab)
			[
				SNew(SWorldDebugPanel)
			];
	}
};

#undef LOCTEXT_NAMESPACE

IMPLEMENT_MODULE(FXWEditorModule, XWEditor);
