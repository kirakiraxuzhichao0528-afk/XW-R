// Copyright Epic Games, Inc. All Rights Reserved.

#include "Core/XWText.h"
#include "Core/XWData.h"

#include "HAL/FileManager.h"
#include "Misc/Paths.h"
#include "Core/XWLog.h"

namespace XWText
{

const TCHAR* const SourceLanguage = TEXT("zh-Hans");

namespace
{
	/** 一种语言：键 → 文字 */
	using FTextTableMap = TMap<FString, FString>;

	TMap<FString, FTextTableMap>& Tables() { static TMap<FString, FTextTableMap> T; return T; }
	FString& Current() { static FString C = SourceLanguage; return C; }
	bool& Loaded() { static bool b = false; return b; }
	uint32& Revision() { static uint32 R = 0; return R; }
	TSet<FString>& Warned() { static TSet<FString> S; return S; }

	FString TextRoot() { return FPaths::ProjectContentDir() / TEXT("XW") / TEXT("Text"); }

	bool IsGoodKey(const FString& Key)
	{
		if (Key.IsEmpty()) { return false; }
		for (TCHAR C : Key)
		{
			if (!(FChar::IsAlnum(C) && C < 128) && C != TEXT('.') && C != TEXT('_')) { return false; }
		}
		return true;
	}

	/** 文字里的占位符名（`{Name}`），排好序 */
	TArray<FString> Placeholders(const FString& Text)
	{
		TArray<FString> Out;
		int32 Start = INDEX_NONE;
		for (int32 I = 0; I < Text.Len(); ++I)
		{
			if (Text[I] == TEXT('{')) { Start = I; }
			else if (Text[I] == TEXT('}') && Start != INDEX_NONE) { Out.AddUnique(Text.Mid(Start + 1, I - Start - 1)); Start = INDEX_NONE; }
		}
		Out.Sort();
		return Out;
	}

	/** 读一种语言目录下的全部 csv */
	void LoadLanguage(const FString& Culture, FTextTableMap& Out, TArray<FString>& OutErrors)
	{
		Out.Reset();
		TArray<FString> Files;
		IFileManager::Get().FindFiles(Files, *(TextRoot() / Culture / TEXT("*.csv")), /*Files*/ true, /*Dirs*/ false);
		Files.Sort();
		for (const FString& File : Files)
		{
			FXWCsvTable T;
			// 文件名相对 Content/XW/Data（XWData 的约定）
			if (!XWData::LoadCsv(FString::Printf(TEXT("../Text/%s/%s"), *Culture, *File), { TEXT("Key"), TEXT("Text") }, T, OutErrors)) { continue; }
			const int32 KeyCol = T.FindColumn(TEXT("Key"));
			const int32 TextCol = T.FindColumn(TEXT("Text"));
			for (int32 Row = 0; Row < T.Rows.Num(); ++Row)
			{
				const FString Key = T.Get(Row, KeyCol).TrimStartAndEnd();
				if (!IsGoodKey(Key)) { OutErrors.Add(T.Where(Row, TEXT("Key")) + TEXT(" bad key (use ASCII letters, digits, '.' and '_'): ") + Key); continue; }
				if (Out.Contains(Key)) { OutErrors.Add(T.Where(Row, TEXT("Key")) + TEXT(" duplicate key: ") + Key); continue; }
				Out.Add(Key, T.Get(Row, TextCol).Replace(TEXT("\\n"), TEXT("\n")));
			}
		}
	}

	const FString* FindIn(const FString& Culture, const TCHAR* Key)
	{
		if (!Loaded()) { TArray<FString> Errors; Reload(Errors); XWData::LogErrors(TEXT("Text"), Errors); }
		if (const FTextTableMap* Cur = Tables().Find(Culture)) { if (const FString* S = Cur->Find(Key)) { return S; } }
		if (const FTextTableMap* Src = Tables().Find(SourceLanguage)) { if (const FString* S = Src->Find(Key)) { return S; } }
		return nullptr;
	}

	const FString* Find(const TCHAR* Key)
	{
		if (!Loaded()) { TArray<FString> Errors; Reload(Errors); XWData::LogErrors(TEXT("Text"), Errors); }
		if (const FTextTableMap* Cur = Tables().Find(Current())) { if (const FString* S = Cur->Find(Key)) { return S; } }
		if (const FTextTableMap* Src = Tables().Find(SourceLanguage)) { if (const FString* S = Src->Find(Key)) { return S; } }
		return nullptr;
	}

	FString Missing(const TCHAR* Key)
	{
		if (!Warned().Contains(Key))
		{
			Warned().Add(Key);
			UE_LOG(LogXWCore, Warning, TEXT("[XW.Text] missing key: %s"), Key);
		}
		return FString::Printf(TEXT("{%s}"), Key);
	}

	FXWDataTableRegistrar GTextTables(TEXT("Text"), [](TArray<FString>& OutErrors) { Reload(OutErrors); });
}

void Reload(TArray<FString>& OutErrors)
{
	Tables().Reset();
	Warned().Reset();
	TArray<FString> Dirs;
	IFileManager::Get().FindFiles(Dirs, *(TextRoot() / TEXT("*")), /*Files*/ false, /*Dirs*/ true);
	Dirs.Sort();
	for (const FString& Culture : Dirs)
	{
		if (Culture == TEXT("Story")) { continue; }   // 中文剧情表的目录（剧情表另有读法；别的语言的剧情覆盖层在 <语言>/Story/，那里不是 csv，这里也不读）
		FTextTableMap Map;
		LoadLanguage(Culture, Map, OutErrors);
		if (Map.Num() > 0 || Culture == SourceLanguage) { Tables().Add(Culture, MoveTemp(Map)); }
	}
	Loaded() = true;
	++Revision();
	// 切语言、重读文字表：数据表里的显示文字跟着重填（第一次读表时数据表还没取过文字，不用）
	if (Revision() > 1) { XWData::RefreshTexts(); }
	// 别的语言对中文：多出来的键、占位符对不上
	const FTextTableMap* Src = Tables().Find(SourceLanguage);
	for (const TPair<FString, FTextTableMap>& Lang : Tables())
	{
		if (Lang.Key == SourceLanguage) { continue; }
		for (const TPair<FString, FString>& Entry : Lang.Value)
		{
			const FString* Orig = Src ? Src->Find(Entry.Key) : nullptr;
			if (!Orig) { OutErrors.Add(FString::Printf(TEXT("Text/%s: key not in %s: %s"), *Lang.Key, SourceLanguage, *Entry.Key)); continue; }
			if (Placeholders(*Orig) != Placeholders(Entry.Value))
			{
				OutErrors.Add(FString::Printf(TEXT("Text/%s: placeholders differ from %s: %s"), *Lang.Key, SourceLanguage, *Entry.Key));
			}
		}
	}
}

void SetLanguage(const FString& Culture)
{
	const FString Next = Culture.IsEmpty() ? FString(SourceLanguage) : Culture;
	const bool bChanged = Next != Current();
	Current() = Next;
	if (!Loaded()) { TArray<FString> Errors; Reload(Errors); XWData::LogErrors(TEXT("Text"), Errors); }
	else if (bChanged) { ++Revision(); XWData::RefreshTexts(); }   // 数据表里缓存的显示文字（建筑名等）跟着换语言
}

uint32 GetRevision()
{
	if (!Loaded()) { TArray<FString> Errors; Reload(Errors); XWData::LogErrors(TEXT("Text"), Errors); }
	return Revision();
}

const FString& GetLanguage() { return Current(); }

FText Get(const TCHAR* Key)
{
	const FString* S = Find(Key);
	return FText::FromString(S ? *S : Missing(Key));
}

FString Str(const TCHAR* Key)
{
	const FString* S = Find(Key);
	return S ? *S : Missing(Key);
}

FText Format(const TCHAR* Key, const FFormatNamedArguments& Args)
{
	const FString* S = Find(Key);
	if (!S) { return FText::FromString(Missing(Key)); }
	return FText::Format(FTextFormat::FromString(*S), Args);
}

FString StrF(const TCHAR* Key, const FFormatNamedArguments& Args)
{
	return Format(Key, Args).ToString();
}

FString StrIn(const FString& Culture, const TCHAR* Key)
{
	const FString* S = FindIn(Culture, Key);
	return S ? *S : Missing(Key);
}

FString StrFIn(const FString& Culture, const TCHAR* Key, const FFormatNamedArguments& Args)
{
	const FString* S = FindIn(Culture, Key);
	if (!S) { return Missing(Key); }
	return FText::Format(FTextFormat::FromString(*S), Args).ToString();
}

bool Has(const TCHAR* Key) { return Find(Key) != nullptr; }

bool IsTextOf(const TCHAR* Key, const FString& Text)
{
	if (!Loaded()) { TArray<FString> Errors; Reload(Errors); }
	for (const TPair<FString, FTextTableMap>& Lang : Tables())
	{
		if (const FString* S = Lang.Value.Find(Key)) { if (*S == Text) { return true; } }
	}
	return false;
}

const TCHAR* Ptr(const TCHAR* Key)
{
	static TMap<FString, TUniquePtr<FString>> Pool;   // 按文字去重；TUniquePtr 里的 FString 不随 TMap 扩容搬家
	const FString Value = Str(Key);
	if (const TUniquePtr<FString>* Found = Pool.Find(Value)) { return **(*Found); }
	return **Pool.Add(Value, MakeUnique<FString>(Value));
}

FText Int(int32 Value) { return FText::FromString(FString::FromInt(Value)); }

FText Num(double Value, int32 Decimals) { return FText::FromString(FString::Printf(TEXT("%.*f"), FMath::Clamp(Decimals, 0, 6), Value)); }

FText Signed(double Value, int32 Decimals) { return FText::FromString(FString::Printf(TEXT("%+.*f"), FMath::Clamp(Decimals, 0, 6), Value)); }

int32 CountOf(const FString& Culture)
{
	if (!Loaded()) { TArray<FString> Errors; Reload(Errors); }
	const FTextTableMap* Map = Tables().Find(Culture);
	return Map ? Map->Num() : 0;
}

void GetMissing(const FString& Culture, TArray<FString>& OutKeys)
{
	OutKeys.Reset();
	if (!Loaded()) { TArray<FString> Errors; Reload(Errors); }
	const FTextTableMap* Src = Tables().Find(SourceLanguage);
	const FTextTableMap* Map = Tables().Find(Culture);
	if (!Src) { return; }
	for (const TPair<FString, FString>& Entry : *Src) { if (!Map || !Map->Contains(Entry.Key)) { OutKeys.Add(Entry.Key); } }
	OutKeys.Sort();
}

} // namespace XWText

// 登记给数据：`XWData::Text` 拿键来查文字表，数据不回头调文本
namespace
{
	bool LookupTextForData(const FString& Key, FString& Out)
	{
		if (!XWText::Has(*Key)) { return false; }
		Out = XWText::Str(*Key);
		return true;
	}

	FXWTextLookupRegistrar GDataTextLookup(&LookupTextForData);
}
