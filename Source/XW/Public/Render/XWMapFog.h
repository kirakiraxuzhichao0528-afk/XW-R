// 战争迷雾的画法（迷雾 F-1，计划 DevDocs/5-Flow/Plans/迷雾.md；设计见地图渲染器卡「新设计：迷雾」）。
//
// | 层 | 做法 |
// | --- | --- |
// | 迷雾图 | 一格一像素：R = 看得见、G = 见过（排法同格子信息图，横向环绕）；每格朝目标值插值，插值期间才 Tick |
// | 后处理 | `M_XWFogPost`（`Scripts/create_xw_fog_post.py`）：按深度取像素的世界坐标 → 格子，见过降饱和压暗，没见过的地面压成云底色 |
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
	// 旧画法（深色块，F-2 换成云海后删）
	float BlockHeight = 260.0f;
	float SolidGrey = 0.06f;
	// 迷雾图与后处理
	float FadeSeconds = 0.6f;
	float SeenSaturation = 0.35f;
	float SeenBrightness = 0.78f;
	FLinearColor SeenTint = FLinearColor(0.93f, 0.97f, 1.07f);
	FLinearColor VoidColor = FLinearColor(0.27f, 0.30f, 0.40f);   // 线性；sRGB 约 #8E98B2
	float EdgeWarp = 46.0f;
	float CloudLift = 180.0f;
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

	/** 建图后调用：尺寸、格半径、全图最高的地块顶面（局部坐标）；迷雾图重建、直接到位 */
	void SetMapGeometry(int32 MapWidth, int32 MapHeight, float HexRadius, float MaxTopZ);

	/** 认知变了时调用；Knowledge 为空 = 不画迷雾。bImmediate：换观察的文明、读档时不插值 */
	void SetKnowledge(const FCivilizationKnowledge* Knowledge, bool bImmediate);

	virtual void TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction) override;

private:
	void EnsurePost();
	void ApplyParams();
	void Upload();
	bool Step(float DeltaTime);

	int32 MapW = 0;
	int32 MapH = 0;
	float Radius = 115.4701f;
	float TopZ = 0.0f;
	bool bShown = false;

	TArray<float> TargetVisible, TargetSeen, Visible, Seen;

	UPROPERTY(Transient)
	TObjectPtr<UTexture2D> FogTexture;

	UPROPERTY(Transient)
	TObjectPtr<UMaterialInstanceDynamic> PostMaterial;

	UPROPERTY(Transient)
	TObjectPtr<UPostProcessComponent> PostComponent;
};
