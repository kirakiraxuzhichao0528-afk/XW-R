// 理性之树与天空屏障（第一版落地 L9d；设计见地图渲染器卡「理性之树与天空屏障」，样张 RawAssets/UIProto/tree.html 第 3 版）。
//
// | 件 | 做法 |
// | --- | --- |
// | 树 | `Reason_Tree`（Scripts/three/build_reason.mjs → Scripts/import_reason_tree.py）摆在地图正中，底座 = 正中那格顶面 − 1 米；不占格、无碰撞（`PickTile` 不打碰撞，点穿到下面的格）；写自定义深度，迷雾后处理跳过它（同云海） |
// | 树根 | `Content/XW/Data/ReasonRoots.json` 的中线，建图时按地块顶面定高、现场生成管子（用户定甲：贴着地块走） |
// | 光叶、落叶、光束、薄雾 | 四件网格跟着树；光束、薄雾按镜头俯仰渐显（样张：光束 −33° ~ −9°、薄雾 −26° ~ −8°） |
// | 天上的枝 | `Reason_Sky`，半径 2800 米的天穹，跟着地图中心；不动 `BP_Skybox_Static` |
// | 外神的星 | 屏障外（`EGodPresence::Star`，犹格除外）一位一颗，方向按途径名散列、固定 |
// | 淡化 | 俯角比 −26° 更往下、且镜头到焦点那条线（水平）离树轴比树干外径 + 10 米还近 → 树、光叶淡到 1 成 |
// | 规则 | 每回合读屏障立着没有（屏障强度 1 / 0）、犹格清醒度（夹到 0 ~ 1；用户定乙：照读）；画面不写任何状态 |
#pragma once

#include "CoreMinimal.h"
#include "Components/SceneComponent.h"
#include "XWReasonTree.generated.h"

class FXWWorld;
class UInstancedStaticMeshComponent;
class UMaterialInstanceDynamic;
class UProceduralMeshComponent;
class UStaticMeshComponent;

UCLASS()
class XW_API UXWReasonTreeComponent : public USceneComponent
{
	GENERATED_BODY()

public:
	UXWReasonTreeComponent();

	UPROPERTY(EditAnywhere, Category = "XW|理性之树", meta = (DisplayName = "显示理性之树与天空屏障"))
	bool bShowReasonTree = true;

	/** 树干、树冠的水平粗细（高度不变）；1 = 样张的米数（地面处外径约 97 米） */
	UPROPERTY(EditAnywhere, Category = "XW|理性之树", meta = (DisplayName = "树粗细倍数", ClampMin = "0.3", ClampMax = "2.0"))
	float TreeThickness = 1.0f;

	/** 各件材质的「Glow」：无光照的自发光要抵掉画面曝光补偿 −0.5，按实机调 */
	UPROPERTY(EditAnywhere, Category = "XW|理性之树", meta = (DisplayName = "树亮度倍数"))
	float TreeGlow = 2.8f;

	UPROPERTY(EditAnywhere, Category = "XW|理性之树", meta = (DisplayName = "光叶亮度倍数"))
	float LeafGlow = 2.8f;

	UPROPERTY(EditAnywhere, Category = "XW|理性之树", meta = (DisplayName = "光束与薄雾亮度倍数"))
	float RayGlow = 2.8f;

	UPROPERTY(EditAnywhere, Category = "XW|理性之树", meta = (DisplayName = "天枝亮度倍数"))
	float BarrierGlow = 2.8f;

	UPROPERTY(EditAnywhere, Category = "XW|理性之树", meta = (DisplayName = "外神的星亮度倍数"))
	float StarGlow = 2.8f;

	/** 天空里亮着的比例（材质参数「屏障覆盖」；第一版固定） */
	UPROPERTY(EditAnywhere, Category = "XW|理性之树", meta = (DisplayName = "屏障覆盖", ClampMin = "0.0", ClampMax = "1.0"))
	float BarrierCover = 0.55f;

	/** 1 = 白天（天枝偏实心白、外神的星淡到四分之一）；现在的观感关卡都是白天天空，天色等美术升级时统一定 */
	UPROPERTY(EditAnywhere, Category = "XW|理性之树", meta = (DisplayName = "白天", ClampMin = "0.0", ClampMax = "1.0"))
	float Day = 1.0f;

	/** 建图后调用：Center = 树底座的 XY（渲染器局部坐标）与正中那格的顶面高度；GroundAt(X, Y) = 那一点的地块顶面（局部 Z） */
	void Build(const FVector& Center, TFunctionRef<float(float, float)> GroundAt);

	/** 每回合：屏障立着没有、犹格清醒度、屏障外的外神 */
	void RefreshState(const FXWWorld& World);

	/** 开发命令 `XW.Reason.*`：Cover / Strength / Sanity 临时覆盖，负数 = 回到规则读到的值 */
	void SetOverride(FName Param, float Value);
	void SetShown(bool bShow);

	virtual void TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction) override;

private:
	UStaticMeshComponent* MakeMesh(const TCHAR* Mesh, const TCHAR* Material, TObjectPtr<UMaterialInstanceDynamic>& OutMID);
	void BuildRoots(const FVector& Center, TFunctionRef<float(float, float)> GroundAt);
	void ApplyParams();

	UPROPERTY(Transient) TObjectPtr<UStaticMeshComponent> TreeMesh;
	UPROPERTY(Transient) TObjectPtr<UStaticMeshComponent> LeafMesh;
	UPROPERTY(Transient) TObjectPtr<UStaticMeshComponent> FallMesh;
	UPROPERTY(Transient) TObjectPtr<UStaticMeshComponent> RayMesh;
	UPROPERTY(Transient) TObjectPtr<UStaticMeshComponent> MistMesh;
	UPROPERTY(Transient) TObjectPtr<UStaticMeshComponent> SkyMesh;
	UPROPERTY(Transient) TObjectPtr<UInstancedStaticMeshComponent> StarLayer;
	UPROPERTY(Transient) TObjectPtr<UProceduralMeshComponent> RootMesh;

	UPROPERTY(Transient) TObjectPtr<UMaterialInstanceDynamic> TreeMID;
	UPROPERTY(Transient) TObjectPtr<UMaterialInstanceDynamic> LeafMID;
	UPROPERTY(Transient) TObjectPtr<UMaterialInstanceDynamic> FallMID;
	UPROPERTY(Transient) TObjectPtr<UMaterialInstanceDynamic> RayMID;
	UPROPERTY(Transient) TObjectPtr<UMaterialInstanceDynamic> MistMID;
	UPROPERTY(Transient) TObjectPtr<UMaterialInstanceDynamic> SkyMID;
	UPROPERTY(Transient) TObjectPtr<UMaterialInstanceDynamic> StarMID;

	/** 树底座（渲染器局部坐标） */
	FVector TreeBase = FVector::ZeroVector;
	bool bBuilt = false;

	// 每帧随镜头变的
	float TreeOpacity = 1.0f;
	float RayAmount = 0.0f;
	float MistAmount = 0.0f;

	// 每回合从规则读的；Override 不小于 0 时用它（开发命令）
	float BarrierStrength = 1.0f;
	float Sanity = 1.0f;
	float CoverOverride = -1.0f;
	float StrengthOverride = -1.0f;
	float SanityOverride = -1.0f;
};
