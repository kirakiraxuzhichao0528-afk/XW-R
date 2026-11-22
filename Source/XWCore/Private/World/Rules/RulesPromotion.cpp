// Copyright Epic Games, Inc. All Rights Reserved.

// 城里的岗位与晋升：专家岗、侍奉与修行、晋升、晋升信心、交回安抚物、构筑术式、穿装备。

#include "World/Rules.h"
#include "World/Rules/RulesShared.h"

namespace XWRules
{
// ---- 当专家 / 离岗（d4） ----

float TileValue(const FXWWorld& World, int32 Tile, const FCivilization& Civ)
{
	return XWAIRules::WeightedYield(FYieldTable::GetPlaceholder().ComputeTileYields(World.GetMap(), Tile, &Civ.Progress), &Civ);
}

namespace
{
	/** 一个在这栋楼里工作的人值多少：楼表 WorkerYields，按产出权重（2.0 落地 B5） */
	float SpecialistValue(const FXWWorld& World, const FBuildingDef& Def, const FCivilization& Civ)
	{
		return XWAIRules::WeightedYield(Def.WorkerYields, &Civ);
	}

	/** 这格楼是不是侍奉的地方（带「侍奉」的楼：祈祷殿、大圣堂；2.0 落地 B5：原圣地区域） */
	bool IsServePost(const FXWWorld& World, FDistrictHandle DH)
	{
		const FDistrict* D = World.GetDistricts().Find(DH);
		const FBuildingDef* Def = D ? XWBuilding::Find(D->Building) : nullptr;
		return Def && Def->Tags.Contains(TEXT("Serve"));
	}

	/** 本城领土里能耕、没人耕的格里最好的一格值多少（口径同市民分配；没有就 0） */
	float BestFreeTileValue(const FXWWorld& World, FCityHandle CityHandle, const FCity& City, const FCivilization& Civ, int32* OutTile = nullptr)
	{
		TArray<int32> Workable;
		World.GetCities().GetWorkableTiles(CityHandle, World.GetGrid(), World.CityParams, Workable);
		TSet<int32> Worked;
		for (const TPair<FPersonHandle, int32>& W : City.WorkAssignments) { Worked.Add(W.Value); }
		float Best = 0.0f;
		for (int32 Tile : Workable)
		{
			if (Tile == City.CenterTile || Worked.Contains(Tile) || World.GetCities().GetTileOwner(Tile) != CityHandle) { continue; }
			if ((!XWCityYields::IsTileWorkable(World.GetMap().GetTile(Tile), World.GetDistricts().CityHasBuildingTag(CityHandle, TEXT("WaterWork"))) && !XWBuildingTiles::IsHomeWorkable(World, CityHandle, Tile)) || World.GetMap().HasConstructedWonder(Tile)
				|| World.GetDistricts().HasDistrictAt(Tile) || World.GetCities().IsTileReserved(Tile)) { continue; }   // 区域格、在建占着的格不能耕（2026-10-07）
			const float V = TileValue(World, Tile, Civ);
			if (V > Best) { Best = V; if (OutTile) { *OutTile = Tile; } }
		}
		return Best;
	}

	/** 本城净食物：产出 − 市民 × 每人吃粮（口径同城市成长） */
	float NetFood(const FXWWorld& World, FCityHandle CityHandle, const FCity& City)
	{
		int32 Eaters = 0;
		for (FPersonHandle H : City.Citizens)
		{
			const FPerson* P = World.GetEntities().FindPerson(H);
			if (P) { ++Eaters; }
		}
		return XWCityYields::ComputeCityYields(World, CityHandle).Get(EYieldType::Food) - Eaters * World.GrowthParams.FoodPerCitizen;
	}

	/**
	 * 这个区域的空位该派谁：没分到地的先，再挑耕的那格最差的；城主、王、倒下的、已经是专家的、这回合刚离岗的不挑。
	 * 净收益 = 专家值 −「机会」（他耕的那格与空着的最好一格取高）≥「当专家最低净收益」，从地里抽人还要抽完净食物 ≥ 0。没人合适返回空
	 */
	FPersonHandle FindStaff(const FXWWorld& World, FCityHandle CityHandle, const FCity& City, const FCivilization& Civ, FPersonHandle King,
		float Value, const TSet<FPersonHandle>& Skip, FString& OutWhy)
	{
		FPersonHandle Pick;
		float PickTile = TNumericLimits<float>::Max();
		int32 PickWork = INDEX_NONE;
		for (FPersonHandle H : City.Citizens)
		{
			const FPerson* P = World.GetEntities().FindPerson(H);
			if (!P || H == XWGovernor::GetGovernor(World, City) || H == King || P->IsIncapacitated() || Skip.Contains(H) || P->bPostLocked) { continue; }   // 锁了岗的不挪（L9c 神授）
			if (!XWLifeStage::IsAdult(*P) || XWErrands::IsOccupied(World, H)) { continue; }   // 未成年、在办历练的不接这条令（L9c 年龄链条，2026-10-30 用户定：替 AI 挑人下个人指令的地方一律跳过未成年）
			if (World.GetDistricts().GetSpecialistDistrict(H).IsSet()) { continue; }
			const int32* Work = City.WorkAssignments.Find(H);
			const float V = Work ? TileValue(World, *Work, Civ) : -1.0f;
			if (V < PickTile) { Pick = H; PickTile = V; PickWork = Work ? *Work : INDEX_NONE; }
		}
		if (!Pick.IsSet()) { return Pick; }
		const float Opportunity = FMath::Max(FMath::Max(PickTile, 0.0f), BestFreeTileValue(World, CityHandle, City, Civ));
		if (Value - Opportunity < XWAIRules::GetThreshold(TEXT("SpecialistMinNetGain"))) { return FPersonHandle(); }
		if (PickWork != INDEX_NONE)
		{
			const float TileFood = FYieldTable::GetPlaceholder().ComputeTileYields(World.GetMap(), PickWork, &Civ.Progress).Get(EYieldType::Food);
			if (NetFood(World, CityHandle, City) - TileFood < 0.0f) { return FPersonHandle(); }
		}
		OutWhy = PickWork == INDEX_NONE
			? XWText::Fmt(TEXT("Rule.Why.SpecialistNoTile"), TEXT("Value"), XWText::Num(Value, 1), TEXT("Best"), XWText::Num(Opportunity, 1))
			: XWText::Fmt(TEXT("Rule.Why.SpecialistBetter"), TEXT("Value"), XWText::Num(Value, 1), TEXT("Best"), XWText::Num(Opportunity, 1));
		return Pick;
	}

	/** 城受威胁：市中心步行 5 步内有交战国的人或怪物站着（派城墙守卫用，建筑岗位 3d-4） */
	bool CityThreatened(const FXWWorld& World, FCityHandle CityHandle)
	{
		const FCity* City = World.GetCities().Find(CityHandle);
		const FRangeDef* Range = XWSpatial::FindRange(TEXT("Walk5"));
		if (!City || !Range || City->CenterTile == INDEX_NONE) { return false; }
		TArray<FSpatialPersonHit> Hits;
		XWSpatial::GetPeopleWithin(World, City->CenterTile, Range->Radius, Range->Distance, Hits, [&World, City](FPersonHandle H)
		{
			const FPerson* P = World.GetEntities().FindPerson(H);
			if (!P || !P->IsStanding()) { return false; }
			return P->IsMonster() || (P->Civilization.IsSet() && XWRelations::IsAtWar(World.GetEntities(), P->Civilization, City->Civilization));
		});
		return Hits.Num() > 0;
	}

	/** 一个岗位对 AI 值多少：有专家产出的照旧；城墙守卫看受不受威胁、古树林隐修看民心（建筑岗位 3d-4）；0 = 不派、在岗的会离岗 */
	/** 首都库里有没有安抚物（AI 派铁匠用，第 4 步 4d-2） */
	bool CapitalHasAppeasement(const FXWWorld& World, FCityHandle CityHandle)
	{
		const FCity* City = World.GetCities().Find(CityHandle);
		const FCityHandle Capital = City ? World.GetCities().GetCapitalOf(City->Civilization) : FCityHandle();
		if (!Capital.IsSet()) { return false; }
		TArray<FItemHandle> Stock;
		XWItems::GetStoredIn(World, Capital, Stock);
		return Stock.ContainsByPredicate([&World](FItemHandle H)
		{
			const FItemInstance* It = World.Items.Find(H);
			const FItemDef* Def = It ? XWItems::FindDef(It->DefId) : nullptr;
			return Def && Def->Category == XWItems::GetAppeasementCategory();
		});
	}

	float PostValue(const FXWWorld& World, FCityHandle CityHandle, FDistrictHandle DH, const FCivilization& Civ)
	{
		const FDistrict* D = World.GetDistricts().Find(DH);
		if (!D) { return 0.0f; }
		const FName Craft = XWBuildingPosts::GetPostCraft(World, DH);
		const FBuildingDef* Def = XWBuilding::Find(D->Building);
		if (Def && !Def->WorkerYields.IsZero())
		{
			const float Value = SpecialistValue(World, *Def, Civ);
			// 铁匠（4d-2）：打造要有铁匠在岗——首都库里有安抚物时，工匠区岗位至少值 SmithPostValue
			if (Craft == TEXT("Craft.Smithing") && CapitalHasAppeasement(World, CityHandle)) { return FMath::Max(Value, XWAIRules::GetThreshold(TEXT("SmithPostValue"))); }
			// 守城（城墙删了以后守卫挪到兵营线，用户 11-11）：城受威胁时兵营线的岗位至少值 GuardPostValue
			if (Craft == TEXT("Craft.Drill") && CityThreatened(World, CityHandle)) { return FMath::Max(Value, XWAIRules::GetThreshold(TEXT("GuardPostValue"))); }
			return Value;
		}
		if (Craft == TEXT("Craft.Contemplation")) { return XWSerenity::ComputeCityMorale(CityHandle, World).Level > ESerenityLevel::Calm ? XWAIRules::GetThreshold(TEXT("HermitPostValue")) : 0.0f; }
		return 0.0f;
	}

	/** 城里的人当专家 / 离岗：每座城每回合一遍，在派外出工作之后（外出先挑人） */
	bool NeedsService(const FXWWorld& World, FPersonHandle H);

	/** 侍奉（晋升补给，第一版落地 L8c6-5）：这座城里只差侍奉的人，凑得齐安抚物的先（市民名单序）；王、城主、外派或办差事的不算；在别的楼当专家的也算（挪过来，2.0 落地 B10） */
	FPersonHandle FindServant(const FXWWorld& World, const FCity& City, FPersonHandle King, const TSet<FPersonHandle>& Skip)
	{
		const FCityHandle Capital = World.GetCities().GetCapitalOf(City.Civilization);
		TArray<FItemHandle> Stock;
		if (Capital.IsSet()) { XWItems::GetStoredIn(World, Capital, Stock); }
		Stock.Sort();
		FPersonHandle Fallback;
		for (FPersonHandle H : City.Citizens)
		{
			const FPerson* P = World.GetEntities().FindPerson(H);
			if (!P || Skip.Contains(H) || P->bPostLocked || !P->IsStanding() || !XWLifeStage::IsAdult(*P) || H == King || H == XWGovernor::GetGovernor(World, City)) { continue; }   // 未成年不接个人指令（L9c 年龄链条，2026-10-30 用户定：替 AI 挑人下个人指令的地方一律跳过未成年）
			// 在别的楼当专家的也挑，挪去圣堂（2.0 落地 B10：信徒多半已在别的楼当专家，原来一律跳过，圣堂岗让凡人坐着、信徒攒不上侍奉）；已在侍奉楼里的不挑
			if (const FDistrictHandle Post = World.GetDistricts().GetSpecialistDistrict(H); Post.IsSet() && IsServePost(World, Post)) { continue; }
			if (World.Errands.Walks.Contains(H) || XWErrands::IsBusy(World, H) || !NeedsService(World, H)) { continue; }
			if (XWAIDecisions::GetGoal(World, H) == TEXT("AimFaith") || PickPromotionItems(World, H, *P, Stock).Num() > 0) { return H; }   // 敬神的先（L8c6-7）
			if (!Fallback.IsSet()) { Fallback = H; }
		}
		return Fallback;
	}

	/** 带「修行」标签的楼所在的区域（大圣堂、林中隐所；凝聚 6） */
	bool IsCultivatePost(const FXWWorld& World, FDistrictHandle DH)
	{
		static const FName Cultivate(TEXT("Cultivate"));
		const FDistrict* D = World.GetDistricts().Find(DH);
		const FBuildingDef* Def = D ? XWBuilding::Find(D->Building) : nullptr;
		return Def && Def->Tags.Contains(Cultivate);
	}

	/** 修行与侍奉（L9c 神性与理性）：这座城里还没当专家的主教候选；圣地再看求注视、主神爱侍奉的司祭（市民名单序） */
	FPersonHandle FindCultivator(const FXWWorld& World, const FCity& City, FPersonHandle King, const TSet<FPersonHandle>& Skip, bool bHolySite)
	{
		FPersonHandle Seeker;
		for (FPersonHandle H : City.Citizens)
		{
			const FPerson* P = World.GetEntities().FindPerson(H);
			if (!P || Skip.Contains(H) || P->bPostLocked || !P->IsStanding() || !XWLifeStage::IsAdult(*P) || H == King || H == XWGovernor::GetGovernor(World, City)) { continue; }
			if (World.GetDistricts().GetSpecialistDistrict(H).IsSet() || World.Errands.Walks.Contains(H) || XWErrands::IsBusy(World, H)) { continue; }
			if (IsBishopCandidate(World, H)) { return H; }
			if (bHolySite && !Seeker.IsSet() && XWAIDecisions::GetGoal(World, H) == TEXT("AimGaze") && GazeGodLoves(World, H, TEXT("Change.Served"))) { Seeker = H; }
		}
		return Seeker;
	}
}

void StaffSpecialists(FXWWorld& World, FCivilizationHandle CivHandle, FRuleStats& Stats)
{
	const FCivilization* Civ = World.GetEntities().FindCivilization(CivHandle);
	if (!Civ) { return; }
	const float MinGain = XWAIRules::GetThreshold(TEXT("SpecialistMinNetGain"));
	const FPersonHandle King = XWGovernor::GetMonarch(World, CivHandle);
	TArray<FCityHandle> Cities;
	World.GetCities().GetCitiesOf(CivHandle, Cities);
	for (FCityHandle CityHandle : Cities)   // 注册表序：确定
	{
		TArray<FDistrictHandle> Posts;
		World.GetDistricts().GetDistrictsOf(CityHandle, Posts);
		Posts.RemoveAll([&World](FDistrictHandle DH) { const FDistrict* D = World.GetDistricts().Find(DH); return !D || World.GetDistricts().GetSpecialistSlots(DH) <= 0; });   // 有岗位就算（3d-4：城墙守卫、古树林隐修没有专家产出也收人）
		TMap<FDistrictHandle, float> PostValues;
		for (FDistrictHandle DH : Posts) { PostValues.Add(DH, PostValue(World, CityHandle, DH, *Civ)); }
		Algo::StableSortBy(Posts, [&PostValues](FDistrictHandle DH) { return -PostValues[DH]; });   // 专家值高的先填
		TSet<FPersonHandle> LeftThisTurn;
		for (FDistrictHandle DH : Posts)
		{
			const bool bServe = IsServePost(World, DH);
			const FBuildingDef* PostDef = XWBuilding::Find(World.GetDistricts().Find(DH)->Building);
			const float Value = PostValues[DH];

			// 离岗：空着的好地比当专家强（皈依神启 2.0 落地 B6-2 删）
			const TArray<FPersonHandle> Staff = World.GetDistricts().Find(DH)->Workers;
			for (FPersonHandle H : Staff)
			{
				const FCity* City = World.GetCities().Find(CityHandle);
				const FPerson* P = World.GetEntities().FindPerson(H);
				if (!City || !P || P->bPostLocked) { continue; }   // 锁了岗的不离岗（L9c 神授）
				if (bServe && NeedsService(World, H)) { continue; }   // 侍奉还没满：不离岗（L8c6-5）
				if ((bServe || IsCultivatePost(World, DH)) && IsBishopCandidate(World, H)) { continue; }   // 主教候选在修行岗、圣地凝聚，不离岗（L9c 神性与理性排岗）
				FString Why;
				int32 FreeTile = INDEX_NONE;
				const float Free = BestFreeTileValue(World, CityHandle, *City, *Civ, &FreeTile);
				if (Free - Value >= MinGain)
				{
					Why = XWText::Fmt(TEXT("Rule.Why.TileBetter"), TEXT("Free"), XWText::Num(Free, 1), TEXT("Value"), XWText::Num(Value, 1));
				}
				if (Why.IsEmpty()) { continue; }
				bool bLeft = false;
				if (FreeTile != INDEX_NONE)   // 离开楼 = 去耕那格最好的空地（2.0 落地 B5：离岗指令删了，换一处工作就离开原来那处）
				{
					FXWCommand C;
					C.Verb = ECommandVerb::WorkTile;
					C.Issuer = H;
					C.City = CityHandle;
					C.Tile = FreeTile;
					C.Reason = Why;
					bLeft = IssueOne(World, Stats, C);
				}
				else if (const FDistrictHandle Post = World.GetDistricts().GetSpecialistDistrict(H); Post.IsSet())
				{
					bLeft = World.GetDistricts().RemoveSpecialist(Post, H, World.GetEntities());
				}
				if (bLeft) { LeftThisTurn.Add(H); }
			}

			// 让位：侍奉岗满了、本城有只差侍奉的人等着，不用侍奉的人让一个位子（2.0 落地 B10-5：b10a 圣地岗九成坐着非信徒，信徒攒不满侍奉）
			if (bServe && World.GetDistricts().GetFreeSpecialistSlots(DH) <= 0)
			{
				const FCity* City = World.GetCities().Find(CityHandle);
				if (City && FindServant(World, *City, King, LeftThisTurn).IsSet())
				{
					const TArray<FPersonHandle> Holders = World.GetDistricts().Find(DH)->Workers;
					for (FPersonHandle H : Holders)
					{
						const FPerson* P = World.GetEntities().FindPerson(H);
						if (!P || P->bPostLocked || NeedsService(World, H) || IsBishopCandidate(World, H)) { continue; }
						if (World.GetDistricts().RemoveSpecialist(DH, H, World.GetEntities())) { LeftThisTurn.Add(H); break; }
					}
				}
			}

			// 当专家：空位从高到低填，没人合适就停
			while (World.GetDistricts().GetFreeSpecialistSlots(DH) > 0)
			{
				const FCity* City = World.GetCities().Find(CityHandle);
				if (!City) { break; }
				FString Why;
				FPersonHandle Pick;
				if (!Pick.IsSet() && (bServe || IsCultivatePost(World, DH))) { Pick = FindCultivator(World, *City, King, LeftThisTurn, bServe); if (Pick.IsSet()) { Why = XWText::Str(TEXT("Rule.Why.Cultivate")); } }   // 主教候选先进修行岗、圣地；求注视、主神爱侍奉的先进圣地（L9c 神性与理性）
				if (!Pick.IsSet() && bServe) { Pick = FindServant(World, *City, King, LeftThisTurn); if (Pick.IsSet()) { Why = XWText::Str(TEXT("Rule.Why.Serve")); } }   // 只差侍奉的人先（L8c6-5）
				if (!Pick.IsSet()) { Pick = FindStaff(World, CityHandle, *City, *Civ, King, Value, LeftThisTurn, Why); }
				if (!Pick.IsSet()) { break; }
				FXWCommand C;
				C.Verb = ECommandVerb::WorkTile;   // 进楼工作（2.0 落地 B5）
				C.Issuer = Pick;
				C.City = CityHandle;
				C.Tile = World.GetDistricts().Find(DH)->TileIndex;
				const FString PostName = PostDef ? PostDef->DisplayName : FString();
				C.Reason = XWText::Fmt(TEXT("Rule.Why.Specialist"), TEXT("District"), FText::FromString(PostName), TEXT("Specialist"), FText::FromString(PostName), TEXT("Why"), FText::FromString(Why));
				if (!IssueOne(World, Stats, C)) { LeftThisTurn.Add(Pick); }   // 被拒：这回合跳过他、试下一个，不再整个区域停下（L9c 年龄链条，2026-10-30 用户定：替 AI 挑人下个人指令的地方一律跳过未成年）
			}
		}
	}
}

namespace
{
	/** 这个人晋升只差侍奉（在圣地当专家的回合不够；前面的条件都过了） */
	bool NeedsService(const FXWWorld& World, FPersonHandle H)
	{
		const FCityHandle City = World.GetCities().GetCityOf(H);
		return City.IsSet() && XWSequence::CanPromote(World, H, City, NAME_None, {}) == EBreakthroughResult::NotServed;
	}
}

/** 本国有没有人晋升只差安抚物：前面的条件都过了，首都库里与身上凑不齐（晋升补给，L8c6-5） */
bool WantsAppeasement(const FXWWorld& World, FCivilizationHandle CivHandle)
{
	const FCityHandle Capital = World.GetCities().GetCapitalOf(CivHandle);
	const FCivilization* Civ = World.GetEntities().FindCivilization(CivHandle);
	if (!Capital.IsSet() || !Civ) { return false; }
	TArray<FItemHandle> Stock;
	XWItems::GetStoredIn(World, Capital, Stock);
	Stock.Sort();
	for (FPersonHandle H : Civ->People)
	{
		const FPerson* P = World.GetEntities().FindPerson(H);
		const FCityHandle City = World.GetCities().GetCityOf(H);
		if (!P || P->IsMonster() || !City.IsSet() || XWSequence::CanPromote(World, H, City, NAME_None, {}) != EBreakthroughResult::WrongAppeasementCount) { continue; }
		if (PickPromotionItems(World, H, *P, Stock).Num() == 0) { return true; }
	}
	return false;
}

/**
 * 首都库里给本国被神挑中的天使留的容纳叶子（用户 11-16 第 59 问甲）：晋升表天使那一行（神话 2 件、种类不同、首项属性对本途径），
 * 他身上已带的种类先算上，缺几件就从首都库里按句柄序留几件；晋升（`PickPromotionItems`）、打造与集市、拍卖（`ReservedForPromotion`）都不拿。
 * 按回合 + 道具摆放版本 + 国缓存（耗时：每国每回合至多算一次，扫一遍首都库）
 */
const TSet<FItemHandle>& ReservedForContain(const FXWWorld& World, FCivilizationHandle Civ)
{
	struct FCache { const FXWWorld* World = nullptr; int32 Turn = INDEX_NONE; uint32 Version = 0; TMap<FCivilizationHandle, TSet<FItemHandle>> ByCiv; };
	static FCache Cache;
	if (Cache.World != &World || Cache.Turn != World.GetCurrentTurn() || Cache.Version != XWItems::GetPlacementVersion())
	{
		Cache.World = &World; Cache.Turn = World.GetCurrentTurn(); Cache.Version = XWItems::GetPlacementVersion(); Cache.ByCiv.Reset();
	}
	if (const TSet<FItemHandle>* Hit = Cache.ByCiv.Find(Civ)) { return *Hit; }
	TSet<FItemHandle>& Out = Cache.ByCiv.Add(Civ);
	const FCityHandle Capital = World.GetCities().GetCapitalOf(Civ);
	const FSequencePromotionDef* Cost = XWSequencePromotion::FindFor(ESequenceRank::Angel);
	if (!Capital.IsSet() || !Cost) { return Out; }
	TArray<FGodHandle> Gods;
	World.GetGods().GetAllGods(Gods);   // 登记序：确定
	TArray<FItemHandle> Stored;
	for (FGodHandle G : Gods)
	{
		const FPersonHandle Angel = XWSequence::GetChosenOf(World, G);
		const FPerson* A = World.GetEntities().FindPerson(Angel);
		const FName Pathway = A ? XWSequence::GetPathwayOf(World, Angel) : NAME_None;
		if (!A || A->Civilization != Civ || Pathway.IsNone()) { continue; }
		auto KindOf = [&World, &Pathway, Cost](FItemHandle I) -> FName
		{
			const FItemInstance* It = World.Items.Find(I);
			const FItemDef* Def = It ? XWItems::FindDef(It->DefId) : nullptr;
			return Def && Def->Category == XWItems::GetAppeasementCategory() && XWSequence::FitsPromotion(Pathway, *Cost, *It) ? It->DefId : NAME_None;
		};
		TSet<FName> Kinds;
		TArray<FItemHandle> Held;
		XWItems::GetHeldBy(World, Angel, Held);
		for (FItemHandle I : Held) { const FName K = KindOf(I); if (!K.IsNone()) { Kinds.Add(K); } }
		if (Stored.Num() == 0) { XWItems::GetStoredIn(World, Capital, Stored); Stored.Sort(); }
		for (FItemHandle I : Stored)
		{
			if (Kinds.Num() >= Cost->Count) { break; }
			const FName K = KindOf(I);
			if (K.IsNone() || Kinds.Contains(K) || Out.Contains(I)) { continue; }
			Kinds.Add(K);
			Out.Add(I);
		}
	}
	return Out;
}

TArray<FItemHandle> PickPromotionItems(const FXWWorld& World, FPersonHandle H, const FPerson& P, const TArray<FItemHandle>& SharedStock)
{
	TArray<FItemHandle> Out;
	const FName Pathway = XWSequence::GetPathwayOf(World, H);
	const FSequencePromotionDef* Cost = XWSequencePromotion::FindFor(P.Rank);
	if (Pathway.IsNone() || !Cost) { return Out; }
	TArray<FItemHandle> Stock;   // 先用自己身上带的，再用首都国库的（补完 C3b-0）
	XWItems::GetHeldBy(World, H, Stock);
	Stock.Sort();
	Stock.Append(SharedStock);
	if (const TSet<FItemHandle>& Kept = ReservedForContain(World, P.Civilization); Kept.Num() > 0)   // 给被挑中的天使留的容纳叶子谁都不拿（用户 11-16 第 59 问甲）
	{
		Stock.RemoveAll([&Kept](FItemHandle I) { return Kept.Contains(I); });
	}
	// 先筛掉用不上的再按档排（2.0 落地 B10 性能：首都库存上千件时整份排序太慢）；稳定排序，筛掉的本来就跳过，挑出来的不变
	Stock.RemoveAll([&World, &Pathway, Cost](FItemHandle I)
	{
		const FItemInstance* It = World.Items.Find(I);
		const FItemDef* Def = It ? XWItems::FindDef(It->DefId) : nullptr;
		return !Def || Def->Category != XWItems::GetAppeasementCategory() || !XWSequence::FitsPromotion(Pathway, *Cost, *It);
	});
	TSet<FName> Used;
	for (FItemHandle I : LowestTierFirst(World, Stock))   // 先挑低档，省着高档（L9c-1c）；同一档里照旧先用自己身上带的
	{
		if (Out.Num() >= Cost->Count) { break; }
		const FItemInstance* It = World.Items.Find(I);
		if (Used.Contains(It->DefId)) { continue; }
		Used.Add(It->DefId);
		Out.Add(I);
	}
	if (Out.Num() != Cost->Count) { Out.Reset(); }
	return Out;
}

namespace
{
	/**
	 * 王有多想先升他（N10，重做落地 3c，用户定甲，C0-13）：王本人 = 王的心气；别人 = 王对他的（信任 + 尊敬 + 在乎度）÷ 3，
	 * 减去王对他「猜疑、竞争、仇恨度」里最强的一项。只读王自己心里的数（C1-05：候选人对王忠不忠心王看不到）
	 */
	float PromoteWish(const FXWWorld& World, FCivilizationHandle Civ, FPersonHandle King, FPersonHandle H)
	{
		if (!King.IsSet()) { return 0.0f; }
		if (H == King) { return XWSerenity::GetCitizenMorale(World, King, Civ, King, FPersonHandle()); }
		const float Plus = (XWBonds::GetEffective(World, King, TEXT("Trust"), H) + XWBonds::GetEffective(World, King, TEXT("Respect"), H) + XWBonds::GetCare(World, King, H)) / 3.0f;
		const float Minus = FMath::Max3(FMath::Max(0.0f, -XWBonds::GetEffective(World, King, TEXT("Trust"), H)), XWBonds::GetEffective(World, King, TEXT("Rivalry"), H), XWBonds::GetGrudge(World, King, H));
		return Plus - Minus;
	}
}

/**
 * 晋升（e2；重做落地 3c）：本文明的城里市民就地晋升，每个文明每回合最多 1 人。候选 = 有途径、没倒下、首都库里凑得齐安抚物的人，
 * 按王有多想升他（`PromoteWish`）从高到低排，一样再按理性容量从高到低（同分按城登记序、市民名单序）；
 * 挨个试：首都库里的件赐到他身上，带着件过 `CanPromote` 就下令，不过（理性、神性等别的关）就退回首都库、试下一个（L9c 信徒过半 b50d 查出：原来只试排第一的，卡住就整国不升）
 */
void PromoteOne(FXWWorld& World, FCivilizationHandle CivHandle, FRuleStats& Stats)
{
	const FCityHandle Capital = World.GetCities().GetCapitalOf(CivHandle);
	if (!Capital.IsSet()) { return; }
	const FPersonHandle King = World.GetRulerOf(CivHandle);
	TArray<FItemHandle> Stock;
	XWItems::GetStoredIn(World, Capital, Stock);
	Stock.Sort();
	struct FCandidate { FPersonHandle Person; FCityHandle City; float Wish = 0.0f; float Capacity = 0.0f; };
	TArray<FCandidate> Candidates;
	TArray<FCityHandle> Cities;
	World.GetCities().GetCitiesOf(CivHandle, Cities);
	for (FCityHandle CityHandle : Cities)
	{
		const FCity* City = World.GetCities().Find(CityHandle);
		if (!City) { continue; }
		for (FPersonHandle H : City->Citizens)
		{
			const FPerson* P = World.GetEntities().FindPerson(H);
			if (!P || P->IsIncapacitated() || !XWLifeStage::IsAdult(*P)) { continue; }   // 未成年不接个人指令（L9c 信徒过半 b50f：王在乎自己的孩子，原来常挑中孩子、令被拒）
			const float Wish = PromoteWish(World, CivHandle, King, H) + (XWAIDecisions::GetGoal(World, H) == TEXT("AimRise") ? XWAIRules::GetThreshold(TEXT("GoalRisePromoteWish")) : 0.0f);   // 往上爬的排在前面（L8c6-7）
			Candidates.Add({ H, CityHandle, Wish, P->ReasonCapacity });
		}
	}
	Candidates.StableSort([](const FCandidate& A, const FCandidate& B) { return A.Wish > B.Wish || (A.Wish == B.Wish && A.Capacity > B.Capacity); });
	{   // 王挑司祭先看理性（L9c 神性与理性，用户定）：这条途径司祭名额剩到 PriestQuotaTight 以下，理性够主教的信徒排在别的信徒前面
		const FCivilization* CivP = World.GetEntities().FindCivilization(CivHandle);
		const FName Pathway = CivP ? CivP->Pathway : NAME_None;
		const int32 Left = Pathway.IsNone() ? 0 : GetSequenceQuota(ESequenceRank::Priest) - XWSequence::CountRankOnPathway(World, Pathway, ESequenceRank::Priest);
		if (!Pathway.IsNone() && Left <= FMath::RoundToInt(XWAIRules::GetThreshold(TEXT("PriestQuotaTight"))))
		{
			const float Thr = GetDivinityThreshold(ESequenceRank::Bishop);
			const FPromotionParams& PP = XWParams::Get<FPromotionParams>();
			const float Ahead = 2.0f * PP.TierStoredReason[1] + 2.0f * PP.TierStoredReason[2];   // 到主教前还要吃的凝固理性：优秀 2 件（升司祭）+ 无暇 2 件（升主教）；普通 2 件已经吃过
			auto Unfit = [&World, Thr, Ahead](const FCandidate& C) { const FPerson* P = World.GetEntities().FindPerson(C.Person); return P && P->Rank == ESequenceRank::Believer && P->ReasonCapacity + Ahead < Thr; };
			Candidates.StableSort([&Unfit](const FCandidate& A, const FCandidate& B) { return !Unfit(A) && Unfit(B); });
		}
	}
	{   // 王挑主教也先看理性（用户 11-16 第 73 问甲，照上面司祭那条）：主教名额剩到 BishopQuotaTight 以下，理性够天使的司祭排在别的司祭前面；
		// 一条途径主教只有 9 位、活 600 年，不够格的先占满了就出不了天使（aqq 瓦卢西亚）；只排先后，没有够格的照旧升别的
		const FCivilization* CivB = World.GetEntities().FindCivilization(CivHandle);
		const FName Pathway = CivB ? CivB->Pathway : NAME_None;
		const int32 Left = Pathway.IsNone() ? 0 : GetSequenceQuota(ESequenceRank::Bishop) - XWSequence::CountRankOnPathway(World, Pathway, ESequenceRank::Bishop);
		if (!Pathway.IsNone() && Left <= FMath::RoundToInt(XWAIRules::GetThreshold(TEXT("BishopQuotaTight"))))
		{
			const float Thr = GetDivinityThreshold(ESequenceRank::Angel);
			const FPromotionParams& PP = XWParams::Get<FPromotionParams>();
			const float Ahead = 2.0f * PP.TierStoredReason[2] + 2.0f * PP.TierStoredReason[3];   // 到天使前还要吃的凝固理性：无暇 2 件（升主教）+ 完美 2 件（升天使）
			auto Unfit = [&World, Thr, Ahead](const FCandidate& C) { const FPerson* P = World.GetEntities().FindPerson(C.Person); return P && P->Rank == ESequenceRank::Priest && P->ReasonCapacity + Ahead < Thr; };
			Candidates.StableSort([&Unfit](const FCandidate& A, const FCandidate& B) { return !Unfit(A) && Unfit(B); });
		}
	}
	Candidates.StableSort([&World, King](const FCandidate& A, const FCandidate& B)   // 王点名优先晋升的排在最前（内容审核第 1 批：敕令「优先晋升」）
	{
		return XWNetwork::HasLabel(World, FNetNode::Of(King), TEXT("PromoteFirst"), FNetNode::Of(A.Person)) && !XWNetwork::HasLabel(World, FNetNode::Of(King), TEXT("PromoteFirst"), FNetNode::Of(B.Person));
	});
	for (const FCandidate& Cand : Candidates)
	{
		const FPerson* P = World.GetEntities().FindPerson(Cand.Person);
		if (!P) { continue; }
		const TArray<FItemHandle> Items = PickPromotionItems(World, Cand.Person, *P, Stock);
		if (Items.Num() == 0) { continue; }
		const bool bAllHeld = !Items.ContainsByPredicate([&World, &Cand](FItemHandle I) { return !XWItems::IsAvailableTo(World, I, Cand.Person); });
		if (bAllHeld ? XWSequence::CanPromote(World, Cand.Person, Cand.City, NAME_None, Items) != EBreakthroughResult::Ok   // 首都库里的件还没赐到他身上：先只看安抚物之前的几关（L9c 交易第二轮）
			: XWSequence::CanPromote(World, Cand.Person, Cand.City, NAME_None, {}) != EBreakthroughResult::WrongAppeasementCount) { continue; }
		if (P->Rank == ESequenceRank::Priest && XWSequence::PickGodSkillFor(World, Cand.Person, XWSequence::GetPathwayOf(World, Cand.Person)).IsNone()) { continue; }   // 主教要有神赐术式可选
		TArray<FItemHandle> Granted;
		for (FItemHandle Item : Items)   // 首都库里的那几件王先赐到他身上（L9c 交易第二轮：国库的不再人人能用）；不走敕令「赐安抚物」——那道敕令要星解锁，前期就升不了人
		{
			const FItemInstance* It = World.Items.Find(Item);
			if (!It || It->Where.Place != EItemPlace::City) { continue; }
			if (XWItems::MoveTo(World, Item, FItemLocation::HeldBy(Cand.Person))) { Granted.Add(Item); }
		}
		if (XWSequence::CanPromote(World, Cand.Person, Cand.City, NAME_None, Items) != EBreakthroughResult::Ok)   // 赐了还升不了（别的关）：退回首都库，试下一个
		{
			for (FItemHandle Item : Granted) { XWItems::MoveTo(World, Item, FItemLocation::InCity(Capital)); }
			continue;
		}
		FXWCommand C;
		C.Verb = ECommandVerb::Promote;
		C.Issuer = Cand.Person;
		C.City = Cand.City;
		C.Items = Items;
		if (P->Rank == ESequenceRank::Priest) { C.Id = XWSequence::PickGodSkillFor(World, Cand.Person, XWSequence::GetPathwayOf(World, Cand.Person)); }   // 按四维挑（用户定乙，3c-2c）
		const FCity* City = World.GetCities().Find(Cand.City);
		C.Reason = XWText::Fmt(TEXT("Rule.Why.Promote"), TEXT("Wish"), XWText::Num(Cand.Wish), TEXT("City"), FText::FromString(City ? City->Name : FString()), TEXT("Items"), XWText::Int(Items.Num()));
		if (IssueOne(World, Stats, C)) { return; }
		for (FItemHandle Item : Granted)   // 令被拒（指令层的权限等）：赐的件退回首都库，试下一个（L9c 信徒过半 b50f）
		{
			const FItemInstance* It = World.Items.Find(Item);
			if (It && It->Where.Place == EItemPlace::Held && It->Where.Person == Cand.Person) { XWItems::MoveTo(World, Item, FItemLocation::InCity(Capital)); }
		}
	}
}

namespace
{
	/**
	 * 他对自己晋升有没有信心（L9c 晋升信心，2026-10-30 用户定甲、线 40；Bandura 自我效能的来源，只读关系网络与他自己的目标，C0-13）：
	 *   喜悦 − max(绝望, 恐惧)（情绪）+ `ConfidenceOffice` 有职位（Office 组，教派的不算）或是王的宠臣（被看重）
	 *   + `ConfidencePeer` 朋友、挚友、战友、结义、师父里有人比他高一阶（身边的人升上去了）+ `ConfidenceRise` 目标「往上爬」/ `ConfidenceFaith`「敬神」；
	 *   ≥ `ConfidenceLine` 算有信心
	 */
	bool IsConfidentToPromote(const FXWWorld& World, FCivilizationHandle Civ, FPersonHandle H, const FPerson& P)
	{
		const FNetNode Me = FNetNode::Of(H), Self = FNetNode::MakeSelf();
		float Score = XWNetwork::Get(World, Me, TEXT("Joy"), Self) - FMath::Max(XWNetwork::Get(World, Me, TEXT("Despair"), Self), XWNetwork::Get(World, Me, TEXT("Terror"), Self));
		const FPersonHandle King = World.GetRulerOf(Civ);
		bool bOffice = King.IsSet() && XWNetwork::HasLabel(World, FNetNode::Of(King), TEXT("Favorite"), Me);
		bool bPeer = false;
		static const FName OfficeGroup(TEXT("Office"));
		static const TArray<FName> Peers = { FName(TEXT("Friend")), FName(TEXT("BestFriend")), FName(TEXT("SwornSibling")), FName(TEXT("Mentor")) };
		if (const FRelationBook* Book = XWNetwork::FindBook(World, Me))
		{
			for (const FRelationTie& T : Book->Ties)
			{
				for (FName L : T.Labels)
				{
					if (!bOffice)
					{
						const FRelationKindDef* K = XWNetwork::FindKind(L);
						bOffice = K && K->Group == OfficeGroup;
					}
					if (!bPeer && Peers.Contains(L))
					{
						const FPerson* O = World.GetEntities().FindPerson(T.Target.AsPerson());
						bPeer = O && O->Rank > P.Rank;
					}
				}
			}
		}
		const FName Goal = XWAIDecisions::GetGoal(World, H);
		Score += (bOffice ? XWAIRules::GetThreshold(TEXT("ConfidenceOffice")) : 0.0f) + (bPeer ? XWAIRules::GetThreshold(TEXT("ConfidencePeer")) : 0.0f)
			+ (Goal == TEXT("AimRise") ? XWAIRules::GetThreshold(TEXT("ConfidenceRise")) : Goal == TEXT("AimFaith") ? XWAIRules::GetThreshold(TEXT("ConfidenceFaith")) : 0.0f);
		return Score >= XWAIRules::GetThreshold(TEXT("ConfidenceLine"));
	}

	/**
	 * 交回用不上的安抚物（L9c 第三轮 3-2，2026-10-30 用户定）：每年年头，本国的人（主角除外）身上的安抚物，
	 * 下一阶用得上的那几件（安抚物之前的几关都过了、照晋升的挑法挑得出来的）：带着它们马上能升就留着；卡在理性、神性的，对自己晋升有信心才留（`IsConfidentToPromote`，L9c 晋升信心）；
	 * 其余挂到他所在那座本国城的集市寄卖（L9c 交易第二轮；原来交回首都库）。长跑诊断 `AppeasementReturn`：每件 KeptReady / KeptConfident / ConsignedUnsure / Consigned
	 */
	// 按人的晋升信心诊断（L9c 晋升信心，用户定加）：只记不存档、不影响规则；世界回合倒退（新开一局）时清空
	struct FConfidenceWatch { int32 JudgedRank = -1; int32 StartTurn = 0; bool bOpen = false; };
	TMap<FPersonHandle, FConfidenceWatch> GConfidenceWatch;
	XWRules::FConfidenceDiag GConfidenceDiag;
	int32 GConfidenceTurn = -1;

	float YearsSince(const FXWWorld& World, int32 Turn) { return (World.GetCurrentTurn() - Turn) / (float)FMath::Max(1, World.AgingParams.TurnsPerYear); }

	void CloseConfidence(const FXWWorld& World, FConfidenceWatch& W, int32 XWRules::FConfidenceDiag::* Reason)
	{
		if (!W.bOpen) { return; }
		W.bOpen = false;
		++(GConfidenceDiag.*Reason);
		GConfidenceDiag.EndedYears += YearsSince(World, W.StartTurn);
	}

	/** 每个年头一次：升了一阶的、死了的结掉 */
	void TickConfidenceWatch(const FXWWorld& World)
	{
		const int32 Turn = World.GetCurrentTurn();
		if (Turn < GConfidenceTurn) { GConfidenceWatch.Reset(); GConfidenceDiag = XWRules::FConfidenceDiag(); }
		if (Turn == GConfidenceTurn) { return; }
		GConfidenceTurn = Turn;
		for (TPair<FPersonHandle, FConfidenceWatch>& E : GConfidenceWatch)
		{
			const FPerson* P = World.GetEntities().FindPerson(E.Key);
			if (!P) { CloseConfidence(World, E.Value, &XWRules::FConfidenceDiag::Died); }
			else if ((int32)P->Rank > E.Value.JudgedRank) { CloseConfidence(World, E.Value, &XWRules::FConfidenceDiag::Promoted); }
		}
	}

	/** 交回安抚物时判了一次信心：这一阶第一次判的记一笔；卡着的人这一年判成没信心 = 交出件 */
	void NoteConfidence(const FXWWorld& World, FPersonHandle H, const FPerson& P, bool bConfident)
	{
		FConfidenceWatch& W = GConfidenceWatch.FindOrAdd(H);
		if ((int32)P.Rank != W.JudgedRank)
		{
			CloseConfidence(World, W, &XWRules::FConfidenceDiag::Promoted);
			W.JudgedRank = (int32)P.Rank;
			++(bConfident ? GConfidenceDiag.Confident : GConfidenceDiag.Unsure);
			++(bConfident ? GConfidenceDiag.ConfidentByRank : GConfidenceDiag.UnsureByRank)[FMath::Min(W.JudgedRank, 3)];
			if (bConfident) { W.bOpen = true; W.StartTurn = World.GetCurrentTurn(); }
		}
		else if (!bConfident) { CloseConfidence(World, W, &XWRules::FConfidenceDiag::GaveUp); }
	}
}

void ReturnAppeasement(FXWWorld& World, FCivilizationHandle CivHandle, FRuleStats& Stats)
{
	if (!XWAging::IsNewYear(World)) { return; }
	TickConfidenceWatch(World);
	const FCityHandle Capital = World.GetCities().GetCapitalOf(CivHandle);
	const FCivilization* Civ = World.GetEntities().FindCivilization(CivHandle);
	if (!Capital.IsSet() || !Civ) { return; }
	TArray<FItemHandle> Stock;
	XWItems::GetStoredIn(World, Capital, Stock);
	Stock.Sort();
	const TArray<FPersonHandle> People = Civ->People;   // 注册表序：确定
	for (FPersonHandle H : People)
	{
		const FPerson* P = World.GetEntities().FindPerson(H);
		if (!P || P->IsMonster() || P->bProtagonist || !XWLifeStage::IsAdult(*P)) { continue; }   // 未成年不寄卖，件先留在身上（L9c 年龄链条，2026-10-30 用户定：替 AI 挑人下个人指令的地方一律跳过未成年）
		if (P->Rank >= ESequenceRank::Angel) { continue; }   // 天使身上的叶子留着等容纳（神话叶子的保底交到他手上；数值统一调 11-13）
		TArray<FItemHandle> Held;
		XWItems::GetHeldBy(World, H, Held);
		Held.Sort();
		Held.RemoveAll([&World](FItemHandle I)
		{
			const FItemInstance* It = World.Items.Find(I);
			const FItemDef* Def = It ? XWItems::FindDef(It->DefId) : nullptr;
			return !Def || Def->Category != XWItems::GetAppeasementCategory();
		});
		if (Held.Num() == 0) { continue; }
		const FCityHandle City = World.GetCities().GetCityOf(H);
		TArray<FItemHandle> Keep, Unsure;
		FName Kept = TEXT("KeptReady");
		if (City.IsSet() && !XWSequence::GetPathwayOf(World, H).IsNone() && XWSequence::CanPromote(World, H, City, NAME_None, {}) == EBreakthroughResult::WrongAppeasementCount)
		{
			Keep = PickPromotionItems(World, H, *P, Stock);
			const bool bAllHeld = !Keep.ContainsByPredicate([&World, H](FItemHandle I) { return !XWItems::IsAvailableTo(World, I, H); });
			if (Keep.Num() > 0 && !(bAllHeld && XWSequence::CanPromote(World, H, City, NAME_None, Keep) == EBreakthroughResult::Ok))   // 带着这几件还升不了（理性、神性等）：看信心
			{
				Kept = TEXT("KeptConfident");
				const bool bConfident = IsConfidentToPromote(World, CivHandle, H, *P);
				NoteConfidence(World, H, *P, bConfident);
				if (!bConfident) { Unsure = MoveTemp(Keep); Keep.Reset(); }
			}
		}
		// 身上合本人下一阶配方的（种类不同、低档先、留够配方件数）一律留着，不因首都库里有别的、或这会儿升不了就挂出去（用户 11-16 第 75 问丙）
		TArray<FItemHandle> KeepOwn;
		if (const FSequencePromotionDef* OwnCost = XWSequencePromotion::FindFor(P->Rank); OwnCost && !XWSequence::GetPathwayOf(World, H).IsNone())
		{
			const FName OwnPath = XWSequence::GetPathwayOf(World, H);
			TArray<FItemHandle> Fitting = Held.FilterByPredicate([&World, &OwnPath, OwnCost](FItemHandle I)
			{
				const FItemInstance* It = World.Items.Find(I);
				return It && XWSequence::FitsPromotion(OwnPath, *OwnCost, *It);
			});
			TSet<FName> Kinds;
			for (FItemHandle I : LowestTierFirst(World, Fitting))
			{
				if (KeepOwn.Num() >= OwnCost->Count) { break; }
				const FItemInstance* It = World.Items.Find(I);
				if (!It || Kinds.Contains(It->DefId)) { continue; }
				Kinds.Add(It->DefId);
				KeepOwn.Add(I);
			}
		}
		const FCityHandle Market = City.IsSet() && World.GetCities().Find(City) && World.GetCities().Find(City)->Civilization == CivHandle ? City : Capital;
		for (FItemHandle I : Held)   // L9c 交易第二轮：用不上的挂集市寄卖（原来交回首都库）；已经挂着的不动
		{
			if (Keep.Contains(I)) { XWDiag::Count(TEXT("AppeasementReturn"), Kept, CivHandle.Index); continue; }
			if (KeepOwn.Contains(I)) { XWDiag::Count(TEXT("AppeasementReturn"), TEXT("KeptOwn"), CivHandle.Index); continue; }
			if (XWMarket::IsConsigned(World, I) || XWCommerce::IsOnAuction(World, I) || !XWMarket::CheckConsign(World, H, I, Market, false).bOk) { continue; }
			XWDiag::Count(TEXT("AppeasementReturn"), Unsure.Contains(I) ? TEXT("ConsignedUnsure") : TEXT("Consigned"), CivHandle.Index);
			FXWCommand C;
			C.Verb = ECommandVerb::MarketConsign;
			C.Issuer = H;
			C.Item = I;
			C.City = Market;
			C.Reason = XWText::Fmt(TEXT("Rule.Why.Consign"), TEXT("Item"), FText::FromString(XWItems::Describe(World, I)));
			IssueOne(World, Stats, C);
		}
	}
}

// ---- 装术式（e3） ----

/**
 * 构筑术式槽空着的（重做落地 3c：凡人没有槽，信徒 1 · 司祭 2；在城里、在地图上都算）：本文明已解开、他还没装、过 `XWSkillSlots::CanEquip` 的构筑术式里，
 * 按搭配打分挑一条装进第一个空槽（L9c 术式搭配；同分照术式表顺序）；每人每回合一条
 */
void SlotMortalSkills(FXWWorld& World, FCivilizationHandle CivHandle, FRuleStats& Stats)
{
	const FCivilization* Civ = World.GetEntities().FindCivilization(CivHandle);
	if (!Civ) { return; }
	TArray<FName> Known;
	for (const FNeutralSkillDef& Def : XWNeutralSkills::GetAll())   // 术式表顺序
	{
		if (XWSkillResearch::Knows(*Civ, Def.Id)) { Known.Add(Def.Id); }
	}
	if (Known.Num() == 0) { return; }
	const TArray<FPersonHandle> People = Civ->People;   // 下令可能改名单：先拷一份（注册表序）
	for (FPersonHandle H : People)
	{
		const FPerson* P = World.GetEntities().FindPerson(H);
		if (!P || P->Civilization != CivHandle || !XWLifeStage::IsAdult(*P)) { continue; }   // 未成年不接个人指令（L9c 年龄链条，2026-10-30 用户定：替 AI 挑人下个人指令的地方一律跳过未成年）
		int32 Slot = INDEX_NONE;
		for (int32 S = 0; S < FMath::Min(GetSequenceConstructSlots(P->Rank), FPerson::SkillSlotCount); ++S) { if (P->SkillSlots[S].IsNone()) { Slot = S; break; } }
		if (Slot == INDEX_NONE) { continue; }
		// 按搭配打分（L9c 术式搭配；B6-20 改流派）：流派和他穿着的武器一样 +2（配装 +10%）；
		// 和他已装的同一类 −1（同类别重复）；同城的本国人已装着同一条 −1（同一回合重复施加会冲突）；同分照术式表顺序
		const FName WantSchool = XWAptitude::GetWeaponSchool(World, H);
		const FCity* Home = World.GetCities().Find(World.GetCities().GetCityOf(H));
		FName Best;
		int32 BestScore = MIN_int32;
		for (FName Skill : Known)
		{
			bool bHave = false;
			for (int32 S = 0; S < FPerson::SkillSlotCount; ++S) { bHave |= P->SkillSlots[S] == Skill; }
			if (bHave || XWSkillSlots::CanEquip(World, H, Slot, Skill) != ESkillSlotResult::Ok) { continue; }
			const FNeutralSkillDef* D = XWNeutralSkills::Find(Skill);
			if (!D) { continue; }
			int32 Score = !WantSchool.IsNone() && D->School == WantSchool ? 2 : 0;
			for (int32 S = 0; S < FPerson::SkillSlotCount; ++S)
			{
				const FNeutralSkillDef* Mine = P->SkillSlots[S].IsNone() ? nullptr : XWNeutralSkills::FindAny(P->SkillSlots[S]);
				if (Mine && Mine->Kind == D->Kind) { --Score; break; }
			}
			for (FPersonHandle Mate : Home ? Home->Citizens : TArray<FPersonHandle>())
			{
				const FPerson* M = Mate != H ? World.GetEntities().FindPerson(Mate) : nullptr;
				bool bSame = false;
				for (int32 S = 0; M && S < FPerson::SkillSlotCount; ++S) { bSame |= M->SkillSlots[S] == Skill; }
				if (bSame) { --Score; break; }
			}
			if (Score > BestScore) { Best = Skill; BestScore = Score; }
		}
		if (!Best.IsNone())
		{
			const FName Skill = Best;
			const FNeutralSkillDef* Def = XWNeutralSkills::Find(Skill);
			FXWCommand C;
			C.Verb = ECommandVerb::SlotSkill;
			C.Issuer = H;
			C.Slot = Slot;
			C.Id = Skill;
			C.Reason = XWText::Fmt(TEXT("Rule.Why.SlotSkill"), TEXT("Slot"), XWText::Int(Slot + 1), TEXT("Skill"), FText::FromString(Def ? Def->Name : Skill.ToString()));
			IssueOne(World, Stats, C);
		}
	}
}

// ---- 穿装备（e5） ----

/** 一件装备实际的四维加值总和（打造时掷出来的那份；不是装备返回 0） */
float EquipValue(const FXWWorld& World, FItemHandle Item)
{
	const FItemInstance* It = World.Items.Find(Item);
	if (!It || !XWEquipment::Find(It->DefId)) { return 0.0f; }
	float Sum = 0.0f;
	for (float V : It->EquipmentBonus) { Sum += V; }
	return Sum;
}

/** 穿在他身上实际加多少（L9c 装备适性：加值 × 他那一类的适性倍数）；换装、买、寄卖、拍卖出价都按它比 */
float EquipValueFor(const FXWWorld& World, FPersonHandle H, FItemHandle Item)
{
	const FItemInstance* It = World.Items.Find(Item);
	return It ? EquipValue(World, Item) * XWAptitude::GetGearMultiplier(World, H, *It) : 0.0f;
}

/**
 * 穿装备（L9c 交易第二轮起不再从首都库白发）：在集市买比穿着的好的；身上带着、比穿着的好就换上；身上带着、比穿着的差的挂集市寄卖或卖给城
 */
void EquipFromVault(FXWWorld& World, FCivilizationHandle CivHandle, FRuleStats& Stats)
{
	const FCivilization* Civ = World.GetEntities().FindCivilization(CivHandle);
	const FCityHandle Capital = World.GetCities().GetCapitalOf(CivHandle);
	if (!Civ || !Capital.IsSet()) { return; }
	const XWMarket::FListedCacheScope ListedCache;   // 集市清单每城只算一次（L9c 地图 M4）
	const XWTastes::FNeedCacheScope NeedCache;   // 估价时「本国有没有人用得上」每件只算一次（性能，L9c 货物流通收拢）
	for (FPersonHandle H : TArray<FPersonHandle>(Civ->People))   // 在集市买（三级交易，L8c6b）：这一格没穿或穿的比集市上买得起的差，个人目标不是敛财
	{
		const FPerson* P = World.GetEntities().FindPerson(H);
		if (!P || P->IsMonster() || P->bProtagonist || !XWLifeStage::IsAdult(*P) || XWAIDecisions::GetGoal(World, H) == TEXT("AimWealth")) { continue; }
		for (EEquipSlot Slot : { EEquipSlot::Weapon, EEquipSlot::Armor })
		{
			float Price = 0.0f;
			const FItemHandle Worn = P->EquipSlots[(int32)Slot];
			// 这一格还空着：钱 ≥ 价钱 × `GearEmptySlotReserve`（1）就买；穿着了想换更好的照「项目留钱倍数」（L9c 货物流通收拢：b50l 国库堆着装备没人买得起）
			const FItemHandle Item = BestBuyable(World, H, Slot, &Price, Worn.IsSet() ? -1.0f : XWAIRules::GetThreshold(TEXT("GearEmptySlotReserve")));
			if (!Item.IsSet() || EquipValueFor(World, H, Item) <= (Worn.IsSet() ? EquipValueFor(World, H, Worn) : 0.0f)) { continue; }
			FXWCommand C;
			C.Verb = ECommandVerb::MarketBuy;
			C.Issuer = H;
			C.Item = Item;
			C.Reason = XWText::Fmt(TEXT("Rule.Why.MarketBuy"), TEXT("Item"), FText::FromString(XWEquipment::Find(World.Items.Find(Item)->DefId)->Name), TEXT("Gold"), XWText::Int(FMath::RoundToInt(Price)));
			IssueOne(World, Stats, C);
			P = World.GetEntities().FindPerson(H);
			if (!P) { break; }
		}
	}
	for (FPersonHandle H : TArray<FPersonHandle>(Civ->People))   // 身上带的装备（自己出钱打的，L8c6-6）：比穿着的好就换上
	{
		if (const FPerson* Who = World.GetEntities().FindPerson(H); !Who || !XWLifeStage::IsAdult(*Who)) { continue; }   // 未成年不接个人指令（L9c 年龄链条，2026-10-30 用户定：替 AI 挑人下个人指令的地方一律跳过未成年）
		TArray<FItemHandle> Held;
		XWItems::GetHeldBy(World, H, Held);
		Held.Sort();
		for (FItemHandle Item : Held)
		{
			const FItemInstance* It = World.Items.Find(Item);
			const FEquipmentDef* Def = It ? XWEquipment::Find(It->DefId) : nullptr;
			const FPerson* P = World.GetEntities().FindPerson(H);
			if (!Def || !P) { continue; }
			const FItemHandle Worn = P->EquipSlots[(int32)Def->Slot];
			if (EquipValueFor(World, H, Item) <= (Worn.IsSet() ? EquipValueFor(World, H, Worn) : 0.0f) || XWEquip::CanEquip(World, H, Item) != EEquipResult::Ok) { continue; }
			FXWCommand C;
			C.Verb = ECommandVerb::Equip;
			C.Issuer = H;
			C.Item = Item;
			C.Reason = XWText::Fmt(TEXT("Rule.Why.EquipOwn"), TEXT("Item"), FText::FromString(Def->Name), TEXT("Value"), XWText::Num(EquipValueFor(World, H, Item), 1));
			IssueOne(World, Stats, C);
		}
	}
	for (FPersonHandle H : TArray<FPersonHandle>(Civ->People))   // 身上带着、比穿着的差的装备卖给城（L8c6b）
	{
		const FPerson* P = World.GetEntities().FindPerson(H);
		if (!P || P->IsMonster() || P->bProtagonist || !XWLifeStage::IsAdult(*P)) { continue; }   // 未成年不接个人指令（L9c 年龄链条，2026-10-30 用户定：替 AI 挑人下个人指令的地方一律跳过未成年）
		TArray<FItemHandle> Held;
		XWItems::GetHeldBy(World, H, Held);
		Held.Sort();
		for (FItemHandle Item : Held)
		{
			const FItemInstance* It = World.Items.Find(Item);
			const FEquipmentDef* Def = It ? XWEquipment::Find(It->DefId) : nullptr;
			P = World.GetEntities().FindPerson(H);
			if (!Def || !P) { continue; }
			const FItemHandle Worn = P->EquipSlots[(int32)Def->Slot];
			if (!Worn.IsSet() || EquipValueFor(World, H, Item) > EquipValueFor(World, H, Worn) || XWMarket::IsConsigned(World, Item)) { continue; }   // 穿着的更好（按适性折算）：这件不合身就寄卖
			const FCityHandle Here = World.GetCities().GetCityOf(H);
			const FCityHandle Market = Here.IsSet() && World.GetCities().Find(Here)->Civilization == CivHandle ? Here : Capital;
			if (XWMarket::CheckConsign(World, H, Item, Market, false).bOk)   // 寄卖（九成归自己），比卖给城（五成）划算（L9c 交易第二轮）
			{
				FXWCommand K;
				K.Verb = ECommandVerb::MarketConsign;
				K.Issuer = H;
				K.Item = Item;
				K.City = Market;
				K.Reason = XWText::Fmt(TEXT("Rule.Why.Consign"), TEXT("Item"), FText::FromString(Def->Name));
				IssueOne(World, Stats, K);
				continue;
			}
			if (!XWMarket::CheckSell(World, H, Item).bOk) { continue; }
			FXWCommand C;
			C.Verb = ECommandVerb::MarketSell;
			C.Issuer = H;
			C.Item = Item;
			C.Reason = XWText::Fmt(TEXT("Rule.Why.MarketSell"), TEXT("Item"), FText::FromString(Def->Name), TEXT("Gold"), XWText::Int(FMath::RoundToInt(XWMarket::GetBuyback(World, XWMarket::GetMarketOf(World, H), Item))));
			IssueOne(World, Stats, C);
		}
	}
	// 首都库里的装备不再白发给人（L9c 交易第二轮，用户定 2：装备走人与人之间的买卖；玩家要集中赏一批照样能下赐物敕令）：全挂集市
}

// ---- 派人那棵树的叶子（AI g3b：原来 RunPeople 开头依次调的 11 个函数，顺序由 Content/XW/Data/AI/Dispatch.json 定） ----

/** 探索点的一队：这座城里空着的成年人（不是王、城主、专家、留着的人，手上没有工作与差事），四维平均高的领头；队友不恨领头的人；人数 = 难度 + 1（不超过上限与这座城能派的） */
void PickExploreTeam(const FXWWorld& World, FCityHandle CityHandle, const FCity& City, FPersonHandle King, int32 Difficulty, TArray<FPersonHandle>& Out)
{
	Out.Reset();
	TArray<TPair<FPersonHandle, float>> Pool;
	for (FPersonHandle H : City.Citizens)
	{
		const FPerson* P = World.GetEntities().FindPerson(H);
		if (!P || P->IsMonster() || P->bProtagonist || !P->IsStanding() || !XWLifeStage::IsAdult(*P) || H == King || H == XWGovernor::GetGovernor(World, City)) { continue; }
		if (World.GetDistricts().GetSpecialistDistrict(H).IsSet() || World.Errands.Walks.Contains(H) || XWErrands::IsBusy(World, H)) { continue; }
		Pool.Add({ H, ExplorerScore(*P, NAME_None) * JobLean(World, H, EPersonJobKind::Explore) });
	}
	Algo::StableSortBy(Pool, [](const TPair<FPersonHandle, float>& X) { return -X.Value; });
	const int32 Size = FMath::Min3(FMath::Max(1, Difficulty + 1), FMath::Max(1, XWExploration::GetParams().MaxTeam), DispatchRoom(World, CityHandle, City));
	for (const TPair<FPersonHandle, float>& X : Pool)
	{
		if (Out.Num() >= Size) { break; }
		if (Out.Num() > 0 && (XWNetwork::Get(World, FNetNode::Of(X.Key), TEXT("Hatred"), FNetNode::Of(Out[0])) >= XWParams::Get<FEdictParams>().TeamRefuseLine)) { continue; }   // 不肯跟他去（同敕令的关卡）
		Out.Add(X.Key);
	}
}

bool IsHeldByService(const FXWWorld& World, FPersonHandle Person)
{
	const FPerson* P = World.GetEntities().FindPerson(Person);
	if (!P || P->IsMonster()) { return false; }
	const FDistrictHandle Post = World.GetDistricts().GetSpecialistDistrict(Person);
	if (Post.IsSet() && IsServePost(World, Post) && P->Rank < ESequenceRank::God)
	{
		const ESequenceRank Next = (ESequenceRank)((int32)P->Rank + 1);
		if (XWSequence::GetServedTurns(World, Person) < GetSequencePromoteServeTurns(Next)) { return true; }   // 在圣堂侍奉、年限还没满
	}
	return NeedsService(World, Person);   // 晋升只差侍奉
}

void GetPromotionPicks(const FXWWorld& World, FPersonHandle Person, TArray<FItemHandle>& Out)
{
	Out.Reset();
	const FPerson* P = World.GetEntities().FindPerson(Person);
	const FCityHandle City = World.GetCities().GetCityOf(Person);
	if (!P || P->IsMonster() || !City.IsSet() || XWSequence::GetPathwayOf(World, Person).IsNone()) { return; }
	if (XWSequence::CanPromote(World, Person, City, NAME_None, {}) != EBreakthroughResult::WrongAppeasementCount) { return; }   // 安抚物之前的几关还没过
	TArray<FItemHandle> Stock;
	XWItems::GetStoredIn(World, World.GetCities().GetCapitalOf(P->Civilization), Stock);
	Stock.Sort();
	Out = PickPromotionItems(World, Person, *P, Stock);   // 首都库里的要赐到他身上才算数（L9c 交易第二轮），这里只问「赐了能不能凑齐」
}

FConfidenceDiag GetConfidenceDiag(const FXWWorld& World)
{
	FConfidenceDiag D = World.GetCurrentTurn() < GConfidenceTurn ? FConfidenceDiag() : GConfidenceDiag;
	if (World.GetCurrentTurn() >= GConfidenceTurn)
	{
		for (const TPair<FPersonHandle, FConfidenceWatch>& E : GConfidenceWatch)
		{
			if (E.Value.bOpen) { ++D.Open; D.OpenYears += YearsSince(World, E.Value.StartTurn); }
		}
	}
	return D;
}

} // namespace XWRules
