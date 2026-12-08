// Copyright Epic Games, Inc. All Rights Reserved.

#include "UI/XWPortraitStudio.h"

#include "CharacterMaker2D/XWCM2DAppearanceBridge.h"
#include "CharacterMaker2D/XWCM2DCharacterActor.h"
#include "CharacterMaker2D/XWCM2DCharacterComponent.h"
#include "Components/PrimitiveComponent.h"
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
		int32 MaxCached = 160;
		float HeadScale = 2.6f;
		float HeadLift = 0.15f;
		int32 PoseFrames = 4;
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
			else if (Key == TEXT("HeadScale")) { C.HeadScale = FMath::Clamp(V, 1.0f, 8.0f); }
			else if (Key == TEXT("HeadLift")) { C.HeadLift = FMath::Clamp(V, -1.0f, 1.0f); }
			else if (Key == TEXT("PoseFrames")) { C.PoseFrames = FMath::Clamp(static_cast<int32>(V), 1, 30); }
			else if (Key == TEXT("MaxCached")) { C.MaxCached = FMath::Clamp(static_cast<int32>(V), 8, 2048); }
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
	if (FDone* D = Done.Find(Person)) { D->LastUsed = GFrameCounter; return D->Brush.Get(); }
	if (Failed.Contains(Person) || Posing.IsSet()) { return nullptr; }
	if (!World.GetEntities().FindPerson(Person) || !EnsureModel()) { Failed.Add(Person); return nullptr; }
	XWCM2DAppearance::ApplyToCharacter(Model->Character, XWAppearance::GetOrRollAppearance(World, Person));
	Model->Character->PlayAnimation(FName(TEXT("Idle")));
	Model->Character->SetAnimationTime(0.0f);
	Model->Character->FaceCamera(GetConfig().StudioLocation + FVector(GetConfig().CameraDistance, 0.0f, 0.0f));
	Posing = Person;   // 等 PoseFrames 帧（部件贴图载入）再取景、拍
	PoseWait = GetConfig().PoseFrames;
	return nullptr;
}

void AXWPortraitStudio::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	if (!Posing.IsSet()) { return; }
	if (--PoseWait > 0) { return; }
	const FPersonHandle Person = Posing;
	Posing = FPersonHandle();
	if (!IsValid(Model) || !Model->Character) { Failed.Add(Person); return; }
	const FPortraitConfig& C = GetConfig();
	Model->Character->SetAnimationTime(0.0f);
	// 只算看得见的部件：换装时藏起来的部件（另一套发型、没拿的武器）也挂在纸娃娃上，算进去包围盒会偏大、偏到一边，取景就偏
	FBox Bounds(ForceInit);
	Model->ForEachComponent<UPrimitiveComponent>(false, [&Bounds](UPrimitiveComponent* Comp) { if (Comp && Comp->IsRegistered() && Comp->IsVisible()) { Bounds += Comp->Bounds.GetBox(); } });
	const float Height = Bounds.IsValid ? Bounds.Max.Z - Bounds.Min.Z : 0.0f;
	if (Height <= 1.0f) { Failed.Add(Person); return; }

	// 头肩取景：以「Head」部件为准（头的包围盒中心往上提 HeadLift 个头高，框宽 HeadScale 个头高）。
	// 全身包围盒不可靠：墓碑、幽灵、骨头、影子这类平时不显示的部件也算「可见」组件，堆在脚边，把框拉偏。没有 Head 部件才退回按全身取最上面 HeadFraction
	FBox HeadBox(ForceInit);
	Model->ForEachComponent<UPrimitiveComponent>(false, [&HeadBox](UPrimitiveComponent* Comp) { if (Comp && Comp->IsRegistered() && Comp->IsVisible() && Comp->GetFName() == FName(TEXT("Head"))) { HeadBox += Comp->Bounds.GetBox(); } });
	const float HeadH = HeadBox.IsValid ? HeadBox.Max.Z - HeadBox.Min.Z : 0.0f;
	const bool bByHead = HeadH > 1.0f;
	const FVector Center = bByHead ? FVector(HeadBox.GetCenter().X, HeadBox.GetCenter().Y, HeadBox.GetCenter().Z + HeadH * C.HeadLift)
		: FVector(Bounds.GetCenter().X, Bounds.GetCenter().Y, Bounds.Max.Z - Height * C.CenterFromTop);
	const FVector CameraAt = Center + FVector(C.CameraDistance, 0.0f, 0.0f);
	Model->Character->FaceCamera(CameraAt);
	Capture->SetWorldLocationAndRotation(CameraAt, FRotator(0.0f, 180.0f, 0.0f));
	Capture->OrthoWidth = bByHead ? HeadH * C.HeadScale : Height * C.HeadFraction;

	// 满了：回收最久没用的那张贴图给这个人（那人再要时重拍）；没满才新建
	int32 Slot = INDEX_NONE;
	if (Done.Num() >= C.MaxCached)
	{
		FPersonHandle Oldest;
		uint64 OldestUsed = MAX_uint64;
		for (const TPair<FPersonHandle, FDone>& Pair : Done) { if (Pair.Value.LastUsed < OldestUsed) { OldestUsed = Pair.Value.LastUsed; Oldest = Pair.Key; } }
		if (const FDone* Evict = Done.Find(Oldest)) { Slot = Evict->Target; }
		Done.Remove(Oldest);
	}
	UTextureRenderTarget2D* Target = Targets.IsValidIndex(Slot) ? Targets[Slot].Get() : nullptr;
	if (!Target)
	{
		Target = NewObject<UTextureRenderTarget2D>(this);
		Target->RenderTargetFormat = ETextureRenderTargetFormat::RTF_RGBA8;
		Target->ClearColor = C.Background;
		Target->InitAutoFormat(C.Resolution, C.Resolution);
		Target->UpdateResourceImmediate(true);
		Slot = Targets.Add(Target);
	}
	else { Target->UpdateResourceImmediate(true); }
	Capture->TextureTarget = Target;
	Capture->ShowOnlyActors.Reset();
	Capture->ShowOnlyActors.Add(Model);
	// 头像不拍手里拿的东西（弓、箭、武器、盾会挡脸抢镜头），也不拍平时不显示的部件（影子、墓碑、幽灵、骨头、倒地与眩晕的眼）
	Capture->HiddenComponents.Reset();
	static const TCHAR* const HideWords[] = { TEXT("Hand"), TEXT("Bow"), TEXT("Arrow"), TEXT("Weapon"), TEXT("Shield"), TEXT("Shadow"), TEXT("Gravestone"), TEXT("Ghost"), TEXT("Bone"), TEXT("Eye_Defeat"), TEXT("Eye_Stun") };
	Model->ForEachComponent<UPrimitiveComponent>(false, [this](UPrimitiveComponent* Comp)
	{
		const FString N = Comp ? Comp->GetName() : FString();
		for (const TCHAR* W : HideWords) { if (N.Contains(W)) { Capture->HiddenComponents.Add(Comp); break; } }
	});
	Capture->CaptureScene();

	FDone D;
	D.Target = Slot;
	D.LastUsed = GFrameCounter;
	D.Brush = MakeShared<FSlateBrush>();
	D.Brush->SetResourceObject(Target);
	D.Brush->ImageSize = FVector2D(C.Resolution, C.Resolution);
	// 画成圆（半高圆角）：头像放进圆框、圆章，方图四角不伸出框
	D.Brush->DrawAs = ESlateBrushDrawType::RoundedBox;
	D.Brush->OutlineSettings = FSlateBrushOutlineSettings(FVector4(0.f, 0.f, 0.f, 0.f), FSlateColor(FLinearColor::Transparent), 0.f);
	D.Brush->OutlineSettings.RoundingType = ESlateBrushRoundingType::HalfHeightRadius;
	Done.Add(Person, MoveTemp(D));
}

void AXWPortraitStudio::ClearCache()
{
	Done.Empty();
	Failed.Empty();
}

FString AXWPortraitStudio::Describe() const
{
	return FString::Printf(TEXT("Portraits: %d done (cap %d, %d render targets), %d failed, %s%s"), Done.Num(), GetConfig().MaxCached, Targets.Num(), Failed.Num(),
		Posing.IsSet() ? TEXT("posing one") : TEXT("idle"), FApp::CanEverRender() ? TEXT("") : TEXT(" | no rendering (headless), all portraits are placeholders"));
}
