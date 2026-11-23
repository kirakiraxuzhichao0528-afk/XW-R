// Copyright Epic Games, Inc. All Rights Reserved.

#include "UI/XWPortraitStudio.h"

#include "CharacterMaker2D/XWCM2DAppearanceBridge.h"
#include "CharacterMaker2D/XWCM2DCharacterActor.h"
#include "CharacterMaker2D/XWCM2DCharacterComponent.h"
#include "Components/SceneCaptureComponent2D.h"
#include "Core/XWData.h"
#include "Engine/TextureRenderTarget2D.h"
#include "Engine/World.h"
#include "Misc/App.h"
#include "World/XWWorld.h"
#include "World/WorldAppearance.h"
#include "Game/XWGameLog.h"

namespace
{
	/** `Content/XW/Data/Portrait.csv`：头像取景与摆放 */
	struct FPortraitConfig
	{
		int32 Resolution = 256;
		float HeadFraction = 0.38f;
		float CenterFromTop = 0.2f;
		float CameraDistance = 600.0f;
		FVector StudioLocation = FVector(-400000.0f, -400000.0f, 20000.0f);
		FLinearColor Background = FLinearColor(0.05f, 0.05f, 0.06f, 1.0f);
	};

	FPortraitConfig& Config() { static FPortraitConfig C; return C; }
	bool& ConfigLoaded() { static bool b = false; return b; }

	void LoadConfig(TArray<FString>& OutErrors)
	{
		FPortraitConfig C;
		FXWCsvTable T;
		XWData::LoadCsv(TEXT("Portrait.csv"), { TEXT("Key"), TEXT("Value") }, T, OutErrors);
		const int32 KeyCol = T.FindColumn(TEXT("Key"));
		const int32 ValueCol = T.FindColumn(TEXT("Value"));
		for (int32 Row = 0; Row < T.Rows.Num(); ++Row)
		{
			const FString Key = T.Get(Row, KeyCol);
			float V = 0.0f;
			if (!XWData::ParseFloat(T, Row, ValueCol, V, OutErrors)) { continue; }
			if (Key == TEXT("Resolution")) { C.Resolution = FMath::Clamp(static_cast<int32>(V), 32, 1024); }
			else if (Key == TEXT("HeadFraction")) { C.HeadFraction = FMath::Clamp(V, 0.05f, 1.0f); }
			else if (Key == TEXT("CenterFromTop")) { C.CenterFromTop = FMath::Clamp(V, 0.0f, 1.0f); }
			else if (Key == TEXT("CameraDistance")) { C.CameraDistance = FMath::Max(V, 10.0f); }
			else if (Key == TEXT("StudioX")) { C.StudioLocation.X = V; }
			else if (Key == TEXT("StudioY")) { C.StudioLocation.Y = V; }
			else if (Key == TEXT("StudioZ")) { C.StudioLocation.Z = V; }
			else if (Key == TEXT("BackgroundGrey")) { C.Background = FLinearColor(V, V, V * 1.15f, 1.0f); }
			else { OutErrors.Add(T.Where(Row, TEXT("Key")) + TEXT(" unknown: ") + Key); }
		}
		Config() = C;
		ConfigLoaded() = true;
	}

	FXWDataTableRegistrar GPortraitTable(TEXT("Portrait"), [](TArray<FString>& OutErrors) { LoadConfig(OutErrors); });

	const FPortraitConfig& GetConfig()
	{
		if (!ConfigLoaded())
		{
			TArray<FString> Errors;
			LoadConfig(Errors);
			XWData::LogErrors(TEXT("Portrait"), Errors);
		}
		return Config();
	}
}

AXWPortraitStudio::AXWPortraitStudio()
{
	PrimaryActorTick.bCanEverTick = true;
	RootComponent = CreateDefaultSubobject<USceneComponent>(TEXT("Root"));
	Capture = CreateDefaultSubobject<USceneCaptureComponent2D>(TEXT("Capture"));
	Capture->SetupAttachment(RootComponent);
	Capture->bCaptureEveryFrame = false;
	Capture->bCaptureOnMovement = false;
	Capture->ProjectionType = ECameraProjectionMode::Orthographic;
	Capture->PrimitiveRenderMode = ESceneCapturePrimitiveRenderMode::PRM_UseShowOnlyList;
	Capture->CaptureSource = ESceneCaptureSource::SCS_FinalColorLDR;
	// 只要纸娃娃本身：雾、大气、泛光、自动曝光、动态模糊都关，免得每张头像亮度不一
	Capture->ShowFlags.SetFog(false);
	Capture->ShowFlags.SetAtmosphere(false);
	Capture->ShowFlags.SetBloom(false);
	Capture->ShowFlags.SetEyeAdaptation(false);
	Capture->ShowFlags.SetMotionBlur(false);
	Capture->ShowFlags.SetVolumetricFog(false);
}

bool AXWPortraitStudio::EnsureModel()
{
	if (IsValid(Model) && Model->Character && Model->Character->IsBuilt()) { return true; }
	if (bBroken || !GetWorld()) { return false; }
	FActorSpawnParameters Params;
	Params.Owner = this;
	Params.ObjectFlags |= RF_Transient;
	Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
	Model = GetWorld()->SpawnActor<AXWCM2DCharacterActor>(AXWCM2DCharacterActor::StaticClass(), GetConfig().StudioLocation, FRotator::ZeroRotator, Params);
	if (Model && Model->Character && !Model->Character->IsBuilt()) { Model->Character->BuildRig(); }
	if (!Model || !Model->Character || !Model->Character->IsBuilt())
	{
		bBroken = true;
		UE_LOG(LogXW, Warning, TEXT("[XW.Portrait] Paper doll cannot be built (missing data asset?); portrait falls back to placeholder"));
		return false;
	}
	Model->Character->bBillboard = false;   // 朝向由这台相机摆，不跟玩家相机
	SetActorLocation(GetConfig().StudioLocation);
	return true;
}

const FSlateBrush* AXWPortraitStudio::GetPortrait(FXWWorld& World, FPersonHandle Person)
{
	if (!Person.IsSet() || !FApp::CanEverRender()) { return nullptr; }
	if (const FDone* D = Done.Find(Person)) { return D->Brush.Get(); }
	if (Failed.Contains(Person) || Posing.IsSet()) { return nullptr; }
	if (!World.GetEntities().FindPerson(Person) || !EnsureModel()) { Failed.Add(Person); return nullptr; }
	XWCM2DAppearance::ApplyToCharacter(Model->Character, XWAppearance::GetOrRollAppearance(World, Person));
	Model->Character->PlayAnimation(FName(TEXT("Idle")));
	Model->Character->SetAnimationTime(0.0f);
	Model->Character->FaceCamera(GetConfig().StudioLocation + FVector(GetConfig().CameraDistance, 0.0f, 0.0f));
	Posing = Person;   // 下一帧取景、拍
	return nullptr;
}

void AXWPortraitStudio::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	if (!Posing.IsSet()) { return; }
	const FPersonHandle Person = Posing;
	Posing = FPersonHandle();
	if (!IsValid(Model) || !Model->Character) { Failed.Add(Person); return; }
	const FPortraitConfig& C = GetConfig();
	Model->Character->SetAnimationTime(0.0f);
	const FBox Bounds = Model->GetComponentsBoundingBox(/*bNonColliding*/ true);
	const float Height = Bounds.IsValid ? Bounds.Max.Z - Bounds.Min.Z : 0.0f;
	if (Height <= 1.0f) { Failed.Add(Person); return; }

	// 头肩：最上面 HeadFraction 那一截，中心离顶 CenterFromTop；相机在纸娃娃正前方（+X）往回看
	const FVector Center(Bounds.GetCenter().X, Bounds.GetCenter().Y, Bounds.Max.Z - Height * C.CenterFromTop);
	const FVector CameraAt = Center + FVector(C.CameraDistance, 0.0f, 0.0f);
	Model->Character->FaceCamera(CameraAt);
	Capture->SetWorldLocationAndRotation(CameraAt, FRotator(0.0f, 180.0f, 0.0f));
	Capture->OrthoWidth = Height * C.HeadFraction;

	UTextureRenderTarget2D* Target = NewObject<UTextureRenderTarget2D>(this);
	Target->RenderTargetFormat = ETextureRenderTargetFormat::RTF_RGBA8;
	Target->ClearColor = C.Background;
	Target->InitAutoFormat(C.Resolution, C.Resolution);
	Target->UpdateResourceImmediate(true);
	Capture->TextureTarget = Target;
	Capture->ShowOnlyActors.Reset();
	Capture->ShowOnlyActors.Add(Model);
	Capture->CaptureScene();

	FDone D;
	D.Target = Targets.Add(Target);
	D.Brush = MakeShared<FSlateBrush>();
	D.Brush->SetResourceObject(Target);
	D.Brush->ImageSize = FVector2D(C.Resolution, C.Resolution);
	Done.Add(Person, MoveTemp(D));
}

FString AXWPortraitStudio::Describe() const
{
	return FString::Printf(TEXT("Portraits: %d done, %d failed, %s%s"), Done.Num(), Failed.Num(),
		Posing.IsSet() ? TEXT("posing one") : TEXT("idle"), FApp::CanEverRender() ? TEXT("") : TEXT(" | no rendering (headless), all portraits are placeholders"));
}
