// Copyright Epic Games, Inc. All Rights Reserved.
//
// 地图渲染器 · 按世界状态刷新：白膜与城、区域、改良等模型（RefreshMarkers）、构筑神迹的色块、边界描边、区域图与季节、迷雾、深渊崖壁。

#include "Render/XWMapRenderer.h"
#include "Render/XWMapRendererImpl.h"
#include "World/ResourceTypes.h"
#include "World/BuildingTiles.h"
#include "World/Adam.h"
#include "World/OuterGods.h"
#include "World/Disasters.h"
#include "Hex/HexGrid.h"
#include "Materials/MaterialInterface.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "ProceduralMeshComponent.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "Components/HierarchicalInstancedStaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Entity/CityRegistry.h"
#include "Render/XWMapModels.h"
#include "World/ProductionItem.h"
#include "World/ImprovementTypes.h"
#include "World/XWWorld.h"
#include "World/CityDefense.h"
#include "Vision/CivilizationKnowledge.h"
#include "Render/XWMapFog.h"
#include "Render/XWReasonTree.h"
// 像素地块（L-1）
#include "Engine/Texture2D.h"
#include "Game/XWGameLog.h"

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

	// --- ⭐⭐ 城与内城、区域、改良、构筑神迹、地图上单独的几件、工地 —— 摆真模型（RefreshModelMarkers）---
	RefreshModelMarkers(InWorld);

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
		RefreshPersonMarkers(InWorld);
	}

	// --- ⭐⭐ 神 —— ⚠️ 它们不在地面上：⭐ 化身在格子上，本体在天上 ---
	RefreshGodMarkers(InWorld);

	// --- ⭐ 构筑神迹占位外观（2026-09-26，ER-6-9）---
	RebuildConstructedWonderOverlay(InWorld);

	// --- ⭐ 边界高亮（BV-3）—— 领土版本没变就跳过，不是每回合都重建 ---
	RebuildBorderHighlights(InWorld);
}

// ⭐ 摆一个白膜到某一格的**地面上**。
//
// ⚠️⚠️ 地面高度一律走 `GetTileStandLocalZ()`（读建图时缓存的顶面），
//    ⭐ **不要**再用 `FlatHeight / HillHeight / MountainHeight` ——
//    ⚠️ 那三个是**程序化路径**的高度，而 demo 跑的是 KayKit 路径
//       （顶面 = Tier × 层高，`MaxTiers 7 × 100` 最高到 700）。
//    ⚠️⚠️ 2026-09-21 之前这里写的就是那三个常量，于是除了最低一层的格子，
//       城市、区域、人**全部埋在地块柱子里** —— ⭐ 而这不报错，
//       表现为用户看到的「投放的角色在地图上还不可见」。
float AXWMapRenderer::MarkerGroundZ(const FXWWorld& InWorld, int32 TileIndex) const
{
	if (TileIndex == INDEX_NONE) { return 0.0f; }
	return GetTileStandLocalZ(TileIndex, InWorld.GetMap().GetTile(TileIndex).IsWater());
}

/** 摆一个白膜到某一格的地面上（GroundZ 见 MarkerGroundZ）；Scale 是边长倍数 */
void AXWMapRenderer::PutMarker(UInstancedStaticMeshComponent* Layer, int32 TileIndex, float GroundZ, float Scale)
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
}

/** RefreshMarkers 的一步：城心的内城主体与王座、区域的楼、改良、构筑神迹、地图上单独的几件（树根、囚笼、征兆、火山）、在建工地，都摆真模型 */
void AXWMapRenderer::RefreshModelMarkers(const FXWWorld& InWorld)
{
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

	// ⚠️ 城市、区域模型的局部加载——不借用 KayKit 的根目录（XWKayKit::LoadMesh 2026-11-21 随 hex_water 薄片删了），
	//    那个是 XWMapRendererTiles.cpp 的文件内函数，这里够不到。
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
	static TSet<FString> Warned;
	auto WarnOnce = [](const FString& What, const TCHAR* Why)
	{
		if (Warned.Contains(What)) { return; }
		Warned.Add(What);
		UE_LOG(LogXW, Warning, TEXT("[XW.Render] Model %s: %s (MapModels.csv)"), Why, *What);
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
			const FLinearColor Lin = FLinearColor::FromSRGBColor(GetCivBorderColor(Civ.IsSet() ? Civ.Index : 0));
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
			if (Nb == INDEX_NONE || (!InWorld.GetDistricts().HasDistrictAt(Nb) && !XWCityDefense::IsCityCenter(InWorld, Nb))) { continue; }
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
			PutMarker(DistrictMarkers, Tile, MarkerGroundZ(InWorld, Tile), 0.5f);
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
			if (InWorld.GetDistricts().HasDistrictAt(TileIndex) || XWCityDefense::IsCityCenter(InWorld, TileIndex) || MapRef.GetConstructedWonders().Contains(TileIndex)) { continue; }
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

/** RefreshMarkers 的一步：地图上的人画白膜（迷雾里的别国人不画）；纸娃娃层接上以后由 bDrawPersonMarkers 关掉 */
void AXWMapRenderer::RefreshPersonMarkers(const FXWWorld& InWorld)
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
			PutMarker(PersonMarkers, Person.TileIndex,
				MarkerGroundZ(InWorld, Person.TileIndex), 0.6f);
		});
}

/** RefreshMarkers 的一步：在场的神排成一列挂在整张图最高处之上 */
void AXWMapRenderer::RefreshGodMarkers(const FXWWorld& InWorld)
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
		PutMarker(GodMarkers, Tile, HighestTop + 900.0f, 1.2f);
		++Slot;
	}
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
		const FColor LineColor = GetCivBorderColor(ColorIdx);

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
		for (int32 I = 0; I < 4; ++I) { Mid->SetVectorParameterValue(*FString::Printf(TEXT("CivCol%d"), I), FLinearColor::FromSRGBColor(GetCivBorderColor(I))); }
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

void AXWMapRenderer::RebuildAbyssSkirt(const FXWWorld& InWorld, const FCivilizationKnowledge* Knowledge)
{
	if (!AbyssSkirtComponent) { return; }
	const int32 TileCount = TileTopZCache.Num();
	TArray<uint8> Explored;
	Explored.SetNumZeroed(TileCount);
	if (Knowledge) { for (int32 I = 0; I < TileCount; ++I) { Explored[I] = Knowledge->IsExplored(I) ? 1 : 0; } }
	if (Explored == Impl->AbyssExploredCache && AbyssSkirtComponent->GetNumSections() > 0) { return; }
	Impl->AbyssExploredCache = Explored;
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
	UE_LOG(LogXW, Log, TEXT("[XW.Abyss] Skirt rebuilt: %d edge walls"), Verts.Num() / 12);
}
