// Copyright Epic Games, Inc. All Rights Reserved.

#include "UI/C3/XWTheme.h"

#include "Brushes/SlateDynamicImageBrush.h"
#include "Fonts/CompositeFont.h"
#include "Misc/Paths.h"
#include "Misc/FileHelper.h"
#include "Styling/CoreStyle.h"
#include "Game/XWGameLog.h"

namespace XWTheme
{
	namespace
	{
		FLinearColor Hex(uint8 R, uint8 G, uint8 B, float A = 1.0f)
		{
			FLinearColor C = FLinearColor::FromSRGBColor(FColor(R, G, B));
			C.A = A;
			return C;
		}
	}

	const FLinearColor Ink       = Hex(0x0a, 0x08, 0x0b);
	const FLinearColor Ink2      = Hex(0x0b, 0x09, 0x0c);
	const FLinearColor Panel     = Hex(0x17, 0x13, 0x1a);
	const FLinearColor Panel2    = Hex(0x14, 0x10, 0x16);
	const FLinearColor Slot      = Hex(0x1d, 0x17, 0x20);
	const FLinearColor Line      = Hex(0x3d, 0x33, 0x40);
	const FLinearColor Line2     = Hex(0x2c, 0x24, 0x30);
	const FLinearColor Line3     = Hex(0x3a, 0x31, 0x3d);
	const FLinearColor Cream     = Hex(0xfb, 0xec, 0xc9);
	const FLinearColor Text      = Hex(0xe6, 0xd6, 0xb4);
	const FLinearColor Dim       = Hex(0xa8, 0x9a, 0x86);
	const FLinearColor Red       = Hex(0xef, 0x2b, 0x3d);
	const FLinearColor RedLight  = Hex(0xf2, 0x40, 0x4f);
	const FLinearColor RedDeep   = Hex(0xa3, 0x14, 0x1f);
	const FLinearColor RedDark   = Hex(0x5a, 0x1a, 0x24);
	const FLinearColor RedTab    = Hex(0x2a, 0x1a, 0x20);
	const FLinearColor Gold      = Hex(0xe9, 0xb9, 0x49);
	const FLinearColor GoldLight = Hex(0xff, 0xe3, 0xa0);
	const FLinearColor GoldLine  = Hex(0xe9, 0xb9, 0x49, 0.3f);
	const FLinearColor God       = Hex(0x9b, 0x7b, 0xf0);
	const FLinearColor GodLight  = Hex(0xc7, 0xb3, 0xff);
	const FLinearColor GodText   = Hex(0xe3, 0xd6, 0xff);
	const FLinearColor Voice     = Hex(0x58, 0xdc, 0xc0);
	const FLinearColor Good      = Hex(0x9f, 0xd0, 0x8a);
	const FLinearColor Up        = Hex(0x8f, 0xe0, 0xa6);
	const FLinearColor Bad       = Hex(0xff, 0x8a, 0x96);
	const FLinearColor WarnMajor = Hex(0xff, 0x8a, 0x96);
	const FLinearColor WarnMinor = Hex(0xf2, 0x9a, 0x4a);
	const FLinearColor WoodDark  = Hex(0x2a, 0x1a, 0x10);
	const FLinearColor WoodLine  = Hex(0x8a, 0x6a, 0x40);
	const FLinearColor WoodText  = Hex(0x6b, 0x52, 0x36);
	const FLinearColor Dark      = Hex(0x08, 0x05, 0x0a, 0.62f);
	const FLinearColor Shadow    = Hex(0x00, 0x00, 0x00, 0.5f);
	const FLinearColor OffFill   = Hex(0x2a, 0x22, 0x30);
	const FLinearColor OffText   = Hex(0x8a, 0x7f, 0x88);

	float Px(ESize Size)
	{
		switch (Size)
		{
		case ESize::ExtraSmall: return 12.f;
		case ESize::S:  return 13.f;
		case ESize::M:  return 14.f;
		case ESize::B:  return 15.f;
		case ESize::L:  return 16.f;
		case ESize::ExtraLarge: return 18.f;
		case ESize::Heading3: return 22.f;
		case ESize::Heading2: return 28.f;
		case ESize::Heading1: return 36.f;
		default:        return 15.f;
		}
	}

	namespace
	{
		const FName Regular(TEXT("Regular"));
		const FName Bold(TEXT("Bold"));

		struct FFamily
		{
			const TCHAR* RegularPath;
			const TCHAR* BoldPath;
			/** 日文子家族（Cultures = ja）；没导入就只用中文那一套 */
			const TCHAR* JaRegularPath;
			const TCHAR* JaBoldPath;
			TSharedPtr<FStandaloneCompositeFont> Font;
			bool bTried = false;
		};

		// 合成字体 XW_Kai、XW_Sans（第五节）与 XW_Voice（心声手写体）：FontFace 资产由 Scripts/import_xw_ui_fonts.py、import_xw_c3_fonts.py、import_xw_c3_ja_fonts.py 导入
		FFamily KaiFamily{ TEXT("/Game/XW/UI/Fonts/FF_LXGWWenKai_Regular.FF_LXGWWenKai_Regular"), TEXT("/Game/XW/UI/Fonts/FF_LXGWWenKai_Medium.FF_LXGWWenKai_Medium"),
			TEXT("/Game/XW/UI/Fonts/FF_KleeOne_Regular.FF_KleeOne_Regular"), TEXT("/Game/XW/UI/Fonts/FF_KleeOne_SemiBold.FF_KleeOne_SemiBold") };
		FFamily SansFamily{ TEXT("/Game/XW/UI/Fonts/FF_NotoSansSC_Regular.FF_NotoSansSC_Regular"), TEXT("/Game/XW/UI/Fonts/FF_NotoSansSC_Bold.FF_NotoSansSC_Bold"),
			TEXT("/Game/XW/UI/Fonts/FF_NotoSansJP_Regular.FF_NotoSansJP_Regular"), TEXT("/Game/XW/UI/Fonts/FF_NotoSansJP_Bold.FF_NotoSansJP_Bold") };
		FFamily VoiceFamily{ TEXT("/Game/XW/UI/Fonts/FF_MaShanZheng_Regular.FF_MaShanZheng_Regular"), TEXT("/Game/XW/UI/Fonts/FF_MaShanZheng_Regular.FF_MaShanZheng_Regular"),
			TEXT("/Game/XW/UI/Fonts/FF_YujiMai_Regular.FF_YujiMai_Regular"), TEXT("/Game/XW/UI/Fonts/FF_YujiMai_Regular.FF_YujiMai_Regular") };

		const TSharedPtr<FStandaloneCompositeFont>& Load(FFamily& F)
		{
			if (!F.bTried)
			{
				F.bTried = true;
				const UObject* R = LoadObject<UObject>(nullptr, F.RegularPath);
				const UObject* B = LoadObject<UObject>(nullptr, F.BoldPath);
				if (R && B)
				{
					F.Font = MakeShared<FStandaloneCompositeFont>();   // FGCObject：替我们持有两张 FontFace
					F.Font->DefaultTypeface.Fonts.Add_GetRef(FTypefaceEntry(Regular)).Font = FFontData(R);
					F.Font->DefaultTypeface.Fonts.Add_GetRef(FTypefaceEntry(Bold)).Font = FFontData(B);
					const UObject* JR = F.JaRegularPath ? LoadObject<UObject>(nullptr, F.JaRegularPath) : nullptr;
					const UObject* JB = F.JaBoldPath ? LoadObject<UObject>(nullptr, F.JaBoldPath) : nullptr;
					if (JR && JB)   // 日文子家族：当前语言是日语时 Slate 挑它（编辑器里要 XW.UI.Lang 切文化才看得到）
					{
						FCompositeSubFont& Ja = F.Font->SubTypefaces.AddDefaulted_GetRef();
						Ja.Cultures = TEXT("ja");
						// Slate 只在子字体写了字符范围时才用它：假名、CJK 标点、汉字、全角；数字与拉丁字母仍走默认字体（宽度和中文一样）
						for (const FInt32Range& Range : { FInt32Range(0x3000, 0x3100), FInt32Range(0x31F0, 0x3200), FInt32Range(0x3400, 0x4DC0), FInt32Range(0x4E00, 0xA000), FInt32Range(0xF900, 0xFB00), FInt32Range(0xFF00, 0xFFF0) })
						{
							Ja.CharacterRanges.Add(Range);
						}
						Ja.Typeface.Fonts.Add_GetRef(FTypefaceEntry(Regular)).Font = FFontData(JR);
						Ja.Typeface.Fonts.Add_GetRef(FTypefaceEntry(Bold)).Font = FFontData(JB);
					}
					else { UE_LOG(LogXW, Warning, TEXT("[XW.Theme] Japanese font asset missing (%s); Japanese text uses the Chinese glyphs"), F.JaRegularPath ? F.JaRegularPath : TEXT("-")); }
				}
				else
				{
					UE_LOG(LogXW, Warning, TEXT("[XW.Theme] font asset missing (%s / %s); falling back to the engine default font"), F.RegularPath, F.BoldPath);
				}
			}
			return F.Font;
		}

		FSlateFontInfo Make(FFamily& F, ESize Size, bool bBold)
		{
			const TSharedPtr<FStandaloneCompositeFont>& Font = Load(F);
			if (Font.IsValid()) { return FSlateFontInfo(Font, Px(Size), bBold ? Bold : Regular); }
			return FCoreStyle::GetDefaultFontStyle(bBold ? "Bold" : "Regular", Px(Size));
		}

		TMap<FString, TUniquePtr<FSlateBrush>>& Brushes() { static TMap<FString, TUniquePtr<FSlateBrush>> M; return M; }

		FString PngPath(const FString& Name)
		{
			return FPaths::ConvertRelativePathToFull(FPaths::ProjectContentDir() / TEXT("XW/UI/C3") / (Name + TEXT(".png")));
		}

		/** 贴图是 2 倍图：读 PNG 头里的宽高，显示大小取一半 */
		FVector2D DesignSizeOf(const FString& File)
		{
			TArray<uint8> Head;
			if (!FFileHelper::LoadFileToArray(Head, *File) || Head.Num() < 24) { return FVector2D(16.0, 16.0); }
			auto Be32 = [&Head](int32 At) { return (Head[At] << 24) | (Head[At + 1] << 16) | (Head[At + 2] << 8) | Head[At + 3]; };
			return FVector2D(Be32(16) * 0.5, Be32(20) * 0.5);
		}
	}

	FSlateFontInfo Kai(ESize Size, bool bBold) { return Make(KaiFamily, Size, bBold); }
	FSlateFontInfo Sans(ESize Size, bool bBold) { return Make(SansFamily, Size, bBold); }
	FSlateFontInfo VoiceFont(ESize Size)
	{
		const TSharedPtr<FStandaloneCompositeFont>& Font = Load(VoiceFamily);
		return Font.IsValid() ? FSlateFontInfo(Font, Px(Size), Regular) : Kai(Size);   // 没导入时退回文楷
	}
	bool AreFontsLoaded() { return Load(KaiFamily).IsValid() && Load(SansFamily).IsValid(); }

	const FSlateBrush* Image(const FString& Name)
	{
		if (const TUniquePtr<FSlateBrush>* Found = Brushes().Find(Name)) { return Found->Get(); }
		const FString File = PngPath(Name);
		if (!FPaths::FileExists(File))
		{
			UE_LOG(LogXW, Warning, TEXT("[XW.Theme] image missing: %s"), *File);
			Brushes().Add(Name, nullptr);
			return nullptr;
		}
		// 动态画刷：不在已登记的样式集里，资源管理器按需从磁盘读（FSlateImageBrush 读不到，画成白块）
		TUniquePtr<FSlateBrush> Owned = MakeUnique<FSlateDynamicImageBrush>(FName(*File), DesignSizeOf(File));
		FSlateBrush* B = Owned.Get();
		Brushes().Add(Name, MoveTemp(Owned));
		return B;
	}

	const FSlateBrush* Ribbon(const FString& Name)
	{
		const FString Key = TEXT("ribbon:") + Name;
		if (const TUniquePtr<FSlateBrush>* Found = Brushes().Find(Key)) { return Found->Get(); }
		const FString File = PngPath(Name);
		if (!FPaths::FileExists(File))
		{
			UE_LOG(LogXW, Warning, TEXT("[XW.Theme] ribbon missing: %s"), *File);
			Brushes().Add(Key, nullptr);
			return nullptr;
		}
		// 燕尾切口占宽的 6% ~ 8%：两头各留 9% 不拉伸
		TUniquePtr<FSlateBrush> Owned = MakeUnique<FSlateDynamicImageBrush>(FName(*File), DesignSizeOf(File));
		FSlateBrush* B = Owned.Get();
		B->DrawAs = ESlateBrushDrawType::Box;
		const float M = Name.Contains(TEXT("fold")) ? 0.2f : 0.09f;   // 带折尾的两头更宽
		B->Margin = FMargin(M, 0.0f, M, 0.0f);
		Brushes().Add(Key, MoveTemp(Owned));
		return B;
	}

	void Shutdown()
	{
		Brushes().Empty();
		KaiFamily.Font.Reset(); KaiFamily.bTried = false;
		SansFamily.Font.Reset(); SansFamily.bTried = false;
	}
}
