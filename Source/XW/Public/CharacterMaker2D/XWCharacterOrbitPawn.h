// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Pawn.h"
#include "XWCharacterOrbitPawn.generated.h"

class UCameraComponent;
class USpringArmComponent;

/**
 * ============================================================================
 * AXWCharacterOrbitPawn —— 捏人台的环绕相机（2026-09-19，WS · 工坊）
 * ============================================================================
 *
 * 【⚠️ 它与地图相机不是一回事】
 *   `AXWMapCameraPawn` 是**自由平移**的：WASD 走、中键拖、可以飞到地图任何角落。
 *   ⭐ 这一台是**环绕**的：焦点钉死在角色身上，只能绕着看。
 *   ⚠️ 别想着把两者合成一个 —— 「能不能平移」是它们最根本的区别，
 *      ⭐ 合起来之后每个操作都要先问一句"现在是哪种模式"。
 *
 * 【操作】（用户 2026-09-19 定）
 *   ```
 *   右键拖动   上下左右旋转视角
 *   滚轮       缩放推进
 *   ```
 *
 * 【⭐ 距离上下限可参数化】用户点名要的：「滚轮缩放推进的最大距离要可以参数化设置」。
 *   ⚠️ `MinDistance` 也要有 —— ⭐ 没有下限的话滚过头会**穿进角色体内**，
 *      画面上是一片糊掉的精灵，看着像渲染坏了。
 *
 * 【⚠️ 输入用直接轮询，不走绑定】
 *   与 `AXWMapCameraPawn` 同一个理由：⭐ 开发期零资产依赖，
 *   ⏳ 正式的输入层（Enhanced Input + 重绑定 + 手柄）等 UI 定稿后再做。
 * ============================================================================
 */
UCLASS()
class XW_API AXWCharacterOrbitPawn : public APawn
{
	GENERATED_BODY()

public:
	AXWCharacterOrbitPawn();

	virtual void BeginPlay() override;
	virtual void Tick(float DeltaSeconds) override;

	/**
	 * ⭐⭐ 把镜头锁到这个位置上，并按角色高度定好初始距离。
	 *
	 * ⚠️ 传的是**可见精灵的中心与高度**，不是 Actor 的 bounds ——
	 *    ⭐ 后者把藏起来的武器也算进去，⚠️ 实测差了快一半，
	 *       照它取景会一直偏小、偏高（这是捏人关卡踩过的坑）。
	 */
	void FocusOn(const FVector& WorldFocus, float CharacterHeight);

	/**
	 * ⭐⭐ 取景时要容下的**世界半径**（米制单位）。
	 *
	 * ⚠️⚠️ 只按角色高度取景的话，**捏人台会被砍掉一大圈** ——
	 *    ⭐ 七格平台横跨约 630，而角色才 100 高。
	 *    ⭐⭐ 所以距离取**两者算出来的较大值**。
	 */
	void SetFramingRadius(float WorldRadius);

	/** 当前焦点 */
	const FVector& GetFocus() const { return Focus; }

	/** ⭐ 把关键读数打出来 —— ⚠️ 这一块测试盖不住，只能靠读数判断 */
	void LogDiagnostics(const TCHAR* Tag) const;

	/** ⭐ 当前镜头距离 —— 调参与诊断用 */
	float GetCurrentDistance() const { return CurrentDistance; }

	// --- ⭐ 可调参数 ---------------------------------------------------

	/**
	 * ⭐⭐ 滚轮能推进到多近 —— **必须大于 0**。
	 * ⚠️ 太小会让镜头钻进角色里，画面变成一片糊掉的精灵。
	 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "XW|Orbit",
		meta = (ClampMin = "10.0"))
	float MinDistance = 80.0f;

	/**
	 * ⭐ 滚轮能拉到多远（用户点名要可参数化的那一项）。
	 *
	 * ⚠️⚠️ 1200 **装不下整座捏人台** ——
	 *    ⭐ 七格平台半径约 315，在 35° 水平 FOV 下要退到一千七以外才包得住；
	 *    ⚠️ 上限卡在 1200 的话，初始距离会被**默默夹掉**，
	 *       ⭐⭐ 表现就是“我把取景半径传进去了，平台还是没露全”。
	 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "XW|Orbit",
		meta = (ClampMin = "50.0"))
	float MaxDistance = 4000.0f;

	/**
	 * ⭐ 取景的宽余倍率 —— 1.0 = 刚好贴边。
	 * ⚠️ 刚好贴边看着很憑，⭐ 而且镜头一转角落就出界了。
	 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "XW|Orbit",
		meta = (ClampMin = "1.0"))
	float FramingMargin = 1.15f;

	/** ⭐ 一格滚轮走多少距离 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "XW|Orbit",
		meta = (ClampMin = "1.0"))
	float ZoomStep = 60.0f;

	/** 缩放的平滑速度（每秒插值比例）。0 = 不平滑 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "XW|Orbit",
		meta = (ClampMin = "0.0"))
	float ZoomSmoothing = 12.0f;

	/**
	 * 右键拖动的灵敏度（度 / 像素）。
	 *
	 * ⚠️⚠️ **与 `AXWMapCameraPawn::RotateSpeed` 对齐成 1.0**（2026-09-19 实机反馈）。
	 *    ⭐ 一开始拍脑袋写了 0.35 —— ⚠️ 只有地图相机的三分之一，
	 *       用户第一次转视角就说「灵敏度很低」。
	 *    ⭐⭐ 两台相机的手感应该一致：**同一个游戏里右键拖动的快慢不该有两种**。
	 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "XW|Orbit")
	float RotateSpeed = 1.0f;

	/**
	 * ⭐ 俯仰的上下限。
	 * ⚠️ 不夹的话能转到角色正上方与正下方 —— ⭐ 而角色是**2D 精灵**，
	 *    从正上方看是一条线，从正下方看是倒着的一条线。
	 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "XW|Orbit")
	float MinPitch = -75.0f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "XW|Orbit")
	float MaxPitch = 60.0f;

	/** 相机视野角 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "XW|Orbit")
	float CameraFOV = 35.0f;

	/**
	 * ⭐ 初始时角色占画面高度的比例，初始距离由它反推。
	 * ⚠️ 比直接写死距离好：⭐ 角色戴不戴头盔高度就差三成。
	 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "XW|Orbit",
		meta = (ClampMin = "0.1", ClampMax = "0.9"))
	float InitialScreenFraction = 0.45f;

	/**
	 * ⭐⭐ 左侧 UI 面板的宽度（像素）——
	 * ⭐ 镜头会向左偏移半个面板宽，让角色**落在右边没被遮住的那块区域的中间**。
	 *
	 * ⚠️⚠️ 不做这个补偿的话，角色会居在**整个视口**的中间 ——
	 *    ⚠️ 而左半边被面板盖着，看起来就是“角色偏左、快贴到面板上”。
	 *
	 * ⏳ 0 = 不偏移。
	 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "XW|Orbit", meta = (ClampMin = "0.0"))
	float UIPanelWidthPx = 0.0f;

	/** 初始朝向。⚠️ 精灵正面朝 −Y，所以偏航 90° 时相机站在 −Y 一侧 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "XW|Orbit")
	float InitialYaw = 90.0f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "XW|Orbit")
	float InitialPitch = -8.0f;

private:
	UPROPERTY(VisibleAnywhere, Category = "XW|Orbit")
	TObjectPtr<USpringArmComponent> SpringArm;

	UPROPERTY(VisibleAnywhere, Category = "XW|Orbit")
	TObjectPtr<UCameraComponent> Camera;

	/** 环绕的中心 */
	FVector Focus = FVector::ZeroVector;

	/** ⭐ 取景要容下的半径（0 = 只按角色高）*/
	float FramingRadius = 0.0f;

	/** ⚠️ 角色高 —— ⭐ 重算距离时要用 */
	float CachedCharacterHeight = 100.0f;

	/** 目标距离（滚轮改它），当前距离向它插值 */
	float TargetDistance = 400.0f;
	float CurrentDistance = 400.0f;

	float Yaw = 90.0f;
	float Pitch = -8.0f;

	/** ⚠️ 右键按下/松开的沿，用来切换光标捕获 */
	bool bWasRotating = false;

	/** ⏳ 诊断用：第 5 帧打一次实际渲染的 POV */
	int32 TickCount = 0;
	bool bLoggedRuntimePov = false;

	/** ⭐ 视口宽高比 —— ⚠️ FOV 是水平的，换算成垂直要用它 */
	float GetViewportAspect() const;

	/** ⭐ 按角色高与取景半径重算初始距离 */
	void RecomputeDistance();

	/** ⭐⭐ 算出让角色落在右侧可见区中间所需的侧向偏移 */
	float ComputePanelShift() const;

	void ApplyTransform();
};
