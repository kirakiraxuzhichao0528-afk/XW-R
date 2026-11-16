// Copyright Epic Games, Inc. All Rights Reserved.

// 日志页与结局的话题 `log` / `ending`（第一版落地 L9a-13），说明见头文件

#include "UI/XWWebTopicsLog.h"

#include "Core/XWText.h"
#include "Game/XWNoticeLog.h"
#include "Story/StoryEngine.h"
#include "Story/StoryTable.h"
#include "Story/StoryTypes.h"
#include "UI/SXWGameOverPanel.h"
#include "UI/XWNoticeText.h"
#include "World/Chronicle.h"
#include "World/XWWorld.h"

namespace XWWebLogTopicImpl
{
	constexpr int32 MaxRows = 300;

	TSharedRef<FJsonObject> Row(int32 Turn, const FString& Text)
	{
		const TSharedRef<FJsonObject> E = MakeShared<FJsonObject>();
		E->SetNumberField(TEXT("turn"), Turn);
		E->SetStringField(TEXT("text"), Text);
		return E;
	}

	/** 战报页收的种类（L9b 定：编年史里战斗类的条目单独一页） */
	bool IsBattle(EChronicleKind Kind)
	{
		return Kind == EChronicleKind::WarDeclared || Kind == EChronicleKind::PeaceMade || Kind == EChronicleKind::CityCaptured
			|| Kind == EChronicleKind::CityRazed || Kind == EChronicleKind::CityHeld || Kind == EChronicleKind::CivilizationFell
			|| Kind == EChronicleKind::GoalYielded;   // 被迫让步（第 86 问）
	}
}

TSharedPtr<FJsonObject> XWWebLogTopic::Build(const FXWWorld& World, const TArray<FXWNoticeRecord>& Notices)
{
	using namespace XWWebLogTopicImpl;
	const TSharedRef<FJsonObject> O = MakeShared<FJsonObject>();
	O->SetBoolField(TEXT("valid"), true);

	// 布告：文本表现拼（改了文案旧存档跟着变），被删的文案不留空白
	TArray<TSharedPtr<FJsonValue>> NoticeRows;
	for (int32 I = Notices.Num() - 1; I >= 0 && NoticeRows.Num() < MaxRows; --I)
	{
		const FXWNoticeRecord& R = Notices[I];
		const FXWNoticeDef* Def = FXWNoticeText::Get().Find(R.NoticeId);
		const FXWNoticeArgs Args = XWNoticeLog::ToArgs(R);
		const TSharedRef<FJsonObject> E = Row(R.Turn, Def ? FXWNoticeText::Format(Def->Body, Args).ToString()
			: XWText::Fmt(TEXT("NoticeLog.MissingText"), TEXT("Id"), FText::FromString(R.NoticeId)));
		E->SetStringField(TEXT("title"), Def ? FXWNoticeText::Format(Def->Title, Args).ToString() : FString());
		NoticeRows.Add(MakeShared<FJsonValueObject>(E));
	}
	O->SetArrayField(TEXT("notices"), NoticeRows);

	// 编年史与战报：玩家（犹格文明）的视角
	const FCivilizationHandle Viewer = XWChronicle::FindPlayerCiv(World);
	TArray<TSharedPtr<FJsonValue>> ChronicleRows, BattleRows;
	const TArray<FChronicleEntry>& Entries = World.GetChronicle().GetEntries();
	for (int32 I = Entries.Num() - 1; I >= 0; --I)
	{
		const FChronicleEntry& C = Entries[I];
		if (!XWChronicle::IsVisibleTo(C, Viewer)) { continue; }
		const bool bBattle = IsBattle(C.Kind);
		if (ChronicleRows.Num() >= MaxRows && (!bBattle || BattleRows.Num() >= MaxRows)) { continue; }
		const TSharedRef<FJsonObject> E = Row(C.Turn, XWChronicle::Describe(C));
		const FString& Group = XWChronicle::GetKindInfo(C.Kind).Group;
		E->SetStringField(TEXT("group"), Group);
		E->SetStringField(TEXT("groupName"), XWText::Str(*(FString(TEXT("Chronicle.Group.")) + Group)));
		E->SetStringField(TEXT("kind"), GetChronicleKindId(C.Kind));
		E->SetBoolField(TEXT("major"), XWChronicle::GetImportance(C) >= 3);
		E->SetBoolField(TEXT("mine"), Viewer.IsSet() && C.Civ == Viewer);
		if (ChronicleRows.Num() < MaxRows) { ChronicleRows.Add(MakeShared<FJsonValueObject>(E)); }
		if (bBattle && BattleRows.Num() < MaxRows) { BattleRows.Add(MakeShared<FJsonValueObject>(E)); }
	}
	O->SetArrayField(TEXT("chronicle"), ChronicleRows);
	O->SetArrayField(TEXT("battles"), BattleRows);

	// 剧情：全部文明的（用户定：别国的剧情玩家也看得到），标主线与犹格文明的
	TArray<TSharedPtr<FJsonValue>> StoryRows;
	const TArray<FStoryRecord>& Records = World.StoryState.Records;
	for (int32 I = Records.Num() - 1; I >= 0 && StoryRows.Num() < MaxRows; --I)
	{
		const FStoryRecord& R = Records[I];
		const FStoryDef* Def = XWStory::FindStory(R.Id);
		const FString Choices = XWStoryEngine::DescribeChoices(World, R);
		FString Body;
		if (R.bAwaitingPlayer) { Body = XWText::Str(TEXT("NoticeLog.StoryAwaiting")); }
		else if (R.bAwaitingModel) { Body = XWText::Str(TEXT("NoticeLog.StoryAwaitingModel")); }
		else if (R.bByModel && !Choices.IsEmpty())
		{
			Body = R.ModelReason.IsEmpty() ? XWText::Fmt(TEXT("NoticeLog.StoryChoseModel"), TEXT("Choices"), FText::FromString(Choices))
				: XWText::Fmt(TEXT("NoticeLog.StoryChoseModelWhy"), TEXT("Choices"), FText::FromString(Choices), TEXT("Reason"), FText::FromString(R.ModelReason));
		}
		else if (!Choices.IsEmpty()) { Body = XWText::Fmt(R.bByPlayer ? TEXT("NoticeLog.StoryChoseYou") : TEXT("NoticeLog.StoryChose"), TEXT("Choices"), FText::FromString(Choices)); }
		const TSharedRef<FJsonObject> E = Row(R.Turn, R.Summary);
		E->SetStringField(TEXT("civ"), R.CivName);
		E->SetBoolField(TEXT("yog"), R.Civ.IsSet() && World.IsPlayerControlled(R.Civ));
		E->SetBoolField(TEXT("main"), Def && Def->Layer == EStoryLayer::Main);
		E->SetBoolField(TEXT("ending"), Def && Def->Layer == EStoryLayer::Ending);
		E->SetBoolField(TEXT("awaiting"), R.bAwaitingPlayer);
		E->SetStringField(TEXT("body"), Body);
		StoryRows.Add(MakeShared<FJsonValueObject>(E));
	}
	O->SetArrayField(TEXT("stories"), StoryRows);
	return O;
}

TSharedPtr<FJsonObject> XWWebEndingTopic::Build(const FXWWorld& World, const FXWGameOverData& Data, bool bOpen, bool bStoryOpen, int32 Serial)
{
	const TSharedRef<FJsonObject> O = MakeShared<FJsonObject>();
	O->SetBoolField(TEXT("valid"), bOpen && Data.bValid);
	if (!bOpen || !Data.bValid) { return O; }
	O->SetNumberField(TEXT("serial"), Serial);
	O->SetBoolField(TEXT("storyOpen"), bStoryOpen);
	O->SetNumberField(TEXT("turn"), World.GetCurrentTurn());
	O->SetStringField(TEXT("title"), Data.Title);
	O->SetStringField(TEXT("message"), Data.Message);
	O->SetStringField(TEXT("turnLine"), Data.TurnLine);
	O->SetStringField(TEXT("counts"), Data.Counts);
	O->SetStringField(TEXT("who"), World.EndingWho);
	// 细分死因（L8a）；没有（覆灭以外的结束）用粗分
	const FName Cause = !World.StoryState.EndingCause.IsNone() ? World.StoryState.EndingCause : World.EndingCause;
	O->SetStringField(TEXT("cause"), Cause.IsNone() ? FString() : Cause.ToString());
	O->SetStringField(TEXT("causeText"), Cause.IsNone() ? Data.Title : XWText::Str(*(FString(TEXT("Web.Ending.Cause.")) + Cause.ToString())));
	TArray<TSharedPtr<FJsonValue>> Events, History;
	for (const FString& E : Data.Events) { Events.Add(MakeShared<FJsonValueString>(E)); }
	for (const FString& P : World.StoryState.ReignHistory) { History.Add(MakeShared<FJsonValueString>(P)); }
	O->SetArrayField(TEXT("events"), Events);
	O->SetArrayField(TEXT("history"), History);
	return O;
}
