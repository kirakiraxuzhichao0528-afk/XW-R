// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Pawn.h"
#include "XWMapCameraPawn.generated.h"

class UCameraComponent;
class USpringArmComponent;
class AXWMapRenderer;
class APlayerController;

/**
 * ============================================================================
 * AXWMapCameraPawn —— 地图相机
 * ============================================================================
 *
 * 【自由镜头】
 *   右键拖动旋转与调俯仰，WASD / 中键拖动平移，滚轮缩放。
 *
 *   固定视角（俯仰与偏航写死）的理由是 2.5D 精灵放在 3D 地形上时，
 *      相机能转的话每个建筑都要多朝向图（或做成公告板）。
 *      地图上的建筑是 3D 模型，没有这条代价；看地形、查生成结果时自由镜头好用得多。
 *      要退回固定视角把 bFreeLook 关掉 —— 那套参数（CameraPitch / FixedYaw）**留着**。
 *
 * 【不横向回卷】
 *   **单张地图**（渲染器 bDrawWrapCopies 默认关）。
 *   相机的横坐标与纵向一样做限位，不 Fmod 回卷；拉远也看不到三张图拼接。
 *
 * 【输入用直接轮询，不走绑定】
 *   这是开发期的临时做法。正式的输入层要用 Enhanced Input + 资产配置，
 *      那时才有重绑定、手柄、上下文切换这些东西。
 *      现阶段直接读按键状态，好处是**零资产依赖**、不会因为输入配置没做好而卡住验证。
 * ============================================================================
 */
UCLASS()
class XW_API AXWMapCameraPawn : public APawn
{
	GENERATED_BODY()

public:
	AXWMapCameraPawn();

	virtual void BeginPlay() override;
	virtual void Tick(float DeltaSeconds) override;

	/** 俯视角度。负值为向下看 */
	UPROPERTY(EditAnywhere, Category = "XW|Camera")
	float CameraPitch = -55.0f;

	/**
	 * 自由镜头总开关（默认开）。
	 *
	 * 开：右键拖动改朝向与俯仰，WASD / 中键拖动平移，滚轮缩放。
	 * 关：退回固定视角 —— 用下面的 CameraPitch 与 FixedYaw，只能平移缩放。
	 *     见类注释「自由镜头」。
	 */
	UPROPERTY(EditAnywhere, Category = "XW|Camera")
	bool bFreeLook = true;

	/** 固定视角下的朝向。也是自由镜头的初始朝向 */
	UPROPERTY(EditAnywhere, Category = "XW|Camera")
	float FixedYaw = 90.0f;

	/**
	 * 右键拖动的旋转灵敏度（度 / 鼠标增量）。
	 *
	 * 默认 **1.0**（实机试过）。
	 *    转得慢的主因多半不是这个数，而是**光标没被捕获** ——
	 *       撞到屏幕边就转不动了。见 Tick 里的捕获处理。
	 */
	UPROPERTY(EditAnywhere, Category = "XW|Camera")
	float RotateSpeed = 1.0f;

	/** 中键拖动平移的灵敏度（世界单位 / 像素，会再乘以拉远倍数） */
	UPROPERTY(EditAnywhere, Category = "XW|Camera")
	float MiddleDragSpeed = 12.0f;

	/** 俯仰的上下限。⚠️ 不能贴到 ±90°，否则万向锁会让画面翻转 */
	UPROPERTY(EditAnywhere, Category = "XW|Camera")
	float MinCameraPitch = -85.0f;

	UPROPERTY(EditAnywhere, Category = "XW|Camera")
	float MaxCameraPitch = -8.0f;

	/**
	 * 仰望（地图渲染器卡「理性之树与天空屏障」）：俯仰一根拖动量连着。
	 * 拖到 MaxCameraPitch 后继续往上拖 LookDescendDegrees 度是「下落段」：俯仰停住，臂长从当时的值收到 GroundViewArm；
	 * 再往上是「抬头段」：镜头原地不动、镜头组件自己往上转，到 LookUpMaxPitch。往下拖原路回去；滚轮回到开始拖之前的俯角与臂长
	 */
	UPROPERTY(EditAnywhere, Category = "XW|Camera", meta = (DisplayName = "仰望：下落段（度）", ClampMin = "1.0"))
	float LookDescendDegrees = 20.0f;

	UPROPERTY(EditAnywhere, Category = "XW|Camera", meta = (DisplayName = "仰望：最高仰角（度）", ClampMin = "0.0", ClampMax = "80.0"))
	float LookUpMaxPitch = 60.0f;

	UPROPERTY(EditAnywhere, Category = "XW|Camera", meta = (DisplayName = "仰望：臂长（厘米）"))
	float GroundViewArm = 4000.0f;

	/** 仰望时镜头离脚下地块顶面至少多高（样张 2.4 米） */
	UPROPERTY(EditAnywhere, Category = "XW|Camera", meta = (DisplayName = "仰望：离地至少（厘米）"))
	float GroundViewMinHeight = 240.0f;

	/** 平移速度（每秒厘米），会随拉远而放大 */
	UPROPERTY(EditAnywhere, Category = "XW|Camera")
	float PanSpeed = 1600.0f;

	/** 缩放范围 */
	UPROPERTY(EditAnywhere, Category = "XW|Camera")
	float MinZoomDistance = 1200.0f;

	UPROPERTY(EditAnywhere, Category = "XW|Camera")
	float MaxZoomDistance = 14000.0f;

	/**
	 * 把最大拉远限制到「横向刚好看满一张图」。
	 *
	 * 渲染器默认在左右各画一份副本（bDrawWrapCopies），为的是
	 *    横向回卷时画面连续。但拉得太远就会**同时看见三张图**，
	 *    看起来像三张地图拼在一起。
	 *
	 * 开着这条，最大拉远按地图宽度与视场角算出来，
	 * 横向可见范围恰好不超过一张图宽，副本只在边缘补画面、不会成排出现。
	 */
	UPROPERTY(EditAnywhere, Category = "XW|Camera")
	bool bLimitZoomToMapWidth = false;

	/** 每格滚轮改变多少距离 */
	UPROPERTY(EditAnywhere, Category = "XW|Camera")
	float ZoomStep = 900.0f;

	/** 缩放的平滑程度，越大越跟手 */
	UPROPERTY(EditAnywhere, Category = "XW|Camera")
	float ZoomInterpSpeed = 10.0f;

	/** 把相机放到地图中心 */
	void FocusOnMapCenter();

	/**
	 * 移动焦点，并把横纵坐标都限位在单张地图加一圈余量之内。
	 *
	 * **不横向回卷** —— 地图只画一张，飞出去外面是空的。
	 */
	void SetFocusLocation(const FVector& NewLocation);

	/**
	 * 当前实际生效的最大拉远。
	 * 只在重新打开渲染器的左右副本（bDrawWrapCopies）时才有意义 ——
	 *    单张地图下拉多远都不会看见副本，所以 bLimitZoomToMapWidth 默认关。
	 */
	float GetEffectiveMaxZoom() const;

	/** 从场景里的渲染器读取地图尺寸，用于回卷与限位 */
	void UpdateMapBounds();

	/** MF.1：为 true 时不响应任何镜头输入（暂停菜单打开时由 PlayerController 设） */
	bool bInputLocked = false;

	/** 开发命令 `XW.Look.Goto` 用：让画面中心正好落在这个点上（点有高度时按当前俯角把焦点往前挪） */
	void FocusOnPoint(const FVector& Point);

	/** 开发命令 `XW.Look.Goto` 用：直接设缩放距离（夹在缩放范围内） */
	void SetZoomDistance(float Distance);

	/** 退出仰望：俯仰回到 MaxCameraPitch 以下、臂长回到开始拖之前（开发命令对格时用，直接到位） */
	void ExitLookUp();

	bool IsLookingUp() const { return LookDrag > 0.0f; }

	/** 开发命令 `XW.Look.Tree` 用：直接设朝向与俯仰拖动量（拖动量过了 MaxCameraPitch 就是仰望，同右键往上拖） */
	void SetView(float Yaw, float PitchDrag);

	float GetMapWorldWidth() const { return MapWorldWidth; }
	float GetMapWorldHeight() const { return MapWorldHeight; }

private:
	UPROPERTY(VisibleAnywhere, Category = "XW|Camera")
	TObjectPtr<USpringArmComponent> SpringArm;

	UPROPERTY(VisibleAnywhere, Category = "XW|Camera")
	TObjectPtr<UCameraComponent> Camera;

	/** 缓存场景里的地图渲染器，用来取地图尺寸做环绕与限位 */
	TWeakObjectPtr<AXWMapRenderer> MapRenderer;

	float TargetZoomDistance = 5100.0f;   // 默认镜头近一档（ZoomStep 900；Q-010，实机看了再定）

	/** 地图的世界尺寸。宽度用于横向回卷，高度用于纵向限位 */
	float MapWorldWidth = 0.0f;
	float MapWorldHeight = 0.0f;

	/** 自由镜头的当前朝向与俯仰。初值在 BeginPlay 里从 FixedYaw / CameraPitch 取 */
	float CurrentYaw = 90.0f;
	float CurrentPitch = -55.0f;

	/** 上一帧是否正在右键拖动 —— 用来在按下/松开的那一帧切换光标捕获 */
	bool bWasRotating = false;

	/** 仰望：拖过 MaxCameraPitch 的度数（0 = 平时；0 ~ LookDescendDegrees 下落段，再往上抬头段） */
	float LookDrag = 0.0f;
	/** 开始右键拖动时的俯仰与臂长：滚轮从仰望回到这里 */
	float SavedPitch = -55.0f;
	float SavedZoom = 5100.0f;
	/** 滚轮按下后正在回到 SavedPitch */
	bool bReturning = false;

	/** 把「俯仰 + 拖过的度数」拆回 CurrentPitch 与 LookDrag */
	void SetLookTotal(float Total);
	/** Tick 的几步（按这个次序调）：光标捕获、旋转与俯仰、缩放、平移 */
	void UpdateCursorCapture(APlayerController* PC, bool bRotating);
	void UpdateRotation(bool bRotating, float MouseDX, float MouseDY, float DeltaSeconds);
	void UpdateZoom(APlayerController* PC, float DeltaSeconds);
	void UpdatePan(APlayerController* PC, bool bRotating, float MouseDX, float MouseDY, float DeltaSeconds);
	/** 仰望时：臂长、镜头抬头、离地兜底 */
	void ApplyLook(float DeltaSeconds);
};
