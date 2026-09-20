// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Subsystems/WorldSubsystem.h"
#include "XWLookSubsystem.generated.h"

class ULevelStreamingDynamic;

/**
 * ============================================================================
 * 观感关卡（天空 + 光照）—— 运行时切换（MF.1）
 * ============================================================================
 *
 * 【是什么】九张 `/Game/XW/Looks/XWLook_*`：素材包 demo 关卡整张复制过来，
 *    灯光 / 雾 / 后处理 / `BP_Skybox_Static` 都是 demo 原件（见 美术方案-定稿）。
 *
 * 【⭐ 怎么用】它们不是 World Partition 关卡，所以当**子关卡流式加载**：
 *    前端、开局第二页、暂停菜单三处共用这一个子系统。
 *
 * 【⚠️ 换完之后】渲染器要重跑「隐藏默认天空件」和「水面太阳方向」——
 *    后者读的是关卡里的 DirectionalLight，换了关卡就换了太阳。
 *    子系统在关卡显示出来时自动通知场景里所有 AXWMapRenderer。
 * ============================================================================
 */

/** 顺序 = 界面上的排列顺序。⚠️ 不要按枚举值存档，存 LevelName */
UENUM()
enum class EXWLook : uint8
{
	DaySunny,
	DaySoft,
	DayBackLit,
	DaySunnyDimBloom,
	DuskWarm,
	DuskDeepOrange,
	DuskGreen,
	NightDark,
	NightBright,

	Num UMETA(Hidden)
};

struct XW_API FXWLookInfo
{
	EXWLook Look;
	/** 关卡资产名，如 XWLook_DaySunny */
	const TCHAR* LevelName;
	/** 界面显示名 */
	FText DisplayName;
};

namespace XWLooks
{
	/** ⭐ 默认观感：DaySunny = 素材包 Demo_1（2026-09-16 用户定） */
	inline constexpr EXWLook Default = EXWLook::DaySunny;

	XW_API TConstArrayView<FXWLookInfo> GetAll();
	XW_API const FXWLookInfo& GetInfo(EXWLook Look);

	/** 长包名，如 /Game/XW/Looks/XWLook_DaySunny */
	XW_API FString GetPackageName(EXWLook Look);

	/** 按关卡名反查；找不到返回 false */
	XW_API bool FindByLevelName(const FString& LevelName, EXWLook& OutLook);
}

/** 界面上选了某个观感（暂停菜单、开局向导第三页共用） */
DECLARE_DELEGATE_OneParam(FOnXWLookSelected, EXWLook);

UCLASS()
class XW_API UXWLookSubsystem : public UWorldSubsystem
{
	GENERATED_BODY()

public:
	/** 只在游戏世界（含 PIE）里创建；编辑器世界不需要 */
	virtual bool DoesSupportWorldType(const EWorldType::Type WorldType) const override;

	/** 换观感：卸掉当前的，流式加载新的。同一个就什么都不做 */
	void SetLook(EXWLook Look);

	EXWLook GetCurrentLook() const { return CurrentLook; }
	bool HasLook() const { return Current != nullptr; }

private:
	UPROPERTY()
	TObjectPtr<ULevelStreamingDynamic> Current;

	EXWLook CurrentLook = EXWLook::Num;

	UFUNCTION()
	void HandleLevelShown();
};
