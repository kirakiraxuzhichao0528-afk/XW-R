// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Widgets/SCompoundWidget.h"
#include "Widgets/DeclarativeSyntaxSupport.h"

class SOverlay;
class SCanvas;
class SDPIScaler;

/**
 * C3 新界面的层与栈（规格-00-样式板 第八节，M13）。
 *
 * 从下到上：常驻 → 整页 → 面板 → 弹卡 → 模态 → 提示。整页、面板、弹卡是栈，只显示最上面一页、Esc 退一层；
 * 模态独占输入；提示（悬停、名词、右键菜单）在最上，不进栈，点别处关。
 * 挂在游戏视口最上面（旧网页层、旧面板照旧在下面），开发命令打开时才出现。
 * 设计分辨率 1600 x 900：整个宿主按屏幕短边缩放到 900。
 */
class SXWLayerHost : public SCompoundWidget
{
public:
	enum class ELayer : uint8 { Resident, Page, Panel, Card, Modal };

	SLATE_BEGIN_ARGS(SXWLayerHost) {}
	SLATE_END_ARGS()
	void Construct(const FArguments& InArgs);

	/** 挂在视口上的那一个；bCreate = 还没有就建一个挂上 */
	static TSharedPtr<SXWLayerHost> Get(bool bCreate = true);
	/** 从视口上拿下（开发命令「关闭」、关游戏） */
	static void Remove();

	/** 推一页到某一层（Page / Panel / Card 是栈；Modal 同时只有一个，后面压暗；Resident 常在） */
	/**
	 * bDim：压暗（P19）。面板层只压地图（常驻层露着）；整页、弹卡压整屏。贴着地图的（开局向导、选首都、万门归一选片、地块小卡、观战）传 false。
	 * bOpaque：整屏铺不透明深底（主菜单、结局：局内界面不透出来）
	 */
	void Push(ELayer Layer, const TSharedRef<SWidget>& Widget, bool bDim = true, bool bOpaque = false);
	/** 这一页 Esc 兜底不关（临世外壳：只能经「结束临世」离开）；没人接的 Esc 照常往下交（开暂停菜单） */
	void KeepOnEsc(const TSharedRef<SWidget>& Widget) { EscKeep.Add(Widget); }
	/** 有没有挡住地图的层开着（面板、整页、弹卡）：常驻层据此收起底行（键位、权能栏、「结束这一年」） */
	bool IsCovered() const;
	/** 视口（像素或本地单位都行）到设计稿 1600 x 900 的缩放：整块放得下 */
	static float DesignScale(const FVector2D& Size);
	/** 关某一层最上面那一页；返回关了没有 */
	bool Pop(ELayer Layer);
	/** 关某一层里指定的那一页（不管在不在栈顶；各模块关自己的页用它，不误关别人的）；返回关了没有 */
	bool Remove(ELayer Layer, const TSharedPtr<SWidget>& Widget);
	/** 这一页还在某一层里吗 */
	bool Contains(ELayer Layer, const TSharedPtr<SWidget>& Widget) const;
	/** Esc：先关提示，再关模态，再按 弹卡 → 面板 → 整页 的次序关栈顶（常驻层不关：HUD 在里面） */
	bool CloseTop();
	/** 全清（常驻层留着） */
	void ClearAll();
	/** 这一页不接键（教学的小提示卡）：按键越过它交给下面一层 */
	void SetKeyPassThrough(const TSharedRef<SWidget>& Widget) { KeyPass.Add(Widget); }
	/** 每一层栈里有几页（开发命令看状态用），按 常驻、整页、面板、弹卡、模态 */
	int32 CountIn(ELayer Layer) const { return Stacks[static_cast<int32>(Layer)].Num(); }
	/** 把键盘焦点收回宿主（焦点漏到游戏视口后，下一次按键先收回来） */
	void Refocus() { TakeFocus(); }
	/** 某一层现在有没有页（常驻层页头换样子） */
	bool HasAny(ELayer Layer) const { return Stacks[static_cast<int32>(Layer)].Num() > 0; }

	// --- 提示层 ---
	/** 出一层悬停（Level 1 或 2；出第 1 层时先关掉别的）；Anchor 是来源控件的几何，提示贴在它下面正中 */
	void ShowTip(int32 Level, const TSharedRef<SWidget>& Tip, const FGeometry& Anchor, const TWeakPtr<SWidget>& Source);
	/** 关掉 Level 及以上的悬停 */
	void CloseTips(int32 FromLevel = 1);
	/** 钉住 / 取消钉住某一层 */
	void SetPinned(int32 Level, bool bPinned);
	bool IsPinned(int32 Level) const;
	/** 这一层的悬停框（名词判断「在不在提示里」用） */
	TSharedPtr<SWidget> GetTip(int32 Level) const;
	/** 右键菜单：在鼠标处出一张，点别处或选了一项就关 */
	void ShowMenu(const TSharedRef<SWidget>& Menu, const FVector2D& ScreenPos);
	/** 同上，位置用设计分辨率（1600 x 900）的坐标（开发命令演示用） */
	void ShowMenuAtDesign(const TSharedRef<SWidget>& Menu, const FVector2D& DesignPos);
	void CloseMenu();
	/** 只有一个模态时用：确认框（压暗 + 正中） */
	void ShowModal(const TSharedRef<SWidget>& Widget) { Push(ELayer::Modal, Widget); }

	virtual void Tick(const FGeometry& Geo, const double Now, const float Dt) override;
	virtual bool SupportsKeyboardFocus() const override { return true; }
	virtual FReply OnKeyDown(const FGeometry& Geo, const FKeyEvent& E) override;
	/** 压暗的整页、弹卡、模态开着时，点在它们没处理的地方也不漏给游戏视口（漏过去键盘焦点就到了视口，界面再收不到键） */
	virtual FReply OnMouseButtonDown(const FGeometry& Geo, const FPointerEvent& E) override;

private:
	/** 焦点停在宿主里的钮上（点过就留在它身上，Enter 成了再按一次它）或丢了（钮随换步骤拆掉）：收回宿主，键照层次交给最上面那一页 */
	void KeepKeyFocus();

	struct FTip
	{
		TSharedPtr<SWidget> Widget;
		TWeakPtr<SWidget> Source;
		bool bPinned = false;
		double Shown = 0.0;
		double LastInside = 0.0;
		double OnTipSince = -1.0;
	};

	TSharedPtr<SDPIScaler> Scaler;
	TSharedPtr<SOverlay> Layers[5];
	TArray<TSharedRef<SWidget>> Stacks[5];
	TArray<TWeakPtr<SWidget>> NoDim;   // 不压暗的那几页
	TArray<TWeakPtr<SWidget>> Opaque;  // 铺不透明底的那几页
	TArray<TWeakPtr<SWidget>> KeyPass; // 不接键的那几页
	TArray<TWeakPtr<SWidget>> EscKeep; // Esc 兜底不关的那几页
	TSharedPtr<SBorder> MapDim;        // 面板层的压暗：在常驻层下面，只压地图
	TSharedPtr<SBorder> Dims[5];       // 整页、弹卡的压暗：整屏（含信封边）
	TSharedPtr<SOverlay> ModalRoot;
	TSharedPtr<SCanvas> TipCanvas;
	TSharedPtr<SOverlay> MenuRoot;
	FTip Tips[2];
	FGeometry LastGeo;
	float DPIScale = 1.0f;

	void Rebuild(ELayer Layer);
	void TakeFocus();
	FVector2D ToLocal(const FVector2D& Abs) const;
	void PlaceTip(int32 Level);
};
