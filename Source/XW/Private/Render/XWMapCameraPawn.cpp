// Copyright Epic Games, Inc. All Rights Reserved.

#include "Render/XWMapCameraPawn.h"

#include "Camera/CameraComponent.h"
#include "EngineUtils.h"
#include "GameFramework/PlayerController.h"
#include "GameFramework/SpringArmComponent.h"
#include "Render/XWMapRenderer.h"
#include "HAL/IConsoleManager.h"

namespace
{
	// 截近景用（像素化 3D 落地 L-1f）：把镜头对到某一格
	void XWLookGoto(const TArray<FString>& Args, UWorld* World)
	{
		if (!World || Args.Num() < 2)
		{
			UE_LOG(LogTemp, Display, TEXT("Usage: XW.Look.Goto <col> <row> [distance]"));
			return;
		}
		AXWMapRenderer* Renderer = nullptr;
		for (TActorIterator<AXWMapRenderer> It(World); It; ++It) { Renderer = *It; break; }
		if (!Renderer || Renderer->GetLastMapWidth() <= 0) { return; }
		const int32 Col = FCString::Atoi(*Args[0]);
		const int32 Row = FCString::Atoi(*Args[1]);
		const FVector Anchor = Renderer->GetTileIconAnchor(Row * Renderer->GetLastMapWidth() + Col);
		for (TActorIterator<AXWMapCameraPawn> It(World); It; ++It)
		{
			It->FocusOnPoint(Anchor);
			if (Args.Num() > 2) { It->SetZoomDistance(FCString::Atof(*Args[2])); }
			UE_LOG(LogTemp, Display, TEXT("[XW.Look] Goto %d,%d -> %s"), Col, Row, *Anchor.ToString());
			break;
		}
	}

	FAutoConsoleCommandWithWorldAndArgs GXWLookGotoCmd(TEXT("XW.Look.Goto"),
		TEXT("Moves the map camera to a tile: XW.Look.Goto <col> <row> [distance]"),
		FConsoleCommandWithWorldAndArgsDelegate::CreateStatic(&XWLookGoto));
}

AXWMapCameraPawn::AXWMapCameraPawn()
{
	PrimaryActorTick.bCanEverTick = true;
	bUseControllerRotationYaw = false;

	RootComponent = CreateDefaultSubobject<USceneComponent>(TEXT("Focus"));

	SpringArm = CreateDefaultSubobject<USpringArmComponent>(TEXT("SpringArm"));
	SpringArm->SetupAttachment(RootComponent);
	SpringArm->TargetArmLength = TargetZoomDistance;

	// 视角写死：不继承控制器旋转，也不做碰撞回缩 —— 地图相机不需要躲障碍物
	SpringArm->bUsePawnControlRotation = false;
	SpringArm->bInheritPitch = false;
	SpringArm->bInheritYaw = false;
	SpringArm->bInheritRoll = false;
	SpringArm->bDoCollisionTest = false;
	SpringArm->bEnableCameraLag = true;
	SpringArm->CameraLagSpeed = 12.0f;

	Camera = CreateDefaultSubobject<UCameraComponent>(TEXT("Camera"));
	Camera->SetupAttachment(SpringArm, USpringArmComponent::SocketName);
	Camera->bUsePawnControlRotation = false;
}

void AXWMapCameraPawn::BeginPlay()
{
	Super::BeginPlay();

	// 初始朝向沿用固定视角那套参数：Yaw 90° 镜头朝 +Y 看，
	// 地图行号沿 +Y 增大，所以屏幕上方是行号小的一侧（北），与调试图一致。
	CurrentYaw = FixedYaw;
	CurrentPitch = FMath::Clamp(CameraPitch, MinCameraPitch, MaxCameraPitch);

	SpringArm->SetWorldRotation(FRotator(CurrentPitch, CurrentYaw, 0.0f));
	SpringArm->TargetArmLength = TargetZoomDistance;

	UpdateMapBounds();
	FocusOnMapCenter();
}

void AXWMapCameraPawn::UpdateMapBounds()
{
	if (!MapRenderer.IsValid())
	{
		for (TActorIterator<AXWMapRenderer> It(GetWorld()); It; ++It)
		{
			MapRenderer = *It;
			break;
		}
	}

	const AXWMapRenderer* Renderer = MapRenderer.Get();
	if (!Renderer)
	{
		MapWorldWidth = 0.0f;
		MapWorldHeight = 0.0f;
		return;
	}

	const int32 MapWidth = Renderer->GetLastMapWidth();
	const int32 MapHeight = Renderer->GetLastMapHeight();

	MapWorldWidth = Renderer->GetMapWorldWidth(MapWidth);
	MapWorldHeight = MapHeight * 1.5f * Renderer->HexRadius;

	TargetZoomDistance = FMath::Clamp(
		TargetZoomDistance, MinZoomDistance, GetEffectiveMaxZoom());
}

void AXWMapCameraPawn::FocusOnMapCenter()
{
	if (MapWorldWidth <= 0.0f)
	{
		return;
	}
	SetFocusLocation(FVector(MapWorldWidth * 0.5f, MapWorldHeight * 0.5f, 0.0f));
}

void AXWMapCameraPawn::FocusOnPoint(const FVector& Point)
{
	// 焦点在 Z = 0 平面上；镜头沿视线看下去，高 h 的点落在焦点「往镜头这边」h / tan(俯角) 处
	const float Down = FMath::Max(FMath::Abs(CurrentPitch), 5.0f);
	const FVector Forward = FRotator(0.0f, CurrentYaw, 0.0f).Vector();
	SetFocusLocation(FVector(Point.X, Point.Y, 0.0f) + Forward * (Point.Z / FMath::Tan(FMath::DegreesToRadians(Down))));
}

void AXWMapCameraPawn::SetZoomDistance(float Distance)
{
	TargetZoomDistance = FMath::Clamp(Distance, MinZoomDistance, GetEffectiveMaxZoom());
	// 布告、剧情开着时 Tick 不走缩放插值（输入锁住），这里直接到位
	SpringArm->TargetArmLength = TargetZoomDistance;
}

void AXWMapCameraPawn::SetFocusLocation(const FVector& NewLocation)
{
	FVector Location = NewLocation;
	Location.Z = 0.0f;

	if (MapWorldWidth > 0.0f)
	{
		// ⚠️ 2026-09-10 起地图只画一张，横向不再回卷 ——
		//    回卷会把相机瞬移到另一头，而那一头现在是空的。
		//    横纵一律限位，各留一圈余量让边缘也能看全。
		const float MarginX = MapWorldWidth * 0.15f;
		const float MarginY = MapWorldHeight * 0.15f;

		Location.X = FMath::Clamp(Location.X, -MarginX, MapWorldWidth + MarginX);
		Location.Y = FMath::Clamp(Location.Y, -MarginY, MapWorldHeight + MarginY);
	}

	SetActorLocation(Location);
}

void AXWMapCameraPawn::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);

	APlayerController* PC = Cast<APlayerController>(GetController());
	if (!PC)
	{
		return;
	}

	if (MapWorldWidth <= 0.0f)
	{
		UpdateMapBounds();
	}

	// MF.1：暂停菜单打开时镜头不响应输入（画面照常渲染，不做引擎级暂停）
	if (bInputLocked)
	{
		if (bWasRotating)
		{
			PC->bShowMouseCursor = true;
			bWasRotating = false;
		}
		return;
	}

	auto Down = [PC](const FKey& Key) { return PC->IsInputKeyDown(Key); };

	// -----------------------------------------------------------------
	// 旋转与俯仰 —— 右键拖动
	// -----------------------------------------------------------------
	const bool bRotating = bFreeLook && Down(EKeys::RightMouseButton);

	// ⭐⭐ 按住右键时**锁住并隐藏光标**，照编辑器视口那套来。
	//
	// ⚠️ 用户实机反馈「换视角很慢」。⭐ 主因多半不是灵敏度，而是光标没被捕获：
	//    光标一撞到屏幕边缘，鼠标增量就归零，手感就是「转不过去」。
	//    编辑器视口右键拖动时会隐藏并锁住光标，所以能一直转 —— 这里照做。
	//
	// ⚠️ 编辑器视口那台相机是 FEditorViewportClient，**只存在于编辑器**，
	//    PIE 里用不了，只能把它的行为学过来。
	if (bRotating != bWasRotating)
	{
		if (bRotating)
		{
			PC->SetInputMode(FInputModeGameOnly());
			PC->bShowMouseCursor = false;
		}
		else
		{
			// 松开右键恢复原状 —— 否则点不到 UI，也看不见光标在哪
			FInputModeGameAndUI Mode;
			Mode.SetLockMouseToViewportBehavior(EMouseLockMode::DoNotLock);
			Mode.SetHideCursorDuringCapture(false);
			PC->SetInputMode(Mode);
			PC->bShowMouseCursor = true;
		}
		bWasRotating = bRotating;
	}

	float MouseDX = 0.0f;
	float MouseDY = 0.0f;
	PC->GetInputMouseDelta(MouseDX, MouseDY);

	if (bRotating)
	{
		CurrentYaw += MouseDX * RotateSpeed;

		// ⚠️ 俯仰要夹住。贴到 ±90° 会撞上万向锁，画面会突然翻转。
		CurrentPitch = FMath::Clamp(
			CurrentPitch + MouseDY * RotateSpeed, MinCameraPitch, MaxCameraPitch);
	}

	if (bFreeLook)
	{
		SpringArm->SetWorldRotation(FRotator(CurrentPitch, CurrentYaw, 0.0f));
	}

	// -----------------------------------------------------------------
	// 缩放
	// -----------------------------------------------------------------
	// 直接读滚轮的模拟量，不经过输入绑定 —— 见头文件说明。
	const float WheelDelta = PC->GetInputAnalogKeyState(EKeys::MouseWheelAxis);
	if (!FMath::IsNearlyZero(WheelDelta))
	{
		TargetZoomDistance = FMath::Clamp(
			TargetZoomDistance - WheelDelta * ZoomStep,
			MinZoomDistance, GetEffectiveMaxZoom());
	}

	SpringArm->TargetArmLength = FMath::FInterpTo(
		SpringArm->TargetArmLength, TargetZoomDistance, DeltaSeconds, ZoomInterpSpeed);
	// 差半厘米就直接到位：插值尾巴拖很久的话，像素格的锚点会一直跟着镜头走（见 SetPixelPostFocusDistance）
	if (FMath::Abs(SpringArm->TargetArmLength - TargetZoomDistance) < 0.5f) { SpringArm->TargetArmLength = TargetZoomDistance; }

	// 像素对齐（L-2b）：把焦点距离报给渲染器的像素化后处理
	if (AXWMapRenderer* Renderer = MapRenderer.Get())
	{
		Renderer->SetPixelPostFocusDistance(SpringArm->TargetArmLength, Camera ? Camera->GetComponentLocation() : GetActorLocation());
	}

	// -----------------------------------------------------------------
	// 平移 —— WASD 与中键拖动
	// -----------------------------------------------------------------
	// ⭐ 方向按**当前朝向**算，不是世界轴。转了 90° 之后按 W 还往世界 -Y 走的话，
	//    操作会立刻错乱。
	//
	// ⚠️⚠️ **屏幕上方对应的是弹簧臂 Forward 的反向**（2026-09-10 实机验证）。
	//    第一版按 `YawOnly.Vector()` 当作「镜头看向的方向」，结果 WASD 四个方向全反。
	//    ⭐ 这与本文件原有注释「屏幕上方对应行号小的一侧（北）」是一致的：
	//       默认 Yaw 90° 下，行号小的一侧是世界 −Y，正是 Forward 的反向。
	//    ⚠️ 所以这里必须整体取负，不要看到 `-` 就以为是多余的。
	const FRotator YawOnly(0.0f, CurrentYaw, 0.0f);
	const FVector ViewForward = -YawOnly.Vector();                                  // 屏幕上方
	const FVector ViewRight = -FRotationMatrix(YawOnly).GetScaledAxis(EAxis::Y);    // 屏幕右方

	FVector2D PanInput = FVector2D::ZeroVector;

	if (Down(EKeys::W) || Down(EKeys::Up))    { PanInput.Y += 1.0f; }
	if (Down(EKeys::S) || Down(EKeys::Down))  { PanInput.Y -= 1.0f; }
	if (Down(EKeys::A) || Down(EKeys::Left))  { PanInput.X -= 1.0f; }
	if (Down(EKeys::D) || Down(EKeys::Right)) { PanInput.X += 1.0f; }

	if (!PanInput.IsNearlyZero())
	{
		PanInput.Normalize();

		// 平移速度随拉远而放大 —— 否则拉到最远时挪半天挪不动一块大陆
		const float ZoomScale = SpringArm->TargetArmLength / MinZoomDistance;
		const float Speed = PanSpeed * ZoomScale * DeltaSeconds;

		// ⚠️⚠️ 2026-09-23 用户实机反馈：WASD 四向全反。上面 ViewForward/ViewRight
		//    的推导（连同那段 2026-09-10 的"已验证"注释）在这次实机测试里不成立——
		//    以这次的直接反馈为准，整体取负修正。⚠️ 只改键盘平移这一处，
		//    下面中键拖动那段还没人工验证过，不跟着动，免得把两个未知数搅在一起。
		const FVector Delta =
			-(ViewForward * PanInput.Y + ViewRight * PanInput.X) * Speed;

		SetFocusLocation(GetActorLocation() + FVector(Delta.X, Delta.Y, 0.0f));
	}

	// 中键拖动平移：和右键旋转互斥，同时按下时以旋转为准。
	// ⏳ 手感与方向**尚未人工验证**，若拖反了把这里的两个符号取反即可。
	if (bFreeLook && !bRotating && Down(EKeys::MiddleMouseButton))
	{
		const float ZoomScale = SpringArm->TargetArmLength / MinZoomDistance;
		const float DragSpeed = MiddleDragSpeed * ZoomScale;

		// 让画面跟着手走：鼠标往右拖，内容往右移 → 焦点往左移，所以取负
		const FVector Delta =
			(ViewRight * -MouseDX + ViewForward * -MouseDY) * DragSpeed;

		SetFocusLocation(GetActorLocation() + FVector(Delta.X, Delta.Y, 0.0f));
	}
}

float AXWMapCameraPawn::GetEffectiveMaxZoom() const
{
	if (!bLimitZoomToMapWidth || MapWorldWidth <= 0.0f || !Camera)
	{
		return MaxZoomDistance;
	}

	// 视锥在焦点平面上的横向可见宽度 ≈ 2 * 臂长 * tan(水平视场角 / 2)。
	// 要求它不超过一张图宽，反解出臂长上限。
	//
	// ⭐ 84 格 × √3 × 100 ≈ 14549 的中图、默认 90° 视场角下，
	//    上限约 7274 —— 刚好能看满一整张图，再远就开始看见副本了。
	const float HalfFovRadians = FMath::DegreesToRadians(
		FMath::Clamp(Camera->FieldOfView, 10.0f, 170.0f) * 0.5f);
	const float TanHalfFov = FMath::Max(FMath::Tan(HalfFovRadians), KINDA_SMALL_NUMBER);

	const float WidthLimited = MapWorldWidth / (2.0f * TanHalfFov);

	// ⚠️ 不能低于最小拉远，否则小地图上滚轮会失效
	return FMath::Max(MinZoomDistance, FMath::Min(MaxZoomDistance, WidthLimited));
}
