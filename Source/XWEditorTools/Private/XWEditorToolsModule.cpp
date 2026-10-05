// Copyright Epic Games, Inc. All Rights Reserved.

#include "AITree/SXWAITreePanel.h"
#include "Framework/Docking/TabManager.h"
#include "Modules/ModuleManager.h"
#include "Styling/AppStyle.h"
#include "ToolMenus.h"
#include "Widgets/Docking/SDockTab.h"

/**
 * 编辑器工具模块（AI 第 g4 步起）：只在编辑器里加载。
 * 「工具」菜单 →「虚无之前：AI 行为树」打开一个可停靠面板（`SXWAITreePanel`）
 */
class FXWEditorToolsModule : public IModuleInterface
{
public:
	virtual void StartupModule() override
	{
		FGlobalTabmanager::Get()->RegisterNomadTabSpawner(AITreeTab, FOnSpawnTab::CreateLambda([](const FSpawnTabArgs&)
		{
			TSharedRef<SXWAITreePanel> Panel = SNew(SXWAITreePanel);
			TWeakPtr<SXWAITreePanel> WeakPanel = Panel;
			return SNew(SDockTab)
				.TabRole(ETabRole::NomadTab)
				.OnCanCloseTab_Lambda([WeakPanel]()   // 有未保存的修改：问「丢掉修改吗？」
				{
					const TSharedPtr<SXWAITreePanel> Pinned = WeakPanel.Pin();
					return !Pinned.IsValid() || Pinned->CanClose();
				})
				[
					Panel
				];
		}))
		.SetDisplayName(FText::FromString(TEXT("虚无之前：AI 行为树")))
		.SetTooltipText(FText::FromString(TEXT("看、改规则兜底的行为树（Content/XW/Data/AI/*.json）")))
		.SetMenuType(ETabSpawnerMenuType::Hidden);

		UToolMenus::RegisterStartupCallback(FSimpleMulticastDelegate::FDelegate::CreateRaw(this, &FXWEditorToolsModule::RegisterMenus));
	}

	virtual void ShutdownModule() override
	{
		UToolMenus::UnRegisterStartupCallback(this);
		UToolMenus::UnregisterOwner(this);
		if (FSlateApplication::IsInitialized()) { FGlobalTabmanager::Get()->UnregisterNomadTabSpawner(AITreeTab); }
	}

private:
	static const FName AITreeTab;

	void RegisterMenus()
	{
		FToolMenuOwnerScoped OwnerScoped(this);
		UToolMenu* Menu = UToolMenus::Get()->ExtendMenu("LevelEditor.MainMenu.Tools");
		FToolMenuSection& Section = Menu->FindOrAddSection("XWTools", FText::FromString(TEXT("虚无之前")));
		Section.AddMenuEntry(
			"XWAITree",
			FText::FromString(TEXT("虚无之前：AI 行为树")),
			FText::FromString(TEXT("看、改规则兜底的行为树（Content/XW/Data/AI/*.json）")),
			FSlateIcon(),
			FUIAction(FExecuteAction::CreateLambda([]() { FGlobalTabmanager::Get()->TryInvokeTab(AITreeTab); })));
	}
};

const FName FXWEditorToolsModule::AITreeTab(TEXT("XWAITreeEditor"));

IMPLEMENT_MODULE(FXWEditorToolsModule, XWEditorTools)
