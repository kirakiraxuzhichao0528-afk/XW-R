// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Engine/DataAsset.h"
class UPaperSprite;
#include "XWCM2DAnimAsset.generated.h"

/** 一条曲线上的一个关键帧。切线是**每秒变化量**，不是归一化的。 */
USTRUCT(BlueprintType)
struct FXWCM2DAnimKey
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "CM2D")
	float Time = 0.0f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "CM2D")
	float Value = 0.0f;

	/**
	 * 进入这一帧的切线（Unity 的 inSlope）。
	 * ⚠️ 名字刻意避开 `InSlope`：UE 的 Python 绑定会把 `In` 当成输入参数前缀
	 * **剥掉**，`InSlope` 在 Python 里会变成 `slope`，而 `OutSlope` 不受影响 ——
	 * 一对本该对称的字段变成一个叫 `slope`、一个叫 `out_slope`，很容易写错。
	 * ⭐ 用 UE 自己 `FRichCurveKey` 的叫法（Arrive/Leave），语义也更准。
	 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "CM2D")
	float ArriveTangent = 0.0f;

	/** 离开这一帧的切线（Unity 的 outSlope）。 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "CM2D")
	float LeaveTangent = 0.0f;
};

/** 单通道曲线，按时间升序。 */
USTRUCT(BlueprintType)
struct FXWCM2DAnimCurve
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "CM2D")
	TArray<FXWCM2DAnimKey> Keys;

	/**
	 * 三次 Hermite 求值，与 Unity 的 AnimationCurve 一致。
	 *
	 * ⚠️ **不能退化成线性插值**：1704 个关键帧里约 10% 的切线非零，
	 * 线性插值出来的动作会明显发僵。
	 * ⭐ 原包所有关键帧的 weightedMode 都是 0，所以用标准形式即可，不必处理加权切线。
	 */
	float Eval(float Time) const
	{
		const int32 Num = Keys.Num();
		if (Num == 0)
		{
			return 0.0f;
		}
		if (Num == 1 || Time <= Keys[0].Time)
		{
			return Keys[0].Value;
		}
		if (Time >= Keys[Num - 1].Time)
		{
			return Keys[Num - 1].Value;
		}

		// 关键帧按时间升序，二分找到 Time 落在哪一段。
		int32 Lo = 0;
		int32 Hi = Num - 1;
		while (Hi - Lo > 1)
		{
			const int32 Mid = (Lo + Hi) / 2;
			if (Keys[Mid].Time <= Time) { Lo = Mid; } else { Hi = Mid; }
		}

		const FXWCM2DAnimKey& K0 = Keys[Lo];
		const FXWCM2DAnimKey& K1 = Keys[Hi];
		const float Dt = K1.Time - K0.Time;
		if (Dt <= KINDA_SMALL_NUMBER)
		{
			return K1.Value;
		}
		const float T = (Time - K0.Time) / Dt;
		const float T2 = T * T;
		const float T3 = T2 * T;

		// 切线存的是「每秒变化量」，乘上段长才是这一段里的增量。
		const float M0 = K0.LeaveTangent * Dt;
		const float M1 = K1.ArriveTangent * Dt;

		const float H00 = 2.0f * T3 - 3.0f * T2 + 1.0f;
		const float H10 = T3 - 2.0f * T2 + T;
		const float H01 = -2.0f * T3 + 3.0f * T2;
		const float H11 = T3 - T2;

		return H00 * K0.Value + H10 * M0 + H01 * K1.Value + H11 * M1;
	}

	bool IsEmpty() const { return Keys.Num() == 0; }
};

/** 一条轨道驱动哪一类通道。 */
UENUM(BlueprintType)
enum class EXWCM2DTrackKind : uint8
{
	Position   = 0,
	/** 只有 Pitch 有值（Unity 的 2D 旋转绕 Z，在这里是绕 Y）。 */
	Euler      = 1,
	Scale      = 2,
	/** 精灵颜色的 alpha；只用 X 通道。 */
	ColorAlpha = 3,
	/**
	 * 部件开关（原包 m_IsActive，怪物包才有：受击闪光、攻击特效、死亡碎块）；只用 X 通道，
	 * 0 = 藏、1 = 显示，阶跃（不插值）。低模地图美术 M-4a
	 */
	Active     = 4,
	/**
	 * 逐帧换贴图（原包 m_PPtrCurves，怪物包的火苗）；X 通道的值是 Sprites 的下标，阶跃。M-4a
	 */
	Sprite     = 5
};

/** 一条轨道 = 一个节点的一类通道。 */
USTRUCT(BlueprintType)
struct FXWCM2DAnimTrack
{
	GENERATED_BODY()

	/**
	 * 目标节点的**完整路径**（`Character/HandRight/Sword`）。
	 * ⭐ Unity 的动画路径本来就是完整路径，正好对上骨架的 Path 索引。
	 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "CM2D")
	FName Node;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "CM2D")
	EXWCM2DTrackKind Kind = EXWCM2DTrackKind::Position;

	/** Position/Scale 用三条；Euler 只用 X（Pitch）；ColorAlpha 只用 X。 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "CM2D")
	FXWCM2DAnimCurve X;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "CM2D")
	FXWCM2DAnimCurve Y;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "CM2D")
	FXWCM2DAnimCurve Z;

	/** 只有 Sprite 轨道用：逐帧要换上的贴图，X 通道的值是这里的下标 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "CM2D")
	TArray<TSoftObjectPtr<UPaperSprite>> Sprites;
};

/** 动画事件：到点了广播一次。 */
USTRUCT(BlueprintType)
struct FXWCM2DAnimEvent
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "CM2D")
	float Time = 0.0f;

	/** 原包的函数名，如 `OnAttackHit`；两个事件在原包里就没有名字。 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "CM2D")
	FName Name;
};

/** 一个动画片段。 */
USTRUCT(BlueprintType)
struct FXWCM2DAnimClip
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "CM2D")
	FName Name;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "CM2D")
	float Duration = 0.0f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "CM2D")
	float SampleRate = 60.0f;

	/** 原包 16 个片段全部循环。 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "CM2D")
	bool bLoop = true;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "CM2D")
	TArray<FXWCM2DAnimTrack> Tracks;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "CM2D")
	TArray<FXWCM2DAnimEvent> Events;
};

/**
 * ============================================================================
 * CM2D 动画集 —— 原包 16 个片段（CM2D.S4）
 * ============================================================================
 *
 * 由 `Scripts/import_2d_cm_anims.py` 从 `_parsed/anims.json` 填出来，
 * 源头是原包 `Common/Animations/*.anim`。
 *
 * 【为什么一个资产装 16 个】原包就是一个 Animator Controller 管 16 个状态，
 * 而且它们之间**没有任何过渡条件**（`m_AnimatorParameters` 为空），靠代码
 * `Play("Idle")` 硬切。放一起按名字查最省事，总共也才 1704 个关键帧。
 *
 * 【内容】372 条轨道，只有变换通道（位置 / 欧拉 / 缩放）加 `m_Color.a`。
 * `m_PPtrCurves` 在 16 个片段里全是空的 —— 没有一处逐帧换图。
 * ============================================================================
 */
UCLASS(BlueprintType)
class XW_API UXWCM2DAnimSetAsset : public UDataAsset
{
	GENERATED_BODY()

public:
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "CM2D")
	TArray<FXWCM2DAnimClip> Clips;

	const FXWCM2DAnimClip* FindClip(FName ClipName) const
	{
		return Clips.FindByPredicate(
			[ClipName](const FXWCM2DAnimClip& C) { return C.Name == ClipName; });
	}

	UFUNCTION(BlueprintPure, Category = "CM2D")
	TArray<FName> GetClipNames() const
	{
		TArray<FName> Out;
		Out.Reserve(Clips.Num());
		for (const FXWCM2DAnimClip& C : Clips) { Out.Add(C.Name); }
		return Out;
	}
};
