// Copyright Epic Games, Inc. All Rights Reserved.

#include "Progress/BoostDetector.h"

#include "Entity/CityRegistry.h"
#include "Entity/DistrictRegistry.h"
#include "Entity/EntityRegistry.h"
#include "Progress/CivilizationProgress.h"
#include "World/XWWorld.h"

namespace XWBoost
{

bool IsConditionImplemented(EBoostConditionType Type)
{
	switch (Type)
	{
	// ⏳ 相关系统还不存在 —— 条件写在表里但恒为未达成
	//
	// ⚠️⚠️ 2026-09-11 把**改良地块**与**贸易路线**从这张表里挪走了：
	//    ⭐ 它们当初列在这里的理由是「等 M5.2 / M5.3」，⚠️ 而那两期**早就做完了**。
	//    ⭐⭐ 后果是三个尤里卡（采矿·手工业·货币）**永远触发不了**，
	//       而症状只是「这几项研得慢一点」—— 不报错、不红、看不出来。
	//    ⚠️ 这与相邻加成里矿山那条是同一个模式：注释写下的理由会过期，而它不会自己更新。
	case EBoostConditionType::PerformSacrifices:    // M11 献祭 —— ⭐ 这一条是真的还没有
		return false;

	default:
		return true;
	}
}

/** 这个文明有几座城 / 几个某种区域 / 几栋某种建筑 */
static int32 CountDistricts(FCivilizationHandle CivHandle, const FXWWorld& World,
	FName TypeName)
{
	int32 Count = 0;

	TArray<FCityHandle> Cities;
	World.GetCities().GetCitiesOf(CivHandle, Cities);

	for (FCityHandle City : Cities)
	{
		TArray<FDistrictHandle> Handles;
		World.GetDistricts().GetDistrictsOf(City, Handles);

		for (FDistrictHandle Handle : Handles)
		{
			const FDistrict* District = World.GetDistricts().Find(Handle);
			if (!District)
			{
				continue;
			}

			// ⚠️ TargetId 为空 = 数**任意**区域。
			//    「建 3 个区域」这类条件不指定种类。
			if (TypeName.IsNone())
			{
				// 城市中心是白给的，不该算进"建了几个区域"
				if (District->Type != EDistrictType::CityCenter)
				{
					++Count;
				}
			}
			// ⚠️ 按**英文 id** 比，不按中文名 —— 节点表里写的是 id
			else if (FName(GetDistrictTypeId(District->Type)) == TypeName)
			{
				++Count;
			}
		}
	}

	return Count;
}

/** 按区域类型的**英文 id**数 —— 节点表里写的是 "Campus" 这种 */
static int32 CountDistrictsById(FCivilizationHandle CivHandle, const FXWWorld& World,
	FName TypeId)
{
	if (TypeId.IsNone())
	{
		return CountDistricts(CivHandle, World, NAME_None);
	}

	// 把 "Campus" 这类 id 映射回枚举
	static const TMap<FName, EDistrictType> IdToType = []()
	{
		// ⭐ 用共用的 GetDistrictTypeId —— 早先这里手抄了一份 id 表
		TMap<FName, EDistrictType> Map;
		for (int32 Index = 0; Index < (int32)EDistrictType::Num; ++Index)
		{
			Map.Add(FName(GetDistrictTypeId((EDistrictType)Index)),
				(EDistrictType)Index);
		}
		return Map;
	}();

	const EDistrictType* Wanted = IdToType.Find(TypeId);
	if (!Wanted)
	{
		return 0;
	}

	int32 Count = 0;
	TArray<FCityHandle> Cities;
	World.GetCities().GetCitiesOf(CivHandle, Cities);

	for (FCityHandle City : Cities)
	{
		TArray<FDistrictHandle> Handles;
		World.GetDistricts().GetDistrictsOf(City, Handles);
		for (FDistrictHandle Handle : Handles)
		{
			const FDistrict* District = World.GetDistricts().Find(Handle);
			if (District && District->Type == *Wanted)
			{
				++Count;
			}
		}
	}
	return Count;
}

static int32 CountBuildings(FCivilizationHandle CivHandle, const FXWWorld& World,
	FName BuildingId)
{
	int32 Count = 0;

	TArray<FCityHandle> Cities;
	World.GetCities().GetCitiesOf(CivHandle, Cities);

	for (FCityHandle City : Cities)
	{
		TArray<FDistrictHandle> Handles;
		World.GetDistricts().GetDistrictsOf(City, Handles);
		for (FDistrictHandle Handle : Handles)
		{
			const FDistrict* District = World.GetDistricts().Find(Handle);
			if (!District) { continue; }

			for (const FDistrictBuilding& Building : District->Buildings)
			{
				if (BuildingId.IsNone() || Building.Id == BuildingId)
				{
					++Count;
				}
			}
		}
	}
	return Count;
}

/**
 * ⭐ 遇见了几个别的文明。
 *
 * ⚠️ 用**认知快照**里的「上次看到时这格上的人属于哪个文明」来判 ——
 *    也就是说"遇见"的定义是**真的看见过对方的人**，而不是全知全能地
 *    知道对方存在。这与架构原则「AI 只读自己的认知」一致。
 *
 * ⏳ 真正的外交关系在 M8，那时这里应当改成读外交状态。
 */
static int32 CountMetCivilizations(FCivilizationHandle CivHandle, const FXWWorld& World)
{
	const FCivilizationKnowledge* Knowledge = World.GetKnowledge(CivHandle);
	if (!Knowledge)
	{
		return 0;
	}

	TSet<int32> Met;

	const int32 TileCount = World.GetMap().GetTileCount();
	for (int32 TileIndex = 0; TileIndex < TileCount; ++TileIndex)
	{
		const FLastKnownOccupant& Occupant = Knowledge->GetLastKnownOccupant(TileIndex);
		if (!Occupant.bHasKnowledge || !Occupant.Civilization.IsSet())
		{
			continue;
		}
		if (Occupant.Civilization == CivHandle)
		{
			continue;   // 自己人不算
		}
		Met.Add(Occupant.Civilization.Index);
	}

	return Met.Num();
}

/** id → 中文名。⚠️ 只覆盖当前会出现在条件里的那些 */
static FString ResolveDisplayName(EBoostConditionType Type, FName Id)
{
	if (Id.IsNone())
	{
		return FString();
	}

	if (Type == EBoostConditionType::BuildDistricts)
	{
		// ⭐ 用共用的 GetDistrictTypeId 反查 —— 不再手抄第二份 id 表
		for (int32 Index = 0; Index < (int32)EDistrictType::Num; ++Index)
		{
			if (Id == FName(GetDistrictTypeId((EDistrictType)Index)))
			{
				return GetDistrictTypeName((EDistrictType)Index);
			}
		}
	}
	else if (Type == EBoostConditionType::BuildBuildings)
	{
		if (const FBuildingDef* Def = XWBuilding::Find(Id))
		{
			return Def->DisplayName;
		}
	}

	return Id.ToString();
}

FString DescribeReadable(const FBoostTrigger& Trigger)
{
	if (!Trigger.IsSet())
	{
		return FString();
	}

	// ⭐ 先拿原始描述，再把里面的 id 换成中文名。
	//    ⚠️ 这一层放在这里而不是 FBoostTrigger 里，是因为
	//       FBoostTrigger 在 XWCore 的更底层，不该认识区域表与建筑表。
	FBoostTrigger Readable = Trigger;
	const FString Name = ResolveDisplayName(Trigger.Type, Trigger.TargetId);
	if (!Name.IsEmpty())
	{
		Readable.TargetId = FName(*Name);
	}
	return Readable.Describe();
}

FBoostProgress Evaluate(const FBoostTrigger& Trigger, FCivilizationHandle CivHandle,
	const FXWWorld& World, const FCivilizationProgress& Progress,
	const FProgressTreeSet& Trees)
{
	FBoostProgress Result;
	Result.Required = FMath::Max(1, Trigger.Count);
	Result.bImplemented = IsConditionImplemented(Trigger.Type);

	if (!Trigger.IsSet() || !Result.bImplemented)
	{
		return Result;
	}

	switch (Trigger.Type)
	{
	case EBoostConditionType::BuildDistricts:
		Result.Current = CountDistrictsById(CivHandle, World, Trigger.TargetId);
		break;

	case EBoostConditionType::BuildBuildings:
		Result.Current = CountBuildings(CivHandle, World, Trigger.TargetId);
		break;

	case EBoostConditionType::MeetCivilizations:
		Result.Current = CountMetCivilizations(CivHandle, World);
		break;

	// ⭐ 改良地块（2026-09-11 接上）—— 数**自家领土上已建成**的改良。
	// ⚠️ 数地块不数工程：在建的不算，⭐ 尤里卡要的是"真的改良出来了"。
	case EBoostConditionType::ImproveTiles:
	{
		int32 Count = 0;
		TArray<FCityHandle> Cities;
		World.GetCities().GetCitiesOf(CivHandle, Cities);
		for (FCityHandle City : Cities)
		{
			const FCity* CityData = World.GetCities().Find(City);
			if (!CityData) { continue; }

			for (int32 TileIndex : CityData->OwnedTiles)
			{
				if (World.GetMap().GetTile(TileIndex).Improvement.IsValid())
				{
					++Count;
				}
			}
		}
		Result.Current = Count;
		break;
	}

	// ⭐ 贸易路线（2026-09-11 接上）—— 数这个文明**正在跑**的路线。
	// ⚠️ 商人会死在半路，路线随之消失 —— ⭐ 所以这是个会**掉下去**的读数，
	//    而尤里卡一旦达成就不会撤销（`Progress.Achieved` 只加不减）。
	case EBoostConditionType::EstablishTradeRoutes:
	{
		int32 Count = 0;
		for (const FTradeRoute& Route : World.TradeRoutes)   // ⚠️ 数组序，确定
		{
			const FCity* Home = World.GetCities().Find(Route.HomeCity);
			if (Home && Home->Civilization == CivHandle)
			{
				++Count;
			}
		}
		Result.Current = Count;
		break;
	}

	case EBoostConditionType::StoreDivinity:
	{
		// ⚠️ 取**单城最高**而不是全文明累加 ——
		//    条件写的是"城市存下 N 点神性"，攒够一座城才算。
		float Best = 0.0f;
		TArray<FCityHandle> Cities;
		World.GetCities().GetCitiesOf(CivHandle, Cities);
		for (FCityHandle City : Cities)
		{
			if (const FCity* CityData = World.GetCities().Find(City))
			{
				Best = FMath::Max(Best, CityData->StoredDivinity);
			}
		}
		Result.Current = FMath::FloorToInt(Best);
		break;
	}

	case EBoostConditionType::PersonHoldsDivinity:
	{
		float Best = 0.0f;
		World.GetEntities().ForEachPerson(
			[&Best, CivHandle](FPersonHandle, const FPerson& Person)
			{
				if (Person.Civilization == CivHandle)
				{
					Best = FMath::Max(Best, Person.GetHeldDivinity());
				}
			});
		Result.Current = FMath::FloorToInt(Best);
		break;
	}

	case EBoostConditionType::ResearchNodes:
	{
		// TargetId 是树名。⚠️ 用显示名匹配，因为节点表里写的就是「神学树」
		for (int32 Index = 0; Index < (int32)EProgressTree::Num; ++Index)
		{
			const EProgressTree Tree = (EProgressTree)Index;
			if (FName(GetProgressTreeName(Tree)) == Trigger.TargetId)
			{
				Result.Current = Progress.CountResearched(Tree, Trees);
				break;
			}
		}
		break;
	}

	default:
		break;
	}

	return Result;
}

void DetectAchieved(FCivilizationHandle CivHandle, const FXWWorld& World,
	FCivilizationProgress& Progress, const FProgressTreeSet& Trees,
	TArray<FName>& OutNewlyAchieved)
{
	OutNewlyAchieved.Reset();

	// ⚠️ 按树与节点表的顺序遍历，不按哈希 —— 保证可复现
	for (int32 TreeIndex = 0; TreeIndex < (int32)EProgressTree::Num; ++TreeIndex)
	{
		TArray<FName> Ids;
		Trees.GetNodesOf((EProgressTree)TreeIndex, Ids);

		for (FName Id : Ids)
		{
			// 已经达成过、或者已经研完的，都不用再看
			if (Progress.HasBoost(Id) || Progress.HasResearched(Id))
			{
				continue;
			}

			const FProgressNode* Node = Trees.FindNode(Id);
			if (!Node || !Node->Boost.IsSet())
			{
				continue;
			}

			const FBoostProgress Status =
				Evaluate(Node->Boost, CivHandle, World, Progress, Trees);

			if (Status.IsAchieved())
			{
				Progress.AchievedBoosts.Add(Id);
				OutNewlyAchieved.Add(Id);
			}
		}
	}
}

void DescribeCurrentMotivations(FCivilizationHandle CivHandle, const FXWWorld& World,
	const FCivilizationProgress& Progress, const FProgressTreeSet& Trees,
	TArray<FString>& OutMotivations)
{
	OutMotivations.Reset();

	for (int32 TreeIndex = 0; TreeIndex < (int32)EProgressTree::Num; ++TreeIndex)
	{
		const FName Current = Progress.GetCurrentResearch((EProgressTree)TreeIndex);
		const FProgressNode* Node = Trees.FindNode(Current);
		if (!Node || !Node->Boost.IsSet())
		{
			continue;
		}

		// ⚠️ 只取**还没达成**的：已经做到的事不构成"想干什么"。
		if (Progress.HasBoost(Current))
		{
			continue;
		}

		const FBoostProgress Status =
			Evaluate(Node->Boost, CivHandle, World, Progress, Trees);
		if (!Status.bImplemented)
		{
			continue;   // ⏳ 判不了的条件不该变成动机
		}

		// ⭐ 这就是喂给 LLM 的那句话
		OutMotivations.Add(FString::Printf(
			TEXT("想解锁「%s」，所以打算%s（%d/%d）"),
			*Node->DisplayName, *DescribeReadable(Node->Boost),
			Status.Current, Status.Required));
	}
}

} // namespace XWBoost
