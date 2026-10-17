// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "XWArtStyleSample.generated.h"

class UProceduralMeshComponent;
class UStaticMeshComponent;
class UPostProcessComponent;
class UMaterialInstanceDynamic;
class UTexture2D;

/**
 * 画风对比小样（2026-10-18，计划 `DevDocs/5-Flow/Plans/画风对比小样.md`）。
 *
 * 19 格无缝六棱柱（中心 + 两圈，高度 0 ~ 2 层，崖壁侧面）+ 几件 KayKit 物件，四种看法：
 *   0 纯 3D · 1 3D + 像素化后处理（甲）· 2 烘焙的像素纸片（乙）· 3 纸片 + 像素化后处理
 * 控制台：`XW.ArtStyle <0~3>` 切模式，`XW.ArtStyle.Bake` 重拍纸片，`XW.ArtStyle.Sun <俯角> <朝向>` 转太阳。
 *
 * 【地表】顶面按顶点色（相邻格地形的平均）+ 像素级噪声在三种像素地表里挑一种（地表混合），侧面贴崖壁；
 *   贴图运行时读 `RawAssets/ArtStyle/tex/*.png`（`Scripts/art_style_textures.py` 生成），1 像素 = PixelCm 厘米。
 * 【烘焙】开始游戏后等几秒，按镜头角度用正交场景捕获逐个拍物件的底色 / 法线 / 深度，固定像素密度；
 *   底色加墨线（轮廓与深度分离，线落在近的一侧）后存 `RawAssets/ArtStyle/bake/`，同时直接做成纸片。
 *   纸片是垂直于视线的四边形，往镜头方向挪一点免得下沿埋进地里；法线用世界空间（拍下来的真实法线），所以受光。
 * 只用在测试关卡 `L_XWArtStyle`，不接游戏规则。
 */
UCLASS()
class XW_API AXWArtStyleSample : public AActor
{
	GENERATED_BODY()

public:
	AXWArtStyleSample();

	UPROPERTY(EditAnywhere, Category = "XW|画风小样", meta = (DisplayName = "六边形外接圆半径（厘米）"))
	float HexRadius = 115.4701f;

	UPROPERTY(EditAnywhere, Category = "XW|画风小样", meta = (DisplayName = "每层高度（厘米）"))
	float LayerHeight = 100.0f;

	/** 地表贴图与烘焙纸片共用的像素密度 */
	UPROPERTY(EditAnywhere, Category = "XW|画风小样", meta = (DisplayName = "1 像素 = 几厘米", ClampMin = "0.5"))
	float PixelCm = 4.0f;

	/** 0 纯 3D · 1 3D + 像素化 · 2 像素纸片 · 3 纸片 + 像素化 */
	UPROPERTY(EditAnywhere, Category = "XW|画风小样", meta = (DisplayName = "模式", ClampMin = "0", ClampMax = "3"))
	int32 Mode = 0;

	/** 像素化后处理：几个屏幕像素合成一格 */
	UPROPERTY(EditAnywhere, Category = "XW|画风小样", meta = (DisplayName = "像素化格子（屏幕像素）", ClampMin = "1"))
	float BlockPx = 3.0f;

	/** 镜头角度（纸片按它拍）：与游戏、美术测试关卡一致 */
	UPROPERTY(EditAnywhere, Category = "XW|画风小样", meta = (DisplayName = "镜头朝向"))
	FRotator ViewRotation = FRotator(-55.0, 90.0, 0.0);

	void SetMode(int32 NewMode);
	void Bake();

	virtual void OnConstruction(const FTransform& Transform) override;
	virtual void BeginPlay() override;

private:
	void BuildTerrain();
	void PlaceProps();
	void LoadTerrainTextures();
	UTexture2D* LoadPixelTexture(const FString& Path, bool bSRGB);

	UPROPERTY(VisibleAnywhere, Category = "XW|画风小样")
	TObjectPtr<UProceduralMeshComponent> Terrain;

	UPROPERTY(VisibleAnywhere, Category = "XW|画风小样")
	TObjectPtr<UProceduralMeshComponent> Sprites;

	UPROPERTY(VisibleAnywhere, Category = "XW|画风小样")
	TObjectPtr<UPostProcessComponent> PixelPost;

	UPROPERTY(Transient)
	TArray<TObjectPtr<UStaticMeshComponent>> Props;

	UPROPERTY(Transient)
	TObjectPtr<UMaterialInstanceDynamic> TerrainMaterial;

	UPROPERTY(Transient)
	TObjectPtr<UMaterialInstanceDynamic> PixelMaterial;

	UPROPERTY(Transient)
	TArray<TObjectPtr<UObject>> KeepAlive;

	bool bBaked = false;
};
