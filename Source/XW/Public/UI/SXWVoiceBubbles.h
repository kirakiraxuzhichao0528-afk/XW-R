// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Widgets/SLeafWidget.h"
#include "Widgets/DeclarativeSyntaxSupport.h"
#include "Entity/EntityHandles.h"
#include "Styling/SlateBrush.h"

class AXWMapRenderer;
class FXWWorld;

/**
 * ============================================================================
 * 地图心声气泡（第一版落地 L9a-2，2026-10-29；界面卡 UI.MapOverlay，方案 L9a-界面-第二轮「地图心声气泡」）
 * ============================================================================
 *
 * 用户定（2026-10-29）：心声打开那一下（V 键或右下圆钮），镜头里的几个人头顶各飘一句心声；开着时每回合开始再飘一次。
 *
 * | 项 | 规则 |
 * | --- | --- |
 * | 谁 | 只算镜头里**出城**的人（站在地图上）；在城里的、在办差事或外派工作的不算（Q3b）；别国的人看得见就算（Q3c 甲）；迷雾里的不算 |
 * | 几个 | 至多 `MaxBubbles` 个，按「心里有事」排（他心里最强的一项：爱慕、怨恨、嫉妒、对王的好恶、信仰） |
 * | 话 | 规则侧 G1（按 V 时现问大模型，Q3d 乙）还没落地：先用他心里最强的一项照文字表 `Voice.*` 拼一句（暂代） |
 * | 样子 | 墨紫圆角底、按语气上色的细边（爱慕粉、怨恨玫瑰、嫉妒紫、对王金、神青）；往上飘、约 6.5 秒淡去；几个撞在一起往上错开，顶上不压顶栏 |
 * | 鼠标 | 移上去变淡（看得到下面）；点一下选中那个人（人物面板「他心里」）；不在气泡上时整层不接鼠标 |
 *
 * 跟着镜头每帧挪位置，所以留在 Slate（技术路线乙：高频刷新的留 Slate）。
 */
class XW_API SXWVoiceBubbles : public SLeafWidget
{
public:
	SLATE_BEGIN_ARGS(SXWVoiceBubbles) {}
		SLATE_ARGUMENT(TFunction<const AXWMapRenderer*()>, RendererGetter)
		SLATE_ARGUMENT(TFunction<const FXWWorld*()>, WorldGetter)
		SLATE_ARGUMENT(TFunction<FCivilizationHandle()>, CivGetter)
		SLATE_ARGUMENT(TFunction<void(FPersonHandle)>, OnPick)
	SLATE_END_ARGS()

	void Construct(const FArguments& InArgs);

	/** 飘一阵：下一帧画的时候挑人 */
	void Burst() { bPendingBurst = true; }
	void Clear();
	bool IsActive() const { return Bubbles.Num() > 0 || bPendingBurst; }
	/** 设置「心声气泡：一直」（L9a-15）：气泡停在头上不淡去，直到下一阵（每回合开始）或心声关掉 */
	void SetPersistent(bool bOn) { bPersistent = bOn; }

	static constexpr int32 MaxBubbles = 5;
	static constexpr float LifeSeconds = 6.5f;

	virtual int32 OnPaint(const FPaintArgs& Args, const FGeometry& AllottedGeometry, const FSlateRect& MyCullingRect,
		FSlateWindowElementList& OutDrawElements, int32 LayerId, const FWidgetStyle& InWidgetStyle, bool bParentEnabled) const override;
	virtual FVector2D ComputeDesiredSize(float) const override { return FVector2D(1.0, 1.0); }
	virtual void Tick(const FGeometry& AllottedGeometry, const double InCurrentTime, const float InDeltaTime) override;
	virtual FReply OnMouseButtonDown(const FGeometry& MyGeometry, const FPointerEvent& MouseEvent) override;

private:
	enum class ETone : uint8 { Love, Grudge, Envy, King, God, Num };

	struct FBubble
	{
		FPersonHandle Person;
		int32 Tile = INDEX_NONE;
		int32 Slot = 0;          // 同一格的第几个（错开一点）
		ETone Tone = ETone::King;
		FString Who;
		FString Text;
		TArray<FString> Lines;   // 第一次画时按宽度折好
		double Start = 0.0;
		mutable FSlateRect Rect; // 上一帧画在哪（层内坐标，鼠标用）
	};

	/** 挑人、拼话（需要镜头投影，所以在 OnPaint 里做） */
	void Pick(const FXWWorld& World, const TFunctionRef<bool(int32 Tile, FVector2D& OutLocal)>& Project) const;

	TFunction<const AXWMapRenderer*()> RendererGetter;
	TFunction<const FXWWorld*()> WorldGetter;
	TFunction<FCivilizationHandle()> CivGetter;
	TFunction<void(FPersonHandle)> OnPick;
	mutable TArray<FBubble> Bubbles;
	mutable bool bPendingBurst = false;
	bool bPersistent = false;
	/** 圆角框的底色取画框时传的颜色、不取笔刷自己的（L9a-2 游戏里验收查出：传白色时底成了白的） */
	TArray<FSlateBrush> ToneBrushes;
	FVector2D LastLocalSize = FVector2D::ZeroVector;
};
