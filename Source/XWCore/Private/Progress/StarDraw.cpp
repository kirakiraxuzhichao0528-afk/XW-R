// Copyright Epic Games, Inc. All Rights Reserved.

#include "Progress/StarDraw.h"

#include "Core/XWRandom.h"
#include "Entity/DistrictRegistry.h"
#include "Entity/DistrictTypes.h"
#include "Entity/EntityRegistry.h"
#include "Progress/CivilizationProgress.h"
#include "Progress/ProgressTree.h"
#include "World/XWWorld.h"

namespace
{
	XWStarDraw::FSpreadPartners& DrawPartnersLookup()
	{
		static XWStarDraw::FSpreadPartners Lookup = nullptr;
		return Lookup;
	}

	/** 关系好的国家（没人登记 = 没有） */
	void DrawPartners(const FXWWorld& World, FCivilizationHandle Civ, TArray<FCivilizationHandle>& Out)
	{
		Out.Reset();
		if (const XWStarDraw::FSpreadPartners Lookup = DrawPartnersLookup()) { Lookup(World, Civ, World.ProgressParams.SpreadOpinionLine, Out); }
	}

	int32 DrawSpreadCount(const FXWWorld& World, const TArray<FCivilizationHandle>& Partners, FName Star)
	{
		int32 N = 0;
		for (FCivilizationHandle H : Partners)
		{
			const FCivilization* Other = World.GetEntities().FindCivilization(H);
			if (Other && Other->Progress.HasResearched(Star)) { ++N; }
		}
		return N;
	}

	/** 抽到这颗星的权重 */
	float DrawWeight(const FXWWorld& World, const FCivilizationProgress& Progress, const FProgressNode& Node, const TArray<FCivilizationHandle>& Partners, const TSet<FName>& Specialties)
	{
		const FProgressParams& P = World.ProgressParams;
		float W = 1.0f;
		if (Progress.LastOffer[(int32)Node.Tree].Contains(Node.Id)) { W *= P.NotChosenWeight; }
		if (!Node.Constellation.IsNone() && Progress.Direction[(int32)Node.Tree] == Node.Constellation) { W *= P.DirectionWeight; }
		if (!Node.Constellation.IsNone() && Specialties.Contains(Node.Constellation)) { W *= P.ScholarWeight; }   // 学者专长（2026-10-26）
		const int32 Spread = DrawSpreadCount(World, Partners, Node.Id);
		if (Spread > 0) { W *= FMath::Min(P.SpreadWeightMax, 1.0f + P.SpreadWeightPerCiv * Spread); }
		return FMath::Max(0.0f, W);
	}

	/** 这一手还有没有能研的（研完的、被别的途径点亮的不算） */
	bool DrawOfferAlive(const FCivilizationProgress& Progress, const FProgressTreeSet& Trees, EProgressTree Tree)
	{
		for (FName Id : Progress.Offer[(int32)Tree])
		{
			if (XWProgress::CanResearch(Id, Progress, Trees) == EResearchResult::Ok) { return true; }
		}
		return false;
	}
}

namespace XWStarDraw
{

void SetSpreadPartners(FSpreadPartners Lookup)
{
	DrawPartnersLookup() = Lookup;
}

void EnsureOffers(FXWWorld& World, FCivilizationHandle CivHandle)
{
	FCivilization* Civ = World.GetEntities().FindCivilization(CivHandle);
	if (!Civ) { return; }
	const FProgressTreeSet& Trees = World.GetTrees();
	FCivilizationProgress& Progress = Civ->Progress;
	TArray<FCivilizationHandle> Partners;
	bool bPartners = false;
	TSet<FName> Specialties;   // 学者专长（2026-10-26）：本国有哪种区域的专家，那个区域对应的星座
	for (FPersonHandle H : Civ->People)
	{
		const FDistrict* D = World.GetDistricts().Find(World.GetDistricts().GetSpecialistDistrict(H));
		if (const FName C = D ? XWDistrict::GetConstellation(D->Type) : FName(); !C.IsNone()) { Specialties.Add(C); }
	}

	for (int32 T = 0; T < (int32)EProgressTree::Num; ++T)
	{
		const EProgressTree Tree = (EProgressTree)T;
		if (!Progress.GetCurrentResearch(Tree).IsNone() || DrawOfferAlive(Progress, Trees, Tree)) { continue; }

		if (!bPartners) { DrawPartners(World, CivHandle, Partners); bPartners = true; }
		// 能研的（星表顺序）和各自的权重
		TArray<const FProgressNode*> Pool;
		TArray<float> Weights;
		for (const FProgressNode& Node : Trees.GetAllNodes())
		{
			if (Node.Tree != Tree || XWProgress::CanResearch(Node.Id, Progress, Trees) != EResearchResult::Ok) { continue; }
			const float W = DrawWeight(World, Progress, Node, Partners, Specialties);
			if (W <= 0.0f) { continue; }
			Pool.Add(&Node);
			Weights.Add(W);
		}

		// 按权重不放回地抽（世界的「星位图」随机流，确定性）
		TArray<FName>& Offer = Progress.Offer[T];
		Offer.Reset();
		FRandomStream& Stream = World.GetRandom(EXWRandom::StarDraw);
		const int32 Size = FMath::Max(1, World.ProgressParams.OfferSize);
		while (Offer.Num() < Size && Pool.Num() > 0)
		{
			float Total = 0.0f;
			for (float W : Weights) { Total += W; }
			float Roll = Stream.GetFraction() * Total;
			int32 Pick = Pool.Num() - 1;
			for (int32 I = 0; I < Pool.Num(); ++I)
			{
				Roll -= Weights[I];
				if (Roll < 0.0f) { Pick = I; break; }
			}
			Offer.Add(Pool[Pick]->Id);
			Pool.RemoveAt(Pick);
			Weights.RemoveAt(Pick);
		}
	}
}

int32 CountSpread(const FXWWorld& World, FCivilizationHandle Civ, FName Star)
{
	TArray<FCivilizationHandle> Partners;
	DrawPartners(World, Civ, Partners);
	return DrawSpreadCount(World, Partners, Star);
}

float GetCost(const FXWWorld& World, FCivilizationHandle CivHandle, const FProgressNode& Node)
{
	const FCivilization* Civ = World.GetEntities().FindCivilization(CivHandle);
	if (!Civ) { return Node.Cost; }
	const FProgressParams& P = World.ProgressParams;
	const float Spread = FMath::Min(P.SpreadDiscountMax, P.SpreadDiscountPerCiv * CountSpread(World, CivHandle, Node.Id));
	return XWProgress::GetEffectiveCost(Node, Civ->Progress, P) * FMath::Clamp(1.0f - Spread / 100.0f, 0.0f, 1.0f);
}

bool SetDirection(FXWWorld& World, FCivilizationHandle CivHandle, EProgressTree Tree, FName Constellation)
{
	FCivilization* Civ = World.GetEntities().FindCivilization(CivHandle);
	if (!Civ || (int32)Tree >= (int32)EProgressTree::Num) { return false; }
	if (!Constellation.IsNone())
	{
		const FProgressConstellation* C = World.GetTrees().FindConstellation(Constellation);
		if (!C || C->Tree != Tree) { return false; }
	}
	Civ->Progress.Direction[(int32)Tree] = Constellation;
	return true;
}

} // namespace XWStarDraw
