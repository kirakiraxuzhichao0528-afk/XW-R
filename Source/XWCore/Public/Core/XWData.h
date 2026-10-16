// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Dom/JsonObject.h"
#include "World/YieldTypes.h"

/**
 * ============================================================================
 * 数据表外置（旧 H-13，2026-09-26 起）
 * ============================================================================
 *
 * 用户定：「能数据驱动就数据驱动」。**内容**（有几条、叫什么、数值多少）放数据文件，
 * **规则**（怎么判、怎么算、什么顺序）留代码。
 *
 * | 项 | 定案 |
 * | --- | --- |
 * | 放哪 | `Content/XW/Data/`（打包：DefaultGame.ini 的 `DirectoriesToAlwaysStageAsUFS`） |
 * | 格式 | 一行一条、栏很多的**平表用 CSV**（能拿 Excel 改，存成「CSV UTF-8」）；有嵌套的用 **JSON** |
 * | 命名 | 文件名、栏名 / 字段名用英文；显示名等值用中文 |
 * | 出错 | **硬失败不回退**：逐条报 Error（文件 · 行 · 栏），这张表不拿代码里的默认值顶上 |
 * | 改完 | 控制台 `XW.Data.Reload` 热重载全部已注册的表，不用重新编译 |
 *
 * CSV 约定：第一行是栏名；首格以 `#` 开头的行是注释；空行跳过；带逗号 / 换行 / 引号的格子用双引号包，
 * 引号写成 `""`（Excel 导出就是这样）。
 * ============================================================================
 */

/** 读进来的一张 CSV 平表 */
struct XWCORE_API FXWCsvTable
{
	/** 相对 `Content/XW/Data/` 的文件名，报错用 */
	FString FileName;
	TArray<FString> Header;
	TArray<TArray<FString>> Rows;
	/** 每一行在文件里的行号（从 1 数，报错用） */
	TArray<int32> RowLines;

	/** 栏名 → 下标；没有返回 INDEX_NONE */
	int32 FindColumn(const TCHAR* Name) const;

	/** 取一格（下标越界返回空串） */
	const FString& Get(int32 Row, int32 Column) const;

	/** 「文件:行 栏」前缀，报错用 */
	FString Where(int32 Row, const TCHAR* Column = nullptr) const;
};

namespace XWData
{
	/** `Content/XW/Data/` 的绝对路径 */
	XWCORE_API FString GetDataDir();

	/**
	 * 读一张 CSV。缺栏名（`RequiredColumns` 里有、表头没有）也算错。
	 * @return 读到了且没有错
	 */
	XWCORE_API bool LoadCsv(const FString& FileName, const TArray<FString>& RequiredColumns,
		FXWCsvTable& Out, TArray<FString>& OutErrors);

	/** 读一个 JSON 对象文件 */
	XWCORE_API bool LoadJson(const FString& FileName, TSharedPtr<FJsonObject>& Out, TArray<FString>& OutErrors);

	// --- 格子解析：出错往 OutErrors 里写一条带位置的，返回 false ---

	XWCORE_API bool ParseInt(const FXWCsvTable& Table, int32 Row, int32 Column, int32& Out, TArray<FString>& OutErrors);
	XWCORE_API bool ParseFloat(const FXWCsvTable& Table, int32 Row, int32 Column, float& Out, TArray<FString>& OutErrors);

	/** 解析一个取值有限的格子：在 `Allowed` 里找，返回它的下标 */
	XWCORE_API bool ParseChoice(const FXWCsvTable& Table, int32 Row, int32 Column,
		const TArray<FString>& Allowed, int32& OutIndex, TArray<FString>& OutErrors);

	// --- 常用格子写法（日语版 T-1a 起：枚举值写英文 Id，即枚举名）------------
	//
	//   | 写法 | 例 |
	//   | --- | --- |
	//   | 产出 | 「Food 2 · Faith 1」（空 = 全 0） |
	//   | 列表 | 「Grassland | Plains」 |
	//   | 开关 | `Yes`；空或 `No` = 否 |
	//   | 数值 | 空 = 0 |

	/** 空格子当 0 */
	XWCORE_API bool ParseFloatOrZero(const FXWCsvTable& Table, int32 Row, int32 Column, float& Out, TArray<FString>& OutErrors);
	XWCORE_API bool ParseIntOrZero(const FXWCsvTable& Table, int32 Row, int32 Column, int32& Out, TArray<FString>& OutErrors);
	XWCORE_API bool ParseBoolCell(const FXWCsvTable& Table, int32 Row, int32 Column, bool& Out, TArray<FString>& OutErrors);

	/** 「Food 2 · Faith 1」→ FYields；产出名用 `GetYieldId` 的英文 Id */
	XWCORE_API bool ParseYieldsCell(const FXWCsvTable& Table, int32 Row, int32 Column, FYields& Out, TArray<FString>& OutErrors);
	XWCORE_API FString FormatYields(const FYields& Yields);

	/** 「A | B」→ [A, B]（去空白、跳过空项） */
	XWCORE_API void SplitList(const FString& Cell, TArray<FString>& Out);

	/** 数字写成格子：能精确还原成同一个 float 的最短写法（整数不带小数点） */
	XWCORE_API FString FormatNumber(double Value);

	/** 中文名 → 枚举值（在 0..Num-1 里找 NameOf 一样的那个） */
	template <typename TEnum>
	bool FindEnumByName(const FString& Text, const TCHAR* (*NameOf)(TEnum), TEnum& Out)
	{
		for (int32 Index = 0; Index < (int32)TEnum::Num; ++Index)
		{
			if (Text == NameOf((TEnum)Index)) { Out = (TEnum)Index; return true; }
		}
		return false;
	}

	/** 「A | B」按英文 Id 读成枚举数组；写错的每项记一条错 */
	template <typename TEnum>
	void ParseEnumList(const FXWCsvTable& Table, int32 Row, const TCHAR* Column, const TCHAR* (*NameOf)(TEnum),
		TArray<TEnum>& Out, TArray<FString>& OutErrors)
	{
		TArray<FString> Items;
		SplitList(Table.Get(Row, Table.FindColumn(Column)), Items);
		for (const FString& Item : Items)
		{
			TEnum Value;
			if (FindEnumByName(Item, NameOf, Value)) { Out.Add(Value); }
			else { OutErrors.Add(FString::Printf(TEXT("%s unknown \"%s\""), *Table.Where(Row, Column), *Item)); }
		}
	}

	/** 单格按英文 Id 读成枚举；bAllowEmpty 时空格子给 Empty */
	template <typename TEnum>
	bool ParseEnumCell(const FXWCsvTable& Table, int32 Row, const TCHAR* Column, const TCHAR* (*NameOf)(TEnum),
		TEnum& Out, TArray<FString>& OutErrors, bool bAllowEmpty = false, TEnum Empty = TEnum::Num)
	{
		const FString& Text = Table.Get(Row, Table.FindColumn(Column));
		if (bAllowEmpty && Text.IsEmpty()) { Out = Empty; return true; }
		if (FindEnumByName(Text, NameOf, Out)) { return true; }
		OutErrors.Add(FString::Printf(TEXT("%s unknown \"%s\""), *Table.Where(Row, Column), *Text));
		return false;
	}

	/** 「A | B」读成 FName 数组 */
	inline void ParseIdList(const FXWCsvTable& Table, int32 Row, const TCHAR* Column, TArray<FName>& Out)
	{
		TArray<FString> Items;
		SplitList(Table.Get(Row, Table.FindColumn(Column)), Items);
		for (const FString& Item : Items) { Out.Add(FName(*Item)); }
	}

	/** 空格子 → NAME_None */
	inline FName ParseIdCell(const FXWCsvTable& Table, int32 Row, const TCHAR* Column)
	{
		const FString& Text = Table.Get(Row, Table.FindColumn(Column));
		return Text.IsEmpty() ? FName(NAME_None) : FName(*Text);
	}

	// --- 表注册与热重载 ---

	/**
	 * 登记一张表的重读函数（在各表的 .cpp 里用静态对象登记）。
	 * 重读函数负责：读文件、校验、替换掉内存里的旧表；出错写进 OutErrors。
	 */
	XWCORE_API void RegisterTable(const TCHAR* Name, TFunction<void(TArray<FString>& OutErrors)> Reload);

	/**
	 * 重读全部已登记的表（按登记名排序 —— 确定性）。
	 * @return 出错条数（每条都已打 Error 日志）
	 */
	XWCORE_API int32 ReloadAll(TArray<FString>& OutErrors);

	/** 已登记的表名（按名排序） */
	XWCORE_API void GetTableNames(TArray<FString>& Out);

	/**
	 * 登记一条跨表校验（引用的 Id 要在别的表里存在这类）。在全部表读完之后跑。
	 */
	XWCORE_API void RegisterCheck(const TCHAR* Name, TFunction<void(TArray<FString>& OutErrors)> Check);

	/**
	 * ⭐ 开局前的统一检查（ER-6-10D D-0，用户定）：重读全部数据表，再跑全部跨表校验。
	 * 有错就不开局，由界面把错误列表弹出来。
	 * @return 出错条数（每条都已打 Error 日志）
	 */
	XWCORE_API int32 CheckAll(TArray<FString>& OutErrors);

	/** 把一批错打成 Error 日志，前缀表名 */
	XWCORE_API void LogErrors(const TCHAR* TableName, const TArray<FString>& Errors);

	// --- 显示文字（日语版 T-7） ---

	/**
	 * 数据表只留 Id 和数值，名字、说明在文字表里，键 `<表>.<Id>.<字段>`（如 `Resources.Wheat.Name`）。
	 * 读表时取：给了 OutErrors 的（必填的字段）文字表里没有就记一条错；没有时返回空串
	 */
	XWCORE_API FString Text(const FString& Table, const FString& Id, const TCHAR* Field, TArray<FString>* OutErrors = nullptr);

	/**
	 * 文字查找（解耦 J8）：`Text` 拿键去文字表查，查法由文本在 `XWText.cpp` 用 `FXWTextLookupRegistrar` 登记，数据不回头调文本。
	 * 找到就写进 Out 返回 true；没登记时一律当找不到
	 */
	using FTextLookup = bool (*)(const FString& Key, FString& Out);
	XWCORE_API void SetTextLookup(FTextLookup Lookup);

	/**
	 * 登记一张表的「重填显示文字」函数：切语言、重读文字表时（`XWText` 修订号 > 1 的每次重读）调，
	 * 只把内存里各定义的文字字段按当前语言重填一遍，不重建数组（别处拿着的指针一直有效）。表还没读时什么都不做
	 */
	XWCORE_API void RegisterTextRefresh(TFunction<void()> Refresh);
	XWCORE_API void RefreshTexts();
}

/** 在 .cpp 里用：`static FXWTextRefreshRegistrar GText([]() { …重填… });` */
struct XWCORE_API FXWTextRefreshRegistrar
{
	explicit FXWTextRefreshRegistrar(TFunction<void()> Refresh) { XWData::RegisterTextRefresh(MoveTemp(Refresh)); }
};

/** 在 .cpp 里用：`static FXWDataTableRegistrar GReg(TEXT("SignatureSkills"), [](TArray<FString>& E){ ... });` */
struct XWCORE_API FXWDataTableRegistrar
{
	FXWDataTableRegistrar(const TCHAR* Name, TFunction<void(TArray<FString>& OutErrors)> Reload)
	{
		XWData::RegisterTable(Name, MoveTemp(Reload));
	}
};

/** 在 .cpp 里用：`static FXWTextLookupRegistrar GLookup(&Lookup);` */
struct XWCORE_API FXWTextLookupRegistrar
{
	explicit FXWTextLookupRegistrar(XWData::FTextLookup Lookup) { XWData::SetTextLookup(Lookup); }
};
