// Copyright Epic Games, Inc. All Rights Reserved.

#include "CharacterMaker2D/XWCM2DMakerGameMode.h"

#include "CharacterMaker2D/SXWCharacterMakerPanel.h"
#include "Game/XWSessionSubsystem.h"
#include "Game/XWGameUserSettings.h"
#include "CharacterMaker2D/XWCM2DCharacterActor.h"
#include "CharacterMaker2D/XWCM2DCharacterComponent.h"
#include "Camera/CameraActor.h"
#include "Camera/CameraComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Dom/JsonObject.h"
#include "Engine/DirectionalLight.h"
#include "Engine/Engine.h"
#include "Engine/SkyLight.h"
#include "Engine/StaticMesh.h"
#include "Engine/StaticMeshActor.h"
#include "Kismet/GameplayStatics.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "Serialization/JsonReader.h"
#include "Serialization/JsonSerializer.h"
#include "Serialization/JsonWriter.h"
#include "Components/DirectionalLightComponent.h"
#include "Components/SkyLightComponent.h"
#include "Core/XWText.h"
#include "Game/XWGameLog.h"

namespace
{
	const TCHAR* DefaultTile = TEXT("/Game/XW/KayKit/Tiles/Base/hex_grass.hex_grass");
	constexpr int32 UIZOrder = 10;
}

AXWCM2DMakerGameMode::AXWCM2DMakerGameMode()
{
	PrimaryActorTick.bCanEverTick = false;
	DefaultPawnClass = nullptr;   // 捏人关卡不需要可操控的东西
	PlatformTile = TSoftObjectPtr<UStaticMesh>(FSoftObjectPath(DefaultTile));
}

FString AXWCM2DMakerGameMode::GetAuthoredJsonPath()
{
	// ⚠️ 落在 RawAssets 而不是 Saved：它是**源数据**，要跟着工程走、要能被
	// import 脚本读，和 rig/parts/presets 三个 JSON 放一起。
	return TEXT("E:/epic/XW/RawAssets/2DMinimal-CharacterMaker/_parsed/authored_characters.json");
}

void AXWCM2DMakerGameMode::BeginPlay()
{
	Super::BeginPlay();

	// 进关卡时应用界面缩放与语言（与主菜单、游戏关卡同一套）：编辑器里主菜单退场会还原成编辑器的设置
	if (const UXWGameUserSettings* Settings = UXWGameUserSettings::Get())
	{
		Settings->ApplyUIScale();
		Settings->ApplyLanguage();
	}

	BuildPlatform();
	SpawnCharacter();
	SetupCamera();
	AttachUI();
}

void AXWCM2DMakerGameMode::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	if (MakerPanel.IsValid() && GEngine && GEngine->GameViewport)
	{
		GEngine->GameViewport->RemoveViewportWidgetContent(MakerPanel.ToSharedRef());
	}
	MakerPanel.Reset();

	// 界面缩放与语言写在全局上，编辑器内退出要还原，否则留在编辑器进程里
	UXWGameUserSettings::RestoreEditorUIScale();
	UXWGameUserSettings::RestoreEditorLanguage();

	Super::EndPlay(EndPlayReason);
}

void AXWCM2DMakerGameMode::BuildPlatform()
{
	UStaticMesh* Tile = PlatformTile.LoadSynchronous();
	if (!Tile)
	{
		UE_LOG(LogXW, Warning, TEXT("[XW.Maker] Platform tile failed to load: %s"),
			*PlatformTile.ToString());
		return;
	}

	// 中心 + 六个邻居。格距沿用地图渲染器的算法：
	// 列距 √3·R，行距 1.5·R —— 六边形是 pointy-top，尖在 Y 方向。
	// ⚠️ 不要猜瓦片多高：量它。角色要正好站在顶面上，差一点就会浮空或陷进去。
	const FBoxSphereBounds TileBounds = Tile->GetBounds();
	PlatformTopZ = static_cast<float>(TileBounds.Origin.Z + TileBounds.BoxExtent.Z);

	const float ColumnSpacing = FMath::Sqrt(3.0f) * HexRadius;
	const float RowSpacing = 1.5f * HexRadius;
	const TArray<FVector2D> Offsets = {
		FVector2D(0.0f, 0.0f),                                  // 中心
		FVector2D(ColumnSpacing, 0.0f),                         // 东
		FVector2D(-ColumnSpacing, 0.0f),                        // 西
		FVector2D(ColumnSpacing * 0.5f, RowSpacing),            // 东北
		FVector2D(-ColumnSpacing * 0.5f, RowSpacing),           // 西北
		FVector2D(ColumnSpacing * 0.5f, -RowSpacing),           // 东南
		FVector2D(-ColumnSpacing * 0.5f, -RowSpacing),          // 西南
	};

	for (const FVector2D& Offset : Offsets)
	{
		FActorSpawnParameters Params;
		Params.ObjectFlags |= RF_Transient;   // 关卡里不留痕迹，每次进都重摆
		AStaticMeshActor* TileActor = GetWorld()->SpawnActor<AStaticMeshActor>(
			AStaticMeshActor::StaticClass(),
			FVector(Offset.X, Offset.Y, 0.0f), FRotator::ZeroRotator, Params);
		if (!TileActor)
		{
			continue;
		}
		TileActor->GetStaticMeshComponent()->SetMobility(EComponentMobility::Movable);
		TileActor->GetStaticMeshComponent()->SetStaticMesh(Tile);
	}

	// KayKit 是 Lit 模型，没有光就是全黑。角色本身是 Unlit，不受影响。
	FActorSpawnParameters LightParams;
	LightParams.ObjectFlags |= RF_Transient;
	if (ADirectionalLight* Sun = GetWorld()->SpawnActor<ADirectionalLight>(
		ADirectionalLight::StaticClass(),
		FVector(0.0f, 0.0f, 800.0f), FRotator(-48.0f, 30.0f, 0.0f), LightParams))
	{
		Sun->GetLightComponent()->SetMobility(EComponentMobility::Movable);
		Sun->GetLightComponent()->SetIntensity(3.5f);
	}
	if (ASkyLight* Sky = GetWorld()->SpawnActor<ASkyLight>(
		ASkyLight::StaticClass(), FVector::ZeroVector, FRotator::ZeroRotator, LightParams))
	{
		Sky->GetLightComponent()->SetMobility(EComponentMobility::Movable);
		Sky->GetLightComponent()->SetIntensity(1.0f);
	}
}

void AXWCM2DMakerGameMode::SpawnCharacter()
{
	FActorSpawnParameters Params;
	Params.ObjectFlags |= RF_Transient;
	// 站在中心格的顶面上。⚠️ 角色的原点在影子那一层（影子精灵中心几乎就是原点），
	// 所以原点对齐顶面，影子才落在地上而不是浮在半空。
	Character = GetWorld()->SpawnActor<AXWCM2DCharacterActor>(
		AXWCM2DCharacterActor::StaticClass(),
		FVector(0.0f, 0.0f, PlatformTopZ), FRotator::ZeroRotator, Params);

	if (Character && Character->Character)
	{
		// --- ⭐⭐ billboard **开着**（用户 2026-09-19 选的 (a)）---
		//
		//   ⚠️⚠️ 这套美术**每个部件只有一套图** —— 没有背面、没有侧面。
		//      ⭐ 所以“转到背后看看背面”这件事 **做不到**，不是没实现，是没素材。
		//
		//   ⚠️ 早先这里写的是 `false`（理由：“相机是固定的”）——
		//      ⭐ 而现在相机能环绕了，那个前提已经不成立；
		//      ⚠️⚠️ 更麻烦的是它“看起来像在工作”：精灵是双面材质的平面，
		//         ⭐ 从背后看到的是**镜像的正面**，用户实机反馈“前后左右都是正面”就是这个。
		//
		//   ⭐⭐ `FaceCamera` **只设 Yaw**（Pitch/Roll 留 0）——
		//      ⚠️ 否则俯视时角色会躺倒对着相机。
		Character->Character->bBillboard = true;
		if (!Character->Character->IsBuilt())
		{
			Character->Character->BuildRig();
		}
		Character->Character->PlayAnimation(TEXT("Idle"));

		// 让**可见**精灵的底边正好压在瓦片顶面上。
		// ⚠️ 原点不等于脚底：原点在影子那一层，脚还在它下面一截，
		//    所以对齐原点会浮空 —— 之前就是这么浮起来的。量出来再顶上去。
		float MinZ = 0.0f;
		float MaxZ = 0.0f;
		if (Character->Character->GetVisibleBoundsWorldZ(MinZ, MaxZ))
		{
			Character->AddActorWorldOffset(FVector(0.0f, 0.0f, PlatformTopZ - MinZ));
		}
	}
}

void AXWCM2DMakerGameMode::SetupCamera()
{
	if (!Character)
	{
		return;
	}

	// 对准角色的中心，而不是某个估出来的高度 —— 戴不戴头盔中心差不少。
	// ⚠️ 用可见精灵的范围，不是 GetActorBounds：后者把藏起来的武器也算进去，
	//    实测 145 uu vs 100 uu，照它取景会一直偏小、偏高。
	float MinZ = 0.0f;
	float MaxZ = 0.0f;
	if (!Character->Character ||
		!Character->Character->GetVisibleBoundsWorldZ(MinZ, MaxZ))
	{
		return;
	}
	const float CharHeight = FMath::Max(MaxZ - MinZ, 1.0f);
	const FVector Origin(
		Character->GetActorLocation().X,
		Character->GetActorLocation().Y,
		(MinZ + MaxZ) * 0.5f);

	// 距离由「角色要占多少画面」反推：
	//   可见高度 = 角色高 / 占比
	//   距离     = 可见高度 / 2 / tan(FOV/2)
	const float Fraction = FMath::Clamp(CharacterScreenFraction, 0.1f, 0.9f);
	const float VisibleHeight = CharHeight / Fraction;
	const float HalfFovRad = FMath::DegreesToRadians(FMath::Max(CameraFOV, 5.0f) * 0.5f);
	const float Distance = VisibleHeight * 0.5f / FMath::Tan(HalfFovRad);

	// 精灵正面朝 −Y，所以相机站在 −Y 一侧；按俯角抬高。
	const float PitchRad = FMath::DegreesToRadians(CameraPitch);
	const FVector CamLoc = Origin + FVector(
		0.0f,
		-Distance * FMath::Cos(PitchRad),
		Distance * FMath::Sin(-PitchRad));

	FActorSpawnParameters Params;
	Params.ObjectFlags |= RF_Transient;
	Camera = GetWorld()->SpawnActor<ACameraActor>(
		ACameraActor::StaticClass(), CamLoc,
		(Origin - CamLoc).Rotation(), Params);

	if (Camera)
	{
		Camera->GetCameraComponent()->SetFieldOfView(CameraFOV);
		if (APlayerController* PC = UGameplayStatics::GetPlayerController(this, 0))
		{
			PC->SetViewTarget(Camera);
		}
		UE_LOG(LogXW, Log,
			TEXT("[XW.Maker] Character height %.1f uu, ratio %.2f -> camera distance %.1f, platform top Z=%.1f"),
			CharHeight, Fraction, Distance, PlatformTopZ);
	}
}

void AXWCM2DMakerGameMode::AttachUI()
{
	APlayerController* PC = UGameplayStatics::GetPlayerController(this, 0);
	if (!PC || !GEngine || !GEngine->GameViewport || !Character || !Character->Character)
	{
		return;
	}

	TWeakObjectPtr<AXWCM2DMakerGameMode> WeakThis(this);
	MakerPanel =
		SNew(SXWCharacterMakerPanel)
		.Character(Character->Character)
		.SavedCount_Lambda([WeakThis]()
		{
			return WeakThis.IsValid() ? WeakThis->GetAuthoredCount() : 0;
		})
		.OnSave_Lambda([WeakThis](const FString& Name, FString& OutError)
		{
			if (WeakThis.IsValid())
			{
				WeakThis->SaveAuthoredCharacter(Name, OutError);
			}
		})
		.OnBack_Lambda([WeakThis]()
		{
			// ⭐ 回主菜单 —— ⚠️ 捏人台与一局游戏无关，直接切前端关卡。
			if (WeakThis.IsValid())
			{
				UGameplayStatics::OpenLevel(WeakThis.Get(), FName(XWMaps::Front));
			}
		});

	GEngine->GameViewport->AddViewportWidgetContent(MakerPanel.ToSharedRef(), UIZOrder);

	PC->SetShowMouseCursor(true);
	PC->SetInputMode(FInputModeGameAndUI());
}

// ------------------------------------------------------------------ 保存

bool AXWCM2DMakerGameMode::SaveAuthoredCharacter(const FString& CharacterName, FString& OutError)
{
	if (!Character || !Character->Character || !Character->Character->IsBuilt())
	{
		OutError = XWText::Get(TEXT("Maker.ErrNotBuilt")).ToString();
		return false;
	}
	if (CharacterName.IsEmpty())
	{
		OutError = XWText::Get(TEXT("Maker.ErrNoName")).ToString();
		return false;
	}

	const FXWCM2DPresetRow Row = Character->Character->ExportCurrentAsPreset();

	// 读旧的，追加，写回。⚠️ 存的是「一条预设」而不是资产引用：
	// 一个角色本质上就是 18 条 type+index 加 4 个染色目标，与原包的
	// CharacterPrefabSaver.ToPresetItem() 同一个思路。
	TArray<TSharedPtr<FJsonValue>> Entries;
	const FString Path = GetAuthoredJsonPath();
	FString Existing;
	if (FFileHelper::LoadFileToString(Existing, *Path))
	{
		TSharedPtr<FJsonObject> RootIn;
		const TSharedRef<TJsonReader<>> Reader = TJsonReaderFactory<>::Create(Existing);
		if (FJsonSerializer::Deserialize(Reader, RootIn) && RootIn.IsValid())
		{
			const TArray<TSharedPtr<FJsonValue>>* Old = nullptr;
			if (RootIn->TryGetArrayField(TEXT("characters"), Old))
			{
				Entries = *Old;
			}
		}
	}

	// 同名覆盖，不留两条。
	Entries.RemoveAll([&CharacterName](const TSharedPtr<FJsonValue>& Value)
	{
		const TSharedPtr<FJsonObject>* Obj = nullptr;
		if (!Value.IsValid() || !Value->TryGetObject(Obj)) { return false; }
		FString Name;
		return (*Obj)->TryGetStringField(TEXT("name"), Name) && Name == CharacterName;
	});

	TSharedRef<FJsonObject> Entry = MakeShared<FJsonObject>();
	Entry->SetStringField(TEXT("name"), CharacterName);

	TArray<TSharedPtr<FJsonValue>> Parts;
	for (const FXWCM2DPresetSlot& Slot : Row.Parts)
	{
		TSharedRef<FJsonObject> P = MakeShared<FJsonObject>();
		P->SetNumberField(TEXT("type"), static_cast<int32>(Slot.Type));
		P->SetNumberField(TEXT("index"), Slot.Index);
		Parts.Add(MakeShared<FJsonValueObject>(P));
	}
	Entry->SetArrayField(TEXT("parts"), Parts);

	TArray<TSharedPtr<FJsonValue>> Colors;
	for (const FXWCM2DPresetColor& Color : Row.Colors)
	{
		TSharedRef<FJsonObject> C = MakeShared<FJsonObject>();
		C->SetNumberField(TEXT("target"), static_cast<int32>(Color.Target));
		TArray<TSharedPtr<FJsonValue>> Rgba = {
			MakeShared<FJsonValueNumber>(Color.Color.R),
			MakeShared<FJsonValueNumber>(Color.Color.G),
			MakeShared<FJsonValueNumber>(Color.Color.B),
			MakeShared<FJsonValueNumber>(Color.Color.A),
		};
		C->SetArrayField(TEXT("rgba"), Rgba);
		Colors.Add(MakeShared<FJsonValueObject>(C));
	}
	Entry->SetArrayField(TEXT("colors"), Colors);
	Entries.Add(MakeShared<FJsonValueObject>(Entry));

	TSharedRef<FJsonObject> Root = MakeShared<FJsonObject>();
	Root->SetNumberField(TEXT("count"), Entries.Num());
	Root->SetArrayField(TEXT("characters"), Entries);

	FString Out;
	const TSharedRef<TJsonWriter<TCHAR, TPrettyJsonPrintPolicy<TCHAR>>> Writer =
		TJsonWriterFactory<TCHAR, TPrettyJsonPrintPolicy<TCHAR>>::Create(&Out);
	if (!FJsonSerializer::Serialize(Root, Writer))
	{
		OutError = XWText::Get(TEXT("Maker.ErrSerialize")).ToString();
		return false;
	}
	if (!FFileHelper::SaveStringToFile(Out, *Path,
		FFileHelper::EEncodingOptions::ForceUTF8WithoutBOM))
	{
		OutError = FText::FormatNamed(XWText::Get(TEXT("Maker.ErrWriteFile")), TEXT("Path"), FText::FromString(Path)).ToString();
		return false;
	}

	UE_LOG(LogXW, Log, TEXT("[XW.Maker] Saved character \"%s\", %d in total -> %s"),
		*CharacterName, Entries.Num(), *Path);
	OutError.Empty();
	return true;
}

int32 AXWCM2DMakerGameMode::GetAuthoredCount() const
{
	FString Existing;
	if (!FFileHelper::LoadFileToString(Existing, *GetAuthoredJsonPath()))
	{
		return 0;
	}
	TSharedPtr<FJsonObject> Root;
	const TSharedRef<TJsonReader<>> Reader = TJsonReaderFactory<>::Create(Existing);
	if (!FJsonSerializer::Deserialize(Reader, Root) || !Root.IsValid())
	{
		return 0;
	}
	const TArray<TSharedPtr<FJsonValue>>* Characters = nullptr;
	return Root->TryGetArrayField(TEXT("characters"), Characters) ? Characters->Num() : 0;
}
