// Copyright Epic Games, Inc. All Rights Reserved.

#include "World/YogStart.h"
#include "World/Kin.h"
#include "World/Stances.h"

#include "Core/XWData.h"
#include "Dom/JsonObject.h"
#include "Entity/CityRegistry.h"
#include "Entity/EntityRegistry.h"
#include "Entity/GodRegistry.h"
#include "Entity/GodTypes.h"
#include "Entity/PersonTemplate.h"
#include "Entity/PersonTypes.h"
#include "Movement/MovementRules.h"
#include "World/CivilizationBirth.h"
#include "World/ReasonPool.h"
#include "World/WorldEvents.h"
#include "World/Era.h"
#include "World/XWWorld.h"
#include "Core/XWText.h"

/** 英文 Id（日语版 T-1e）：场景的 Expect 写它 */
const TCHAR* GetYogStartResultId(EYogStartResult Result)
{
	switch (Result)
	{
	case EYogStartResult::Ok:             return TEXT("Ok");
	case EYogStartResult::AlreadyFounded: return TEXT("AlreadyFounded");
	case EYogStartResult::NoPlayerGod:    return TEXT("NoPlayerGod");
	case EYogStartResult::BadSite:        return TEXT("BadSite");
	case EYogStartResult::EmptyName:      return TEXT("EmptyName");
	case EYogStartResult::NoCivilization: return TEXT("NoCivilization");
	case EYogStartResult::ChildBorn:      return TEXT("ChildBorn");
	case EYogStartResult::BadIndex:       return TEXT("BadIndex");
	case EYogStartResult::NoRoom:         return TEXT("NoRoom");
	default:                              return TEXT("?");
	}
}

const TCHAR* GetYogStartResultName(EYogStartResult Result)
{
	switch (Result)
	{
	case EYogStartResult::Ok:             return XWText::Ptr(TEXT("Enum.EYogStartResult.Ok"));
	case EYogStartResult::AlreadyFounded: return XWText::Ptr(TEXT("Enum.EYogStartResult.AlreadyFounded"));
	case EYogStartResult::NoPlayerGod:    return XWText::Ptr(TEXT("Enum.EYogStartResult.NoPlayerGod"));
	case EYogStartResult::BadSite:        return XWText::Ptr(TEXT("Enum.EYogStartResult.BadSite"));
	case EYogStartResult::EmptyName:      return XWText::Ptr(TEXT("Enum.EYogStartResult.EmptyName"));
	case EYogStartResult::NoCivilization: return XWText::Ptr(TEXT("Enum.EYogStartResult.NoCivilization"));
	case EYogStartResult::ChildBorn:      return XWText::Ptr(TEXT("Enum.EYogStartResult.ChildBorn"));
	case EYogStartResult::BadIndex:       return XWText::Ptr(TEXT("Enum.EYogStartResult.BadIndex"));
	case EYogStartResult::NoRoom:         return XWText::Ptr(TEXT("Enum.EYogStartResult.NoRoom"));
	default:                              return TEXT("?");
	}
}

namespace XWYogStart
{
namespace
{
	const TCHAR* ProtagonistFile = TEXT("Protagonist.json");
	/** 亚当之子的人物模板（`PersonTemplates.json`） */
	const TCHAR* ChildTemplate = TEXT("AdamChild");

	FProtagonistDef& Storage() { static FProtagonistDef D; return D; }
	bool& Loaded() { static bool b = false; return b; }

	void Load(TArray<FString>& OutErrors)
	{
		FProtagonistDef Def;
		TSharedPtr<FJsonObject> Root;
		if (XWData::LoadJson(ProtagonistFile, Root, OutErrors))
		{
			Def.Name = XWText::Has(TEXT("Protagonist.Name")) ? XWText::Str(TEXT("Protagonist.Name")) : FString();   // 名字在文字表（日语版 T-7）；起名那一刻的语言，存进世界后不跟着换
			if (Def.Name.TrimStartAndEnd().IsEmpty()) { OutErrors.Add(TEXT("text table has no Protagonist.Name")); }
			FString Gender;
			if (!Root->TryGetStringField(TEXT("gender"), Gender) || !XWData::FindEnumByName(Gender, &GetGenderId, Def.Gender)) { OutErrors.Add(FString::Printf(TEXT("%s gender must be Male or Female"), ProtagonistFile)); }
			if (!Root->TryGetNumberField(TEXT("age"), Def.Age) || Def.Age <= 0) { OutErrors.Add(FString::Printf(TEXT("%s age must be a positive integer"), ProtagonistFile)); }
			double Capacity = 0.0;
			if (!Root->TryGetNumberField(TEXT("reasonCapacity"), Capacity) || Capacity <= 0.0) { OutErrors.Add(FString::Printf(TEXT("%s reasonCapacity must be positive"), ProtagonistFile)); }
			Def.ReasonCapacity = (float)Capacity;
			const TSharedPtr<FJsonObject>* Growth = nullptr;
			if (!Root->TryGetObjectField(TEXT("attributeGrowth"), Growth)) { OutErrors.Add(FString::Printf(TEXT("%s missing attributeGrowth (keyed by attribute Id)"), ProtagonistFile)); }
			else
			{
				for (int32 A = 0; A < (int32)EAttribute::Num; ++A)
				{
					double Value = 0.0;
					if (!(*Growth)->TryGetNumberField(GetAttributeId((EAttribute)A), Value) || Value <= 0.0)
					{
						OutErrors.Add(FString::Printf(TEXT("%s attributeGrowth missing \"%s\" or not positive"), ProtagonistFile, GetAttributeName((EAttribute)A)));
						continue;
					}
					Def.Growth[A] = (float)Value;
				}
			}
		}
		Storage() = MoveTemp(Def);
		Loaded() = true;
	}

	FXWDataTableRegistrar GTable(TEXT("Protagonist"), [](TArray<FString>& OutErrors)
	{
		Load(OutErrors);
		if (!XWPersonTemplates::Find(FName(ChildTemplate))) { OutErrors.Add(FString::Printf(TEXT("PersonTemplates.json has no template \"%s\" (used for the Adam child)"), ChildTemplate)); }
	});
	FXWTextRefreshRegistrar GText([]() { if (Loaded() && XWText::Has(TEXT("Protagonist.Name"))) { Storage().Name = XWText::Str(TEXT("Protagonist.Name")); } });   // 切语言时重填（日语版 T-7）：开局前切了语言，主角用新语言的名字

	/** 开局用的随机流：按世界种子定（不消耗世界的随机流），Salt 区分用途 */
	FRandomStream StartStream(const FXWWorld& World, int32 Salt)
	{
		return FRandomStream((int32)HashCombine(GetTypeHash(World.GetWorldSeed()), GetTypeHash(Salt)));
	}

	/** 这一格能不能站人建城：建城的合法判定 + 站得住 + 没人 */
	bool IsFreeSite(const FXWWorld& World, int32 Tile)
	{
		return WhyNotSite(World, Tile).IsEmpty();
	}

	/** 首都旁边第一块能站的空格：先挨着的一圈，再往外一圈（格子序） */
	int32 FindChildTile(const FXWWorld& World, int32 Center)
	{
		for (int32 Radius = 1; Radius <= 2; ++Radius)
		{
			TArray<int32> Ring;
			World.GetGrid().GetSpiral(Center, Radius, Ring);
			for (int32 Tile : Ring)
			{
				if (Tile == Center || !World.GetGrid().IsValidIndex(Tile) || World.GetGrid().GetDistance(Center, Tile) != Radius) { continue; }
				if (World.GetOccupancy().IsOccupied(Tile) || World.IsCityCenter(Tile)) { continue; }
				if (XWMovement::IsStandable(World.GetMap(), Tile, World.MovementParams)) { return Tile; }
			}
		}
		return INDEX_NONE;
	}
}

const FProtagonistDef& GetProtagonist()
{
	if (!Loaded())
	{
		TArray<FString> Errors;
		Load(Errors);
		XWData::LogErrors(TEXT("Protagonist"), Errors);
	}
	return Storage();
}

FString WhyNotSite(const FXWWorld& World, int32 Tile)
{
	if (!World.GetGrid().IsValidIndex(Tile)) { return XWText::Str(TEXT("YogStart.NotOnMap")); }
	const FTile& T = World.GetMap().GetTile(Tile);
	if (T.IsWater()) { return XWText::Str(TEXT("YogStart.Water")); }
	if (T.Elevation == EElevationType::Mountains) { return XWText::Str(TEXT("YogStart.Mountains")); }
	if (T.Landmark.IsValid() || World.GetMap().HasConstructedWonder(Tile)) { return XWText::Str(TEXT("YogStart.Landmark")); }
	if (World.GetCities().GetTileOwner(Tile).IsSet()) { return XWText::Str(TEXT("YogStart.Territory")); }
	TArray<FCityHandle> Cities;
	World.GetCities().GetAllCities(Cities);
	for (FCityHandle H : Cities)
	{
		const FCity* City = World.GetCities().Find(H);
		if (City && World.GetGrid().GetDistance(Tile, City->CenterTile) < World.CityParams.MinDistanceBetweenCities)
		{
			return XWText::Fmt(TEXT("YogStart.TooClose"), TEXT("City"), FText::FromString(City->Name), TEXT("Gap"), XWText::Int(World.CityParams.MinDistanceBetweenCities - 1));
		}
	}
	if (!XWMovement::IsStandable(World.GetMap(), Tile, World.MovementParams)) { return XWText::Str(TEXT("YogStart.NotStandable")); }
	if (World.GetOccupancy().IsOccupied(Tile)) { return XWText::Str(TEXT("YogStart.Occupied")); }
	// 上面说的原因和建城的合法判定要一致；万一判定多了新条件，至少别放过去
	if (!World.GetCities().IsValidCitySite(Tile, World.GetMap(), World.GetGrid(), World.CityParams)) { return XWText::Str(TEXT("YogStart.Invalid")); }
	return FString();
}

FString SuggestCityName(const FXWWorld& World)
{
	const FGod* God = World.GetGods().Find(World.GetGods().FindPlayerGod());
	const FString Name = God ? XWPantheonContent::GetAncientCivilizationName(God->Pathway) : FString();
	return Name.IsEmpty() ? XWText::Str(TEXT("Name.DefaultCapital")) : Name;
}

FCivilizationHandle FindYogCivilization(const FXWWorld& World)
{
	TArray<FCivilizationHandle> Civs;
	World.GetEntities().GetAllCivilizations(Civs);
	for (FCivilizationHandle Civ : Civs) { if (World.IsPlayerControlled(Civ)) { return Civ; } }
	return FCivilizationHandle();
}

EYogStartResult CheckFound(const FXWWorld& World, int32 Tile, const FString& CityName)
{
	if (FindYogCivilization(World).IsSet()) { return EYogStartResult::AlreadyFounded; }
	if (!World.GetGods().FindPlayerGod().IsSet()) { return EYogStartResult::NoPlayerGod; }
	if (CityName.TrimStartAndEnd().IsEmpty()) { return EYogStartResult::EmptyName; }
	if (!IsFreeSite(World, Tile)) { return EYogStartResult::BadSite; }
	return EYogStartResult::Ok;
}

EYogStartResult Found(FXWWorld& World, int32 Tile, const FString& InCityName, FCivilizationHandle* OutCiv)
{
	const FString CityName = InCityName.TrimStartAndEnd();
	const EYogStartResult Check = CheckFound(World, Tile, CityName);
	if (Check != EYogStartResult::Ok) { return Check; }

	// 犹格文明：文明名 = 首都名（用户 2026-10-09 定甲），绑犹格（同开国者建国，走 `BindPrimaryFaith`）
	FCivilization CivData;
	CivData.Name = CityName;
	CivData.StartTile = Tile;
	const FCivilizationHandle Civ = World.GetEntities().AddCivilization(MoveTemp(CivData));
	if (!Civ.IsSet()) { return EYogStartResult::BadSite; }
	XWHoldings::Set(World, FHolder::Treasury(Civ), EYieldType::Gold, World.InitialTreasuryGold, TEXT("Start"));
	World.GetKnowledgeSystemMutable().InitializeCivilization(Civ, World.GetGrid().GetWidth(), World.GetGrid().GetHeight());
	World.GetGods().BindPrimaryFaith(World.GetGods().FindPlayerGod(), Civ, World.GetEntities());

	// 主角：默认模板打底（运行时字段都有），再换成 `Protagonist.json` 的固定数据
	FRandomStream Stream = StartStream(World, 1);
	FPerson Person = XWPersonTemplates::RollDefault(Stream);
	const FProtagonistDef& Def = GetProtagonist();
	const float Base = XWPersonTemplates::GetDefault().AttributeBase;
	Person.Name = Def.Name;
	Person.bProtagonist = true;   // 犹格·索托斯（C-1a）
	Person.Gender = Def.Gender;
	Person.Age = Def.Age;
	Person.ReasonCapacity = Def.ReasonCapacity;   // 申请额：下面按池子实付回写
	for (int32 A = 0; A < (int32)EAttribute::Num; ++A)
	{
		Person.Attributes.Growth[A] = Def.Growth[A];
		Person.Attributes.Values[A] = Base * Def.Growth[A];
	}
	Person.State = EPersonState::OnMap;
	Person.TileIndex = Tile;
	Person.MovementLeft = Person.MaxMovement;
	const FPersonHandle Hero = World.GetEntities().AddPerson(Civ, MoveTemp(Person));
	if (!Hero.IsSet() || !World.PlacePersonAt(Hero, Tile))
	{
		if (Hero.IsSet()) { World.GetEntities().RemovePerson(Hero); }
		World.GetGods().OnCivilizationLost(Civ);
		World.GetEntities().RemoveCivilization(Civ);
		return EYogStartResult::BadSite;
	}
	if (FPerson* Spawned = World.GetEntities().FindPerson(Hero)) { XWReason::DrawCapacityFromPool(*Spawned, World.GetReasonPool()); }
	XWStances::SetBelief(World, Hero, World.GetGods().FindPlayerGod(), TEXT("Start"));   // 主角信犹格：登记之后走立场入口（重做落地 1c）

	// 主角建城入城：犹格文明不等律令，他当场就是城主（首都城主 = 王；`FoundCityAt` 里的例外）
	const FCityHandle City = World.FoundCityAt(Tile, Civ, CityName, Hero);
	if (!City.IsSet())
	{
		UE_LOG(LogTemp, Error, TEXT("[XW] Yog capital could not be founded (tile %d): the check and the founding rule disagree"), Tile);
		World.KillPerson(Hero);   // 理性还池子
		World.GetGods().OnCivilizationLost(Civ);
		World.GetEntities().RemoveCivilization(Civ);
		return EYogStartResult::BadSite;
	}
	World.RefreshAllKnowledge();
	World.AdamOffers = 0;
	World.AdamOfferEras.Reset();
	World.AdamChildrenBorn = 0;
	if (World.GetEntities().FindCivilization(Civ)) { OfferAdamChild(World, (int32)XWEra::GetEra(World)); }   // 开局那一个算这个时代的（C-4）
	UE_LOG(LogTemp, Display, TEXT("[XW] Yog civilization %s born: %s founded the capital at tile %d"), *CityName, *Def.Name, Tile);
	if (OutCiv) { *OutCiv = Civ; }
	return EYogStartResult::Ok;
}

void RecommendSites(const FXWWorld& World, int32 Count, TArray<int32>& OutTiles)
{
	OutTiles.Reset();
	struct FSite { int32 Tile; float Score; };
	TArray<FSite> Sites;
	const int32 TileCount = World.GetGrid().GetTileCount();
	for (int32 Tile = 0; Tile < TileCount; ++Tile)
	{
		if (IsFreeSite(World, Tile)) { Sites.Add({ Tile, XWCivBirth::ScoreCitySite(Tile, World) }); }
	}
	Sites.Sort([](const FSite& A, const FSite& B) { return A.Score != B.Score ? A.Score > B.Score : A.Tile < B.Tile; });
	for (int32 I = 0; I < Sites.Num() && OutTiles.Num() < Count; ++I)
	{
		const int32 Tile = Sites[I].Tile;
		const bool bTooClose = OutTiles.ContainsByPredicate([&World, Tile](int32 Picked) { return World.GetGrid().GetDistance(Picked, Tile) < World.CityParams.MinDistanceBetweenCities; });
		if (!bTooClose) { OutTiles.Add(Tile); }
	}
}

void RollChildren(const FXWWorld& World, TArray<FPerson>& Out)
{
	Out.Reset();
	const FPersonTemplate* Template = XWPersonTemplates::Find(FName(ChildTemplate));
	if (!Template) { return; }
	FRandomStream Stream = StartStream(World, 2 + 1000 * World.AdamChildrenBorn);   // 第几次换一批（开局那一次同以前，C-4）
	for (int32 I = 0; I < FMath::Max(1, World.YogStartParams.ChildCandidates); ++I) { Out.Add(XWPersonTemplates::Roll(*Template, Stream)); }
}

bool OfferAdamChild(FXWWorld& World, int32 Era)
{
	if (World.AdamOfferEras.Contains(Era)) { return false; }
	World.AdamOfferEras.Add(Era);
	++World.AdamOffers;
	UE_LOG(LogTemp, Display, TEXT("[XW] Adam can bear another person (era %d, %d stored)"), Era, World.AdamOffers);
	return true;
}

EYogStartResult BirthChild(FXWWorld& World, int32 Index, const FString& Name, FPersonHandle* OutPerson)
{
	const FCivilizationHandle Civ = FindYogCivilization(World);
	if (!Civ.IsSet()) { return EYogStartResult::NoCivilization; }
	if (World.AdamOffers <= 0) { return EYogStartResult::ChildBorn; }   // 没有孕育机会了（C-4）
	TArray<FPerson> Candidates;
	RollChildren(World, Candidates);
	if (!Candidates.IsValidIndex(Index)) { return EYogStartResult::BadIndex; }
	const FCity* Capital = World.GetCities().Find(World.GetCities().GetCapitalOf(Civ));
	if (!Capital) { return EYogStartResult::NoCivilization; }
	const int32 Tile = FindChildTile(World, Capital->CenterTile);   // 城外没地方就进城（C-4）

	FPerson Person = Candidates[Index];
	if (!Name.TrimStartAndEnd().IsEmpty()) { Person.Name = Name.TrimStartAndEnd(); }
	Person.State = Tile != INDEX_NONE ? EPersonState::OnMap : EPersonState::InCity;
	Person.TileIndex = INDEX_NONE;
	Person.MovementLeft = Person.MaxMovement;
	Person.bAdamChild = true;   // 人页、人物面板标出来（A-8f）
	const FPersonHandle Child = World.GetEntities().AddPerson(Civ, MoveTemp(Person));
	if (Child.IsSet()) { XWStances::SetBelief(World, Child, World.GetGods().FindPlayerGod(), TEXT("Start")); }   // 亚当之子信犹格：登记之后走立场入口（重做落地 1c）
	XWKin::SetAdamAsParent(World, Child);   // 亲属记亚当为父母、推算时跳过（第一版落地 L5c）
	const bool bPlaced = Child.IsSet() && (Tile != INDEX_NONE
		? World.PlacePersonAt(Child, Tile)
		: World.GetCities().AddCitizen(World.GetCities().GetCapitalOf(Civ), Child, World.GetEntities()));
	if (!bPlaced)
	{
		if (Child.IsSet()) { World.GetEntities().RemovePerson(Child); }
		return EYogStartResult::NoRoom;
	}
	--World.AdamOffers;
	++World.AdamChildrenBorn;
	if (FPerson* Spawned = World.GetEntities().FindPerson(Child)) { XWReason::DrawCapacityFromPool(*Spawned, World.GetReasonPool()); }
	XWEvents::Signal(World, TEXT("Born"), Child);   // 碎片剧情（同亚当生人）
	World.RefreshAllKnowledge();
	if (const FPerson* P = World.GetEntities().FindPerson(Child))
	{
		UE_LOG(LogTemp, Display, TEXT("[XW] Adam bore %s (reason capacity %.0f), standing at tile %d"), *P->Name, P->ReasonCapacity, Tile);
	}
	if (OutPerson) { *OutPerson = Child; }
	return EYogStartResult::Ok;
}

namespace
{
	/** 世界进入新时代：犹格文明已经在了就让亚当孕育一人（C-4；重做落地 3a 起按全世界的时代，听世界事件） */
	void YogOnEvent(FXWWorld& World, const FWorldEvent& Event)
	{
		if (Event.Kind == EWorldEventKind::EraChanged && FindYogCivilization(World).IsSet()) { OfferAdamChild(World, Event.Count); }
	}

	/** 主角死了：灭亡结局（第一版落地 L2d，用户定；城丢光、人散了都不算）。死因细分与本朝史在 L8a */
	void YogOnDeath(FXWWorld& World, FPersonHandle Dead, FPersonHandle Slayer, FName Cause)
	{
		const FPerson* Person = World.GetEntities().FindPerson(Dead);
		if (!Person || !Person->bProtagonist || World.bGameOver) { return; }
		const FPerson* Killer = World.GetEntities().FindPerson(Slayer);
		World.bGameOver = true;
		World.EndingWho = Person->Name;
		World.EndingSlayer = Killer ? Killer->Name : FString();
		World.EndingCause = !Cause.IsNone() ? Cause : Killer ? FName(TEXT("Slain")) : FName(TEXT("Other"));
		UE_LOG(LogTemp, Display, TEXT("[XW] The protagonist %s died (%s%s%s); game over"), *Person->Name, *World.EndingCause.ToString(),
			Killer ? TEXT(", by ") : TEXT(""), Killer ? *Killer->Name : TEXT(""));
	}

	FXWEventListenerRegistrar GYogListener(&YogOnEvent, nullptr, &YogOnDeath);
}

} // namespace XWYogStart
