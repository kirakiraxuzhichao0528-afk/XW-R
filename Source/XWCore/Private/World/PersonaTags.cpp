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
#include "World/Mutations.h"
#include "Entity/GodRegistry.h"
#include "Core/XWText.h"
#include "World/XWWorld.h"

namespace XWPersonaTags
{
namespace
{
	const FName SourceKind(TEXT("PersonaTag"));
	const FName CondPending(TEXT("Pending"));
	const FName CondFallback(TEXT("Fallback"));
	const FName CondExperience(TEXT("Experience"));

	/** 认得的出身条件（带参数的写「名字:参数」） */
	const TCHAR* const OriginConditions[] = { TEXT("ParentKing"), TEXT("ParentGovernor"), TEXT("ParentCraft"), TEXT("ParentRank"), TEXT("ParentForeignFaith"),
		TEXT("ParentNoFaith"), TEXT("ParentFarmer"), TEXT("ParentRich"), TEXT("BirthByWater"), TEXT("ParentExperience"), TEXT("Founder"), TEXT("AdamBorn"),
		TEXT("NoCivilization"), TEXT("ParentForeign"), TEXT("Orphan"), TEXT("Bastard"), TEXT("Fallback"), TEXT("Pending") };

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
			else if (D.Kind == EPersonaTagKind::Acquired) { bCondOk = D.Condition == CondPending || (D.Condition == CondExperience && !Arg.IsEmpty() && D.ConditionCount > 0); }
			else
			{
				bCondOk = false;
				for (const TCHAR* C : OriginConditions) { bCondOk |= Cond == C; }
				if ((Cond == TEXT("ParentCraft") || Cond == TEXT("ParentRank") || Cond == TEXT("ParentExperience")) && Arg.IsEmpty()) { bCondOk = false; }
				if (Cond == TEXT("ParentRank"))
				{
					bool bRank = false;
					for (int32 R = 0; R < (int32)ESequenceRank::Num; ++R) { bRank |= Arg == GetSequenceRankId((ESequenceRank)R); }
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

	/** 出身条件对不对得上 */
	bool OriginHolds(const FXWWorld& World, FPersonHandle H, const FPerson& Person, const FPersonaTagDef& D)
	{
		const FName C = D.Condition;
		const FPersonHandle Father = XWKin::GetFather(World, H), Mother = XWKin::GetMother(World, H);
		TArray<const FPerson*> Parents;
		GetParents(World, H, Parents);
		auto AnyParent = [&](TFunctionRef<bool(FPersonHandle, const FPerson&)> Pred)
		{
			for (FPersonHandle PH : { Father, Mother })
			{
				const FPerson* PP = PH.IsSet() ? World.GetEntities().FindPerson(PH) : nullptr;
				if (PP && Pred(PH, *PP)) { return true; }
			}
			return false;
		};
		if (C == TEXT("ParentKing")) { return AnyParent([&](FPersonHandle PH, const FPerson& PP) { return PP.Civilization.IsSet() && World.GetKingOf(PP.Civilization) == PH; }); }
		if (C == TEXT("ParentGovernor")) { return AnyParent([&](FPersonHandle PH, const FPerson& PP) { return PP.Civilization.IsSet() && IsGovernorAnywhere(World, PH, PP); }); }
		if (C == TEXT("ParentCraft")) { return AnyParent([&](FPersonHandle PH, const FPerson& PP) { return InCraftPost(World, PH, PP, D.ConditionArg); }); }
		if (C == TEXT("ParentRank")) { return AnyParent([&](FPersonHandle, const FPerson& PP) { return D.ConditionArg == GetSequenceRankId(PP.Rank); }); }
		if (C == TEXT("ParentForeignFaith"))
		{
			const FCivilization* Civ = World.GetEntities().FindCivilization(Person.Civilization);
			return Civ && AnyParent([&](FPersonHandle, const FPerson& PP) { return PP.MainGod.IsSet() && PP.MainGod != Civ->PrimaryGod; });
		}
		if (C == TEXT("ParentNoFaith")) { return Parents.Num() > 0 && !Parents.ContainsByPredicate([](const FPerson* PP) { return PP->MainGod.IsSet(); }); }
		if (C == TEXT("ParentFarmer"))
		{
			return AnyParent([&](FPersonHandle PH, const FPerson& PP) { const FCity* City = World.GetCities().Find(HomeCity(World, PP, PH)); return City && City->WorkAssignments.Contains(PH); });
		}
		if (C == TEXT("ParentRich"))
		{
			const float Line = XWParams::Get<FPersonaTagParams>().RichGold;
			return AnyParent([&](FPersonHandle PH, const FPerson&) { return XWHoldings::Get(World, FHolder::OfPerson(PH), EYieldType::Gold) >= Line; });
		}
		if (C == TEXT("BirthByWater"))
		{
			const FCity* City = World.GetCities().Find(Person.BirthCity);
			return City && City->CenterTile != INDEX_NONE && FCityRegistry::IsCoastalAt(City->CenterTile, World.GetMap(), World.GetGrid());
		}
		if (C == TEXT("ParentExperience")) { return AnyParent([&](FPersonHandle, const FPerson& PP) { return PP.Experiences.GetCount(D.ConditionArg) > 0; }); }
		// 始祖：亚当生、还在找城址或已经建过城（建城后 FounderSite 会清掉，所以也认「建过城」）
		const bool bFounder = XWKin::IsAdamChild(World, H) && (Person.FounderSite != INDEX_NONE || Person.Experiences.GetCount(TEXT("FoundedCity")) > 0);
		if (C == TEXT("Founder")) { return bFounder; }
		if (C == TEXT("AdamBorn")) { return XWKin::IsAdamChild(World, H) && !bFounder; }
		if (C == TEXT("NoCivilization")) { return !Person.Civilization.IsSet() && !XWKin::IsAdamChild(World, H) && !XWAdam::IsGuardian(World, H); }   // 亚当生的始祖建城前、树根的看护者本来就没有国，不算遗民
		if (C == TEXT("ParentForeign")) { return Person.Civilization.IsSet() && AnyParent([&](FPersonHandle, const FPerson& PP) { return PP.Civilization.IsSet() && PP.Civilization != Person.Civilization; }); }
		if (C == TEXT("Orphan")) { return !XWKin::IsAdamChild(World, H) && Father.IsSet() && Mother.IsSet() && Parents.Num() == 0; }
		if (C == TEXT("Bastard")) { return Father.IsSet() && Mother.IsSet() && XWKin::GetSpouse(World, Father) != Mother; }
		return false;   // Pending、Fallback 不在这里对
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
				else if (D.Condition != CondPending && OriginHolds(World, H, *Person, D)) { Origins.Add(&D); }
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
	// 熟手：某门技艺到线（现算，B3-10）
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
	// 准神的称号：途径的特质名（2.0 落地 B6-7，世界构造第十五节第 4 条）
	if (P->Rank == ESequenceRank::QuasiGod)
	{
		const FString Title = GetTraitNameFor(World.GetPathwayOf(Person), 0);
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
			if (D.Kind != EPersonaTagKind::Acquired || D.Condition != CondExperience) { continue; }
			const FPerson* Now = World.GetEntities().FindPerson(H);
			if (Now && !Now->PersonaTags.Contains(D.Id) && Now->Experiences.GetCount(D.ConditionArg) >= D.ConditionCount) { Grant(World, H, D.Id); }
		}
	}
}

} // namespace XWPersonaTags
