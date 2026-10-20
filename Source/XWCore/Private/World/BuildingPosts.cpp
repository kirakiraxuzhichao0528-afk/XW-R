// Copyright Epic Games, Inc. All Rights Reserved.

#include "World/BuildingPosts.h"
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

	/** 效果骨架的来源「岗位」：学者给术式研究点、熟手守卫给城墙减伤加成（3d-4） */
	void ProvidePosts(const FXWWorld& World, const FModifierTarget& Target, TArray<FModifierHit>& Out)
	{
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
		const FPersonHandle King = Cities.GetKingOf(City->Civilization);
		const FCityHandle Capital = Cities.GetCapitalOf(City->Civilization);
		if (King.IsSet() && City->Governor.IsSet() && City->Governor != King && Capital.IsSet() && CityHasBuilding(World, Capital, AudienceBuilding))
		{
			XWNetwork::Add(World, FNetNode::Of(City->Governor), LoyaltyKind, FNetNode::Of(King), P.AudienceLoyalty, TEXT("Audience"));
			XWNetwork::Add(World, FNetNode::Of(City->Governor), AffectionKind, FNetNode::Of(King), P.AudienceAffection, TEXT("Audience"));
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
