// Copyright Epic Games, Inc. All Rights Reserved.
//
// 地图渲染器 · 地块：KayKit 实例层（地块、装饰、天然神迹地标）与像素地块（地表网格、顶面高度、河道距离的查询）。

#include "Render/XWMapRenderer.h"
#include "Render/XWMapRendererImpl.h"
#include "World/LandmarkTypes.h"
#include "Hex/HexGrid.h"
#include "MapGen/MapGenerator.h"
#include "Materials/MaterialInterface.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "ProceduralMeshComponent.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "Components/HierarchicalInstancedStaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Render/XWMapModels.h"
#include "Render/XWMapDecor.h"
#include "Render/XWWonderLook.h"
// 像素地块（L-1）
#include "Engine/Texture2D.h"
#include "Game/XWGameLog.h"
#include "MapGen/WorldMapBuilder.h"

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
			if (!Warned.Contains(Full)) { Warned.Add(Full); UE_LOG(LogXW, Warning, TEXT("[XW.Render] Wonder mesh missing: %s (WonderLook.csv)"), *Full); }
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
	//    （素材包水体预设 2026-11-21 已删，海、河只走自做卡通水 M_XWToonWater。）
}


void AXWMapRenderer::ClearKayKitLayers()
{
	Impl->DecorInstancesByTile.Reset();
	Impl->DecorHiddenTiles.Reset();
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
	if (Impl->DecorHiddenTiles.Contains(TileIndex)) { return; }
	Impl->DecorHiddenTiles.Add(TileIndex);
	TArray<TPair<TWeakObjectPtr<UHierarchicalInstancedStaticMeshComponent>, int32>> Instances;
	Impl->DecorInstancesByTile.MultiFind(TileIndex, Instances);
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
	Impl->ReactByTile[0].MultiFind(TileIndex, Refs);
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
	Impl->PlacedFXByTile[0].Remove(TileIndex);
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

	// 地块、海底、河流由 BuildPixelTerrain 生成；海面是卡通水拼成的一整片面（ToonSeaComponent，2026-11-21 起没有 hex_water 薄片后备）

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

		// ⭐ 记的是**层顶**，不是坡块下移之后的基座 Z ——
		//    那个下移只为让素材两端咬合，视觉顶面仍在层顶。
		TileTopZCache[Index] = TierTopZ(Tier) + ZLift;

		if (Tier < 0)
		{
			// 画风重做的卡通水：水格拼成一整片平的六边形面（下面统一建），不用 hex_water 薄片 —— 它有一圈凸边（墨线描成一格格黑框）和格心的小浪花
			const int32 Base = SeaV.Num();
			SeaV.Add(FVector(Centre.X, Centre.Y, WaterDepth + ZLift));
			for (int32 K = 0; K < 6; ++K) { SeaV.Add(FVector(Centre.X + SeaCorners[K].X, Centre.Y + SeaCorners[K].Y, WaterDepth + ZLift)); }
			for (int32 K = 0; K < 6; ++K) { SeaT.Add(Base); SeaT.Add(Base + 1 + (K + 1) % 6); SeaT.Add(Base + 1 + K); }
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
			if (!Warned.Contains(Full)) { Warned.Add(Full); UE_LOG(LogXW, Warning, TEXT("[XW.Render] Decor mesh missing: %s (MapDecor.csv)"), *Full); }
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
				Impl->DecorInstancesByTile.Add(DecorTile, { Layer, Added });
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
					if (!Warned.Contains(Full)) { Warned.Add(Full); UE_LOG(LogXW, Warning, TEXT("[XW.Render] Ground mesh missing: %s (MapDecor.csv)"), *Full); }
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
						Impl->DecorInstancesByTile.Add(DecorTile, { Layer, Added });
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
		UE_LOG(LogXW, Log, TEXT("[XW.Render] Decor samples:%s"), *Where);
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
	Impl->PixelCornerZ = CornerZ;
	Impl->PixelCenterZ = CenterZ;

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
			UE_LOG(LogXW, Warning, TEXT("[XW.Render] Terrain material missing (run Scripts/create_xw_terrain.py)"));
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
		UE_LOG(LogXW, Log, TEXT("[XW.Render] Pixel terrain slopes:%s"), *Where);
	}
	UE_LOG(LogXW, Log, TEXT("[XW.Render] Pixel terrain: %d sections, %d vertices"), Section, TotalVerts);
}

float AXWMapRenderer::PixelGroundZ(float X, float Y) const
{
	const int32 Tile = LocalPointToTile(X, Y);
	if (Tile == INDEX_NONE || !Impl->PixelCenterZ.IsValidIndex(Tile) || !Impl->PixelCornerZ.IsValidIndex(Tile * 6 + 5)) { return -100000.0f; }
	const FVector C = GetTileWorldLocation(Tile, LastMapWidth, LastMapHeight);
	const float HalfWidth = FMath::Sqrt(3.0f) * HexRadius * 0.5f;
	const FVector2D Corner[6] =
	{
		FVector2D(0.0, -HexRadius), FVector2D(HalfWidth, -HexRadius * 0.5), FVector2D(HalfWidth, HexRadius * 0.5),
		FVector2D(0.0, HexRadius), FVector2D(-HalfWidth, HexRadius * 0.5), FVector2D(-HalfWidth, -HexRadius * 0.5),
	};
	const FVector2D P(X - C.X, Y - C.Y);
	const float Cz = Impl->PixelCenterZ[Tile];
	// 扇形三角（格心、角 K、角 K+1）里的重心坐标
	for (int32 K = 0; K < 6; ++K)
	{
		const FVector2D& A = Corner[K];
		const FVector2D& B = Corner[(K + 1) % 6];
		const double Det = A.X * B.Y - A.Y * B.X;
		const double U = (P.X * B.Y - P.Y * B.X) / Det, V = (A.X * P.Y - A.Y * P.X) / Det;
		if (U >= -1e-4 && V >= -1e-4 && U + V <= 1.0 + 1e-4)
		{
			return Cz + U * (Impl->PixelCornerZ[Tile * 6 + K] - Cz) + V * (Impl->PixelCornerZ[Tile * 6 + (K + 1) % 6] - Cz);
		}
	}
	return Cz;
}

float AXWMapRenderer::RiverSdfAt(float X, float Y) const
{
	const int32 I = FMath::FloorToInt((X - Impl->RiverSdfMin.X) / RiverSdfStep), J = FMath::FloorToInt((Y - Impl->RiverSdfMin.Y) / RiverSdfStep);
	return (I >= 0 && J >= 0 && I < Impl->RiverSdfW && J < Impl->RiverSdfH && Impl->RiverSdfCm.Num() == Impl->RiverSdfW * Impl->RiverSdfH) ? Impl->RiverSdfCm[J * Impl->RiverSdfW + I] : 1e9f;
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
