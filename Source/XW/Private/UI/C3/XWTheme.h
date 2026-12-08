// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Fonts/SlateFontInfo.h"
#include "Styling/SlateBrush.h"
#include "Core/XWText.h"

/**
 * C3 界面的主题（规格-00-样式板 第三 ~ 五节，M1、M2）。
 *
 * 只用名字，不在控件里写颜色和字号；值取 RawAssets/UIProto/c3-flow 样张的 CSS。
 * 旧界面的 FXWStyle 一样不动，给旧面板用。
 * 设计分辨率 1600 x 900：SXWLayerHost 把短边缩放到 900，控件里的像素都按这个写。
 */
namespace XWTheme
{
	// --- 具名颜色（第三节）---
	extern const FLinearColor Ink;        // #0a080b 外框线、投影、凹槽
	extern const FLinearColor Ink2;       // #0b090c 凹下去的底
	extern const FLinearColor Panel;      // #17131a 面板、悬停、右键菜单底
	extern const FLinearColor Panel2;     // #141016 块头、标题条
	extern const FLinearColor Slot;       // #1d1720 条的槽、警报圆底
	extern const FLinearColor Line;       // #3d3340 面板内框线
	extern const FLinearColor Line2;      // #2c2430 页签、折叠块的框，分隔线
	extern const FLinearColor Line3;      // #3a313d 表格线
	extern const FLinearColor Cream;      // #fbecc9 标题字、选中字
	extern const FLinearColor Text;       // #e6d6b4 正文字
	extern const FLinearColor Dim;        // #a89a86 次要字、键位
	extern const FLinearColor Red;        // #ef2b3d
	extern const FLinearColor RedLight;   // #f2404f
	extern const FLinearColor RedDeep;    // #a3141f
	extern const FLinearColor RedDark;    // #5a1a24
	extern const FLinearColor RedTab;     // #2a1a20 选中页签底
	extern const FLinearColor Gold;       // #e9b949
	extern const FLinearColor GoldLight;  // #ffe3a0
	extern const FLinearColor GoldLine;   // rgba(233,185,73,.3) 面板内一圈虚线
	extern const FLinearColor God;        // #9b7bf0
	extern const FLinearColor GodLight;   // #c7b3ff
	extern const FLinearColor GodText;    // #e3d6ff
	extern const FLinearColor Voice;      // #58dcc0 心声
	extern const FLinearColor Good;       // #9fd08a
	extern const FLinearColor Up;         // #8fe0a6
	extern const FLinearColor Bad;        // #ff8a96
	// 警告分两级（照文明 6 WarningMajor / WarningMinor）：重要 = 挡着玩家或要出大事（缺粮、暴乱、宣战、钱不够）；次要 = 要留意（偏紧、不安、闲着）
	extern const FLinearColor WarnMajor;  // = Bad，字；图标、圆点用 Red
	extern const FLinearColor WarnMinor;  // #f29a4a 橙，和标题金分开
	extern const FLinearColor WoodDark;   // #2a1a10
	extern const FLinearColor WoodLine;   // #8a6a40
	extern const FLinearColor WoodText;   // #6b5236
	extern const FLinearColor Dark;       // rgba(8,5,10,.62) 弹层后面压暗
	extern const FLinearColor Shadow;     // rgba(0,0,0,.5) 面板下沉投影
	extern const FLinearColor OffFill;    // #2a2230 做不了的钮底
	extern const FLinearColor OffText;    // #8a7f88 做不了的钮字

	// --- 字号九档（第四节；1600 x 900 下的像素，FontDPI = 72 所以字号 = 像素）---
	enum class ESize : uint8 { ExtraSmall, S, M, B, L, ExtraLarge, Heading3, Heading2, Heading1 };
	float Px(ESize Size);

	/** 文楷：标题、名字、按钮、年份、氛围句 */
	FSlateFontInfo Kai(ESize Size, bool bBold = false);
	/** Noto Sans SC：正文、数字、表格、菜单、悬停正文、键位 */
	FSlateFontInfo Sans(ESize Size, bool bBold = false);
	/** 心声手写体（合成字体 XW_Voice：中文马善政、日文佑字 舞；没导入时退回文楷）。颜色另有常量 Voice */
	FSlateFontInfo VoiceFont(ESize Size);
	/** 两套字都导进来了没有（没导时退回引擎默认字体，样式板顶上写一行提醒） */
	bool AreFontsLoaded();

	// --- 间距（第四节）---
	constexpr float Gap[] = { 4.f, 6.f, 8.f, 10.f, 14.f, 18.f, 22.f };

	// --- 贴图（第七节；Content/XW/UI/C3/<子目录>/<名>.png，2 倍图）---
	/** 原色贴图，如 "seal/wax"、"frame/pframe"；缺图返回 nullptr。DesignSize 是 1 倍的显示大小 */
	const FSlateBrush* Image(const FString& Name);
	/** 三段贴图（带状标题、燕尾钮）：左右两头不拉伸，中间拉伸 */
	const FSlateBrush* Ribbon(const FString& Name);

	/** 带命名参数取文字、给 FText（XWText::Fmt 给的是 FString） */
	template <typename... ArgTypes>
	FText Fmt(const TCHAR* Key, ArgTypes&&... Args) { return FText::FormatNamed(XWText::Get(Key), Forward<ArgTypes>(Args)...); }

	/** 进游戏前释放画刷与字体（模块关时） */
	void Shutdown();
}
