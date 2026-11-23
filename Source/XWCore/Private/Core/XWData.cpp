// Copyright Epic Games, Inc. All Rights Reserved.

#include "Core/XWData.h"

#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "Serialization/JsonReader.h"
#include "Serialization/JsonSerializer.h"
#include "Core/XWLog.h"

// ---------------------------------------------------------------------------
// FXWCsvTable
// ---------------------------------------------------------------------------

int32 FXWCsvTable::FindColumn(const TCHAR* Name) const
{
	for (int32 Index = 0; Index < Header.Num(); ++Index)
	{
		if (Header[Index] == Name) { return Index; }
	}
	return INDEX_NONE;
}

const FString& FXWCsvTable::Get(int32 Row, int32 Column) const
{
	static const FString Empty;
	if (!Rows.IsValidIndex(Row) || !Rows[Row].IsValidIndex(Column)) { return Empty; }
	return Rows[Row][Column];
}

FString FXWCsvTable::Where(int32 Row, const TCHAR* Column) const
{
	const int32 Line = RowLines.IsValidIndex(Row) ? RowLines[Row] : 0;
	return Column
		? FString::Printf(TEXT("%s:%d column \"%s\""), *FileName, Line, Column)
		: FString::Printf(TEXT("%s:%d"), *FileName, Line);
}

namespace XWData
{

FString GetDataDir()
{
	return FPaths::ProjectContentDir() / TEXT("XW") / TEXT("Data");
}

namespace
{
	/**
	 * RFC 4180 式切分：引号包起来的格子里可以有逗号、换行、`""`。
	 * 输出每条记录（格子列表）和它起始的行号。
	 */
	bool SplitCsv(const FString& Text, const FString& FileName,
		TArray<TArray<FString>>& OutRecords, TArray<int32>& OutLines, TArray<FString>& OutErrors)
	{
		TArray<FString> Record;
		FString Cell;
		bool bQuoted = false;
		bool bCellWasQuoted = false;
		int32 Line = 1;
		int32 RecordLine = 1;

		auto EndCell = [&]()
		{
			Record.Add(bCellWasQuoted ? Cell : Cell.TrimStartAndEnd());
			Cell.Reset();
			bCellWasQuoted = false;
		};
		auto EndRecord = [&]()
		{
			EndCell();
			const bool bBlank = Record.Num() == 1 && Record[0].IsEmpty();
			if (!bBlank)
			{
				OutRecords.Add(Record);
				OutLines.Add(RecordLine);
			}
			Record.Reset();
		};

		const int32 Len = Text.Len();
		for (int32 I = 0; I < Len; ++I)
		{
			const TCHAR C = Text[I];
			if (bQuoted)
			{
				if (C == TEXT('"'))
				{
					if (I + 1 < Len && Text[I + 1] == TEXT('"')) { Cell.AppendChar(TEXT('"')); ++I; }
					else { bQuoted = false; }
				}
				else
				{
					if (C == TEXT('\n')) { ++Line; }
					if (C != TEXT('\r')) { Cell.AppendChar(C); }
				}
				continue;
			}

			if (C == TEXT('"') && Cell.TrimStartAndEnd().IsEmpty())
			{
				Cell.Reset();
				bQuoted = true;
				bCellWasQuoted = true;
			}
			else if (C == TEXT(','))
			{
				EndCell();
			}
			else if (C == TEXT('\n'))
			{
				EndRecord();
				++Line;
				RecordLine = Line;
			}
			else if (C != TEXT('\r'))
			{
				Cell.AppendChar(C);
			}
		}

		if (bQuoted)
		{
			OutErrors.Add(FString::Printf(TEXT("%s:%d unclosed quote"), *FileName, RecordLine));
			return false;
		}
		if (!Cell.IsEmpty() || Record.Num() > 0) { EndRecord(); }
		return true;
	}

	struct FRegisteredTable
	{
		FString Name;
		TFunction<void(TArray<FString>&)> Reload;
	};

	TArray<FRegisteredTable>& GetRegistry()
	{
		static TArray<FRegisteredTable> Registry;
		return Registry;
	}

	TArray<FRegisteredTable>& GetChecks()
	{
		static TArray<FRegisteredTable> Checks;
		return Checks;
	}
}

bool LoadCsv(const FString& FileName, const TArray<FString>& RequiredColumns,
	FXWCsvTable& Out, TArray<FString>& OutErrors)
{
	Out = FXWCsvTable();
	Out.FileName = FileName;

	const int32 ErrorsBefore = OutErrors.Num();
	FString Text;
	if (!FFileHelper::LoadFileToString(Text, *(GetDataDir() / FileName)))
	{
		OutErrors.Add(FString::Printf(TEXT("%s cannot be read (%s)"), *FileName, *(GetDataDir() / FileName)));
		return false;
	}

	TArray<TArray<FString>> Records;
	TArray<int32> Lines;
	if (!SplitCsv(Text, FileName, Records, Lines, OutErrors)) { return false; }

	bool bHaveHeader = false;
	for (int32 Index = 0; Index < Records.Num(); ++Index)
	{
		TArray<FString>& Record = Records[Index];
		if (Record.Num() > 0 && Record[0].StartsWith(TEXT("#"))) { continue; }   // 注释行

		if (!bHaveHeader)
		{
			Out.Header = Record;
			bHaveHeader = true;
			continue;
		}

		// Excel 常在行尾补空格子；多出来的只要是空的就不算错
		while (Record.Num() > Out.Header.Num() && Record.Last().IsEmpty()) { Record.Pop(); }
		if (Record.Num() > Out.Header.Num())
		{
			OutErrors.Add(FString::Printf(TEXT("%s:%d has %d cells, header has only %d columns"),
				*FileName, Lines[Index], Record.Num(), Out.Header.Num()));
			continue;
		}
		Record.SetNum(Out.Header.Num());   // 少的补空
		Out.Rows.Add(MoveTemp(Record));
		Out.RowLines.Add(Lines[Index]);
	}

	if (!bHaveHeader)
	{
		OutErrors.Add(FString::Printf(TEXT("%s has no header"), *FileName));
		return false;
	}
	for (const FString& Column : RequiredColumns)
	{
		if (Out.FindColumn(*Column) == INDEX_NONE)
		{
			OutErrors.Add(FString::Printf(TEXT("%s header missing column \"%s\""), *FileName, *Column));
		}
	}
	return OutErrors.Num() == ErrorsBefore;
}

bool LoadJson(const FString& FileName, TSharedPtr<FJsonObject>& Out, TArray<FString>& OutErrors)
{
	Out.Reset();
	FString Text;
	if (!FFileHelper::LoadFileToString(Text, *(GetDataDir() / FileName)))
	{
		OutErrors.Add(FString::Printf(TEXT("%s cannot be read (%s)"), *FileName, *(GetDataDir() / FileName)));
		return false;
	}
	const TSharedRef<TJsonReader<>> Reader = TJsonReaderFactory<>::Create(Text);
	if (!FJsonSerializer::Deserialize(Reader, Out) || !Out.IsValid())
	{
		OutErrors.Add(FString::Printf(TEXT("%s is not a valid JSON object: %s"), *FileName, *Reader->GetErrorMessage()));
		Out.Reset();
		return false;
	}
	return true;
}

bool ParseInt(const FXWCsvTable& Table, int32 Row, int32 Column, int32& Out, TArray<FString>& OutErrors)
{
	const FString& Cell = Table.Get(Row, Column);
	if (Cell.IsEmpty() || !Cell.IsNumeric() || Cell.Contains(TEXT(".")))
	{
		OutErrors.Add(FString::Printf(TEXT("%s must be an integer, got \"%s\""),
			*Table.Where(Row, Table.Header.IsValidIndex(Column) ? *Table.Header[Column] : TEXT("?")), *Cell));
		return false;
	}
	Out = FCString::Atoi(*Cell);
	return true;
}

bool ParseFloat(const FXWCsvTable& Table, int32 Row, int32 Column, float& Out, TArray<FString>& OutErrors)
{
	FString Cell = Table.Get(Row, Column);
	const bool bPercent = Cell.EndsWith(TEXT("%"));
	if (bPercent) { Cell.LeftChopInline(1); }
	if (Cell.IsEmpty() || !Cell.IsNumeric())
	{
		OutErrors.Add(FString::Printf(TEXT("%s must be a number, got \"%s\""),
			*Table.Where(Row, Table.Header.IsValidIndex(Column) ? *Table.Header[Column] : TEXT("?")), *Table.Get(Row, Column)));
		return false;
	}
	Out = FCString::Atof(*Cell) / (bPercent ? 100.0f : 1.0f);
	return true;
}

bool ParseChoice(const FXWCsvTable& Table, int32 Row, int32 Column,
	const TArray<FString>& Allowed, int32& OutIndex, TArray<FString>& OutErrors)
{
	const FString& Cell = Table.Get(Row, Column);
	OutIndex = Allowed.IndexOfByKey(Cell);
	if (OutIndex == INDEX_NONE)
	{
		OutErrors.Add(FString::Printf(TEXT("%s must be one of %s, got \"%s\""),
			*Table.Where(Row, Table.Header.IsValidIndex(Column) ? *Table.Header[Column] : TEXT("?")),
			*FString::Join(Allowed, TEXT(" / ")), *Cell));
		return false;
	}
	return true;
}

namespace
{
	FString ColumnName(const FXWCsvTable& Table, int32 Column)
	{
		return Table.Header.IsValidIndex(Column) ? Table.Header[Column] : FString(TEXT("?"));
	}
}

bool ParseFloatOrZero(const FXWCsvTable& Table, int32 Row, int32 Column, float& Out, TArray<FString>& OutErrors)
{
	if (Table.Get(Row, Column).IsEmpty()) { Out = 0.0f; return true; }
	return ParseFloat(Table, Row, Column, Out, OutErrors);
}

bool ParseIntOrZero(const FXWCsvTable& Table, int32 Row, int32 Column, int32& Out, TArray<FString>& OutErrors)
{
	if (Table.Get(Row, Column).IsEmpty()) { Out = 0; return true; }
	return ParseInt(Table, Row, Column, Out, OutErrors);
}

bool ParseBoolCell(const FXWCsvTable& Table, int32 Row, int32 Column, bool& Out, TArray<FString>& OutErrors)
{
	const FString& Cell = Table.Get(Row, Column);
	if (Cell.IsEmpty() || Cell == TEXT("No")) { Out = false; return true; }
	if (Cell == TEXT("Yes")) { Out = true; return true; }
	OutErrors.Add(FString::Printf(TEXT("%s must be Yes, No or empty, got \"%s\""), *Table.Where(Row, *ColumnName(Table, Column)), *Cell));
	return false;
}

void SplitList(const FString& Cell, TArray<FString>& Out)
{
	Out.Reset();
	TArray<FString> Parts;
	Cell.ParseIntoArray(Parts, TEXT("|"), true);
	for (FString& Part : Parts)
	{
		Part.TrimStartAndEndInline();
		if (!Part.IsEmpty()) { Out.Add(Part); }
	}
}

bool ParseYieldsCell(const FXWCsvTable& Table, int32 Row, int32 Column, FYields& Out, TArray<FString>& OutErrors)
{
	Out = FYields();
	const FString& Cell = Table.Get(Row, Column);
	if (Cell.IsEmpty()) { return true; }

	TArray<FString> Parts;
	Cell.ParseIntoArray(Parts, TEXT("·"), true);
	bool bOk = true;
	for (FString Part : Parts)
	{
		Part.TrimStartAndEndInline();
		FString Name, Number;
		if (!Part.Split(TEXT(" "), &Name, &Number, ESearchCase::CaseSensitive, ESearchDir::FromEnd))
		{
			Name = Part;
		}
		Name.TrimStartAndEndInline();
		Number.TrimStartAndEndInline();
		int32 Found = INDEX_NONE;
		for (int32 Index = 0; Index < static_cast<int32>(EYieldType::Num); ++Index)
		{
			if (Name == GetYieldId(static_cast<EYieldType>(Index))) { Found = Index; break; }
		}
		if (Found == INDEX_NONE || Number.IsEmpty() || !Number.IsNumeric())
		{
			OutErrors.Add(FString::Printf(TEXT("%s yields must be written like \"Food 2 · Faith 1\", this part is \"%s\""),
				*Table.Where(Row, *ColumnName(Table, Column)), *Part));
			bOk = false;
			continue;
		}
		Out.Values[Found] += FCString::Atof(*Number);
	}
	return bOk;
}

FString FormatNumber(double Value)
{
	// 取能精确还原成同一个 float 的最短小数写法 —— 表里的数都是 float，写短了读回来要一模一样
	const float Target = static_cast<float>(Value);
	for (int32 Digits = 0; Digits <= 9; ++Digits)
	{
		FString Text = FString::Printf(TEXT("%.*f"), Digits, Value);
		if (static_cast<float>(FCString::Atod(*Text)) == Target)
		{
			if (Text.Contains(TEXT(".")))
			{
				while (Text.EndsWith(TEXT("0"))) { Text.LeftChopInline(1); }
				if (Text.EndsWith(TEXT("."))) { Text.LeftChopInline(1); }
			}
			return Text;
		}
	}
	return FString::Printf(TEXT("%.9g"), Value);
}

FString FormatYields(const FYields& Yields)
{
	TArray<FString> Parts;
	for (int32 Index = 0; Index < static_cast<int32>(EYieldType::Num); ++Index)
	{
		if (Yields.Values[Index] != 0.0f)
		{
			Parts.Add(FString::Printf(TEXT("%s %s"), GetYieldName(static_cast<EYieldType>(Index)), *FormatNumber(Yields.Values[Index])));
		}
	}
	return FString::Join(Parts, TEXT(" · "));
}

void RegisterTable(const TCHAR* Name, TFunction<void(TArray<FString>& OutErrors)> Reload)
{
	GetRegistry().Add({ FString(Name), MoveTemp(Reload) });
}

int32 ReloadAll(TArray<FString>& OutErrors)
{
	TArray<FRegisteredTable*> Sorted;
	for (FRegisteredTable& Table : GetRegistry()) { Sorted.Add(&Table); }
	Sorted.Sort([](const FRegisteredTable& A, const FRegisteredTable& B) { return A.Name < B.Name; });

	const int32 Before = OutErrors.Num();
	for (FRegisteredTable* Table : Sorted)
	{
		TArray<FString> Errors;
		Table->Reload(Errors);
		LogErrors(*Table->Name, Errors);
		OutErrors.Append(Errors);
	}
	return OutErrors.Num() - Before;
}

void RegisterCheck(const TCHAR* Name, TFunction<void(TArray<FString>& OutErrors)> Check)
{
	GetChecks().Add({ FString(Name), MoveTemp(Check) });
}

int32 CheckAll(TArray<FString>& OutErrors)
{
	const int32 Before = OutErrors.Num();
	ReloadAll(OutErrors);

	TArray<FRegisteredTable*> Sorted;
	for (FRegisteredTable& Check : GetChecks()) { Sorted.Add(&Check); }
	Sorted.Sort([](const FRegisteredTable& A, const FRegisteredTable& B) { return A.Name < B.Name; });
	for (FRegisteredTable* Check : Sorted)
	{
		TArray<FString> Errors;
		Check->Reload(Errors);
		LogErrors(*Check->Name, Errors);
		OutErrors.Append(Errors);
	}
	return OutErrors.Num() - Before;
}

void GetTableNames(TArray<FString>& Out)
{
	Out.Reset();
	for (const FRegisteredTable& Table : GetRegistry()) { Out.Add(Table.Name); }
	Out.Sort();
}

namespace
{
	FTextLookup& DataTextLookup() { static FTextLookup Lookup = nullptr; return Lookup; }
}

void SetTextLookup(FTextLookup Lookup)
{
	DataTextLookup() = Lookup;
}

FString Text(const FString& Table, const FString& Id, const TCHAR* Field, TArray<FString>* OutErrors)
{
	const FString Key = Table + TEXT(".") + Id + TEXT(".") + Field;
	FString Found;
	if (DataTextLookup() && DataTextLookup()(Key, Found)) { return Found; }   // 文字表的查法由文本登记
	if (OutErrors) { OutErrors->Add(FString::Printf(TEXT("text table has no %s"), *Key)); }
	return FString();
}

namespace
{
	TArray<TFunction<void()>>& TextRefreshers() { static TArray<TFunction<void()>> R; return R; }
}

void RegisterTextRefresh(TFunction<void()> Refresh)
{
	TextRefreshers().Add(MoveTemp(Refresh));
}

void RefreshTexts()
{
	for (const TFunction<void()>& Refresh : TextRefreshers()) { Refresh(); }
}

void LogErrors(const TCHAR* TableName, const TArray<FString>& Errors)
{
	for (const FString& Error : Errors)
	{
		UE_LOG(LogXWCore, Error, TEXT("[XW.Data] %s: %s"), TableName, *Error);
	}
}

} // namespace XWData
