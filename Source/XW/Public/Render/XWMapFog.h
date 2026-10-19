// 战争迷雾的画法（计划 DevDocs/5-Flow/Plans/迷雾.md；设计见地图渲染器卡「新设计：迷雾」）。
//
// | 层 | 做法 |
// | --- | --- |
// | 迷雾图 | 一格一像素：R = 看得见、G = 见过（排法同格子信息图，横向环绕）；每格朝目标值插值，插值期间才 Tick（F-1） |
// | 后处理 | `M_XWFogPost`（`Scripts/create_xw_fog_post.py`）：按深度取像素的世界坐标 → 格子，见过降饱和压暗，没见过的地面压成云底色；云自己的像素（自定义深度）跳过（F-1） |
// | 云遮罩 | CPU 按迷雾图的「见过」算每 CloudMaskStep 厘米一点的「没见过」程度，二项式模糊约 CloudRollWidth，存成可插值的小贴图；平时只重算变了的那一块（F-2b）。G / B 两个通道是附近最高 / 最低地面，云顶、卷边的底跟着本地地形走（用户 2026-10-20：云太厚、侧面像瀑布） |
// | 云海 | 程序网格盖全图（四周多出 CloudMargin 格），16 × 16 格一段，全部见过的段隐藏；`M_XWFogCloud`（`Scripts/create_xw_fog_cloud.py`）按遮罩把顶点抬成云面、边缘四分之一圆卷下去，三档明暗加亮边（F-2b） |
// | 参数 | `Content/XW/Data/Fog.csv` |
#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "XWMapFog.generated.h"

class FCivilizationKnowledge;
class UMaterialInstanceDynamic;
class UPostProcessComponent;
class UProceduralMeshComponent;
class UTexture2D;

/** `Content/XW/Data/Fog.csv` */
struct FXWFogConfig
{
	// 迷雾图与后处理
	float FadeSeconds = 0.6f;
	float SeenSaturation = 0.35f;
	float SeenBrightness = 0.78f;
	FLinearColor SeenTint = FLinearColor(0.93f, 0.97f, 1.07f);
	FLinearColor VoidColor = FLinearColor(0.27f, 0.30f, 0.40f);   // 线性；sRGB 约 #8E98B2
	float EdgeWarp = 46.0f;
	// 云海
	float CloudLift = 90.0f;
	float CloudAmp = 60.0f;
	float CloudFloorDrop = 60.0f;
	float CloudRollWidth = 360.0f;
	float CloudMaskStep = 50.0f;
	float CloudGrid = 50.0f;
	int32 CloudMargin = 4;
	float CloudBrightness = 1.0f;
};

namespace XWMapFog
{
	XW_API const FXWFogConfig& GetConfig();
}

UCLASS()
class XW_API UXWMapFogComponent : public UActorComponent
{
	GENERATED_BODY()

public:
	UXWMapFogComponent();

	/** 建图后调用：尺寸、格半径、每格顶面高度（局部坐标）；尺寸或地块高度变了重建迷雾图、云遮罩与云海网格 */
	void SetMapGeometry(int32 MapWidth, int32 MapHeight, float HexRadius, const TArray<float>& TileTopZ);

	/** 认知变了时调用；Knowledge 为空 = 不画迷雾。bImmediate：换观察的文明、读档时不插值 */
	void SetKnowledge(const FCivilizationKnowledge* Knowledge, bool bImmediate);

	virtual void TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction) override;

private:
	void EnsurePost();
	void ApplyParams();
	void Upload();
	bool Step(float DeltaTime);

	// 云海（F-2b）
	void BuildCloud();
	float SeenAtLocal(float X, float Y) const;
	void GroundAtLocal(float X, float Y, float& OutHigh, float& OutLow) const;   // 本格 + 6 邻格里最高 / 最低的地块顶面
	void RecomputeMask(int32 X0, int32 Y0, int32 X1, int32 Y1);   // 遮罩贴图的输出范围 [X0, X1) × [Y0, Y1)
	void RecomputeMaskForTiles(int32 Col0, int32 Row0, int32 Col1, int32 Row1);
	void UpdateCloudVisibility();

	int32 MapW = 0;
	int32 MapH = 0;
	float Radius = 115.4701f;
	float TopZ = 0.0f;
	float BottomZ = 0.0f;
	bool bShown = false;

	TArray<float> TargetVisible, TargetSeen, Visible, Seen;
	TArray<float> TileTop;

	// 云遮罩：局部坐标 (MaskMinX + i × MaskStep, MaskMinY + j × MaskStep)
	int32 MaskW = 0;
	int32 MaskH = 0;
	float MaskMinX = 0.0f;
	float MaskMinY = 0.0f;
	float MaskStep = 50.0f;
	int32 MaskBlurStride = 2;
	TArray<float> MaskRaw, MaskTmp;
	TArray<float> MaskHigh, MaskLow;   // 附近最高 / 最低地面（模糊过，按全图高低归一到 0 ~ 1；建图时算一次）。遮罩贴图：R 没见过程度 · G 最高 · B 最低（半精度）

	/** 每段云盖住的格（含外扩一格，列可越界、按环绕折回）：Min / Max 都含 */
	TArray<FIntRect> CloudSectionTiles;

	UPROPERTY(Transient)
	TObjectPtr<UTexture2D> FogTexture;

	UPROPERTY(Transient)
	TObjectPtr<UTexture2D> MaskTexture;

	UPROPERTY(Transient)
	TObjectPtr<UMaterialInstanceDynamic> PostMaterial;

	UPROPERTY(Transient)
	TObjectPtr<UPostProcessComponent> PostComponent;

	UPROPERTY(Transient)
	TObjectPtr<UProceduralMeshComponent> CloudMesh;

	UPROPERTY(Transient)
	TObjectPtr<UMaterialInstanceDynamic> CloudMaterial;
};
