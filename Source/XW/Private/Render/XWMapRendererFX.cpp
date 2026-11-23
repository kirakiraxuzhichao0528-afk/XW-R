// Copyright Epic Games, Inc. All Rights Reserved.
//
// 地图渲染器 · 效果层：照 ModelFX.json 给模型配灯、粒子、雾、着色面，点格子时的反应，每帧的灯光呼吸。

#include "Render/XWMapRenderer.h"
#include "Render/XWMapRendererImpl.h"
#include "Materials/MaterialInterface.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "Components/HierarchicalInstancedStaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Render/XWModelFX.h"
#include "Components/PointLightComponent.h"
#include "Game/XWGameLog.h"

// ============================================================================
// 效果层：照 ModelFX.json 给摆下去的模型配灯、粒子、雾、特殊着色面；点格子时反应
// ============================================================================
//
//   不用 Niagara：粒子 = Prim_FX_Quad 的实例（一颗一个），材质里转向镜头、轨迹在世界位置偏移里按时间算、圆形柔边；
//      雾与着色面 = Prim_FX_Disc 的实例。实例数据的排法见 Scripts/import_prim_fx.py，改一处要两处一起改。
//   层名：标记组的层以 District_ 开头，RefreshMarkers 清 District_* 时一起清掉实例。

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
		if (!bWarned) { bWarned = true; UE_LOG(LogXW, Warning, TEXT("[XW.Render] FX mesh or material missing; run Scripts/import_prim_fx.py (models will have no particles)")); }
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
	const float S = static_cast<float>(Xf.GetScale3D().X);
	const FVector Origin = Xf.TransformPosition(XWModelFX::ToUE(Item.Pos));
	// 实例缩放只用来撑大包围盒（粒子会飘离发射点，面片本身 2 厘米），材质里抵掉；面片大小走实例数据 13，烟、蒸汽越飘越大在材质里算
	const float BoundsScale = FMath::Max3(Item.Radius, Item.Height, 10.0f) * S;
	FRandomStream Rand(static_cast<int32>(RandSeed));
	TArray<float> Data;
	Data.SetNumZeroed(FXParticleFloats);
	for (int32 I = 0; I < Item.Count; ++I)
	{
		const float Half = Item.Size * FXParticleScale * (0.6f + Rand.FRand() * 0.8f) * S;
		const int32 Id = Layer->AddInstance(FTransform(FRotator::ZeroRotator, Origin, FVector(BoundsScale)));
		if (Id == INDEX_NONE) { continue; }
		Data[0] = static_cast<float>(Item.Kind);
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
			for (int32 T : Tiles) { Impl->ReactByTile[Set].Add(T, { Layer, Id, 6, true }); }
		}
	}
	Layer->MarkRenderStateDirty();
}

void AXWMapRenderer::SpawnModelFX(UStaticMesh* Mesh, UInstancedStaticMeshComponent* Layer, int32 InstanceId, const FTransform& Xf, const TArray<int32>& Tiles, int32 Set)
{
	if (!Mesh || Tiles.Num() == 0) { return; }
	Set = FMath::Clamp(Set, 0, 1);
	// 模型本身：点格时写点击时刻（实例数据 3）。只登记 Prim 模型 —— KayKit 的地形 / 装饰材质把实例数据 0~6 当河道边用
	if (Layer && InstanceId != INDEX_NONE && IsPrimMesh(Mesh))
	{
		if (Layer->NumCustomDataFloats < 4) { Layer->SetNumCustomDataFloats(4); }
		for (int32 T : Tiles) { Impl->ReactByTile[Set].Add(T, { Layer, InstanceId, 3, false }); }
	}
	const FXWModelFX* FX = XWModelFX::Find(Mesh->GetFName());
	if (!FX) { return; }

	const FBoxSphereBounds B = Mesh->GetBounds();
	FXWPlacedFX Placed;
	Placed.FX = FX;
	Placed.Xf = Xf;
	Placed.Top = GetActorTransform().TransformPosition(Xf.TransformPosition(FVector(B.Origin.X, B.Origin.Y, B.Origin.Z + B.BoxExtent.Z)));
	for (int32 T : Tiles) { Impl->PlacedFXByTile[Set].Add(T, Placed); }

	const float S = static_cast<float>(Xf.GetScale3D().X);
	const uint32 Base = static_cast<uint32>(Tiles[0]) * 2654435761u ^ static_cast<uint32>(GetTypeHash(Mesh->GetFName())) ^ static_cast<uint32>(InstanceId) * 40503u;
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
			Data[0] = bMist ? static_cast<float>(FXMistMode) : static_cast<float>(Item.Shader);
			Data[1] = -1000.0f;
			Data[2] = Item.Color.R; Data[3] = Item.Color.G; Data[4] = Item.Color.B;
			Data[5] = Item.Color2.R; Data[6] = Item.Color2.G; Data[7] = Item.Color2.B;
			Data[8] = bMist && Item.Outer > 0.0f ? Item.Inner / Item.Outer : 0.0f;
			Data[9] = bMist ? Item.Opacity : 1.0f;
			Surf->SetCustomData(Id, Data, true);
			for (int32 T : Tiles) { Impl->ReactByTile[Set].Add(T, { Surf, Id, 1, true }); }
			break;
		}
		case EXWModelFXType::Light:
		{
			// 装饰（Set 0 里不是天然神迹的）不点灯：一片林子上百盏灯撑不住
			if (Impl->FXLights.Num() >= FXLightLimit || (Set == 0 && FX->React != TEXT("wonder"))) { break; }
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
			FXWFXLight& L = Impl->FXLights.AddDefaulted_GetRef();
			L.Light = Light;
			L.Base = Item.Intensity * FXLightScale;
			L.Pulse = Item.Pulse;
			L.Phase = static_cast<float>(Base % 1000u) * 0.0063f;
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
	Impl->ReactByTile[Set].Reset();
	Impl->PlacedFXByTile[Set].Reset();
	for (int32 I = Impl->FXLights.Num() - 1; I >= 0; --I)
	{
		if (Impl->FXLights[I].Set != Set) { continue; }
		if (UPointLightComponent* L = Impl->FXLights[I].Light.Get()) { L->DestroyComponent(); }
		Impl->FXLights.RemoveAtSwap(I);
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
		Impl->ReactByTile[Set].MultiFind(TileIndex, Refs);
		for (const FXWReactRef& R : Refs)
		{
			UInstancedStaticMeshComponent* Layer = R.Layer.Get();
			if (!Layer || R.Id == INDEX_NONE || R.ClickIndex >= Layer->NumCustomDataFloats) { continue; }
			Layer->SetCustomDataValue(R.Id, R.ClickIndex, Now, false);
			Dirty.Add(Layer);
		}
	}
	for (UInstancedStaticMeshComponent* Layer : Dirty) { Layer->MarkRenderStateDirty(); }

	for (FXWFXLight& L : Impl->FXLights)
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
		Impl->PlacedFXByTile[Set].MultiFind(TileIndex, Placed);
		for (const FXWPlacedFX& P : Placed)
		{
			if (Whisper.IsEmpty() && !P.FX->Whisper.IsEmpty()) { Whisper = P.FX->Whisper; OutWhisperAt = P.Top; }
			for (int32 Index = 0; Index < P.FX->Items.Num(); ++Index)
			{
				const FXWModelFXItem& Item = P.FX->Items[Index];
				if (Item.Type == EXWModelFXType::Particles && Item.bBurstOnly)
				{
					AddFXParticles(Item, P.Xf, { TileIndex }, 2, Now, static_cast<uint32>(TileIndex) * 31u + static_cast<uint32>(Index) * 7919u + static_cast<uint32>(Now * 10.0f));
				}
			}
		}
	}
	Impl->BurstUntil = Now + FXBurstSeconds;
	SetActorTickEnabled(true);
	return Whisper;
}

void AXWMapRenderer::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	const UWorld* World = GetWorld();
	const float Now = World ? World->GetTimeSeconds() : 0.0f;
	// 灯：呼吸（pulse = 频率）+ 点击时亮一下再暗回去（同 fx.mjs update）
	for (FXWFXLight& L : Impl->FXLights)
	{
		UPointLightComponent* Light = L.Light.Get();
		if (!Light) { continue; }
		L.Flash = FMath::Max(0.0f, L.Flash - DeltaSeconds * 1.2f);
		const float Breath = L.Pulse > 0.0f ? 0.2f * FMath::Sin(Now * L.Pulse + L.Phase) : 0.0f;
		Light->SetIntensity(L.Base * (1.0f + Breath) + L.Base * L.Flash * 3.0f);
	}
	if (Impl->BurstUntil > 0.0 && Now > Impl->BurstUntil)
	{
		Impl->BurstUntil = -1.0;
		for (int32 Which = 0; Which < 2; ++Which)
		{
			if (UHierarchicalInstancedStaticMeshComponent* Burst = GetFXLayer(2, Which)) { Burst->ClearInstances(); }
		}
	}
}
