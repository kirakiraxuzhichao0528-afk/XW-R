// Copyright Epic Games, Inc. All Rights Reserved.

#include "World/Serenity.h"
#include "Core/XWParams.h"
#include "World/Governor.h"
#include "World/Interests.h"
#include "World/Holdings.h"
#include "World/Modifiers.h"
#include "Entity/LifeStage.h"
#include "World/Network.h"
#include "Core/XWData.h"
#include "World/WorldEvents.h"
#include "World/Wonders.h"
#include "World/LandmarkTypes.h"

#include "Entity/CityRegistry.h"
#include "Entity/DistrictRegistry.h"
#include "Entity/CivilizationTypes.h"
#include "Entity/EntityRegistry.h"
#include "Movement/MovementRules.h"
#include "World/Combat.h"
#include "World/ImprovementTypes.h"
#include "World/ResourceTypes.h"
#include "World/WorldMap.h"
#include "World/XWWorld.h"
#include "Core/XWText.h"

const TCHAR* GetSerenityLevelId(ESerenityLevel Level)
{
	switch (Level)
	{
	case ESerenityLevel::Peace:   return TEXT("Peace");
	case ESerenityLevel::Calm:    return TEXT("Calm");
	case ESerenityLevel::Uneasy:  return TEXT("Uneasy");
	case ESerenityLevel::Turmoil: return TEXT("Turmoil");
	case ESerenityLevel::Frenzy:  return TEXT("Frenzy");
	default:                      return TEXT("Unknown");
	}
}

const TCHAR* GetSerenityLevelName(ESerenityLevel Level)
{
	switch (Level)
	{
	case ESerenityLevel::Peace:   return XWText::Ptr(TEXT("Enum.ESerenityLevel.Peace"));
	case ESerenityLevel::Calm:    return XWText::Ptr(TEXT("Enum.ESerenityLevel.Calm"));
	case ESerenityLevel::Uneasy:  return XWText::Ptr(TEXT("Enum.ESerenityLevel.Uneasy"));
	case ESerenityLevel::Turmoil: return XWText::Ptr(TEXT("Enum.ESerenityLevel.Turmoil"));
	case ESerenityLevel::Frenzy:  return XWText::Ptr(TEXT("Enum.ESerenityLevel.Frenzy"));
	default:                      return XWText::Ptr(TEXT("Enum.ESerenityLevel.Default"));
	}
}

namespace
{
	/** `MoraleTiers.csv` 的一行（按档位顺序） */
	struct FMoraleTierRow
	{
		ESerenityLevel Level = ESerenityLevel::Calm;
		float MinMorale = 0.0f;
		FSerenityEffect Effect;
	};

	TArray<FMoraleTierRow>& MoraleTiers() { static TArray<FMoraleTierRow> T; return T; }
	bool& MoraleTiersLoaded() { static bool b = false; return b; }

	/** 读 `MoraleTiers.csv`：五档都要有，分界线从高档到低档递减 */
	void LoadMoraleTiers(TArray<FString>& OutErrors)
	{
		static const TArray<FString> Required = { TEXT("Level"), TEXT("MinMorale"), TEXT("AllYield"), TEXT("NonFood"), TEXT("Growth"), TEXT("IdentityPerYear"), TEXT("Resist") };
		FXWCsvTable T;
		TArray<FMoraleTierRow> Out;
		MoraleTiersLoaded() = true;
		if (XWData::LoadCsv(TEXT("MoraleTiers.csv"), Required, T, OutErrors))
		{
			for (int32 Row = 0; Row < T.Rows.Num(); ++Row)
			{
				FMoraleTierRow R;
				if (!XWData::ParseEnumCell(T, Row, TEXT("Level"), &GetSerenityLevelId, R.Level, OutErrors)) { continue; }
				bool bOk = XWData::ParseFloat(T, Row, T.FindColumn(TEXT("MinMorale")), R.MinMorale, OutErrors);
				bOk &= XWData::ParseFloat(T, Row, T.FindColumn(TEXT("AllYield")), R.Effect.AllYieldMultiplier, OutErrors);
				bOk &= XWData::ParseFloat(T, Row, T.FindColumn(TEXT("NonFood")), R.Effect.NonFoodMultiplier, OutErrors);
				bOk &= XWData::ParseFloat(T, Row, T.FindColumn(TEXT("Growth")), R.Effect.GrowthMultiplier, OutErrors);
				bOk &= XWData::ParseFloatOrZero(T, Row, T.FindColumn(TEXT("IdentityPerYear")), R.Effect.IdentityPerYear, OutErrors);
				bOk &= XWData::ParseFloat(T, Row, T.FindColumn(TEXT("Resist")), R.Effect.Resist, OutErrors);
				if (bOk) { Out.Add(R); }
			}
		}
		Out.Sort([](const FMoraleTierRow& A, const FMoraleTierRow& B) { return A.Level < B.Level; });
		for (int32 L = 0; L < static_cast<int32>(ESerenityLevel::Num); ++L)
		{
			if (!Out.IsValidIndex(L) || Out[L].Level != static_cast<ESerenityLevel>(L)) { OutErrors.Add(FString::Printf(TEXT("MoraleTiers.csv needs exactly one row per level (missing %s)"), GetSerenityLevelId(static_cast<ESerenityLevel>(L)))); break; }
			if (L > 0 && Out[L].MinMorale >= Out[L - 1].MinMorale) { OutErrors.Add(TEXT("MoraleTiers.csv MinMorale must decrease from Peace to Frenzy")); }
		}
		MoraleTiers() = MoveTemp(Out);
	}

	const TArray<FMoraleTierRow>& GetMoraleTiers()
	{
		if (!MoraleTiersLoaded())
		{
			TArray<FString> Errors;
			LoadMoraleTiers(Errors);
			XWData::LogErrors(TEXT("MoraleTiers"), Errors);
		}
		return MoraleTiers();
	}

	FXWDataTableRegistrar GMoraleTiers(TEXT("MoraleTiers"), [](TArray<FString>& OutErrors) { LoadMoraleTiers(OutErrors); });
}

FSerenityEffect GetSerenityEffect(ESerenityLevel Level)
{
	for (const FMoraleTierRow& Row : GetMoraleTiers())
	{
		if (Row.Level == Level) { return Row.Effect; }
	}
	return FSerenityEffect();
}

namespace XWSerenity
{

float GetRequiredSerenity(int32 Population)
{
	// 风云变幻：`需求 = ⌈人口 ÷ 2⌉`，**不送**首城那 1 点（首都除外）。
	//    ⚠️ 原版与迭起兴衰是送的 —— 别照那边的公式 `⌈人口/2 − 1⌉`。
	// 首都的那点豁免还没做（待办）。
	return FMath::CeilToFloat(FMath::Max(0, Population) * 0.5f);
}

void GetCivilizationLuxuries(FCivilizationHandle Civ, const FXWWorld& World, TSet<FName>& Seen)
{
	// 照文明6：本文明各城领土内、**已改良**、看得见的奇珍格，
	//    同一种只算一次、覆盖全文明。
	const FCivilization* CivData = World.GetEntities().FindCivilization(Civ);
	if (!CivData) { return; }

	TArray<FCityHandle> Cities;
	World.GetCities().GetCitiesOf(Civ, Cities);

	// ⚠️ 按注册表槽位顺序遍历 —— 确定性，不按哈希
	for (FCityHandle CityHandle : Cities)
	{
		const FCity* City = World.GetCities().Find(CityHandle);
		if (!City) { continue; }

		for (int32 TileIndex : City->OwnedTiles)
		{
			const FTile& Tile = World.GetMap().GetTile(TileIndex);
			if (!Tile.Resource.IsValid()) { continue; }

			const FResourceDefinition* Res = XWResources::Find(Tile.Resource);
			if (!Res || Res->Class != EResourceClass::Luxury || Seen.Contains(Res->Name)) { continue; }
			if (!XWResources::IsVisibleTo(*Res, &CivData->Progress)) { continue; }

			const FImprovementDef* Imp = Tile.GetWorkingImprovement().IsValid() ? XWImprovements::Find(Tile.Improvement) : nullptr;   // 被破坏的不算
			if (!Imp || !Imp->Improves(Res->Name)) { continue; }

			Seen.Add(Res->Name);
		}
	}

	// 国库里至少一份的也算（国里有 1 份就算全国各城都有那一种）：交易、拍卖买来的奇珍才有用；按资源表顺序
	for (const FResourceDefinition& Res : XWResources::GetAll())
	{
		if (Res.Class != EResourceClass::Luxury || Seen.Contains(Res.Name) || CivData->GetStockpile(Res.Name) < 1.0f) { continue; }
		if (!XWResources::IsVisibleTo(Res, &CivData->Progress)) { continue; }
		Seen.Add(Res.Name);
	}

}

FCitySerenity ComputeCitySerenity(FCityHandle CityHandle, const FXWWorld& World)
{
	FCitySerenity Out;

	const FCity* City = World.GetCities().Find(CityHandle);
	if (!City) { return Out; }

	Out.Required = GetRequiredSerenity(City->GetPopulation());

	// 奇珍不在这里：按人算（本国有的 ∪ 身上有的，每种一次，见 TickYear）

	// 本城建筑、神迹（白阶泉等，神迹表 Modifiers 列）都走效果骨架；范围加成以后走空间骨架的 Within 条件，也算在这一份里
	Out.FromBuildings = XWModifiers::Apply(World, FModifierTarget::OfCity(CityHandle), TEXT("Serenity"), 0.0f);   // 效果骨架：建筑、教义、神迹

	return Out;
}

ESerenityLevel GetMoraleLevel(float Morale)
{
	for (const FMoraleTierRow& Row : GetMoraleTiers())   // 高档在前
	{
		if (Morale >= Row.MinMorale) { return Row.Level; }
	}
	return ESerenityLevel::Frenzy;
}

float GetCitizenMorale(const FXWWorld& World, FPersonHandle Person, FCivilizationHandle Civ, FPersonHandle King, FPersonHandle Governor, float* OutStances, float* OutMoods)
{
	const FSerenityParams& P = World.SerenityParams;
	const FNetNode Me = FNetNode::Of(Person), Self = FNetNode::MakeSelf();
	// 还没有这一项（立场每年才写，刚出生、刚换君主时还没有）就按支点算：不加不减
	auto StanceOr = [&World, Me](const TCHAR* Kind, FNetNode Target, float Pivot)
	{
		const FRelationTie* Tie = XWNetwork::FindTie(World, Me, Target);
		const FName K(Kind);
		return Tie && Tie->Values.ContainsByPredicate([K](const FRelationValue& V) { return V.Kind == K; }) ? Tie->Get(K) : Pivot;
	};
	float Stances = 0.0f;
	if (Civ.IsSet()) { Stances += P.MoraleIdentity * (StanceOr(TEXT("Identification"), FNetNode::Of(Civ), P.MoraleIdentityPivot) - P.MoraleIdentityPivot); }
	if (King.IsSet() && King != Person) { Stances += P.MoraleLoyaltyKing * (StanceOr(TEXT("Loyalty"), FNetNode::Of(King), P.MoraleLoyaltyPivot) - P.MoraleLoyaltyPivot); }
	if (Governor.IsSet() && Governor != Person && Governor != King) { Stances += P.MoraleLoyaltyGovernor * (StanceOr(TEXT("Loyalty"), FNetNode::Of(Governor), P.MoraleLoyaltyPivot) - P.MoraleLoyaltyPivot); }
	const float Moods = (P.MoraleJoy * XWNetwork::Get(World, Me, TEXT("Joy"), Self)
		- P.MoraleGrief * XWNetwork::Get(World, Me, TEXT("Grief"), Self)
		- P.MoraleAnger * XWNetwork::Get(World, Me, TEXT("Anger"), Self)
		- P.MoraleTerror * XWNetwork::Get(World, Me, TEXT("Terror"), Self)
		- P.MoraleDespair * XWNetwork::Get(World, Me, TEXT("Despair"), Self));
	if (OutStances) { *OutStances = Stances; }
	if (OutMoods) { *OutMoods = Moods; }
	return FMath::Clamp(P.MoraleBase + Stances + Moods, 0.0f, 100.0f);
}

FCityMorale ComputeCityMorale(FCityHandle CityHandle, const FXWWorld& World)
{
	FCityMorale Out;
	Out.Value = World.SerenityParams.MoraleBase;
	const FCity* City = World.GetCities().Find(CityHandle);
	if (City)
	{
		const FPersonHandle King = World.GetRulerOf(City->Civilization);   // 这国的头
		float Sum = 0.0f, Stances = 0.0f, Moods = 0.0f;
		for (FPersonHandle H : City->Citizens)
		{
			const FPerson* Person = World.GetEntities().FindPerson(H);
			if (!Person || Person->IsMonster()) { continue; }
			float S = 0.0f, M = 0.0f;
			Sum += GetCitizenMorale(World, H, City->Civilization, King, XWGovernor::GetGovernor(World, *City), &S, &M);
			Stances += S;
			Moods += M;
			++Out.Citizens;
		}
		if (Out.Citizens > 0)
		{
			Out.Value = Sum / Out.Citizens;
			Out.FromStances = Stances / Out.Citizens;
			Out.FromMoods = Moods / Out.Citizens;
		}
	}
	Out.Level = Out.Citizens > 0 ? GetMoraleLevel(Out.Value) : ESerenityLevel::Calm;
	return Out;
}

float GetPersonMorale(const FXWWorld& World, FPersonHandle Person)
{
	const FPerson* P = World.GetEntities().FindPerson(Person);
	if (!P || !P->Civilization.IsSet()) { return World.SerenityParams.MoraleBase; }
	const FPersonHandle King = World.GetRulerOf(P->Civilization);   // 这国的头
	const FCity* City = World.GetCities().Find(World.GetCities().GetCityOf(Person));
	const FPersonHandle Governor = City && City->Civilization == P->Civilization ? XWGovernor::GetGovernor(World, *City) : FPersonHandle();
	return GetCitizenMorale(World, Person, P->Civilization, King, Governor);
}

float GetResist(const FXWWorld& World, FPersonHandle Person)
{
	return GetSerenityEffect(GetMoraleLevel(GetPersonMorale(World, Person))).Resist;
}

void TickYear(FXWWorld& World)
{
	// 设施与奇珍的喜悦是同一条事由 Amenities：
	//   设施：JoyPerAmenityShare × 份额（建筑等来源 ÷ ⌈人口 ÷ 2⌉）
	//   奇珍：本国有的 ∪ 自己身上有的，每种算一次：+ LuxuryJoyBase，喜欢的再 + Like、最爱的再 + Love，奇珍这一项最多 LuxuryJoyMax
	FRelationWriteOptions Options;
	Options.Reason = TEXT("Amenities");
	Options.MergeTurns = 1 << 20;
	FRelationWriteOptions IdentityOptions;   // 民心档对认同的额外加减
	IdentityOptions.Reason = TEXT("CityMood");
	IdentityOptions.MergeTurns = 1 << 20;
	const FTasteParams& Tp = XWParams::Get<FTasteParams>();
	auto LuxuryIndex = [](FName Id)
	{
		const int32 Index = XWInterests::Find(Id);
		const FInterestDef* Def = XWInterests::Get(Index);
		return Def && Def->Category == EInterestCategory::Luxury ? Index : INDEX_NONE;
	};
	TMap<FPersonHandle, TArray<int32>> Held;   // 个人身上的奇珍（兴趣行号；一年一次，登记序）
	for (const FPersonalLuxury& L : XWHoldings::GetAllOwnLuxuries(World))
	{
		const int32 Index = L.Units > 0 ? LuxuryIndex(L.Resource) : INDEX_NONE;
		if (Index != INDEX_NONE) { Held.FindOrAdd(L.Person).AddUnique(Index); }
	}
	TMap<FCivilizationHandle, TArray<int32>> OwnedByCiv;   // 本国有的奇珍（兴趣行号）：领土里改良好的，或国库里至少一份
	TArray<FCityHandle> Cities;
	World.GetCities().GetAllCities(Cities);
	TArray<int32> Kinds;
	for (FCityHandle CityHandle : Cities)
	{
		const FCity* City = World.GetCities().Find(CityHandle);
		if (!City || City->Citizens.Num() == 0) { continue; }
		const float AmenityJoy = World.SerenityParams.JoyPerAmenityShare * ComputeCitySerenity(CityHandle, World).GetShare();
		const float Identity = GetSerenityEffect(ComputeCityMorale(CityHandle, World).Level).IdentityPerYear;   // 先按年初的民心定档，再发喜悦
		const FNetNode Civ = FNetNode::Of(City->Civilization);
		if (!OwnedByCiv.Contains(City->Civilization))
		{
			TSet<FName> Have;
			GetCivilizationLuxuries(City->Civilization, World, Have);
			TArray<int32>& Owned = OwnedByCiv.Add(City->Civilization);
			for (const FName& Id : Have)
			{
				const int32 Index = LuxuryIndex(Id);
				if (Index != INDEX_NONE) { Owned.Add(Index); }
			}
			Owned.Sort();   // 确定性
		}
		const TArray<int32>& Owned = OwnedByCiv.FindChecked(City->Civilization);
		const TArray<FPersonHandle> People = City->Citizens;
		for (FPersonHandle H : People)
		{
			const FPerson* Person = World.GetEntities().FindPerson(H);
			if (!Person || Person->IsMonster()) { continue; }
			Kinds = Owned;
			if (const TArray<int32>* Mine = Held.Find(H)) { for (int32 Index : *Mine) { Kinds.AddUnique(Index); } }
			float Luxury = 0.0f;
			for (int32 Index : Kinds)
			{
				const ETasteTier Tier = XWInterests::GetTasteTier(XWInterests::GetTaste(World, H, Index));
				Luxury += Tp.LuxuryJoyBase + (Tier == ETasteTier::Love ? Tp.LuxuryJoyLove : Tier == ETasteTier::Like ? Tp.LuxuryJoyLike : 0.0f);
			}
			const float Joy = FMath::Max(0.0f, AmenityJoy) + FMath::Min(Luxury, Tp.LuxuryJoyMax);
			if (Joy > 0.0f) { XWNetwork::Add(World, FNetNode::Of(H), TEXT("Joy"), FNetNode::MakeSelf(), Joy, Options); }
			if (Identity != 0.0f && City->Civilization.IsSet()) { XWNetwork::Add(World, FNetNode::Of(H), TEXT("Identification"), Civ, Identity, IdentityOptions); }
		}
	}
}

} // namespace XWSerenity
