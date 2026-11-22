// Copyright Epic Games, Inc. All Rights Reserved.

#include "World/Modifiers.h"
#include "Core/XWDiag.h"

#include "Core/XWData.h"
#include "Core/XWText.h"
#include "Entity/CityRegistry.h"
#include "Entity/CityTypes.h"
#include "Entity/CivilizationTypes.h"
#include "Entity/DistrictRegistry.h"
#include "Entity/DistrictTypes.h"
#include "Entity/BuildingTypes.h"
#include "World/BuildingTiles.h"
#include "Entity/EntityRegistry.h"
#include "Entity/GodRegistry.h"
#include "Entity/SequenceTable.h"
#include "World/Era.h"
#include "World/TileTypes.h"
#include "World/XWWorld.h"

const TCHAR* GetModifierScopeId(EModifierScope Scope)
{
	switch (Scope)
	{
	case EModifierScope::Tile:   return TEXT("Tile");
	case EModifierScope::City:   return TEXT("City");
	case EModifierScope::Civ:    return TEXT("Civ");
	case EModifierScope::Person: return TEXT("Person");
	case EModifierScope::World:  return TEXT("World");
	default:                     return TEXT("Unknown");
	}
}

const TCHAR* GetModifierStackId(EModifierStack Stack)
{
	switch (Stack)
	{
	case EModifierStack::Flat:       return TEXT("Flat");
	case EModifierStack::Percent:    return TEXT("Percent");
	case EModifierStack::Multiplier: return TEXT("Multiplier");
	case EModifierStack::Flag:       return TEXT("Flag");
	case EModifierStack::Max:        return TEXT("Max");
	default:                         return TEXT("Unknown");
	}
}

namespace XWModifiers
{

namespace
{
	// ------------------------------------------------------------------
	// 效果目录 `ModifierEffects.csv`
	// ------------------------------------------------------------------

	TArray<FModifierEffectDef>& EffectRows() { static TArray<FModifierEffectDef> Rows; return Rows; }
	bool& EffectsLoaded() { static bool b = false; return b; }
	/** 效果 Id → 在表里的下标（读表时建；同一个 Id 写了两行时取第一行，和原来的线性查一致；第一版落地 L8c1-2） */
	TMap<FName, int32>& EffectIndex() { static TMap<FName, int32> M; return M; }

	void LoadEffects(TArray<FString>& OutErrors)
	{
		static const TArray<FString> Required = { TEXT("Id"), TEXT("Scope"), TEXT("Stack") };
		FXWCsvTable T;
		XWData::LoadCsv(TEXT("ModifierEffects.csv"), Required, T, OutErrors);
		TArray<FModifierEffectDef> Out;
		for (int32 Row = 0; Row < T.Rows.Num(); ++Row)
		{
			FModifierEffectDef D;
			const FString Id = T.Get(Row, T.FindColumn(TEXT("Id"))).TrimStartAndEnd();
			if (Id.IsEmpty()) { OutErrors.Add(T.Where(Row) + TEXT(" needs Id")); continue; }
			D.Id = FName(*Id);
			if (Out.ContainsByPredicate([&D](const FModifierEffectDef& X) { return X.Id == D.Id; })) { OutErrors.Add(T.Where(Row) + TEXT(" duplicate Id: ") + Id); continue; }
			if (!XWData::ParseEnumCell(T, Row, TEXT("Scope"), &GetModifierScopeId, D.Scope, OutErrors)) { continue; }
			if (!XWData::ParseEnumCell(T, Row, TEXT("Stack"), &GetModifierStackId, D.Stack, OutErrors)) { continue; }
			D.Name = XWData::Text(TEXT("ModifierEffects"), Id, TEXT("Name"), &OutErrors);
			Out.Add(MoveTemp(D));
		}
		EffectRows() = MoveTemp(Out);
		EffectIndex().Reset();
		for (int32 I = 0; I < EffectRows().Num(); ++I) { if (!EffectIndex().Contains(EffectRows()[I].Id)) { EffectIndex().Add(EffectRows()[I].Id, I); } }
		EffectsLoaded() = true;
	}

	FXWDataTableRegistrar GEffectTable(TEXT("ModifierEffects"), [](TArray<FString>& OutErrors) { LoadEffects(OutErrors); });
	FXWTextRefreshRegistrar GEffectText([]()
	{
		for (FModifierEffectDef& D : EffectRows()) { D.Name = XWData::Text(TEXT("ModifierEffects"), D.Id.ToString(), TEXT("Name"), nullptr); }
	});

	// ------------------------------------------------------------------
	// 提供方与条件种类（函数内静态：别的 .cpp 的静态登记不受初始化顺序影响）
	// ------------------------------------------------------------------

	TArray<FProvider>& Providers() { static TArray<FProvider> P; return P; }
	FTerritoryLookup& TerritoryLookup() { static FTerritoryLookup L = nullptr; return L; }
	/** 读表时写过 `>Territory` 的效果（只有 `ParseEntries` 会设这个标记）：查的效果不在里面，领地那一段一条也收不到，直接跳过（L9c 加成提速） */
	TSet<FName>& TerritoryEffects() { static TSet<FName> S; return S; }

	struct FConditionKind
	{
		FConditionFn Fn = nullptr;
		uint8 RangeMask = 0;
		bool bNeedsName = false;
		FConditionNameCheck ValidateName = nullptr;
		FTileConditionFn TileFn = nullptr;   // 只看这一格的判断（3d-3b）；没有 = 这个条件不能在格产出里用
	};
	TMap<FName, FConditionKind>& Conditions() { static TMap<FName, FConditionKind> M; return M; }

	// ------------------------------------------------------------------
	// 范围：把读的对象换成条件要判断的那一个（读城时 Civ = 它的文明、Tile = 市中心……）
	// ------------------------------------------------------------------

	bool Resolve(const FXWWorld& World, const FModifierTarget& Target, EModifierScope Range, FModifierTarget& Out)
	{
		if (Range == Target.Scope) { Out = Target; return true; }
		if (Range == EModifierScope::World) { Out = FModifierTarget::OfWorld(); return true; }
		const FCityRegistry& Cities = World.GetCities();
		FCityHandle City;
		FCivilizationHandle Civ;
		int32 Tile = INDEX_NONE;
		switch (Target.Scope)
		{
		case EModifierScope::Tile:
			Tile = Target.Tile;
			City = Tile != INDEX_NONE ? Cities.GetTileOwner(Tile) : FCityHandle();
			if (const FCity* C = Cities.Find(City)) { Civ = C->Civilization; }
			break;
		case EModifierScope::City:
			City = Target.City;
			if (const FCity* C = Cities.Find(City)) { Civ = C->Civilization; Tile = C->CenterTile; }
			break;
		case EModifierScope::Person:
			if (const FPerson* P = World.GetEntities().FindPerson(Target.Person))
			{
				Civ = P->Civilization;
				City = Cities.GetCityOf(Target.Person);
				if (P->IsOnMap()) { Tile = P->TileIndex; if (!City.IsSet()) { City = Cities.GetTileOwner(Tile); } }
			}
			break;
		case EModifierScope::Civ:
			Civ = Target.Civ;
			City = Cities.GetCapitalOf(Civ);
			if (const FCity* C = Cities.Find(City)) { Tile = C->CenterTile; }
			break;
		default:
			return false;
		}
		switch (Range)
		{
		case EModifierScope::Tile: Out = FModifierTarget::OfTile(Tile); return Tile != INDEX_NONE;
		case EModifierScope::City: Out = FModifierTarget::OfCity(City); return City.IsSet();
		case EModifierScope::Civ: Out = FModifierTarget::OfCiv(Civ); return Civ.IsSet();
		default: return false;   // 人只能在读人时判断
		}
	}

	// ------------------------------------------------------------------
	// 骨架自带的条件（只读世界里的基本数据；驻军、交战、改良由各系统登记）
	// ------------------------------------------------------------------

	constexpr uint8 RTile = ModifierRangeBit(EModifierScope::Tile);
	constexpr uint8 RCity = ModifierRangeBit(EModifierScope::City);
	constexpr uint8 RCiv = ModifierRangeBit(EModifierScope::Civ);
	constexpr uint8 RPerson = ModifierRangeBit(EModifierScope::Person);
	constexpr uint8 RWorld = ModifierRangeBit(EModifierScope::World);

	/** 这个对象（城 / 文明）的城：读城就是它，读文明就是它的每一座 */
	void CitiesOf(const FXWWorld& World, const FModifierTarget& S, TArray<FCityHandle>& Out)
	{
		if (S.Scope == EModifierScope::City) { Out.Add(S.City); }
		else if (S.Scope == EModifierScope::Civ) { World.GetCities().GetCitiesOf(S.Civ, Out); }
	}

	bool CondCapital(const FXWWorld& World, const FModifierTarget& S, FName)
	{
		const FCity* C = World.GetCities().Find(S.City);
		return C && World.GetCities().GetCapitalOf(C->Civilization) == S.City;
	}

	bool CondHasBuilding(const FXWWorld& World, const FModifierTarget& S, FName Name)
	{
		// 城里有没有到这一栋：同一条线到了这一级或更高（2.0 落地 B5：楼一格一栋、原地升级）；王座 = 首都
		TArray<FCityHandle> Cs;
		CitiesOf(World, S, Cs);
		for (FCityHandle C : Cs)
		{
			if (XWBuildingTiles::CityHasBuilding(World, C, Name)) { return true; }
		}
		return false;
	}

	/** 城临水吗：市中心挨着海岸、湖泊或河流（信条 · 近水而居 / 随波，ER-6-11f） */
	bool IsCityByWater(const FXWWorld& World, FCityHandle CityHandle)
	{
		const FCity* CityData = World.GetCities().Find(CityHandle);
		if (!CityData || !World.GetGrid().IsValidIndex(CityData->CenterTile)) { return false; }
		if (World.GetMap().GetTile(CityData->CenterTile).IsAdjacentToRiver()) { return true; }
		TArray<int32> Around;
		World.GetGrid().GetNeighbors(CityData->CenterTile, Around);
		for (int32 T : Around)
		{
			const ETerrainType Terrain = World.GetMap().GetTile(T).Terrain;
			if (Terrain == ETerrainType::Coast || Terrain == ETerrainType::Lake) { return true; }
		}
		return false;
	}

	bool CondWater(const FXWWorld& World, const FModifierTarget& S, FName) { return IsCityByWater(World, S.City); }

	bool CondEraAtLeast(const FXWWorld& World, const FModifierTarget&, FName Name)
	{
		EEra Era = EEra::Ancient;
		return XWData::FindEnumByName(Name.ToString(), &GetEraId, Era) && XWEra::GetEra(World) >= Era;
	}

	bool CondFaith(const FXWWorld& World, const FModifierTarget& S, FName Name)
	{
		FGodHandle God;
		if (S.Scope == EModifierScope::Person) { if (const FPerson* P = World.GetEntities().FindPerson(S.Person)) { God = P->MainGod; } }
		else
		{
			FCivilizationHandle Civ = S.Civ;
			if (S.Scope == EModifierScope::City) { if (const FCity* C = World.GetCities().Find(S.City)) { Civ = C->Civilization; } }
			if (const FCivilization* C = World.GetEntities().FindCivilization(Civ)) { God = C->PrimaryGod; }
		}
		const FGod* G = World.GetGods().Find(God);
		return G && G->Pathway == Name;
	}

	bool CondRankAtLeast(const FXWWorld& World, const FModifierTarget& S, FName Name)
	{
		const FPerson* P = World.GetEntities().FindPerson(S.Person);
		ESequenceRank Rank = ESequenceRank::Mortal;
		return P && XWData::FindEnumByName(Name.ToString(), &GetSequenceRankId, Rank) && P->Rank >= Rank;
	}

	/** 人站的格不归本国（没有主的格也算国境外；5c 教义 · 随风越界的猎手） */
	bool CondOutsideBorders(const FXWWorld& World, const FModifierTarget& S, FName)
	{
		const FPerson* P = World.GetEntities().FindPerson(S.Person);
		if (!P || P->TileIndex == INDEX_NONE) { return false; }
		const FCity* Owner = World.GetCities().Find(World.GetCities().GetTileOwner(P->TileIndex));
		return !Owner || Owner->Civilization != P->Civilization;
	}

	bool CondTerrain(const FXWWorld& World, const FModifierTarget& S, FName Name)
	{
		return S.Tile != INDEX_NONE && FName(GetTerrainId(World.GetMap().GetTile(S.Tile).Terrain)) == Name;
	}

	bool CondFeature(const FXWWorld& World, const FModifierTarget& S, FName Name)
	{
		return S.Tile != INDEX_NONE && FName(GetFeatureId(World.GetMap().GetTile(S.Tile).Feature)) == Name;
	}

	bool CondRiver(const FXWWorld& World, const FModifierTarget& S, FName)
	{
		return S.Tile != INDEX_NONE && World.GetMap().GetTile(S.Tile).IsAdjacentToRiver();
	}

	// 只看这一格的版本（3d-3b）
	bool TileTerrain(const FTile& Tile, FName Name) { return FName(GetTerrainId(Tile.Terrain)) == Name; }
	bool TileFeature(const FTile& Tile, FName Name) { return FName(GetFeatureId(Tile.Feature)) == Name; }
	bool TileRiver(const FTile& Tile, FName) { return Tile.IsAdjacentToRiver(); }
	bool TileElevation(const FTile& Tile, FName Name) { return FName(GetElevationId(Tile.Elevation)) == Name; }
	bool CondElevation(const FXWWorld& World, const FModifierTarget& S, FName Name)
	{
		return S.Tile != INDEX_NONE && TileElevation(World.GetMap().GetTile(S.Tile), Name);
	}
	bool CheckElevationName(FName Name) { EElevationType E; return XWData::FindEnumByName(Name.ToString(), &GetElevationId, E); }

	bool CheckBuildingName(FName Name) { return XWBuilding::Find(Name) != nullptr; }
	bool CheckEraName(FName Name) { EEra E; return XWData::FindEnumByName(Name.ToString(), &GetEraId, E); }
	bool CheckRankName(FName Name) { ESequenceRank R; return XWData::FindEnumByName(Name.ToString(), &GetSequenceRankId, R); }
	bool CheckTerrainName(FName Name) { ETerrainType T; return XWData::FindEnumByName(Name.ToString(), &GetTerrainId, T); }
	bool CheckFeatureName(FName Name) { EFeatureType F; return XWData::FindEnumByName(Name.ToString(), &GetFeatureId, F); }

	/** 低于这一阶（内容审核第 5 批：独登绝顶「司祭以下晋升变慢」） */
	bool CondRankBelow(const FXWWorld& World, const FModifierTarget& S, FName Name)
	{
		const FPerson* P = World.GetEntities().FindPerson(S.Person);
		ESequenceRank Rank = ESequenceRank::Mortal;
		return P && XWData::FindEnumByName(Name.ToString(), &GetSequenceRankId, Rank) && P->Rank < Rank;
	}

	/** 边城（内容审核第 5 批：开拓骑士团）：城中心这么多格内有别国的地（参数是格数） */
	bool CondBorderCity(const FXWWorld& World, const FModifierTarget& S, FName Name)
	{
		const FCity* City = World.GetCities().Find(S.City);
		if (!City) { return false; }
		TArray<int32> Disk;
		World.GetGrid().GetSpiral(City->CenterTile, FMath::Max(1, FCString::Atoi(*Name.ToString())), Disk);
		for (int32 T : Disk)
		{
			if (!World.GetGrid().IsValidIndex(T)) { continue; }
			const FCity* Owner = World.GetCities().Find(World.GetCities().GetTileOwner(T));
			if (Owner && Owner->Civilization != City->Civilization) { return true; }
		}
		return false;
	}

	/** 新占的城（内容审核第 5 批：异族归化令）：攻下没满这么多年（参数是年数） */
	bool CondCapturedWithin(const FXWWorld& World, const FModifierTarget& S, FName Name)
	{
		const FCity* City = World.GetCities().Find(S.City);
		if (!City || City->CapturedTurn == INDEX_NONE) { return false; }
		const int32 Years = FMath::Max(1, FCString::Atoi(*Name.ToString()));
		return World.GetCurrentTurn() - City->CapturedTurn <= Years * FMath::Max(1, World.AgingParams.TurnsPerYear);
	}
	bool CheckCount(FName Name) { return FCString::Atoi(*Name.ToString()) > 0; }

	// 保留：Capital、Faith、OutsideBorders、Elevation（和各系统登记的 AtWar、HasGarrison、NeighborCount、Within）现在数据表里没有条目写，
	// 留作词表给以后的内容用（Elevation 由各神的地形特色在代码里交出）；用户 11-20 定不删
	FXWModifierConditionRegistrar GCapital(TEXT("Capital"), &CondCapital, RCity, false);
	FXWModifierConditionRegistrar GHasBuilding(TEXT("HasBuilding"), &CondHasBuilding, RCity | RCiv, true, &CheckBuildingName);
	FXWModifierConditionRegistrar GWater(TEXT("Water"), &CondWater, RCity, false);
	FXWModifierConditionRegistrar GEra(TEXT("EraAtLeast"), &CondEraAtLeast, RWorld, true, &CheckEraName);
	FXWModifierConditionRegistrar GFaith(TEXT("Faith"), &CondFaith, RPerson | RCity | RCiv, true);
	FXWModifierConditionRegistrar GRank(TEXT("RankAtLeast"), &CondRankAtLeast, RPerson, true, &CheckRankName);
	FXWModifierConditionRegistrar GOutside(TEXT("OutsideBorders"), &CondOutsideBorders, RPerson, false);
	FXWModifierConditionRegistrar GRankBelow(TEXT("RankBelow"), &CondRankBelow, RPerson, true, &CheckRankName);
	FXWModifierConditionRegistrar GBorderCity(TEXT("BorderCity"), &CondBorderCity, RCity, true, &CheckCount);
	FXWModifierConditionRegistrar GCapturedWithin(TEXT("CapturedWithin"), &CondCapturedWithin, RCity, true, &CheckCount);
	FXWModifierConditionRegistrar GTerrain(TEXT("Terrain"), &CondTerrain, RTile, true, &CheckTerrainName, &TileTerrain);
	FXWModifierConditionRegistrar GFeature(TEXT("Feature"), &CondFeature, RTile, true, &CheckFeatureName, &TileFeature);
	FXWModifierConditionRegistrar GRiver(TEXT("River"), &CondRiver, RTile, false, nullptr, &TileRiver);   // 这一格的边上有河（3d-3b）
	FXWModifierConditionRegistrar GElevation(TEXT("Elevation"), &CondElevation, RTile, true, &CheckElevationName, &TileElevation);   // 这一格的起伏（平地 / 丘陵 / 山；2.0 落地 B2-11，哈斯塔的山）

	/** 条件的显示：种类名（文字表 `ModifierConditions.<种类>.Name`）+ 名字 + 范围 */
	FString DescribeCondition(const FModifierCondition& C)
	{
		const FString Key = FString(TEXT("ModifierConditions.")) + C.Kind.ToString() + TEXT(".Name");
		FString Text = XWText::Has(*Key) ? XWText::Str(*Key) : C.Kind.ToString();
		if (!C.Name.IsNone()) { Text += TEXT(":") + C.Name.ToString(); }
		Text += TEXT("@"); Text += GetModifierScopeId(C.Range);
		return C.bNegate ? TEXT("!") + Text : Text;
	}

	/** 结算时问提供方要什么：只要这个效果（空 = 全部）、不要显示名（L9c 加成提速：原来每次整份拷出全部条目再挑；m4a / m4b 两局 400 回合逐行一致） */
	FModifierQuery QueryFor(FName Effect)
	{
		FModifierQuery Q;
		Q.Effect = Effect;
		Q.bNames = false;
		return Q;
	}

	void Collect(const FXWWorld& World, const FModifierTarget& Target, const FModifierQuery& Query, TArray<FModifierHit>& Out)
	{
		for (FProvider P : Providers()) { P(World, Target, Query, Out); }
		// 作用到领地（5-0）：同属一片领地的其他城身上标了 `>Territory` 的条目也给这座城
		if (Target.Scope != EModifierScope::City || !TerritoryLookup()) { return; }
		if (Query.Effect.IsNone() ? TerritoryEffects().Num() == 0 : !TerritoryEffects().Contains(Query.Effect)) { return; }
		XW_DIAG_SCOPE("Mod: Territory");   // 性能取样（L9c 加成提速）
		TArray<FCityHandle> Shared;
		TerritoryLookup()(World, Target.City, Shared);
		for (FCityHandle C : Shared)
		{
			TArray<FModifierHit> Theirs;
			for (FProvider P : Providers()) { P(World, FModifierTarget::OfCity(C), Query, Theirs); }
			for (FModifierHit& H : Theirs) { if (H.Entry.bToTerritory) { Out.Add(MoveTemp(H)); } }
		}
	}
}

const TArray<FModifierEffectDef>& GetEffects()
{
	if (!EffectsLoaded())   // 没经过统一读表（测试）时第一次用自己读
	{
		TArray<FString> Errors;
		LoadEffects(Errors);
		XWData::LogErrors(TEXT("ModifierEffects"), Errors);
	}
	return EffectRows();
}

const FModifierEffectDef* FindEffect(FName Id)
{
	const TArray<FModifierEffectDef>& Rows = GetEffects();
	const int32* I = EffectIndex().Find(Id);
	return I ? &Rows[*I] : nullptr;
}

void SetTerritoryLookup(FTerritoryLookup Lookup)
{
	TerritoryLookup() = Lookup;
}

void AddProvider(FProvider Provider)
{
	if (Provider) { Providers().AddUnique(Provider); }
}

void AddCondition(FName Kind, FConditionFn Fn, uint8 RangeMask, bool bNeedsName, FConditionNameCheck ValidateName, FTileConditionFn TileFn)
{
	FConditionKind K;
	K.Fn = Fn;
	K.RangeMask = RangeMask;
	K.bNeedsName = bNeedsName;
	K.ValidateName = ValidateName;
	K.TileFn = TileFn;
	Conditions().Add(Kind, K);
}

namespace
{
	const FString TileYieldPrefix(TEXT("TileYield."));
}

bool CheckTileLocal(const TArray<FModifierEntry>& Entries, FString& OutError)
{
	for (const FModifierEntry& E : Entries)
	{
		if (!E.Effect.ToString().StartsWith(TileYieldPrefix))
		{
			OutError = FString::Printf(TEXT("%s: only TileYield.* can be summed on a single tile"), *E.Effect.ToString());
			return false;
		}
		for (const FModifierCondition& C : E.Conditions)
		{
			const FConditionKind* K = Conditions().Find(C.Kind);
			if (!K || !K->TileFn || C.Range != EModifierScope::Tile)
			{
				OutError = FString::Printf(TEXT("%s: condition %s cannot be checked from the tile alone"), *E.Effect.ToString(), *C.Kind.ToString());
				return false;
			}
		}
	}
	return true;
}

FYields SumTileYields(const TArray<FModifierEntry>& Entries, const FTile& Tile)
{
	FYields Out;
	for (const FModifierEntry& E : Entries)
	{
		const FString Id = E.Effect.ToString();
		if (!Id.StartsWith(TileYieldPrefix)) { continue; }
		EYieldType Type = EYieldType::Food;
		if (!XWData::FindEnumByName(Id.RightChop(TileYieldPrefix.Len()), &GetYieldId, Type)) { continue; }
		bool bAll = true;
		for (const FModifierCondition& C : E.Conditions)
		{
			const FConditionKind* K = Conditions().Find(C.Kind);
			const bool bHolds = K && K->TileFn && K->TileFn(Tile, C.Name);
			bAll &= C.bNegate ? !bHolds : bHolds;
		}
		if (bAll) { Out.Values[(int32)Type] += E.Value; }   // TileYield.* 都是点数（Flat）
	}
	return Out;
}

bool ParseEntries(const FString& Text, TArray<FModifierEntry>& Out, FString& OutError, bool bAllowScale)
{
	TArray<FString> Items;
	Text.ParseIntoArray(Items, TEXT(";"), true);
	for (FString Item : Items)
	{
		Item.TrimStartAndEndInline();
		if (Item.IsEmpty()) { continue; }
		TArray<FString> Parts;
		Item.ParseIntoArray(Parts, TEXT("|"), true);
		FString Head = Parts[0].TrimStartAndEnd();
		FString EffectId, ValueText;
		if (!Head.Split(TEXT(" "), &EffectId, &ValueText)) { OutError = FString::Printf(TEXT("\"%s\": expected \"<effect> <value>\""), *Item); return false; }
		ValueText.TrimStartAndEndInline();
		ValueText.RemoveFromStart(TEXT("+"));
		if (!ValueText.IsNumeric()) { OutError = FString::Printf(TEXT("\"%s\": value \"%s\" is not a number"), *Item, *ValueText); return false; }
		FModifierEntry E;
		E.Effect = FName(*EffectId.TrimStartAndEnd());
		E.Value = FCString::Atof(*ValueText);
		const FModifierEffectDef* Def = FindEffect(E.Effect);
		if (!Def) { OutError = FString::Printf(TEXT("\"%s\": unknown effect %s (see ModifierEffects.csv)"), *Item, *E.Effect.ToString()); return false; }
		for (int32 I = 1; I < Parts.Num(); ++I)
		{
			FString C = Parts[I].TrimStartAndEnd();
			if (C.IsEmpty()) { continue; }
			if (C.StartsWith(TEXT(">")))   // 作用到领地（5-0）/ 全国每城（6b）
			{
				if (C != TEXT(">Territory") && C != TEXT(">Civ")) { OutError = FString::Printf(TEXT("\"%s\": unknown spread %s (>Territory or >Civ)"), *Item, *C); return false; }
				if (Def->Scope != EModifierScope::City) { OutError = FString::Printf(TEXT("\"%s\": %s only for city effects"), *Item, *C); return false; }
				(C == TEXT(">Civ") ? E.bToCivCities : E.bToTerritory) = true;
				if (E.bToTerritory) { TerritoryEffects().Add(E.Effect); }
				continue;
			}
			if (C.StartsWith(TEXT("~")))   // 按任职者的四维浮动（5d-1）
			{
				if (!bAllowScale) { OutError = FString::Printf(TEXT("\"%s\": ~<attribute> only in a regime's monarch / governor column"), *Item); return false; }
				if (!XWData::FindEnumByName(C.RightChop(1), &GetScalingAttributeId, E.ScaleBy) || E.ScaleBy == EScalingAttribute::None) { OutError = FString::Printf(TEXT("\"%s\": unknown attribute %s"), *Item, *C); return false; }
				continue;
			}
			FModifierCondition Cond;
			Cond.bNegate = C.RemoveFromStart(TEXT("!"));
			FString RangeText;
			if (C.Split(TEXT("@"), &C, &RangeText))
			{
				if (!XWData::FindEnumByName(RangeText.TrimStartAndEnd(), &GetModifierScopeId, Cond.Range)) { OutError = FString::Printf(TEXT("\"%s\": unknown range %s"), *Item, *RangeText); return false; }
			}
			FString KindText = C, NameText;
			C.Split(TEXT(":"), &KindText, &NameText);
			Cond.Kind = FName(*KindText.TrimStartAndEnd());
			Cond.Name = NameText.TrimStartAndEnd().IsEmpty() ? NAME_None : FName(*NameText.TrimStartAndEnd());
			const FConditionKind* K = Conditions().Find(Cond.Kind);
			if (!K) { OutError = FString::Printf(TEXT("\"%s\": unknown condition %s"), *Item, *Cond.Kind.ToString()); return false; }
			if (RangeText.IsEmpty())   // 范围省略：效果的作用对象；那里判断不了就取这个条件能用的第一个范围
			{
				Cond.Range = Def->Scope;
				if (!(K->RangeMask & ModifierRangeBit(Cond.Range)))
				{
					for (int32 R = 0; R < (int32)EModifierScope::Num; ++R) { if (K->RangeMask & ModifierRangeBit((EModifierScope)R)) { Cond.Range = (EModifierScope)R; break; } }
				}
			}
			if (!(K->RangeMask & ModifierRangeBit(Cond.Range))) { OutError = FString::Printf(TEXT("\"%s\": condition %s cannot be checked at %s"), *Item, *Cond.Kind.ToString(), GetModifierScopeId(Cond.Range)); return false; }
			if (K->bNeedsName && Cond.Name.IsNone()) { OutError = FString::Printf(TEXT("\"%s\": condition %s needs a name (%s:<name>)"), *Item, *Cond.Kind.ToString(), *Cond.Kind.ToString()); return false; }
			if (K->ValidateName && !K->ValidateName(Cond.Name)) { OutError = FString::Printf(TEXT("\"%s\": %s has no %s"), *Item, *Cond.Kind.ToString(), *Cond.Name.ToString()); return false; }
			E.Conditions.Add(Cond);
		}
		Out.Add(MoveTemp(E));
	}
	return true;
}

bool CheckCondition(const FXWWorld& World, const FModifierTarget& Target, const FModifierCondition& Condition)
{
	const FConditionKind* K = Conditions().Find(Condition.Kind);
	FModifierTarget Subject;
	const bool bHolds = K && K->Fn && Resolve(World, Target, Condition.Range, Subject) && K->Fn(World, Subject, Condition.Name);
	return Condition.bNegate ? !bHolds : bHolds;
}

namespace
{
	/** 收好的条目里属于这个效果、条件都成立的加起来（`Get` 与 `GetYields` 共用；第一版落地 L8c1-2 拆出来） */
	FModifierSum SumHits(const FXWWorld& World, const FModifierTarget& Target, FName Effect, const FModifierEffectDef* Def, const TArray<FModifierHit>& Hits)
	{
		FModifierSum Sum;
		for (const FModifierHit& H : Hits)
		{
			if (H.Entry.Effect != Effect) { continue; }
			bool bAll = true;
			for (const FModifierCondition& C : H.Entry.Conditions) { bAll &= CheckCondition(World, Target, C); }
			if (!bAll) { continue; }
			switch (Def->Stack)
			{
			case EModifierStack::Flat:       Sum.Flat += H.Entry.Value; break;
			case EModifierStack::Percent:    Sum.Percent += H.Entry.Value; break;
			case EModifierStack::Multiplier: Sum.Multiplier *= 1.0f + H.Entry.Value / 100.0f; break;
			case EModifierStack::Flag:       Sum.bFlag |= H.Entry.Value > 0.0f; break;
			case EModifierStack::Max:        Sum.Best = Sum.bHasBest ? FMath::Max(Sum.Best, H.Entry.Value) : H.Entry.Value; Sum.bHasBest = true; break;
			default: break;
			}
		}
		return Sum;
	}
}

namespace
{
	struct FGetKey
	{
		uint8 Scope = 0;
		int32 Index = INDEX_NONE;
		int32 Generation = 0;
		FName Effect;
		bool operator==(const FGetKey& O) const { return Scope == O.Scope && Index == O.Index && Generation == O.Generation && Effect == O.Effect; }
		friend uint32 GetTypeHash(const FGetKey& K) { return HashCombine(HashCombine(::GetTypeHash(K.Scope), ::GetTypeHash(K.Index)), HashCombine(::GetTypeHash(K.Generation), GetTypeHash(K.Effect))); }
	};

	FGetKey MakeKey(const FModifierTarget& T, FName Effect)
	{
		FGetKey K;
		K.Scope = (uint8)T.Scope;
		K.Effect = Effect;
		switch (T.Scope)
		{
		case EModifierScope::Tile:   K.Index = T.Tile; break;
		case EModifierScope::City:   K.Index = T.City.Index; K.Generation = T.City.Generation; break;
		case EModifierScope::Civ:    K.Index = T.Civ.Index; K.Generation = T.Civ.Generation; break;
		case EModifierScope::Person: K.Index = T.Person.Index; K.Generation = T.Person.Generation; break;
		default: break;
		}
		return K;
	}

	TMap<FGetKey, FModifierSum>*& GetCache() { static TMap<FGetKey, FModifierSum>* Cache = nullptr; return Cache; }
	TMap<FGetKey, FModifierSum>& GetCacheStorage() { static TMap<FGetKey, FModifierSum> Storage; return Storage; }
}

FGetCacheScope::FGetCacheScope()
{
	if (!GetCache()) { GetCacheStorage().Reset(); GetCache() = &GetCacheStorage(); bOwner = true; }   // 套着开只认最外层
}

FGetCacheScope::~FGetCacheScope()
{
	if (bOwner) { GetCache() = nullptr; GetCacheStorage().Reset(); }
}

void InvalidateGetCache()
{
	if (GetCache()) { GetCache()->Reset(); }
}

FModifierSum Get(const FXWWorld& World, const FModifierTarget& Target, FName Effect)
{
	if (GetCache())
	{
		const FGetKey Key = MakeKey(Target, Effect);
		if (const FModifierSum* Hit = GetCache()->Find(Key)) { return *Hit; }
		const FModifierSum Sum = [&]() -> FModifierSum
		{
			XWDiag::CountCaller(TEXT("Modifiers::Get"));
			XW_DIAG_SCOPE("Modifiers::Get");
			const FModifierEffectDef* Def = FindEffect(Effect);
			if (!Def || Def->Scope != Target.Scope) { return FModifierSum(); }
			TArray<FModifierHit> Hits;
			Collect(World, Target, QueryFor(Effect), Hits);
			return SumHits(World, Target, Effect, Def, Hits);
		}();
		if (GetCache()) { GetCache()->Add(Key, Sum); }
		return Sum;
	}

	XWDiag::CountCaller(TEXT("Modifiers::Get"));   // 谁在调（性能取样，L9c）
	XW_DIAG_SCOPE("Modifiers::Get");   // 长跑的分阶段计时（L8c1-3）
	const FModifierEffectDef* Def = FindEffect(Effect);
	if (!Def || Def->Scope != Target.Scope) { return FModifierSum(); }
	TArray<FModifierHit> Hits;
	Collect(World, Target, QueryFor(Effect), Hits);
	return SumHits(World, Target, Effect, Def, Hits);
}

float Apply(const FXWWorld& World, const FModifierTarget& Target, FName Effect, float Base)
{
	return Get(World, Target, Effect).Apply(Base);
}

FYields GetYields(const FXWWorld& World, const FModifierTarget& Target)
{
	XW_DIAG_SCOPE("Modifiers::GetYields");   // 长跑的分阶段计时（L8c1-3）
	// 同一个目标只收一遍来源，再按每种产出分（第一版落地 L8c1-2：原来每种产出各收一遍，一次 8 遍）
	FYields Out;
	TArray<FModifierHit> Hits;
	bool bCollected = false;
	for (int32 Y = 0; Y < (int32)EYieldType::Num; ++Y)
	{
		const FName Effect(*(FString(TEXT("Yield.")) + GetYieldId((EYieldType)Y)));
		const FModifierEffectDef* Def = FindEffect(Effect);
		if (!Def || Def->Scope != Target.Scope) { Out.Values[Y] = FModifierSum().Apply(0.0f); continue; }
		if (!bCollected) { Collect(World, Target, QueryFor(NAME_None), Hits); bCollected = true; }   // 8 种产出一起：要全部、不要显示名
		Out.Values[Y] = SumHits(World, Target, Effect, Def, Hits).Apply(0.0f);
	}
	return Out;
}

FYields GetYieldPercents(const FXWWorld& World, const FModifierTarget& Target)
{
	XW_DIAG_SCOPE("Modifiers::GetYieldPercents");
	FYields Out;
	TArray<FModifierHit> Hits;
	bool bCollected = false;
	for (int32 Y = 0; Y < (int32)EYieldType::Num; ++Y)
	{
		const FName Effect(*(FString(TEXT("YieldPct.")) + GetYieldId((EYieldType)Y)));
		const FModifierEffectDef* Def = FindEffect(Effect);
		if (!Def || Def->Scope != Target.Scope) { continue; }
		if (!bCollected) { Collect(World, Target, QueryFor(NAME_None), Hits); bCollected = true; }   // 同 GetYields：只收一遍
		Out.Values[Y] = SumHits(World, Target, Effect, Def, Hits).Percent;
	}
	return Out;
}

void GetActiveHits(const FXWWorld& World, const FModifierTarget& Target, FName Effect, TArray<FModifierHit>& Out)
{
	const FModifierEffectDef* Def = FindEffect(Effect);
	if (!Def || Def->Scope != Target.Scope) { return; }
	TArray<FModifierHit> Hits;
	FModifierQuery Query;
	Query.Effect = Effect;   // 要这个效果、要显示名
	Collect(World, Target, Query, Hits);
	for (FModifierHit& H : Hits)
	{
		if (H.Entry.Effect != Effect) { continue; }
		bool bAll = true;
		for (const FModifierCondition& C : H.Entry.Conditions) { bAll &= CheckCondition(World, Target, C); }
		if (bAll) { Out.Add(MoveTemp(H)); }
	}
}

void Explain(const FXWWorld& World, const FModifierTarget& Target, FName Effect, TArray<FString>& OutLines)
{
	const FModifierEffectDef* Def = FindEffect(Effect);
	if (!Def) { OutLines.Add(FString::Printf(TEXT("%s: ?"), *Effect.ToString())); return; }
	if (Def->Scope != Target.Scope) { OutLines.Add(FString::Printf(TEXT("%s: %s / %s"), *Def->Name, GetModifierScopeId(Def->Scope), GetModifierScopeId(Target.Scope))); return; }
	TArray<FModifierHit> Hits;
	FModifierQuery Query;
	Query.Effect = Effect;   // 界面提示：要这个效果、要显示名
	Collect(World, Target, Query, Hits);
	for (const FModifierHit& H : Hits)
	{
		if (H.Entry.Effect != Effect) { continue; }
		bool bAll = true;
		TArray<FString> Conds;
		for (const FModifierCondition& C : H.Entry.Conditions)
		{
			const bool bOk = CheckCondition(World, Target, C);
			bAll &= bOk;
			Conds.Add(DescribeCondition(C) + (bOk ? TEXT(" [ok]") : TEXT(" [no]")));
		}
		OutLines.Add(FString::Printf(TEXT("%s %s %+g%s%s"), bAll ? TEXT("+") : TEXT("-"), *(H.SourceName.IsEmpty() ? H.SourceId.ToString() : H.SourceName), H.Entry.Value,
			Def->Stack == EModifierStack::Flat || Def->Stack == EModifierStack::Flag || Def->Stack == EModifierStack::Max ? TEXT("") : TEXT("%"),
			Conds.Num() ? *(TEXT(" | ") + FString::Join(Conds, TEXT(", "))) : TEXT("")));
	}
	const FModifierSum Sum = Get(World, Target, Effect);
	OutLines.Add(FString::Printf(TEXT("= %s (%s): flat %+g, best %+g, percent %+g, multiplier x%.3f%s"), *Def->Name, GetModifierStackId(Def->Stack), Sum.Flat, Sum.Best, Sum.Percent, Sum.Multiplier, Sum.bFlag ? TEXT(", on") : TEXT("")));
}

FString DescribeEntries(const TArray<FModifierEntry>& Entries, const FString& Sep)
{
	TArray<FString> Parts;
	for (const FModifierEntry& E : Entries)
	{
		const FModifierEffectDef* Def = FindEffect(E.Effect);
		const bool bPercent = Def && (Def->Stack == EModifierStack::Percent || Def->Stack == EModifierStack::Multiplier);
		const FString Value = FString::Printf(TEXT("%+g%s"), E.Value, bPercent ? TEXT("%") : TEXT(""));
		const FString Name = Def && !Def->Name.IsEmpty() ? Def->Name : E.Effect.ToString();
		TArray<FString> Conds;
		for (const FModifierCondition& C : E.Conditions)
		{
			const FString Key = FString(TEXT("ModifierConditions.")) + C.Kind.ToString() + TEXT(".Name");
			FString Text = XWText::Has(*Key) ? XWText::Str(*Key) : C.Kind.ToString();
			if (!C.Name.IsNone()) { Text += TEXT(" ") + C.Name.ToString(); }
			Conds.Add(C.bNegate ? TEXT("!") + Text : Text);
		}
		Parts.Add(Conds.Num() == 0 ? XWText::Fmt(TEXT("Modifier.Entry"), TEXT("Effect"), FText::FromString(Name), TEXT("Value"), FText::FromString(Value))
			: XWText::Fmt(TEXT("Modifier.EntryIf"), TEXT("Effect"), FText::FromString(Name), TEXT("Value"), FText::FromString(Value), TEXT("Conds"), FText::FromString(FString::Join(Conds, *XWText::Str(TEXT("Common.ListSep"))))));
	}
	return FString::Join(Parts, *Sep);
}

} // namespace XWModifiers
