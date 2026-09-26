// Copyright Epic Games, Inc. All Rights Reserved.

#include "MapGen/Passes/TerracePass.h"

#include "Hex/HexGrid.h"
#include "MapGen/MapGenContext.h"

namespace
{
	/**
	 * 拿格子下标当种子的小散列。
	 * ⚠️ 与 `XWMapRenderer.cpp` 原来挑坡底用的那个逐位一致（Salt 61）—— 改了画面上的坡就全换了位置。
	 */
	int32 Hash(int32 Index, int32 Salt)
	{
		uint32 H = static_cast<uint32>(Index) * 2654435761u
			+ static_cast<uint32>(Salt) * 40503u;
		H ^= (H >> 13);
		H *= 1274126177u;
		H ^= (H >> 16);
		return static_cast<int32>(H & 0x7FFFFFFFu);
	}

	uint8 Opposite(int32 Dir)
	{
		return static_cast<uint8>((Dir + HexDirectionCount / 2) % HexDirectionCount);
	}

	/** 并查集 */
	struct FUnionFind
	{
		TArray<int32> Parent;
		explicit FUnionFind(int32 N) { Parent.SetNumUninitialized(N); for (int32 I = 0; I < N; ++I) { Parent[I] = I; } }
		int32 Find(int32 X) { while (Parent[X] != X) { Parent[X] = Parent[Parent[X]]; X = Parent[X]; } return X; }
		bool Union(int32 A, int32 B)
		{
			A = Find(A); B = Find(B);
			if (A == B) { return false; }
			if (B < A) { Swap(A, B); }   // 小下标当根 —— 确定性
			Parent[B] = A;
			return true;
		}
	};
}

namespace XWTerrace
{

bool CanStepBetween(const FTileTerrace& From, const FTileTerrace& To, EHexDirection FromToDir)
{
	// 水面 -1 层：水与水之间、水与 0 层陆地（海滩）之间能走；更高的岸是断崖
	if (From.Tier < 0 || To.Tier < 0)
	{
		return From.Tier <= 0 && To.Tier <= 0;
	}

	const int32 Diff = To.Tier - From.Tier;
	if (Diff == 0) { return true; }

	const uint8 Dir = static_cast<uint8>(FromToDir);
	if (Diff == 1)  { return To.SlopeDir == Opposite(Dir); }   // 上坡：高的那格的低边朝着我
	if (Diff == -1) { return From.SlopeDir == Dir; }           // 下坡：我脚下是坡，低边朝着要去的那格
	return false;                                               // 差两层以上：断崖
}

} // namespace XWTerrace

void FTerracePass::Execute(FMapGenContext& Context)
{
	const FMapGenParams& Params = Context.GetParams();
	const FHexGrid Grid(Params.HexWidth, Params.HexHeight);
	const int32 HexCount = Grid.GetTileCount();

	Context.HexTerrace.Reset();
	Context.HexTerrace.SetNum(HexCount);
	if (Context.HexHeight.Num() != HexCount || Context.HexTerrain.Num() != HexCount) { return; }

	TArray<FTileTerrace>& Out = Context.HexTerrace;
	const int32 MaxTiers = FMath::Max(Params.TerraceMaxTiers, 1);
	const float Exponent = FMath::Max(Params.TerraceHeightExponent, 0.01f);

	auto HasRiver = [&Context](int32 Index)
	{
		return Context.HexRiverEdges.IsValidIndex(Index) && Context.HexRiverEdges[Index] != 0;
	};

	// --- 1. 高度层 ---------------------------------------------------------
	for (int32 Index = 0; Index < HexCount; ++Index)
	{
		if (IsWaterTerrain(Context.HexTerrain[Index]))
		{
			Out[Index].Tier = -1;
			continue;
		}
		const float Sea = Context.HexSeaLevel;
		const float AboveSea = FMath::Clamp(
			(Context.HexHeight[Index] - Sea) / FMath::Max(1.0f - Sea, 0.001f), 0.0f, 1.0f);
		Out[Index].Tier = static_cast<int8>(FMath::Clamp(
			FMath::RoundToInt(FMath::Pow(AboveSea, Exponent) * MaxTiers), 0, MaxTiers));
	}

	// --- 2. 放坡（与渲染器原做法一致）--------------------------------------
	const int32 Threshold = FMath::RoundToInt(FMath::Clamp(Params.TerraceSlopeChance, 0.0f, 1.0f) * 1000.0f);
	int32 RandomSlopes = 0;
	for (int32 Index = 0; Index < HexCount; ++Index)
	{
		const int32 MyTier = Out[Index].Tier;
		if (MyTier < 0 || HasRiver(Index) || (Hash(Index, 61) % 1000) >= Threshold) { continue; }

		for (int32 D = 0; D < HexDirectionCount; ++D)
		{
			const int32 Nb = Grid.GetNeighbor(Index, static_cast<EHexDirection>(D));
			if (Nb == INDEX_NONE || Out[Nb].Tier != MyTier + 1 || HasRiver(Nb) || Out[Nb].HasSlope()) { continue; }
			Out[Nb].SlopeDir = Opposite(D);   // 从高邻居回看坡底
			++RandomSlopes;
		}
	}

	// --- 3. 补坡 ------------------------------------------------------------
	//   走得通的格：陆地、不是山。先按现有的坡连通，再逐格找「两边分属不同片、差一层、都没河」的边补坡。
	//   补坡只会**加**通路：高的那格原先不是坡，它对同层邻居照样通，对别的矮邻居本来就是断崖。
	auto Walkable = [&](int32 Index)
	{
		return Out[Index].Tier >= 0 && Context.HexElevation[Index] != EElevationType::Mountains;
	};

	FUnionFind Walk(HexCount);
	for (int32 Index = 0; Index < HexCount; ++Index)
	{
		if (!Walkable(Index)) { continue; }
		for (int32 D = 0; D < HexDirectionCount; ++D)
		{
			const int32 Nb = Grid.GetNeighbor(Index, static_cast<EHexDirection>(D));
			if (Nb == INDEX_NONE || !Walkable(Nb)) { continue; }
			if (XWTerrace::CanStepBetween(Out[Index], Out[Nb], static_cast<EHexDirection>(D))) { Walk.Union(Index, Nb); }
		}
	}

	int32 PatchedSlopes = 0;
	for (int32 Index = 0; Index < HexCount; ++Index)
	{
		if (!Walkable(Index)) { continue; }
		for (int32 D = 0; D < HexDirectionCount; ++D)
		{
			const int32 Nb = Grid.GetNeighbor(Index, static_cast<EHexDirection>(D));
			if (Nb == INDEX_NONE || !Walkable(Nb) || Walk.Find(Index) == Walk.Find(Nb)) { continue; }
			if (Out[Nb].Tier != Out[Index].Tier + 1 || Out[Nb].HasSlope() || HasRiver(Index) || HasRiver(Nb)) { continue; }

			Out[Nb].SlopeDir = Opposite(D);
			Walk.Union(Index, Nb);
			++PatchedSlopes;
		}
	}

	// 读数：若允许在有河的格子上补坡，还能多接上几片（只数，不改）
	int32 RiverBlocked = 0;
	{
		FUnionFind Probe = Walk;
		for (int32 Index = 0; Index < HexCount; ++Index)
		{
			if (!Walkable(Index)) { continue; }
			for (int32 D = 0; D < HexDirectionCount; ++D)
			{
				const int32 Nb = Grid.GetNeighbor(Index, static_cast<EHexDirection>(D));
				if (Nb == INDEX_NONE || !Walkable(Nb) || Probe.Find(Index) == Probe.Find(Nb)) { continue; }
				if (Out[Nb].Tier != Out[Index].Tier + 1 || Out[Nb].HasSlope()) { continue; }
				Probe.Union(Index, Nb);
				++RiverBlocked;
			}
		}
	}

	// --- 4. 孤台 ------------------------------------------------------------
	//   一块陆地（陆地相邻即连，山也算）上最大的那片是主体；其余接不上的小片（≤ 上限）按山处理。
	//   大片的留着 —— 那是被山脉 / 断崖隔开的另一片天地，与岛同理，不是「孤台」。
	FUnionFind Land(HexCount);
	for (int32 Index = 0; Index < HexCount; ++Index)
	{
		if (Out[Index].Tier < 0) { continue; }
		for (int32 D = 0; D < HexDirectionCount; ++D)
		{
			const int32 Nb = Grid.GetNeighbor(Index, static_cast<EHexDirection>(D));
			if (Nb != INDEX_NONE && Out[Nb].Tier >= 0) { Land.Union(Index, Nb); }
		}
	}

	TMap<int32, int32> PieceSize;       // 走得通的片 → 格数
	TMap<int32, int32> LargestOfLand;   // 陆地 → 最大那片的根
	for (int32 Index = 0; Index < HexCount; ++Index)
	{
		if (Walkable(Index)) { ++PieceSize.FindOrAdd(Walk.Find(Index)); }
	}
	for (int32 Index = 0; Index < HexCount; ++Index)
	{
		if (!Walkable(Index)) { continue; }
		const int32 Piece = Walk.Find(Index);
		int32& Best = LargestOfLand.FindOrAdd(Land.Find(Index), Piece);
		if (PieceSize[Piece] > PieceSize[Best]) { Best = Piece; }
	}

	int32 StrandedTiles = 0;
	int32 SeparatePieces = 0;
	int32 LargeSeparateTiles = 0;
	int32 LandTiles = 0;
	TSet<int32> Counted;
	for (int32 Index = 0; Index < HexCount; ++Index)
	{
		if (!Walkable(Index)) { continue; }
		++LandTiles;
		const int32 Piece = Walk.Find(Index);
		if (Piece == LargestOfLand[Land.Find(Index)]) { continue; }
		if (PieceSize[Piece] > Params.TerraceStrandedMaxSize) { ++LargeSeparateTiles; }
		if (!Counted.Contains(Piece)) { Counted.Add(Piece); ++SeparatePieces; }
		if (PieceSize[Piece] <= Params.TerraceStrandedMaxSize)
		{
			Out[Index].bStranded = 1;
			++StrandedTiles;
		}
	}

	UE_LOG(LogTemp, Log,
		TEXT("[MapGen] 高度层与坡：可走陆地 %d 格｜随机坡 %d，补坡 %d（河挡住、若放开还能多接 %d 片）｜与本块陆地主体不通的平台 %d 片：孤台 %d 格（≤ %d 格），大片 %d 格"),
		LandTiles, RandomSlopes, PatchedSlopes, RiverBlocked, SeparatePieces, StrandedTiles,
		Params.TerraceStrandedMaxSize, LargeSeparateTiles);
}
