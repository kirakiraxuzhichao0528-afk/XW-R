// Copyright Epic Games, Inc. All Rights Reserved.

// 人物面板的「关系」页（重做落地 1f-1）：心气、心境、立场、最在乎的人、仇人、其余。
// 只给本国的人（用户定甲，「只给本文明认知范围」）；数据全从关系网络读，「为什么」是每条关系最近几笔来源。

#include "UI/SXWPersonPanel.h"
#include "World/Tastes.h"
#include "World/Interests.h"
#include "World/Governor.h"

#include "Entity/CityRegistry.h"
#include "Entity/CityTypes.h"
#include "Entity/EntityRegistry.h"
#include "Entity/PersonTypes.h"
#include "World/Bonds.h"
#include "World/Family.h"
#include "World/Network.h"
#include "World/Serenity.h"
#include "World/XWWorld.h"
#include "World/YogAbilities.h"
#include "Core/XWText.h"

namespace
{
	constexpr int32 RelCaredShown = 8;
	constexpr int32 RelGrudgesShown = 5;
	constexpr float RelShownAtLeast = 0.5f;   // 低于这个的数不列（四舍五入后是 0）

	FString RelKindName(FName Kind)
	{
		const FRelationKindDef* Def = XWNetwork::FindKind(Kind);
		return Def && !Def->Name.IsEmpty() ? Def->Name : Kind.ToString();
	}

	/** 事由的文字（文字表 RelationReason.<Id>）；缺了显示英文 Id */
	FString RelReasonName(FName Reason)
	{
		const FString Key = FString(TEXT("RelationReason.")) + Reason.ToString();
		return XWText::Has(*Key) ? XWText::Str(*Key) : Reason.ToString();
	}

	FText RelAmount(float V)
	{
		return FMath::Abs(V) < 1.0f && V != 0.0f ? XWText::Signed(V, 1) : XWText::Signed(V, 0);
	}

	/** 一笔来源写成一行：「第 3~9 回合 · 并肩作战 · 信任 +6（某某）」 */
	FString RelDescribeSource(const FXWWorld& World, const FRelationSource& S, FNetNode Target)
	{
		const FRelationKindDef* Def = XWNetwork::FindKind(S.Kind);
		const FString What = Def && Def->bLabel
			? XWText::Fmt(S.Delta > 0.0f ? TEXT("PersonPanel.RelLabelOn") : TEXT("PersonPanel.RelLabelOff"), TEXT("Kind"), FText::FromString(RelKindName(S.Kind)))
			: RelKindName(S.Kind) + TEXT(" ") + RelAmount(S.Delta).ToString();
		const FString By = S.By.IsSet() && S.By != Target ? XWText::Fmt(TEXT("PersonPanel.RelBy"), TEXT("Name"), FText::FromString(XWNetwork::GetNodeName(World, S.By))) : FString();
		return S.SinceTurn != S.Turn
			? XWText::Fmt(TEXT("PersonPanel.RelWhyRange"), TEXT("From"), XWText::Int(S.SinceTurn), TEXT("To"), XWText::Int(S.Turn), TEXT("Reason"), FText::FromString(RelReasonName(S.Reason)), TEXT("What"), FText::FromString(What), TEXT("By"), FText::FromString(By))
			: XWText::Fmt(TEXT("PersonPanel.RelWhyOne"), TEXT("Turn"), XWText::Int(S.Turn), TEXT("Reason"), FText::FromString(RelReasonName(S.Reason)), TEXT("What"), FText::FromString(What), TEXT("By"), FText::FromString(By));
	}

	/** 一个人那一行：名字（已故）、身份、最强的几种情感 */
	FString RelDescribePerson(const FXWWorld& World, const FRelationTie& Tie, int32 Emotions)
	{
		FString S = XWFamily::GetDisplayName(World, Tie.Target.AsPerson());   // 重名加括号（重做落地 2f）
		if (!World.GetEntities().FindPerson(Tie.Target.AsPerson())) { S += XWText::Str(TEXT("PersonPanel.RelDead")); }
		TArray<FString> Labels;
		for (const FName& L : Tie.Labels) { Labels.Add(RelKindName(L)); }
		if (Labels.Num() > 0) { S += TEXT(" · ") + FString::Join(Labels, *XWText::Str(TEXT("Common.ListSep"))); }
		TArray<const FRelationValue*> Values;
		for (const FRelationValue& V : Tie.Values)
		{
			const FRelationKindDef* Def = XWNetwork::FindKind(V.Kind);
			if (Def && Def->Module == ERelationModule::Emotion && V.Value >= RelShownAtLeast) { Values.Add(&V); }
		}
		Values.Sort([](const FRelationValue& A, const FRelationValue& B) { return A.Value > B.Value; });
		for (int32 I = 0; I < FMath::Min(Emotions, Values.Num()); ++I)
		{
			S += TEXT(" · ") + RelKindName(Values[I]->Kind) + TEXT(" ") + XWText::Num(Values[I]->Value).ToString();
		}
		return S;
	}

	FXWRelationRow RelMakeRow(const FXWWorld& World, const FRelationTie& Tie, bool bWithWhy)
	{
		FXWRelationRow Row;
		Row.Person = Tie.Target.AsPerson();
		Row.Line = RelDescribePerson(World, Tie, bWithWhy ? 3 : 1);
		if (bWithWhy)
		{
			for (int32 I = Tie.Recent.Num() - 1; I >= 0; --I) { Row.Why.Add(RelDescribeSource(World, Tie.Recent[I], Tie.Target)); }   // 新的在前
		}
		return Row;
	}
}

namespace
{
	/** 爱好一行（最爱 · 喜欢 · 讨厌 · 憎恶，各列名字）与需求一行（补完 C3a） */
	void BuildTastes(const FXWWorld& World, FPersonHandle Handle, FXWPersonPanelData& Out)
	{
		TArray<TPair<int32, float>> Tastes;
		XWInterests::GetTastes(World, Handle, Tastes);
		TArray<FString> Groups;
		for (ETasteTier Tier : { ETasteTier::Love, ETasteTier::Like, ETasteTier::Dislike, ETasteTier::Hate })
		{
			TArray<FString> Names;
			for (const TPair<int32, float>& T : Tastes)
			{
				const FInterestDef* Def = XWInterests::Get(T.Key);
				if (Def && XWInterests::GetTasteTier(T.Value) == Tier) { Names.Add(Def->Name); }
			}
			if (Names.Num() > 0) { Groups.Add(XWText::Str(*(FString(TEXT("Enum.ETasteTier.")) + GetTasteTierId(Tier))) + TEXT(" ") + FString::Join(Names, *XWText::Str(TEXT("Common.ListSep")))); }
		}
		Out.TasteLine = Groups.Num() > 0 ? XWText::Fmt(TEXT("PersonPanel.RelTastes"), TEXT("List"), FText::FromString(FString::Join(Groups, TEXT(" · ")))) : XWText::Str(TEXT("PersonPanel.RelNoTastes"));

		FPersonNeeds Needs;
		XWTastes::GetNeeds(World, Handle, Needs);
		auto Attrs = [](const TArray<EAttribute>& List)
		{
			TArray<FString> Names;
			for (EAttribute A : List) { if (A != EAttribute::Num) { Names.AddUnique(GetAttributeName(A)); } }
			return Names.Num() > 0 ? FString::Join(Names, *XWText::Str(TEXT("Common.ListSep"))) : XWText::Str(TEXT("PersonPanel.NeedAnyAttr"));
		};
		TArray<FString> Lines;
		if (Needs.Luxuries.Num() > 0)
		{
			TArray<FString> Names;
			for (FName Id : Needs.Luxuries) { if (const FInterestDef* Def = XWInterests::Get(XWInterests::Find(Id))) { Names.Add(Def->Name); } }
			Lines.Add(XWText::Fmt(TEXT("PersonPanel.NeedLuxury"), TEXT("Names"), FText::FromString(FString::Join(Names, *XWText::Str(TEXT("Common.ListSep"))))));
		}
		if (Needs.Promotion.Missing > 0)
		{
			Lines.Add(XWText::Fmt(TEXT("PersonPanel.NeedPromotion"), TEXT("Count"), XWText::Int(Needs.Promotion.Missing), TEXT("Tier"), FText::FromString(GetAppeasementTierName(Needs.Promotion.MinTier)),
				TEXT("Attr"), FText::FromString(Attrs(Needs.Promotion.Attributes))));
		}
		if (Needs.GearSlot != EEquipSlot::Num && Needs.Gear.Missing > 0)
		{
			Lines.Add(XWText::Fmt(TEXT("PersonPanel.NeedGear"), TEXT("Slot"), FText::FromString(GetEquipSlotName(Needs.GearSlot)), TEXT("Gear"), FText::FromString(GetGearTierName(Needs.GearTarget)),
				TEXT("Count"), XWText::Int(Needs.Gear.Missing), TEXT("Tier"), FText::FromString(GetAppeasementTierName(Needs.Gear.MinTier)), TEXT("Attr"), FText::FromString(Attrs(Needs.Gear.Attributes))));
		}
		if (Needs.bWantsGaze)
		{
			const FPerson* P = World.GetEntities().FindPerson(Handle);
			const FGod* God = P ? World.GetGods().Find(P->MainGod) : nullptr;
			Lines.Add(XWText::Fmt(TEXT("PersonPanel.NeedGaze"), TEXT("God"), FText::FromString(God ? God->Name : FString(TEXT("?")))));
		}
		Out.NeedLine = Lines.Num() > 0 ? XWText::Fmt(TEXT("PersonPanel.RelNeeds"), TEXT("List"), FText::FromString(FString::Join(Lines, TEXT(" · ")))) : XWText::Str(TEXT("PersonPanel.RelNoNeeds"));
	}
}

void XWPersonPanel::BuildRelations(const FXWWorld& World, FPersonHandle Handle, FXWPersonPanelData& Out)
{
	const FPerson* P = World.GetEntities().FindPerson(Handle);
	if (!P || P->IsMonster() || !P->Civilization.IsSet() || (!World.IsPlayerControlled(P->Civilization) && !XWYogAbilities::IsRevealed(World, Handle))) { return; }   // 只给本国的人；别国的人看了面板这一回合也给（L9a-6）
	Out.bHasRelations = true;
	const FNetNode Me = FNetNode::Of(Handle), Self = FNetNode::MakeSelf();

	// 心气：在本国的城里算本城城主，不在城里只算本国与这国的头（同 XWSerenity::GetPersonMorale）
	const FPersonHandle Ruler = World.GetRulerOf(P->Civilization);
	const FCity* City = World.GetCities().Find(World.GetCities().GetCityOf(Handle));
	const FPersonHandle Governor = City && City->Civilization == P->Civilization ? XWGovernor::GetGovernor(World, *City) : FPersonHandle();
	float FromStances = 0.0f, FromMoods = 0.0f;
	const float Morale = XWSerenity::GetCitizenMorale(World, Handle, P->Civilization, Ruler, Governor, &FromStances, &FromMoods);
	Out.MoraleLine = XWText::Fmt(TEXT("PersonPanel.RelMorale"), TEXT("Morale"), XWText::Num(Morale), TEXT("Level"), FText::FromString(GetSerenityLevelName(XWSerenity::GetMoraleLevel(Morale))),
		TEXT("Stances"), XWText::Signed(FromStances), TEXT("Moods"), XWText::Signed(FromMoods));
	TArray<FString> Moods;
	for (const FRelationKindDef& K : XWNetwork::GetKinds())
	{
		if (K.Module != ERelationModule::Mood) { continue; }
		const float V = XWNetwork::Get(World, Me, K.Id, Self);
		if (V >= RelShownAtLeast) { Moods.Add(RelKindName(K.Id) + TEXT(" ") + XWText::Num(V).ToString()); }
	}
	Out.MoodLine = Moods.Num() > 0 ? XWText::Fmt(TEXT("PersonPanel.RelMoods"), TEXT("List"), FText::FromString(FString::Join(Moods, TEXT(" · ")))) : XWText::Str(TEXT("PersonPanel.RelNoMood"));
	BuildTastes(World, Handle, Out);   // 爱好与需求（补完 C3a）

	// 立场：对国家的认同（本国一定列）、对这国的头与本城城主的忠诚、对神的信仰度
	const FRelationBook* Book = XWNetwork::FindBook(World, Me);
	const FNetNode OwnCiv = FNetNode::Of(P->Civilization);
	auto IdentityLine = [&World, Me](FNetNode Civ)
	{
		const FRelationTie* Tie = XWNetwork::FindTie(World, Me, Civ);
		return XWText::Fmt(TEXT("PersonPanel.RelIdentity"), TEXT("Civ"), FText::FromString(XWNetwork::GetNodeName(World, Civ)), TEXT("Value"), XWText::Num(Tie ? Tie->Get(TEXT("Identification")) : 0.0f),
			TEXT("Citizen"), FText::FromString(Tie && Tie->HasLabel(TEXT("Citizen")) ? XWText::Str(TEXT("PersonPanel.RelCitizen")) : FString()));
	};
	Out.StanceLines.Add(IdentityLine(OwnCiv));
	if (Book)
	{
		for (const FRelationTie& Tie : Book->Ties)
		{
			if (Tie.Target.Kind == ENetNodeKind::Civilization && Tie.Target != OwnCiv && Tie.Get(TEXT("Identification")) >= RelShownAtLeast) { Out.StanceLines.Add(IdentityLine(Tie.Target)); }
		}
	}
	auto LoyaltyLine = [&](FPersonHandle Lord, const TCHAR* RoleKey)
	{
		if (!Lord.IsSet() || Lord == Handle) { return; }
		Out.StanceLines.Add(XWText::Fmt(TEXT("PersonPanel.RelLoyalty"), TEXT("Name"), FText::FromString(XWNetwork::GetNodeName(World, FNetNode::Of(Lord))), TEXT("Role"), XWText::Get(RoleKey),
			TEXT("Value"), XWText::Num(XWNetwork::Get(World, Me, TEXT("Loyalty"), FNetNode::Of(Lord)))));
	};
	LoyaltyLine(Ruler, TEXT("PersonPanel.RoleRuler"));
	if (Governor != Ruler) { LoyaltyLine(Governor, TEXT("PersonPanel.RoleGovernor")); }
	if (Book)
	{
		for (const FRelationTie& Tie : Book->Ties)
		{
			if (Tie.Target.Kind != ENetNodeKind::God || Tie.Get(TEXT("Faith")) < RelShownAtLeast) { continue; }
			Out.StanceLines.Add(XWText::Fmt(TEXT("PersonPanel.RelFaith"), TEXT("God"), FText::FromString(XWNetwork::GetNodeName(World, Tie.Target)), TEXT("Value"), XWText::Num(Tie.Get(TEXT("Faith"))),
				TEXT("Main"), FText::FromString(Tie.Target.AsGod() == P->MainGod ? XWText::Str(TEXT("PersonPanel.RelMainGod")) : FString())));
		}
	}

	// 人：最在乎的（GetCare）前几个、仇人（GetGrudge）前几个，其余只列名字
	if (!Book) { return; }
	struct FScored { const FRelationTie* Tie; float Care; float Grudge; };
	TArray<FScored> People;
	for (const FRelationTie& Tie : Book->Ties)
	{
		if (Tie.Target.Kind != ENetNodeKind::Person) { continue; }
		const FPersonHandle Other = Tie.Target.AsPerson();
		People.Add({ &Tie, XWBonds::GetCare(World, Handle, Other), XWBonds::GetGrudge(World, Handle, Other) });
	}
	TSet<const FRelationTie*> Listed;
	auto Pick = [&](TFunction<float(const FScored&)> Score, int32 Count, TArray<FXWRelationRow>& OutRows)
	{
		TArray<const FScored*> Sorted;
		for (const FScored& S : People) { if (Score(S) >= RelShownAtLeast) { Sorted.Add(&S); } }
		Sorted.StableSort([&Score](const FScored& A, const FScored& B) { return Score(A) > Score(B); });   // 同分按第一次交集的先后
		for (int32 I = 0; I < FMath::Min(Count, Sorted.Num()); ++I)
		{
			OutRows.Add(RelMakeRow(World, *Sorted[I]->Tie, true));
			Listed.Add(Sorted[I]->Tie);
		}
	};
	Pick([](const FScored& S) { return S.Care; }, RelCaredShown, Out.Cared);
	Pick([](const FScored& S) { return S.Grudge; }, RelGrudgesShown, Out.Grudges);
	for (const FScored& S : People)
	{
		if (!Listed.Contains(S.Tie)) { Out.Others.Add(RelMakeRow(World, *S.Tie, false)); }
	}
}
