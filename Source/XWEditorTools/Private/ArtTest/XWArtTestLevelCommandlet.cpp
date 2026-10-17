// Copyright Epic Games, Inc. All Rights Reserved.

#include "ArtTest/XWArtTestLevelCommandlet.h"

#include "Render/XWArtTestHex.h"
#include "AssetRegistry/AssetRegistryModule.h"
#include "Camera/CameraActor.h"
#include "Camera/CameraComponent.h"
#include "Components/DirectionalLightComponent.h"
#include "Engine/DirectionalLight.h"
#include "Engine/PostProcessVolume.h"
#include "Engine/World.h"
#include "GameFramework/WorldSettings.h"
#include "Misc/PackageName.h"
#include "UObject/Package.h"
#include "UObject/SavePackage.h"

DEFINE_LOG_CATEGORY_STATIC(LogXWArtTestLevel, Log, All);

UXWArtTestLevelCommandlet::UXWArtTestLevelCommandlet()
{
	IsClient = false;
	IsServer = false;
	IsEditor = true;
	LogToConsole = true;
}

int32 UXWArtTestLevelCommandlet::Main(const FString& Params)
{
	FString ImageDir;
	if (!FParse::Value(*Params, TEXT("ImageDir="), ImageDir) || ImageDir.IsEmpty())
	{
		UE_LOG(LogXWArtTestLevel, Error, TEXT("Usage: -run=XWArtTestLevel -ImageDir=<folder>"));
		return 1;
	}
	FPaths::NormalizeDirectoryName(ImageDir);

	const FString PackageName = TEXT("/Game/XW/Maps/L_XWArtTest");
	const FString FileName = FPackageName::LongPackageNameToFilename(PackageName, FPackageName::GetMapPackageExtension());

	// 只建内存里的新包，不读盘上的旧关卡（读了会和新世界撞名）；旧文件先删掉，否则存不进去。
	// 关卡全部由本工具生成，删了重跑即可还原
	if (IFileManager::Get().FileExists(*FileName) && !IFileManager::Get().Delete(*FileName, false, true))
	{
		UE_LOG(LogXWArtTestLevel, Error, TEXT("Cannot replace %s (open in an editor?)"), *FileName);
		return 1;
	}
	UPackage* Package = CreatePackage(*PackageName);
	UWorld* World = UWorld::CreateWorld(EWorldType::Editor, false, FName(TEXT("L_XWArtTest")), Package);
	World->SetFlags(RF_Public | RF_Standalone);
	World->GetWorldSettings()->DefaultGameMode = AXWArtTestGameMode::StaticClass();

	// 六边形小样：格心在原点
	AXWArtTestHex* Hex = World->SpawnActor<AXWArtTestHex>(FVector::ZeroVector, FRotator::ZeroRotator);
	Hex->ImageDir.Path = ImageDir;
	Hex->SetActorLabel(TEXT("ArtTestHex"));

	// 平行光：只有「受光」打开时才看得出来。强度 π lux 配下面的固定曝光，白色受光面约等于原色
	ADirectionalLight* Sun = World->SpawnActor<ADirectionalLight>(FVector(0, 0, 1000), FRotator(-50.0, 135.0, 0.0));
	Sun->GetComponent()->SetMobility(EComponentMobility::Movable);
	Sun->GetComponent()->SetIntensity(PI);
	Sun->SetActorLabel(TEXT("Sun"));

	// 相机：与游戏镜头相同的俯角、朝向，距离取游戏能拉到的最近（MinZoomDistance 1200），FOV 90
	const FRotator CameraRotation(-55.0, 90.0, 0.0);
	const FVector CameraLocation = FVector::ZeroVector - CameraRotation.Vector() * 1200.0;
	ACameraActor* Camera = World->SpawnActor<ACameraActor>(CameraLocation, CameraRotation);
	Camera->GetCameraComponent()->SetFieldOfView(90.0f);
	Camera->GetCameraComponent()->SetConstraintAspectRatio(false);
	Camera->SetActorLabel(TEXT("GameAngleCamera"));
	if (FByteProperty* AutoActivate = FindFProperty<FByteProperty>(ACameraActor::StaticClass(), TEXT("AutoActivateForPlayer")))
	{
		AutoActivate->SetPropertyValue_InContainer(Camera, uint8(EAutoReceiveInput::Player0));
	}

	// 全局后期：固定曝光、关色调曲线 / 泛光 / 暗角 / 局部曝光，不受光的贴图按原色显示
	APostProcessVolume* Post = World->SpawnActor<APostProcessVolume>();
	Post->bUnbound = true;
	FPostProcessSettings& S = Post->Settings;
	S.bOverride_AutoExposureMethod = true;
	S.AutoExposureMethod = AEM_Manual;
	S.bOverride_AutoExposureApplyPhysicalCameraExposure = true;
	S.AutoExposureApplyPhysicalCameraExposure = 0;
	S.bOverride_AutoExposureBias = true;
	S.AutoExposureBias = 0.0f;
	S.bOverride_LocalExposureHighlightContrastScale = true;
	S.LocalExposureHighlightContrastScale = 1.0f;
	S.bOverride_LocalExposureShadowContrastScale = true;
	S.LocalExposureShadowContrastScale = 1.0f;
	S.bOverride_ToneCurveAmount = true;
	S.ToneCurveAmount = 0.0f;
	S.bOverride_ExpandGamut = true;
	S.ExpandGamut = 0.0f;
	S.bOverride_BlueCorrection = true;
	S.BlueCorrection = 0.0f;
	S.bOverride_BloomIntensity = true;
	S.BloomIntensity = 0.0f;
	S.bOverride_VignetteIntensity = true;
	S.VignetteIntensity = 0.0f;
	Post->SetActorLabel(TEXT("ArtTestPostProcess"));

	FAssetRegistryModule::AssetCreated(World);
	Package->MarkPackageDirty();

	FSavePackageArgs SaveArgs;
	SaveArgs.TopLevelFlags = RF_Standalone;
	SaveArgs.SaveFlags = SAVE_NoError;
	const bool bSaved = UPackage::SavePackage(Package, World, *FileName, SaveArgs);

	World->DestroyWorld(false);

	if (!bSaved)
	{
		UE_LOG(LogXWArtTestLevel, Error, TEXT("Failed to save %s"), *FileName);
		return 1;
	}
	UE_LOG(LogXWArtTestLevel, Display, TEXT("Art test level saved: %s (images: %s)"), *FileName, *ImageDir);
	return 0;
}
