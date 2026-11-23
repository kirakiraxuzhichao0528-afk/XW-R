#include "Render/XWMapFog.h"

#include "Components/PostProcessComponent.h"
#include "Core/XWData.h"
#include "Engine/Texture2D.h"
#include "GameFramework/Actor.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Materials/MaterialInterface.h"
#include "RenderingThread.h"
#include "Vision/CivilizationKnowledge.h"
#include "Game/XWGameLog.h"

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
		FVector3f Lit(C.CloudLit.R, C.CloudLit.G, C.CloudLit.B), Shade(C.CloudShade.R, C.CloudShade.G, C.CloudShade.B);
		for (int32 Row = 0; Row < T.Rows.Num(); ++Row)
		{
			const FString Key = T.Get(Row, KeyCol);
			float V = 0.0f;
			if (!XWData::ParseFloat(T, Row, ValueCol, V, OutErrors)) { continue; }
			if (Key == TEXT("FadeSeconds")) { C.FadeSeconds = FMath::Max(V, 0.0f); }
			else if (Key == TEXT("SeenSaturation")) { C.SeenSaturation = FMath::Clamp(V, 0.0f, 1.0f); }
			else if (Key == TEXT("SeenBrightness")) { C.SeenBrightness = FMath::Clamp(V, 0.0f, 2.0f); }
			else if (Key == TEXT("SeenTintR")) { Tint.X = FMath::Clamp(V, 0.0f, 2.0f); }
			else if (Key == TEXT("SeenTintG")) { Tint.Y = FMath::Clamp(V, 0.0f, 2.0f); }
			else if (Key == TEXT("SeenTintB")) { Tint.Z = FMath::Clamp(V, 0.0f, 2.0f); }
			else if (Key == TEXT("VoidR")) { Void.X = FMath::Clamp(V, 0.0f, 1.0f); }
			else if (Key == TEXT("VoidG")) { Void.Y = FMath::Clamp(V, 0.0f, 1.0f); }
			else if (Key == TEXT("VoidB")) { Void.Z = FMath::Clamp(V, 0.0f, 1.0f); }
			else if (Key == TEXT("EdgeWarp")) { C.EdgeWarp = FMath::Max(V, 0.0f); }
			else if (Key == TEXT("CloudLift")) { C.CloudLift = FMath::Max(V, 0.0f); }
			else if (Key == TEXT("CloudLayerGap")) { C.CloudLayerGap = FMath::Max(V, 0.0f); }
			else if (Key == TEXT("CloudRollWidth")) { C.CloudRollWidth = FMath::Max(V, 0.0f); }
			else if (Key == TEXT("CloudMaskStep")) { C.CloudMaskStep = FMath::Clamp(V, 20.0f, 400.0f); }
			else if (Key == TEXT("CloudMargin")) { C.CloudMargin = FMath::Clamp(FMath::RoundToInt(V), 0, 32); }
			else if (Key == TEXT("CloudBrightness")) { C.CloudBrightness = FMath::Max(V, 0.0f); }
			else if (Key == TEXT("CloudTileA")) { C.CloudTileA = FMath::Max(V, 100.0f); }
			else if (Key == TEXT("CloudTileB")) { C.CloudTileB = FMath::Max(V, 100.0f); }
			else if (Key == TEXT("CloudLayer2Scale")) { C.CloudLayer2Scale = FMath::Clamp(V, 0.2f, 5.0f); }
			else if (Key == TEXT("CloudFlow")) { C.CloudFlow = V; }
			else if (Key == TEXT("CloudCover")) { C.CloudCover = FMath::Clamp(V, 0.0f, 1.0f); }
			else if (Key == TEXT("CloudOpacity")) { C.CloudOpacity = FMath::Clamp(V, 0.0f, 1.0f); }
			else if (Key == TEXT("CloudEdgeWarp")) { C.CloudEdgeWarp = FMath::Max(V, 0.0f); }
			else if (Key == TEXT("CloudEdgeMin")) { C.CloudEdgeMin = FMath::Clamp(V, 0.0f, 1.0f); }
			else if (Key == TEXT("CloudEdgeMax")) { C.CloudEdgeMax = FMath::Clamp(V, 0.0f, 1.0f); }
			else if (Key == TEXT("CloudBaseTex")) { C.CloudBaseTex = FMath::Clamp(V, 0.0f, 1.0f); }
			else if (Key == TEXT("CloudLitR")) { Lit.X = FMath::Clamp(V, 0.0f, 2.0f); }
			else if (Key == TEXT("CloudLitG")) { Lit.Y = FMath::Clamp(V, 0.0f, 2.0f); }
			else if (Key == TEXT("CloudLitB")) { Lit.Z = FMath::Clamp(V, 0.0f, 2.0f); }
			else if (Key == TEXT("CloudShadeR")) { Shade.X = FMath::Clamp(V, 0.0f, 2.0f); }
			else if (Key == TEXT("CloudShadeG")) { Shade.Y = FMath::Clamp(V, 0.0f, 2.0f); }
			else if (Key == TEXT("CloudShadeB")) { Shade.Z = FMath::Clamp(V, 0.0f, 2.0f); }
			else if (Key == TEXT("CloudShadowStrength")) { C.CloudShadowStrength = FMath::Clamp(V, 0.0f, 1.0f); }
			else { OutErrors.Add(T.Where(Row, TEXT("Key")) + TEXT(" unknown: ") + Key); }
		}
		if (C.CloudEdgeMax < C.CloudEdgeMin + 0.01f) { C.CloudEdgeMax = FMath::Min(C.CloudEdgeMin + 0.01f, 1.0f); }
		C.CloudLit = FLinearColor(Lit.X, Lit.Y, Lit.Z);
		C.CloudShade = FLinearColor(Shade.X, Shade.Y, Shade.Z);
		C.SeenTint = FLinearColor(Tint.X, Tint.Y, Tint.Z);
		C.VoidColor = FLinearColor::FromSRGBColor(FLinearColor(Void.X, Void.Y, Void.Z).ToFColor(false));
		ConfigStorage() = C;
		ConfigLoaded() = true;
	}

	FXWDataTableRegistrar GFogTable(TEXT("Fog"), [](TArray<FString>& OutErrors) { LoadConfig(OutErrors); });

	const TCHAR* PostMaterialPath = TEXT("/Game/XW/Materials/M_XWFogPost.M_XWFogPost");

	constexpr int32 CloudLayers = 2;        // 两层

	/** 每层固定的样子（同样张 Scripts/three/fog_thin.html 的 LAYERS）：流向角（弧度）、贴图错开、透明度系数、亮度系数 */
	struct FXWCloudLayerLook { float Angle, Seed, Alpha, Lit; };
	const FXWCloudLayerLook CloudLayerLook[CloudLayers] = { { 0.55f, 0.0f, 0.85f, 0.92f }, { 3.7f, 0.41f, 0.7f, 1.0f } };
	const float FogBinomial[7] = { 1.0f, 6.0f, 15.0f, 20.0f, 15.0f, 6.0f, 1.0f };   // 同 0 A.D. 的视野模糊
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

void UXWMapFogComponent::SetMapGeometry(int32 MapWidth, int32 MapHeight, float HexRadius, const TArray<float>& TileTopZ)
{
	const bool bRebuildCloud = MapWidth != MapW || MapHeight != MapH || !FogTexture
		|| TileTopZ != TileTop || !FMath::IsNearlyEqual(HexRadius, Radius, 0.01f);
	Radius = HexRadius;
	if (bRebuildCloud)
	{
		TileTop = TileTopZ;
		TopZ = TileTop.Num() > 0 ? TNumericLimits<float>::Lowest() : 0.0f;
		for (float Z : TileTop) { TopZ = FMath::Max(TopZ, Z); }
	}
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
	if (bRebuildCloud && FogTexture) { BuildMask(); }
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
			const bool bSeenChanged = Seen != TargetSeen;
			Visible = TargetVisible;
			Seen = TargetSeen;
			Upload();
			if (bSeenChanged || bImmediate) { RecomputeMask(0, 0, MaskW, MaskH); }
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
	if (!Step(DeltaTime))
	{
		SetComponentTickEnabled(false);
	}
}

bool UXWMapFogComponent::Step(float DeltaTime)
{
	const float K = DeltaTime / FMath::Max(XWMapFog::GetConfig().FadeSeconds, 0.01f);
	bool bMoving = false;
	int32 Col0 = MAX_int32, Row0 = MAX_int32, Col1 = MIN_int32, Row1 = MIN_int32;   // 「见过」变了的格的范围（云遮罩只重算这一块）
	auto Approach = [K, &bMoving](float& Value, float Target)
	{
		if (Value == Target) { return false; }
		Value = Target > Value ? FMath::Min(Target, Value + K) : FMath::Max(Target, Value - K);
		bMoving = true;
		return true;
	};
	for (int32 I = 0; I < Visible.Num(); ++I)
	{
		Approach(Visible[I], TargetVisible[I]);
		if (Approach(Seen[I], TargetSeen[I]))
		{
			const int32 C = I % MapW, R = I / MapW;
			Col0 = FMath::Min(Col0, C); Col1 = FMath::Max(Col1, C);
			Row0 = FMath::Min(Row0, R); Row1 = FMath::Max(Row1, R);
		}
	}
	if (bMoving) { Upload(); }
	if (Col0 <= Col1) { RecomputeMaskForTiles(Col0, Row0, Col1, Row1); }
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
	// 区域由清理函数持有，渲染线程用完一起释放
	const TSharedRef<FUpdateTextureRegion2D> Region = MakeShared<FUpdateTextureRegion2D>(0, 0, 0, 0, MapW, MapH);
	FogTexture->UpdateTextureRegions(0, 1, &Region.Get(), MapW * sizeof(FColor), sizeof(FColor), reinterpret_cast<uint8*>(Pixels),
		[Region](uint8* Data, const FUpdateTextureRegion2D*) { FMemory::Free(Data); });
}

// ---------------------------------------------------------------------------
// 云遮罩
// ---------------------------------------------------------------------------

float UXWMapFogComponent::SeenAtLocal(float X, float Y) const
{
	// 同 M_XWFogPost 的取值（不扭坐标）：本格 + 6 邻格按到格中心的距离加权，图外 = 没见过、东西环绕
	const float Qf = (0.57735027f * X - Y / 3.0f) / Radius;
	const float Rf = (0.66666667f * Y) / Radius;
	const float Sf = -Qf - Rf;
	int32 Q = FMath::RoundToInt(Qf), R = FMath::RoundToInt(Rf);
	const int32 S = FMath::RoundToInt(Sf);
	const float DQ = FMath::Abs(Q - Qf), DR = FMath::Abs(R - Rf), DS = FMath::Abs(S - Sf);
	if (DQ > DR && DQ > DS) { Q = -R - S; }
	else if (DR > DS) { R = -Q - S; }

	static const int32 NQ[7] = { 0, 1, 1, 0, -1, -1, 0 };
	static const int32 NR[7] = { 0, 0, -1, -1, 0, 1, 1 };
	const float Outer = Radius * 1.195f, Span = Radius * 0.693f;
	float Acc = 0.0f, WSum = 0.0f;
	for (int32 K = 0; K < 7; ++K)
	{
		const int32 AQ = Q + NQ[K], AR = R + NR[K];
		const float CX = Radius * (1.7320508f * AQ + 0.8660254f * AR), CY = Radius * 1.5f * AR;
		const float T = FMath::Clamp((Outer - FMath::Sqrt(FMath::Square(X - CX) + FMath::Square(Y - CY))) / Span, 0.0f, 1.0f);
		const float W = T * T * (3.0f - 2.0f * T);
		float V = 0.0f;
		if (AR >= 0 && AR < MapH)
		{
			const int32 C = ((AQ + (AR - (AR & 1)) / 2) % MapW + MapW) % MapW;
			V = Seen[AR * MapW + C];
		}
		Acc += V * W;
		WSum += W;
	}
	return Acc / FMath::Max(WSum, 1e-4f);
}

float UXWMapFogComponent::LayerZ(int32 Layer) const
{
	const FXWFogConfig& C = XWMapFog::GetConfig();
	return TopZ + C.CloudLift + Layer * C.CloudLayerGap;
}

void UXWMapFogComponent::RecomputeMask(int32 X0, int32 Y0, int32 X1, int32 Y1)
{
	X0 = FMath::Clamp(X0, 0, MaskW); X1 = FMath::Clamp(X1, 0, MaskW);
	Y0 = FMath::Clamp(Y0, 0, MaskH); Y1 = FMath::Clamp(Y1, 0, MaskH);
	if (!MaskTexture || X0 >= X1 || Y0 >= Y1 || Seen.Num() != MapW * MapH) { return; }

	const int32 Stride = MaskBlurStride, Reach = 3 * Stride;
	const int32 IX0 = FMath::Max(0, X0 - Reach), IX1 = FMath::Min(MaskW, X1 + Reach);
	const int32 IY0 = FMath::Max(0, Y0 - Reach), IY1 = FMath::Min(MaskH, Y1 + Reach);
	for (int32 J = IY0; J < IY1; ++J)
	{
		for (int32 I = IX0; I < IX1; ++I) { MaskRaw[J * MaskW + I] = 1.0f - SeenAtLocal(MaskMinX + I * MaskStep, MaskMinY + J * MaskStep); }
	}
	// 二项式模糊，横竖各一遍（隔 Stride 个点取，半径约 CloudRollWidth）
	for (int32 J = IY0; J < IY1; ++J)
	{
		for (int32 I = X0; I < X1; ++I)
		{
			float Sum = 0.0f;
			for (int32 K = 0; K < 7; ++K) { Sum += FogBinomial[K] * MaskRaw[J * MaskW + FMath::Clamp(I + (K - 3) * Stride, 0, MaskW - 1)]; }
			MaskTmp[J * MaskW + I] = Sum / 64.0f;
		}
	}
	FFloat16Color* Region = static_cast<FFloat16Color*>(FMemory::Malloc((X1 - X0) * (Y1 - Y0) * sizeof(FFloat16Color)));
	for (int32 J = Y0; J < Y1; ++J)
	{
		for (int32 I = X0; I < X1; ++I)
		{
			float Sum = 0.0f;
			for (int32 K = 0; K < 7; ++K) { Sum += FogBinomial[K] * MaskTmp[FMath::Clamp(J + (K - 3) * Stride, 0, MaskH - 1) * MaskW + I]; }
			Region[(J - Y0) * (X1 - X0) + (I - X0)] = FFloat16Color(FLinearColor(FMath::Clamp(Sum / 64.0f, 0.0f, 1.0f), 0.0f, 0.0f, 1.0f));
		}
	}
	const TSharedRef<FUpdateTextureRegion2D> Rect = MakeShared<FUpdateTextureRegion2D>(X0, Y0, 0, 0, X1 - X0, Y1 - Y0);
	MaskTexture->UpdateTextureRegions(0, 1, &Rect.Get(), (X1 - X0) * sizeof(FFloat16Color), sizeof(FFloat16Color), reinterpret_cast<uint8*>(Region),
		[Rect](uint8* Data, const FUpdateTextureRegion2D*) { FMemory::Free(Data); });
}

void UXWMapFogComponent::RecomputeMaskForTiles(int32 Col0, int32 Row0, int32 Col1, int32 Row1)
{
	// 挨着东西两头的格会影响图外那一圈（环绕），整张重算
	if (Col0 <= 2 || Col1 >= MapW - 3) { RecomputeMask(0, 0, MaskW, MaskH); return; }
	const float ColStep = 1.7320508f * Radius, RowStep = 1.5f * Radius;
	const int32 Reach = 3 * MaskBlurStride;
	const int32 X0 = FMath::FloorToInt((ColStep * (Col0 - 1.5f) - MaskMinX) / MaskStep) - Reach;
	const int32 X1 = FMath::CeilToInt((ColStep * (Col1 + 2.0f) - MaskMinX) / MaskStep) + Reach + 1;
	const int32 Y0 = FMath::FloorToInt((RowStep * Row0 - 2.0f * Radius - MaskMinY) / MaskStep) - Reach;
	const int32 Y1 = FMath::CeilToInt((RowStep * Row1 + 2.0f * Radius - MaskMinY) / MaskStep) + Reach + 1;
	RecomputeMask(X0, Y0, X1, Y1);
}

void UXWMapFogComponent::BuildMask()
{
	AActor* Owner = GetOwner();
	if (!Owner || MapW <= 0 || MapH <= 0) { return; }
	const double T0 = FPlatformTime::Seconds();
	const FXWFogConfig& C = XWMapFog::GetConfig();
	const float ColStep = 1.7320508f * Radius, RowStep = 1.5f * Radius;
	const float MinX = -ColStep * (0.5f + C.CloudMargin), MaxX = ColStep * (MapW + C.CloudMargin);
	const float MinY = -Radius - RowStep * C.CloudMargin, MaxY = RowStep * (MapH - 1) + Radius + RowStep * C.CloudMargin;

	// 云遮罩
	MaskStep = C.CloudMaskStep;
	MaskMinX = MinX;
	MaskMinY = MinY;
	MaskW = FMath::CeilToInt((MaxX - MinX) / MaskStep) + 1;
	MaskH = FMath::CeilToInt((MaxY - MinY) / MaskStep) + 1;
	MaskBlurStride = FMath::Max(1, FMath::RoundToInt(C.CloudRollWidth / (3.0f * MaskStep)));
	MaskRaw.Init(1.0f, MaskW * MaskH);
	MaskTmp.Init(1.0f, MaskW * MaskH);

	MaskTexture = UTexture2D::CreateTransient(MaskW, MaskH, PF_FloatRGBA);   // 半精度：8 位的遮罩在交界处成一圈圈台阶
	if (MaskTexture)
	{
		MaskTexture->Filter = TF_Bilinear;
		MaskTexture->SRGB = false;
		MaskTexture->AddressX = TA_Clamp;
		MaskTexture->AddressY = TA_Clamp;
		MaskTexture->UpdateResource();
	}
	RecomputeMask(0, 0, MaskW, MaskH);

	UE_LOG(LogXW, Display, TEXT("[XW.Fog] Cloud mask built: %d x %d (blur stride %d), %.1f ms"),
		MaskW, MaskH, MaskBlurStride, (FPlatformTime::Seconds() - T0) * 1000.0);
}

// ---------------------------------------------------------------------------
// 材质参数
// ---------------------------------------------------------------------------

void UXWMapFogComponent::EnsurePost()
{
	if (PostComponent) { return; }
	AActor* Owner = GetOwner();
	if (!Owner) { return; }
	UMaterialInterface* Base = LoadObject<UMaterialInterface>(nullptr, PostMaterialPath);
	if (!Base)
	{
		UE_LOG(LogXW, Warning, TEXT("[XW.Fog] M_XWFogPost missing (run Scripts/create_xw_fog_post.py)"));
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
	const FXWFogConfig& C = XWMapFog::GetConfig();
	const AActor* Owner = GetOwner();
	if (!Owner) { return; }
	const FLinearColor Origin(Owner->GetActorLocation());
	const float Scale = FMath::Max(Owner->GetActorScale3D().X, KINDA_SMALL_NUMBER);

	if (bShown) { EnsurePost(); }
	if (!PostComponent || !PostMaterial) { return; }
	PostComponent->bEnabled = bShown;
	if (!bShown) { return; }
	PostMaterial->SetTextureParameterValue(TEXT("FogInfo"), FogTexture);
	PostMaterial->SetScalarParameterValue(TEXT("MapW"), MapW);
	PostMaterial->SetScalarParameterValue(TEXT("MapH"), MapH);
	PostMaterial->SetScalarParameterValue(TEXT("HexRadius"), Radius);
	PostMaterial->SetVectorParameterValue(TEXT("MapOrigin"), Origin);
	PostMaterial->SetScalarParameterValue(TEXT("MapScale"), Scale);
	PostMaterial->SetScalarParameterValue(TEXT("SeenSaturation"), C.SeenSaturation);
	PostMaterial->SetScalarParameterValue(TEXT("SeenBrightness"), C.SeenBrightness);
	PostMaterial->SetVectorParameterValue(TEXT("SeenTint"), C.SeenTint);
	PostMaterial->SetVectorParameterValue(TEXT("VoidColor"), C.VoidColor);
	PostMaterial->SetScalarParameterValue(TEXT("EdgeWarp"), C.EdgeWarp);
	PostMaterial->SetScalarParameterValue(TEXT("BaseTex"), C.CloudBaseTex);
	// 薄云与云影：两层云片的高度与样子，后处理按视线交点算
	if (MaskTexture) { PostMaterial->SetTextureParameterValue(TEXT("CloudMask"), MaskTexture); }
	PostMaterial->SetScalarParameterValue(TEXT("MaskMinX"), MaskMinX);
	PostMaterial->SetScalarParameterValue(TEXT("MaskMinY"), MaskMinY);
	PostMaterial->SetScalarParameterValue(TEXT("MaskStep"), MaskStep);
	PostMaterial->SetScalarParameterValue(TEXT("MaskW"), MaskW);
	PostMaterial->SetScalarParameterValue(TEXT("MaskH"), MaskH);
	for (int32 L = 0; L < CloudLayers; ++L)
	{
		const FXWCloudLayerLook& Look = CloudLayerLook[L];
		const float TileScale = L == 0 ? 1.0f : C.CloudLayer2Scale;
		auto Name = [L](const TCHAR* Base) { return FName(*FString::Printf(TEXT("%s%d"), Base, L)); };
		PostMaterial->SetScalarParameterValue(Name(TEXT("LayerZ")), LayerZ(L));
		PostMaterial->SetScalarParameterValue(Name(TEXT("TileA")), C.CloudTileA * TileScale);
		PostMaterial->SetScalarParameterValue(Name(TEXT("TileB")), C.CloudTileB * TileScale);
		PostMaterial->SetScalarParameterValue(Name(TEXT("Angle")), Look.Angle);
		PostMaterial->SetScalarParameterValue(Name(TEXT("Seed")), Look.Seed);
		PostMaterial->SetScalarParameterValue(Name(TEXT("Alpha")), MaskTexture ? Look.Alpha : 0.0f);
		PostMaterial->SetScalarParameterValue(Name(TEXT("Lit")), Look.Lit);
	}
	PostMaterial->SetScalarParameterValue(TEXT("Flow"), C.CloudFlow);
	PostMaterial->SetScalarParameterValue(TEXT("Cover"), C.CloudCover);
	PostMaterial->SetScalarParameterValue(TEXT("Opacity"), C.CloudOpacity);
	PostMaterial->SetScalarParameterValue(TEXT("EdgeMin"), C.CloudEdgeMin);
	PostMaterial->SetScalarParameterValue(TEXT("EdgeMax"), C.CloudEdgeMax);
	PostMaterial->SetScalarParameterValue(TEXT("CloudWarp"), C.CloudEdgeWarp);
	PostMaterial->SetScalarParameterValue(TEXT("Brightness"), C.CloudBrightness);
	PostMaterial->SetVectorParameterValue(TEXT("LitColor"), C.CloudLit);
	PostMaterial->SetVectorParameterValue(TEXT("ShadeColor"), C.CloudShade);
	PostMaterial->SetScalarParameterValue(TEXT("ShadowStrength"), MaskTexture ? C.CloudShadowStrength : 0.0f);
}
