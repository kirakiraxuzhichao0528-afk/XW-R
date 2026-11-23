// Copyright Epic Games, Inc. All Rights Reserved.

#include "MapGen/Passes/TerracePass.h"

#include "Hex/HexGrid.h"
#include "MapGen/MapGenContext.h"
#include "Core/XWLog.h"

namespace
{
	/**
	 * 拿格子下标当种子的小散列。
	 * ⚠️ 改了它（或挑坡底用的 Salt 61 / 67），坡就全换了位置，地图随之改变。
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

	/** 这道工序各步共用的引用与判断 */
	struct FTerraceScope
	{
		FMapGenContext& Context;
		const FMapGenParams& Params;
		const FHexGrid& Grid;
		TArray<FTileTerrace>& Out;
		int32 HexCount = 0;
		TArray<int32> Nearby;   // OtherTierSlopeNear 复用的缓冲

		bool HasRiver(int32 Index) const
		{
			return Context.HexRiverEdges.IsValidIndex(Index) && Context.HexRiverEdges[Index] != 0;
		}

		bool IsLand(int32 Index) const { return !IsWaterTerrain(Context.HexTerrain[Index]); }

		bool Walkable(int32 Index) const
		{
			return Out[Index].Tier >= 0 && Context.HexElevation[Index] != EElevationType::Mountains;
		}

		/** 坡格 S 低边朝 LowDir 时是不是「伸出去」的形状：前三格低一层，后三格同层、不是坡，坡底能走 */
		bool IsProtrudingSite(int32 S, int32 LowDir) const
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
		}

		/** TerraceSlopeSpacing 格以内有没有「连接别的层」的坡 */
		bool OtherTierSlopeNear(int32 S)
		{
			if (Params.TerraceSlopeSpacing <= 0) { return false; }
			Nearby.Reset();
			Grid.GetSpiral(S, Params.TerraceSlopeSpacing, Nearby);
			for (int32 T : Nearby) { if (T != S && Out[T].HasSlope() && Out[T].Tier != Out[S].Tier) { return true; } }
			return false;
		}
	};

	/** 日志里的统计 */
	struct FTerraceStats
	{
		int32 ShapeSites = 0;
		int32 EdgeTiles = 0;
		int32 RandomSlopes = 0;
		int32 PatchedSlopes = 0;
		int32 RiverSlopes = 0;
		int32 CarvedSlopes = 0;
		int32 CarvedTiles = 0;
		int32 StrandedTiles = 0;
		int32 SeparatePieces = 0;
		int32 LargeSeparateTiles = 0;
		int32 LandTiles = 0;
		int32 CutByMountains = 0;
	};

	/** 1a. 先模糊：每格高度和周围 TerraceBlurRadius 格内的陆地取平均（水不算，岸边不被拉低） */
	void BlurLandHeight(const FTerraceScope& S, TArray<float>& Height)
	{
		if (S.Params.TerraceBlurRadius > 0)
		{
			TArray<int32> Disk;
			for (int32 Index = 0; Index < S.HexCount; ++Index)
			{
				if (!S.IsLand(Index)) { continue; }
				Disk.Reset();
				S.Grid.GetSpiral(Index, S.Params.TerraceBlurRadius, Disk);
				float Sum = 0.0f;
				int32 Count = 0;
				for (int32 T : Disk) { if (S.IsLand(T)) { Sum += S.Context.HexHeight[T]; ++Count; } }
				Height[Index] = Count > 0 ? Sum / Count : S.Context.HexHeight[Index];
			}
		}
	}

	/** 1b. 分层：海面以上的高度过一道曲线，量化到 0..MaxTiers；水面 -1 */
	void QuantizeTiers(FTerraceScope& S, const TArray<float>& Height, int32 MaxTiers, float Exponent)
	{
		for (int32 Index = 0; Index < S.HexCount; ++Index)
		{
			if (!S.IsLand(Index))
			{
				S.Out[Index].Tier = -1;
				continue;
			}
			const float Sea = S.Context.HexSeaLevel;
			const float AboveSea = FMath::Clamp(
				(Height[Index] - Sea) / FMath::Max(1.0f - Sea, 0.001f), 0.0f, 1.0f);
			S.Out[Index].Tier = static_cast<int8>(FMath::Clamp(
				FMath::RoundToInt(FMath::Pow(AboveSea, Exponent) * MaxTiers), 0, MaxTiers));
		}
	}

	/** 1c. 多数邻居平滑：六个邻格里有 4 个以上（只数陆地）同属另一层，就改成那一层。每轮先算完再一起改（与遍历顺序无关） */
	void SmoothTiersByMajority(FTerraceScope& S)
	{
		TArray<FTileTerrace>& Out = S.Out;
		for (int32 Pass = 0; Pass < S.Params.TerraceSmoothPasses; ++Pass)
		{
			TArray<int8> Next;
			Next.SetNumUninitialized(S.HexCount);
			int32 Changed = 0;
			for (int32 Index = 0; Index < S.HexCount; ++Index)
			{
				Next[Index] = Out[Index].Tier;
				if (!S.IsLand(Index)) { continue; }
				int32 Counts[32] = {};
				for (int32 D = 0; D < HexDirectionCount; ++D)
				{
					const int32 Nb = S.Grid.GetNeighbor(Index, static_cast<EHexDirection>(D));
					if (Nb != INDEX_NONE && S.IsLand(Nb) && Out[Nb].Tier >= 0 && Out[Nb].Tier < 32) { ++Counts[Out[Nb].Tier]; }
				}
				for (int32 T = 0; T < 32; ++T)
				{
					if (T != Out[Index].Tier && Counts[T] >= 4) { Next[Index] = static_cast<int8>(T); ++Changed; break; }
				}
			}
			for (int32 Index = 0; Index < S.HexCount; ++Index) { Out[Index].Tier = Next[Index]; }
			if (Changed == 0) { break; }
		}
	}

	/**
	 * 1c'. 低地台地（方山、孤丘：平原里也要高低错落）：在低层、不在大平原里、没有河的平地上，
	 *      互相隔开地挑几处，把 3 ~ MesaMaxTiles 格抬高一层（后面的落差限制、坡与补坡照常处理，走得上去）
	 */
	void RaiseMesas(FTerraceScope& S, int32 MaxTiers)
	{
		FMapGenContext& Context = S.Context;
		const FMapGenParams& Params = S.Params;
		const FHexGrid& Grid = S.Grid;
		TArray<FTileTerrace>& Out = S.Out;
		const int32 HexCount = S.HexCount;

		if (Params.MesaPerLand > 0.0f && Context.HexBasin.Num() == HexCount)
		{
			auto Hash = [](int32 Index) { return (static_cast<uint32>(Index) * 2654435761u) ^ 0x6D2B79F5u; };
			auto Candidate = [&](int32 Index)
			{
				return S.IsLand(Index) && Context.HexElevation[Index] != EElevationType::Mountains && !Context.HexBasin[Index] && !S.HasRiver(Index)
					&& Out[Index].Tier >= 0 && Out[Index].Tier <= 1 && Out[Index].Tier < MaxTiers;
			};
			int32 LandTiles = 0;
			TArray<int32> Order;
			for (int32 Index = 0; Index < HexCount; ++Index)
			{
				if (!S.IsLand(Index)) { continue; }
				++LandTiles;
				if (!Candidate(Index)) { continue; }
				bool bInland = true;
				for (int32 D = 0; D < HexDirectionCount && bInland; ++D) { const int32 Nb = Grid.GetNeighbor(Index, static_cast<EHexDirection>(D)); bInland = Nb != INDEX_NONE && S.IsLand(Nb); }
				if (bInland) { Order.Add(Index); }
			}
			Order.Sort([&Hash](int32 A, int32 B) { return Hash(A) != Hash(B) ? Hash(A) < Hash(B) : A < B; });
			const int32 Want = FMath::RoundToInt(Params.MesaPerLand * LandTiles);
			TArray<int32> Placed, Disk;
			for (int32 Index : Order)
			{
				if (Placed.Num() >= Want) { break; }
				bool bFar = true;
				for (int32 P : Placed) { if (Grid.GetDistance(P, Index) < Params.MesaSpacing) { bFar = false; break; } }
				if (!bFar) { continue; }
				const int32 Size = 3 + static_cast<int32>((Hash(Index) >> 8) % static_cast<uint32>(FMath::Max(1, Params.MesaMaxTiles - 2)));
				const int8 Tier = Out[Index].Tier;
				Disk.Reset();
				Grid.GetSpiral(Index, 1, Disk);
				TArray<int32> Body;
				for (int32 T : Disk) { if (Body.Num() < Size && Candidate(T) && Out[T].Tier == Tier) { Body.Add(T); } }
				if (Body.Num() < 3) { continue; }
				for (int32 T : Body) { Out[T].Tier = static_cast<int8>(Tier + 1); }
				Placed.Add(Index);
			}
		}
	}

	/**
	 * 1c''. 河谷（DevDocs/5-Flow/Plans/河流.md）：两侧都是陆地的河边，高的那格隔河的邻格全都比它低时，
	 *       削到那些邻格里最高的一层。只削一遍、按削之前的层算，不往上游传——河每往下跌一层，必有一条河边夹在一高一低之间，
	 *       那一条留着画成跌水；这里只抹掉河沿着台地边走的长段（不然整面崖壁都画成水）。削完交给下面的「限制相邻落差」，外面一圈跟着降
	 */
	void CarveRiverValleys(FTerraceScope& S)
	{
		FMapGenContext& Context = S.Context;
		TArray<FTileTerrace>& Out = S.Out;
		const int32 HexCount = S.HexCount;

		Context.RiverValleyLowered = 0;
		if (S.Params.TerraceRiverValley > 0 && Context.HexRiverEdges.Num() == HexCount)
		{
			TArray<int8> Before;
			Before.SetNumUninitialized(HexCount);
			for (int32 Index = 0; Index < HexCount; ++Index) { Before[Index] = Out[Index].Tier; }
			for (int32 Index = 0; Index < HexCount; ++Index)
			{
				const uint8 Bits = Context.HexRiverEdges[Index];
				if (Bits == 0 || !S.IsLand(Index)) { continue; }
				int32 Highest = INDEX_NONE;
				for (int32 D = 0; D < HexDirectionCount; ++D)
				{
					if ((Bits & (1u << D)) == 0) { continue; }
					const int32 Nb = S.Grid.GetNeighbor(Index, static_cast<EHexDirection>(D));
					if (Nb != INDEX_NONE && S.IsLand(Nb)) { Highest = FMath::Max<int32>(Highest, Before[Nb]); }
				}
				if (Highest != INDEX_NONE && Highest < Before[Index])
				{
					Out[Index].Tier = static_cast<int8>(Highest);
					++Context.RiverValleyLowered;
				}
			}
			UE_LOG(LogXWCore, Log, TEXT("[XW.MapGen] River valley: lowered %d tiles"), Context.RiverValleyLowered);
		}
	}

	/** 1d. 限制相邻落差：两格都是能走的陆地（不是山）时最多差 TerraceMaxStep 层，高的往下削，直到不再变。挨着山、挨着水的断崖不管 */
	void LimitAdjacentTierStep(FTerraceScope& S)
	{
		TArray<FTileTerrace>& Out = S.Out;
		if (S.Params.TerraceMaxStep > 0)
		{
			auto LandNotMountain = [&](int32 Index) { return S.IsLand(Index) && S.Context.HexElevation[Index] != EElevationType::Mountains; };
			for (int32 Guard = 0; Guard < 64; ++Guard)
			{
				int32 Lowered = 0;
				for (int32 Index = 0; Index < S.HexCount; ++Index)
				{
					if (!LandNotMountain(Index)) { continue; }
					for (int32 D = 0; D < HexDirectionCount; ++D)
					{
						const int32 Nb = S.Grid.GetNeighbor(Index, static_cast<EHexDirection>(D));
						if (Nb == INDEX_NONE || !LandNotMountain(Nb)) { continue; }
						if (Out[Index].Tier - Out[Nb].Tier > S.Params.TerraceMaxStep)
						{
							Out[Index].Tier = static_cast<int8>(Out[Nb].Tier + S.Params.TerraceMaxStep);
							++Lowered;
						}
					}
				}
				if (Lowered == 0) { break; }
			}
		}
	}

	/** 水格离最近陆地几格（近海涉水用）：从全部陆地一起向外广度优先 */
	void ComputeLandDistance(FTerraceScope& S)
	{
		TArray<FTileTerrace>& Out = S.Out;
		TArray<int32> Queue;
		for (int32 Index = 0; Index < S.HexCount; ++Index)
		{
			if (Out[Index].Tier >= 0) { Out[Index].LandDistance = 0; Queue.Add(Index); }
			else { Out[Index].LandDistance = 255; }
		}
		for (int32 Head = 0; Head < Queue.Num(); ++Head)
		{
			const int32 Tile = Queue[Head];
			for (int32 D = 0; D < HexDirectionCount; ++D)
			{
				const int32 Nb = S.Grid.GetNeighbor(Tile, static_cast<EHexDirection>(D));
				if (Nb == INDEX_NONE || Out[Nb].LandDistance != 255 || Out[Tile].LandDistance >= 254) { continue; }
				Out[Nb].LandDistance = Out[Tile].LandDistance + 1;
				Queue.Add(Nb);
			}
		}
	}

	/** 统计：放坡之前，全图有多少个「伸出去」形状合格的位置（不看河、不看间距），调分层参数时看它 */
	void CountSlopeSites(const FTerraceScope& S, FTerraceStats& Stats)
	{
		const TArray<FTileTerrace>& Out = S.Out;
		for (int32 Index = 0; Index < S.HexCount; ++Index)
		{
			if (Out[Index].Tier < 1) { continue; }
			bool bEdge = false;   // 至少挨着一格正好低一层的陆地（层边上的格）
			for (int32 D = 0; D < HexDirectionCount; ++D)
			{
				const int32 Nb = S.Grid.GetNeighbor(Index, static_cast<EHexDirection>(D));
				if (Nb != INDEX_NONE && Out[Nb].Tier == Out[Index].Tier - 1) { bEdge = true; }
				if (S.IsProtrudingSite(Index, D)) { ++Stats.ShapeSites; break; }
			}
			Stats.EdgeTiles += bEdge ? 1 : 0;
		}
	}

	/** 2. 放坡：按下标散列挑约 TerraceSlopeChance 的格子当坡底，在它高一层的邻格里挑一个「伸出去」的位置放坡 */
	void PlaceRandomSlopes(FTerraceScope& S, FTerraceStats& Stats)
	{
		TArray<FTileTerrace>& Out = S.Out;
		const int32 Threshold = FMath::RoundToInt(FMath::Clamp(S.Params.TerraceSlopeChance, 0.0f, 1.0f) * 1000.0f);
		TArray<int32> Choices;
		for (int32 Index = 0; Index < S.HexCount; ++Index)
		{
			const int32 MyTier = Out[Index].Tier;
			if (MyTier < 0 || S.HasRiver(Index) || (Hash(Index, 61) % 1000) >= Threshold) { continue; }

			Choices.Reset();
			for (int32 D = 0; D < HexDirectionCount; ++D)
			{
				const int32 Nb = S.Grid.GetNeighbor(Index, static_cast<EHexDirection>(D));
				if (Nb == INDEX_NONE || Out[Nb].Tier != MyTier + 1 || S.HasRiver(Nb) || Out[Nb].HasSlope()) { continue; }
				if (!S.IsProtrudingSite(Nb, Opposite(D)) || S.OtherTierSlopeNear(Nb)) { continue; }
				Choices.Add(D);
			}
			if (Choices.Num() == 0) { continue; }
			const int32 D = Choices[Hash(Index, 67) % Choices.Num()];   // 一个坡底只放一个坡
			Out[S.Grid.GetNeighbor(Index, static_cast<EHexDirection>(D))].SlopeDir = Opposite(D);   // 从高邻居回看坡底
			++Stats.RandomSlopes;
		}
	}

	/** 走得通的格按现有的坡连通（重建并查集） */
	void BuildWalk(const FTerraceScope& S, FUnionFind& Walk)
	{
		Walk = FUnionFind(S.HexCount);
		for (int32 Index = 0; Index < S.HexCount; ++Index)
		{
			if (!S.Walkable(Index)) { continue; }
			for (int32 D = 0; D < HexDirectionCount; ++D)
			{
				const int32 Nb = S.Grid.GetNeighbor(Index, static_cast<EHexDirection>(D));
				if (Nb == INDEX_NONE || !S.Walkable(Nb)) { continue; }
				if (FTileTerrace::CanStep(S.Out[Index], S.Out[Nb], static_cast<uint8>(D))) { Walk.Union(Index, Nb); }
			}
		}
	}

	/**
	 * 3. 补坡，三轮：① 两边都没河、守间距（河边的坡会把河道拧歪）；② 允许有河、守间距；③ 允许有河、不守间距
	 *（能走到比画面上的小瑕疵要紧；间距在连通面前让步，形状不让步）
	 */
	void PatchSlopes(FTerraceScope& S, FUnionFind& Walk, FTerraceStats& Stats)
	{
		TArray<FTileTerrace>& Out = S.Out;
		for (int32 Round = 0; Round < 3; ++Round)
		{
			const bool bAllowRiver = (Round >= 1);
			const bool bKeepSpacing = (Round <= 1);
			for (int32 Index = 0; Index < S.HexCount; ++Index)
			{
				if (!S.Walkable(Index)) { continue; }
				for (int32 D = 0; D < HexDirectionCount; ++D)
				{
					const int32 Nb = S.Grid.GetNeighbor(Index, static_cast<EHexDirection>(D));
					if (Nb == INDEX_NONE || !S.Walkable(Nb) || Walk.Find(Index) == Walk.Find(Nb)) { continue; }
					if (Out[Nb].Tier != Out[Index].Tier + 1 || Out[Nb].HasSlope()) { continue; }
					if (!bAllowRiver && (S.HasRiver(Index) || S.HasRiver(Nb))) { continue; }
					if (!S.IsProtrudingSite(Nb, Opposite(D)) || (bKeepSpacing && S.OtherTierSlopeNear(Nb))) { continue; }

					Out[Nb].SlopeDir = Opposite(D);
					Walk.Union(Index, Nb);
					++(bAllowRiver ? Stats.RiverSlopes : Stats.PatchedSlopes);
				}
			}
		}
	}

	/** 3b 的一处：把高格 SlopeTile 四周的高度层局部改成「前三格低一层、后三格同层」，再放一个伸出去的坡；改不了返回 false、什么都不动 */
	bool TryCarve(FTerraceScope& S, int32 SlopeTile, int32 LowDir, bool bKeepSpacing)
	{
		TArray<FTileTerrace>& Out = S.Out;
		const int32 H = Out[SlopeTile].Tier;
		if (H < 1 || (bKeepSpacing && S.HasRiver(SlopeTile)) || Out[SlopeTile].HasSlope()) { return false; }
		if (bKeepSpacing && S.OtherTierSlopeNear(SlopeTile)) { return false; }
		TMap<int32, int8> Change;
		for (int32 K = 0; K < HexDirectionCount; ++K)
		{
			const int32 T = S.Grid.GetNeighbor(SlopeTile, static_cast<EHexDirection>((LowDir + K) % HexDirectionCount));
			if (T == INDEX_NONE || Out[T].Tier < 0 || (K == 0 && !S.Walkable(T))) { return false; }   // 水、地图边不行；坡底要能走
			const bool bFront = (K == 0 || K == 1 || K == HexDirectionCount - 1);
			const int32 Want = bFront ? H - 1 : H;
			if (Out[T].Tier == Want && !(!bFront && Out[T].HasSlope())) { continue; }
			if (K == 0 || !S.Walkable(T) || FMath::Abs(Out[T].Tier - Want) != 1 || Out[T].HasSlope() || S.HasRiver(T)) { return false; }   // 山不改
			Change.Add(T, static_cast<int8>(Want));
		}
		auto TierOf = [&](int32 T) { const int8* C = Change.Find(T); return C ? static_cast<int32>(*C) : static_cast<int32>(Out[T].Tier); };
		const int32 MaxStep = S.Params.TerraceMaxStep > 0 ? S.Params.TerraceMaxStep : 99;
		for (const TPair<int32, int8>& P : Change)
		{
			for (int32 D2 = 0; D2 < HexDirectionCount; ++D2)
			{
				const int32 N = S.Grid.GetNeighbor(P.Key, static_cast<EHexDirection>(D2));
				if (N == INDEX_NONE) { continue; }
				if (Out[N].HasSlope()) { return false; }   // 不碰已有的坡
				if (S.Walkable(N) && FMath::Abs(TierOf(P.Key) - TierOf(N)) > MaxStep) { return false; }
			}
		}
		for (const TPair<int32, int8>& P : Change) { Out[P.Key].Tier = P.Value; }
		Out[SlopeTile].SlopeDir = static_cast<uint8>(LowDir);
		return true;
	}

	/**
	 * 3b. 就地修整：还隔着一层断崖接不上的两片，在交界处找一个高格 S，把它四周的高度层局部改成「前三格低一层、后三格同层」，
	 *   再放一个伸出去的坡。只改高度层（每格最多改一层），不改地貌；不碰河格、不碰已有的坡和挨着坡的格；
	 *   改完相邻落差仍不超过 TerraceMaxStep。四周是山的格不改，层数正好合格就当平台用（山本来就立在那一层上）。
	 *   第一轮守间距、坡格不能有河；第二轮放开间距、坡格可以有河。每修一处重建一次连通。
	 */
	void CarveLocalSlopes(FTerraceScope& S, FUnionFind& Walk, FTerraceStats& Stats)
	{
		TArray<FTileTerrace>& Out = S.Out;
		for (int32 Round = 0; Round < 2; ++Round)
		{
			for (int32 Guard = 0; Guard < 16; ++Guard)
			{
				bool bAny = false;
				for (int32 Index = 0; Index < S.HexCount; ++Index)
				{
					if (!S.Walkable(Index)) { continue; }
					for (int32 D = 0; D < HexDirectionCount; ++D)
					{
						const int32 Nb = S.Grid.GetNeighbor(Index, static_cast<EHexDirection>(D));
						if (Nb == INDEX_NONE || !S.Walkable(Nb) || Out[Nb].Tier != Out[Index].Tier + 1 || Walk.Find(Index) == Walk.Find(Nb)) { continue; }
						TArray<int8> Snapshot;   // 记一下改了几格（统计用）
						Snapshot.SetNumUninitialized(HexDirectionCount);
						for (int32 K = 0; K < HexDirectionCount; ++K)
						{
							const int32 T = S.Grid.GetNeighbor(Nb, static_cast<EHexDirection>(K));
							Snapshot[K] = T != INDEX_NONE ? Out[T].Tier : -2;
						}
						if (!TryCarve(S, Nb, Opposite(D), Round == 0)) { continue; }
						for (int32 K = 0; K < HexDirectionCount; ++K)
						{
							const int32 T = S.Grid.GetNeighbor(Nb, static_cast<EHexDirection>(K));
							if (T != INDEX_NONE && Out[T].Tier != Snapshot[K]) { ++Stats.CarvedTiles; }
						}
						++Stats.CarvedSlopes;
						BuildWalk(S, Walk);
						bAny = true;
					}
				}
				if (!bAny) { break; }
			}
		}
	}

	/**
	 * 4. 孤台：一块陆地（陆地相邻即连，山也算）上最大的那片是主体；其余接不上的小片（≤ 上限）按山处理。
	 *   大片的留着 —— 那是被山脉 / 断崖隔开的另一片天地，与岛同理，不是「孤台」。
	 *   顺带写 HexWalkMainPiece（出生点评分用，尽量避开走不出去的高地）与日志统计。
	 */
	void MarkStrandedPlateaus(FTerraceScope& S, FUnionFind& Walk, FTerraceStats& Stats)
	{
		TArray<FTileTerrace>& Out = S.Out;
		const int32 HexCount = S.HexCount;

		FUnionFind Land(HexCount);
		for (int32 Index = 0; Index < HexCount; ++Index)
		{
			if (Out[Index].Tier < 0) { continue; }
			for (int32 D = 0; D < HexDirectionCount; ++D)
			{
				const int32 Nb = S.Grid.GetNeighbor(Index, static_cast<EHexDirection>(D));
				if (Nb != INDEX_NONE && Out[Nb].Tier >= 0) { Land.Union(Index, Nb); }
			}
		}

		TMap<int32, int32> PieceSize;       // 走得通的片 → 格数
		TMap<int32, int32> LargestOfLand;   // 陆地 → 最大那片的根
		for (int32 Index = 0; Index < HexCount; ++Index)
		{
			if (S.Walkable(Index)) { ++PieceSize.FindOrAdd(Walk.Find(Index)); }
		}
		for (int32 Index = 0; Index < HexCount; ++Index)
		{
			if (!S.Walkable(Index)) { continue; }
			const int32 Piece = Walk.Find(Index);
			int32& Best = LargestOfLand.FindOrAdd(Land.Find(Index), Piece);
			if (PieceSize[Piece] > PieceSize[Best]) { Best = Piece; }
		}

		// 每格是不是本块陆地「走得通的主体」那一片：出生点评分用（尽量避开走不出去的高地）
		S.Context.HexWalkMainPiece.Init(0, HexCount);
		for (int32 Index = 0; Index < HexCount; ++Index)
		{
			if (S.Walkable(Index) && Walk.Find(Index) == LargestOfLand[Land.Find(Index)]) { S.Context.HexWalkMainPiece[Index] = 1; }
		}

		// 统计：和主体不通的格里，有多少是被山（或水）隔开的——不看高低差也走不到主体那片
		FUnionFind Flat(HexCount);
		for (int32 Index = 0; Index < HexCount; ++Index)
		{
			if (!S.Walkable(Index)) { continue; }
			for (int32 D = 0; D < HexDirectionCount; ++D)
			{
				const int32 Nb = S.Grid.GetNeighbor(Index, static_cast<EHexDirection>(D));
				if (Nb != INDEX_NONE && S.Walkable(Nb)) { Flat.Union(Index, Nb); }
			}
		}

		TSet<int32> Counted;
		for (int32 Index = 0; Index < HexCount; ++Index)
		{
			if (!S.Walkable(Index)) { continue; }
			++Stats.LandTiles;
			const int32 Piece = Walk.Find(Index);
			if (Piece == LargestOfLand[Land.Find(Index)]) { continue; }
			if (PieceSize[Piece] > S.Params.TerraceStrandedMaxSize) { ++Stats.LargeSeparateTiles; }
			if (!Counted.Contains(Piece)) { Counted.Add(Piece); ++Stats.SeparatePieces; }
			if (Flat.Find(Index) != Flat.Find(LargestOfLand[Land.Find(Index)])) { ++Stats.CutByMountains; }
			if (PieceSize[Piece] <= S.Params.TerraceStrandedMaxSize)
			{
				Out[Index].bStranded = 1;
				++Stats.StrandedTiles;
			}
		}
	}
}


void FTerracePass::Execute(FMapGenContext& Context)
{
	const FMapGenParams& Params = Context.GetParams();
	const FHexGrid Grid(Params.HexWidth, Params.HexHeight);
	const int32 HexCount = Grid.GetTileCount();

	Context.HexTerrace.Reset();
	Context.HexTerrace.SetNum(HexCount);
	if (Context.HexHeight.Num() != HexCount || Context.HexTerrain.Num() != HexCount) { return; }

	FTerraceScope S{ Context, Params, Grid, Context.HexTerrace, HexCount };
	const int32 MaxTiers = FMath::Max(Params.TerraceMaxTiers, 1);
	const float Exponent = FMath::Max(Params.TerraceHeightExponent, 0.01f);
	FTerraceStats Stats;

	// --- 1. 高度层 ---------------------------------------------------------
	//   分层要让层边规整，「伸出去」的坡才有地方放：模糊 → 分层 → 多数邻居平滑 → 限制相邻落差。
	TArray<float> Height = Context.HexHeight;
	BlurLandHeight(S, Height);   // 1a
	QuantizeTiers(S, Height, MaxTiers, Exponent);   // 1b
	SmoothTiersByMajority(S);   // 1c
	RaiseMesas(S, MaxTiers);   // 1c'
	CarveRiverValleys(S);   // 1c''
	LimitAdjacentTierStep(S);   // 1d

	// --- 水格离最近陆地几格（近海涉水用） ---------------------------------------
	ComputeLandDistance(S);

	// --- 2. 放坡 ---------------------------------------------------------------
	//   坡只要「伸出去」的形状：坡格 S 在高层 H，低边朝 D——
	//   正前方与前方左右两格都是 H-1 层（坡从崖边伸出去，不是凹进去），后方左右两格与正后方都是 H 层的平台、自己不是坡（两边整齐的崖壁）。
	//   另外 TerraceSlopeSpacing 格以内有「连接别的层」的坡就不放（不同层的坡别挤在一起）。
	CountSlopeSites(S, Stats);
	PlaceRandomSlopes(S, Stats);

	// --- 3. 补坡 ------------------------------------------------------------
	//   走得通的格：陆地、不是山。先按现有的坡连通，再逐格找「两边分属不同片、差一层」的边补坡——同样只放「伸出去」的形状。
	//   补坡只会**加**通路：高的那格原先不是坡，它对同层邻居照样通，对别的矮邻居本来就是断崖。
	//   形状不合格的就不补，让它接不上（有些地方上不去没关系，古典时期再加攀岩）。
	FUnionFind Walk(HexCount);
	BuildWalk(S, Walk);
	PatchSlopes(S, Walk, Stats);

	// --- 3b. 就地修整 --------------------------------------------------------
	CarveLocalSlopes(S, Walk, Stats);

	// --- 4. 孤台 ------------------------------------------------------------
	MarkStrandedPlateaus(S, Walk, Stats);

	UE_LOG(LogXWCore, Log,
		TEXT("[XW.MapGen] Terraces and ramps: edge tiles %d, valid protrusions %d | walkable land %d | random ramps %d, added ramps %d (riverside %d), local fix ramps %d (%d tiles re-tiered) | plateaus cut off from the main land %d: islets %d tiles (<= %d), large %d tiles | of which cut off by mountains %d tiles"),
		Stats.EdgeTiles, Stats.ShapeSites, Stats.LandTiles, Stats.RandomSlopes, Stats.PatchedSlopes + Stats.RiverSlopes, Stats.RiverSlopes, Stats.CarvedSlopes, Stats.CarvedTiles, Stats.SeparatePieces, Stats.StrandedTiles,
		Params.TerraceStrandedMaxSize, Stats.LargeSeparateTiles, Stats.CutByMountains);
}
