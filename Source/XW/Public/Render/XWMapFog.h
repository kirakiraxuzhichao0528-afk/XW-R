// 战争迷雾的画法（计划 DevDocs/5-Flow/Plans/迷雾.md；设计见地图渲染器卡「新设计：迷雾」）。
//
// | 层 | 做法 |
// | --- | --- |
// | 迷雾图 | 一格一像素：R = 看得见、G = 见过（排法同格子信息图，横向环绕）；每格朝目标值插值，插值期间才 Tick（F-1） |
// | 后处理 | `M_XWFogPost`（`Scripts/create_xw_fog_post.py`）：按深度取像素的世界坐标 → 格子，见过降饱和压暗，没见过的一切压成蓝灰云底（平涂 + 淡云纹）；理性之树（自定义深度）不压色（F-1、F-4） |
// | 云遮罩 | CPU 按迷雾图的「见过」算每 CloudMaskStep 厘米一点的「没见过」程度，二项式模糊约 CloudRollWidth，存成可插值的小贴图；平时只重算变了的那一块（F-2b） |
// | 薄云 | 用户 2026-10-29 定「丁」（样张 `Scripts/three/fog_thin.html`）：两层云片是全图最高地块上方的两个水平面，不画网格，后处理按视线和云片的交点算薄云（云贴图 `T_XWFogCloud` 取两次反向流动、按厚度留 CloudCover、越靠近交界越稀），真半透明叠在云底上；看得见的地面落云影（F-4） |
// | 参数 | `Content/XW/Data/Fog.csv` |
#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "XWMapFog.generated.h"

class FCivilizationKnowledge;
class UMaterialInstanceDynamic;
class UPostProcessComponent;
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
	// 薄云（F-4，用户 2026-10-29 定「丁」，样张 Scripts/three/fog_thin.html）
	float CloudLift = 250.0f;          // 下层云片离全图最高的地块顶面多高（厘米）
	float CloudLayerGap = 150.0f;      // 上层比下层高多少
	float CloudRollWidth = 360.0f;     // 云遮罩模糊半径
	float CloudMaskStep = 50.0f;
	int32 CloudMargin = 4;             // 云遮罩在地图四周多算几格
	float CloudBrightness = 1.0f;
	float CloudTileA = 3200.0f;        // 下层云贴图两张各盖多大；上层 × CloudLayer2Scale
	float CloudTileB = 1300.0f;
	float CloudLayer2Scale = 1.6f;
	float CloudFlow = 25.0f;
	float CloudCover = 0.5f;
	float CloudOpacity = 0.7f;
	float CloudEdgeWarp = 140.0f;
	float CloudEdgeMin = 0.3f;
	float CloudEdgeMax = 0.9f;
	float CloudBaseTex = 0.3f;
	FLinearColor CloudLit = FLinearColor(0.97f, 0.975f, 0.99f);    // 线性，乘 CloudBrightness
	FLinearColor CloudShade = FLinearColor(0.60f, 0.65f, 0.78f);
	float CloudShadowStrength = 0.3f;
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

	/** 建图后调用：尺寸、格半径、每格顶面高度（局部坐标）；尺寸或地块高度变了重建迷雾图与云遮罩 */
	void SetMapGeometry(int32 MapWidth, int32 MapHeight, float HexRadius, const TArray<float>& TileTopZ);

	/** 认知变了时调用；Knowledge 为空 = 不画迷雾。bImmediate：换观察的文明、读档时不插值 */
	void SetKnowledge(const FCivilizationKnowledge* Knowledge, bool bImmediate);

	virtual void TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction) override;

	/** 迷雾图（一格一像素：R 看得见、G 见过）；地表材质挖深渊用（画风重做） */
	UTexture2D* GetFogTexture() const { return FogTexture; }

private:
	void EnsurePost();
	void ApplyParams();
	void Upload();
	bool Step(float DeltaTime);

	// 云遮罩（F-2b、F-4）
	void BuildMask();
	float SeenAtLocal(float X, float Y) const;
	float LayerZ(int32 Layer) const;   // 第几层云片的高度（局部坐标）
	void RecomputeMask(int32 X0, int32 Y0, int32 X1, int32 Y1);   // 遮罩贴图的输出范围 [X0, X1) × [Y0, Y1)
	void RecomputeMaskForTiles(int32 Col0, int32 Row0, int32 Col1, int32 Row1);

	int32 MapW = 0;
	int32 MapH = 0;
	float Radius = 115.4701f;
	float TopZ = 0.0f;   // 全图最高的地块顶面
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
	TArray<float> MaskRaw, MaskTmp;   // 遮罩贴图：R 没见过程度（半精度）

	UPROPERTY(Transient)
	TObjectPtr<UTexture2D> FogTexture;

	UPROPERTY(Transient)
	TObjectPtr<UTexture2D> MaskTexture;

	UPROPERTY(Transient)
	TObjectPtr<UMaterialInstanceDynamic> PostMaterial;

	UPROPERTY(Transient)
	TObjectPtr<UPostProcessComponent> PostComponent;

};
