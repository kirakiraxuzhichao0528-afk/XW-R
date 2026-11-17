// Copyright Epic Games, Inc. All Rights Reserved.

/**
 * 临世的话题 `court`（2.0 落地 C1-11：能走完一次临世的最小页面，好看的留给 C3；数据桥见 `UI/XWWebUI.h`）。
 * 只读世界：第几次临世、在哪一段、这次的敕令与召见用了几次、手上开着的神谕牌与算数的项、案卷册（呈册的次序、建议、宫务大臣那一段）。
 * 网页下令走指令：处理案 HandleCase（Slot 线号、Id 处理方式）、换牌 SwapOracle。
 */

#include "UI/XWWebUI.h"
#include "UI/C3/SXWHud.h"

#include "Core/XWData.h"
#include "Core/XWParams.h"
#include "World/Cases.h"
#include "World/CourtDay.h"
#include "World/Documents.h"
#include "World/Edicts.h"
#include "World/Network.h"
#include "World/Oracles.h"
#include "World/XWWorld.h"

namespace XWWebCourtTopic
{
	TSharedPtr<FJsonObject> BuildWebCourt(const FXWWorld& World, FCivilizationHandle Civ)
	{
		const TSharedRef<FJsonObject> O = MakeShared<FJsonObject>();
		const XWCourtDay::FCalendar Cal = XWCourtDay::GetCalendarOfTurn(World, World.GetCurrentTurn());
		O->SetNumberField(TEXT("turn"), World.GetCurrentTurn());
		O->SetNumberField(TEXT("year"), Cal.Year);
		O->SetNumberField(TEXT("courtNo"), World.Court.CourtNo);
		O->SetBoolField(TEXT("inCourt"), XWCourtDay::IsInCourt(World) && !XWC3Hud::IsOpen());   // C3 10b-10：新临世外壳接替，旧网页临世页不再开
		O->SetBoolField(TEXT("courtYear"), Cal.bCourtBefore);
		O->SetBoolField(TEXT("tutorial"), XWCourtDay::IsTutorial(World));
		const FCourtSegmentDef* Seg = XWCourtDay::GetCurrentSegment(World);
		O->SetStringField(TEXT("segment"), Seg ? Seg->Id.ToString() : FString());
		O->SetStringField(TEXT("segmentName"), Seg ? Seg->DisplayName : FString());
		TArray<TSharedPtr<FJsonValue>> Segs;
		TArray<const FCourtSegmentDef*> Open;
		XWCourtDay::GetSegments(World, Civ, Open);
		for (const FCourtSegmentDef* S : Open) { Segs.Add(MakeShared<FJsonValueString>(S->DisplayName)); }
		O->SetArrayField(TEXT("segments"), Segs);
		const FEdictParams& EP = XWParams::Get<FEdictParams>();
		O->SetNumberField(TEXT("edictsUsed"), World.Court.EdictsUsed);
		O->SetNumberField(TEXT("edictsMax"), EP.CourtUses);
		O->SetNumberField(TEXT("summonsUsed"), World.Court.SummonsUsed);
		O->SetNumberField(TEXT("summonsMax"), EP.SummonsPerCourt);

		// 神谕牌：这一次的牌（完成 / 未完成、能不能换）；四个花色都给，亮 = 这张牌允许的做法（用户 11-12）
		TArray<TSharedPtr<FJsonValue>> Cards;
		if (const FOracleCard* Card = XWOracles::GetCurrentCard(World))
		{
			const TSharedRef<FJsonObject> C = MakeShared<FJsonObject>();
			C->SetStringField(TEXT("arcana"), Card->Arcana.ToString());
			C->SetStringField(TEXT("name"), XWData::Text(TEXT("OracleArcana"), Card->Arcana.ToString(), TEXT("Name")));
			C->SetNumberField(TEXT("deadline"), Card->Court + 1);
			C->SetBoolField(TEXT("done"), Card->Status == EOracleCardStatus::Done);
			C->SetBoolField(TEXT("swapped"), Card->bSwapped);
			C->SetBoolField(TEXT("canSwap"), XWOracles::CanSwap(World));
			TArray<TSharedPtr<FJsonValue>> Items;
			TArray<FOracleCardFace> Faces;
			XWOracles::GetCardFaces(*Card, Faces);
			for (const FOracleCardFace& F : Faces)
			{
				const TSharedRef<FJsonObject> I = MakeShared<FJsonObject>();
				I->SetStringField(TEXT("suit"), F.Suit.ToString());
				I->SetStringField(TEXT("name"), F.Item ? F.Item->DisplayName : FString());
				I->SetBoolField(TEXT("lit"), F.bLit);
				I->SetBoolField(TEXT("done"), F.Item && F.Item->Id == Card->DoneItem);
				Items.Add(MakeShared<FJsonValueObject>(I));
			}
			C->SetArrayField(TEXT("items"), Items);
			Cards.Add(MakeShared<FJsonValueObject>(C));
		}
		O->SetArrayField(TEXT("cards"), Cards);

		// 案卷册
		TArray<TSharedPtr<FJsonValue>> Book;
		TArray<const FDocCase*> Cases;
		XWCases::GetBook(World, Civ, Cases);
		for (const FDocCase* Case : Cases)
		{
			const TSharedRef<FJsonObject> C = MakeShared<FJsonObject>();
			C->SetNumberField(TEXT("thread"), Case->Thread);
			const FCaseKindDef* Kind = XWCases::FindKind(Case->Kind);
			C->SetStringField(TEXT("kind"), Kind ? Kind->DisplayName : Case->Kind.ToString());
			TArray<TSharedPtr<FJsonValue>> Asks;
			for (FName A : Case->Asks) { const FCaseAskDef* D = XWCases::FindAsk(A); Asks.Add(MakeShared<FJsonValueString>(D ? D->DisplayName : A.ToString())); }
			C->SetArrayField(TEXT("asks"), Asks);
			C->SetStringField(TEXT("subject"), Case->Subject.IsSet() ? XWNetwork::GetNodeName(World, Case->Subject) : FString());
			C->SetStringField(TEXT("owner"), Case->Owner.IsSet() ? XWNetwork::GetNodeName(World, FNetNode::Of(Case->Owner)) : FString());
			C->SetNumberField(TEXT("count"), Case->Memorials.Num());
			C->SetBoolField(TEXT("sudden"), Case->bSudden);
			const FName Suggest = Case->Suggest.IsNone() ? XWCases::SuggestFor(World, *Case) : Case->Suggest;
			C->SetStringField(TEXT("suggest"), Suggest.ToString());
			const FCaseActionDef* SuggestDef = XWCases::FindAction(Suggest);
			C->SetStringField(TEXT("suggestName"), SuggestDef ? SuggestDef->DisplayName : Suggest.ToString());
			const FDocument* Brief = Case->Brief != INDEX_NONE ? XWDocs::Find(World, Case->Brief) : nullptr;
			C->SetStringField(TEXT("brief"), Brief ? XWDocs::RenderSaid(World, *Brief) : FString());
			TArray<TSharedPtr<FJsonValue>> Acts;
			for (const FCaseActionDef& A : XWCases::GetActions())
			{
				if (A.Id == FName(TEXT("Act.ApproveAll")) || !XWCases::CanHandle(World, Civ, Case->Thread, A.Id)) { continue; }
				const TSharedRef<FJsonObject> J = MakeShared<FJsonObject>();
				J->SetStringField(TEXT("id"), A.Id.ToString());
				J->SetStringField(TEXT("name"), A.DisplayName);
				Acts.Add(MakeShared<FJsonValueObject>(J));
			}
			C->SetArrayField(TEXT("actions"), Acts);
			Book.Add(MakeShared<FJsonValueObject>(C));
		}
		O->SetArrayField(TEXT("book"), Book);
		O->SetBoolField(TEXT("canApproveAll"), XWCases::CanHandle(World, Civ, INDEX_NONE, TEXT("Act.ApproveAll")));
		return O;
	}

	FXWWebTopicRegistrar GCourtTopic(TEXT("court"), &BuildWebCourt);
}
