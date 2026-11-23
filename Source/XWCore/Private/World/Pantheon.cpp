// Copyright Epic Games, Inc. All Rights Reserved.

#include "World/Pantheon.h"

#include "Entity/GodRegistry.h"
#include "Math/RandomStream.h"

namespace XWPantheon
{

/** 这两位神之间有没有一条设计好的关系（A、B 是途径 Id） */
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

/** 力导向的一步：相邻的拉近、拉远的推开、所有点之间留间距，钉住的点不动 */
static void LayoutStep(const FPantheonParams& Params, int32 Count, const TArray<FString>& Names, TArray<FVector>& Positions, const TArray<bool>& bPinned)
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

			// 弹簧：比希望的远就拉近，比希望的近就推开
			const float Push = (Distance - Desired) * 0.5f;
			Forces[A] += Direction * Push;
			Forces[B] -= Direction * Push;

			// 基础斥力：不管什么关系，都别挤到一起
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
		if (bPinned[Index]) { continue; }   // 犹格不动

		Positions[Index] += Forces[Index] * Params.StepScale;

		// 夹回球内 —— 不夹的话拉远的那几对会一路飞出去
		const float Length = Positions[Index].Size();
		if (Length > Params.Radius)
		{
			Positions[Index] *= (Params.Radius / Length);
		}
	}
}

void Layout(FGodRegistry& Gods, FRandomStream& Stream, const FPantheonParams& Params)
{
	// 收集成数组再算 —— 力导向要反复读写全部点，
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

		// 犹格钉在原点。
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
			// 用传进来的流撒点 —— 同种子必出同一张星图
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

	// --- 带约束的力导向 ---
	//
	// 固定的是关系，随机的是方位：
	//    位置全固定的话，每一局外神到达的顺序都一样，
	//    那张星图就退化成了一张背景图。
	for (int32 Step = 0; Step < Params.Iterations; ++Step)
	{
		LayoutStep(Params, Count, Names, Positions, bPinned);
	}

	for (int32 Index = 0; Index < Count; ++Index)
	{
		if (FGod* God = Gods.Find(Handles[Index]))
		{
			God->PantheonPosition = Positions[Index];
		}
	}
}

} // namespace XWPantheon
