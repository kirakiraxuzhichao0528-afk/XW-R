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

	// --- 1b. 水格离最近陆地几格（近海涉水用）：从全部陆地一起向外广度优先 ---------
	{
		TArray<int32> Queue;
		for (int32 Index = 0; Index < HexCount; ++Index)
		{
			if (Out[Index].Tier >= 0) { Out[Index].LandDistance = 0; Queue.Add(Index); }
			else { Out[Index].LandDistance = 255; }
		}
		for (int32 Head = 0; Head < Queue.Num(); ++Head)
		{
			const int32 Tile = Queue[Head];
			for (int32 D = 0; D < HexDirectionCount; ++D)
			{
				const int32 Nb = Grid.GetNeighbor(Tile, static_cast<EHexDirection>(D));
				if (Nb == INDEX_NONE || Out[Nb].LandDistance != 255 || Out[Tile].LandDistance >= 254) { continue; }
				Out[Nb].LandDistance = Out[Tile].LandDistance + 1;
				Queue.Add(Nb);
			}
		}
	}

	// --- 2. 放坡 ---------------------------------------------------------------
	//   坡只要「伸出去」的形状（用户 2026-10-03）：坡格 S 在高层 H，低边朝 D——
	//   正前方与前方左右两格都是 H-1 层（坡从崖边伸出去，不是凹进去），后方左右两格与正后方都是 H 层的平台、自己不是坡（两边整齐的崖壁）。
	//   另外 TerraceSlopeSpacing 格以内有「连接别的层」的坡就不放（不同层的坡别挤在一起）。
	auto Walkable = [&](int32 Index)
	{
		return Out[Index].Tier >= 0 && Context.HexElevation[Index] != EElevationType::Mountains;
	};
	auto IsProtrudingSite = [&](int32 S, int32 LowDir)
	{
		const int32 H = Out[S].Tier;
		if (H < 1) { return false; }
		for (int32 K = 0; K < HexDirectionCount; ++K)
		{
			const int32 Nb = Grid.GetNeighbor(S, static_cast<EHexDirection>((LowDir + K) % HexDirectionCount));
			if (Nb == INDEX_NONE) { return false; }
			const bool bFront = (K == 0 || K == 1 || K == HexDirectionCount - 1);
			if (bFront ? Out[Nb].Tier != H - 1 : (Out[Nb].Tier != H || Out[Nb].HasSlope())) { return false; }
		}
		const int32 Low = Grid.GetNeighbor(S, static_cast<EHexDirection>(LowDir));
		return Walkable(Low);
	};
	TArray<int32> Nearby;
	auto OtherTierSlopeNear = [&](int32 S)
	{
		if (Params.TerraceSlopeSpacing <= 0) { return false; }
		Nearby.Reset();
		Grid.GetSpiral(S, Params.TerraceSlopeSpacing, Nearby);
		for (int32 T : Nearby) { if (T != S && Out[T].HasSlope() && Out[T].Tier != Out[S].Tier) { return true; } }
		return false;
	};

	const int32 Threshold = FMath::RoundToInt(FMath::Clamp(Params.TerraceSlopeChance, 0.0f, 1.0f) * 1000.0f);
	int32 RandomSlopes = 0;
	TArray<int32> Choices;
	for (int32 Index = 0; Index < HexCount; ++Index)
	{
		const int32 MyTier = Out[Index].Tier;
		if (MyTier < 0 || HasRiver(Index) || (Hash(Index, 61) % 1000) >= Threshold) { continue; }

		Choices.Reset();
		for (int32 D = 0; D < HexDirectionCount; ++D)
		{
			const int32 Nb = Grid.GetNeighbor(Index, static_cast<EHexDirection>(D));
			if (Nb == INDEX_NONE || Out[Nb].Tier != MyTier + 1 || HasRiver(Nb) || Out[Nb].HasSlope()) { continue; }
			if (!IsProtrudingSite(Nb, Opposite(D)) || OtherTierSlopeNear(Nb)) { continue; }
			Choices.Add(D);
		}
		if (Choices.Num() == 0) { continue; }
		const int32 D = Choices[Hash(Index, 67) % Choices.Num()];   // 一个坡底只放一个坡
		Out[Grid.GetNeighbor(Index, static_cast<EHexDirection>(D))].SlopeDir = Opposite(D);   // 从高邻居回看坡底
		++RandomSlopes;
	}

	// --- 3. 补坡 ------------------------------------------------------------
	//   走得通的格：陆地、不是山。先按现有的坡连通，再逐格找「两边分属不同片、差一层」的边补坡——同样只放「伸出去」的形状。
	//   补坡只会**加**通路：高的那格原先不是坡，它对同层邻居照样通，对别的矮邻居本来就是断崖。
	//   形状不合格的就不补，让它接不上（用户 2026-10-03：有些地方上不去没关系，古典时期再加攀岩）。

	FUnionFind Walk(HexCount);
	for (int32 Index = 0; Index < HexCount; ++Index)
	{
		if (!Walkable(Index)) { continue; }
		for (int32 D = 0; D < HexDirectionCount; ++D)
		{
			const int32 Nb = Grid.GetNeighbor(Index, static_cast<EHexDirection>(D));
			if (Nb == INDEX_NONE || !Walkable(Nb)) { continue; }
			if (FTileTerrace::CanStep(Out[Index], Out[Nb], static_cast<uint8>(D))) { Walk.Union(Index, Nb); }
		}
	}

	// 三轮：① 两边都没河、守间距（河边的坡会把河道拧歪）；② 允许有河、守间距；③ 允许有河、不守间距
	//（用户 2026-09-26 定：能走到比画面上的小瑕疵要紧；2026-10-03：间距在连通面前让步，形状不让步）
	int32 PatchedSlopes = 0;
	int32 RiverSlopes = 0;
	for (int32 Round = 0; Round < 3; ++Round)
	{
		const bool bAllowRiver = (Round >= 1);
		const bool bKeepSpacing = (Round <= 1);
		for (int32 Index = 0; Index < HexCount; ++Index)
		{
			if (!Walkable(Index)) { continue; }
			for (int32 D = 0; D < HexDirectionCount; ++D)
			{
				const int32 Nb = Grid.GetNeighbor(Index, static_cast<EHexDirection>(D));
				if (Nb == INDEX_NONE || !Walkable(Nb) || Walk.Find(Index) == Walk.Find(Nb)) { continue; }
				if (Out[Nb].Tier != Out[Index].Tier + 1 || Out[Nb].HasSlope()) { continue; }
				if (!bAllowRiver && (HasRiver(Index) || HasRiver(Nb))) { continue; }
				if (!IsProtrudingSite(Nb, Opposite(D)) || (bKeepSpacing && OtherTierSlopeNear(Nb))) { continue; }

				Out[Nb].SlopeDir = Opposite(D);
				Walk.Union(Index, Nb);
				++(bAllowRiver ? RiverSlopes : PatchedSlopes);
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

	// 每格是不是本块陆地「走得通的主体」那一片：出生点评分用（尽量避开走不出去的高地）
	Context.HexWalkMainPiece.Init(0, HexCount);
	for (int32 Index = 0; Index < HexCount; ++Index)
	{
		if (Walkable(Index) && Walk.Find(Index) == LargestOfLand[Land.Find(Index)]) { Context.HexWalkMainPiece[Index] = 1; }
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
		TEXT("[MapGen] 高度层与坡：可走陆地 %d 格｜随机坡 %d，补坡 %d（其中河边 %d）｜与本块陆地主体不通的平台 %d 片：孤台 %d 格（≤ %d 格），大片 %d 格"),
		LandTiles, RandomSlopes, PatchedSlopes + RiverSlopes, RiverSlopes, SeparatePieces, StrandedTiles,
		Params.TerraceStrandedMaxSize, LargeSeparateTiles);
}
