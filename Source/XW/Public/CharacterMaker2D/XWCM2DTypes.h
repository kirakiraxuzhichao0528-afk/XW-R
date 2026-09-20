// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Engine/DataTable.h"
#include "XWCM2DTypes.generated.h"

class UPaperSprite;
class UTexture2D;

/**
 * ============================================================================
 * CM2D 数据类型 —— 2D 纸娃娃角色（移植自 Layer Lab「2D Minimal - Character Maker」）
 * ============================================================================
 *
 * 【这些类型从哪来】`Scripts/parse_unity_charactermaker.py` 解析原包的
 *   `Character.prefab`（骨架）+ `DemoScene.unity`（部件表）+ `PresetData.asset`（预设），
 *   产出三个 JSON，再由 `Scripts/import_2d_cm_data.py` 填进这里定义的资产。
 *
 * 【⚠️ 枚举序号必须与 Unity 一致】原包的预设（PresetData）存的是
 *   `type`（PartsType 序号）+ `index`（类别数组下标），**没有名字也没有 GUID**。
 *   序号一改，十套预设装扮全部错位，而且错的方式是「穿错装备」——画面上看着像美术问题，
 *   很难回溯到这里。EXWCM2DPartsType 的每一项都显式写死序号就是为了钉住这件事。
 *
 * 【为什么部件用软引用】443 个 PaperSprite 背后是 899 张无压缩纹理（约 55 MB）。
 *   硬引用会让「翻开部件表」等于「把整包资产拉进内存」，而换装实际只需要其中几件。
 *
 * 【模块归属】依赖 Paper2D / Engine，**只能在 XW，不能进 XWCore**（XWCore 不依赖 Engine）。
 * ============================================================================
 */

/** 部件类型。⚠️ 序号与 Unity 的 `PartsType` 逐一对应，不可改动、不可插入。 */
UENUM(BlueprintType)
enum class EXWCM2DPartsType : uint8
{
	Eye         = 0,
	Hair        = 1,
	Helmet      = 2,
	Beard       = 3,
	Chest       = 4,
	Sword       = 5,
	Axe         = 6,
	Bow         = 7,
	Shield      = 8,
	Wand        = 9,
	Staff       = 10,
	Spear       = 11,
	Blunt       = 12,
	Crossbow    = 13,
	SubItem     = 14,
	Arrow       = 15,
	HelmetHair  = 16,
	Skin        = 17,

	Count       = 18 UMETA(Hidden)
};

/**
 * 捏人界面的分组。⚠️ 与 Unity 的 `UICategory` 对应，但**多一个 None**：
 * 原包里 Arrow 和 HelmetHair 不属于任何分组 —— 玩家不直接选它们，
 * Arrow 跟随弓/弩、HelmetHair 跟随头盔自动切换。
 * None 不参与序列化，加在末尾不影响兼容。
 */
UENUM(BlueprintType)
enum class EXWCM2DUICategory : uint8
{
	Hair      = 0,
	Eye       = 1,
	Beard     = 2,
	Skin      = 3,
	Helmet    = 4,
	Chest     = 5,
	HandRight = 6,
	HandLeft  = 7,

	None      = 8 UMETA(DisplayName = "不进界面")
};

/** 染色目标。⚠️ 序号与 Unity 的 `ColorTargetType` 一致（预设里按序号存）。 */
UENUM(BlueprintType)
enum class EXWCM2DColorTarget : uint8
{
	Skin  = 0,
	Hair  = 1,
	Eye   = 2,
	Beard = 3,

	Count = 4 UMETA(Hidden)
};

/**
 * 一个类别里的一个渲染器槽位。
 *
 * ⚠️ **一件装备可能要同时改好几个节点**，这是这个结构存在的原因：
 *   - 弓：`Bow`(13 张可选) + `Bow_Line_Up`(1 张固定弓弦) + `Bow_Line_Down`(1 张)
 *   - 弩：`Crossbow`(10) + `Crossbow_Down`(10，与前者同下标同款) + 两条固定弦
 *   - 箭：`Arrow`(10) + `Bolt`(10)
 *
 * 【下标怎么用】Sprites 短于该类别的 PartCount 时（固定装饰件只有 1 张），
 * 下标**回退到 0**，与原包 `PartsManager.cs:532` 的行为一致。
 */
USTRUCT(BlueprintType)
struct FXWCM2DRendererSlot
{
	GENERATED_BODY()

	/** 目标节点名，对应骨架里的节点（如 `Bow_Line_Up`）。 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "CM2D")
	FName Node;

	/** 该节点的可选图。长度可能小于类别的 PartCount，见上面的下标回退。 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "CM2D")
	TArray<TSoftObjectPtr<UPaperSprite>> Sprites;
};

/**
 * 部件表的一行 = 一个类别。行名用类型名（Eye / Hair / …）。
 *
 * 【为什么一行是一个类别而不是一个部件】换装的查询是
 * 「给定 (类型, 下标) → 该类别每个渲染器各自该用哪张图」，本身就是嵌套的；
 * 摊平成 426 行后每次换装都要重新聚合。
 */
USTRUCT(BlueprintType)
struct FXWCM2DPartCategoryRow : public FTableRowBase
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "CM2D")
	EXWCM2DPartsType Type = EXWCM2DPartsType::Eye;

	/** 原包里的显示名。 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "CM2D")
	FString DisplayName;

	/** 属于捏人界面的哪个分组；None 表示不进界面（Arrow / HelmetHair）。 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "CM2D")
	EXWCM2DUICategory UICategory = EXWCM2DUICategory::None;

	/** 能不能卸下。⚠️ Skin 和 Eye 是 false —— 脸和身体不能摘。 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "CM2D")
	bool bCanToggle = true;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "CM2D")
	bool bCanChangeColor = false;

	/** 仅当 bCanChangeColor 为真时有意义。 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "CM2D", meta = (EditCondition = "bCanChangeColor"))
	EXWCM2DColorTarget ColorTarget = EXWCM2DColorTarget::Skin;

	/** 原包标记：是否跨主题共用。移植暂时只是带着，没有用到。 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "CM2D")
	bool bIsCommon = false;

	/**
	 * 可选件数 = 各渲染器 Sprites 长度的**最大值**。
	 * ⚠️ 取最大而不是取第一个：弓的 `Bow_Line_Up` 只有 1 张固定图，
	 * 若按它算，整类弓就只剩 1 件可选（原包 `PartsCategory.SpriteCount` 同样取 max）。
	 * ⚠️ Skin 是 0 —— 皮肤不换图，只换色。
	 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "CM2D")
	int32 PartCount = 0;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "CM2D")
	TArray<FXWCM2DRendererSlot> Renderers;

	/**
	 * 界面用的小图，下标与部件下标对应。
	 * ⚠️ Arrow 这一类是**空的**：原包里它的 15 个缩略图引用全部指向不存在的资源
	 * （而且数量 15 与实际 10 件也对不上）。无害 —— Arrow 不进界面。
	 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "CM2D")
	TArray<TSoftObjectPtr<UTexture2D>> Thumbnails;
};

/** 预设里的一个部件槽位。 */
USTRUCT(BlueprintType)
struct FXWCM2DPresetSlot
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "CM2D")
	EXWCM2DPartsType Type = EXWCM2DPartsType::Eye;

	/** 原始下标，**-1 表示不装备**。 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "CM2D")
	int32 Index = -1;

	/**
	 * 实际生效的下标。通常等于 Index；越界时为 0。
	 * ⚠️ 原包有四套预设的 Arrow 下标是 10 而实际只有 10 件（0–9），
	 * `PartsManager.cs:532` 对越界的处理就是回退到 0。这里把回退的结果记下来，
	 * 免得运行时再判一次、也免得有人以为这是解析错误。
	 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "CM2D")
	int32 UsedIndex = -1;

	/** 是否发生了上述回退。 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "CM2D")
	bool bClamped = false;
};

/** 预设里的一项染色。 */
USTRUCT(BlueprintType)
struct FXWCM2DPresetColor
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "CM2D")
	EXWCM2DColorTarget Target = EXWCM2DColorTarget::Skin;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "CM2D")
	FLinearColor Color = FLinearColor::White;
};

/** 预设表的一行 = 一套装扮（原包自带十套）。 */
USTRUCT(BlueprintType)
struct FXWCM2DPresetRow : public FTableRowBase
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "CM2D")
	TArray<FXWCM2DPresetSlot> Parts;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "CM2D")
	TArray<FXWCM2DPresetColor> Colors;
};
