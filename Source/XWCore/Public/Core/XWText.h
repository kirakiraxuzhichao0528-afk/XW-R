// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"

/**
 * 文字表（项目总则「代码里不写中文」，规格 12「文字表」）。
 *
 * 给玩家看的文字一律放 `Content/XW/Text/<语言>/*.csv`（两列 Key,Text；`#` 开头是注释行），代码里只写键。
 * 中文（zh-Hans）是原文，总是读着当退路：当前语言缺哪条就用中文，两边都缺显示 `{键}` 并打一次警告。
 * 带参数用命名占位符：表里写 `第 {Number} 期`，代码里 `Format(键, Args)`。
 * 读表检查并进数据表检查（`XW.Data.Reload`）：键重复、键里有不该有的字符、别的语言有而中文没有的键、同一个键两种语言的占位符对不上。
 * 只用 Core（FText / FText::Format），XWCore 能用。
 */
namespace XWText
{
	/** 原文语言 */
	XWCORE_API extern const TCHAR* const SourceLanguage;

	/** 切当前语言（文化名：zh-Hans / ja）并重读；设置里切语言时调 */
	XWCORE_API void SetLanguage(const FString& Culture);
	XWCORE_API const FString& GetLanguage();
	/**
	 * 修订号：每次重读表、切语言都 +1。
	 * Get 给的文字不会自己跟着换语言：缓存了文字的地方（参数表的标签、建好的界面）比一下修订号，变了就重建。
	 */
	XWCORE_API uint32 GetRevision();

	/** 这个键的文字（当前语言 → 中文 → `{键}`） */
	XWCORE_API FText Get(const TCHAR* Key);
	XWCORE_API FString Str(const TCHAR* Key);
	/**
	 * 同 Str，但给 `const TCHAR*`：每种文字只存一份、重读表也不释放，指针一直有效。
	 * 给签名是 `const TCHAR*` 的老接口用（各 `Get…Name` 枚举显示名）；新代码用 Str / Get。
	 */
	XWCORE_API const TCHAR* Ptr(const TCHAR* Key);

	/** 带命名占位符的文字 */
	XWCORE_API FText Format(const TCHAR* Key, const FFormatNamedArguments& Args);
	XWCORE_API FString StrF(const TCHAR* Key, const FFormatNamedArguments& Args);
	/** 指定语言的文字（那种语言 → 中文 → `{键}`）：给大模型的提示词一律中文、和界面语言无关时用 */
	XWCORE_API FString StrIn(const FString& Culture, const TCHAR* Key);
	XWCORE_API FString StrFIn(const FString& Culture, const TCHAR* Key, const FFormatNamedArguments& Args);

	/** 整数参数（不加千分位：回合 1000 写 1000 不写 1,000） */
	XWCORE_API FText Int(int32 Value);
	/** 小数参数：固定 Decimals 位，不加千分位（同 %.0f / %.1f） */
	XWCORE_API FText Num(double Value, int32 Decimals = 0);
	/** 带正负号的小数参数（同 %+.0f / %+.1f） */
	XWCORE_API FText Signed(double Value, int32 Decimals = 0);
	/**
	 * 带命名参数取文字、直接给 FString：Fmt(TEXT("TopBar.TurnEra"), TEXT("Turn"), XWText::Int(T), TEXT("Era"), FText::FromString(E))。
	 * 参数值和 FText::FormatNamed 一样（FText、整数会按区域加千分位，所以数字一般先过 Int / Num）。
	 */
	template <typename... ArgTypes>
	FString Fmt(const TCHAR* Key, ArgTypes&&... Args) { return FText::FormatNamed(Get(Key), Forward<ArgTypes>(Args)...).ToString(); }

	/** 有没有这个键（任一语言） */
	XWCORE_API bool Has(const TCHAR* Key);

	/**
	 * Text 是不是这个键在任一已读入语言里的文字。
	 * 按存下来的名字认东西时用（存档、出生池里的名字是起名那一刻的语言，和当前语言不一定相同）
	 */
	XWCORE_API bool IsTextOf(const TCHAR* Key, const FString& Text);

	/** 计数（`XW.Text.Status` 用）：某语言有几条；当前语言比中文少几条 */
	XWCORE_API int32 CountOf(const FString& Culture);
	XWCORE_API void GetMissing(const FString& Culture, TArray<FString>& OutKeys);

	/** 重读全部语言的表并检查；出错写进 OutErrors（英文） */
	XWCORE_API void Reload(TArray<FString>& OutErrors);
}
