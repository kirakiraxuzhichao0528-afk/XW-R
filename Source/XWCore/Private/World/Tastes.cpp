// Copyright Epic Games, Inc. All Rights Reserved.

#include "World/Tastes.h"
#include "Core/XWDiag.h"
#include "World/Holdings.h"

#include "Core/XWData.h"
#include "Core/XWParams.h"
#include "Core/XWRandom.h"
#include "Entity/CityRegistry.h"
#include "Entity/CivilizationTypes.h"
#include "Entity/EntityRegistry.h"
#include "Entity/Personality.h"
#include "Entity/PersonTypes.h"
#include "World/Church.h"
#include "World/Interests.h"
#include "World/Items.h"
#include "World/Kin.h"
#include "World/Network.h"
#include "World/Sequence.h"
#include "World/SequencePromotion.h"
#include "World/Serenity.h"
#include "Core/XWText.h"
#include "World/Equipping.h"
#include "World/Relations.h"
#include "World/ResourceTypes.h"
#include "World/WorldEvents.h"
#include "World/XWWorld.h"

namespace
{
	/** `TasteSeeds.csv` 的一行：来源（Function.<八维> / Doctrine.<教义>）给哪一项兴趣加多少 */
	struct FTasteSeed
	{
		FName Source;
		int32 Interest = INDEX_NONE;
		float Value = 0.0f;
	};

	TArray<FTasteSeed>& SeedRows() { static TArray<FTasteSeed> Rows; return Rows; }
	bool& SeedLoaded() { static bool b = false; return b; }

	bool IsFunctionSource(const FString& Source)
	{
		for (int32 F = 0; F < (int32)ECognitiveFunction::Num; ++F)
		{
			if (Source == FString(TEXT("Function.")) + GetCognitiveFunctionId((ECognitiveFunction)F)) { return true; }
		}
		return false;
	}

	void SeedLoad(TArray<FString>& OutErrors)
	{
		static const TArray<FString> Required = { TEXT("Source"), TEXT("Interest"), TEXT("Value") };
		FXWCsvTable T;
		XWData::LoadCsv(TEXT("TasteSeeds.csv"), Required, T, OutErrors);
		TArray<FTasteSeed> Out;
		for (int32 Row = 0; Row < T.Rows.Num(); ++Row)
		{
			FTasteSeed S;
			const FString Source = T.Get(Row, T.FindColumn(TEXT("Source"))).TrimStartAndEnd();
			if (!IsFunctionSource(Source) && !Source.StartsWith(TEXT("Doctrine."))) { OutErrors.Add(T.Where(Row, TEXT("Source")) + TEXT(" must be Function.<Se..Fi> or Doctrine.<Id>: ") + Source); continue; }
			S.Source = FName(*Source);
			const FString Interest = T.Get(Row, T.FindColumn(TEXT("Interest"))).TrimStartAndEnd();
			S.Interest = XWInterests::Find(FName(*Interest));
			if (S.Interest == INDEX_NONE) { OutErrors.Add(T.Where(Row, TEXT("Interest")) + TEXT(" not in Interests.csv: ") + Interest); continue; }
			const FString Value = T.Get(Row, T.FindColumn(TEXT("Value"))).TrimStartAndEnd();
			if (!Value.IsNumeric()) { OutErrors.Add(T.Where(Row, TEXT("Value")) + TEXT(" must be a number")); continue; }
			S.Value = FCString::Atof(*Value);
			Out.Add(S);
		}
		SeedRows() = MoveTemp(Out);
		SeedLoaded() = true;
	}

	const TArray<FTasteSeed>& GetSeeds()
	{
		if (!SeedLoaded()) { TArray<FString> Errors; SeedLoad(Errors); XWData::LogErrors(TEXT("TasteSeeds"), Errors); }
		return SeedRows();
	}

	FXWDataTableRegistrar GSeedTable(TEXT("TasteSeeds"), [](TArray<FString>& OutErrors) { SeedLoad(OutErrors); });

	/** 跨表：Doctrine.* 要是教义表里的教义 */
	struct FSeedCheck
	{
		FSeedCheck()
		{
			XWData::RegisterCheck(TEXT("Taste seeds"), [](TArray<FString>& OutErrors)
			{
				for (const FTasteSeed& S : GetSeeds())
				{
					FString Source = S.Source.ToString();
					if (Source.RemoveFromStart(TEXT("Doctrine.")) && !XWChurch::IsDoctrine(FName(*Source)))
					{
						OutErrors.Add(FString::Printf(TEXT("TasteSeeds.csv source \"%s\" is not a doctrine in Doctrines.csv"), *S.Source.ToString()));
					}
				}
			});
		}
	} GSeedCheck;

	const uint32 TasteSalt = 0x7A57E5u;   // 爱好初值的随机种子（世界种子 + 这个 + 人的句柄现算，不占随机流）

	void AddFromSource(TMap<int32, float>& Values, FName Source, float Scale)
	{
		if (Scale == 0.0f) { return; }
		for (const FTasteSeed& S : GetSeeds())
		{
			if (S.Source == Source) { Values.FindOrAdd(S.Interest) += S.Value * Scale; }
		}
	}

	void OnTasteSignal(FXWWorld& World, const FString& Signal, FPersonHandle Subject)
	{
		if (Signal == TEXT("Born")) { XWTastes::SeedTastes(World, Subject); }
	}

	FXWEventListenerRegistrar GTasteListen(nullptr, &OnTasteSignal);

	/** 他能用的安抚物（自己身上带的 + 首都国库）里能顶上的：品级在 Min ~ Max；每件按 Attributes 依次对首项属性（Num = 不限）；bDistinctKinds = 种类各不相同（晋升） */
	int32 CountMissing(const FXWWorld& World, FPersonHandle Person, EAppeasementTier Min, EAppeasementTier Max, const TArray<EAttribute>& Attributes, bool bDistinctKinds,
		TFunctionRef<bool(FName Kind)> KindOk)
	{
		TArray<FItemHandle> Stored;
		XWItems::GetAvailableTo(World, Person, Stored);   // 自己身上带的 + 本国首都国库（补完 C3b-0）
		TSet<FItemHandle> Used;
		TSet<FName> Kinds;
		int32 Missing = 0;
		for (const EAttribute Want : Attributes)
		{
			bool bFound = false;
			for (FItemHandle H : Stored)   // 槽位序：确定性
			{
				const FItemInstance* It = World.Items.Find(H);
				const FItemDef* Def = It ? XWItems::FindDef(It->DefId) : nullptr;
				if (!It || !Def || Def->Category != XWItems::GetAppeasementCategory() || Used.Contains(H)) { continue; }
				if ((int32)It->Tier < (int32)Min || (int32)It->Tier > (int32)Max) { continue; }
				if (Want != EAttribute::Num && XWEquipment::GetLeadAttribute(It->DefId) != Want) { continue; }
				if (!KindOk(It->DefId) || (bDistinctKinds && Kinds.Contains(It->DefId))) { continue; }
				Used.Add(H);
				Kinds.Add(It->DefId);
				bFound = true;
				break;
			}
			if (!bFound) { ++Missing; }
		}
		return Missing;
	}

	/** 装备档对应的安抚物品级段：凡品 普通 ~ 优秀，完美 无暇 ~ 完美，神话 传说 ~ 神话 */
	void GearBand(EGearTier Tier, EAppeasementTier& OutMin, EAppeasementTier& OutMax)
	{
		OutMin = (EAppeasementTier)((int32)Tier * 2);
		OutMax = (EAppeasementTier)((int32)Tier * 2 + 1);
	}
}

namespace XWTastes
{

void SeedTastes(FXWWorld& World, FPersonHandle Person)
{
	const FPerson* P = World.GetEntities().FindPerson(Person);
	if (!P || P->IsMonster()) { return; }
	const TArray<FInterestDef>& All = XWInterests::GetAll();
	for (int32 Index = 0; Index < All.Num(); ++Index)   // 已经有好恶的（读档、重复信号）不再定
	{
		if (XWInterests::GetTaste(World, Person, Index) != 0.0f) { return; }
	}
	const FTasteParams& Params = XWParams::Get<FTasteParams>();
	TMap<int32, float> Values;

	// 性格：功能栈排位乘系数
	if (const FPersonalityTypeDef* Type = XWPersonality::FindType(P->Personality.Type))
	{
		const float Weights[4] = { Params.DominantWeight, Params.AuxiliaryWeight, Params.TertiaryWeight, Params.InferiorWeight };
		for (int32 I = 0; I < 4; ++I)
		{
			AddFromSource(Values, FName(*(FString(TEXT("Function.")) + GetCognitiveFunctionId(Type->Stack[I]))), Weights[I]);
		}
	}

	// 父母：好恶的平均 × ParentShare（只有一位就按那一位）
	TArray<FPersonHandle> Parents;
	for (FPersonHandle Parent : { XWKin::GetFather(World, Person), XWKin::GetMother(World, Person) })
	{
		if (Parent.IsSet()) { Parents.Add(Parent); }
	}
	if (Parents.Num() > 0 && Params.ParentShare != 0.0f)
	{
		for (int32 Index = 0; Index < All.Num(); ++Index)
		{
			float Sum = 0.0f;
			for (FPersonHandle Parent : Parents) { Sum += XWInterests::GetTaste(World, Parent, Index); }
			if (Sum != 0.0f) { Values.FindOrAdd(Index) += Sum / Parents.Num() * Params.ParentShare; }
		}
	}

	// 文明风气：主信的神所爱（关系网络「神 → 兴趣：所爱」，数值 = 权重 × 100）+ 国教教义
	if (P->MainGod.IsSet())
	{
		for (int32 Index = 0; Index < All.Num(); ++Index)
		{
			if (All[Index].Category == EInterestCategory::Change) { continue; }   // 神所爱的关系变化不是人的好恶（L9c；原始欲望神不再爱，这一项现在不起作用）
			const float Love = XWNetwork::Get(World, FNetNode::Of(P->MainGod), TEXT("Desire"), FNetNode::OfInterest(Index));
			if (Love > 0.0f) { Values.FindOrAdd(Index) += Params.GodLove * Love / 100.0f; }
		}
	}
	if (P->Civilization.IsSet())
	{
		const FName Doctrine = XWChurch::GetStateDoctrine(World, P->Civilization);
		if (!Doctrine.IsNone()) { AddFromSource(Values, FName(*(TEXT("Doctrine.") + Doctrine.ToString())), 1.0f); }
	}

	// 随机：按世界种子与人现算
	FRandomStream Stream(XWRandom::Seed(World.GetWorldSeed(), TasteSalt, (uint32)Person.Index, (uint32)Person.Generation));
	TArray<int32> Luxuries;
	for (int32 Index = 0; Index < All.Num(); ++Index)
	{
		const EInterestCategory Category = All[Index].Category;
		if (Category == EInterestCategory::Luxury) { Luxuries.Add(Index); }
		else if ((Category == EInterestCategory::Activity || Category == EInterestCategory::Matter) && Params.Noise > 0.0f)
		{
			Values.FindOrAdd(Index) += Stream.FRandRange(-Params.Noise, Params.Noise);
		}
	}
	auto PickLuxury = [&Stream, &Luxuries]() { return Luxuries.Num() > 0 ? Luxuries[Stream.RandRange(0, Luxuries.Num() - 1)] : INDEX_NONE; };
	for (int32 N = 0; N < Params.LuxuryLikeCount && Luxuries.Num() > 0; ++N)
	{
		const int32 Index = PickLuxury();
		Values.FindOrAdd(Index) += Params.LuxuryLike;
		Luxuries.Remove(Index);   // 喜爱、嫌恶不挑到同一种
	}
	for (int32 N = 0; N < Params.LuxuryDislikeCount && Luxuries.Num() > 0; ++N)
	{
		const int32 Index = PickLuxury();
		Values.FindOrAdd(Index) -= Params.LuxuryDislike;
		Luxuries.Remove(Index);
	}

	TArray<int32> Keys;
	Values.GetKeys(Keys);
	Keys.Sort();   // 行号序写：确定性
	for (int32 Index : Keys)
	{
		const float Value = FMath::Clamp(Values[Index], -100.0f, 100.0f);
		if (FMath::Abs(Value) >= 0.5f) { XWInterests::SetTaste(World, Person, Index, Value, TEXT("Birth")); }
	}
}

void GetNeeds(const FXWWorld& World, FPersonHandle Person, FPersonNeeds& Out)
{
	Out = FPersonNeeds();
	const FPerson* P = World.GetEntities().FindPerson(Person);
	if (!P || P->IsMonster()) { return; }
	const FTasteParams& Params = XWParams::Get<FTasteParams>();
	const FCivilization* Civ = P->Civilization.IsSet() ? World.GetEntities().FindCivilization(P->Civilization) : nullptr;

	// 喜爱的奇珍本国没有的：领土里没有改良好的、库里也没有
	TSet<FName> Owned;
	if (Civ) { XWSerenity::GetCivilizationLuxuries(P->Civilization, World, Owned); }
	TArray<TPair<int32, float>> Tastes;
	XWInterests::GetTastes(World, Person, Tastes);
	for (const TPair<int32, float>& T : Tastes)
	{
		const FInterestDef* Def = XWInterests::Get(T.Key);
		if (!Def || Def->Category != EInterestCategory::Luxury || T.Value < Params.LikeLine) { continue; }
		if (Owned.Contains(Def->Id) || (Civ && Civ->ResourceStockpile.FindRef(Def->Id) >= 1.0f)) { continue; }
		Out.Luxuries.Add(Def->Id);
		if (Out.Luxuries.Num() >= Params.NeedLuxuryMax) { break; }
	}

	// 晋升缺的安抚物：照晋升检查（件数、品级不低于要的、配方看属性时首项属性是本途径的主属性、种类各不相同、在首都库里；L9c-1c / 1d）
	const FName Pathway = World.GetPathwayOf(Person);
	const FSequencePromotionDef* Cost = XWSequencePromotion::FindFor(P->Rank);
	if (!Pathway.IsNone() && Cost && (int32)P->Rank < (int32)ESequenceRank::Angel)
	{
		FAppeasementNeed& N = Out.Promotion;
		N.MinTier = Cost->Tier;
		N.MaxTier = EAppeasementTier::Mythic;
		TArray<EAttribute> Primary;
		if (!Cost->bAnyAttribute) { XWSequence::GetPathwayPrimaryAttributes(Pathway, Primary); }
		N.Attributes.Init(EAttribute::Num, Cost->Count);
		if (Primary.Num() == 1) { N.Attributes.Init(Primary[0], Cost->Count); }
		const bool bAny = Cost->bAnyAttribute;
		N.Missing = CountMissing(World, Person, N.MinTier, N.MaxTier, N.Attributes, true, [Pathway, bAny](FName Kind) { return bAny || XWSequence::FitsPathway(Pathway, Kind); });
		if (N.Missing == 0) { N = FAppeasementNeed(); }
		else if (Primary.Num() > 1) { N.Attributes = Primary; }   // 双修：两项主属性哪项都行，显示两项
	}

	// 做装备缺的：武器、防具里档位低的那一件（空着算最低）升到下一档
	int32 LowestTier = (int32)EGearTier::Num;
	for (int32 Slot = 0; Slot < (int32)EEquipSlot::Num; ++Slot)
	{
		const FItemInstance* It = World.Items.Find(P->EquipSlots[Slot]);
		const int32 Tier = It ? (int32)It->Tier : -1;
		if (Tier < LowestTier) { LowestTier = Tier; Out.GearSlot = (EEquipSlot)Slot; }
	}
	if (Out.GearSlot != EEquipSlot::Num && LowestTier + 1 < (int32)EGearTier::Num)
	{
		Out.GearTarget = (EGearTier)(LowestTier + 1);
		FAppeasementNeed& N = Out.Gear;
		GearBand(Out.GearTarget, N.MinTier, N.MaxTier);
		const FItemInstance* Worn = World.Items.Find(P->EquipSlots[(int32)Out.GearSlot]);
		const FEquipmentDef* Def = Worn ? XWEquipment::Find(Worn->DefId) : nullptr;
		const int32 Pieces = Def && Def->Appeasements > 0 ? Def->Appeasements : 2;
		for (int32 Piece = 0; Piece < Pieces; ++Piece) { N.Attributes.Add(Def ? XWEquipment::GetPieceAttribute(*Def, Piece) : EAttribute::Num); }
		N.Missing = CountMissing(World, Person, N.MinTier, N.MaxTier, N.Attributes, false, [](FName) { return true; });
		if (N.Missing == 0) { Out.GearSlot = EEquipSlot::Num; Out.GearTarget = EGearTier::Num; N = FAppeasementNeed(); }
	}
	else
	{
		Out.GearSlot = EEquipSlot::Num;
	}

	// 想被主信的神注视（读关系网络「被注视」身份）
	Out.bWantsGaze = P->MainGod.IsSet() && !XWNetwork::HasLabel(World, FNetNode::Of(P->MainGod), TEXT("Gazed"), FNetNode::Of(Person));
}

} // namespace XWTastes

// ---------------------------------------------------------------------------
// 赠礼（补完 C3b-1，2026-10-23 用户定）
// ---------------------------------------------------------------------------

const TCHAR* GetGiftResultName(EGiftResult Result)
{
	switch (Result)
	{
	case EGiftResult::Ok:          return XWText::Ptr(TEXT("Enum.EGiftResult.Ok"));
	case EGiftResult::NoGiver:     return XWText::Ptr(TEXT("Enum.EGiftResult.NoGiver"));
	case EGiftResult::NoRecipient: return XWText::Ptr(TEXT("Enum.EGiftResult.NoRecipient"));
	case EGiftResult::SamePerson:  return XWText::Ptr(TEXT("Enum.EGiftResult.SamePerson"));
	case EGiftResult::NotMet:      return XWText::Ptr(TEXT("Enum.EGiftResult.NotMet"));
	case EGiftResult::NoLuxury:    return XWText::Ptr(TEXT("Enum.EGiftResult.NoLuxury"));
	case EGiftResult::NotInVault:  return XWText::Ptr(TEXT("Enum.EGiftResult.NotInVault"));
	case EGiftResult::NotGiftable: return XWText::Ptr(TEXT("Enum.EGiftResult.NotGiftable"));
	case EGiftResult::NotRuler:    return XWText::Ptr(TEXT("Enum.EGiftResult.NotRuler"));
	case EGiftResult::Nothing:     return XWText::Ptr(TEXT("Enum.EGiftResult.Nothing"));
	default:                       return XWText::Ptr(TEXT("Enum.EGiftResult.Default"));
	}
}

namespace
{
	const FName GiftReason(TEXT("Gift"));

	/** 这件安抚物、装备能不能补上他现在的需求（晋升、装备；装备看那一格是不是更好） */
	bool GiftFillsNeed(const FXWWorld& World, FPersonHandle Recipient, const FItemInstance& It, const FPersonNeeds& Needs)
	{
		const FItemDef* Def = XWItems::FindDef(It.DefId);
		if (!Def) { return false; }
		if (Def->Category == XWItems::GetEquipmentCategory())
		{
			const FEquipmentDef* Gear = XWEquipment::Find(It.DefId);
			const FPerson* P = World.GetEntities().FindPerson(Recipient);
			if (!Gear || !P || (int32)Gear->Slot >= (int32)EEquipSlot::Num) { return false; }
			const FItemInstance* Worn = World.Items.Find(P->EquipSlots[(int32)Gear->Slot]);
			return !Worn || Worn->Tier < It.Tier;
		}
		if (Def->Category != XWItems::GetAppeasementCategory()) { return false; }
		auto Fits = [&It](const FAppeasementNeed& N)
		{
			if (N.Missing <= 0 || (int32)It.Tier < (int32)N.MinTier || (int32)It.Tier > (int32)N.MaxTier) { return false; }
			const EAttribute Lead = XWEquipment::GetLeadAttribute(It.DefId);
			return N.Attributes.Contains(EAttribute::Num) || N.Attributes.Contains(Lead);
		};
		const FName Pathway = World.GetPathwayOf(Recipient);
		const FPerson* P = World.GetEntities().FindPerson(Recipient);
		const FSequencePromotionDef* Cost = P ? XWSequencePromotion::FindFor(P->Rank) : nullptr;
		return (Fits(Needs.Promotion) && !Pathway.IsNone() && Cost && XWSequence::FitsPromotion(Pathway, *Cost, It)) || Fits(Needs.Gear);
	}

	/** 这一对最近 GiftDecayTurns 回合里送过几次（收礼人对送礼人那条关系上事由 Gift 的好感 / 厌恶来源） */
	int32 RecentGifts(const FXWWorld& World, FPersonHandle Giver, FPersonHandle Recipient)
	{
		const FRelationTie* Tie = XWNetwork::FindTie(World, FNetNode::Of(Recipient), FNetNode::Of(Giver));
		if (!Tie) { return 0; }
		const int32 Since = World.GetCurrentTurn() - XWParams::Get<FTasteParams>().GiftDecayTurns;
		int32 N = 0;
		for (const FRelationSource& S : Tie->Recent)
		{
			if (S.Reason == GiftReason && S.Turn > Since && (S.Kind == FName(TEXT("Affection")) || S.Kind == FName(TEXT("Dislike")))) { ++N; }
		}
		return N;
	}

	FGiftOption PreviewWith(const FXWWorld& World, FPersonHandle Giver, FPersonHandle Recipient, FName Luxury, FItemHandle Item, const FPersonNeeds& Needs)
	{
		const FTasteParams& P = XWParams::Get<FTasteParams>();
		FGiftOption Opt;
		Opt.Luxury = Luxury;
		Opt.Item = Item;
		if (!Luxury.IsNone())
		{
			Opt.Tier = XWInterests::GetTasteTier(XWInterests::GetTaste(World, Recipient, XWInterests::Find(Luxury)));
		}
		else if (const FItemInstance* It = World.Items.Find(Item))
		{
			Opt.bFillsNeed = GiftFillsNeed(World, Recipient, *It, Needs);
			Opt.Tier = Opt.bFillsNeed ? ETasteTier::Love : ETasteTier::Neutral;
		}
		float Base = P.GiftNeutral;
		switch (Opt.Tier)
		{
		case ETasteTier::Love:    Base = P.GiftLove; break;
		case ETasteTier::Like:    Base = P.GiftLike; break;
		case ETasteTier::Dislike: Base = P.GiftDislike; break;
		case ETasteTier::Hate:    Base = P.GiftHate; break;
		default: break;
		}
		Opt.Affection = Base * FMath::Pow(0.5f, (float)RecentGifts(World, Giver, Recipient));
		return Opt;
	}
}

namespace XWTastes
{

EGiftResult CanGive(const FXWWorld& World, FPersonHandle Giver, FPersonHandle Recipient, FName Luxury, FItemHandle Item)
{
	const FPerson* G = World.GetEntities().FindPerson(Giver);
	if (!G || G->IsMonster() || G->IsIncapacitated() || !G->Civilization.IsSet()) { return EGiftResult::NoGiver; }
	const FPerson* R = World.GetEntities().FindPerson(Recipient);
	if (!R || R->IsMonster()) { return EGiftResult::NoRecipient; }
	if (Giver == Recipient) { return EGiftResult::SamePerson; }
	if (R->Civilization.IsSet() && R->Civilization != G->Civilization
		&& !XWNetwork::HasLabel(World, FNetNode::Of(G->Civilization), TEXT("Met"), FNetNode::Of(R->Civilization)))
	{
		return EGiftResult::NotMet;
	}
	const bool bRuler = World.GetRulerOf(G->Civilization) == Giver;
	if (!Luxury.IsNone())
	{
		if (XWHoldings::GetOwnLuxury(World, Giver, Luxury) > 0) { return EGiftResult::Ok; }   // 送自己身上的（L9c 交易第二轮）
		if (!bRuler) { return EGiftResult::NotRuler; }
		const FResourceDefinition* Res = XWResources::Find(Luxury);
		const FCivilization* Civ = World.GetEntities().FindCivilization(G->Civilization);
		if (!Res || Res->Class != EResourceClass::Luxury || !Civ || Civ->ResourceStockpile.FindRef(Luxury) < 1.0f) { return EGiftResult::NoLuxury; }
		return EGiftResult::Ok;
	}
	const FItemInstance* It = World.Items.Find(Item);
	if (!It) { return EGiftResult::Nothing; }
	const FItemDef* Def = XWItems::FindDef(It->DefId);
	if (!Def || (Def->Category != XWItems::GetAppeasementCategory() && Def->Category != XWItems::GetEquipmentCategory())) { return EGiftResult::NotGiftable; }
	if (It->Where.Place == EItemPlace::Held && It->Where.Person == Giver) { return EGiftResult::Ok; }   // 自己身上带的
	if (It->Where.Place == EItemPlace::City && It->Where.City == World.GetCities().GetCapitalOf(G->Civilization)) { return bRuler ? EGiftResult::Ok : EGiftResult::NotRuler; }
	return EGiftResult::NotInVault;
}

FGiftOption PreviewGift(const FXWWorld& World, FPersonHandle Giver, FPersonHandle Recipient, FName Luxury, FItemHandle Item)
{
	FPersonNeeds Needs;
	GetNeeds(World, Recipient, Needs);
	return PreviewWith(World, Giver, Recipient, Luxury, Item, Needs);
}

EGiftResult Give(FXWWorld& World, FPersonHandle Giver, FPersonHandle Recipient, FName Luxury, FItemHandle Item)
{
	const EGiftResult Check = CanGive(World, Giver, Recipient, Luxury, Item);
	if (Check != EGiftResult::Ok) { return Check; }
	const FGiftOption Opt = PreviewGift(World, Giver, Recipient, Luxury, Item);   // 先按送之前的需求算
	const FTasteParams& P = XWParams::Get<FTasteParams>();
	const FCivilizationHandle GiverCiv = World.GetEntities().FindPerson(Giver)->Civilization;

	// 东西：奇珍送出即用掉；安抚物、装备进收礼的人身上，装备那一格空着就穿上
	if (!Luxury.IsNone())
	{
		if (XWHoldings::GetOwnLuxury(World, Giver, Luxury) > 0) { XWHoldings::AddOwnLuxury(World, Giver, Luxury, -1); }   // 先送自己身上的（L9c 交易第二轮）
		else { World.GetEntities().FindCivilization(GiverCiv)->ResourceStockpile.FindOrAdd(Luxury) -= 1.0f; }
		XWInterests::AddTaste(World, Recipient, XWInterests::Find(Luxury), P.GiftTasteGain, GiftReason);   // 收到这种奇珍，更喜欢它
	}
	else
	{
		XWItems::MoveTo(World, Item, FItemLocation::HeldBy(Recipient));
		const FEquipmentDef* Gear = XWEquipment::Find(World.Items.Find(Item)->DefId);
		const FPerson* Holder = World.GetEntities().FindPerson(Recipient);
		if (Gear && Holder && (int32)Gear->Slot < (int32)EEquipSlot::Num && !Holder->EquipSlots[(int32)Gear->Slot].IsSet()) { XWEquip::Equip(World, Recipient, Item); }
	}

	// 人：好感按好恶，负的记厌恶；补上需求另加感恩
	const FNetNode To = FNetNode::Of(Recipient), From = FNetNode::Of(Giver);
	if (Opt.Affection >= 0.0f) { XWNetwork::Add(World, To, TEXT("Affection"), From, Opt.Affection, GiftReason, From); }
	else { XWNetwork::Add(World, To, TEXT("Dislike"), From, -Opt.Affection, GiftReason, From); }
	if (Opt.bFillsNeed) { XWNetwork::Add(World, To, TEXT("Gratitude"), From, P.GiftNeedGratitude, GiftReason, From); }
	if (const FItemInstance* It = Item.IsSet() ? World.Items.Find(Item) : nullptr; It && XWItems::FindDef(It->DefId) && XWItems::FindDef(It->DefId)->Category == XWItems::GetAppeasementCategory()) { XWNetwork::AddCount(World, From, To, TEXT("GiftedAppeasement")); }   // 送过安抚物（他晋升时犹格「栽培外邦」读，L9c）

	// 送外国的头：那国对送礼的文明关系值加
	const FPerson* R = World.GetEntities().FindPerson(Recipient);
	if (R && R->Civilization.IsSet() && R->Civilization != GiverCiv && World.GetRulerOf(R->Civilization) == Recipient && Opt.Affection > 0.0f)
	{
		XWRelations::AddOpinion(World, R->Civilization, GiverCiv, EOpinionSource::GiftedUs, Opt.Affection * P.GiftOpinionScale);
	}
	return EGiftResult::Ok;
}

bool FillsNeed(const FXWWorld& World, FPersonHandle Person, FItemHandle Item)
{
	const FItemInstance* It = World.Items.Find(Item);
	if (!It) { return false; }
	FPersonNeeds Needs;
	GetNeeds(World, Person, Needs);
	return GiftFillsNeed(World, Person, *It, Needs);
}

namespace
{
	TMap<TPair<FCivilizationHandle, FItemHandle>, bool>*& NeedCache() { static TMap<TPair<FCivilizationHandle, FItemHandle>, bool>* Cache = nullptr; return Cache; }
	bool IsNeededInCivUncached(const FXWWorld& World, FCivilizationHandle Civ, FItemHandle Item);
}

FNeedCacheScope::FNeedCacheScope()
{
	if (!NeedCache()) { NeedCache() = &Cache; bOwner = true; }   // 套着开只认最外层
}

FNeedCacheScope::~FNeedCacheScope()
{
	if (bOwner) { NeedCache() = nullptr; }
}

void InvalidateNeedCache()
{
	if (NeedCache()) { NeedCache()->Reset(); }
}

bool IsNeededInCiv(const FXWWorld& World, FCivilizationHandle Civ, FItemHandle Item)
{
	if (!NeedCache()) { return IsNeededInCivUncached(World, Civ, Item); }
	const TPair<FCivilizationHandle, FItemHandle> Key(Civ, Item);
	if (const bool* Hit = NeedCache()->Find(Key)) { return *Hit; }
	const bool bNeeded = IsNeededInCivUncached(World, Civ, Item);
	NeedCache()->Add(Key, bNeeded);
	return bNeeded;
}

namespace
{
bool IsNeededInCivUncached(const FXWWorld& World, FCivilizationHandle Civ, FItemHandle Item)
{
	XW_DIAG_SCOPE("IsNeededInCiv (uncached)");   // 性能取样
	const FItemInstance* It = World.Items.Find(Item);
	const FItemDef* Def = It ? XWItems::FindDef(It->DefId) : nullptr;
	if (!Def || (Def->Category != XWItems::GetAppeasementCategory() && Def->Category != XWItems::GetEquipmentCategory())) { return false; }
	TArray<FPersonHandle> People;
	World.GetEntities().GetAllPeople(People);   // 注册表序：确定
	for (FPersonHandle H : People)
	{
		const FPerson* P = World.GetEntities().FindPerson(H);
		if (!P || P->IsMonster() || P->Civilization != Civ) { continue; }
		if (FillsNeed(World, H, Item)) { return true; }
	}
	return false;
}
}

void GetGiftOptions(const FXWWorld& World, FPersonHandle Giver, FPersonHandle Recipient, TArray<FGiftOption>& Out)
{
	Out.Reset();
	const FPerson* G = World.GetEntities().FindPerson(Giver);
	if (!G || !G->Civilization.IsSet()) { return; }
	FPersonNeeds Needs;
	GetNeeds(World, Recipient, Needs);
	const bool bRuler = World.GetRulerOf(G->Civilization) == Giver;
	if (bRuler)
	{
		const FCivilization* Civ = World.GetEntities().FindCivilization(G->Civilization);
		TArray<FName> Ids;
		if (Civ) { Civ->ResourceStockpile.GetKeys(Ids); }
		Ids.Sort(FNameLexicalLess());   // 确定性
		for (const FName& Id : Ids)
		{
			if (CanGive(World, Giver, Recipient, Id, FItemHandle()) == EGiftResult::Ok) { Out.Add(PreviewWith(World, Giver, Recipient, Id, FItemHandle(), Needs)); }
		}
	}
	TArray<FItemHandle> Items;
	XWItems::GetHeldBy(World, Giver, Items);
	if (bRuler)
	{
		TArray<FItemHandle> Stored;
		XWItems::GetStoredIn(World, World.GetCities().GetCapitalOf(G->Civilization), Stored);
		Items.Append(Stored);
	}
	for (FItemHandle H : Items)
	{
		if (CanGive(World, Giver, Recipient, NAME_None, H) == EGiftResult::Ok) { Out.Add(PreviewWith(World, Giver, Recipient, NAME_None, H, Needs)); }
	}
	Out.StableSort([](const FGiftOption& A, const FGiftOption& B) { return A.Affection > B.Affection; });
}

} // namespace XWTastes
