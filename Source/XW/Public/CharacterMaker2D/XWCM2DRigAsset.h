// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Engine/DataAsset.h"

class UPaperSprite;
#include "XWCM2DRigAsset.generated.h"

/**
 * 骨架里的一个节点 —— 对应原包 `Character.prefab` 的一个 GameObject。
 *
 * 【坐标已经转成 UE 的】Unity 的 XY 精灵平面对应 UE 的 XZ，1 Unity 单位 = 100 uu
 * （PaperSprite 的 PixelsPerUnrealUnit 定为 1，而原包按 100 像素 / 单位作图）。
 * Y 轴在 2D 里空出来，拿来当深度轴使。
 */
USTRUCT(BlueprintType)
struct FXWCM2DRigNode
{
	GENERATED_BODY()

	/**
	 * 短名（原包的 GameObject 名）。
	 * ⚠️ **不唯一**：分组节点 `Bow` 底下还有个精灵节点也叫 `Bow`，`Crossbow` 同理
	 * —— Unity 允许不同父节点下同名。所以层级关系不能用短名表达，见 Path / Parent。
	 * ⭐ 但 36 个**精灵节点**的短名彼此唯一，部件表因此仍然可以按短名引用它们。
	 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "CM2D")
	FName Name;

	/** 唯一路径，如 `Character/HandRight/Bow/Bow`。 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "CM2D")
	FName Path;

	/** 父节点的**路径**（不是短名）；根节点为 None。 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "CM2D")
	FName Parent;

	/** 到根的层数，根为 0。数组按前序排列，所以父节点一定排在子节点前面。 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "CM2D")
	int32 Depth = 0;

	/** 有没有挂精灵。43 个节点里 36 个有；其余（Character / HandRight / Ani_Eye 等）纯粹是分组。 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "CM2D")
	bool bHasRenderer = false;

	/**
	 * 原包里默认是否显示。
	 * ⚠️ 四个节点默认关着：`Bow_Line_Up/Down`、`Crossbow_Line_Up/Down` —— 只在装备弓/弩时才出现。
	 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "CM2D")
	bool bActiveByDefault = true;

	/**
	 * 原包的 2D 绘制序（1–13，从阴影到箭矢）。
	 * ⚠️ UE 没有 sortingOrder 这个概念，移植时一分为二：
	 *   1. 写进精灵组件的 `TranslucencySortPriority`
	 *   2. 同时按它给 Location.Y 一个微小偏移（见 Location）
	 * 两道保险 —— 半透明材质在 3D 里终究要靠深度排序，只给优先级在某些视角下会翻。
	 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "CM2D")
	int32 SortingOrder = 0;

	/** 相对父节点的位置（uu）。Y 分量是上面说的绘制序深度偏移，不是原包数据。 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "CM2D")
	FVector Location = FVector::ZeroVector;

	/**
	 * 相对父节点的旋转。
	 * ⚠️ Unity 的 2D 旋转绕 Z（屏幕法线），Paper2D 把精灵放在 UE 的 XZ 平面、
	 * 法线是 −Y，所以同一个转动在这里是绕 Y —— 也就是 **Pitch**。
	 * ⭐ 八个节点用到它，**全是武器**：剑 / 斧 / 钝器 / 矛 −15°，弩 / 法杖 −30°，
	 * 箭 −90°，弩箭 −4.3°。丢掉它的后果是所有武器平躺着，而不是斜握在手里。
	 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "CM2D")
	FRotator Rotation = FRotator::ZeroRotator;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "CM2D")
	FVector Scale = FVector::OneVector;

	/**
	 * 原包里精灵颜色的 alpha。
	 * ⚠️ 不是所有节点都是 1：`Shadow` 是 0.333，`Dead` 组（骨头 / 墓碑 / 幽灵）
	 * 和四只动画眼睛都是 0 —— 它们靠动画曲线淡入（S4 的事）。
	 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "CM2D")
	float DefaultAlpha = 1.0f;

	/**
	 * 原包 prefab 直接挂在这个渲染器上的图。36 个精灵节点里 19 个有。
	 * ⚠️ 其中 13 个**只能**从这里拿到图 —— `Body` / `Head` / `Shadow`、
	 * `Dead` 组（骨头 / 墓碑 / 幽灵）和四只表情眼从来不经过部件表。
	 * 少了它，建出来的角色没有身体、没有头、也没有影子。
	 * 另外 6 个（弓弦 / 弩弦 / Chest / Eye）随后会被部件表覆盖，设上无害。
	 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "CM2D")
	TSoftObjectPtr<UPaperSprite> DefaultSprite;
};

/**
 * ============================================================================
 * CM2D 骨架资产 —— 43 个节点的纸娃娃层级
 * ============================================================================
 *
 * 由 `Scripts/import_2d_cm_data.py` 从 `_parsed/rig.json` 填出来，
 * 数据源头是原包的 `Character.prefab`。
 *
 * 【用 DataAsset 而不是 DataTable】这 43 个节点是一棵有序的树，不是行集合：
 * 顺序有意义（前序，父在子前），整体只有一份。
 *
 * 【S3 怎么用】按 Nodes 顺序建 PaperSpriteComponent 树 —— 因为是前序，
 * 建到某个节点时它的父节点必定已经建好，一遍就能连完。
 * ============================================================================
 */
UCLASS(BlueprintType)
class XW_API UXWCM2DRigAsset : public UDataAsset
{
	GENERATED_BODY()

public:
	/** 1 Unity 单位换算成多少 uu（100）。记下来是为了 S4 的动画曲线用同一个尺度。 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "CM2D")
	float UnityToUU = 100.0f;

	/** 每级绘制序在深度轴上挪多远（uu，负值朝向相机）。 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "CM2D")
	float DepthStep = -0.5f;

	/** 前序排列：父节点一定在子节点之前。 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "CM2D")
	TArray<FXWCM2DRigNode> Nodes;

	/** 按唯一路径找节点；没有则返回 nullptr。 */
	const FXWCM2DRigNode* FindNodeByPath(FName InPath) const
	{
		return Nodes.FindByPredicate(
			[InPath](const FXWCM2DRigNode& N) { return N.Path == InPath; });
	}

	/**
	 * 按短名找**精灵**节点。
	 * ⚠️ 只在精灵节点里找 —— 短名在分组节点上会撞车（Bow / Crossbow）。
	 */
	const FXWCM2DRigNode* FindSpriteNode(FName InName) const
	{
		return Nodes.FindByPredicate(
			[InName](const FXWCM2DRigNode& N) { return N.bHasRenderer && N.Name == InName; });
	}
};
