// Copyright Epic Games, Inc. All Rights Reserved.

#include "World/Loyalty.h"
#include "World/Creeds.h"
#include "World/Diplomacy.h"
#include "World/Governor.h"

#include "Entity/CityRegistry.h"
#include "Entity/DistrictRegistry.h"
#include "Entity/EntityRegistry.h"
#include "World/DivinityFlow.h"
#include "World/Items.h"
#include "World/Network.h"
#include "World/Serenity.h"
#include "World/XWWorld.h"
#include "Core/XWText.h"

const TCHAR* GetLoyaltyPressureName(ELoyaltyPressure Pressure)
{
	switch (Pressure)
	{
	case ELoyaltyPressure::CitizenPressure: return XWText::Ptr(TEXT("Enum.ELoyaltyPressure.CitizenPressure"));
	case ELoyaltyPressure::Serenity:        return XWText::Ptr(TEXT("Enum.ELoyaltyPressure.Serenity"));
	case ELoyaltyPressure::Governor:        return XWText::Ptr(TEXT("Enum.ELoyaltyPressure.Governor"));
	case ELoyaltyPressure::FaithBalance:    return XWText::Ptr(TEXT("Enum.ELoyaltyPressure.FaithBalance"));
	case ELoyaltyPressure::Buildings:       return XWText::Ptr(TEXT("Enum.ELoyaltyPressure.Buildings"));
	case ELoyaltyPressure::Governance:      return XWText::Ptr(TEXT("Enum.ELoyaltyPressure.Governance"));
	case ELoyaltyPressure::Creeds:          return XWText::Ptr(TEXT("Enum.ELoyaltyPressure.Creeds"));
	case ELoyaltyPressure::WarWeariness:    return XWText::Ptr(TEXT("Enum.ELoyaltyPressure.WarWeariness"));
	default:                                return XWText::Ptr(TEXT("Enum.ELoyaltyPressure.Default"));
	}
}

/** 英文 Id（日语版 T-1a）：数据表、JSON 里认这个；显示名用 GetLoyaltyPressureName */
const TCHAR* GetLoyaltyPressureId(ELoyaltyPressure Value)
{
	switch (Value)
	{
	case ELoyaltyPressure::CitizenPressure: return TEXT("CitizenPressure");
	case ELoyaltyPressure::Serenity: return TEXT("Serenity");
	case ELoyaltyPressure::Governor: return TEXT("Governor");
	case ELoyaltyPressure::FaithBalance: return TEXT("FaithBalance");
	case ELoyaltyPressure::Buildings: return TEXT("Buildings");
	case ELoyaltyPressure::Governance: return TEXT("Governance");
	case ELoyaltyPressure::Creeds: return TEXT("Creeds");
	case ELoyaltyPressure::WarWeariness: return TEXT("WarWeariness");
	default: return TEXT("?");
	}
}


const TCHAR* GetLoyaltyLevelId(ELoyaltyLevel Level)
{
	switch (Level)
	{
	case ELoyaltyLevel::Loyal:    return TEXT("Loyal");
	case ELoyaltyLevel::Wavering: return TEXT("Wavering");
	case ELoyaltyLevel::Disloyal: return TEXT("Disloyal");
	case ELoyaltyLevel::Unrest:   return TEXT("Unrest");
	default:                      return TEXT("Unknown");
	}
}

const TCHAR* GetLoyaltyLevelName(ELoyaltyLevel Level)
{
	switch (Level)
	{
	case ELoyaltyLevel::Loyal:    return XWText::Ptr(TEXT("Enum.ELoyaltyLevel.Loyal"));
	case ELoyaltyLevel::Wavering: return XWText::Ptr(TEXT("Enum.ELoyaltyLevel.Wavering"));
	case ELoyaltyLevel::Disloyal: return XWText::Ptr(TEXT("Enum.ELoyaltyLevel.Disloyal"));
	case ELoyaltyLevel::Unrest:   return XWText::Ptr(TEXT("Enum.ELoyaltyLevel.Unrest"));
	default:                      return XWText::Ptr(TEXT("Enum.ELoyaltyLevel.Default"));
	}
}

ELoyaltyLevel GetLoyaltyLevel(float Loyalty)
{
	// ⭐ 区间照文明6（风云变幻）：76~100 / 51~75 / 26~50 / 1~25
	if (Loyalty >= 76.0f) { return ELoyaltyLevel::Loyal;    }
	if (Loyalty >= 51.0f) { return ELoyaltyLevel::Wavering; }
	if (Loyalty >= 26.0f) { return ELoyaltyLevel::Disloyal; }
	return ELoyaltyLevel::Unrest;
}

FLoyaltyEffect GetLoyaltyEffect(ELoyaltyLevel Level)
{
	// ⭐⭐ 文明6 原值。⚠️ 与安宁度不同：这四档扣的是**所有产出**，
	//    ⭐ 而且失序是 **−100%** —— 城市完全瘫痪。
	FLoyaltyEffect Effect;
	switch (Level)
	{
	case ELoyaltyLevel::Loyal:
		break;                                  // 无惩罚
	case ELoyaltyLevel::Wavering:
		Effect.YieldMultiplier = 0.75f;
		Effect.GrowthMultiplier = 0.75f;
		break;
	case ELoyaltyLevel::Disloyal:
		Effect.YieldMultiplier = 0.50f;
		Effect.GrowthMultiplier = 0.25f;
		break;
	case ELoyaltyLevel::Unrest:
		Effect.YieldMultiplier = 0.0f;          // ⚠️⚠️ 完全瘫痪
		Effect.GrowthMultiplier = 0.0f;
		break;
	default:
		break;
	}
	return Effect;
}


namespace XWLoyalty
{

/**
 * 这座城现在有没有人能当守军（驻军守城用；规格 07 城市攻防的候选规则）。
 * 远古时期城里的人都算；进入古典以后只算非凡者。
 */
static bool HasDefender(const FCity& City, const FXWWorld& World)
{
	const FCivilization* Civ = World.GetEntities().FindCivilization(City.Civilization);
	const bool bAncient = !Civ || Civ->Progress.Era <= 0;

	for (FPersonHandle Citizen : City.Citizens)
	{
		const FPerson* Person = World.GetEntities().FindPerson(Citizen);
		if (!Person) { continue; }
		if (bAncient || Person->Rank != ESequenceRank::Mortal) { return true; }
	}
	return false;
}

/**
 * 公民压力（文明6 的做法：邻近城市的人口 ÷ 距离）：返回净压（本国一边减外国），
 * 本国这一边（本城自己 + 本国邻城）写进 OutOwn，外国各自的压力写进 OutForeign。旧忠诚度与 1e-2a 的邻国吸引共用
 */
static float ComputeCitizenPressure(FCityHandle CityHandle, const FCity& CityRef, const FXWWorld& World,
	float& OutOwn, TMap<FCivilizationHandle, float>& OutForeign)
{
	const FCity* City = &CityRef;
	const FLoyaltyParams& Params = World.LoyaltyParams;
	// ⭐⭐ **这座城自己的人口，先给自己一份正压**。
	//
	// ⚠️⚠️ 漏了这一条会出大事，而且症状极具误导性：
	//    只算"别的城"的话，一座**孤城**的公民压力恒为 0。
	//    ⚠️⚠️ 2026-09-21 把其余八条压力源全删之后，这一条是**唯一的来源** ——
	//       少了自身那一份，孤城的净压力就恒为 0，永远不动。
	//
	//    ⭐ 第一次跑长跑时就是这样：两个 300 回合的耐久测试
	//       突然报"城市消失了"，看起来像忠诚度系统失控，
	//       其实是**少了唯一的正压来源**。
	//
	// ⭐ 文明6 也是这样：一座城首先忠于**它自己的人**。
	float Total = Params.CitizenPressureScale * (float)City->GetPopulation();
	OutOwn = Total;

	TArray<FCityHandle> AllCities;
	World.GetCities().GetAllCities(AllCities);

	// ⚠️ 按注册表槽位顺序 —— 确定性（OutForeign 的键）

	for (FCityHandle Other : AllCities)
	{
		if (Other == CityHandle) { continue; }

		const FCity* OtherCity = World.GetCities().Find(Other);
		if (!OtherCity) { continue; }

		const int32 Distance = World.GetGrid().GetDistance(
			City->CenterTile, OtherCity->CenterTile);
		if (Distance <= 0 || Distance > Params.CitizenPressureRange) { continue; }

		const float Magnitude = Params.CitizenPressureScale
			* (float)OtherCity->GetPopulation() / (float)Distance;

		if (OtherCity->Civilization == City->Civilization)
		{
			Total += Magnitude;
			OutOwn += Magnitude;
		}
		else
		{
			Total -= Magnitude;
			OutForeign.FindOrAdd(OtherCity->Civilization) += Magnitude;
		}
	}

	return Total;
}

/** 本国对一座城的照料，每回合几点（旧忠诚度的四条来源；1e-2a 换算成认同时共用） */
struct FCityCare
{
	float Buildings = 0.0f;
	float Governance = 0.0f;
	float Creeds = 0.0f;
	float WarWeariness = 0.0f;
};

static FCityCare ComputeCityCare(FCityHandle CityHandle, const FCity& City, const FXWWorld& World)
{
	FCityCare Care;
	// 建筑（2026-09-26）：旧日方尖碑每回合 +1
	Care.Buildings = World.GetDistricts().GetCityBuildingLoyalty(CityHandle);
	// 政体与政令（2026-09-26）：头人「本城 +1」、驻军守城「有守军 +2」，都按城主缩放
	Care.Governance = XWGovernor::SumCityEffect(CityHandle, EPolicyEffectType::CityLoyalty, World)
		+ (HasDefender(City, World)
			? XWGovernor::SumCityEffect(CityHandle, EPolicyEffectType::GarrisonLoyalty, World)
			: 0.0f);
	// 万神殿信条（ER-6-11f b2）：黄衣之下每城每回合 +
	Care.Creeds = XWCreeds::GetEffect(World, City.Civilization, TEXT("CityLoyalty"));
	// 厌战（外交 w2）：本文明宣了战，每座城每回合扣
	Care.WarWeariness = XWDiplomacy::GetWearinessLoyalty(World, City.Civilization);
	return Care;
}

FLoyaltyBreakdown Compute(FCityHandle CityHandle, const FXWWorld& World)
{
	FLoyaltyBreakdown Out;

	const FCity* City = World.GetCities().Find(CityHandle);
	if (!City)
	{
		return Out;
	}

	const FLoyaltyParams& Params = World.LoyaltyParams;

	// --- ⭐ 公民压力（文明6 的做法：邻近城市的人口 ÷ 距离）---
	//
	// ⭐ 本国的城给正压（人心向着自己人），外国的城给负压。
	// ⚠️ 顺便记下**施压最大的那个外国** —— 叛离时城归它。
	{
		TMap<FCivilizationHandle, float> ForeignPressure;
		float OwnPressure = 0.0f;
		const float Total = ComputeCitizenPressure(CityHandle, *City, World, OwnPressure, ForeignPressure);

		Out.Contributions[(int32)ELoyaltyPressure::CitizenPressure] = Total;

		// ⚠️ 遍历 TMap 取最大值时要**定序** —— 否则同分时归属会抖
		TArray<FCivilizationHandle> Pressers;
		ForeignPressure.GetKeys(Pressers);
		Pressers.Sort([](FCivilizationHandle A, FCivilizationHandle B)
			{ return A.Index < B.Index; });

		for (FCivilizationHandle Presser : Pressers)
		{
			const float Value = ForeignPressure[Presser];
			if (Value > Out.StrongestForeignPressure)
			{
				Out.StrongestForeignPressure = Value;
				Out.StrongestForeignPresser = Presser;
			}
		}
	}

	// --- ⭐⭐ 安宁度压力（旧 H-98）---
	//
	//   ⭐ 文明6 原值（风云变幻）。⚠️ 只有五档有值 —— 骚动 / 疯乱不比惶惑扣得多。
	{
		float Value = 0.0f;
		switch (XWSerenity::ComputeCityMorale(CityHandle, World).Level)   // 民心分档（1e-1；忠诚度 1e-2 整个换掉）
		{
		case ESerenityLevel::Peace:   Value = +6.0f; break;
		case ESerenityLevel::Serene:  Value = +3.0f; break;
		case ESerenityLevel::Calm:    Value =  0.0f; break;
		case ESerenityLevel::Uneasy:  Value = -3.0f; break;
		default:                      Value = -6.0f; break;   // 惶惑 / 骚动 / 疯乱
		}
		Out.Contributions[(int32)ELoyaltyPressure::Serenity] = Value;
	}

	// --- ⭐⭐ 城主（Q-064）---
	//
	//   ⚠️ 文明6 的 +8 贵在「总督只有几个」，⭐ 而本作**每座城都有城主** ——
	//      ⏳ 所以这个数多半要重标，现在先照原值。
	//   ⏳ 空缺的**额外惩罚**用户定了要有，⚠️ 数值未定 —— 现在只是不给那 +8。
	{
		const bool bHasGovernor = XWGovernor::IsGovernorPresent(CityHandle, World);   // 出城的城主不算（主角例外，C-1b）

		Out.Contributions[(int32)ELoyaltyPressure::Governor] =
			bHasGovernor ? Params.GovernorLoyalty : 0.0f;
	}

	// --- ⭐⭐ 信仰压力：城里信别的神的人（旧 H-97）---
	//
	//   ⚠️ 2026-09-23：文明级次信仰已删，但**这一条不受影响** ——
	//      ⭐ 它从头到尾只读 `FPerson::MainGod`，数的是**城里的人各信哪位神**。
	//      ⭐⭐ 那些人靠**移民与征服**进来（野人在外被呓语转化，再排队入城）。
	//
	//   ⚠️⚠️ 比的是**单个**别的神，**不是总和**（用户 2026-09-21 定）：
	//      ⭐ 11 人里 5 主 / 4 次 / 2 次 —— 副加起来 6 > 5，但**单个都小于 5**，
	//      ⭐⭐ 所以**不算失衡**。语义是「**主信仰只要还是最大的那一股，就还稳得住**」。
	//
	//   ⚠️ **无信仰的人是中立的**（用户定）—— 既不进 P 也不进任何 Qi。
	{
		const FCivilization* Civ = World.GetEntities().FindCivilization(City->Civilization);
		if (Civ)
		{
			int32 Primary = 0;                      // P
			TMap<FGodHandle, int32> Others;         // Qi —— 信别的神的人，⚠️ 无上限

			for (FPersonHandle Citizen : City->Citizens)   // ⚠️ 数组序 —— 确定性
			{
				const FPerson* Person = World.GetEntities().FindPerson(Citizen);
				if (!Person || !Person->MainGod.IsSet()) { continue; }   // ⭐ 无信仰 = 中立

				if (Person->MainGod == Civ->PrimaryGod) { ++Primary; }
				else { ++Others.FindOrAdd(Person->MainGod); }
			}

			// ⚠️ 取**最大的那一股**，不是它们的和
			int32 LargestOther = 0;
			for (const TPair<FGodHandle, int32>& Pair : Others)
			{
				LargestOther = FMath::Max(LargestOther, Pair.Value);
			}

			const int32 Lead = Primary - LargestOther;

			float Value = 0.0f;
			if (Lead >= 5)      { Value = +6.0f; }
			else if (Lead >= 3) { Value = +3.0f; }
			else if (Lead >= 1) { Value =  0.0f; }
			else if (Lead == 0) { Value = -3.0f; }
			else                { Value = -6.0f; }   // ⚠️ 别的神反超

			Out.Contributions[(int32)ELoyaltyPressure::FaithBalance] = Value;
		}
	}

	// --- 本国的照料：建筑、政令、信条、厌战（与 1e-2a 的认同换算共用）---
	const FCityCare Care = ComputeCityCare(CityHandle, *City, World);
	Out.Contributions[(int32)ELoyaltyPressure::Buildings] = Care.Buildings;
	Out.Contributions[(int32)ELoyaltyPressure::Governance] = Care.Governance;
	Out.Contributions[(int32)ELoyaltyPressure::Creeds] = Care.Creeds;
	Out.Contributions[(int32)ELoyaltyPressure::WarWeariness] = Care.WarWeariness;

	return Out;
}

bool Defect(FCityHandle CityHandle, FCivilizationHandle NewOwner, FXWWorld& World)
{
	FCity* City = World.GetCities().Find(CityHandle);
	if (!City)
	{
		return false;
	}

	// --- ⭐ 有人接手：直接易主 ---
	if (NewOwner.IsSet() && World.GetEntities().FindCivilization(NewOwner))
	{
		const FCivilizationHandle OldOwner = City->Civilization;
		if (OldOwner == NewOwner)
		{
			return false;
		}

		// ⚠️⚠️ 市民要**跟着换文明**。
		//
		//   漏掉的话会出现"这个人属于甲、却在乙的城里当市民" ——
		//   而所有按文明分组的统计（产出、守恒、认知）会**两边都算错**，
		//   且不报任何错。
		//
		//   ⚠️ 注册表没有现成的"改归属"接口，所以这里手工搬：
		//      从旧文明的名册里摘掉、加进新文明的名册、改人身上的字段。
		//      三步缺一不可。
		{
			FCivilization* From = World.GetEntities().FindCivilization(OldOwner);
			FCivilization* To = World.GetEntities().FindCivilization(NewOwner);

			for (FPersonHandle Handle : City->Citizens)
			{
				if (From) { From->People.Remove(Handle); }
				if (To && !To->People.Contains(Handle)) { To->People.Add(Handle); }

				if (FPerson* Person = World.GetEntities().FindPerson(Handle))
				{
					Person->Civilization = NewOwner;
				}
			}
		}

		City->Civilization = NewOwner;

		// ⭐ 易主之后忠诚度回到一半 —— 不是满。
		//    ⚠️ 回满的话"刚抢过来又被抢回去"就不可能发生了，
		//       而边境城市反复易手正是这套系统该有的样子。
		City->Loyalty = World.LoyaltyParams.MaxLoyalty * 0.5f;

		// ⚠️ 领土不用单独改 —— FCity::OwnedTiles 就是唯一真相，
		//    地块上那对 OwnerCivilization/OwnerCity 目前没有任何系统在维护。
		//    ⭐ 顺手去 SetOwner 反而会造出第二份说法不一的真相。

		World.RefreshKnowledge(OldOwner);
		World.RefreshKnowledge(NewOwner);
		return true;
	}

	// --- ⚠️⚠️ 没人接手：这座城**崩解** ---
	//
	//   ⭐ 疯狂 / 理性匮乏 / 魅力度这三条压力源与"旁边有没有别国"无关，
	//      所以它们**真的能毁掉一座城**，而不只是换个主人。
	//      这正是玩家那条主干道要的东西 —— 玩家不动兵，靠的就是疯狂与匮乏。
	//
	//   ⚠️⚠️ 城里的人要走**与死亡相同的路径**把理性还给犹格，
	//      否则守恒审计当场就破。
	{
		TArray<FPersonHandle> Doomed = City->Citizens;

		// ⚠️⚠️⚠️ **2026-09-08 修：这里只走了"与死亡相同的路径"的一半。**
		//
		//   ⭐ 上面那句注释说得很清楚：「城里的人要走**与死亡相同的路径**」——
		//      ⚠️ 而它当时只还了**理性**（`ReturnAllReason`），
		//      ⭐⭐ **体内神性没有任何去处**：`RemovePerson` 一删，那份神性就没了。
		//
		//   ⚠️ 「体内神性散在原地」那一段是 M6.7 补进 `KillPerson` 的，
		//      ⭐ 而这条叛离路径**没跟着改** —— ⭐⭐ 两条路从此分岔了。
		//
		//   ⭐ 长跑实测（第 518 回合）：**6 个人消失，带走 173.399 神性**，
		//      ⚠️ 与守恒误差 **173.3984** 分毫不差。
		//
		//   ⭐⭐ 修法不是"再补一段散落代码"，⚠️ 而是**真的走同一条路径** ——
		//      `KillPerson` 一并处理：特质、道具、理性、神性、占用表、城市名单。
		//      ⭐ 再抄一遍就是第三条会分岔的路。
		for (FPersonHandle Handle : Doomed)
		{
			World.KillPerson(Handle);
		}

		// ⭐⭐ 城没了 —— ⚠️ 里面的东西**掉在城市中心格**（M7.6）。
		//
		//   ⚠️ 以前是直接销毁并归还理性；⭐ 现在它们还在世界上，
		//      ⭐⭐ 于是「一座叛离的城留下了它的库存」是看得见的。
		{
			TArray<FItemHandle> Stock;
			XWItems::GetStoredIn(World, CityHandle, Stock);

			for (FItemHandle Item : Stock)
			{
				if (City->CenterTile == INDEX_NONE
					|| !XWItems::MoveTo(World, Item,
						FItemLocation::OnTile(City->CenterTile)))
				{
					// ⚠️ 没地方掉就销毁 —— ⭐ Destroy 会把理性还回去
					XWItems::Destroy(World, Item);
				}
			}
		}

		// --- ⚠️⚠️⚠️ **区域也要跟着城一起没**（2026-09-11 修）---
		//
		//   ⭐ 这是同一条分岔路的**第三段**：上面两段（人、道具）都补过了，
		//      ⚠️ 而**区域从来没有人清** —— `DestroyCity` 只解了地块与市民的归属。
		//
		//   ⭐⭐ 留着的后果有三条，而且都不报错：
		//      ① **神迹设施持有的神性凭空消失** —— 审计按"活着的城"遍历，
		//         orphan 区域不在任何一座城名下，那笔账**直接掉出账本**。
		//         ⚠️ 长跑实测：第 244 回合守恒差 **1.998**，正好一座神性仓库的 2.0。
		//      ② `TileToDistrict` 还指着那些格 —— ⭐ `HasDistrictAt` **永远为真**，
		//         那片地从此**谁也不能再用**（改良挑不中、区域放不下）。
		//      ③ 维护费悄悄少收一笔。
		//
		//   ⭐ 神性的去向选**散逸**：城没了，那份神性随之散进世界 ——
		//      ⚠️ 与「人死在城外、体内神性散在原地」是同一个道理，
		//      ⭐⭐ 而 `Dissipate` 记的正是"流回阿撒托斯"这一笔，守恒因此仍然成立。
		{
			TArray<FDistrictHandle> Handles;
			World.GetDistricts().GetDistrictsOf(CityHandle, Handles);
			for (FDistrictHandle Handle : Handles)   // ⚠️ 注册表序 —— 确定性
			{
				World.GetDistricts().RemoveDistrict(Handle);
			}
		}

		World.GetCities().DestroyCity(CityHandle);
		return true;
	}
}

int32 TickLoyalty(FXWWorld& World)
{
	const FLoyaltyParams& Params = World.LoyaltyParams;

	TArray<FCityHandle> Cities;
	World.GetCities().GetAllCities(Cities);

	// ⚠️ 先全部算完再处理叛离 —— 边算边改会让后算的城看到已经变了的世界
	struct FPending
	{
		FCityHandle City;
		FCivilizationHandle NewOwner;
	};
	TArray<FPending> Defections;

	World.LastLoyaltyReport.Reset();

	for (FCityHandle CityHandle : Cities)
	{
		FCity* City = World.GetCities().Find(CityHandle);
		if (!City) { continue; }

		// ⭐ 玩家免疫（L2-7）—— 连算都不算
		if (City->bImmuneToLoyalty) { continue; }

		const FLoyaltyBreakdown Breakdown = Compute(CityHandle, World);
		World.LastLoyaltyReport.Add(CityHandle, Breakdown);

		// ⚠️⚠️ **进这一回合时就已经是 0 的，直接叛离** —— 不给它先回血的机会。
		//
		//   踩过一次（2026-09-01 试玩时发现）：判断写在"加完这一回合的变化之后"，
		//   于是一座被按到 0 的城，下一回合先 +1.9 变成 1.9，
		//   判归零时**已经不是 0 了** —— 忠诚度归零永远触发不了，
		//   城会安安静静地一路恢复回满。
		//
		//   ⭐ 「归零 = 叛离」是这条设计的全部意思。
		//      一座人心已经散尽的城不该因为"这回合恰好有正压"就活过来。
		const bool bAlreadyAtZero = City->Loyalty <= 0.0f;

		// ⚠️ 每回合的变动有上限 —— 防止一回合从满到零，
		//    那样玩家根本看不到"正在崩"这个过程。
		const float Delta = FMath::Clamp(Breakdown.GetNet(),
			-Params.MaxChangePerTurn, Params.MaxChangePerTurn);

		City->Loyalty = FMath::Clamp(City->Loyalty + Delta, 0.0f, Params.MaxLoyalty);
		if (World.IsPlayerControlled(City->Civilization))   // 犹格唯一的城：主角坐镇，最低停在下限（B-a）
		{
			if (City->UnrestGod.IsSet()) { City->Loyalty -= World.FaithParams.YogUnrestLoyaltyPerTurn; }   // 信仰动荡拖着受罚（B-b）
			City->Loyalty = FMath::Max(City->Loyalty, FMath::Min(Params.YogFloor, Params.MaxLoyalty));
			continue;
		}

		if (bAlreadyAtZero || City->Loyalty <= 0.0f)
		{
			Defections.Add({ CityHandle, Breakdown.StrongestForeignPresser });
		}
	}

	int32 Defected = 0;
	for (const FPending& Pending : Defections)
	{
		if (Defect(Pending.City, Pending.NewOwner, World))
		{
			++Defected;
		}
	}

	return Defected;
}

void TickYear(FXWWorld& World)
{
	const FLoyaltyParams& Params = World.LoyaltyParams;
	const float PerYear = (float)World.AgingParams.TurnsPerYear;   // 每回合 1 点 = 每年这么多点
	const FName Identity(TEXT("Identification"));
	constexpr int32 MergeAlways = 1 << 20;

	TArray<FCityHandle> Cities;
	World.GetCities().GetAllCities(Cities);   // 注册表序：确定
	for (FCityHandle CityHandle : Cities)
	{
		const FCity* City = World.GetCities().Find(CityHandle);
		if (!City || !City->Civilization.IsSet()) { continue; }
		const FCivilizationHandle Civ = City->Civilization;

		// 邻国吸引：外国 X 的压力大过本国这一边时，对 X + 两者之差（封顶）
		TMap<FCivilizationHandle, float> Foreign;
		float Own = 0.0f;
		ComputeCitizenPressure(CityHandle, *City, World, Own, Foreign);
		TArray<TPair<FCivilizationHandle, float>> Pulls;
		for (const TPair<FCivilizationHandle, float>& F : Foreign)
		{
			if (F.Value > Own) { Pulls.Add({ F.Key, FMath::Min(Params.PullMaxPerYear, F.Value - Own) }); }
		}
		Pulls.Sort([](const TPair<FCivilizationHandle, float>& A, const TPair<FCivilizationHandle, float>& B) { return A.Key.Index < B.Key.Index; });

		// 本国的照料：旧忠诚度的来源按每年换算
		const FCityCare Care = ComputeCityCare(CityHandle, *City, World);
		const float Unrest = World.IsPlayerControlled(Civ) && City->UnrestGod.IsSet() ? -World.FaithParams.YogUnrestLoyaltyPerTurn : 0.0f;   // 犹格的城信仰动荡（B-b）
		const TPair<const TCHAR*, float> Cares[] = {
			{ TEXT("Buildings"), Care.Buildings }, { TEXT("Governance"), Care.Governance }, { TEXT("Creeds"), Care.Creeds },
			{ TEXT("WarWeariness"), Care.WarWeariness }, { TEXT("FaithUnrest"), Unrest } };

		const TArray<FPersonHandle> People = City->Citizens;
		for (FPersonHandle H : People)
		{
			const FPerson* Person = World.GetEntities().FindPerson(H);
			if (!Person || Person->IsMonster() || Person->Civilization != Civ) { continue; }
			const FNetNode Me = FNetNode::Of(H);
			FRelationWriteOptions Options;
			Options.MergeTurns = MergeAlways;
			Options.Reason = TEXT("NeighborPull");
			for (const TPair<FCivilizationHandle, float>& P : Pulls)
			{
				XWNetwork::Add(World, Me, Identity, FNetNode::Of(P.Key), P.Value, Options);
			}
			for (const TPair<const TCHAR*, float>& C : Cares)
			{
				if (C.Value == 0.0f) { continue; }
				Options.Reason = C.Key;
				XWNetwork::Add(World, Me, Identity, FNetNode::Of(Civ), C.Value * PerYear, Options);
			}
		}
	}
}

} // namespace XWLoyalty
