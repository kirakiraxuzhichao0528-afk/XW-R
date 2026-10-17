// Copyright Epic Games, Inc. All Rights Reserved.

#include "Render/XWArtStyleSample.h"

#include "ProceduralMeshComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Components/SceneCaptureComponent2D.h"
#include "Components/PostProcessComponent.h"
#include "Components/DirectionalLightComponent.h"
#include "Engine/DirectionalLight.h"
#include "Engine/StaticMesh.h"
#include "Engine/Texture2D.h"
#include "Engine/TextureRenderTarget2D.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "HAL/FileManager.h"
#include "HAL/IConsoleManager.h"
#include "ImageCore.h"
#include "ImageUtils.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Materials/MaterialInterface.h"
#include "Misc/Paths.h"
#include "TextureResource.h"
#include "TimerManager.h"

DEFINE_LOG_CATEGORY_STATIC(LogXWArtStyle, Log, All);

namespace XWArtStyleLocal
{
	const TCHAR* TerrainMaterialPath = TEXT("/Game/XW/ArtStyle/M_XWArtStyleTerrain.M_XWArtStyleTerrain");
	const TCHAR* PixelMaterialPath = TEXT("/Game/XW/ArtStyle/M_XWArtStylePixelPost.M_XWArtStylePixelPost");
	const TCHAR* SpriteMaterialPath = TEXT("/Game/XW/ArtStyle/M_XWArtStyleSprite.M_XWArtStyleSprite");

	enum class ETerrainKind : uint8 { Grass, Sand, Snow };

	struct FSampleHex
	{
		int32 Q;
		int32 R;
		int32 Tier;
		ETerrainKind Kind;
	};

	// 中心 + 两圈（轴坐标，r 越大离镜头越远）：远处高、雪；中间草；近处低、沙
	const FSampleHex Hexes[] =
	{
		{ 0, -2, 0, ETerrainKind::Sand }, { 1, -2, 0, ETerrainKind::Sand }, { 2, -2, 0, ETerrainKind::Sand },
		{ -1, -1, 0, ETerrainKind::Sand }, { 0, -1, 1, ETerrainKind::Grass }, { 1, -1, 1, ETerrainKind::Grass }, { 2, -1, 0, ETerrainKind::Sand },
		{ -2, 0, 1, ETerrainKind::Grass }, { -1, 0, 1, ETerrainKind::Grass }, { 0, 0, 1, ETerrainKind::Grass }, { 1, 0, 1, ETerrainKind::Grass }, { 2, 0, 1, ETerrainKind::Grass },
		{ -2, 1, 2, ETerrainKind::Snow }, { -1, 1, 1, ETerrainKind::Grass }, { 0, 1, 2, ETerrainKind::Snow }, { 1, 1, 1, ETerrainKind::Grass },
		{ -2, 2, 2, ETerrainKind::Snow }, { -1, 2, 2, ETerrainKind::Snow }, { 0, 2, 2, ETerrainKind::Snow },
	};

	struct FSampleProp
	{
		int32 Q;
		int32 R;
		const TCHAR* Mesh;
		float Yaw;
		FVector2D Offset;   // 格内偏移（厘米）
	};

	const FSampleProp Props[] =
	{
		{ 0, 0, TEXT("/Game/XW/KayKit/Buildings/Blue/building_home_A_blue.building_home_A_blue"), 0.0f, FVector2D(0, 0) },
		{ 1, 1, TEXT("/Game/XW/KayKit/Buildings/Blue/building_tower_A_blue.building_tower_A_blue"), 0.0f, FVector2D(0, 0) },
		{ -1, 0, TEXT("/Game/XW/KayKit/Decoration/Nature/trees_A_medium.trees_A_medium"), 0.0f, FVector2D(0, 0) },
		{ 1, -1, TEXT("/Game/XW/KayKit/Decoration/Nature/tree_single_A.tree_single_A"), 30.0f, FVector2D(20, 0) },
		{ -1, 1, TEXT("/Game/XW/KayKit/Decoration/Nature/tree_single_B.tree_single_B"), 0.0f, FVector2D(0, 0) },
		{ 2, -1, TEXT("/Game/XW/KayKit/Decoration/Nature/rock_single_A.rock_single_A"), 0.0f, FVector2D(0, 0) },
	};

	FVector2D HexCenter(int32 Q, int32 R, float Radius)
	{
		return FVector2D(Radius * FMath::Sqrt(3.0f) * (Q + R * 0.5f), Radius * 1.5f * R);
	}

	// 尖顶：第 i 个角在 60i − 30 度；第 i 条边（角 i 到 i+1）的外法线在 60i 度
	FVector2D CornerDir(int32 I)
	{
		const float A = FMath::DegreesToRadians(60.0f * I - 30.0f);
		return FVector2D(FMath::Cos(A), FMath::Sin(A));
	}

	FVector2D EdgeDir(int32 I)
	{
		const float A = FMath::DegreesToRadians(60.0f * I);
		return FVector2D(FMath::Cos(A), FMath::Sin(A));
	}

	FLinearColor KindWeight(ETerrainKind Kind)
	{
		return FLinearColor(Kind == ETerrainKind::Grass ? 1.f : 0.f, Kind == ETerrainKind::Sand ? 1.f : 0.f, Kind == ETerrainKind::Snow ? 1.f : 0.f, 1.f);
	}

	void AddTri(TArray<int32>& Tris, const TArray<FVector>& V, int32 A, int32 B, int32 C, const FVector& Want)
	{
		const FVector N = (V[B] - V[C]) ^ (V[A] - V[C]);
		if ((N | Want) < 0.0) { Swap(B, C); }
		Tris.Add(A); Tris.Add(B); Tris.Add(C);
	}

	UTexture2D* MakeTexture(int32 W, int32 H, const TArray<FColor>& Pixels, bool bSRGB, UObject* Outer)
	{
		UTexture2D* T = UTexture2D::CreateTransient(W, H, PF_B8G8R8A8);
		if (!T) { return nullptr; }
		T->Filter = TF_Nearest;
		T->SRGB = bSRGB;
		T->AddressX = TA_Wrap;
		T->AddressY = TA_Wrap;
		FTexture2DMipMap& Mip = T->GetPlatformData()->Mips[0];
		void* Data = Mip.BulkData.Lock(LOCK_READ_WRITE);
		FMemory::Memcpy(Data, Pixels.GetData(), Pixels.Num() * sizeof(FColor));
		Mip.BulkData.Unlock();
		T->UpdateResource();
		return T;
	}

	void SavePng(const FString& Path, int32 W, int32 H, const TArray<FColor>& Pixels)
	{
		FImage Img(W, H, ERawImageFormat::BGRA8, EGammaSpace::sRGB);
		FMemory::Memcpy(Img.RawData.GetData(), Pixels.GetData(), Pixels.Num() * sizeof(FColor));
		if (!FImageUtils::SaveImageByExtension(*Path, Img))
		{
			UE_LOG(LogXWArtStyle, Warning, TEXT("Cannot save %s"), *Path);
		}
	}

	void ForEachSample(UWorld* World, TFunctionRef<void(AXWArtStyleSample&)> Fn)
	{
		if (!World) { return; }
		for (TActorIterator<AXWArtStyleSample> It(World); It; ++It) { Fn(**It); }
	}

	void CmdMode(const TArray<FString>& Args, UWorld* World)
	{
		const int32 M = Args.Num() > 0 ? FCString::Atoi(*Args[0]) : 0;
		ForEachSample(World, [M](AXWArtStyleSample& S) { S.SetMode(M); });
	}

	void CmdBake(const TArray<FString>&, UWorld* World)
	{
		ForEachSample(World, [](AXWArtStyleSample& S) { S.Bake(); });
	}

	void CmdSun(const TArray<FString>& Args, UWorld* World)
	{
		if (!World || Args.Num() < 2) { return; }
		const FRotator Rot(FCString::Atof(*Args[0]), FCString::Atof(*Args[1]), 0.0);
		for (TActorIterator<ADirectionalLight> It(World); It; ++It)
		{
			if (It->GetComponent() && It->GetComponent()->CastShadows)
			{
				It->SetActorRotation(Rot);
				UE_LOG(LogXWArtStyle, Display, TEXT("Sun -> pitch %.0f yaw %.0f"), Rot.Pitch, Rot.Yaw);
				return;
			}
		}
	}

	FAutoConsoleCommandWithWorldAndArgs GXWArtStyleModeCmd(TEXT("XW.ArtStyle"),
		TEXT("Art style sample mode: 0 plain 3D, 1 3D + pixel pass, 2 baked pixel sprites, 3 sprites + pixel pass"),
		FConsoleCommandWithWorldAndArgsDelegate::CreateStatic(&CmdMode));
	FAutoConsoleCommandWithWorldAndArgs GXWArtStyleBakeCmd(TEXT("XW.ArtStyle.Bake"),
		TEXT("Re-bake the art style sample props into pixel sprites"),
		FConsoleCommandWithWorldAndArgsDelegate::CreateStatic(&CmdBake));
	FAutoConsoleCommandWithWorldAndArgs GXWArtStyleSunCmd(TEXT("XW.ArtStyle.Sun"),
		TEXT("Rotate the shadow-casting directional light: XW.ArtStyle.Sun <pitch> <yaw>"),
		FConsoleCommandWithWorldAndArgsDelegate::CreateStatic(&CmdSun));
}


AXWArtStyleSample::AXWArtStyleSample()
{
	PrimaryActorTick.bCanEverTick = false;

	Terrain = CreateDefaultSubobject<UProceduralMeshComponent>(TEXT("Terrain"));
	Terrain->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	Terrain->bUseAsyncCooking = false;
	RootComponent = Terrain;

	Sprites = CreateDefaultSubobject<UProceduralMeshComponent>(TEXT("Sprites"));
	Sprites->SetupAttachment(RootComponent);
	Sprites->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	Sprites->bUseAsyncCooking = false;

	PixelPost = CreateDefaultSubobject<UPostProcessComponent>(TEXT("PixelPost"));
	PixelPost->SetupAttachment(RootComponent);
	PixelPost->bUnbound = true;
	PixelPost->Priority = 10.0f;
	PixelPost->bEnabled = false;
}

void AXWArtStyleSample::OnConstruction(const FTransform& Transform)
{
	Super::OnConstruction(Transform);
	// 生成关卡的命令行里不建：材质实例与贴图都是临时的
	if (!IsRunningCommandlet())
	{
		BuildTerrain();
	}
}

void AXWArtStyleSample::BeginPlay()
{
	Super::BeginPlay();
	BuildTerrain();
	PlaceProps();
	SetMode(Mode);
	// 等材质编译完、物件真正画出来再拍
	FTimerHandle Handle;
	GetWorldTimerManager().SetTimer(Handle, FTimerDelegate::CreateWeakLambda(this, [this]()
	{
		Bake();
		SetMode(Mode);
	}), 3.0f, false);
}

UTexture2D* AXWArtStyleSample::LoadPixelTexture(const FString& Path, bool bSRGB)
{
	FImage Img;
	if (!FImageUtils::LoadImage(*Path, Img))
	{
		UE_LOG(LogXWArtStyle, Warning, TEXT("Cannot read %s (run Scripts/art_style_textures.py)"), *Path);
		return nullptr;
	}
	Img.ChangeFormat(ERawImageFormat::BGRA8, EGammaSpace::sRGB);
	TArray<FColor> Pixels;
	Pixels.Append(Img.AsBGRA8().GetData(), Img.AsBGRA8().Num());
	UTexture2D* T = XWArtStyleLocal::MakeTexture(Img.SizeX, Img.SizeY, Pixels, bSRGB, this);
	KeepAlive.Add(T);
	return T;
}

void AXWArtStyleSample::LoadTerrainTextures()
{
	if (!TerrainMaterial)
	{
		return;
	}
	const FString Dir = FPaths::ProjectDir() / TEXT("RawAssets/ArtStyle/tex");
	const TPair<const TCHAR*, const TCHAR*> Slots[] =
	{
		{ TEXT("GrassTex"), TEXT("grass.png") }, { TEXT("SandTex"), TEXT("sand.png") },
		{ TEXT("SnowTex"), TEXT("snow.png") }, { TEXT("CliffTex"), TEXT("cliff.png") },
	};
	for (const auto& Slot : Slots)
	{
		if (UTexture2D* T = LoadPixelTexture(Dir / Slot.Value, true))
		{
			TerrainMaterial->SetTextureParameterValue(Slot.Key, T);
		}
	}
	TerrainMaterial->SetScalarParameterValue(TEXT("PixelCm"), PixelCm);
}

void AXWArtStyleSample::BuildTerrain()
{
	TArray<FVector> Verts;
	TArray<int32> Tris;
	TArray<FVector> Normals;
	TArray<FVector2D> UVs;
	TArray<FLinearColor> Colors;
	TArray<FProcMeshTangent> Tangents;

	const int32 Count = UE_ARRAY_COUNT(XWArtStyleLocal::Hexes);
	auto FindHex = [&](const FVector2D& P) -> const XWArtStyleLocal::FSampleHex*
	{
		for (const XWArtStyleLocal::FSampleHex& H : XWArtStyleLocal::Hexes)
		{
			if (FVector2D::Distance(XWArtStyleLocal::HexCenter(H.Q, H.R, HexRadius), P) < HexRadius * 0.5f) { return &H; }
		}
		return nullptr;
	};

	for (int32 Index = 0; Index < Count; ++Index)
	{
		const XWArtStyleLocal::FSampleHex& H = XWArtStyleLocal::Hexes[Index];
		const FVector2D C = XWArtStyleLocal::HexCenter(H.Q, H.R, HexRadius);
		const float Top = H.Tier * LayerHeight;

		// 顶面：中心 + 六角扇形；角的权重 = 共享这个角的各格地形的平均（地表混合）
		const int32 Base = Verts.Num();
		Verts.Add(FVector(C, Top));
		Normals.Add(FVector::UpVector);
		Colors.Add(XWArtStyleLocal::KindWeight(H.Kind));
		for (int32 I = 0; I < 6; ++I)
		{
			const FVector2D P = C + XWArtStyleLocal::CornerDir(I) * HexRadius;
			FLinearColor W(0, 0, 0, 0);
			int32 N = 0;
			for (const XWArtStyleLocal::FSampleHex& O : XWArtStyleLocal::Hexes)
			{
				if (FVector2D::Distance(XWArtStyleLocal::HexCenter(O.Q, O.R, HexRadius), P) < HexRadius * 1.01f)
				{
					W += XWArtStyleLocal::KindWeight(O.Kind);
					++N;
				}
			}
			Verts.Add(FVector(P, Top));
			Normals.Add(FVector::UpVector);
			Colors.Add(N > 0 ? W / float(N) : XWArtStyleLocal::KindWeight(H.Kind));
		}
		for (int32 I = 0; I < 6; ++I)
		{
			XWArtStyleLocal::AddTri(Tris, Verts, Base, Base + 1 + I, Base + 1 + (I + 1) % 6, FVector::UpVector);
		}

		// 侧面：邻格更低或没有邻格时立一面崖壁，往下接到邻格顶面（没有邻格就到 −1 层）
		for (int32 I = 0; I < 6; ++I)
		{
			const FVector2D Out = XWArtStyleLocal::EdgeDir(I);
			const XWArtStyleLocal::FSampleHex* Nb = FindHex(C + Out * HexRadius * FMath::Sqrt(3.0f));
			const float Bottom = Nb ? Nb->Tier * LayerHeight : -LayerHeight;
			if (Bottom >= Top) { continue; }
			const FVector2D A = C + XWArtStyleLocal::CornerDir(I) * HexRadius;
			const FVector2D B = C + XWArtStyleLocal::CornerDir((I + 1) % 6) * HexRadius;
			const FVector N3(Out, 0.0);
			const int32 S = Verts.Num();
			Verts.Add(FVector(A, Top)); Verts.Add(FVector(B, Top)); Verts.Add(FVector(B, Bottom)); Verts.Add(FVector(A, Bottom));
			for (int32 K = 0; K < 4; ++K) { Normals.Add(N3); Colors.Add(XWArtStyleLocal::KindWeight(H.Kind)); }
			XWArtStyleLocal::AddTri(Tris, Verts, S, S + 1, S + 2, N3);
			XWArtStyleLocal::AddTri(Tris, Verts, S, S + 2, S + 3, N3);
		}
	}
	UVs.SetNumZeroed(Verts.Num());

	Terrain->ClearAllMeshSections();
	Terrain->CreateMeshSection_LinearColor(0, Verts, Tris, Normals, UVs, Colors, Tangents, false);

	if (!TerrainMaterial)
	{
		if (UMaterialInterface* M = LoadObject<UMaterialInterface>(nullptr, XWArtStyleLocal::TerrainMaterialPath))
		{
			TerrainMaterial = UMaterialInstanceDynamic::Create(M, this);
			LoadTerrainTextures();
		}
		else
		{
			UE_LOG(LogXWArtStyle, Warning, TEXT("Missing %s (run Scripts/create_xw_art_style_materials.py)"), XWArtStyleLocal::TerrainMaterialPath);
		}
	}
	if (TerrainMaterial)
	{
		Terrain->SetMaterial(0, TerrainMaterial);
	}
}

void AXWArtStyleSample::PlaceProps()
{
	for (UStaticMeshComponent* P : Props) { if (P) { P->DestroyComponent(); } }
	Props.Reset();
	for (const XWArtStyleLocal::FSampleProp& Def : XWArtStyleLocal::Props)
	{
		UStaticMesh* Mesh = LoadObject<UStaticMesh>(nullptr, Def.Mesh);
		if (!Mesh)
		{
			UE_LOG(LogXWArtStyle, Warning, TEXT("Missing mesh %s"), Def.Mesh);
			continue;
		}
		int32 Tier = 0;
		for (const XWArtStyleLocal::FSampleHex& H : XWArtStyleLocal::Hexes) { if (H.Q == Def.Q && H.R == Def.R) { Tier = H.Tier; } }
		UStaticMeshComponent* C = NewObject<UStaticMeshComponent>(this);
		C->SetStaticMesh(Mesh);
		C->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		C->SetupAttachment(RootComponent);
		C->RegisterComponent();
		const FVector2D XY = XWArtStyleLocal::HexCenter(Def.Q, Def.R, HexRadius) + Def.Offset;
		C->SetRelativeLocationAndRotation(FVector(XY, Tier * LayerHeight), FRotator(0.0, Def.Yaw, 0.0));
		Props.Add(C);
	}
}

void AXWArtStyleSample::SetMode(int32 NewMode)
{
	Mode = FMath::Clamp(NewMode, 0, 3);
	const bool bSprites = Mode >= 2;
	if (bSprites && !bBaked)
	{
		Bake();
	}
	for (UStaticMeshComponent* P : Props) { if (P) { P->SetVisibility(!bSprites); } }
	Sprites->SetVisibility(bSprites);

	const bool bPixel = Mode == 1 || Mode == 3;
	if (bPixel && !PixelMaterial)
	{
		if (UMaterialInterface* M = LoadObject<UMaterialInterface>(nullptr, XWArtStyleLocal::PixelMaterialPath))
		{
			PixelMaterial = UMaterialInstanceDynamic::Create(M, this);
			PixelPost->Settings.AddBlendable(PixelMaterial, 1.0f);
		}
	}
	if (PixelMaterial)
	{
		PixelMaterial->SetScalarParameterValue(TEXT("BlockPx"), BlockPx);
	}
	PixelPost->bEnabled = bPixel;
	UE_LOG(LogXWArtStyle, Display, TEXT("Art style mode %d"), Mode);
}

void AXWArtStyleSample::Bake()
{
	UMaterialInterface* SpriteBase = LoadObject<UMaterialInterface>(nullptr, XWArtStyleLocal::SpriteMaterialPath);
	if (!SpriteBase || Props.Num() == 0)
	{
		UE_LOG(LogXWArtStyle, Warning, TEXT("Bake skipped (sprite material or props missing)"));
		return;
	}
	// 拍的时候物件必须是显示的
	for (UStaticMeshComponent* P : Props) { if (P) { P->SetVisibility(true); } }

	const FRotator ViewRot = ViewRotation;
	const FVector Fwd = ViewRot.Vector();
	const FVector Right = FRotationMatrix(ViewRot).GetScaledAxis(EAxis::Y);
	const FVector Up = FRotationMatrix(ViewRot).GetScaledAxis(EAxis::Z);
	const FString OutDir = FPaths::ProjectDir() / TEXT("RawAssets/ArtStyle/bake");
	IFileManager::Get().MakeDirectory(*OutDir, true);

	USceneCaptureComponent2D* Cap = NewObject<USceneCaptureComponent2D>(this);
	Cap->bCaptureEveryFrame = false;
	Cap->bCaptureOnMovement = false;
	Cap->ProjectionType = ECameraProjectionMode::Orthographic;
	Cap->PrimitiveRenderMode = ESceneCapturePrimitiveRenderMode::PRM_UseShowOnlyList;
	Cap->RegisterComponent();

	Sprites->ClearAllMeshSections();
	const FColor Ink(40, 36, 43, 255);      // 溪间四时的墨色 #28242b

	for (int32 PropIndex = 0; PropIndex < Props.Num(); ++PropIndex)
	{
		UStaticMeshComponent* Prop = Props[PropIndex];
		if (!Prop) { continue; }

		// 物件在视平面上的范围（以落地点为原点，沿镜头右 / 上两个轴）
		const FBox Box = Prop->Bounds.GetBox();
		const FVector Ground(Box.GetCenter().X, Box.GetCenter().Y, Box.Min.Z);
		float MinR = FLT_MAX, MaxR = -FLT_MAX, MinU = FLT_MAX, MaxU = -FLT_MAX;
		for (int32 K = 0; K < 8; ++K)
		{
			const FVector Corner((K & 1) ? Box.Max.X : Box.Min.X, (K & 2) ? Box.Max.Y : Box.Min.Y, (K & 4) ? Box.Max.Z : Box.Min.Z);
			const FVector D = Corner - Ground;
			MinR = FMath::Min(MinR, float(D | Right)); MaxR = FMath::Max(MaxR, float(D | Right));
			MinU = FMath::Min(MinU, float(D | Up)); MaxU = FMath::Max(MaxU, float(D | Up));
		}
		const int32 W = FMath::Max(4, FMath::CeilToInt((MaxR - MinR + 2 * PixelCm) / PixelCm));
		const int32 H = FMath::Max(4, FMath::CeilToInt((MaxU - MinU + 2 * PixelCm) / PixelCm));
		const FVector Center = Ground + Right * ((MinR + MaxR) * 0.5f) + Up * ((MinU + MaxU) * 0.5f);

		Cap->ShowOnlyComponents.Reset();
		Cap->ShowOnlyComponent(Prop);
		Cap->OrthoWidth = W * PixelCm;
		Cap->SetWorldLocationAndRotation(Center - Fwd * 3000.0, ViewRot);

		auto Shoot = [&](ESceneCaptureSource Source, TArray<FLinearColor>& Out)
		{
			UTextureRenderTarget2D* RT = NewObject<UTextureRenderTarget2D>(this);
			RT->RenderTargetFormat = RTF_RGBA16f;
			RT->ClearColor = FLinearColor(0, 0, 0, 0);
			RT->InitAutoFormat(W, H);
			RT->UpdateResourceImmediate(true);
			Cap->TextureTarget = RT;
			Cap->CaptureSource = Source;
			Cap->CaptureScene();
			RT->GameThread_GetRenderTargetResource()->ReadLinearColorPixels(Out);
		};
		TArray<FLinearColor> BasePx, NormalPx, DepthPx;
		Shoot(SCS_BaseColor, BasePx);
		Shoot(SCS_Normal, NormalPx);
		Shoot(SCS_SceneDepth, DepthPx);
		if (BasePx.Num() != W * H || NormalPx.Num() != W * H || DepthPx.Num() != W * H)
		{
			UE_LOG(LogXWArtStyle, Warning, TEXT("Bake %s: unexpected pixel counts"), *Prop->GetStaticMesh()->GetName());
			continue;
		}

		// 有没有东西看深度：没拍到的地方深度极大
		const float FarCut = 3000.0f + 2000.0f;
		auto Solid = [&](int32 X, int32 Y) { return X >= 0 && Y >= 0 && X < W && Y < H && DepthPx[Y * W + X].R < FarCut; };
		bool bAnySolid = false;
		bool bNormalSigned = false;
		for (int32 K = 0; K < W * H; ++K)
		{
			bAnySolid |= DepthPx[K].R < FarCut;
			bNormalSigned |= NormalPx[K].R < -0.01f || NormalPx[K].G < -0.01f || NormalPx[K].B < -0.01f;
		}

		TArray<FColor> Base, Normal;
		Base.SetNumZeroed(W * H);
		Normal.SetNumZeroed(W * H);
		int32 Opaque = 0;
		for (int32 Y = 0; Y < H; ++Y)
		{
			for (int32 X = 0; X < W; ++X)
			{
				const int32 K = Y * W + X;
				if (!Solid(X, Y)) { continue; }
				++Opaque;
				const float D = DepthPx[K].R;
				// 墨线：邻居是空的（轮廓），或邻居比我远一截（深度分离）——线落在近的一侧
				bool bInk = false;
				const int32 DX[4] = { 1, -1, 0, 0 };
				const int32 DY[4] = { 0, 0, 1, -1 };
				for (int32 J = 0; J < 4 && !bInk; ++J)
				{
					const int32 NX = X + DX[J], NY = Y + DY[J];
					bInk = !Solid(NX, NY) || DepthPx[NY * W + NX].R > D + 12.0f;
				}
				FColor C = FLinearColor(BasePx[K].R, BasePx[K].G, BasePx[K].B, 1.0f).ToFColorSRGB();
				Base[K] = bInk ? Ink : C;
				FVector N(NormalPx[K].R, NormalPx[K].G, NormalPx[K].B);
				if (!bNormalSigned) { N = N * 2.0 - FVector::OneVector; }
				N = N.GetSafeNormal();
				const FVector E = N * 0.5 + FVector(0.5);
				Normal[K] = FColor(uint8(E.X * 255.0 + 0.5), uint8(E.Y * 255.0 + 0.5), uint8(E.Z * 255.0 + 0.5), 255);
			}
		}
		const FString Name = Prop->GetStaticMesh()->GetName();
		UE_LOG(LogXWArtStyle, Display, TEXT("Bake %s: %dx%d px, %d opaque, normals %s"), *Name, W, H, Opaque,
			bNormalSigned ? TEXT("signed") : TEXT("encoded"));
		if (!bAnySolid) { continue; }
		XWArtStyleLocal::SavePng(OutDir / FString::Printf(TEXT("%02d_%s_base.png"), PropIndex, *Name), W, H, Base);
		XWArtStyleLocal::SavePng(OutDir / FString::Printf(TEXT("%02d_%s_normal.png"), PropIndex, *Name), W, H, Normal);

		UTexture2D* BaseTex = XWArtStyleLocal::MakeTexture(W, H, Base, true, this);
		UTexture2D* NormalTex = XWArtStyleLocal::MakeTexture(W, H, Normal, false, this);
		if (BaseTex) { BaseTex->AddressX = BaseTex->AddressY = TA_Clamp; BaseTex->UpdateResource(); }
		if (NormalTex) { NormalTex->AddressX = NormalTex->AddressY = TA_Clamp; NormalTex->UpdateResource(); }
		KeepAlive.Add(BaseTex);
		KeepAlive.Add(NormalTex);
		UMaterialInstanceDynamic* Mat = UMaterialInstanceDynamic::Create(SpriteBase, this);
		Mat->SetTextureParameterValue(TEXT("BaseTex"), BaseTex);
		Mat->SetTextureParameterValue(TEXT("NormalTex"), NormalTex);
		KeepAlive.Add(Mat);

		// 纸片：垂直于视线，往镜头方向挪到下沿不低于落地点，免得埋进地里（正交下挪动不改变画面）
		const float HalfW = W * PixelCm * 0.5f, HalfH = H * PixelCm * 0.5f;
		const float LowestU = (MinU + MaxU) * 0.5f - HalfH;
		const float Lift = LowestU < 0.0f ? -LowestU * Up.Z / FMath::Max(0.1f, float(-Fwd.Z)) : 0.0f;
		const FVector QuadCenter = Center - Fwd * (Lift + 2.0f) - GetActorLocation();
		TArray<FVector> V = {
			QuadCenter - Right * HalfW + Up * HalfH, QuadCenter + Right * HalfW + Up * HalfH,
			QuadCenter + Right * HalfW - Up * HalfH, QuadCenter - Right * HalfW - Up * HalfH };
		TArray<int32> T;
		XWArtStyleLocal::AddTri(T, V, 0, 1, 2, -Fwd);
		XWArtStyleLocal::AddTri(T, V, 0, 2, 3, -Fwd);
		TArray<FVector> N4 = { -Fwd, -Fwd, -Fwd, -Fwd };
		TArray<FVector2D> UV4 = { FVector2D(0, 0), FVector2D(1, 0), FVector2D(1, 1), FVector2D(0, 1) };
		TArray<FLinearColor> C4 = { FLinearColor::White, FLinearColor::White, FLinearColor::White, FLinearColor::White };
		TArray<FProcMeshTangent> T4;
		const int32 Section = Sprites->GetNumSections();
		Sprites->CreateMeshSection_LinearColor(Section, V, T, N4, UV4, C4, T4, false);
		Sprites->SetMaterial(Section, Mat);
	}
	Cap->DestroyComponent();
	bBaked = true;
	UE_LOG(LogXWArtStyle, Display, TEXT("Bake done: %d sprites -> %s"), Sprites->GetNumSections(), *OutDir);
}
