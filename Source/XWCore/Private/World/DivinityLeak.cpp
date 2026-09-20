// Copyright Epic Games, Inc. All Rights Reserved.

#include "World/DivinityLeak.h"

#include "Entity/CityRegistry.h"
#include "Entity/EntityRegistry.h"
#include "Hex/HexGrid.h"

namespace XWDivinityLeak
{

int32 GetPersonEffectiveTile(FPersonHandle Handle,
	const FEntityRegistry& Entities, const FCityRegistry& Cities)
{
	const FPerson* Person = Entities.FindPerson(Handle);
	if (!Person)
	{
		return INDEX_NONE;
	}

	// 在地图上的人：就是他脚下那格
	if (Person->IsOnMap())
	{
		return Person->TileIndex;
	}

	// 在城里的人：站在他工作的地块上；闲置/专家站在城市中心。
	// 见头文件 —— 这让城市成为一个摊开的目标而不是一个点。
	const FCityHandle CityHandle = Cities.GetCityOf(Handle);
	const FCity* City = Cities.Find(CityHandle);
	if (!City)
	{
		return INDEX_NONE;
	}

	if (const int32* WorkTile = City->WorkAssignments.Find(Handle))
	{
		return *WorkTile;
	}

	return City->CenterTile;
}

void GatherShares(const FDivinityLeak& Leak,
	const FEntityRegistry& Entities, const FCityRegistry& Cities,
	const FHexGrid& Grid, TArray<FDivinityLeakShare>& OutShares)
{
	OutShares.Reset();

	if (Leak.Amount <= 0.0f || !Grid.IsValidIndex(Leak.SourceTile) || Leak.Radius < 0)
	{
		return;
	}

	// ⚠️ 遍历所有人而不是查占位索引：占位索引只认在地图上的人，
	//    而城里的市民同样会被外泄砸到。人数是百的量级，遍历完全够用。
	//    ForEachPerson 按注册表槽位遍历，不按哈希 —— 顺序天然确定。
	Entities.ForEachPerson(
		[&](FPersonHandle Handle, const FPerson& Person)
		{
			// 自己泄的不会砸回自己身上
			if (Leak.Source.IsSet() && Handle == Leak.Source)
			{
				return;
			}

			// ⭐ 已失控的人不是容器，神性会直接穿过去。
			//    让他占一份等于凭空销毁那一份 —— 那一份应该留给还接得住的人。
			if (Person.bRogue)
			{
				return;
			}

			const int32 TileIndex = GetPersonEffectiveTile(Handle, Entities, Cities);
			if (!Grid.IsValidIndex(TileIndex))
			{
				return;
			}

			const int32 Distance = Grid.GetDistance(Leak.SourceTile, TileIndex);
			if (Distance > Leak.Radius)
			{
				return;
			}

			FDivinityLeakShare& Share = OutShares.AddDefaulted_GetRef();
			Share.Person = Handle;
			Share.TileIndex = TileIndex;
			Share.Distance = Distance;

			// 线性衰减的**份额权重**：距离 0 拿 Radius+1 份，距离 Radius 拿 1 份。
			// 注意这是权重不是量 —— 归一化之后总和恒为 Leak.Amount。
			Share.Weight = static_cast<float>(Leak.Radius + 1 - Distance);
		});

	if (OutShares.Num() == 0)
	{
		return;
	}

	// 排序只为可复现。近的在前，同距离按格号，同格按句柄槽位。
	OutShares.Sort([](const FDivinityLeakShare& A, const FDivinityLeakShare& B)
	{
		if (A.Distance != B.Distance)   { return A.Distance < B.Distance; }
		if (A.TileIndex != B.TileIndex) { return A.TileIndex < B.TileIndex; }
		return A.Person.Index < B.Person.Index;
	});

	// ⭐ 归一化 —— 这一步就是"总量守恒"的全部内容
	float TotalWeight = 0.0f;
	for (const FDivinityLeakShare& Share : OutShares)
	{
		TotalWeight += Share.Weight;
	}

	if (TotalWeight <= 0.0f)
	{
		OutShares.Reset();
		return;
	}

	for (FDivinityLeakShare& Share : OutShares)
	{
		Share.Share = Leak.Amount * Share.Weight / TotalWeight;
	}
}

FDivinityLeakResult ApplyLeak(const FDivinityLeak& Leak,
	FEntityRegistry& Entities, const FCityRegistry& Cities,
	const FHexGrid& Grid, const FDivinityStrainParams& Params)
{
	FDivinityLeakResult Result;

	if (Leak.Amount <= 0.0f)
	{
		return Result;
	}

	TArray<FDivinityLeakShare> Shares;
	GatherShares(Leak, Entities, Cities, Grid, Shares);

	// 范围内没有还能当容器的人 —— 整份散逸
	if (Shares.Num() == 0)
	{
		Result.Dissipated = Leak.Amount;
		return Result;
	}

	Result.ReceiverCount = Shares.Num();

	for (const FDivinityLeakShare& Share : Shares)
	{
		FPerson* Person = Entities.FindPerson(Share.Person);
		if (!Person)
		{
			Result.Dissipated += Share.Share;
			continue;
		}

		float Overflow = 0.0f;
		const EDivinityAbsorbResult Outcome =
			XWDivinity::AbsorbDivinity(*Person, Share.Share, Params, Overflow);

		switch (Outcome)
		{
		case EDivinityAbsorbResult::Absorbed:
			Result.Delivered += Share.Share;
			break;

		case EDivinityAbsorbResult::Overloaded:
			// ⭐ 接不住 → 当场失控。他那一份**散逸**，不再分给别人。
			//    所以连锁有一回合延迟：他要到下一回合才开始往外泄。
			//    这个延迟是好事 —— 连锁因此是可以被看见、被打断的过程，
			//    而不是一次结算内瞬间烧穿一整片。
			Result.Dissipated += Overflow;
			Result.NewlyRogue.Add(Share.Person);
			break;

		default:
			// GatherShares 已经滤掉了失控者，走到这里说明状态在两次调用之间变了。
			// 不该发生，但按散逸处理，不让神性凭空消失在账外。
			Result.Dissipated += Share.Share;
			break;
		}
	}

	return Result;
}

} // namespace XWDivinityLeak
