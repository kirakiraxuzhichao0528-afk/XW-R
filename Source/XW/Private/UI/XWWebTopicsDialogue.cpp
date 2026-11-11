// Copyright Epic Games, Inc. All Rights Reserved.

/**
 * 召见对话的话题 `dialogue`（第一版落地 L9a-11；界面卡 UI.SummonDialog，数据桥见 `UI/XWWebUI.h`）。
 * 主角开着的那一场（`XWDialogue::FindOpenOf`）：在场的人、一句一行（说出口的话；心声开着时加他心里的那一半）、在等谁回话、还能说几句、意图表。
 * 玩家说走指令 Speak（Slot = 对话 Id、Target = 对谁、Id = 意图、Reason = 补的一句；开没开大模型由游戏补 bFlag）。
 * 每句的档与改动（需求总表 G3）规则侧还没有：只给整场的规则那一档。
 */

#include "UI/XWWebUI.h"

#include "Misc/FileHelper.h"
#include "Misc/Paths.h"

#include "Core/XWText.h"
#include "Entity/EntityRegistry.h"
#include "World/Dialogue.h"
#include "World/Documents.h"
#include "World/Family.h"
#include "World/Network.h"
#include "World/XWWorld.h"
#include "World/YogAbilities.h"

namespace XWWebDialogueTopic
{
	FString WebHandle(int32 Index, int32 Generation) { return FString::Printf(TEXT("%d.%d"), Index, Generation); }

	/** 一场主角最多说几句（`Params.csv` Dialogue.Rounds）：规则层没公开参数结构，界面读一次表 */
	int32 Rounds()
	{
		static int32 N = -1;
		if (N < 0)
		{
			N = 6;
			TArray<FString> Lines;
			FFileHelper::LoadFileToStringArray(Lines, *(FPaths::ProjectContentDir() / TEXT("XW/Data/Params.csv")));
			for (const FString& L : Lines) { if (L.StartsWith(TEXT("Dialogue,Rounds,"))) { TArray<FString> C; L.ParseIntoArray(C, TEXT(","), false); if (C.Num() >= 3) { N = FCString::Atoi(*C[2]); } } }
		}
		return N;
	}

	TSharedPtr<FJsonObject> BuildWebDialogue(const FXWWorld& World, FCivilizationHandle Civ)
	{
		const TSharedRef<FJsonObject> O = MakeShared<FJsonObject>();
		const FPersonHandle Hero = World.GetProtagonist();
		const FDialogue* D = Hero.IsSet() ? XWDialogue::FindOpenOf(World, Hero) : nullptr;
		O->SetBoolField(TEXT("open"), D != nullptr);
		if (!D) { return O; }
		const bool bVoice = XWYogAbilities::IsInnerVoiceOn(World);
		O->SetNumberField(TEXT("id"), D->Id);
		O->SetStringField(TEXT("host"), WebHandle(D->Host.Index, D->Host.Generation));
		TArray<TSharedPtr<FJsonValue>> Guests;
		for (const FTalkSeat& Seat : D->Seats)
		{
			const FPersonHandle G = Seat.Person;
			const TSharedRef<FJsonObject> E = MakeShared<FJsonObject>();
			E->SetStringField(TEXT("h"), WebHandle(G.Index, G.Generation));
			E->SetStringField(TEXT("name"), XWFamily::GetDisplayName(World, G));
			E->SetNumberField(TEXT("respect"), XWNetwork::Get(World, FNetNode::Of(G), TEXT("Respect"), FNetNode::Of(Hero)));
			E->SetNumberField(TEXT("resentment"), XWNetwork::Get(World, FNetNode::Of(G), TEXT("Hatred"), FNetNode::Of(Hero)));   // 怨恨并进恨（2.0 落地 B4-4）；键名照旧，界面 C3 再改
			Guests.Add(MakeShared<FJsonValueObject>(E));
		}
		O->SetArrayField(TEXT("guests"), Guests);
		TArray<TSharedPtr<FJsonValue>> Lines;
		for (const FDialogueLine& L : D->Lines)
		{
			const FDocument* Doc = XWDocs::Find(World, L.Document);
			const TSharedRef<FJsonObject> E = MakeShared<FJsonObject>();
			E->SetBoolField(TEXT("me"), L.Speaker == D->Host);
			E->SetStringField(TEXT("name"), XWFamily::GetDisplayName(World, L.Speaker));
			E->SetStringField(TEXT("said"), Doc ? XWDocs::RenderSaid(World, *Doc) : FString());
			E->SetStringField(TEXT("inner"), Doc && bVoice && L.Speaker != D->Host ? XWDocs::RenderInner(World, *Doc) : FString());
			Lines.Add(MakeShared<FJsonValueObject>(E));
		}
		O->SetArrayField(TEXT("lines"), Lines);
		O->SetStringField(TEXT("waiting"), D->Waiting.IsSet() ? XWFamily::GetDisplayName(World, D->Waiting) : FString());
		O->SetNumberField(TEXT("spoken"), D->Spoken);
		O->SetNumberField(TEXT("rounds"), Rounds());
		O->SetNumberField(TEXT("ruleTier"), D->RuleTier);
		O->SetBoolField(TEXT("voice"), bVoice);
		static const TCHAR* Intents[] = { TEXT("Persuade"), TEXT("Promise"), TEXT("Threaten"), TEXT("Probe"), TEXT("Soothe") };
		TArray<TSharedPtr<FJsonValue>> IntentList;
		for (const TCHAR* I : Intents)
		{
			if (!XWDialogue::IsIntent(I)) { continue; }
			const TSharedRef<FJsonObject> E = MakeShared<FJsonObject>();
			E->SetStringField(TEXT("id"), I);
			E->SetStringField(TEXT("name"), XWText::Str(*(FString(TEXT("Prompt.Intent.")) + I)));
			IntentList.Add(MakeShared<FJsonValueObject>(E));
		}
		O->SetArrayField(TEXT("intents"), IntentList);
		return O;
	}

	FXWWebTopicRegistrar GDialogueTopic(TEXT("dialogue"), &BuildWebDialogue);
}
