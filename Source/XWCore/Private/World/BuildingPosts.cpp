// Copyright Epic Games, Inc. All Rights Reserved.

#include "World/BuildingPosts.h"
#include "World/Governor.h"
#include "Entity/SequenceTable.h"
#include "Entity/GodRegistry.h"
#include "World/TradeRoutes.h"
#include "World/Relations.h"
#include "Entity/DistrictTypes.h"
#include "Progress/ProgressTree.h"
#include "World/Era.h"

#include "Core/XWData.h"
#include "Core/XWParams.h"
#include "Entity/BuildingTypes.h"
#include "Entity/CityRegistry.h"
#include "Entity/CivilizationTypes.h"
#include "Entity/DistrictRegistry.h"
#include "Entity/EntityRegistry.h"
#include "World/Interests.h"
#include "World/Modifiers.h"
#include "World/Network.h"
#include "World/Stances.h"
#include "World/XWWorld.h"

namespace XWBuildingPosts
{

namespace
{
	const FPostsParams& PostsParams() { return XWParams::Get<FPostsParams>(); }

	// 规则认的几门技艺（兴趣清单的 Id；哪栋楼练哪门写在建筑表的 Craft 列）
	const FName CraftGuard(TEXT("Craft.Guard"));
	const FName CraftScholarship(TEXT("Craft.Scholarship"));
	const FName CraftContemplation(TEXT("Craft.Contemplation"));

	// 朝见、信仰场所看的两栋楼（建筑表的 Id）
	const FName AudienceBuilding(TEXT("Palace"));
	const FName WorshipBuilding(TEXT("Monument"));
	// 古典（3d-6）
	const FName ArenaBuilding(TEXT("TourneyGround"));
	const FName TempleBuilding(TEXT("GrandTemple"));
	const FName SageBuilding(TEXT("SageAcademy"));
	const FName GuildBuilding(TEXT("GuildHall"));
	// 第 4 步 4d-2：骑士团驻所的教官
	const FName KnightsBuilding(TEXT("KnightsHall"));
	const FName CraftDrill(TEXT("Craft.Drill"));
	const FName CraftRite(TEXT("Craft.Rite"));
	const FName CraftTrade(TEXT("Craft.Trade"));
	const FName GazeKind(TEXT("Gaze"));
	const FName DesireKind(TEXT("Desire"));
	const FName RivalryKind(TEXT("Rivalry"));
	const FName RespectKind(TEXT("Respect"));

	const FName MentorKind(TEXT("Mentor"));
	const FName AffectionKind(TEXT("Affection"));
	const FName LoyaltyKind(TEXT("Loyalty"));
	const FName JoyKind(TEXT("Joy"));
	const FName PostSourceKind(TEXT("Post"));

	/** 读表检查：建筑表 Craft 列要是兴趣清单里技艺类的 Id */
	struct FPostCraftCheck
	{
		FPostCraftCheck()
		{
			XWData::RegisterCheck(TEXT("Buildings crafts"), [](TArray<FString>& OutErrors)
			{
				for (int32 I = 0; I < (int32)EDistrictType::Num; ++I)   // 区域的级别标签也要是时代表开放的（3d-6）
				{
					for (FName Tag : XWDistrict::GetTags((EDistrictType)I))
					{
						if (Tag.ToString().StartsWith(TEXT("Tier.")) && !XWEra::IsKnownOpenTag(Tag))
						{
							OutErrors.Add(FString::Printf(TEXT("Districts.csv district \"%s\" tag \"%s\" is not opened by any era (Eras.csv OpenTags)"), GetDistrictTypeId((EDistrictType)I), *Tag.ToString()));
						}
					}
				}
				for (const FBuildingDef& Def : XWBuilding::GetAll())
				{
					for (FName Tag : Def.Tags)   // 级别标签要是时代表开放的（3d-5）
					{
						if (Tag.ToString().StartsWith(TEXT("Tier.")) && !XWEra::IsKnownOpenTag(Tag))
						{
							OutErrors.Add(FString::Printf(TEXT("Buildings.csv building \"%s\" tag \"%s\" is not opened by any era (Eras.csv OpenTags)"), *Def.Id.ToString(), *Tag.ToString()));
						}
					}
					if (Def.Craft.IsNone()) { continue; }
					const FInterestDef* I = XWInterests::Get(XWInterests::Find(Def.Craft));
					if (!I || I->Category != EInterestCategory::Craft)
					{
						OutErrors.Add(FString::Printf(TEXT("Buildings.csv building \"%s\" Craft \"%s\" is not a Craft in Interests.csv"), *Def.Id.ToString(), *Def.Craft.ToString()));
					}
				}
			});
		}
	} GPostCraftCheck;

	/** 级别标签里有没有远古之后的（Tier.I 之外的 Tier.*） */
	bool HasLaterTier(const TArray<FName>& Tags)
	{
		for (FName Tag : Tags) { const FString S = Tag.ToString(); if (S.StartsWith(TEXT("Tier.")) && S != TEXT("Tier.I")) { return true; } }
		return false;
	}
	bool IsBuildingLaterTier(FName Id) { const FBuildingDef* Def = XWBuilding::Find(Id); return Def && HasLaterTier(Def->Tags); }
	bool IsDistrictLaterTier(FName Id)
	{
		for (int32 I = 0; I < (int32)EDistrictType::Num; ++I)
		{
			if (Id == FName(GetDistrictTypeId((EDistrictType)I))) { return HasLaterTier(XWDistrict::GetTags((EDistrictType)I)); }
		}
		return false;
	}
	FXWLaterTierRegistrar GBuildingLaterTier(EUnlockType::Building, &IsBuildingLaterTier);   // 临时（3d-6）
	FXWLaterTierRegistrar GDistrictLaterTier(EUnlockType::District, &IsDistrictLaterTier);   // 临时（3d-6）

	/** 这个人拜的师父（关系「师父」，排他；没有返回空） */
	FPersonHandle FindMentor(const FXWWorld& World, FPersonHandle Person)
	{
		if (const FRelationBook* Book = XWNetwork::FindBook(World, FNetNode::Of(Person)))
		{
			for (const FRelationTie& Tie : Book->Ties)
			{
				if (Tie.Target.Kind == ENetNodeKind::Person && Tie.HasLabel(MentorKind)) { return Tie.Target.AsPerson(); }
			}
		}
		return FPersonHandle();
	}

	bool CityHasBuilding(const FXWWorld& World, FCityHandle City, FName BuildingId)
	{
		TArray<FDistrictHandle> Handles;
		World.GetDistricts().GetDistrictsOf(City, Handles);
		for (FDistrictHandle H : Handles)
		{
			if (const FDistrict* D = World.GetDistricts().Find(H); D && D->HasBuilding(BuildingId)) { return true; }
		}
		return false;
	}

	/** 读人时算哪座城（同建筑那一路）：在城里 = 所在的城；在地图上 = 出发城；那座城要还是本国的 */
	FCityHandle CityForPerson(const FXWWorld& World, FPersonHandle Handle)
	{
		const FPerson* Person = World.GetEntities().FindPerson(Handle);
		if (!Person) { return FCityHandle(); }
		const FCityHandle City = Person->IsOnMap() ? Person->FromCity : World.GetCities().GetCityOf(Handle);
		const FCity* Found = World.GetCities().Find(City);
		return Found && Found->Civilization == Person->Civilization ? City : FCityHandle();
	}

	/** 读人：熟手教官（第 4 步 4d-2）——那座城有骑士团驻所、英灵殿岗位上有熟手教官，第一场战斗造成伤害再 + */
	void ProvidePostsForPerson(const FXWWorld& World, const FModifierTarget& Target, TArray<FModifierHit>& Out)
	{
		const FCityHandle City = CityForPerson(World, Target.Person);
		if (!City.IsSet() || !CityHasBuilding(World, City, KnightsBuilding)) { return; }
		TArray<FPersonHandle> Drillers;
		GetPostHolders(World, City, CraftDrill, Drillers);
		for (FPersonHandle H : Drillers)
		{
			if (!XWInterests::IsAdept(World, H, CraftDrill)) { continue; }
			FModifierHit& Hit = Out.AddDefaulted_GetRef();
			Hit.SourceKind = PostSourceKind;
			Hit.SourceId = CraftDrill;
			if (const FPerson* Person = World.GetEntities().FindPerson(H)) { Hit.SourceName = Person->Name; }
			Hit.Entry.Effect = TEXT("FirstBattleDamagePct");
			Hit.Entry.Value = PostsParams().DrillAdeptFirstBattlePct;
			break;   // 几位熟手教官不叠加
		}
	}

	/** 效果骨架的来源「岗位」：学者给术式研究点、熟手守卫给城墙减伤加成（3d-4）；读人时见上 */
	void ProvidePosts(const FXWWorld& World, const FModifierTarget& Target, TArray<FModifierHit>& Out)
	{
		if (Target.Scope == EModifierScope::Person && Target.Person.IsSet()) { ProvidePostsForPerson(World, Target, Out); return; }
		if (Target.Scope != EModifierScope::City || !Target.City.IsSet()) { return; }
		const FPostsParams& P = PostsParams();

		TArray<FPersonHandle> Scholars;
		GetPostHolders(World, Target.City, CraftScholarship, Scholars);
		for (FPersonHandle H : Scholars)
		{
			const FPerson* Person = World.GetEntities().FindPerson(H);
			if (!Person || P.ScholarIntelligenceDivisor <= 0.0f) { continue; }
			float Points = Person->GetEffectiveAttribute(EAttribute::Intelligence) / P.ScholarIntelligenceDivisor;
			if (XWInterests::IsAdept(World, H, CraftScholarship)) { Points *= P.AdeptScale; }
			FModifierHit& Hit = Out.AddDefaulted_GetRef();
			Hit.SourceKind = PostSourceKind;
			Hit.SourceId = CraftScholarship;
			Hit.SourceName = Person->Name;
			Hit.Entry.Effect = TEXT("SkillResearchPoints");
			Hit.Entry.Value = Points;
		}

		if (CityHasBuilding(World, Target.City, SageBuilding))   // 贤者学院：熟手学者著书（3d-6）
		{
			for (FPersonHandle H : Scholars)
			{
				if (!XWInterests::IsAdept(World, H, CraftScholarship)) { continue; }
				FModifierHit& Hit = Out.AddDefaulted_GetRef();
				Hit.SourceKind = PostSourceKind;
				Hit.SourceId = SageBuilding;
				if (const FPerson* Person = World.GetEntities().FindPerson(H)) { Hit.SourceName = Person->Name; }
				Hit.Entry.Effect = TEXT("SkillResearchPoints");
				Hit.Entry.Value = P.SageAdeptPoints;
			}
		}

		TArray<FPersonHandle> Traders;   // 行会会馆：熟手商人让本城发出的商路金币 +（3d-6）
		GetPostHolders(World, Target.City, CraftTrade, Traders);
		for (FPersonHandle H : Traders)
		{
			if (!XWInterests::IsAdept(World, H, CraftTrade)) { continue; }
			FModifierHit& Hit = Out.AddDefaulted_GetRef();
			Hit.SourceKind = PostSourceKind;
			Hit.SourceId = CraftTrade;
			if (const FPerson* Person = World.GetEntities().FindPerson(H)) { Hit.SourceName = Person->Name; }
			Hit.Entry.Effect = TEXT("TradeRouteGold");
			Hit.Entry.Value = P.TraderAdeptGold;
			break;
		}

		TArray<FPersonHandle> Guards;
		GetPostHolders(World, Target.City, CraftGuard, Guards);
		for (FPersonHandle H : Guards)
		{
			if (!XWInterests::IsAdept(World, H, CraftGuard)) { continue; }
			FModifierHit& Hit = Out.AddDefaulted_GetRef();
			Hit.SourceKind = PostSourceKind;
			Hit.SourceId = CraftGuard;
			if (const FPerson* Person = World.GetEntities().FindPerson(H)) { Hit.SourceName = Person->Name; }
			Hit.Entry.Effect = TEXT("WallReductionBonus");
			Hit.Entry.Value = P.GuardAdeptWallBonus;
			break;   // 有一个熟手守卫就够，不按人数叠
		}
	}

	FXWModifierProviderRegistrar GPostProvider(&ProvidePosts);
}

FName GetPostCraft(const FXWWorld& World, FDistrictHandle District)
{
	const FDistrict* D = World.GetDistricts().Find(District);
	if (!D) { return NAME_None; }
	for (const FDistrictBuilding& B : D->Buildings)
	{
		if (const FBuildingDef* Def = XWBuilding::Find(B.Id); Def && !Def->Craft.IsNone()) { return Def->Craft; }
	}
	return NAME_None;
}

void GetPostHolders(const FXWWorld& World, FCityHandle City, FName Craft, TArray<FPersonHandle>& Out)
{
	TArray<FDistrictHandle> Handles;
	World.GetDistricts().GetDistrictsOf(City, Handles);
	for (FDistrictHandle H : Handles)
	{
		if (GetPostCraft(World, H) != Craft) { continue; }
		if (const FDistrict* D = World.GetDistricts().Find(H)) { Out.Append(D->Specialists); }
	}
}

void TickTurn(FXWWorld& World)
{
	const FPostsParams& P = PostsParams();
	TArray<FDistrictHandle> All;
	World.GetDistricts().GetAllDistricts(All);   // 槽位序：确定
	for (FDistrictHandle DH : All)
	{
		const FName Craft = GetPostCraft(World, DH);
		const FDistrict* District = World.GetDistricts().Find(DH);
		if (Craft.IsNone() || !District || District->Specialists.Num() == 0) { continue; }
		const TArray<FPersonHandle> Staff = District->Specialists;

		// 熟练：在岗 +1；学徒的师父也在这个岗位上时 +ApprenticeRate
		for (FPersonHandle H : Staff)
		{
			int32 Rate = 1;
			const FPersonHandle Mentor = FindMentor(World, H);
			if (Mentor.IsSet() && Staff.Contains(Mentor) && !XWInterests::IsAdept(World, H, Craft)) { Rate = FMath::Max(1, P.ApprenticeRate); }
			XWInterests::AddProficiency(World, H, Craft, Rate);
		}

		// 拜师：同一个岗位上有熟手、也有没出师又还没有师父的人
		TArray<FPersonHandle> Adepts;
		for (FPersonHandle H : Staff) { if (XWInterests::IsAdept(World, H, Craft)) { Adepts.Add(H); } }
		if (Adepts.Num() > 0)
		{
			for (FPersonHandle H : Staff)
			{
				if (Adepts.Contains(H) || FindMentor(World, H).IsSet()) { continue; }
				const FPersonHandle Mentor = Adepts[0];
				XWNetwork::SetLabel(World, FNetNode::Of(H), MentorKind, FNetNode::Of(Mentor), true, TEXT("Apprentice"));
				XWNetwork::Add(World, FNetNode::Of(H), AffectionKind, FNetNode::Of(Mentor), P.MentorAffectionApprentice, TEXT("Apprentice"));
				XWNetwork::Add(World, FNetNode::Of(Mentor), AffectionKind, FNetNode::Of(H), P.MentorAffectionMentor, TEXT("Apprentice"));
			}
		}

		// 大神殿：熟手祭者在岗，主神对他注视度 +（3d-6）
		if (Craft == CraftRite && District->HasBuilding(TempleBuilding))
		{
			for (FPersonHandle H : Staff)
			{
				const FPerson* Person = World.GetEntities().FindPerson(H);
				if (!Person || !Person->MainGod.IsSet() || !XWInterests::IsAdept(World, H, CraftRite)) { continue; }
				XWNetwork::Add(World, FNetNode::Of(Person->MainGod), GazeKind, FNetNode::Of(H), P.TempleGazePerTurn, TEXT("GrandTemple"));
			}
		}

		// 古树林静修：信仰度、喜悦
		if (Craft == CraftContemplation)
		{
			for (FPersonHandle H : Staff)
			{
				const FPerson* Person = World.GetEntities().FindPerson(H);
				if (!Person) { continue; }
				if (Person->MainGod.IsSet()) { XWStances::AddFaith(World, H, Person->MainGod, P.HermitFaithPerTurn, TEXT("Contemplation")); }
				XWNetwork::Add(World, FNetNode::Of(H), JoyKind, FNetNode::MakeSelf(), P.HermitJoyPerTurn, TEXT("Contemplation"));
			}
		}
	}
}

void TickYear(FXWWorld& World)
{
	const FPostsParams& P = PostsParams();
	const FCityRegistry& Cities = World.GetCities();
	TArray<FCityHandle> AllCities;
	Cities.GetAllCities(AllCities);   // 注册表序：确定
	for (FCityHandle CityHandle : AllCities)
	{
		const FCity* City = Cities.Find(CityHandle);
		if (!City) { continue; }

		// 朝见：首都有王座大厅时，各城城主对王忠诚、好感 +
		const FPersonHandle King = World.GetKingOf(City->Civilization);
		const FCityHandle Capital = Cities.GetCapitalOf(City->Civilization);
		if (King.IsSet() && XWGovernor::GetGovernor(World, *City).IsSet() && XWGovernor::GetGovernor(World, *City) != King && Capital.IsSet() && CityHasBuilding(World, Capital, AudienceBuilding))
		{
			XWNetwork::Add(World, FNetNode::Of(XWGovernor::GetGovernor(World, *City)), LoyaltyKind, FNetNode::Of(King), P.AudienceLoyalty, TEXT("Audience"));
			XWNetwork::Add(World, FNetNode::Of(XWGovernor::GetGovernor(World, *City)), AffectionKind, FNetNode::Of(King), P.AudienceAffection, TEXT("Audience"));
		}

		// 比武场（3d-6）：城里的非凡者按力量 + 敏捷比，第一名赢第二名
		if (CityHasBuilding(World, CityHandle, ArenaBuilding))
		{
			TArray<FPersonHandle> Fighters;
			for (FPersonHandle H : City->Citizens)
			{
				const FPerson* F = World.GetEntities().FindPerson(H);
				if (F && F->IsStanding() && F->Rank >= ESequenceRank::Believer) { Fighters.Add(H); }
			}
			if (Fighters.Num() >= 2)
			{
				auto Score = [&World](FPersonHandle H) { const FPerson* F = World.GetEntities().FindPerson(H); return F->GetEffectiveAttribute(EAttribute::Strength) + F->GetEffectiveAttribute(EAttribute::Agility); };
				Algo::StableSortBy(Fighters, [&Score](FPersonHandle H) { return -Score(H); });   // 同分取先登记的
				const FPersonHandle Winner = Fighters[0];
				const FPersonHandle Loser = Fighters[1];
				XWNetwork::Add(World, FNetNode::Of(Loser), RivalryKind, FNetNode::Of(Winner), P.ArenaRivalry, TEXT("Tourney"));
				XWNetwork::Add(World, FNetNode::Of(Winner), RespectKind, FNetNode::Of(Loser), P.ArenaRespect, TEXT("Tourney"));
				const int32 Slaughter = XWInterests::Find(TEXT("Desire.Slaughter"));
				const int32 Rage = XWInterests::Find(TEXT("Desire.Rage"));
				World.GetGods().ForEachGod([&World, &P, Winner, Slaughter, Rage](FGodHandle G, const FGod&)
				{
					const float Love = FMath::Max(XWNetwork::Get(World, FNetNode::Of(G), DesireKind, FNetNode::OfInterest(Slaughter)),
						XWNetwork::Get(World, FNetNode::Of(G), DesireKind, FNetNode::OfInterest(Rage)));   // 所爱的权重 × 100
					if (Love > 0.0f) { XWNetwork::Add(World, FNetNode::Of(G), GazeKind, FNetNode::Of(Winner), P.ArenaGaze * Love / 100.0f, TEXT("Tourney")); }
				});
			}
		}

		// 行会会馆（3d-6）：开到这座城的外国商路，两国互相认识，对方对本国好感 +
		if (CityHasBuilding(World, CityHandle, GuildBuilding))
		{
			const TArray<FTradeRoute> Routes = World.TradeRoutes;
			for (const FTradeRoute& R : Routes)
			{
				const FCity* Home = Cities.Find(R.HomeCity);
				if (R.TargetCity != CityHandle || !Home || Home->Civilization == City->Civilization || !Home->Civilization.IsSet() || !City->Civilization.IsSet()) { continue; }
				XWNetwork::SetLabel(World, FNetNode::Of(Home->Civilization), TEXT("Met"), FNetNode::Of(City->Civilization), true, TEXT("GuildHall"));
				XWNetwork::SetLabel(World, FNetNode::Of(City->Civilization), TEXT("Met"), FNetNode::Of(Home->Civilization), true, TEXT("GuildHall"));
				XWRelations::AddOpinion(World, Home->Civilization, City->Civilization, EOpinionSource::TradedWithUs, P.GuildHallGoodwill);
			}
		}

		// 信仰场所：有旧日方尖碑的城，每个市民对本国主神信仰度 +
		const FCivilization* Civ = World.GetEntities().FindCivilization(City->Civilization);
		if (Civ && Civ->PrimaryGod.IsSet() && CityHasBuilding(World, CityHandle, WorshipBuilding))
		{
			const TArray<FPersonHandle> Citizens = City->Citizens;
			for (FPersonHandle H : Citizens) { XWStances::AddFaith(World, H, Civ->PrimaryGod, P.MonumentFaithPerYear, TEXT("Worship")); }
		}
	}
}

void Describe(const FXWWorld& World, TArray<FString>& OutLines)
{
	int32 Holders = 0, Adepts = 0, Apprentices = 0;
	TArray<FName> CraftOrder;
	TArray<int32> CraftCount;
	TArray<FCityHandle> Cities;
	World.GetCities().GetAllCities(Cities);
	for (FCityHandle CH : Cities)
	{
		const FCity* City = World.GetCities().Find(CH);
		if (!City) { continue; }
		TArray<FDistrictHandle> Districts;
		World.GetDistricts().GetDistrictsOf(CH, Districts);
		for (FDistrictHandle DH : Districts)
		{
			const FName Craft = GetPostCraft(World, DH);
			const FDistrict* D = World.GetDistricts().Find(DH);
			if (Craft.IsNone() || !D) { continue; }
			int32 CraftIndex = CraftOrder.IndexOfByKey(Craft);
			if (CraftIndex == INDEX_NONE) { CraftIndex = CraftOrder.Add(Craft); CraftCount.Add(0); }
			FString Line;
			for (FPersonHandle H : D->Specialists)
			{
				const FPerson* P = World.GetEntities().FindPerson(H);
				if (!P) { continue; }
				const bool bAdept = XWInterests::IsAdept(World, H, Craft);
				const FPersonHandle Mentor = FindMentor(World, H);
				const FPerson* M = World.GetEntities().FindPerson(Mentor);
				++Holders; ++CraftCount[CraftIndex];
				if (bAdept) { ++Adepts; }
				if (M) { ++Apprentices; }
				Line += FString::Printf(TEXT(" %s(%d%s%s)"), *P->Name, XWInterests::GetProficiency(World, H, Craft), bAdept ? TEXT(", adept") : TEXT(""),
					M ? *FString::Printf(TEXT(", mentor %s"), *M->Name) : TEXT(""));
			}
			OutLines.Add(FString::Printf(TEXT("%s %s: %d/%d%s"), *City->Name, *Craft.ToString(), D->Specialists.Num(), World.GetDistricts().GetSpecialistSlots(DH), *Line));
		}
	}
	FString Crafts;
	for (int32 I = 0; I < CraftOrder.Num(); ++I) { Crafts += FString::Printf(TEXT(" %s %d"), *CraftOrder[I].ToString(), CraftCount[I]); }
	OutLines.Add(FString::Printf(TEXT("total holders %d | adepts %d | apprentices %d |%s"), Holders, Adepts, Apprentices, *Crafts));
}

} // namespace XWBuildingPosts
