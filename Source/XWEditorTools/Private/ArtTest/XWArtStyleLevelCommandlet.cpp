// Copyright Epic Games, Inc. All Rights Reserved.

#include "ArtTest/XWArtStyleLevelCommandlet.h"

#include "Render/XWArtStyleSample.h"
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

DEFINE_LOG_CATEGORY_STATIC(LogXWArtStyleLevel, Log, All);

UXWArtStyleLevelCommandlet::UXWArtStyleLevelCommandlet()
{
	IsClient = false;
	IsServer = false;
	IsEditor = true;
	LogToConsole = true;
}

int32 UXWArtStyleLevelCommandlet::Main(const FString& Params)
{
	const FString PackageName = TEXT("/Game/XW/Maps/L_XWArtStyle");
	const FString FileName = FPackageName::LongPackageNameToFilename(PackageName, FPackageName::GetMapPackageExtension());

	// 只建内存里的新包；旧文件先删（关卡全部由本工具生成，删了重跑即可还原）
	if (IFileManager::Get().FileExists(*FileName) && !IFileManager::Get().Delete(*FileName, false, true))
	{
		UE_LOG(LogXWArtStyleLevel, Error, TEXT("Cannot replace %s (open in an editor?)"), *FileName);
		return 1;
	}
	UPackage* Package = CreatePackage(*PackageName);
	UWorld* World = UWorld::CreateWorld(EWorldType::Editor, false, FName(TEXT("L_XWArtStyle")), Package);
	World->SetFlags(RF_Public | RF_Standalone);
	World->GetWorldSettings()->DefaultGameMode = AXWArtTestGameMode::StaticClass();

	AXWArtStyleSample* Sample = World->SpawnActor<AXWArtStyleSample>(FVector::ZeroVector, FRotator::ZeroRotator);
	Sample->SetActorLabel(TEXT("ArtStyleSample"));

	// 太阳会投影、可以转（XW.ArtStyle.Sun）；补光不投影，免得背光面全黑（关卡里没有天空光）
	ADirectionalLight* Sun = World->SpawnActor<ADirectionalLight>(FVector(0, 0, 1000), FRotator(-50.0, 135.0, 0.0));
	Sun->GetComponent()->SetMobility(EComponentMobility::Movable);
	Sun->GetComponent()->SetIntensity(PI);
	Sun->SetActorLabel(TEXT("Sun"));
	ADirectionalLight* Fill = World->SpawnActor<ADirectionalLight>(FVector(0, 0, 1200), FRotator(-35.0, -60.0, 0.0));
	Fill->GetComponent()->SetMobility(EComponentMobility::Movable);
	Fill->GetComponent()->SetIntensity(PI * 0.35f);
	Fill->GetComponent()->SetCastShadows(false);
	Fill->SetActorLabel(TEXT("Fill"));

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

	// 全局后期同美术测试关卡：固定曝光、关色调曲线 / 泛光 / 暗角 / 局部曝光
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
	Post->SetActorLabel(TEXT("ArtStylePostProcess"));

	FAssetRegistryModule::AssetCreated(World);
	Package->MarkPackageDirty();

	FSavePackageArgs SaveArgs;
	SaveArgs.TopLevelFlags = RF_Standalone;
	SaveArgs.SaveFlags = SAVE_NoError;
	const bool bSaved = UPackage::SavePackage(Package, World, *FileName, SaveArgs);
	World->DestroyWorld(false);

	if (!bSaved)
	{
		UE_LOG(LogXWArtStyleLevel, Error, TEXT("Failed to save %s"), *FileName);
		return 1;
	}
	UE_LOG(LogXWArtStyleLevel, Display, TEXT("Art style level saved: %s"), *FileName);
	return 0;
}
