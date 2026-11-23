// Copyright Epic Games, Inc. All Rights Reserved.

#include "World/Crafting.h"
#include "Core/XWDiag.h"
#include "World/Holdings.h"
#include "World/AppeasementKinds.h"
#include "World/AppeasementRoll.h"
#include "World/Interests.h"

#include "Core/XWData.h"
#include "Core/XWParams.h"
#include "Entity/BuildingTypes.h"
#include "World/Modifiers.h"
#include "Entity/CityRegistry.h"
#include "Entity/CivilizationTypes.h"
#include "Entity/DistrictRegistry.h"
#include "Entity/EntityRegistry.h"
#include "Progress/CivilizationProgress.h"
#include "World/AppeasementTypes.h"
#include "World/EquipmentTypes.h"
#include "World/Items.h"
#include "World/ProjectTypes.h"
#include "World/ResourceTypes.h"
#include "World/XWWorld.h"
#include "Core/XWText.h"
#include "Core/XWLog.h"

namespace XWCrafting
{

const FName EquipmentResultId(TEXT("Equipment"));

namespace
{
	const FName MusketId(TEXT("Musket"));

	/** 装备表的 StrategicResource 要是资源表里的战略资源 */
	struct FStrategicResourceCheck
	{
		FStrategicResourceCheck()
		{
			XWData::RegisterCheck(TEXT("Equipment strategic resources"), [](TArray<FString>& OutErrors)
			{
				for (const FEquipmentDef& D : XWEquipment::GetAll())
				{
					const FResourceDefinition* Res = XWResources::Find(D.StrategicResource);
					if (!Res || Res->Class != EResourceClass::Strategic) { OutErrors.Add(FString::Printf(TEXT("Equipment.csv %s StrategicResource \"%s\" is not a strategic resource"), *D.Id.ToString(), *D.StrategicResource.ToString())); }
				}
			});
		}
	} GStrategicResourceCheck;
}

namespace
{
	FCraftOrder OrderOf(const FActiveProject& P)
	{
		FCraftOrder O;
		O.Equipment = P.Target;
		O.Appeasements = P.Items;
		O.Luxury = P.Luxury;
		O.Strategics = P.Strategics;
		O.Patron = P.Patron;
		return O;
	}

	/** 这张单子能用的战略资源及顺序：装备表写了要哪一种就只用那一种；没写的指定了按指定的，没指定按存量从多到少（同量按名字） */
	void StrategicOrder(const FCivilization& Civ, const FCraftOrder& Order, TArray<FName>& Out)
	{
		Out.Reset();
		if (const FEquipmentDef* Def = XWEquipment::Find(Order.Equipment); Def && !Def->StrategicResource.IsNone()) { Out.Add(Def->StrategicResource); return; }
		if (Order.Strategics.Num() > 0) { Out = Order.Strategics; return; }
		for (const FResourceDefinition& Res : XWResources::GetAll())
		{
			if (Res.Class == EResourceClass::Strategic && Civ.GetStockpile(Res.Name) > 0.0f) { Out.Add(Res.Name); }
		}
		Out.Sort([&Civ](FName A, FName B)
		{
			const float SA = Civ.GetStockpile(A), SB = Civ.GetStockpile(B);
			return SA != SB ? SA > SB : A.LexicalLess(B);
		});
	}

	/** 有没有熟手铁匠在这个区域的岗位上（打造熟练，`XWInterests::IsAdept`） */
	bool HasAdeptSmith(const FXWWorld& World, FDistrictHandle District)
	{
		const FDistrict* D = World.GetDistricts().Find(District);
		const FName Smithing(TEXT("Craft.Smithing"));
		return D && D->Workers.ContainsByPredicate([&World, Smithing](FPersonHandle H) { return XWInterests::IsAdept(World, H, Smithing); });
	}
}

const TCHAR* GetCheckName(ECraftCheck Result)
{
	switch (Result)
	{
	case ECraftCheck::Ok:                    return XWText::Ptr(TEXT("Enum.ECraftCheck.Ok"));
	case ECraftCheck::UnknownEquipment:      return XWText::Ptr(TEXT("Enum.ECraftCheck.UnknownEquipment"));
	case ECraftCheck::NotUnlocked:           return XWText::Ptr(TEXT("Enum.ECraftCheck.NotUnlocked"));
	case ECraftCheck::NoCraftBuilding:       return XWText::Ptr(TEXT("Enum.ECraftCheck.NoCraftBuilding"));
	case ECraftCheck::WrongAppeasementCount: return XWText::Ptr(TEXT("Enum.ECraftCheck.WrongAppeasementCount"));
	case ECraftCheck::BadAppeasement:        return XWText::Ptr(TEXT("Enum.ECraftCheck.BadAppeasement"));
	case ECraftCheck::MixedTiers:            return XWText::Ptr(TEXT("Enum.ECraftCheck.MixedTiers"));
	case ECraftCheck::WrongAppeasementKind:  return XWText::Ptr(TEXT("Enum.ECraftCheck.WrongAppeasementKind"));
	case ECraftCheck::BadLuxury:             return XWText::Ptr(TEXT("Enum.ECraftCheck.BadLuxury"));
	case ECraftCheck::NotEnoughLuxury:       return XWText::Ptr(TEXT("Enum.ECraftCheck.NotEnoughLuxury"));
	case ECraftCheck::BadStrategic:          return XWText::Ptr(TEXT("Enum.ECraftCheck.BadStrategic"));
	case ECraftCheck::NotEnoughStrategic:    return XWText::Ptr(TEXT("Enum.ECraftCheck.NotEnoughStrategic"));
	case ECraftCheck::NoSmith:               return XWText::Ptr(TEXT("Enum.ECraftCheck.NoSmith"));
	default:                                 return XWText::Ptr(TEXT("Enum.ECraftCheck.Default"));
	}
}

bool CanCraftAt(const FXWWorld& World, FDistrictHandle DistrictHandle)
{
	const FDistrict* District = World.GetDistricts().Find(DistrictHandle);
	// 效果「能打造」Craft（城，开关；只管能不能打，不管品级）
	return District && XWModifiers::Get(World, FModifierTarget::OfCity(District->City), TEXT("Craft")).bFlag;
}

float GetSmithBonus(const FXWWorld& World, FDistrictHandle DistrictHandle)
{
	const FDistrict* District = World.GetDistricts().Find(DistrictHandle);
	if (!District) { return 0.0f; }
	// 效果「打造主属性加成」CraftBonus（精工坊、鲁尔河谷「蜕变」）+ 熟手铁匠在岗（几位不叠加）
	const float Building = XWModifiers::Apply(World, FModifierTarget::OfCity(District->City), TEXT("CraftBonus"), 0.0f);
	return Building + (HasAdeptSmith(World, DistrictHandle) ? World.CraftingParams.AdeptSmithBonus : 0.0f);
}

FCraftRecipe GetRecipe(const FXWWorld& World, const FEquipmentDef& Def, EGearTier Tier)
{
	FCraftRecipe R;
	if (Tier == EGearTier::Common)
	{
		R.Appeasements = World.CraftingParams.CommonAppeasements;
		R.StrategicUnits = World.CraftingParams.CommonStrategicUnits;
		R.LuxuryUnits = World.CraftingParams.CommonLuxuryUnits;
		return R;
	}
	R.Appeasements = Def.Appeasements;
	R.StrategicUnits = Def.StrategicUnits;
	R.LuxuryUnits = Def.LuxuryUnits;
	return R;
}

ECraftCheck Check(const FXWWorld& World, FCityHandle CityHandle, FDistrictHandle District, const FCraftOrder& Order)
{
	const FEquipmentDef* Def = XWEquipment::Find(Order.Equipment);
	if (!Def) { return ECraftCheck::UnknownEquipment; }

	const FCity* City = World.GetCities().Find(CityHandle);
	const FCivilization* Civ = City ? World.GetEntities().FindCivilization(City->Civilization) : nullptr;
	if (!Civ || !XWProgress::IsUnlocked(EUnlockType::Equipment, Def->Id, Civ->Progress, World.GetTrees()))
	{
		return ECraftCheck::NotUnlocked;
	}

	if (!CanCraftAt(World, District)) { return ECraftCheck::NoCraftBuilding; }

	// 打造要有铁匠在岗：挂项目、结算都查
	if (const FDistrict* D = World.GetDistricts().Find(District); !D || D->Workers.Num() == 0) { return ECraftCheck::NoSmith; }

	// --- 安抚物：本文明首都库里的、不重复、同在一档（不能跨档）；个人出钱的：自己身上带的，或首都集市上挂着的（当场买） ---
	const FCraftRecipe R = GetRecipe(World, *Def, Order.Appeasements.Num() > 0 ? GetGearTier(World, Order) : EGearTier::Num);   // 精制减料；精制给装备表那么多件也认
	if (Order.Appeasements.Num() != R.Appeasements && Order.Appeasements.Num() != Def->Appeasements) { return ECraftCheck::WrongAppeasementCount; }
	const FCityHandle Capital = World.GetCities().GetCapitalOf(City->Civilization);
	const FPerson* Patron = World.GetEntities().FindPerson(Order.Patron);
	if (Patron && Patron->Civilization == City->Civilization && XWHoldings::Get(World, FHolder::OfPerson(Order.Patron), EYieldType::Gold) < GetPatronPurchaseCost(World, CityHandle, Order) + XWCrafting::GetGoldCost(Order.Equipment))
	{
		return ECraftCheck::NotEnoughLuxury;   // 自己的钱买不齐料（沿用奇珍不够的原因）
	}
	TSet<FItemHandle> Seen;
	for (FItemHandle H : Order.Appeasements)
	{
		const FItemInstance* It = World.Items.Find(H);
		const FItemDef* ItemDef = It ? XWItems::FindDef(It->DefId) : nullptr;
		const bool bWhere = Patron
			? ((It && It->Where.Place == EItemPlace::Held && It->Where.Person == Order.Patron) || (It && It->Where.Place == EItemPlace::City && It->Where.City == Capital))
			: (It && It->Where.Place == EItemPlace::City && It->Where.City == Capital);
		if (!It || !ItemDef || ItemDef->Category != XWItems::GetAppeasementCategory() || Seen.Contains(H) || !bWhere)
		{
			return ECraftCheck::BadAppeasement;
		}
		Seen.Add(H);
		if (GetGearTierOf(static_cast<EAppeasementTier>(It->Tier)) != GetGearTier(World, Order)) { return ECraftCheck::MixedTiers; }
	}

	// --- 安抚物按标签：首项属性对上装备的属性标签——第一件对第一个、第二件对第二个，不看顺序；同种可以用两件 ---
	{
		TArray<int32> Got, Want;
		for (FItemHandle H : Order.Appeasements) { Got.Add(static_cast<int32>(XWEquipment::GetLeadAttribute(World.Items.Find(H)->DefId))); }
		for (int32 I = 0; I < Order.Appeasements.Num(); ++I) { Want.Add(static_cast<int32>(XWEquipment::GetPieceAttribute(*Def, I))); }
		Got.Sort();
		Want.Sort();
		if (Got != Want) { return ECraftCheck::WrongAppeasementKind; }
	}

	// --- 奇珍 ---
	const FResourceDefinition* Lux = XWResources::Find(Order.Luxury);
	if (!Lux || Lux->Class != EResourceClass::Luxury) { return ECraftCheck::BadLuxury; }
	if (Civ->GetStockpile(Order.Luxury) + (Patron ? XWHoldings::GetOwnLuxury(World, Order.Patron, Order.Luxury) : 0) < R.LuxuryUnits) { return ECraftCheck::NotEnoughLuxury; }   // 个人出钱的先用自己身上的

	// --- 战略资源 ---
	for (FName S : Order.Strategics)
	{
		const FResourceDefinition* Res = XWResources::Find(S);
		if (!Res || Res->Class != EResourceClass::Strategic || (!Def->StrategicResource.IsNone() && S != Def->StrategicResource)) { return ECraftCheck::BadStrategic; }
	}
	TArray<FName> Use;
	StrategicOrder(*Civ, Order, Use);
	float Have = 0.0f;
	for (FName S : Use) { Have += Civ->GetStockpile(S); }
	if (Have < R.StrategicUnits) { return ECraftCheck::NotEnoughStrategic; }

	return ECraftCheck::Ok;
}

EGearTier GetGearTier(const FXWWorld& World, const FCraftOrder& Order)
{
	const FItemInstance* First = Order.Appeasements.Num() > 0 ? World.Items.Find(Order.Appeasements[0]) : nullptr;
	return First ? GetGearTierOf(static_cast<EAppeasementTier>(First->Tier)) : EGearTier::Num;
}

void ComputeBonus(const FXWWorld& World, FDistrictHandle District, const FCraftOrder& Order, float (&Out)[static_cast<int32>(EAttribute::Num)])
{
	for (float& V : Out) { V = 0.0f; }
	const FEquipmentDef* Def = XWEquipment::Find(Order.Equipment);
	if (!Def) { return; }
	// 两件安抚物品级倍率的平均（倍率按安抚物六档）
	float Mult = 0.0f;
	int32 Pieces = 0;
	for (FItemHandle H : Order.Appeasements)
	{
		const FItemInstance* It = World.Items.Find(H);
		if (!It) { continue; }
		Mult += World.EquipmentParams.TierMultiplier[FMath::Clamp(static_cast<int32>(It->Tier), 0, static_cast<int32>(UE_ARRAY_COUNT(World.EquipmentParams.TierMultiplier)) - 1)];
		++Pieces;
	}
	Mult = Pieces > 0 ? Mult / Pieces : World.EquipmentParams.TierMultiplier[0];
	const EAttribute Main = XWEquipment::GetMainAttribute(*Def);
	const float Smith = GetSmithBonus(World, District);
	for (int32 A = 0; A < static_cast<int32>(EAttribute::Num); ++A)
	{
		const float V = Def->Bonus[A] * Mult + (static_cast<int32>(Main) == A ? Smith : 0.0f);
		Out[A] = FMath::RoundToFloat(V * 10.0f) / 10.0f;
	}
}

float GetGoldCost(FName Equipment)
{
	const FEquipmentDef* Def = XWEquipment::Find(Equipment);
	return Def ? Def->GoldCost : 0.0f;
}

namespace
{
	FPatronPriceFn& PriceHook() { static FPatronPriceFn Fn = nullptr; return Fn; }
	FPatronPayFn& PayHook() { static FPatronPayFn Fn = nullptr; return Fn; }
	float PatronPrice(const FXWWorld& World, FCityHandle Market, FPersonHandle Buyer, FItemHandle Item, FName Resource) { return PriceHook() ? PriceHook()(World, Market, Buyer, Item, Resource) : 0.0f; }
	void PatronPay(FXWWorld& World, FPersonHandle Buyer, FCityHandle Market, float Gold, FItemHandle Item, FName Resource) { if (PayHook()) { PayHook()(World, Buyer, Market, Gold, Item, Resource); } }
}

void SetPatronMarket(FPatronPriceFn Price, FPatronPayFn Pay) { PriceHook() = Price; PayHook() = Pay; }

float GetPatronPurchaseCost(const FXWWorld& World, FCityHandle CityHandle, const FCraftOrder& Order)
{
	const FEquipmentDef* Def = XWEquipment::Find(Order.Equipment);
	const FCity* City = World.GetCities().Find(CityHandle);
	if (!Def || !City || !Order.Patron.IsSet()) { return 0.0f; }
	const FCityHandle Capital = World.GetCities().GetCapitalOf(City->Civilization);
	float Cost = 0.0f;
	for (FItemHandle H : Order.Appeasements)
	{
		const FItemInstance* It = World.Items.Find(H);
		if (It && It->Where.Place == EItemPlace::City) { Cost += FMath::Max(0.0f, PatronPrice(World, Capital, Order.Patron, H, NAME_None)); }
	}
	const FCraftRecipe R = GetRecipe(World, *Def, GetGearTier(World, Order));
	const int32 MissingLux = FMath::Max(0, R.LuxuryUnits - XWHoldings::GetOwnLuxury(World, Order.Patron, Order.Luxury));
	Cost += MissingLux * FMath::Max(0.0f, PatronPrice(World, Capital, Order.Patron, FItemHandle(), Order.Luxury));
	const FCivilization* Civ = World.GetEntities().FindCivilization(City->Civilization);
	TArray<FName> Use;
	if (Civ) { StrategicOrder(*Civ, Order, Use); }
	if (Use.Num() > 0) { Cost += R.StrategicUnits * FMath::Max(0.0f, PatronPrice(World, Capital, Order.Patron, FItemHandle(), Use[0])); }
	return Cost;
}

bool CanSettle(const FXWWorld& World, FCityHandle CityHandle, const FActiveProject& Project)
{
	return Check(World, CityHandle, Project.District, OrderOf(Project)) == ECraftCheck::Ok;
}

bool Settle(FXWWorld& World, FCityHandle CityHandle, const FActiveProject& Project, FItemHandle& OutMade)
{
	OutMade = FItemHandle();
	const FCraftOrder Order = OrderOf(Project);
	if (Check(World, CityHandle, Project.District, Order) != ECraftCheck::Ok) { return false; }   // 材料被用掉了等：不结算

	const FEquipmentDef* Def = XWEquipment::Find(Order.Equipment);
	const FCity* City = World.GetCities().Find(CityHandle);
	FCivilization* Civ = World.GetEntities().FindCivilization(City->Civilization);
	const FCityHandle Capital = World.GetCities().GetCapitalOf(City->Civilization);
	const EGearTier Tier = GetGearTier(World, Order);
	const FCraftRecipe R = GetRecipe(World, *Def, Tier);
	float Bonus[static_cast<int32>(EAttribute::Num)];
	ComputeBonus(World, Project.District, Order, Bonus);   // 安抚物销毁之前算

	// --- 个人出钱的：首都库里的安抚物、不够的奇珍、战略资源照首都集市的价当场买 ---
	const FPerson* PatronP = World.GetEntities().FindPerson(Order.Patron);
	const bool bPatron = PatronP && PatronP->Civilization == City->Civilization;
	int32 OwnLux = 0;
	if (bPatron)
	{
		for (FItemHandle H : Order.Appeasements)
		{
			const FItemInstance* It = World.Items.Find(H);
			if (It && It->Where.Place == EItemPlace::City) { PatronPay(World, Order.Patron, Capital, PatronPrice(World, Capital, Order.Patron, H, NAME_None), H, NAME_None); }
		}
		OwnLux = FMath::Min(R.LuxuryUnits, XWHoldings::GetOwnLuxury(World, Order.Patron, Order.Luxury));
		XWHoldings::AddOwnLuxury(World, Order.Patron, Order.Luxury, -OwnLux);
		for (int32 I = OwnLux; I < R.LuxuryUnits; ++I) { PatronPay(World, Order.Patron, Capital, PatronPrice(World, Capital, Order.Patron, FItemHandle(), Order.Luxury), FItemHandle(), Order.Luxury); }
		for (int32 I = 0; I < R.StrategicUnits; ++I)
		{
			TArray<FName> Use;
			StrategicOrder(*Civ, Order, Use);
			const FName S = Use.Num() > 0 ? Use[0] : NAME_None;
			PatronPay(World, Order.Patron, Capital, PatronPrice(World, Capital, Order.Patron, FItemHandle(), S), FItemHandle(), S);
		}
	}

	// --- 扣奇珍与战略资源 ---
	Civ->ResourceStockpile.FindOrAdd(Order.Luxury) -= R.LuxuryUnits - OwnLux;
	{
		TArray<FName> Use;
		StrategicOrder(*Civ, Order, Use);
		float Need = static_cast<float>(R.StrategicUnits);
		for (FName S : Use)
		{
			float& Stock = Civ->ResourceStockpile.FindOrAdd(S);
			const float Take = FMath::Min(Stock, Need);
			Stock -= Take;
			Need -= Take;
			if (Need <= 0.0f) { break; }
		}
	}

	// --- 安抚物：理性转进装备（每次都成功） ---
	double Reason = 0.0;   // 精确累加，装备那一格 float 的舍入差额退回池子（守恒）
	XW_DIAG_SCOPE("Leaf: Craft");
	for (FItemHandle H : Order.Appeasements)
	{
		if (FItemInstance* It = World.Items.Find(H))
		{
			Reason += It->StoredReason;
			It->StoredReason = 0.0f;
			XWItems::Destroy(World, H);
		}
	}

	// --- 造装备 ---
	FItemInstance Made;
	Made.DefId = Def->Id;
	Made.Tier = static_cast<uint8>(Tier);
	Made.StoredReason = 0.0f;
	World.GetReasonPool().MoveIntoField(Made.StoredReason, Reason);
	for (int32 A = 0; A < static_cast<int32>(EAttribute::Num); ++A) { Made.EquipmentBonus[A] = Bonus[A]; }
	// 词条：秘纹从二级池抽一条，神铸再从三级池抽一条（打造的随机流）；火枪要点亮解锁能力 MusketAffixes 的那颗星才有
	FRandomStream& Stream = World.GetRandom(EXWRandom::Crafting);
	const bool bAffixes = Def->Id != MusketId || XWProgress::IsUnlocked(EUnlockType::Other, TEXT("MusketAffixes"), Civ->Progress, World.GetTrees());
	if (bAffixes && Tier >= EGearTier::Perfect && Def->AffixPool2.Num() > 0) { Made.Affixes.Add(Def->AffixPool2[Stream.RandRange(0, Def->AffixPool2.Num() - 1)]); }
	if (bAffixes && Tier >= EGearTier::Mythic && Def->AffixPool3.Num() > 0) { Made.Affixes.Add(Def->AffixPool3[Stream.RandRange(0, Def->AffixPool3.Num() - 1)]); }
	const FPerson* Patron = World.GetEntities().FindPerson(Order.Patron);   // 个人出钱的：带在他身上
	OutMade = XWItems::PlaceInstance(World, MoveTemp(Made), Patron && Patron->Civilization == City->Civilization ? FItemLocation::HeldBy(Order.Patron) : FItemLocation::InCity(Capital));

	UE_LOG(LogXWCore, Log, TEXT("[XW.Crafting] %s crafted %s (%s)"), *City->Name, *Def->Name, GetGearTierId(Tier));
	return true;
}

FItemHandle MakeGift(FXWWorld& World, FCivilizationHandle Civ, EAppeasementTier LeafTier, FRandomStream& Stream)
{
	const FCivilization* C = World.GetEntities().FindCivilization(Civ);
	const FCityHandle Capital = World.GetCities().GetCapitalOf(Civ);
	if (!C || !Capital.IsSet()) { return FItemHandle(); }
	TArray<const FEquipmentDef*> Open;
	for (const FEquipmentDef& D : XWEquipment::GetAll()) { if (XWProgress::IsUnlocked(EUnlockType::Equipment, D.Id, C->Progress, World.GetTrees())) { Open.Add(&D); } }
	if (Open.Num() == 0) { return FItemHandle(); }
	const FEquipmentDef* Def = Open[Stream.RandRange(0, Open.Num() - 1)];
	const float Reason = 2.0f * XWAppeasement::GetTierStoredReason(LeafTier);   // 照打造：两件同档理性之叶的理性
	if (World.GetReasonPool().GetAvailable() < Reason) { return FItemHandle(); }
	FItemInstance Made;
	Made.DefId = Def->Id;
	Made.Tier = static_cast<uint8>(GetGearTierOf(LeafTier));
	const float Mult = World.EquipmentParams.TierMultiplier[FMath::Clamp(static_cast<int32>(LeafTier), 0, static_cast<int32>(UE_ARRAY_COUNT(World.EquipmentParams.TierMultiplier)) - 1)];
	for (int32 A = 0; A < static_cast<int32>(EAttribute::Num); ++A) { Made.EquipmentBonus[A] = FMath::RoundToFloat(Def->Bonus[A] * Mult * 10.0f) / 10.0f; }
	Made.StoredReason = World.GetReasonPool().Withdraw(Reason);   // 守恒：从犹格池划走
	return XWItems::PlaceInstance(World, MoveTemp(Made), FItemLocation::InCity(Capital));
}

} // namespace XWCrafting
