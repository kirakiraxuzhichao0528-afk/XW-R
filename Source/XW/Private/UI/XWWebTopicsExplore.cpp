// Copyright Epic Games, Inc. All Rights Reserved.

/**
 * 探索页的话题 `explore`（第一版落地 L9a-11；界面卡 UI.TrialPanel，数据桥见 `UI/XWWebUI.h`）。
 * 本国正在探的、等玩家选的探索点一列；看哪一处由网页报参数 `exploreSite`（没报就第一处）。
 * 那一处：第几章、线索、这一章的文字与可怕程度、选择（打的、特殊的分开标；不打的写考哪几项四维与期望）、队伍四维、这一章拿到线索的几率。
 * 等玩家选时（主角在队里、关键处请示）能直接选：指令 ExploreChoose（Amount = 探索点、Id = 选择，Withdraw = 撤回）。
 */

#include "UI/XWWebUI.h"

#include "Core/XWText.h"
#include "Entity/AttributeTypes.h"
#include "Entity/EntityRegistry.h"
#include "Entity/PersonTypes.h"
#include "World/Errands.h"
#include "World/Exploration.h"
#include "World/ExplorationContent.h"
#include "World/Family.h"
#include "World/XWWorld.h"

namespace XWWebExploreTopic
{
	FString WebHandle(int32 Index, int32 Generation) { return FString::Printf(TEXT("%d.%d"), Index, Generation); }

	/** 本国在这一处有动静：派了队在探、等我们选 */
	bool IsOurs(const FXWWorld& World, const FExploreSite& S, FCivilizationHandle Civ)
	{
		if (S.bDone || !XWExploration::IsKnownBy(S, Civ)) { return false; }
		const FErrand* E = S.Errand != INDEX_NONE ? XWErrands::Find(World, S.Errand) : nullptr;
		return E && E->Issuer == FNetNode::Of(Civ);
	}

	TSharedPtr<FJsonObject> BuildWebExplore(const FXWWorld& World, FCivilizationHandle Civ)
	{
		const TSharedRef<FJsonObject> O = MakeShared<FJsonObject>();
		const int32 Want = FCString::Atoi(*FXWWebUI::GetParam(TEXT("exploreSite")));
		TArray<TSharedPtr<FJsonValue>> List;
		const FExploreSite* Sel = nullptr;
		for (const FExploreSite& S : World.Exploration.Sites)
		{
			if (!IsOurs(World, S, Civ)) { continue; }
			const FExploreProgress P = XWExploration::GetProgress(S, Civ);
			const TSharedRef<FJsonObject> E = MakeShared<FJsonObject>();
			E->SetNumberField(TEXT("id"), S.Id);
			E->SetStringField(TEXT("name"), XWExploration::Describe(World, S));
			E->SetStringField(TEXT("kind"), GetExploreSiteKindName(S.Kind));
			E->SetNumberField(TEXT("chapter"), P.Chapter);
			E->SetNumberField(TEXT("chapters"), XWExploration::GetChapterCount(S));
			E->SetBoolField(TEXT("await"), S.bAwaitPlayer || S.Memorial != INDEX_NONE);
			List.Add(MakeShared<FJsonValueObject>(E));
			if (!Sel || S.Id == Want) { Sel = &S; }
		}
		O->SetArrayField(TEXT("sites"), List);
		if (!Sel) { return O; }

		const FExploreSite& S = *Sel;
		const FExploreProgress P = XWExploration::GetProgress(S, Civ);
		const int32 Chapters = XWExploration::GetChapterCount(S);
		const TSharedRef<FJsonObject> D = MakeShared<FJsonObject>();
		D->SetNumberField(TEXT("id"), S.Id);
		D->SetStringField(TEXT("name"), XWExploration::Describe(World, S));
		D->SetStringField(TEXT("kind"), GetExploreSiteKindName(S.Kind));
		D->SetStringField(TEXT("kindId"), GetExploreSiteKindId(S.Kind));
		D->SetNumberField(TEXT("difficulty"), S.Difficulty);
		D->SetNumberField(TEXT("chapter"), P.Chapter);
		D->SetNumberField(TEXT("chapters"), Chapters);
		D->SetNumberField(TEXT("clues"), P.Clues);
		D->SetNumberField(TEXT("chapterTurns"), S.ChapterTurns);
		D->SetNumberField(TEXT("turnsPerChapter"), XWExploration::GetParams().ChapterTurns);
		D->SetBoolField(TEXT("await"), S.bAwaitPlayer);
		D->SetBoolField(TEXT("memorial"), S.Memorial != INDEX_NONE);
		D->SetBoolField(TEXT("fighting"), S.FightSince != INDEX_NONE);
		D->SetStringField(TEXT("suggested"), S.Suggested.ToString());
		if (const FExploreChapterDef* Ch = XWExploreContent::FindChapter(S.Template, FMath::Min(P.Chapter + 1, Chapters)))
		{
			D->SetStringField(TEXT("text"), Ch->Text);
			D->SetNumberField(TEXT("dread"), Ch->Dread);
			D->SetBoolField(TEXT("key"), Ch->bKey);
		}
		// 选择
		TArray<FExploreChoiceView> Views;
		XWExploration::GetChoices(World, S, Views);
		TArray<TSharedPtr<FJsonValue>> Choices;
		for (const FExploreChoiceView& V : Views)
		{
			const TSharedRef<FJsonObject> E = MakeShared<FJsonObject>();
			E->SetStringField(TEXT("id"), V.Id.ToString());
			E->SetStringField(TEXT("text"), V.Text);
			E->SetBoolField(TEXT("combat"), V.bCombat);
			E->SetBoolField(TEXT("special"), V.bSpecial);
			E->SetNumberField(TEXT("expected"), V.Expected);
			TArray<TSharedPtr<FJsonValue>> Attrs;
			if (const FExploreChoiceDef* Def = XWExploreContent::FindChoice(V.Id))
			{
				for (EAttribute A : Def->Attributes) { Attrs.Add(MakeShared<FJsonValueString>(GetAttributeName(A))); }
				E->SetNumberField(TEXT("modifier"), Def->Modifier);
			}
			E->SetArrayField(TEXT("attrs"), Attrs);
			Choices.Add(MakeShared<FJsonValueObject>(E));
		}
		D->SetArrayField(TEXT("choices"), Choices);
		// 队伍与四维
		TArray<FPersonHandle> Team;
		if (const FErrand* Er = S.Errand != INDEX_NONE ? XWErrands::Find(World, S.Errand) : nullptr)
		{
			if (Er->Leader.IsSet()) { Team.Add(Er->Leader); }
			for (FPersonHandle M : Er->Members) { Team.AddUnique(M); }
		}
		TArray<TSharedPtr<FJsonValue>> Members;
		for (int32 I = 0; I < Team.Num(); ++I)
		{
			const FPerson* Pn = World.GetEntities().FindPerson(Team[I]);
			if (!Pn) { continue; }
			const TSharedRef<FJsonObject> E = MakeShared<FJsonObject>();
			E->SetStringField(TEXT("h"), WebHandle(Team[I].Index, Team[I].Generation));
			E->SetStringField(TEXT("name"), XWFamily::GetDisplayName(World, Team[I]));
			E->SetBoolField(TEXT("leader"), I == 0);
			TArray<TSharedPtr<FJsonValue>> At;
			for (int32 A = 0; A < (int32)EAttribute::Num; ++A)
			{
				const TSharedRef<FJsonObject> X = MakeShared<FJsonObject>();
				X->SetStringField(TEXT("name"), GetAttributeName((EAttribute)A));
				X->SetNumberField(TEXT("value"), Pn->GetEffectiveAttribute((EAttribute)A));
				At.Add(MakeShared<FJsonValueObject>(X));
			}
			E->SetArrayField(TEXT("attrs"), At);
			Members.Add(MakeShared<FJsonValueObject>(E));
		}
		D->SetArrayField(TEXT("team"), Members);
		D->SetNumberField(TEXT("chance"), Team.Num() > 0 ? XWExploration::EstimateChance(World, S.Id, Team) : 0.0f);
		O->SetObjectField(TEXT("site"), D);
		return O;
	}

	FXWWebTopicRegistrar GExploreTopic(TEXT("explore"), &BuildWebExplore);
}
