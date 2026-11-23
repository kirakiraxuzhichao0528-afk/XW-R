// Copyright Epic Games, Inc. All Rights Reserved.

#include "World/PersonaTags.h"

#include "Core/XWData.h"
#include "Core/XWParams.h"
#include "Core/XWRandom.h"
#include "Entity/CityRegistry.h"
#include "Entity/CivilizationTypes.h"
#include "Entity/DistrictRegistry.h"
#include "Entity/EntityRegistry.h"
#include "Entity/LifeStage.h"
#include "Entity/PersonTypes.h"
#include "Entity/SequenceTable.h"
#include "World/Adam.h"
#include "World/Aging.h"
#include "World/BuildingPosts.h"
#include "World/Gaze.h"
#include "World/Governor.h"
#include "World/Holdings.h"
#include "World/Interests.h"
#include "World/Kin.h"
#include "World/ImprovementTypes.h"
#include "World/Modifiers.h"
#include "World/Network.h"
#include "World/Offices.h"
#include "Entity/ExperienceTypes.h"
#include "World/Mutations.h"
#include "Entity/GodRegistry.h"
#include "Core/XWText.h"
#include "World/XWWorld.h"
#include "World/Sequence.h"

namespace XWPersonaTags
{
namespace
{
	const FName SourceKind(TEXT("PersonaTag"));
	const FName CondFallback(TEXT("Fallback"));
	const FName CondExperience(TEXT("Experience"));
	const FName CondFavored(TEXT("Favored"));   // 后天里唯一现算的：王对他有「宠信」就在，收回就摘

	/** 认得的出身条件（带参数的写「名字:参数」） */
	const TCHAR* const OriginConditions[] = { TEXT("ParentKing"), TEXT("ParentGovernor"), TEXT("ParentCraft"), TEXT("ParentRank"), TEXT("ParentForeignFaith"),
		TEXT("ParentNoFaith"), TEXT("ParentFarmer"), TEXT("ParentRich"), TEXT("BirthByWater"), TEXT("ParentExperience"), TEXT("Founder"), TEXT("AdamBorn"),
		TEXT("NoCivilization"), TEXT("ParentForeign"), TEXT("Orphan"), TEXT("Bastard"), TEXT("Fallback"),
		TEXT("ParentPeer"), TEXT("ParentFief"), TEXT("ParentOffice"), TEXT("ParentMilitary"), TEXT("ParentOuterFaith"), TEXT("ParentMiner"), TEXT("ParentCriminal") };

	TArray<FPersonaTagDef>& Defs() { static TArray<FPersonaTagDef> D; return D; }
	bool& Loaded() { static bool b = false; return b; }

	void Load(TArray<FString>& OutErrors)
	{
		Loaded() = true;
		static const TArray<FString> Required = { TEXT("Id"), TEXT("Kind"), TEXT("Tier"), TEXT("Polarity"), TEXT("Condition"), TEXT("Effects"), TEXT("Lifespan") };
		FXWCsvTable T;
		TArray<FPersonaTagDef> Out;
		if (!XWData::LoadCsv(TEXT("PersonaTags.csv"), Required, T, OutErrors)) { Defs().Reset(); return; }
		const FPersonaTagParams& P = XWParams::Get<FPersonaTagParams>();
		for (int32 Row = 0; Row < T.Rows.Num(); ++Row)
		{
			FPersonaTagDef D;
			D.Id = FName(*T.Get(Row, T.FindColumn(TEXT("Id"))).TrimStartAndEnd());
			if (D.Id.IsNone() || Out.ContainsByPredicate([&D](const FPersonaTagDef& X) { return X.Id == D.Id; })) { OutErrors.Add(T.Where(Row, TEXT("Id")) + TEXT(" empty or duplicate")); continue; }
			if (!XWData::ParseEnumCell(T, Row, TEXT("Kind"), &GetKindId, D.Kind, OutErrors)) { continue; }
			const FString Tier = T.Get(Row, T.FindColumn(TEXT("Tier"))).TrimStartAndEnd();
			if (Tier == TEXT("Common")) { D.Weight = P.WeightCommon; }
			else if (Tier == TEXT("Uncommon")) { D.Weight = P.WeightUncommon; }
			else if (Tier == TEXT("Rare")) { D.Weight = P.WeightRare; }
			else if (!(Tier.IsEmpty() && D.Kind == EPersonaTagKind::Acquired)) { OutErrors.Add(T.Where(Row, TEXT("Tier")) + TEXT(" must be Common / Uncommon / Rare (empty only for Acquired): ") + Tier); continue; }
			D.Polarity = FName(*T.Get(Row, T.FindColumn(TEXT("Polarity"))).TrimStartAndEnd());
			if (D.Polarity != TEXT("Good") && D.Polarity != TEXT("Bad") && D.Polarity != TEXT("Mixed")) { OutErrors.Add(T.Where(Row, TEXT("Polarity")) + TEXT(" must be Good / Bad / Mixed")); continue; }

			FString Cond = T.Get(Row, T.FindColumn(TEXT("Condition"))).TrimStartAndEnd(), Arg, Count;
			if (Cond.Split(TEXT(":"), &Cond, &Arg)) { if (Arg.Split(TEXT(":"), &Arg, &Count)) { D.ConditionCount = FCString::Atoi(*Count); } }
			D.Condition = FName(*Cond);
			D.ConditionArg = FName(*Arg);
			bool bCondOk = true;
			if (D.Kind == EPersonaTagKind::Random) { bCondOk = Cond.IsEmpty(); }
			else if (D.Kind == EPersonaTagKind::Acquired) { bCondOk = D.Condition == CondFavored || (D.Condition == CondExperience && !Arg.IsEmpty() && D.ConditionCount > 0); }
			else
			{
				bCondOk = false;
				for (const TCHAR* C : OriginConditions) { bCondOk |= Cond == C; }
				if ((Cond == TEXT("ParentCraft") || Cond == TEXT("ParentRank") || Cond == TEXT("ParentExperience")) && Arg.IsEmpty()) { bCondOk = false; }
			if ((Cond == TEXT("ParentPeer") || Cond == TEXT("ParentOffice")) && Arg != TEXT("High") && Arg != TEXT("Low")) { bCondOk = false; }   // High / Low
				if (Cond == TEXT("ParentRank"))
				{
					bool bRank = false;
					for (int32 R = 0; R < static_cast<int32>(ESequenceRank::Num); ++R) { bRank |= Arg == GetSequenceRankId(static_cast<ESequenceRank>(R)); }
					bCondOk &= bRank;
				}
			}
			if (!bCondOk) { OutErrors.Add(T.Where(Row, TEXT("Condition")) + TEXT(" not understood for this Kind: ") + T.Get(Row, T.FindColumn(TEXT("Condition")))); continue; }

			FString Error;
			if (!XWModifiers::ParseEntries(T.Get(Row, T.FindColumn(TEXT("Effects"))).TrimStartAndEnd(), D.Effects, Error)) { OutErrors.Add(T.Where(Row, TEXT("Effects")) + TEXT(" ") + Error); continue; }
			if (!XWData::ParseFloatOrZero(T, Row, T.FindColumn(TEXT("Lifespan")), D.Lifespan, OutErrors)) { continue; }
			D.Name = XWData::Text(TEXT("PersonaTags"), D.Id.ToString(), TEXT("Name"), &OutErrors);
			Out.Add(MoveTemp(D));
		}
		if (!Out.ContainsByPredicate([](const FPersonaTagDef& D) { return D.Kind == EPersonaTagKind::Origin && D.Condition == CondFallback; })) { OutErrors.Add(TEXT("PersonaTags.csv needs one Origin row with Condition Fallback")); }
		Defs() = MoveTemp(Out);
	}

	void Ensure()
	{
		if (Loaded()) { return; }
		TArray<FString> Errors;
		Load(Errors);
		XWData::LogErrors(TEXT("PersonaTags"), Errors);
	}

	FXWDataTableRegistrar GTable(TEXT("PersonaTags"), [](TArray<FString>& OutErrors) { Load(OutErrors); });
	FXWTextRefreshRegistrar GText([]() { for (FPersonaTagDef& D : Defs()) { D.Name = XWData::Text(TEXT("PersonaTags"), D.Id.ToString(), TEXT("Name")); } });

	/** 活着的父、母（亚当不算） */
	void GetParents(const FXWWorld& World, FPersonHandle H, TArray<const FPerson*>& Out)
	{
		for (FPersonHandle P : { XWKin::GetFather(World, H), XWKin::GetMother(World, H) })
		{
			if (const FPerson* Parent = P.IsSet() ? World.GetEntities().FindPerson(P) : nullptr) { Out.Add(Parent); }
		}
	}

	FCityHandle HomeCity(const FXWWorld& World, const FPerson& Person, FPersonHandle Handle)
	{
		return Person.IsOnMap() ? Person.FromCity : World.GetCities().GetCityOf(Handle);
	}

	bool InCraftPost(const FXWWorld& World, FPersonHandle H, const FPerson& P, FName Craft)
	{
		TArray<FDistrictHandle> Districts;
		World.GetDistricts().GetDistrictsOf(HomeCity(World, P, H), Districts);
		for (FDistrictHandle DH : Districts)
		{
			const FDistrict* D = World.GetDistricts().Find(DH);
			if (D && D->Workers.Contains(H) && XWBuildingPosts::GetPostCraft(World, DH) == Craft) { return true; }
		}
		return false;
	}

	bool IsGovernorAnywhere(const FXWWorld& World, FPersonHandle H, const FPerson& P)
	{
		TArray<FCityHandle> Cities;
		World.GetCities().GetCitiesOf(P.Civilization, Cities);
		for (FCityHandle C : Cities) { if (XWGovernor::GetGovernor(World, C) == H) { return true; } }
		return false;
	}

	/** 对父、母的一条判断；`FAnyParent` 是「父、母里有没有一位（还在的）满足它」 */
	using FParentPred = TFunctionRef<bool(FPersonHandle, const FPerson&)>;
	using FAnyParent = TFunctionRef<bool(FParentPred)>;

	/** 出身条件的前一半（家里的身份、信仰、营生、钱、出生地、经历）；对上了哪一种就把结果写进 bOutHolds 并返回 true，都不是这些返回 false */
	bool ParentStandingHolds(const FXWWorld& World, const FPerson& Person, const FPersonaTagDef& D, const TArray<const FPerson*>& Parents, FAnyParent AnyParent, bool& bOutHolds)
	{
		const FName C = D.Condition;
		if (C == TEXT("ParentKing")) { bOutHolds = AnyParent([&](FPersonHandle PH, const FPerson& PP) { return PP.Civilization.IsSet() && XWGovernor::GetMonarch(World, PP.Civilization) == PH; }); return true; }
		if (C == TEXT("ParentGovernor")) { bOutHolds = AnyParent([&](FPersonHandle PH, const FPerson& PP) { return PP.Civilization.IsSet() && IsGovernorAnywhere(World, PH, PP); }); return true; }
		if (C == TEXT("ParentCraft")) { bOutHolds = AnyParent([&](FPersonHandle PH, const FPerson& PP) { return InCraftPost(World, PH, PP, D.ConditionArg); }); return true; }
		if (C == TEXT("ParentRank")) { bOutHolds = AnyParent([&](FPersonHandle, const FPerson& PP) { return D.ConditionArg == GetSequenceRankId(PP.Rank); }); return true; }
		if (C == TEXT("ParentForeignFaith"))
		{
			const FCivilization* Civ = World.GetEntities().FindCivilization(Person.Civilization);
			bOutHolds = Civ && AnyParent([&](FPersonHandle, const FPerson& PP) { return PP.MainGod.IsSet() && PP.MainGod != Civ->PrimaryGod; });
			return true;
		}
		if (C == TEXT("ParentNoFaith")) { bOutHolds = Parents.Num() > 0 && !Parents.ContainsByPredicate([](const FPerson* PP) { return PP->MainGod.IsSet(); }); return true; }
		if (C == TEXT("ParentFarmer"))
		{
			bOutHolds = AnyParent([&](FPersonHandle PH, const FPerson& PP) { const FCity* City = World.GetCities().Find(HomeCity(World, PP, PH)); return City && City->WorkAssignments.Contains(PH); });
			return true;
		}
		if (C == TEXT("ParentRich"))
		{
			const float Line = XWParams::Get<FPersonaTagParams>().RichGold;
			bOutHolds = AnyParent([&](FPersonHandle PH, const FPerson&) { return XWHoldings::Get(World, FHolder::OfPerson(PH), EYieldType::Gold) >= Line; });
			return true;
		}
		if (C == TEXT("BirthByWater"))
		{
			const FCity* City = World.GetCities().Find(Person.BirthCity);
			bOutHolds = City && City->CenterTile != INDEX_NONE && FCityRegistry::IsCoastalAt(City->CenterTile, World.GetMap(), World.GetGrid());
			return true;
		}
		if (C == TEXT("ParentExperience")) { bOutHolds = AnyParent([&](FPersonHandle, const FPerson& PP) { return PP.Experiences.GetCount(D.ConditionArg) > 0; }); return true; }
		return false;
	}

	/** 出身条件的后一半：父或母的爵、封地、官、武官、外神信众、矿工、罪人；都不是这些返回 false（Fallback 也在这里落空） */
	bool ParentRoleHolds(const FXWWorld& World, const FPersonaTagDef& D, FPersonHandle Father, FPersonHandle Mother, FAnyParent AnyParent)
	{
		const FName C = D.Condition;
		if (C == TEXT("ParentPeer"))   // High = 公、侯（4、5 等），Low = 伯、子、男
		{
			const bool bHigh = D.ConditionArg == TEXT("High");
			return AnyParent([&](FPersonHandle PH, const FPerson&) { const int32 R = FMath::Max(XWOffices::GetPeerRank(World, PH), XWOffices::GetTitleRank(World, PH)); return R > 0 && (bHigh ? R >= 4 : R < 4); });
		}
		if (C == TEXT("ParentFief"))
		{
			return AnyParent([&](FPersonHandle PH, const FPerson& PP)
			{
				TArray<FCityHandle> Cities;
				if (PP.Civilization.IsSet()) { World.GetCities().GetCitiesOf(PP.Civilization, Cities); }
				return Cities.ContainsByPredicate([&](FCityHandle X) { return XWOffices::GetFiefLord(World, X) == PH; });
			});
		}
		if (C == TEXT("ParentOffice") || C == TEXT("ParentMilitary"))   // High = 三品以上，Low = 六品以下；武官 = 武官一线
		{
			return AnyParent([&](FPersonHandle PH, const FPerson&)
			{
				TArray<const FOfficeDef*> Offices;
				XWOffices::GetOffices(World, PH, Offices);
				if (C == TEXT("ParentMilitary")) { return Offices.ContainsByPredicate([](const FOfficeDef* O) { return O->Line == EOfficeLine::Military; }); }
				const bool bHigh = D.ConditionArg == TEXT("High");
				return Offices.ContainsByPredicate([bHigh](const FOfficeDef* O) { return bHigh ? O->Grade <= 3 : O->Grade >= 6; });
			});
		}
		if (C == TEXT("ParentOuterFaith"))   // 主信的神不是哪一国的主神（外神）
		{
			TArray<FCivilizationHandle> Civs;
			World.GetEntities().GetAllCivilizations(Civs);
			return AnyParent([&](FPersonHandle, const FPerson& PP)
			{
				if (!PP.MainGod.IsSet()) { return false; }
				return !Civs.ContainsByPredicate([&](FCivilizationHandle K) { const FCivilization* X = World.GetEntities().FindCivilization(K); return X && X->PrimaryGod == PP.MainGod; });
			});
		}
		if (C == TEXT("ParentMiner"))   // 派在有矿井的格上
		{
			return AnyParent([&](FPersonHandle PH, const FPerson& PP)
			{
				const FCity* City = World.GetCities().Find(HomeCity(World, PP, PH));
				const int32* Tile = City ? City->WorkAssignments.Find(PH) : nullptr;
				return Tile && *Tile >= 0 && *Tile < World.GetMap().GetTileCount() && XWImprovements::IsKind(World.GetMap().GetTile(*Tile).Improvement, TEXT("Mine"));
			});
		}
		if (C == TEXT("ParentCriminal"))   // 父或母下过狱，或被处死（故人档案的死因）
		{
			for (FPersonHandle PH : { Father, Mother })
			{
				if (!PH.IsSet()) { continue; }
				if (const FPerson* PP = World.GetEntities().FindPerson(PH); PP && PP->Experiences.GetCount(TEXT("Jailed")) > 0) { return true; }
				if (const FDeceasedRecord* R = World.Deceased.Find(PH); R && (R->Cause == TEXT("Executed") || R->Life.GetCount(TEXT("Jailed")) > 0)) { return true; }
			}
			return false;
		}
		return false;   // Fallback 不在这里对
	}

	/** 出身条件对不对得上 */
	bool OriginHolds(const FXWWorld& World, FPersonHandle H, const FPerson& Person, const FPersonaTagDef& D)
	{
		const FName C = D.Condition;
		const FPersonHandle Father = XWKin::GetFather(World, H), Mother = XWKin::GetMother(World, H);
		TArray<const FPerson*> Parents;
		GetParents(World, H, Parents);
		auto AnyParent = [&](FParentPred Pred)
		{
			for (FPersonHandle PH : { Father, Mother })
			{
				const FPerson* PP = PH.IsSet() ? World.GetEntities().FindPerson(PH) : nullptr;
				if (PP && Pred(PH, *PP)) { return true; }
			}
			return false;
		};
		bool bStanding = false;
		if (ParentStandingHolds(World, Person, D, Parents, AnyParent, bStanding)) { return bStanding; }
		// 始祖：亚当生、还在找城址或已经建过城（建城后 FounderSite 会清掉，所以也认「建过城」）
		const bool bFounder = XWKin::IsAdamChild(World, H) && (Person.FounderSite != INDEX_NONE || Person.Experiences.GetCount(TEXT("FoundedCity")) > 0);
		if (C == TEXT("Founder")) { return bFounder; }
		if (C == TEXT("AdamBorn")) { return XWKin::IsAdamChild(World, H) && !bFounder; }
		if (C == TEXT("NoCivilization")) { return !Person.Civilization.IsSet() && !XWKin::IsAdamChild(World, H) && !XWAdam::IsGuardian(World, H); }   // 亚当生的始祖建城前、树根的看护者本来就没有国，不算遗民
		if (C == TEXT("ParentForeign")) { return Person.Civilization.IsSet() && AnyParent([&](FPersonHandle, const FPerson& PP) { return PP.Civilization.IsSet() && PP.Civilization != Person.Civilization; }); }
		if (C == TEXT("Orphan")) { return !XWKin::IsAdamChild(World, H) && Father.IsSet() && Mother.IsSet() && Parents.Num() == 0; }
		if (C == TEXT("Bastard")) { return Father.IsSet() && Mother.IsSet() && XWKin::GetSpouse(World, Father) != Mother; }
		return ParentRoleHolds(World, D, Father, Mother, AnyParent);
	}

	/** 按权重挑一条（候选里不重复） */
	const FPersonaTagDef* PickWeighted(TArray<const FPersonaTagDef*>& Pool, FRandomStream& Stream)
	{
		float Total = 0.0f;
		for (const FPersonaTagDef* D : Pool) { Total += FMath::Max(0.0f, D->Weight); }
		if (Pool.Num() == 0 || Total <= 0.0f) { return nullptr; }
		float Roll = Stream.FRandRange(0.0f, Total);
		for (int32 I = 0; I < Pool.Num(); ++I)
		{
			Roll -= FMath::Max(0.0f, Pool[I]->Weight);
			if (Roll <= 0.0f || I == Pool.Num() - 1) { const FPersonaTagDef* Pick = Pool[I]; Pool.RemoveAt(I); return Pick; }
		}
		return nullptr;
	}

	/** 定型：出身 1 条 + 随机几条 */
	void Roll(FXWWorld& World, FPersonHandle H)
	{
		FPerson* Person = World.GetEntities().FindPerson(H);
		if (!Person) { return; }
		Person->bPersonaRolled = true;
		FRandomStream& Stream = World.GetRandom(EXWRandom::PersonaTags);
		TArray<const FPersonaTagDef*> Origins, Randoms;
		const FPersonaTagDef* Fallback = nullptr;
		for (const FPersonaTagDef& D : GetAll())
		{
			if (D.Kind == EPersonaTagKind::Origin)
			{
				if (D.Condition == CondFallback) { Fallback = &D; }
				else if (OriginHolds(World, H, *Person, D)) { Origins.Add(&D); }
			}
			else if (D.Kind == EPersonaTagKind::Random) { Randoms.Add(&D); }
		}
		const FPersonaTagDef* Origin = PickWeighted(Origins, Stream);
		if (!Origin) { Origin = Fallback; }
		if (Origin) { Grant(World, H, Origin->Id); }
		for (int32 N = 0; N < XWParams::Get<FPersonaTagParams>().RandomCount; ++N)
		{
			if (const FPersonaTagDef* R = PickWeighted(Randoms, Stream)) { Grant(World, H, R->Id); }
		}
	}

	/** 效果骨架的来源「词条」：读人时把他身上写入型词条的效果交出去 */
	void Provide(const FXWWorld& World, const FModifierTarget& Target, const FModifierQuery& Query, TArray<FModifierHit>& Out)
	{
		if (Target.Scope != EModifierScope::Person || !Target.Person.IsSet()) { return; }
		const FPerson* Person = World.GetEntities().FindPerson(Target.Person);
		if (!Person || Person->PersonaTags.Num() == 0) { return; }
		for (FName Tag : Person->PersonaTags)
		{
			const FPersonaTagDef* D = Find(Tag);
			if (!D) { continue; }
			for (const FModifierEntry& E : D->Effects)
			{
				if (!Query.Wants(E.Effect)) { continue; }
				FModifierHit& Hit = Out.AddDefaulted_GetRef();
				Hit.SourceKind = SourceKind;
				Hit.SourceId = D->Id;
				if (Query.bNames) { Hit.SourceName = D->Name; }
				Hit.Entry = E;
			}
		}
	}
	FXWModifierProviderRegistrar GProvider(&Provide);
}

void Reroll(FXWWorld& World, FPersonHandle Person)
{
	FPerson* P = World.GetEntities().FindPerson(Person);
	if (!P || !P->bPersonaRolled) { return; }
	P->PersonaTags.RemoveAll([](FName Tag) { const FPersonaTagDef* D = Find(Tag); return D && D->Kind != EPersonaTagKind::Acquired; });
	Roll(World, Person);
}

const TCHAR* GetKindId(EPersonaTagKind Kind)
{
	switch (Kind)
	{
	case EPersonaTagKind::Origin:   return TEXT("Origin");
	case EPersonaTagKind::Random:   return TEXT("Random");
	case EPersonaTagKind::Acquired: return TEXT("Acquired");
	default:                        return TEXT("None");
	}
}

const TArray<FPersonaTagDef>& GetAll()
{
	Ensure();
	return Defs();
}

const FPersonaTagDef* Find(FName Id)
{
	return GetAll().FindByPredicate([Id](const FPersonaTagDef& D) { return D.Id == Id; });
}

void GetDisplayed(const FXWWorld& World, FPersonHandle Person, bool bShowHidden, TArray<FDisplayedTag>& Out)
{
	const FPerson* P = World.GetEntities().FindPerson(Person);
	if (!P) { return; }
	for (FName Tag : P->PersonaTags)
	{
		if (const FPersonaTagDef* D = Find(Tag)) { Out.Add({ D->Id, D->Name, D->Polarity, false }); }
	}
	// 熟手：某门技艺到线（现算）
	for (const FInterestDef& I : XWInterests::GetAll())
	{
		if (I.Category == EInterestCategory::Craft && XWInterests::IsAdept(World, Person, I.Id))
		{
			Out.Add({ FName(TEXT("Adept")), XWText::Fmt(TEXT("PersonaTags.Computed.Adept"), TEXT("Craft"), FText::FromString(I.Name)), FName(TEXT("Good")), false });
		}
	}
	// 异化：晋升天使时定的
	if (!P->Mutation.IsNone())
	{
		const FMutationDef* M = XWMutation::Find(P->Mutation);
		Out.Add({ FName(TEXT("Mutation")), XWText::Fmt(TEXT("PersonaTags.Computed.Mutation"), TEXT("Name"), FText::FromString(M ? M->Name : P->Mutation.ToString())), FName(TEXT("Good")), false });
	}
	// 准神的称号：途径的特质名（世界构造第十五节第 4 条）
	if (P->Rank == ESequenceRank::QuasiGod)
	{
		const FString Title = GetTraitNameFor(XWSequence::GetPathwayOf(World, Person), 0);
		if (!Title.IsEmpty()) { Out.Add({ FName(TEXT("Title")), Title, FName(TEXT("Good")), false }); }
	}
	if (!bShowHidden) { return; }
	// 藏着的：被某神注视、某神的恩赐（注视度到线时现算）
	World.GetGods().ForEachGod([&](FGodHandle G, const FGod& God)
	{
		if (XWGaze::IsGazedBy(World, G, Person))
		{
			Out.Add({ FName(TEXT("Gazed")), XWText::Fmt(TEXT("PersonaTags.Computed.Gazed"), TEXT("God"), FText::FromString(God.Name)), FName(TEXT("Good")), true });
		}
		if (P->Boons.Contains(FName(*(FString(TEXT("Boon.Gaze.")) + God.Pathway.ToString()))))
		{
			Out.Add({ FName(TEXT("Boon")), XWText::Fmt(TEXT("PersonaTags.Computed.Boon"), TEXT("God"), FText::FromString(God.Name)), FName(TEXT("Good")), true });
		}
	});
}

void DescribeWorld(const FXWWorld& World, TArray<FString>& OutLines)
{
	TMap<FName, int32> Count;
	int32 People = 0, Rolled = 0;
	World.GetEntities().ForEachPerson([&](FPersonHandle, const FPerson& P)
	{
		if (P.IsMonster()) { return; }
		++People;
		if (P.bPersonaRolled) { ++Rolled; }
		for (FName T : P.PersonaTags) { ++Count.FindOrAdd(T); }
	});
	OutLines.Add(FString::Printf(TEXT("PersonaTags: %d people, %d rolled"), People, Rolled));
	for (const FPersonaTagDef& D : GetAll())
	{
		if (const int32* N = Count.Find(D.Id)) { OutLines.Add(FString::Printf(TEXT("  %s %s %d"), GetKindId(D.Kind), *D.Id.ToString(), *N)); }
	}
}

bool Grant(FXWWorld& World, FPersonHandle Person, FName Tag)
{
	FPerson* P = World.GetEntities().FindPerson(Person);
	const FPersonaTagDef* D = Find(Tag);
	if (!P || !D || P->PersonaTags.Contains(Tag)) { return false; }
	P->PersonaTags.Add(Tag);
	if (D->Lifespan != 0.0f) { P->LifespanLost -= D->Lifespan; }   // 寿命效果写进折寿（正数是加寿）
	XWModifiers::InvalidateGetCache();
	return true;
}

float MoodFactor(const FXWWorld& World, FPersonHandle Person, FName Kind)
{
	const bool bGrief = Kind == TEXT("Grief");
	if (!Person.IsSet() || (!bGrief && Kind != TEXT("Anger") && Kind != TEXT("Terror"))) { return 1.0f; }
	const FModifierTarget T = FModifierTarget::OfPerson(Person);
	float Pct = XWModifiers::Get(World, T, TEXT("MoodSwingPct")).Percent;
	if (bGrief) { Pct += XWModifiers::Get(World, T, TEXT("GriefPct")).Percent; }
	return FMath::Max(0.0f, 1.0f + Pct / 100.0f);
}

void TickYear(FXWWorld& World)
{
	if (!XWAging::IsNewYear(World) || World.bDebugNoPersonaTags) { return; }
	TArray<FPersonHandle> People;
	World.GetEntities().GetAllPeople(People);   // 注册表序：确定
	for (FPersonHandle H : People)
	{
		const FPerson* P = World.GetEntities().FindPerson(H);
		if (!P || P->IsMonster() || P->bProtagonist || !XWLifeStage::IsAdult(*P)) { continue; }
		if (!P->bPersonaRolled) { Roll(World, H); }
		for (const FPersonaTagDef& D : GetAll())   // 后天：到了就得
		{
			if (D.Kind != EPersonaTagKind::Acquired) { continue; }
			const FPerson* Now = World.GetEntities().FindPerson(H);
			if (!Now) { continue; }
			if (D.Condition == CondFavored)   // 宠臣（现算）：王宠信他就在，收回就摘
			{
				const FPersonHandle King = Now->Civilization.IsSet() ? World.GetRulerOf(Now->Civilization) : FPersonHandle();
				const bool bFavored = King.IsSet() && XWNetwork::HasLabel(World, FNetNode::Of(King), TEXT("Favorite"), FNetNode::Of(H));
				if (bFavored && !Now->PersonaTags.Contains(D.Id)) { Grant(World, H, D.Id); }
				else if (!bFavored && Now->PersonaTags.Contains(D.Id)) { if (FPerson* M = World.GetEntities().FindPerson(H)) { M->PersonaTags.Remove(D.Id); XWModifiers::InvalidateGetCache(); } }
				continue;
			}
			if (D.Condition != CondExperience) { continue; }
			if (!Now->PersonaTags.Contains(D.Id) && Now->Experiences.GetCount(D.ConditionArg) >= D.ConditionCount) { Grant(World, H, D.Id); }
		}
		// 每年恐惧：词条的「每年恐惧」写进心情「惊惧」（自己对自己，每年回落；心气读它）
		if (const float Fear = XWModifiers::Get(World, FModifierTarget::OfPerson(H), TEXT("YearlyFear")).Flat; Fear != 0.0f)
		{
			const float Have = XWNetwork::Get(World, FNetNode::Of(H), TEXT("Terror"), FNetNode::MakeSelf());
			const float Delta = Fear > 0.0f ? Fear * MoodFactor(World, H, TEXT("Terror")) : FMath::Max(Fear, -Have);
			if (Delta != 0.0f) { XWNetwork::Add(World, FNetNode::Of(H), TEXT("Terror"), FNetNode::MakeSelf(), Delta, TEXT("PersonaTag")); }
		}
	}
}

} // namespace XWPersonaTags
