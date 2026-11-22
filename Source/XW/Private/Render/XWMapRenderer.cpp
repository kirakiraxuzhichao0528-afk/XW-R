// Copyright Epic Games, Inc. All Rights Reserved.
//
// 地图渲染器：构造、画面（曝光）、图层开关、格子坐标与地面高度的查询、关卡天空类 Actor 的隐藏与还原。
// 其余按事分在 XWMapRendererBuild（建图）、Refresh（按世界状态刷新）、Tiles（KayKit 地块与像素地块）、Rivers（河流与卡通水）、FX（效果层）。

#include "Render/XWMapRenderer.h"
#include "Render/XWMapRendererImpl.h"
#include "MapGen/MapGenerator.h"
#include "Materials/MaterialInterface.h"
#include "ProceduralMeshComponent.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "Components/HierarchicalInstancedStaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Render/XWMapFog.h"
#include "Render/XWReasonTree.h"
#include "Render/XWLambLook.h"
#include "EngineUtils.h"
// 「画面」后处理（曝光，低模地图美术 M-3a）
#include "Components/PostProcessComponent.h"
#include "HAL/IConsoleManager.h"
#include "UObject/UObjectIterator.h"
#include "Game/XWGameLog.h"
#include "MapGen/WorldMapBuilder.h"

namespace
{
	void OnXWLookCVarChanged(IConsoleVariable*);

	TAutoConsoleVariable<float> CVarXWExposure(
		TEXT("XW.Look.Exposure"), 99.0f,
		TEXT("Exposure bias of the map view (99 = renderer setting)"),
		FConsoleVariableDelegate::CreateStatic(&OnXWLookCVarChanged), ECVF_Default);

	void OnXWLookCVarChanged(IConsoleVariable*)
	{
		for (TObjectIterator<AXWMapRenderer> It; It; ++It)
		{
			if (!It->IsTemplate() && It->GetWorld())
			{
				It->ApplyLook();
			}
		}
	}
}

namespace
{
	/**
	 * ⭐ 边界高亮的文明配色（BV-3）——与 BV-1/BV-2 城市模型选用的
	 *   KayKit Blue/Green/Red/Yellow 四色**同一份循环顺序**，只是这里要的是
	 *   实际 RGB（描边是程序化网格的顶点色，不是挑素材）。
	 * ⚠️ 数值是目测取的代表色，不是从 KayKit 调色板贴图里采样出来的精确值——
	 *    占位阶段先这样，颜色对不对以用户实机为准。
	 */
	FColor GetCityColorRGB(int32 ColorIndex)
	{
		static const FColor Colors[4] =
		{
			FColor(60, 110, 220),   // Blue
			FColor(70, 170, 80),    // Green
			FColor(200, 60, 60),    // Red
			FColor(230, 190, 50),   // Yellow
		};
		return Colors[((ColorIndex % 4) + 4) % 4];
	}
}

AXWMapRenderer::AXWMapRenderer()
{
	Impl = MakePimpl<FXWMapRendererImpl>();

	// 效果层的灯要呼吸、点击时闪一下（R-8）：有效果了才开 Tick（SpawnModelFX / ReactTile）
	PrimaryActorTick.bCanEverTick = true;
	PrimaryActorTick.bStartWithTickEnabled = false;

	MeshComponent = CreateDefaultSubobject<UProceduralMeshComponent>(TEXT("MapMesh"));
	RootComponent = MeshComponent;

	// 地图是静态几何，关掉碰撞省事省性能。
	// 以后拾取地块走射线打逻辑层，不靠物理。
	MeshComponent->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	MeshComponent->bUseAsyncCooking = false;

	// ⭐ 边界描边独立一个网格组件（BV-3）——重建节奏跟地形不一样，见头文件注释。
	BorderMeshComponent = CreateDefaultSubobject<UProceduralMeshComponent>(TEXT("BorderMesh"));
	BorderMeshComponent->SetupAttachment(RootComponent);
	BorderMeshComponent->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	BorderMeshComponent->SetCastShadow(false);
	BorderMeshComponent->bUseAsyncCooking = false;

	// 战争迷雾（E-5；迷雾 F-1 / F-2b 起：迷雾图、后处理、云海都在这个组件）
	FogComponent =CreateDefaultSubobject<UXWMapFogComponent>(TEXT("Fog"));

	// 理性之树与天空屏障（第一版落地 L9d）：建图后摆在地图正中
	ReasonTreeComponent = CreateDefaultSubobject<UXWReasonTreeComponent>(TEXT("ReasonTree"));
	ReasonTreeComponent->SetupAttachment(RootComponent);

	LambLookComponent = CreateDefaultSubobject<UXWLambLookComponent>(TEXT("LambLook"));
	LambLookComponent->SetupAttachment(RootComponent);

	LandmarkMeshComponent = CreateDefaultSubobject<UProceduralMeshComponent>(TEXT("LandmarkMesh"));
	LandmarkMeshComponent->SetupAttachment(RootComponent);
	LandmarkMeshComponent->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	LandmarkMeshComponent->SetCastShadow(false);
	LandmarkMeshComponent->bUseAsyncCooking = false;

	// 像素地块（L-1）：地块要投影（断崖的影子）；河流水面不投
	PixelTerrainComponent = CreateDefaultSubobject<UProceduralMeshComponent>(TEXT("PixelTerrain"));
	PixelTerrainComponent->SetupAttachment(RootComponent);
	PixelTerrainComponent->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	PixelTerrainComponent->bUseAsyncCooking = false;
	AbyssSkirtComponent = CreateDefaultSubobject<UProceduralMeshComponent>(TEXT("AbyssSkirt"));
	AbyssSkirtComponent->SetupAttachment(RootComponent);
	AbyssSkirtComponent->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	AbyssSkirtComponent->SetCastShadow(false);
	AbyssSkirtComponent->bUseAsyncCooking = false;
	AbyssSkirtComponent->SetRenderCustomDepth(true);   // 迷雾后处理按自定义深度认出来，不压成深渊

	PixelRiverComponent = CreateDefaultSubobject<UProceduralMeshComponent>(TEXT("PixelRiver"));
	PixelRiverComponent->SetupAttachment(RootComponent);
	PixelRiverComponent->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	PixelRiverComponent->SetCastShadow(false);
	PixelRiverComponent->bUseAsyncCooking = false;

	RiverFallComponent = CreateDefaultSubobject<UProceduralMeshComponent>(TEXT("RiverFall"));
	RiverFallComponent->SetupAttachment(RootComponent);
	RiverFallComponent->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	RiverFallComponent->SetCastShadow(false);
	RiverFallComponent->bUseAsyncCooking = false;

	ToonSeaComponent = CreateDefaultSubobject<UProceduralMeshComponent>(TEXT("ToonSea"));
	ToonSeaComponent->SetupAttachment(RootComponent);
	ToonSeaComponent->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	ToonSeaComponent->SetCastShadow(false);
	ToonSeaComponent->bUseAsyncCooking = false;

	// 「画面」后处理：不限范围、优先级压过观感关卡里的体积
	LookPostComponent = CreateDefaultSubobject<UPostProcessComponent>(TEXT("LookPost"));
	LookPostComponent->SetupAttachment(RootComponent);
	LookPostComponent->bUnbound = true;
	LookPostComponent->Priority = 90.0f;

	SetupMarkerLayers();
}

void AXWMapRenderer::ApplyLook()
{
	if (!LookPostComponent) { return; }
	const float Override = CVarXWExposure.GetValueOnGameThread();
	LookPostComponent->Settings.bOverride_AutoExposureBias = true;
	LookPostComponent->Settings.AutoExposureBias = Override < 50.0f ? Override : ExposureBias;
	LookPostComponent->bEnabled = true;
	UE_LOG(LogXW, Log, TEXT("[XW.Render] Look: exposure %.2f"), LookPostComponent->Settings.AutoExposureBias);
}

float AXWMapRenderer::TileReliefLift(const FTile& Tile) const
{
	// 火山格的山体由整座火山模型给（C3-9，用户 2026-11-12 定甲）：地形不加高
	if (bVolcanoByModel && Tile.Feature == EFeatureType::Volcano) { return 0.0f; }
	return PixelReliefLift(Tile.Elevation);
}

float AXWMapRenderer::PixelReliefLift(EElevationType Elevation) const
{
	switch (Elevation)
	{
	case EElevationType::Hills:     return PixelHillLiftCm;
	case EElevationType::Mountains: return PixelMountainLiftCm;
	default:                        return 0.0f;
	}
}

void AXWMapRenderer::SetupMarkerLayers()
{
	// ⭐⭐ 三层白膜（M8.9-4，城市已换真模型见 BV-1）—— 用引擎自带的基础形状，**不做美术**。
	//
	//   ⚠️ 三层一起建：⭐ 分开写的话，漏掉一层的症状是
	//      「那类东西一个都不画」—— ⭐⭐ 而它**不报错**，
	//      正是这个项目犯了二十多次的那个形状。
	auto MakeLayer = [this](const TCHAR* Name, const TCHAR* MeshPath, FColor Tint)
		-> UInstancedStaticMeshComponent*
	{
		UInstancedStaticMeshComponent* Layer =
			CreateDefaultSubobject<UInstancedStaticMeshComponent>(Name);
		Layer->SetupAttachment(RootComponent);
		Layer->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		Layer->SetCastShadow(false);

		// ⚠️ 构造期加载 —— ⭐ 引擎自带资产，找不到就退化成"这一层不画"，
		//    ⭐⭐ 而不是崩。
		if (UStaticMesh* Mesh = LoadObject<UStaticMesh>(nullptr, MeshPath))
		{
			Layer->SetStaticMesh(Mesh);
		}

		return Layer;
	};

	PersonMarkers   = MakeLayer(TEXT("PersonMarkers"),
		TEXT("/Engine/BasicShapes/Cone.Cone"),     FColor::White);
	DistrictMarkers = MakeLayer(TEXT("DistrictMarkers"),
		TEXT("/Engine/BasicShapes/Cylinder.Cylinder"), FColor::White);
	GodMarkers      = MakeLayer(TEXT("GodMarkers"),
		TEXT("/Engine/BasicShapes/Sphere.Sphere"), FColor::White);
}

void AXWMapRenderer::ToggleLayer(int32 LayerIndex)
{
	// ⚠️ 下标 0（城市）不再是单个 ISM——真模型按「首都与否 × 文明色」拆成了
	//    `KayKitLayers` 里最多 8 个 `City_*` 层，逐个切。
	if (LayerIndex == 0)
	{
		bCityMarkersVisible = !bCityMarkersVisible;
		for (auto& Pair : KayKitLayers)
		{
			if (Pair.Value && Pair.Key.ToString().StartsWith(TEXT("City_")))
			{
				Pair.Value->SetVisibility(bCityMarkersVisible);
			}
		}
		return;
	}

	// ⚠️ 下标 2（区域与改良）：BV-6 起区域是 `District_*` 层、BV-7 起改良是 `Improvement_*` 层、BV-8 起工地是 `Construction_*` 层（KayKit 模型），白膜层只兜底找不到模型的区域，一起切
	if (LayerIndex == 2)
	{
		bDistrictMarkersVisible = !bDistrictMarkersVisible;
		if (DistrictMarkers) { DistrictMarkers->SetVisibility(bDistrictMarkersVisible); }
		for (auto& Pair : KayKitLayers)
		{
			if (Pair.Value && (Pair.Key.ToString().StartsWith(TEXT("District_")) || Pair.Key.ToString().StartsWith(TEXT("Improvement_"))
				|| Pair.Key.ToString().StartsWith(TEXT("Construction_"))))
			{
				Pair.Value->SetVisibility(bDistrictMarkersVisible);
			}
		}
		return;
	}

	UInstancedStaticMeshComponent* Choices[] = {
		nullptr, PersonMarkers, DistrictMarkers, GodMarkers };

	if (LayerIndex < 0 || LayerIndex >= UE_ARRAY_COUNT(Choices)) { return; }

	if (UInstancedStaticMeshComponent* Layer = Choices[LayerIndex])
	{
		Layer->SetVisibility(!Layer->IsVisible());
	}
}

void AXWMapRenderer::BeginPlay()
{
	Super::BeginPlay();
	ApplyLook();

	// 程序化网格的数据理论上会随关卡复制进 PIE。
	// 万一没有（或这个 Actor 是手放进关卡的），就按自身记录的参数重建一张，
	// 保证一按 Play 至少有图可看，而不是空场景。
	if (MeshComponent->GetNumSections() == 0 && !bSkipBeginPlayRegenerate)
	{
		RegenerateFromStoredParams();
	}
}

void AXWMapRenderer::OnLookLevelChanged()
{
	HideLevelSkyActors();
}

void AXWMapRenderer::RegenerateFromStoredParams()
{
	FMapGenParams GenParams;
	GenParams.Seed = Seed;
	GenParams.HexWidth = MapWidth;
	GenParams.HexHeight = MapHeight;
	GenParams.TargetLandRatio = TargetLandRatio;

	FMapGenerator Generator;
	FMapGenContext GenContext;
	Generator.Generate(GenParams, GenContext);

	FWorldGenResult Result;
	XWWorldMapBuilder::Build(GenContext, Result);

	BuildFromWorld(Result, &GenContext);
}

float AXWMapRenderer::GetMapWorldWidth(int32 InMapWidth) const
{
	// 尖顶六边形：列间距 = √3 × 外接圆半径
	return InMapWidth * FMath::Sqrt(3.0f) * HexRadius;
}

float AXWMapRenderer::GetGeometryZLift() const
{
	// 裙底 = 最低水面再往下 120。取其相反数，整张图抬到原点之上。
	return -(FMath::Min(WaterDepth, 0.0f) - 120.0f);
}

float AXWMapRenderer::GetTileTopHeight(const FTile& Tile) const
{
	if (Tile.IsWater())
	{
		return WaterDepth;
	}

	switch (Tile.Elevation)
	{
	case EElevationType::Mountains: return MountainHeight;
	case EElevationType::Hills:     return HillHeight;
	default:                        return FlatHeight;
	}
}

FVector AXWMapRenderer::GetTileWorldLocation(int32 TileIndex, int32 InMapWidth, int32 InMapHeight) const
{
	if (InMapWidth <= 0)
	{
		return FVector::ZeroVector;
	}

	const int32 Col = TileIndex % InMapWidth;
	const int32 Row = TileIndex / InMapWidth;

	// 尖顶六边形 odd-r：列间距 √3·R，行间距 1.5·R，奇数行右移半列
	const float ColumnSpacing = FMath::Sqrt(3.0f) * HexRadius;
	const float RowSpacing = 1.5f * HexRadius;

	const float X = (Col + ((Row & 1) ? 0.5f : 0.0f)) * ColumnSpacing;
	const float Y = Row * RowSpacing;

	return FVector(X, Y, 0.0f);
}

FVector AXWMapRenderer::GetTileIconAnchor(int32 TileIndex) const
{
	FVector Local = GetTileWorldLocation(TileIndex, LastMapWidth, LastMapHeight);
	Local.Z = TileTopZCache.IsValidIndex(TileIndex) ? TileTopZCache[TileIndex] : 0.0f;

	// ⚠️⚠️ `GetTileWorldLocation` 名字里带 World，返回的其实是 Actor 局部坐标。
	//    要投到屏幕就必须在这里补上 Actor 变换。
	return GetActorTransform().TransformPosition(Local);
}

float AXWMapRenderer::GetGroundWorldZ(const FVector& WorldPoint) const
{
	const FTransform Xf = GetActorTransform();
	const FVector Local = Xf.InverseTransformPosition(WorldPoint);
	const int32 TileIndex = LocalPointToTile(Local.X, Local.Y);
	const float Z = TileTopZCache.IsValidIndex(TileIndex) ? TileTopZCache[TileIndex] : WaterDepth + GetGeometryZLift();
	return Xf.TransformPosition(FVector(Local.X, Local.Y, Z)).Z;
}

int32 AXWMapRenderer::LocalPointToTile(float X, float Y) const
{
	if (LastMapWidth <= 0 || LastMapHeight <= 0 || HexRadius <= 0.0f) { return INDEX_NONE; }
	// 尖顶六边形：像素 → 轴向坐标（分数）→ 立方坐标取整 → odd-r 偏移（与 `GetTileWorldLocation` 互逆）
	const float Qf = (FMath::Sqrt(3.0f) / 3.0f * X - Y / 3.0f) / HexRadius;
	const float Rf = (2.0f / 3.0f * Y) / HexRadius;
	const float Sf = -Qf - Rf;
	int32 Q = FMath::RoundToInt(Qf), R = FMath::RoundToInt(Rf);
	const int32 S = FMath::RoundToInt(Sf);
	const float DQ = FMath::Abs(Q - Qf), DR = FMath::Abs(R - Rf), DS = FMath::Abs(S - Sf);
	if (DQ > DR && DQ > DS) { Q = -R - S; }
	else if (DR > DS) { R = -Q - S; }
	const int32 Row = R;
	int32 Col = Q + (R - (R & 1)) / 2;
	if (Row < 0 || Row >= LastMapHeight) { return INDEX_NONE; }
	if (bDrawWrapCopies) { Col = ((Col % LastMapWidth) + LastMapWidth) % LastMapWidth; }
	if (Col < 0 || Col >= LastMapWidth) { return INDEX_NONE; }
	return Row * LastMapWidth + Col;
}

int32 AXWMapRenderer::PickTile(const FVector& WorldOrigin, const FVector& WorldDirection) const
{
	if (LastMapWidth <= 0 || TileTopZCache.Num() != LastMapWidth * LastMapHeight) { return INDEX_NONE; }
	const FTransform& Xf = GetActorTransform();
	const FVector O = Xf.InverseTransformPosition(WorldOrigin);
	const FVector D = Xf.InverseTransformVector(WorldDirection).GetSafeNormal();
	if (D.Z >= -KINDA_SMALL_NUMBER) { return INDEX_NONE; }   // 朝上或水平：打不到地面

	float MinZ = TNumericLimits<float>::Max(), MaxZ = TNumericLimits<float>::Lowest();
	for (float Z : TileTopZCache) { MinZ = FMath::Min(MinZ, Z); MaxZ = FMath::Max(MaxZ, Z); }
	// 容差：射线正好降到最低那层（水面、平地）时，浮点误差会让它「差一点没碰到」，整片拾取不到（2026-10-09 实测）
	constexpr float Tolerance = 1.0f;
	const float TStart = FMath::Max(0.0f, (MaxZ - O.Z) / D.Z);                 // 射线降到最高顶面那一刻
	const float TEnd = (MinZ - Tolerance * 2.0f - O.Z) / D.Z;                 // 降到最低顶面再往下一点
	if (TEnd < TStart) { return INDEX_NONE; }

	// 某一刻射线在哪一格、是不是已经低于那一格的顶面
	auto Under = [this, &O, &D, Tolerance](float T, int32& OutTile)
	{
		const FVector P = O + D * T;
		OutTile = LocalPointToTile(P.X, P.Y);
		return OutTile != INDEX_NONE && P.Z <= TileTopZCache[OutTile] + Tolerance;
	};
	// 步长：水平方向每步走四分之一个格半径，免得跨过窄格
	const float Horizontal = FVector2D(D.X, D.Y).Size();
	const float Step = Horizontal > KINDA_SMALL_NUMBER ? (HexRadius * 0.25f) / Horizontal : (TEnd - TStart + 1.0f);
	float Prev = TStart;
	for (float T = TStart; ; T = FMath::Min(T + Step, TEnd))
	{
		int32 Tile = INDEX_NONE;
		if (Under(T, Tile))
		{
			// 在上一步和这一步之间二分，找到第一次低于顶面的那一点
			float Lo = Prev, Hi = T;
			for (int32 I = 0; I < 12; ++I)
			{
				const float Mid = (Lo + Hi) * 0.5f;
				int32 MidTile = INDEX_NONE;
				if (Under(Mid, MidTile)) { Hi = Mid; } else { Lo = Mid; }
			}
			int32 Hit = INDEX_NONE;
			return Under(Hi, Hit) ? Hit : Tile;
		}
		if (T >= TEnd) { break; }
		Prev = T;
	}
	return INDEX_NONE;
}

FColor AXWMapRenderer::GetCivBorderColor(int32 CivIndex)
{
	return GetCityColorRGB(CivIndex);
}

EHexDirection AXWMapRenderer::GetEdgeDirection(int32 Corner)
{
	// 与 `RebuildBorderHighlights` 同一套角序
	static const EHexDirection EdgeDirections[6] =
	{
		EHexDirection::NorthEast, EHexDirection::East, EHexDirection::SouthEast,
		EHexDirection::SouthWest, EHexDirection::West, EHexDirection::NorthWest
	};
	return EdgeDirections[((Corner % 6) + 6) % 6];
}

bool AXWMapRenderer::GetTileTopCorners(int32 TileIndex, float Lift, FVector OutCorners[6], FVector& OutCentre) const
{
	if (!TileTopZCache.IsValidIndex(TileIndex) || LastMapWidth <= 0) { return false; }
	const float HalfWidth = FMath::Sqrt(3.0f) * HexRadius * 0.5f;
	const FVector2f CornerOffsets[6] =   // 同 `RebuildBorderHighlights`
	{
		FVector2f(0.0f,       -HexRadius),
		FVector2f(HalfWidth,  -HexRadius * 0.5f),
		FVector2f(HalfWidth,   HexRadius * 0.5f),
		FVector2f(0.0f,        HexRadius),
		FVector2f(-HalfWidth,  HexRadius * 0.5f),
		FVector2f(-HalfWidth, -HexRadius * 0.5f),
	};
	FVector Local = GetTileWorldLocation(TileIndex, LastMapWidth, LastMapHeight);
	Local.Z = TileTopZCache[TileIndex] + Lift;
	const FTransform& Xf = GetActorTransform();
	OutCentre = Xf.TransformPosition(Local);
	for (int32 I = 0; I < 6; ++I)
	{
		OutCorners[I] = Xf.TransformPosition(Local + FVector(CornerOffsets[I].X, CornerOffsets[I].Y, 0.0f));
	}
	return true;
}

float AXWMapRenderer::GetTileStandLocalZ(int32 TileIndex, bool bWaterTile) const
{
	const float ZLift = GetGeometryZLift();

	// ⭐⭐ 水域站**海床**，不是水面（用户 2026-09-19：「亚当是放在海面下面」）。
	//    ⚠️ 缓存里的水域格存的是**水面**，所以这一支不能读缓存。
	if (bWaterTile)
	{
		return WaterDepth - KayKitSeaBedDepth + ZLift;
	}

	// ⭐⭐ 顶面高度只有**建图那一刻**知道 —— 两条渲染路径算法完全不同
	//    （KayKit = Tier × 层高，程序化 = 三档常量 / 连续插值），
	//    ⚠️ 所以一律读缓存，⭐ 缓存里存的已经是含 ZLift 的局部 Z。
	if (TileTopZCache.IsValidIndex(TileIndex))
	{
		return TileTopZCache[TileIndex];
	}

	// ⚠️ 没建过图（缓存空）时的退路 —— ⭐ 宁可浮在平地高度，也别掉进地心。
	return FlatHeight + ZLift;
}

FVector AXWMapRenderer::GetTileStandAnchor(int32 TileIndex, bool bWaterTile) const
{
	FVector Local = GetTileWorldLocation(TileIndex, LastMapWidth, LastMapHeight);
	Local.Z = GetTileStandLocalZ(TileIndex, bWaterTile);
	return GetActorTransform().TransformPosition(Local);
}

void AXWMapRenderer::ApplyVertexColorMaterial()
{
	if (PreviewMaterial)
	{
		MeshComponent->SetMaterial(0, PreviewMaterial);
		return;
	}
	// ⚠️ 临时措施：用引擎自带的顶点色调试材质。
	//    正式材质要等美术阶段（那时会做地形混合、河流、边界线等）。
	//    找不到就退回默认材质 —— 地形会是灰的，但几何仍然可见，
	//    不至于什么都看不到。
	static const TCHAR* CandidatePaths[] =
	{
		TEXT("/Engine/EngineDebugMaterials/VertexColorViewMode_ColorOnly.VertexColorViewMode_ColorOnly"),
		TEXT("/Engine/EngineDebugMaterials/VertexColorViewMode_RGB.VertexColorViewMode_RGB"),
	};

	for (const TCHAR* Path : CandidatePaths)
	{
		if (UMaterialInterface* Material = LoadObject<UMaterialInterface>(nullptr, Path))
		{
			MeshComponent->SetMaterial(0, Material);
			return;
		}
	}

	UE_LOG(LogXW, Warning,
		TEXT("[XW.Render] Vertex color material not found; terrain colors will not show (geometry still visible)"));
}

#if WITH_EDITOR
void AXWMapRenderer::PostEditChangeProperty(FPropertyChangedEvent& PropertyChangedEvent)
{
	// 曝光改了就刷新（不重建地图）
	if (const FProperty* Prop = PropertyChangedEvent.MemberProperty)
	{
		if (Prop->GetName() == TEXT("ExposureBias"))
		{
			ApplyLook();
		}
	}

	Super::PostEditChangeProperty(PropertyChangedEvent);
}
#endif

void AXWMapRenderer::RestoreLevelSkyActors()
{
	// ⚠️ 只还原**我们自己隐的那些**（记在 HiddenSkyActors 里），
	//    不是"把场景里所有同类 Actor 都显示出来" —— 否则用户自己手动隐掉的
	//    东西会被我们擅自打开。
	for (const TWeakObjectPtr<AActor>& Weak : HiddenSkyActors)
	{
		if (AActor* Actor = Weak.Get())
		{
			Actor->SetActorHiddenInGame(false);
#if WITH_EDITOR
			Actor->SetIsTemporarilyHiddenInEditor(false);
#endif
			for (UActorComponent* Comp : Actor->GetComponents())
			{
				if (USceneComponent* Scene = Cast<USceneComponent>(Comp))
				{
					Scene->SetVisibility(true, /*bPropagateToChildren*/ true);
				}
			}
		}
	}

	if (HiddenSkyActors.Num() > 0)
	{
		UE_LOG(LogXW, Log,
			TEXT("[XW.Render] Restored %d previously hidden level actors"),
			HiddenSkyActors.Num());
	}
	HiddenSkyActors.Reset();
}


void AXWMapRenderer::HideLevelSkyActors()
{
	// ⭐⭐ 每次都先把上一轮隐的放回来，再按当前设置重新隐一遍。
	//    否则关掉开关时那些 Actor 永远回不来 —— 注释里写着"关掉即可恢复"，
	//    但在加这段之前**根本没有还原路径**。
	RestoreLevelSkyActors();

	if (!bXWHideLevelSky)
	{
		return;
	}

	UWorld* World = GetWorld();
	if (!World)
	{
		return;
	}

	// ⭐⭐ 只隐这三类：它们是**关卡模板自带的默认天空件**，会盖在
	//    `XWLook_*` 里 demo 的天空盒上 —— 画面上是一条斜分界线，
	//    一半星空一半灰白（用户 2026-09-15 图一）。
	// ⚠️ `VolumetricCloud` 必须一起隐：体积云依赖 `SkyAtmosphere` 才正常，
	//    大气隐了却留着云会闪烁（用户「该关掉的关掉」）。
	// ⭐ 关卡里的 `DirectionalLight` / `SkyLight` / `ExponentialHeightFog` /
	//    `PostProcessVolume` **一个都不碰** —— 那几个正是要用的 demo 原件。
	static const TCHAR* SkyClassNames[] =
	{
		TEXT("SkyAtmosphere"),
		TEXT("VolumetricCloud"),
	};

	int32 Hidden = 0;
	for (TActorIterator<AActor> It(World); It; ++It)
	{
		AActor* Actor = *It;
		if (!Actor || Actor == this)
		{
			continue;
		}

		const FString ClassName = Actor->GetClass()->GetName();
		bool bIsSky = false;
		for (const TCHAR* Name : SkyClassNames)
		{
			if (ClassName.Contains(Name))
			{
				bIsSky = true;
				break;
			}
		}
		// 天空球是普通 StaticMeshActor，只能按名字认。
		if (!bIsSky && Actor->GetName().Contains(TEXT("SkySphere")))
		{
			bIsSky = true;
		}

		if (!bIsSky || Actor->IsHidden())
		{
			continue;
		}

		Actor->SetActorHiddenInGame(true);
#if WITH_EDITOR
		Actor->SetIsTemporarilyHiddenInEditor(true);
#endif
		// ⚠️ 组件级也要关一道：Actor 的 hidden 标志与组件的 visible
		//    在编辑器和游戏里语义不完全一致（实测 hiddenEd=True 时
		//    componentVisible 仍是 True）。
		for (UActorComponent* Comp : Actor->GetComponents())
		{
			if (USceneComponent* Scene = Cast<USceneComponent>(Comp))
			{
				Scene->SetVisibility(false, /*bPropagateToChildren*/ true);
			}
		}
		// 记下来，关掉开关时才知道该还原谁。
		HiddenSkyActors.Add(Actor);
		++Hidden;
	}

	if (Hidden > 0)
	{
		UE_LOG(LogXW, Log,
			TEXT("[XW.Render] Hid %d default sky actors of the level (not deleted)"), Hidden);
	}
}
