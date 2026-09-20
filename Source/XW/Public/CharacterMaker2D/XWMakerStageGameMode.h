// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CharacterMaker2D/XWCM2DMakerGameMode.h"
#include "Look/XWLookSubsystem.h"
#include "XWMakerStageGameMode.generated.h"

class AXWCharacterOrbitPawn;
class AXWMapRenderer;

/**
 * ============================================================================
 * 捏人台 L_XWMakerStage（2026-09-19，WS · 工坊）
 * ============================================================================
 *
 *
 * 【⭐ 与基类的分工】
 *   ```
 *   基类 AXWCM2DMakerGameMode   七格平台 · 生成角色 · 存角色到 JSON   ⭐ 原样复用
 *   本类                        ⭐ 天空 · ⭐ 四周的水 · ⭐ 环绕相机     ⚠️ 换掉
 *   ```
 *   ⭐ 基类那四步是虚函数，⚠️ 所以这里**没有抄一份平台代码**。
 *
 * 【⭐⭐ 水是怎么来的】
 *   ⚠️ 水面不是独立件，它是 `AXWMapRenderer` 画的。
 *   ⭐ 所以这里起一个**最小的渲染器实例**，喂它一张**全是大洋的小地图** ——
 *      于是它只画一片水，一块陆地都没有。
 *
 *   ⚠️⚠️ 曾以为这条路会被「必须有一块陆地」挡住 —— ⭐ **查过了，不会**：
 *      那条约束在 `FWorldGenResult::ValidateForNewGame`（「真开局时亚当得有地方
 *      降生」），⚠️ 而渲染器的 `BuildFromWorld` 只查 `Map.IsValid()`。
 *      ⭐ 捏人台**不走开局校验**，所以什么都不用删。
 *
 * 【⭐ 天空用现成的】`UXWLookSubsystem` 流式加载 `XWLook_*`，
 *   ⚠️ 与前端、开局向导、暂停菜单**共用同一套** —— 别另造一个天空。
 * ============================================================================
 */
UCLASS()
class XW_API AXWMakerStageGameMode : public AXWCM2DMakerGameMode
{
	GENERATED_BODY()

public:
	AXWMakerStageGameMode();

	virtual void BeginPlay() override;

	/** ⭐ 用哪一档观感（天空 + 光照）。⏳ 默认晴天 */
	UPROPERTY(EditAnywhere, Category = "XW|Stage")
	EXWLook Look = EXWLook::DaySunny;

	/**
	 * ⭐ 水面铺多大（格）。⚠️ 只要能铺满镜头能拉到的最远处就够 ——
	 * ⚠️⚠️ 铺太大纯属浪费：每一格都是真的网格体。
	 */
	UPROPERTY(EditAnywhere, Category = "XW|Stage", meta = (ClampMin = "4"))
	int32 WaterTilesX = 24;

	UPROPERTY(EditAnywhere, Category = "XW|Stage", meta = (ClampMin = "4"))
	int32 WaterTilesY = 24;

	/**
	 * ⭐⭐ 水面比平台顶面**低多少** —— 平台因此像一座浮出水面的小岛。
	 *
	 * ⚠️⚠️ 这个参数是实机逼出来的：⭐ 一开始水面与平台在**同一高度**，
	 *    ⚠️ 于是水格与平台格**互相穿插**，⭐⭐ 角色整个被水挡住，
	 *    画面上只剩一片蓝 —— ⚠️ 而这在编译和测试里**完全看不出来**。
	 *
	 * ⏳ 数值待美术定：太小平台像浮在水面上，太大像立在坑里。
	 */
	UPROPERTY(EditAnywhere, Category = "XW|Stage", meta = (ClampMin = "0.0"))
	float WaterBelowPlatform = 220.0f;

	/** 正在用的环绕相机 */
	UPROPERTY(Transient, BlueprintReadOnly, Category = "XW|Stage")
	TObjectPtr<AXWCharacterOrbitPawn> OrbitPawn;

	/** ⭐ 只画水的那台渲染器 */
	UPROPERTY(Transient, BlueprintReadOnly, Category = "XW|Stage")
	TObjectPtr<AXWMapRenderer> WaterRenderer;

protected:
	/** ⚠️ 换成环绕相机 —— 基类那台是固定机位的 `ACameraActor` */
	virtual void SetupCamera() override;

private:
	/** ⭐ 起一台只画水的渲染器 */
	void BuildWater();

	/** ⭐ 挂天空（走 `UXWLookSubsystem`，与前端共用） */
	void ApplySky();
};
