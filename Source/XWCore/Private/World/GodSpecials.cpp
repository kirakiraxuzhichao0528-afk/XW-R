// Copyright Epic Games, Inc. All Rights Reserved.

#include "World/GodSpecials.h"

#include "Core/XWData.h"
#include "Core/XWRandom.h"
#include "Entity/BuildingTypes.h"
#include "Entity/CityRegistry.h"
#include "Entity/CivilizationTypes.h"
#include "Entity/DistrictRegistry.h"
#include "Entity/DistrictTypes.h"
#include "Entity/EntityRegistry.h"
#include "Entity/GodRegistry.h"
#include "Entity/GodTypes.h"
#include "Progress/ProgressTree.h"
#include "Vision/CivilizationKnowledge.h"
#include "World/Aging.h"
#include "World/BuildingModifiers.h"
#include "World/CombatStats.h"
#include "World/Gaze.h"
#include "World/GodDistricts.h"
#include "World/Governor.h"
#include "World/Holdings.h"
#include "World/ImprovementTypes.h"
#include "World/Improving.h"
#include "World/Modifiers.h"
#include "World/Monsters.h"
#include "World/Network.h"
#include "World/Relations.h"
#include "World/Spatial.h"
#include "World/Stances.h"
#include "World/UnitActions.h"
#include "World/WorldEvents.h"
#include "World/XWWorld.h"
#include "World/YieldTypes.h"
#include "Core/XWDiag.h"

namespace XWGodSpecials
{

namespace
{
	FName PathwayOf(const FXWWorld& World, FCivilizationHandle Civ)
	{
		const FCivilization* C = World.GetEntities().FindCivilization(Civ);
		return C ? C->Pathway : FName();
	}

	FName BuildingReplaced(FName Id) { const FBuildingDef* Def = XWBuilding::Find(Id); return Def ? Def->Replaces : FName(); }

	FXWReplacedRegistrar GBuildingReplaced(EUnlockType::Building, &BuildingReplaced);

	/** 跨表：UniqueTo 要是途径表里的途径 */
	struct FCheck
	{
		FCheck()
		{
			XWData::RegisterCheck(TEXT("God specials"), [](TArray<FString>& OutErrors)
			{
				for (const FBuildingDef& D : XWBuilding::GetAll())
				{
					if (!D.UniqueTo.IsNone() && !XWPantheonContent::FindPathway(D.UniqueTo))
					{
						OutErrors.Add(FString::Printf(TEXT("Buildings.csv building \"%s\" UniqueTo \"%s\" is not a pathway"), *D.Id.ToString(), *D.UniqueTo.ToString()));
					}
				}
			});
		}
	} GCheck;

	// ------------------------------------------------------------------
	// 小工具
	// ------------------------------------------------------------------

	const FName TerrorKind(TEXT("Terror"));
	const FName DespairKind(TEXT("Despair"));
	const FName IdentityKind(TEXT("Identification"));
	const FName StoneEyeCounter(TEXT("StoneEyeSeen"));
	const FName LeftNestCounter(TEXT("LeftSerpentNest"));

	/** 范围目录里的半径（`Ranges.csv`，`C0-15`）；读不到用 Fallback */
	int32 RangeRadius(FName Id, int32 Fallback)
	{
		const FRangeDef* R = XWSpatial::FindRange(Id);
		return R ? R->Radius : Fallback;
	}

	/** 一个区域里的楼无条件给的某个效果合计（这一栋楼的效果按它所在的区域格结算：焚炉、静眠林、梦殿、哈斯塔书阁），加上专属区域自己的（神的专属区域） */
	float DistrictValue(const FDistrict& D, FName Effect)
	{
		float Sum = XWGodDistricts::GetOwnValue(D, Effect);
		for (const FDistrictBuilding& B : D.Buildings) { Sum += XWBuildingModifiers::GetOwnValue(B.Id, Effect); }
		return Sum;
	}

	/** 每座城的每个区域，按注册表序（确定性） */
	template <typename TFunc>
	void ForEachDistrict(const FXWWorld& World, TFunc&& Func)
	{
		TArray<FCityHandle> Cities;
		World.GetCities().GetAllCities(Cities);
		for (FCityHandle CityHandle : Cities)
		{
			TArray<FDistrictHandle> Districts;
			World.GetDistricts().GetDistrictsOf(CityHandle, Districts);
			for (FDistrictHandle DH : Districts)
			{
				if (const FDistrict* D = World.GetDistricts().Find(DH)) { Func(CityHandle, *D); }
			}
		}
	}

	/** 心境（对象是自己）加一笔，同一事由一年内并成一笔 */
	void AddMood(FXWWorld& World, FPersonHandle Person, FName Kind, float Amount, FName Reason)
	{
		if (Amount <= 0.0f) { return; }
		FRelationWriteOptions Options;
		Options.Reason = Reason;
		Options.MergeTurns = FMath::Max(1, XWParams::Get<FAgingParams>().TurnsPerYear);
		XWNetwork::Add(World, FNetNode::Of(Person), Kind, FNetNode::MakeSelf(), Amount, Options);
	}

	/** 由世界种子、用途、回合、格算出的 0~1（不动任何一条随机流，`C0-04`） */
	float HashRoll(const FXWWorld& World, uint32 Purpose, int32 Tile, uint32 Salt = 0)
	{
		const int32 Seed = XWRandom::Seed(World.GetWorldSeed(), Purpose, (uint32)World.GetCurrentTurn(), (uint32)Tile ^ (Salt << 20));
		return (float)((uint32)Seed % 1000000u) / 1000000.0f;
	}

	const FImprovementDef* WorkingDef(const FXWWorld& World, int32 Tile)
	{
		return World.GetGrid().IsValidIndex(Tile) ? XWImprovements::Find(World.GetMap().GetTile(Tile).GetWorkingImprovement()) : nullptr;
	}

	// ------------------------------------------------------------------
	// 每回合
	// ------------------------------------------------------------------

	/** 焚炉（`NeighborFireChance`）：每回合按几率烧掉区域格相邻的一处改良（破坏，能修） */
	void TickFire(FXWWorld& World)
	{
		TArray<int32> Targets;
		ForEachDistrict(World, [&World, &Targets](FCityHandle, const FDistrict& D)
		{
			const float Chance = DistrictValue(D, TEXT("NeighborFireChance"));
			if (Chance <= 0.0f || HashRoll(World, 0x46495245u /*FIRE*/, D.TileIndex) >= Chance / 100.0f) { return; }
			TArray<int32> Around;
			World.GetGrid().GetNeighbors(D.TileIndex, Around);
			TArray<int32> Burnable;
			for (int32 T : Around) { if (T != INDEX_NONE && WorkingDef(World, T)) { Burnable.Add(T); } }
			if (Burnable.Num() > 0) { Targets.Add(Burnable[FMath::FloorToInt(HashRoll(World, 0x46495245u, D.TileIndex, 1) * Burnable.Num()) % Burnable.Num()]); }
		});
		for (int32 T : Targets)
		{
			UE_LOG(LogTemp, Log, TEXT("[XW] An ember forge's sparks set tile %d ablaze"), T);
			XWImprove::Pillage(World, T);
		}
	}

	/** 祭潮渔场（`BattleFaith`）：附近（Hex3）有本国人这回合交手，所属城信仰 +（一处渔场一回合一次） */
	void TickBattleFaith(FXWWorld& World)
	{
		const int32 Radius = RangeRadius(TEXT("Hex3"), 3);
		const int32 Turn = World.GetCurrentTurn();
		TArray<FCityHandle> Cities;
		World.GetCities().GetAllCities(Cities);
		for (FCityHandle CityHandle : Cities)
		{
			const FCity* City = World.GetCities().Find(CityHandle);
			if (!City) { continue; }
			const FCivilizationHandle Civ = City->Civilization;
			float Gain = 0.0f;
			for (int32 T : City->OwnedTiles)
			{
				const FImprovementDef* Def = WorkingDef(World, T);
				const float Faith = Def ? Def->GetSpecial(TEXT("BattleFaith")) : 0.0f;
				if (Faith <= 0.0f) { continue; }
				TArray<FSpatialPersonHit> Near;
				XWSpatial::GetPeopleWithin(World, T, Radius, ESpatialDistance::Hex, Near, [&World, Civ, Turn](FPersonHandle H)
				{
					const FPerson* P = World.GetEntities().FindPerson(H);
					return P && !P->IsMonster() && P->Civilization == Civ && P->LastEngagedTurn == Turn;
				});
				if (Near.Num() > 0) { Gain += Faith; }
			}
			if (Gain > 0.0f) { XWHoldings::Earn(World, XWHoldings::OfCity(World, CityHandle), EYieldType::Faith, Gain, TEXT("TideFishery")); }
		}
	}

	/** 静眠林（`StillRecoveryPct`）：区域附近（Hex2）这回合没动、没打、没交手的本国人，神性多回上限的几 %（一人一回合只算一处） */
	void TickStillRecovery(FXWWorld& World)
	{
		const int32 Radius = RangeRadius(TEXT("Hex2"), 2);
		const int32 Turn = World.GetCurrentTurn();
		const FCombatParams& Params = World.CombatParams;
		TMap<FPersonHandle, float> Best;
		TArray<FPersonHandle> Order;
		ForEachDistrict(World, [&](FCityHandle CityHandle, const FDistrict& D)
		{
			const float Pct = DistrictValue(D, TEXT("StillRecoveryPct"));
			const FCity* City = World.GetCities().Find(CityHandle);
			if (Pct <= 0.0f || !City) { return; }
			const FCivilizationHandle Civ = City->Civilization;
			TArray<FSpatialPersonHit> Near;
			XWSpatial::GetPeopleWithin(World, D.TileIndex, Radius, ESpatialDistance::Hex, Near, [&World, &Params, Civ, Turn](FPersonHandle H)
			{
				const FPerson* P = World.GetEntities().FindPerson(H);
				return P && !P->IsMonster() && P->Civilization == Civ && !P->IsIncapacitated() && P->LastEngagedTurn != Turn
					&& P->MovementLeft >= P->MaxMovement && P->AttacksLeft >= Params.AttacksPerTurn;
			});
			for (const FSpatialPersonHit& Hit : Near)
			{
				float* Have = Best.Find(Hit.Person);
				if (!Have) { Order.Add(Hit.Person); Best.Add(Hit.Person, Pct); }
				else { *Have = FMath::Max(*Have, Pct); }
			}
		});
		for (FPersonHandle H : Order)
		{
			FPerson* P = World.GetEntities().FindPerson(H);
			if (!P) { continue; }
			const float Max = XWCombatStats::GetStatsFor(*P, Params).MaxHealth;
			const float Gain = FMath::Min(FMath::Max(0.0f, Max - P->GetHeldDivinity()), Max * Best[H] / 100.0f);
			if (Gain > 0.0f) { P->BoundReason += Gain; }
		}
	}

	/** 毒蛇林（`VenomAura`，神的专属区域）：区域格步行两步内的敌人（交战国的人、怪物）每回合神性掉上限的几 %，本国人掉一半；只掉到 1，不会被毒倒（几处只算最大的一处） */
	void TickVenom(FXWWorld& World)
	{
		const int32 Radius = RangeRadius(TEXT("Walk2"), 2);
		TMap<FPersonHandle, float> Best;
		TArray<FPersonHandle> Order;
		ForEachDistrict(World, [&](FCityHandle CityHandle, const FDistrict& D)
		{
			const float Pct = DistrictValue(D, TEXT("VenomAura"));
			const FCity* City = World.GetCities().Find(CityHandle);
			if (Pct <= 0.0f || !City || !City->Civilization.IsSet()) { return; }
			const FCivilizationHandle Civ = City->Civilization;
			TArray<FSpatialPersonHit> Near;
			XWSpatial::GetPeopleWithin(World, D.TileIndex, Radius, ESpatialDistance::Walk, Near, [&World](FPersonHandle H)
			{
				const FPerson* P = World.GetEntities().FindPerson(H);
				return P && !P->IsIncapacitated();
			});
			for (const FSpatialPersonHit& Hit : Near)
			{
				const FPerson* P = World.GetEntities().FindPerson(Hit.Person);
				const bool bEnemy = P->IsMonster() || (P->Civilization.IsSet() && XWRelations::IsAtWar(World.GetEntities(), P->Civilization, Civ));
				const float Here = bEnemy ? Pct : (P->Civilization == Civ ? Pct * 0.5f : 0.0f);
				if (Here <= 0.0f) { continue; }
				float* Have = Best.Find(Hit.Person);
				if (!Have) { Order.Add(Hit.Person); Best.Add(Hit.Person, Here); }
				else { *Have = FMath::Max(*Have, Here); }
			}
		});
		for (FPersonHandle H : Order)
		{
			FPerson* P = World.GetEntities().FindPerson(H);
			if (!P) { continue; }
			const float Max = XWCombatStats::GetStatsFor(*P, World.CombatParams).MaxHealth;
			const float Lost = FMath::Min(Max * Best[H] / 100.0f, FMath::Max(0.0f, P->GetHeldDivinity() - 1.0f));
			if (Lost > 0.0f) { P->BoundReason -= Lost; }   // 神性不守恒（同扣血），理性不动
		}
	}

	/** 格赫罗斯像（`SightTerror`）：和这座城交战的人进了城的视野（基础视野 + 城的视野加成），恐惧 +；同一人对同一座城一年最多一次 */
	void TickSightTerror(FXWWorld& World)
	{
		const int32 Window = FMath::Max(1, XWParams::Get<FAgingParams>().TurnsPerYear) - 1;
		TArray<FCityHandle> Cities;
		World.GetCities().GetAllCities(Cities);
		for (FCityHandle CityHandle : Cities)
		{
			const FCity* City = World.GetCities().Find(CityHandle);
			const float Terror = City ? XWModifiers::Get(World, FModifierTarget::OfCity(CityHandle), TEXT("SightTerror")).Flat : 0.0f;
			if (Terror <= 0.0f || !City->Civilization.IsSet()) { continue; }
			const FCivilizationHandle Civ = City->Civilization;
			const int32 Radius = World.VisionParams.BaseSightRadius + FMath::RoundToInt(XWModifiers::Get(World, FModifierTarget::OfCity(CityHandle), TEXT("VisionRadius")).Apply(0.0f));
			TArray<FSpatialPersonHit> Near;
			XWSpatial::GetPeopleWithin(World, City->CenterTile, Radius, ESpatialDistance::Hex, Near, [&World, Civ](FPersonHandle H)
			{
				const FPerson* P = World.GetEntities().FindPerson(H);
				return P && !P->IsMonster() && P->Civilization.IsSet() && XWRelations::IsAtWar(World.GetEntities(), P->Civilization, Civ);
			});
			for (const FSpatialPersonHit& Hit : Near)
			{
				if (XWNetwork::AddCount(World, FNetNode::Of(Hit.Person), FNetNode::Of(CityHandle), StoneEyeCounter, 1, Window))
				{
					AddMood(World, Hit.Person, TerrorKind, Terror, TEXT("StoneEye"));
				}
			}
		}
	}

	// ------------------------------------------------------------------
	// 听事件
	// ------------------------------------------------------------------

	/** 达贡浴场（`FlingGaze`）：城里有露水情缘，两个人被本国主神注视度 +（神的特色，直接加；L9c 起不再记成色欲） */
	void OnEvent(FXWWorld& World, const FWorldEvent& Event)
	{
		// 深潮圣所（`BondFaith`，神的专属区域）：城里成婚、生了孩子，本城信仰 +（按新人 / 孩子所在的城算一次）
		if (Event.Kind == EWorldEventKind::Married || Event.Kind == EWorldEventKind::Born)
		{
			const FCityHandle Where = Event.City.IsSet() ? Event.City : World.GetCities().GetCityOf(Event.Person);
			const float Faith = Where.IsSet() ? XWModifiers::Get(World, FModifierTarget::OfCity(Where), TEXT("BondFaith")).Flat : 0.0f;
			if (Faith > 0.0f) { XWHoldings::Earn(World, XWHoldings::OfCity(World, Where), EYieldType::Faith, Faith, TEXT("DeepSanctum")); }
			return;
		}
		if (Event.Kind != EWorldEventKind::Fling) { return; }
		const FCity* City = World.GetCities().Find(Event.City);
		const float Amount = City ? XWModifiers::Get(World, FModifierTarget::OfCity(Event.City), TEXT("FlingGaze")).Flat : 0.0f;
		const FCivilization* Civ = City ? World.GetEntities().FindCivilization(City->Civilization) : nullptr;
		if (Amount <= 0.0f || !Civ || !Civ->PrimaryGod.IsSet()) { return; }
		XWGaze::AddFor(World, Civ->PrimaryGod, Event.Person, Amount);
		XWGaze::AddFor(World, Civ->PrimaryGod, Event.Other, Amount);
	}

	/** 猎营（`KillGaze`）：怪物被杀，动手的人附近（Hex3）有这种改良，改良所属国的主神对他注视度 +（神的特色，直接加；几处只算最大的一处） */
	void OnDeath(FXWWorld& World, FPersonHandle Dead, FPersonHandle Slayer, FName Cause)
	{
		const FPerson* D = World.GetEntities().FindPerson(Dead);
		const FPerson* S = World.GetEntities().FindPerson(Slayer);
		if (!D || !D->IsMonster() || !S || S->IsMonster() || !S->IsOnMap()) { return; }
		TArray<FSpatialTileHit> Tiles;
		XWSpatial::GetTilesWithin(World, S->TileIndex, RangeRadius(TEXT("Hex3"), 3), ESpatialDistance::Hex, Tiles);
		float Best = 0.0f;
		FGodHandle God;
		for (const FSpatialTileHit& Hit : Tiles)
		{
			const FImprovementDef* Def = WorkingDef(World, Hit.Tile);
			const FDistrict* District = World.GetDistricts().Find(World.GetDistricts().GetDistrictAt(Hit.Tile));
			const float Amount = FMath::Max(Def ? Def->GetSpecial(TEXT("KillGaze")) : 0.0f, District ? XWGodDistricts::GetOwnValue(*District, TEXT("KillGaze")) : 0.0f);   // 风猎场（神的专属区域）同猎营
			const FCity* Owner = Amount > Best ? World.GetCities().Find(World.GetCities().GetTileOwner(Hit.Tile)) : nullptr;
			const FCivilization* Civ = Owner ? World.GetEntities().FindCivilization(Owner->Civilization) : nullptr;
			if (Civ && Civ->PrimaryGod.IsSet()) { Best = Amount; God = Civ->PrimaryGod; }
		}
		if (Best > 0.0f) { XWGaze::AddFor(World, God, Slayer, Best); }
	}

	FXWEventListenerRegistrar GListen(&OnEvent, nullptr, &OnDeath);

	// ------------------------------------------------------------------
	// 效果骨架的条件（神的专属区域）
	// ------------------------------------------------------------------

	/** `Mood:<心境>`：这个人心里正有这种心境（关系网络对自己的那一笔大于 0；余烬英灵殿 `Mood:Anger`） */
	bool CondMood(const FXWWorld& World, const FModifierTarget& S, FName Name)
	{
		return S.Person.IsSet() && XWNetwork::Get(World, FNetNode::Of(S.Person), Name, FNetNode::MakeSelf()) > 0.0f;
	}
	bool CheckMoodName(FName Name) { return Name == TEXT("Anger") || Name == TEXT("Grief") || Name == TEXT("Terror") || Name == TEXT("Joy") || Name == TEXT("Despair"); }

	/** `Role:Governor`：这个人是他所在那座城的城主（黄衣剧场）；`Role:King`：他是本国的王 */
	bool CondRole(const FXWWorld& World, const FModifierTarget& S, FName Name)
	{
		const FPerson* P = World.GetEntities().FindPerson(S.Person);
		if (!P) { return false; }
		if (Name == TEXT("King")) { return P->Civilization.IsSet() && World.GetKingOf(P->Civilization) == S.Person; }
		const FCityHandle City = World.GetCities().GetCityOf(S.Person);
		return City.IsSet() && XWGovernor::GetGovernor(World, City) == S.Person;
	}
	bool CheckRoleName(FName Name) { return Name == TEXT("Governor") || Name == TEXT("King"); }

	FXWModifierConditionRegistrar GMood(TEXT("Mood"), &CondMood, ModifierRangeBit(EModifierScope::Person), true, &CheckMoodName);
	FXWModifierConditionRegistrar GRole(TEXT("Role"), &CondRole, ModifierRangeBit(EModifierScope::Person), true, &CheckRoleName);

	// ------------------------------------------------------------------
	// 交给别的系统的
	// ------------------------------------------------------------------

	/**
	 * 效果骨架的提供方（来源种类 `GodSpecial`）：读一座城时，领土里有 `CitySerenity` 的改良（梦花园）给这座城安宁；
	 * 国境外的 `Unclaimed` 改良（游牧帐）把那一格的产出交给最近的那座城（`Yield.*`）
	 */
	void ProvideImprovements(const FXWWorld& World, const FModifierTarget& Target, const FModifierQuery& Query, TArray<FModifierHit>& Out)
	{
		XW_DIAG_SCOPE("Mod: Improvements");   // 性能取样（L9c 加成提速）
		if (Target.Scope != EModifierScope::City) { return; }
		const FCity* City = World.GetCities().Find(Target.City);
		if (!City) { return; }
		static const FName SourceKind(TEXT("GodSpecial"));
		static const TArray<int32> NoTiles;
		const TArray<int32>& SerenityTiles = Query.Wants(TEXT("Serenity")) ? City->OwnedTiles : NoTiles;   // 只问别的效果就不扫
		for (int32 T : SerenityTiles)
		{
			const FImprovementDef* Def = WorkingDef(World, T);
			const float Serenity = Def ? Def->GetSpecial(TEXT("CitySerenity")) : 0.0f;
			if (Serenity == 0.0f) { continue; }
			FModifierHit& Hit = Out.AddDefaulted_GetRef();
			Hit.SourceKind = SourceKind;
			Hit.SourceId = Def->Id;
			if (Query.bNames) { Hit.SourceName = Def->DisplayName; }
			Hit.Entry.Effect = TEXT("Serenity");
			Hit.Entry.Value = Serenity;
		}
		// 国境外的改良：只有能用这种改良的文明才找（先看这个文明的途径有没有 `Unclaimed` 的改良，免得每座城都扫一圈）
		static const TArray<FName> YieldEffects = []() { TArray<FName> A; for (int32 Y = 0; Y < (int32)EYieldType::Num; ++Y) { A.Add(FName(*(FString(TEXT("Yield.")) + GetYieldId((EYieldType)Y)))); } return A; }();
		if (!Query.Effect.IsNone() && !YieldEffects.Contains(Query.Effect)) { return; }   // 下面只给 Yield.*
		const FName Pathway = PathwayOf(World, City->Civilization);
		bool bAny = false;
		for (const FImprovementDef& D : XWImprovements::GetAll()) { bAny |= D.GetSpecial(TEXT("Unclaimed")) > 0.0f && XWImprovements::IsAvailableTo(D.Id, Pathway); }
		if (!bAny) { return; }
		TArray<FSpatialTileHit> Tiles;
		XWSpatial::GetTilesWithin(World, City->CenterTile, RangeRadius(TEXT("Hex3"), 3), ESpatialDistance::Hex, Tiles);
		for (const FSpatialTileHit& Hit : Tiles)
		{
			const FImprovementDef* Def = WorkingDef(World, Hit.Tile);
			if (!Def || Def->GetSpecial(TEXT("Unclaimed")) <= 0.0f || World.GetCities().GetTileOwner(Hit.Tile).IsSet() || GetUnclaimedReceiver(World, Hit.Tile) != Target.City) { continue; }
			const FYields Yields = FYieldTable::GetPlaceholder().ComputeTileYields(World.GetMap(), Hit.Tile);
			for (int32 Y = 0; Y < (int32)EYieldType::Num; ++Y)
			{
				if (FMath::IsNearlyZero(Yields.Values[Y])) { continue; }
				const FName Effect = YieldEffects[Y];
				if (!Query.Wants(Effect)) { continue; }
				FModifierHit& H = Out.AddDefaulted_GetRef();
				H.SourceKind = SourceKind;
				H.SourceId = Def->Id;
				if (Query.bNames) { H.SourceName = Def->DisplayName; }
				H.Entry.Effect = Effect;
				H.Entry.Value = Yields.Values[Y];
			}
		}
	}

	FXWModifierProviderRegistrar GImprovementProvider(&ProvideImprovements);

	/** 格的视野（`TileVision`，哨石场）：没被破坏的改良给的那份 */
	int32 TileSight(const FTile& Tile)
	{
		const FImprovementDef* Def = XWImprovements::Find(Tile.GetWorkingImprovement());
		return Def ? FMath::RoundToInt(Def->GetSpecial(TEXT("TileVision"))) : 0;
	}

	FXWTileSightRegistrar GTileSight(&TileSight);
}

bool IsBuildingAvailable(const FXWWorld& World, FCivilizationHandle Civ, FName BuildingId)
{
	const FBuildingDef* Def = XWBuilding::Find(BuildingId);
	if (!Def) { return true; }
	const FName Pathway = PathwayOf(World, Civ);
	if (!Def->UniqueTo.IsNone()) { return Def->UniqueTo == Pathway; }
	if (Pathway.IsNone()) { return true; }
	for (const FBuildingDef& Other : XWBuilding::GetAll())   // 本国的特色替换了它
	{
		if (Other.UniqueTo == Pathway && Other.Replaces == BuildingId) { return false; }
	}
	return true;
}

void TickTurn(FXWWorld& World)
{
	TickFire(World);
	TickBattleFaith(World);
	TickStillRecovery(World);
	TickSightTerror(World);
	TickVenom(World);
}

void TickYear(FXWWorld& World)
{
	// 格赫罗斯像（`YearlyTerror`，人）：本城的人（含从这城出发、还在外面的）
	TArray<FPersonHandle> People;
	World.GetEntities().ForEachPerson([&People](FPersonHandle H, const FPerson& P) { if (!P.IsMonster()) { People.Add(H); } });
	for (FPersonHandle H : People)
	{
		AddMood(World, H, TerrorKind, XWModifiers::Get(World, FModifierTarget::OfPerson(H), TEXT("YearlyTerror")).Flat, TEXT("StoneEye"));
	}

	// 蛇窟、冻土矿（`WorkerTerror`）：被指派耕这一格的市民
	TArray<FCityHandle> Cities;
	World.GetCities().GetAllCities(Cities);
	for (FCityHandle CityHandle : Cities)
	{
		const FCity* City = World.GetCities().Find(CityHandle);
		if (!City) { continue; }
		TArray<TPair<FPersonHandle, float>> Workers;
		for (const TPair<FPersonHandle, int32>& W : City->WorkAssignments)
		{
			const FImprovementDef* Def = WorkingDef(World, W.Value);
			const float Terror = Def ? Def->GetSpecial(TEXT("WorkerTerror")) : 0.0f;
			if (Terror > 0.0f) { Workers.Emplace(W.Key, Terror); }
		}
		Workers.Sort([](const TPair<FPersonHandle, float>& A, const TPair<FPersonHandle, float>& B) { return A.Key.Index < B.Key.Index; });   // TMap 序不可靠：按句柄排
		for (const TPair<FPersonHandle, float>& W : Workers) { AddMood(World, W.Key, TerrorKind, W.Value, TEXT("GrimWork")); }
	}

	// 梦殿（`ServeDespair`）、哈斯塔书阁（`SpecialistFaith`）：这个区域的专家；专属区域的同名效果也在这里（冬眠地窟、沉梦海湾），
	// 外加石眼学院、沉梦海湾的 `SpecialistTerror`（专家每年恐惧，神的专属区域）
	struct FPostWrite { FPersonHandle Person; float Despair = 0.0f; float Faith = 0.0f; float Terror = 0.0f; FGodHandle God; };
	TArray<FPostWrite> Posts;
	ForEachDistrict(World, [&World, &Posts](FCityHandle CityHandle, const FDistrict& D)
	{
		const float Despair = DistrictValue(D, TEXT("ServeDespair"));
		const float Faith = DistrictValue(D, TEXT("SpecialistFaith"));
		const float Terror = DistrictValue(D, TEXT("SpecialistTerror"));
		if (Despair <= 0.0f && Faith <= 0.0f && Terror <= 0.0f) { return; }
		const FCity* City = World.GetCities().Find(CityHandle);
		const FCivilization* Civ = City ? World.GetEntities().FindCivilization(City->Civilization) : nullptr;
		for (FPersonHandle H : D.Specialists) { Posts.Add({ H, Despair, Faith, Terror, Civ ? Civ->PrimaryGod : FGodHandle() }); }
	});
	for (const FPostWrite& W : Posts)
	{
		AddMood(World, W.Person, DespairKind, W.Despair, TEXT("DreamHall"));
		AddMood(World, W.Person, TerrorKind, W.Terror, TEXT("GodDistrictPost"));
		if (W.Faith > 0.0f && W.God.IsSet()) { XWStances::AddFaith(World, W.Person, W.God, W.Faith, TEXT("YellowLibrary")); }
	}

	// 黄衣剧场（`RulerRespectPerYear`，神的专属区域）：本城的人每年对本国君王的敬 +（王自己不算）
	struct FRespectWrite { FPersonHandle Person; FPersonHandle King; float Amount = 0.0f; };
	TArray<FRespectWrite> Respects;
	for (FCityHandle CityHandle : Cities)
	{
		const FCity* City = World.GetCities().Find(CityHandle);
		if (!City || !City->Civilization.IsSet()) { continue; }
		const float Amount = XWModifiers::Get(World, FModifierTarget::OfCity(CityHandle), TEXT("RulerRespectPerYear")).Flat;
		const FPersonHandle King = Amount > 0.0f ? World.GetKingOf(City->Civilization) : FPersonHandle();
		if (!King.IsSet()) { continue; }
		for (FPersonHandle H : City->Citizens) { if (H != King) { Respects.Add({ H, King, Amount }); } }
	}
	for (const FRespectWrite& R : Respects)
	{
		FRelationWriteOptions Options;
		Options.Reason = TEXT("YellowTheater");
		Options.MergeTurns = FMath::Max(1, XWParams::Get<FAgingParams>().TurnsPerYear);
		XWNetwork::Add(World, FNetNode::Of(R.Person), TEXT("Respect"), FNetNode::Of(R.King), R.Amount, Options);
	}

	// 蛇巢粮仓（`LeaverIdentityLoss`）：从这种城迁走、被逐出的人，对那一国的认同每年再减（计数里记的就是每年减几点）
	for (FPersonHandle H : People)
	{
		const FRelationBook* Book = XWNetwork::FindBook(World, FNetNode::Of(H));
		if (!Book) { continue; }
		TArray<TPair<FNetNode, int32>> Losses;
		for (const FRelationTie& Tie : Book->Ties)
		{
			const int32 Loss = Tie.Target.Kind == ENetNodeKind::Civilization ? Tie.GetCount(LeftNestCounter) : 0;
			if (Loss > 0 && Tie.Get(IdentityKind) > 0.0f) { Losses.Emplace(Tie.Target, Loss); }
		}
		for (const TPair<FNetNode, int32>& L : Losses)
		{
			const float Now = XWNetwork::Get(World, FNetNode::Of(H), IdentityKind, L.Key);
			FRelationWriteOptions Options;
			Options.Reason = TEXT("LeftSerpentNest");
			Options.MergeTurns = MAX_int32;
			XWNetwork::Add(World, FNetNode::Of(H), IdentityKind, L.Key, -FMath::Min(Now, (float)L.Value), Options);
		}
	}
}

void OnImprovementBuilt(FXWWorld& World, FCivilizationHandle Civ, int32 Tile, FName ImprovementId)
{
	const FImprovementDef* Def = XWImprovements::Find(ImprovementId);
	if (!Def || Def->GetSpecial(TEXT("SlashAndBurn")) <= 0.0f || !World.GetGrid().IsValidIndex(Tile)) { return; }
	auto IsWood = [&World](int32 T)
	{
		const EFeatureType F = World.GetMap().GetTile(T).Feature;
		return F == EFeatureType::Forest || F == EFeatureType::Rainforest;
	};
	// 脚下的森林 / 雨林：照砍伐给这一格所属的城（焚炉加倍也算）
	if (IsWood(Tile)) { XWUnitAction::ClearFeatureAt(World, Civ, Tile); }
	// 再烧相邻一格：按邻格的顺序挑第一格森林 / 雨林（没有改良、区域、构筑神迹的），烧掉地貌、没有产出
	TArray<int32> Around;
	World.GetGrid().GetNeighbors(Tile, Around);
	for (int32 T : Around)
	{
		if (T == INDEX_NONE || !IsWood(T) || World.GetMap().GetTile(T).Improvement.IsValid() || World.GetDistricts().HasDistrictAt(T) || World.GetMap().HasConstructedWonder(T)) { continue; }
		World.GetMapMutable().SetFeature(T, EFeatureType::None);
		UE_LOG(LogTemp, Log, TEXT("[XW] Slash-and-burn at tile %d also burned the woods at tile %d"), Tile, T);
		break;
	}
}

void OnLeftCity(FXWWorld& World, FPersonHandle Person, FCityHandle From)
{
	const FCity* City = World.GetCities().Find(From);
	const FPerson* P = World.GetEntities().FindPerson(Person);
	if (!City || !P || P->IsMonster()) { return; }
	const float Faith = XWModifiers::Get(World, FModifierTarget::OfCity(From), TEXT("LeaverFaith")).Flat;
	if (Faith > 0.0f) { XWHoldings::Earn(World, XWHoldings::OfCity(World, From), EYieldType::Faith, Faith, TEXT("SerpentGranary")); }
	const int32 Loss = FMath::RoundToInt(XWModifiers::Get(World, FModifierTarget::OfCity(From), TEXT("LeaverIdentityLoss")).Flat);
	if (Loss > 0 && City->Civilization.IsSet()) { XWNetwork::AddCount(World, FNetNode::Of(Person), FNetNode::Of(City->Civilization), LeftNestCounter, Loss); }
}

bool AddDistrictSight(const FXWWorld& World, FCivilizationHandle Civ, TSet<int32>& InOutTiles)
{
	if (!Civ.IsSet()) { return false; }
	bool bAny = false;
	TArray<FCityHandle> Cities;
	World.GetCities().GetCitiesOf(Civ, Cities);
	for (FCityHandle CityHandle : Cities)
	{
		TArray<FDistrictHandle> Districts;
		World.GetDistricts().GetDistrictsOf(CityHandle, Districts);
		for (FDistrictHandle DH : Districts)
		{
			const FDistrict* D = World.GetDistricts().Find(DH);
			const int32 Extra = D ? FMath::RoundToInt(XWGodDistricts::GetOwnValue(*D, TEXT("DistrictVision"))) : 0;
			if (Extra <= 0) { continue; }
			bAny = true;
			TArray<FSpatialTileHit> Tiles;
			XWSpatial::GetTilesWithin(World, D->TileIndex, World.VisionParams.BaseSightRadius + Extra, ESpatialDistance::Hex, Tiles);
			for (const FSpatialTileHit& Hit : Tiles) { InOutTiles.Add(Hit.Tile); }
		}
	}
	return bAny;
}

void GetGateLinks(const FXWWorld& World, FCivilizationHandle Civ, TArray<int32>& Out)
{
	Out.Reset();
	if (!Civ.IsSet()) { return; }
	TArray<FCityHandle> Cities;
	World.GetCities().GetCitiesOf(Civ, Cities);
	for (FCityHandle CityHandle : Cities)
	{
		TArray<FDistrictHandle> Districts;
		World.GetDistricts().GetDistrictsOf(CityHandle, Districts);
		for (FDistrictHandle DH : Districts)
		{
			const FDistrict* D = World.GetDistricts().Find(DH);
			if (D && XWGodDistricts::GetOwnValue(*D, TEXT("GateLink")) > 0.0f) { Out.Add(D->TileIndex); }
		}
	}
	if (Out.Num() < 2) { Out.Reset(); }
}

int32 GetGateReach(const FXWWorld& World, FCityHandle City, FCivilizationHandle PersonCiv)
{
	const FCity* C = World.GetCities().Find(City);
	if (!C || !PersonCiv.IsSet() || C->Civilization != PersonCiv) { return 1; }
	return XWModifiers::Get(World, FModifierTarget::OfCity(City), TEXT("OpenGates")).bFlag ? 2 : 1;
}

bool CanBuildUnclaimed(const FXWWorld& World, FCivilizationHandle Civ, int32 Tile, FName ImprovementId)
{
	const FImprovementDef* Def = XWImprovements::Find(ImprovementId);
	if (!Def || Def->GetSpecial(TEXT("Unclaimed")) <= 0.0f || !World.GetGrid().IsValidIndex(Tile) || World.GetCities().GetTileOwner(Tile).IsSet()) { return false; }
	TArray<FSpatialCityHit> Near;
	XWSpatial::GetCitiesWithin(World, Tile, RangeRadius(TEXT("Hex3"), 3), ESpatialDistance::Hex, Near, [&World, Civ](FCityHandle H)
	{
		const FCity* C = World.GetCities().Find(H);
		return C && C->Civilization == Civ;
	});
	return Near.Num() > 0;
}

FCityHandle GetUnclaimedReceiver(const FXWWorld& World, int32 Tile)
{
	const FImprovementDef* Def = WorkingDef(World, Tile);
	if (!Def) { return FCityHandle(); }
	TArray<FSpatialCityHit> Near;   // 按距离、再按注册表序
	XWSpatial::GetCitiesWithin(World, Tile, RangeRadius(TEXT("Hex3"), 3), ESpatialDistance::Hex, Near, [&World, Def](FCityHandle H)
	{
		const FCity* C = World.GetCities().Find(H);
		return C && XWImprovements::IsAvailableTo(Def->Id, PathwayOf(World, C->Civilization));
	});
	return Near.Num() > 0 ? Near[0].City : FCityHandle();
}

void GetWatchAlerts(const FXWWorld& World, FCivilizationHandle Civ, TArray<FWatchAlert>& Out)
{
	TArray<FCityHandle> Cities;
	World.GetCities().GetCitiesOf(Civ, Cities);
	TSet<FPersonHandle> Seen;
	for (FCityHandle CityHandle : Cities)
	{
		const FCity* City = World.GetCities().Find(CityHandle);
		if (!City) { continue; }
		for (int32 T : City->OwnedTiles)
		{
			const FImprovementDef* Def = WorkingDef(World, T);
			const int32 Steps = Def ? FMath::RoundToInt(Def->GetSpecial(TEXT("EnemyAlert"))) : 0;
			if (Steps <= 0) { continue; }
			TArray<FSpatialPersonHit> Near;
			XWSpatial::GetPeopleWithin(World, T, Steps, ESpatialDistance::Walk, Near, [&World, Civ](FPersonHandle H)
			{
				const FPerson* P = World.GetEntities().FindPerson(H);
				return P && (P->IsMonster() || (P->Civilization.IsSet() && XWRelations::IsAtWar(World.GetEntities(), P->Civilization, Civ)));
			});
			for (const FSpatialPersonHit& Hit : Near)
			{
				bool bAlready = false;
				Seen.Add(Hit.Person, &bAlready);
				if (!bAlready) { Out.Add({ T, Hit.Person, Hit.Distance }); }
			}
		}
	}
}

} // namespace XWGodSpecials

namespace
{
	FXWImprovementHooksRegistrar GImprovementHooks(&XWGodSpecials::OnImprovementBuilt, &XWGodSpecials::CanBuildUnclaimed);   // 改良不回头调神的特色（L9b）
}
