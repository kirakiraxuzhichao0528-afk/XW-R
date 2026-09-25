// Copyright Epic Games, Inc. All Rights Reserved.

#include "Progress/ProgressTree.h"
#include "Progress/CivilizationProgress.h"

/**
 * ============================================================================
 * 星位图 · 远古（2026-09-26，ER-6-3）
 * ============================================================================
 *
 * 内容照 `docs/基地/1-规格/附表/星位图-远古.md`：根 1 · 知识 11 · 社会 7 · 非凡 4。
 * 旧的 41 个节点（科技 22 / 市政 10 / 神学 9）整个删除，后面时代按星位图再做。
 *
 * 【内部 id】能对上文明6 的沿用原来的 id，只改显示名（例：Tech.Pottery → 制陶）；
 *          文明6 没有的（根、非凡四个）新起 id。
 *
 * 【解锁条目里还没有系统接住的】建筑（除王庭、旧日方尖碑）、项目、构筑神迹、
 *   装备图纸、大部分能力、政体「部族」与新政令 —— 先写进数据，对应系统落地时自然生效
 *   （步骤见 `3-计划/时代推进.md` ER-6）。
 *
 * 【尤里卡 / 鼓舞】沿用旧节点上已有的几条，没按星位图重核。
 * ============================================================================
 */

namespace XWProgress
{

FName GetRootNodeId()
{
	static const FName Root(TEXT("Root.PrimalWorship"));
	return Root;
}

const FProgressTreeSet& GetPlaceholderTrees()
{
	static const FProgressTreeSet Trees = []()
	{
		FProgressTreeSet Set;

		auto Make = [](EProgressTree Tree, const TCHAR* Id, const TCHAR* Name,
			float Cost, std::initializer_list<const TCHAR*> Prereqs)
		{
			FProgressNode Node;
			Node.Id = Id;
			Node.DisplayName = Name;
			Node.Tree = Tree;
			Node.Cost = Cost;
			Node.Era = 0;   // 全部是远古
			for (const TCHAR* Prereq : Prereqs)
			{
				Node.Prerequisites.Add(FName(Prereq));
			}
			return Node;
		};

		auto Boost = [](EBoostConditionType Type, const TCHAR* Target, int32 Count)
		{
			FBoostTrigger Trigger;
			Trigger.Type = Type;
			Trigger.TargetId = Target ? FName(Target) : NAME_None;
			Trigger.Count = Count;
			return Trigger;
		};

		using ET = EProgressTree;
		using EU = EUnlockType;
		using EB = EBoostConditionType;

		const TCHAR* Root = TEXT("Root.PrimalWorship");

		// ==================================================================
		// 根
		// ==================================================================
		{
			// 开局点亮（`FEntityRegistry::AddCivilization`），花费 0。
			// 挂在非凡树上：它是「和神的沟通」的起点。
			FProgressNode N = Make(ET::Extraordinary, Root, TEXT("原始崇拜"), 0.0f, {});
			N.Unlocks.Add({ EU::Project, TEXT("Sacrifice") });          // 祭祀：市中心，要旧日方尖碑，信仰换神性
			Set.AddNode(N);
		}

		// ==================================================================
		// 知识（燃料：科技值）
		// ==================================================================
		{
			FProgressNode N = Make(ET::Technology, TEXT("Tech.Mining"), TEXT("矿业"), 25.0f, { Root });
			N.Unlocks.Add({ EU::Improvement, TEXT("Mine") });
			N.Unlocks.Add({ EU::Improvement, TEXT("Quarry") });
			N.Unlocks.Add({ EU::Other, TEXT("ClearWoods") });           // 砍伐树林
			N.Unlocks.Add({ EU::Other, TEXT("HarvestCopper") });        // 收获铜
			N.Boost = Boost(EB::ImproveTiles, nullptr, 1);
			Set.AddNode(N);
		}
		{
			FProgressNode N = Make(ET::Technology, TEXT("Tech.AnimalHusbandry"), TEXT("放牧"), 25.0f, { Root });
			N.Unlocks.Add({ EU::Improvement, TEXT("Pasture") });
			N.Unlocks.Add({ EU::Improvement, TEXT("Camp") });
			N.Unlocks.Add({ EU::Equipment, TEXT("LeatherArmor") });     // 皮甲
			// 资源显示：马（写在资源定义上，见 ResourceContent）
			Set.AddNode(N);
		}
		{
			FProgressNode N = Make(ET::Technology, TEXT("Tech.Pottery"), TEXT("制陶"), 25.0f, { Root });
			N.Unlocks.Add({ EU::Building, TEXT("Granary") });
			N.Unlocks.Add({ EU::Wonder, TEXT("GreatBath") });           // 洗礼池
			N.Unlocks.Add({ EU::Other, TEXT("HarvestFarmBonus") });     // 收获农场上的加成资源
			Set.AddNode(N);
		}
		{
			FProgressNode N = Make(ET::Technology, TEXT("Tech.Sailing"), TEXT("航海"), 50.0f, { Root });
			N.Unlocks.Add({ EU::Improvement, TEXT("FishingBoats") });
			N.Unlocks.Add({ EU::Other, TEXT("CoastalWading") });        // 近海涉水：离最近陆地 ≤ 3 格，水上移动力 1
			Set.AddNode(N);
		}
		{
			FProgressNode N = Make(ET::Technology, TEXT("Tech.Astrology"), TEXT("占卜"), 50.0f, { Root });
			N.Unlocks.Add({ EU::District, TEXT("HolySite") });
			N.Unlocks.Add({ EU::Building, TEXT("Shrine") });            // 祭坛
			N.Unlocks.Add({ EU::Wonder, TEXT("Stonehenge") });          // 巨石阵
			N.Unlocks.Add({ EU::Equipment, TEXT("ManaCrystal") });      // 魔力水晶
			Set.AddNode(N);
		}
		{
			FProgressNode N = Make(ET::Technology, TEXT("Tech.Irrigation"), TEXT("灌溉"), 50.0f,
				{ TEXT("Tech.Pottery") });
			N.Unlocks.Add({ EU::Improvement, TEXT("Plantation") });
			N.Unlocks.Add({ EU::Wonder, TEXT("HangingGardens") });      // 悬圃
			N.Unlocks.Add({ EU::Other, TEXT("DrainMarsh") });           // 清理沼泽
			N.Unlocks.Add({ EU::Equipment, TEXT("ClothArmor") });       // 布甲
			Set.AddNode(N);
		}
		{
			FProgressNode N = Make(ET::Technology, TEXT("Tech.Writing"), TEXT("铭文"), 50.0f,
				{ TEXT("Tech.Pottery") });
			N.Unlocks.Add({ EU::District, TEXT("Campus") });
			N.Unlocks.Add({ EU::Building, TEXT("Library") });
			N.Unlocks.Add({ EU::Wonder, TEXT("Etemenanki") });          // 通天塔
			N.Unlocks.Add({ EU::Equipment, TEXT("Spellbook") });        // 魔法书
			N.Unlocks.Add({ EU::Project, TEXT("SkillResearch") });      // 术式研究（远古只抽 D 级）
			N.Boost = Boost(EB::MeetCivilizations, nullptr, 1);
			Set.AddNode(N);
		}
		{
			FProgressNode N = Make(ET::Technology, TEXT("Tech.Archery"), TEXT("弓术"), 50.0f,
				{ TEXT("Tech.AnimalHusbandry") });
			N.Unlocks.Add({ EU::Wonder, TEXT("TempleOfArtemis") });     // 月狩祠
			N.Unlocks.Add({ EU::Equipment, TEXT("Bow") });              // 弓
			Set.AddNode(N);
		}
		{
			FProgressNode N = Make(ET::Technology, TEXT("Tech.TheWheel"), TEXT("造车"), 80.0f,
				{ TEXT("Tech.Mining") });
			N.Unlocks.Add({ EU::Building, TEXT("WaterMill") });         // 水磨
			N.Unlocks.Add({ EU::Other, TEXT("FlatlandDash") });         // 平地疾行
			Set.AddNode(N);
		}
		{
			FProgressNode N = Make(ET::Technology, TEXT("Tech.Masonry"), TEXT("垒石"), 80.0f,
				{ TEXT("Tech.Mining") });
			N.Unlocks.Add({ EU::Building, TEXT("AncientWalls") });      // 夯土垣
			N.Unlocks.Add({ EU::Wonder, TEXT("Pyramids") });            // 巨陵
			N.Unlocks.Add({ EU::Other, TEXT("HarvestStone") });         // 收获石材
			N.Unlocks.Add({ EU::Other, TEXT("Siege") });                // 攻城：忽视城墙减伤 20 个百分点
			N.Unlocks.Add({ EU::Equipment, TEXT("HeavyShield") });      // 重盾
			Set.AddNode(N);
		}
		{
			FProgressNode N = Make(ET::Technology, TEXT("Tech.BronzeWorking"), TEXT("冶铜"), 80.0f,
				{ TEXT("Tech.Mining") });
			N.Unlocks.Add({ EU::District, TEXT("Encampment") });        // 英灵场
			N.Unlocks.Add({ EU::Building, TEXT("Barracks") });          // 砺兵台
			N.Unlocks.Add({ EU::Other, TEXT("ClearRainforest") });      // 砍伐雨林
			N.Unlocks.Add({ EU::Equipment, TEXT("Handaxe") });          // 手斧
			N.Unlocks.Add({ EU::Equipment, TEXT("Spear") });            // 矛
			// 资源显示：铁（写在资源定义上，见 ResourceContent）
			Set.AddNode(N);
		}

		// ==================================================================
		// 社会（燃料：文化值）
		// ==================================================================
		{
			FProgressNode N = Make(ET::Civic, TEXT("Civic.CodeOfLaws"), TEXT("律令"), 20.0f, { Root });
			N.Unlocks.Add({ EU::Government, TEXT("Gov.Tribe") });       // 部族（等级 0，第一个政体）
			// ⚠️ 过渡：部族在 ER-6-4 才落地；在那之前由律令解锁旧的酋邦，
			//    让「律令之后能建第二座城」照旧成立（无冠不能建城）。ER-6-4 删掉这一行。
			N.Unlocks.Add({ EU::Government, TEXT("Gov.Chiefdom") });
			N.Unlocks.Add({ EU::Other, TEXT("CityLords") });            // 设立城主
			N.Unlocks.Add({ EU::Other, TEXT("FoundMoreCities") });      // 允许建第二座城
			N.Unlocks.Add({ EU::PolicyCard, TEXT("Card.GodKing") });    // 天赋王权
			N.Unlocks.Add({ EU::PolicyCard, TEXT("Card.UrbanPlanning") });
			N.Unlocks.Add({ EU::PolicyCard, TEXT("Card.Discipline") }); // 纪律
			N.Unlocks.Add({ EU::PolicyCard, TEXT("Card.Survey") });     // 调查
			Set.AddNode(N);
		}
		{
			FProgressNode N = Make(ET::Civic, TEXT("Civic.Craftsmanship"), TEXT("百工"), 40.0f,
				{ TEXT("Civic.CodeOfLaws") });
			N.Unlocks.Add({ EU::PolicyCard, TEXT("Card.Ilkum") });      // 徭役
			N.Unlocks.Add({ EU::PolicyCard, TEXT("Card.Agoge") });      // 斯巴达教育
			N.Boost = Boost(EB::ImproveTiles, nullptr, 3);
			Set.AddNode(N);
		}
		{
			FProgressNode N = Make(ET::Civic, TEXT("Civic.ForeignTrade"), TEXT("通商"), 40.0f,
				{ TEXT("Civic.CodeOfLaws") });
			N.Unlocks.Add({ EU::Other, TEXT("TradeRoute") });           // 跑商
			N.Unlocks.Add({ EU::PolicyCard, TEXT("Card.Caravansaries") });
			N.Unlocks.Add({ EU::PolicyCard, TEXT("Card.MaritimeIndustries") }); // 海运业
			N.Boost = Boost(EB::MeetCivilizations, nullptr, 1);
			Set.AddNode(N);
		}
		{
			FProgressNode N = Make(ET::Civic, TEXT("Civic.MilitaryTradition"), TEXT("尚武"), 50.0f,
				{ TEXT("Civic.Craftsmanship") });
			N.Unlocks.Add({ EU::Other, TEXT("FlankingSupport") });      // 夹击与支援加成
			N.Unlocks.Add({ EU::PolicyCard, TEXT("Card.Maneuver") });   // 演习
			N.Unlocks.Add({ EU::Equipment, TEXT("Dagger") });           // 匕首
			Set.AddNode(N);
		}
		{
			FProgressNode N = Make(ET::Civic, TEXT("Civic.Mysticism"), TEXT("秘传"), 50.0f,
				{ TEXT("Civic.ForeignTrade") });
			N.Unlocks.Add({ EU::District, TEXT("Preserve") });
			N.Unlocks.Add({ EU::Building, TEXT("Grove") });             // 古林
			N.Unlocks.Add({ EU::Wonder, TEXT("Oracle") });              // 占星台
			N.Unlocks.Add({ EU::Other, TEXT("Missionary") });           // 传教
			N.Boost = Boost(EB::BuildDistricts, TEXT("HolySite"), 1);
			Set.AddNode(N);
		}
		{
			FProgressNode N = Make(ET::Civic, TEXT("Civic.StateWorkforce"), TEXT("丁役"), 70.0f,
				{ TEXT("Civic.Craftsmanship") });
			N.Unlocks.Add({ EU::District, TEXT("GovernmentPlaza") });
			N.Unlocks.Add({ EU::PolicyCard, TEXT("Card.ForcedLabor") }); // 强迫劳役
			N.Unlocks.Add({ EU::PolicyCard, TEXT("Card.Conscription") }); // 征兵制
			N.Boost = Boost(EB::BuildDistricts, nullptr, 3);
			Set.AddNode(N);
		}
		{
			FProgressNode N = Make(ET::Civic, TEXT("Civic.EarlyEmpire"), TEXT("拓疆"), 70.0f,
				{ TEXT("Civic.ForeignTrade") });
			N.Unlocks.Add({ EU::Other, TEXT("BorderControl") });        // 加固边境、开放边界（外交挂起 H-113）
			N.Unlocks.Add({ EU::PolicyCard, TEXT("Card.LandSurveyors") }); // 土地测量员
			N.Unlocks.Add({ EU::PolicyCard, TEXT("Card.Colonization") });  // 殖民
			N.Unlocks.Add({ EU::PolicyCard, TEXT("Card.Limitanei") });  // 边防军
			Set.AddNode(N);
		}

		// ==================================================================
		// 非凡（燃料：神性，感受不消耗）—— 花费是占位
		// ==================================================================
		{
			FProgressNode N = Make(ET::Extraordinary, TEXT("Extra.Conversion"), TEXT("皈依神谕"), 25.0f,
				{ Root, TEXT("Tech.Astrology") });
			N.Unlocks.Add({ EU::Other, TEXT("ConvertFaithless") });     // 祭坛把无信仰者转成信徒（专家 6 回合）
			Set.AddNode(N);
		}
		{
			FProgressNode N = Make(ET::Extraordinary, TEXT("Extra.Covenant"), TEXT("契约神谕"), 25.0f,
				{ Root });
			N.Unlocks.Add({ EU::Other, TEXT("PantheonTier1") });        // 万神殿信条第 1 层
			Set.AddNode(N);
		}
		{
			FProgressNode N = Make(ET::Extraordinary, TEXT("Extra.HiddenOracle"), TEXT("秘藏神谕"), 40.0f,
				{ Root, TEXT("Tech.Astrology") });
			N.Unlocks.Add({ EU::Project, TEXT("HiddenOracle") });       // 圣地项目：信仰换一卷秘藏神谕
			Set.AddNode(N);
		}
		{
			FProgressNode N = Make(ET::Extraordinary, TEXT("Extra.Revelation"), TEXT("天启神谕"), 80.0f,
				{ TEXT("Extra.HiddenOracle") });
			N.Unlocks.Add({ EU::SequenceRank, TEXT("LowExtraordinary") }); // 初阶：序列配方 + 祭坛晋升
			N.Unlocks.Add({ EU::Other, TEXT("GiftedSkillChoice") });    // 神赐术式六选一
			Set.AddNode(N);
		}

		Set.RebuildIndex();
		return Set;
	}();

	return Trees;
}

bool IsAvailableFromStart(EUnlockType Type, FName Id)
{
	// ⭐ 开局清单（2026-09-26，星位图-远古）。文明6 开局无前置能造的只有纪念碑，
	//    本作换成旧日方尖碑；市中心与王庭建城自动得到；农场不要任何科技。
	switch (Type)
	{
	case EUnlockType::District:
		return Id == TEXT("CityCenter");
	case EUnlockType::Building:
		return Id == TEXT("Palace") || Id == TEXT("Monument");
	case EUnlockType::Improvement:
		return Id == TEXT("Farm");
	default:
		return false;
	}
}

} // namespace XWProgress
