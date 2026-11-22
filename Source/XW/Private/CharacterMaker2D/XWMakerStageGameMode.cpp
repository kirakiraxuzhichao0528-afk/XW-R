// Copyright Epic Games, Inc. All Rights Reserved.

#include "CharacterMaker2D/XWMakerStageGameMode.h"

#include "CharacterMaker2D/XWCM2DCharacterActor.h"
#include "CharacterMaker2D/XWCM2DCharacterComponent.h"
#include "CharacterMaker2D/XWCharacterOrbitPawn.h"
#include "CharacterMaker2D/SXWCharacterMakerPanel.h"
#include "Kismet/GameplayStatics.h"
#include "MapGen/WorldMapBuilder.h"
#include "Render/XWMapRenderer.h"
#include "Render/XWRenderParamTable.h"
#include "Game/XWGameLog.h"

AXWMakerStageGameMode::AXWMakerStageGameMode()
{
	PrimaryActorTick.bCanEverTick = false;
	DefaultPawnClass = nullptr;   // ⭐ 相机由我们自己生成并 Possess
}

void AXWMakerStageGameMode::BeginPlay()
{
	// ⚠️ 天空**先挂**：流式加载是异步的，⭐ 越早开始越好（与 demo GameMode 同理）。
	ApplySky();

	// ⭐ 基类做：七格平台 → 角色 → 相机（被我们覆盖）→ 界面
	Super::BeginPlay();

	// ⚠️⚠️ 水**必须在基类之后**铺 —— ⭐ 它的高度要参照 `PlatformTopZ`，
	//    而那个值是基类 `BuildPlatform` 量出来的。
	//    ⚠️ 先铺水的话高度只能瞎猜，⭐ 而猜错的后果是水把角色整个吞掉。
	BuildWater();
}

void AXWMakerStageGameMode::ApplySky()
{
	if (UXWLookSubsystem* Looks = GetWorld()->GetSubsystem<UXWLookSubsystem>())
	{
		Looks->SetLook(Look);
	}
	else
	{
		// ⚠️ 拿不到子系统 —— ⭐ 那就没有天空，画面会是纯色背景。
		//    要出声：⚠️ 静默的话看着像"美术还没做"。
		UE_LOG(LogXW, Warning,
			TEXT("[XW.Stage] XWLookSubsystem not available; the maker stage has no sky."));
	}
}

void AXWMakerStageGameMode::BuildWater()
{
	// --- ⭐⭐ 造一张**全是大洋**的小地图 ---
	//
	//   ⚠️ 渲染器要一张 `FWorldGenResult` 才肯画，⭐ 而它只查 `Map.IsValid()` ——
	//      **不查有没有陆地**。所以喂一张纯水图就能只画水。
	//   ⚠️⚠️ 「必须有一块陆地」那条在 `ValidateForNewGame`（开局校验，
	//      「亚当得有地方降生」）—— ⭐ 捏人台**不走那条路**。
	FWorldGenResult Result;
	{
		const int32 W = FMath::Max(WaterTilesX, 4);
		const int32 H = FMath::Max(WaterTilesY, 4);

		Result.Map.Initialize(W, H);
		{
			// ⚠️ 批量改要包在 BulkScope 里 —— ⭐ 否则每改一格广播一次脏标记
			FWorldMapBulkScope Bulk(Result.Map);
			const int32 Count = W * H;
			for (int32 Index = 0; Index < Count; ++Index)
			{
				Result.Map.SetTerrain(Index, ETerrainType::Ocean);
			}
		}
	}

	FActorSpawnParameters SpawnParams;
	SpawnParams.Name = TEXT("XWStageWater");
	SpawnParams.bDeferConstruction = true;

	WaterRenderer = GetWorld()->SpawnActor<AXWMapRenderer>(
		AXWMapRenderer::StaticClass(), FTransform::Identity, SpawnParams);

	if (!WaterRenderer)
	{
		UE_LOG(LogXW, Error, TEXT("[XW.Stage] Water renderer failed to spawn; the stage surroundings will be empty."));
		return;
	}

	// ⭐ 用 KayKit 网格体，⚠️ 与正式关卡同一套水体预设与材质参数 ——
	//    用户要的是「从正式关卡里搬个放捏角色的平台」，⭐ 所以这里不另调一套数。
	WaterRenderer->bUseKayKitMeshes = true;
	WaterRenderer->bSkipBeginPlayRegenerate = true;
	WaterRenderer->FinishSpawning(FTransform::Identity);

	// ⭐ 水深等参数走**参数表的默认值** —— ⚠️ 那份默认值与正式关卡是同一份
	//    （`XW.Render.ParamTable` 那条测试逐项比对着渲染器的类默认值）。
	FXWRenderSettings().ApplyTo(*WaterRenderer);

	WaterRenderer->BuildFromWorld(Result);

	// ⚠️ 把水面挪到平台**中心底下**：⭐ 地图是从原点往 +X/+Y 铺的，
	//    不挪的话台子会站在水面的一个角上。
	//
	// ⚠️⚠️ **不能读 `GetActorBounds`** —— ⭐ 刚 `BuildFromWorld` 完那一帧，
	//    HISM 的实例还没登记进包围盒，⚠️ 读出来只有**一格大小**
	//    （实测 200 x 231，而实际应该是几千）。⭐⭐ 按它去挪，水就挪不到位。
	// ⭐ 所以按**网格尺寸直接算**：列距 √3·R、行距 1.5·R，与渲染器同一套常量。
	{
		const float ColumnSpacing = FMath::Sqrt(3.0f) * HexRadius;
		const float RowSpacing = 1.5f * HexRadius;
		const float CenterX = (FMath::Max(WaterTilesX, 4) - 1) * ColumnSpacing * 0.5f;
		const float CenterY = (FMath::Max(WaterTilesY, 4) - 1) * RowSpacing * 0.5f;

		// ⭐⭐ 高度：让**水面**落在平台顶面下方 `WaterBelowPlatform` 处。
		//
		//   ⚠️ 渲染器把水面画在它自己的 Z 加上 `WaterDepth`（负值下凹）的地方，
		//      ⭐ 所以要反解：渲染器 Z = 目标水面高 − WaterDepth。
		const float TargetSurfaceZ = PlatformTopZ - WaterBelowPlatform;
		const float RendererZ = TargetSurfaceZ - WaterRenderer->WaterDepth;

		WaterRenderer->SetActorLocation(FVector(-CenterX, -CenterY, RendererZ));

		UE_LOG(LogXW, Display,
			TEXT("[XW.Stage] Water: %d x %d tiles, spread %.0f x %.0f, moved to (%.0f, %.0f, %.0f) | platform top %.1f, water %.1f (lower by %.1f)"),
			WaterTilesX, WaterTilesY,
			CenterX * 2.0f, CenterY * 2.0f, -CenterX, -CenterY, RendererZ,
			PlatformTopZ, TargetSurfaceZ, WaterBelowPlatform);
	}
}

void AXWMakerStageGameMode::SetupCamera()
{
	// ⚠️ **不调 Super** —— ⭐ 基类那台是固定机位的 `ACameraActor`，
	//    而这里要的是能绕着转、能推拉的环绕相机。
	if (!Character || !Character->Character)
	{
		UE_LOG(LogXW, Warning, TEXT("[XW.Stage] No character; the orbit camera has nothing to lock on."));
		return;
	}

	// ⚠️ 用**可见精灵**的范围，不是 `GetActorBounds` ——
	//    ⭐ 后者把藏起来的武器也算进去，⚠️ 实测 145 uu vs 100 uu，
	//       照它取景会一直偏小、偏高（捏人关卡踩过这个坑）。
	float MinZ = 0.0f;
	float MaxZ = 0.0f;
	if (!Character->Character->GetVisibleBoundsWorldZ(MinZ, MaxZ))
	{
		return;
	}

	const FVector Focus(
		Character->GetActorLocation().X,
		Character->GetActorLocation().Y,
		(MinZ + MaxZ) * 0.5f);

	FActorSpawnParameters Params;
	Params.ObjectFlags |= RF_Transient;

	OrbitPawn = GetWorld()->SpawnActor<AXWCharacterOrbitPawn>(
		AXWCharacterOrbitPawn::StaticClass(), Focus, FRotator::ZeroRotator, Params);

	if (!OrbitPawn)
	{
		UE_LOG(LogXW, Error, TEXT("[XW.Stage] Orbit camera failed to spawn."));
		return;
	}

	const float CharHeight = FMath::Max(MaxZ - MinZ, 1.0f);

	// ⭐⭐ 面板宽要**先于取景**设上 ——
	//    ⚠️ `RecomputeDistance` 要拿它算可用的那一条有多宽，
	//       后设的话第一次算出来的距离是按整个视口来的，会偏近。
	OrbitPawn->UIPanelWidthPx = SXWCharacterMakerPanel::PanelWidthPx;

	OrbitPawn->FocusOn(Focus, CharHeight);

	// --- ⭐⭐ 让**整座捏人台**进画面（用户实机：“捏人台要全部露出来”）---
	//
	//   ⚠️⚠️ 只按角色高取景的话，镜头只会把**一个 100 高的人**装满画面，
	//      ⭐ 而他脚下那块横跨六百多的平台自然就被砍掉了。
	//
	//   ⚠️ 尺寸**按常量算，不读 `GetActorBounds`** ——
	//      ⭐ 与铺水面同一个理由：刚生成完那一帧包围盒还没收拢到位。
	{
		const float ColumnSpacing = FMath::Sqrt(3.0f) * HexRadius;
		const float RowSpacing = 1.5f * HexRadius;

		// 中心 + 东西各一格，再加瓦片自身的半宽
		const float HalfX = ColumnSpacing * 1.5f;
		// 南北各一格，再加瓦片自身的半高（pointy-top，尖在 Y）
		const float HalfY = RowSpacing + HexRadius;

		// ⭐ 焦点在角色腰部，而平台底在 Z=0 —— ⚠️ 那段落差也要包进去。
		const float PlanarRadius = FMath::Max(HalfX, HalfY);
		const float Drop = FMath::Max(Focus.Z, 0.0f);

		OrbitPawn->SetFramingRadius(
			FMath::Sqrt(PlanarRadius * PlanarRadius + Drop * Drop));
	}

	UE_LOG(LogXW, Display,
		TEXT("[XW.Stage] Orbit camera: character height %.1f (Z %.1f~%.1f), focus (%.0f, %.0f, %.0f), distance %.0f (limits %.0f~%.0f)"),
		CharHeight, MinZ, MaxZ, Focus.X, Focus.Y, Focus.Z,
		OrbitPawn->GetCurrentDistance(), OrbitPawn->MinDistance, OrbitPawn->MaxDistance);

	if (APlayerController* PC = UGameplayStatics::GetPlayerController(this, 0))
	{
		// ⭐ Possess 而不是只 SetViewTarget —— ⚠️ 相机要读输入，
		//    没被 Possess 的 Pawn 拿不到 PlayerController。
		PC->Possess(OrbitPawn);
		PC->SetViewTarget(OrbitPawn);
	}
}
