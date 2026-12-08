// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Entity/EntityHandles.h"
#include "GameFramework/Actor.h"
#include "Styling/SlateBrush.h"
#include "XWPortraitStudio.generated.h"

class AXWCM2DCharacterActor;
class FXWWorld;
class USceneCaptureComponent2D;
class UTextureRenderTarget2D;

/**
 * 纸娃娃头像：在地图外放一个专门拍头像的纸娃娃，加一台只拍它的正交相机，拍进贴图给界面用。
 *
 * | 项 | 做法 |
 * | --- | --- |
 * | 拍谁 | 界面要头像时：没在拍别人就当场套外观（`XWCM2DAppearance::ApplyToCharacter`），下一帧按包围盒取景、拍一张；正在拍别人就先返回空，界面下次刷新再要 |
 * | 取景 | 头肩：按建好的纸娃娃包围盒，取最上面 `HeadFraction` 那一截，中心在离顶 `CenterFromTop` 处；数值在 `Content/XW/Data/Portrait.csv` |
 * | 缓存 | 按人缓存，一人一张贴图；外观出生时定下、之后不变，所以不重拍。最多留 `MaxCached` 张，超了回收最久没用的那张贴图给新拍的人 |
 * | 拍不出来 | 没有渲染（无头 -NullRHI）或纸娃娃建不起来：`GetPortrait` 一直返回空，界面退回占位（文明色加名字首字） |
 */
UCLASS(Transient, NotPlaceable)
class XW_API AXWPortraitStudio : public AActor
{
	GENERATED_BODY()

public:
	AXWPortraitStudio();
	virtual void Tick(float DeltaSeconds) override;

	/** 这个人的头像画刷；还没拍好返回空（没在拍别人就开始拍）。外观按（世界种子 + 句柄）懒滚，什么时候滚都一样，所以要可写的世界 */
	const FSlateBrush* GetPortrait(FXWWorld& World, FPersonHandle Person);

	/** 清掉拍好的头像（改了取景参数、XW.Data.Reload 之后用；贴图留着复用） */
	void ClearCache();

	/** 头像排队、拍好、失败的情况（开发命令看） */
	FString Describe() const;

private:
	UPROPERTY(Transient)
	TObjectPtr<AXWCM2DCharacterActor> Model;

	UPROPERTY(Transient)
	TObjectPtr<USceneCaptureComponent2D> Capture;

	/** 拍好的贴图（只为了不被回收；按 `Done` 里的下标取） */
	UPROPERTY(Transient)
	TArray<TObjectPtr<UTextureRenderTarget2D>> Targets;

	struct FDone
	{
		int32 Target = INDEX_NONE;
		TSharedPtr<FSlateBrush> Brush;
		uint64 LastUsed = 0;   // 最近一次被要的帧号（超上限时回收最久没用的）
	};
	TMap<FPersonHandle, FDone> Done;
	/** 正在拍的人：外观已套上，下一帧拍 */
	FPersonHandle Posing;
	/** 套上外观后还要等几帧再拍：换上的部件贴图要先载入，等不够就只拍到底色的头和身子 */
	int32 PoseWait = 0;
	/** 拍不出来的人（不再拍） */
	TSet<FPersonHandle> Failed;
	/** 纸娃娃建不起来（数据资产缺失）：整套不拍 */
	bool bBroken = false;

	bool EnsureModel();
};
