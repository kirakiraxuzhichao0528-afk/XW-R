// Copyright Epic Games, Inc. All Rights Reserved.

#include "CharacterMaker2D/XWCharacterOrbitPawn.h"

#include "Camera/CameraComponent.h"
#include "Camera/PlayerCameraManager.h"
#include "GameFramework/PlayerController.h"
#include "Engine/Engine.h"
#include "Engine/GameViewportClient.h"
#include "GameFramework/SpringArmComponent.h"
#include "Game/XWGameLog.h"

AXWCharacterOrbitPawn::AXWCharacterOrbitPawn()
{
	PrimaryActorTick.bCanEverTick = true;

	SpringArm = CreateDefaultSubobject<USpringArmComponent>(TEXT("SpringArm"));
	SetRootComponent(SpringArm);

	// ⚠️ 关掉弹簧臂的碰撞探测 —— ⭐ 捏人台上没有需要躲的东西，
	//    而它会让镜头在角色和瓦片之间来回弹，看着像抖动。
	SpringArm->bDoCollisionTest = false;
	SpringArm->bUsePawnControlRotation = false;
	SpringArm->bEnableCameraLag = false;

	Camera = CreateDefaultSubobject<UCameraComponent>(TEXT("Camera"));
	Camera->SetupAttachment(SpringArm, USpringArmComponent::SocketName);
	Camera->bUsePawnControlRotation = false;
}

void AXWCharacterOrbitPawn::BeginPlay()
{
	Super::BeginPlay();

	Yaw = InitialYaw;
	Pitch = FMath::Clamp(InitialPitch, MinPitch, MaxPitch);
	Camera->SetFieldOfView(CameraFOV);

	ApplyTransform();

	// ⭐ 自己接管视角 —— ⚠️ GameMode 那边若已经 SetViewTarget 到别的相机，
	//    这里会把它抢回来；两处都设的话以后设的为准，⭐ 所以顺序要固定。
	if (APlayerController* PC = GetWorld()->GetFirstPlayerController())
	{
		PC->SetViewTarget(this);
	}
}

void AXWCharacterOrbitPawn::LogDiagnostics(const TCHAR* Tag) const
{
	// ⚠️ 这一块**没有测试盖得住**（要真渲染 + 真视口）——
	//    ⭐ 所以把关键读数打出来，否则"画面不对"只能靠猜。
	const APlayerController* PC = GetWorld() ? GetWorld()->GetFirstPlayerController() : nullptr;
	const AActor* ViewTarget = PC ? PC->GetViewTarget() : nullptr;

	FVector2D ViewportSize = FVector2D::ZeroVector;
	if (GEngine && GEngine->GameViewport)
	{
		GEngine->GameViewport->GetViewportSize(ViewportSize);
	}

	UE_LOG(LogXW, Display,
		TEXT("[XWOrbit:%s] view target=%s | viewport %.0fx%.0f (aspect %.3f) | FOV %.1f | focus (%.0f,%.0f,%.0f) | distance %.0f | camera world position (%.0f,%.0f,%.0f) | pitch %.1f yaw %.1f"),
		Tag,
		ViewTarget ? *ViewTarget->GetName() : TEXT("(none)"),
		ViewportSize.X, ViewportSize.Y, GetViewportAspect(),
		Camera ? Camera->FieldOfView : -1.0f,
		Focus.X, Focus.Y, Focus.Z, CurrentDistance,
		Camera ? Camera->GetComponentLocation().X : 0.0f,
		Camera ? Camera->GetComponentLocation().Y : 0.0f,
		Camera ? Camera->GetComponentLocation().Z : 0.0f,
		Pitch, Yaw);
}

void AXWCharacterOrbitPawn::FocusOn(const FVector& WorldFocus, float CharacterHeight)
{
	Focus = WorldFocus;
	CachedCharacterHeight = FMath::Max(CharacterHeight, 1.0f);

	RecomputeDistance();
	LogDiagnostics(TEXT("FocusOn"));
}

void AXWCharacterOrbitPawn::SetFramingRadius(float WorldRadius)
{
	FramingRadius = FMath::Max(WorldRadius, 0.0f);

	// ⚠️ 半径是在 `FocusOn` 之后才传进来的 —— ⭐ 所以要重算一次，
	//    否则距离还停在“只看角色”那个值上。
	RecomputeDistance();
	LogDiagnostics(TEXT("SetFramingRadius"));
}

void AXWCharacterOrbitPawn::RecomputeDistance()
{
	// ⚠️⚠️ **`CameraFOV` 是水平视野角**。
	//
	//   ⭐ UE 的 `SetFieldOfView` 设的是水平 FOV。直接拿它算高度，
	//      ⚠️ 在 16:9 下会把可见高度算大近一倍 ——
	//      ⭐⭐ 实测：本来该占 45% 画面的角色，**实际占了 80%**。
	//   ⚠️ 基类 `AXWCM2DMakerGameMode::SetupCamera` 用的是同一个错公式。
	const float Aspect     = GetViewportAspect();
	const float HalfHFovRad = FMath::DegreesToRadians(FMath::Max(CameraFOV, 5.0f) * 0.5f);
	const float HalfVFovRad = FMath::Atan(FMath::Tan(HalfHFovRad) / FMath::Max(Aspect, 0.1f));

	// --- ⭐ 一：按角色高，让它占满 `InitialScreenFraction` 的画面高 ---
	const float Fraction = FMath::Clamp(InitialScreenFraction, 0.1f, 0.9f);
	float Distance = (CachedCharacterHeight / Fraction) * 0.5f / FMath::Tan(HalfVFovRad);

	// --- ⭐⭐ 二：按取景半径，让**整座捏人台都进来** ---
	if (FramingRadius > 1.0f)
	{
		// ⚠️⚠️ 可用的是**右边没被面板盖住的那一条** ——
		//    ⭐ 按整个视口算的话，平台的左半会刚好藏在面板后面，
		//    ⚠️ 而读数上看起来是“取景完全正确”。
		float UsableFraction = 1.0f;
		{
			FVector2D ViewportSize = FVector2D::ZeroVector;
			if (GEngine && GEngine->GameViewport)
			{
				GEngine->GameViewport->GetViewportSize(ViewportSize);
			}
			if (ViewportSize.X > 1.0f && UIPanelWidthPx > 1.0f)
			{
				UsableFraction = FMath::Clamp(
					(float)(ViewportSize.X - UIPanelWidthPx) / (float)ViewportSize.X, 0.2f, 1.0f);
			}
		}

		const float Need = FramingRadius * FMath::Max(FramingMargin, 1.0f)
			/ (UsableFraction * FMath::Tan(HalfHFovRad));

		// ⭐⭐ 取**较大值** —— ⚠️ 取小的就等于没算 二。
		Distance = FMath::Max(Distance, Need);
	}

	TargetDistance = FMath::Clamp(Distance, MinDistance, MaxDistance);
	CurrentDistance = TargetDistance;

	// ⚠️ 算出来的距离被上限夹掉时要**出声** ——
	//    ⭐⭐ 否则表现是“参数传了但不起作用”，最难查。
	if (Distance > MaxDistance + 1.0f)
	{
		UE_LOG(LogXW, Warning,
			TEXT("[XW.Orbit] Framing needs %.0f but MaxDistance is only %.0f; clamped, the shot will be too tight."),
			Distance, MaxDistance);
	}

	ApplyTransform();
}

float AXWCharacterOrbitPawn::ComputePanelShift() const
{
	if (UIPanelWidthPx <= 1.0f)
	{
		return 0.0f;
	}

	FVector2D ViewportSize = FVector2D::ZeroVector;
	if (GEngine && GEngine->GameViewport)
	{
		GEngine->GameViewport->GetViewportSize(ViewportSize);
	}
	if (ViewportSize.X <= 1.0f)
	{
		return 0.0f;
	}

	// ⚠️ 面板比视口还宽时别把镜头甚开 —— ⭐ 夹到 80%。
	const float Panel = FMath::Min(UIPanelWidthPx, (float)ViewportSize.X * 0.8f);

	// ⭐⭐ 像素 → 世界单位：在焦点所在的那个深度上换算。
	//    ⚠️ 每帧重算 —— ⭐ 因为滑轮缩放会改 `CurrentDistance`，
	//       只在初始化时算一次的话，推近之后角色就飘出去了。
	const float HalfHFovRad = FMath::DegreesToRadians(FMath::Max(CameraFOV, 5.0f) * 0.5f);
	const float VisibleWidth = 2.0f * CurrentDistance * FMath::Tan(HalfHFovRad);
	const float UnitsPerPixel = VisibleWidth / (float)ViewportSize.X;

	return Panel * 0.5f * UnitsPerPixel;
}

void AXWCharacterOrbitPawn::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);

	APlayerController* PC = GetWorld() ? GetWorld()->GetFirstPlayerController() : nullptr;
	if (!PC)
	{
		return;
	}

	const bool bRotating = PC->IsInputKeyDown(EKeys::RightMouseButton);

	// --- ⭐⭐ 按住右键时锁住并隐藏光标 ---
	//
	//   ⚠️ 不锁的话，光标一撞到屏幕边缘鼠标增量就归零，⭐ 手感就是「转不过去」。
	//      地图相机那边踩过这个坑（用户实机反馈「换视角很慢」），这里照它的做法。
	if (bRotating != bWasRotating)
	{
		if (bRotating)
		{
			PC->SetInputMode(FInputModeGameOnly());
			PC->bShowMouseCursor = false;
		}
		else
		{
			// ⚠️ 松开要恢复 —— ⭐ 否则点不到捏人界面，也看不见光标在哪
			FInputModeGameAndUI Mode;
			Mode.SetLockMouseToViewportBehavior(EMouseLockMode::DoNotLock);
			Mode.SetHideCursorDuringCapture(false);
			PC->SetInputMode(Mode);
			PC->bShowMouseCursor = true;
		}
		bWasRotating = bRotating;
	}

	// --- 旋转 ---
	if (bRotating)
	{
		float MouseDX = 0.0f;
		float MouseDY = 0.0f;
		PC->GetInputMouseDelta(MouseDX, MouseDY);

		Yaw += MouseDX * RotateSpeed;
		Pitch = FMath::Clamp(Pitch + MouseDY * RotateSpeed, MinPitch, MaxPitch);
	}

	// --- 缩放 ---
	{
		const float Wheel = PC->GetInputAnalogKeyState(EKeys::MouseWheelAxis);
		if (!FMath::IsNearlyZero(Wheel))
		{
			// ⚠️ 上限**下限都要夹** —— ⭐ 没有下限的话滚过头会钻进角色体内
			TargetDistance = FMath::Clamp(
				TargetDistance - Wheel * ZoomStep, MinDistance, MaxDistance);
		}

		if (ZoomSmoothing > 0.0f)
		{
			CurrentDistance = FMath::FInterpTo(
				CurrentDistance, TargetDistance, DeltaSeconds, ZoomSmoothing);
		}
		else
		{
			CurrentDistance = TargetDistance;
		}
	}

	// ⚠️⚠️ **真正在渲染的 POV 要从相机管理器读**，不是从我们自己的组件读 ——
	//    ⭐ 组件上写着 35°，⚠️ 但视角目标是 Pawn 时走的是 `APawn::CalcCamera`，
	//       中间可能被别的东西接管。⭐⭐ 只有这一处的读数能解释画面。
	//    ⏳ 第 5 帧打一次就够（视口那时已经建好）。
	// ⚠️ 计数要**无条件自增** —— ⭐ 写在 && 右边会被短路求值吃掉，
	//    ⚠️ 那样计数器会停在 5，后面第 30 帧的截图永远不触发。
	++TickCount;

	if (!bLoggedRuntimePov && TickCount >= 5)
	{
		bLoggedRuntimePov = true;

		if (APlayerCameraManager* CamMgr = PC->PlayerCameraManager)
		{
			const FVector Loc = CamMgr->GetCameraLocation();
			UE_LOG(LogXW, Display,
				TEXT("[XWOrbit:Rendered] camera manager FOV %.1f | position (%.0f,%.0f,%.0f) | rotation %s | arm length %.0f | component FOV %.1f"),
				CamMgr->GetFOVAngle(), Loc.X, Loc.Y, Loc.Z,
				*CamMgr->GetCameraRotation().ToCompactString(),
				SpringArm ? SpringArm->TargetArmLength : -1.0f,
				Camera ? Camera->FieldOfView : -1.0f);
		}
		LogDiagnostics(TEXT("frame 5"));
	}


	ApplyTransform();
}

float AXWCharacterOrbitPawn::GetViewportAspect() const
{
	// ⚠️ 拿不到视口尺寸时退回 16:9 —— ⭐ 总比当成 1:1 好。
	if (GEngine && GEngine->GameViewport)
	{
		FVector2D Size = FVector2D::ZeroVector;
		GEngine->GameViewport->GetViewportSize(Size);
		if (Size.X > 0.0f && Size.Y > 0.0f)
		{
			return (float)(Size.X / Size.Y);
		}
	}
	return 16.0f / 9.0f;
}

void AXWCharacterOrbitPawn::ApplyTransform()
{
	// ⭐ 弹簧臂放在焦点上，臂长就是距离 —— ⚠️ 这样"绕着焦点转"是结构保证的，
	//    不需要每帧自己算相机位置再回头看（那种写法很容易在俯仰接近 ±90° 时翻掉）。
	SetActorLocation(Focus);
	SetActorRotation(FRotator(Pitch, Yaw, 0.0f));
	SpringArm->TargetArmLength = CurrentDistance;

	// ⭐⭐ 侧向偏移：把相机往**左**挪半个面板宽，
	//    ⭐ 角色在画面上就往右走，落到右侧可见区的中间。
	//
	//   ⚠️ `SocketOffset` 是在**弹簧臂的旋转坐标系**里算的 ——
	//      ⭐ 局部 +Y 就是相机的右手边，所以往左挪是负的。
	//      ⭐⭐ 这样它会**跟着镜头一起转**，不管环绕到哪个角度都成立。
	SpringArm->SocketOffset = FVector(0.0f, -ComputePanelShift(), 0.0f);
}
