// Copyright Epic Games, Inc. All Rights Reserved.

#include "Progress/PolicyContent.h"

namespace XWPolicy
{

namespace
{
	using EY = EYieldType;
	using EA = EScalingAttribute;
	using EE = EPolicyEffectType;

	FPolicyEffect Eff(EE Type, float Value, EA ScaleBy, EY Yield = EY::Num)
	{
		FPolicyEffect E;
		E.Type = Type;
		E.Value = Value;
		E.ScaleBy = ScaleBy;
		E.Yield = Yield;
		return E;
	}

	FPolicyCardDef MakeCard(const TCHAR* Id, const TCHAR* Name, EPolicySlotType Slot,
		const TCHAR* Text, TArray<FPolicyEffect> Effects, bool bAwaitingSystem = false)
	{
		FPolicyCardDef Card;
		Card.Id = Id;
		Card.DisplayName = Name;
		Card.Slot = Slot;
		Card.Effect = Text;
		Card.Effects = MoveTemp(Effects);
		Card.bAwaitingSystem = bAwaitingSystem;
		return Card;
	}
}

const TArray<FGovernmentDef>& GetGovernments()
{
	static const TArray<FGovernmentDef> Governments = []()
	{
		TArray<FGovernmentDef> Set;

		// --- 部族（等级 0，律令解锁）—— 星位图-远古 第八节，数值占位 ---
		{
			FGovernmentDef Gov;
			Gov.Id = TEXT("Gov.Tribe");
			Gov.DisplayName = TEXT("部族");
			Gov.Tier = 0;
			Gov.CapitalLordTitle = TEXT("族长");
			Gov.OtherLordTitle = TEXT("头人");
			Gov.CapitalLordEffects.Add(Eff(EE::CityYield, 1.0f, EA::Strength, EY::Production));
			Gov.OtherLordEffects.Add(Eff(EE::CityLoyalty, 1.0f, EA::Strength));
			Gov.Succession = ESuccessionRule::HighestIntellectPlusStrength;
			Gov.SlotCounts[(int32)EPolicySlotType::Royal] = 1;
			Gov.SlotCounts[(int32)EPolicySlotType::City] = 1;
			Gov.Legacy = TEXT("族长：首都 +1 生产力（按力量）；头人：本城每回合 +1 忠诚（按力量）");
			Set.Add(MoveTemp(Gov));
		}

		return Set;
	}();
	return Governments;
}

const TArray<FPolicyCardDef>& GetPolicyCards()
{
	// ⭐ 星位图-远古 第九节。数字全是占位。
	//    王令按**首都城主**缩放、全国生效；城令按**各城城主**缩放、各城各自生效。
	static const TArray<FPolicyCardDef> Cards = []()
	{
		TArray<FPolicyCardDef> Set;
		using ES = EPolicySlotType;

		// --- 律令 ---
		Set.Add(MakeCard(TEXT("Card.GodKing"), TEXT("天赋王权"), ES::Royal,
			TEXT("首都 +1 金币 +1 信仰（按智力）"),
			{ Eff(EE::CapitalYield, 1.0f, EA::Intelligence, EY::Gold),
			  Eff(EE::CapitalYield, 1.0f, EA::Intelligence, EY::Faith) }));
		Set.Add(MakeCard(TEXT("Card.UrbanPlanning"), TEXT("城市规划"), ES::City,
			TEXT("每座城 +1 生产力（按该城城主智力）"),
			{ Eff(EE::CityYield, 1.0f, EA::Intelligence, EY::Production) }));
		Set.Add(MakeCard(TEXT("Card.Discipline"), TEXT("纪律"), ES::Royal,
			TEXT("所有人对中立单位的伤害 +10%（按力量）—— 等中立单位"), {}, true));
		Set.Add(MakeCard(TEXT("Card.Survey"), TEXT("调查"), ES::Royal,
			TEXT("所有人探查秘藏神谕标的少花 1 回合（按智力）—— 等挖宝"), {}, true));

		// --- 百工 ---
		Set.Add(MakeCard(TEXT("Card.Ilkum"), TEXT("徭役"), ES::City,
			TEXT("本城领土上的改良每回合进度 +30%（按该城城主智力）"),
			{ Eff(EE::ImproveSpeedPercent, 30.0f, EA::Intelligence) }));
		Set.Add(MakeCard(TEXT("Card.Agoge"), TEXT("斯巴达教育"), ES::Royal,
			TEXT("所有人近战、远射攻击 +10%（按力量）—— 等战斗重构"), {}, true));

		// --- 通商 ---
		Set.Add(MakeCard(TEXT("Card.Caravansaries"), TEXT("商队驿站"), ES::City,
			TEXT("每条从本城出发的商路 +2 金币（按该城城主智力）"),
			{ Eff(EE::TradeRouteGold, 2.0f, EA::Intelligence) }));
		Set.Add(MakeCard(TEXT("Card.MaritimeIndustries"), TEXT("海运业"), ES::Royal,
			TEXT("所有人水上移动力 +1（按力量）—— 等涉水"), {}, true));

		// --- 尚武 ---
		Set.Add(MakeCard(TEXT("Card.Maneuver"), TEXT("演习"), ES::Royal,
			TEXT("用突袭系武器的人移动力 +1（按力量）—— 等装备"), {}, true));

		// --- 丁役 ---
		Set.Add(MakeCard(TEXT("Card.ForcedLabor"), TEXT("强迫劳役"), ES::City,
			TEXT("城内建构筑神迹生产力 +15%（按该城城主智力）—— 等构筑神迹"), {}, true));
		Set.Add(MakeCard(TEXT("Card.Conscription"), TEXT("征兵制"), ES::Royal,
			TEXT("每人维护费 −1 金币（按力量）"),
			{ Eff(EE::UnitUpkeepReduction, 1.0f, EA::Strength) }));

		// --- 拓疆 ---
		Set.Add(MakeCard(TEXT("Card.LandSurveyors"), TEXT("土地测量员"), ES::City,
			TEXT("本城买地块便宜 20%（按该城城主智力）"),
			{ Eff(EE::TilePurchaseDiscountPercent, 20.0f, EA::Intelligence) }));
		Set.Add(MakeCard(TEXT("Card.Colonization"), TEXT("殖民"), ES::Royal,
			TEXT("新城建成后前 10 回合，城主加成翻倍（回合数按力量）"),
			{ Eff(EE::NewCityLordBonusDouble, 10.0f, EA::Strength) }));
		Set.Add(MakeCard(TEXT("Card.Limitanei"), TEXT("边防军"), ES::City,
			TEXT("城里有守军时每回合 +2 忠诚度（按该城城主力量）"),
			{ Eff(EE::GarrisonLoyalty, 2.0f, EA::Strength) }));

		return Set;
	}();
	return Cards;
}

const FGovernmentDef* FindGovernment(FName Id)
{
	static const TMap<FName, int32> Index = []()
	{
		TMap<FName, int32> Map;
		const TArray<FGovernmentDef>& All = GetGovernments();
		for (int32 i = 0; i < All.Num(); ++i)
		{
			Map.Add(All[i].Id, i);
		}
		return Map;
	}();

	const int32* Found = Index.Find(Id);
	return Found ? &GetGovernments()[*Found] : nullptr;
}

const FPolicyCardDef* FindCard(FName Id)
{
	static const TMap<FName, int32> Index = []()
	{
		TMap<FName, int32> Map;
		const TArray<FPolicyCardDef>& All = GetPolicyCards();
		for (int32 i = 0; i < All.Num(); ++i)
		{
			Map.Add(All[i].Id, i);
		}
		return Map;
	}();

	const int32* Found = Index.Find(Id);
	return Found ? &GetPolicyCards()[*Found] : nullptr;
}

} // namespace XWPolicy
