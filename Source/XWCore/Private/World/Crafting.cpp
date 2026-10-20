// Copyright Epic Games, Inc. All Rights Reserved.

#include "World/Crafting.h"
#include "World/AppeasementKinds.h"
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

namespace XWCrafting
{

const FName EquipmentResultId(TEXT("Equipment"));

namespace
{
	/** 开局检查：每件装备「越级满额」的倍率必须低于上一档与这一档的品级倍率之比，越级普通才不会比优秀好 */
	struct FCraftingCheck
	{
		FCraftingCheck()
		{
			XWData::RegisterCheck(TEXT("Crafting parameters"), [](TArray<FString>& OutErrors)
			{
				const FCraftingParams& P = XWParams::Get<FCraftingParams>();
				const FEquipmentParams& E = XWParams::Get<FEquipmentParams>();
				for (int32 Tier = 0; Tier + 1 < UE_ARRAY_COUNT(E.TierMultiplier); ++Tier)
				{
					const float Step = E.TierMultiplier[Tier + 1] / E.TierMultiplier[Tier];
					for (const FEquipmentDef& D : XWEquipment::GetAll())
					{
						const float Max = 1.0f + P.OvertierBonusPerPiece * D.Appeasements;
						if (Max >= Step)
						{
							OutErrors.Add(FString::Printf(TEXT("Params.csv full over-tier multiplier x%.3f (%s with %d pieces) is not below the tier %d->%d ratio x%.3f; over-tier would beat the next tier"),
								Max, *D.Name, D.Appeasements, Tier, Tier + 1, Step));
						}
					}
				}
			});
		}
	} GCraftingCheck;

	FCraftOrder OrderOf(const FActiveProject& P)
	{
		FCraftOrder O;
		O.Equipment = P.Target;
		O.Appeasements = P.Items;
		O.Luxury = P.Luxury;
		O.Strategics = P.Strategics;
		return O;
	}

	/** 这张单子能用的战略资源及顺序：指定了就按指定的，没指定就按存量从多到少（同量按名字） */
	void StrategicOrder(const FCivilization& Civ, const FCraftOrder& Order, TArray<FName>& Out)
	{
		Out.Reset();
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

	int32 CountOvertier(const FXWWorld& World, int32 BaseTier, const FCraftOrder& Order)
	{
		int32 Count = 0;
		for (FItemHandle H : Order.Appeasements)
		{
			if (const FItemInstance* It = World.Items.Find(H)) { if ((int32)It->Tier > BaseTier) { ++Count; } }
		}
		return Count;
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
	case ECraftCheck::TierTooHigh:           return XWText::Ptr(TEXT("Enum.ECraftCheck.TierTooHigh"));
	case ECraftCheck::WrongAppeasementKind:  return XWText::Ptr(TEXT("Enum.ECraftCheck.WrongAppeasementKind"));
	case ECraftCheck::BadLuxury:             return XWText::Ptr(TEXT("Enum.ECraftCheck.BadLuxury"));
	case ECraftCheck::NotEnoughLuxury:       return XWText::Ptr(TEXT("Enum.ECraftCheck.NotEnoughLuxury"));
	case ECraftCheck::BadStrategic:          return XWText::Ptr(TEXT("Enum.ECraftCheck.BadStrategic"));
	case ECraftCheck::NotEnoughStrategic:    return XWText::Ptr(TEXT("Enum.ECraftCheck.NotEnoughStrategic"));
	case ECraftCheck::NoSmith:               return XWText::Ptr(TEXT("Enum.ECraftCheck.NoSmith"));
	default:                                 return XWText::Ptr(TEXT("Enum.ECraftCheck.Default"));
	}
}

int32 GetBaseTier(const FXWWorld& World, FDistrictHandle DistrictHandle)
{
	const FDistrict* District = World.GetDistricts().Find(DistrictHandle);
	if (!District) { return INDEX_NONE; }
	// 效果「打造保底品级」CraftTier（城，取最高；3d-3 起走效果骨架）
	const int32 Max = FMath::RoundToInt(XWModifiers::Apply(World, FModifierTarget::OfCity(District->City), TEXT("CraftTier"), 0.0f));
	return Max > 0 ? Max - 1 : INDEX_NONE;   // CraftTier 1 = 普通（0 号档）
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

	const int32 BaseTier = GetBaseTier(World, District);
	if (BaseTier == INDEX_NONE) { return ECraftCheck::NoCraftBuilding; }

	// 打造要有铁匠在岗（第 4 步 4d-2，用户定乙）：挂项目、做满结算都查，中途走了就等有人回来再结算
	if (const FDistrict* D = World.GetDistricts().Find(District); !D || D->Specialists.Num() == 0) { return ECraftCheck::NoSmith; }

	// --- 安抚物：本文明首都库里的、不重复、最多高一档 ---
	if (Order.Appeasements.Num() != Def->Appeasements) { return ECraftCheck::WrongAppeasementCount; }
	const FCityHandle Capital = World.GetCities().GetCapitalOf(City->Civilization);
	TSet<FItemHandle> Seen;
	for (FItemHandle H : Order.Appeasements)
	{
		const FItemInstance* It = World.Items.Find(H);
		const FItemDef* ItemDef = It ? XWItems::FindDef(It->DefId) : nullptr;
		if (!It || !ItemDef || ItemDef->Category != XWItems::GetAppeasementCategory() || Seen.Contains(H)
			|| It->Where.Place != EItemPlace::City || It->Where.City != Capital)
		{
			return ECraftCheck::BadAppeasement;
		}
		Seen.Add(H);
		if ((int32)It->Tier > BaseTier + 1) { return ECraftCheck::TierTooHigh; }
	}

	// --- 安抚物按标签（第 4 步 4c，用户定甲）：首项属性对上装备的属性标签——第一件对第一个、第二件对第二个，不看顺序；同种可以用两件 ---
	{
		TArray<int32> Got, Want;
		for (FItemHandle H : Order.Appeasements) { Got.Add((int32)XWEquipment::GetLeadAttribute(World.Items.Find(H)->DefId)); }
		for (int32 I = 0; I < Def->Appeasements; ++I) { Want.Add((int32)XWEquipment::GetPieceAttribute(*Def, I)); }
		Got.Sort();
		Want.Sort();
		if (Got != Want) { return ECraftCheck::WrongAppeasementKind; }
	}

	// --- 奇珍 ---
	const FResourceDefinition* Lux = XWResources::Find(Order.Luxury);
	if (!Lux || Lux->Class != EResourceClass::Luxury || !XWEquipment::FindSetForResource(Order.Luxury)) { return ECraftCheck::BadLuxury; }
	if (Civ->GetStockpile(Order.Luxury) < Def->LuxuryUnits) { return ECraftCheck::NotEnoughLuxury; }

	// --- 战略资源 ---
	for (FName S : Order.Strategics)
	{
		const FResourceDefinition* Res = XWResources::Find(S);
		if (!Res || Res->Class != EResourceClass::Strategic) { return ECraftCheck::BadStrategic; }
	}
	TArray<FName> Use;
	StrategicOrder(*Civ, Order, Use);
	float Have = 0.0f;
	for (FName S : Use) { Have += Civ->GetStockpile(S); }
	if (Have < Def->StrategicUnits) { return ECraftCheck::NotEnoughStrategic; }

	return ECraftCheck::Ok;
}

float GetSuccessChance(const FXWWorld& World, FDistrictHandle District, const FCraftOrder& Order)
{
	const int32 BaseTier = GetBaseTier(World, District);
	if (BaseTier == INDEX_NONE) { return 0.0f; }
	// 熟手铁匠（4d-2）：工匠区岗位上有熟手（打造熟练满 10 回合），每件越级的失败率乘系数，几位不叠加
	float FailPerPiece = World.CraftingParams.OvertierFailPerPiece;
	if (const FDistrict* D = World.GetDistricts().Find(District))
	{
		const FName Smithing(TEXT("Craft.Smithing"));
		if (D->Specialists.ContainsByPredicate([&World, Smithing](FPersonHandle H) { return XWInterests::IsAdept(World, H, Smithing); }))
		{
			FailPerPiece *= World.CraftingParams.AdeptSmithFailFactor;
		}
	}
	return FMath::Max(0.0f, 1.0f - FailPerPiece * CountOvertier(World, BaseTier, Order));
}

float GetGoldCost(FName Equipment)
{
	const FEquipmentDef* Def = XWEquipment::Find(Equipment);
	return Def ? Def->GoldCost : 0.0f;
}

bool Settle(FXWWorld& World, FCityHandle CityHandle, const FActiveProject& Project, FItemHandle& OutMade)
{
	OutMade = FItemHandle();
	const FCraftOrder Order = OrderOf(Project);
	if (Check(World, CityHandle, Project.District, Order) != ECraftCheck::Ok) { return false; }   // 材料被用掉了等：等着

	const FEquipmentDef* Def = XWEquipment::Find(Order.Equipment);
	const FCity* City = World.GetCities().Find(CityHandle);
	FCivilization* Civ = World.GetEntities().FindCivilization(City->Civilization);
	const FCityHandle Capital = World.GetCities().GetCapitalOf(City->Civilization);
	const int32 BaseTier = GetBaseTier(World, Project.District);
	const int32 Overtier = CountOvertier(World, BaseTier, Order);
	const float Chance = GetSuccessChance(World, Project.District, Order);

	// --- 扣奇珍与战略资源 ---
	Civ->ResourceStockpile.FindOrAdd(Order.Luxury) -= Def->LuxuryUnits;
	{
		TArray<FName> Use;
		StrategicOrder(*Civ, Order, Use);
		float Need = (float)Def->StrategicUnits;
		for (FName S : Use)
		{
			float& Stock = Civ->ResourceStockpile.FindOrAdd(S);
			const float Take = FMath::Min(Stock, Need);
			Stock -= Take;
			Need -= Take;
			if (Need <= 0.0f) { break; }
		}
	}

	// --- 掷成败（必成时不掷，不动随机流） ---
	FRandomStream& Stream = World.GetRandom(EXWRandom::Crafting);
	const bool bSuccess = Chance >= 1.0f || Stream.FRand() < Chance;

	// --- 安抚物：成功时理性转进装备，失败时还给犹格 ---
	double Reason = 0.0;   // 精确累加，装备那一格 float 的舍入差额退回池子（守恒）
	for (FItemHandle H : Order.Appeasements)
	{
		if (FItemInstance* It = World.Items.Find(H))
		{
			if (bSuccess) { Reason += It->StoredReason; It->StoredReason = 0.0f; }
			XWItems::Destroy(World, H);
		}
	}

	if (!bSuccess)
	{
		UE_LOG(LogTemp, Log, TEXT("[XW] %s failed to craft %s (success %.1f%%); materials and gold lost"), *City->Name, *Def->Name, Chance * 100.0f);
		return true;
	}

	// --- 造装备 ---
	const FEquipmentSetDef* Set = XWEquipment::FindSetForResource(Order.Luxury);
	const float TierMult = World.EquipmentParams.TierMultiplier[BaseTier];
	const float OverMult = 1.0f + World.CraftingParams.OvertierBonusPerPiece * Overtier;

	FItemInstance Made;
	Made.DefId = Def->Id;
	Made.Tier = (uint8)BaseTier;
	Made.StoredReason = 0.0f;
	World.GetReasonPool().MoveIntoField(Made.StoredReason, Reason);
	Made.EquipmentSet = Set ? Set->Improvement : NAME_None;
	Made.OvertierPieces = (uint8)Overtier;
	for (int32 A = 0; A < (int32)EAttribute::Num; ++A)
	{
		const float Base = Def->Bonus[A];
		if (Base == 0.0f) { continue; }
		const float Bias = (Set && (int32)Set->BiasAttribute == A) ? Set->BiasPercent * 0.01f : 0.0f;
		const float Spread = Set ? Set->SpreadPercent * 0.01f : 0.0f;
		const float Roll = 1.0f + Stream.FRandRange(-Spread, Spread);
		Made.EquipmentBonus[A] = FMath::RoundToFloat(Base * TierMult * (1.0f + Bias) * OverMult * Roll * 10.0f) / 10.0f;
	}
	OutMade = XWItems::PlaceInstance(World, MoveTemp(Made), FItemLocation::InCity(Capital));

	UE_LOG(LogTemp, Log, TEXT("[XW] %s crafted %s%s (%s, %d over-tier pieces)"), *City->Name, Set ? *Set->Name : TEXT(""), *Def->Name,
		GetAppeasementTierId((EAppeasementTier)BaseTier), Overtier);
	return true;
}

} // namespace XWCrafting
