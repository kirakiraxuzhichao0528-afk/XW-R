// Copyright Epic Games, Inc. All Rights Reserved.

#include "UI/XWLens.h"

#include "UI/XWStyle.h"

#include "Entity/CityRegistry.h"
#include "Entity/CivilizationTypes.h"
#include "Entity/DistrictRegistry.h"
#include "Entity/EntityRegistry.h"
#include "Entity/GodRegistry.h"
#include "Progress/CivilizationProgress.h"
#include "Progress/ProgressTree.h"
#include "Vision/CivilizationKnowledge.h"
#include "World/AIRules.h"
#include "World/ImprovementTypes.h"
#include "World/Improving.h"
#include "World/Missionary.h"
#include "World/OuterGods.h"
#include "World/ResourceTypes.h"
#include "World/XWWorld.h"
#include "World/YieldTypes.h"
#include "Core/XWText.h"

const TCHAR* GetLensId(EXWLens Lens)
{
	switch (Lens)
	{
	case EXWLens::None:    return TEXT("None");
	case EXWLens::Improve: return TEXT("Improve");
	case EXWLens::Faith:   return TEXT("Faith");
	case EXWLens::Posts:   return TEXT("Posts");
	default:               return TEXT("Unknown");
	}
}

namespace
{
	/** 两份产出的差写成「+2 食物 +1 生产力」（只写有变化的） */
	FString DescribeDelta(const FYields& Before, const FYields& After)
	{
		TArray<FString> Parts;
		for (int32 I = 0; I < (int32)EYieldType::Num; ++I)
		{
			const float D = After.Get((EYieldType)I) - Before.Get((EYieldType)I);
			if (FMath::Abs(D) >= 0.05f) { Parts.Add(FString::Printf(TEXT("%+.0f %s"), D, GetYieldName((EYieldType)I))); }
		}
		return Parts.Num() > 0 ? FString::Join(Parts, TEXT(" ")) : XWText::Str(TEXT("Lens.NoChange"));
	}

	/** 哪个星位图节点解锁这种改良（没有返回空） */
	FString UnlockNodeOf(const FXWWorld& World, FName ImprovementId)
	{
		for (const FProgressNode& N : World.GetTrees().GetAllNodes())
		{
			for (const FProgressUnlock& U : N.Unlocks) { if (U.Type == EUnlockType::Improvement && U.Id == ImprovementId) { return N.DisplayName; } }
		}
		return FString();
	}

	/** 地形对不对得上（照 `XWImprove::CanBuildAt` 的地形那几条；还没研究的改良用它判断「研究了能不能建」） */
	bool TerrainFits(const FXWWorld& World, const FCivilization& Civ, const FTile& Tile, int32 TileIndex, const FImprovementDef& Def)
	{
		if (Tile.Improvement.IsValid() || World.GetDistricts().HasDistrictAt(TileIndex)) { return false; }
		if (Tile.Landmark.IsValid() || World.GetMap().HasConstructedWonder(TileIndex)) { return false; }
		const FResourceDefinition* R = Tile.Resource.IsValid() ? XWResources::Find(Tile.Resource) : nullptr;
		const bool bResource = R && XWResources::IsVisibleTo(*R, &Civ.Progress) && Def.Improves(R->Name);
		if (Def.bRequiresResource && !bResource) { return false; }
		return bResource || Def.MatchesTerrain(Tile.Terrain, Tile.Feature, Tile.Elevation);
	}

	void BuildImprove(const FXWWorld& World, FCivilizationHandle CivHandle, FXWLensData& Out)
	{
		const FCivilization* Civ = World.GetEntities().FindCivilization(CivHandle);
		const FCivilizationKnowledge* Knowledge = World.GetKnowledge(CivHandle);
		if (!Civ || !Knowledge) { return; }
		const FYieldTable& Table = FYieldTable::GetPlaceholder();
		TArray<FCityHandle> Cities;
		World.GetCities().GetCitiesOf(CivHandle, Cities);
		for (FCityHandle CityHandle : Cities)
		{
			const FCity* City = World.GetCities().Find(CityHandle);
			if (!City) { continue; }
			TArray<int32> Tiles = City->OwnedTiles;
			Tiles.Sort();
			for (int32 TileIndex : Tiles)
			{
				if (TileIndex == City->CenterTile || !Knowledge->IsExplored(TileIndex)) { continue; }
				const FTile& Seen = Knowledge->GetBelievedMap().GetTile(TileIndex);
				TArray<FString>& Lines = Out.Hover.FindOrAdd(TileIndex);
				if (World.GetDistricts().HasDistrictAt(TileIndex)) { Lines.Add(XWText::Str(TEXT("Lens.DistrictHere"))); continue; }
				if (const FImprovementDef* Have = XWImprovements::Find(Seen.Improvement))   // 已经有改良：写名字，暗一档
				{
					Out.Fills.Add(TileIndex, FLinearColor(0.45f, 0.45f, 0.50f, 0.22f));
					FXWHighlightMarker& M = Out.Markers.AddDefaulted_GetRef();
					M.Tile = TileIndex;
					M.Label = Have->DisplayName;
					M.Color = XWColors::PaperDim;
					Lines.Add(XWText::Fmt(TEXT("Lens.HasImprovement"), TEXT("Name"), FText::FromString(Have->DisplayName), TEXT("Pillaged"), FText::FromString(Seen.bImprovementPillaged ? XWText::Str(TEXT("Lens.Pillaged")) : FString())));
					continue;
				}
				const FYields Before = Table.ComputeTileYields(Seen, &Civ->Progress);
				const float BeforeW = XWAIRules::WeightedYield(Before, Civ);
				const FResourceDefinition* R = Seen.Resource.IsValid() ? XWResources::Find(Seen.Resource) : nullptr;
				const bool bSeeResource = R && XWResources::IsVisibleTo(*R, &Civ->Progress);
				const FImprovementDef* Best = nullptr;
				float BestGain = 0.0f;
				FString BestText;
				for (const FImprovementDef& Def : XWImprovements::GetAll())
				{
					const EImproveResult Can = XWImprove::CanBuildAt(World, CivHandle, TileIndex, Def.Id);
					const bool bForResource = bSeeResource && Def.Improves(R->Name);
					if (Can == EImproveResult::Ok)
					{
						FTile After = Seen;
						After.Improvement = XWImprovements::FindId(Def.Id);
						After.bImprovementPillaged = false;
						const FYields AfterY = Table.ComputeTileYields(After, &Civ->Progress);
						const float Gain = XWAIRules::WeightedYield(AfterY, Civ) - BeforeW;
						const FString Delta = DescribeDelta(Before, AfterY);
						Lines.Add(XWText::Fmt(TEXT("Lens.ImproveOption"), TEXT("Name"), FText::FromString(Def.DisplayName), TEXT("Delta"), FText::FromString(Delta), TEXT("Gold"), XWText::Num(XWImprove::IsDoctrineConversion(World, TileIndex, Def.Id) ? 0.0f : XWImprove::GetGoldCost(World, Def.Id)), TEXT("Resource"), FText::FromString(bForResource ? XWText::Fmt(TEXT("Lens.ForResource"), TEXT("Resource"), FText::FromString(R->DisplayName)) : FString())));
						if (!Best || Gain > BestGain) { Best = &Def; BestGain = Gain; BestText = Delta; }
					}
					else if (Can == EImproveResult::NotUnlocked && TerrainFits(World, *Civ, Seen, TileIndex, Def))
					{
						const FString Node = UnlockNodeOf(World, Def.Id);
						Lines.Add(XWText::Fmt(TEXT("Lens.ImproveLocked"), TEXT("Name"), FText::FromString(Def.DisplayName), TEXT("Node"), FText::FromString(Node.IsEmpty() ? Def.Id.ToString() : Node), TEXT("Resource"), FText::FromString(bForResource ? XWText::Fmt(TEXT("Lens.ForResource"), TEXT("Resource"), FText::FromString(R->DisplayName)) : FString())));
					}
					else if (Can == EImproveResult::TileReserved) { Lines.AddUnique(XWText::Str(TEXT("Lens.TileReserved"))); }
				}
				if (Best)
				{
					// 收益高低上色：≥ 3 亮金、≥ 1.5 金、> 0 米白、否则暗
					const FLinearColor Band = BestGain >= 3.0f ? XWColors::GoldHi : BestGain >= 1.5f ? XWColors::Gold : BestGain > 0.0f ? XWColors::Paper : XWColors::PaperDim;
					FLinearColor Fill = Band;
					Fill.A = 0.30f;
					Out.Fills.Add(TileIndex, Fill);
					FXWHighlightMarker& M = Out.Markers.AddDefaulted_GetRef();
					M.Tile = TileIndex;
					M.Label = FString::Printf(TEXT("%s %s"), *Best->DisplayName, *BestText);
					M.Color = Band;
				}
				else if (Lines.Num() > 0)
				{
					Out.Fills.Add(TileIndex, FLinearColor(0.40f, 0.40f, 0.40f, 0.18f));   // 只有要研究的：灰
				}
				if (bSeeResource) { Lines.Insert(XWText::Fmt(TEXT("Lens.Resource"), TEXT("Name"), FText::FromString(R->DisplayName)), 0); }
				if (Lines.Num() == 0) { Out.Hover.Remove(TileIndex); }
			}
		}
	}

	/** 岗位透镜（L9c 神授，2026-11-01 用户定）：本国城里每块在耕的地写是谁（锁了的标锁），区域写专家；点一格开小卡挑人、锁岗 */
	void BuildPosts(const FXWWorld& World, FCivilizationHandle CivHandle, FXWLensData& Out)
	{
		TArray<FCityHandle> Cities;
		World.GetCities().GetCitiesOf(CivHandle, Cities);
		for (FCityHandle H : Cities)
		{
			const FCity* City = World.GetCities().Find(H);
			if (!City) { continue; }
			for (int32 T : City->OwnedTiles) { Out.Fills.Add(T, FLinearColor(0.45f, 0.45f, 0.50f, 0.12f)); }
			for (const TPair<FPersonHandle, int32>& W : City->WorkAssignments)
			{
				const FPerson* P = World.GetEntities().FindPerson(W.Key);
				if (!P) { continue; }
				Out.Fills.Add(W.Value, P->bPostLocked ? FLinearColor(0.91f, 0.73f, 0.29f, 0.35f) : FLinearColor(0.35f, 0.65f, 0.45f, 0.28f));
				FXWHighlightMarker& M = Out.Markers.AddDefaulted_GetRef();
				M.Tile = W.Value;
				M.Label = P->bPostLocked ? XWText::Fmt(TEXT("Lens.PostLocked"), TEXT("Name"), FText::FromString(P->Name)) : P->Name;
				M.Color = P->bPostLocked ? XWColors::Gold : XWColors::Paper;
			}
			TArray<FDistrictHandle> Districts;
			World.GetDistricts().GetDistrictsOf(H, Districts);
			for (FDistrictHandle D : Districts)
			{
				const FDistrict* Dist = World.GetDistricts().Find(D);
				if (!Dist || World.GetDistricts().GetSpecialistSlots(D) <= 0) { continue; }
				FString Names;
				for (FPersonHandle S : Dist->Specialists) { if (const FPerson* P = World.GetEntities().FindPerson(S)) { Names += (Names.IsEmpty() ? FString() : FString(TEXT(" "))) + (P->bPostLocked ? XWText::Fmt(TEXT("Lens.PostLocked"), TEXT("Name"), FText::FromString(P->Name)) : P->Name); } }
				FXWHighlightMarker& M = Out.Markers.AddDefaulted_GetRef();
				M.Tile = Dist->TileIndex;
				M.Label = XWText::Fmt(TEXT("Lens.PostSpecialists"), TEXT("Count"), XWText::Int(Dist->Specialists.Num()), TEXT("Slots"), XWText::Int(World.GetDistricts().GetSpecialistSlots(D)), TEXT("Names"), FText::FromString(Names));
				M.Color = XWColors::Paper;
			}
		}
	}

	void BuildFaith(const FXWWorld& World, FCivilizationHandle CivHandle, FXWLensData& Out)
	{
		const FCivilizationKnowledge* Knowledge = World.GetKnowledge(CivHandle);
		if (!Knowledge) { return; }
		TArray<FCityHandle> Cities;
		World.GetCities().GetAllCities(Cities);
		for (FCityHandle H : Cities)
		{
			const FCity* City = World.GetCities().Find(H);
			if (!City || !Knowledge->IsExplored(City->CenterTile)) { continue; }   // 只看见过城中心的城
			const FGodHandle Major = XWMissionary::GetMajorityGod(World, H);
			const FGod* God = World.GetGods().Find(Major);
			const bool bOwn = City->Civilization == CivHandle;
			for (int32 T : City->OwnedTiles) { if (Knowledge->IsExplored(T)) { Out.Fills.Add(T, God ? XWLens::GodColor(Major, 0.22f) : FLinearColor(0.5f, 0.5f, 0.5f, 0.12f)); } }
			FXWHighlightMarker& M = Out.Markers.AddDefaulted_GetRef();
			M.Tile = City->CenterTile;
			M.Label = God ? XWText::Fmt(TEXT("Lens.Majority"), TEXT("God"), FText::FromString(God->Name)) : XWText::Str(TEXT("Lens.NoMajority"));
			M.Color = God ? XWLens::GodColor(Major) : XWColors::PaperDim;
			TArray<FString>& Lines = Out.Hover.FindOrAdd(City->CenterTile);
			Lines.Add(XWText::Fmt(TEXT("Lens.CityFaith"), TEXT("City"), FText::FromString(City->Name), TEXT("Faith"), FText::FromString(God ? XWText::Fmt(TEXT("Lens.MajorityFaith"), TEXT("God"), FText::FromString(God->Name)) : XWText::Str(TEXT("Lens.NoMajorityFaith")))));
			if (bOwn) { Lines.Add(XWLens::DescribeCityFaith(World, H)); }   // 本国的城才给人数（别国等外交情报，用户 10-11 定）
			if (City->UnrestGod.IsSet()) { if (const FGod* U = World.GetGods().Find(City->UnrestGod)) { Lines.Add(XWText::Fmt(TEXT("Lens.Unrest"), TEXT("God"), FText::FromString(U->Name))); } }
		}
		// 外神的呓语圈（犹格没有）
		const int32 Radius = XWOuterGods::GetWhisperRadius(World);
		World.GetGods().ForEachGod([&](FGodHandle H, const FGod& G)
		{
			if (G.bIsPlayerGod || !G.HasProjection() || !G.IsAlive()) { return; }
			FXWLensRing& Ring = Out.Rings.AddDefaulted_GetRef();
			Ring.Id = FName(*FString::Printf(TEXT("Lens.Murmur.%d"), H.Index));
			World.GetGrid().GetSpiral(G.ProjectionTile, Radius, Ring.Tiles);
			Ring.Color = XWLens::GodColor(H, 0.8f);
			TArray<FString>& Lines = Out.Hover.FindOrAdd(G.ProjectionTile);
			Lines.Add(XWText::Fmt(TEXT("Lens.MurmurRing"), TEXT("God"), FText::FromString(G.Name), TEXT("Radius"), XWText::Int(Radius)));
		});
	}
}

FLinearColor XWLens::GodColor(FGodHandle God, float Alpha)
{
	static const FColor Palette[] = {
		FColor(0xD0, 0x4A, 0x36), FColor(0x3F, 0xB8, 0xD8), FColor(0x5C, 0xC0, 0x5A), FColor(0xB0, 0x6C, 0xD8), FColor(0xE6, 0xC2, 0x7A),
		FColor(0xE0, 0x7B, 0x39), FColor(0x4A, 0x6F, 0xD8), FColor(0xD8, 0x5A, 0x9A), FColor(0x8A, 0xC8, 0xB0), FColor(0xC8, 0xC8, 0xC8) };
	FLinearColor C = FLinearColor::FromSRGBColor(Palette[FMath::Abs(God.Index) % UE_ARRAY_COUNT(Palette)]);
	C.A = Alpha;
	return C;
}

FString XWLens::DescribeCityFaith(const FXWWorld& World, FCityHandle CityHandle)
{
	const FCity* City = World.GetCities().Find(CityHandle);
	if (!City) { return FString(); }
	TArray<TPair<FGodHandle, int32>> Counts;
	int32 None = 0;
	for (FPersonHandle H : City->Citizens)
	{
		const FPerson* P = World.GetEntities().FindPerson(H);
		if (!P) { continue; }
		if (!P->MainGod.IsSet()) { ++None; continue; }
		TPair<FGodHandle, int32>* Found = Counts.FindByPredicate([P](const TPair<FGodHandle, int32>& C) { return C.Key == P->MainGod; });
		if (Found) { ++Found->Value; } else { Counts.Add({ P->MainGod, 1 }); }
	}
	Counts.Sort([](const TPair<FGodHandle, int32>& A, const TPair<FGodHandle, int32>& B) { return A.Value != B.Value ? A.Value > B.Value : A.Key.Index < B.Key.Index; });
	TArray<FString> Parts;
	for (const TPair<FGodHandle, int32>& C : Counts)
	{
		const FGod* G = World.GetGods().Find(C.Key);
		Parts.Add(XWText::Fmt(TEXT("Lens.Believers"), TEXT("God"), FText::FromString(G ? G->Name : FString(TEXT("?"))), TEXT("Count"), XWText::Int(C.Value)));
	}
	Parts.Add(XWText::Fmt(TEXT("Lens.Faithless"), TEXT("Count"), XWText::Int(None)));
	return FString::Join(Parts, TEXT(" · "));
}

void XWLens::Build(const FXWWorld& World, FCivilizationHandle Civ, EXWLens Lens, FXWLensData& Out)
{
	Out = FXWLensData();
	Out.Lens = Lens;
	if (Lens == EXWLens::Improve) { BuildImprove(World, Civ, Out); }
	else if (Lens == EXWLens::Faith) { BuildFaith(World, Civ, Out); }
	else if (Lens == EXWLens::Posts) { BuildPosts(World, Civ, Out); }
}
