// Copyright Epic Games, Inc. All Rights Reserved.

#include "World/Loyalty.h"

#include "Entity/CityRegistry.h"
#include "Entity/DistrictRegistry.h"
#include "Entity/EntityRegistry.h"
#include "World/DivinityLedger.h"
#include "World/Items.h"
#include "World/XWWorld.h"

const TCHAR* GetLoyaltyPressureName(ELoyaltyPressure Pressure)
{
	switch (Pressure)
	{
	case ELoyaltyPressure::CitizenPressure: return TEXT("公民压力");
	default:                                return TEXT("未知压力源");
	}
}


namespace XWLoyalty
{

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

		TArray<FCityHandle> AllCities;
		World.GetCities().GetAllCities(AllCities);

		// ⚠️ 按注册表槽位顺序 —— 确定性
		TMap<FCivilizationHandle, float> ForeignPressure;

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
			}
			else
			{
				Total -= Magnitude;
				ForeignPressure.FindOrAdd(OtherCity->Civilization) += Magnitude;
			}
		}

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
			const float Held = World.GetDistricts().GetCityDivinityInFacilities(CityHandle);
			if (Held > 0.0f)
			{
				XWDivinityLedger::Dissipate(World, Held);
			}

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

} // namespace XWLoyalty
