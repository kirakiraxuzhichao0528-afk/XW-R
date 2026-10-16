// Copyright Epic Games, Inc. All Rights Reserved.

#include "Misc/AutomationTest.h"

#include "Dom/JsonObject.h"
#include "Serialization/JsonReader.h"
#include "Serialization/JsonSerializer.h"
#include "Serialization/JsonWriter.h"

#include "Game/XWNoticeLog.h"

#if WITH_DEV_AUTOMATION_TESTS

/**
 * ============================================================================
 * 布告日志的存档往返（NB.2，2026-09-21 用户批准自动化）
 * ============================================================================
 *
 * 【⚠️ 为什么这条值得写】
 *
 *   ⭐ NB.2 的整个价值就压在一句话上：「**读档之后日志还在、屏障不重弹**」。
 *   ⚠️⚠️ 而**世界存档往返本来就一条测试都没有**（挂起表 旧 H-21）——
 *      ⭐ 那条覆盖不到的路，正好就是这条要走的路。
 *
 * 【⭐ 测得了什么】
 *
 *   日志写进摘要 JSON 再读回来，条数、顺序、Id、回合、参数**逐字段相同**；
 *   ⭐⭐ 旧存档（根本没有 `NoticeLog` 字段）读出来是**空日志而不是错误**；
 *   ⭐ 空日志**不往 JSON 里写字段** —— 与旧存档表现一致。
 *
 * 【⚠️ 测不了什么】
 *
 *   ⚠️ 面板长什么样、L 键好不好使、`Once` 在真实一局里到底拦没拦住 ——
 *   ⭐⭐ 那要 `-game` 跑起来看（游戏本体开发线的第三条硬约束）。
 *   ⚠️ 这里测的是**数据层**：日志能不能原样活过一次存读。
 * ============================================================================
 */

namespace
{

FString ToJsonText(const TArray<FXWNoticeRecord>& Log)
{
	const TSharedRef<FJsonObject> Root = MakeShared<FJsonObject>();
	// ⭐ 混进别的字段，确认布告日志不会把摘要里其它东西挤掉
	Root->SetNumberField(TEXT("Turn"), 42);
	XWNoticeLog::ToJson(Log, Root.Get());

	FString Text;
	const TSharedRef<TJsonWriter<>> Writer = TJsonWriterFactory<>::Create(&Text);
	FJsonSerializer::Serialize(Root, Writer);
	return Text;
}

bool FromJsonText(const FString& Text, TArray<FXWNoticeRecord>& OutLog)
{
	TSharedPtr<FJsonObject> Root;
	const TSharedRef<TJsonReader<>> Reader = TJsonReaderFactory<>::Create(Text);
	if (!FJsonSerializer::Deserialize(Reader, Root) || !Root.IsValid())
	{
		return false;
	}
	XWNoticeLog::FromJson(*Root, OutLog);
	return true;
}

} // namespace


IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FXWNoticeLogRoundTripTest,
	"XW.Shell.NoticeLog",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FXWNoticeLogRoundTripTest::RunTest(const FString& Parameters)
{
	// --- ⭐ 一份有内容的日志：带参数的、不带参数的、数值为 0 的都有 ---
	TArray<FXWNoticeRecord> Written;
	{
		FXWNoticeRecord Opening;
		Opening.Turn = 0;
		Opening.NoticeId = TEXT("Notice.Opening.Barrier");
		Written.Add(Opening);

		FXWNoticeRecord Founded;
		Founded.Turn = 17;
		Founded.NoticeId = TEXT("Chronicle.CityFounded");
		Founded.Subject = TEXT("YellowCiv");
		Founded.Other = TEXT("Carcosa");
		Founded.Count = 4;
		Written.Add(Founded);

		FXWNoticeRecord Fell;
		Fell.Turn = 312;
		Fell.NoticeId = TEXT("Chronicle.GodFell");
		Fell.Subject = TEXT("Cthugha");
		Fell.Amount = 120.0f;
		Written.Add(Fell);
	}

	TArray<FXWNoticeRecord> ReadBack;
	TestTrue(TEXT("summary JSON parses"), FromJsonText(ToJsonText(Written), ReadBack));

	// --- ⭐⭐ 逐字段比 —— ⚠️ 顺序也要一样（日志是按时间读的） ---
	if (!TestEqual(TEXT("entry count unchanged"), ReadBack.Num(), Written.Num()))
	{
		return false;
	}

	for (int32 Index = 0; Index < Written.Num(); ++Index)
	{
		const FXWNoticeRecord& A = Written[Index];
		const FXWNoticeRecord& B = ReadBack[Index];
		const FString Where = FString::Printf(TEXT("entry %d"), Index);

		TestEqual(*(Where + TEXT(" Id")), B.NoticeId, A.NoticeId);
		TestEqual(*(Where + TEXT(" turn")), B.Turn, A.Turn);
		TestEqual(*(Where + TEXT(" Subject")), B.Subject, A.Subject);
		TestEqual(*(Where + TEXT(" Other")), B.Other, A.Other);
		TestEqual(*(Where + TEXT(" Count")), B.Count, A.Count);
		TestEqual(*(Where + TEXT(" Amount")), B.Amount, A.Amount);
	}

	// --- ⭐⭐ 旧存档：没有 NoticeLog 字段 —— ⚠️ 要读成空日志，不是错误 ---
	{
		TArray<FXWNoticeRecord> Old;
		TestTrue(TEXT("old save summary still parses"),
			FromJsonText(TEXT("{\"Turn\":42,\"Name\":\"OldSave\"}"), Old));
		TestEqual(TEXT("old save reads an empty log"), Old.Num(), 0);
	}

	// --- ⭐ 空日志不写字段 —— ⚠️ 与旧存档表现一致 ---
	{
		const FString Text = ToJsonText(TArray<FXWNoticeRecord>());
		TestFalse(TEXT("an empty log writes no NoticeLog field"), Text.Contains(TEXT("NoticeLog")));
	}

	// --- ⚠️ 没有 Id 的条目拼不出句子 —— ⭐ 读的时候丢掉，不留半条 ---
	{
		TArray<FXWNoticeRecord> Broken;
		TestTrue(TEXT("summary with a bad entry still parses"),
			FromJsonText(TEXT("{\"NoticeLog\":[{\"Turn\":3},{\"Id\":\"A\",\"Turn\":4}]}"), Broken));
		TestEqual(TEXT("the entry without Id is dropped"), Broken.Num(), 1);
		if (Broken.Num() == 1)
		{
			TestEqual(TEXT("the entry with an Id is kept"), Broken[0].NoticeId, FString(TEXT("A")));
		}
	}

	return true;
}

#endif // WITH_DEV_AUTOMATION_TESTS
