// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Components/SceneComponent.h"
#include "CharacterMaker2D/XWCM2DTypes.h"
#include "CharacterMaker2D/XWCM2DAnimAsset.h"
#include "XWCM2DCharacterComponent.generated.h"

class UDataTable;
class UPaperSpriteComponent;
class UXWCM2DRigAsset;
class UXWCM2DAnimSetAsset;

/**
 * ============================================================================
 * CM2D 纸娃娃角色组件（CM2D.S3）
 * ============================================================================
 *
 * 按 `DA_CM2D_Rig` 建一棵 43 个节点的组件树，用 `DT_CM2D_Parts` 换装、染色，
 * 用 `DT_CM2D_Presets` 套预设。移植自原包的 `PartsManager.cs`。
 *
 * 【建树】43 个节点里 36 个有精灵（建 UPaperSpriteComponent），
 *   其余 7 个（Character / Dead / HandRight / HandLeft / Bow / Crossbow / Ani_Eye）
 *   只是分组（建 USceneComponent）。
 *   ⭐ 骨架数组是**前序**排列，父节点一定排在子节点前面，所以顺着建一遍就能连完。
 *
 * 【⚠️ 三条照搬原包的规则】不照搬会得到「看着像 bug、其实是行为不一致」的结果：
 *
 *   1. **短数组回退下标 0**（原 `PartsManager.ApplySprites`）。
 *      弓的两根弦各只有 1 张固定图，装第 8 款弓时弦仍取第 0 张。
 *
 *   2. **箭的联动是节点级的**（原 `SyncArrowVisibility`）。
 *      `Arrow` 节点跟 Bow 的可见性走，`Bolt` 节点跟 Crossbow 走；
 *      而 Arrow **类别**的可见性是两者的「或」。
 *
 *   3. **头发 / 头盔三态**（原 `SyncHelmetHairVisibility`）：
 *      | Hair 想要 | Helmet 可见 | 结果                          |
 *      | 是        | 是          | 藏 `Hair`，显 `Hair_Helmet`   |
 *      | 是        | 否          | 显 `Hair`，藏 `Hair_Helmet`   |
 *      | 否        | —           | 两个都藏                       |
 *      外加：换发型时 `HelmetHair` 的下标要跟着变（同款发型的头盔版）。
 *
 * 【⭐ 与原包不同的两处】都是用户 2026-09-18 定的：
 *
 *   1. **互斥做进组件**。原包的右手八种武器互斥在 UI 层（`PanelPartsControl`），
 *      `PartsManager` 自己不管。但八把武器叠在一只手上是无意义状态，
 *      而 3D 世界里的角色根本没有 UI 层替它把关 —— 见 `EquipFromGroup`。
 *      ⚠️ 底层的 `TogglePart` 仍然不做互斥，不把路堵死。
 *
 *   2. **Eye 参与染色**。源数据里 Eye 的 `canChangeColor` 是 0，
 *      所以这一组**推导不出来**，在 `BuildColorTargets` 里写死。见那里的注释。
 * ============================================================================
 */
UCLASS(ClassGroup = (XW), meta = (BlueprintSpawnableComponent))
class XW_API UXWCM2DCharacterComponent : public USceneComponent
{
	GENERATED_BODY()

public:
	UXWCM2DCharacterComponent();

	virtual void TickComponent(float DeltaTime, ELevelTick TickType,
		FActorComponentTickFunction* ThisTickFunction) override;

	// ---- 数据源（三个都必须指好，否则 BuildRig 什么也不做）----

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "CM2D")
	TObjectPtr<UXWCM2DRigAsset> Rig;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "CM2D")
	TObjectPtr<UDataTable> PartsTable;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "CM2D")
	TObjectPtr<UDataTable> PresetsTable;

	/**
	 * 建组件树并套上初始状态。
	 * ⚠️ 不在 OnRegister 里自动调 —— 什么时候建由使用方决定（S5 会定）。
	 * 重复调用先拆掉旧的再建。
	 *
	 * ⭐ CallInEditor：细节面板里会出现一个按钮。没有它，把 Actor 拖进关卡以后
	 * 在编辑器里**没有任何办法**把角色建出来（除非自己开蓝图调一次）。
	 */
	UFUNCTION(BlueprintCallable, CallInEditor, Category = "CM2D")
	void BuildRig();

	/** 是否已经建好（BuildRig 成功过）。 */
	UFUNCTION(BlueprintPure, Category = "CM2D")
	bool IsBuilt() const { return NodeComponents.Num() > 0; }

	// ---- 换装 ----

	/**
	 * 装上某类别的第 Index 件。下标会被 clamp 进 [0, PartCount-1]（原包同样 clamp）。
	 * 若该类别此前被卸下，会自动恢复可见。
	 */
	UFUNCTION(BlueprintCallable, Category = "CM2D")
	void EquipPart(EXWCM2DPartsType Type, int32 Index);

	/**
	 * 在一个互斥分组里装备：同组的其它类型会被藏起来。
	 * ⭐ 原包没有这个，互斥在 UI 层做；这里做进组件，理由见类注释。
	 */
	UFUNCTION(BlueprintCallable, Category = "CM2D")
	void EquipFromGroup(EXWCM2DUICategory Group, EXWCM2DPartsType Type, int32 Index);

	/** 卸下。⚠️ 只对 bCanToggle 的类别有效（Skin 和 Eye 摘不掉）。 */
	UFUNCTION(BlueprintCallable, Category = "CM2D")
	void UnequipPart(EXWCM2DPartsType Type);

	/** 单纯改可见性，不动下标，也不做互斥。 */
	UFUNCTION(BlueprintCallable, Category = "CM2D")
	void TogglePart(EXWCM2DPartsType Type, bool bNewVisible);

	// ---- 动画（S4）----

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "CM2D")
	TObjectPtr<UXWCM2DAnimSetAsset> AnimSet;

	/**
	 * 播一个片段（`Idle` / `Walk` / `Attack` …）。找不到返回 false。
	 * ⚠️ 与原包一样是**硬切**，没有过渡混合 —— 原包的 Animator 里
	 * 16 个状态之间根本没有过渡条件，靠代码 Play() 直接跳。
	 */
	UFUNCTION(BlueprintCallable, Category = "CM2D")
	bool PlayAnimation(FName ClipName);

	/** 停下，并把所有被动画驱动过的节点恢复成骨架里的静态姿势。 */
	UFUNCTION(BlueprintCallable, Category = "CM2D")
	void StopAnimation();

	/** 直接跳到片段内的某个时刻（秒）。给捏人界面拖时间轴预览用。 */
	UFUNCTION(BlueprintCallable, Category = "CM2D")
	void SetAnimationTime(float NewTime);

	UFUNCTION(BlueprintPure, Category = "CM2D")
	FName GetPlayingClip() const { return PlayingClip; }

	UFUNCTION(BlueprintPure, Category = "CM2D")
	float GetAnimationTime() const { return PlayTime; }

	UFUNCTION(BlueprintPure, Category = "CM2D")
	TArray<FName> GetClipNames() const;

	/** 播放速度倍率，1 为原速。 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "CM2D")
	float PlayRate = 1.0f;

	/** 片段里的事件到点时广播（`OnAttackHit` / `OnSkillHit`，另两个原包就没名字）。 */
	DECLARE_DYNAMIC_MULTICAST_DELEGATE_TwoParams(FXWCM2DAnimEventSignature,
		FName, ClipName, FName, EventName);

	UPROPERTY(BlueprintAssignable, Category = "CM2D")
	FXWCM2DAnimEventSignature OnAnimationEvent;

	// ---- 朝向与 billboard（S5a）----

	/**
	 * 开着的话，每帧把角色的水平朝向对准相机（HD-2D 那种做法）。
	 *
	 * ⭐ 只转 Yaw，Pitch / Roll 恒为 0 —— 角色**始终竖直站立**。
	 * 完全朝向相机（连俯仰也跟）在俯视角下会让角色躺倒对着你，很怪。
	 *
	 * ⚠️ 这套美术每个部件**只有一套图**（没有正面 / 侧面 / 背面之分），
	 * 所以 billboard 不是一个选项，而是唯一合理的用法。
	 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "CM2D|Billboard")
	bool bBillboard = true;

	/**
	 * 角色朝左还是朝右。靠整体水平翻转实现。
	 * ⚠️ 翻转会把武器一起镜像（右手剑变左手剑）—— 水平翻转的固有结果，
	 * 原包从不做这件事，所以也没有现成对策。
	 */
	UFUNCTION(BlueprintCallable, Category = "CM2D|Billboard")
	void SetFacingRight(bool bRight);

	UFUNCTION(BlueprintPure, Category = "CM2D|Billboard")
	bool IsFacingRight() const { return bFacingRight; }

	/**
	 * 朝向相机所需的 Yaw。
	 * ⭐ 做成静态纯函数是为了能脱离真实相机验证 —— 命令行下没有玩家相机。
	 */
	UFUNCTION(BlueprintPure, Category = "CM2D|Billboard")
	static float ComputeBillboardYaw(const FVector& CameraLocation, const FVector& SelfLocation);

	/** 立刻按给定相机位置摆好朝向，不等 Tick。 */
	UFUNCTION(BlueprintCallable, Category = "CM2D|Billboard")
	void FaceCamera(const FVector& CameraLocation);

	/**
	 * 弓弦 / 弩弦的颜色。默认取美术自己的描边色（纯黑，弓身贴图里出现 2737 次）。
	 * ⚠️⚠️ **原包没有这项数据** —— 四张弦的原图是纯白 (255,255,255)，
	 *   prefab 里 36 个 SpriteRenderer 的 m_Color 全是白色，
	 *   染色目标也只有 Skin / Hair / Eye / Beard 四个，弦不在其中。
	 *   染深色是用户 2026-09-19 定的**主动偏离**，性质同 Eye 染色那次。
	 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "CM2D|Character")
	FLinearColor BowstringColor = FLinearColor::Black;

	/** 四个弦节点：Bow / Crossbow 各两根。 */
	static bool IsBowstringNode(FName NodeName);

	/** 建好的角色在本地空间的包围盒高度（uu），用来跟格子尺寸对比。 */
	UFUNCTION(BlueprintPure, Category = "CM2D|Billboard")
	float GetCharacterHeight() const;

	/**
	 * 可见精灵的世界 Z 上下界。返回 false 表示一张可见精灵都没有。
	 * ⚠️ 别拿 `GetActorBounds` 代替：它把**隐藏**的武器和 Dead 组也算进去，
	 *   实测能把包围盒从 100 uu 撑到 145 uu，用来对相机或对地面都会偏。
	 */
	UFUNCTION(BlueprintCallable, Category = "CM2D|Billboard")
	bool GetVisibleBoundsWorldZ(float& OutMinZ, float& OutMaxZ) const;

	// ---- 染色 ----

	UFUNCTION(BlueprintCallable, Category = "CM2D")
	void SetColorTarget(EXWCM2DColorTarget Target, FLinearColor Color);

	UFUNCTION(BlueprintPure, Category = "CM2D")
	FLinearColor GetColorTarget(EXWCM2DColorTarget Target) const;

	// ---- 预设 ----

	/**
	 * 把当前装扮导出成一条预设。
	 * ⭐ 捏人关卡靠它把捏好的角色存下来 —— 原包的 `CharacterPrefabSaver` 也是这么做的
	 * （`partsManager.ToPresetItem()`），因为「一个角色」本质上就是
	 * 18 条 type+index 加 4 个染色目标。
	 */
	UFUNCTION(BlueprintPure, Category = "CM2D")
	FXWCM2DPresetRow ExportCurrentAsPreset() const;

	/** 套一套预设（行名如 `Preset_00`）。找不到该行返回 false。 */
	UFUNCTION(BlueprintCallable, Category = "CM2D")
	bool ApplyPreset(FName PresetRow);

	// ---- 查询（也是验证脚本的入口）----

	UFUNCTION(BlueprintPure, Category = "CM2D")
	int32 GetPartCount(EXWCM2DPartsType Type) const;

	UFUNCTION(BlueprintPure, Category = "CM2D")
	int32 GetActiveIndex(EXWCM2DPartsType Type) const;

	UFUNCTION(BlueprintPure, Category = "CM2D")
	bool IsPartVisible(EXWCM2DPartsType Type) const;

	/** 建好的节点组件数（应为 43）。 */
	UFUNCTION(BlueprintPure, Category = "CM2D")
	int32 GetNodeCount() const { return NodeComponents.Num(); }

	/** 所有节点名，建树顺序。 */
	UFUNCTION(BlueprintPure, Category = "CM2D")
	TArray<FName> GetNodeNames() const;

	/**
	 * 某节点当前挂着的精灵资产名；节点不存在、不是精灵节点或没挂图时返回 NAME_None。
	 * ⭐ 验证脚本靠这个把十套预设逐节点比对回 presets.json。
	 */
	UFUNCTION(BlueprintPure, Category = "CM2D")
	FName GetSpriteNameOnNode(FName NodeName) const;

	/** 某节点当前是否可见（沿父链累积）。 */
	UFUNCTION(BlueprintPure, Category = "CM2D")
	bool IsNodeVisible(FName NodeName) const;

	/** 某节点当前的精灵颜色；不是精灵节点时返回白色。 */
	UFUNCTION(BlueprintPure, Category = "CM2D")
	FLinearColor GetNodeColor(FName NodeName) const;

	// 下面三个按**完整路径**取当前变换，供验证脚本把求值结果读回来比对。
	// 分组节点（HandRight / Bow）也被动画驱动，所以不能只暴露精灵节点。

	UFUNCTION(BlueprintPure, Category = "CM2D")
	FVector GetNodeRelativeLocation(FName NodePath) const;

	UFUNCTION(BlueprintPure, Category = "CM2D")
	FRotator GetNodeRelativeRotation(FName NodePath) const;

	UFUNCTION(BlueprintPure, Category = "CM2D")
	FVector GetNodeRelativeScale(FName NodePath) const;

	/**
	 * 节点的相对旋转**作用在 +X 上**的结果。
	 * ⚠️ 验证旋转不能直接比 Pitch 数值：`FRotator` 的 Pitch 规范范围是 [−90, 90]，
	 * 超出的角度会被改写成「Pitch 折返 + Yaw/Roll 各 +180」的等价表示 ——
	 * 设进去 136.1°，读回来是 43.9°。而这套动画里 568 个欧拉关键帧有 75 个超过 ±90°
	 * （挥砍本来就会抡过头顶）。比较「转出来的向量」才与表示无关。
	 */
	UFUNCTION(BlueprintPure, Category = "CM2D")
	FVector GetNodeRotatedForward(FName NodePath) const;

private:
	/**
	 * 节点**路径** → 组件。分组节点是 USceneComponent，其余是 UPaperSpriteComponent。
	 * ⚠️ 键是路径不是短名：分组节点 `Bow` 和它底下的精灵节点 `Bow` 同名，
	 * 用短名做键会互相覆盖，换装时就可能改到错的那个。
	 */
	UPROPERTY(Transient)
	TMap<FName, TObjectPtr<USceneComponent>> NodeComponents;

	/**
	 * 短名 → 精灵组件。部件表按短名引用渲染器，这里给它一个直达入口。
	 * ⭐ 只登记精灵节点，所以不会有 Bow / Crossbow 那种撞车。
	 */
	UPROPERTY(Transient)
	TMap<FName, TObjectPtr<UPaperSpriteComponent>> SpriteByName;

	/** 建树顺序（路径），用于稳定地枚举。 */
	UPROPERTY(Transient)
	TArray<FName> NodeOrder;

	UPROPERTY(Transient)
	TMap<EXWCM2DPartsType, int32> ActiveIndices;

	UPROPERTY(Transient)
	TMap<EXWCM2DPartsType, bool> Visibility;

	UPROPERTY(Transient)
	TMap<EXWCM2DColorTarget, FLinearColor> Colors;

	/** 染色目标 → 受它影响的节点。BuildColorTargets 填。 */
	TMap<EXWCM2DColorTarget, TArray<FName>> ColorNodes;

	/** 分组 → 组内的类型。从部件表推导。 */
	TMap<EXWCM2DUICategory, TArray<EXWCM2DPartsType>> GroupTypes;

	UPROPERTY(Transient)
	bool bFacingRight = true;

	/** 当前片段名；NAME_None 表示没在播。 */
	UPROPERTY(Transient)
	FName PlayingClip;

	UPROPERTY(Transient)
	float PlayTime = 0.0f;

	/** 上一帧的时间，用来判断哪些事件在这一步里被跨过。 */
	float LastEventTime = 0.0f;

	/** 被动画动过的节点，StopAnimation 时按它恢复静态姿势。 */
	TSet<FName> AnimatedNodes;

	/** 部件开关轨道（怪物包）动过的节点：动之前显不显示，归位时照它恢复 */
	TMap<FName, bool> VisibleBeforeAnim;

	/** 逐帧换贴图轨道（怪物包）换过的精灵：换之前是哪张，归位时照它恢复 */
	UPROPERTY(Transient)
	TMap<FName, TObjectPtr<UPaperSprite>> SpriteBeforeAnim;

	void DestroyRig();
	void BuildColorTargets();
	void InitState();

	void EvaluateAnimation(float Time);
	void FireEventsBetween(const FXWCM2DAnimClip& Clip, float From, float To);
	void RestoreRestPose();

	const FXWCM2DPartCategoryRow* FindRow(EXWCM2DPartsType Type) const;
	UPaperSpriteComponent* FindSpriteComp(FName NodeName) const;

	/** 把该类别所有渲染器切到第 Index 件（短数组回退 0）。 */
	void ApplySprites(const FXWCM2DPartCategoryRow& Row, int32 Index);

	/** 整个类别的渲染器节点一起显隐。 */
	void SetCategoryVisible(const FXWCM2DPartCategoryRow& Row, bool bNewVisible);

	void SyncArrowVisibility();
	void SyncHelmetHairVisibility();
	void ApplyColorToTarget(EXWCM2DColorTarget Target, FLinearColor Color);

	static bool IsHandRightWeapon(EXWCM2DPartsType Type);
};
