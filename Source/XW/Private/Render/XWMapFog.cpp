#include "Render/XWMapFog.h"

#include "Components/PostProcessComponent.h"
#include "Core/XWData.h"
#include "Engine/Texture2D.h"
#include "GameFramework/Actor.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Materials/MaterialInterface.h"
#include "RenderingThread.h"
#include "Vision/CivilizationKnowledge.h"

// ---------------------------------------------------------------------------
// Fog.csv
// ---------------------------------------------------------------------------

namespace
{
	FXWFogConfig& ConfigStorage() { static FXWFogConfig C; return C; }
	bool& ConfigLoaded() { static bool b = false; return b; }

	void LoadConfig(TArray<FString>& OutErrors)
	{
		FXWFogConfig C;
		FXWCsvTable T;
		XWData::LoadCsv(TEXT("Fog.csv"), { TEXT("Key"), TEXT("Value") }, T, OutErrors);
		const int32 KeyCol = T.FindColumn(TEXT("Key")), ValueCol = T.FindColumn(TEXT("Value"));
		FVector3f Tint(C.SeenTint.R, C.SeenTint.G, C.SeenTint.B);
		FVector3f Void(0.557f, 0.596f, 0.698f);   // sRGB 0 ~ 1
		for (int32 Row = 0; Row < T.Rows.Num(); ++Row)
		{
			const FString Key = T.Get(Row, KeyCol);
			float V = 0.0f;
			if (!XWData::ParseFloat(T, Row, ValueCol, V, OutErrors)) { continue; }
			if (Key == TEXT("BlockHeight")) { C.BlockHeight = FMath::Max(V, 1.0f); }
			else if (Key == TEXT("SolidGrey")) { C.SolidGrey = FMath::Clamp(V, 0.0f, 1.0f); }
			else if (Key == TEXT("FadeSeconds")) { C.FadeSeconds = FMath::Max(V, 0.0f); }
			else if (Key == TEXT("SeenSaturation")) { C.SeenSaturation = FMath::Clamp(V, 0.0f, 1.0f); }
			else if (Key == TEXT("SeenBrightness")) { C.SeenBrightness = FMath::Clamp(V, 0.0f, 2.0f); }
			else if (Key == TEXT("SeenTintR")) { Tint.X = FMath::Clamp(V, 0.0f, 2.0f); }
			else if (Key == TEXT("SeenTintG")) { Tint.Y = FMath::Clamp(V, 0.0f, 2.0f); }
			else if (Key == TEXT("SeenTintB")) { Tint.Z = FMath::Clamp(V, 0.0f, 2.0f); }
			else if (Key == TEXT("VoidR")) { Void.X = FMath::Clamp(V, 0.0f, 1.0f); }
			else if (Key == TEXT("VoidG")) { Void.Y = FMath::Clamp(V, 0.0f, 1.0f); }
			else if (Key == TEXT("VoidB")) { Void.Z = FMath::Clamp(V, 0.0f, 1.0f); }
			else if (Key == TEXT("EdgeWarp")) { C.EdgeWarp = FMath::Max(V, 0.0f); }
			else if (Key == TEXT("CloudLift")) { C.CloudLift = V; }
			else { OutErrors.Add(T.Where(Row, TEXT("Key")) + TEXT(" unknown: ") + Key); }
		}
		C.SeenTint = FLinearColor(Tint.X, Tint.Y, Tint.Z);
		C.VoidColor = FLinearColor::FromSRGBColor(FLinearColor(Void.X, Void.Y, Void.Z).ToFColor(false));
		ConfigStorage() = C;
		ConfigLoaded() = true;
	}

	FXWDataTableRegistrar GFogTable(TEXT("Fog"), [](TArray<FString>& OutErrors) { LoadConfig(OutErrors); });

	const TCHAR* PostMaterialPath = TEXT("/Game/XW/Materials/M_XWFogPost.M_XWFogPost");
}

const FXWFogConfig& XWMapFog::GetConfig()
{
	if (!ConfigLoaded())
	{
		TArray<FString> Errors;
		LoadConfig(Errors);
		XWData::LogErrors(TEXT("Fog"), Errors);
	}
	return ConfigStorage();
}

// ---------------------------------------------------------------------------
// 组件
// ---------------------------------------------------------------------------

UXWMapFogComponent::UXWMapFogComponent()
{
	PrimaryComponentTick.bCanEverTick = true;
	PrimaryComponentTick.bStartWithTickEnabled = false;   // 只在插值期间开
}

void UXWMapFogComponent::SetMapGeometry(int32 MapWidth, int32 MapHeight, float HexRadius, float MaxTopZ)
{
	Radius = HexRadius;
	TopZ = MaxTopZ;
	if (MapWidth != MapW || MapHeight != MapH || !FogTexture)
	{
		MapW = MapWidth;
		MapH = MapHeight;
		const int32 N = FMath::Max(MapW * MapH, 0);
		for (TArray<float>* A : { &TargetVisible, &TargetSeen, &Visible, &Seen }) { A->Init(0.0f, N); }
		FogTexture = N > 0 ? UTexture2D::CreateTransient(MapW, MapH, PF_B8G8R8A8) : nullptr;
		if (FogTexture)
		{
			FogTexture->Filter = TF_Nearest;
			FogTexture->SRGB = false;
			FogTexture->AddressX = TA_Wrap;    // 东西环绕
			FogTexture->AddressY = TA_Clamp;
			FogTexture->UpdateResource();
			Upload();
		}
	}
	ApplyParams();
}

void UXWMapFogComponent::SetKnowledge(const FCivilizationKnowledge* Knowledge, bool bImmediate)
{
	bShown = Knowledge != nullptr && FogTexture != nullptr;
	if (bShown)
	{
		for (int32 I = 0; I < TargetVisible.Num(); ++I)
		{
			TargetVisible[I] = Knowledge->IsVisible(I) ? 1.0f : 0.0f;
			TargetSeen[I] = Knowledge->IsExplored(I) ? 1.0f : 0.0f;
		}
		if (bImmediate || XWMapFog::GetConfig().FadeSeconds <= 0.0f)
		{
			Visible = TargetVisible;
			Seen = TargetSeen;
			Upload();
		}
		else if (Visible != TargetVisible || Seen != TargetSeen)
		{
			SetComponentTickEnabled(true);
		}
	}
	ApplyParams();
}

void UXWMapFogComponent::TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction)
{
	Super::TickComponent(DeltaTime, TickType, ThisTickFunction);
	if (!Step(DeltaTime)) { SetComponentTickEnabled(false); }
}

bool UXWMapFogComponent::Step(float DeltaTime)
{
	const float K = DeltaTime / FMath::Max(XWMapFog::GetConfig().FadeSeconds, 0.01f);
	bool bMoving = false;
	auto Approach = [K, &bMoving](float& Value, float Target)
	{
		if (Value == Target) { return; }
		Value = Target > Value ? FMath::Min(Target, Value + K) : FMath::Max(Target, Value - K);
		bMoving = true;
	};
	for (int32 I = 0; I < Visible.Num(); ++I)
	{
		Approach(Visible[I], TargetVisible[I]);
		Approach(Seen[I], TargetSeen[I]);
	}
	if (bMoving) { Upload(); }
	return bMoving;
}

void UXWMapFogComponent::Upload()
{
	if (!FogTexture || Visible.Num() != MapW * MapH || Visible.Num() == 0) { return; }
	const int32 N = Visible.Num();
	FColor* Pixels = static_cast<FColor*>(FMemory::Malloc(N * sizeof(FColor)));
	for (int32 I = 0; I < N; ++I)
	{
		Pixels[I] = FColor(uint8(FMath::RoundToInt(Visible[I] * 255.0f)), uint8(FMath::RoundToInt(Seen[I] * 255.0f)), 0, 255);
	}
	FUpdateTextureRegion2D* Region = new FUpdateTextureRegion2D(0, 0, 0, 0, MapW, MapH);
	FogTexture->UpdateTextureRegions(0, 1, Region, MapW * sizeof(FColor), sizeof(FColor), reinterpret_cast<uint8*>(Pixels),
		[](uint8* Data, const FUpdateTextureRegion2D* Regions) { FMemory::Free(Data); delete Regions; });
}

void UXWMapFogComponent::EnsurePost()
{
	if (PostComponent) { return; }
	AActor* Owner = GetOwner();
	if (!Owner) { return; }
	UMaterialInterface* Base = LoadObject<UMaterialInterface>(nullptr, PostMaterialPath);
	if (!Base)
	{
		UE_LOG(LogTemp, Warning, TEXT("[XWFog] M_XWFogPost missing (run Scripts/create_xw_fog_post.py)"));
		return;
	}
	PostMaterial = UMaterialInstanceDynamic::Create(Base, this);
	PostComponent = NewObject<UPostProcessComponent>(Owner, TEXT("FogPost"));
	PostComponent->bUnbound = true;
	PostComponent->Priority = 91.0f;   // 「画面」后处理组件是 90
	PostComponent->Settings.AddBlendable(PostMaterial, 1.0f);
	PostComponent->SetupAttachment(Owner->GetRootComponent());
	PostComponent->RegisterComponent();
}

void UXWMapFogComponent::ApplyParams()
{
	if (bShown) { EnsurePost(); }
	if (!PostComponent || !PostMaterial) { return; }
	PostComponent->bEnabled = bShown;
	if (!bShown) { return; }

	const FXWFogConfig& C = XWMapFog::GetConfig();
	const AActor* Owner = GetOwner();
	PostMaterial->SetTextureParameterValue(TEXT("FogInfo"), FogTexture);
	PostMaterial->SetScalarParameterValue(TEXT("MapW"), MapW);
	PostMaterial->SetScalarParameterValue(TEXT("MapH"), MapH);
	PostMaterial->SetScalarParameterValue(TEXT("HexRadius"), Radius);
	PostMaterial->SetVectorParameterValue(TEXT("MapOrigin"), FLinearColor(Owner->GetActorLocation()));
	PostMaterial->SetScalarParameterValue(TEXT("MapScale"), FMath::Max(Owner->GetActorScale3D().X, KINDA_SMALL_NUMBER));
	PostMaterial->SetScalarParameterValue(TEXT("SeenSaturation"), C.SeenSaturation);
	PostMaterial->SetScalarParameterValue(TEXT("SeenBrightness"), C.SeenBrightness);
	PostMaterial->SetVectorParameterValue(TEXT("SeenTint"), C.SeenTint);
	PostMaterial->SetVectorParameterValue(TEXT("VoidColor"), C.VoidColor);
	PostMaterial->SetScalarParameterValue(TEXT("EdgeWarp"), C.EdgeWarp);
	PostMaterial->SetScalarParameterValue(TEXT("CloudFloorZ"), TopZ + C.CloudLift);
}
