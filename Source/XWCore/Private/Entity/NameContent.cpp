// Copyright Epic Games, Inc. All Rights Reserved.

#include "Entity/NameTable.h"

#include "Core/XWData.h"
#include "Core/XWText.h"

/**
 * ⭐ 名字内容表 —— 各神话中的**凡人**（英雄、王、匠人、先知、旅人）。
 *
 * ⚠️ 挑选原则：
 *   1. **不用神名** —— 神在本作是一等实体，另有名字。
 *   2. 半神也不用 —— ⭐ 序列体系里"半神"是有含义的。
 *   3. 优先取有名有姓、读得顺的中文译名。
 *   4. ⚠️⚠️ **绝不能出现「亚当」「夏娃」** —— 亚当是准神，
 *      ⭐⭐ 名字池里再出一个亚当，画面上会有两个亚当，
 *      而那看着像实体系统重复生成，查不到内容表这边来。
 *      读表时会拦下。
 *
 * ⭐ 共 **533** 个，来自 23 组神话（2026-09-20 由约 144 个扩充而来）。
 *   ⚠️ 扩充的直接原因：批量生成 300 个角色时，130 个名字必然大量重复。
 *
 * ⚠️ 重名**仍然可能**（500 个名字、一局几百人）—— 显示时由 `XWFamily::GetDisplayName` 加括号区分（重做落地 2f），
 *   ⭐ 不是继续堆名字。
 *
 * ⭐ 2026-09-27 起名字在 `Content/XW/Data/Names.csv`（ER-6-10D D-7），按出处分组，Group 栏只给人看。
 */

namespace XWNames
{

namespace
{
	const TCHAR* NameFile = TEXT("Names.csv");

	TArray<FString>& NameStorage() { static TArray<FString> T; return T; }
	TArray<FString>& NameIds() { static TArray<FString> T; return T; }   // 与 NameStorage 一一对应（日语版 T-7d）
	bool& NamesLoaded() { static bool b = false; return b; }

	/**
	 * 读 `Names.csv`（2026-09-27 起数据驱动，ER-6-10D D-7；原来写死在这个文件里，靠 Git 兜底）。Group 栏只给人看，不读。
	 * 日语版 T-7d 起表里只有 Id（N001…）和 Group，名字在文字表 `Names.<Id>.Name`：抽名时取当前语言（日语是片假名），
	 * 起好的名字存进世界后不跟着换语言（2026-10-14 用户定 1 甲）
	 */
	void LoadNames(TArray<FString>& OutErrors)
	{
		static const TArray<FString> Required = { TEXT("Id"), TEXT("Group") };
		TArray<FString> Out, OutIds;
		FXWCsvTable T;
		XWData::LoadCsv(NameFile, Required, T, OutErrors);
		const int32 IdColumn = T.FindColumn(TEXT("Id"));

		TSet<FString> Seen;
		for (int32 Row = 0; Row < T.Rows.Num(); ++Row)
		{
			const FString Id = T.Get(Row, IdColumn).TrimStartAndEnd();
			const FString Name = XWData::Text(TEXT("Names"), Id, TEXT("Name"), &OutErrors);
			if (Name.IsEmpty()) { continue; }
			// ⚠️⚠️ 亚当是准神 —— 名字池里再出一个亚当，画面上会有两个亚当，看着像实体系统重复生成
			if (XWText::IsTextOf(TEXT("Name.Adam"), Name) || XWText::IsTextOf(TEXT("Name.Eve"), Name))
			{
				OutErrors.Add(FString::Printf(TEXT("%s cannot use \"%s\" (Adam is a demigod; the name pool must not contain another)"), *T.Where(Row, TEXT("Name")), *Name));
				continue;
			}
			if (Seen.Contains(Name)) { OutErrors.Add(FString::Printf(TEXT("%s duplicate \"%s\""), *T.Where(Row, TEXT("Name")), *Name)); continue; }
			Seen.Add(Name);
			Out.Add(Name);
			OutIds.Add(Id);
		}

		NameStorage() = MoveTemp(Out);
		NameIds() = MoveTemp(OutIds);
		NamesLoaded() = true;
	}

	FXWDataTableRegistrar GNameTable(TEXT("Names"), [](TArray<FString>& OutErrors) { LoadNames(OutErrors); });
	FXWTextRefreshRegistrar GNameText([]()   // 切语言时重填（日语版 T-7d）：之后抽的名字用新语言，已经起好的不变
	{
		for (int32 I = 0; I < NameStorage().Num() && I < NameIds().Num(); ++I) { NameStorage()[I] = XWData::Text(TEXT("Names"), NameIds()[I], TEXT("Name")); }
	});
}

const TArray<FString>& GetAll()
{
	if (!NamesLoaded())
	{
		TArray<FString> Errors;
		LoadNames(Errors);
		XWData::LogErrors(TEXT("Names"), Errors);
	}
	return NameStorage();
}


FString Roll(FRandomStream& Stream)
{
	const TArray<FString>& Names = GetAll();

	// ⚠️ 空表时给一个**看得出没配内容**的名字 ——
	//    ⭐ 别返回空串：空名字会在面板上表现为"这个人没有名字"，
	//       而那看着像显示层的 bug，查不到内容表这边来。
	if (Names.Num() == 0)
	{
		return TEXT("(unnamed)");
	}

	return Names[Stream.RandRange(0, Names.Num() - 1)];
}

FString Localize(const FString& Name)
{
	if (Name.IsEmpty()) { return Name; }

	for (const TCHAR* Key : { TEXT("Name.Adam"), TEXT("Name.Eve") })
	{
		if (XWText::IsTextOf(Key, Name)) { return XWText::Str(Key); }
	}

	GetAll();
	for (const FString& Id : NameIds())
	{
		const FString Key = FString::Printf(TEXT("Names.%s.Name"), *Id);
		if (XWText::IsTextOf(*Key, Name)) { return XWText::Str(*Key); }
	}
	return Name;
}

} // namespace XWNames
