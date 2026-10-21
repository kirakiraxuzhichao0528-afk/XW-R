// Copyright Epic Games, Inc. All Rights Reserved.

#include "World/Serenity.h"
#include "World/Governor.h"
#include "World/Modifiers.h"
#include "Entity/LifeStage.h"
#include "World/Network.h"
#include "Core/XWData.h"
#include "World/Rituals.h"
#include "World/WorldEvents.h"
#include "World/Creeds.h"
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
	case ESerenityLevel::Serene:  return TEXT("Serene");
	case ESerenityLevel::Calm:    return TEXT("Calm");
	case ESerenityLevel::Uneasy:  return TEXT("Uneasy");
	case ESerenityLevel::Fearful: return TEXT("Fearful");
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
	case ESerenityLevel::Serene:  return XWText::Ptr(TEXT("Enum.ESerenityLevel.Serene"));
	case ESerenityLevel::Calm:    return XWText::Ptr(TEXT("Enum.ESerenityLevel.Calm"));
	case ESerenityLevel::Uneasy:  return XWText::Ptr(TEXT("Enum.ESerenityLevel.Uneasy"));
	case ESerenityLevel::Fearful: return XWText::Ptr(TEXT("Enum.ESerenityLevel.Fearful"));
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

	/** 读 `MoraleTiers.csv`（重做落地 1e-1）：七档都要有，分界线从高档到低档递减 */
	void LoadMoraleTiers(TArray<FString>& OutErrors)
	{
		static const TArray<FString> Required = { TEXT("Level"), TEXT("MinMorale"), TEXT("AllYield"), TEXT("NonFood"), TEXT("Growth"), TEXT("RogueChance"), TEXT("IdentityPerYear"), TEXT("Resist") };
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
				bOk &= XWData::ParseFloatOrZero(T, Row, T.FindColumn(TEXT("RogueChance")), R.Effect.RogueChance, OutErrors);
				bOk &= XWData::ParseFloatOrZero(T, Row, T.FindColumn(TEXT("IdentityPerYear")), R.Effect.IdentityPerYear, OutErrors);
				bOk &= XWData::ParseFloat(T, Row, T.FindColumn(TEXT("Resist")), R.Effect.Resist, OutErrors);
				if (bOk) { Out.Add(R); }
			}
		}
		Out.Sort([](const FMoraleTierRow& A, const FMoraleTierRow& B) { return A.Level < B.Level; });
		for (int32 L = 0; L < (int32)ESerenityLevel::Num; ++L)
		{
			if (!Out.IsValidIndex(L) || Out[L].Level != (ESerenityLevel)L) { OutErrors.Add(FString::Printf(TEXT("MoraleTiers.csv needs exactly one row per level (missing %s)"), GetSerenityLevelId((ESerenityLevel)L))); break; }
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
	// ⭐⭐ 风云变幻：`需求 = ⌈人口 ÷ 2⌉`，⚠️ **不送**首城那 1 点（首都除外）。
	//    ⚠️ 原版与迭起兴衰是送的 —— 别照那边的公式 `⌈人口/2 − 1⌉`。
	// ⏳ 首都的那点豁免还没做（🔗 待办）。
	return FMath::CeilToFloat(FMath::Max(0, Population) * 0.5f);
}

float GetCivilizationLuxurySerenity(FCivilizationHandle Civ, const FXWWorld& World)
{
	// ⭐ 照文明6（2026-09-27 ER-6-11c b）：本文明各城领土内、**已改良**、看得见的奇珍格，
	//    同一种只算一次、覆盖全文明。原来读的是城里存着的奇珍道具（那一类已作废）。
	const FCivilization* CivData = World.GetEntities().FindCivilization(Civ);
	if (!CivData) { return 0.0f; }

	TSet<FName> Seen;
	float Total = 0.0f;

	TArray<FCityHandle> Cities;
	World.GetCities().GetCitiesOf(Civ, Cities);

	// ⚠️ 按注册表槽位顺序遍历 —— ⭐ 确定性，不按哈希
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

			const FImprovementDef* Imp = Tile.GetWorkingImprovement().IsValid() ? XWImprovements::Find(Tile.Improvement) : nullptr;   // 被破坏的不算（d4-c）
			if (!Imp || !Imp->Improves(Res->Name)) { continue; }

			Seen.Add(Res->Name);
			Total += Res->Serenity;
		}
	}

	return Total;
}

FCitySerenity ComputeCitySerenity(FCityHandle CityHandle, const FXWWorld& World)
{
	FCitySerenity Out;

	const FCity* City = World.GetCities().Find(CityHandle);
	if (!City) { return Out; }

	Out.Required = GetRequiredSerenity(City->GetPopulation());

	// ⭐ 奢侈资源那一份是**全文明共享**的（用户定：直接覆盖全文明）
	Out.FromLuxuries = GetCivilizationLuxurySerenity(City->Civilization, World);

	// 本城建筑
	Out.FromBuildings = XWModifiers::Apply(World, FModifierTarget::OfCity(CityHandle), TEXT("Serenity"), 0.0f);   // 3d-3 起走效果骨架

	// 别的城投射过来的：建筑表的范围列 3d-3 删了（没有楼在用），以后范围加成走空间骨架的 Within 条件；FromRanged 暂时恒 0

	// ⭐ 构筑神迹（2026-09-26，ER-6-9）
	Out.FromWonders = XWWonder::GetCitySerenity(World, CityHandle);
	Out.FromCreeds = XWCreeds::GetEffect(World, City->Civilization, TEXT("CitySerenity"))   // 信条 · 安眠 / 暖屋（ER-6-11f b2）
		+ (City->bIsCapital ? XWCreeds::GetEffect(World, City->Civilization, TEXT("CapitalSerenity")) : 0.0f);
	if (const float V = XWCreeds::GetEffect(World, City->Civilization, TEXT("HolySiteSerenity")); V != 0.0f
		&& World.GetDistricts().HasDistrictTypeInCity(CityHandle, EDistrictType::HolySite))
	{
		Out.FromCreeds += V;   // 信条 · 戏台（ER-6-11g d）
	}
	if (const float V = XWCreeds::GetEffect(World, City->Civilization, TEXT("WaterCitySerenity")); V != 0.0f && World.IsCityByWater(CityHandle))
	{
		Out.FromCreeds += V;   // 信条 · 潮声（ER-6-11g d）
	}
	if (XWLandmarks::AnyTileHas(World.GetMap(), City->OwnedTiles, ELandmarkEffect::Serenity))
	{
		Out.FromLandmarks = World.LandmarkParams.SerenityBonus;   // 神迹 · 白阶泉（ER-4-5c）
	}
	if (XWRituals::GetPrayer(World, CityHandle) == EPrayerKind::Serenity)
	{
		Out.FromRituals = World.RitualParams.PrayerSerenity;   // 祈愿「安宁」（D-2b）
	}

	return Out;
}

FPersonHandle SpawnRogue(FXWWorld& World, FCityHandle CityHandle, FPersonHandle Chosen, EXWRandom Stream)
{
	const FCity* City = World.GetCities().Find(CityHandle);
	if (!City || City->Citizens.Num() <= 1) { return FPersonHandle(); }   // 城里只剩一个人就不生

	// 挑人：指定了就是他（倒戈的反抗者，1e-2c），否则站得起来、没失控、不是化身的人里心气最低的（重做落地 1h，C0-13；同分按市民数组序）—— 确定性
	auto CanGoRogue = [&World](FPersonHandle H)
	{
		const FPerson* Person = World.GetEntities().FindPerson(H);
		return Person && !Person->bRogue && !Person->IsIncapacitated() && !Person->IsAvatar() && !Person->bProtagonist && XWLifeStage::IsAdult(*Person);   // 门之钥不失控（C-1b）；未成年不失控（2c）
	};
	FPersonHandle Who;
	if (Chosen.IsSet()) { if (City->Citizens.Contains(Chosen) && CanGoRogue(Chosen)) { Who = Chosen; } }
	else
	{
		float Lowest = TNumericLimits<float>::Max();
		for (FPersonHandle Citizen : City->Citizens)
		{
			if (!CanGoRogue(Citizen)) { continue; }
			const float Morale = GetPersonMorale(World, Citizen);
			if (Morale < Lowest) { Lowest = Morale; Who = Citizen; }
		}
	}
	if (!Who.IsSet()) { return FPersonHandle(); }

	// 站哪：本城领地里能站的空地（不含市中心），按格号排后用模拟流挑一格
	const FMovementCostParams Move = World.GetMovementParamsFor(Who);
	TArray<int32> Free;
	for (int32 Tile : City->OwnedTiles)
	{
		if (Tile != City->CenterTile && XWMovement::IsStandable(World.GetMap(), Tile, Move) && World.CanStandAt(Who, Tile))
		{
			Free.Add(Tile);
		}
	}
	if (Free.Num() == 0) { return FPersonHandle(); }
	Free.Sort();
	const int32 Tile = Free[World.GetRandom(Stream).RandRange(0, Free.Num() - 1)];
	const FString CityName = City->Name;

	// 出城（同 LeaveCity：专家岗先撤，再摘市民名单）
	const FDistrictHandle Post = World.GetDistricts().GetSpecialistDistrict(Who);
	if (Post.IsSet()) { World.GetDistricts().RemoveSpecialist(Post, Who, World.GetEntities()); }
	World.GetCities().RemoveCitizen(CityHandle, Who);
	World.PlacePersonAt(Who, Tile);

	FPerson* Person = World.GetEntities().FindPerson(Who);
	Person->bRogue = true;
	UE_LOG(LogTemp, Log, TEXT("[XW] In %s, %s went rogue and appeared at tile %d"), *CityName, *Person->Name, Tile);
	{
		FWorldEvent E;   // 最近发生的事（AI b5）
		E.Kind = EWorldEventKind::RogueSpawned;
		E.Person = Who;
		E.City = CityHandle;
		E.Tile = Tile;
		XWEvents::Note(World, MoveTemp(E));
	}

	XWCombat::RogueAct(World, Who);   // 随即攻击（用户定）
	return Who;
}

int32 TickSerenityRogues(FXWWorld& World)
{
	if (!World.SerenityParams.bRogueEnabled) { return 0; }

	int32 Count = 0;
	TArray<FCityHandle> Cities;
	World.GetCities().GetAllCities(Cities);

	// 按注册表槽位顺序 —— 确定性
	for (FCityHandle CityHandle : Cities)
	{
		const float Chance = GetSerenityEffect(ComputeCityMorale(CityHandle, World).Level).RogueChance;
		if (Chance <= 0.0f) { continue; }

		// 掷一次 —— 走世界的模拟流，同种子必得同结果；一座城一回合最多一个
		if (World.GetRandom(EXWRandom::Serenity).FRand() >= Chance) { continue; }
		if (SpawnRogue(World, CityHandle).IsSet()) { ++Count; }
	}
	return Count;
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
	const float Moods = P.MoraleJoy * XWNetwork::Get(World, Me, TEXT("Joy"), Self)
		- P.MoraleGrief * XWNetwork::Get(World, Me, TEXT("Grief"), Self)
		- P.MoraleAnger * XWNetwork::Get(World, Me, TEXT("Anger"), Self)
		- P.MoraleTerror * XWNetwork::Get(World, Me, TEXT("Terror"), Self)
		- P.MoraleDespair * XWNetwork::Get(World, Me, TEXT("Despair"), Self);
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
		const FPersonHandle King = World.GetRulerOf(City->Civilization);   // 这国的头（1e-2c-4）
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
	const FPersonHandle King = World.GetRulerOf(P->Civilization);   // 这国的头（1e-2c-4）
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
	FRelationWriteOptions Options;
	Options.Reason = TEXT("Amenities");
	Options.MergeTurns = 1 << 20;
	FRelationWriteOptions IdentityOptions;   // 民心档对认同的额外加减（1e-1）
	IdentityOptions.Reason = TEXT("CityMood");
	IdentityOptions.MergeTurns = 1 << 20;
	TArray<FCityHandle> Cities;
	World.GetCities().GetAllCities(Cities);
	for (FCityHandle CityHandle : Cities)
	{
		const FCity* City = World.GetCities().Find(CityHandle);
		if (!City || City->Citizens.Num() == 0) { continue; }
		const float Joy = World.SerenityParams.JoyPerAmenityShare * ComputeCitySerenity(CityHandle, World).GetShare();
		const float Identity = GetSerenityEffect(ComputeCityMorale(CityHandle, World).Level).IdentityPerYear;   // 先按年初的民心定档，再发喜悦
		const FNetNode Civ = FNetNode::Of(City->Civilization);
		const TArray<FPersonHandle> People = City->Citizens;
		for (FPersonHandle H : People)
		{
			const FPerson* Person = World.GetEntities().FindPerson(H);
			if (!Person || Person->IsMonster()) { continue; }
			if (Joy > 0.0f) { XWNetwork::Add(World, FNetNode::Of(H), TEXT("Joy"), FNetNode::MakeSelf(), Joy, Options); }
			if (Identity != 0.0f && City->Civilization.IsSet()) { XWNetwork::Add(World, FNetNode::Of(H), TEXT("Identification"), Civ, Identity, IdentityOptions); }
		}
	}
}

} // namespace XWSerenity
