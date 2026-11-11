// Copyright Epic Games, Inc. All Rights Reserved.

#include "Render/XWMapRenderer.h"
#include "Algo/Reverse.h"
#include "World/ResourceTypes.h"
#include "World/BuildingTiles.h"
#include "World/Adam.h"
#include "World/OuterGods.h"
#include "World/Disasters.h"
#include "World/LandmarkTypes.h"

#include "Hex/HexGrid.h"
#include "MapGen/MapGenerator.h"
#include "Materials/MaterialInterface.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "ProceduralMeshComponent.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "Components/HierarchicalInstancedStaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Components/StaticMeshComponent.h"
#include "Entity/CityRegistry.h"
#include "Entity/DistrictRegistry.h"
#include "Render/XWMapModels.h"
#include "Render/XWMapDecor.h"
#include "Render/XWWonderLook.h"
#include "Render/XWModelFX.h"
#include "Components/PointLightComponent.h"
#include "World/ProductionItem.h"
#include "World/ImprovementTypes.h"
#include "Entity/EntityRegistry.h"
#include "Entity/GodRegistry.h"
#include "World/XWWorld.h"
#include "Core/XWData.h"
#include "Vision/CivilizationKnowledge.h"
#include "Render/XWMapFog.h"
#include "Render/XWReasonTree.h"
#include "Render/XWLambLook.h"
#include "EngineUtils.h"
// 天空与灯光全部由关卡负责；这里只需要读关卡那盏日光的朝向，
// 转给 Stylized Water 的全局材质参数集合。
#include "Engine/DirectionalLight.h"
#include "Kismet/KismetMaterialLibrary.h"
#include "Materials/MaterialParameterCollection.h"
// 像素地块（L-1）
#include "Engine/Texture2D.h"
#include "Misc/CommandLine.h"
// 「画面」后处理（曝光，低模地图美术 M-3a）
#include "Components/PostProcessComponent.h"
#include "HAL/IConsoleManager.h"
#include "UObject/UObjectIterator.h"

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
	/** 神迹色块的颜色，按类别（ER-4 占位外观，2026-09-25） */
	FColor GetLandmarkClassColor(ELandmarkClass Class)
	{
		switch (Class)
		{
		case ELandmarkClass::Bounty:     return FColor(232, 190,  40);   // 丰饶 · 金黄
		case ELandmarkClass::Afterglow:  return FColor(240, 120,  40);   // 余辉 · 橙
		case ELandmarkClass::Revelation: return FColor(150,  80, 210);   // 启示 · 紫
		case ELandmarkClass::Sanctuary:  return FColor( 70, 205, 205);   // 庇护 · 青
		case ELandmarkClass::Calamity:   return FColor(205,  40,  40);   // 灾厄 · 红
		default:                         return FColor(255,   0, 255);
		}
	}

	/** 地块的显示颜色。与调试面板的生物群系配色保持一致，方便对照。 */
	FColor GetTileColor(const FTile& Tile)
	{
		FColor Color;

		switch (Tile.Terrain)
		{
		case ETerrainType::Ocean:     Color = FColor(18,  38,  92);  break;
		case ETerrainType::Coast:     Color = FColor(58, 118, 178);  break;
		case ETerrainType::Lake:      Color = FColor(80, 160, 200);  break;
		case ETerrainType::Grassland: Color = FColor(96, 156,  62);  break;
		case ETerrainType::Plains:    Color = FColor(166, 168,  84); break;
		case ETerrainType::Desert:    Color = FColor(216, 198, 130); break;
		case ETerrainType::Tundra:    Color = FColor(150, 148, 124); break;
		case ETerrainType::Snow:      Color = FColor(232, 234, 238); break;
		default:                      Color = FColor(255,   0, 255); break;
		}

		switch (Tile.Feature)
		{
		case EFeatureType::Forest:      Color = FColor(46,  92,  44); break;
		case EFeatureType::Rainforest:  Color = FColor(24,  70,  34); break;
		case EFeatureType::Marsh:       Color = FColor(84, 100,  56); break;
		case EFeatureType::Oasis:       Color = FColor(70, 200, 160); break;
		case EFeatureType::Ice:         Color = FColor(214, 228, 240); break;
		case EFeatureType::Reef:        Color = FColor(70, 158, 160); break;
		case EFeatureType::Floodplains: Color = FColor(126, 170,  76); break;
		default: break;
		}

		if (Tile.Elevation == EElevationType::Mountains)
		{
			Color = FColor(178, 174, 170);
		}
		else if (Tile.Elevation == EElevationType::Hills)
		{
			Color = FColor(
				static_cast<uint8>(Color.R * 0.78f),
				static_cast<uint8>(Color.G * 0.78f),
				static_cast<uint8>(Color.B * 0.78f));
		}

		Color.A = 255;
		return Color;
	}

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
	UE_LOG(LogTemp, Log, TEXT("[XW.Render] Look: exposure %.2f"), LookPostComponent->Settings.AutoExposureBias);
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
	UpdateWaterSunDirection();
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

	UE_LOG(LogTemp, Warning,
		TEXT("[XWMapRenderer] Vertex color material not found; terrain colors will not show (geometry still visible)"));
}

void AXWMapRenderer::BuildFromWorld(const FWorldGenResult& Result, const FMapGenContext* GenContext)
{
	MeshComponent->ClearAllMeshSections();
	ClearKayKitLayers();
	PixelTerrainComponent->ClearAllMeshSections();
	PixelRiverComponent->ClearAllMeshSections();
	RiverFallComponent->ClearAllMeshSections();
	ToonSeaComponent->ClearAllMeshSections();

	if (!Result.IsValid())
	{
		return;
	}

	// ⭐ 两条渲染路径互斥：走 KayKit 素材就不再铺程序化网格。
	if (bUseKayKitMeshes)
	{
		LastMapWidth = Result.Map.GetGrid().GetWidth();
		LastMapHeight = Result.Map.GetMainHeight();
		bFogSnapNext = true;
		// ⭐ 材质栏为空（刚拖进关卡）就先把水体预设套上，同天空盒那边的处理。
		if (!KayKitWaterMaterial && XWWaterPreset != EXWWaterPreset::Custom)
		{
			ApplyWaterPreset(XWWaterPreset);
		}
		if (bToonWater) { PrepareToonWater(Result); }
		BuildKayKitTiles(Result, GenContext);
		FlushKayKitCustomData();
		HideLevelSkyActors();
		UpdateWaterSunDirection();
		RebuildLandmarkOverlay(Result);
		if (ReasonTreeComponent && TileTopZCache.Num() == LastMapWidth * LastMapHeight)
		{
			// 树立在树根中心格上（2.0 落地 B2-4，地图生成记的那一格）；没有树根的旧图照旧放在地图几何中心
			float CX = GetMapWorldWidth(LastMapWidth) * 0.5f;
			float CY = LastMapHeight * 1.5f * HexRadius * 0.5f;
			if (Result.TreeCenterTile != INDEX_NONE) { const FVector C = GetTileWorldLocation(Result.TreeCenterTile, LastMapWidth, LastMapHeight); CX = C.X; CY = C.Y; }
			auto GroundAt = [this](float X, float Y)
			{
				const int32 T = LocalPointToTile(X, Y);
				return T != INDEX_NONE ? TileTopZCache[T] : WaterDepth + GetGeometryZLift();
			};
			ReasonTreeComponent->Build(FVector(CX, CY, GroundAt(CX, CY)), GroundAt);
		}
		return;
	}

	const FHexGrid Grid = Result.Map.GetMainGrid();   // 只画大地图（隐藏带子不画，2.0 落地 B8c / B2-7）
	const int32 GridWidth = Grid.GetWidth();
	const int32 GridHeight = Grid.GetHeight();
	const int32 TileCount = Grid.GetTileCount();
	const bool bSmooth = bSmoothTerrainPreview && GenContext
		&& GenContext->HexHeight.Num() == TileCount;
	TArray<float> SmoothHeights;
	if (bSmooth)
	{
		SmoothHeights.SetNumUninitialized(TileCount);
		const float Sea = GenContext->HexSeaLevel;
		for (int32 Index = 0; Index < TileCount; ++Index)
		{
			const FTile& SourceTile = Result.Map.GetTile(Index);
			const float AboveSea = FMath::Clamp(
				(GenContext->HexHeight[Index] - Sea) / FMath::Max(1.0f - Sea, 0.001f), 0.0f, 1.0f);
			SmoothHeights[Index] = SourceTile.IsWater() ? WaterDepth
				: FMath::Lerp(FlatHeight, MountainHeight, FMath::Sqrt(AboveSea));
		}
	}

	// 记下来，相机要靠它算环绕与限位
	LastMapWidth = GridWidth;
	LastMapHeight = GridHeight;
	bFogSnapNext = true;

	// ⭐ 顶面高度缓存清零重建 —— 屏幕叠加层（产出图标）靠它把格子投到屏幕上
	TileTopZCache.Reset();
	TileTopZCache.SetNumZeroed(TileCount);

	// 尖顶六边形的 6 个角（相对格心），自上顺时针：
	//   0上 1右上 2右下 3下 4左下 5左上
	// ⚠️ 与顶点拓扑、调试图光栅化用的是同一套角序，改一处要三处一起改。
	const float HalfWidth = FMath::Sqrt(3.0f) * HexRadius * 0.5f;
	const FVector2f CornerOffsets[6] =
	{
		FVector2f(0.0f,       -HexRadius),
		FVector2f(HalfWidth,  -HexRadius * 0.5f),
		FVector2f(HalfWidth,   HexRadius * 0.5f),
		FVector2f(0.0f,        HexRadius),
		FVector2f(-HalfWidth,  HexRadius * 0.5f),
		FVector2f(-HalfWidth, -HexRadius * 0.5f),
	};

	// 侧裙的下沿。取最低的水面再往下一点，
	// 保证所有格子都有裙边、不会从侧面看穿。

	// ⭐⭐ 把整张图抬起来，让**裙底正好落在 Actor 原点**（局部 Z = 0）。
	//
	// ⚠️⚠️ 2026-09-10 用户实机截图：大陆之间空空如也，看不到任何海。
	//    根因是水面顶在局部 Z = WaterDepth（负值）、裙底到 −150，
	//    而关卡自带的地板就在 Z = 0 —— ⭐ **水域整个沉在地板下面**，
	//    只有陆地（顶面 +20）露在上面。模型一个都没缺，是被盖住了。
	//
	// ⭐ 抬起来之后所有几何都在 Actor 原点之上，
	//    把 Actor 放在任何地板上都不会再沉下去。相对高低完全不变。
	const float ZLift = GetGeometryZLift();
	const float SkirtBottom = 0.0f;

	const int32 CopyCount = bDrawWrapCopies ? 3 : 1;
	const float MapWorldWidth = GetMapWorldWidth(GridWidth);

	// 每格：顶面 7 顶点（中心+6角）+ 底环 6 顶点 = 13
	//       顶面 6 三角 + 侧裙 12 三角 = 18
	const int32 VertsPerTile = 13;
	const int32 TrisPerTile = 18;

	TArray<FVector> Vertices;
	TArray<int32> Triangles;
	TArray<FVector> Normals;
	TArray<FVector2D> UVs;
	TArray<FColor> VertexColors;
	TArray<FProcMeshTangent> Tangents;

	Vertices.Reserve(TileCount * VertsPerTile * CopyCount);
	Triangles.Reserve(TileCount * TrisPerTile * 3 * CopyCount);
	Normals.Reserve(TileCount * VertsPerTile * CopyCount);
	UVs.Reserve(TileCount * VertsPerTile * CopyCount);
	VertexColors.Reserve(TileCount * VertsPerTile * CopyCount);

	for (int32 Copy = 0; Copy < CopyCount; ++Copy)
	{
		// 三份：左(-1)、中(0)、右(+1)。
		// 地图横向环绕成筒状，多画两份让平移越过接缝时看起来连续。
		const float CopyOffsetX = (CopyCount == 3) ? (Copy - 1) * MapWorldWidth : 0.0f;

		for (int32 TileIndex = 0; TileIndex < TileCount; ++TileIndex)
		{
			const FTile& Tile = Result.Map.GetTile(TileIndex);
			const FVector Center = GetTileWorldLocation(TileIndex, GridWidth, GridHeight)
				+ FVector(CopyOffsetX, 0.0f, 0.0f);
			const float TopZ = (bSmooth ? SmoothHeights[TileIndex] : GetTileTopHeight(Tile)) + ZLift;
			// ⚠️ 三份环绕拷贝的 Z 完全一样，只在第一遍记就够
			if (Copy == 0)
			{
				TileTopZCache[TileIndex] = TopZ;
			}
			const FColor Color = GetTileColor(Tile);

			const int32 BaseVertex = Vertices.Num();

			// --- 顶面：中心 + 6 个角 ---
			Vertices.Add(FVector(Center.X, Center.Y, TopZ));
			Normals.Add(FVector::UpVector);
			UVs.Add(FVector2D(0.5, 0.5));
			VertexColors.Add(Color);

			for (int32 Corner = 0; Corner < 6; ++Corner)
			{
				float CornerZ = TopZ;
				if (bSmooth)
				{
					// 三格共用的角点按同一组格心求平均，避免格与格之间的高度断层。
					const float X = Center.X + CornerOffsets[Corner].X;
					const float Y = Center.Y + CornerOffsets[Corner].Y;
					float Sum = 0.0f;
					int32 Count = 0;
					const int32 Row = TileIndex / GridWidth;
					const int32 Col = TileIndex % GridWidth;
					for (int32 NearRow = FMath::Max(0, Row - 1); NearRow <= FMath::Min(GridHeight - 1, Row + 1); ++NearRow)
					{
						for (int32 NearCol = FMath::Max(0, Col - 1); NearCol <= FMath::Min(GridWidth - 1, Col + 1); ++NearCol)
						{
							const int32 NearIndex = NearRow * GridWidth + NearCol;
							const FVector NearCenter = GetTileWorldLocation(NearIndex, GridWidth, GridHeight)
								+ FVector(CopyOffsetX, 0.0f, 0.0f);
							if (FVector2D::Distance(FVector2D(X, Y), FVector2D(NearCenter.X, NearCenter.Y)) <= HexRadius * 1.01f)
							{
								Sum += SmoothHeights[NearIndex];
								++Count;
							}
						}
					}
					CornerZ = (Count > 0 ? Sum / Count : SmoothHeights[TileIndex]) + ZLift;
				}
				Vertices.Add(FVector(
					Center.X + CornerOffsets[Corner].X,
					Center.Y + CornerOffsets[Corner].Y,
					CornerZ));
				Normals.Add(FVector::UpVector);
				UVs.Add(FVector2D(
					0.5 + CornerOffsets[Corner].X / (HexRadius * 2.0f),
					0.5 + CornerOffsets[Corner].Y / (HexRadius * 2.0f)));
				VertexColors.Add(Color);
			}

			// --- 底环：顶面的角投到裙底 ---
			for (int32 Corner = 0; Corner < 6; ++Corner)
			{
				Vertices.Add(FVector(
					Center.X + CornerOffsets[Corner].X,
					Center.Y + CornerOffsets[Corner].Y,
					SkirtBottom));
				Normals.Add(FVector(
					CornerOffsets[Corner].X, CornerOffsets[Corner].Y, 0.0f).GetSafeNormal());
				UVs.Add(FVector2D(Corner / 6.0, 1.0));

				// 侧面压暗，让格子之间有立体感，不至于是一片平涂
				VertexColors.Add(FColor(
					static_cast<uint8>(Color.R * 0.55f),
					static_cast<uint8>(Color.G * 0.55f),
					static_cast<uint8>(Color.B * 0.55f), 255));
			}

			// --- 顶面三角（中心扇形，绕序朝上） ---
			for (int32 Corner = 0; Corner < 6; ++Corner)
			{
				const int32 Next = (Corner + 1) % 6;
				Triangles.Add(BaseVertex);
				Triangles.Add(BaseVertex + 1 + Next);
				Triangles.Add(BaseVertex + 1 + Corner);
			}

			// --- 侧裙（每条边两个三角） ---
			const int32 BottomBase = BaseVertex + 7;
			for (int32 Corner = 0; Corner < 6; ++Corner)
			{
				const int32 Next = (Corner + 1) % 6;
				if (bSmooth)
				{
					static const EHexDirection EdgeDirections[6] = {
						EHexDirection::NorthEast, EHexDirection::East, EHexDirection::SouthEast,
						EHexDirection::SouthWest, EHexDirection::West, EHexDirection::NorthWest };
					const int32 Neighbor = Grid.GetNeighbor(TileIndex, EdgeDirections[Corner]);
					if (Neighbor != INDEX_NONE)
					{
						const FVector NeighborCenter = GetTileWorldLocation(Neighbor, GridWidth, GridHeight)
							+ FVector(CopyOffsetX, 0.0f, 0.0f);
						if (FVector2D::Distance(FVector2D(Center.X, Center.Y),
							FVector2D(NeighborCenter.X, NeighborCenter.Y)) < HexRadius * 2.0f)
						{
							continue; // 内部共边已经接平，不能再垂下一面裙子。
						}
					}
				}

				const int32 TopA = BaseVertex + 1 + Corner;
				const int32 TopB = BaseVertex + 1 + Next;
				const int32 BottomA = BottomBase + Corner;
				const int32 BottomB = BottomBase + Next;

				Triangles.Add(TopA);
				Triangles.Add(TopB);
				Triangles.Add(BottomA);

				Triangles.Add(TopB);
				Triangles.Add(BottomB);
				Triangles.Add(BottomA);
			}
		}
	}

	MeshComponent->CreateMeshSection(
		0, Vertices, Triangles, Normals, UVs, VertexColors, Tangents,
		/*bCreateCollision*/ false);

	ApplyVertexColorMaterial();

	UE_LOG(LogTemp, Log,
		TEXT("[XWMapRenderer] Built %d tiles x %d copies, %d vertices / %d triangles"),
		TileCount, CopyCount, Vertices.Num(), Triangles.Num() / 3);

	RebuildLandmarkOverlay(Result);
}

void AXWMapRenderer::RebuildLandmarkOverlay(const FWorldGenResult& Result)
{
	if (!LandmarkMeshComponent) { return; }
	LandmarkMeshComponent->ClearAllMeshSections();
	if (!bShowLandmarkOverlay || Result.Landmarks.Num() == 0) { return; }

	// 尖顶六边形 6 角（相对格心），与 `BuildFromWorld` / 边界描边同一套角序
	const float Radius = HexRadius * LandmarkOverlayScale;
	const float HalfWidth = FMath::Sqrt(3.0f) * Radius * 0.5f;
	const FVector2f CornerOffsets[6] =
	{
		FVector2f(0.0f,       -Radius),
		FVector2f(HalfWidth,  -Radius * 0.5f),
		FVector2f(HalfWidth,   Radius * 0.5f),
		FVector2f(0.0f,        Radius),
		FVector2f(-HalfWidth,  Radius * 0.5f),
		FVector2f(-HalfWidth, -Radius * 0.5f),
	};

	TArray<FVector> Vertices;
	TArray<int32> Triangles;
	TArray<FColor> VertexColors;
	TArray<FVector> Normals;
	TArray<FVector2D> UVs;
	TArray<FProcMeshTangent> Tangents;

	TArray<const FXWWonderLookRow*> LookRows;
	FString LookWhere;
	for (const FLandmarkInstance& Instance : Result.Landmarks)
	{
		const FLandmarkDef* Def = XWLandmarks::Find(Instance.DefId);
		if (!Def) { continue; }
		// 有外观的画成地标（L-4e），没有的照旧画色块
		XWWonderLook::Find(Instance.DefId, LookRows);
		if (LookRows.Num() > 0)
		{
			AddWonderLook(Result, Instance, LookRows);
			if (Instance.Tiles.Num() > 0)   // 截近景用（XW.Look.Goto <列> <行>）
			{
				LookWhere += FString::Printf(TEXT(" %s=%d,%d"), *Instance.DefId.ToString(), Instance.Tiles[0] % LastMapWidth, Instance.Tiles[0] / LastMapWidth);
			}
			continue;
		}
		const FColor Color = GetLandmarkClassColor(Def->Class);

		for (int32 TileIndex : Instance.Tiles)
		{
			const FVector Centre = GetTileWorldLocation(TileIndex, LastMapWidth, LastMapHeight);
			// ⚠️ 传 bWaterTile=false：水域格在缓存里存的是**水面**，色块要浮在水面上，不是海床
			const float TopZ = GetTileStandLocalZ(TileIndex, /*bWaterTile*/ false) + LandmarkOverlayLift;

			const int32 Base = Vertices.Num();
			Vertices.Add(FVector(Centre.X, Centre.Y, TopZ));
			for (int32 Corner = 0; Corner < 6; ++Corner)
			{
				Vertices.Add(FVector(Centre.X + CornerOffsets[Corner].X, Centre.Y + CornerOffsets[Corner].Y, TopZ));
			}
			for (int32 I = 0; I < 7; ++I)
			{
				VertexColors.Add(Color);
				Normals.Add(FVector::UpVector);
				Tangents.Add(FProcMeshTangent(1.0f, 0.0f, 0.0f));
				UVs.Add(FVector2D(0.0, 0.0));
			}
			for (int32 Corner = 0; Corner < 6; ++Corner)
			{
				// 与地形顶面同一绕序（中心 → 下一角 → 本角，朝上可见）
				Triangles.Add(Base);
				Triangles.Add(Base + 1 + (Corner + 1) % 6);
				Triangles.Add(Base + 1 + Corner);
			}
		}
	}

	UE_LOG(LogTemp, Log, TEXT("[XW.Render] Wonder looks:%s"), *LookWhere);
	if (Vertices.Num() == 0) { return; }
	LandmarkMeshComponent->CreateMeshSection(0, Vertices, Triangles, Normals, UVs,
		VertexColors, Tangents, false);

	// 与边界描边同一块顶点色调试材质 —— 占位阶段够用
	static const TCHAR* CandidatePaths[] =
	{
		TEXT("/Engine/EngineDebugMaterials/VertexColorViewMode_ColorOnly.VertexColorViewMode_ColorOnly"),
		TEXT("/Engine/EngineDebugMaterials/VertexColorViewMode_RGB.VertexColorViewMode_RGB"),
	};
	for (const TCHAR* Path : CandidatePaths)
	{
		if (UMaterialInterface* Material = LoadObject<UMaterialInterface>(nullptr, Path))
		{
			LandmarkMeshComponent->SetMaterial(0, Material);
			break;
		}
	}
}

// ---------------------------------------------------------------------------
// ⭐⭐ 白膜层：按当前世界状态刷新（M8.9-4）
// ---------------------------------------------------------------------------

void AXWMapRenderer::RefreshMarkers(const FXWWorld& InWorld)
{
	// ⚠️ 地图还没建起来就别画 —— ⭐ 坐标算不出来
	if (LastMapWidth <= 0 || !InWorld.IsValid()) { return; }
	if (ReasonTreeComponent) { ReasonTreeComponent->RefreshState(InWorld); }   // 屏障、犹格清醒度、外神的星（L9d）

	auto Reset = [](UInstancedStaticMeshComponent* Layer)
	{
		if (Layer) { Layer->ClearInstances(); }
	};

	// ⚠️ 城市不再是一个单独的白膜层，按「首都与否 × 文明色」拆进了
	//    `KayKitLayers` 里的 `City_*` 层——这里先清空上一轮的实例，
	//    新一轮在下面「城市」那段边放边建。
	for (auto& Pair : KayKitLayers)
	{
		if (Pair.Value && (Pair.Key.ToString().StartsWith(TEXT("City_")) || Pair.Key.ToString().StartsWith(TEXT("District_"))
			|| Pair.Key.ToString().StartsWith(TEXT("Improvement_")) || Pair.Key.ToString().StartsWith(TEXT("Construction_"))
			|| Pair.Key.ToString().StartsWith(TEXT("Landmark_"))))
		{
			Pair.Value->ClearInstances();
		}
	}
	ClearModelFX(1);   // 标记组的效果（District_FX_* 层上面一起清了实例）、灯、点格登记（R-8）

	Reset(PersonMarkers);
	Reset(DistrictMarkers);
	Reset(GodMarkers);

	// ⭐ 摆一个白膜到某一格的**地面上**。
	//
	// ⚠️⚠️ 地面高度一律走 `GetTileStandLocalZ()`（读建图时缓存的顶面），
	//    ⭐ **不要**再用 `FlatHeight / HillHeight / MountainHeight` ——
	//    ⚠️ 那三个是**程序化路径**的高度，而 demo 跑的是 KayKit 路径
	//       （顶面 = Tier × 层高，`MaxTiers 7 × 100` 最高到 700）。
	//    ⚠️⚠️ 2026-09-21 之前这里写的就是那三个常量，于是除了最低一层的格子，
	//       城市、区域、人**全部埋在地块柱子里** —— ⭐ 而这不报错，
	//       表现为用户看到的「投放的角色在地图上还不可见」。
	auto Ground = [this, &InWorld](int32 TileIndex) -> float
	{
		if (TileIndex == INDEX_NONE) { return 0.0f; }
		return GetTileStandLocalZ(TileIndex, InWorld.GetMap().GetTile(TileIndex).IsWater());
	};

	auto Put = [this](UInstancedStaticMeshComponent* Layer, int32 TileIndex,
		float GroundZ, float Scale)
	{
		if (!Layer || TileIndex == INDEX_NONE) { return; }

		FVector Location = GetTileWorldLocation(TileIndex, LastMapWidth, LastMapHeight);

		// ⚠️ 引擎基础形状的原点在包围盒**中心**（Cube / Cone / Cylinder / Sphere
		//    都是 100 uu 见方、原点居中），⭐ 所以要抬半个身量才是「站在地面上」。
		Location.Z = GroundZ + 50.0f * Scale;

		FTransform Transform;
		Transform.SetLocation(Location);
		Transform.SetScale3D(FVector(Scale));
		Layer->AddInstance(Transform);
	};

	// --- ⭐⭐ 文明色（KayKit 的老模型按文明分四份；改良、工地还在用）---
	//
	//   城自己不再单独画：内城是一个区域（底座 + 王座大厅等楼 + 城墙 + 民居），见下面区域那一段（低模地图美术 M-8 B-2 拿掉了 KayKit 城堡 / 市政厅）。
	struct FCityColor { const TCHAR* Folder; const TCHAR* Suffix; };
	static const FCityColor CityColors[4] =
	{
		{ TEXT("Blue"),   TEXT("blue")   },
		{ TEXT("Green"),  TEXT("green")  },
		{ TEXT("Red"),    TEXT("red")    },
		{ TEXT("Yellow"), TEXT("yellow") },
	};
	// ⚠️ 先按 4 色循环顶着——超过 4 个文明会撞色，用户已知情，这次不解决。城和区域共用（BV-6）
	auto ColorOf = [](FCivilizationHandle Civ) -> const FCityColor&
	{
		return CityColors[Civ.IsSet() ? ((Civ.Index % 4) + 4) % 4 : 0];
	};

	// ⚠️ 城市、区域模型的局部加载——不借用 XWKayKit::LoadMesh，
	//    那个是本函数之后才定义的文件内 static 函数，定义顺序够不到这里。
	//    路径相对 /Game/XW/（M-8 起；KayKit 的老模型写 KayKit/…）
	auto LoadCityMesh = [](const FString& RelPath) -> UStaticMesh*
	{
		return LoadObject<UStaticMesh>(nullptr,
			*FString::Printf(TEXT("/Game/XW/%s"), *RelPath));
	};

	// --- ⭐⭐ 区域、改良 —— KayKit 真模型（BV-6 / BV-7，2026-10-07）---
	//
	//   对照表 `Content/XW/Data/MapModels.csv`（`XWMapModels`）：区域按种类挑，区域里有那栋楼就换成那一行
	//   （圣地建了祭坛 → 教堂）；改良按改良 Id 挑，被破坏了一律用「状态 / 被破坏」那一行；
	//   生产队列里还没建成的区域、构筑神迹按进度画「状态 / 在建N」工地（BV-8）。
	//   模型路径里的 {Color} 换成这座城（改良 = 这一格归属的城）所属文明的颜色。
	//   ⚠️ 摆法同城市：底部对齐、贴着格子顶面（水上的贴水面）。每格按格子编号转 60° 的倍数，同类不全朝一个方向，每次刷新一样。
	//   ⚠️ 表里没有、或模型找不到：区域退回白膜，改良不画（各打一次警告），不会整格消失。
	{
		static TSet<FString> Warned;
		auto WarnOnce = [](const FString& What, const TCHAR* Why)
		{
			if (Warned.Contains(What)) { return; }
			Warned.Add(What);
			UE_LOG(LogTemp, Warning, TEXT("[XW.Render] Model %s: %s (MapModels.csv)"), Why, *What);
		};
		UMaterialInterface* DecorMaterial = nullptr;
		bool bDecorMaterialLoaded = false;

		// 一个模型摆到某一格的某一点：底部对齐、站在那一点的地面上（坡格按坡面、水格是水面）；
		// 文明色走实例数据 0 ~ 2（母材质 M_XWPrimVC 把顶点色 A = 0.5 的面乘上它，低模地图美术 M-8）
		const FWorldMap& MapRef = InWorld.GetMap();
		const float ZLiftNow = GetGeometryZLift();
		const float LayerH = FMath::Max(KayKitLayerHeight, 1.0f);
		const float Apothem = HexRadius * 0.8660254f;
		auto DirOf = [](int32 D) { const float Rad = FMath::DegreesToRadians(-60.0f * D); return FVector2D(FMath::Cos(Rad), FMath::Sin(Rad)); };   // 同 XWKayKit::DirVector
		auto SurfaceZ = [&](int32 Tile, const FVector2D& Off) -> float
		{
			const float Mid = GetTileStandLocalZ(Tile, /*bWaterTile*/ false);   // 缓存：平地层顶、坡格斜面中点、水格水面
			const FTileTerrace& Terrace = MapRef.GetTerrace(Tile);
			if (MapRef.GetTile(Tile).IsWater() || !Terrace.HasSlope()) { return Mid; }
			const FVector2D Down = DirOf(Terrace.SlopeDir);
			const float HighLift = FMath::Max(2.0f * ((Mid - ZLiftNow) - (Terrace.Tier * LayerH - LayerH * 0.5f)), 0.0f);
			const float Grade = (LayerH + HighLift) / (2.0f * Apothem);
			return Mid - FVector2D::DotProduct(Off, Down) * Grade - 16.0f * Grade;   // 同地表组（M-7c）：往低边降，再沉一点免得悬空
		};
		auto PlaceMesh = [&](const FString& RelPath, int32 TileIndex, const FVector2D& Off, float Yaw, float Scale,
			FCivilizationHandle Civ, const TCHAR* LayerPrefix, bool bVisible, float LiftZ = 0.0f) -> bool
		{
			const FCityColor& Color = ColorOf(Civ);
			const FString Path = XWMapModels::ResolvePath(RelPath, Color.Folder, Color.Suffix);
			UStaticMesh* Mesh = LoadCityMesh(Path);
			if (!Mesh) { WarnOnce(Path, TEXT("not found")); return false; }

			// 装饰（树林、小船、石料之类）要套装饰材质：地形材质会横移 UV 把它染色（同地图装饰层）
			UMaterialInterface* Material = nullptr;
			if (RelPath.StartsWith(TEXT("KayKit/Decoration/")))
			{
				if (!bDecorMaterialLoaded)
				{
					bDecorMaterialLoaded = true;
					DecorMaterial = LoadObject<UMaterialInterface>(nullptr, TEXT("/Game/XW/KayKit/Materials/MI_KayKit_Decor_Opaque"));
					if (!DecorMaterial) { DecorMaterial = LoadObject<UMaterialInterface>(nullptr, TEXT("/Game/XW/KayKit/Materials/MI_KayKit_Decor")); }
				}
				Material = DecorMaterial;
			}

			UHierarchicalInstancedStaticMeshComponent* Layer =
				GetOrCreateKayKitLayer(FName(*(FString(LayerPrefix) + Mesh->GetName())), Mesh, Material);
			if (!Layer) { return false; }
			Layer->SetVisibility(bVisible);
			if (Layer->NumCustomDataFloats < 3) { Layer->SetNumCustomDataFloats(3); }

			const FVector Centre = GetTileWorldLocation(TileIndex, LastMapWidth, LastMapHeight);
			const FVector Location(Centre.X + Off.X, Centre.Y + Off.Y, SurfaceZ(TileIndex, Off) + LiftZ);   // LiftZ：摆在神的地形底座台面上（C3-9）
			const FTransform Xf(FRotator(0.0f, Yaw, 0.0f), Location, FVector(Scale));
			const int32 Id = Layer->AddInstance(Xf);
			if (Id != INDEX_NONE)
			{
				const FLinearColor Lin = FLinearColor::FromSRGBColor(GetCityColorRGB(Civ.IsSet() ? Civ.Index : 0));
				Layer->SetCustomDataValue(Id, 0, Lin.R, false);
				Layer->SetCustomDataValue(Id, 1, Lin.G, false);
				Layer->SetCustomDataValue(Id, 2, Lin.B, false);
				SpawnModelFX(Mesh, Layer, Id, Xf, { TileIndex }, 1);   // 灯、烟囱的烟、火盆、钟……；点这格时反应（R-8）
			}
			return true;
		};
		// 照表里的一行摆一个模型（改良、状态：格心、按格子编号转 60° 的倍数）；摆不出来返回 false
		auto PlaceRow = [&](const FXWMapModelRow& Row, int32 TileIndex, FCivilizationHandle Civ, const TCHAR* LayerPrefix, bool bVisible) -> bool
		{
			const float Yaw = 60.0f * (float)((((uint32)TileIndex * 2654435761u) >> 16) % 6u);
			return PlaceMesh(Row.Model, TileIndex, FVector2D::ZeroVector, Yaw, Row.Scale, Civ, LayerPrefix, bVisible);
		};

		// 内城主体挑哪一行（画风重做 G-5）：先找「这格地貌」，再「地形」，再退回温带 Grassland；人口到 CityTierPopulation[i] 就是第 i + 1 档
		auto CityBodyFor = [&](int32 Tile, int32 PopTier) -> const FXWMapModelRow*
		{
			const FTile& T = MapRef.GetTile(Tile);
			TArray<FName, TInlineAllocator<3>> Keys;
			if (T.Feature != EFeatureType::None) { Keys.Add(FName(GetFeatureId(T.Feature))); }
			Keys.Add(FName(GetTerrainId(T.Terrain)));
			Keys.Add(FName(TEXT("Grassland")));
			for (FName Key : Keys)
			{
				if (const FXWMapModelRow* Row = XWMapModels::FindCityBody(Key, PopTier)) { return Row; }
			}
			return nullptr;
		};
		const FXWMapModelRow* PathRow = XWMapModels::Find(TEXT("Path"), FName(TEXT("Default")));
		TSet<int32> CoveredTiles;   // 摆了神的地形底座、或自带地形的改良（火山口矿……）的格：不再摆火山（C3-9）

		// 一格一栋（2.0 落地 B5；画风重做 G-5 起一格一座主体）：城心画内城主体（人口档）+ 平台基 + 首都的王座；每格楼按它这条线、这一级挑主体
		auto PlacePaths = [&](int32 Tile, FCivilizationHandle Civ, const TCHAR* Prefix, bool bVisible)
		{
			// 楼格之间的小路（画风重做，用户 2026-11-02 定）：挨着的那格也是楼（城心算），朝它铺半截碎石路，两边的半截在格边中点对上。
			// 模型沿 three.js 的 +Z 铺（导进来是 UE 的 +Y），转到朝邻格的方向：把 +Y 转到 (dx, dy) 的 Yaw = atan2(-dx, dy)
			if (!PathRow) { return; }
			for (int32 D = 0; D < 6; ++D)
			{
				const int32 Nb = MapRef.GetMainGrid().GetNeighbor(Tile, static_cast<EHexDirection>(D));
				if (Nb == INDEX_NONE || (!InWorld.GetDistricts().HasDistrictAt(Nb) && !InWorld.IsCityCenter(Nb))) { continue; }
				const FVector2D Dir = DirOf(D);
				PlaceMesh(PathRow->Model, Tile, FVector2D::ZeroVector, FMath::RadiansToDegrees(FMath::Atan2(-Dir.X, Dir.Y)), PathRow->Scale, Civ, Prefix, bVisible);
			}
		};
		{
			TArray<FCityHandle> AllCities;
			InWorld.GetCities().GetAllCities(AllCities);
			for (FCityHandle CityHandle : AllCities)   // 槽位序：确定
			{
				const FCity* OwnerCity = InWorld.GetCities().Find(CityHandle);
				if (!OwnerCity || OwnerCity->CenterTile == INDEX_NONE) { continue; }
				const int32 Tile = OwnerCity->CenterTile;
				HideDecorOnTile(Tile);   // 内城格不留地貌装饰
				int32 PopTier = 1;
				for (int32 I = 0; I < CityTierPopulation.Num(); ++I)
				{
					if (OwnerCity->GetPopulation() >= CityTierPopulation[I]) { PopTier = I + 1; }
				}
				// 王座是首都本身（不占格）：照人口档挑那一行；那一行 Hides 写了 CityBody / Base 就不画内城主体 / 平台基（C3-9：首都城心整格只画王座之间，用户 2026-11-12 定甲）
				const FXWMapModelRow* PalaceRow = OwnerCity->bIsCapital ? XWMapModels::FindBuilding(XWBuildingTiles::GetPalaceId(), PopTier) : nullptr;
				if (PalaceRow && PalaceRow->Models.Num() == 0) { PalaceRow = nullptr; }
				const bool bHideBody = PalaceRow && PalaceRow->Hides.Contains(FName(TEXT("CityBody")));
				const bool bHideBase = PalaceRow && PalaceRow->Hides.Contains(FName(TEXT("Base")));
				if (const FXWMapModelRow* Body = bHideBody ? nullptr : CityBodyFor(Tile, PopTier))
				{
					PlaceMesh(Body->Model, Tile, FVector2D::ZeroVector, Body->Yaw, Body->Scale, OwnerCity->Civilization, TEXT("City_"), bCityMarkersVisible);
				}
				if (const FXWMapModelRow* BaseRow = bHideBase ? nullptr : XWMapModels::Find(TEXT("Base"), FName(TEXT("CityCenter"))))
				{
					PlaceMesh(BaseRow->Model, Tile, FVector2D::ZeroVector, BaseRow->Yaw, BaseRow->Scale, OwnerCity->Civilization, TEXT("City_"), bCityMarkersVisible);
				}
				if (PalaceRow)
				{
					PlaceMesh(PalaceRow->Model, Tile, FVector2D(PalaceRow->OffsetX, PalaceRow->OffsetY), PalaceRow->Yaw, PalaceRow->Scale, OwnerCity->Civilization, TEXT("City_"), bCityMarkersVisible);
				}
				PlacePaths(Tile, OwnerCity->Civilization, TEXT("City_"), bCityMarkersVisible);
			}
		}
		TArray<FDistrictHandle> Districts;
		InWorld.GetDistricts().GetAllDistricts(Districts);
		for (FDistrictHandle Handle : Districts)
		{
			const FDistrict* District = InWorld.GetDistricts().Find(Handle);
			if (!District || District->TileIndex == INDEX_NONE) { continue; }
			const int32 Tile = District->TileIndex;
			HideDecorOnTile(Tile);   // 楼格不留地貌装饰
			const FCity* OwnerCity = InWorld.GetCities().Find(District->City);
			const FCivilizationHandle Civ = OwnerCity ? OwnerCity->Civilization : FCivilizationHandle();
			// 主体：这一栋自己有模型就用它；没有就按这条线（`MapModels.csv` 的 District 行，Id 是线）和这一档找，没有这一档往低档找
			const FXWMapModelRow* Own = XWMapModels::FindBuilding(District->Building);
			const FXWMapModelRow* Body = Own && Own->Models.Num() > 0 ? Own
				: XWMapModels::FindDistrict(District->GetLine(), Own && Own->Tier > 0 ? Own->Tier : District->GetLevel(), FName());
			if (!Body) { WarnOnce(District->Building.ToString(), TEXT("no body in the table")); }
			// 神的地形底座（C3-9）：这一格对这座城的文明有 `HomeBuildSites.csv` 的一行、Look 在表里有 HomeBase，就先摆底座（顶替这一格的地面），楼原样抬到台面上
			float BodyLift = 0.0f;
			if (const FHomeBuildSite* Site = Civ.IsSet() ? XWBuildingTiles::FindHomeSite(InWorld, Civ, Tile) : nullptr; Site && !Site->Look.IsNone())
			{
				if (const FXWMapModelRow* BaseRow = XWMapModels::Find(TEXT("HomeBase"), Site->Look))
				{
					if (PlaceMesh(BaseRow->Model, Tile, FVector2D::ZeroVector, BaseRow->Yaw, BaseRow->Scale, Civ, TEXT("District_"), bDistrictMarkersVisible)) { BodyLift = BaseRow->Lift; CoveredTiles.Add(Tile); }
				}
				else { WarnOnce(Site->Look.ToString(), TEXT("no HomeBase row")); }
			}
			if (!Body || !PlaceMesh(Body->Model, Tile, FVector2D::ZeroVector, Body->Yaw, Body->Scale, Civ, TEXT("District_"), bDistrictMarkersVisible, BodyLift))
			{
				Put(DistrictMarkers, Tile, Ground(Tile), 0.5f);
			}
			PlacePaths(Tile, Civ, TEXT("District_"), bDistrictMarkersVisible);
		}

		UpdateTerrainDistrictsAndSeason(InWorld);   // 区域格的土、地表四季（画风重做）

		// 改良（BV-7）：被破坏的用「状态 / 被破坏」那一行
		const FXWMapModelRow* PillagedRow = XWMapModels::Find(TEXT("State"), FName(TEXT("Pillaged")));
		const FWorldMap& Map = InWorld.GetMap();
		for (int32 TileIndex = 0; TileIndex < Map.GetMainGrid().GetTileCount(); ++TileIndex)
		{
			const FTile& Tile = Map.GetTile(TileIndex);
			if (!Tile.Improvement.IsValid()) { continue; }
			const FImprovementDef* Def = XWImprovements::Find(Tile.Improvement);
			if (!Def) { continue; }
			// 合并的改良按资源显示原来的样子（2.0 落地 B5：矿场建在石料上画采石场、牧猎场建在鹿上画猎人营地）：先找「改良+资源」那一行
			const FResourceDefinition* Res = Tile.Resource.IsValid() ? XWResources::Find(Tile.Resource) : nullptr;
			const FXWMapModelRow* ByResource = Res ? XWMapModels::Find(TEXT("Improvement"), FName(*(Def->Id.ToString() + TEXT("+") + Res->Name.ToString()))) : nullptr;
			// 神的地形底座上的变体（C3-9）：这一格对归属那国有 `HomeBuildSites.csv` 的一行，先找「改良@Look」（林下田、火山口矿……）
			const FCity* OwnerCity = InWorld.GetCities().Find(InWorld.GetCities().GetTileOwner(TileIndex));
			const FHomeBuildSite* Site = OwnerCity ? XWBuildingTiles::FindHomeSite(InWorld, OwnerCity->Civilization, TileIndex) : nullptr;
			const FXWMapModelRow* ByLook = Site && !Site->Look.IsNone() ? XWMapModels::Find(TEXT("Improvement"), FName(*(Def->Id.ToString() + TEXT("@") + Site->Look.ToString()))) : nullptr;
			const FXWMapModelRow* Row = Tile.bImprovementPillaged && PillagedRow ? PillagedRow : ByLook ? ByLook : ByResource ? ByResource : XWMapModels::Find(TEXT("Improvement"), Def->Id);
			if (!Row) { WarnOnce(Def->Id.ToString(), TEXT("not in the table")); continue; }
			if (Row->bHidesDecor) { HideDecorOnTile(TileIndex); CoveredTiles.Add(TileIndex); }   // 模型自带树、山（林下田、火山口矿……）；火山口矿自带火山，这一格不再摆火山
			PlaceRow(*Row, TileIndex, OwnerCity ? OwnerCity->Civilization : FCivilizationHandle(), TEXT("Improvement_"), bDistrictMarkersVisible);
		}

		// 构筑神迹（地图美术重做 R-8）：Prim/Meshes/Prim_CW_<神迹 Id>（Scripts/three/models/cw_*.mjs；画风重做时用户定保留这一版与特效，只去掉地砖），门朝镜头（Yaw 180 同区域主体），
		// 文明色 = 这一格归属的城；模型找不到的退回银白六边形（RebuildConstructedWonderOverlay）
		{
			TArray<int32> WonderTiles;
			Map.GetConstructedWonders().GetKeys(WonderTiles);
			WonderTiles.Sort();   // 确定性
			for (int32 TileIndex : WonderTiles)
			{
				const FCity* OwnerCity = InWorld.GetCities().Find(InWorld.GetCities().GetTileOwner(TileIndex));
				HideDecorOnTile(TileIndex);
				PlaceMesh(FString::Printf(TEXT("Prim/Meshes/Prim_CW_%s"), *Map.GetConstructedWonders()[TileIndex].ToString()), TileIndex, FVector2D::ZeroVector, 180.0f, 1.0f,
					OwnerCity ? OwnerCity->Civilization : FCivilizationHandle(), TEXT("District_"), bDistrictMarkersVisible);
			}
		}

		// 地图上单独的几件（C3-9，`MapModels.csv` 的 Landmark 行）：不随区域层开关隐藏，每次刷新按世界状态重摆
		auto PlaceLandmark = [&](const TCHAR* Id, int32 TileIndex) -> bool
		{
			const FXWMapModelRow* Row = XWMapModels::Find(TEXT("Landmark"), FName(Id));
			if (!Row || !MapRef.GetMainGrid().IsValidIndex(TileIndex)) { return false; }
			if (Row->bHidesDecor) { HideDecorOnTile(TileIndex); }
			return PlaceMesh(Row->Model, TileIndex, FVector2D::ZeroVector, Row->Yaw, Row->Scale, FCivilizationHandle(), TEXT("Landmark_"), true, Row->Lift);
		};
		// 树根浮空地块：7 格一组，原点在树根中心那一格的顶面（建图时树根几格的地形已画回周围地面的高度）
		PlaceLandmark(TEXT("RootIsland"), InWorld.GetGenResult().TreeCenterTile);
		// 亚当的囚笼：亚当还关着时摆在树根中心（`XWAdam::FindTreeRootTile`），救出来就撤
		if (XWAdam::IsCaged(InWorld)) { PlaceLandmark(TEXT("AdamCage"), XWAdam::FindTreeRootTile(InWorld)); }
		// 外神落地的征兆：征兆那几年画在挑好的落地格上（`XWOuterGods::GetOmenTile`），落地就撤
		PlaceLandmark(TEXT("Omen"), XWOuterGods::GetOmenTile(InWorld));
		// 火山：整座模型（自带山体），在 `ActiveVolcanoes` 里的用活跃那件；楼格、城心、构筑神迹、摆了底座或自带火山的改良的格不摆
		if (bVolcanoByModel)
		{
			for (int32 TileIndex = 0; TileIndex < MapRef.GetMainGrid().GetTileCount(); ++TileIndex)
			{
				if (MapRef.GetTile(TileIndex).Feature != EFeatureType::Volcano || CoveredTiles.Contains(TileIndex)) { continue; }
				if (InWorld.GetDistricts().HasDistrictAt(TileIndex) || InWorld.IsCityCenter(TileIndex) || MapRef.GetConstructedWonders().Contains(TileIndex)) { continue; }
				if (!(XWDisasters::IsVolcanoActive(InWorld, TileIndex) && PlaceLandmark(TEXT("VolcanoActive"), TileIndex))) { PlaceLandmark(TEXT("Volcano"), TileIndex); }
			}
		}

		// 在建（BV-8）：生产队列里定了格子的区域、构筑神迹，按进度挑「状态 / 在建1 … 在建N」（N 行平分进度）。
		// ⚠️ 区域、神迹投满才落地，在那之前这一格只有队列里记的目标格；生产力只投给队首，排在后面的进度都是 0 → 第一档
		TArray<const FXWMapModelRow*> Stages;
		for (int32 N = 1; N <= 16; ++N)
		{
			const FXWMapModelRow* Stage = XWMapModels::Find(TEXT("State"), FName(*FString::Printf(TEXT("Building%d"), N)));
			if (!Stage) { break; }
			Stages.Add(Stage);
		}
		if (Stages.Num() > 0)
		{
			TArray<FCityHandle> Cities;
			InWorld.GetCities().GetAllCities(Cities);
			TSet<int32> Placed;
			for (FCityHandle Handle : Cities)   // 按槽位序 —— 确定性
			{
				const FCity* City = InWorld.GetCities().Find(Handle);
				if (!City) { continue; }
				for (const FProductionItem& Item : City->ProductionQueue)
				{
					if (Item.Type != EProductionItemType::Building && Item.Type != EProductionItemType::Wonder) { continue; }
					if (Item.Type == EProductionItemType::Building && InWorld.GetDistricts().HasDistrictAt(Item.TargetTile)) { continue; }   // 原地升级的不画工地
					if (Item.TargetTile == INDEX_NONE || Placed.Contains(Item.TargetTile)) { continue; }
					Placed.Add(Item.TargetTile);
					const float Progress = Item.ProductionCost > 0.0f ? FMath::Clamp(Item.AccumulatedProduction / Item.ProductionCost, 0.0f, 1.0f) : 0.0f;
					const int32 Index = FMath::Clamp(FMath::FloorToInt(Progress * Stages.Num()), 0, Stages.Num() - 1);
					PlaceRow(*Stages[Index], Item.TargetTile, City->Civilization, TEXT("Construction_"), bDistrictMarkersVisible);
				}
			}
		}
	}

	// --- ⭐ 人 —— ⚠️ 只画**在地图上**的（在城里的人没有格子） ---
	//
	//   ⭐⭐ 失控者画得**大一圈** —— ⚠️ 白膜没有颜色，
	//      而「哪里在出事」是这个 demo 最该一眼看见的东西。
	//
	//   ⚠️ 纸娃娃层（`AXWMapCharacterLayer`）接上以后，这一层由它关掉 ——
	//      ⭐ 两个都画就是一个人站在一个锥子里。⚠️ 但**素材缺失时它会关不掉**，
	//      ⭐⭐ 那正是我们要的：退回白膜，而不是整张图一个人都没有。
	if (bDrawPersonMarkers)
	{
		const FCivilizationKnowledge* FogKnowledge = FogViewer.IsSet() ? InWorld.GetKnowledge(FogViewer) : nullptr;
		InWorld.GetEntities().ForEachPerson(
			[&](FPersonHandle, const FPerson& Person)
			{
				if (!Person.IsOnMap() || Person.TileIndex == INDEX_NONE) { return; }
				if (FogKnowledge && Person.Civilization != FogViewer && !FogKnowledge->IsVisible(Person.TileIndex)) { return; }   // 迷雾里的别人不画（E-5）

				// --- ⚠️⚠️ 高度要**跟着脚下那一格**（2026-09-19 / 2026-09-21 改对）---
				//
				//   ⭐⭐ 水域取**海床**而不是水面 —— 用户 2026-09-19：
				//      「亚当是放在海面下面，就是海底格子上，海面上不要看到」。
				//      ⭐ 人本来就该站在**海床**上，不是浮在水面上。
				//      ⚠️ 这条判断在 `GetTileStandLocalZ()` 里，两层共用。
				//
				//   ⚠️ 尺寸从 0.25 / 0.5 提到 0.6 / 0.9（2026-09-21）：
				//      ⭐ 格子半径 115、KayKit 层高 100，25 uu 的锥子俯视下就是个点。
				Put(PersonMarkers, Person.TileIndex,
					Ground(Person.TileIndex), 0.6f);
			});
	}

	// --- ⭐⭐ 神 —— ⚠️ 它们不在地面上：⭐ 化身在格子上，本体在天上 ---
	{
		TArray<FGodHandle> Gods;
		InWorld.GetGods().GetAllGods(Gods);

		// ⚠️ 挂在**整张图最高处**之上 —— ⭐ 原来写死 `MountainHeight + 900`，
		//    而 KayKit 的山最高到 `MaxTiers × 层高`（默认 700），山尖会戳到神身上。
		float HighestTop = FlatHeight + GetGeometryZLift();
		for (float TopZ : TileTopZCache)
		{
			HighestTop = FMath::Max(HighestTop, TopZ);
		}

		int32 Slot = 0;
		for (FGodHandle Handle : Gods)
		{
			const FGod* God = InWorld.GetGods().Find(Handle);
			if (!God) { continue; }

			// ⏳ 场外的神不画 —— ⭐ 它还没到
			if (God->Presence == EGodPresence::Beyond) { continue; }

			// ⭐ 寄居天空的排成一列挂在地图上方；⚠️ 行走于大地的按化身位置画
			const int32 Tile = (Slot * 5) % FMath::Max(1, LastMapWidth);
			Put(GodMarkers, Tile, HighestTop + 900.0f, 1.2f);
			++Slot;
		}
	}

	// --- ⭐ 构筑神迹占位外观（2026-09-26，ER-6-9）---
	RebuildConstructedWonderOverlay(InWorld);

	// --- ⭐ 边界高亮（BV-3）—— 领土版本没变就跳过，不是每回合都重建 ---
	RebuildBorderHighlights(InWorld);
}

void AXWMapRenderer::RebuildConstructedWonderOverlay(const FXWWorld& InWorld)
{
	if (!LandmarkMeshComponent) { return; }
	if (LandmarkMeshComponent->GetNumSections() > 1) { LandmarkMeshComponent->ClearMeshSection(1); }

	const TMap<int32, FName>& Wonders = InWorld.GetMap().GetConstructedWonders();
	if (!bShowLandmarkOverlay || Wonders.Num() == 0) { return; }

	const float Radius = HexRadius * LandmarkOverlayScale;
	const float HalfWidth = FMath::Sqrt(3.0f) * Radius * 0.5f;
	const FVector2f CornerOffsets[6] =
	{
		FVector2f(0.0f,       -Radius),
		FVector2f(HalfWidth,  -Radius * 0.5f),
		FVector2f(HalfWidth,   Radius * 0.5f),
		FVector2f(0.0f,        Radius),
		FVector2f(-HalfWidth,  Radius * 0.5f),
		FVector2f(-HalfWidth, -Radius * 0.5f),
	};
	const FColor Color(235, 235, 245);   // 银白 —— 与天然神迹的五种类色（金黄 · 橙 · 紫 · 青 · 红）区分开

	TArray<FVector> Vertices;
	TArray<int32> Triangles;
	TArray<FColor> VertexColors;
	TArray<FVector> Normals;
	TArray<FVector2D> UVs;
	TArray<FProcMeshTangent> Tangents;

	TArray<int32> Tiles;
	Wonders.GetKeys(Tiles);
	Tiles.Sort();   // 确定性
	for (int32 TileIndex : Tiles)
	{
		// 有模型的不画银白占位（Prim_CW_<Id>，区域那一段摆）
		if (LoadObject<UStaticMesh>(nullptr, *FString::Printf(TEXT("/Game/XW/Prim/Meshes/Prim_CW_%s"), *Wonders[TileIndex].ToString()))) { continue; }
		const FVector Centre = GetTileWorldLocation(TileIndex, LastMapWidth, LastMapHeight);
		const float TopZ = GetTileStandLocalZ(TileIndex, /*bWaterTile*/ false) + LandmarkOverlayLift;

		const int32 Base = Vertices.Num();
		Vertices.Add(FVector(Centre.X, Centre.Y, TopZ));
		for (int32 Corner = 0; Corner < 6; ++Corner)
		{
			Vertices.Add(FVector(Centre.X + CornerOffsets[Corner].X, Centre.Y + CornerOffsets[Corner].Y, TopZ));
		}
		for (int32 I = 0; I < 7; ++I)
		{
			VertexColors.Add(Color);
			Normals.Add(FVector::UpVector);
			Tangents.Add(FProcMeshTangent(1.0f, 0.0f, 0.0f));
			UVs.Add(FVector2D(0.0, 0.0));
		}
		for (int32 Corner = 0; Corner < 6; ++Corner)
		{
			Triangles.Add(Base);
			Triangles.Add(Base + 1 + (Corner + 1) % 6);
			Triangles.Add(Base + 1 + Corner);
		}
	}

	LandmarkMeshComponent->CreateMeshSection(1, Vertices, Triangles, Normals, UVs, VertexColors, Tangents, false);

	static const TCHAR* CandidatePaths[] =
	{
		TEXT("/Engine/EngineDebugMaterials/VertexColorViewMode_ColorOnly.VertexColorViewMode_ColorOnly"),
		TEXT("/Engine/EngineDebugMaterials/VertexColorViewMode_RGB.VertexColorViewMode_RGB"),
	};
	for (const TCHAR* Path : CandidatePaths)
	{
		if (UMaterialInterface* Material = LoadObject<UMaterialInterface>(nullptr, Path))
		{
			LandmarkMeshComponent->SetMaterial(1, Material);
			break;
		}
	}
}

void AXWMapRenderer::RebuildBorderHighlights(const FXWWorld& InWorld)
{
	if (!BorderMeshComponent) { return; }

	if (!bShowBorderHighlights || bPaintedBorder)   // 画进地表时（UpdateTerrainDistrictsAndSeason）不摆色条
	{
		if (BorderMeshComponent->GetNumSections() > 0)
		{
			BorderMeshComponent->ClearAllMeshSections();
		}
		return;
	}

	const int32 CurrentVersion = InWorld.GetCities().GetBorderVersion();
	if (CurrentVersion == LastBorderVersion)
	{
		return;
	}
	LastBorderVersion = CurrentVersion;

	const FHexGrid Grid = InWorld.GetMap().GetMainGrid();   // 只画大地图（B8c / B2-7）

	// 尖顶六边形 6 角（相对格心），与 `BuildFromWorld` 那份程序化路径同一套
	// 角序/公式（`XWMapRenderer.cpp` 顶部注释："改一处要三处一起改"里的一处）。
	const float HalfWidth = FMath::Sqrt(3.0f) * HexRadius * 0.5f;
	const FVector2f CornerOffsets[6] =
	{
		FVector2f(0.0f,       -HexRadius),
		FVector2f(HalfWidth,  -HexRadius * 0.5f),
		FVector2f(HalfWidth,   HexRadius * 0.5f),
		FVector2f(0.0f,        HexRadius),
		FVector2f(-HalfWidth,  HexRadius * 0.5f),
		FVector2f(-HalfWidth, -HexRadius * 0.5f),
	};
	// 角 N → 角 N+1 这条边，正对的邻格方向。与侧裙生成那份完全同源。
	static const EHexDirection EdgeDirections[6] =
	{
		EHexDirection::NorthEast, EHexDirection::East, EHexDirection::SouthEast,
		EHexDirection::SouthWest, EHexDirection::West, EHexDirection::NorthWest
	};

	TArray<FVector> Vertices;
	TArray<int32> Triangles;
	TArray<FColor> VertexColors;
	TArray<FVector> Normals;
	TArray<FVector2D> UVs;
	TArray<FProcMeshTangent> Tangents;

	const FCityRegistry& Cities = InWorld.GetCities();
	TArray<FCityHandle> AllCities;
	Cities.GetAllCities(AllCities);

	for (FCityHandle Handle : AllCities)   // ⚠️ 按槽位序 —— 确定性
	{
		const FCity* City = Cities.Find(Handle);
		if (!City) { continue; }

		const int32 ColorIdx = City->Civilization.IsSet() ? City->Civilization.Index : 0;
		const FColor LineColor = GetCityColorRGB(ColorIdx);

		for (int32 TileIndex : City->OwnedTiles)
		{
			const FVector Centre = GetTileWorldLocation(TileIndex, LastMapWidth, LastMapHeight);
			const float TopZ = GetTileStandLocalZ(TileIndex,
				InWorld.GetMap().GetTile(TileIndex).IsWater()) + BorderLineLift;

			for (int32 Corner = 0; Corner < 6; ++Corner)
			{
				const int32 Neighbor = Grid.GetNeighbor(TileIndex, EdgeDirections[Corner]);

				// ⚠️ 只画"我方 vs 非我方"那一圈：邻格是地图边缘、无主、
				//    或不属于**同一座城**（含别的文明、也含同文明的别座城——
				//    用户 2026-09-23 定不画同文明内部分界线，但地块归属是按城
				//    记的，要用 `GetCityOf` 而非按文明比较）。
				bool bIsBorder;
				if (Neighbor == INDEX_NONE)
				{
					bIsBorder = true;
				}
				else
				{
					const FCityHandle NeighborOwner = Cities.GetTileOwner(Neighbor);
					if (!NeighborOwner.IsSet())
					{
						bIsBorder = true;   // 邻格无主
					}
					else
					{
						const FCity* NeighborCity = Cities.Find(NeighborOwner);
						// 同文明的邻城不算"非我方"——只画对外那一圈。
						bIsBorder = !NeighborCity || NeighborCity->Civilization != City->Civilization;
					}
				}

				if (!bIsBorder) { continue; }

				const FVector2f& A2 = CornerOffsets[Corner];
				const FVector2f& B2 = CornerOffsets[(Corner + 1) % 6];
				const FVector A(Centre.X + A2.X, Centre.Y + A2.Y, TopZ);
				const FVector B(Centre.X + B2.X, Centre.Y + B2.Y, TopZ);

				const FVector2D Dir2D = (FVector2D(B.X, B.Y) - FVector2D(A.X, A.Y)).GetSafeNormal();
				const FVector2D Perp2D(-Dir2D.Y, Dir2D.X);
				const FVector Perp(Perp2D.X * BorderLineHalfWidth, Perp2D.Y * BorderLineHalfWidth, 0.0f);

				// ⚠️ 悬崖侧面那段（2026-09-23 加过又删）：用户实机看过说效果不好，
				//    改回只画顶面这一圈——高低差飘空的问题**没有换别的方案解决**，
				//    维持现状，见 `城市与边界呈现.md` 第五节。
				const int32 Base = Vertices.Num();
				Vertices.Add(A - Perp);
				Vertices.Add(A + Perp);
				Vertices.Add(B + Perp);
				Vertices.Add(B - Perp);

				for (int32 I = 0; I < 4; ++I)
				{
					VertexColors.Add(LineColor);
					Normals.Add(FVector::UpVector);
					Tangents.Add(FProcMeshTangent(1.0f, 0.0f, 0.0f));
				}
				UVs.Add(FVector2D(0.0, 0.0));
				UVs.Add(FVector2D(1.0, 0.0));
				UVs.Add(FVector2D(1.0, 1.0));
				UVs.Add(FVector2D(0.0, 1.0));

				Triangles.Add(Base + 0);
				Triangles.Add(Base + 1);
				Triangles.Add(Base + 2);
				Triangles.Add(Base + 0);
				Triangles.Add(Base + 2);
				Triangles.Add(Base + 3);
			}
		}
	}

	BorderMeshComponent->ClearAllMeshSections();
	if (Vertices.Num() > 0)
	{
		BorderMeshComponent->CreateMeshSection(0, Vertices, Triangles, Normals, UVs,
			VertexColors, Tangents, false);

		// 同一块顶点色调试材质（`ApplyVertexColorMaterial` 用的那个），
		// 占位阶段够用——正式材质等美术阶段一起做。
		static const TCHAR* CandidatePaths[] =
		{
			TEXT("/Engine/EngineDebugMaterials/VertexColorViewMode_ColorOnly.VertexColorViewMode_ColorOnly"),
			TEXT("/Engine/EngineDebugMaterials/VertexColorViewMode_RGB.VertexColorViewMode_RGB"),
		};
		for (const TCHAR* Path : CandidatePaths)
		{
			if (UMaterialInterface* Material = LoadObject<UMaterialInterface>(nullptr, Path))
			{
				BorderMeshComponent->SetMaterial(0, Material);
				break;
			}
		}
	}
}


// ===========================================================================
// ⭐ KayKit 静态网格渲染路径（2026-09-14）
//
// 【为什么不是程序化网格】
//   程序化网格每格现搭 20 个三角形、靠顶点色区分地形，只能看个大概。
//   KayKit 那 404 个素材共用**一张 16 KB 调色板**，所以整张图可以压进
//   十几个 HISM 层里画完，还能顺手拿到树木、山体、道路这些现成几何。
//
// 【高度】用户 2026-09-14 定：丘陵 +50、山地 +100 ——
//   正好等于素材 hex_grass_sloped_low / _high 的抬升量，不用缩放。
//
// 【坡向】素材的坡是**单向**的：低边固定在 West（V4-V5），靠 yaw 转向。
//   一格只能有一个坡向，所以有多个更低邻居时按优先级挑一个，其余留断崖。
//   优先级按镜头来：相机默认 FixedYaw=90（forward=+Y=南，即从北俯视），
//   NW/NE 正对镜头，SW/SE 背对 —— 断崖尽量甩到看不见的一侧。
//   ⚠️ 这条依赖相机不大幅转向。bFreeLook 开着时转到背面会看见断崖，
//      用户 2026-09-14 明确接受（「夹角允许断崖的出现」）。
// ===========================================================================
namespace XWKayKit
{
	/** 素材根目录。⚠️ 与 Scripts/import_kaykit_all.py 的落位保持一致 */
	static const TCHAR* Root = TEXT("/Game/XW/KayKit");

	static UStaticMesh* LoadMesh(const FString& RelPath)
	{
		const FString Full = FString::Printf(TEXT("%s/%s"), Root, *RelPath);
		return LoadObject<UStaticMesh>(nullptr, *Full);
	}

	/**
	 * 取地形材质。
	 *
	 * ⚠️⚠️ 两套并存是**刻意**的：河道要靠 Opacity Mask 裁开，而 BlendMode 是
	 *    材质级属性 —— 一旦用了遮罩，整套地块都会掉进 Masked 路径，
	 *    失去 early-Z 并在 TAA 下抖动，海岸线那一圈就闪（用户 2026-09-15）。
	 * ⭐ 真正需要裁剪的只有「顶块 + 这一格有河」，是极少数；
	 *    其余一律走 `_Opaque` 版本。
	 */
	static UMaterialInterface* LoadTerrainMaterial(const TCHAR* Suffix,
		bool bOpaque = true)
	{
		const FString Full = FString::Printf(
			TEXT("%s/Materials/MI_KayKit_%s%s"), Root, Suffix,
			bOpaque ? TEXT("_Opaque") : TEXT(""));
		if (UMaterialInterface* Mat = LoadObject<UMaterialInterface>(nullptr, *Full))
		{
			return Mat;
		}
		// ⚠️ Opaque 版没建出来时退回遮罩版 —— 宁可闪，也别整片地块没材质。
		return LoadObject<UMaterialInterface>(nullptr,
			*FString::Printf(TEXT("%s/Materials/MI_KayKit_%s"), Root, Suffix));
	}

	/** 地形 → 材质实例后缀。⚠️ 必须与 create_kaykit_terrain_materials.py 同步 */
	static const TCHAR* TerrainSuffix(ETerrainType Terrain)
	{
		switch (Terrain)
		{
		case ETerrainType::Plains:    return TEXT("Plains");
		case ETerrainType::Desert:    return TEXT("Desert");
		case ETerrainType::Tundra:    return TEXT("Tundra");
		case ETerrainType::Snow:      return TEXT("Snow");
		case ETerrainType::Coast:     return TEXT("Coast");
		case ETerrainType::Ocean:     return TEXT("Ocean");
		case ETerrainType::Lake:      return TEXT("Lake");
		case ETerrainType::Grassland:
		default:                      return TEXT("Grassland");
		}
	}

	/** 高度层级：水 -1、平地 0、丘陵 1、山地 2 */
	static int32 ElevationTier(const FTile& Tile)
	{
		if (Tile.IsWater())
		{
			return -1;
		}
		switch (Tile.Elevation)
		{
		case EElevationType::Mountains: return 2;
		case EElevationType::Hills:     return 1;
		default:                        return 0;
		}
	}

	/**
	 * 挑坡向用的方向优先级 —— 正面 → 侧面 → 背面。
	 * ⚠️ 顺序即优先级，改这里等于改「断崖出现在哪一侧」。
	 */
	static const EHexDirection SlopePriority[HexDirectionCount] =
	{
		EHexDirection::NorthWest,
		EHexDirection::NorthEast,
		EHexDirection::West,
		EHexDirection::East,
		EHexDirection::SouthWest,
		EHexDirection::SouthEast,
	};

	/** 拿格子下标当种子的小散列，用来在同类装饰物里挑变体 */
	static int32 Hash(int32 Index, int32 Salt)
	{
		uint32 H = static_cast<uint32>(Index) * 2654435761u
			+ static_cast<uint32>(Salt) * 40503u;
		H ^= (H >> 13);
		H *= 1274126177u;
		H ^= (H >> 16);
		return static_cast<int32>(H & 0x7FFFFFFFu);
	}

	// --- 方位角工具 ------------------------------------------------------
	//
	// 尖顶六边形 odd-r、+Y 朝南：方向 i 的方位角 = -60° × i
	// （由 +X 转向 +Y 记角）。E=0° NE=300° NW=240° W=180° SW=120° SE=60°

	/** 方向 i 的单位向量（水平面） */
	static FVector2D DirVector(int32 DirIndex)
	{
		const float Rad = FMath::DegreesToRadians(-60.0f * DirIndex);
		return FVector2D(FMath::Cos(Rad), FMath::Sin(Rad));
	}

	// ⚠️⚠️ 这里曾有一张海岸过渡块的选型表（`hex_coast_A..E` + 各自的水面质心方向）。
	//    2026-09-15 **整组删除**：实测那些素材的顶面是**被海岸线切开的不规则形状**
	//    （`hex_coast_A` 顶面 190×189.67，而 `hex_grass` 是 190×219.39），
	//    并不是完整六边形 —— 拿它替换陆地格，边就和邻格对不上。
	//    这批素材更像是给**手工摆放**用的，程序化选型没找到正确解法。
}

void AXWMapRenderer::AddWonderLook(const FWorldGenResult& Result, const FLandmarkInstance& Instance,
	const TArray<const FXWWonderLookRow*>& Rows)
{
	const FHexGrid Grid = Result.Map.GetMainGrid();   // 只画大地图（隐藏带子不画，2.0 落地 B8c / B2-7）
	const int32 N = Instance.Tiles.Num();
	if (N == 0 || LastMapWidth <= 0) { return; }

	// 各格的位置：地图东西相接，X 相对锚点展开，中心才不会跑到地图另一头；Z 取顶面（水域格是水面）
	const float WorldW = GetMapWorldWidth(LastMapWidth);
	const float LayerH = FMath::Max(KayKitLayerHeight, 1.0f);
	const FVector Anchor = GetTileWorldLocation(Instance.Tiles[0], LastMapWidth, LastMapHeight);
	TArray<FVector> Pos;
	TArray<bool> IsWater;
	FVector2D Mean(0.0, 0.0);
	float LandMinZ = TNumericLimits<float>::Max();
	float AnyMinZ = TNumericLimits<float>::Max();
	float LandMaxZ = -TNumericLimits<float>::Max();
	for (int32 T : Instance.Tiles)
	{
		FVector P = GetTileWorldLocation(T, LastMapWidth, LastMapHeight);
		if (P.X - Anchor.X > WorldW * 0.5f) { P.X -= WorldW; }
		else if (Anchor.X - P.X > WorldW * 0.5f) { P.X += WorldW; }
		P.Z = GetTileStandLocalZ(T, /*bWaterTile*/ false);
		const bool bWater = Result.Map.GetTile(T).IsWater();
		Pos.Add(P);
		IsWater.Add(bWater);
		Mean += FVector2D(P.X, P.Y);
		AnyMinZ = FMath::Min(AnyMinZ, (float)P.Z);
		if (!bWater)
		{
			LandMinZ = FMath::Min(LandMinZ, (float)P.Z);
			// 坡格站位是斜面中点，高边还要再高半层
			LandMaxZ = FMath::Max(LandMaxZ, (float)P.Z + (Result.Map.GetTerrace(T).HasSlope() ? LayerH * 0.5f : 0.0f));
		}
	}
	Mean /= N;
	const bool bHasLand = LandMinZ < TNumericLimits<float>::Max();

	// 高台（Ground）：全组陆地格抬到组里最高那格，其余件都放在高台上
	bool bPlateau = false;
	for (const FXWWonderLookRow* Row : Rows) { bPlateau |= Row->Piece == EXWWonderPiece::Ground; }
	bPlateau &= bHasLand;
	const float CapH = 1.2f;   // 地面薄片的厚度（Scripts/three/models/wonders.mjs 的 cap）
	auto BaseZ = [&](int32 I) -> float { return (bPlateau && !IsWater[I]) ? LandMaxZ : (float)Pos[I].Z; };
	const float WholeZ = bPlateau ? LandMaxZ - 2.0f : (bHasLand ? LandMinZ : AnyMinZ) - 2.0f;   // 稍微下沉，不悬空

	// 离中心最近的那一格（逐格摆法的第一个模型给它）；整组的范围（整组中心的模型不许超出）
	int32 Main = 0;
	float FarCentre = 0.0f;
	for (int32 I = 0; I < N; ++I)
	{
		const float D2 = FVector2D::DistSquared(FVector2D(Pos[I].X, Pos[I].Y), Mean);
		if (D2 < FVector2D::DistSquared(FVector2D(Pos[Main].X, Pos[Main].Y), Mean)) { Main = I; }
		FarCentre = FMath::Max(FarCentre, FMath::Sqrt(D2));
	}
	const float Apothem = HexRadius * 0.8660254f;
	const float FootRadius = FarCentre + Apothem * 0.92f;

	// 主方向：各格中心的主轴；只有一格就按锚点散列
	float AxisYaw = (float)(XWKayKit::Hash(Instance.Tiles[0], 71) % 360);
	if (N >= 2)
	{
		double Sxx = 0.0, Syy = 0.0, Sxy = 0.0;
		for (const FVector& P : Pos)
		{
			const double Dx = P.X - Mean.X, Dy = P.Y - Mean.Y;
			Sxx += Dx * Dx; Syy += Dy * Dy; Sxy += Dx * Dy;
		}
		AxisYaw = FMath::RadiansToDegrees(0.5 * FMath::Atan2(2.0 * Sxy, Sxx - Syy));
	}

	// 朝外：指向组外水格的平均方向；不临水就用主方向
	FVector2D OutVec(0.0, 0.0);
	for (int32 T : Instance.Tiles)
	{
		for (int32 D = 0; D < 6; ++D)
		{
			const int32 Nb = Grid.GetNeighbor(T, static_cast<EHexDirection>(D));
			if (Nb != INDEX_NONE && !Instance.Tiles.Contains(Nb) && Result.Map.GetTile(Nb).IsWater()) { OutVec += XWKayKit::DirVector(D); }
		}
	}
	const float OutYaw = OutVec.IsNearlyZero() ? AxisYaw : FMath::RadiansToDegrees(FMath::Atan2(OutVec.Y, OutVec.X));

	auto YawFor = [&](const FXWWonderLookRow& Row, int32 Tile) -> float
	{
		switch (Row.Yaw)
		{
		case EXWWonderYaw::Random: return (float)(XWKayKit::Hash(Tile, 73) % 360);
		case EXWWonderYaw::Axis:   return AxisYaw;
		case EXWWonderYaw::Out:    return OutYaw;
		default:                   return 0.0f;
		}
	};

	// MaxRadius > 0：模型水平方向超出这个半径就整体缩小
	auto AddPiece = [&](const FString& RelPath, const FVector& At, float Yaw, FVector Scale3, float MaxRadius)
	{
		const FString Full = FString::Printf(TEXT("/Game/XW/%s"), *RelPath);
		UStaticMesh* Mesh = LoadObject<UStaticMesh>(nullptr, *Full);
		if (!Mesh)
		{
			static TSet<FString> Warned;
			if (!Warned.Contains(Full)) { Warned.Add(Full); UE_LOG(LogTemp, Warning, TEXT("[XW.Render] Wonder mesh missing: %s (WonderLook.csv)"), *Full); }
			return;
		}
		if (MaxRadius > 0.0f)
		{
			const FBoxSphereBounds B = Mesh->GetBounds();
			const float R = FMath::Max(FMath::Abs(B.Origin.X) + B.BoxExtent.X, FMath::Abs(B.Origin.Y) + B.BoxExtent.Y) * Scale3.X;
			if (R > MaxRadius) { Scale3 *= MaxRadius / R; }
		}
		if (UHierarchicalInstancedStaticMeshComponent* Layer = GetOrCreateKayKitLayer(FName(*FString::Printf(TEXT("WL_%s"), *Mesh->GetName())), Mesh, nullptr))
		{
			const FTransform Xf(FRotator(0.0f, Yaw, 0.0f), At, Scale3);
			const int32 Id = Layer->AddInstance(Xf);
			SpawnModelFX(Mesh, Layer, Id, Xf, Instance.Tiles, 0);   // 神迹的眼、孢子、雾、灯、低语；点这一组的哪一格都醒（R-8）
		}
	};

	// 竖直的一面：贴在格 I 的第 D 条边上，从 TopZ 往下拉到 BottomZ 以下一点（模型高 100、顶在 z = 0、朝 +X）
	auto AddWall = [&](const FString& RelPath, int32 I, int32 D, float TopZ, float BottomZ, float Scale)
	{
		const float H = TopZ - BottomZ;
		if (H < 2.0f) { return; }
		const FVector2D Dir = XWKayKit::DirVector(D);
		AddPiece(RelPath, FVector(Pos[I].X + Dir.X * Apothem, Pos[I].Y + Dir.Y * Apothem, TopZ + 0.5f),
			-60.0f * D, FVector(Scale, Scale, (H + 6.0f) / 100.0f), 0.0f);
	};

	for (const FXWWonderLookRow* Row : Rows)
	{
		switch (Row->Piece)
		{
		case EXWWonderPiece::Whole:
			AddPiece(Row->Models[0], FVector(Mean.X, Mean.Y, WholeZ), YawFor(*Row, Instance.Tiles[0]), FVector(Row->Scale), FootRadius);
			break;

		case EXWWonderPiece::PerTile:
		{
			int32 Next = 0;
			for (int32 I = 0; I < N; ++I)
			{
				const int32 Pick = (I == Main || Row->Models.Num() == 1) ? 0 : 1 + (Next++ % (Row->Models.Num() - 1));
				AddPiece(Row->Models[Pick], FVector(Pos[I].X, Pos[I].Y, BaseZ(I) - 1.0f), YawFor(*Row, Instance.Tiles[I]), FVector(Row->Scale), 0.0f);
			}
			break;
		}

		case EXWWonderPiece::Scatter:
			// 每格撒 Count 件，可以跨过格线；有高台时水域格不撒
			for (int32 I = 0; I < N; ++I)
			{
				if (bPlateau && IsWater[I]) { continue; }
				const int32 T = Instance.Tiles[I];
				for (int32 K = 0; K < Row->Count; ++K)
				{
					const int32 H1 = XWKayKit::Hash(T, 131 + K * 7);
					const int32 H2 = XWKayKit::Hash(T, 132 + K * 7);
					const int32 H3 = XWKayKit::Hash(T, 133 + K * 7);
					const float Ang = (H1 % 3600) * 0.1f * PI / 180.0f;
					const float Rad = Apothem * 0.9f * FMath::Sqrt((H2 % 1000) / 999.0f);
					const float Yaw = (Row->Yaw == EXWWonderYaw::Axis) ? AxisYaw + (float)(H3 % 41) - 20.0f : YawFor(*Row, T + K * 977);
					const float S = Row->Scale * (0.8f + 0.35f * ((H3 >> 8) % 100) / 99.0f);
					AddPiece(Row->Models[(H3 >> 4) % Row->Models.Num()],
						FVector(Pos[I].X + FMath::Cos(Ang) * Rad, Pos[I].Y + FMath::Sin(Ang) * Rad, BaseZ(I) - 1.0f), Yaw, FVector(S), 0.0f);
				}
			}
			break;

		case EXWWonderPiece::Ground:
			// 高台：陆地格的顶面统一铺在最高那格的高度；往组外的格边补侧壁接到邻格（邻格更高就不用补）
			for (int32 I = 0; I < N; ++I)
			{
				if (IsWater[I]) { continue; }
				const int32 T = Instance.Tiles[I];
				AddPiece(Row->Models[0], FVector(Pos[I].X, Pos[I].Y, LandMaxZ + 0.5f), 0.0f, FVector(Row->Scale), 0.0f);
				if (Row->Models.Num() > 1)
				{
					for (int32 D = 0; D < 6; ++D)
					{
						const int32 Nb = Grid.GetNeighbor(T, static_cast<EHexDirection>(D));
						if (Nb != INDEX_NONE && Instance.Tiles.Contains(Nb) && !Result.Map.GetTile(Nb).IsWater()) { continue; }
						const float NbZ = Nb != INDEX_NONE ? GetTileStandLocalZ(Nb, /*bWaterTile*/ false) : LandMinZ;
						AddWall(Row->Models[1], I, D, LandMaxZ + CapH, NbZ, Row->Scale);
					}
				}
				// 人、城、标记站在高台上
				if (TileTopZCache.IsValidIndex(T)) { TileTopZCache[T] = LandMaxZ + CapH; }
			}
			break;

		case EXWWonderPiece::Edge:
			// 朝组外水格的每条边贴一面，竖向拉到水面以下一点
			for (int32 I = 0; I < N; ++I)
			{
				const int32 T = Instance.Tiles[I];
				if (IsWater[I]) { continue; }
				for (int32 D = 0; D < 6; ++D)
				{
					const int32 Nb = Grid.GetNeighbor(T, static_cast<EHexDirection>(D));
					if (Nb == INDEX_NONE || Instance.Tiles.Contains(Nb) || !Result.Map.GetTile(Nb).IsWater()) { continue; }
					const float NbZ = GetTileStandLocalZ(Nb, /*bWaterTile*/ false);
					if (BaseZ(I) - NbZ < 5.0f) { continue; }
					AddWall(Row->Models[XWKayKit::Hash(T, 79 + D) % Row->Models.Num()], I, D, BaseZ(I), NbZ, Row->Scale);
				}
			}
			break;
		}
	}
}



void AXWMapRenderer::ApplyKayKitMaterialParams(UMaterialInstanceDynamic* MID) const
{
	if (!MID)
	{
		return;
	}

	// KayKit 叠块的沿边河带与河道凿开在 M-7b 删了；材质里那几条支路恒喂 0，不显形
	MID->SetScalarParameterValue(TEXT("RiverWidth"), 0.0f);
	// ⚠️ 用**顶面**的内切圆半径 95.0，不是底面的 100 ——
	//    hex_grass 是棱台，顶面外接圆 109.70 → 内切圆 109.70×√3/2 = 95.0。
	// ⭐ 材质读的是 LocalPosition（网格自身空间，**不含实例缩放**），
	//    所以用素材原始尺寸，不要乘 TileScale。
	MID->SetScalarParameterValue(TEXT("HexInRadius"), 95.0f);

	// ⭐⭐ 同一个深度要喂两处，否则水盒子与被挖掉的地块对不齐：
	//    ① 水盒子的高度（几何）；② 材质 OpacityMask 裁掉多厚的地块。
	//    ⚠️ 不裁的话地块表面仍在原处，会和水面抢同一个深度 —— 就是用户看到的
	//    闪烁；而且**抬高水面根本治不了**，因为地根本没让开。
	MID->SetScalarParameterValue(TEXT("RiverDepth"), 0.0f);

	// ⭐⭐ 贯穿模式下，河道要**凿穿整块**而不是只削掉顶上那点深度。
	// ⚠️ 否则水盒子虽然做得够深，裙块却仍然实心，把水从第二层起全埋住 ——
	//    看起来就是「河只到一层就没了」。
	MID->SetScalarParameterValue(TEXT("RiverCarveFull"), 0.0f);

	// ⚠️⚠️ 河床色（`RiverColor` / `RiverBedStrength`）与河道顶点下挖
	//    （`RiverCarveDepth`）2026-09-15 **已整组删除**：
	//    水盒子成型后材质上那条蓝带就多余了（用户「河带可以删了」），
	//    顶点下挖则因 `hex_grass` 顶面只有 7 个顶点而形状粗糙、早被水盒子取代。
	//    ⭐ 恒喂 0，保证即便材质里还留着那两条支路也不会显形。
	MID->SetScalarParameterValue(TEXT("RiverBedStrength"), 0.0f);
	MID->SetScalarParameterValue(TEXT("RiverCarveDepth"), 0.0f);

	// ⚠️ 海面材质的那一组覆盖参数（主浪高度 / 波纹密度 / 散射 / 折射 / 粗糙度 /
	//    焦散）2026-09-15 **已整组删除**：水体预设已能整族切换，作者调好的值
	//    没必要再被我们盖一遍；主浪高度更是在我们的低面数水面上实测无效。
	//    要微调直接改 `MI_Water_*` 材质实例资产。
}


void AXWMapRenderer::ClearKayKitLayers()
{
	DecorInstancesByTile.Reset();
	DecorHiddenTiles.Reset();
	ClearModelFX(0);   // R-8：层上的实例下面一起清
	ClearModelFX(1);
	for (TPair<FName, TObjectPtr<UHierarchicalInstancedStaticMeshComponent>>& Pair : KayKitLayers)
	{
		if (Pair.Value)
		{
			Pair.Value->ClearInstances();

			// ⚠️⚠️ 这里只清实例、**不删层** —— 层和它的动态材质实例都会留到下一次
			//    重建。所以面板上改了河宽之类的参数后必须**重新推一遍**，
			//    否则 MID 还停在第一次创建时的值，表现就是「调了参数画面没反应」
			//    （用户 2026-09-15：河面半宽变了，深蓝色河带没变）。
			if (UMaterialInstanceDynamic* MID =
				Cast<UMaterialInstanceDynamic>(Pair.Value->GetMaterial(0)))
			{
				ApplyKayKitMaterialParams(MID);
			}
		}
	}
}


void AXWMapRenderer::HideDecorOnTile(int32 TileIndex)
{
	if (DecorHiddenTiles.Contains(TileIndex)) { return; }
	DecorHiddenTiles.Add(TileIndex);
	TArray<TPair<TWeakObjectPtr<UHierarchicalInstancedStaticMeshComponent>, int32>> Instances;
	DecorInstancesByTile.MultiFind(TileIndex, Instances);
	for (const TPair<TWeakObjectPtr<UHierarchicalInstancedStaticMeshComponent>, int32>& Instance : Instances)
	{
		UHierarchicalInstancedStaticMeshComponent* Layer = Instance.Key.Get();
		FTransform Transform;
		if (Layer && Layer->GetInstanceTransform(Instance.Value, Transform, /*bWorldSpace=*/false))
		{
			Transform.SetScale3D(FVector::ZeroVector);
			Layer->UpdateInstanceTransform(Instance.Value, Transform, /*bWorldSpace=*/false, /*bMarkRenderStateDirty=*/true);
		}
	}
	// 装饰带的效果（间歇泉的蒸汽之类）一起藏，点了也不再冒（R-8）
	TArray<FXWReactRef> Refs;
	ReactByTile[0].MultiFind(TileIndex, Refs);
	for (const FXWReactRef& R : Refs)
	{
		UInstancedStaticMeshComponent* Layer = R.Layer.Get();
		FTransform Transform;
		if (R.bFX && Layer && Layer->GetInstanceTransform(R.Id, Transform, /*bWorldSpace=*/false))
		{
			Transform.SetScale3D(FVector::ZeroVector);
			Layer->UpdateInstanceTransform(R.Id, Transform, /*bWorldSpace=*/false, /*bMarkRenderStateDirty=*/true);
		}
	}
	PlacedFXByTile[0].Remove(TileIndex);
}


UHierarchicalInstancedStaticMeshComponent* AXWMapRenderer::GetOrCreateKayKitLayer(
	FName Key, UStaticMesh* Mesh, UMaterialInterface* Material)
{
	if (!Mesh)
	{
		return nullptr;
	}

	if (TObjectPtr<UHierarchicalInstancedStaticMeshComponent>* Found = KayKitLayers.Find(Key))
	{
		if (UHierarchicalInstancedStaticMeshComponent* Existing = *Found)
		{
			// ⚠️⚠️ 层的 Key 里只编了「水面 / 陆地」，没编**是哪一种水材质** ——
			//    运行时换水体风格（MF.5 开局向导第三页）重建时会复用同名层，
			//    材质还停在第一次建层时的那个，表现就是「换水体风格画面不变」（用户 2026-09-17）。
			//    ⭐ 复用前核对材质的来源；换了就重新套一个动态实例。
			if (Material && Material->IsA<UMaterialInstanceDynamic>())
			{
				// 已经是动态实例（卡通水 ToonSeaMID）：直接用，动态实例不能再当父材质
				if (Existing->GetMaterial(0) != Material) { Existing->SetMaterial(0, Material); }
			}
			else if (Material)
			{
				UMaterialInterface* Current = Existing->GetMaterial(0);
				const UMaterialInstanceDynamic* CurrentMID = Cast<UMaterialInstanceDynamic>(Current);
				const UMaterialInterface* CurrentSource = CurrentMID ? CurrentMID->Parent.Get() : Current;
				if (CurrentSource != Material)
				{
					if (UMaterialInstanceDynamic* MID = UMaterialInstanceDynamic::Create(Material, this))
					{
						ApplyKayKitMaterialParams(MID);
						Existing->SetMaterial(0, MID);
					}
					else
					{
						Existing->SetMaterial(0, Material);
					}
				}
			}
			return Existing;
		}
	}

	UHierarchicalInstancedStaticMeshComponent* Layer =
		NewObject<UHierarchicalInstancedStaticMeshComponent>(this, Key);
	if (!Layer)
	{
		return nullptr;
	}

	Layer->SetStaticMesh(Mesh);

	// ⭐ 每实例 6 个自定义浮点 = 该格 6 条边各自有没有河。
	//    材质靠它算「像素到最近一条有河的边」的距离，从而在**边**上刷出水带，
	//    河流因此仍然严格是边属性，不需要任何额外几何。
	// 6 条边 + 第 7 槽「本实例可否裁剪」——
	// ⚠️ 只有顶块可裁；裙块若也裁，每层都会被掏出一个没水的缺口。
	Layer->NumCustomDataFloats = 7;

	if (Material && Material->IsA<UMaterialInstanceDynamic>())
	{
		Layer->SetMaterial(0, Material);   // 已经是动态实例（卡通水 ToonSeaMID）：直接用
	}
	else if (Material)
	{
		// 河带宽度/羽化是 Actor 上的可调项，得逐层做成动态实例才能传进材质。
		if (UMaterialInstanceDynamic* MID =
			UMaterialInstanceDynamic::Create(Material, this))
		{
			ApplyKayKitMaterialParams(MID);
			Layer->SetMaterial(0, MID);
		}
		else
		{
			Layer->SetMaterial(0, Material);
		}
	}
	// 地图是静态几何：关碰撞，拾取以后走射线打逻辑层，不靠物理。
	Layer->SetCollisionEnabled(ECollisionEnabled::NoCollision);

	// ⚠️⚠️ 不能写死 Static：RootComponent 是 ProceduralMeshComponent（Movable），
	//    而 UE 不允许把 Static 组件挂到 Movable 父组件下 —— 附加会被**中止**，
	//    症状是日志里一句「并非静态，无法对其附加……正在中止」，
	//    然后这一层就不跟随 Actor 变换了。⭐ 跟着根组件走才对。
	// ⚠️ Mobility 是 TEnumAsByte，和裸枚举放同一个三元表达式里会有类型歧义，
	//    所以先 GetValue() 取出底层枚举再选。
	Layer->SetMobility(RootComponent ? RootComponent->Mobility.GetValue()
		: EComponentMobility::Movable);
	Layer->SetupAttachment(RootComponent);
	Layer->RegisterComponent();

	KayKitLayers.Add(Key, Layer);
	return Layer;
}




void AXWMapRenderer::BuildKayKitTiles(const FWorldGenResult& Result,
	const FMapGenContext* GenContext)
{
	using namespace XWKayKit;

	const FHexGrid Grid = Result.Map.GetMainGrid();   // 只画大地图（隐藏带子不画，2.0 落地 B8c / B2-7）
	const int32 MapW = Grid.GetWidth();
	const int32 MapH = Grid.GetHeight();
	const int32 TileCount = Grid.GetTileCount();

	UStaticMesh* MeshWater = LoadMesh(TEXT("Tiles/Base/hex_water"));

	if (!MeshWater)
	{
		UE_LOG(LogTemp, Warning,
			TEXT("[XWMapRenderer] KayKit tile assets not found; no tiles placed this time.")
			TEXT("Run Scripts/import_kaykit_all.py first"));
		return;
	}

	const float ZLift = GetGeometryZLift();

	// ⭐ 顶面高度缓存清零重建 —— 与程序化路径同一个约定：存的是**局部** Z，已含 ZLift
	TileTopZCache.Reset();
	TileTopZCache.SetNumZeroed(TileCount);

	const float LayerH = FMath::Max(KayKitLayerHeight, 1.0f);

	// --- 每格的高度层级与坡 ----------------------------------------------
	//
	// ⭐ 2026-09-26（ER-6-8 6-a）：高度层与坡搬进了模拟层（地图生成 Pass 15，`FTileTerrace`）——
	//    用户定「有高低差的地方不能直接走，得走坡」，人能走到哪由它决定，渲染只照着画。
	//    原来这里自己按连续高度场量化、自己散列挑坡底，那几项参数挪进了地图生成参数（开局定死）。
	TArray<int32> Tiers;
	Tiers.SetNumUninitialized(TileCount);
	TMap<int32, EHexDirection> SlopeDirs;
	for (int32 Index = 0; Index < TileCount; ++Index)
	{
		const FTileTerrace& Terrace = Result.Map.GetTerrace(Index);
		Tiers[Index] = Result.Map.GetTile(Index).IsWater() ? -1 : FMath::Max<int32>(Terrace.Tier, 0);
		if (Terrace.HasSlope())
		{
			SlopeDirs.Add(Index, static_cast<EHexDirection>(Terrace.SlopeDir));
		}
	}
	bVolcanoByModel = XWMapModels::Find(TEXT("Landmark"), FName(TEXT("Volcano"))) != nullptr;

	// 树根浮空（C3-9，用户 2026-11-12 定甲）：表里有 `Landmark,RootIsland`，树根几格的地形画回周围地面的高度（树根外一圈陆地最高那层），
	// 浮空地块整件摆在抬高后的顶面上（RefreshMarkers）；顶面缓存、站位照旧取模拟层抬高的那层，人和囚笼还站在浮空地块上
	TMap<int32, int32> RootLiftedTier;
	if (XWMapModels::Find(TEXT("Landmark"), FName(TEXT("RootIsland"))) && Result.TreeRootTiles.Num() > 0)
	{
		int32 GroundTier = 0;
		for (int32 T : Result.TreeRootTiles)
		{
			for (int32 D = 0; D < HexDirectionCount; ++D)
			{
				const int32 Nb = Grid.GetNeighbor(T, static_cast<EHexDirection>(D));
				if (Nb != INDEX_NONE && !Result.TreeRootTiles.Contains(Nb) && Tiers[Nb] >= 0) { GroundTier = FMath::Max(GroundTier, Tiers[Nb]); }
			}
		}
		for (int32 T : Result.TreeRootTiles)
		{
			if (!Tiers.IsValidIndex(T) || Tiers[T] < 0) { continue; }
			RootLiftedTier.Add(T, Tiers[T]);
			Tiers[T] = GroundTier;
		}
	}

	auto TierTopZ = [&](int32 Tier) -> float
	{
		return (Tier < 0) ? WaterDepth : Tier * LayerH;
	};

	// 地块、海底、河流由 BuildPixelTerrain 生成；KayKit 块只剩海面薄片
	// 海面材质：画风重做起是自做卡通水（PrepareToonWater），关掉才用素材包水
	UMaterialInterface* const SeaMat = (bToonWater && ToonSeaMID) ? static_cast<UMaterialInterface*>(ToonSeaMID.Get()) : KayKitWaterMaterial.Get();

	auto AddTileMesh = [&](UStaticMesh* Mesh, const TCHAR* MatSuffix,
		const FVector& Centre, float TopZ, float Yaw, uint8 RiverEdges = 0,
		bool bAllowWaterMaterial = true, float ZScale = 1.0f,
		float XYScaleMul = 1.0f)
	{
		if (!Mesh)
		{
			return;
		}
		// ⭐ 海面/湖面可由面板指定的水材质接管（如 Stylized Water）。
		//    ⚠️ Key 里带上标记，免得同一网格的水版与陆版挤进同一层用错材质。
		//    ⚠️⚠️ 海底那层必须传 bAllowWaterMaterial=false —— 它要的是**不透明**
		//       底，拿 SINGLE_LAYER_WATER 去当水底等于没有底。
		const bool bWaterSurface = bAllowWaterMaterial &&
			(FCString::Strcmp(MatSuffix, TEXT("Ocean")) == 0
				|| FCString::Strcmp(MatSuffix, TEXT("Coast")) == 0
				|| FCString::Strcmp(MatSuffix, TEXT("Lake")) == 0);
		const bool bNeedsMask = false;

		UMaterialInterface* Mat = (bWaterSurface && SeaMat)
			? SeaMat
			: LoadTerrainMaterial(MatSuffix, /*bOpaque*/ !bNeedsMask);

		// ⚠️ Key 必须把材质变体也编进去，否则同一网格的遮罩版与不透明版
		//    会挤进同一层，后建的那个材质会被丢掉。
		const FName Key(*FString::Printf(TEXT("KK_%s_%s%s%s"), *Mesh->GetName(),
			MatSuffix, bNeedsMask ? TEXT("_M") : TEXT(""),
			(bWaterSurface && SeaMat) ? TEXT("_W") : TEXT("")));
		if (UHierarchicalInstancedStaticMeshComponent* Layer =
			GetOrCreateKayKitLayer(Key, Mesh, Mat))
		{
			Layer->AddInstance(FTransform(
				FRotator(0.0f, Yaw, 0.0f),
				FVector(Centre.X, Centre.Y, TopZ + ZLift),
				FVector(XYScaleMul, XYScaleMul, ZScale)));
		}
	};

	// --- 第 1 层：顶面（含海岸/河道）+ 断崖裙块 ---------------------------
	TArray<FVector> SeaV;
	TArray<int32> SeaT;
	const float SeaHalfW = FMath::Sqrt(3.0f) * HexRadius * 0.5f;
	const FVector2D SeaCorners[6] =
	{
		FVector2D(0.0, -HexRadius), FVector2D(SeaHalfW, -HexRadius * 0.5), FVector2D(SeaHalfW, HexRadius * 0.5),
		FVector2D(0.0, HexRadius), FVector2D(-SeaHalfW, HexRadius * 0.5), FVector2D(-SeaHalfW, -HexRadius * 0.5),
	};
	for (int32 Index = 0; Index < TileCount; ++Index)
	{
		const FTile& Tile = Result.Map.GetTile(Index);
		const int32 Tier = Tiers[Index];
		const FVector Centre = GetTileWorldLocation(Index, MapW, MapH);
		const TCHAR* Suffix = TerrainSuffix(Tile.Terrain);

		// ⭐ 记的是**层顶**，不是坡块下移之后的基座 Z ——
		//    那个下移只为让素材两端咬合，视觉顶面仍在层顶。
		TileTopZCache[Index] = TierTopZ(Tier) + ZLift;

		if (Tier < 0 && bToonWater && ToonSeaMID)
		{
			// 画风重做的卡通水：水格拼成一整片平的六边形面（下面统一建），不用 hex_water 薄片 —— 它有一圈凸边（墨线描成一格格黑框）和格心的小浪花
			const int32 Base = SeaV.Num();
			SeaV.Add(FVector(Centre.X, Centre.Y, WaterDepth + ZLift));
			for (int32 K = 0; K < 6; ++K) { SeaV.Add(FVector(Centre.X + SeaCorners[K].X, Centre.Y + SeaCorners[K].Y, WaterDepth + ZLift)); }
			for (int32 K = 0; K < 6; ++K) { SeaT.Add(Base); SeaT.Add(Base + 1 + (K + 1) % 6); SeaT.Add(Base + 1 + K); }
			continue;
		}
		if (Tier < 0)
		{
			// ⭐ 水面压成薄片 —— 整个六棱柱刷水材质会连侧面一起变成水（用户
			//    2026-09-15）。体积感由下面的海底块负责，水面只留薄薄一层。
			// ⚠️ hex_water 的顶面在局部 z = -20，按 Sz 缩放后落到 -20×Sz，
			//    所以实例要抬 20×Sz 才能让水面正好停在 WaterDepth。
			const float Sz = FMath::Clamp(KayKitWaterSurfaceThickness, 0.02f, 1.0f);
			// ⚠️ 横向内缩：hex_water 是直柱（115.47），与陆块底面正好贴面，
			//    而水面高度又落在陆块 z 范围内 → 交界处 z-fighting，
			//    海岸线那一圈就会闪。缩一点让水退回自己格子里。
			AddTileMesh(MeshWater, Suffix, Centre, WaterDepth + 20.0f * Sz, 0.0f,
				/*RiverEdges*/ 0, /*bAllowWaterMaterial*/ true, /*ZScale*/ Sz,
				/*XYScaleMul*/ FMath::Clamp(KayKitWaterSurfaceInset, 0.85f, 1.0f));
			continue;
		}

		{
			// 地块几何的坡是一个斜面（高边在本层、低边落到下一层），站位取斜面中点；
			// 丘陵、山脉只在画面上加高（模拟层的高度层不变），站位跟着加；坡的高边跟着高处那格一起抬，中点抬一半
			if (const EHexDirection* Down = SlopeDirs.Find(Index))
			{
				float HighLift = 0.0f;
				const int32 High = Grid.GetNeighbor(Index, static_cast<EHexDirection>((static_cast<int32>(*Down) + 3) % HexDirectionCount));
				if (High != INDEX_NONE && !SlopeDirs.Contains(High) && Tiers[High] == Tier)
				{
					HighLift = TileReliefLift(Result.Map.GetTile(High));
				}
				TileTopZCache[Index] = TierTopZ(Tier) - LayerH * 0.5f + HighLift * 0.5f + ZLift;
			}
			else
			{
				TileTopZCache[Index] += TileReliefLift(Tile);
			}
		}
	}
	if (SeaV.Num() > 0)
	{
		TArray<FVector> SeaN;
		SeaN.Init(FVector::UpVector, SeaV.Num());
		ToonSeaComponent->CreateMeshSection_LinearColor(0, SeaV, SeaT, SeaN, TArray<FVector2D>(), TArray<FLinearColor>(), TArray<FProcMeshTangent>(), false);
		ToonSeaComponent->SetMaterial(0, ToonSeaMID);
	}

	for (const TPair<int32, int32>& RootPair : RootLiftedTier) { TileTopZCache[RootPair.Key] = TierTopZ(RootPair.Value) + ZLift; }   // 站位照旧在抬高的那层（树根浮空）
	BuildPixelTerrain(Result, Tiers, SlopeDirs);

	if (!bKayKitDecorations)
	{
		return;
	}

	// --- 第 2 层：装饰 ----------------------------------------------------
	// 每格几个改由 `MapDecor.csv` 定；面板的「装饰数量上限」填 0 仍表示不撒地貌装饰
	const bool bScatterFeatures = KayKitFoliageMax > 0;

	// 正在给哪一格撒装饰：撒下的实例记到这一格名下，建了区域时藏掉；云不记
	int32 DecorTile = INDEX_NONE;

	// 地貌装饰与起伏（L-4b / L-4c）：按 `MapDecor.csv` 选模型，依据美术总纲第三节（群系 → 植被）
	auto AddDecorAsset = [&](const FString& RelPath, const FVector& Pos, float Yaw, float Scale)
	{
		const FString Full = FString::Printf(TEXT("/Game/XW/%s"), *RelPath);
		UStaticMesh* Mesh = LoadObject<UStaticMesh>(nullptr, *Full);
		if (!Mesh)
		{
			static TSet<FString> Warned;
			if (!Warned.Contains(Full)) { Warned.Add(Full); UE_LOG(LogTemp, Warning, TEXT("[XW.Render] Decor mesh missing: %s (MapDecor.csv)"), *Full); }
			return;
		}
		// ⚠️ KayKit 装饰必须用不偏移 UV 的 Decor 材质：地形色靠横向平移 UV，树木 / 岩石跟着平移会被整体染色。
		//    其余素材包用模型自带的材质
		UMaterialInterface* Mat = RelPath.StartsWith(TEXT("KayKit/Decoration/")) ? LoadTerrainMaterial(TEXT("Decor")) : nullptr;
		const FName Key(*FString::Printf(TEXT("KKD_%s"), *Mesh->GetName()));
		if (UHierarchicalInstancedStaticMeshComponent* Layer = GetOrCreateKayKitLayer(Key, Mesh, Mat))
		{
			const FTransform Xf(FRotator(0.0f, Yaw, 0.0f), Pos, FVector(Scale));
			const int32 Added = Layer->AddInstance(Xf);
			if (DecorTile != INDEX_NONE)
			{
				DecorInstancesByTile.Add(DecorTile, { Layer, Added });
				SpawnModelFX(Mesh, Layer, Added, Xf, { DecorTile }, 0);   // R-8
			}
		}
	};

	auto ScaleOf = [](const FXWMapDecorRow& Row, int32 H)
	{
		return FMath::Lerp(Row.ScaleMin, Row.ScaleMax, (H % 1000) / 999.0f);
	};

	// bHills：丘陵格上的地貌稀一些、矮一些（M-3f）
	auto ScatterRow = [&](int32 Index, const FVector& Centre, float TopZ, const FXWMapDecorRow& Row, int32 Salt, bool bHills = false)
	{
		const int32 Span = Row.CountMax - Row.CountMin + 1;
		int32 N = Row.CountMin + (Span > 0 ? Hash(Index, Salt) % Span : 0);
		if (bHills && N > 0) { N = FMath::Max(1, FMath::RoundToInt(N * HillFeatureCountScale)); }
		const float SizeMul = bHills ? HillFeatureSizeScale : 1.0f;
		for (int32 I = 0; I < N; ++I)
		{
			const int32 H1 = Hash(Index, Salt + I * 13 + 1);
			const int32 H2 = Hash(Index, Salt + I * 13 + 2);
			const int32 H3 = Hash(Index, Salt + I * 13 + 3);
			const float Ang = (H1 % 360) * PI / 180.0f;
			const float Rad = (N == 1 || Row.Radius <= 0.0f) ? 0.0f : Row.Radius * (0.3f + 0.7f * (H2 % 100) / 99.0f);
			const float PX = Centre.X + FMath::Cos(Ang) * Rad, PY = Centre.Y + FMath::Sin(Ang) * Rad;
			if (RiverSdfAt(PX, PY) < 12.0f) { continue; }   // 河流 R-5：落进河带的不放
			// 陆地按实际地面高度放（丘陵、山挨河压了角，坡上不悬空）；水上的（礁石、浮冰）照旧贴水面
			const bool bWaterTile = Result.Map.GetTile(Index).IsWater();
			const FVector Pos(PX, PY, (bWaterTile ? TopZ : PixelGroundZ(PX, PY)) + ZLift);
			const int32 Pick = H3 % Row.Models.Num();
			AddDecorAsset(Row.Models[Pick], Pos, 60.0f * (H1 % 6) + (H2 % 40) - 20.0f, ScaleOf(Row, H2) * Row.ModelScales[Pick] * SizeMul);
		}
	};

	// 成组单体（M-3e）：每格摆几组，组与组留 70 厘米；丘陵格、坡格最多 1 组（A1-07：组一多高低差就看不清）；单独的 KKG_ 层。
	// 有地貌的格子（M-7c）：最多叠 Cap 组（地貌行的 GroundCap，-1 不限），只从地表行的 UnderFeature 里挑（没写就不放）。
	// 坡格（M-7c）：组站在坡面上那一点的高度——坡面沿坡向是线性的（BuildPixelTerrain 的角高度），
	// 中点 = TopZ，往低边每走一个内切圆直径降 Rise；不跟着坡倾斜，往下沉一点免得低的一侧悬空
	auto ScatterGround = [&](int32 Index, const FVector& Centre, float TopZ, const FXWMapDecorRow& Row, bool bHills,
		int32 Cap, bool bUnderFeature, const FVector2D* SlopeDown, float SlopeRise)
	{
		const TArray<FString>& Pool = bUnderFeature ? Row.UnderFeature : Row.Models;
		if (Pool.Num() == 0) { return; }
		const int32 Span = Row.CountMax - Row.CountMin + 1;
		int32 N = Row.CountMin + (Span > 0 ? Hash(Index, 211) % Span : 0);
		if (bHills || SlopeDown) { N = FMath::Min(N, 1); }
		if (Cap >= 0) { N = FMath::Min(N, Cap); }
		const float Apothem = HexRadius * 0.8660254f;
		TArray<FVector2D, TInlineAllocator<12>> Placed;
		for (int32 I = 0; I < N; ++I)
		{
			for (int32 Try = 0; Try < 3; ++Try)
			{
				const int32 H1 = Hash(Index, 213 + I * 17 + Try * 5);
				const int32 H2 = Hash(Index, 214 + I * 17 + Try * 5);
				const float Ang = (H1 % 3600) * 0.1f * PI / 180.0f;
				const float Rad = Row.Radius * FMath::Sqrt((H2 % 1000) / 999.0f);
				const FVector2D P(Centre.X + FMath::Cos(Ang) * Rad, Centre.Y + FMath::Sin(Ang) * Rad);
				bool bFar = true;
				for (const FVector2D& Q : Placed) { bFar &= FVector2D::DistSquared(P, Q) > 70.0f * 70.0f; }
				if (!bFar || RiverSdfAt(P.X, P.Y) < 25.0f) { continue; }   // 组半宽约 30 厘米：离河带 25 厘米以内不放（河流 R-5）
				Placed.Add(P);
				const int32 H3 = Hash(Index, 215 + I * 17);
				const FString& Picked = Pool[H3 % Pool.Num()];
				const int32 Pick = Row.Models.IndexOfByKey(Picked);
				const FString Full = FString::Printf(TEXT("/Game/XW/%s"), *Picked);
				UStaticMesh* Mesh = LoadObject<UStaticMesh>(nullptr, *Full);
				if (!Mesh)
				{
					static TSet<FString> Warned;
					if (!Warned.Contains(Full)) { Warned.Add(Full); UE_LOG(LogTemp, Warning, TEXT("[XW.Render] Ground mesh missing: %s (MapDecor.csv)"), *Full); }
					break;
				}
				const FName Key(*FString::Printf(TEXT("KKG_%s"), *Mesh->GetName()));
				const bool bNew = !KayKitLayers.Contains(Key);
				if (UHierarchicalInstancedStaticMeshComponent* Layer = GetOrCreateKayKitLayer(Key, Mesh, nullptr))
				{
					if (bNew && GroundDecorCullCm > 0.0f)
					{
						Layer->SetCullDistances((int32)(GroundDecorCullCm * 0.85f), (int32)GroundDecorCullCm);
					}
					float Z = SlopeDown ? TopZ : PixelGroundZ(P.X, P.Y);
					if (SlopeDown)
					{
						const float Along = FVector2D::DotProduct(P - FVector2D(Centre.X, Centre.Y), *SlopeDown);   // 往低边为正
						const float Grade = SlopeRise / (2.0f * Apothem);
						Z = TopZ - Along * Grade - 16.0f * Grade;   // 组半宽约 30 厘米：低的一侧离坡面约 0.5 × 30 × 坡度，沉一半多一点
					}
					const FTransform Xf(FRotator(0.0f, (float)(H3 % 360), 0.0f), FVector(P.X, P.Y, Z + ZLift),
						FVector(ScaleOf(Row, H3 >> 4) * Row.ModelScales[Pick]));
					const int32 Added = Layer->AddInstance(Xf);
					if (DecorTile != INDEX_NONE)
					{
						DecorInstancesByTile.Add(DecorTile, { Layer, Added });
						SpawnModelFX(Mesh, Layer, Added, Xf, { DecorTile }, 0);   // R-8
					}
				}
				break;
			}
		}
	};

	const TArray<FString> Clouds = { TEXT("cloud_big"), TEXT("cloud_small") };
	TArray<const FXWWonderLookRow*> WonderRows;


	for (int32 Index = 0; Index < TileCount; ++Index)
	{
		const FTile& Tile = Result.Map.GetTile(Index);
		const int32 Tier = Tiers[Index];
		const FVector Centre = GetTileWorldLocation(Index, MapW, MapH);
		// 地块几何的坡站在斜面中点（缓存里已含 ZLift）
		const float TopZ = (Tier >= 0) ? TileTopZCache[Index] - ZLift : TierTopZ(Tier);
		DecorTile = Index;

		if (RootLiftedTier.Contains(Index)) { continue; }   // 树根浮空：整组交给浮空地块，不撒装饰（C3-9）

		// 有外观的神迹格（L-4e）整格交给神迹地标，不撒起伏与地貌装饰
		if (const FLandmarkDef* Wonder = XWLandmarks::FindAt(Result.Map, Index))
		{
			XWWonderLook::Find(Wonder->Id, WonderRows);
			if (WonderRows.Num() > 0) { continue; }
		}

		// 起伏：按表散开、彼此交叠（一格一个放格心会排成阵列）；火山格用火山那一行替代山体
		const FXWMapDecorRow* Volcano = Tile.Feature == EFeatureType::Volcano ? XWMapDecor::FindFeature(Tile.Feature, Tile.Terrain) : nullptr;
		if (Tile.Feature == EFeatureType::Volcano && bVolcanoByModel) {}   // 整座火山模型在 RefreshMarkers 里摆（C3-9），这里不撒火山口和山体
		else if (const FXWMapDecorRow* Relief = Volcano ? Volcano : XWMapDecor::FindRelief(Tile.Elevation, Tile.Terrain))
		{
			if (!Tile.IsWater())
			{
				ScatterRow(Index, Centre, TopZ, *Relief, 41);
			}
		}

		// 地貌：山脉格上只有山体（火山已在上面），其余按表散布
		if (bScatterFeatures && Tile.Elevation != EElevationType::Mountains && Tile.Feature != EFeatureType::Volcano)
		{
			if (const FXWMapDecorRow* Row = XWMapDecor::FindFeature(Tile.Feature, Tile.Terrain))
			{
				ScatterRow(Index, Centre, TopZ, *Row, 17 + static_cast<int32>(Tile.Feature) * 2, Tile.Elevation == EElevationType::Hills);
			}
		}

		// 成组单体：陆地、非山脉；坡格按坡面高度放（M-7c）；有地貌的格子按地貌行的 GroundCap、地表行的 UnderFeature（M-7c）
		if (bScatterFeatures && !Tile.IsWater() && Tile.Elevation != EElevationType::Mountains)
		{
			if (const FXWMapDecorRow* Row = XWMapDecor::FindGround(Tile.Terrain))
			{
				const FXWMapDecorRow* FeatureRow = Tile.Feature != EFeatureType::None ? XWMapDecor::FindFeature(Tile.Feature, Tile.Terrain) : nullptr;
				const FTileTerrace& Terrace = Result.Map.GetTerrace(Index);
				FVector2D Down;
				float Rise = 0.0f;
				if (Terrace.HasSlope())
				{
					Down = XWKayKit::DirVector(static_cast<int32>(Terrace.SlopeDir));
					// 坡面：高边 = 本层顶 + 高处那格的加高，低边 = 下一层顶；中点 TopZ = 本层顶 − 层高 / 2 + 加高 / 2
					const float HighLift = 2.0f * (TopZ - (Tier * LayerH - LayerH * 0.5f));
					Rise = LayerH + FMath::Max(HighLift, 0.0f);
				}
				ScatterGround(Index, Centre, TopZ, *Row, Tile.Elevation == EElevationType::Hills,
					FeatureRow ? FeatureRow->GroundCap : -1, FeatureRow != nullptr, Terrace.HasSlope() ? &Down : nullptr, Rise);
			}
		}

		auto AddDecor = [&](const FString& MeshName, const FVector& Pos, float Yaw, float Scale)
		{
			AddDecorAsset(FString::Printf(TEXT("KayKit/Decoration/Nature/%s"), *MeshName), Pos, Yaw, Scale);
		};

		DecorTile = INDEX_NONE;   // 云飘在天上，不随区域藏
		if (KayKitCloudSparsity > 0 && Tier >= 0
			&& (Hash(Index, 97) % KayKitCloudSparsity) == 0)
		{
			const int32 HC = Hash(Index, 101);
			AddDecor(Clouds[HC % Clouds.Num()],
				FVector(Centre.X + (HC % 60) - 30.0f,
					Centre.Y + ((HC >> 8) % 60) - 30.0f,
					TopZ + ZLift + 520.0f + (HC % 140)),
				60.0f * (HC % 6), 1.0f);
		}
	}

	// 截近景用：几种代码拼的地貌各报一处坐标（XW.Look.Goto <列> <行>），优先地图中部
	{
		FString Where;
		for (EFeatureType F : { EFeatureType::Marsh, EFeatureType::Reef, EFeatureType::Ice, EFeatureType::Volcano, EFeatureType::GeothermalFissure })
		{
			int32 Best = INDEX_NONE;
			for (int32 Index = 0; Index < TileCount; ++Index)
			{
				if (Result.Map.GetTile(Index).Feature != F) { continue; }
				Best = Index;
				const int32 Row = Index / MapW;
				if (Row >= MapH / 3 && Row <= MapH * 2 / 3) { break; }
			}
			if (Best != INDEX_NONE) { Where += FString::Printf(TEXT(" %s=%d,%d"), GetFeatureId(F), Best % MapW, Best / MapW); }
		}
		UE_LOG(LogTemp, Log, TEXT("[XW.Render] Decor samples:%s"), *Where);
	}
}


void AXWMapRenderer::BuildPixelTerrain(const FWorldGenResult& Result, const TArray<int32>& Tiers,
	const TMap<int32, EHexDirection>& SlopeDirs)
{
	const FHexGrid Grid = Result.Map.GetMainGrid();   // 只画大地图（隐藏带子不画，2.0 落地 B8c / B2-7）
	const int32 MapW = Grid.GetWidth();
	const int32 MapH = Grid.GetHeight();
	const int32 TileCount = Grid.GetTileCount();
	const float ZLift = GetGeometryZLift();
	const float LayerH = FMath::Max(KayKitLayerHeight, 1.0f);
	const float SeaFloor = WaterDepth - KayKitSeaBedDepth;
	const float BottomZ = SeaFloor - 50.0f;

	// 角序与 `RebuildBorderHighlights` / `GetTileTopCorners` 相同：0 上 1 右上 2 右下 3 下 4 左下 5 左上；
	// 第 i 条边连角 i 与角 i+1，朝 GetEdgeDirection(i)。邻格在这条边上的两个角：我的角 i = 它的角 i+4，我的角 i+1 = 它的角 i+3
	const float HalfWidth = FMath::Sqrt(3.0f) * HexRadius * 0.5f;
	const FVector2D CornerOffsets[6] =
	{
		FVector2D(0.0, -HexRadius), FVector2D(HalfWidth, -HexRadius * 0.5), FVector2D(HalfWidth, HexRadius * 0.5),
		FVector2D(0.0, HexRadius), FVector2D(-HalfWidth, HexRadius * 0.5), FVector2D(-HalfWidth, -HexRadius * 0.5),
	};
	const float Apothem = HalfWidth;

	// 坡的高边跟着高处那一格的画面加高一起抬（丘陵 / 山脉加高），两头才接得上
	auto SlopeHighLift = [&](int32 Index, EHexDirection Down) -> float
	{
		const EHexDirection Up = static_cast<EHexDirection>((static_cast<int32>(Down) + 3) % HexDirectionCount);
		const int32 High = Grid.GetNeighbor(Index, Up);
		if (High == INDEX_NONE || SlopeDirs.Contains(High) || Tiers[High] != Tiers[Index]) { return 0.0f; }
		return TileReliefLift(Result.Map.GetTile(High));
	};

	// --- 每格 6 个角的高度（局部，未加 ZLift）：水 = 海底；平地 = 本层；坡 = 斜面（低边落到下一层）
	TArray<float> CornerZ;
	CornerZ.SetNumUninitialized(TileCount * 6);
	for (int32 Index = 0; Index < TileCount; ++Index)
	{
		const int32 Tier = Tiers[Index];
		const EHexDirection* Slope = SlopeDirs.Find(Index);
		for (int32 K = 0; K < 6; ++K)
		{
			float Z;
			if (Tier < 0)
			{
				Z = SeaFloor;
			}
			else if (Slope)
			{
				const FVector2D Down = XWKayKit::DirVector(static_cast<int32>(*Slope));
				const float Proj = FVector2D::DotProduct(CornerOffsets[K], Down);      // −Apothem（高边）… +Apothem（低边）
				const float T01 = (Proj + Apothem) / (2.0f * Apothem);                 // 0 高边 … 1 低边
				Z = Tier * LayerH - LayerH * T01 + SlopeHighLift(Index, *Slope) * (1.0f - T01);
			}
			else
			{
				// 丘陵、山挨河那条边的两个角不加画面加高（河流 R-5，2026-11-01）：斜着落进河里，格心不变（站位照旧）
				const uint8 RiverBits = Result.Map.GetTile(Index).RiverEdges;
				const bool bRiverCorner = (RiverBits & (1u << static_cast<uint8>(GetEdgeDirection(K)))) != 0
					|| (RiverBits & (1u << static_cast<uint8>(GetEdgeDirection(K + 5)))) != 0;
				Z = Tier * LayerH + (bRiverCorner ? 0.0f : TileReliefLift(Result.Map.GetTile(Index)));
			}
			CornerZ[Index * 6 + K] = Z;
		}
	}
	// 格心：坡取六角平均；平地、丘陵、山取本层顶 + 画面加高（压了角也不变，和 TileTopZCache 一致）
	TArray<float> CenterZ;
	CenterZ.SetNumUninitialized(TileCount);
	for (int32 Index = 0; Index < TileCount; ++Index)
	{
		float Sum = 0.0f;
		for (int32 K = 0; K < 6; ++K) { Sum += CornerZ[Index * 6 + K]; }
		CenterZ[Index] = (Tiers[Index] < 0 || SlopeDirs.Contains(Index)) ? Sum / 6.0f
			: Tiers[Index] * LayerH + TileReliefLift(Result.Map.GetTile(Index));
	}
	PixelCornerZ = CornerZ;
	PixelCenterZ = CenterZ;

	// --- 格子信息图 ---------------------------------------------------------
	TArray<FColor> Info;
	Info.SetNumZeroed(TileCount);
	for (int32 Index = 0; Index < TileCount; ++Index)
	{
		const FTile& Tile = Result.Map.GetTile(Index);
		uint8 WaterBits = 0;
		if (!Tile.IsWater())
		{
			for (int32 D = 0; D < HexDirectionCount; ++D)
			{
				const int32 Nb = Grid.GetNeighbor(Index, static_cast<EHexDirection>(D));
				if (Nb != INDEX_NONE && Result.Map.GetTile(Nb).IsWater()) { WaterBits |= uint8(1u << D); }
			}
		}
		Info[Index] = FColor(uint8(Tile.Terrain), uint8(Tile.Feature), uint8(Tile.RiverEdges & 0x3F), WaterBits);
	}
	PixelTileInfo = UTexture2D::CreateTransient(MapW, MapH, PF_B8G8R8A8);
	if (PixelTileInfo)
	{
		PixelTileInfo->Filter = TF_Nearest;
		PixelTileInfo->SRGB = false;
		PixelTileInfo->AddressX = TA_Wrap;
		PixelTileInfo->AddressY = TA_Clamp;
		FTexture2DMipMap& Mip = PixelTileInfo->GetPlatformData()->Mips[0];
		void* Data = Mip.BulkData.Lock(LOCK_READ_WRITE);
		FMemory::Memcpy(Data, Info.GetData(), Info.Num() * sizeof(FColor));
		Mip.BulkData.Unlock();
		PixelTileInfo->UpdateResource();
	}

	{
		// 风格化地表（低模地图美术 M-3b）
		UMaterialInterface* Base = LoadObject<UMaterialInterface>(nullptr, TEXT("/Game/XW/ArtStyle/M_XWTerrain.M_XWTerrain"));
		if (!Base)
		{
			UE_LOG(LogTemp, Warning, TEXT("[XW.Render] Terrain material missing (run Scripts/create_xw_terrain.py)"));
		}
		else if (!PixelTerrainMaterial || PixelTerrainMaterial->Parent != Base)
		{
			PixelTerrainMaterial = UMaterialInstanceDynamic::Create(Base, this);
		}
	}
	if (PixelTerrainMaterial)
	{
		PixelTerrainMaterial->SetTextureParameterValue(TEXT("TileInfo"), PixelTileInfo);
		PixelTerrainMaterial->SetScalarParameterValue(TEXT("MapW"), MapW);
		PixelTerrainMaterial->SetScalarParameterValue(TEXT("MapH"), MapH);
		PixelTerrainMaterial->SetScalarParameterValue(TEXT("HexRadius"), HexRadius);
		PixelTerrainMaterial->SetScalarParameterValue(TEXT("NoiseCm"), TerrainEdgeNoiseCm);
		PixelTerrainMaterial->SetScalarParameterValue(TEXT("BeachCm"), PixelTerrainBeachCm);
		PixelTerrainMaterial->SetScalarParameterValue(TEXT("WetCm"), RiverWetCm);
		PixelTerrainMaterial->SetScalarParameterValue(TEXT("GridAlpha"), TerrainGridAlpha);
	}

	// --- 地块网格：16 × 16 格一块 --------------------------------------------
	auto AddTri = [](TArray<int32>& Tris, const TArray<FVector>& V, int32 A, int32 B, int32 C, const FVector& Want)
	{
		const FVector N = (V[B] - V[C]) ^ (V[A] - V[C]);
		if ((N | Want) < 0.0) { Swap(B, C); }
		Tris.Add(A); Tris.Add(B); Tris.Add(C);
	};

	constexpr int32 ChunkSize = 16;
	const int32 ChunksX = FMath::DivideAndRoundUp(MapW, ChunkSize);
	const int32 ChunksY = FMath::DivideAndRoundUp(MapH, ChunkSize);
	int32 Section = 0;
	int32 TotalVerts = 0;
	for (int32 CY = 0; CY < ChunksY; ++CY)
	{
		for (int32 CX = 0; CX < ChunksX; ++CX)
		{
			TArray<FVector> V;
			TArray<int32> T;
			TArray<FVector> N;
			TArray<FVector2D> UV;   // 材质不读 UV，全 0
			for (int32 Row = CY * ChunkSize; Row < FMath::Min(MapH, (CY + 1) * ChunkSize); ++Row)
			{
				for (int32 Col = CX * ChunkSize; Col < FMath::Min(MapW, (CX + 1) * ChunkSize); ++Col)
				{
					const int32 Index = Row * MapW + Col;
					const FVector C3 = GetTileWorldLocation(Index, MapW, MapH);
					const FVector2D C(C3.X, C3.Y);
					const float* Z = &CornerZ[Index * 6];

					// 顶面：中心 + 六角扇形；法线取斜面法线（平地朝上）
					FVector P[6];
					for (int32 K = 0; K < 6; ++K) { P[K] = FVector(C + CornerOffsets[K], Z[K] + ZLift); }
					FVector Up = ((P[2] - P[0]) ^ (P[4] - P[0])).GetSafeNormal();
					if (Up.Z < 0.0) { Up = -Up; }
					const int32 Base = V.Num();
					V.Add(FVector(C, CenterZ[Index] + ZLift));
					N.Add(Up);
					UV.Add(FVector2D::ZeroVector);
					for (int32 K = 0; K < 6; ++K) { V.Add(P[K]); N.Add(Up); UV.Add(FVector2D::ZeroVector); }
					for (int32 K = 0; K < 6; ++K) { AddTri(T, V, Base, Base + 1 + K, Base + 1 + (K + 1) % 6, Up); }

					// 侧面：公共边上我比邻格高的那段补一面崖壁（断崖、坡侧、临水扎到海底、图边都是这一条）
					for (int32 E = 0; E < 6; ++E)
					{
						const int32 A = E, B = (E + 1) % 6;
						const EHexDirection Dir = GetEdgeDirection(E);
						const int32 Nb = Grid.GetNeighbor(Index, Dir);
						const float Ga = Nb != INDEX_NONE ? CornerZ[Nb * 6 + (E + 4) % 6] : BottomZ;
						const float Gb = Nb != INDEX_NONE ? CornerZ[Nb * 6 + (E + 3) % 6] : BottomZ;
						if (Z[A] <= Ga + 0.5f && Z[B] <= Gb + 0.5f) { continue; }
						const FVector2D Out = XWKayKit::DirVector(static_cast<int32>(Dir));
						const FVector Wn(Out, 0.0);
						const int32 S = V.Num();
						V.Add(P[A]);
						V.Add(P[B]);
						V.Add(FVector(C + CornerOffsets[B], FMath::Min(Gb, Z[B]) + ZLift));
						V.Add(FVector(C + CornerOffsets[A], FMath::Min(Ga, Z[A]) + ZLift));
						for (int32 K = 0; K < 4; ++K) { N.Add(Wn); }
						// UV.x = 离崖底的高度：地表材质在崖脚画湿痕用（河流 R-4）
						UV.Add(FVector2D(Z[A] - FMath::Min(Ga, Z[A]), 0.0f));
						UV.Add(FVector2D(Z[B] - FMath::Min(Gb, Z[B]), 0.0f));
						UV.Add(FVector2D::ZeroVector);
						UV.Add(FVector2D::ZeroVector);
						AddTri(T, V, S, S + 1, S + 2, Wn);
						AddTri(T, V, S, S + 2, S + 3, Wn);
					}
				}
			}
			if (V.Num() == 0) { continue; }
			TotalVerts += V.Num();
			PixelTerrainComponent->CreateMeshSection_LinearColor(Section, V, T, N, UV, TArray<FLinearColor>(), TArray<FProcMeshTangent>(), false);
			if (PixelTerrainMaterial) { PixelTerrainComponent->SetMaterial(Section, PixelTerrainMaterial); }
			++Section;
		}
	}

	// --- 河流（河流 R-2 ~ R-4）：中线、水面、跌水、距离图 -------------------------
	BuildRivers(Result, ZLift);

	// 截近景用：报几处坡的坐标（XW.Look.Goto <列> <行>）
	{
		FString Where;
		int32 Shown = 0;
		for (const TPair<int32, EHexDirection>& Pair : SlopeDirs)
		{
			const int32 Row = Pair.Key / MapW;
			if (Row < MapH / 3 || Row > MapH * 2 / 3) { continue; }   // 报地图中部的，近景好看
			Where += FString::Printf(TEXT(" %d,%d"), Pair.Key % MapW, Row);
			if (++Shown >= 4) { break; }
		}
		UE_LOG(LogTemp, Log, TEXT("[XW.Render] Pixel terrain slopes:%s"), *Where);
	}
	UE_LOG(LogTemp, Log, TEXT("[XW.Render] Pixel terrain: %d sections, %d vertices"), Section, TotalVerts);
}

namespace
{
	/**
	 * 水体预设表 —— 每一行对应 Stylized Water 的一个风格族
	 * （`Materials/Presets/<Style>/`）。
	 *
	 * ⚠️⚠️ 2026-09-16 起**只管材质，不再填水深**（水深独立默认 500，用户定）。
	 *    这里曾有一列 `SeaBedDepth`，取该族材质实测的 `Shallow Damping Depth`
	 *    （2026-09-15，`Scripts/probe_water_demo.py`）：Lightweight 100 / Classic 250 /
	 *    Fantasy 300 / Pirate 100 / Retro 400。⭐ 这组数字仍是水深的**下限**。
	 */
	struct FXWWaterRow
	{
		EXWWaterPreset Preset;
		const TCHAR* Style;       // 资产目录名，也是材质名里的那一段
	};

	const FXWWaterRow GXWWaterPresets[] =
	{
		{ EXWWaterPreset::Lightweight, TEXT("Lightweight") },
		{ EXWWaterPreset::Classic,     TEXT("Classic")     },
		{ EXWWaterPreset::Fantasy,     TEXT("Fantasy")     },
		{ EXWWaterPreset::Pirate,      TEXT("Pirate")      },
		{ EXWWaterPreset::Retro,       TEXT("Retro")       },
	};

	/** 这一族的材质路径。`Suffix` 为空取水面版，`_River` 取河流版。 */
	FString XWWaterMaterialPath(const TCHAR* Style, const TCHAR* Suffix)
	{
		const FString Name = FString::Printf(TEXT("MI_Water_%s%s"), Style, Suffix);
		return FString::Printf(
			TEXT("/Game/SoStylized/Environment/Water/Materials/Presets/%s/%s.%s"),
			Style, *Name, *Name);
	}
}

float AXWMapRenderer::PixelGroundZ(float X, float Y) const
{
	const int32 Tile = LocalPointToTile(X, Y);
	if (Tile == INDEX_NONE || !PixelCenterZ.IsValidIndex(Tile) || !PixelCornerZ.IsValidIndex(Tile * 6 + 5)) { return -100000.0f; }
	const FVector C = GetTileWorldLocation(Tile, LastMapWidth, LastMapHeight);
	const float HalfWidth = FMath::Sqrt(3.0f) * HexRadius * 0.5f;
	const FVector2D Corner[6] =
	{
		FVector2D(0.0, -HexRadius), FVector2D(HalfWidth, -HexRadius * 0.5), FVector2D(HalfWidth, HexRadius * 0.5),
		FVector2D(0.0, HexRadius), FVector2D(-HalfWidth, HexRadius * 0.5), FVector2D(-HalfWidth, -HexRadius * 0.5),
	};
	const FVector2D P(X - C.X, Y - C.Y);
	const float Cz = PixelCenterZ[Tile];
	// 扇形三角（格心、角 K、角 K+1）里的重心坐标
	for (int32 K = 0; K < 6; ++K)
	{
		const FVector2D& A = Corner[K];
		const FVector2D& B = Corner[(K + 1) % 6];
		const double Det = A.X * B.Y - A.Y * B.X;
		const double U = (P.X * B.Y - P.Y * B.X) / Det, V = (A.X * P.Y - A.Y * P.X) / Det;
		if (U >= -1e-4 && V >= -1e-4 && U + V <= 1.0 + 1e-4)
		{
			return Cz + U * (PixelCornerZ[Tile * 6 + K] - Cz) + V * (PixelCornerZ[Tile * 6 + (K + 1) % 6] - Cz);
		}
	}
	return Cz;
}

float AXWMapRenderer::RiverSdfAt(float X, float Y) const
{
	const int32 I = FMath::FloorToInt((X - RiverSdfMin.X) / RiverSdfStep), J = FMath::FloorToInt((Y - RiverSdfMin.Y) / RiverSdfStep);
	return (I >= 0 && J >= 0 && I < RiverSdfW && J < RiverSdfH && RiverSdfCm.Num() == RiverSdfW * RiverSdfH) ? RiverSdfCm[J * RiverSdfW + I] : 1e9f;
}

namespace
{
	// 河流中线的摆动、宽窄起伏用的平滑值噪声（与样张 river.html 的 vnoise 同一个做法）
	float RiverHash(int32 I, int32 J)
	{
		uint32 H = static_cast<uint32>(I) * 374761393u + static_cast<uint32>(J) * 668265263u;
		H = (H ^ (H >> 13)) * 1274126177u;
		H ^= H >> 16;
		return H / 4294967295.0f;
	}

	float RiverNoise(float X, float Y)
	{
		const int32 I = FMath::FloorToInt(X), J = FMath::FloorToInt(Y);
		const float FX = X - I, FY = Y - J, U = FX * FX * (3.0f - 2.0f * FX), V = FY * FY * (3.0f - 2.0f * FY);
		const float A = RiverHash(I, J), B = RiverHash(I + 1, J), C = RiverHash(I, J + 1), D = RiverHash(I + 1, J + 1);
		return (A + (B - A) * U + (C - A) * V + (A - B - C + D) * U * V) * 2.0f - 1.0f;
	}

	/** 河道中线上的一个采样点（局部坐标，Z 未加 ZLift） */
	struct FRiverSample
	{
		FVector2D P;
		FVector2D N;          // 法线（垂直于流向，水平）
		float HalfLeft = 0.0f;   // 沿 +N 的半宽（悬空的一侧会收窄）
		float HalfRight = 0.0f;  // 沿 −N 的半宽
		float HalfWidth = 0.0f;
		float Z = 0.0f;
		bool bHidden = false; // 中线本身悬空（伸进海里那截）：不画
	};
}

void AXWMapRenderer::BuildRivers(const FWorldGenResult& Result, float ZLift)
{
	const FHexGrid Grid = Result.Map.GetMainGrid();   // 只画大地图（隐藏带子不画，2.0 落地 B8c / B2-7）
	const int32 MapW = Grid.GetWidth();
	const int32 MapH = Grid.GetHeight();
	const int32 TileCount = Grid.GetTileCount();
	if (PixelCornerZ.Num() != TileCount * 6 || PixelCenterZ.Num() != TileCount) { return; }

	const float HalfW = FMath::Sqrt(3.0f) * HexRadius * 0.5f;
	const FVector2D CornerOffsets[6] =
	{
		FVector2D(0.0, -HexRadius), FVector2D(HalfW, -HexRadius * 0.5), FVector2D(HalfW, HexRadius * 0.5),
		FVector2D(0.0, HexRadius), FVector2D(-HalfW, HexRadius * 0.5), FVector2D(-HalfW, -HexRadius * 0.5),
	};
	auto CenterOf = [&](int32 T) { const FVector C = GetTileWorldLocation(T, MapW, MapH); return FVector2D(C.X, C.Y); };
	auto KeyOf = [](const FVector2D& P) { return FIntPoint(FMath::RoundToInt(P.X), FMath::RoundToInt(P.Y)); };
	auto IsWaterTile = [&](int32 T) { return T == INDEX_NONE || Result.Map.GetTile(T).IsWater(); };
	const float SeaZ = WaterDepth;

	// --- 1. 河边 → 顶点图 ----------------------------------------------------
	struct FVert { FVector2D P; TArray<int32> Edges; TArray<int32> Tiles; };
	struct FEdge { int32 A = INDEX_NONE; int32 B = INDEX_NONE; };
	TMap<FIntPoint, int32> VertOf;
	TArray<FVert> Verts;
	TArray<FEdge> Edges;
	TSet<FIntPoint> EdgeSeen;
	auto VertId = [&](const FVector2D& P)
	{
		const FIntPoint K = KeyOf(P);
		if (const int32* Found = VertOf.Find(K)) { return *Found; }
		FVert V;
		V.P = P;
		const int32 Id = Verts.Add(V);
		VertOf.Add(K, Id);
		return Id;
	};
	for (int32 Index = 0; Index < TileCount; ++Index)
	{
		const FTile& Tile = Result.Map.GetTile(Index);
		if (Tile.RiverEdges == 0) { continue; }
		for (int32 E = 0; E < 6; ++E)
		{
			const EHexDirection Dir = GetEdgeDirection(E);
			if ((Tile.RiverEdges & (1u << static_cast<uint8>(Dir))) == 0) { continue; }
			const int32 Nb = Grid.GetNeighbor(Index, Dir);
			if (Tile.IsWater() && IsWaterTile(Nb)) { continue; }   // 两侧都是水的边是海
			const FVector2D C = CenterOf(Index);
			const int32 A = VertId(C + CornerOffsets[E]), B = VertId(C + CornerOffsets[(E + 1) % 6]);
			const FIntPoint Pair(FMath::Min(A, B), FMath::Max(A, B));
			if (EdgeSeen.Contains(Pair)) { continue; }
			EdgeSeen.Add(Pair);
			const int32 Id = Edges.Add({ A, B });
			Verts[A].Edges.Add(Id);
			Verts[B].Edges.Add(Id);
		}
	}
	if (Edges.Num() == 0)
	{
		RiverSdfCm.Reset();
		RiverSdfW = RiverSdfH = 0;
		return;
	}
	// 每个顶点挨着哪几格
	for (int32 Index = 0; Index < TileCount; ++Index)
	{
		const FVector2D C = CenterOf(Index);
		for (int32 K = 0; K < 6; ++K)
		{
			if (const int32* Found = VertOf.Find(KeyOf(C + CornerOffsets[K]))) { Verts[*Found].Tiles.Add(Index); }
		}
	}
	auto TouchesWater = [&](int32 V) { for (int32 T : Verts[V].Tiles) { if (IsWaterTile(T)) { return true; } } return false; };
	auto CornerZAt = [&](int32 T, int32 V)
	{
		const FIntPoint K = KeyOf(Verts[V].P);
		const FVector2D C = CenterOf(T);
		for (int32 I = 0; I < 6; ++I) { if (KeyOf(C + CornerOffsets[I]) == K) { return PixelCornerZ[T * 6 + I]; } }
		return PixelCenterZ[T];
	};

	// --- 2. 连成河道：从端点、汇流点出发走到下一个端点或汇流点 ----------------------
	TArray<TArray<int32>> Lines;
	TArray<bool> EdgeUsed;
	EdgeUsed.Init(false, Edges.Num());
	auto Walk = [&](int32 Start, int32 FirstEdge)
	{
		TArray<int32> Line = { Start };
		int32 Cur = Start, Ed = FirstEdge;
		while (Ed != INDEX_NONE && !EdgeUsed[Ed])
		{
			EdgeUsed[Ed] = true;
			Cur = Edges[Ed].A == Cur ? Edges[Ed].B : Edges[Ed].A;
			Line.Add(Cur);
			Ed = INDEX_NONE;
			if (Verts[Cur].Edges.Num() == 2)
			{
				for (int32 Next : Verts[Cur].Edges) { if (!EdgeUsed[Next]) { Ed = Next; } }
			}
		}
		Lines.Add(MoveTemp(Line));
	};
	for (int32 V = 0; V < Verts.Num(); ++V)
	{
		if (Verts[V].Edges.Num() == 2) { continue; }
		for (int32 Ed : Verts[V].Edges) { if (!EdgeUsed[Ed]) { Walk(V, Ed); } }
	}
	for (int32 Ed = 0; Ed < Edges.Num(); ++Ed) { if (!EdgeUsed[Ed]) { Walk(Edges[Ed].A, Ed); } }   // 成环的（少见）

	// --- 3. 每条河道 → 采样点 ----------------------------------------------
	struct FEdgeInfo { FVector2D A, B; float Za = 0.0f, Zb = 0.0f; bool bShift = false; FVector2D Low = FVector2D::ZeroVector; };
	TArray<TArray<FRiverSample>> LineSamples;
	for (TArray<int32>& Line : Lines)
	{
		if (Line.Num() < 2) { continue; }
		if (TouchesWater(Line[0]) && !TouchesWater(Line.Last())) { Algo::Reverse(Line); }   // 入海的一头放最后
		const bool bMouth = TouchesWater(Line.Last());
		const bool bSource = Verts[Line[0]].Edges.Num() == 1 && !TouchesWater(Line[0]);

		TArray<FEdgeInfo> Info;
		for (int32 N = 0; N + 1 < Line.Num(); ++N)
		{
			FEdgeInfo E;
			E.A = Verts[Line[N]].P;
			E.B = Verts[Line[N + 1]].P;
			// 这条边两侧的陆地格：两个顶点都挨着的格
			TArray<int32, TInlineAllocator<2>> Sides;
			for (int32 T : Verts[Line[N]].Tiles) { if (!IsWaterTile(T) && Verts[Line[N + 1]].Tiles.Contains(T)) { Sides.Add(T); } }
			if (Sides.Num() == 0) { E.Za = E.Zb = SeaZ; Info.Add(E); continue; }
			E.Za = TNumericLimits<float>::Max();
			E.Zb = TNumericLimits<float>::Max();
			for (int32 T : Sides) { E.Za = FMath::Min(E.Za, CornerZAt(T, Line[N])); E.Zb = FMath::Min(E.Zb, CornerZAt(T, Line[N + 1])); }
			if (Sides.Num() == 2)
			{
				const int32 S0 = Sides[0], S1 = Sides[1];
				const bool bCliff = FMath::Max(FMath::Abs(CornerZAt(S0, Line[N]) - CornerZAt(S1, Line[N])), FMath::Abs(CornerZAt(S0, Line[N + 1]) - CornerZAt(S1, Line[N + 1]))) > 5.0f;
				// 两侧有落差，或一侧是丘陵 / 山（压了角，边上一样高，往格心是上坡）：水整条挪到低的一侧
				if (bCliff || FMath::Abs(PixelCenterZ[S0] - PixelCenterZ[S1]) > 5.0f)
				{
					const float H0 = CornerZAt(S0, Line[N]) + CornerZAt(S0, Line[N + 1]) + PixelCenterZ[S0];
					const float H1 = CornerZAt(S1, Line[N]) + CornerZAt(S1, Line[N + 1]) + PixelCenterZ[S1];
					const FVector2D Mid = (E.A + E.B) * 0.5;
					E.bShift = true;
					E.Low = (CenterOf(H0 > H1 ? S1 : S0) - Mid).GetSafeNormal();
				}
			}
			Info.Add(E);
		}
		const int32 NumE = Info.Num();
		auto ZOf = [&](float U)
		{
			if (bMouth && U > NumE + 0.02f) { return SeaZ; }
			const int32 N = FMath::Clamp(FMath::FloorToInt(U), 0, NumE - 1);
			const float T = FMath::Clamp(U - N, 0.0f, 1.0f);
			return FMath::Lerp(Info[N].Za, Info[N].Zb, T);
		};

		// 控制点：每条边取 1/4、3/4 两点（要挪的边挪到低的一侧），两头加端点；入海的伸进海里 45 厘米
		const float Shift = RiverWidthCm * 0.5f + 4.0f;
		TArray<FVector> Ctrl;   // X、Y、U
		Ctrl.Add(FVector(Info[0].A, 0.0));
		for (int32 N = 0; N < NumE; ++N)
		{
			for (const float T : { 0.25f, 0.75f })
			{
				const FVector2D P = FMath::Lerp(Info[N].A, Info[N].B, T) + (Info[N].bShift ? Info[N].Low * Shift : FVector2D::ZeroVector);
				Ctrl.Add(FVector(P, N + T));
			}
		}
		const FVector2D Last = Verts[Line.Last()].P;
		Ctrl.Add(FVector(Last, NumE));
		if (bMouth)
		{
			FVector2D Sea = FVector2D::ZeroVector;
			int32 Count = 0;
			for (int32 T : Verts[Line.Last()].Tiles) { if (IsWaterTile(T)) { Sea += CenterOf(T); ++Count; } }
			if (Count > 0) { Ctrl.Add(FVector(Last + (Sea / Count - Last).GetSafeNormal() * 45.0, NumE + 0.6)); }
		}
		// 切角平滑（Chaikin）
		for (int32 Pass = 0; Pass < RiverSmoothPasses; ++Pass)
		{
			TArray<FVector> Next;
			Next.Reserve(Ctrl.Num() * 2);
			Next.Add(Ctrl[0]);
			for (int32 I = 0; I + 1 < Ctrl.Num(); ++I) { Next.Add(Ctrl[I] * 0.75 + Ctrl[I + 1] * 0.25); Next.Add(Ctrl[I] * 0.25 + Ctrl[I + 1] * 0.75); }
			Next.Add(Ctrl.Last());
			Ctrl = MoveTemp(Next);
		}
		// 按弧长 5 厘米重采样
		struct FRaw { FVector2D P; float U; float S; };
		TArray<FRaw> Raw;
		float Acc = 0.0f;
		for (int32 I = 0; I + 1 < Ctrl.Num(); ++I)
		{
			const FVector2D P(Ctrl[I].X, Ctrl[I].Y), Q(Ctrl[I + 1].X, Ctrl[I + 1].Y);
			const float L = FVector2D::Distance(P, Q);
			const int32 Steps = FMath::Max(1, FMath::CeilToInt(L / 5.0f));
			for (int32 S = 0; S < Steps; ++S)
			{
				const float T = float(S) / Steps;
				Raw.Add({ FMath::Lerp(P, Q, T), FMath::Lerp(float(Ctrl[I].Z), float(Ctrl[I + 1].Z), T), Acc + L * T });
			}
			Acc += L;
		}
		Raw.Add({ FVector2D(Ctrl.Last().X, Ctrl.Last().Y), float(Ctrl.Last().Z), Acc });

		TArray<FRiverSample> Samples;
		Samples.SetNum(Raw.Num());
		for (int32 I = 0; I < Raw.Num(); ++I)
		{
			const FRaw& A = Raw[FMath::Max(0, I - 2)];
			const FRaw& B = Raw[FMath::Min(Raw.Num() - 1, I + 2)];
			const FVector2D Tan = (B.P - A.P).GetSafeNormal();
			const FVector2D Nrm(-Tan.Y, Tan.X);
			const FEdgeInfo& E = Info[FMath::Clamp(FMath::FloorToInt(Raw[I].U), 0, NumE - 1)];
			const float Meander = RiverMeanderCm * RiverNoise(Raw[I].P.X / 180.0f, Raw[I].P.Y / 180.0f) * 1.4f * (E.bShift ? 0.3f : 1.0f);
			const float Taper = bSource ? FMath::Min(1.0f, 0.7f + Raw[I].S / 400.0f) : 1.0f;   // 源头略窄；入海不加宽
			FRiverSample& S = Samples[I];
			S.P = Raw[I].P + Nrm * Meander;
			S.N = Nrm;
			S.HalfWidth = RiverWidthCm * 0.5f * (1.0f + RiverWidthVariance * RiverNoise(Raw[I].P.X / 130.0f + 11.0f, Raw[I].P.Y / 130.0f - 7.0f)) * Taper;
			S.Z = ZOf(Raw[I].U);
		}
		// 跳变点挪到中线下地面第一次比上游水面低 5 厘米的那一点（崖边、海岸线）：上游的水铺到崖边，下游从崖脚开始
		for (int32 B = 1; B < Samples.Num(); ++B)
		{
			const float Hi = Samples[B - 1].Z, Lo = Samples[B].Z;
			if (Hi - Lo <= 4.0f) { continue; }
			int32 K = INDEX_NONE;
			for (int32 J = FMath::Max(1, B - 40); J < FMath::Min(Samples.Num(), B + 60); ++J)
			{
				if (PixelGroundZ(Samples[J].P.X, Samples[J].P.Y) < Hi - 5.0f) { K = J; break; }
			}
			if (K == INDEX_NONE) { continue; }
			if (K > B) { for (int32 J = B; J < K; ++J) { Samples[J].Z = Hi; } }
			else { for (int32 J = K; J < B; ++J) { Samples[J].Z = Lo; } }
			B = FMath::Max(B, K);
		}
		// 悬空的地方收窄：水面比地面高出 6 厘米以上的一侧往中线收；中线本身悬空的不画
		for (FRiverSample& S : Samples)
		{
			auto Floating = [&](const FVector2D& P) { return PixelGroundZ(P.X, P.Y) < S.Z - 6.0f; };
			if (Floating(S.P)) { S.bHidden = true; continue; }
			for (int32 Side = 0; Side < 2; ++Side)
			{
				const FVector2D Dir = Side == 0 ? S.N : -S.N;
				float Lo = 0.0f, Hi = S.HalfWidth;
				if (!Floating(S.P + Dir * Hi)) { Lo = Hi; }
				else { for (int32 It = 0; It < 6; ++It) { const float Mid = (Lo + Hi) * 0.5f; if (Floating(S.P + Dir * Mid)) { Hi = Mid; } else { Lo = Mid; } } }
				(Side == 0 ? S.HalfLeft : S.HalfRight) = Lo;
			}
		}
		LineSamples.Add(MoveTemp(Samples));
	}

	// --- 4. 水面带、水帘、白沫 -----------------------------------------------
	TArray<FVector> RV, FV, OV;
	TArray<int32> RT, FT, OT;
	TArray<FVector> RN, FN, ON;
	TArray<FVector2D> RUV, FUV0, FUV1, OUV0, OUV1;
	int32 FallCount = 0;
	auto AddFoamDisc = [&](const FVector2D& C, float Z, float Radius)
	{
		const int32 Base = OV.Num();
		OV.Add(FVector(C, Z + ZLift)); ON.Add(FVector::UpVector); OUV0.Add(FVector2D::ZeroVector); OUV1.Add(FVector2D(Radius, 0.0f));
		constexpr int32 Seg = 16;
		for (int32 I = 0; I < Seg; ++I)
		{
			const float A = 2.0f * PI * I / Seg;
			const FVector2D O(FMath::Cos(A) * Radius, FMath::Sin(A) * Radius);
			OV.Add(FVector(C + O, Z + ZLift)); ON.Add(FVector::UpVector); OUV0.Add(O); OUV1.Add(FVector2D(Radius, 0.0f));
		}
		for (int32 I = 0; I < Seg; ++I) { OT.Add(Base); OT.Add(Base + 1 + (I + 1) % Seg); OT.Add(Base + 1 + I); }
	};
	// 低模白沫球：一个二十面体（UV1.y = 1 → 白沫材质整块白）
	auto AddPuff = [&](const FVector& C, float Radius)
	{
		static const float G = 1.618034f;
		static const FVector Ico[12] = { {-1, G, 0}, {1, G, 0}, {-1, -G, 0}, {1, -G, 0}, {0, -1, G}, {0, 1, G}, {0, -1, -G}, {0, 1, -G}, {G, 0, -1}, {G, 0, 1}, {-G, 0, -1}, {-G, 0, 1} };
		static const int32 Faces[60] = { 0,11,5, 0,5,1, 0,1,7, 0,7,10, 0,10,11, 1,5,9, 5,11,4, 11,10,2, 10,7,6, 7,1,8, 3,9,4, 3,4,2, 3,2,6, 3,6,8, 3,8,9, 4,9,5, 2,4,11, 6,2,10, 8,6,7, 9,8,1 };
		for (int32 F = 0; F < 20; ++F)
		{
			const FVector A = Ico[Faces[F * 3]].GetSafeNormal(), B = Ico[Faces[F * 3 + 1]].GetSafeNormal(), Cc = Ico[Faces[F * 3 + 2]].GetSafeNormal();
			const FVector Nrm = ((A + B + Cc) / 3.0f).GetSafeNormal();
			const int32 Base = OV.Num();
			for (const FVector& P : { A, B, Cc }) { OV.Add(C + P * Radius); ON.Add(Nrm); OUV0.Add(FVector2D::ZeroVector); OUV1.Add(FVector2D(1.0f, 1.0f)); }
			OT.Add(Base); OT.Add(Base + 2); OT.Add(Base + 1);
		}
	};
	struct FLip { FVector2D X; FVector2D T; float Half; };
	FString FallWhere;
	// 水帘：贴在崖边（海岸线）那条格边上，宽 = 水带在这条边上占的那一段；冲出崖边再往下落（离崖面 ∝ √落下的高度），越往下散开一点
	auto AddFall = [&](const FRiverSample& A, const FRiverSample& B, float HiZ, float LoZ) -> FLip
	{
		const int32 T1 = LocalPointToTile(A.P.X, A.P.Y), T2 = LocalPointToTile(B.P.X, B.P.Y);
		const FVector2D F = B.P - A.P;
		const float FL = FMath::Max(F.Size(), 1e-3f);
		const float Hw = (A.HalfWidth + B.HalfWidth) * 0.5f;
		FVector2D X = (A.P + B.P) * 0.5, T = A.N, Out = F / FL;
		float Half = Hw;
		int32 Edge = INDEX_NONE;
		if (T1 != INDEX_NONE && T2 != INDEX_NONE)
		{
			for (int32 E = 0; E < 6; ++E) { if (Grid.GetNeighbor(T1, GetEdgeDirection(E)) == T2) { Edge = E; } }
		}
		if (Edge != INDEX_NONE)
		{
			const FVector2D C1 = CenterOf(T1), EA = C1 + CornerOffsets[Edge], EB = C1 + CornerOffsets[(Edge + 1) % 6];
			T = (EB - EA).GetSafeNormal();
			const float Den = F.X * T.Y - F.Y * T.X;   // 线段 A→B 与格边所在直线的交点
			if (FMath::Abs(Den) > 1e-6f) { const float S = ((EA.X - A.P.X) * T.Y - (EA.Y - A.P.Y) * T.X) / Den; X = A.P + F * S; }
			Half = FMath::Min(Hw / FMath::Max(FMath::Abs(T.X * F.Y - T.Y * F.X) / FL, 0.4f), Hw * 2.5f);
			Out = (CenterOf(T2) - C1).GetSafeNormal();
		}
		if (FVector2D::DotProduct(T, A.N) < 0.0f) { T = -T; }   // 与河面的左右同向，接缝那一排不扭
		const float Drop = HiZ - LoZ, Reach = FMath::Min(24.0f, 4.0f + Drop * 0.16f);
		constexpr int32 Rows = 12, Cols = 6;
		const int32 Base = FV.Num();
		for (int32 J = 0; J <= Rows; ++J)
		{
			const float Fr = float(J) / Rows, Off = 0.4f + Reach * FMath::Sqrt(Fr), Spread = 1.0f + 0.18f * Fr;
			for (int32 I = 0; I <= Cols; ++I)
			{
				const float G = float(I) / Cols * 2.0f - 1.0f;
				FV.Add(FVector(X + Out * Off + T * (G * Half * Spread), HiZ - Drop * Fr + ZLift));
				FN.Add(FVector(Out, 0.0));
				FUV0.Add(FVector2D(float(I) / Cols, Fr));
				FUV1.Add(FVector2D(Drop * Fr + Reach * FMath::Sqrt(Fr), 0.0f));
			}
		}
		for (int32 J = 0; J < Rows; ++J)
		{
			for (int32 I = 0; I < Cols; ++I)
			{
				const int32 P = Base + J * (Cols + 1) + I, Q = P + Cols + 1;
				FT.Append({ P, Q, P + 1, P + 1, Q, Q + 1 });
			}
		}
		// 崖脚落水处一大块白沫 + 几团白沫球；崖顶翻边处一小块
		const FVector2D Land = X + Out * (0.4f + Reach);
		AddFoamDisc(Land, LoZ + 1.0f, Half * 1.6f);
		AddFoamDisc(X - Out * 6.0f, HiZ + 0.6f, Half * 0.9f);
		for (int32 K = 0; K < 7; ++K)
		{
			const float Ang = RiverHash(FallCount * 7 + K, 3) * 2.0f * PI, Rad = Half * (0.2f + 0.9f * RiverHash(FallCount * 7 + K, 4));
			const float Sc = Half * (0.28f + 0.22f * RiverHash(FallCount * 7 + K, 6));
			AddPuff(FVector(Land + FVector2D(FMath::Cos(Ang), FMath::Sin(Ang)) * Rad, LoZ - Sc * 0.35f + ZLift), Sc);
		}
		++FallCount;
		// 截近景用：报几处跌水的格（XW.Look.Goto <列> <行>），优先地图中部
		if (T1 != INDEX_NONE && FallWhere.Len() < 60 && T1 / MapW >= MapH / 4 && T1 / MapW <= MapH * 3 / 4)
		{
			FallWhere += FString::Printf(TEXT(" %d,%d"), T1 % MapW, T1 / MapW);
		}
		return { X, T, Half };
	};

	int32 SampleCount = 0;
	for (const TArray<FRiverSample>& Samples : LineSamples)
	{
		float S = 0.0f;
		int32 Prev = INDEX_NONE;
		auto AddPair = [&](const FVector2D& L, const FVector2D& R, float Z)
		{
			RV.Add(FVector(L, Z + ZLift)); RV.Add(FVector(R, Z + ZLift));
			RN.Add(FVector::UpVector); RN.Add(FVector::UpVector);
			RUV.Add(FVector2D(0.0f, S / 100.0f)); RUV.Add(FVector2D(1.0f, S / 100.0f));
			return RV.Num() - 2;
		};
		auto Link = [&](int32 A, int32 B) { RT.Append({ A, A + 1, B, A + 1, B + 1, B }); };
		for (int32 I = 0; I < Samples.Num(); ++I)
		{
			const FRiverSample& P = Samples[I];
			if (I > 0) { S += FVector2D::Distance(P.P, Samples[I - 1].P); }
			if (I > 0 && FMath::Abs(P.Z - Samples[I - 1].Z) > 4.0f)
			{
				// 上游的水铺到崖边为止，下游从崖脚接上；接缝那一排落在崖边线上，和水帘顶边同一条线
				const FRiverSample& Q = Samples[I - 1];
				const FLip Lip = AddFall(Q, P, FMath::Max(P.Z, Q.Z) + 1.0f, FMath::Min(P.Z, Q.Z) + 1.0f);
				const FVector2D L = Lip.X + Lip.T * Lip.Half, R = Lip.X - Lip.T * Lip.Half;
				if (!Q.bHidden) { const int32 End = AddPair(L, R, Q.Z + 1.0f); if (Prev != INDEX_NONE) { Link(Prev, End); } }
				Prev = P.bHidden ? INDEX_NONE : AddPair(L, R, P.Z + 1.0f);
			}
			if (P.bHidden) { Prev = INDEX_NONE; continue; }
			const int32 Cur = AddPair(P.P + P.N * P.HalfLeft, P.P - P.N * P.HalfRight, P.Z + 1.0f);
			if (Prev != INDEX_NONE) { Link(Prev, Cur); }
			Prev = Cur;
			++SampleCount;
		}
	}
	{
		float MaxTri = 0.0f;
		int32 Big = 0;
		for (int32 I = 0; I + 2 < RT.Num(); I += 3)
		{
			const float L = FMath::Max3((RV[RT[I]] - RV[RT[I + 1]]).Size(), (RV[RT[I + 1]] - RV[RT[I + 2]]).Size(), (RV[RT[I]] - RV[RT[I + 2]]).Size());
			MaxTri = FMath::Max(MaxTri, L);
			if (L > 200.0f) { ++Big; if (Big <= 3) { UE_LOG(LogTemp, Warning, TEXT("[XW.Render] River big tri %d: %s %s %s"), I / 3, *RV[RT[I]].ToString(), *RV[RT[I + 1]].ToString(), *RV[RT[I + 2]].ToString()); } }
		}
		UE_LOG(LogTemp, Warning, TEXT("[XW.Render] River tris %d, longest edge %.0f, over 2 m %d"), RT.Num() / 3, MaxTri, Big);
	}
	// 两面都要：三角形的绕向随河道方向变，不按朝向剔
	for (int32 I = 0, N = RT.Num(); I < N; I += 3) { RT.Append({ RT[I], RT[I + 2], RT[I + 1] }); }
	for (int32 I = 0, N = FT.Num(); I < N; I += 3) { FT.Append({ FT[I], FT[I + 2], FT[I + 1] }); }
	for (int32 I = 0, N = OT.Num(); I < N; I += 3) { OT.Append({ OT[I], OT[I + 2], OT[I + 1] }); }

	// 河面材质：水体预设的河流深水版（MI_XWRiver_<族>，Scripts/create_xw_river_fx.py；水只有 1 厘米深也按深水上色、只在岸边起白沫），没有就用海面那个
	UMaterialInterface* RiverMat = KayKitRiverMaterial ? KayKitRiverMaterial.Get() : KayKitWaterMaterial.Get();
	if (!bXWWaterUseRiverVariant && (!KayKitRiverMaterial || KayKitRiverMaterial == KayKitWaterMaterial))
	{
		for (const FXWWaterRow& Row : GXWWaterPresets)
		{
			if (Row.Preset != XWWaterPreset) { continue; }
			const FString Name = FString::Printf(TEXT("MI_XWRiver_%s"), Row.Style);
			if (UMaterialInterface* Deep = LoadObject<UMaterialInterface>(nullptr, *FString::Printf(TEXT("/Game/XW/ArtStyle/River/%s.%s"), *Name, *Name))) { RiverMat = Deep; }
		}
	}
	if (bToonWater && ToonRiverMID) { RiverMat = ToonRiverMID; }   // 画风重做：自做卡通水（PrepareToonWater）
	if (RV.Num() > 0)
	{
		PixelRiverComponent->CreateMeshSection_LinearColor(0, RV, RT, RN, RUV, TArray<FLinearColor>(), TArray<FProcMeshTangent>(), false);
		if (RiverMat) { PixelRiverComponent->SetMaterial(0, RiverMat); }
	}
	const TArray<FVector2D> NoUV;
	if (FV.Num() > 0)
	{
		RiverFallComponent->CreateMeshSection_LinearColor(0, FV, FT, FN, FUV0, FUV1, NoUV, NoUV, TArray<FLinearColor>(), TArray<FProcMeshTangent>(), false);
		if (UMaterialInterface* Base = LoadObject<UMaterialInterface>(nullptr, TEXT("/Game/XW/ArtStyle/River/M_XWWaterfall.M_XWWaterfall")))
		{
			RiverFallMID = UMaterialInstanceDynamic::Create(Base, this);
			ApplyToonWaterLook(RiverFallMID);   // 水帘用卡通水同一套色
			RiverFallMID->SetScalarParameterValue(TEXT("Foam"), RiverFoam);
			RiverFallComponent->SetMaterial(0, RiverFallMID);
		}
	}
	if (OV.Num() > 0)
	{
		RiverFallComponent->CreateMeshSection_LinearColor(1, OV, OT, ON, OUV0, OUV1, NoUV, NoUV, TArray<FLinearColor>(), TArray<FProcMeshTangent>(), false);
		if (UMaterialInterface* Base = LoadObject<UMaterialInterface>(nullptr, TEXT("/Game/XW/ArtStyle/River/M_XWFallFoam.M_XWFallFoam")))
		{
			RiverFoamMID = UMaterialInstanceDynamic::Create(Base, this);
			RiverFallComponent->SetMaterial(1, RiverFoamMID);
		}
	}
	for (UMaterialInstanceDynamic* Mid : { RiverFallMID.Get(), RiverFoamMID.Get() })
	{
		if (!Mid) { continue; }
		Mid->SetScalarParameterValue(TEXT("HexRadius"), HexRadius);
		Mid->SetScalarParameterValue(TEXT("MapW"), MapW);
		Mid->SetScalarParameterValue(TEXT("MapH"), MapH);
	}
	if (FogComponent && FogComponent->GetFogTexture()) { ApplyRiverFxFog(FogComponent->GetFogTexture(), true); }

	// --- 5. 到河道的距离图（10 厘米一格，编码 d ∈ [−40, 87.5] 厘米 → 0 ~ 255）--------------
	RiverSdfMin = FVector2D(-HexRadius * 2.0f, -HexRadius * 2.0f);
	RiverSdfW = Align(FMath::CeilToInt((MapW * 2.0f * HalfW + HexRadius * 4.0f) / RiverSdfStep), 256);   // 宽对齐 256（上传时行距不用补齐）
	RiverSdfH = FMath::CeilToInt((MapH * 1.5f * HexRadius + HexRadius * 4.0f) / RiverSdfStep);
	RiverSdfCm.Init(1e9f, RiverSdfW * RiverSdfH);
	for (const TArray<FRiverSample>& Samples : LineSamples)
	{
		for (int32 I = 0; I + 1 < Samples.Num(); ++I)
		{
			const FRiverSample& A = Samples[I];
			const FRiverSample& B = Samples[I + 1];
			if (A.bHidden || B.bHidden) { continue; }
			const float Reach = FMath::Max(A.HalfWidth, B.HalfWidth) + 40.0f;
			const int32 X0 = FMath::Max(0, FMath::FloorToInt((FMath::Min(A.P.X, B.P.X) - Reach - RiverSdfMin.X) / RiverSdfStep));
			const int32 X1 = FMath::Min(RiverSdfW - 1, FMath::CeilToInt((FMath::Max(A.P.X, B.P.X) + Reach - RiverSdfMin.X) / RiverSdfStep));
			const int32 Y0 = FMath::Max(0, FMath::FloorToInt((FMath::Min(A.P.Y, B.P.Y) - Reach - RiverSdfMin.Y) / RiverSdfStep));
			const int32 Y1 = FMath::Min(RiverSdfH - 1, FMath::CeilToInt((FMath::Max(A.P.Y, B.P.Y) + Reach - RiverSdfMin.Y) / RiverSdfStep));
			const FVector2D D = B.P - A.P;
			const float LL = FMath::Max(float(D.SizeSquared()), 1e-4f);
			for (int32 J = Y0; J <= Y1; ++J)
			{
				for (int32 I2 = X0; I2 <= X1; ++I2)
				{
					const FVector2D Q(RiverSdfMin.X + (I2 + 0.5f) * RiverSdfStep, RiverSdfMin.Y + (J + 0.5f) * RiverSdfStep);
					const float T = FMath::Clamp(float(FVector2D::DotProduct(Q - A.P, D)) / LL, 0.0f, 1.0f);
					const float Dist = float(FVector2D::Distance(Q, A.P + D * T)) - FMath::Lerp(A.HalfWidth, B.HalfWidth, T);
					float& Cell = RiverSdfCm[J * RiverSdfW + I2];
					Cell = FMath::Min(Cell, Dist);
				}
			}
		}
	}
	TArray<uint8> Bytes;
	Bytes.SetNumUninitialized(RiverSdfCm.Num());
	// 先夹再取整：没盖到的格是 1e9，乘 2 再取整会溢出成负数、夹成 0（= 贴着河），离河远的地方全画成河床（2026-11-02 查出）
	for (int32 K = 0; K < RiverSdfCm.Num(); ++K) { Bytes[K] = static_cast<uint8>(FMath::RoundToInt(FMath::Clamp((RiverSdfCm[K] + 40.0f) * 2.0f, 0.0f, 255.0f))); }
	RiverSdfTexture = UTexture2D::CreateTransient(RiverSdfW, RiverSdfH, PF_G8);
	if (RiverSdfTexture)
	{
		RiverSdfTexture->Filter = TF_Bilinear;
		RiverSdfTexture->SRGB = false;
		RiverSdfTexture->AddressX = TA_Clamp;
		RiverSdfTexture->AddressY = TA_Clamp;
		FTexture2DMipMap& Mip = RiverSdfTexture->GetPlatformData()->Mips[0];
		void* Data = Mip.BulkData.Lock(LOCK_READ_WRITE);
		FMemory::Memcpy(Data, Bytes.GetData(), Bytes.Num());
		Mip.BulkData.Unlock();
		RiverSdfTexture->UpdateResource();
	}
	for (UMaterialInstanceDynamic* Mid : { PixelTerrainMaterial.Get(), ToonRiverMID.Get() })   // 地表画河床、卡通水的河按它分深浅、画岸边白沫
	{
		if (!Mid || !RiverSdfTexture) { continue; }
		Mid->SetTextureParameterValue(TEXT("RiverSdf"), RiverSdfTexture);
		Mid->SetVectorParameterValue(TEXT("SdfRect"), FLinearColor(RiverSdfMin.X, RiverSdfMin.Y, RiverSdfW * RiverSdfStep, 0.0f));
		Mid->SetScalarParameterValue(TEXT("SdfSizeY"), RiverSdfH * RiverSdfStep);   // 向量参数进自定义节点只有 RGB
	}
	UE_LOG(LogTemp, Log, TEXT("[XW.Render] Rivers: %d lines, %d samples, %d falls, distance map %dx%d; falls at%s"), LineSamples.Num(), SampleCount, FallCount, RiverSdfW, RiverSdfH, *FallWhere);
}

void AXWMapRenderer::FlushKayKitCustomData()
{
	// ⚠️ SetCustomDataValue 在循环里一律传 bMarkRenderStateDirty=false ——
	//    十万格 × 6 个值逐个标脏会把构建拖垮。所有实例填完后在这里统一标一次。
	for (TPair<FName, TObjectPtr<UHierarchicalInstancedStaticMeshComponent>>& Pair : KayKitLayers)
	{
		if (Pair.Value && Pair.Value->GetInstanceCount() > 0)
		{
			Pair.Value->MarkRenderStateDirty();
		}
	}
}





bool AXWMapRenderer::ApplyWaterPreset(EXWWaterPreset Preset)
{
	if (Preset == EXWWaterPreset::Custom)
	{
		return false;
	}

	for (const FXWWaterRow& Row : GXWWaterPresets)
	{
		if (Row.Preset != Preset)
		{
			continue;
		}

		UMaterialInterface* Sea = LoadObject<UMaterialInterface>(
			nullptr, *XWWaterMaterialPath(Row.Style, TEXT("")));
		if (!Sea)
		{
			UE_LOG(LogTemp, Warning,
				TEXT("[XWMapRenderer] Water preset sea material failed to load: %s"),
				*XWWaterMaterialPath(Row.Style, TEXT("")));
			return false;
		}

		// ⭐ 河流默认用**同一个**水面材质：`_River` 变体的流动条纹靠沿河 UV，
		//    而我们的河水是贴在轴对齐 Cube 上的，开了方向会乱（见面板说明）。
		UMaterialInterface* River = Sea;
		if (bXWWaterUseRiverVariant)
		{
			if (UMaterialInterface* RiverVariant = LoadObject<UMaterialInterface>(
				nullptr, *XWWaterMaterialPath(Row.Style, TEXT("_River"))))
			{
				River = RiverVariant;
			}
		}

		// ⭐ 写进面板两栏，而不是绕过它们 —— 与天空/灯光预设同一套做法。
		//    ⚠️ 不动 `KayKitSeaBedDepth`（2026-09-16 起水深独立）。
		KayKitWaterMaterial = Sea;
		KayKitRiverMaterial = River;
		return true;
	}

	UE_LOG(LogTemp, Warning, TEXT("[XWMapRenderer] Water preset not in the table"));
	return false;
}


void AXWMapRenderer::UpdateWaterSunDirection()
{
	// ⚠️⚠️ `M_StylizedWater` 的高光/闪光方向读的是**全局材质参数集合**
	//    `MPC_GlobalEnvironment` 里的 `Sun Light Direction`，**不是场景里的那盏灯**。
	//    它的默认值是 (0,0,1)（朝正天顶），素材包 demo 靠
	//    `BP_SetStylizedSunDirection` 去写它 —— 我们的关卡没人写，
	//    水面高光就永远朝天顶（2026-09-15 实测）。
	// ⭐ 这里从关卡里那盏 `DirectionalLight` 取朝向写进去，
	//    所以换 `XWLook_*` 关卡时水面高光会跟着那张关卡的太阳走。
	UWorld* World = GetWorld();
	if (!World)
	{
		return;
	}

	const ADirectionalLight* Sun = nullptr;
	for (TActorIterator<ADirectionalLight> It(World); It; ++It)
	{
		if (*It && !(*It)->IsHidden())
		{
			Sun = *It;
			break;
		}
	}
	if (!Sun)
	{
		return;   // 关卡里没有日光，保持材质自带的默认值
	}

	UMaterialParameterCollection* MPC = LoadObject<UMaterialParameterCollection>(
		nullptr, TEXT("/Game/SoStylized/Environment/MPC_GlobalEnvironment.MPC_GlobalEnvironment"));
	if (!MPC)
	{
		return;   // 没装 Stylized Water 就什么也不做
	}

	const FVector Dir = Sun->GetActorRotation().Vector();
	const FLinearColor DirColor(Dir.X, Dir.Y, Dir.Z, 0.0f);
	UKismetMaterialLibrary::SetVectorParameterValue(
		World, MPC, TEXT("Sun Light Direction"), DirColor);
	UKismetMaterialLibrary::SetVectorParameterValue(
		World, MPC, TEXT("Sun Light Rotation"), DirColor);

	// ⚠️ python 侧没有读 MPC 的接口，验证脚本只能靠这行日志。
	//    所以这里**读回**再打印，而不是打印"我刚写了什么" ——
	//    后者连参数名拼错都发现不了。
	const FLinearColor Readback = UKismetMaterialLibrary::GetVectorParameterValue(
		World, MPC, TEXT("Sun Light Direction"));
	UE_LOG(LogTemp, Warning,
		TEXT("XW_MPCSUN wrote=(%.3f,%.3f,%.3f) readback=(%.3f,%.3f,%.3f)"),
		DirColor.R, DirColor.G, DirColor.B,
		Readback.R, Readback.G, Readback.B);
}



#if WITH_EDITOR
void AXWMapRenderer::PostEditChangeProperty(FPropertyChangedEvent& PropertyChangedEvent)
{
	const FName Changed = PropertyChangedEvent.GetPropertyName();

	// ⚠️ 只在**改预设本身**时套用。否则用户手调了某一栏，下一次改任何别的参数
	//    都会被预设盖回去，调不动。
	if (Changed == GET_MEMBER_NAME_CHECKED(AXWMapRenderer, XWWaterPreset)
		|| Changed == GET_MEMBER_NAME_CHECKED(AXWMapRenderer, bXWWaterUseRiverVariant))
	{
		// ⚠️ 河流变体开关也要重套 —— 它决定河流那一栏填水面版还是 `_River` 版。
		if (ApplyWaterPreset(XWWaterPreset))
		{
			RegenerateFromStoredParams();
		}
	}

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
		UE_LOG(LogTemp, Log,
			TEXT("[XWMapRenderer] Restored %d previously hidden level actors"),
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
		UE_LOG(LogTemp, Log,
			TEXT("[XWMapRenderer] Hid %d default sky actors of the level (not deleted)"), Hidden);
	}
}

// ---------------------------------------------------------------------------
// 战争迷雾（玩家介入 E-5）
// ---------------------------------------------------------------------------

void AXWMapRenderer::UpdateTerrainDistrictsAndSeason(const FXWWorld& InWorld)
{
	if (!PixelTerrainMaterial || LastMapWidth <= 0 || LastMapHeight <= 0) { return; }
	const int32 W = LastMapWidth, H = LastMapHeight;
	if (!DistrictInfoTexture || DistrictInfoTexture->GetSizeX() != W || DistrictInfoTexture->GetSizeY() != H)
	{
		DistrictInfoTexture = UTexture2D::CreateTransient(W, H, PF_B8G8R8A8);
		if (!DistrictInfoTexture) { return; }
		DistrictInfoTexture->Filter = TF_Nearest;
		DistrictInfoTexture->SRGB = false;
		DistrictInfoTexture->AddressX = TA_Wrap;
		DistrictInfoTexture->AddressY = TA_Clamp;
		DistrictInfoTexture->UpdateResource();
	}
	TArray<FColor> Pixels;
	Pixels.Init(FColor(0, 0, 0, 0), W * H);
	TArray<FDistrictHandle> Districts;
	InWorld.GetDistricts().GetAllDistricts(Districts);
	for (FDistrictHandle Handle : Districts)
	{
		const FDistrict* D = InWorld.GetDistricts().Find(Handle);
		if (D && Pixels.IsValidIndex(D->TileIndex)) { Pixels[D->TileIndex].R = 255; }
	}
	{
		TArray<FCityHandle> CenterCities;   // 城心不再记楼格（2.0 落地 B5），照样铺土
		InWorld.GetCities().GetAllCities(CenterCities);
		for (FCityHandle Handle : CenterCities)
		{
			const FCity* C = InWorld.GetCities().Find(Handle);
			if (C && Pixels.IsValidIndex(C->CenterTile)) { Pixels[C->CenterTile].R = 255; }
		}
	}
	// 领土边界（画风重做「甲 · 染边」）：G = 归哪个文明的配色 + 1，B = 六条边里哪几条是边界（位序 EHexDirection，同格子信息图的临水边）。
	// 边界 = 邻格是图边、无主或别的文明（同文明的城之间不画，同原来的色条）
	const bool bBorderOn = bShowBorderHighlights && bPaintedBorder;
	if (bBorderOn)
	{
		TArray<int32> CivOf;
		CivOf.Init(INDEX_NONE, W * H);
		TArray<FCityHandle> Cities;
		InWorld.GetCities().GetAllCities(Cities);
		for (FCityHandle Handle : Cities)
		{
			const FCity* City = InWorld.GetCities().Find(Handle);
			if (!City) { continue; }
			const int32 Civ = City->Civilization.IsSet() ? City->Civilization.Index : 0;
			for (int32 Tile : City->OwnedTiles) { if (CivOf.IsValidIndex(Tile)) { CivOf[Tile] = Civ; } }
		}
		const FHexGrid Grid = InWorld.GetMap().GetMainGrid();   // 只画大地图（B8c / B2-7）
		for (int32 Index = 0; Index < CivOf.Num(); ++Index)
		{
			if (CivOf[Index] == INDEX_NONE) { continue; }
			uint8 Bits = 0;
			for (int32 Dir = 0; Dir < 6; ++Dir)
			{
				const int32 Nb = Grid.GetNeighbor(Index, static_cast<EHexDirection>(Dir));
				if (Nb == INDEX_NONE || CivOf[Nb] != CivOf[Index]) { Bits |= uint8(1u << Dir); }
			}
			Pixels[Index].G = uint8((CivOf[Index] % 4 + 4) % 4 + 1);
			Pixels[Index].B = Bits;
		}
	}
	// 每次刷新整张上传（一格一像素，几十 KB）；Region 交给渲染线程后释放
	FUpdateTextureRegion2D* Region = new FUpdateTextureRegion2D(0, 0, 0, 0, W, H);
	TArray<FColor>* Data = new TArray<FColor>(MoveTemp(Pixels));
	DistrictInfoTexture->UpdateTextureRegions(0, 1, Region, W * sizeof(FColor), sizeof(FColor), reinterpret_cast<uint8*>(Data->GetData()),
		[Data](uint8*, const FUpdateTextureRegion2D* R) { delete Data; delete R; });
	for (UMaterialInstanceDynamic* Mid : { PixelTerrainMaterial.Get(), ToonSeaMID.Get() })   // 海里有主的格也画边界
	{
		if (!Mid) { continue; }
		Mid->SetTextureParameterValue(TEXT("DistrictInfo"), DistrictInfoTexture);
		Mid->SetScalarParameterValue(TEXT("BorderOn"), bBorderOn ? 1.0f : 0.0f);
		for (int32 I = 0; I < 4; ++I) { Mid->SetVectorParameterValue(*FString::Printf(TEXT("CivCol%d"), I), FLinearColor::FromSRGBColor(GetCityColorRGB(I))); }
	}
	// 季节：一回合一季（总纲「四季一岁」，4 回合一年）：0 春 · 1 夏 · 2 秋 · 3 冬
	PixelTerrainMaterial->SetScalarParameterValue(TEXT("Season"), (float)(FMath::Max(0, InWorld.GetCurrentTurn()) % 4));
}

void AXWMapRenderer::RefreshFog(const FXWWorld& InWorld, FCivilizationHandle Viewer)
{
	const int32 TileCount = TileTopZCache.Num();
	if (!FogComponent || LastMapWidth <= 0 || TileCount != LastMapWidth * LastMapHeight) { return; }
	const FCivilizationKnowledge* Knowledge = Viewer.IsSet() ? InWorld.GetKnowledge(Viewer) : nullptr;

	// 迷雾图、后处理、云海都在 FogComponent（迷雾 F-1 / F-2b）；换了观察文明、刚建完图就直接到位
	FogComponent->SetMapGeometry(LastMapWidth, LastMapHeight, HexRadius, TileTopZCache);
	FogComponent->SetKnowledge(Knowledge, bFogSnapNext || Viewer != LastFogViewer);
	bFogSnapNext = false;
	LastFogViewer = Viewer;

	// 深渊（画风重做）：地表材质按迷雾图把没见过的格子挖空，见过的边缘补落下去的崖壁
	if (PixelTerrainMaterial)
	{
		PixelTerrainMaterial->SetTextureParameterValue(TEXT("FogInfo"), FogComponent->GetFogTexture());
		PixelTerrainMaterial->SetScalarParameterValue(TEXT("FogOn"), Knowledge && FogComponent->GetFogTexture() ? 1.0f : 0.0f);
	}
	ApplyRiverFxFog(FogComponent->GetFogTexture(), Knowledge && FogComponent->GetFogTexture());
	RebuildAbyssSkirt(InWorld, Knowledge);
}

void AXWMapRenderer::ApplyRiverFxFog(const UTexture* FogTex, bool bFogOn)
{
	for (UMaterialInstanceDynamic* Mid : { RiverFallMID.Get(), RiverFoamMID.Get(), ToonSeaMID.Get(), ToonRiverMID.Get() })
	{
		if (!Mid) { continue; }
		if (FogTex) { Mid->SetTextureParameterValue(TEXT("FogInfo"), const_cast<UTexture*>(FogTex)); }
		Mid->SetScalarParameterValue(TEXT("FogOn"), bFogOn ? 1.0f : 0.0f);
	}
}

void AXWMapRenderer::ApplyToonWaterLook(UMaterialInstanceDynamic* Mid) const
{
	if (!Mid) { return; }
	// 四档色（浅 → 深）+ 白沫色，sRGB；同样张 style_water.html 的 PALETTES
	static const TCHAR* const Palettes[3][5] =
	{
		{ TEXT("8fe0cf"), TEXT("4fb8b0"), TEXT("2c8a95"), TEXT("1d5a72"), TEXT("f4fbf6") },   // 青绿
		{ TEXT("7cc4d6"), TEXT("3f8fb0"), TEXT("24618a"), TEXT("173a5c"), TEXT("eef6fb") },   // 墨蓝
		{ TEXT("d9897a"), TEXT("a8484a"), TEXT("7a2633"), TEXT("4a1424"), TEXT("f6e6dc") },   // 血潮
	};
	static const TCHAR* const Names[5] = { TEXT("C0"), TEXT("C1"), TEXT("C2"), TEXT("C3"), TEXT("FoamCol") };
	const int32 P = FMath::Clamp(ToonWaterPalette, 0, 2);
	for (int32 I = 0; I < 5; ++I) { Mid->SetVectorParameterValue(Names[I], FLinearColor::FromSRGBColor(FColor::FromHex(Palettes[P][I]))); }
	Mid->SetScalarParameterValue(TEXT("Foam"), ToonWaterFoam);
	Mid->SetScalarParameterValue(TEXT("Rings"), ToonWaterRings);
	Mid->SetScalarParameterValue(TEXT("Streak"), ToonWaterStreak);
}

void AXWMapRenderer::PrepareToonWater(const FWorldGenResult& Result)
{
	UMaterialInterface* Base = LoadObject<UMaterialInterface>(nullptr, TEXT("/Game/XW/ArtStyle/River/M_XWToonWater.M_XWToonWater"));
	if (!Base)
	{
		UE_LOG(LogTemp, Warning, TEXT("[XW.Render] Toon water material missing, falling back to the stylized water pack"));
		ToonSeaMID = ToonRiverMID = nullptr;
		return;
	}
	const FHexGrid Grid = Result.Map.GetMainGrid();   // 只画大地图（隐藏带子不画，2.0 落地 B8c / B2-7）
	const int32 MapW = Grid.GetWidth();
	const int32 MapH = Grid.GetHeight();
	const int32 TileCount = Grid.GetTileCount();
	ToonSeaMID = UMaterialInstanceDynamic::Create(Base, this);
	ToonRiverMID = UMaterialInstanceDynamic::Create(Base, this);
	for (UMaterialInstanceDynamic* Mid : { ToonSeaMID.Get(), ToonRiverMID.Get() })
	{
		ApplyToonWaterLook(Mid);
		// 材质按世界坐标算：换回渲染器的局部坐标（同迷雾后处理的 MapOrigin / MapScale）
		Mid->SetVectorParameterValue(TEXT("MapOrigin"), FLinearColor(GetActorLocation()));
		Mid->SetScalarParameterValue(TEXT("MapScale"), FMath::Max(GetActorScale3D().X, KINDA_SMALL_NUMBER));
		Mid->SetScalarParameterValue(TEXT("HexRadius"), HexRadius);
		Mid->SetScalarParameterValue(TEXT("MapW"), MapW);
		Mid->SetScalarParameterValue(TEXT("MapH"), MapH);
	}
	ToonSeaMID->SetScalarParameterValue(TEXT("IsSea"), 1.0f);
	ToonRiverMID->SetScalarParameterValue(TEXT("IsSea"), 0.0f);

	// --- 到海岸的距离图：水格与陆格的公共边当海岸线，每条边往外盖 130 厘米（海面的色带、浪圈都在这以内）----
	const float HalfW = FMath::Sqrt(3.0f) * HexRadius * 0.5f;
	const FVector2D CornerOffsets[6] =
	{
		FVector2D(0.0, -HexRadius), FVector2D(HalfW, -HexRadius * 0.5), FVector2D(HalfW, HexRadius * 0.5),
		FVector2D(0.0, HexRadius), FVector2D(-HalfW, HexRadius * 0.5), FVector2D(-HalfW, -HexRadius * 0.5),
	};
	const float Step = RiverSdfStep;
	const float Reach = 130.0f;
	const FVector2D Min(-HexRadius * 2.0f, -HexRadius * 2.0f);
	const int32 W = Align(FMath::CeilToInt((MapW * 2.0f * HalfW + HexRadius * 4.0f) / Step), 256);   // 宽对齐 256，同河的距离图
	const int32 H = FMath::CeilToInt((MapH * 1.5f * HexRadius + HexRadius * 4.0f) / Step);
	TArray<float> Dist;
	Dist.Init(1e9f, W * H);
	int32 CoastEdges = 0;
	for (int32 Index = 0; Index < TileCount; ++Index)
	{
		if (!Result.Map.GetTile(Index).IsWater()) { continue; }
		const FVector Centre = GetTileWorldLocation(Index, MapW, MapH);
		const FVector2D C(Centre.X, Centre.Y);
		for (int32 E = 0; E < 6; ++E)
		{
			const int32 Nb = Grid.GetNeighbor(Index, GetEdgeDirection(E));
			if (Nb == INDEX_NONE || Result.Map.GetTile(Nb).IsWater()) { continue; }
			++CoastEdges;
			const FVector2D A = C + CornerOffsets[E], B = C + CornerOffsets[(E + 1) % 6];
			const FVector2D D = B - A;
			const float LL = FMath::Max(float(D.SizeSquared()), 1.0f);
			const int32 X0 = FMath::Max(0, FMath::FloorToInt((FMath::Min(A.X, B.X) - Reach - Min.X) / Step));
			const int32 X1 = FMath::Min(W - 1, FMath::CeilToInt((FMath::Max(A.X, B.X) + Reach - Min.X) / Step));
			const int32 Y0 = FMath::Max(0, FMath::FloorToInt((FMath::Min(A.Y, B.Y) - Reach - Min.Y) / Step));
			const int32 Y1 = FMath::Min(H - 1, FMath::CeilToInt((FMath::Max(A.Y, B.Y) + Reach - Min.Y) / Step));
			for (int32 J = Y0; J <= Y1; ++J)
			{
				for (int32 I = X0; I <= X1; ++I)
				{
					const FVector2D Q(Min.X + (I + 0.5f) * Step, Min.Y + (J + 0.5f) * Step);
					const float T = FMath::Clamp(float(FVector2D::DotProduct(Q - A, D)) / LL, 0.0f, 1.0f);
					float& Cell = Dist[J * W + I];
					Cell = FMath::Min(Cell, float(FVector2D::Distance(Q, A + D * T)));
				}
			}
		}
	}
	TArray<uint8> Bytes;
	Bytes.SetNumUninitialized(Dist.Num());
	for (int32 K = 0; K < Dist.Num(); ++K) { Bytes[K] = static_cast<uint8>(FMath::RoundToInt(FMath::Clamp(Dist[K] * 2.0f, 0.0f, 255.0f))); }   // 先夹再取整，同河的距离图
	CoastSdfTexture = UTexture2D::CreateTransient(W, H, PF_G8);
	if (CoastSdfTexture)
	{
		CoastSdfTexture->Filter = TF_Bilinear;
		CoastSdfTexture->SRGB = false;
		CoastSdfTexture->AddressX = TA_Clamp;
		CoastSdfTexture->AddressY = TA_Clamp;
		FTexture2DMipMap& Mip = CoastSdfTexture->GetPlatformData()->Mips[0];
		void* Data = Mip.BulkData.Lock(LOCK_READ_WRITE);
		FMemory::Memcpy(Data, Bytes.GetData(), Bytes.Num());
		Mip.BulkData.Unlock();
		CoastSdfTexture->UpdateResource();
		ToonSeaMID->SetTextureParameterValue(TEXT("CoastSdf"), CoastSdfTexture);
		ToonSeaMID->SetVectorParameterValue(TEXT("CoastRect"), FLinearColor(Min.X, Min.Y, W * Step, 0.0f));
		ToonSeaMID->SetScalarParameterValue(TEXT("CoastSizeY"), H * Step);
	}
	if (FogComponent && FogComponent->GetFogTexture()) { ApplyRiverFxFog(FogComponent->GetFogTexture(), true); }
	UE_LOG(LogTemp, Log, TEXT("[XW.Render] Toon water: palette %d, %d coast edges, coast map %dx%d"), ToonWaterPalette, CoastEdges, W, H);
}

void AXWMapRenderer::RebuildAbyssSkirt(const FXWWorld& InWorld, const FCivilizationKnowledge* Knowledge)
{
	if (!AbyssSkirtComponent) { return; }
	const int32 TileCount = TileTopZCache.Num();
	TArray<uint8> Explored;
	Explored.SetNumZeroed(TileCount);
	if (Knowledge) { for (int32 I = 0; I < TileCount; ++I) { Explored[I] = Knowledge->IsExplored(I) ? 1 : 0; } }
	if (Explored == AbyssExploredCache && AbyssSkirtComponent->GetNumSections() > 0) { return; }
	AbyssExploredCache = Explored;
	AbyssSkirtComponent->ClearAllMeshSections();
	if (!Knowledge) { return; }

	// 每条朝外的格边一面墙：顶上一窄条草沿色 → 土 → 暗紫 → 深渊色，落到格顶下 1200 厘米（同 Scripts/three/style_abyss.html 的崖壁）
	const FHexGrid Grid = InWorld.GetMap().GetMainGrid();   // 只画大地图（B8c / B2-7）
	const float Apothem = HexRadius * 0.8660254f;
	const FLinearColor Lip = FLinearColor::FromSRGBColor(FColor(0x4a, 0x5a, 0x34)), Soil = FLinearColor::FromSRGBColor(FColor(0x5a, 0x3c, 0x33)),
		Deep = FLinearColor::FromSRGBColor(FColor(0x2a, 0x14, 0x38)), Void = FLinearColor::FromSRGBColor(FColor(0x0e, 0x0a, 0x12));
	const float Ys[4] = { 0.0f, -8.0f, -160.0f, -1200.0f };
	const FLinearColor Cs[4] = { Lip, Soil, Soil * 0.55f, Void };
	TArray<FVector> Verts; TArray<int32> Tris; TArray<FVector> Normals; TArray<FVector2D> UV; TArray<FLinearColor> Colors;
	for (int32 T = 0; T < TileCount; ++T)
	{
		if (!Explored[T]) { continue; }
		const FVector C = GetTileWorldLocation(T, LastMapWidth, LastMapHeight);
		const float Top = TileTopZCache[T];
		for (int32 D = 0; D < 6; ++D)
		{
			const int32 Nb = Grid.GetNeighbor(T, static_cast<EHexDirection>(D));
			if (Nb != INDEX_NONE && Explored.IsValidIndex(Nb) && Explored[Nb]) { continue; }
			const float Rad = FMath::DegreesToRadians(-60.0f * D);   // 同 DirOf：朝邻格的方向
			const FVector2D Dir(FMath::Cos(Rad), FMath::Sin(Rad)), Perp(-Dir.Y, Dir.X);
			const FVector2D Mid = FVector2D(C.X, C.Y) + Dir * (Apothem + 0.5f);
			const FVector2D A = Mid + Perp * (HexRadius * 0.5f), B = Mid - Perp * (HexRadius * 0.5f);
			const FVector N(Dir.X, Dir.Y, 0.0f);
			for (int32 K = 0; K < 3; ++K)
			{
				const int32 Base = Verts.Num();
				Verts.Add(FVector(A.X, A.Y, Top + Ys[K])); Verts.Add(FVector(B.X, B.Y, Top + Ys[K]));
				Verts.Add(FVector(A.X, A.Y, Top + Ys[K + 1])); Verts.Add(FVector(B.X, B.Y, Top + Ys[K + 1]));
				Colors.Add(Cs[K]); Colors.Add(Cs[K]); Colors.Add(Cs[K + 1]); Colors.Add(Cs[K + 1]);
				for (int32 V = 0; V < 4; ++V) { Normals.Add(N); UV.Add(FVector2D::ZeroVector); }
				Tris.Append({ Base, Base + 2, Base + 1, Base + 1, Base + 2, Base + 3, Base, Base + 1, Base + 2, Base + 1, Base + 3, Base + 2 });   // 两面都画
			}
		}
	}
	if (Verts.Num() == 0) { return; }
	AbyssSkirtComponent->CreateMeshSection_LinearColor(0, Verts, Tris, Normals, UV, Colors, TArray<FProcMeshTangent>(), false);
	if (UMaterialInterface* Mat = LoadObject<UMaterialInterface>(nullptr, TEXT("/Game/XW/Prim/Materials/M_XWPrimVC.M_XWPrimVC"))) { AbyssSkirtComponent->SetMaterial(0, Mat); }
	UE_LOG(LogTemp, Log, TEXT("[XW.Abyss] Skirt rebuilt: %d edge walls"), Verts.Num() / 12);
}


// ============================================================================
// 效果层（地图美术重做 R-8）：照 ModelFX.json 给摆下去的模型配灯、粒子、雾、特殊着色面；点格子时反应
// ============================================================================
//
//   ⭐ 不用 Niagara：粒子 = Prim_FX_Quad 的实例（一颗一个），材质里转向镜头、轨迹在世界位置偏移里按时间算、圆形柔边；
//      雾与着色面 = Prim_FX_Disc 的实例。实例数据的排法见 Scripts/import_prim_fx.py，改一处要两处一起改。
//   ⚠️ 层名：标记组的层以 District_ 开头，RefreshMarkers 清 District_* 时一起清掉实例。

namespace
{
	const TCHAR* const FXParticleMesh = TEXT("/Game/XW/Prim/Meshes/Prim_FX_Quad.Prim_FX_Quad");
	const TCHAR* const FXDiscMesh = TEXT("/Game/XW/Prim/Meshes/Prim_FX_Disc.Prim_FX_Disc");
	const TCHAR* const FXMaterials[3] =
	{
		TEXT("/Game/XW/Prim/Materials/M_XWPrimFX_ParticleAdd.M_XWPrimFX_ParticleAdd"),
		TEXT("/Game/XW/Prim/Materials/M_XWPrimFX_ParticleAlpha.M_XWPrimFX_ParticleAlpha"),
		TEXT("/Game/XW/Prim/Materials/M_XWPrimFX_Surface.M_XWPrimFX_Surface"),
	};
	constexpr int32 FXParticleFloats = 15;
	constexpr int32 FXSurfaceFloats = 10;
	constexpr int32 FXMistMode = 7;
	constexpr float FXBurstSeconds = 3.0f;

	bool IsPrimMesh(const UStaticMesh* Mesh)
	{
		return Mesh && Mesh->GetPathName().StartsWith(TEXT("/Game/XW/Prim/"));
	}
}

UHierarchicalInstancedStaticMeshComponent* AXWMapRenderer::GetFXLayer(int32 Set, int32 Which)
{
	static const TCHAR* const Prefix[3] = { TEXT("FX_"), TEXT("District_FX_"), TEXT("FXB_") };
	static const TCHAR* const Suffix[3] = { TEXT("Add"), TEXT("Alpha"), TEXT("Surface") };
	const FName Key(*FString::Printf(TEXT("%s%s"), Prefix[FMath::Clamp(Set, 0, 2)], Suffix[FMath::Clamp(Which, 0, 2)]));
	const bool bNew = !KayKitLayers.Contains(Key);
	UStaticMesh* Mesh = LoadObject<UStaticMesh>(nullptr, Which == 2 ? FXDiscMesh : FXParticleMesh);
	UMaterialInterface* Material = LoadObject<UMaterialInterface>(nullptr, FXMaterials[FMath::Clamp(Which, 0, 2)]);
	if (!Mesh || !Material)
	{
		static bool bWarned = false;
		if (!bWarned) { bWarned = true; UE_LOG(LogTemp, Warning, TEXT("[XW.Render] FX mesh or material missing; run Scripts/import_prim_fx.py (models will have no particles)")); }
		return nullptr;
	}
	UHierarchicalInstancedStaticMeshComponent* Layer = GetOrCreateKayKitLayer(Key, Mesh, Material);
	if (Layer && bNew)
	{
		Layer->SetNumCustomDataFloats(Which == 2 ? FXSurfaceFloats : FXParticleFloats);
		Layer->SetCastShadow(false);
		Layer->SetVisibility(Set != 1 || bDistrictMarkersVisible);
	}
	return Layer;
}

void AXWMapRenderer::AddFXParticles(const FXWModelFXItem& Item, const FTransform& Xf, const TArray<int32>& Tiles, int32 Set, float ClickTime, uint32 RandSeed)
{
	UHierarchicalInstancedStaticMeshComponent* Layer = GetFXLayer(Set, Item.IsAdditive() ? 0 : 1);
	if (!Layer || Item.Count <= 0) { return; }
	const float S = (float)Xf.GetScale3D().X;
	const FVector Origin = Xf.TransformPosition(XWModelFX::ToUE(Item.Pos));
	// 实例缩放只用来撑大包围盒（粒子会飘离发射点，面片本身 2 厘米），材质里抵掉；面片大小走实例数据 13，烟、蒸汽越飘越大在材质里算
	const float BoundsScale = FMath::Max3(Item.Radius, Item.Height, 10.0f) * S;
	FRandomStream Rand((int32)RandSeed);
	TArray<float> Data;
	Data.SetNumZeroed(FXParticleFloats);
	for (int32 I = 0; I < Item.Count; ++I)
	{
		const float Half = Item.Size * FXParticleScale * (0.6f + Rand.FRand() * 0.8f) * S;
		const int32 Id = Layer->AddInstance(FTransform(FRotator::ZeroRotator, Origin, FVector(BoundsScale)));
		if (Id == INDEX_NONE) { continue; }
		Data[0] = (float)Item.Kind;
		Data[1] = Rand.FRand();
		Data[2] = Item.Radius * S;
		Data[3] = Item.Height * S;
		Data[4] = Item.Speed;
		Data[5] = Item.bBurstOnly ? 1.0f : 0.0f;
		Data[6] = ClickTime;
		Data[7] = Item.Color.R; Data[8] = Item.Color.G; Data[9] = Item.Color.B;
		Data[10] = Item.Color2.R; Data[11] = Item.Color2.G; Data[12] = Item.Color2.B;
		Data[13] = Half;
		Data[14] = BoundsScale;
		Layer->SetCustomData(Id, Data, false);
		if (Set < 2)
		{
			for (int32 T : Tiles) { ReactByTile[Set].Add(T, { Layer, Id, 6, true }); }
		}
	}
	Layer->MarkRenderStateDirty();
}

void AXWMapRenderer::SpawnModelFX(UStaticMesh* Mesh, UInstancedStaticMeshComponent* Layer, int32 InstanceId, const FTransform& Xf, const TArray<int32>& Tiles, int32 Set)
{
	if (!Mesh || Tiles.Num() == 0) { return; }
	Set = FMath::Clamp(Set, 0, 1);
	// 模型本身：点格时写点击时刻（实例数据 3）。⚠️ 只登记 Prim 模型 —— KayKit 的地形 / 装饰材质把实例数据 0~6 当河道边用
	if (Layer && InstanceId != INDEX_NONE && IsPrimMesh(Mesh))
	{
		if (Layer->NumCustomDataFloats < 4) { Layer->SetNumCustomDataFloats(4); }
		for (int32 T : Tiles) { ReactByTile[Set].Add(T, { Layer, InstanceId, 3, false }); }
	}
	const FXWModelFX* FX = XWModelFX::Find(Mesh->GetFName());
	if (!FX) { return; }

	const FBoxSphereBounds B = Mesh->GetBounds();
	FXWPlacedFX Placed;
	Placed.FX = FX;
	Placed.Xf = Xf;
	Placed.Top = GetActorTransform().TransformPosition(Xf.TransformPosition(FVector(B.Origin.X, B.Origin.Y, B.Origin.Z + B.BoxExtent.Z)));
	for (int32 T : Tiles) { PlacedFXByTile[Set].Add(T, Placed); }

	const float S = (float)Xf.GetScale3D().X;
	const uint32 Base = (uint32)Tiles[0] * 2654435761u ^ (uint32)GetTypeHash(Mesh->GetFName()) ^ (uint32)InstanceId * 40503u;
	for (int32 Index = 0; Index < FX->Items.Num(); ++Index)
	{
		const FXWModelFXItem& Item = FX->Items[Index];
		switch (Item.Type)
		{
		case EXWModelFXType::Particles:
			if (!Item.bBurstOnly) { AddFXParticles(Item, Xf, Tiles, Set, -1000.0f, Base + Index * 7919u); }   // 只在点击时出现的，点了再加（ReactTile）
			break;
		case EXWModelFXType::Mist:
		case EXWModelFXType::Surface:
		{
			UHierarchicalInstancedStaticMeshComponent* Surf = GetFXLayer(Set, 2);
			if (!Surf) { break; }
			const bool bMist = Item.Type == EXWModelFXType::Mist;
			const float R = (bMist ? Item.Outer : Item.Radius) * S;
			const FVector At = Xf.TransformPosition(XWModelFX::ToUE(Item.Pos));
			const int32 Id = Surf->AddInstance(FTransform(Xf.GetRotation(), At, FVector(R / 100.0f, R / 100.0f, 1.0f)));
			if (Id == INDEX_NONE) { break; }
			TArray<float> Data;
			Data.SetNumZeroed(FXSurfaceFloats);
			Data[0] = bMist ? (float)FXMistMode : (float)Item.Shader;
			Data[1] = -1000.0f;
			Data[2] = Item.Color.R; Data[3] = Item.Color.G; Data[4] = Item.Color.B;
			Data[5] = Item.Color2.R; Data[6] = Item.Color2.G; Data[7] = Item.Color2.B;
			Data[8] = bMist && Item.Outer > 0.0f ? Item.Inner / Item.Outer : 0.0f;
			Data[9] = bMist ? Item.Opacity : 1.0f;
			Surf->SetCustomData(Id, Data, true);
			for (int32 T : Tiles) { ReactByTile[Set].Add(T, { Surf, Id, 1, true }); }
			break;
		}
		case EXWModelFXType::Light:
		{
			// ⚠️ 装饰（Set 0 里不是天然神迹的）不点灯：一片林子上百盏灯撑不住
			if (FXLights.Num() >= FXLightLimit || (Set == 0 && FX->React != TEXT("wonder"))) { break; }
			UPointLightComponent* Light = NewObject<UPointLightComponent>(this);
			if (!Light) { break; }
			Light->SetMobility(EComponentMobility::Movable);
			Light->SetupAttachment(RootComponent);
			Light->SetRelativeLocation(Xf.TransformPosition(XWModelFX::ToUE(Item.Pos)));
			Light->SetIntensityUnits(ELightUnits::Candelas);
			Light->SetIntensity(Item.Intensity * FXLightScale);
			Light->SetLightColor(Item.Color);
			Light->SetAttenuationRadius(Item.Radius * S);
			Light->SetCastShadows(false);
			Light->RegisterComponent();
			FXWFXLight& L = FXLights.AddDefaulted_GetRef();
			L.Light = Light;
			L.Base = Item.Intensity * FXLightScale;
			L.Pulse = Item.Pulse;
			L.Phase = (float)(Base % 1000u) * 0.0063f;
			L.Tiles = Tiles;
			L.Set = Set;
			break;
		}
		default: break;
		}
	}
	if (FX->Items.Num() > 0) { SetActorTickEnabled(true); }
}

void AXWMapRenderer::ClearModelFX(int32 Set)
{
	ReactByTile[Set].Reset();
	PlacedFXByTile[Set].Reset();
	for (int32 I = FXLights.Num() - 1; I >= 0; --I)
	{
		if (FXLights[I].Set != Set) { continue; }
		if (UPointLightComponent* L = FXLights[I].Light.Get()) { L->DestroyComponent(); }
		FXLights.RemoveAtSwap(I);
	}
}

FString AXWMapRenderer::ReactTile(int32 TileIndex, FVector& OutWhisperAt)
{
	OutWhisperAt = FVector::ZeroVector;
	const UWorld* World = GetWorld();
	if (!World || TileIndex == INDEX_NONE) { return FString(); }
	const float Now = World->GetTimeSeconds();   // 材质的 Time 节点是同一个钟（游戏时间）

	TSet<UInstancedStaticMeshComponent*> Dirty;
	for (int32 Set = 0; Set < 2; ++Set)
	{
		TArray<FXWReactRef> Refs;
		ReactByTile[Set].MultiFind(TileIndex, Refs);
		for (const FXWReactRef& R : Refs)
		{
			UInstancedStaticMeshComponent* Layer = R.Layer.Get();
			if (!Layer || R.Id == INDEX_NONE || R.ClickIndex >= Layer->NumCustomDataFloats) { continue; }
			Layer->SetCustomDataValue(R.Id, R.ClickIndex, Now, false);
			Dirty.Add(Layer);
		}
	}
	for (UInstancedStaticMeshComponent* Layer : Dirty) { Layer->MarkRenderStateDirty(); }

	for (FXWFXLight& L : FXLights)
	{
		if (L.Tiles.Contains(TileIndex)) { L.Flash = 1.0f; }
	}

	// 只在点击时出现的粒子：上一阵没放完的也清掉，同一时间只有一格在冒
	for (int32 Which = 0; Which < 2; ++Which)
	{
		if (UHierarchicalInstancedStaticMeshComponent* Burst = GetFXLayer(2, Which)) { Burst->ClearInstances(); }
	}
	FString Whisper;
	for (int32 Set = 0; Set < 2; ++Set)
	{
		TArray<FXWPlacedFX> Placed;
		PlacedFXByTile[Set].MultiFind(TileIndex, Placed);
		for (const FXWPlacedFX& P : Placed)
		{
			if (Whisper.IsEmpty() && !P.FX->Whisper.IsEmpty()) { Whisper = P.FX->Whisper; OutWhisperAt = P.Top; }
			for (int32 Index = 0; Index < P.FX->Items.Num(); ++Index)
			{
				const FXWModelFXItem& Item = P.FX->Items[Index];
				if (Item.Type == EXWModelFXType::Particles && Item.bBurstOnly)
				{
					AddFXParticles(Item, P.Xf, { TileIndex }, 2, Now, (uint32)TileIndex * 31u + (uint32)Index * 7919u + (uint32)(Now * 10.0f));
				}
			}
		}
	}
	BurstUntil = Now + FXBurstSeconds;
	SetActorTickEnabled(true);
	return Whisper;
}

void AXWMapRenderer::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	const UWorld* World = GetWorld();
	const float Now = World ? World->GetTimeSeconds() : 0.0f;
	// 灯：呼吸（pulse = 频率）+ 点击时亮一下再暗回去（同 fx.mjs update）
	for (FXWFXLight& L : FXLights)
	{
		UPointLightComponent* Light = L.Light.Get();
		if (!Light) { continue; }
		L.Flash = FMath::Max(0.0f, L.Flash - DeltaSeconds * 1.2f);
		const float Breath = L.Pulse > 0.0f ? 0.2f * FMath::Sin(Now * L.Pulse + L.Phase) : 0.0f;
		Light->SetIntensity(L.Base * (1.0f + Breath) + L.Base * L.Flash * 3.0f);
	}
	if (BurstUntil > 0.0 && Now > BurstUntil)
	{
		BurstUntil = -1.0;
		for (int32 Which = 0; Which < 2; ++Which)
		{
			if (UHierarchicalInstancedStaticMeshComponent* Burst = GetFXLayer(2, Which)) { Burst->ClearInstances(); }
		}
	}
}
