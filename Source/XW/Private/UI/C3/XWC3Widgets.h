// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Widgets/SCompoundWidget.h"
#include "Widgets/DeclarativeSyntaxSupport.h"
#include "UI/C3/XWTheme.h"
#include "Input/DragAndDrop.h"

/** 一份祈愿拖到某处（线号；C3 第 4 步） */
DECLARE_DELEGATE_OneParam(FOnThreadDropped, int32);

/**
 * C3 共用部件 P1 ~ P21（规格-00-样式板 第六节）。
 *
 * 参数只收内容与状态，样子全从 XWTheme 取。面板、页签、折叠块、条、悬停、右键菜单用画刷直接画（硬边双框，
 * 第 87 问甲：不做抖边）；角花、带状标题、燕尾钮、印、奖章、人物框、图标用 Content/XW/UI/C3 的贴图。
 * 悬停、名词、右键菜单、确认框都挂在 SXWLayerHost 的层上。
 */
namespace XWC3
{
	/** 一段字（字体与颜色都是主题里的名字） */
	TSharedRef<SWidget> Label(const FText& Text, const FSlateFontInfo& Font, const FLinearColor& Color, bool bWrap = false, float WrapAt = 0.0f);

	/** 在控件里画一块颜色（不进主题，只给本文件与样式板用） */
	void PaintRect(FSlateWindowElementList& Out, int32 Layer, const FGeometry& Geo, const FVector2f& Pos, const FVector2f& Size, const FLinearColor& Color);
	/** 双框：外 Outer 宽 OuterW 的墨线 + 内 InnerW 的暗紫线（Rect 是外沿） */
	void PaintFrame(FSlateWindowElementList& Out, int32 Layer, const FGeometry& Geo, const FVector2f& Pos, const FVector2f& Size,
		const FLinearColor& Outer, float OuterW, const FLinearColor& Inner, float InnerW, bool bSkipBottom = false);
	/** 虚线框（面板内圈 GoldLine） */
	/** 在控件里填一个多边形（切角、缎带、菱形；Slate 没有 clip-path）。C3 第 26 步从旧 `UI/XWWidgets` 的 XWPaintPolygon 搬来，新界面不再 include 旧部件 */
	void PaintPolygon(FSlateWindowElementList& Out, int32 Layer, const FGeometry& Geo, TConstArrayView<FVector2f> LocalPoints, const FLinearColor& Color);
	void PaintDashedRect(FSlateWindowElementList& Out, int32 Layer, const FGeometry& Geo, const FVector2f& Pos, const FVector2f& Size, const FLinearColor& Color, float Dash);

	/** P1 面板的三种 */
	enum class EPanel : uint8 { Normal, God, Big };

	/** P1 面板 + P2 角花 + P3 带状标题（标题空就不画） */
	class SPanelC3 : public SCompoundWidget
	{
	public:
		SLATE_BEGIN_ARGS(SPanelC3) : _Kind(EPanel::Normal), _bCorners(true), _bDash(false), _Padding(FMargin(22.f, 40.f, 22.f, 18.f)) {}
			SLATE_DEFAULT_SLOT(FArguments, Content)
			SLATE_ARGUMENT(EPanel, Kind)
			SLATE_ARGUMENT(FText, Title)
			SLATE_ARGUMENT(bool, bCorners)
			SLATE_ARGUMENT(bool, bDash)
			SLATE_ARGUMENT(FMargin, Padding)
		SLATE_END_ARGS()
		void Construct(const FArguments& InArgs);
		virtual int32 OnPaint(const FPaintArgs& Args, const FGeometry& Geo, const FSlateRect& Cull, FSlateWindowElementList& Out, int32 Layer, const FWidgetStyle& Style, bool bParentEnabled) const override;
	private:
		EPanel Kind = EPanel::Normal;
		bool bDash = false;
	};

	/** P3 带状标题（单独用，如样式板的说明；面板上的由 SPanelC3 画） */
	TSharedRef<SWidget> RibbonTitle(const FText& Text, bool bGod);

	/** P4 ~ P6 按钮的种类 */
	enum class EButton : uint8 { Main, God, Second, Paper, PaperLine, FoldMain, FoldDark };   // Fold*：带折尾的红钮 / 黑钮（临世外壳，C3 第 1 步）

	/** P4 ~ P6 燕尾钮：常、悬停（亮一档）、按下（下沉 2px）、做不了（灰着，下面写原因） */
	class SButtonC3 : public SCompoundWidget
	{
	public:
		SLATE_BEGIN_ARGS(SButtonC3) : _Kind(EButton::Main), _Width(0.f), _TextShift(0.f), _bEnabled(true) {}
			SLATE_ARGUMENT(EButton, Kind)
			SLATE_ARGUMENT(float, Width)   // 0 = 照种类（主钮 240、次钮 200、纸上的钮 130）
			SLATE_ARGUMENT(float, TextShift)   // 字往左挪多少（钮上右边还要放一行小字时，如入口页「结束临世」旁的「还有 N 份祈愿未处理」）
			SLATE_ARGUMENT(FText, Text)
			SLATE_ARGUMENT(bool, bEnabled)
			SLATE_ARGUMENT(FText, Why)
			SLATE_EVENT(FSimpleDelegate, OnClicked)
		SLATE_END_ARGS()
		void Construct(const FArguments& InArgs);
	private:
		TSharedPtr<class SButton> Button;
		FButtonStyle Style;
	};

	/** P7 页签：常、悬停、选中（上沿一道 3px 朱）、带红点 */
	class STab : public SCompoundWidget
	{
	public:
		SLATE_BEGIN_ARGS(STab) : _bOn(false), _bDot(false), _bCountRed(false) {}
			SLATE_ARGUMENT(FText, Text)
			SLATE_ATTRIBUTE(bool, bOn)
			SLATE_ARGUMENT(bool, bDot)
			SLATE_ARGUMENT(FString, Icon)       // 字前 28 的图标（Content/XW/UI/C3 下的名字，如 nav/person）；空 = 不画（巡检 F4）
			SLATE_ARGUMENT(FText, Count)        // 字后的数目小牌（圆角、不加字距，样张 .tab .n）；空 = 不画
			SLATE_ARGUMENT(bool, bCountRed)     // 数目小牌用红底（紧急、交战）
			SLATE_EVENT(FSimpleDelegate, OnClicked)
		SLATE_END_ARGS()
		void Construct(const FArguments& InArgs);
		virtual int32 OnPaint(const FPaintArgs& Args, const FGeometry& Geo, const FSlateRect& Cull, FSlateWindowElementList& Out, int32 Layer, const FWidgetStyle& Style, bool bParentEnabled) const override;
		virtual FReply OnMouseButtonDown(const FGeometry& Geo, const FPointerEvent& E) override;
		virtual FCursorReply OnCursorQuery(const FGeometry& Geo, const FPointerEvent& E) const override { return FCursorReply::Cursor(EMouseCursor::Hand); }
	private:
		TAttribute<bool> bOn;
		bool bDot = false;
		FSimpleDelegate OnClicked;
	};

	/** P8 折叠块：块头 Panel2 高 40，左边金三角（展开转 90°），右边写结论（U6）；左键块头展开 / 收起 */
	class SFold : public SCompoundWidget
	{
	public:
		SLATE_BEGIN_ARGS(SFold) : _bOpen(false), _bSummaryLeft(false) {}
			SLATE_DEFAULT_SLOT(FArguments, Content)
			SLATE_ARGUMENT(FText, Title)
			SLATE_ARGUMENT(TSharedPtr<SWidget>, Summary)
			SLATE_ARGUMENT(bool, bOpen)
			SLATE_ARGUMENT(FString, Icon)          // 块标题前 26 的图标；空 = 不画（巡检 F4）
			SLATE_ARGUMENT(bool, bSummaryLeft)     // 摘要紧跟标题、左对齐（样张 .bh .sm，与 SConclusionFold 一致）；默认靠右
		SLATE_END_ARGS()
		void Construct(const FArguments& InArgs);
		virtual int32 OnPaint(const FPaintArgs& Args, const FGeometry& Geo, const FSlateRect& Cull, FSlateWindowElementList& Out, int32 Layer, const FWidgetStyle& Style, bool bParentEnabled) const override;
	private:
		bool bOpen = false;
		TSharedPtr<SWidget> Body;
	};

	/** P9 条（Fraction 0 ~ 1；颜色按用途：神性 God、血 Red、进度 Gold） */
	TSharedRef<SWidget> Bar(float Fraction, const FLinearColor& Fill, float Width = 220.f);

	/** P10 对比条：两色一条（我方左、对方右）+ 下面一个词；悬停出约数（Approx） */
	TSharedRef<SWidget> CompareBar(const FText& Ours, const FText& Theirs, float OursShare, const FText& Word, const FText& Approx, float Width = 300.f);

	/** P11 悬停的框：标题 + 若干行 + 最后一行味道句（Kai）；Pinned 时外发光、右上写「已钉住」 */
	struct FTipContent
	{
		FText Title;
		bool bTitleGod = false;
		TArray<TSharedRef<SWidget>> Rows;
		FText Flavor;
		FText PinnedLabel;
	};
	TSharedRef<SWidget> TipBox(const FTipContent& Content, TAttribute<bool> bPinned = false, float Width = 300.f);

	/** 悬停内容的工厂：Level 是要出的这一层（1 或 2），第 2 层里的名词不再出提示 */
	using FTipFactory = TFunction<FTipContent(int32 Level)>;

	/** P12 名词虚线：字下 1.5px 神紫虚线；停 0.4 秒出 P11，最多两层；在提示上中键或停 1.5 秒钉住 */
	class STerm : public SCompoundWidget
	{
	public:
		SLATE_BEGIN_ARGS(STerm) : _Level(1), _Font(XWTheme::Sans(XWTheme::ESize::B)), _Color(XWTheme::GodText) {}
			SLATE_ARGUMENT(FText, Text)
			SLATE_ARGUMENT(int32, Level)
			SLATE_ARGUMENT(FTipFactory, Tip)
			SLATE_ARGUMENT(FSlateFontInfo, Font)   // 默认正文 B、神紫字；读数格的名字用小号暗字（巡检 F4）
			SLATE_ARGUMENT(FLinearColor, Color)
		SLATE_END_ARGS()
		void Construct(const FArguments& InArgs);
		virtual void Tick(const FGeometry& Geo, const double Now, const float Dt) override;
		virtual int32 OnPaint(const FPaintArgs& Args, const FGeometry& Geo, const FSlateRect& Cull, FSlateWindowElementList& Out, int32 Layer, const FWidgetStyle& Style, bool bParentEnabled) const override;
		virtual void OnMouseEnter(const FGeometry& Geo, const FPointerEvent& E) override;
		virtual FCursorReply OnCursorQuery(const FGeometry& Geo, const FPointerEvent& E) const override { return FCursorReply::Cursor(EMouseCursor::Default); }
	private:
		int32 Level = 1;
		FTipFactory Tip;
		double HoverStart = -1.0;
		bool bShown = false;
	};

	/** 右键菜单的一项 */
	struct FMenuItem
	{
		FString Icon;        // Content/XW/UI/C3/menu/<Icon>.png（白，按状态染色）
		FText Text;
		FText Note;          // 右边小字：花费与次数（权能用紫）；做不了时写原因（红）
		bool bPower = false; // 权能：图标与小字用紫
		bool bEnabled = true;
		bool bSeparatorBefore = false;
		FSimpleDelegate OnClicked;
	};
	/** P14 右键菜单：头一行名字与身份（不能按）+ 分隔线；最多 7 项（U13） */
	TSharedRef<SWidget> ContextMenu(const TSharedRef<SWidget>& Header, const TArray<FMenuItem>& Items, float Width = 250.f);

	/** P13 链接：字下 1.5px 金点线；悬停变亮；左键开面板，右键出菜单（Menu 空就不出） */
	class SLink : public SCompoundWidget
	{
	public:
		SLATE_BEGIN_ARGS(SLink) : _Font(XWTheme::Sans(XWTheme::ESize::B)) {}
			SLATE_ARGUMENT(FText, Text)
			SLATE_ARGUMENT(FSlateFontInfo, Font)
			SLATE_EVENT(FSimpleDelegate, OnClicked)
			SLATE_ARGUMENT(TFunction<TSharedRef<SWidget>()>, Menu)
		SLATE_END_ARGS()
		void Construct(const FArguments& InArgs);
		virtual int32 OnPaint(const FPaintArgs& Args, const FGeometry& Geo, const FSlateRect& Cull, FSlateWindowElementList& Out, int32 Layer, const FWidgetStyle& Style, bool bParentEnabled) const override;
		virtual FReply OnMouseButtonDown(const FGeometry& Geo, const FPointerEvent& E) override;
		virtual FCursorReply OnCursorQuery(const FGeometry& Geo, const FPointerEvent& E) const override { return FCursorReply::Cursor(EMouseCursor::Hand); }
	private:
		FSimpleDelegate OnClicked;
		TFunction<TSharedRef<SWidget>()> Menu;
	};

	/** P15 警报行的一个：40 圆、Slot 底、3px 墨框、外 2px 色环；悬停一句，右键「忽略这一条」 */
	struct FAlert
	{
		FString Icon;      // Content/XW/UI/C3/alert/<Icon>.png
		bool bRed = false; // 红（最急）在前，金（要紧）在后
		int32 Count = 0;   // 0 = 不写件数
		FText Line;        // 悬停一句
		// C3 第 9 步补的
		TArray<FText> More;          // 悬停里一件一行（最多 5 行，多了「还有 N 件」）
		FSimpleDelegate OnClicked;   // 左键：去对应的地方
		FSimpleDelegate OnIgnore;    // 右键菜单「忽略这一条」（空 = 没有右键）
	};
	TSharedRef<SWidget> AlertRow(const FText& Label, const TArray<FAlert>& Alerts);

	/** P16 页头格（年份格朱底、右端斜切）；悬停内框变金 */
	TSharedRef<SWidget> Cell(const FText& Label, const FText& Value, const FText& Sub, bool bYear = false, bool bGodValue = false);

	/** P16 页头格的完整版（巡检 F4，样张 24 .cell .m）：左边 30 的圆章图标、名字画名词虚线（给了 Tip 才画，悬停出 P11）、值可上色 */
	struct FIconCell
	{
		FString Icon;                                          // Content/XW/UI/C3 下的名字（如 city/y-gold）；空 = 不画
		FText Label;
		FText Value;
		FText Sub;                                             // 值后的小字（涨跌用 Up 色）
		FLinearColor ValueColor = FLinearColor(0.f, 0.f, 0.f, 0.f);   // A = 0 → Cream
		FTipFactory Tip;                                       // 空 = 名字不画虚线
	};
	TSharedRef<SWidget> IconCell(const FIconCell& C);

	/** 数目小牌（样张 .tab .n）：圆角 20 高、不加字距；bRed 红底 */
	TSharedRef<SWidget> CountPill(const FText& N, bool bRed = false);

	/** 圆章图标：金边圆托（seal/medring，或 Ring 指定的 seal/medal 等）+ 正中一枚图标，图标占直径约一半（巡检 F4：图标别缩成小点） */
	TSharedRef<SWidget> IconDisc(const FString& Icon, float Size, const FLinearColor& Tint = XWTheme::Cream, const FString& Ring = TEXT("seal/medring"));

	/** 小标题：金字文楷 + 右边一道渐隐金线（样张 22 .sg） */
	TSharedRef<SWidget> GoldHeading(const FText& Text);

	/** 状态小图（样张 20 .chk）：Ok 绿勾、No 红叉、Lock 暗锁环——画出来，不靠字体里的 ✓ ✗ */
	enum class ECheck : uint8 { Ok, No, Lock };
	TSharedRef<SWidget> CheckMark(ECheck Kind, float Size = 18.f);

	/** P17 印与奖章、P2 角花等原色贴图（Name 如 "seal/wax"）；Size 0 = 原大 */
	TSharedRef<SWidget> Picture(const FString& Name, float Size = 0.f);
	/** P18 人物框：框 + 头像剪影（染色）；Frame 是 pframe / pframered / pframedim / pframebig */
	TSharedRef<SWidget> Portrait(const FString& Frame, const FLinearColor& Face, float Size = 80.f);

	/** P19 关闭钮（medring + 金叉） */
	TSharedRef<SWidget> CloseButton(FSimpleDelegate OnClicked);

	/** 卷轴（C3 第 6 步 E1、第 8 步 Y1）：上下两根木轴夹一张纸；bDark = 密令的黑底（字色调用方定）。木轴贴图随观感：现在是木色条 + 两头金托 */
	TSharedRef<SWidget> Scroll(const TSharedRef<SWidget>& Content, float Width, bool bDark = false, const FMargin& Padding = FMargin(40.f, 26.f, 40.f, 22.f));

	/** P20 引文：左到右神紫（或心声青）渐变、1.5px 框；文楷 */
	TSharedRef<SWidget> Quote(const FText& Text, bool bVoice, float Width = 420.f);

	/** P21 键位提示：键帽 + 说明 */
	struct FKeyHint { FText Key; FText Text; };
	TSharedRef<SWidget> Keys(const TArray<FKeyHint>& Pairs);

	// --- C3 第 1 步（临世外壳）补的部件（规格-01 第七节）---

	/** 给任意一块加悬停（停 0.4 秒出 P11） */
	TSharedRef<SWidget> WithTip(const TSharedRef<SWidget>& Content, FTipFactory Tip);

	/** S2 段进度：固定的几段各一道短杠（走过的暗红、现在的亮红、没到的灰），后面写现在这一段的名字；Current = Count 表示都走完了 */
	TSharedRef<SWidget> SegmentBars(TAttribute<int32> Count, TAttribute<int32> Current, TAttribute<FText> Name, FTipFactory Tip);

	/** S4 次数菱形：名字（名词虚线）+ Total 颗菱形，用了的灭；悬停出说明 */
	TSharedRef<SWidget> Pips(const FText& Name, TAttribute<int32> Total, TAttribute<int32> Used, FTipFactory Tip);

	/** S5 祈愿栏的一份 */
	struct FRackToken
	{
		FString Icon;        // Content/XW/UI/C3/icon/<Icon>.png
		bool bUrgent = false;
		FText Title;         // 类
		FText Line;          // 谁递的 · 要什么
		// C3 第 3 步（呈册）补的
		bool bEmpty = false;          // 空位（呈册段还没收下）：虚线圆，不画图标
		bool bCurrent = false;        // 正在处理的那份：外圈金光
		TFunction<FTipContent()> Tip; // 悬停卡（空 = 照 Title / Line 出一句）
		FSimpleDelegate OnClicked;    // 左键（呈册起：出全文）
		int32 Thread = INDEX_NONE;    // 这份的线号：设了就能拖（C3 第 4 步：拖到入口页一项上 = 带着这份进去）
	};

	/** 拖一份祈愿（栏里的小牌）：放到能接的地方交给它，别处弹回（交互卡：拖 = 交给另一样） */
	class FPetitionDragOp : public FDragDropOperation
	{
	public:
		DRAG_DROP_OPERATOR_TYPE(FPetitionDragOp, FDragDropOperation)
		int32 Thread = INDEX_NONE;
		FString Icon;
		static TSharedRef<FPetitionDragOp> New(int32 InThread, const FString& InIcon);
		virtual TSharedPtr<SWidget> GetDefaultDecorator() const override;
	};
	/** S5 祈愿栏：栏头图标 + 件数红章，一份一个小牌（奖章底 + 诉求图标，急的压红火漆）；悬停一份出一句；多了写「+N」 */
	class SRack : public SCompoundWidget
	{
	public:
		SLATE_BEGIN_ARGS(SRack) {}
		SLATE_END_ARGS()
		void Construct(const FArguments& InArgs);
		void SetTokens(const TArray<FRackToken>& Tokens);
		virtual int32 OnPaint(const FPaintArgs& Args, const FGeometry& Geo, const FSlateRect& Cull, FSlateWindowElementList& Out, int32 Layer, const FWidgetStyle& Style, bool bParentEnabled) const override;
		/** 栏头下的下拉钮：收起 = 只剩栏头与件数，展开 = 一列小牌（规格-03 第 3-5 问甲，默认展开） */
		virtual FReply OnMouseButtonDown(const FGeometry& Geo, const FPointerEvent& E) override;
		bool IsCollapsed() const { return bCollapsed; }
	private:
		TSharedPtr<class SVerticalBox> List;
		int32 Count = 0;
		bool bCollapsed = false;
	};

	/** S9 入口页的一行：图标、名字、一句做什么、右边次数；做不了的灰着写「需要：……」；选中的红底 */
	class SHubRow : public SCompoundWidget
	{
	public:
		SLATE_BEGIN_ARGS(SHubRow) : _bEnabled(true) {}
			SLATE_ARGUMENT(FString, Icon)       // Content/XW/UI/C3/icon/<Icon>.png
			SLATE_ARGUMENT(FText, Name)
			SLATE_ARGUMENT(FText, Desc)
			SLATE_ARGUMENT(FText, Prefix)       // 大字前的小字（剩）
			SLATE_ARGUMENT(FText, Count)        // 右边的大字（5、2）；空就只写 Unit
			SLATE_ARGUMENT(FText, Unit)         // 份、次、不限次
			SLATE_ARGUMENT(bool, bEnabled)
			SLATE_ARGUMENT(FText, Why)          // 做不了的原因
			SLATE_ATTRIBUTE(bool, bSelected)
			SLATE_EVENT(FSimpleDelegate, OnClicked)
			SLATE_EVENT(FSimpleDelegate, OnHovered)
			SLATE_EVENT(FOnThreadDropped, OnThreadDropped)   // 一份祈愿拖到这一行上（C3 第 4 步）
		SLATE_END_ARGS()
		void Construct(const FArguments& InArgs);
		virtual int32 OnPaint(const FPaintArgs& Args, const FGeometry& Geo, const FSlateRect& Cull, FSlateWindowElementList& Out, int32 Layer, const FWidgetStyle& Style, bool bParentEnabled) const override;
		virtual FReply OnMouseButtonDown(const FGeometry& Geo, const FPointerEvent& E) override;
		virtual void OnMouseEnter(const FGeometry& Geo, const FPointerEvent& E) override;
		virtual void OnDragEnter(const FGeometry& Geo, const FDragDropEvent& E) override;
		virtual void OnDragLeave(const FDragDropEvent& E) override;
		virtual FReply OnDrop(const FGeometry& Geo, const FDragDropEvent& E) override;
		virtual FCursorReply OnCursorQuery(const FGeometry& Geo, const FPointerEvent& E) const override { return FCursorReply::Cursor(bEnabled ? EMouseCursor::Hand : EMouseCursor::Default); }
	private:
		bool bEnabled = true;
		TAttribute<bool> bSelected;
		FSimpleDelegate OnClicked, OnHovered;
		FOnThreadDropped OnThreadDropped;
		bool bDropHot = false;
	};

	/** S6 角上的小钮（看地图、敕令 剩 N）：面板底、图标（Content/XW/UI/C3 下的名字，如 menu/locate）+ 文楷，后面一个小字 */
	TSharedRef<SWidget> SmallButton(const FString& Icon, const FText& Text, TAttribute<FText> Note, bool bEnabled, FSimpleDelegate OnClicked, const FText& Why = FText::GetEmpty());

	// --- C3 第 2 步（神谕）补的部件（规格-02 第三节）---

	/** P11 悬停框的外壳（墨边、面板底、上沿小舌），里面放什么自己拼（神谕花色的提示） */
	TSharedRef<SWidget> TipFrame(const TSharedRef<SWidget>& Content, float Width, const FMargin& Padding = FMargin(18.f, 22.f, 18.f, 12.f));

	/** M11 塔罗牌上盖的火漆 */
	enum class EOracleSeal : uint8 { None, Done, Failed };

	/**
	 * M11 塔罗牌：牌框（墨边、金双线、四角金钉、顶部号码底、画框内角卷草）+ 莱德-韦特牌面（Content/XW/UI/C3/Tarot/<Id>.png）
	 * + 顶部罗马数字 + 底部缎带写牌名；Seal 盖完成（红）/ 未完成（暗）火漆。设计尺寸 240 × 412（样张 02），Scale 缩放（小牌 0.375 约 90 × 155）
	 */
	class SOracleCard : public SCompoundWidget
	{
	public:
		SLATE_BEGIN_ARGS(SOracleCard) : _Scale(1.f), _Seal(EOracleSeal::None) {}
			SLATE_ARGUMENT(FName, Arcana)
			SLATE_ARGUMENT(float, Scale)
			SLATE_ARGUMENT(EOracleSeal, Seal)
		SLATE_END_ARGS()
		void Construct(const FArguments& InArgs);
	};

	/** 花色圆托：金边圆托 + 花色图标（Wands · Cups · Swords · Pentacles）；亮 = 金、暗 = 灰半透明；bHot = 悬停着 */
	TSharedRef<SWidget> SuitToken(FName Suit, bool bLit, TAttribute<bool> bHot = false, float Size = 60.f);

	/** 犹格的不满条：两端金菱形、四格刻度；Before 以下画神紫，Before ~ Now 画红（这次涨的那截）；Full 是满值 */
	TSharedRef<SWidget> DispleasureBar(float Before, float Now, float Full, float Width = 220.f, float Height = 14.f);

	// --- C3 第 3 步（呈册）补的部件（规格-03 第三节 M3）---

	/**
	 * 祈愿牌：带颗粒的羊皮纸、双线框、四角卷草、底部钥孔（memo/pet）；虚线圆托（memo/medal）里一枚诉求图标；名字写在缎带上（悬停时缎带变红）；
	 * 急的右上压红火漆。设计尺寸 156 × 216（样张 03），Scale 缩放
	 */
	class SPetitionCard : public SCompoundWidget
	{
	public:
		SLATE_BEGIN_ARGS(SPetitionCard) : _Scale(1.f), _bUrgent(false), _bHot(false) {}
			SLATE_ARGUMENT(FString, Icon)     // Content/XW/UI/C3/icon/<Icon>.png
			SLATE_ARGUMENT(FText, Title)
			SLATE_ARGUMENT(float, Scale)
			SLATE_ARGUMENT(bool, bUrgent)
			SLATE_ATTRIBUTE(bool, bHot)
		SLATE_END_ARGS()
		void Construct(const FArguments& InArgs);
	};
	// --- C3 第 12 步（人物面板）补的部件：第 12 ~ 20 步的只读面板共用 ---

	/** 只读面板框的缎带颜色 */
	enum class EPaneRibbon : uint8 { Red, God, Dead };
	/** 只读面板框的参数：页头（缎带名、氛围句、读数、关闭）、页签、正文 */
	struct FReadPaneArgs
	{
		FText Title;
		EPaneRibbon Ribbon = EPaneRibbon::Red;
		FText Sub;                               // 氛围句（文楷）
		TArray<TSharedRef<SWidget>> Reads;       // 页头读数（P16 Cell）
		TArray<FText> Tabs;                      // 空 = 不画页签条
		TArray<bool> TabDots;                    // 页签红点（与 Tabs 同长或空）
		TArray<FText> TabLocked;                 // 锁着的页签写原因（空字 = 没锁）
		TArray<FString> TabIcons;                // 页签字前的图标（与 Tabs 同长或空；巡检 F4）
		TArray<FText> TabCounts;                 // 页签字后的数目小牌（与 Tabs 同长或空；空字 = 不画）。数目别再拼进页签名里
		TArray<bool> TabCountRed;                // 数目小牌红底（与 Tabs 同长或空）
		TAttribute<int32> Tab;
		TFunction<void(int32)> OnTab;
		TSharedPtr<SWidget> Body;
		FSimpleDelegate OnClose;
		TArray<FKeyHint> KeyRow;                 // 键位行：画在框外左下（样张 .keys left 120 bottom 8），各面板统一；空 = 不画
	};
	/**
	 * 只读面板框（第 12 ~ 20 步，主会话 11-17 定）：1600 × 900 下摆在 left 112、top 134、1366 × 740（警报行下让出一排）；
	 * 面板底、硬边双框、内圈金虚线、四角角花；页头左边缎带名（框内左上）+ 同一行氛围句，右边读数格与关闭（收在页头行里，不压角花）；
	 * 页签条高 52（图标 + 名 + 数目小牌）；下面正文；键位行在框外左下
	 */
	TSharedRef<SWidget> ReadPane(const FReadPaneArgs& Args);
}
