// Copyright Epic Games, Inc. All Rights Reserved.

#include "World/Oracles.h"

#include "Core/XWData.h"
#include "Entity/CityRegistry.h"
#include "Entity/EntityRegistry.h"
#include "Entity/GodRegistry.h"
#include "Progress/CivilizationProgress.h"
#include "Progress/ProgressTree.h"
#include "Vision/CivilizationKnowledge.h"
#include "World/Chronicle.h"
#include "World/Monsters.h"
#include "World/Diplomacy.h"
#include "World/Commands.h"
#include "World/Decrees.h"
#include "World/XWWorld.h"
#include "Core/XWText.h"

const TCHAR* GetOracleThemeName(EOracleTheme Theme)
{
	switch (Theme)
	{
	case EOracleTheme::Tutorial:  return XWText::Ptr(TEXT("Enum.EOracleTheme.Tutorial"));
	case EOracleTheme::Restraint: return XWText::Ptr(TEXT("Enum.EOracleTheme.Restraint"));
	case EOracleTheme::Crusade:   return XWText::Ptr(TEXT("Enum.EOracleTheme.Crusade"));
	case EOracleTheme::Purge:     return XWText::Ptr(TEXT("Enum.EOracleTheme.Purge"));
	default:                      return XWText::Ptr(TEXT("Enum.EOracleTheme.Default"));
	}
}

/** 英文 Id（日语版 T-1a）：数据表、JSON 里认这个；显示名用 GetOracleThemeName */
const TCHAR* GetOracleThemeId(EOracleTheme Value)
{
	switch (Value)
	{
	case EOracleTheme::Tutorial: return TEXT("Tutorial");
	case EOracleTheme::Restraint: return TEXT("Restraint");
	case EOracleTheme::Crusade: return TEXT("Crusade");
	case EOracleTheme::Purge: return TEXT("Purge");
	default: return TEXT("?");
	}
}

const TCHAR* GetOracleRequirementName(EOracleRequirement Requirement)
{
	switch (Requirement)
	{
	case EOracleRequirement::OfferAppeasement:    return XWText::Ptr(TEXT("Enum.EOracleRequirement.OfferAppeasement"));
	case EOracleRequirement::SacrificeMonster:    return XWText::Ptr(TEXT("Enum.EOracleRequirement.SacrificeMonster"));
	case EOracleRequirement::SacrificeOwn:        return XWText::Ptr(TEXT("Enum.EOracleRequirement.SacrificeOwn"));
	case EOracleRequirement::SacrificeNestMother: return XWText::Ptr(TEXT("Enum.EOracleRequirement.SacrificeNestMother"));
	case EOracleRequirement::SacrificeHeretic:    return XWText::Ptr(TEXT("Enum.EOracleRequirement.SacrificeHeretic"));
	default:                                      return XWText::Ptr(TEXT("Enum.EOracleRequirement.Default"));
	}
}

/** 英文 Id（日语版 T-1a）：数据表、JSON 里认这个；显示名用 GetOracleRequirementName */
const TCHAR* GetOracleRequirementId(EOracleRequirement Value)
{
	switch (Value)
	{
	case EOracleRequirement::OfferAppeasement: return TEXT("OfferAppeasement");
	case EOracleRequirement::SacrificeMonster: return TEXT("SacrificeMonster");
	case EOracleRequirement::SacrificeOwn: return TEXT("SacrificeOwn");
	case EOracleRequirement::SacrificeNestMother: return TEXT("SacrificeNestMother");
	case EOracleRequirement::SacrificeHeretic: return TEXT("SacrificeHeretic");
	default: return TEXT("?");
	}
}

const TCHAR* GetOracleRewardName(EOracleReward Reward)
{
	switch (Reward)
	{
	case EOracleReward::TreasuryDivinity:     return XWText::Ptr(TEXT("Enum.EOracleReward.TreasuryDivinity"));
	case EOracleReward::ResearchPush:         return XWText::Ptr(TEXT("Enum.EOracleReward.ResearchPush"));
	case EOracleReward::AdamChild:            return XWText::Ptr(TEXT("Enum.EOracleReward.AdamChild"));
	case EOracleReward::ProtagonistCooldowns: return XWText::Ptr(TEXT("Enum.EOracleReward.ProtagonistCooldowns"));
	default:                                  return XWText::Ptr(TEXT("Enum.EOracleReward.Default"));
	}
}

/** 英文 Id（日语版 T-1a）：数据表、JSON 里认这个；显示名用 GetOracleRewardName */
const TCHAR* GetOracleRewardId(EOracleReward Value)
{
	switch (Value)
	{
	case EOracleReward::TreasuryDivinity: return TEXT("TreasuryDivinity");
	case EOracleReward::ResearchPush: return TEXT("ResearchPush");
	case EOracleReward::AdamChild: return TEXT("AdamChild");
	case EOracleReward::ProtagonistCooldowns: return TEXT("ProtagonistCooldowns");
	default: return TEXT("?");
	}
}

namespace XWOracles
{

namespace
{
	const TCHAR* CardFile = TEXT("Oracles.csv");
	const TCHAR* GodFile = TEXT("OracleGods.csv");

	TArray<FOracleDef>& Cards() { static TArray<FOracleDef> Table; return Table; }
	bool& CardsLoaded() { static bool b = false; return b; }
	/** 途径 → 各主题系数（`EOracleTheme` 下标） */
	TMap<FName, TArray<float>>& GodTable() { static TMap<FName, TArray<float>> Table; return Table; }
	bool& GodsLoaded() { static bool b = false; return b; }

	/** 奖励一格：「国库神性 20|在研推进 0.25|主角冷却清零」 */
	void ParseRewards(const FXWCsvTable& T, int32 Row, const TCHAR* Column, TArray<FOracleRewardLine>& Out, TArray<FString>& OutErrors)
	{
		TArray<FString> Items;
		XWData::SplitList(T.Get(Row, T.FindColumn(Column)), Items);
		for (const FString& Item : Items)
		{
			FString Name = Item.TrimStartAndEnd(), Value;
			Item.TrimStartAndEnd().Split(TEXT(" "), &Name, &Value);
			if (Name.IsEmpty()) { Name = Item.TrimStartAndEnd(); }
			FOracleRewardLine Line;
			if (!XWData::FindEnumByName(Name.TrimStartAndEnd(), &GetOracleRewardId, Line.Kind)) { OutErrors.Add(T.Where(Row, Column) + TEXT(" unknown reward: ") + Name); continue; }
			Line.Amount = Value.IsEmpty() ? 1.0f : FCString::Atof(*Value.TrimStartAndEnd());
			Out.Add(Line);
		}
	}

	void LoadCards(TArray<FString>& OutErrors)
	{
		static const TArray<FString> Required = { TEXT("Id"), TEXT("Theme"), TEXT("Requirement"), TEXT("Ritual"), TEXT("Count"),
			TEXT("Deadline"), TEXT("Rewards"), TEXT("Weight"), TEXT("Gods"), TEXT("Tutorial") };
		TArray<FOracleDef> Out;
		FXWCsvTable T;
		XWData::LoadCsv(CardFile, Required, T, OutErrors);
		for (int32 Row = 0; Row < T.Rows.Num(); ++Row)
		{
			const int32 Before = OutErrors.Num();
			FOracleDef D;
			D.Id = XWData::ParseIdCell(T, Row, TEXT("Id"));
			D.Name = XWData::Text(TEXT("Oracles"), D.Id.ToString(), TEXT("Name"), &OutErrors);
			XWData::ParseEnumCell(T, Row, TEXT("Theme"), &GetOracleThemeId, D.Theme, OutErrors);
			XWData::ParseEnumCell(T, Row, TEXT("Requirement"), &GetOracleRequirementId, D.Requirement, OutErrors);
			const FString Ritual = T.Get(Row, T.FindColumn(TEXT("Ritual"))).TrimStartAndEnd();
			D.Ritual = Ritual.IsEmpty() || Ritual == TEXT("Any") ? NAME_None : FName(*Ritual);
			XWData::ParseInt(T, Row, T.FindColumn(TEXT("Count")), D.Count, OutErrors);
			XWData::ParseInt(T, Row, T.FindColumn(TEXT("Deadline")), D.Deadline, OutErrors);
			ParseRewards(T, Row, TEXT("Rewards"), D.Rewards, OutErrors);
			XWData::ParseFloat(T, Row, T.FindColumn(TEXT("Weight")), D.Weight, OutErrors);
			XWData::ParseIdList(T, Row, TEXT("Gods"), D.Gods);
			XWData::ParseIntOrZero(T, Row, T.FindColumn(TEXT("Tutorial")), D.TutorialOrder, OutErrors);
			D.Words = XWData::Text(TEXT("Oracles"), D.Id.ToString(), TEXT("Words"));
			if (OutErrors.Num() != Before) { continue; }
			if (D.Id.IsNone() || D.Name.IsEmpty()) { OutErrors.Add(T.Where(Row) + TEXT(" missing Id or Name")); continue; }
			if (D.Count < 1 || D.Deadline < 1) { OutErrors.Add(T.Where(Row) + TEXT(" Count and Deadline must be >= 1")); continue; }
			if (!D.Ritual.IsNone() && !XWRituals::Find(D.Ritual)) { OutErrors.Add(T.Where(Row, TEXT("Ritual")) + TEXT(" no such ritual: ") + D.Ritual.ToString()); continue; }
			if ((D.Theme == EOracleTheme::Tutorial) != (D.TutorialOrder > 0)) { OutErrors.Add(T.Where(Row, TEXT("Tutorial")) + TEXT(" Tutorial cards need their order number, other cards 0")); continue; }
			Out.Add(MoveTemp(D));
		}
		Cards() = MoveTemp(Out);
		CardsLoaded() = true;
	}

	void LoadGods(TArray<FString>& OutErrors)
	{
		TArray<FString> Required = { TEXT("God") };
		for (int32 I = 1; I < (int32)EOracleTheme::Num; ++I) { Required.Add(GetOracleThemeId((EOracleTheme)I)); }   // 引导不按性格
		TMap<FName, TArray<float>> Out;
		FXWCsvTable T;
		XWData::LoadCsv(GodFile, Required, T, OutErrors);
		for (int32 Row = 0; Row < T.Rows.Num(); ++Row)
		{
			const FName God = XWData::ParseIdCell(T, Row, TEXT("God"));
			if (God.IsNone()) { OutErrors.Add(T.Where(Row, TEXT("God")) + TEXT(" missing pathway Id")); continue; }
			TArray<float> Values;
			Values.Init(1.0f, (int32)EOracleTheme::Num);
			bool bOk = true;
			for (int32 I = 1; I < (int32)EOracleTheme::Num; ++I) { bOk &= XWData::ParseFloat(T, Row, T.FindColumn(GetOracleThemeId((EOracleTheme)I)), Values[I], OutErrors); }
			if (bOk) { Out.Add(God, Values); }
		}
		GodTable() = MoveTemp(Out);
		GodsLoaded() = true;
	}

	FXWDataTableRegistrar GCards(TEXT("Oracles"), [](TArray<FString>& OutErrors) { LoadCards(OutErrors); });
	FXWTextRefreshRegistrar GCardText([]() { for (FOracleDef& D : Cards()) { D.Name = XWData::Text(TEXT("Oracles"), D.Id.ToString(), TEXT("Name")); D.Words = XWData::Text(TEXT("Oracles"), D.Id.ToString(), TEXT("Words")); } });   // 切语言时重填显示文字（日语版 T-7）
	FXWDataTableRegistrar GGods(TEXT("OracleGods"), [](TArray<FString>& OutErrors) { LoadGods(OutErrors); });

	FOracleHand& HandOf(FXWWorld& World, FCivilizationHandle Civ)
	{
		FOracleHand& Hand = World.OracleHands.FindOrAdd(Civ);
		if (Hand.LastDrawn.Num() != (int32)EOracleTheme::Num) { Hand.LastDrawn.Init(INDEX_NONE, (int32)EOracleTheme::Num); }
		if (Hand.NextDealTurn == INDEX_NONE) { Hand.NextDealTurn = World.OracleParams.FirstTurn; }
		return Hand;
	}

	FString GodNameOf(const FXWWorld& World, FCivilizationHandle Civ)
	{
		const FGod* God = World.GetGods().Find(World.FindGodOf(Civ));
		return God ? God->Name : XWText::Str(TEXT("Oracle.God"));
	}

	int32 NearestOwnCityDistance(const FXWWorld& World, FCivilizationHandle Civ, int32 Tile, FCityHandle* OutCity = nullptr)
	{
		TArray<FCityHandle> Cities;
		World.GetCities().GetCitiesOf(Civ, Cities);
		int32 Best = MAX_int32;
		for (FCityHandle H : Cities)
		{
			const FCity* City = World.GetCities().Find(H);
			const int32 D = City ? World.GetGrid().GetDistance(City->CenterTile, Tile) : MAX_int32;
			if (D < Best) { Best = D; if (OutCity) { *OutCity = H; } }
		}
		return Best;
	}

	/** 编年史：神谕降下 / 完成 / 到期（犹格文明的会弹布告） */
	void Note(FXWWorld& World, EChronicleKind Kind, FCivilizationHandle Civ, const FOracleDef& Def, const FString& Other, int32 Count)
	{
		FChronicleEntry Entry;
		Entry.Kind = Kind;
		Entry.Civ = Civ;
		Entry.God = World.FindGodOf(Civ);
		Entry.SubjectName = GodNameOf(World, Civ);
		Entry.OtherName = Other;
		Entry.Id = Def.Id;
		Entry.Count = Count;
		XWChronicle::Note(World, MoveTemp(Entry));
	}

	void GiveRewards(FXWWorld& World, FCivilizationHandle CivHandle, const FOracleDef& Def, FString& OutText)
	{
		FCivilization* Civ = World.GetEntities().FindCivilization(CivHandle);
		if (!Civ) { return; }
		const bool bPlayer = World.IsPlayerControlled(CivHandle);
		const float Mult = 1.0f + XWDecrees::GetEffect(World, CivHandle, TEXT("OracleRewardPercent")) / 100.0f;   // 神令 · 神谕宽限（E-3a）
		TArray<FString> Parts;
		for (const FOracleRewardLine& R : Def.Rewards)
		{
			switch (R.Kind)
			{
			case EOracleReward::TreasuryDivinity:
				Civ->Treasury.Values[(int32)EYieldType::Divinity] += R.Amount * Mult;
				Parts.Add(XWText::Fmt(TEXT("Oracle.RewardDivinity"), TEXT("Amount"), XWText::Num(R.Amount * Mult)));
				break;
			case EOracleReward::ResearchPush:
			{
				const FProgressTreeSet& Trees = World.GetTrees();
				for (int32 Tree = 0; Tree < (int32)EProgressTree::Num; ++Tree)
				{
					const FName Node = Civ->Progress.GetCurrentResearch((EProgressTree)Tree);
					const FProgressNode* Def2 = Node.IsNone() ? nullptr : Trees.FindNode(Node);
					if (!Def2) { continue; }
					const float Cost = XWProgress::GetEffectiveCost(*Def2, Civ->Progress, World.ProgressParams, World.GetWorldEra());
					float& Invested = Civ->Progress.Invested.FindOrAdd(Node);
					Invested = FMath::Min(Cost, Invested + Cost * R.Amount * Mult);   // 推满了等下一次投燃料时研完
				}
				Parts.Add(XWText::Fmt(TEXT("Oracle.RewardResearch"), TEXT("Percent"), XWText::Num(R.Amount * Mult * 100.0f)));
				break;
			}
			case EOracleReward::AdamChild:
				if (bPlayer) { World.AdamOffers += FMath::RoundToInt(R.Amount); Parts.Add(XWText::Fmt(TEXT("Oracle.RewardAdam"), TEXT("Count"), XWText::Int(FMath::RoundToInt(R.Amount)))); }
				break;
			case EOracleReward::ProtagonistCooldowns:
				if (bPlayer) { World.ProtagonistCooldowns.Empty(); Parts.Add(XWText::Str(TEXT("Oracle.RewardCooldowns"))); }
				break;
			default:
				break;
			}
		}
		OutText = FString::Join(Parts, *XWText::Str(TEXT("Common.ListSep")));
	}

	bool Matches(const FXWWorld& World, const FOracleDef& Def, const FOracleOffering& O)
	{
		if (!Def.Ritual.IsNone() && Def.Ritual != O.Ritual) { return false; }
		switch (Def.Requirement)
		{
		case EOracleRequirement::OfferAppeasement:    return O.Kind == ERitualVictim::Appeasement;
		case EOracleRequirement::SacrificeMonster:    return O.Kind == ERitualVictim::DownedMonster;
		case EOracleRequirement::SacrificeOwn:        return O.Kind == ERitualVictim::OwnPerson;
		case EOracleRequirement::SacrificeNestMother: return O.Kind == ERitualVictim::DownedMonster && O.bNestMother;
		case EOracleRequirement::SacrificeHeretic:    return O.VictimGod.IsSet() && O.VictimGod != World.FindGodOf(O.Civ);
		default:                                      return false;
		}
	}

	FRandomStream RandFor(FCivilizationHandle Civ, int32 Turn, int32 Salt)
	{
		return FRandomStream(HashCombine(HashCombine(HashCombine(GetTypeHash(Civ.Index), GetTypeHash(Civ.Generation)), GetTypeHash(Turn)), GetTypeHash(Salt)));
	}

	/**
	 * 反噬（D-3c）：背离次数 1 只警告；之后等级 = 背离次数 − 1（封顶 `MaxLevel`），按到期那张牌的主题罚。
	 * 节制：人口最超的城死人（王、主角不算）；讨伐：附近巢穴多刷怪去袭击；清洗：异教徒最多的城有人改信那位异神
	 */
	void Backlash(FXWWorld& World, FCivilizationHandle CivHandle, const FOracleDef& Def, int32 Defiance)
	{
		const FOracleParams& P = World.OracleParams;
		const int32 Level = FMath::Min(P.MaxLevel, Defiance - 1);
		const int32 Turn = World.GetCurrentTurn();
		FCivilization* Civ = World.GetEntities().FindCivilization(CivHandle);
		if (!Civ) { return; }
		const FString CivName = Civ->Name;
		FString What;
		if (Level <= 0)
		{
			const FString Words = GetWords(World, CivHandle, Def);
			What = Words.IsEmpty() ? XWText::Str(TEXT("Oracle.WarningOnly")) : XWText::Fmt(TEXT("Oracle.WarningWords"), TEXT("Words"), FText::FromString(Words));
		}
		else
		{
			TArray<FCityHandle> Cities;
			World.GetCities().GetCitiesOf(CivHandle, Cities);
			switch (Def.Theme)
			{
			case EOracleTheme::Restraint:
			{
				FCityHandle Pick;
				float BestOver = 0.0f;
				int32 BestPop = 0;
				for (FCityHandle H : Cities)   // 人口超住房最多的；都不超就人口最多的
				{
					const FCity* City = World.GetCities().Find(H);
					if (!City) { continue; }
					const float Over = City->GetPopulation() - City->Housing;
					if (Over > BestOver) { BestOver = Over; Pick = H; }
				}
				if (!Pick.IsSet())
				{
					for (FCityHandle H : Cities) { if (const FCity* City = World.GetCities().Find(H); City && City->GetPopulation() > BestPop) { BestPop = City->GetPopulation(); Pick = H; } }
				}
				const FCity* City = World.GetCities().Find(Pick);
				if (!City) { What = XWText::Str(TEXT("Oracle.NoCityToPunish")); break; }
				const FString CityName = City->Name;
				const FPersonHandle King = World.GetCities().GetKingOf(CivHandle);
				TArray<FPersonHandle> Pool;
				for (FPersonHandle H : City->Citizens)
				{
					const FPerson* Q = World.GetEntities().FindPerson(H);
					if (Q && H != King && !Q->bProtagonist) { Pool.Add(H); }
				}
				FRandomStream Rand = RandFor(CivHandle, Turn, 7);
				int32 Dead = 0;
				for (int32 I = 0; I < P.RestraintDeathsPerLevel * Level && Pool.Num() > 0; ++I)
				{
					const FCity* Now = World.GetCities().Find(Pick);
					if (!Now || Now->GetPopulation() <= 1) { break; }
					const int32 K = Rand.RandRange(0, Pool.Num() - 1);
					if (World.KillPerson(Pool[K])) { ++Dead; }
					Pool.RemoveAt(K);
				}
				What = XWText::Fmt(TEXT("Oracle.Deaths"), TEXT("City"), FText::FromString(CityName), TEXT("Count"), XWText::Int(Dead));
				break;
			}
			case EOracleTheme::Crusade:
			{
				int32 Nests = 0, Spawned = 0;
				for (int32 N = 0; N < World.MonsterNests.Num(); ++N)
				{
					FCityHandle Target;
					if (NearestOwnCityDistance(World, CivHandle, World.MonsterNests[N].Tile, &Target) > P.NestRange || !Target.IsSet()) { continue; }
					Spawned += XWMonsters::ForceRaid(World, N, Target, P.CrusadeRaidersPerLevel * Level);
					++Nests;
				}
				What = Nests > 0 ? XWText::Fmt(TEXT("Oracle.Raid"), TEXT("Nests"), XWText::Int(Nests), TEXT("Count"), XWText::Int(Spawned)) : XWText::Str(TEXT("Oracle.NoNest"));
				break;
			}
			case EOracleTheme::Purge:
			{
				const FGodHandle Own = World.FindGodOf(CivHandle);
				FCityHandle Pick;
				FGodHandle Heretic;
				int32 Most = 0;
				for (FCityHandle H : Cities)   // 异教徒最多的城、城里人数最多的那位异神（同数按先遇到的）
				{
					const FCity* City = World.GetCities().Find(H);
					if (!City) { continue; }
					TArray<TPair<FGodHandle, int32>> Counts;
					int32 Total = 0;
					for (FPersonHandle Q : City->Citizens)
					{
						const FPerson* Person = World.GetEntities().FindPerson(Q);
						if (!Person || !Person->BelievedGod.IsSet() || Person->BelievedGod == Own) { continue; }
						++Total;
						TPair<FGodHandle, int32>* Found = Counts.FindByPredicate([Person](const TPair<FGodHandle, int32>& C) { return C.Key == Person->BelievedGod; });
						if (Found) { ++Found->Value; } else { Counts.Add({ Person->BelievedGod, 1 }); }
					}
					if (Total <= Most) { continue; }
					Most = Total;
					Pick = H;
					int32 Top = 0;
					for (const TPair<FGodHandle, int32>& C : Counts) { if (C.Value > Top) { Top = C.Value; Heretic = C.Key; } }
				}
				const FCity* City = World.GetCities().Find(Pick);
				if (!City || !Heretic.IsSet()) { What = XWText::Str(TEXT("Oracle.NoHeretic")); break; }
				int32 Converted = 0;
				for (FPersonHandle Q : City->Citizens)
				{
					if (Converted >= P.PurgeConvertsPerLevel * Level) { break; }
					FPerson* Person = World.GetEntities().FindPerson(Q);
					if (!Person || Person->bProtagonist || Person->BelievedGod != Own) { continue; }   // 门之钥不改信（C-1b）
					Person->BelievedGod = Heretic;
					Person->ConversionTurns = 0;
					++Converted;
				}
				const FGod* HereticGod = World.GetGods().Find(Heretic);
				What = XWText::Fmt(TEXT("Oracle.Converted"), TEXT("City"), FText::FromString(City->Name), TEXT("Count"), XWText::Int(Converted), TEXT("God"), FText::FromString(HereticGod ? HereticGod->Name : XWText::Str(TEXT("Oracle.HereticGod"))));
				break;
			}
			default:
				What = XWText::Str(TEXT("Oracle.NoBacklash"));
				break;
			}
		}
		const FString Other = XWText::Fmt(TEXT("Oracle.BacklashNote"), TEXT("Card"), FText::FromString(Def.Name), TEXT("What"), FText::FromString(What));
		UE_LOG(LogTemp, Log, TEXT("[XW] %s to %s: %s (defiance %d)%s"), *GodNameOf(World, CivHandle), *CivName, Level <= 0 ? TEXT("issues a warning") : *FString::Printf(TEXT("inflicts backlash level %d"), Level), Defiance, *Other);
		Note(World, EChronicleKind::OracleBacklash, CivHandle, Def, Other, FMath::Max(0, Level));
	}

	/** 按局面、神的性格、冷落抽一张（不动世界的随机流：随机数由文明和回合现算） */
	const FOracleDef* Draw(const FXWWorld& World, FCivilizationHandle Civ, const FOracleHand& Hand)
	{
		const FGod* God = World.GetGods().Find(World.FindGodOf(Civ));
		const FName Pathway = God ? God->Pathway : NAME_None;
		const int32 Turn = World.GetCurrentTurn();
		TArray<const FOracleDef*> Pool;
		TArray<float> Weights;
		float Sum = 0.0f;
		float Situation[(int32)EOracleTheme::Num] = {};
		for (int32 I = 1; I < (int32)EOracleTheme::Num; ++I) { Situation[I] = GetSituationWeight(World, Civ, (EOracleTheme)I); }
		for (const FOracleDef& D : GetAll())
		{
			if (D.Theme == EOracleTheme::Tutorial || Situation[(int32)D.Theme] <= 0.0f) { continue; }
			if (D.Gods.Num() > 0 && !D.Gods.Contains(Pathway)) { continue; }
			const int32 Last = Hand.LastDrawn.IsValidIndex((int32)D.Theme) ? Hand.LastDrawn[(int32)D.Theme] : INDEX_NONE;
			const float Neglect = 1.0f + World.OracleParams.NeglectPerTurn * (Turn - (Last == INDEX_NONE ? 0 : Last));
			const float W = D.Weight * Situation[(int32)D.Theme] * GetGodMultiplier(Pathway, D.Theme) * Neglect;
			if (W <= 0.0f) { continue; }
			Pool.Add(&D);
			Weights.Add(W);
			Sum += W;
		}
		if (Pool.Num() == 0) { return nullptr; }
		FRandomStream Rand(HashCombine(HashCombine(GetTypeHash(Civ.Index), GetTypeHash(Civ.Generation)), GetTypeHash(Turn)));
		float Roll = Rand.FRand() * Sum;
		for (int32 I = 0; I < Pool.Num(); ++I)
		{
			Roll -= Weights[I];
			if (Roll < 0.0f) { return Pool[I]; }
		}
		return Pool.Last();
	}

	void Give(FXWWorld& World, FCivilizationHandle Civ, FOracleHand& Hand, const FOracleDef& Def)
	{
		const int32 Turn = World.GetCurrentTurn();
		Hand.Card = Def.Id;
		Hand.DealtTurn = Turn;
		const int32 Days = Def.Deadline + FMath::RoundToInt(XWDecrees::GetEffect(World, Civ, TEXT("OracleDeadlineBonus")));   // 神令 · 神谕宽限（E-3a）
		Hand.Deadline = Turn + Days - 1;
		Hand.Progress = 0;
		Hand.LastDrawn[(int32)Def.Theme] = Turn;
		if (Def.Theme == EOracleTheme::Tutorial) { Hand.TutorialStep = FMath::Max(Hand.TutorialStep, Def.TutorialOrder); }
		const FString Words = GetWords(World, Civ, Def);
		const FString Other = XWText::Fmt(TEXT("Oracle.Sent"), TEXT("Card"), FText::FromString(Def.Name), TEXT("Requirement"), FText::FromString(DescribeRequirement(Def, 0)), TEXT("Days"), XWText::Int(Days), TEXT("Turn"), XWText::Int(Hand.Deadline),
			TEXT("Words"), FText::FromString(Words.IsEmpty() ? FString() : XWText::Fmt(TEXT("Oracle.SentWords"), TEXT("Words"), FText::FromString(Words))));
		UE_LOG(LogTemp, Log, TEXT("[XW] %s sends an oracle to %s%s"), *GodNameOf(World, Civ), *World.GetEntities().FindCivilization(Civ)->Name, *Other);
		Note(World, EChronicleKind::OracleDealt, Civ, Def, Other, Days);
	}
}

const TArray<FOracleDef>& GetAll()
{
	if (!CardsLoaded())
	{
		TArray<FString> Errors;
		LoadCards(Errors);
		XWData::LogErrors(TEXT("Oracles"), Errors);
	}
	return Cards();
}

const FOracleDef* Find(FName Id)
{
	return GetAll().FindByPredicate([Id](const FOracleDef& D) { return D.Id == Id; });
}

float GetGodMultiplier(FName Pathway, EOracleTheme Theme)
{
	if (!GodsLoaded())
	{
		TArray<FString> Errors;
		LoadGods(Errors);
		XWData::LogErrors(TEXT("OracleGods"), Errors);
	}
	const TArray<float>* Values = GodTable().Find(Pathway);
	return Values && Values->IsValidIndex((int32)Theme) ? (*Values)[(int32)Theme] : 1.0f;
}

float GetSituationWeight(const FXWWorld& World, FCivilizationHandle Civ, EOracleTheme Theme)
{
	TArray<FCityHandle> Cities;
	World.GetCities().GetCitiesOf(Civ, Cities);
	switch (Theme)
	{
	case EOracleTheme::Restraint:   // 人口超住房的人数
	{
		float Over = 0.0f;
		for (FCityHandle H : Cities) { if (const FCity* City = World.GetCities().Find(H)) { Over += FMath::Max(0.0f, City->GetPopulation() - City->Housing); } }
		return Over;
	}
	case EOracleTheme::Crusade:   // 本国城附近、本国见过的巢穴数（D-6a：没见过的出征也找不到）
	{
		const FCivilizationKnowledge* Knowledge = World.GetKnowledge(Civ);
		int32 Near = 0;
		for (const FMonsterNest& Nest : World.MonsterNests)
		{
			if (Knowledge && Knowledge->IsExplored(Nest.Tile) && NearestOwnCityDistance(World, Civ, Nest.Tile) <= World.OracleParams.NestRange) { ++Near; }
		}
		return Near;
	}
	case EOracleTheme::Purge:   // 本国城里信别的神的人
	{
		const FGodHandle Own = World.FindGodOf(Civ);
		int32 Heretics = 0;
		for (FCityHandle H : Cities)
		{
			const FCity* City = World.GetCities().Find(H);
			if (!City) { continue; }
			for (FPersonHandle P : City->Citizens)
			{
				const FPerson* Person = World.GetEntities().FindPerson(P);
				if (Person && Person->BelievedGod.IsSet() && Person->BelievedGod != Own) { ++Heretics; }
			}
		}
		return Heretics;
	}
	default:
		return 0.0f;
	}
}

void Tick(FXWWorld& World)
{
	const int32 Turn = World.GetCurrentTurn();
	TArray<FCivilizationHandle> Civs;
	World.GetEntities().GetAllCivilizations(Civs);   // 注册表序：确定
	for (FCivilizationHandle Civ : Civs)
	{
		if (!World.GetEntities().FindCivilization(Civ) || !World.FindGodOf(Civ).IsSet()) { continue; }
		TArray<FCityHandle> Cities;
		World.GetCities().GetCitiesOf(Civ, Cities);
		if (Cities.Num() == 0) { continue; }
		const FCivilization* CivPtr = World.GetEntities().FindCivilization(Civ);   // 还没解锁任何仪式就不发（D-6a：献祭在律令之后）
		if (!XWRituals::GetAll().ContainsByPredicate([CivPtr](const FRitualDef& R) { return CivPtr->Progress.HasResearched(R.Unlock); })) { continue; }
		FOracleHand& Hand = HandOf(World, Civ);
		if (!Hand.Card.IsNone())
		{
			if (Turn > Hand.Deadline) { Expire(World, Civ); }
			continue;
		}
		if (Turn < Hand.NextDealTurn) { continue; }
		const FOracleDef* Def = nullptr;
		if (World.IsPlayerControlled(Civ))   // 犹格文明：先按顺序发引导
		{
			for (const FOracleDef& D : GetAll()) { if (D.TutorialOrder == Hand.TutorialStep + 1) { Def = &D; break; } }
		}
		if (!Def) { Def = Draw(World, Civ, Hand); }
		if (Def) { Give(World, Civ, Hand, *Def); }
	}
}

void OnRitual(FXWWorld& World, const FOracleOffering& Offering)
{
	FOracleHand* Hand = World.OracleHands.Find(Offering.Civ);
	const FOracleDef* Def = Hand ? Find(Hand->Card) : nullptr;
	if (!Def || !Matches(World, *Def, Offering)) { return; }
	++Hand->Progress;
	UE_LOG(LogTemp, Log, TEXT("[XW] %s oracle %s progress %d / %d"), *World.GetEntities().FindCivilization(Offering.Civ)->Name, *Def->Name, Hand->Progress, Def->Count);
	if (Hand->Progress >= Def->Count) { Fulfill(World, Offering.Civ); }
}

bool Deal(FXWWorld& World, FCivilizationHandle Civ, FName Card)
{
	const FOracleDef* Def = Find(Card);
	if (!Def || !World.GetEntities().FindCivilization(Civ)) { return false; }
	Give(World, Civ, HandOf(World, Civ), *Def);
	return true;
}

void Fulfill(FXWWorld& World, FCivilizationHandle Civ)
{
	FOracleHand& Hand = HandOf(World, Civ);
	const FOracleDef* Def = Find(Hand.Card);
	if (!Def) { return; }
	FString RewardText;
	GiveRewards(World, Civ, *Def, RewardText);
	UE_LOG(LogTemp, Log, TEXT("[XW] %s fulfilled oracle %s: %s"), *World.GetEntities().FindCivilization(Civ)->Name, *Def->Name, *RewardText);
	Note(World, EChronicleKind::OracleFulfilled, Civ, *Def, XWText::Fmt(TEXT("Oracle.Fulfilled"), TEXT("Card"), FText::FromString(Def->Name), TEXT("Rewards"), FText::FromString(RewardText.IsEmpty() ? XWText::Str(TEXT("Oracle.NoReward")) : RewardText)), Hand.Progress);
	Hand.Card = NAME_None;
	Hand.Progress = 0;
	Hand.NextDealTurn = World.GetCurrentTurn() + World.OracleParams.Gap;
	Hand.Defiance = FMath::Max(0, Hand.Defiance - 1);   // 完成一张，背离 −1（D-3c）
}

void Expire(FXWWorld& World, FCivilizationHandle Civ)
{
	FOracleHand& Hand = HandOf(World, Civ);
	const FOracleDef* Def = Find(Hand.Card);
	if (Def)
	{
		UE_LOG(LogTemp, Log, TEXT("[XW] %s oracle %s expired unfulfilled (%d / %d)"), *World.GetEntities().FindCivilization(Civ)->Name, *Def->Name, Hand.Progress, Def->Count);
		Note(World, EChronicleKind::OracleExpired, Civ, *Def, XWText::Fmt(TEXT("CraftPanel.Quoted"), TEXT("Name"), FText::FromString(Def->Name)), Hand.Progress);
	}
	if (Def && Def->Theme != EOracleTheme::Tutorial)   // 反噬（D-3c）：引导不算
	{
		++Hand.Defiance;
		const int32 Defiance = Hand.Defiance;
		Backlash(World, Civ, *Def, Defiance);
	}
	FOracleHand& After = HandOf(World, Civ);   // 反噬里死了人、改了表，重新取
	After.Card = NAME_None;
	After.Progress = 0;
	After.NextDealTurn = World.GetCurrentTurn() + World.OracleParams.Gap;
}

const FOracleDef* GetCard(const FXWWorld& World, FCivilizationHandle Civ)
{
	const FOracleHand* Hand = World.OracleHands.Find(Civ);
	return Hand ? Find(Hand->Card) : nullptr;
}

bool HoldsRequirement(const FXWWorld& World, FCivilizationHandle Civ, EOracleRequirement Requirement)
{
	const FOracleDef* Def = GetCard(World, Civ);
	return Def && Def->Requirement == Requirement;
}

bool IsNestMother(const FXWWorld& World, FPersonHandle Person)
{
	return Person.IsSet() && World.MonsterNests.ContainsByPredicate([Person](const FMonsterNest& N) { return N.Mother == Person; });
}

bool WouldAdvance(const FXWWorld& World, FCivilizationHandle Civ, const FXWCommand& C)
{
	const FOracleDef* Def = GetCard(World, Civ);
	if (!Def) { return false; }
	FOracleOffering O;
	O.Civ = Civ;
	O.Ritual = C.Id;
	if (C.Item.IsSet()) { O.Kind = XWRituals::ClassifyItem(World, C.Item); }
	else
	{
		O.Kind = XWRituals::ClassifyVictim(World, Civ, C.Target);
		O.bNestMother = IsNestMother(World, C.Target);
		if (const FPerson* V = World.GetEntities().FindPerson(C.Target)) { O.VictimGod = V->BelievedGod; }
	}
	return Matches(World, *Def, O);
}

int32 GetStillNeeded(const FXWWorld& World, FCivilizationHandle Civ)
{
	const FOracleHand* Hand = World.OracleHands.Find(Civ);
	const FOracleDef* Def = Hand ? Find(Hand->Card) : nullptr;
	if (!Def) { return 0; }
	int32 Running = 0;
	for (const FRitualRun& R : World.Rituals)
	{
		if (R.Civ != Civ) { continue; }
		FXWCommand C;
		C.Id = R.Ritual;
		C.Item = R.Item;
		C.Target = R.Victim;
		if (WouldAdvance(World, Civ, C)) { ++Running; }
	}
	return FMath::Max(0, Def->Count - Hand->Progress - Running);
}

FString GetWords(const FXWWorld& World, FCivilizationHandle Civ, const FOracleDef& Def)
{
	return Def.Words;
}

FString DescribeRequirement(const FOracleDef& Def, int32 Progress)
{
	FString What;
	switch (Def.Requirement)
	{
	case EOracleRequirement::OfferAppeasement:    What = XWText::Str(TEXT("Oracle.ReqOffer")); break;
	case EOracleRequirement::SacrificeMonster:    What = XWText::Str(TEXT("Oracle.ReqMonster")); break;
	case EOracleRequirement::SacrificeOwn:        What = XWText::Str(TEXT("Oracle.ReqOwn")); break;
	case EOracleRequirement::SacrificeNestMother: What = XWText::Str(TEXT("Oracle.ReqNestMother")); break;
	case EOracleRequirement::SacrificeHeretic:    What = XWText::Str(TEXT("Oracle.ReqHeretic")); break;
	default:                                      What = GetOracleRequirementName(Def.Requirement); break;
	}
	if (!Def.Ritual.IsNone()) { if (const FRitualDef* R = XWRituals::Find(Def.Ritual)) { What += XWText::Fmt(TEXT("Oracle.WithRitual"), TEXT("Ritual"), FText::FromString(R->Name)); } }
	return Def.Count > 1 || Progress > 0 ? XWText::Fmt(TEXT("Oracle.Progress"), TEXT("What"), FText::FromString(What), TEXT("Done"), XWText::Int(Progress), TEXT("Count"), XWText::Int(Def.Count)) : What;
}

FString DescribeRewards(const FOracleDef& Def, bool bPlayer)
{
	TArray<FString> Parts;
	for (const FOracleRewardLine& R : Def.Rewards)
	{
		switch (R.Kind)
		{
		case EOracleReward::TreasuryDivinity:     Parts.Add(XWText::Fmt(TEXT("Oracle.RewardDivinity"), TEXT("Amount"), XWText::Num(R.Amount))); break;
		case EOracleReward::ResearchPush:         Parts.Add(XWText::Fmt(TEXT("Oracle.RewardResearch"), TEXT("Percent"), XWText::Num(R.Amount * 100.0f))); break;
		case EOracleReward::AdamChild:            if (bPlayer) { Parts.Add(XWText::Fmt(TEXT("Oracle.RewardAdam"), TEXT("Count"), XWText::Int(FMath::RoundToInt(R.Amount)))); } break;
		case EOracleReward::ProtagonistCooldowns: if (bPlayer) { Parts.Add(XWText::Str(TEXT("Oracle.RewardCooldowns"))); } break;
		default: break;
		}
	}
	return Parts.Num() > 0 ? FString::Join(Parts, *XWText::Str(TEXT("Common.ListSep"))) : XWText::Str(TEXT("Oracle.NoReward"));
}

FString DescribeBacklash(const FXWWorld& World, FCivilizationHandle Civ)
{
	const FOracleHand* Hand = World.OracleHands.Find(Civ);
	const FOracleDef* Def = Hand ? Find(Hand->Card) : nullptr;
	if (!Def) { return FString(); }
	if (Def->Theme == EOracleTheme::Tutorial) { return XWText::Str(TEXT("Oracle.TutorialNoBacklash")); }
	const FOracleParams& P = World.OracleParams;
	const int32 Level = FMath::Min(P.MaxLevel, Hand->Defiance);   // 到期后背离 +1，等级 = 背离 − 1
	if (Level <= 0) { return XWText::Str(TEXT("Oracle.WarnOnExpire")); }
	FString What;
	switch (Def->Theme)
	{
	case EOracleTheme::Restraint: What = XWText::Fmt(TEXT("Oracle.BacklashRestraint"), TEXT("Count"), XWText::Int(P.RestraintDeathsPerLevel * Level)); break;
	case EOracleTheme::Crusade:   What = XWText::Fmt(TEXT("Oracle.BacklashCrusade"), TEXT("Count"), XWText::Int(P.CrusadeRaidersPerLevel * Level)); break;
	case EOracleTheme::Purge:     What = XWText::Fmt(TEXT("Oracle.BacklashPurge"), TEXT("Count"), XWText::Int(P.PurgeConvertsPerLevel * Level)); break;
	default:                      What = XWText::Str(TEXT("Oracle.Backlash")); break;
	}
	return XWText::Fmt(TEXT("Oracle.BacklashLevel"), TEXT("Level"), XWText::Int(Level), TEXT("What"), FText::FromString(What));
}

FString DescribeHand(const FXWWorld& World, FCivilizationHandle Civ)
{
	const FOracleHand* Hand = World.OracleHands.Find(Civ);
	const FOracleDef* Def = Hand ? Find(Hand->Card) : nullptr;
	if (!Def)
	{
		const int32 Next = Hand ? Hand->NextDealTurn : World.OracleParams.FirstTurn;
		return XWText::Fmt(TEXT("Oracle.NoneYet"), TEXT("Turn"), XWText::Int(Next), TEXT("Defiance"), XWText::Int(Hand ? Hand->Defiance : 0));
	}
	return XWText::Fmt(TEXT("Oracle.Holding"), TEXT("Card"), FText::FromString(Def->Name), TEXT("Theme"), FText::FromString(GetOracleThemeName(Def->Theme)), TEXT("Requirement"), FText::FromString(DescribeRequirement(*Def, Hand->Progress)), TEXT("Turn"), XWText::Int(Hand->Deadline), TEXT("Defiance"), XWText::Int(Hand->Defiance));
}

}
