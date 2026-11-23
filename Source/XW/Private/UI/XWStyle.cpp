// Copyright Epic Games, Inc. All Rights Reserved.

#include "UI/XWStyle.h"

#include "Fonts/CompositeFont.h"
#include "Styling/CoreStyle.h"
#include "Styling/SlateStyle.h"
#include "Styling/SlateStyleRegistry.h"
#include "Brushes/SlateColorBrush.h"
#include "Brushes/SlateNoResource.h"
#include "Brushes/SlateImageBrush.h"
#include "Misc/Paths.h"

#include "World/YieldTypes.h"
#include "Game/XWGameLog.h"

static_assert(static_cast<int32>(EYieldType::Num) == FXWStyle::YieldIconCount,
	"yield icon count must match EYieldType; a new yield needs a new icon.");

TSharedPtr<FSlateStyleSet> FXWStyle::Instance;
TSharedPtr<FStandaloneCompositeFont> FXWStyle::CompositeFont;
bool FXWStyle::bFontsLoaded = false;

const FName FXWStyle::ButtonPrimary(TEXT("XW.Button.Primary"));
const FName FXWStyle::ButtonSecondary(TEXT("XW.Button.Secondary"));
const FName FXWStyle::ButtonListItem(TEXT("XW.Button.ListItem"));
const FName FXWStyle::ButtonBare(TEXT("XW.Button.Bare"));
const FName FXWStyle::SpinBox(TEXT("XW.SpinBox"));
const FName FXWStyle::EditableTextBox(TEXT("XW.EditableTextBox"));
const FName FXWStyle::BrushPanel(TEXT("XW.Brush.Panel"));
const FName FXWStyle::BrushDim(TEXT("XW.Brush.Dim"));
const FName FXWStyle::BrushWhite(TEXT("XW.Brush.White"));
const FName FXWStyle::BrushSeal(TEXT("XW.Brush.Seal"));

namespace
{
	const TCHAR* const RegularFacePath = TEXT("/Game/XW/UI/Fonts/FF_LXGWWenKai_Regular.FF_LXGWWenKai_Regular");
	const TCHAR* const MediumFacePath  = TEXT("/Game/XW/UI/Fonts/FF_LXGWWenKai_Medium.FF_LXGWWenKai_Medium");

	const FName TypefaceRegular(TEXT("Regular"));
	const FName TypefaceBold(TEXT("Bold"));

	/**
	 * 产出图标的文件名后缀，**顺序必须与 `EYieldType` 一致**。
	 * 文件是 `T_Yield_<Key>.png`，与 Codex 交付的素材命名一致。
	 */
	const TCHAR* const YieldKeys[] =
	{
		TEXT("Food"), TEXT("Production"), TEXT("Gold"), TEXT("Science"),
		TEXT("Culture"), TEXT("Divinity"),
	};
	static_assert(UE_ARRAY_COUNT(YieldKeys) == FXWStyle::YieldIconCount, "");

	FName YieldBrushName(int32 Index)
	{
		return FName(*FString::Printf(TEXT("XW.Yield.%s"), YieldKeys[Index]));
	}

	float PointSize(EXWFontSize Size)
	{
		switch (Size)
		{
		case EXWFontSize::Caption:  return 10.0f;
		case EXWFontSize::Body:     return 12.0f;
		case EXWFontSize::Subtitle: return 14.0f;
		case EXWFontSize::Title:    return 18.0f;
		case EXWFontSize::Display:  return 30.0f;
		default:                    return 12.0f;
		}
	}

	/** 直角描边块：底色 + 1 px 描边。圆角半径 0 —— 装饰版是直角 */
	FSlateBrush MakeOutlinedBox(const FLinearColor& Fill, const FLinearColor& Outline)
	{
		FSlateBrush Brush;
		Brush.DrawAs = ESlateBrushDrawType::RoundedBox;
		Brush.TintColor = Fill;
		Brush.OutlineSettings = FSlateBrushOutlineSettings(FVector4(0.0, 0.0, 0.0, 0.0), Outline, 1.0f);
		return Brush;
	}

	FButtonStyle MakeButtonStyle(
		const FLinearColor& Fill, const FLinearColor& FillHover, const FLinearColor& FillPressed,
		const FLinearColor& Outline, const FLinearColor& OutlineHover)
	{
		const FLinearColor DisabledFill(Fill.R, Fill.G, Fill.B, Fill.A * 0.35f);
		return FButtonStyle()
			.SetNormal(MakeOutlinedBox(Fill, Outline))
			.SetHovered(MakeOutlinedBox(FillHover, OutlineHover))
			.SetPressed(MakeOutlinedBox(FillPressed, OutlineHover))
			.SetDisabled(MakeOutlinedBox(DisabledFill, XWColors::GoldFaint))
			.SetNormalPadding(FMargin(18.0f, 9.0f))
			.SetPressedPadding(FMargin(18.0f, 10.0f, 18.0f, 8.0f));
	}
}

const ISlateStyle& FXWStyle::Get()
{
	if (!Instance.IsValid())
	{
		Instance = Create();
		FSlateStyleRegistry::RegisterSlateStyle(*Instance);
	}
	return *Instance;
}

void FXWStyle::Shutdown()
{
	if (Instance.IsValid())
	{
		FSlateStyleRegistry::UnRegisterSlateStyle(*Instance);
		Instance.Reset();
	}
	CompositeFont.Reset();
	bFontsLoaded = false;
}

bool FXWStyle::AreFontsLoaded()
{
	Get();
	return bFontsLoaded;
}

const FSlateBrush* FXWStyle::YieldIcon(int32 YieldIndex)
{
	if (YieldIndex < 0 || YieldIndex >= YieldIconCount)
	{
		return nullptr;
	}

	// 默认笔刷传 nullptr：素材缺失时要能被调用方看出来，而不是画一个空框
	return Get().GetOptionalBrush(YieldBrushName(YieldIndex), nullptr, nullptr);
}

FSlateFontInfo FXWStyle::Font(EXWFontSize Size, bool bBold)
{
	Get();

	if (bFontsLoaded && CompositeFont.IsValid())
	{
		return FSlateFontInfo(CompositeFont, PointSize(Size), bBold ? TypefaceBold : TypefaceRegular);
	}

	// 退路：字体资产没导入时用引擎默认字体，界面至少能用（中文可能缺字）
	return FCoreStyle::GetDefaultFontStyle(bBold ? "Bold" : "Regular", PointSize(Size));
}

namespace XWStyleImpl
{
	// 加载霞鹜文楷两张 FontFace，拼成复合字体；缺资产时只记警告
	static void LoadFonts(bool& bOutFontsLoaded, TSharedPtr<FStandaloneCompositeFont>& OutCompositeFont)
	{
		const UObject* Regular = LoadObject<UObject>(nullptr, RegularFacePath);
		const UObject* Medium = LoadObject<UObject>(nullptr, MediumFacePath);

		bOutFontsLoaded = (Regular != nullptr && Medium != nullptr);
		if (bOutFontsLoaded)
		{
			// FStandaloneCompositeFont 是 FGCObject，会替我们持有两张 FontFace，不被 GC 回收
			OutCompositeFont = MakeShared<FStandaloneCompositeFont>();

			FTypefaceEntry& RegularEntry = OutCompositeFont->DefaultTypeface.Fonts.Add_GetRef(FTypefaceEntry(TypefaceRegular));
			RegularEntry.Font = FFontData(Regular);

			FTypefaceEntry& BoldEntry = OutCompositeFont->DefaultTypeface.Fonts.Add_GetRef(FTypefaceEntry(TypefaceBold));
			BoldEntry.Font = FFontData(Medium);
		}
		else
		{
			UE_LOG(LogXW, Warning,
				TEXT("[XW.Style] LXGW WenKai font asset not found (%s / %s). Run Scripts/import_xw_ui_fonts.py first; falling back to the engine default font."),
				RegularFacePath, MediumFacePath);
		}
	}

	// 产出图标：按 YieldKeys 找 PNG 建笔刷，缺的计数后记一条警告
	// 优先用 `Runtime/` 下缩小过的那份：原图 1254²，七张全尺寸 RGBA 约 44 MB 显存，
	//    而图标在屏幕上最大也就几十像素。原图在 RawAssets/YieldIcons（不进库）：`Runtime/` 缺了图标就是空的。
	static void SetYieldIcons(FSlateStyleSet& Style)
	{
		const FString Base = FPaths::ConvertRelativePathToFull(
			FPaths::ProjectContentDir() / TEXT("XW/ArtAssets/YieldIcons"));

		int32 MissingCount = 0;
		for (int32 Index = 0; Index < FXWStyle::YieldIconCount; ++Index)
		{
			const FString FileName = FString::Printf(TEXT("T_Yield_%s.png"), YieldKeys[Index]);

			FString Path = Base / TEXT("Runtime") / FileName;
			if (!FPaths::FileExists(Path))
			{
				Path = Base / FileName;
			}
			if (!FPaths::FileExists(Path))
			{
				++MissingCount;
				continue;
			}

			// 这里的尺寸只是笔刷的"自然尺寸"，控件自绘时按自己算的矩形画，不受它限制。
			Style.Set(YieldBrushName(Index), new FSlateImageBrush(Path, FVector2D(32.0f, 32.0f)));
		}

		if (MissingCount > 0)
		{
			UE_LOG(LogXW, Warning,
				TEXT("[XW.Style] %d yield icon PNGs not found (%s); those yields will not show on the map."),
				MissingCount, *Base);
		}
	}
}

TSharedRef<FSlateStyleSet> FXWStyle::Create()
{
	TSharedRef<FSlateStyleSet> Style = MakeShared<FSlateStyleSet>(TEXT("XWStyle"));

	// --- 字体 --------------------------------------------------------------
	XWStyleImpl::LoadFonts(bFontsLoaded, CompositeFont);

	// --- 笔刷 --------------------------------------------------------------
	Style->Set(BrushPanel, new FSlateColorBrush(XWColors::InkPanel));
	Style->Set(BrushDim, new FSlateColorBrush(XWColors::InkDim));
	Style->Set(BrushWhite, new FSlateColorBrush(FLinearColor::White));
	{
		FSlateBrush* Seal = new FSlateBrush(MakeOutlinedBox(XWColors::Cinnabar,
			FLinearColor::FromSRGBColor(FColor(0xF4, 0xE9, 0xD8, 0x8C))));
		Style->Set(BrushSeal, Seal);
	}

	// --- 产出图标（七元产出）------------------------------------------------
	XWStyleImpl::SetYieldIcons(*Style);

	// --- 按钮（照原型：主 = 猩红实底无描边；次 = 透明底 + 骨白 40% 细线，悬停铺一层骨白 10%；列表项 = 悬停 8%）---
	const FLinearColor Bone10 = FLinearColor::FromSRGBColor(FColor(0xEF, 0xE4, 0xCC, 0x1A));
	const FLinearColor Bone14 = FLinearColor::FromSRGBColor(FColor(0xEF, 0xE4, 0xCC, 0x24));
	Style->Set(ButtonPrimary, MakeButtonStyle(
		XWColors::Cinnabar, XWColors::CinnabarHi, XWColors::CinnabarLo,
		FLinearColor::Transparent, XWColors::RoseFaint));

	Style->Set(ButtonSecondary, MakeButtonStyle(
		FLinearColor(0.0f, 0.0f, 0.0f, 0.22f), Bone10, Bone14,
		XWColors::PaperLine, XWColors::Paper));

	Style->Set(ButtonListItem, MakeButtonStyle(
		FLinearColor::Transparent, Bone10, Bone14,
		FLinearColor::Transparent, FLinearColor::Transparent));

	Style->Set(ButtonBare, FButtonStyle()
		.SetNormal(FSlateNoResource()).SetHovered(FSlateNoResource()).SetPressed(FSlateNoResource()).SetDisabled(FSlateNoResource())
		.SetNormalPadding(FMargin(0.0f)).SetPressedPadding(FMargin(0.0f)));

	// --- 数值框（开局第一页的参数）-----------------------------------------
	{
		FSlateBrush Fill;
		Fill.DrawAs = ESlateBrushDrawType::Box;
		Fill.TintColor = XWColors::GoldFaint;
		FSlateBrush FillActive = Fill;
		FillActive.TintColor = XWColors::GoldDim;

		Style->Set(SpinBox, FSpinBoxStyle()
			.SetBackgroundBrush(MakeOutlinedBox(FLinearColor(0.0f, 0.0f, 0.0f, 0.35f), XWColors::PaperFaint))
			.SetHoveredBackgroundBrush(MakeOutlinedBox(FLinearColor(0.0f, 0.0f, 0.0f, 0.45f), XWColors::Gold))
			.SetActiveBackgroundBrush(MakeOutlinedBox(FLinearColor(0.0f, 0.0f, 0.0f, 0.55f), XWColors::GoldHi))
			.SetInactiveFillBrush(Fill)
			.SetHoveredFillBrush(Fill)
			.SetActiveFillBrush(FillActive)
			.SetArrowsImage(FSlateNoResource())
			.SetForegroundColor(XWColors::Paper)
			.SetTextPadding(FMargin(8.0f, 3.0f)));
	}

	// --- 文字输入框（存档名）字体由控件自己设：样式表建立时字体资产可能还没加载 -------------
	Style->Set(EditableTextBox, FEditableTextBoxStyle()
		.SetBackgroundImageNormal(MakeOutlinedBox(FLinearColor(0.0f, 0.0f, 0.0f, 0.35f), XWColors::PaperFaint))
		.SetBackgroundImageHovered(MakeOutlinedBox(FLinearColor(0.0f, 0.0f, 0.0f, 0.45f), XWColors::Gold))
		.SetBackgroundImageFocused(MakeOutlinedBox(FLinearColor(0.0f, 0.0f, 0.0f, 0.55f), XWColors::GoldHi))
		.SetBackgroundImageReadOnly(MakeOutlinedBox(FLinearColor(0.0f, 0.0f, 0.0f, 0.2f), XWColors::GoldFaint))
		.SetPadding(FMargin(12.0f, 8.0f))
		.SetForegroundColor(XWColors::Paper)
		.SetFocusedForegroundColor(XWColors::GoldHi)
		.SetBackgroundColor(FLinearColor::White));

	return Style;
}
