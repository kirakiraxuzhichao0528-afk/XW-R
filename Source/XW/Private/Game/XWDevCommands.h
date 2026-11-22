// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

// 开发命令（`XW.*` 控制台命令）的共用头：只给 `Game/XWDevCommands*.cpp` 用。
// 命令按组分在几个文件里（代码规范落地 B1）：City、War、People、World、UI；共用的参数解析在 `XWDevCommands.cpp`。

#include "Engine/World.h"
#include "World/YearReport.h"
#include "World/Documents.h"
#include "World/Dialogue.h"
#include "World/Cases.h"
#include "World/CourtDay.h"
#include "World/BuildingTiles.h"
#include "World/PersonaTags.h"
#include "World/BuildingPosts.h"
#include "World/Dossier.h"
#include "World/Disasters.h"
#include "Misc/FileHelper.h"
#include "World/Era.h"
#include "World/Gaze.h"
#include "World/Modifiers.h"
#include "World/Spatial.h"
#include "World/Interests.h"
#include "World/Family.h"
#include "World/Kin.h"
#include "World/Obedience.h"
#include "World/BattleState.h"
#include "Entity/BuildingTypes.h"
#include "Entity/CityRegistry.h"
#include "Entity/DistrictRegistry.h"
#include "World/CityYields.h"
#include "Entity/EntityRegistry.h"
#include "Game/XWDemoGameMode.h"
#include "Game/XWDemoPlayerController.h"
#include "Game/XWSaveFile.h"
#include "Containers/Ticker.h"
#include "Engine/Engine.h"
#include "Engine/GameViewportClient.h"
#include "HAL/IConsoleManager.h"
#include "Progress/CivilizationProgress.h"
#include "Progress/ProgressTree.h"
#include "World/Commands.h"
#include "Story/StoryTable.h"
#include "Story/StoryEngine.h"
#include "World/YogStart.h"
#include "World/Edicts.h"
#include "World/Memorials.h"
#include "World/Policies.h"
#include "World/Factions.h"
#include "World/CityPlans.h"
#include "World/Authority.h"
#include "Vision/CivilizationKnowledge.h"
#include "World/Oracles.h"
#include "World/Chronicle.h"
#include "World/Sequence.h"
#include "Entity/SequenceTable.h"
#include "World/PlayerEvents.h"
#include "UI/XWMapHighlights.h"
#include "UI/C3/SXWChroniclePanel.h"
#include "UI/C3/SXWCityPage.h"
#include "UI/C3/SXWCourtShell.h"
#include "UI/C3/SXWDiplomacyPage.h"
#include "UI/C3/SXWEdictSheet.h"
#include "UI/C3/SXWEnding.h"
#include "UI/C3/SXWOraclePage.h"
#include "UI/C3/SXWRegimePanel.h"
#include "UI/C3/XWC3Menus.h"
#include "UI/C3/XWC3Stars.h"
#include "Render/XWMapRenderer.h"
#include "World/CivilizationBirth.h"
#include "World/Experience.h"
#include "World/Network.h"
#include "World/Bonds.h"
#include "World/Romance.h"
#include "World/BehaviorTree.h"
#include "World/BattleZones.h"
#include "World/CityDefense.h"
#include "World/Loyalty.h"
#include "World/Combat.h"
#include "World/Serenity.h"
#include "World/Governor.h"
#include "World/Regime.h"
#include "World/Improving.h"
#include "World/Items.h"
#include "World/AppeasementKinds.h"
#include "World/Missionary.h"
#include "World/Sequence.h"
#include "World/SkillEffects.h"
#include "World/SignatureSkills.h"
#include "World/Monsters.h"
#include "World/Projects.h"
#include "Core/XWData.h"
#include "Core/XWText.h"
#include "World/AppeasementRoll.h"
#include "World/Crafting.h"
#include "World/Equipping.h"
#include "World/EquipmentTypes.h"
#include "Game/XWGameUserSettings.h"
#include "LLM/XWLLMClient.h"
#include "World/NeutralSkillPool.h"
#include "World/ResourceTypes.h"
#include "World/SkillResearch.h"
#include "World/SkillSlots.h"
#include "World/TradeRoutes.h"
#include "World/Exploration.h"
#include "World/ExplorationContent.h"
#include "Core/XWParams.h"
#include "World/UnitActions.h"
#include "World/Wonders.h"
#include "World/Diplomacy.h"
#include "World/Relations.h"
#include "World/Rules.h"
#include "World/LandmarkTypes.h"
#include "World/XWWorld.h"
#include "World/WorldMovement.h"
#include "World/WorldVision.h"
#include "World/WorldMap.h"
#include "Hex/HexGrid.h"
#include "Algo/Find.h"
#include "World/AIUtility.h"
#include "Game/XWGameLog.h"
#include "World/Observation.h"

/**
 * 时代推进（ER）已落地功能的测试命令（2026-09-26，ER-6-7 5-e）。
 *
 * 没有 AI 之前，项目、皈依、古林、征兵、挖宝这些新规则在长跑里走不到，只能在游戏关卡里手动触发。
 * 只在游戏关卡里有效（要有 `AXWDemoGameMode`）。输出一律走 `[XW.Dev]`。
 *
 * | 参数 | 写法 |
 * | --- | --- |
 * | 文明 | `XW.Civ.Show` 列出来的序号，省略 = 0 |
 * | 城 | `XW.Civ.Show <文明>` 列出来的城序号（全局） |
 * | 人 | 名字，或 `XW.Person.List` 列出来的 `#序号`（全局） |
 * | 区域 / 产出 | 英文名（HolySite、Faith）或中文名 |
 */

namespace XWDev
{
	inline const TCHAR* GDevPrefix = TEXT("[XW.Dev]");

	AXWDemoGameMode* GetMode();

	// --- 参数解析 ---------------------------------------------------------------
	// 序号写法（国、城是 GetAll 列表的序号，人是「#序号」）照旧；名字与「下标.代数」交给指令层 XWCommand::Parse*（代码规范 A4，CS-2-04）
	FCivilizationHandle ParseCiv(const FXWWorld& World, const TArray<FString>& Args, int32 At);

	FCityHandle ParseCity(const FXWWorld& World, const TArray<FString>& Args, int32 At);

	FPersonHandle ParsePerson(const FXWWorld& World, const TArray<FString>& Args, int32 At);

	/** 交战中还没轮到他：提示现在轮到谁（ER-6-11d d2-a） */
	bool RequireTurn(const FXWWorld& World, FPersonHandle Who);

	/** 首都库里的东西，序号就是 `XW.Vault` 列出来的 #N */
	void VaultOf(const FXWWorld& World, FCivilizationHandle Civ, TArray<FItemHandle>& Out);
}

#define XW_DEV_LOG(Format, ...) UE_LOG(LogXW, Display, TEXT("%s ") Format, XWDev::GDevPrefix, ##__VA_ARGS__)

#define XW_DEV_COMMAND(Var, Name, Help, Fn) \
	static FAutoConsoleCommand Var(TEXT(Name), TEXT(Help), FConsoleCommandWithArgsDelegate::CreateStatic(&Fn));
