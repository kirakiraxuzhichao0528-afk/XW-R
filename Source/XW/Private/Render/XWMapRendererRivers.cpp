// Copyright Epic Games, Inc. All Rights Reserved.
//
// 地图渲染器 · 河流与卡通水：河道中线、水面、水帘与白沫、到河道的距离图（BuildRivers 分五步），卡通水的海面与参数。

#include "Render/XWMapRenderer.h"
#include "Render/XWMapRendererImpl.h"
#include "Algo/Reverse.h"
#include "Hex/HexGrid.h"
#include "Materials/MaterialInterface.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "ProceduralMeshComponent.h"
#include "Render/XWMapFog.h"
// 像素地块
#include "Engine/Texture2D.h"
#include "Game/XWGameLog.h"
#include "MapGen/WorldMapBuilder.h"

namespace
{
	// 河流中线的摆动、宽窄起伏用的平滑值噪声（与样张 river.html 的 vnoise 同一个做法）
	float RiverHash(int32 I, int32 J)
	{
		uint32 H = static_cast<uint32>(I) * 374761393u + static_cast<uint32>(J) * 668265263u;
		H = (H ^ (H >> 13)) * 1274126177u;
		H ^= H >> 16;
		return H / 4294967295.0f;
	}

	float RiverNoise(float X, float Y)
	{
		const int32 I = FMath::FloorToInt(X), J = FMath::FloorToInt(Y);
		const float FX = X - I, FY = Y - J, U = FX * FX * (3.0f - 2.0f * FX), V = FY * FY * (3.0f - 2.0f * FY);
		const float A = RiverHash(I, J), B = RiverHash(I + 1, J), C = RiverHash(I, J + 1), D = RiverHash(I + 1, J + 1);
		return (A + (B - A) * U + (C - A) * V + (A - B - C + D) * U * V) * 2.0f - 1.0f;
	}

	/** 河道中线上的一个采样点（局部坐标，Z 未加 ZLift） */
	struct FRiverSample
	{
		FVector2D P;
		FVector2D N;          // 法线（垂直于流向，水平）
		float HalfLeft = 0.0f;   // 沿 +N 的半宽（悬空的一侧会收窄）
		float HalfRight = 0.0f;  // 沿 −N 的半宽
		float HalfWidth = 0.0f;
		float Z = 0.0f;
		bool bHidden = false; // 中线本身悬空（伸进海里那截）：不画
	};

	/** BuildRivers 各步共用的格子框架：格心、六个角、哪格是水、地块角高 */
	struct FRiverFrame
	{
		const FWorldGenResult& Result;
		const FHexGrid& Grid;
		const AXWMapRenderer& Renderer;
		/** 地块每格 6 个角与格心的高度（FXWMapRendererImpl::PixelCornerZ / PixelCenterZ） */
		const TArray<float>& CornerZ;
		const TArray<float>& CenterZ;
		/** 六个角相对格心的偏移 */
		const FVector2D* CornerOffsets;
		int32 MapW;
		int32 MapH;
		int32 TileCount;
		/** 海面高度（入海那截的水面） */
		float SeaZ;

		FVector2D CenterOf(int32 T) const { const FVector C = Renderer.GetTileWorldLocation(T, MapW, MapH); return FVector2D(C.X, C.Y); }
		bool IsWaterTile(int32 T) const { return T == INDEX_NONE || Result.Map.GetTile(T).IsWater(); }
	};

	FIntPoint RiverKeyOf(const FVector2D& P) { return FIntPoint(FMath::RoundToInt(P.X), FMath::RoundToInt(P.Y)); }

	/** 河边连成的顶点图：顶点（挨着哪几条边、哪几格）与边 */
	struct FRiverVert { FVector2D P; TArray<int32> Edges; TArray<int32> Tiles; };
	struct FRiverEdge { int32 A = INDEX_NONE; int32 B = INDEX_NONE; };
	struct FRiverGraph
	{
		TMap<FIntPoint, int32> VertOf;
		TArray<FRiverVert> Verts;
		TArray<FRiverEdge> Edges;
	};

	/** 水面带（R）、水帘（F）、白沫（O）三份网格，外加几处跌水、采样点数（日志用） */
	struct FRiverMeshes
	{
		TArray<FVector> RV, FV, OV;
		TArray<int32> RT, FT, OT;
		TArray<FVector> RN, FN, ON;
		TArray<FVector2D> RUV, FUV0, FUV1, OUV0, OUV1;
		int32 FallCount = 0;
		FString FallWhere;
		int32 SampleCount = 0;
	};
}

/** BuildRivers 第 1 步：每格的河边 → 顶点图（两侧都是水的边是海，不算） */
static void CollectRiverEdges(const FRiverFrame& F, FRiverGraph& G)
{
	TMap<FIntPoint, int32>& VertOf = G.VertOf;
	TArray<FRiverVert>& Verts = G.Verts;
	TArray<FRiverEdge>& Edges = G.Edges;
	TSet<FIntPoint> EdgeSeen;
	auto VertId = [&](const FVector2D& P)
	{
		const FIntPoint K = RiverKeyOf(P);
		if (const int32* Found = VertOf.Find(K)) { return *Found; }
		FRiverVert V;
		V.P = P;
		const int32 Id = Verts.Add(V);
		VertOf.Add(K, Id);
		return Id;
	};
	for (int32 Index = 0; Index < F.TileCount; ++Index)
	{
		const FTile& Tile = F.Result.Map.GetTile(Index);
		if (Tile.RiverEdges == 0) { continue; }
		for (int32 E = 0; E < 6; ++E)
		{
			const EHexDirection Dir = AXWMapRenderer::GetEdgeDirection(E);
			if ((Tile.RiverEdges & (1u << static_cast<uint8>(Dir))) == 0) { continue; }
			const int32 Nb = F.Grid.GetNeighbor(Index, Dir);
			if (Tile.IsWater() && F.IsWaterTile(Nb)) { continue; }   // 两侧都是水的边是海
			const FVector2D C = F.CenterOf(Index);
			const int32 A = VertId(C + F.CornerOffsets[E]), B = VertId(C + F.CornerOffsets[(E + 1) % 6]);
			const FIntPoint Pair(FMath::Min(A, B), FMath::Max(A, B));
			if (EdgeSeen.Contains(Pair)) { continue; }
			EdgeSeen.Add(Pair);
			const int32 Id = Edges.Add({ A, B });
			Verts[A].Edges.Add(Id);
			Verts[B].Edges.Add(Id);
		}
	}
}

/** BuildRivers 第 1 步（续）：每个顶点挨着哪几格 */
static void LinkRiverVertsToTiles(const FRiverFrame& F, FRiverGraph& G)
{
	const TMap<FIntPoint, int32>& VertOf = G.VertOf;
	TArray<FRiverVert>& Verts = G.Verts;
	for (int32 Index = 0; Index < F.TileCount; ++Index)
	{
		const FVector2D C = F.CenterOf(Index);
		for (int32 K = 0; K < 6; ++K)
		{
			if (const int32* Found = VertOf.Find(RiverKeyOf(C + F.CornerOffsets[K]))) { Verts[*Found].Tiles.Add(Index); }
		}
	}
}

/** 这个顶点挨着水格（或地图外） */
static bool RiverVertTouchesWater(const FRiverFrame& F, const FRiverGraph& G, int32 V)
{
	for (int32 T : G.Verts[V].Tiles) { if (F.IsWaterTile(T)) { return true; } } return false;
}

/** 格 T 在顶点 V 那个角的地块高度（不是它的角就取格心） */
static float RiverCornerZAt(const FRiverFrame& F, const FRiverGraph& G, int32 T, int32 V)
{
	const TArray<FRiverVert>& Verts = G.Verts;
	const FIntPoint K = RiverKeyOf(Verts[V].P);
	const FVector2D C = F.CenterOf(T);
	for (int32 I = 0; I < 6; ++I) { if (RiverKeyOf(C + F.CornerOffsets[I]) == K) { return F.CornerZ[T * 6 + I]; } }
	return F.CenterZ[T];
}

/** BuildRivers 第 2 步：连成河道——从端点、汇流点出发走到下一个端点或汇流点；剩下的是成环的 */
static TArray<TArray<int32>> WalkRiverLines(const FRiverGraph& G)
{
	const TArray<FRiverVert>& Verts = G.Verts;
	const TArray<FRiverEdge>& Edges = G.Edges;
	TArray<TArray<int32>> Lines;
	TArray<bool> EdgeUsed;
	EdgeUsed.Init(false, Edges.Num());
	auto Walk = [&](int32 Start, int32 FirstEdge)
	{
		TArray<int32> Line = { Start };
		int32 Cur = Start, Ed = FirstEdge;
		while (Ed != INDEX_NONE && !EdgeUsed[Ed])
		{
			EdgeUsed[Ed] = true;
			Cur = Edges[Ed].A == Cur ? Edges[Ed].B : Edges[Ed].A;
			Line.Add(Cur);
			Ed = INDEX_NONE;
			if (Verts[Cur].Edges.Num() == 2)
			{
				for (int32 Next : Verts[Cur].Edges) { if (!EdgeUsed[Next]) { Ed = Next; } }
			}
		}
		Lines.Add(MoveTemp(Line));
	};
	for (int32 V = 0; V < Verts.Num(); ++V)
	{
		if (Verts[V].Edges.Num() == 2) { continue; }
		for (int32 Ed : Verts[V].Edges) { if (!EdgeUsed[Ed]) { Walk(V, Ed); } }
	}
	for (int32 Ed = 0; Ed < Edges.Num(); ++Ed) { if (!EdgeUsed[Ed]) { Walk(Edges[Ed].A, Ed); } }   // 成环的（少见）
	return Lines;
}

/**
 * BuildRivers 第 3 步：一条河道 → 采样点。入海的一头放最后；每条边取控制点（要挪的边挪到低的一侧）、切角平滑、按弧长重采样，
 * 加摆动与宽窄；跌水处把水面跳变挪到崖边，悬空的一侧收窄。GroundZ = 地块顶面高度（PixelGroundZ）
 */
static TArray<FRiverSample> SampleRiverLine(const FRiverFrame& F, const FRiverGraph& G, TArray<int32>& Line, TFunctionRef<float(float, float)> GroundZ)
{
	const TArray<FRiverVert>& Verts = G.Verts;
	const float RiverWidthCm = F.Renderer.RiverWidthCm;
	const float RiverMeanderCm = F.Renderer.RiverMeanderCm;
	const float RiverWidthVariance = F.Renderer.RiverWidthVariance;
	const int32 RiverSmoothPasses = F.Renderer.RiverSmoothPasses;
	struct FEdgeInfo { FVector2D A, B; float Za = 0.0f, Zb = 0.0f; bool bShift = false; FVector2D Low = FVector2D::ZeroVector; };
	if (RiverVertTouchesWater(F, G, Line[0]) && !RiverVertTouchesWater(F, G, Line.Last())) { Algo::Reverse(Line); }   // 入海的一头放最后
	const bool bMouth = RiverVertTouchesWater(F, G, Line.Last());
	const bool bSource = Verts[Line[0]].Edges.Num() == 1 && !RiverVertTouchesWater(F, G, Line[0]);

	TArray<FEdgeInfo> Info;
	for (int32 N = 0; N + 1 < Line.Num(); ++N)
	{
		FEdgeInfo E;
		E.A = Verts[Line[N]].P;
		E.B = Verts[Line[N + 1]].P;
		// 这条边两侧的陆地格：两个顶点都挨着的格
		TArray<int32, TInlineAllocator<2>> Sides;
		for (int32 T : Verts[Line[N]].Tiles) { if (!F.IsWaterTile(T) && Verts[Line[N + 1]].Tiles.Contains(T)) { Sides.Add(T); } }
		if (Sides.Num() == 0) { E.Za = E.Zb = F.SeaZ; Info.Add(E); continue; }
		E.Za = TNumericLimits<float>::Max();
		E.Zb = TNumericLimits<float>::Max();
		for (int32 T : Sides) { E.Za = FMath::Min(E.Za, RiverCornerZAt(F, G, T, Line[N])); E.Zb = FMath::Min(E.Zb, RiverCornerZAt(F, G, T, Line[N + 1])); }
		if (Sides.Num() == 2)
		{
			const int32 S0 = Sides[0], S1 = Sides[1];
			const bool bCliff = FMath::Max(FMath::Abs(RiverCornerZAt(F, G, S0, Line[N]) - RiverCornerZAt(F, G, S1, Line[N])), FMath::Abs(RiverCornerZAt(F, G, S0, Line[N + 1]) - RiverCornerZAt(F, G, S1, Line[N + 1]))) > 5.0f;
			// 两侧有落差，或一侧是丘陵 / 山（压了角，边上一样高，往格心是上坡）：水整条挪到低的一侧
			if (bCliff || FMath::Abs(F.CenterZ[S0] - F.CenterZ[S1]) > 5.0f)
			{
				const float H0 = RiverCornerZAt(F, G, S0, Line[N]) + RiverCornerZAt(F, G, S0, Line[N + 1]) + F.CenterZ[S0];
				const float H1 = RiverCornerZAt(F, G, S1, Line[N]) + RiverCornerZAt(F, G, S1, Line[N + 1]) + F.CenterZ[S1];
				const FVector2D Mid = (E.A + E.B) * 0.5;
				E.bShift = true;
				E.Low = (F.CenterOf(H0 > H1 ? S1 : S0) - Mid).GetSafeNormal();
			}
		}
		Info.Add(E);
	}
	const int32 NumE = Info.Num();
	auto ZOf = [&](float U)
	{
		if (bMouth && U > NumE + 0.02f) { return F.SeaZ; }
		const int32 N = FMath::Clamp(FMath::FloorToInt(U), 0, NumE - 1);
		const float T = FMath::Clamp(U - N, 0.0f, 1.0f);
		return FMath::Lerp(Info[N].Za, Info[N].Zb, T);
	};

	// 控制点：每条边取 1/4、3/4 两点（要挪的边挪到低的一侧），两头加端点；入海的伸进海里 45 厘米
	const float Shift = RiverWidthCm * 0.5f + 4.0f;
	TArray<FVector> Ctrl;   // X、Y、U
	Ctrl.Add(FVector(Info[0].A, 0.0));
	for (int32 N = 0; N < NumE; ++N)
	{
		for (const float T : { 0.25f, 0.75f })
		{
			const FVector2D P = FMath::Lerp(Info[N].A, Info[N].B, T) + (Info[N].bShift ? Info[N].Low * Shift : FVector2D::ZeroVector);
			Ctrl.Add(FVector(P, N + T));
		}
	}
	const FVector2D Last = Verts[Line.Last()].P;
	Ctrl.Add(FVector(Last, NumE));
	if (bMouth)
	{
		FVector2D Sea = FVector2D::ZeroVector;
		int32 Count = 0;
		for (int32 T : Verts[Line.Last()].Tiles) { if (F.IsWaterTile(T)) { Sea += F.CenterOf(T); ++Count; } }
		if (Count > 0) { Ctrl.Add(FVector(Last + (Sea / Count - Last).GetSafeNormal() * 45.0, NumE + 0.6)); }
	}
	// 切角平滑（Chaikin）
	for (int32 Pass = 0; Pass < RiverSmoothPasses; ++Pass)
	{
		TArray<FVector> Next;
		Next.Reserve(Ctrl.Num() * 2);
		Next.Add(Ctrl[0]);
		for (int32 I = 0; I + 1 < Ctrl.Num(); ++I) { Next.Add(Ctrl[I] * 0.75 + Ctrl[I + 1] * 0.25); Next.Add(Ctrl[I] * 0.25 + Ctrl[I + 1] * 0.75); }
		Next.Add(Ctrl.Last());
		Ctrl = MoveTemp(Next);
	}
	// 按弧长 5 厘米重采样
	struct FRaw { FVector2D P; float U; float S; };
	TArray<FRaw> Raw;
	float Acc = 0.0f;
	for (int32 I = 0; I + 1 < Ctrl.Num(); ++I)
	{
		const FVector2D P(Ctrl[I].X, Ctrl[I].Y), Q(Ctrl[I + 1].X, Ctrl[I + 1].Y);
		const float L = FVector2D::Distance(P, Q);
		const int32 Steps = FMath::Max(1, FMath::CeilToInt(L / 5.0f));
		for (int32 S = 0; S < Steps; ++S)
		{
			const float T = float(S) / Steps;
			Raw.Add({ FMath::Lerp(P, Q, T), FMath::Lerp(float(Ctrl[I].Z), float(Ctrl[I + 1].Z), T), Acc + L * T });
		}
		Acc += L;
	}
	Raw.Add({ FVector2D(Ctrl.Last().X, Ctrl.Last().Y), float(Ctrl.Last().Z), Acc });

	TArray<FRiverSample> Samples;
	Samples.SetNum(Raw.Num());
	for (int32 I = 0; I < Raw.Num(); ++I)
	{
		const FRaw& A = Raw[FMath::Max(0, I - 2)];
		const FRaw& B = Raw[FMath::Min(Raw.Num() - 1, I + 2)];
		const FVector2D Tan = (B.P - A.P).GetSafeNormal();
		const FVector2D Nrm(-Tan.Y, Tan.X);
		const FEdgeInfo& E = Info[FMath::Clamp(FMath::FloorToInt(Raw[I].U), 0, NumE - 1)];
		const float Meander = RiverMeanderCm * RiverNoise(Raw[I].P.X / 180.0f, Raw[I].P.Y / 180.0f) * 1.4f * (E.bShift ? 0.3f : 1.0f);
		const float Taper = bSource ? FMath::Min(1.0f, 0.7f + Raw[I].S / 400.0f) : 1.0f;   // 源头略窄；入海不加宽
		FRiverSample& S = Samples[I];
		S.P = Raw[I].P + Nrm * Meander;
		S.N = Nrm;
		S.HalfWidth = RiverWidthCm * 0.5f * (1.0f + RiverWidthVariance * RiverNoise(Raw[I].P.X / 130.0f + 11.0f, Raw[I].P.Y / 130.0f - 7.0f)) * Taper;
		S.Z = ZOf(Raw[I].U);
	}
	// 跳变点挪到中线下地面第一次比上游水面低 5 厘米的那一点（崖边、海岸线）：上游的水铺到崖边，下游从崖脚开始
	for (int32 B = 1; B < Samples.Num(); ++B)
	{
		const float Hi = Samples[B - 1].Z, Lo = Samples[B].Z;
		if (Hi - Lo <= 4.0f) { continue; }
		int32 K = INDEX_NONE;
		for (int32 J = FMath::Max(1, B - 40); J < FMath::Min(Samples.Num(), B + 60); ++J)
		{
			if (GroundZ(Samples[J].P.X, Samples[J].P.Y) < Hi - 5.0f) { K = J; break; }
		}
		if (K == INDEX_NONE) { continue; }
		if (K > B) { for (int32 J = B; J < K; ++J) { Samples[J].Z = Hi; } }
		else { for (int32 J = K; J < B; ++J) { Samples[J].Z = Lo; } }
		B = FMath::Max(B, K);
	}
	// 悬空的地方收窄：水面比地面高出 6 厘米以上的一侧往中线收；中线本身悬空的不画
	for (FRiverSample& S : Samples)
	{
		auto Floating = [&](const FVector2D& P) { return GroundZ(P.X, P.Y) < S.Z - 6.0f; };
		if (Floating(S.P)) { S.bHidden = true; continue; }
		for (int32 Side = 0; Side < 2; ++Side)
		{
			const FVector2D Dir = Side == 0 ? S.N : -S.N;
			float Lo = 0.0f, Hi = S.HalfWidth;
			if (!Floating(S.P + Dir * Hi)) { Lo = Hi; }
			else { for (int32 It = 0; It < 6; ++It) { const float Mid = (Lo + Hi) * 0.5f; if (Floating(S.P + Dir * Mid)) { Hi = Mid; } else { Lo = Mid; } } }
			(Side == 0 ? S.HalfLeft : S.HalfRight) = Lo;
		}
	}
	return Samples;
}

/** BuildRivers 第 4 步：水面带、水帘（贴崖边、冲出再落）、崖脚与崖顶的白沫和白沫球。TileAt = 局部点 → 格（LocalPointToTile） */
static void BuildRiverMeshes(const FRiverFrame& Frame, const TArray<TArray<FRiverSample>>& LineSamples, float ZLift, TFunctionRef<int32(float, float)> TileAt, FRiverMeshes& Mesh)
{
	TArray<FVector>& RV = Mesh.RV;
	TArray<FVector>& FV = Mesh.FV;
	TArray<FVector>& OV = Mesh.OV;
	TArray<int32>& RT = Mesh.RT;
	TArray<int32>& FT = Mesh.FT;
	TArray<int32>& OT = Mesh.OT;
	TArray<FVector>& RN = Mesh.RN;
	TArray<FVector>& FN = Mesh.FN;
	TArray<FVector>& ON = Mesh.ON;
	TArray<FVector2D>& RUV = Mesh.RUV;
	TArray<FVector2D>& FUV0 = Mesh.FUV0;
	TArray<FVector2D>& FUV1 = Mesh.FUV1;
	TArray<FVector2D>& OUV0 = Mesh.OUV0;
	TArray<FVector2D>& OUV1 = Mesh.OUV1;
	int32& FallCount = Mesh.FallCount;
	FString& FallWhere = Mesh.FallWhere;
	int32& SampleCount = Mesh.SampleCount;
	auto AddFoamDisc = [&](const FVector2D& C, float Z, float Radius)
	{
		const int32 Base = OV.Num();
		OV.Add(FVector(C, Z + ZLift)); ON.Add(FVector::UpVector); OUV0.Add(FVector2D::ZeroVector); OUV1.Add(FVector2D(Radius, 0.0f));
		constexpr int32 Seg = 16;
		for (int32 I = 0; I < Seg; ++I)
		{
			const float A = 2.0f * PI * I / Seg;
			const FVector2D O(FMath::Cos(A) * Radius, FMath::Sin(A) * Radius);
			OV.Add(FVector(C + O, Z + ZLift)); ON.Add(FVector::UpVector); OUV0.Add(O); OUV1.Add(FVector2D(Radius, 0.0f));
		}
		for (int32 I = 0; I < Seg; ++I) { OT.Add(Base); OT.Add(Base + 1 + (I + 1) % Seg); OT.Add(Base + 1 + I); }
	};
	// 低模白沫球：一个二十面体（UV1.y = 1 → 白沫材质整块白）
	auto AddPuff = [&](const FVector& C, float Radius)
	{
		static const float G = 1.618034f;
		static const FVector Ico[12] = { {-1, G, 0}, {1, G, 0}, {-1, -G, 0}, {1, -G, 0}, {0, -1, G}, {0, 1, G}, {0, -1, -G}, {0, 1, -G}, {G, 0, -1}, {G, 0, 1}, {-G, 0, -1}, {-G, 0, 1} };
		static const int32 Faces[60] = { 0,11,5, 0,5,1, 0,1,7, 0,7,10, 0,10,11, 1,5,9, 5,11,4, 11,10,2, 10,7,6, 7,1,8, 3,9,4, 3,4,2, 3,2,6, 3,6,8, 3,8,9, 4,9,5, 2,4,11, 6,2,10, 8,6,7, 9,8,1 };
		for (int32 F = 0; F < 20; ++F)
		{
			const FVector A = Ico[Faces[F * 3]].GetSafeNormal(), B = Ico[Faces[F * 3 + 1]].GetSafeNormal(), Cc = Ico[Faces[F * 3 + 2]].GetSafeNormal();
			const FVector Nrm = ((A + B + Cc) / 3.0f).GetSafeNormal();
			const int32 Base = OV.Num();
			for (const FVector& P : { A, B, Cc }) { OV.Add(C + P * Radius); ON.Add(Nrm); OUV0.Add(FVector2D::ZeroVector); OUV1.Add(FVector2D(1.0f, 1.0f)); }
			OT.Add(Base); OT.Add(Base + 2); OT.Add(Base + 1);
		}
	};
	struct FLip { FVector2D X; FVector2D T; float Half; };
	// 水帘：贴在崖边（海岸线）那条格边上，宽 = 水带在这条边上占的那一段；冲出崖边再往下落（离崖面 ∝ √落下的高度），越往下散开一点
	auto AddFall = [&](const FRiverSample& A, const FRiverSample& B, float HiZ, float LoZ) -> FLip
	{
		const int32 T1 = TileAt(A.P.X, A.P.Y), T2 = TileAt(B.P.X, B.P.Y);
		const FVector2D F = B.P - A.P;
		const float FL = FMath::Max(F.Size(), 1e-3f);
		const float Hw = (A.HalfWidth + B.HalfWidth) * 0.5f;
		FVector2D X = (A.P + B.P) * 0.5, T = A.N, Out = F / FL;
		float Half = Hw;
		int32 Edge = INDEX_NONE;
		if (T1 != INDEX_NONE && T2 != INDEX_NONE)
		{
			for (int32 E = 0; E < 6; ++E) { if (Frame.Grid.GetNeighbor(T1, AXWMapRenderer::GetEdgeDirection(E)) == T2) { Edge = E; } }
		}
		if (Edge != INDEX_NONE)
		{
			const FVector2D C1 = Frame.CenterOf(T1), EA = C1 + Frame.CornerOffsets[Edge], EB = C1 + Frame.CornerOffsets[(Edge + 1) % 6];
			T = (EB - EA).GetSafeNormal();
			const float Den = F.X * T.Y - F.Y * T.X;   // 线段 A→B 与格边所在直线的交点
			if (FMath::Abs(Den) > 1e-6f) { const float S = ((EA.X - A.P.X) * T.Y - (EA.Y - A.P.Y) * T.X) / Den; X = A.P + F * S; }
			Half = FMath::Min(Hw / FMath::Max(FMath::Abs(T.X * F.Y - T.Y * F.X) / FL, 0.4f), Hw * 2.5f);
			Out = (Frame.CenterOf(T2) - C1).GetSafeNormal();
		}
		if (FVector2D::DotProduct(T, A.N) < 0.0f) { T = -T; }   // 与河面的左右同向，接缝那一排不扭
		const float Drop = HiZ - LoZ, Reach = FMath::Min(24.0f, 4.0f + Drop * 0.16f);
		constexpr int32 Rows = 12, Cols = 6;
		const int32 Base = FV.Num();
		for (int32 J = 0; J <= Rows; ++J)
		{
			const float Fr = float(J) / Rows, Off = 0.4f + Reach * FMath::Sqrt(Fr), Spread = 1.0f + 0.18f * Fr;
			for (int32 I = 0; I <= Cols; ++I)
			{
				const float G = float(I) / Cols * 2.0f - 1.0f;
				FV.Add(FVector(X + Out * Off + T * (G * Half * Spread), HiZ - Drop * Fr + ZLift));
				FN.Add(FVector(Out, 0.0));
				FUV0.Add(FVector2D(float(I) / Cols, Fr));
				FUV1.Add(FVector2D(Drop * Fr + Reach * FMath::Sqrt(Fr), 0.0f));
			}
		}
		for (int32 J = 0; J < Rows; ++J)
		{
			for (int32 I = 0; I < Cols; ++I)
			{
				const int32 P = Base + J * (Cols + 1) + I, Q = P + Cols + 1;
				FT.Append({ P, Q, P + 1, P + 1, Q, Q + 1 });
			}
		}
		// 崖脚落水处一大块白沫 + 几团白沫球；崖顶翻边处一小块
		const FVector2D Land = X + Out * (0.4f + Reach);
		AddFoamDisc(Land, LoZ + 1.0f, Half * 1.6f);
		AddFoamDisc(X - Out * 6.0f, HiZ + 0.6f, Half * 0.9f);
		for (int32 K = 0; K < 7; ++K)
		{
			const float Ang = RiverHash(FallCount * 7 + K, 3) * 2.0f * PI, Rad = Half * (0.2f + 0.9f * RiverHash(FallCount * 7 + K, 4));
			const float Sc = Half * (0.28f + 0.22f * RiverHash(FallCount * 7 + K, 6));
			AddPuff(FVector(Land + FVector2D(FMath::Cos(Ang), FMath::Sin(Ang)) * Rad, LoZ - Sc * 0.35f + ZLift), Sc);
		}
		++FallCount;
		// 截近景用：报几处跌水的格（XW.Look.Goto <列> <行>），优先地图中部
		if (T1 != INDEX_NONE && FallWhere.Len() < 60 && T1 / Frame.MapW >= Frame.MapH / 4 && T1 / Frame.MapW <= Frame.MapH * 3 / 4)
		{
			FallWhere += FString::Printf(TEXT(" %d,%d"), T1 % Frame.MapW, T1 / Frame.MapW);
		}
		return { X, T, Half };
	};

	for (const TArray<FRiverSample>& Samples : LineSamples)
	{
		float S = 0.0f;
		int32 Prev = INDEX_NONE;
		auto AddPair = [&](const FVector2D& L, const FVector2D& R, float Z)
		{
			RV.Add(FVector(L, Z + ZLift)); RV.Add(FVector(R, Z + ZLift));
			RN.Add(FVector::UpVector); RN.Add(FVector::UpVector);
			RUV.Add(FVector2D(0.0f, S / 100.0f)); RUV.Add(FVector2D(1.0f, S / 100.0f));
			return RV.Num() - 2;
		};
		auto Link = [&](int32 A, int32 B) { RT.Append({ A, A + 1, B, A + 1, B + 1, B }); };
		for (int32 I = 0; I < Samples.Num(); ++I)
		{
			const FRiverSample& P = Samples[I];
			if (I > 0) { S += FVector2D::Distance(P.P, Samples[I - 1].P); }
			if (I > 0 && FMath::Abs(P.Z - Samples[I - 1].Z) > 4.0f)
			{
				// 上游的水铺到崖边为止，下游从崖脚接上；接缝那一排落在崖边线上，和水帘顶边同一条线
				const FRiverSample& Q = Samples[I - 1];
				const FLip Lip = AddFall(Q, P, FMath::Max(P.Z, Q.Z) + 1.0f, FMath::Min(P.Z, Q.Z) + 1.0f);
				const FVector2D L = Lip.X + Lip.T * Lip.Half, R = Lip.X - Lip.T * Lip.Half;
				if (!Q.bHidden) { const int32 End = AddPair(L, R, Q.Z + 1.0f); if (Prev != INDEX_NONE) { Link(Prev, End); } }
				Prev = P.bHidden ? INDEX_NONE : AddPair(L, R, P.Z + 1.0f);
			}
			if (P.bHidden) { Prev = INDEX_NONE; continue; }
			const int32 Cur = AddPair(P.P + P.N * P.HalfLeft, P.P - P.N * P.HalfRight, P.Z + 1.0f);
			if (Prev != INDEX_NONE) { Link(Prev, Cur); }
			Prev = Cur;
			++SampleCount;
		}
	}
}

/** 水面带的三角形最长边、超过 2 米的几个（查河面破面用） */
static void LogRiverTris(const FRiverMeshes& Mesh)
{
	const TArray<FVector>& RV = Mesh.RV;
	const TArray<int32>& RT = Mesh.RT;
	float MaxTri = 0.0f;
	int32 Big = 0;
	for (int32 I = 0; I + 2 < RT.Num(); I += 3)
	{
		const float L = FMath::Max3((RV[RT[I]] - RV[RT[I + 1]]).Size(), (RV[RT[I + 1]] - RV[RT[I + 2]]).Size(), (RV[RT[I]] - RV[RT[I + 2]]).Size());
		MaxTri = FMath::Max(MaxTri, L);
		if (L > 200.0f) { ++Big; if (Big <= 3) { UE_LOG(LogXW, Warning, TEXT("[XW.Render] River big tri %d: %s %s %s"), I / 3, *RV[RT[I]].ToString(), *RV[RT[I + 1]].ToString(), *RV[RT[I + 2]].ToString()); } }
	}
	UE_LOG(LogXW, Warning, TEXT("[XW.Render] River tris %d, longest edge %.0f, over 2 m %d"), RT.Num() / 3, MaxTri, Big);
}

/** 两面都要：三角形的绕向随河道方向变，不按朝向剔 */
static void AddRiverBackFaces(FRiverMeshes& Mesh)
{
	TArray<int32>& RT = Mesh.RT;
	TArray<int32>& FT = Mesh.FT;
	TArray<int32>& OT = Mesh.OT;
	for (int32 I = 0, N = RT.Num(); I < N; I += 3) { RT.Append({ RT[I], RT[I + 2], RT[I + 1] }); }
	for (int32 I = 0, N = FT.Num(); I < N; I += 3) { FT.Append({ FT[I], FT[I + 2], FT[I + 1] }); }
	for (int32 I = 0, N = OT.Num(); I < N; I += 3) { OT.Append({ OT[I], OT[I + 2], OT[I + 1] }); }
}

/** BuildRivers 第 5 步：到河道的距离图（10 厘米一格，编码 d ∈ [−40, 87.5] 厘米 → 0 ~ 255），写进 Data 的 CPU 一份 */
static void BakeRiverSdf(const FRiverFrame& F, const TArray<TArray<FRiverSample>>& LineSamples, float HalfW, float HexRadius, float RiverSdfStep, FXWMapRendererImpl& Data)
{
	const int32 MapW = F.MapW;
	const int32 MapH = F.MapH;
	Data.RiverSdfMin = FVector2D(-HexRadius * 2.0f, -HexRadius * 2.0f);
	Data.RiverSdfW = Align(FMath::CeilToInt((MapW * 2.0f * HalfW + HexRadius * 4.0f) / RiverSdfStep), 256);   // 宽对齐 256（上传时行距不用补齐）
	Data.RiverSdfH = FMath::CeilToInt((MapH * 1.5f * HexRadius + HexRadius * 4.0f) / RiverSdfStep);
	Data.RiverSdfCm.Init(1e9f, Data.RiverSdfW * Data.RiverSdfH);
	for (const TArray<FRiverSample>& Samples : LineSamples)
	{
		for (int32 I = 0; I + 1 < Samples.Num(); ++I)
		{
			const FRiverSample& A = Samples[I];
			const FRiverSample& B = Samples[I + 1];
			if (A.bHidden || B.bHidden) { continue; }
			const float Reach = FMath::Max(A.HalfWidth, B.HalfWidth) + 40.0f;
			const int32 X0 = FMath::Max(0, FMath::FloorToInt((FMath::Min(A.P.X, B.P.X) - Reach - Data.RiverSdfMin.X) / RiverSdfStep));
			const int32 X1 = FMath::Min(Data.RiverSdfW - 1, FMath::CeilToInt((FMath::Max(A.P.X, B.P.X) + Reach - Data.RiverSdfMin.X) / RiverSdfStep));
			const int32 Y0 = FMath::Max(0, FMath::FloorToInt((FMath::Min(A.P.Y, B.P.Y) - Reach - Data.RiverSdfMin.Y) / RiverSdfStep));
			const int32 Y1 = FMath::Min(Data.RiverSdfH - 1, FMath::CeilToInt((FMath::Max(A.P.Y, B.P.Y) + Reach - Data.RiverSdfMin.Y) / RiverSdfStep));
			const FVector2D D = B.P - A.P;
			const float LL = FMath::Max(float(D.SizeSquared()), 1e-4f);
			for (int32 J = Y0; J <= Y1; ++J)
			{
				for (int32 I2 = X0; I2 <= X1; ++I2)
				{
					const FVector2D Q(Data.RiverSdfMin.X + (I2 + 0.5f) * RiverSdfStep, Data.RiverSdfMin.Y + (J + 0.5f) * RiverSdfStep);
					const float T = FMath::Clamp(float(FVector2D::DotProduct(Q - A.P, D)) / LL, 0.0f, 1.0f);
					const float Dist = float(FVector2D::Distance(Q, A.P + D * T)) - FMath::Lerp(A.HalfWidth, B.HalfWidth, T);
					float& Cell = Data.RiverSdfCm[J * Data.RiverSdfW + I2];
					Cell = FMath::Min(Cell, Dist);
				}
			}
		}
	}
}

/** BuildRivers 第 5 步（续）：距离图（Impl->RiverSdfCm）编码成贴图，交给地表与卡通水的河 */
void AXWMapRenderer::UploadRiverSdfTexture()
{
	TArray<uint8> Bytes;
	Bytes.SetNumUninitialized(Impl->RiverSdfCm.Num());
	// 先夹再取整：没盖到的格是 1e9，乘 2 再取整会溢出成负数、夹成 0（= 贴着河），离河远的地方全画成河床
	for (int32 K = 0; K < Impl->RiverSdfCm.Num(); ++K) { Bytes[K] = static_cast<uint8>(FMath::RoundToInt(FMath::Clamp((Impl->RiverSdfCm[K] + 40.0f) * 2.0f, 0.0f, 255.0f))); }
	RiverSdfTexture = UTexture2D::CreateTransient(Impl->RiverSdfW, Impl->RiverSdfH, PF_G8);
	if (RiverSdfTexture)
	{
		RiverSdfTexture->Filter = TF_Bilinear;
		RiverSdfTexture->SRGB = false;
		RiverSdfTexture->AddressX = TA_Clamp;
		RiverSdfTexture->AddressY = TA_Clamp;
		FTexture2DMipMap& Mip = RiverSdfTexture->GetPlatformData()->Mips[0];
		void* Data = Mip.BulkData.Lock(LOCK_READ_WRITE);
		FMemory::Memcpy(Data, Bytes.GetData(), Bytes.Num());
		Mip.BulkData.Unlock();
		RiverSdfTexture->UpdateResource();
	}
	for (UMaterialInstanceDynamic* Mid : { PixelTerrainMaterial.Get(), ToonRiverMID.Get() })   // 地表画河床、卡通水的河按它分深浅、画岸边白沫
	{
		if (!Mid || !RiverSdfTexture) { continue; }
		Mid->SetTextureParameterValue(TEXT("RiverSdf"), RiverSdfTexture);
		Mid->SetVectorParameterValue(TEXT("SdfRect"), FLinearColor(Impl->RiverSdfMin.X, Impl->RiverSdfMin.Y, Impl->RiverSdfW * RiverSdfStep, 0.0f));
		Mid->SetScalarParameterValue(TEXT("SdfSizeY"), Impl->RiverSdfH * RiverSdfStep);   // 向量参数进自定义节点只有 RGB
	}
}

void AXWMapRenderer::BuildRivers(const FWorldGenResult& Result, float ZLift)
{
	const FHexGrid Grid = Result.Map.GetMainGrid();   // 只画大地图（隐藏带子不画）
	const int32 MapW = Grid.GetWidth();
	const int32 MapH = Grid.GetHeight();
	const int32 TileCount = Grid.GetTileCount();
	if (Impl->PixelCornerZ.Num() != TileCount * 6 || Impl->PixelCenterZ.Num() != TileCount) { return; }

	const float HalfW = FMath::Sqrt(3.0f) * HexRadius * 0.5f;
	const FVector2D CornerOffsets[6] =
	{
		FVector2D(0.0, -HexRadius), FVector2D(HalfW, -HexRadius * 0.5), FVector2D(HalfW, HexRadius * 0.5),
		FVector2D(0.0, HexRadius), FVector2D(-HalfW, HexRadius * 0.5), FVector2D(-HalfW, -HexRadius * 0.5),
	};
	const FRiverFrame Frame{ Result, Grid, *this, Impl->PixelCornerZ, Impl->PixelCenterZ, CornerOffsets, MapW, MapH, TileCount, WaterDepth };

	// --- 1. 河边 → 顶点图 ----------------------------------------------------
	FRiverGraph Graph;
	CollectRiverEdges(Frame, Graph);
	if (Graph.Edges.Num() == 0)
	{
		Impl->RiverSdfCm.Reset();
		Impl->RiverSdfW = Impl->RiverSdfH = 0;
		return;
	}
	// 每个顶点挨着哪几格
	LinkRiverVertsToTiles(Frame, Graph);

	// --- 2. 连成河道：从端点、汇流点出发走到下一个端点或汇流点 ----------------------
	TArray<TArray<int32>> Lines = WalkRiverLines(Graph);

	// --- 3. 每条河道 → 采样点 ----------------------------------------------
	TArray<TArray<FRiverSample>> LineSamples;
	for (TArray<int32>& Line : Lines)
	{
		if (Line.Num() < 2) { continue; }
		LineSamples.Add(SampleRiverLine(Frame, Graph, Line, [this](float X, float Y) { return PixelGroundZ(X, Y); }));
	}

	// --- 4. 水面带、水帘、白沫 -----------------------------------------------
	FRiverMeshes Mesh;
	BuildRiverMeshes(Frame, LineSamples, ZLift, [this](float X, float Y) { return LocalPointToTile(X, Y); }, Mesh);
	LogRiverTris(Mesh);
	AddRiverBackFaces(Mesh);

	// 河面材质：自做卡通水（PrepareToonWater；材质载不到时为空，用引擎默认材质）
	UMaterialInterface* const RiverMat = ToonRiverMID.Get();
	if (Mesh.RV.Num() > 0)
	{
		PixelRiverComponent->CreateMeshSection_LinearColor(0, Mesh.RV, Mesh.RT, Mesh.RN, Mesh.RUV, TArray<FLinearColor>(), TArray<FProcMeshTangent>(), false);
		if (RiverMat) { PixelRiverComponent->SetMaterial(0, RiverMat); }
	}
	const TArray<FVector2D> NoUV;
	if (Mesh.FV.Num() > 0)
	{
		RiverFallComponent->CreateMeshSection_LinearColor(0, Mesh.FV, Mesh.FT, Mesh.FN, Mesh.FUV0, Mesh.FUV1, NoUV, NoUV, TArray<FLinearColor>(), TArray<FProcMeshTangent>(), false);
		if (UMaterialInterface* Base = LoadObject<UMaterialInterface>(nullptr, TEXT("/Game/XW/ArtStyle/River/M_XWWaterfall.M_XWWaterfall")))
		{
			RiverFallMID = UMaterialInstanceDynamic::Create(Base, this);
			ApplyToonWaterLook(RiverFallMID);   // 水帘用卡通水同一套色
			RiverFallMID->SetScalarParameterValue(TEXT("Foam"), RiverFoam);
			RiverFallComponent->SetMaterial(0, RiverFallMID);
		}
	}
	if (Mesh.OV.Num() > 0)
	{
		RiverFallComponent->CreateMeshSection_LinearColor(1, Mesh.OV, Mesh.OT, Mesh.ON, Mesh.OUV0, Mesh.OUV1, NoUV, NoUV, TArray<FLinearColor>(), TArray<FProcMeshTangent>(), false);
		if (UMaterialInterface* Base = LoadObject<UMaterialInterface>(nullptr, TEXT("/Game/XW/ArtStyle/River/M_XWFallFoam.M_XWFallFoam")))
		{
			RiverFoamMID = UMaterialInstanceDynamic::Create(Base, this);
			RiverFallComponent->SetMaterial(1, RiverFoamMID);
		}
	}
	for (UMaterialInstanceDynamic* Mid : { RiverFallMID.Get(), RiverFoamMID.Get() })
	{
		if (!Mid) { continue; }
		Mid->SetScalarParameterValue(TEXT("HexRadius"), HexRadius);
		Mid->SetScalarParameterValue(TEXT("MapW"), MapW);
		Mid->SetScalarParameterValue(TEXT("MapH"), MapH);
	}
	if (FogComponent && FogComponent->GetFogTexture()) { ApplyRiverFxFog(FogComponent->GetFogTexture(), true); }

	// --- 5. 到河道的距离图（10 厘米一格，编码 d ∈ [−40, 87.5] 厘米 → 0 ~ 255）--------------
	BakeRiverSdf(Frame, LineSamples, HalfW, HexRadius, RiverSdfStep, *Impl);
	UploadRiverSdfTexture();
	UE_LOG(LogXW, Log, TEXT("[XW.Render] Rivers: %d lines, %d samples, %d falls, distance map %dx%d; falls at%s"), LineSamples.Num(), Mesh.SampleCount, Mesh.FallCount, Impl->RiverSdfW, Impl->RiverSdfH, *Mesh.FallWhere);
}

void AXWMapRenderer::ApplyRiverFxFog(const UTexture* FogTex, bool bFogOn)
{
	for (UMaterialInstanceDynamic* Mid : { RiverFallMID.Get(), RiverFoamMID.Get(), ToonSeaMID.Get(), ToonRiverMID.Get() })
	{
		if (!Mid) { continue; }
		if (FogTex) { Mid->SetTextureParameterValue(TEXT("FogInfo"), const_cast<UTexture*>(FogTex)); }
		Mid->SetScalarParameterValue(TEXT("FogOn"), bFogOn ? 1.0f : 0.0f);
	}
}

void AXWMapRenderer::ApplyToonWaterLook(UMaterialInstanceDynamic* Mid) const
{
	if (!Mid) { return; }
	// 四档色（浅 → 深）+ 白沫色，sRGB；同样张 style_water.html 的 PALETTES
	static const TCHAR* const Palettes[3][5] =
	{
		{ TEXT("8fe0cf"), TEXT("4fb8b0"), TEXT("2c8a95"), TEXT("1d5a72"), TEXT("f4fbf6") },   // 青绿
		{ TEXT("7cc4d6"), TEXT("3f8fb0"), TEXT("24618a"), TEXT("173a5c"), TEXT("eef6fb") },   // 墨蓝
		{ TEXT("d9897a"), TEXT("a8484a"), TEXT("7a2633"), TEXT("4a1424"), TEXT("f6e6dc") },   // 血潮
	};
	static const TCHAR* const Names[5] = { TEXT("C0"), TEXT("C1"), TEXT("C2"), TEXT("C3"), TEXT("FoamCol") };
	const int32 P = FMath::Clamp(ToonWaterPalette, 0, 2);
	for (int32 I = 0; I < 5; ++I) { Mid->SetVectorParameterValue(Names[I], FLinearColor::FromSRGBColor(FColor::FromHex(Palettes[P][I]))); }
	Mid->SetScalarParameterValue(TEXT("Foam"), ToonWaterFoam);
	Mid->SetScalarParameterValue(TEXT("Rings"), ToonWaterRings);
	Mid->SetScalarParameterValue(TEXT("Streak"), ToonWaterStreak);
}

void AXWMapRenderer::PrepareToonWater(const FWorldGenResult& Result)
{
	UMaterialInterface* Base = LoadObject<UMaterialInterface>(nullptr, TEXT("/Game/XW/ArtStyle/River/M_XWToonWater.M_XWToonWater"));
	if (!Base)
	{
		UE_LOG(LogXW, Error, TEXT("[XW.Render] Toon water material /Game/XW/ArtStyle/River/M_XWToonWater missing; sea and rivers have no material"));
		ToonSeaMID = ToonRiverMID = nullptr;
		return;
	}
	const FHexGrid Grid = Result.Map.GetMainGrid();   // 只画大地图（隐藏带子不画）
	const int32 MapW = Grid.GetWidth();
	const int32 MapH = Grid.GetHeight();
	const int32 TileCount = Grid.GetTileCount();
	ToonSeaMID = UMaterialInstanceDynamic::Create(Base, this);
	ToonRiverMID = UMaterialInstanceDynamic::Create(Base, this);
	for (UMaterialInstanceDynamic* Mid : { ToonSeaMID.Get(), ToonRiverMID.Get() })
	{
		ApplyToonWaterLook(Mid);
		// 材质按世界坐标算：换回渲染器的局部坐标（同迷雾后处理的 MapOrigin / MapScale）
		Mid->SetVectorParameterValue(TEXT("MapOrigin"), FLinearColor(GetActorLocation()));
		Mid->SetScalarParameterValue(TEXT("MapScale"), FMath::Max(GetActorScale3D().X, KINDA_SMALL_NUMBER));
		Mid->SetScalarParameterValue(TEXT("HexRadius"), HexRadius);
		Mid->SetScalarParameterValue(TEXT("MapW"), MapW);
		Mid->SetScalarParameterValue(TEXT("MapH"), MapH);
	}
	ToonSeaMID->SetScalarParameterValue(TEXT("IsSea"), 1.0f);
	ToonRiverMID->SetScalarParameterValue(TEXT("IsSea"), 0.0f);

	// --- 到海岸的距离图：水格与陆格的公共边当海岸线，每条边往外盖 130 厘米（海面的色带、浪圈都在这以内）----
	const float HalfW = FMath::Sqrt(3.0f) * HexRadius * 0.5f;
	const FVector2D CornerOffsets[6] =
	{
		FVector2D(0.0, -HexRadius), FVector2D(HalfW, -HexRadius * 0.5), FVector2D(HalfW, HexRadius * 0.5),
		FVector2D(0.0, HexRadius), FVector2D(-HalfW, HexRadius * 0.5), FVector2D(-HalfW, -HexRadius * 0.5),
	};
	const float Step = RiverSdfStep;
	const float Reach = 130.0f;
	const FVector2D Min(-HexRadius * 2.0f, -HexRadius * 2.0f);
	const int32 W = Align(FMath::CeilToInt((MapW * 2.0f * HalfW + HexRadius * 4.0f) / Step), 256);   // 宽对齐 256，同河的距离图
	const int32 H = FMath::CeilToInt((MapH * 1.5f * HexRadius + HexRadius * 4.0f) / Step);
	TArray<float> Dist;
	Dist.Init(1e9f, W * H);
	int32 CoastEdges = 0;
	for (int32 Index = 0; Index < TileCount; ++Index)
	{
		if (!Result.Map.GetTile(Index).IsWater()) { continue; }
		const FVector Centre = GetTileWorldLocation(Index, MapW, MapH);
		const FVector2D C(Centre.X, Centre.Y);
		for (int32 E = 0; E < 6; ++E)
		{
			const int32 Nb = Grid.GetNeighbor(Index, GetEdgeDirection(E));
			if (Nb == INDEX_NONE || Result.Map.GetTile(Nb).IsWater()) { continue; }
			++CoastEdges;
			const FVector2D A = C + CornerOffsets[E], B = C + CornerOffsets[(E + 1) % 6];
			const FVector2D D = B - A;
			const float LL = FMath::Max(float(D.SizeSquared()), 1.0f);
			const int32 X0 = FMath::Max(0, FMath::FloorToInt((FMath::Min(A.X, B.X) - Reach - Min.X) / Step));
			const int32 X1 = FMath::Min(W - 1, FMath::CeilToInt((FMath::Max(A.X, B.X) + Reach - Min.X) / Step));
			const int32 Y0 = FMath::Max(0, FMath::FloorToInt((FMath::Min(A.Y, B.Y) - Reach - Min.Y) / Step));
			const int32 Y1 = FMath::Min(H - 1, FMath::CeilToInt((FMath::Max(A.Y, B.Y) + Reach - Min.Y) / Step));
			for (int32 J = Y0; J <= Y1; ++J)
			{
				for (int32 I = X0; I <= X1; ++I)
				{
					const FVector2D Q(Min.X + (I + 0.5f) * Step, Min.Y + (J + 0.5f) * Step);
					const float T = FMath::Clamp(float(FVector2D::DotProduct(Q - A, D)) / LL, 0.0f, 1.0f);
					float& Cell = Dist[J * W + I];
					Cell = FMath::Min(Cell, float(FVector2D::Distance(Q, A + D * T)));
				}
			}
		}
	}
	TArray<uint8> Bytes;
	Bytes.SetNumUninitialized(Dist.Num());
	for (int32 K = 0; K < Dist.Num(); ++K) { Bytes[K] = static_cast<uint8>(FMath::RoundToInt(FMath::Clamp(Dist[K] * 2.0f, 0.0f, 255.0f))); }   // 先夹再取整，同河的距离图
	CoastSdfTexture = UTexture2D::CreateTransient(W, H, PF_G8);
	if (CoastSdfTexture)
	{
		CoastSdfTexture->Filter = TF_Bilinear;
		CoastSdfTexture->SRGB = false;
		CoastSdfTexture->AddressX = TA_Clamp;
		CoastSdfTexture->AddressY = TA_Clamp;
		FTexture2DMipMap& Mip = CoastSdfTexture->GetPlatformData()->Mips[0];
		void* Data = Mip.BulkData.Lock(LOCK_READ_WRITE);
		FMemory::Memcpy(Data, Bytes.GetData(), Bytes.Num());
		Mip.BulkData.Unlock();
		CoastSdfTexture->UpdateResource();
		ToonSeaMID->SetTextureParameterValue(TEXT("CoastSdf"), CoastSdfTexture);
		ToonSeaMID->SetVectorParameterValue(TEXT("CoastRect"), FLinearColor(Min.X, Min.Y, W * Step, 0.0f));
		ToonSeaMID->SetScalarParameterValue(TEXT("CoastSizeY"), H * Step);
	}
	if (FogComponent && FogComponent->GetFogTexture()) { ApplyRiverFxFog(FogComponent->GetFogTexture(), true); }
	UE_LOG(LogXW, Log, TEXT("[XW.Render] Toon water: palette %d, %d coast edges, coast map %dx%d"), ToonWaterPalette, CoastEdges, W, H);
}
