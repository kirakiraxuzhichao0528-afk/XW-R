// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Entity/EntityHandles.h"

class FXWWorld;

/**
 * 神的特色（重做落地 3d-7，区域与建筑卡「神的特色」）。
 *
 * 建筑表的 `UniqueTo` / `Replaces` 两列（改良表同样两列，判断在 `XWImprovements::IsAvailableTo`）：特色内容只给主神是这条途径的文明，
 * 替换同类通用的一种 —— 那个文明就不能再建被替换的那种；特色跟着被替换的那种一起解锁（星位图登记）。
 * 前置、区域项目、岗位、相邻加成认「是不是这一种」走 `XWBuilding::IsKind` / `XWImprovements::IsKind`。
 *
 * 其余作用与代价（第一版落地 L9b，卡片 LAND.GodSpecials）：数写在建筑表 `Effects` 列、改良表 `Specials` 列（效果骨架的词），
 * 这里按词结算 —— 每回合（烧改良、交战加信仰、静养回神性、敌人见像生畏）、每年（恐惧、绝望、信仰度、认同）、
 * 听事件（露水情缘、击杀怪物、迁走与被逐出、火耕田建成）。还给效果骨架交「改良给城」的条目（安宁、国境外改良的产出），给视野交格的视野。
 */
namespace XWGodSpecials
{
	/** 这个文明能不能用这栋楼（不管解锁、时代） */
	XWCORE_API bool IsBuildingAvailable(const FXWWorld& World, FCivilizationHandle Civ, FName BuildingId);

	/** 每回合（回合 ② 全体结算，灾害之后）：焚炉烧相邻改良、祭潮渔场附近交战加信仰、静眠林附近没动的人多回神性、格赫罗斯像吓进视野的敌人 */
	XWCORE_API void TickTurn(FXWWorld& World);

	/** 每年（立场、教义场所之后）：格赫罗斯像的人、蛇窟与冻土矿干活的人恐惧，梦殿侍奉的人绝望，哈斯塔书阁的专家信仰度，蛇巢粮仓迁走的人认同 */
	XWCORE_API void TickYear(FXWWorld& World);

	/** 改良刚建成（修改良的差事办成、`SetImprovement` 之后调）：刀耕火种的改良砍掉脚下的森林 / 雨林照砍伐给产出，再烧掉相邻一格（没有产出） */
	XWCORE_API void OnImprovementBuilt(FXWWorld& World, FCivilizationHandle Civ, int32 Tile, FName ImprovementId);

	/** 有人离开一座城去别处落户、或被逐出（进了别的城、传教迁徙逐出）：那座城有 `LeaverFaith` 就加信仰，`LeaverIdentityLoss` 记在他身上 */
	XWCORE_API void OnLeftCity(FXWWorld& World, FPersonHandle Person, FCityHandle From);

	/** 城门大开（万门城墙，效果 `OpenGates`）：本国人离这座城能落在几格内、几格内就能进城（没有 = 1） */
	XWCORE_API int32 GetGateReach(const FXWWorld& World, FCityHandle City, FCivilizationHandle PersonCiv);

	/** 区域格的视野（`DistrictVision`，石眼学院，神的专属区域）：这个文明的专属区域格按「站在那格的人 + 几格」看到的格并进来；返回有没有这种区域 */
	XWCORE_API bool AddDistrictSight(const FXWWorld& World, FCivilizationHandle Civ, TSet<int32>& InOutTiles);

	/** 门扉互通（`GateLink`，门扉圣所，神的专属区域）：这个文明的人寻路时互通的格（本国专属区域格）；不到两处给空 */
	XWCORE_API void GetGateLinks(const FXWWorld& World, FCivilizationHandle Civ, TArray<int32>& Out);

	/** 国境外的无主地块上能不能建这种改良（`Unclaimed`）：离本国某座城的市中心 3 格以内（Hex3） */
	XWCORE_API bool CanBuildUnclaimed(const FXWWorld& World, FCivilizationHandle Civ, int32 Tile, FName ImprovementId);

	/** 国境外改良的产出给哪座城：能用这种改良的文明的城里，市中心离它最近的那座（Hex3 以内，同距离取先登记的）；没有 = 空 */
	XWCORE_API FCityHandle GetUnclaimedReceiver(const FXWWorld& World, int32 Tile);

	/** 哨石场报信（`EnemyAlert`，界面提示用）：本国这种改良几步内（步行）现在有哪些敌人；一个敌人只列一次 */
	struct FWatchAlert { int32 Tile = INDEX_NONE; FPersonHandle Enemy; int32 Steps = 0; };
	XWCORE_API void GetWatchAlerts(const FXWWorld& World, FCivilizationHandle Civ, TArray<FWatchAlert>& Out);
}
