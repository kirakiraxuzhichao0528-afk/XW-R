// Copyright Epic Games, Inc. All Rights Reserved.

// 外交页的话题 `diplo`（第一版落地 L9a-9），说明见头文件

#include "UI/XWWebTopicsDiplo.h"

#include "UI/SXWDiploPanel.h"
#include "Core/XWText.h"
#include "Entity/CivilizationTypes.h"
#include "Entity/EntityRegistry.h"
#include "World/Commands.h"
#include "World/Diplomacy.h"
#include "World/Family.h"
#include "World/Observation.h"
#include "World/Relations.h"
#include "World/XWWorld.h"

namespace XWWebDiploTopicImpl
{
	FString WebHandle(int32 Index, int32 Generation) { return FString::Printf(TEXT("%d.%d"), Index, Generation); }

	TArray<TSharedPtr<FJsonValue>> Strings(const TArray<FString>& In)
	{
		TArray<TSharedPtr<FJsonValue>> Out;
		for (const FString& S : In) { Out.Add(MakeShared<FJsonValueString>(S)); }
		return Out;
	}

	TArray<TSharedPtr<FJsonValue>> Actions(const TArray<FXWDiploAction>& In, int32 Base)
	{
		TArray<TSharedPtr<FJsonValue>> Out;
		for (int32 I = 0; I < In.Num(); ++I)
		{
			const FXWDiploAction& A = In[I];
			const TSharedRef<FJsonObject> E = MakeShared<FJsonObject>();
			E->SetNumberField(TEXT("i"), Base + I);
			E->SetStringField(TEXT("verb"), GetCommandVerbId(A.Verb));
			E->SetStringField(TEXT("label"), A.Label);
			E->SetBoolField(TEXT("enabled"), A.bEnabled);
			E->SetStringField(TEXT("why"), A.Why);
			E->SetBoolField(TEXT("danger"), !A.ConfirmText.IsEmpty());
			E->SetBoolField(TEXT("deal"), A.Verb == ECommandVerb::ProposeDeal || Base == 200);
			Out.Add(MakeShared<FJsonValueObject>(E));
		}
		return Out;
	}

	TSharedRef<FJsonObject> Opinion(const FXWWorld& World, const FOpinionBreakdown& B)
	{
		const TSharedRef<FJsonObject> O = MakeShared<FJsonObject>();
		O->SetNumberField(TEXT("total"), B.Total);
		O->SetStringField(TEXT("level"), XWDiplomacy::GetOpinionLevelName(World, B.Total));
		TArray<TSharedPtr<FJsonValue>> Src;
		for (int32 G = 0; G < 2; ++G)   // 恩、怨（2.0 落地 B8-1）
		{
			const float V = G == 0 ? B.Goodwill : -B.Grievance;
			if (FMath::Abs(V) < 0.5f) { continue; }
			const TSharedRef<FJsonObject> E = MakeShared<FJsonObject>();
			E->SetStringField(TEXT("name"), XWText::Str(G == 0 ? TEXT("Opinion.Goodwill") : TEXT("Opinion.Grievance")));
			E->SetNumberField(TEXT("value"), V);
			Src.Add(MakeShared<FJsonValueObject>(E));
		}
		for (int32 I = 0; I < (int32)EOpinionSource::Num; ++I)
		{
			if (FMath::Abs(B.Contributions[I]) < 0.5f) { continue; }
			const TSharedRef<FJsonObject> E = MakeShared<FJsonObject>();
			E->SetStringField(TEXT("name"), GetOpinionSourceName((EOpinionSource)I));
			E->SetNumberField(TEXT("value"), B.Contributions[I]);
			Src.Add(MakeShared<FJsonValueObject>(E));
		}
		O->SetArrayField(TEXT("sources"), Src);
		return O;
	}
}

TSharedPtr<FJsonObject> XWWebDiploTopic::Build(const FXWWorld& World, FCivilizationHandle Civ, FCivilizationHandle Target, const FXWDiploPanelData& Data)
{
	using namespace XWWebDiploTopicImpl;
	const TSharedRef<FJsonObject> O = MakeShared<FJsonObject>();
	// 左列：认识的国（照领袖条：关系值是它对我们的）
	const FCivObservation Obs = XWObserve::ObserveCivilization(World, Civ);
	TArray<TSharedPtr<FJsonValue>> Civs;
	for (const FObservedCiv& Ob : Obs.Others)
	{
		const FCivilization* C = World.GetEntities().FindCivilization(Ob.Handle);
		if (!C) { continue; }
		const FPersonHandle King = World.GetKingOf(Ob.Handle);
		const float Op = XWDiplomacy::ComputeOpinion(World, Ob.Handle, Civ).Total;
		FDealOffer Pending;
		const TSharedRef<FJsonObject> E = MakeShared<FJsonObject>();
		E->SetStringField(TEXT("h"), XWWebDiploTopicImpl::WebHandle(Ob.Handle.Index, Ob.Handle.Generation));
		E->SetStringField(TEXT("name"), C->Name);
		E->SetStringField(TEXT("king"), King.IsSet() ? XWFamily::GetDisplayName(World, King) : FString());
		E->SetNumberField(TEXT("opinion"), Op);
		E->SetStringField(TEXT("level"), XWDiplomacy::GetOpinionLevelName(World, Op));
		E->SetStringField(TEXT("state"), GetDiplomaticStateId((EDiplomaticState)Ob.State));
		E->SetStringField(TEXT("stateName"), GetDiplomaticStateName((EDiplomaticState)Ob.State));
		E->SetBoolField(TEXT("pending"), Ob.bTheyOfferPeace || XWDiplomacy::FindDealOffer(World, Ob.Handle, Civ, Pending));
		E->SetBoolField(TEXT("cur"), Ob.Handle == Target);
		Civs.Add(MakeShared<FJsonValueObject>(E));
	}
	O->SetArrayField(TEXT("civs"), Civs);
	O->SetBoolField(TEXT("valid"), Data.bValid);
	if (!Data.bValid) { return O; }
	// 选中的那国
	O->SetStringField(TEXT("h"), XWWebDiploTopicImpl::WebHandle(Target.Index, Target.Generation));
	O->SetStringField(TEXT("title"), Data.Title);
	O->SetStringField(TEXT("subtitle"), Data.Subtitle);
	O->SetStringField(TEXT("initial"), Data.Initial);
	O->SetStringField(TEXT("leaderLine"), Data.LeaderLine);
	O->SetObjectField(TEXT("theirs"), Opinion(World, XWDiplomacy::ComputeOpinion(World, Target, Civ)));
	O->SetObjectField(TEXT("ours"), Opinion(World, XWDiplomacy::ComputeOpinion(World, Civ, Target)));
	O->SetArrayField(TEXT("info"), Strings(Data.InfoLines));
	O->SetArrayField(TEXT("recent"), Strings(Data.Recent));
	O->SetArrayField(TEXT("actions"), Actions(Data.Actions, 0));
	O->SetArrayField(TEXT("peace"), Actions(Data.PeaceAnswers, 100));
	O->SetArrayField(TEXT("dealLines"), Strings(Data.DealLines));
	O->SetArrayField(TEXT("dealAnswers"), Actions(Data.DealAnswers, 200));
	return O;
}
