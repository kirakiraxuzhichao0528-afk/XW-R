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
 * 【动作（2026-11-02 用户定）】每次刷新把这段时间新发生的一起播，全体同时开始：
 *    换了格的沿路走过去（超过 3 格跑，一次最多 1.5 秒），到了再按 `RecentEvents` 播出手、挨打、闪避、技能、
 *    倒下（停在倒地）、胜利、成婚跳舞；人从注册表里没了 = 死了，留在原地播死亡再收回。
 *    「什么时候播什么」在这一层，纸娃娃只照着播（以后换 3D 模型这一层照用）；设置「快速动画」开着只留倒下与死亡。
 *    规则侧一行不改（用户定：不为动画加行为），方案 `DevDocs/5-Flow/Plans/方案草稿/角色动画.md`。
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

	virtual void Tick(float DeltaSeconds) override;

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

	/** ⭐ 站着时播的片段 */
	UPROPERTY(EditAnywhere, Category = "XW|纸娃娃")
	FName IdleClip = FName(TEXT("Idle"));

	/** 走一格几秒；一次移动最多几秒（格多就走快），超过几格换跑（2026-11-02 用户定 1.5 秒、超过 3 格跑） */
	UPROPERTY(EditAnywhere, Category = "XW|纸娃娃")
	float SecondsPerTile = 0.3f;
	UPROPERTY(EditAnywhere, Category = "XW|纸娃娃")
	float MaxMoveSeconds = 1.5f;
	UPROPERTY(EditAnywhere, Category = "XW|纸娃娃")
	int32 RunAboveTiles = 3;

	/** 挨打的眩晕只播几秒（包里没有受击动作，借眩晕的开头） */
	UPROPERTY(EditAnywhere, Category = "XW|纸娃娃")
	float HitSeconds = 0.4f;

	/** 战争迷雾的视角（玩家介入 E-5）：设了就只画这个文明自己的人和它正看得见的格上的人；空 = 全画 */
	FCivilizationHandle FogViewer;

private:
	/** ⚠️ 池子里空闲的（藏起来的）。⭐ 与 `ActiveByPerson` 的并集 = 所有生出来的 Actor */
	UPROPERTY(Transient)
	TArray<TObjectPtr<AXWCM2DCharacterActor>> FreePool;

	/** ⚠️ GC 用的强引用 —— ⭐ 下面那张表是裸指针（句柄不是 USTRUCT，进不了 UPROPERTY） */
	UPROPERTY(Transient)
	TArray<TObjectPtr<AXWCM2DCharacterActor>> AllSpawned;

	/** 排着的一个动作：片段、播几秒（0 = 片段本身多长）、播完停在最后一帧（倒下） */
	struct FAct
	{
		FName Clip;
		float Seconds = 0.0f;
		bool bHold = false;
	};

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

		/** 沿路走：路上每一格的站点（世界坐标，已加脚底），走了几秒、一共几秒 */
		TArray<FVector> Path;
		float PathTime = 0.0f;
		float PathSeconds = 0.0f;

		/** 走到了以后依次播的动作；正播的是第 0 个，播了几秒 */
		TArray<FAct> Acts;
		float ActTime = 0.0f;
		bool bActStarted = false;

		/** 倒着（重伤）：没事做时停在倒地，不回待机 */
		bool bDowned = false;
		FName Playing;
	};

	/** ⭐ 人 → 正摆着的那个 */
	TMap<FPersonHandle, FShown> ActiveByPerson;

	/** 死了的人：留在原地播完死亡再收回 */
	struct FDying
	{
		AXWCM2DCharacterActor* Actor = nullptr;
		float Left = 0.0f;
	};
	TArray<FDying> Dying;

	/** 播过的世界事件（同飘字的做法）；换了世界（读档、重开）现有的都当看过 */
	TSet<FString> SeenEvents;
	const FXWWorld* LastWorld = nullptr;

	/** 这一个人：开始播片段（同一个不重开）；找不到片段返回 false */
	bool Play(FShown& Shown, FName Clip);
	/** 片段多长（秒）；找不到返回 0 */
	float ClipSeconds(const FShown& Shown, FName Clip) const;
	/** 没事做时该播的：倒着就倒地，不然待机 */
	void Rest(FShown& Shown);
	/** 朝着世界里的某个方向（按镜头的左右翻面） */
	void FaceToward(FShown& Shown, const FVector& Delta) const;
	/** 按这一轮新发生的事件给看得见的人排动作 */
	void QueueEvents(FXWWorld& InWorld, bool bQuick);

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
