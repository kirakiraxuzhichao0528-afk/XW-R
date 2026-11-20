// Copyright Epic Games, Inc. All Rights Reserved.

#include "Entity/PersonFactory.h"

#include "Core/XWData.h"
#include "Core/XWText.h"
#include "Entity/Personality.h"

namespace XWPersonFactory
{
namespace
{
	// ⚠️ 全部为占位内容。真实命名风格与世界观强相关，待设计。
	// 表里是文字表的键（Content.csv），取的时候走 XWText；个数在这里定，抽签结果不随语言变。
	const TCHAR* NamePrefixes[] =
	{
		TEXT("Person.NamePrefix01"), TEXT("Person.NamePrefix02"), TEXT("Person.NamePrefix03"), TEXT("Person.NamePrefix04"), TEXT("Person.NamePrefix05"),
		TEXT("Person.NamePrefix06"), TEXT("Person.NamePrefix07"), TEXT("Person.NamePrefix08"), TEXT("Person.NamePrefix09"), TEXT("Person.NamePrefix10"),
		TEXT("Person.NamePrefix11"), TEXT("Person.NamePrefix12"),
	};

	const TCHAR* NameSuffixes[] =
	{
		TEXT("Person.NameSuffix01"), TEXT("Person.NameSuffix02"), TEXT("Person.NameSuffix03"), TEXT("Person.NameSuffix04"), TEXT("Person.NameSuffix05"),
		TEXT("Person.NameSuffix06"), TEXT("Person.NameSuffix07"), TEXT("Person.NameSuffix08"), TEXT("Person.NameSuffix09"), TEXT("Person.NameSuffix10"),
	};

	const TCHAR* Origins[] =
	{
		TEXT("Person.Origin01"), TEXT("Person.Origin02"), TEXT("Person.Origin03"), TEXT("Person.Origin04"), TEXT("Person.Origin05"),
		TEXT("Person.Origin06"), TEXT("Person.Origin07"), TEXT("Person.Origin08"), TEXT("Person.Origin09"), TEXT("Person.Origin10"),
	};
}

FPersonality RollPersonality(FRandomStream& Stream)
{
	// 重做落地 0a（2026-10-17）：按人群比例抽十六型，再按标准分加浮动给八维（`Entity/Personality`）。
	// 原来是随机作答 11 道占位题再套四根轴，那份问卷已删。
	return XWPersonality::Roll(Stream);
}

FString RollName(FRandomStream& Stream)
{
	const FString Prefix = XWText::Str(NamePrefixes[Stream.RandRange(0, UE_ARRAY_COUNT(NamePrefixes) - 1)]);
	const FString Suffix = XWText::Str(NameSuffixes[Stream.RandRange(0, UE_ARRAY_COUNT(NameSuffixes) - 1)]);

	// 三分之一的概率插一个中缀，让长度有变化
	if (Stream.FRand() < 0.34f)
	{
		const FString Middle =
			XWText::Str(NamePrefixes[Stream.RandRange(0, UE_ARRAY_COUNT(NamePrefixes) - 1)]);
		return Prefix + Middle + Suffix;
	}

	return Prefix + Suffix;
}

FString RollOrigin(FRandomStream& Stream)
{
	return XWText::Str(Origins[Stream.RandRange(0, UE_ARRAY_COUNT(Origins) - 1)]);
}

// 🗑️ 待删（2026-09-19 重构）—— 造人已收到
//    `XWPersonTemplates::Roll`（唯一入口）。
//    ⚠️ 它不滓理性容量、不滓四维，谁还调它谁就出一个半成品。
FPerson RollMortal(FRandomStream& Stream)
{
	FPerson Person;
	Person.Name = RollName(Stream);
	Person.Origin = RollOrigin(Stream);
	Person.Personality = RollPersonality(Stream);
	Person.Rank = ESequenceRank::Mortal;
	Person.State = EPersonState::InCity;
	return Person;
}

} // namespace XWPersonFactory
