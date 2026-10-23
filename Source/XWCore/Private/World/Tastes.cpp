// Copyright Epic Games, Inc. All Rights Reserved.

#include "World/Tastes.h"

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

	/** 首都库里能顶上的安抚物：品级在 Min ~ Max；每件按 Attributes 依次对首项属性（Num = 不限）；bDistinctKinds = 种类各不相同（晋升） */
	int32 CountMissing(const FXWWorld& World, FCityHandle Capital, EAppeasementTier Min, EAppeasementTier Max, const TArray<EAttribute>& Attributes, bool bDistinctKinds,
		TFunctionRef<bool(FName Kind)> KindOk)
	{
		TArray<FItemHandle> Stored;
		if (Capital.IsSet()) { XWItems::GetStoredIn(World, Capital, Stored); }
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
	const FCityHandle Capital = Civ ? World.GetCities().GetCapitalOf(P->Civilization) : FCityHandle();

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

	// 晋升缺的安抚物：照晋升检查（件数、品级正好或高一档、首项属性是本途径的主属性、种类各不相同、在首都库里）
	const FName Pathway = World.GetPathwayOf(Person);
	const FSequencePromotionDef* Cost = XWSequencePromotion::FindFor(P->Rank);
	if (!Pathway.IsNone() && Cost && (int32)P->Rank < (int32)ESequenceRank::Angel)
	{
		FAppeasementNeed& N = Out.Promotion;
		N.MinTier = Cost->Tier;
		N.MaxTier = (EAppeasementTier)FMath::Min((int32)Cost->Tier + 1, (int32)EAppeasementTier::Mythic);
		TArray<EAttribute> Primary;
		XWSequence::GetPathwayPrimaryAttributes(Pathway, Primary);
		N.Attributes.Init(EAttribute::Num, Cost->Count);
		if (Primary.Num() == 1) { N.Attributes.Init(Primary[0], Cost->Count); }
		N.Missing = CountMissing(World, Capital, N.MinTier, N.MaxTier, N.Attributes, true, [Pathway](FName Kind) { return XWSequence::FitsPathway(Pathway, Kind); });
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
		N.Missing = CountMissing(World, Capital, N.MinTier, N.MaxTier, N.Attributes, false, [](FName) { return true; });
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
