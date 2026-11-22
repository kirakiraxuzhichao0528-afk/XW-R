// Copyright Epic Games, Inc. All Rights Reserved.

#include "Render/XWLambLook.h"

#include "HAL/IConsoleManager.h"

#include "Camera/PlayerCameraManager.h"
#include "Components/DirectionalLightComponent.h"
#include "Components/ExponentialHeightFogComponent.h"
#include "Components/PostProcessComponent.h"
#include "Components/SkyLightComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "GameFramework/PlayerController.h"
#include "Kismet/KismetMaterialLibrary.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Materials/MaterialParameterCollection.h"
#include "Materials/MaterialInterface.h"
#include "Game/XWDemoGameMode.h"
#include "Render/XWMapRenderer.h"
#include "Game/XWGameLog.h"
#include "World/XWWorld.h"

namespace
{
	// 昼夜关键帧（同 Scripts/three/style_map.html 的 KEYS）：几点、天顶、地平、太阳色、太阳亮度、天光色、地面反光色、天光亮度、雾色、暗角、星星、白天程度
	struct FLambKey
	{
		float H;
		uint32 Top, Hor, SunC;
		float SunI;
		uint32 HemiS, HemiG;
		float HemiI;
		uint32 FogC;
		float Vig, Star, Day;
	};
	const FLambKey LambKeys[] =
	{
		{ 0.0f,  0x0b0a22, 0x2a2048, 0x9aa8ff, 0.7f, 0x5a52a0, 0x22161e, 1.0f,  0x15102a, 0.6f,  1.0f,  0.25f },
		{ 4.5f,  0x0f0f2c, 0x2e2650, 0x9aa8ff, 0.7f, 0x5a52a0, 0x22161e, 1.0f,  0x18142e, 0.6f,  1.0f,  0.25f },
		{ 6.2f,  0x3a4a8a, 0xf0a07a, 0xffb07a, 1.3f, 0xa894c8, 0x3a2a30, 0.95f, 0x6a4a6a, 0.5f,  0.15f, 0.65f },
		{ 9.0f,  0x5d9ad8, 0xc8e2ee, 0xfff1d8, 1.9f, 0xd8e0ff, 0x5a4a40, 1.1f,  0x9cb4c4, 0.38f, 0.0f,  1.0f },
		{ 15.5f, 0x5d9ad8, 0xd0e4ee, 0xfff0d0, 1.9f, 0xd8e0ff, 0x5a4a40, 1.1f,  0x9cb4c4, 0.38f, 0.0f,  1.0f },
		{ 18.0f, 0x3a2a6a, 0xf07a4a, 0xff8a50, 1.3f, 0xb084a8, 0x40202a, 0.95f, 0x6a3a52, 0.5f,  0.1f,  0.6f },
		{ 19.8f, 0x14102e, 0x40285a, 0x9aa8ff, 0.7f, 0x5a52a0, 0x22161e, 1.0f,  0x18122c, 0.6f,  0.8f,  0.3f },
		{ 24.0f, 0x0b0a22, 0x2a2048, 0x9aa8ff, 0.7f, 0x5a52a0, 0x22161e, 1.0f,  0x15102a, 0.6f,  1.0f,  0.25f },
	};
	FLinearColor Col(uint32 Hex) { return FLinearColor::FromSRGBColor(FColor((Hex >> 16) & 255, (Hex >> 8) & 255, Hex & 255)); }
	FLinearColor LerpCol(uint32 A, uint32 B, float T) { return Col(A) * (1.0f - T) + Col(B) * T; }

	// three.js 的方向（Y 朝上）→ UE（Z 朝上）：同模型导入的 (x, y, z) → (x, z, y)
	FVector FromThree(float X, float Y, float Z) { return FVector(X, Z, Y); }

	/** 钟点对 24 取模（负的也回到 0 ~ 24） */
	float Wrap24(float H) { return H - 24.0f * FMath::FloorToFloat(H / 24.0f); }
}

namespace XWFisheye
{
	static float GStrength = 0.0f;
	void SetStrength(float K) { GStrength = FMath::Max(0.0f, K); }
	FVector2D DisplayToRender(const FVector2D& Px, const FVector2D& ViewSize)
	{
		if (GStrength <= 0.0f || ViewSize.X <= 0.0f || ViewSize.Y <= 0.0f) { return Px; }
		const float H = ViewSize.Y * 0.5f, Aspect = ViewSize.X / ViewSize.Y;
		const FVector2D D = (Px - ViewSize * 0.5f) / H;
		const float Z = 1.0f / (1.0f + GStrength * (Aspect * Aspect + 1.0f));
		return ViewSize * 0.5f + D * (1.0f + GStrength * D.SizeSquared()) * Z * H;
	}
	FVector2D RenderToDisplay(const FVector2D& Px, const FVector2D& ViewSize)
	{
		if (GStrength <= 0.0f || ViewSize.X <= 0.0f || ViewSize.Y <= 0.0f) { return Px; }
		const float H = ViewSize.Y * 0.5f, Aspect = ViewSize.X / ViewSize.Y;
		const FVector2D S = (Px - ViewSize * 0.5f) / H;
		const float Rs = S.Size();
		if (Rs < 1e-6f) { return Px; }
		const float Z = 1.0f / (1.0f + GStrength * (Aspect * Aspect + 1.0f));
		float R = Rs;   // 解 Z·(r + K·r³) = Rs（牛顿法，几步就收敛）
		for (int32 I = 0; I < 6; ++I) { R -= (Z * (R + GStrength * R * R * R) - Rs) / (Z * (1.0f + 3.0f * GStrength * R * R)); }
		return ViewSize * 0.5f + S / Rs * R * H;
	}
}

UXWLambLookComponent::UXWLambLookComponent()
{
	PrimaryComponentTick.bCanEverTick = true;
	PrimaryComponentTick.bStartWithTickEnabled = true;
}

bool UXWLambLookComponent::WantedIn(const UWorld* World)
{
	return World && Cast<AXWDemoGameMode>(World->GetAuthGameMode()) && GetDefault<UXWLambLookComponent>()->bLambLook;
}

bool UXWLambLookComponent::IsActiveIn(const UWorld* World)
{
	if (!World) { return false; }
	for (TActorIterator<AXWMapRenderer> It(const_cast<UWorld*>(World)); It; ++It)
	{
		if (const UXWLambLookComponent* Look = It->FindComponentByClass<UXWLambLookComponent>())
		{
			if (Look->bLambLook) { return true; }
		}
	}
	return false;
}

void UXWLambLookComponent::BeginPlay()
{
	Super::BeginPlay();
	// 只在游戏地图里开（角色生成那张关卡也会生成渲染器画水面，那里照旧用演示关卡）
	if (!bLambLook || !UXWLambLookComponent::WantedIn(GetWorld())) { SetComponentTickEnabled(false); return; }
	Clock = StartHour;
	Hour = Wrap24(Clock);
	Build();
	Apply(true);
}

void UXWLambLookComponent::EndPlay(const EEndPlayReason::Type Reason)
{
	XWFisheye::SetStrength(0.0f);   // 离开地图（回前端）就不弯了
	Super::EndPlay(Reason);
}

void UXWLambLookComponent::SetHour(float InHour)
{
	const float Delta = Wrap24(InHour) - Hour;   // 记成偏移：之后照旧跟着年走
	Offset += Delta;
	Clock += Delta;
	Hour = Wrap24(Clock);
	Apply(true);
	if (bBuilt) { SkyLight->RecaptureSky(); }
}

int32 UXWLambLookComponent::CurrentTurn() const
{
	const AXWDemoGameMode* Mode = GetWorld() ? Cast<AXWDemoGameMode>(GetWorld()->GetAuthGameMode()) : nullptr;
	const FXWWorld* Sim = Mode ? Mode->GetSimWorld() : nullptr;
	return Sim ? Sim->GetCurrentTurn() : INDEX_NONE;
}

void UXWLambLookComponent::Build()
{
	AActor* Owner = GetOwner();
	if (!Owner || bBuilt) { return; }
	bBuilt = true;

	Sun = NewObject<UDirectionalLightComponent>(Owner, TEXT("LambSun"));
	Sun->SetupAttachment(this);
	Sun->SetAtmosphereSunLight(false);
	Sun->SetCastShadows(true);
	Sun->SetMobility(EComponentMobility::Movable);
	Sun->RegisterComponent();

	SkyLight = NewObject<USkyLightComponent>(Owner, TEXT("LambSkyLight"));
	SkyLight->SetupAttachment(this);
	SkyLight->SetMobility(EComponentMobility::Movable);
	SkyLight->SourceType = ESkyLightSourceType::SLS_CapturedScene;
	SkyLight->bLowerHemisphereIsBlack = false;
	SkyLight->RegisterComponent();

	Fog = NewObject<UExponentialHeightFogComponent>(Owner, TEXT("LambFog"));
	Fog->SetupAttachment(this);
	Fog->SetFogDensity(0.004f);
	Fog->SetFogHeightFalloff(0.05f);
	Fog->SetStartDistance(6000.0f);
	Fog->RegisterComponent();

	Dome = NewObject<UStaticMeshComponent>(Owner, TEXT("LambSkyDome"));
	Dome->SetupAttachment(this);
	Dome->SetStaticMesh(LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Sphere.Sphere")));
	Dome->SetWorldScale3D(FVector(4000.0f));   // 半径 2 千米，跟着镜头
	Dome->SetCastShadow(false);
	Dome->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	Dome->bVisibleInRayTracing = false;
	Dome->SetAbsolute(true, true, true);
	if (UMaterialInterface* SkyMat = LoadObject<UMaterialInterface>(nullptr, TEXT("/Game/XW/Materials/M_XWLambSky.M_XWLambSky")))
	{
		SkyMID = UMaterialInstanceDynamic::Create(SkyMat, this);
		Dome->SetMaterial(0, SkyMID);
	}
	else { UE_LOG(LogXW, Warning, TEXT("[XW.Lamb] M_XWLambSky missing (run Scripts/create_xw_lamb_look.py)")); }
	Dome->RegisterComponent();

	Post = NewObject<UPostProcessComponent>(Owner, TEXT("LambPost"));
	Post->SetupAttachment(this);
	Post->bUnbound = true;
	Post->Priority = 80.0f;   // 比「画面」后处理（90）低：曝光补偿那边照样能覆盖
	FPostProcessSettings& S = Post->Settings;
	S.bOverride_DynamicGlobalIlluminationMethod = true; S.DynamicGlobalIlluminationMethod = EDynamicGlobalIlluminationMethod::None;   // 地图上关 Lumen（用户定）
	S.bOverride_ReflectionMethod = true; S.ReflectionMethod = EReflectionMethod::ScreenSpace;
	S.bOverride_AutoExposureMethod = true; S.AutoExposureMethod = EAutoExposureMethod::AEM_Manual;
	S.bOverride_AutoExposureApplyPhysicalCameraExposure = true; S.AutoExposureApplyPhysicalCameraExposure = false;
	S.bOverride_AutoExposureBias = true; S.AutoExposureBias = ExposureBias;
	S.bOverride_BloomIntensity = true; S.BloomIntensity = 0.5f;
	S.bOverride_VignetteIntensity = true;
	S.bOverride_AmbientOcclusionIntensity = true; S.AmbientOcclusionIntensity = 0.35f;
	if (UMaterialInterface* ToonMat = LoadObject<UMaterialInterface>(nullptr, TEXT("/Game/XW/Materials/M_XWToonPost.M_XWToonPost")))
	{
		ToonMID = UMaterialInstanceDynamic::Create(ToonMat, this);
		ToonMID->SetScalarParameterValue(TEXT("LightRef"), ToonLightRef);
		ToonMID->SetScalarParameterValue(TEXT("Width"), InkWidth);
		S.AddBlendable(ToonMID, 1.0f);
	}
	else { UE_LOG(LogXW, Warning, TEXT("[XW.Lamb] M_XWToonPost missing (run Scripts/create_xw_lamb_look.py)")); }
	if (UMaterialInterface* FishMat = LoadObject<UMaterialInterface>(nullptr, TEXT("/Game/XW/Materials/M_XWFisheyePost.M_XWFisheyePost")))
	{
		FisheyeMID = UMaterialInstanceDynamic::Create(FishMat, this);
		FisheyeMID->SetScalarParameterValue(TEXT("K"), FisheyeStrength);
		S.AddBlendable(FisheyeMID, 1.0f);
		XWFisheye::SetStrength(FisheyeStrength);   // 点格子、标签照同一个强度换算
	}
	Post->RegisterComponent();
	UE_LOG(LogXW, Log, TEXT("[XW.Lamb] Look built: sun, sky light, fog, sky dome, toon post; start %.1f h, %.1f h per year"), Hour, HoursPerYear);
}

void UXWLambLookComponent::Apply(bool bMoveSun)
{
	if (!bBuilt) { return; }
	int32 I = 0;
	while (I < UE_ARRAY_COUNT(LambKeys) - 2 && LambKeys[I + 1].H <= Hour) { ++I; }
	const FLambKey& A = LambKeys[I];
	const FLambKey& B = LambKeys[I + 1];
	const float T = FMath::Clamp((Hour - A.H) / FMath::Max(B.H - A.H, 0.001f), 0.0f, 1.0f);
	auto L = [T](float X, float Y) { return X + (Y - X) * T; };

	// 太阳：6 点东升、18 点西落（同样张）；夜里光跟着月亮
	const float El = FMath::Sin((Hour - 6.0f) / 12.0f * PI), Az = (Hour - 6.0f) / 12.0f * PI;
	const FVector SunDir = FromThree(FMath::Cos(Az), FMath::Max(El, -1.0f), -0.35f).GetSafeNormal();
	const FVector MoonDir = FromThree(-FMath::Cos(Az), -El, -0.25f).GetSafeNormal();
	const bool bUp = El > -0.02f;
	const FVector LightDir = bUp ? SunDir : MoonDir;
	const float Fade = FMath::Min(1.0f, FMath::Abs(El) / 0.12f);
	if (bMoveSun)
	{
		Sun->SetWorldRotation((-LightDir).Rotation());
	}
	Sun->SetLightColor(LerpCol(A.SunC, B.SunC, T));
	Sun->SetIntensity(L(A.SunI, B.SunI) * (0.25f + 0.75f * Fade) * SunScale);

	SkyLight->SetLightColor(LerpCol(A.HemiS, B.HemiS, T));
	SkyLight->SetLowerHemisphereColor(LerpCol(A.HemiG, B.HemiG, T));
	SkyLight->SetIntensity(L(A.HemiI, B.HemiI) * SkyScale);

	Fog->SetFogInscatteringColor(LerpCol(A.FogC, B.FogC, T));

	if (SkyMID)
	{
		SkyMID->SetVectorParameterValue(TEXT("Top"), LerpCol(A.Top, B.Top, T));
		SkyMID->SetVectorParameterValue(TEXT("Hor"), LerpCol(A.Hor, B.Hor, T));
		SkyMID->SetVectorParameterValue(TEXT("SunDir"), FLinearColor(SunDir.X, SunDir.Y, SunDir.Z));
		SkyMID->SetVectorParameterValue(TEXT("SunCol"), bUp ? LerpCol(A.SunC, B.SunC, T) : FLinearColor::Black);
		SkyMID->SetVectorParameterValue(TEXT("MoonDir"), FLinearColor(MoonDir.X, MoonDir.Y, MoonDir.Z));
		SkyMID->SetScalarParameterValue(TEXT("Stars"), L(A.Star, B.Star));
		SkyMID->SetScalarParameterValue(TEXT("DiscOn"), SunDir.Z > -0.1f ? 1.0f : 0.0f);
		SkyMID->SetScalarParameterValue(TEXT("MoonOn"), MoonDir.Z > -0.1f ? 1.0f : 0.0f);
	}
	Post->Settings.VignetteIntensity = L(A.Vig, B.Vig);
	Post->Settings.AutoExposureBias = ExposureBias;
	if (ToonMID)
	{
		ToonMID->SetScalarParameterValue(TEXT("LightRef"), ToonLightRef);
		ToonMID->SetScalarParameterValue(TEXT("Width"), InkWidth);
	}
}

void UXWLambLookComponent::TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction)
{
	Super::TickComponent(DeltaTime, TickType, ThisTickFunction);
	if (!bBuilt) { return; }

	// 天空球跟着镜头
	if (const APlayerController* PC = GetWorld() ? GetWorld()->GetFirstPlayerController() : nullptr)
	{
		if (PC->PlayerCameraManager) { Dome->SetWorldLocation(PC->PlayerCameraManager->GetCameraLocation()); }
	}
	// 昼夜跟着游戏里的年走（第 196 问乙）：同一年里不动；换年时用 TransitionSeconds 走过去，一下子跨好几年（读档）直接跳
	if (!bCycle) { return; }
	const int32 Turn = CurrentTurn();
	if (Turn == INDEX_NONE) { return; }
	const float Want = StartHour + HoursPerYear * (float)Turn + Offset;
	if (Turn != SeenTurn)
	{
		const bool bJump = SeenTurn == INDEX_NONE || Turn < SeenTurn || Turn - SeenTurn > 3 || Want <= Clock;
		SeenTurn = Turn;
		if (bJump)
		{
			Clock = Want;
			Hour = Wrap24(Clock);
			Apply(true);
			SkyLight->RecaptureSky();
			return;
		}
		Rate = (Want - Clock) / FMath::Max(TransitionSeconds, 0.1f);
	}
	if (Clock < Want)
	{
		if (Rate <= 0.0f) { Rate = (Want - Clock) / FMath::Max(TransitionSeconds, 0.1f); }
		Clock = FMath::Min(Want, Clock + Rate * DeltaTime);
		Hour = Wrap24(Clock);
		Apply(true);   // 过渡这两三秒每帧挪太阳（一年一次，阴影重画几帧没关系）
		if (Clock >= Want) { SkyLight->RecaptureSky(); }
	}
}

// 开发命令：XW.Lamb.Hour <0 ~ 24> 跳到几点（截图看黎明、白天、黄昏、夜里）；XW.Lamb.Cycle 0 / 1 停 / 走昼夜
static FAutoConsoleCommandWithWorldAndArgs GXWLambHour(TEXT("XW.Lamb.Hour"), TEXT("Jumps the map's day-night cycle to an hour (0-24). Usage: XW.Lamb.Hour <hour>"),
	FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& Args, UWorld* World)
	{
		if (!World || Args.Num() < 1) { return; }
		for (TActorIterator<AXWMapRenderer> It(World); It; ++It)
		{
			if (UXWLambLookComponent* Look = It->FindComponentByClass<UXWLambLookComponent>()) { Look->SetHour(FCString::Atof(*Args[0])); UE_LOG(LogXW, Display, TEXT("[XW.Lamb] Hour %.2f"), Look->GetHour()); }
		}
	}));
static FAutoConsoleCommandWithWorldAndArgs GXWLambCycle(TEXT("XW.Lamb.Cycle"), TEXT("Stops (0) or runs (1) the map's day-night cycle. Usage: XW.Lamb.Cycle <0|1>"),
	FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& Args, UWorld* World)
	{
		if (!World || Args.Num() < 1) { return; }
		for (TActorIterator<AXWMapRenderer> It(World); It; ++It)
		{
			if (UXWLambLookComponent* Look = It->FindComponentByClass<UXWLambLookComponent>()) { Look->bCycle = FCString::Atoi(*Args[0]) != 0; }
		}
	}));
