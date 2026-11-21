// Copyright Epic Games, Inc. All Rights Reserved.

#include "Misc/AutomationTest.h"

#include "Dom/JsonObject.h"
#include "Serialization/JsonReader.h"
#include "Serialization/JsonSerializer.h"
#include "Serialization/JsonWriter.h"

#include "Game/XWNoticeLog.h"

#if WITH_DEV_AUTOMATION_TESTS

/**
 * 弹过的布告的存档往返（NB.2，2026-09-21 用户批准自动化；冗余审计第 152 问 S5-87 改成 Id 集合，用户同意改这条测试）
 *
 * 测：Id 集合写进摘要 JSON 再读回来，条数、顺序、Id 相同；旧存档（没有字段）读成空、不是错误；空集合不写字段；
 * 更早的存档只有整条记的 `NoticeLog`，读出各条的 Id（去重、没有 Id 的丢掉）。
 * 测不了：`Once` 在真实一局里拦没拦住（要 -game 跑起来看）。
 */

namespace
{

FString ToJsonText(const TArray<FString>& Shown)
{
	const TSharedRef<FJsonObject> Root = MakeShared<FJsonObject>();
	Root->SetNumberField(TEXT("Turn"), 42);   // 混进别的字段，确认不会把摘要里其它东西挤掉
	XWNoticeLog::ToJson(Shown, Root.Get());

	FString Text;
	const TSharedRef<TJsonWriter<>> Writer = TJsonWriterFactory<>::Create(&Text);
	FJsonSerializer::Serialize(Root, Writer);
	return Text;
}

bool FromJsonText(const FString& Text, TArray<FString>& OutShown)
{
	TSharedPtr<FJsonObject> Root;
	const TSharedRef<TJsonReader<>> Reader = TJsonReaderFactory<>::Create(Text);
	if (!FJsonSerializer::Deserialize(Reader, Root) || !Root.IsValid())
	{
		return false;
	}
	XWNoticeLog::FromJson(*Root, OutShown);
	return true;
}

} // namespace


IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FXWNoticeLogRoundTripTest,
	"XW.Shell.NoticeLog",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FXWNoticeLogRoundTripTest::RunTest(const FString& Parameters)
{
	const TArray<FString> Written = { TEXT("Notice.Opening.Barrier"), TEXT("Chronicle.CityFounded"), TEXT("Chronicle.GodFell") };

	TArray<FString> ReadBack;
	TestTrue(TEXT("summary JSON parses"), FromJsonText(ToJsonText(Written), ReadBack));
	TestEqual(TEXT("shown notices survive a round trip in order"), ReadBack, Written);

	// 旧存档：没有字段 —— 读成空，不是错误
	{
		TArray<FString> Old;
		TestTrue(TEXT("old save summary still parses"), FromJsonText(TEXT("{\"Turn\":42,\"Name\":\"OldSave\"}"), Old));
		TestEqual(TEXT("old save reads nothing shown"), Old.Num(), 0);
	}

	// 空集合不写字段 —— 与旧存档一样
	{
		const FString Text = ToJsonText(TArray<FString>());
		TestFalse(TEXT("an empty set writes no field"), Text.Contains(TEXT("ShownNotices")));
	}

	// 更早的存档：整条记的 NoticeLog —— 取各条的 Id，去重，没有 Id 的丢掉
	{
		TArray<FString> Legacy;
		TestTrue(TEXT("legacy notice log still parses"),
			FromJsonText(TEXT("{\"NoticeLog\":[{\"Turn\":3},{\"Id\":\"A\",\"Turn\":4},{\"Id\":\"B\",\"Turn\":5,\"Count\":2},{\"Id\":\"A\",\"Turn\":9}]}"), Legacy));
		TestEqual(TEXT("legacy log reads its Ids, deduplicated, in order"), Legacy, TArray<FString>({ TEXT("A"), TEXT("B") }));
	}

	return true;
}

#endif // WITH_DEV_AUTOMATION_TESTS
