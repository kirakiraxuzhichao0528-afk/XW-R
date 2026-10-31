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

	/** 一个区域里的楼无条件给的某个效果合计（这一栋楼的效果按它所在的区域格结算：焚炉、静眠林、梦殿、哈斯塔书阁） */
	float DistrictValue(const FDistrict& D, FName Effect)
	{
		float Sum = 0.0f;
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
			const float Amount = Def ? Def->GetSpecial(TEXT("KillGaze")) : 0.0f;
			const FCity* Owner = Amount > Best ? World.GetCities().Find(World.GetCities().GetTileOwner(Hit.Tile)) : nullptr;
			const FCivilization* Civ = Owner ? World.GetEntities().FindCivilization(Owner->Civilization) : nullptr;
			if (Civ && Civ->PrimaryGod.IsSet()) { Best = Amount; God = Civ->PrimaryGod; }
		}
		if (Best > 0.0f) { XWGaze::AddFor(World, God, Slayer, Best); }
	}

	FXWEventListenerRegistrar GListen(&OnEvent, nullptr, &OnDeath);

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

	// 梦殿（`ServeDespair`）、哈斯塔书阁（`SpecialistFaith`）：这个区域的专家
	struct FPostWrite { FPersonHandle Person; float Despair = 0.0f; float Faith = 0.0f; FGodHandle God; };
	TArray<FPostWrite> Posts;
	ForEachDistrict(World, [&World, &Posts](FCityHandle CityHandle, const FDistrict& D)
	{
		const float Despair = DistrictValue(D, TEXT("ServeDespair"));
		const float Faith = DistrictValue(D, TEXT("SpecialistFaith"));
		if (Despair <= 0.0f && Faith <= 0.0f) { return; }
		const FCity* City = World.GetCities().Find(CityHandle);
		const FCivilization* Civ = City ? World.GetEntities().FindCivilization(City->Civilization) : nullptr;
		for (FPersonHandle H : D.Specialists) { Posts.Add({ H, Despair, Faith, Civ ? Civ->PrimaryGod : FGodHandle() }); }
	});
	for (const FPostWrite& W : Posts)
	{
		AddMood(World, W.Person, DespairKind, W.Despair, TEXT("DreamHall"));
		if (W.Faith > 0.0f && W.God.IsSet()) { XWStances::AddFaith(World, W.Person, W.God, W.Faith, TEXT("YellowLibrary")); }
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
