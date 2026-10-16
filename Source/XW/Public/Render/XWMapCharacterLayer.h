// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "Entity/EntityHandles.h"
#include "XWMapCharacterLayer.generated.h"

class AXWCM2DCharacterActor;
class AXWMapRenderer;
class FXWWorld;

/**
 * ============================================================================
 * ⭐⭐ 纸娃娃层：把**地图上的人**摆成真正的 2D 角色（2026-09-21）
 * ============================================================================
 *
 * 【为什么需要这一层】
 *   ⚠️⚠️ CM2D 做完 S5a（billboard）与 S5b（捏人关卡）之后，
 *      纸娃娃**只活在捏人关卡里** —— ⭐ 游戏地图上能出现的只有四层白膜，
 *      于是用户的说法是「投放的角色在地图上还不可见」。⭐⭐ 这一层就是那座桥：
 *      模拟层的人 → `AXWCM2DCharacterActor`。
 *
 * 【三条设计】
 *
 *   ① ⭐⭐ **按人复用 Actor，不每回合重建**。
 *      ⚠️ `BuildRig` 一次建 43 个组件，50 个人就是 2000 多个 ——
 *      ⭐ 每回合重建一遍会卡到没法看。走池子：人还在就只挪位置，
 *      ⚠️ 人不在地图上了（进城 / 死了）才收回池子。
 *
 *   ② ⭐ **有上限**（`MaxCharacters`）。⚠️ 地图上的人会越来越多，
 *      而每个人 36 张精灵。⭐⭐ 超过上限时**不是悄悄少画几个**：
 *      ⚠️ 白膜层会保持开着，那些人仍然看得见，只是没有脸。
 *
 *   ③ ⚠️⚠️ **摆不出来就退回白膜**。素材没导入、数据资产缺失时
 *      `RefreshFromWorld` 返回 false，⭐ 调用方据此把白膜层开回来 ——
 *      ⭐⭐ 「一个人都看不见」这个症状，这个工程已经踩过太多次。
 *
 * 【⚠️ 外观从哪来】`FXWWorld::GetOrRollAppearance()`（外观旁表，旧 H-12），
 *    经 `XWCM2DAppearance::ApplyToCharacter()` 翻成部件下标。
 *    ⭐ 旁表是**懒滚**的，所以这一层第一次看见某个人时才会滚出他的长相，
 *    ⚠️ 而那用的是独立随机流 —— **不会**因为"看了谁一眼"改变整局走向。
 * ============================================================================
 */
UCLASS()
class XW_API AXWMapCharacterLayer : public AActor
{
	GENERATED_BODY()

public:
	AXWMapCharacterLayer();

	/**
	 * ⭐ 按当前世界摆一遍人。⚠️ 每回合调一次，和 `RefreshMarkers` 同一个时机。
	 *
	 * @return 是否真的把纸娃娃摆出来了。⚠️ false = 素材缺失之类，
	 *         ⭐ 调用方要把白膜层开回来。
	 */
	bool RefreshFromWorld(FXWWorld& InWorld, const AXWMapRenderer& InRenderer);

	/** ⭐ 全部收回（换局 / 读档前）。⚠️ 不销毁 Actor，留着下一局用 */
	void ReleaseAll();

	/** ⭐ 当前摆着几个 */
	int32 GetShownCount() const { return ActiveByPerson.Num(); }

	/**
	 * ⭐ 同时最多摆几个纸娃娃。
	 *
	 * ⚠️ 默认 120：2026-09-20 的实机读数是 200 回合时地图上 47 人，
	 *    ⭐ 留了两倍多的余量；⚠️ 再多就要先量帧数再往上调。
	 */
	UPROPERTY(EditAnywhere, Category = "XW|纸娃娃")
	int32 MaxCharacters = 120;

	/**
	 * ⭐ 角色缩放。⚠️ 默认 1.0 —— 实测角色 100.3 uu、格子半径 115.47，
	 *    比值 0.87（CM2D.S5a），**本来就合适**，不需要缩。
	 */
	UPROPERTY(EditAnywhere, Category = "XW|纸娃娃")
	float CharacterScale = 1.0f;

	/** ⭐ 站着时播的片段。⚠️ 走动那块还没接（人每回合是瞬移的），先一律 Idle */
	UPROPERTY(EditAnywhere, Category = "XW|纸娃娃")
	FName IdleClip = FName(TEXT("Idle"));

	/** 战争迷雾的视角（玩家介入 E-5）：设了就只画这个文明自己的人和它正看得见的格上的人；空 = 全画 */
	FCivilizationHandle FogViewer;

private:
	/** ⚠️ 池子里空闲的（藏起来的）。⭐ 与 `ActiveByPerson` 的并集 = 所有生出来的 Actor */
	UPROPERTY(Transient)
	TArray<TObjectPtr<AXWCM2DCharacterActor>> FreePool;

	/** ⚠️ GC 用的强引用 —— ⭐ 下面那张表是裸指针（句柄不是 USTRUCT，进不了 UPROPERTY） */
	UPROPERTY(Transient)
	TArray<TObjectPtr<AXWCM2DCharacterActor>> AllSpawned;

	/** ⭐ 正摆着的一个人 */
	struct FShown
	{
		/** ⚠️ 裸指针，生命周期由 `AllSpawned` 兜着 */
		AXWCM2DCharacterActor* Actor = nullptr;

		/** ⭐ 上一次摆在哪一格 —— ⚠️ 没挪窝就不用重设变换（43 个组件跟着动） */
		int32 Tile = INDEX_NONE;

		/**
		 * ⭐⭐ 原点到**脚底**的距离（缩放 1 时）。
		 *
		 * ⚠️⚠️ 量一次就存下来 —— ⭐ `GetVisibleBoundsWorldZ` 要遍历 36 个精灵组件，
		 *    ⚠️ 51 个人每回合各量一遍，实测刷新要 30 ms 以上。
		 *    ⭐ 换装会让它变，⚠️ 但换装这件事现在**根本不发生**（人的长相不变）。
		 */
		float FootOffset = 0.0f;
	};

	/** ⭐ 人 → 正摆着的那个 */
	TMap<FPersonHandle, FShown> ActiveByPerson;

	/** ⚠️ 已经出过一次声的警告不再重复刷屏 */
	bool bWarnedNoAssets = false;
	bool bWarnedCapped = false;

	/** ⭐ 上一次出声报过的人数 —— ⚠️ 变了才再报一次 */
	int32 LastLoggedCount = -1;

	/** ⭐ 取一个可用的 Actor（池子空就新生一个）。⚠️ 建不出来返回 nullptr */
	AXWCM2DCharacterActor* Acquire();

	/** ⭐ 收回池子：藏起来、挪到一边，⚠️ 不销毁（下次还要用） */
	void Release(AXWCM2DCharacterActor* Actor);

	/**
	 * ⭐ 把人摆到格子上。
	 * ⚠️⚠️ 原点**不是脚底**（原点在影子那一层），⭐ 所以要量可见包围盒再顶上去 ——
	 *    捏人关卡踩过这个坑（角色浮空），这里照它的做法来。
	 * ⚠️ `InOutFootOffset` 为 0 时现量一次并写回；⭐ 之后每回合直接用那个数。
	 */
	void PlaceOnTile(AXWCM2DCharacterActor* Actor, const FVector& StandAnchor,
		float& InOutFootOffset);
};
