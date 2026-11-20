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
 * 【视觉】2026-10-25 起照界面原型 RawAssets/UIProto/index.html：墨紫毛玻璃 · 猩红 · 金 · 骨白，
 *        切角面板 + 金色角括号，霞鹜文楷（原型的思源宋体 / 黑体 / Chakra Petch 待定，DevDocs/5-Flow/Plans/界面待定问题.md）。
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

/**
 * 颜色令牌。2026-10-25 地图美术重做 R-9 换成界面原型（RawAssets/UIProto/index.html，明日方舟的骨架 · 咩咩启示录的颜色）的那一套：
 * 墨紫底、骨白字、猩红、金、紫 / 青 / 粉点缀。旧名字（朱砂、赤金、纸）照留，值换成原型的，所有面板一次换皮。
 */
namespace XWColors
{
	inline const FLinearColor Ink       = FLinearColor::FromSRGBColor(FColor(0x14, 0x0E, 0x12));         // --ink
	inline const FLinearColor InkDeep   = FLinearColor::FromSRGBColor(FColor(0x0B, 0x07, 0x09));         // --ink-deep：纸条、提示条底
	inline const FLinearColor Plum      = FLinearColor::FromSRGBColor(FColor(0x1D, 0x14, 0x19));         // --plum
	inline const FLinearColor InkPanel  = FLinearColor::FromSRGBColor(FColor(0x14, 0x0E, 0x12, 0xB8));   // 毛玻璃：72%（网页 56% 配 14px 模糊，这边模糊弱一点、底色重一点）
	inline const FLinearColor InkDim    = FLinearColor(0.02f, 0.01f, 0.015f, 0.62f);                       // 弹窗背后的压暗

	inline const FLinearColor Cinnabar   = FLinearColor::FromSRGBColor(FColor(0xD7, 0x26, 0x3A));        // --crimson
	inline const FLinearColor CinnabarHi = FLinearColor::FromSRGBColor(FColor(0xF0, 0x3A, 0x4E));        // 悬停（brightness 1.12）
	inline const FLinearColor CinnabarLo = FLinearColor::FromSRGBColor(FColor(0x7D, 0x17, 0x24));        // --blood
	inline const FLinearColor Rose       = FLinearColor::FromSRGBColor(FColor(0xFF, 0x8A, 0x96));        // 恨、警告字
	inline const FLinearColor RoseFaint  = FLinearColor::FromSRGBColor(FColor(0xFF, 0xD9, 0xDD));        // 猩红底上的小字

	inline const FLinearColor Gold      = FLinearColor::FromSRGBColor(FColor(0xE9, 0xB9, 0x49));         // --gold
	inline const FLinearColor GoldHi    = FLinearColor::FromSRGBColor(FColor(0xF6, 0xD3, 0x7C));
	inline const FLinearColor GoldDim   = FLinearColor::FromSRGBColor(FColor(0xE9, 0xB9, 0x49, 0x5A));   // 35%：顶栏下沿
	inline const FLinearColor GoldFaint = FLinearColor::FromSRGBColor(FColor(0xE9, 0xB9, 0x49, 0x24));   // 14%

	inline const FLinearColor Paper     = FLinearColor::FromSRGBColor(FColor(0xEF, 0xE4, 0xCC));         // --bone
	inline const FLinearColor PaperDim  = FLinearColor::FromSRGBColor(FColor(0xEF, 0xE4, 0xCC, 0xA3));   // --bone-dim 64%
	inline const FLinearColor PaperFaint = FLinearColor::FromSRGBColor(FColor(0xEF, 0xE4, 0xCC, 0x29));  // --bone-faint 16%：分隔线、描边
	inline const FLinearColor PaperLine = FLinearColor::FromSRGBColor(FColor(0xEF, 0xE4, 0xCC, 0x66));   // 40%：次按钮描边

	inline const FLinearColor Violet    = FLinearColor::FromSRGBColor(FColor(0x8F, 0x73, 0xE6));         // 神性
	inline const FLinearColor Teal      = FLinearColor::FromSRGBColor(FColor(0x4F, 0xD8, 0xBD));         // 心声
	inline const FLinearColor Pink      = FLinearColor::FromSRGBColor(FColor(0xEA, 0x4F, 0x86));         // 内帑
	inline const FLinearColor Mint      = FLinearColor::FromSRGBColor(FColor(0x8F, 0xE0, 0xA6));         // 每回合 +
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
	//   ⭐ 素材是 `Content/XW/ArtAssets/YieldIcons/Runtime/` 下的 **PNG**（缩小版；1254² 原图 2026-11-21 挪到 RawAssets/YieldIcons，不进库），
	//      不走 .uasset —— Slate 的笔刷可以直接吃磁盘上的图片文件。
	//   ⚠️⚠️ 代价是**打包后这批 PNG 不会自动进 pak**：要在项目设置的
	//      「Additional Non-Asset Directories to Package」里加上那个目录，
	//      否则打包版本上图标全是空的（PIE 与编辑器不受影响）。

	/** 产出图标一共几张。⚠️ 与 XWCore 的 `EYieldType::Num` 在 .cpp 里有 static_assert 对齐 */
	static constexpr int32 YieldIconCount = 6;

	/**
	 * 取第 Index 个产出的图标笔刷，⭐ 下标就是 `EYieldType`。
	 * ⚠️ PNG 找不到时返回 nullptr —— 调用方跳过不画，别当成空笔刷去画。
	 */
	static const FSlateBrush* YieldIcon(int32 YieldIndex);

	// --- 样式名 ------------------------------------------------------------
	static const FName ButtonPrimary;     // 朱砂底 + 赤金描边（关键操作）
	static const FName ButtonSecondary;   // 墨底 + 赤金描边
	static const FName ButtonListItem;    // 列表项（选中态用外部高亮）
	static const FName ButtonBare;        // 什么都不画的按钮（SXWShapeButton 自己画底，R-9）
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
