// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Styling/SlateTypes.h"

class ISlateStyle;
class FSlateStyleSet;

/**
 * ============================================================================
 * FXWStyle —— 游戏内界面的**唯一一张样式表**（MF.1）
 * ============================================================================
 *
 * 【视觉】墨黑 · 朱砂 · 赤金，霞鹜文楷，装饰版（2026-09-16 用户定）。
 *        样稿：docs/UI样稿/。
 *
 * 【⭐ 规矩】控件只从这里取颜色、字体、笔刷，**不写死数值**。
 *    以后换真美术只动这一个文件。
 *
 * 【字号只有五档】多一档就开始失控 —— 见 EXWFontSize。
 *
 * 【⚠️ 懒加载】字体是 /Game/XW/UI/Fonts/ 下的 FontFace 资产，
 *    游戏模块启动时资产加载还没就绪，所以第一次 Get() 时才建。
 *    字体资产由 Scripts/import_xw_ui_fonts.py 从 RawAssets/Fonts/ 导入。
 * ============================================================================
 */

/** 颜色令牌。数值取自样稿的初拟值。 */
namespace XWColors
{
	inline const FLinearColor Ink       = FLinearColor::FromSRGBColor(FColor(0x0E, 0x0D, 0x0C));
	inline const FLinearColor InkPanel  = FLinearColor::FromSRGBColor(FColor(0x0E, 0x0D, 0x0C, 0xE6));   // 90%
	inline const FLinearColor InkDim    = FLinearColor(0.0f, 0.0f, 0.0f, 0.55f);                          // 弹窗背后的压暗

	inline const FLinearColor Cinnabar   = FLinearColor::FromSRGBColor(FColor(0xB2, 0x3A, 0x2A));
	inline const FLinearColor CinnabarHi = FLinearColor::FromSRGBColor(FColor(0xD0, 0x4A, 0x36));
	inline const FLinearColor CinnabarLo = FLinearColor::FromSRGBColor(FColor(0x86, 0x2A, 0x1E));

	inline const FLinearColor Gold      = FLinearColor::FromSRGBColor(FColor(0xC9, 0xA4, 0x5C));
	inline const FLinearColor GoldHi    = FLinearColor::FromSRGBColor(FColor(0xE6, 0xC2, 0x7A));
	inline const FLinearColor GoldDim   = FLinearColor::FromSRGBColor(FColor(0xC9, 0xA4, 0x5C, 0x61));   // 38%
	inline const FLinearColor GoldFaint = FLinearColor::FromSRGBColor(FColor(0xC9, 0xA4, 0x5C, 0x24));   // 14%

	inline const FLinearColor Paper     = FLinearColor::FromSRGBColor(FColor(0xE8, 0xDF, 0xCC));
	inline const FLinearColor PaperDim  = FLinearColor::FromSRGBColor(FColor(0xA3, 0x9A, 0x87));
}

/**
 * 五档字号（单位是 Slate 的 point；1 pt ≈ 1.33 px@96DPI）。
 * 样稿里的 12 / 14 / 17 / 22 / 36 px 换算过来。
 */
enum class EXWFontSize : uint8
{
	Caption,    // 注脚、版本号
	Body,       // 正文、按钮
	Subtitle,   // 小标题、面板内分节
	Title,      // 面板标题
	Display,    // 大标题
};

class XW_API FXWStyle
{
public:
	/** 取样式表；第一次调用时建立并注册 */
	static const ISlateStyle& Get();

	/** 模块关闭时调用 */
	static void Shutdown();

	/** 字体：Bold 用的是霞鹜文楷 Medium（文楷没有 Bold 字重） */
	static FSlateFontInfo Font(EXWFontSize Size, bool bBold = false);

	/** 字体资产是否都加载到了（测试用；没加载到时会退回引擎默认字体） */
	static bool AreFontsLoaded();

	// --- 地块产出图标（七元产出）------------------------------------------
	//
	//   ⭐ 素材是 `Content/XW/ArtAssets/YieldIcons/` 下的 **PNG 原图**，
	//      不走 .uasset —— Slate 的笔刷可以直接吃磁盘上的图片文件。
	//   ⚠️⚠️ 代价是**打包后这批 PNG 不会自动进 pak**：要在项目设置的
	//      「Additional Non-Asset Directories to Package」里加上那个目录，
	//      否则打包版本上图标全是空的（PIE 与编辑器不受影响）。

	/** 产出图标一共几张。⚠️ 与 XWCore 的 `EYieldType::Num` 在 .cpp 里有 static_assert 对齐 */
	static constexpr int32 YieldIconCount = 7;

	/**
	 * 取第 Index 个产出的图标笔刷，⭐ 下标就是 `EYieldType`。
	 * ⚠️ PNG 找不到时返回 nullptr —— 调用方跳过不画，别当成空笔刷去画。
	 */
	static const FSlateBrush* YieldIcon(int32 YieldIndex);

	// --- 样式名 ------------------------------------------------------------
	static const FName ButtonPrimary;     // 朱砂底 + 赤金描边（关键操作）
	static const FName ButtonSecondary;   // 墨底 + 赤金描边
	static const FName ButtonListItem;    // 列表项（选中态用外部高亮）
	static const FName SpinBox;           // 数值框：墨底 + 淡金描边，拖动时金色填充表示在范围里的位置
	static const FName EditableTextBox;   // 文字输入框：墨底 + 淡金描边，聚焦时亮金描边（MF.9 存档名）
	static const FName BrushPanel;        // 面板底色
	static const FName BrushDim;          // 全屏压暗
	static const FName BrushWhite;        // 纯白（着色用）
	static const FName BrushSeal;         // 朱砂印章：朱砂底 + 内圈淡米白线

private:
	static TSharedPtr<FSlateStyleSet> Instance;
	static TSharedPtr<struct FStandaloneCompositeFont> CompositeFont;
	static bool bFontsLoaded;

	static TSharedRef<FSlateStyleSet> Create();
};
