// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Components/SceneComponent.h"
#include "XWLambLook.generated.h"

class UDirectionalLightComponent;
class USkyLightComponent;
class UExponentialHeightFogComponent;
class UStaticMeshComponent;
class UPostProcessComponent;
class UMaterialInstanceDynamic;

/**
 * ============================================================================
 * 地图的灯光与天空（画风重做 G-2 / G-4 / G-7，DevDocs/5-Flow/Plans/画风重做.md）
 * ============================================================================
 *
 * | 项 | 说明 |
 * | --- | --- |
 * | 替代什么 | 演示关卡 `XWLook_*`（素材包的灯光、雾、后处理、天空盒）。开了它，地图里 `UXWLookSubsystem::SetLook` 不再加载演示关卡 |
 * | 自带 | 太阳（夜里是月亮，同一盏平行光换方向与颜色）、天光（拍自做天空）、高度雾、自做天空球 `M_XWLambSky`、三阶 + 墨线后处理 `M_XWToonPost`；地图上关 Lumen |
 * | 昼夜 | 做循环（用户 2026-11-01 定，不按回合抽）：关键帧同 three.js 样张（夜 · 黎明 · 白天 · 黄昏），一圈「一天几秒」；太阳每「太阳几秒挪一次」才挪一下，免得阴影每帧重画 |
 * | 材质 | `Scripts/create_xw_lamb_look.py` 生成 |
 * ============================================================================
 */
/**
 * 鱼眼换算（同 `M_XWFisheyePost`，`Scripts/create_xw_lamb_look.py`）：屏幕上看到的点 d 显示的是渲染图里 d × (1 + K·|d|²) × Z 那一点。
 * 点格子要先 DisplayToRender 再反投影；把世界坐标投到屏幕上的标签、高亮要 RenderToDisplay。坐标以视口左上为原点、像素
 */
namespace XWFisheye
{
	XW_API float GetStrength();
	XW_API void SetStrength(float K);
	XW_API FVector2D DisplayToRender(const FVector2D& Px, const FVector2D& ViewSize);
	XW_API FVector2D RenderToDisplay(const FVector2D& Px, const FVector2D& ViewSize);
}

UCLASS(ClassGroup = XW)
class XW_API UXWLambLookComponent : public USceneComponent
{
	GENERATED_BODY()

public:
	UXWLambLookComponent();

	UPROPERTY(EditAnywhere, Category = "XW|画面", meta = (DisplayName = "自做灯光与天空（画风重做）"))
	bool bLambLook = true;

	UPROPERTY(EditAnywhere, Category = "XW|画面", meta = (DisplayName = "昼夜循环"))
	bool bCycle = true;

	UPROPERTY(EditAnywhere, Category = "XW|画面", meta = (DisplayName = "一天几秒", ClampMin = "10"))
	float DayLengthSeconds = 600.0f;

	UPROPERTY(EditAnywhere, Category = "XW|画面", meta = (DisplayName = "开局几点", ClampMin = "0", ClampMax = "24"))
	float StartHour = 10.0f;

	UPROPERTY(EditAnywhere, Category = "XW|画面", meta = (DisplayName = "太阳几秒挪一次", ClampMin = "0.1"))
	float SunStepSeconds = 2.0f;

	UPROPERTY(EditAnywhere, Category = "XW|画面", meta = (DisplayName = "太阳亮度倍数"))
	float SunScale = 3.0f;

	UPROPERTY(EditAnywhere, Category = "XW|画面", meta = (DisplayName = "天光亮度倍数"))
	float SkyScale = 1.0f;

	UPROPERTY(EditAnywhere, Category = "XW|画面", meta = (DisplayName = "曝光（2 的几次方）"))
	float ExposureBias = 0.0f;

	/** 三阶色的「一档满光」：受光亮度到它算最亮那档（后处理的 LightRef） */
	UPROPERTY(EditAnywhere, Category = "XW|画面", meta = (DisplayName = "三阶色满光亮度"))
	float ToonLightRef = 3.0f;

	UPROPERTY(EditAnywhere, Category = "XW|画面", meta = (DisplayName = "墨线宽（像素）"))
	float InkWidth = 1.4f;

	/** 鱼眼（用户 2026-11-02，咩咩启示录的镜头）：0 = 不弯；越大中间越鼓、四周越往下弯 */
	UPROPERTY(EditAnywhere, Category = "XW|画面", meta = (DisplayName = "鱼眼强度", ClampMin = "0", ClampMax = "0.5"))
	float FisheyeStrength = 0.12f;

	/** 现在几点（0 ~ 24） */
	float GetHour() const { return Hour; }
	/** 跳到几点，立刻重算光照 */
	void SetHour(float InHour);
	/** 世界里有没有开着的自做灯光 */
	static bool IsActiveIn(const UWorld* World);
	/** 这个世界要不要自做灯光：游戏地图（`AXWDemoGameMode`）且默认开着。`UXWLookSubsystem::SetLook` 用它决定加不加载演示关卡（渲染器生成在加载之后，只能看默认值） */
	static bool WantedIn(const UWorld* World);

protected:
	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type Reason) override;
	virtual void TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction) override;

private:
	void Build();
	void Apply(bool bMoveSun);

	UPROPERTY(Transient) TObjectPtr<UDirectionalLightComponent> Sun;
	UPROPERTY(Transient) TObjectPtr<USkyLightComponent> SkyLight;
	UPROPERTY(Transient) TObjectPtr<UExponentialHeightFogComponent> Fog;
	UPROPERTY(Transient) TObjectPtr<UStaticMeshComponent> Dome;
	UPROPERTY(Transient) TObjectPtr<UPostProcessComponent> Post;
	UPROPERTY(Transient) TObjectPtr<UMaterialInstanceDynamic> SkyMID;
	UPROPERTY(Transient) TObjectPtr<UMaterialInstanceDynamic> ToonMID;
	UPROPERTY(Transient) TObjectPtr<UMaterialInstanceDynamic> FisheyeMID;

	float Hour = 10.0f;
	float SinceSun = 0.0f;
	float SinceCapture = 0.0f;
	bool bBuilt = false;
};
