// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "GameFramework/GameModeBase.h"

// ⚠️⚠️ **必须包含完整头文件**，不能只前置声明 `FXWWorld`。
//
//   ⭐ 下面用 `TUniquePtr<FXWWorld>` 持有世界，⚠️ 而 `TUniquePtr` 的析构
//      需要完整类型 —— ⭐⭐ 光在 .cpp 里写 `~AXWGameModeBase() = default`
//      **不够**：UHT 生成的代码也会实例化析构，那边看到的仍是不完整类型。
//   ⚠️ 症状是编译期 C4150「删除指向不完整类型的指针；没有调用析构函数」——
//      ⭐ 这个项目开了 WarningsAsErrors，所以它是硬错，不是静默泄漏。⭐⭐ 好事。
#include "World/XWWorld.h"
#include "XWGameModeBase.generated.h"

class AXWMapRenderer;

/**
 * ============================================================================
 * ⭐⭐⭐ 观察者模式（M8.9）—— **纯 AI 模拟，玩家只能看**
 * ============================================================================
 *
 * 【⚠️ 它是 M8 目标里点名的那一条】
 *
 *   > 「M6 之后立刻做**观察者模式**内部 demo：⭐ 纯 AI 模拟，玩家只能看。
 *   >   成本很低（差个日志界面），⭐⭐ **收益是把项目最大的风险提前引爆**」
 *
 *   ⭐ 那个风险是：⚠️⚠️ **八个 AI 自己跑三百回合，跑出来的东西好不好看。**
 *      ⭐⭐ 六十多栏观测数字回答不了这个问题 —— 只有看着它跑才行。
 *
 * 【⭐ 形态（2026-09-09 用户定）】
 *
 *   ⭐ PIE 里**真的看地图跑**；⏳ 模型**用白膜**，不做美术；
 *   ⚠️⚠️ **不做控件** —— 全部用**快捷键** + 屏幕文字。
 *
 *   ⭐⭐ 白膜 + 快捷键这条定得好：⚠️ 它把风险压回它该在的地方 ——
 *      要验的是「AI 跑得好不好看」，⭐ 不是「美术和 UI 框架行不行」。
 *
 * 【⚠️⚠️ 一个世界，不是两个】
 *
 *   ⭐ `AXWMapRenderer` 原本**自己又生成了一遍地图**
 *      （`RegenerateFromStoredParams`）—— ⚠️ 它不持有 `FXWWorld`。
 *   ⭐⭐ 于是这里做的第一件事是：**把模拟的世界交给渲染器画**，
 *      ⚠️ 而不是让它自己造一份看起来差不多的。
 *
 * 【⭐ 快捷键】
 *
 * ```
 * 空格      暂停 / 继续
 * 右方向键  单步一回合（⭐ 暂停时才有意义）
 * +  -      加速 / 减速
 * 1 2 3 4   切图层：城市 / 人 / 区域 / 神
 * H         显隐屏幕文字
 * ```
 * ============================================================================
 */
UCLASS()
class XW_API AXWGameModeBase : public AGameModeBase
{
	GENERATED_BODY()

public:
	AXWGameModeBase();

	/**
	 * ⚠️⚠️ 析构必须**写在 .cpp 里**（哪怕是空的）。
	 *
	 *   ⭐ 头文件里 `FXWWorld` 只是前置声明，⚠️ 而 `TUniquePtr` 的析构
	 *      需要**完整类型** —— ⭐⭐ 让编译器在这里生成的话，
	 *      它会 delete 一个不完整类型的指针：**析构函数不会被调用**。
	 *   ⚠️ 那是个静默的资源泄漏，编译器只给一个容易被忽略的警告。
	 */
	virtual ~AXWGameModeBase() override;

	virtual void BeginPlay() override;
	virtual void Tick(float DeltaSeconds) override;

	/** ⏳ 地图种子 —— ⚠️ 与长跑用同一个，好对照 */
	UPROPERTY(EditAnywhere, Category = "XW|Observer")
	int32 Seed = 20260906;

	UPROPERTY(EditAnywhere, Category = "XW|Observer")
	int32 MapWidth = 48;

	UPROPERTY(EditAnywhere, Category = "XW|Observer")
	int32 MapHeight = 32;

	UPROPERTY(EditAnywhere, Category = "XW|Observer")
	int32 CivilizationCount = 6;

	/** ⭐ 每秒跑几回合（⏳ 可用 +/- 调） */
	UPROPERTY(EditAnywhere, Category = "XW|Observer")
	float TurnsPerSecond = 2.0f;

	/** ⚠️ 跑到这一回合就停下 —— ⭐ 不设的话它会一直跑 */
	UPROPERTY(EditAnywhere, Category = "XW|Observer")
	int32 StopAtTurn = 600;

private:
	/**
	 * ⭐⭐ 这一局的世界。
	 *
	 * ⚠️ `FXWWorld` 不是 `UObject` —— ⭐ 用 `TUniquePtr` 持有，
	 *    ⭐⭐ 而**只有这里持有它**：渲染器只是拿来画，不拥有。
	 */
	TUniquePtr<FXWWorld> World;

	UPROPERTY()
	TObjectPtr<AXWMapRenderer> Renderer;

	float Accumulator = 0.0f;
	bool bPaused = false;
	bool bShowText = true;

	/** ⭐ 走一回合并刷新画面 */
	void StepOnce();

	/** ⭐ 屏幕上那几行字（⚠️ 不做控件，走 AddOnScreenDebugMessage） */
	void DrawOverlay();

	/** ⭐ 轮询快捷键 —— ⚠️ 走轮询而不是输入绑定：GameMode 拿不到输入 */
	void PollHotkeys();
};
