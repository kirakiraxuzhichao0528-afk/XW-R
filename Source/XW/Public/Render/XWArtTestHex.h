// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "GameFramework/GameModeBase.h"
#include "Engine/EngineTypes.h"
#include "XWArtTestHex.generated.h"

class UProceduralMeshComponent;
class UMaterialInstanceDynamic;
class UTexture2D;

/**
 * 美术测试用的六边形小样（2026-10-14，计划 `3-计划/美术测试关卡.md`）。
 *
 * 7 格六边形（中心 + 一圈）铺地面贴图，中心格离镜头远的三条连续边上竖立建筑墙。
 * 不接游戏规则，只放在测试关卡 `L_XWArtTest` 里看效果。
 *
 * 【贴图从哪来】运行时直接读「图片目录」里的 .png，不导入成资产：
 *   - 竖长的图（高 > 宽 × 2）当墙，按文件名排序，从屏幕左到右依次贴；
 *   - 其余当地面，按文件名排序轮流铺，先裁掉透明白边再贴。
 *   覆盖 PNG 后在面板上点「重新读图」即可看到新图。
 *
 * 【朝向】默认与游戏一致：尖顶六边形，镜头 Yaw 90° 朝 +Y 看，屏幕右方是 −X。
 *   「整体旋转」填 30 就变成平顶。贴图始终以图片上方朝屏幕上方（+Y）。
 *
 * 【材质】借 Paper2D 自带的遮罩精灵材质（参数 SpriteTexture），透明处直接裁掉。
 */
UCLASS()
class XW_API AXWArtTestHex : public AActor
{
	GENERATED_BODY()

public:
	AXWArtTestHex();

	/** 放贴图的目录（绝对路径） */
	UPROPERTY(EditAnywhere, Category = "XW|美术测试", meta = (DisplayName = "图片目录"))
	FDirectoryPath ImageDir;

	/** 与游戏地图相同：平边间距 200 cm */
	UPROPERTY(EditAnywhere, Category = "XW|美术测试", meta = (DisplayName = "六边形外接圆半径（厘米）", ClampMin = "10"))
	float HexRadius = 115.4701f;

	/** 0 = 游戏的尖顶朝向；30 = 平顶（一条平边正对镜头） */
	UPROPERTY(EditAnywhere, Category = "XW|美术测试", meta = (DisplayName = "整体旋转（度）"))
	float YawOffset = 0.0f;

	/**
	 * 第一面墙贴在哪条边，后面的墙依次往屏幕右边排。
	 * 边号按角度：0 = 左上斜边，1 = 右上斜边，2 = 右侧竖边，3 = 右下，4 = 左下，5 = 左侧竖边（旋转 0 时）。
	 */
	UPROPERTY(EditAnywhere, Category = "XW|美术测试", meta = (DisplayName = "墙从哪条边起", ClampMin = "0", ClampMax = "5"))
	int32 WallStartEdge = 5;

	/** 1 = 按图片长宽比算墙高（宽对齐边长） */
	UPROPERTY(EditAnywhere, Category = "XW|美术测试", meta = (DisplayName = "墙高倍率", ClampMin = "0.1"))
	float WallHeightScale = 1.0f;

	/** 关 = 不受光，看到的就是原画颜色；开 = 受场景灯光影响 */
	UPROPERTY(EditAnywhere, Category = "XW|美术测试", meta = (DisplayName = "受光"))
	bool bLit = false;

	/** 清掉缓存，重新从磁盘读所有图 */
	UFUNCTION(CallInEditor, Category = "XW|美术测试", meta = (DisplayName = "重新读图"))
	void ReloadImages();

	virtual void OnConstruction(const FTransform& Transform) override;
	virtual void PostRegisterAllComponents() override;

private:
	struct FLoadedImage
	{
		UTexture2D* Texture = nullptr;
		FIntPoint Size = FIntPoint::ZeroValue;
	};

	void Rebuild();
	FLoadedImage LoadImageFile(const FString& Path, bool bCropToOpaque);
	UMaterialInstanceDynamic* MakeMaterial(UTexture2D* Texture);

	UPROPERTY(VisibleAnywhere, Category = "XW|美术测试")
	TObjectPtr<UProceduralMeshComponent> Mesh;

	/** 路径 + 修改时间 → 贴图。改了 PNG 时间戳就变，下次重建自动重读 */
	UPROPERTY(Transient)
	TMap<FString, TObjectPtr<UTexture2D>> TextureCache;

	TMap<FString, FIntPoint> TextureSizeCache;

	/** 本次加载后建过没有。打开关卡、开 PIE 复制出来的都是 false，注册组件时补建一次 */
	bool bBuilt = false;
};

/** 美术测试关卡用：不生成默认小球，画面只走关卡里自动激活的相机 */
UCLASS()
class XW_API AXWArtTestGameMode : public AGameModeBase
{
	GENERATED_BODY()

public:
	AXWArtTestGameMode()
	{
		DefaultPawnClass = nullptr;
	}
};
