// Copyright Epic Games, Inc. All Rights Reserved.

#include "World/LandmarkTypes.h"

const TCHAR* GetLandmarkClassName(ELandmarkClass Class)
{
	switch (Class)
	{
	case ELandmarkClass::Bounty:     return TEXT("丰饶");
	case ELandmarkClass::Afterglow:  return TEXT("余辉");
	case ELandmarkClass::Revelation: return TEXT("启示");
	case ELandmarkClass::Sanctuary:  return TEXT("庇护");
	case ELandmarkClass::Calamity:   return TEXT("灾厄");
	default:                         return TEXT("未知");
	}
}

namespace XWLandmarks
{

using LC = ELandmarkClass;
using LS = ELandmarkSite;
using LR = ELandmarkReward;
using LE = ELandmarkEffect;
using EY = EYieldType;

const TArray<FLandmarkDef>& GetAll()
{
	// ⭐ 照 `docs/基地/1-规格/附表/神迹表.md` 逐条录入（2026-09-25 用户定稿）。
	// ⚠️ 顺序即下标，FTile::Landmark 存的就是它 —— 只能往后加，不能插在中间。
	static const TArray<FLandmarkDef> Table = []()
	{
		TArray<FLandmarkDef> Out;

		auto Add = [&Out](const TCHAR* Id, const TCHAR* Name, const TCHAR* Prototype,
			LC Class, int32 TileCount, LS Site, bool bWorkable, LR Reward,
			const TCHAR* EffectText) -> FLandmarkDef&
		{
			FLandmarkDef& Def = Out.AddDefaulted_GetRef();
			Def.Id = FName(Id);
			Def.DisplayName = Name;
			Def.Prototype = Prototype;
			Def.Class = Class;
			Def.TileCount = TileCount;
			Def.Site = Site;
			Def.bWorkable = bWorkable;
			Def.Reward = Reward;
			Def.bExtraReward = (Class == LC::Revelation);
			Def.EffectText = EffectText;
			return Def;
		};

		// ==================================================================
		// 丰饶（8）：可工作，每格约 5 点
		// ==================================================================
		{
			FLandmarkDef& D = Add(TEXT("NW.BoneReef"), TEXT("白骸礁"), TEXT("大堡礁"),
				LC::Bounty, 2, LS::Coast, true, LR::DoubleS, TEXT("学院大量相邻加成"));
			D.TileYields.Set(EY::Food, 3.0f); D.TileYields.Set(EY::Science, 2.0f);
			D.Effects = { LE::CampusAdjacency };
		}
		{
			FLandmarkDef& D = Add(TEXT("NW.RotMarsh"), TEXT("腐沃泽"), TEXT("潘塔纳尔湿地 + 火山口湖"),
				LC::Bounty, 4, LS::FlatGrassland, true, LR::SPlusTwoA, TEXT("移动 +1 · 防御 −2；淡水"));
			D.TileYields.Set(EY::Food, 3.0f); D.TileYields.Set(EY::Culture, 2.0f);
			D.Effects = { LE::MovePlusOne, LE::DefenseMinus2, LE::FreshWater };
		}
		{
			FLandmarkDef& D = Add(TEXT("NW.SaltBone"), TEXT("盐骨原"), TEXT("白沙漠 + 撒哈拉之眼"),
				LC::Bounty, 4, LS::FlatDesert, true, LR::DoubleS, TEXT("原子能时代起 锤 +1 · 科 +2"));
			D.TileYields.Set(EY::Gold, 3.0f); D.TileYields.Set(EY::Science, 1.0f); D.TileYields.Set(EY::Culture, 1.0f);
			D.Effects = { LE::AtomicEraBonus };
		}
		{
			FLandmarkDef& D = Add(TEXT("NW.WombHills"), TEXT("胎丘"), TEXT("巧克力山 + 伊卡-吉尔"),
				LC::Bounty, 4, LS::Hills, true, LR::SPlusTwoA, TEXT("移动 +1 · 防御 +3；相邻格建区域 +50% 生产力"));
			D.TileYields.Set(EY::Food, 1.0f); D.TileYields.Set(EY::Production, 3.0f); D.TileYields.Set(EY::Science, 1.0f);
			D.Effects = { LE::MovePlusOne, LE::DefensePlus3, LE::AdjacentDistrictProduction };
		}
		{
			FLandmarkDef& D = Add(TEXT("NW.ScaleSands"), TEXT("鳞砂"), TEXT("撒哈拉之眼 + 棉花堡"),
				LC::Bounty, 3, LS::Desert, true, LR::DoubleS, TEXT("商业中心大量相邻加成"));
			D.TileYields.Set(EY::Production, 2.0f); D.TileYields.Set(EY::Science, 2.0f); D.TileYields.Set(EY::Gold, 1.0f);
			D.Effects = { LE::CommercialAdjacency };
		}
		{
			FLandmarkDef& D = Add(TEXT("NW.ScoredVale"), TEXT("刻痕谷"), TEXT("戈布斯坦 + 棉花堡"),
				LC::Bounty, 3, LS::Hills, true, LR::SPlusTwoA, TEXT("移动 +1 · 防御 +3；剧院广场大量相邻加成"));
			D.TileYields.Set(EY::Culture, 3.0f); D.TileYields.Set(EY::Production, 1.0f); D.TileYields.Set(EY::Faith, 1.0f);
			D.Effects = { LE::MovePlusOne, LE::DefensePlus3, LE::TheaterAdjacency };
		}
		{
			FLandmarkDef& D = Add(TEXT("NW.TearLake"), TEXT("泪湖"), TEXT("玫瑰湖 + 帕依提提"),
				LC::Bounty, 2, LS::Lake, true, LR::DoubleS, TEXT("不提供淡水；所在城国际商路金币 +4"));
			D.TileYields.Set(EY::Culture, 2.0f); D.TileYields.Set(EY::Gold, 2.0f); D.TileYields.Set(EY::Production, 1.0f);
			D.Effects = { LE::NoFreshWater, LE::TradeRouteGold };
		}
		{
			FLandmarkDef& D = Add(TEXT("NW.RiftCliff"), TEXT("裂崖"), TEXT("多佛白崖"),
				LC::Bounty, 2, LS::WaterfrontLand, true, LR::SPlusTwoA, TEXT("相邻魅力 +4 · 不能放改良"));
			D.TileYields.Set(EY::Food, 2.0f); D.TileYields.Set(EY::Gold, 2.0f); D.TileYields.Set(EY::Culture, 1.0f);
			D.AdjacentAppeal = 4;
			D.Effects = { LE::NoImprovements };
		}

		// ==================================================================
		// 余辉（8）：不可通行，相邻每格 2 点，1 格的 3 点
		// ==================================================================
		{
			FLandmarkDef& D = Add(TEXT("NW.LoneEye"), TEXT("独眼岩"), TEXT("乌卢鲁"),
				LC::Afterglow, 1, LS::FlatDesertOrPlains, false, LR::DoubleS, TEXT("相邻魅力 +4"));
			D.AdjacentYields.Set(EY::Culture, 2.0f); D.AdjacentYields.Set(EY::Faith, 1.0f);
			D.AdjacentAppeal = 4;
		}
		{
			FLandmarkDef& D = Add(TEXT("NW.SpineMesa"), TEXT("脊台"), TEXT("罗赖马山"),
				LC::Afterglow, 4, LS::AnyLand, false, LR::SPlusTwoA, TEXT("—"));
			D.AdjacentYields.Set(EY::Faith, 1.0f); D.AdjacentYields.Set(EY::Science, 1.0f);
		}
		{
			FLandmarkDef& D = Add(TEXT("NW.CrownVale"), TEXT("冠谷"), TEXT("约塞米蒂 + 伊卡-吉尔"),
				LC::Afterglow, 2, LS::NearForest, false, LR::DoubleS, TEXT("淡水"));
			D.AdjacentYields.Set(EY::Food, 1.0f); D.AdjacentYields.Set(EY::Science, 1.0f);
			D.Effects = { LE::FreshWater };
		}
		{
			FLandmarkDef& D = Add(TEXT("NW.ThroatFjord"), TEXT("喉湾"), TEXT("米尔福德峡湾"),
				LC::Afterglow, 3, LS::CoastalLand, false, LR::SPlusTwoA, TEXT("—"));
			D.AdjacentYields.Set(EY::Culture, 1.0f); D.AdjacentYields.Set(EY::Gold, 1.0f);
		}
		{
			FLandmarkDef& D = Add(TEXT("NW.FingerArch"), TEXT("指拱"), TEXT("精致拱门"),
				LC::Afterglow, 1, LS::FlatDesert, false, LR::DoubleS, TEXT("—"));
			D.AdjacentYields.Set(EY::Faith, 2.0f); D.AdjacentYields.Set(EY::Gold, 1.0f);
		}
		{
			FLandmarkDef& D = Add(TEXT("NW.RibTower"), TEXT("肋塔"), TEXT("魔鬼塔 + 伊卡-吉尔"),
				LC::Afterglow, 1, LS::PlainsOrGrassland, false, LR::SPlusTwoA, TEXT("相邻格建区域 +50% 生产力"));
			D.AdjacentYields.Set(EY::Faith, 1.0f); D.AdjacentYields.Set(EY::Production, 2.0f);
			D.Effects = { LE::AdjacentDistrictProduction };
		}
		{
			FLandmarkDef& D = Add(TEXT("NW.BoneField"), TEXT("骨田"), TEXT("百内国家公园"),
				LC::Afterglow, 2, LS::AnyLand, false, LR::DoubleS, TEXT("相邻格地形产出翻倍"));
			D.Effects = { LE::DoubleAdjacentTerrain };
		}
		{
			FLandmarkDef& D = Add(TEXT("NW.GoldHusk"), TEXT("金骸城"), TEXT("帕依提提"),
				LC::Afterglow, 3, LS::Rainforest, false, LR::SPlusTwoA, TEXT("所在城国际商路金币 +4"));
			D.AdjacentYields.Set(EY::Gold, 2.0f);
			D.Effects = { LE::TradeRouteGold };
		}

		// ==================================================================
		// 启示（6）：不可通行，相邻每格 1 点，1 格的 2 点；奖励多一份
		// ==================================================================
		{
			FLandmarkDef& D = Add(TEXT("NW.HornPeak"), TEXT("独角峰"), TEXT("马特洪峰"),
				LC::Revelation, 1, LS::NearMountain, false, LR::DoubleS, TEXT("—"));
			D.AdjacentYields.Set(EY::Culture, 1.0f); D.AdjacentYields.Set(EY::Faith, 1.0f);
		}
		{
			FLandmarkDef& D = Add(TEXT("NW.SkySpine"), TEXT("天脊"), TEXT("珠穆朗玛峰"),
				LC::Revelation, 3, LS::Mountains, false, LR::SPlusTwoA, TEXT("—"));
			D.AdjacentYields.Set(EY::Faith, 1.0f);
		}
		{
			FLandmarkDef& D = Add(TEXT("NW.BrokenSteps"), TEXT("断阶"), TEXT("巨人堤"),
				LC::Revelation, 2, LS::CoastalLand, false, LR::DoubleS, TEXT("—"));
			D.AdjacentYields.Set(EY::Culture, 1.0f);
		}
		{
			FLandmarkDef& D = Add(TEXT("NW.NeedleWood"), TEXT("针林"), TEXT("贝马拉哈国家公园"),
				LC::Revelation, 1, LS::AnyLand, false, LR::SPlusTwoA, TEXT("—"));
			D.AdjacentYields.Set(EY::Culture, 1.0f); D.AdjacentYields.Set(EY::Science, 1.0f);
		}
		{
			FLandmarkDef& D = Add(TEXT("NW.PaintedRidge"), TEXT("彩脊"), TEXT("张掖丹霞"),
				LC::Revelation, 3, LS::Hills, false, LR::DoubleS, TEXT("—（原效果伟人点数本作已删，换成金币）"));
			D.AdjacentYields.Set(EY::Gold, 1.0f);
		}
		{
			FLandmarkDef& D = Add(TEXT("NW.TideScar"), TEXT("潮刻峡"), TEXT("吕瑟峡湾"),
				LC::Revelation, 3, LS::CoastalLand, false, LR::SPlusTwoA, TEXT("—"));
			D.AdjacentYields.Set(EY::Production, 1.0f);
		}

		// ==================================================================
		// 庇护（6）
		// ==================================================================
		{
			FLandmarkDef& D = Add(TEXT("NW.StillSea"), TEXT("静海"), TEXT("死海"),
				LC::Sanctuary, 2, LS::Lake, true, LR::DoubleS, TEXT("不提供淡水；相邻单位休整一回合满血"));
			D.TileYields.Set(EY::Culture, 2.0f); D.TileYields.Set(EY::Faith, 2.0f);
			D.Effects = { LE::NoFreshWater, LE::FullHealAdjacent };
		}
		{
			FLandmarkDef& D = Add(TEXT("NW.HiddenBay"), TEXT("藏舟湾"), TEXT("下龙湾"),
				LC::Sanctuary, 2, LS::Coast, true, LR::SPlusTwoA, TEXT("在此防御 +15"));
			D.TileYields.Set(EY::Food, 3.0f); D.TileYields.Set(EY::Production, 1.0f); D.TileYields.Set(EY::Culture, 1.0f);
			D.Effects = { LE::DefensePlus15 };
		}
		{
			FLandmarkDef& D = Add(TEXT("NW.SleepEyeLake"), TEXT("眠眼湖"), TEXT("火山口湖 + 死海"),
				LC::Sanctuary, 1, LS::Lake, true, LR::DoubleS, TEXT("淡水；相邻单位休整一回合满血"));
			D.TileYields.Set(EY::Faith, 4.0f); D.TileYields.Set(EY::Science, 2.0f);
			D.Effects = { LE::FreshWater, LE::FullHealAdjacent };
		}
		{
			FLandmarkDef& D = Add(TEXT("NW.WhiteTerrace"), TEXT("白阶泉"), TEXT("棉花堡"),
				LC::Sanctuary, 2, LS::AnyLand, false, LR::SPlusTwoA,
				TEXT("淡水；安宁度 +1、邻娱乐区再 +1；剧院广场 / 学院 / 商业中心大量相邻加成"));
			D.Effects = { LE::FreshWater, LE::Serenity, LE::TheaterAdjacency, LE::CampusAdjacency, LE::CommercialAdjacency };
		}
		{
			FLandmarkDef& D = Add(TEXT("NW.SpringOfReturn"), TEXT("回春泉"), TEXT("青春之泉"),
				LC::Sanctuary, 1, LS::AnyLand, true, LR::DoubleS, TEXT("淡水；到过的人在任意领土 +10 回复"));
			D.TileYields.Set(EY::Science, 3.0f); D.TileYields.Set(EY::Faith, 3.0f);
			D.Effects = { LE::FreshWater, LE::HealAnywhereOnVisit };
		}
		{
			FLandmarkDef& D = Add(TEXT("NW.DormantBasin"), TEXT("蛰盆"), TEXT("乌布苏盆地 + 下龙湾"),
				LC::Sanctuary, 4, LS::Flat, true, LR::SPlusTwoA, TEXT("移动 +1；在此防御 +15"));
			D.TileYields.Set(EY::Faith, 2.0f); D.TileYields.Set(EY::Food, 1.0f); D.TileYields.Set(EY::Production, 1.0f);
			D.Effects = { LE::MovePlusOne, LE::DefensePlus15 };
		}

		// ==================================================================
		// 灾厄（4）：相邻每格 3 点
		// ==================================================================
		{
			FLandmarkDef& D = Add(TEXT("NW.BurningThroat"), TEXT("灼喉"), TEXT("维苏威火山"),
				LC::Calamity, 1, LS::Volcano, false, LR::DoubleS, TEXT("活火山：喷发给相邻大量产出，但人口大量减少"));
			D.AdjacentYields.Set(EY::Production, 2.0f); D.AdjacentYields.Set(EY::Food, 1.0f);
			D.Effects = { LE::Eruption };
		}
		{
			FLandmarkDef& D = Add(TEXT("NW.SnowCrown"), TEXT("雪冠"), TEXT("乞力马扎罗山"),
				LC::Calamity, 1, LS::Volcano, false, LR::SPlusTwoA, TEXT("活火山：喷发给少量产出，极高几率损坏建筑与区域"));
			D.AdjacentYields.Set(EY::Food, 2.0f); D.AdjacentYields.Set(EY::Production, 1.0f);
			D.Effects = { LE::Eruption };
		}
		{
			FLandmarkDef& D = Add(TEXT("NW.EmberEye"), TEXT("烬眼"), TEXT("艾雅法拉火山"),
				LC::Calamity, 2, LS::Volcano, false, LR::DoubleS, TEXT("活火山：不常喷发，喷发给中量产出、损坏几率最大"));
			D.AdjacentYields.Set(EY::Culture, 1.0f); D.AdjacentYields.Set(EY::Food, 1.0f); D.AdjacentYields.Set(EY::Production, 1.0f);
			D.Effects = { LE::Eruption };
		}
		{
			FLandmarkDef& D = Add(TEXT("NW.MawAbyss"), TEXT("吞舟渊"), TEXT("百慕大三角区"),
				LC::Calamity, 3, LS::Ocean, false, LR::SPlusTwoA, TEXT("进入的人被卷到远处海域"));
			D.AdjacentYields.Set(EY::Science, 2.0f); D.AdjacentYields.Set(EY::Food, 1.0f);
			D.Effects = { LE::SweepAway };
		}

		// ⭐ 本作所有神迹格都不能放改良 / 区域（civilopedia 通用规则）；
		//    多佛白崖那条「不能放改良」在这里是全体共性，不单独判。
		return Out;
	}();

	return Table;
}

const FLandmarkDef* Find(FLandmarkId Id)
{
	const TArray<FLandmarkDef>& All = GetAll();
	return All.IsValidIndex(Id.AsInt()) ? &All[Id.AsInt()] : nullptr;
}

const FLandmarkDef* Find(FName Id)
{
	const FLandmarkId Found = FindId(Id);
	return Found.IsValid() ? Find(Found) : nullptr;
}

FLandmarkId FindId(FName Id)
{
	const TArray<FLandmarkDef>& All = GetAll();
	for (int32 i = 0; i < All.Num(); ++i)
	{
		if (All[i].Id == Id)
		{
			return FLandmarkId(static_cast<int16>(i));
		}
	}
	return FLandmarkId();
}

}
