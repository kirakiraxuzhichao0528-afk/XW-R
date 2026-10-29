// Copyright Epic Games, Inc. All Rights Reserved.

// 谈判桌的话题 `deal`（第一版落地 L9a-9 补），说明见头文件

#include "UI/XWWebTopicsDeal.h"

#include "UI/SXWDealTable.h"

namespace XWWebDealTopicImpl
{
	TArray<TSharedPtr<FJsonValue>> Rows(const TArray<FXWDealRow>& In)
	{
		TArray<TSharedPtr<FJsonValue>> Out;
		for (const FXWDealRow& R : In)
		{
			const TSharedRef<FJsonObject> E = MakeShared<FJsonObject>();
			E->SetStringField(TEXT("label"), R.Label);
			E->SetStringField(TEXT("step"), R.Step);
			Out.Add(MakeShared<FJsonValueObject>(E));
		}
		return Out;
	}
}

TSharedPtr<FJsonObject> XWWebDealTopic::Build(const FXWDealTableData& Data, bool bOpen)
{
	using namespace XWWebDealTopicImpl;
	const TSharedRef<FJsonObject> O = MakeShared<FJsonObject>();
	O->SetBoolField(TEXT("valid"), bOpen && Data.bValid);
	if (!bOpen || !Data.bValid) { return O; }
	O->SetBoolField(TEXT("demand"), Data.bDemand);
	O->SetBoolField(TEXT("incoming"), Data.bIncoming);
	O->SetStringField(TEXT("title"), Data.Title);
	O->SetStringField(TEXT("myName"), Data.MyName);
	O->SetStringField(TEXT("theirName"), Data.TheirName);
	O->SetStringField(TEXT("myInitial"), Data.MyInitial);
	O->SetStringField(TEXT("theirInitial"), Data.TheirInitial);
	O->SetStringField(TEXT("leaderLine"), Data.LeaderLine);
	O->SetStringField(TEXT("note"), Data.Note);
	O->SetStringField(TEXT("attitude"), Data.Attitude);
	O->SetArrayField(TEXT("give"), Rows(Data.GiveRows));
	O->SetArrayField(TEXT("want"), Rows(Data.WantRows));
	O->SetArrayField(TEXT("givePool"), Rows(Data.GivePool));
	O->SetArrayField(TEXT("wantPool"), Rows(Data.WantPool));
	O->SetBoolField(TEXT("canSubmit"), Data.bCanSubmit);
	O->SetStringField(TEXT("submitWhy"), Data.SubmitWhy);
	return O;
}
