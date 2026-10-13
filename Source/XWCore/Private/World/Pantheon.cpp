// Copyright Epic Games, Inc. All Rights Reserved.

#include "World/Pantheon.h"

#include "Entity/GodRegistry.h"
#include "Math/RandomStream.h"

namespace XWPantheon
{

/** 这两位神之间有没有一条**设计好的**关系（A、B 是途径 Id） */
static const FPantheonRelation* FindRelation(const FString& A, const FString& B)
{
	for (const FPantheonRelation& Relation : XWPantheonContent::GetRelations())
	{
		if ((Relation.A == A && Relation.B == B)
			|| (Relation.A == B && Relation.B == A))
		{
			return &Relation;
		}
	}
	return nullptr;
}

void Layout(FGodRegistry& Gods, FRandomStream& Stream, const FPantheonParams& Params)
{
	// ⚠️ 收集成数组再算 —— 力导向要反复读写全部点，
	//    每次都走注册表查找会很贵，而且顺序也要固定。
	TArray<FGodHandle> Handles;
	Gods.GetAllGods(Handles);

	TArray<FString> Names;
	TArray<FVector> Positions;
	TArray<bool> bPinned;

	Names.Reserve(Handles.Num());
	Positions.Reserve(Handles.Num());
	bPinned.Reserve(Handles.Num());

	for (FGodHandle Handle : Handles)
	{
		const FGod* God = Gods.Find(Handle);
		Names.Add(God ? God->Pathway.ToString() : FString());   // 按途径 Id 配关系：神名随语言变

		// ⭐⭐ 犹格**钉在原点**。
		//    「与所有外神都是相邻途径」在这个模型里是几何事实，
		//    不是一条特例规则 —— 它不偏向任何方向。
		const bool bPin = God && God->bIsPlayerGod;
		bPinned.Add(bPin);

		if (bPin)
		{
			Positions.Add(FVector::ZeroVector);
		}
		else
		{
			// ⭐ 用传进来的流撒点 —— 同种子必出同一张星图
			Positions.Add(FVector(
				Stream.FRandRange(-Params.Radius, Params.Radius),
				Stream.FRandRange(-Params.Radius, Params.Radius),
				Stream.FRandRange(-Params.Radius, Params.Radius)));
		}
	}

	const int32 Count = Positions.Num();
	if (Count < 2)
	{
		// 一位神也不用摆
		for (int32 Index = 0; Index < Count; ++Index)
		{
			if (FGod* God = Gods.Find(Handles[Index]))
			{
				God->PantheonPosition = Positions[Index];
			}
		}
		return;
	}

	// --- ⭐⭐ 带约束的力导向 ---
	//
	// ⚠️ 固定的是**关系**，随机的是**方位**（2026-09-01 用户定）：
	//    位置全固定的话，每一局外神到达的顺序都一样，
	//    那张星图就退化成了一张背景图。
	for (int32 Step = 0; Step < Params.Iterations; ++Step)
	{
		TArray<FVector> Forces;
		Forces.Init(FVector::ZeroVector, Count);

		for (int32 A = 0; A < Count; ++A)
		{
			for (int32 B = A + 1; B < Count; ++B)
			{
				FVector Delta = Positions[B] - Positions[A];
				float Distance = Delta.Size();

				// ⚠️ 两点重合时给一个确定的方向 —— 不能用随机，
				//    否则同种子跑两次会得到不同的星图。
				if (Distance < KINDA_SMALL_NUMBER)
				{
					Delta = FVector(1.0f, 0.0f, 0.0f);
					Distance = KINDA_SMALL_NUMBER;
				}
				const FVector Direction = Delta / Distance;

				// 这一对希望离多远
				float Desired = Params.MinSeparation * 2.5f;
				if (const FPantheonRelation* Relation =
					FindRelation(Names[A], Names[B]))
				{
					Desired = Relation->bNear
						? Params.NearDistance : Params.FarDistance;
				}

				// ⭐ 弹簧：比希望的远就拉近，比希望的近就推开
				const float Push = (Distance - Desired) * 0.5f;
				Forces[A] += Direction * Push;
				Forces[B] -= Direction * Push;

				// ⚠️ 基础斥力：不管什么关系，都别挤到一起
				if (Distance < Params.MinSeparation)
				{
					const float Separate = (Params.MinSeparation - Distance);
					Forces[A] -= Direction * Separate;
					Forces[B] += Direction * Separate;
				}
			}
		}

		for (int32 Index = 0; Index < Count; ++Index)
		{
			if (bPinned[Index]) { continue; }   // ⭐ 犹格不动

			Positions[Index] += Forces[Index] * Params.StepScale;

			// ⚠️ 夹回球内 —— 不夹的话拉远的那几对会一路飞出去
			const float Length = Positions[Index].Size();
			if (Length > Params.Radius)
			{
				Positions[Index] *= (Params.Radius / Length);
			}
		}
	}

	for (int32 Index = 0; Index < Count; ++Index)
	{
		if (FGod* God = Gods.Find(Handles[Index]))
		{
			God->PantheonPosition = Positions[Index];
		}
	}
}

float GetCoupling(const FGod& A, const FGod& B, const FPantheonParams& Params)
{
	// ⭐⭐ 犹格万能兼容（L4-3）。
	//
	// ⚠️ 它在原点，所以几何上本来就"到谁都不远"；
	//    但那只能保证耦合度高，不能保证正好是 1 ——
	//    ⭐ 而设定说的是**不受神谱耦合度限制**，那就显式给 1，
	//       别让浮点误差把一条设定变成 0.97。
	if (A.bIsPlayerGod || B.bIsPlayerGod)
	{
		return 1.0f;
	}

	const float Distance = GetSeparation(A, B, Params);
	const float MaxDistance = FMath::Max(1.0f, Params.MaxCouplingDistance);

	return FMath::Clamp(1.0f - Distance / MaxDistance, 0.0f, 1.0f);
}

float GetSeparation(const FGod& A, const FGod& B, const FPantheonParams& Params)
{
	// ⭐⭐ **方位 = 谱系亲疏，半径 = 还有多远到**（M6.6-R）。
	//
	// ⚠️⚠️ 这两件事一开始是混在一起的：`PantheonPosition` 既表示
	//    「它与谁是同类」，又表示「它离地球多远」。
	//    ⭐ M6.6 让外神朝原点移动之后，这个混用当场出问题 ——
	//       一位被推到半径 320 的外神，与**所有神**的耦合度都掉到 0，
	//       ⚠️ 连神话里的亲兄弟也不例外。
	//
	// ⭐ 拆法和 `EGodState` / `EGodPresence` 是同一招：**把两个维度分开**。
	//    ⚠️ 但这里不能另存一个字段（M6.1 钉过：别造第二套距离）——
	//    ⭐ 所以做法是**把两点都归一化到同一个半径再量**：
	//       半径信息被丢掉，剩下的纯粹是方位上的亲疏。
	//
	// ⭐ 顺带的好处：**逼近不再改变耦合度**。
	//    ⚠️ 否则「一位外神越靠近地球，就越容易被容纳」会凭空冒出来，
	//       而那条规则谁也没设计过。
	const float Radius = FMath::Max(1.0f, Params.Radius);

	const FVector DirA = A.PantheonPosition.GetSafeNormal();
	const FVector DirB = B.PantheonPosition.GetSafeNormal();

	// ⚠️ 落在原点的神方向为零向量 —— ⭐ 除了犹格不该有别人在那儿，
	//    而犹格上面已经提前返回了。
	return FVector::Dist(DirA * Radius, DirB * Radius);
}

bool WouldMadden(const FGod& Host, const FGod& Foreign, const FPantheonParams& Params)
{
	// ⭐ 「一个人可以容纳别的神的特质，但会变得半疯 ——
	//    除非那位神与本神在神谱上位置相近、耦合度高」（L4-3）
	//
	// ⚠️ 阈值从参数结构里取，不再是默认实参 ——
	//    ⭐ 藏在默认实参里的平衡数值，调参的人根本找不到。
	return GetCoupling(Host, Foreign, Params) < Params.MaddenThreshold;
}

} // namespace XWPantheon
