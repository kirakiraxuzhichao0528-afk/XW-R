// Copyright Epic Games, Inc. All Rights Reserved.

// 外交 · 交易：通商路线、提议与答复、交割（含割城）、估价与还价。提议与协议的存法在 Diplomacy.cpp。

#include "World/Diplomacy.h"
#include "World/DiplomacyShared.h"
#include "Core/XWLog.h"
#include "Core/XWParams.h"
#include "Core/XWText.h"
#include "Entity/CityRegistry.h"
#include "Entity/DistrictRegistry.h"
#include "Entity/EntityRegistry.h"
#include "Entity/PersonTypes.h"
#include "Progress/CivilizationProgress.h"
#include "World/AppeasementRoll.h"
#include "World/CityDefense.h"
#include "World/Crafting.h"
#include "World/EquipmentTypes.h"
#include "World/Governor.h"
#include "World/Holdings.h"
#include "World/Interests.h"
#include "World/Items.h"
#include "World/ItemTypes.h"
#include "World/NeutralSkillPool.h"
#include "World/Relations.h"
#include "World/ResourceTypes.h"
#include "World/SkillResearch.h"
#include "World/Tastes.h"
#include "World/TradeRoutes.h"
#include "World/WorldEvents.h"
#include "World/XWWorld.h"

namespace XWDiplomacy
{

// --- 交易（w4）-----------------------------------------------------------------

bool HasTradeRouteBetween(const FXWWorld& World, FCivilizationHandle A, FCivilizationHandle B)
{
	for (const FTradeRoute& Route : World.TradeRoutes)
	{
		const FCity* Home = World.GetCities().Find(Route.HomeCity);
		const FCity* Dest = World.GetCities().Find(Route.TargetCity);
		if (Home && Dest && ((Home->Civilization == A && Dest->Civilization == B) || (Home->Civilization == B && Dest->Civilization == A))) { return true; }
	}
	return false;
}

namespace
{
	EDealResult FromOrder(EDiploOrderResult R)
	{
		return R == EDiploOrderResult::NoKing ? EDealResult::NoKing : EDealResult::Ok;
	}

	/** 能拿来交易的物品：在给出方某座城的库里（没穿在身上、没长在人身上），种类是安抚物 / 装备 / 宝图 / 特质 */
	bool IsTradableItem(const FXWWorld& World, FItemHandle Item, FCivilizationHandle Giver)
	{
		const FItemInstance* Instance = World.Items.Find(Item);
		if (!Instance || Instance->Where.Place != EItemPlace::City) { return false; }
		const FCity* City = World.GetCities().Find(Instance->Where.City);
		const FItemDef* Def = XWItems::FindDef(Instance->DefId);
		if (!City || City->Civilization != Giver || !Def) { return false; }
		return Def->Category == XWItems::GetAppeasementCategory() || Def->Category == XWItems::GetEquipmentCategory()
			|| Def->Category == XWItems::GetTraitCategory() || Def->Category == FName(TEXT("TreasureMap"));
	}

	bool HasBlueprint(const FCivilization& Civ, FName Skill)
	{
		return Civ.SkillBlueprints.ContainsByPredicate([Skill](const FSkillBlueprint& B) { return B.Skill == Skill; });
	}

	/** 交图纸（L9c T1 起不再白抄一份）：交一份本国城库里的抄本（第一份，城登记序）；全局唯一那几级不能交（B6-19） */
	FItemHandle FindCopyFor(const FXWWorld& World, FCivilizationHandle Giver, FName Skill)
	{
		TArray<FItemHandle> Copies;
		XWSkillResearch::GetStoredCopies(World, Giver, Copies);
		for (FItemHandle H : Copies) { FName S; if (XWSkillResearch::IsCopy(World, H, &S) && S == Skill) { return H; } }
		return FItemHandle();
	}

	/** Giver 给 Receiver 的这一边合不合规；OutItems = 要搬进收方首都库的件数 */
	EDealResult CheckSide(const FXWWorld& World, FCivilizationHandle Giver, FCivilizationHandle Receiver, const TArray<FDealItem>& Items, int32& OutItems)
	{
		const FCivilization* G = World.GetEntities().FindCivilization(Giver);
		const FCivilization* R = World.GetEntities().FindCivilization(Receiver);
		if (!G || !R) { return EDealResult::BadCivilization; }
		float Gold = 0.0f;
		TMap<FName, float> Resources;
		TSet<FItemHandle> SeenItems;
		TSet<FCityHandle> SeenCities;
		TSet<FName> SeenBlueprints;
		bool bPromise = false;
		bool bOpenBorders = false;
		for (const FDealItem& D : Items)
		{
			switch ((EDealItemKind)D.Kind)
			{
			case EDealItemKind::Gold:
				if (D.Amount <= 0.0f) { return EDealResult::BadItem; }
				Gold += D.Amount;
				break;
			case EDealItemKind::GoldPerTurn:
				if (D.Amount <= 0.0f) { return EDealResult::BadItem; }
				break;
			case EDealItemKind::Resource:
			{
				const FResourceDefinition* Def = XWResources::Find(D.Id);   // 只有奇珍、战略资源按份存
				if (D.Amount <= 0.0f || !Def || (Def->Class != EResourceClass::Luxury && Def->Class != EResourceClass::Strategic)) { return EDealResult::BadItem; }
				Resources.FindOrAdd(D.Id) += D.Amount;
				break;
			}
			case EDealItemKind::Item:
				if (SeenItems.Contains(D.Item) || !IsTradableItem(World, D.Item, Giver)) { return EDealResult::BadItem; }
				SeenItems.Add(D.Item);
				++OutItems;
				break;
			case EDealItemKind::Blueprint:   // L9c T1：要有抄本；全局唯一那几级不能交（B6-19 删了原件）
				if (HasBlueprint(*R, D.Id)) { return EDealResult::HasBlueprint; }   // 对方已有先报
				if (SeenBlueprints.Contains(D.Id) || XWSkillResearch::IsUniqueGrade(World, D.Id) || !FindCopyFor(World, Giver, D.Id).IsSet()) { return EDealResult::BadItem; }
				SeenBlueprints.Add(D.Id);
				break;
			case EDealItemKind::City:
			{
				const FCity* City = World.GetCities().Find(D.City);
				if (!City || City->Civilization != Giver || City->bIsCapital || SeenCities.Contains(D.City)) { return EDealResult::BadItem; }
				for (FPersonHandle P : D.Stay) { if (!City->Citizens.Contains(P)) { return EDealResult::BadItem; } }
				SeenCities.Add(D.City);
				break;
			}
			case EDealItemKind::NoPreachPromise:
				if (bPromise) { return EDealResult::BadItem; }
				bPromise = true;
				break;
			case EDealItemKind::OpenBorders:   // 双方都要有「边境控制」（照文明6 的早期帝国；L2a 起由星「边界石」给）
				if (bOpenBorders || !XWProgress::IsUnlocked(EUnlockType::Other, TEXT("BorderControl"), G->Progress, World.GetTrees())
					|| !XWProgress::IsUnlocked(EUnlockType::Other, TEXT("BorderControl"), R->Progress, World.GetTrees())) { return EDealResult::BadItem; }
				bOpenBorders = true;
				break;
			default:
				return EDealResult::BadItem;
			}
		}
		if (Gold > XWHoldings::Get(World, FHolder::Treasury(Giver), EYieldType::Gold)) { return EDealResult::BadItem; }
		for (const TPair<FName, float>& Pair : Resources) { if (Pair.Value > G->GetStockpile(Pair.Key)) { return EDealResult::BadItem; } }
		return EDealResult::Ok;
	}

	/** 两边都查，再查收方首都库放不放得下 */
	/** 外交只谈金币、每回合金币、城、不传教、开放边界；货（奇珍与战略资源、物品、图纸）一律走集市与拍卖会（L9c 货物流通收拢 G1，用户定） */
	bool IsGoods(const FDealItem& D)
	{
		const EDealItemKind K = (EDealItemKind)D.Kind;
		return K == EDealItemKind::Resource || K == EDealItemKind::Item || K == EDealItemKind::Blueprint;
	}

	EDealResult CheckDeal(const FXWWorld& World, FCivilizationHandle By, FCivilizationHandle Target, const TArray<FDealItem>& Gives, const TArray<FDealItem>& Wants)
	{
		if (Gives.ContainsByPredicate(IsGoods) || Wants.ContainsByPredicate(IsGoods)) { return EDealResult::BadItem; }
		int32 ToTarget = 0, ToBy = 0;
		EDealResult R = CheckSide(World, By, Target, Gives, ToTarget);
		if (R != EDealResult::Ok) { return R; }
		R = CheckSide(World, Target, By, Wants, ToBy);
		if (R != EDealResult::Ok) { return R; }
		for (const TPair<FCivilizationHandle, int32>& Need : { TPair<FCivilizationHandle, int32>(Target, ToTarget), TPair<FCivilizationHandle, int32>(By, ToBy) })
		{
			if (Need.Value == 0) { continue; }
			const FItemLocation Vault = FItemLocation::InCity(World.GetCities().GetCapitalOf(Need.Key));
			const int32 Capacity = XWItems::GetCapacity(World, Vault);
			if (Capacity >= 0 && Capacity - XWItems::GetUsedSlots(World, Vault) < Need.Value) { return EDealResult::NoRoom; }
		}
		return EDealResult::Ok;
	}

	/** 城市易手：Stay 跟着城走，其余当场迁到给出方最近的城；不算打下来的 */
	void TransferCity(FXWWorld& World, FCityHandle CityHandle, FCivilizationHandle Giver, FCivilizationHandle Receiver, const TArray<FPersonHandle>& Stay)
	{
		const FCity* City = World.GetCities().Find(CityHandle);
		if (!City) { return; }
		const int32 Center = City->CenterTile;
		FCityHandle Refuge;
		int32 Best = MAX_int32;
		TArray<FCityHandle> Mine;
		World.GetCities().GetCitiesOf(Giver, Mine);
		for (FCityHandle H : Mine)   // 注册表序：同距离取先登记的
		{
			const FCity* C = World.GetCities().Find(H);
			const int32 D = C && H != CityHandle ? World.GetGrid().GetDistance(Center, C->CenterTile) : MAX_int32;
			if (D < Best) { Best = D; Refuge = H; }
		}
		TArray<FPersonHandle> Movers;
		for (FPersonHandle H : City->Citizens) { if (!Stay.Contains(H)) { Movers.Add(H); } }
		for (FPersonHandle H : Movers)
		{
			const FDistrictHandle Post = World.GetDistricts().GetSpecialistDistrict(H);
			if (Post.IsSet()) { World.GetDistricts().RemoveSpecialist(Post, H, World.GetEntities()); }
			World.GetCities().RemoveCitizen(CityHandle, H);
			if (!Refuge.IsSet() || !World.GetCities().AddCitizen(Refuge, H, World.GetEntities()))
			{
				World.GetCities().AddCitizen(CityHandle, H, World.GetEntities());   // 迁不走就跟着城走
			}
		}
		if (FCity* After = World.GetCities().Find(CityHandle); After && XWGovernor::GetGovernor(World, *After).IsSet() && !After->Citizens.Contains(XWGovernor::GetGovernor(World, *After)))
		{
			XWGovernor::SetGovernor(World, CityHandle, FPersonHandle(), TEXT("LeftCity"));   // 城主迁走了：空缺，等继承
		}
		XWCityDefense::Capture(World, CityHandle, Receiver, /*bConquest*/ false);
	}

	void Settle(FXWWorld& World, FCivilizationHandle Giver, FCivilizationHandle Receiver, const TArray<FDealItem>& Items)
	{
		const int32 Turn = World.GetCurrentTurn();
		const FCityHandle Vault = World.GetCities().GetCapitalOf(Receiver);
		for (const FDealItem& D : Items)   // 城市放到最后：清单里的物品就算在那座城的库里，也先搬走
		{
			FCivilization* G = World.GetEntities().FindCivilization(Giver);
			FCivilization* R = World.GetEntities().FindCivilization(Receiver);
			switch ((EDealItemKind)D.Kind)
			{
			case EDealItemKind::Gold:
				XWHoldings::Transfer(World, FHolder::Treasury(Giver), FHolder::Treasury(Receiver), EYieldType::Gold, D.Amount, TEXT("Deal"));
				break;
			case EDealItemKind::GoldPerTurn:
			case EDealItemKind::NoPreachPromise:
			case EDealItemKind::OpenBorders:
			{
				FDealAgreement Ag;   // 同种的旧协议换掉（续签；每回合金币同一方向只留一条，L7a-1 并进关系网络起）
				Ag.Receiver = Receiver;
				Ag.Kind = D.Kind;
				Ag.Amount = D.Amount;
				if (D.Kind == (uint8)EDealItemKind::GoldPerTurn && HasAgreement(World, Giver, Receiver, EDealItemKind::GoldPerTurn))
				{
					TArray<FDealAgreement> Old;
					GetAgreements(World, Giver, Old);
					for (const FDealAgreement& O : Old) { if (O.Receiver == Receiver && O.Kind == D.Kind) { Ag.Amount += O.Amount; } }
				}
				Ag.UntilTurn = Turn + World.DiplomacyParams.DealTurns;
				Shared::AddAgreement(World, Giver, Ag);
				break;
			}
			case EDealItemKind::Resource:
				G->ResourceStockpile.FindOrAdd(D.Id) -= D.Amount;
				R->ResourceStockpile.FindOrAdd(D.Id) += D.Amount;
				break;
			case EDealItemKind::Item:
				XWItems::MoveTo(World, D.Item, FItemLocation::InCity(Vault));
				break;
			case EDealItemKind::Blueprint:   // L9c T1：交一份抄本，进对方首都库、当场用掉（原件 B6-19 删）
			{
				if (const FItemHandle Copy = FindCopyFor(World, Giver, D.Id); Copy.IsSet()) { XWItems::MoveTo(World, Copy, FItemLocation::InCity(Vault)); XWSkillResearch::UseCopy(World, Receiver, Copy); }
				break;
			}
			default:
				break;
			}
		}
		for (const FDealItem& D : Items)
		{
			if ((EDealItemKind)D.Kind == EDealItemKind::City) { TransferCity(World, D.City, Giver, Receiver, D.Stay); }
		}
	}
}

void CedeCity(FXWWorld& World, FCityHandle City, FCivilizationHandle Giver, FCivilizationHandle Receiver)
{
	TransferCity(World, City, Giver, Receiver, TArray<FPersonHandle>());   // 城里的人迁到给出方最近的城（交易的城同一套）
}

bool CanTradeItem(const FXWWorld& World, FItemHandle Item, FCivilizationHandle Giver)
{
	return IsTradableItem(World, Item, Giver);
}

EDealResult CanProposeDeal(const FXWWorld& World, FCivilizationHandle By, FCivilizationHandle Target,
	const TArray<FDealItem>& Gives, const TArray<FDealItem>& Wants, bool bDemand)
{
	const FEntityRegistry& Entities = World.GetEntities();
	if (!Entities.FindCivilization(By) || !Entities.FindCivilization(Target) || By == Target) { return EDealResult::BadCivilization; }
	if (const EDealResult King = FromOrder(Shared::CheckKing(World, By)); King != EDealResult::Ok) { return King; }
	if (!HasTradeRouteBetween(World, By, Target)) { return EDealResult::NoTradeRoute; }
	if (bDemand ? (Gives.Num() > 0 || Wants.Num() == 0) : (Gives.Num() + Wants.Num() == 0)) { return EDealResult::Empty; }
	if (bDemand && GetOpinion(World, By, Target) > World.DiplomacyParams.OpinionHostileLine) { return EDealResult::NotHostile; }
	return CheckDeal(World, By, Target, Gives, Wants);
}

EDealResult ProposeDeal(FXWWorld& World, FCivilizationHandle By, FCivilizationHandle Target,
	const TArray<FDealItem>& Gives, const TArray<FDealItem>& Wants, bool bDemand)
{
	if (const EDealResult R = CanProposeDeal(World, By, Target, Gives, Wants, bDemand); R != EDealResult::Ok) { return R; }

	Shared::DropOffer(World, By, Target);   // 新提议替换旧提议
	Shared::WriteOfferDoc(World, By, Target, Gives, Wants, bDemand);
	{
		FWorldEvent E;   // 最近发生的事（AI b5）
		E.Kind = EWorldEventKind::DealOffered;
		E.Civ = By;
		E.OtherCiv = Target;
		E.Count = bDemand ? 1 : 0;
		XWEvents::Note(World, MoveTemp(E));
	}
	if (bDemand) { XWRelations::AddOpinion(World, Target, By, EOpinionSource::DemandedFromUs, World.DiplomacyParams.OpinionDemanded); }
	return EDealResult::Ok;
}

EDealResult CanAnswerDeal(const FXWWorld& World, FCivilizationHandle By, FCivilizationHandle Proposer, bool bAccept)
{
	const FEntityRegistry& Entities = World.GetEntities();
	const FCivilization* From = Entities.FindCivilization(Proposer);
	if (!From || !Entities.FindCivilization(By) || By == Proposer) { return EDealResult::BadCivilization; }
	if (const EDealResult King = FromOrder(Shared::CheckKing(World, By)); King != EDealResult::Ok) { return King; }
	FDealOffer Found;
	if (!FindDealOffer(World, Proposer, By, Found) || World.GetCurrentTurn() - Found.Turn > World.DiplomacyParams.DealOfferTurns) { return EDealResult::NoOffer; }
	if (!bAccept) { return EDealResult::Ok; }
	if (!HasTradeRouteBetween(World, By, Proposer)) { return EDealResult::NoTradeRoute; }
	return CheckDeal(World, Proposer, By, Found.Gives, Found.Wants);
}

EDealResult AnswerDeal(FXWWorld& World, FCivilizationHandle By, FCivilizationHandle Proposer, bool bAccept)
{
	// 先只查「提议在不在」：同意但查不过也算作废（提议照样撤下），所以同意那半段放在撤下之后
	if (const EDealResult R = CanAnswerDeal(World, By, Proposer, false); R != EDealResult::Ok) { return R; }
	FEntityRegistry& Entities = World.GetEntities();
	FCivilization* From = Entities.FindCivilization(Proposer);
	FDealOffer Offer;
	FindDealOffer(World, Proposer, By, Offer);
	Shared::DropOffer(World, Proposer, By);   // 答复了就撤下：同意但查不过也算作废

	if (!bAccept)
	{
		if (Offer.bDemand) { XWRelations::AddOpinion(World, Proposer, By, EOpinionSource::RejectedDemand, World.DiplomacyParams.OpinionDemandRejected); }
		return EDealResult::Ok;
	}
	if (!HasTradeRouteBetween(World, By, Proposer)) { return EDealResult::NoTradeRoute; }
	if (const EDealResult R = CheckDeal(World, Proposer, By, Offer.Gives, Offer.Wants); R != EDealResult::Ok) { return R; }

	Settle(World, Proposer, By, Offer.Gives);
	Settle(World, By, Proposer, Offer.Wants);
	if (!Offer.bDemand)
	{
		XWRelations::AddOpinion(World, Proposer, By, EOpinionSource::TradedWithUs, World.DiplomacyParams.OpinionTraded);
		XWRelations::AddOpinion(World, By, Proposer, EOpinionSource::TradedWithUs, World.DiplomacyParams.OpinionTraded);
	}
	{
		FWorldEvent E;   // 最近发生的事（AI b5）
		E.Kind = EWorldEventKind::DealAccepted;
		E.Civ = Proposer;
		E.OtherCiv = By;
		XWEvents::Note(World, MoveTemp(E));
	}
	UE_LOG(LogXWCore, Log, TEXT("[XW.Diplo] Deal done: %s -> %s %d items, %s -> %s %d items%s"),
		*From->Name, *Entities.FindCivilization(By)->Name, Offer.Gives.Num(), *Entities.FindCivilization(By)->Name, *From->Name, Offer.Wants.Num(), Offer.bDemand ? TEXT(" (demand)") : TEXT(""));
	return EDealResult::Ok;
}


// ---------------------------------------------------------------------------
// 交易估价与还价（玩家介入 E-4a）
// ---------------------------------------------------------------------------

namespace
{
	/** Civ 的人正在对 Target 的城传教（没暂停）几个 */
	int32 CountPreachersInto(const FXWWorld& World, FCivilizationHandle Civ, FCivilizationHandle Target)
	{
		const FCivilization* C = World.GetEntities().FindCivilization(Civ);
		if (!C) { return 0; }
		int32 Count = 0;
		for (FPersonHandle H : C->People)
		{
			const FPerson* P = World.GetEntities().FindPerson(H);
			const FCity* City = P && P->PreachCity.IsSet() ? World.GetCities().Find(P->PreachCity) : nullptr;
			if (City && City->Civilization == Target) { ++Count; }
		}
		return Count;
	}

	/** 往清单里加一项：资源同种的合并份数 */
	void AddItem(TArray<FDealItem>& Items, const FDealItem& Add)
	{
		if ((EDealItemKind)Add.Kind == EDealItemKind::Resource || (EDealItemKind)Add.Kind == EDealItemKind::Gold)
		{
			for (FDealItem& D : Items)
			{
				if (D.Kind == Add.Kind && D.Id == Add.Id) { D.Amount += Add.Amount; return; }
			}
		}
		Items.Add(Add);
	}
}

float ValueDealItem(const FXWWorld& World, FCivilizationHandle Evaluator, FCivilizationHandle Other, const FDealItem& D, bool bReceives)
{
	const FDiplomacyParams& P = World.DiplomacyParams;
	const FCivilization* E = World.GetEntities().FindCivilization(Evaluator);
	if (!E) { return 0.0f; }
	switch ((EDealItemKind)D.Kind)
	{
	case EDealItemKind::Gold:        return D.Amount;
	case EDealItemKind::GoldPerTurn: return D.Amount * P.DealTurns * P.DealPerTurnDiscount;
	case EDealItemKind::Resource:
	{
		const FResourceDefinition* Def = XWResources::Find(D.Id);
		if (!Def) { return 0.0f; }
		if (Def->Class == EResourceClass::Strategic) { return D.Amount * P.DealStrategicValue; }
		const float Have = E->ResourceStockpile.FindRef(D.Id);
		const int32 Pieces = FMath::Max(0, FMath::RoundToInt(D.Amount));
		// 王的好恶（补完 C3b-2）：王喜爱的换进来肯多给、让出去要得多；讨厌的反过来
		const FPersonHandle Ruler = World.GetRulerOf(Evaluator);
		const float Taste = Ruler.IsSet() ? XWInterests::GetTaste(World, Ruler, XWInterests::Find(D.Id)) : 0.0f;
		const float Scale = 1.0f + FMath::Clamp(Taste, -100.0f, 100.0f) / 100.0f * XWParams::Get<FTasteParams>().DealTasteSpan;
		if (bReceives)   // 第一份补上「没有」才值 New，其余按 Owned
		{
			return Scale * (Have < 1.0f ? P.DealLuxuryNewValue + (Pieces - 1) * P.DealLuxuryOwnedValue : Pieces * P.DealLuxuryOwnedValue);
		}
		return Scale * (Pieces >= FMath::RoundToInt(Have) ? P.DealLuxuryNewValue + (Pieces - 1) * P.DealLuxuryOwnedValue : Pieces * P.DealLuxuryOwnedValue);   // 给到一份不剩
	}
	case EDealItemKind::Item:
	{
		const FItemInstance* It = World.Items.Find(D.Item);
		if (!It) { return 0.0f; }
		if (FName Skill; XWSkillResearch::IsCopy(World, D.Item, &Skill))   // 图纸抄本按图纸的价（L9c T1）；收的那国已有这张就不值钱
		{
			if (bReceives && E->SkillBlueprints.ContainsByPredicate([Skill](const FSkillBlueprint& B) { return B.Skill == Skill; })) { return 0.0f; }
			return P.DealBlueprintValues[FMath::Clamp((int32)It->Tier, 0, 4)];
		}
		float Value = P.DealItemBaseValue + It->StoredReason * P.DealItemReasonValue;
		if (const FEquipmentDef* Gear = XWEquipment::Find(It->DefId))   // 装备不凝固理性，按打一件要的料算（补完 C3e）
		{
			const EGearTier Tier = (EGearTier)FMath::Min<int32>(It->Tier, (int32)EGearTier::Mythic);
			const EAppeasementTier Piece = Tier == EGearTier::Mythic ? EAppeasementTier::Mythic : Tier == EGearTier::Perfect ? EAppeasementTier::Perfect : EAppeasementTier::Fine;
			const FCraftRecipe R = XWCrafting::GetRecipe(World, *Gear, Tier);   // 凡品照减了的料单（L9c 货物流通收拢 G8）
			Value = Gear->GoldCost + R.StrategicUnits * P.DealStrategicValue + R.LuxuryUnits * P.DealLuxuryOwnedValue
				+ R.Appeasements * (P.DealItemBaseValue + XWAppeasement::GetTierStoredReason(Piece) * P.DealItemReasonValue);
		}
		if (Evaluator != Other && XWTastes::IsNeededInCiv(World, Evaluator, D.Item)) { Value *= P.DealNeedScale; }   // 本国有人用得上：收进来肯多给、交出去要得多；卖给本国的人不加（L9c 货物流通收拢：b50l 起本国集市的装备正是本国人缺的时候最贵，国库堆着卖不动）
		return Value;
	}
	case EDealItemKind::Blueprint:
	{
		if (bReceives && E->SkillBlueprints.ContainsByPredicate([&D](const FSkillBlueprint& B) { return B.Skill == D.Id; })) { return 0.0f; }
		const FNeutralSkillDef* Def = XWNeutralSkills::FindAny(D.Id);
		return P.DealBlueprintValues[FMath::Clamp(Def ? (int32)Def->Grade : 0, 0, 4)];
	}
	case EDealItemKind::City:
	{
		const FCity* City = World.GetCities().Find(D.City);
		return City ? P.DealCityBase + City->GetPopulation() * P.DealCityPerPop : 0.0f;
	}
	case EDealItemKind::OpenBorders:
		if (bReceives) { return P.DealOpenBordersGain; }
		return P.DealOpenBordersCost * (CountPreachersInto(World, Other, Evaluator) > 0 ? 2.0f : 1.0f);
	case EDealItemKind::NoPreachPromise:
		if (bReceives) { return P.DealNoPreachGain + GetFaithFriction(World, Evaluator, Other); }
		return CountPreachersInto(World, Evaluator, Other) > 0 ? P.DealNoPreachCostPreaching : P.DealNoPreachCost;
	default:
		return 0.0f;
	}
}

FString DescribeDealItem(const FXWWorld& World, const FDealItem& D)
{
	switch ((EDealItemKind)D.Kind)
	{
	case EDealItemKind::Gold:        return XWText::Fmt(TEXT("Deal.Gold"), TEXT("Amount"), XWText::Num(D.Amount));
	case EDealItemKind::GoldPerTurn: return XWText::Fmt(TEXT("Deal.GoldPerTurn"), TEXT("Amount"), XWText::Num(D.Amount), TEXT("Turns"), XWText::Int(World.DiplomacyParams.DealTurns));
	case EDealItemKind::Resource:
	{
		const FResourceDefinition* Def = XWResources::Find(D.Id);
		return XWText::Fmt(Def && Def->Class == EResourceClass::Strategic ? TEXT("Deal.Strategic") : TEXT("Deal.Luxury"), TEXT("Name"), FText::FromString(Def ? Def->DisplayName : D.Id.ToString()), TEXT("Amount"), XWText::Num(D.Amount));
	}
	case EDealItemKind::Item:
	{
		const FItemInstance* It = World.Items.Find(D.Item);
		const FItemDef* Def = It ? XWItems::FindDef(It->DefId) : nullptr;
		return XWText::Fmt(TEXT("Deal.Item"), TEXT("Name"), FText::FromString(Def ? Def->DisplayName : FString(TEXT("?"))));
	}
	case EDealItemKind::Blueprint:
	{
		const FNeutralSkillDef* Def = XWNeutralSkills::FindAny(D.Id);
		return XWText::Fmt(TEXT("Deal.Blueprint"), TEXT("Name"), FText::FromString(Def ? Def->Name : D.Id.ToString()));
	}
	case EDealItemKind::City:
	{
		const FCity* City = World.GetCities().Find(D.City);
		return XWText::Fmt(TEXT("Deal.City"), TEXT("Name"), FText::FromString(City ? City->Name : FString(TEXT("?"))));
	}
	case EDealItemKind::NoPreachPromise: return XWText::Fmt(TEXT("Deal.NoPreach"), TEXT("Turns"), XWText::Int(World.DiplomacyParams.DealTurns));
	case EDealItemKind::OpenBorders:     return XWText::Fmt(TEXT("Deal.OpenBorders"), TEXT("Turns"), XWText::Int(World.DiplomacyParams.DealTurns));
	default:                             return TEXT("?");
	}
}

FDealValuation EvaluateDeal(const FXWWorld& World, FCivilizationHandle Evaluator, FCivilizationHandle Proposer,
	const TArray<FDealItem>& Gives, const TArray<FDealItem>& Wants, bool bDemand)
{
	const FDiplomacyParams& P = World.DiplomacyParams;
	FDealValuation V;
	for (const FDealItem& D : Gives)
	{
		const float X = ValueDealItem(World, Evaluator, Proposer, D, true);
		V.Received += X;
		V.Lines.Add(XWText::Fmt(TEXT("Deal.ReceiveValue"), TEXT("Item"), FText::FromString(DescribeDealItem(World, D)), TEXT("Value"), XWText::Num(X)));
	}
	for (const FDealItem& D : Wants)
	{
		const float X = ValueDealItem(World, Evaluator, Proposer, D, false);
		V.Given += X;
		V.Lines.Add(XWText::Fmt(TEXT("Deal.GiveValue"), TEXT("Item"), FText::FromString(DescribeDealItem(World, D)), TEXT("Value"), XWText::Num(X)));
	}
	const float Opinion = GetOpinion(World, Evaluator, Proposer);
	if (Opinion >= P.OpinionFriendlyLine) { V.Required = 0.0f; }
	else if (Opinion <= P.OpinionHostileLine) { V.Required = V.Given * P.DealMarginHostilePercent / 100.0f + P.DealMarginHostileFlat; }
	else { V.Required = V.Given * P.DealMarginNeutralPercent / 100.0f + P.DealMarginNeutralFlat; }
	if (bDemand)
	{
		V.bAccept = false;
		V.Why = XWText::Str(TEXT("Deal.DemandRule"));
		return V;
	}
	V.bAccept = V.Received - V.Given >= V.Required;
	V.Why = V.bAccept ? XWText::Fmt(TEXT("Deal.Enough"), TEXT("Received"), XWText::Num(V.Received), TEXT("Given"), XWText::Num(V.Given), TEXT("Required"), XWText::Num(V.Required), TEXT("Opinion"), XWText::Num(Opinion))
		: XWText::Fmt(TEXT("Deal.Short"), TEXT("Received"), XWText::Num(V.Received), TEXT("Given"), XWText::Num(V.Given), TEXT("Short"), XWText::Num(V.Shortfall()), TEXT("Required"), XWText::Num(V.Required), TEXT("Opinion"), XWText::Num(Opinion));
	return V;
}

bool MakeFairer(const FXWWorld& World, FCivilizationHandle Evaluator, FCivilizationHandle Proposer,
	const TArray<FDealItem>& Gives, const TArray<FDealItem>& Wants, bool bDemand,
	TArray<FDealItem>& OutGives, TArray<FDealItem>& OutWants, FString& OutWhy)
{
	OutGives = Gives;
	OutWants = Wants;
	if (bDemand) { OutWhy = XWText::Str(TEXT("DealTable.NoCounterOnDemand")); return false; }
	auto Valid = [&](const TArray<FDealItem>& G, const TArray<FDealItem>& W) { return CanProposeDeal(World, Proposer, Evaluator, G, W, false) == EDealResult::Ok; };
	auto Short = [&](const TArray<FDealItem>& G, const TArray<FDealItem>& W) { return EvaluateDeal(World, Evaluator, Proposer, G, W, false).Shortfall(); };
	if (const EDealResult R = CanProposeDeal(World, Proposer, Evaluator, Gives, Wants, false); R != EDealResult::Ok)
	{
		OutWhy = XWText::Fmt(TEXT("Deal.CannotPropose"), TEXT("Reason"), FText::FromString(GetDealResultName(R)));
		return false;
	}
	float Gap = Short(OutGives, OutWants);
	if (Gap <= 0.0f) { OutWhy = XWText::Str(TEXT("Deal.AlreadyOk")); return true; }

	// ① 向提议方多要金币
	if (const FCivilization* Prop = World.GetEntities().FindCivilization(Proposer))
	{
		float Already = 0.0f;
		for (const FDealItem& D : Gives) { if ((EDealItemKind)D.Kind == EDealItemKind::Gold) { Already += D.Amount; } }
		const float Need = FMath::CeilToFloat(Gap);
		if (XWHoldings::Get(World, FHolder::Treasury(Proposer), EYieldType::Gold) - Already >= Need)
		{
			TArray<FDealItem> G = Gives;
			FDealItem Gold;
			Gold.Kind = (uint8)EDealItemKind::Gold;
			Gold.Amount = Need;
			AddItem(G, Gold);
			if (Valid(G, Wants) && Short(G, Wants) <= 0.0f) { OutGives = G; OutWants = Wants; OutWhy = XWText::Fmt(TEXT("Deal.AddGold"), TEXT("Gold"), XWText::Num(Need)); return true; }
		}
	}

	// ② 原来从提议方能交的货里一件件加；L9c 货物流通收拢 G1 起外交不谈货，这一步去掉

	// ③ 从答复方给的那边按估价从大到小拿掉（至少留一项）
	{
		TArray<FDealItem> W = Wants;
		TArray<FString> Removed;
		while (W.Num() > 1)
		{
			int32 Best = 0;
			for (int32 I = 1; I < W.Num(); ++I)
			{
				if (ValueDealItem(World, Evaluator, Proposer, W[I], false) > ValueDealItem(World, Evaluator, Proposer, W[Best], false)) { Best = I; }
			}
			Removed.Add(DescribeDealItem(World, W[Best]));
			W.RemoveAt(Best);
			if (Valid(Gives, W) && Short(Gives, W) <= 0.0f) { OutGives = Gives; OutWants = W; OutWhy = XWText::Fmt(TEXT("Deal.RemoveItems"), TEXT("Items"), FText::FromString(FString::Join(Removed, *XWText::Str(TEXT("Common.ListSep"))))); return true; }
		}
	}

	OutGives = Gives;
	OutWants = Wants;
	OutWhy = XWText::Fmt(TEXT("Deal.CannotMeet"), TEXT("Gap"), XWText::Num(Gap));
	return false;
}

} // namespace XWDiplomacy
