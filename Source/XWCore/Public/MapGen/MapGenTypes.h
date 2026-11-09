// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"

/**
 * ============================================================================
 * 地图生成的公共类型
 * ============================================================================
 */


// ---------------------------------------------------------------------------
// FScalarField —— 高分辨率方形栅格上的一个标量场
// ---------------------------------------------------------------------------
/**
 * 高度、温度、降水这些连续场都用它。
 *
 * 【X 环绕】与 hex 地图一致，横向环绕成筒状。
 *           越界的 X 自动折回，所以采样时不用做边界判断。
 * 【Y 钳制】纵向不环绕（南北极），越界的 Y 钳到边缘。
 */
struct FScalarField
{
	TArray<float> Data;
	int32 Width = 0;
	int32 Height = 0;

	void Init(int32 InWidth, int32 InHeight, float InitialValue = 0.0f)
	{
		Width = InWidth;
		Height = InHeight;
		Data.Reset();
		Data.Init(InitialValue, Width * Height);
	}

	bool IsValid() const { return Width > 0 && Height > 0 && Data.Num() == Width * Height; }

	/** X 环绕，Y 钳制 */
	FORCEINLINE int32 WrapIndex(int32 X, int32 Y) const
	{
		const int32 Wx = ((X % Width) + Width) % Width;
		const int32 Cy = FMath::Clamp(Y, 0, Height - 1);
		return Cy * Width + Wx;
	}

	FORCEINLINE float& At(int32 X, int32 Y) { return Data[WrapIndex(X, Y)]; }
	FORCEINLINE float  At(int32 X, int32 Y) const { return Data[WrapIndex(X, Y)]; }

	/** 直接按线性下标访问（调用者保证有效），批量遍历时用 */
	FORCEINLINE float& operator[](int32 Index) { return Data[Index]; }
	FORCEINLINE float  operator[](int32 Index) const { return Data[Index]; }

	int32 Num() const { return Data.Num(); }

	/** 求当前值域 */
	void GetRange(float& OutMin, float& OutMax) const
	{
		OutMin = TNumericLimits<float>::Max();
		OutMax = TNumericLimits<float>::Lowest();
		for (float Value : Data)
		{
			OutMin = FMath::Min(OutMin, Value);
			OutMax = FMath::Max(OutMax, Value);
		}
	}

	/**
	 * 可分离盒式模糊。X 方向环绕，Y 方向钳制。
	 *
	 * 主要用途：把板块基础高度的**硬台阶**抹成渐变。
	 * 板块边界上一个像素内落差 0.28，而噪声在上百像素尺度上变化 ——
	 * 不抹开的话台阶必然压过噪声，海岸线会被钉死在 Voronoi 边上，
	 * 呈现出一眼假的平滑曲线。抹开之后噪声才能真正把海岸线打碎。
	 *
	 * 物理上也说得通：现实中的大陆边缘是渐变的大陆架，不是垂直的墙。
	 */
	void BoxBlur(int32 Radius, int32 Passes)
	{
		if (Radius <= 0 || Passes <= 0 || !IsValid())
		{
			return;
		}

		TArray<float> Temp;
		Temp.SetNumUninitialized(Data.Num());
		const float InvWindow = 1.0f / static_cast<float>(2 * Radius + 1);

		for (int32 Pass = 0; Pass < Passes; ++Pass)
		{
			// 横向：X 环绕
			for (int32 Y = 0; Y < Height; ++Y)
			{
				for (int32 X = 0; X < Width; ++X)
				{
					float Sum = 0.0f;
					for (int32 Offset = -Radius; Offset <= Radius; ++Offset)
					{
						Sum += At(X + Offset, Y);
					}
					Temp[Y * Width + X] = Sum * InvWindow;
				}
			}
			Data = Temp;

			// 纵向：Y 钳制（南北极不环绕）
			for (int32 Y = 0; Y < Height; ++Y)
			{
				for (int32 X = 0; X < Width; ++X)
				{
					float Sum = 0.0f;
					for (int32 Offset = -Radius; Offset <= Radius; ++Offset)
					{
						Sum += At(X, Y + Offset);
					}
					Temp[Y * Width + X] = Sum * InvWindow;
				}
			}
			Data = Temp;
		}
	}

	/** 线性归一化到 [0,1]。全场等值时整体置 0。 */
	void NormalizeInPlace()
	{
		float MinValue, MaxValue;
		GetRange(MinValue, MaxValue);

		const float Range = MaxValue - MinValue;
		if (Range <= KINDA_SMALL_NUMBER)
		{
			for (float& Value : Data) { Value = 0.0f; }
			return;
		}

		const float InvRange = 1.0f / Range;
		for (float& Value : Data)
		{
			Value = (Value - MinValue) * InvRange;
		}
	}
};


// ---------------------------------------------------------------------------
// 板块
// ---------------------------------------------------------------------------
/**
 * 板块类型。决定基础高度 —— 这是"大陆为什么成块"的根本原因：
 * 不是噪声碰巧堆出来的，而是大陆板块整体就比海洋板块高。
 */
enum class EPlateType : uint8
{
	Oceanic = 0,      // 海洋板块，基础高度低
	Continental,      // 大陆板块，基础高度高
};

struct FPlateInfo
{
	/** 板块种子点在高分辨率栅格上的位置 */
	FVector2f SeedPosition = FVector2f::ZeroVector;

	/** 运动方向（单位向量）。两板块的相对运动决定边界是碰撞还是张裂。 */
	FVector2f Motion = FVector2f::ZeroVector;

	EPlateType Type = EPlateType::Oceanic;
};


// ---------------------------------------------------------------------------
// 生成参数
// ---------------------------------------------------------------------------
/**
 * 全部参数集中在这里，M0.4 的调试面板会把它们暴露成可实时拖动的滑条。
 * 默认值是一套"看起来像地球"的合理起点，不是最终平衡值。
 */
struct FMapGenParams
{
	// --- 基本 ---------------------------------------------------------
	int32 Seed = 0;

	/** 六边形地图尺寸。2026-09-14 由 84×54（≈4500 格）每边 ×2 改为 168×108（≈18000 格）。 */
	int32 HexWidth = 80;    // L9c 地图 M2（2026-10-30 用户定丙：全世界约 700 人）由 168 × 108 缩成 80 × 52
	int32 HexHeight = 52;

	/**
	 * 高分辨率栅格 = hex 尺寸 × 这个倍数。
	 * 4 倍时一条跨 3 格的山脉在栅格上有 12 格宽 —— 足够让雨影形成。
	 */
	int32 ResolutionMultiplier = 4;

	// --- Pass 1 板块构造 ----------------------------------------------
	int32 PlateCount = 12;

	/** 大陆板块占比。剩下的是海洋板块。 */
	float ContinentalPlateRatio = 0.40f;

	/**
	 * 大陆板块与海洋板块的基础高度。
	 *
	 * ⚠️ 两者的**差值**要和 NoiseAmplitude 相称。差值远大于噪声幅度时，
	 *    海岸线会完全贴着板块边界走，变成平滑的曲线 —— 一眼假。
	 *    板块应该提供"大陆倾向于长在这里"的趋势，而不是直接画出海岸线。
	 */
	float ContinentalBaseHeight = 0.60f;
	float OceanicBaseHeight = 0.32f;

	/** 板块边界的影响范围（占栅格宽度的比例）。越大山脉带越宽。 */
	float BoundaryFalloff = 0.04f;

	/**
	 * 边界隆起/下陷的强度。
	 *
	 * ⚠️ 必须**小于**板块基础高度差，否则陆地会沿着碰撞带长成缎带
	 *    —— 变成"大陆长在山脉上"，因果颠倒。
	 *    海洋板块上的碰撞带只应偶尔冒出岛弧（现实中的日本、阿留申），
	 *    而不是整条隆起成陆桥。
	 */
	float TectonicUplift = 0.22f;

	// --- Pass 2 高度场 ------------------------------------------------
	// 三个来源各有独立的幅度，互不耦合。它们的相对大小决定了地图的"因果"：
	//   板块基础高度差 ≈ 0.28   ← 最大，决定"大陆在哪"
	//   构造抬升       ≤ 0.22   ← 次之，在大陆上造山、在海里造岛弧
	//   噪声           ≤ 0.32   ← 提供分形细节，把海岸线打碎
	float NoiseFrequency = 3.2f;
	int32 NoiseOctaves = 7;
	float NoisePersistence = 0.55f;
	float NoiseLacunarity = 2.0f;

	/** 噪声对高度的最大扰动幅度 */
	float NoiseAmplitude = 0.32f;

	/**
	 * 域扭曲（domain warping）：先用另一层噪声把采样坐标本身推歪，再去采高度。
	 *
	 * 这是让地形从"团块状"变成"有机形态"的关键一招 —— 不做的话，
	 * 分形噪声出来的海岸线是圆润的斑点；做了之后会出现半岛、海湾、狭长地峡。
	 * 0 = 关闭。
	 */
	float DomainWarpStrength = 0.15f;
	float DomainWarpFrequency = 2.0f;

	/**
	 * 板块基础高度的模糊半径（栅格数）与遍数。
	 * 把板块边界的硬台阶抹成大陆架式的渐变，见 FScalarField::BoxBlur 的说明。
	 * 半径 0 = 不模糊（会得到贴着 Voronoi 边界的假海岸线）。
	 */
	int32 PlateBlurRadius = 9;
	int32 PlateBlurPasses = 2;

	/** 板块边界的抖动强度。0 = 边界是笔直的 Voronoi 线（很假），越大越自然。 */
	float BoundaryJitter = 0.06f;

	/**
	 * 目标陆地占比。
	 * ⚠️ 海平面**不是固定值**，而是按这个比例反推出来的 ——
	 *    对全部高度排序取分位数。这样无论噪声怎么抖，每张图的陆地比例都稳定。
	 */
	float TargetLandRatio = 0.50f;   // 2.0 B2-1（用户 11-07）：陆地约一半；XWMapRenderer.h 同一个默认值要一起改

	// --- Pass 3 温度 --------------------------------------------------
	/**
	 * 纬度温度曲线的指数。
	 * 1.0 = 线性；>1 让中纬度保持温和、寒冷集中在两极（更像地球）。
	 */
	float TemperatureLatitudeExponent = 1.25f;

	/**
	 * 海拔每升高 1.0（归一化高度）降多少温。
	 *
	 * ⚠️ 别调太高。丘陵+山脉占了陆地的 38%，递减率 0.55 时
	 *    连中纬度的山地都会被打成苔原，实测极地荒原一度占到陆地的 38.5%。
	 */
	float AltitudeLapseRate = 0.35f;

	// --- Pass 4 风带 --------------------------------------------------
	// 照搬地球的三环流圈。风向决定雨影长在山的哪一侧，所以这三个带的
	// 分界纬度直接决定了沙漠会出现在哪里。
	/** 低纬信风带的结束纬度（0=赤道，1=极点） */
	float TradeWindLatitude = 0.33f;
	/** 中纬西风带的结束纬度 */
	float WesterlyLatitude = 0.66f;

	float TradeWindStrength = 1.0f;       // 低纬：东风（吹向西）
	float WesterlyStrength = 1.0f;        // 中纬：西风（吹向东）
	float PolarEasterlyStrength = 0.7f;   // 高纬：东风（吹向西）

	// --- Pass 5 降水 --------------------------------------------------
	/** 水面每格向空气补充多少湿度（会再乘以温度：暖水蒸发多） */
	float EvaporationRate = 0.10f;

	/** 陆地上每格的基础降雨比例 */
	float BaseRainRate = 0.035f;

	/**
	 * ★ 地形抬升降雨的强度 —— **雨影效应的核心参数**。
	 * 空气爬山时被迫降雨，翻过山脊后已经干透 → 背风坡成为沙漠。
	 * 调大则山两侧的干湿对比更强烈。
	 */
	float OrographicLiftFactor = 4.0f;

	/**
	 * 对流降雨强度。
	 *
	 * 输送模型只能表达"风把水吹过来"，但现实中赤道最湿是因为**空气上升**
	 * （赤道辐合带），不是因为风吹。少了这一项，赤道不会形成雨林。
	 *
	 * 按温度平方加权：越热对流越强。同时仍受当地湿度限制，
	 * 所以炎热潮湿的沿海变雨林，而炎热干燥的内陆仍是沙漠。
	 */
	float ConvectiveRainFactor = 0.06f;

	/**
	 * ★ 陆地蒸腾回收率：落在陆地上的雨，有多少比例会蒸腾回大气继续向内陆输送。
	 *
	 * 少了这一项，湿度只能来自上风向的海洋、并且一路乘性衰减，
	 * 大陆内部会无一例外地干成沙漠 —— 实测中位数降水只有 0.06，一半陆地是荒漠。
	 *
	 * 现实中植被与土壤会把大量降水送回大气（亚马逊约一半的降雨是自己循环出来的），
	 * 这正是大陆内部还能有森林与草原的原因。
	 */
	float LandMoistureRecycling = 0.60f;

	/**
	 * 降水的曲线校正指数。<1 会把右偏的长尾压平、把中位数抬起来。
	 *
	 * 乘性衰减天然产生对数正态式的分布：少数迎风坡极湿、大片内陆挤在接近 0 的地方。
	 * 直接线性归一化的话，生物群系的四个降水档位里会有三档几乎没有格子。
	 */
	float RainfallCurveExponent = 0.65f;

	/** 空气的最大持水量随温度变化：冷空气存不住水，所以极地是荒漠 */
	float HumidityCapacityCold = 0.15f;
	float HumidityCapacityWarm = 1.0f;

	/** 让湿度场稳定下来需要绕地球几圈（因为 X 环绕，第一圈是在"预热"） */
	int32 MoistureLaps = 2;

	/**
	 * 降水归一化的基准分位数（只统计陆地）。
	 *
	 * ⚠️ 不能用全场最大值做基准：山脊上的抬升降雨是极端值，
	 *    拿它当 1.0 会把其余所有地方压到接近 0，整张降水图变成一片均匀的干燥色，
	 *    生物群系分类也就全废了。取 0.95 分位数，超出的直接钳到 1。
	 */
	float RainfallNormalizePercentile = 0.95f;

	// --- 降采样到 Hex -------------------------------------------------
	/**
	 * 高度降采样时向最大值偏移的程度。0 = 纯平均，1 = 纯取最大值。
	 *
	 * ⚠️ 纯平均会把山脉抹平：一条 12 栅格宽的山脊降到 hex 上只占 3 格，
	 *    周围的低地会把它平均掉，山就没了。所以要偏向最大值。
	 */
	float HeightDownsampleMaxBias = 0.65f;

	// --- 起伏比例（占陆地的比例，不是绝对高度阈值） -------------------
	/**
	 * ⚠️ 这里用**比例**而不是绝对高度阈值，理由和海平面完全一样：
	 *    陆地的高度分布是右偏的，绝大多数陆地只比海平面高一点点。
	 *    写死绝对阈值的话，几乎没有格子够得着，山脉会在降采样后整个消失。
	 *
	 * 按比例定则无论高度怎么分布，山地丘陵的占比都稳定。
	 */
	float MountainLandRatio = 0.10f;   // 山脉占陆地的比例
	float HillLandRatio = 0.28f;       // 丘陵占陆地的比例（不含山脉）

	// --- 地形混合与山（L9c 地图 M1，2026-10-30 用户定：地形要混着长、有渐变；山不只靠高度，平原里也有孤山与台地；大平原还要有）---
	float TempNoiseAmp = 0.30f;        // 温度的大块噪声幅度：温度带边缘弯进弯出
	float TempNoiseFreq = 4.0f;
	float TempDetailAmp = 0.10f;       // 温度的细噪声
	float TempDetailFreq = 14.0f;
	float RainNoiseAmp = 0.60f;        // 降水乘 (1 ± 这个) 的噪声
	float RainNoiseFreq = 6.0f;
	float BandJitterTemp = 0.14f;      // 分档前给温度加的斑块抖动：档的交界处两边的地形混成小块
	float BandJitterRain = 0.16f;
	float BandPatchTiles = 4.0f;
	float ContinentalityStrength = 0.15f;   // 大陆性：离海最远处的降水打几折（1 − 这个）
	float ContinentalityRange = 10.0f;     // 离海多少格打满       // 过渡斑块大概几格一块
	float HillHeightWeight = 0.4f;     // 丘陵度 = 高度排名 × 这个 + 和邻格的落差排名 × 下一个 + 斑块噪声 × 再下一个
	float HillReliefWeight = 0.4f;
	float HillNoiseWeight = 0.2f;
	float MountainRidgeShare = 0.6f;   // 山里脊线的份额（沿板块碰撞与陡处）
	float MountainLoneShare = 0.15f;   // 山里平原孤山的份额；其余是高地山群
	int32 LonePeakSpacing = 6;         // 孤山之间至少隔几格
	int32 MountainBlobNeighbors = 6;   // 山的六个邻格里有这么多也是山，中间这格改成丘陵（防一大团）
	float BasinLandShare = 0.25f;      // 大平原（盆地）占陆地的比例：不撒孤山台地、丘陵少放
	float BasinFreq = 3.0f;
	float BasinHillFactor = 0.5f;      // 盆地里的丘陵度乘这个
	float MesaPerLand = 0.008f;        // 低地台地（方山孤丘）：每格陆地几个
	int32 MesaSpacing = 8;
	int32 MesaMaxTiles = 7;

	// --- Pass 7 生物群系 ----------------------------------------------
	/**
	 * 温度分档 —— ⚠️ 这里用**固定阈值**，不用分位数。
	 *
	 * 和海平面/起伏/降水不同：温度的 [0,1] 本身就有明确语义（赤道=1，极地=0），
	 * 它直接对应纬度。用分位数会强行让 20% 的地图落进每一档，
	 * 那就等于抹掉了"这张图整体偏热还是偏冷"的信息，是错的。
	 *
	 * 判据：**当一个场的绝对值有真实语义时用固定阈值，只有相对排序才用分位数。**
	 */
	float TempFrigidMax = 0.12f;      // < 此值为极寒
	float TempColdMax = 0.28f;        // 寒冷
	float TempTemperateMax = 0.48f;   // 温和
	float TempWarmMax = 0.70f;        // 温暖；以上为炎热

	/**
	 * 降水分档。降水已按陆地分位定标过（Pass 5），
	 * 配合实测分布 p25=0.23 / p50=0.35 / p75=0.55 / p90=0.82，
	 * 这组阈值给出约 23% / 35% / 27% / 15% 的四档占比。
	 */
	float RainAridMax = 0.22f;        // < 此值为干旱
	float RainSemiAridMax = 0.42f;    // 半干
	float RainHumidMax = 0.68f;       // 湿润；以上为多雨

	/** 水域：深度在海平面的这个比例以上也算海岸（大陆架） */
	float ShelfDepthRatio = 0.86f;

	/** 沙漠格成为绿洲的概率 */
	float OasisChance = 0.020f;

	/** 海岸格成为礁石的概率 */
	float ReefChance = 0.10f;

	/** 该纬度以上的水域结冰 */
	float IceLatitude = 0.88f;

	// --- Pass 8 水文 --------------------------------------------------
	/**
	 * 河流的流量阈值分位数。流量进入前 (1-此值) 的边成为河流。
	 * 又一次用分位数而不是绝对阈值 —— 流量的绝对值取决于降水定标，没有语义。
	 */
	float RiverFlowPercentile = 0.90f;

	/**
	 * 洼地被填平的深度超过此值时，该格成为湖泊。
	 * 阈值太低会到处是水洼，太高则一个湖也没有。
	 */
	float LakeFillDepthThreshold = 0.0035f;

	/** 临河的平地成为泛滥平原的概率 */
	float FloodplainChance = 0.55f;

	// --- Pass 15 高度层与坡（2026-09-26，ER-6-8 6-a）----------------------
	//
	//   原来是 3D 渲染器的观感选项（开局向导「美术」页），用户 2026-09-26 定：
	//   有高低差的地方要走坡，于是它们决定人能走到哪，改成地图规则，开局定死。

	/** 陆地最高分到第几层（2026-10-03 7 → 5：层少、台地宽、边更长更直） */
	int32 TerraceMaxTiers = 5;

	/** 高度曲线。<1 抬高低地（起伏更饱满），>1 压低低地 */
	float TerraceHeightExponent = 0.65f;

	/** 分层前先把每格高度和周围这么多格（只算陆地）取平均：去掉单格噪点，层成片（0 = 不模糊；2026-10-03） */
	int32 TerraceBlurRadius = 1;

	/** 分层后做几轮「多数邻居」平滑：六个邻格里有 4 个以上同属另一层，这格就改成那一层——抹掉单格凸起、凹坑、一格宽的缺口，边缘变直 */
	int32 TerraceSmoothPasses = 2;

	/** 相邻两格可走的陆地最多差几层（挨着山、挨着水的不管；差得多就把高的往下削）。0 = 不限（2026-10-03 用户定甲：限成 1，台地像梯田） */
	int32 TerraceMaxStep = 1;

	/** 当「坡底」的格子比例（0~1）；被选中的坡底挑一个合格的高一层邻格做成坡（坡只要「伸出去」的形状，见 TerracePass）。
	 *  2026-10-03 0.15 → 1.0：合格位置本来就少，全部用上（不同层的坡照样隔开） */
	float TerraceSlopeChance = 1.0f;

	/** 这么多格以内已经有「连接别的层」的坡，就不放（不同层的坡别挤在一起；2026-10-03 用户定 2） */
	int32 TerraceSlopeSpacing = 2;

	/** 补坡后仍接不上、且不超过这么多格的平台算孤台（按山处理；2026-10-03 用户定 7） */
	int32 TerraceStrandedMaxSize = 7;

	/** 河谷（2026-11-01 用户定，DevDocs/5-Flow/Plans/河流.md）：1 = 河边高的一格、隔河的邻格全都比它低时削到那些邻格里最高的一层（只削一遍，不往上游传）；0 = 关 */
	int32 TerraceRiverValley = 1;

	/** 树根（2.0 落地 B2-3，世界构造第六节）：占几圈（1 = 中心加一圈共 7 格）、比全图最高层再高几层（至少 2：四周都是走不上去的断崖）、
	 *  正中是水时往外几格内找陆地当中心 */
	int32 TreeRootRadius = 1;
	int32 TreeRootLift = 2;
	int32 TreeRootSearchRadius = 6;

	/** 隐藏带子（2.0 落地 B8c / B2-7，世界构造第六节）：地图南边多生成几行（神迹战、以后神战星空层）；一片战场的半径；
	 *  战场离大地图、战场彼此之间隔几格深渊（隔得比射程、视野、战斗区域都远，两边互不相干）。行数 = 间隔 + 2 × 半径 + 2；0 = 不生成 */
	int32 ArenaBandRows = 16;
	int32 ArenaRadius = 3;
	int32 ArenaGap = 8;

	// --- Pass 10 资源 -------------------------------------------------
	/** 各类资源占陆地格的比例（安抚物不上地图，ER-6-11g pre-1） */
	float BonusResourceDensity = 0.11f;

	/**
	 * ⭐ 奇珍点位密度（2026-09-21）。
	 * ⚠️ 与安抚物**同量级**起步 —— ⏳ 等安宁度上线看实际缺口再标定。
	 */
	float LuxuryResourceDensity = 0.09f;
	float StrategicResourceDensity = 0.048f;

	/** 同类资源之间的最小间距，避免扎堆 */
	int32 ResourceMinSpacing = 2;

	// --- Pass 14 地质：火山 · 火山土 · 地热裂缝（2026-09-24，ER-1-6）----
	// ⚠️ 数量与比例都是**本作参数**，civilopedia 只说「通常位于大陆边缘 / 两块大陆板块之间」

	/** 每多少陆地格放一座火山（按陆地格数乘） */
	float VolcanoDensity = 0.003f;

	/** 火山之间的最小间距 */
	int32 VolcanoMinDistance = 4;

	/** 火山相邻的陆地格，有多大机率是火山土 */
	float VolcanicSoilChance = 0.5f;

	/** 每多少陆地格放一处地热裂缝 */
	float GeothermalDensity = 0.003f;

	/** 地热裂缝之间的最小间距 */
	int32 GeothermalMinDistance = 3;

	// --- Pass 11 神迹 -------------------------------------------------
	/** 神迹之间的最小间距（L9c 地图 M2：地图缩到 80 × 52、神迹全放，8 → 4） */
	int32 LandmarkMinDistance = 4;

	/** 每座神迹至少分几格陆地：陆地不够的小图按比例少放（默认图全放） */
	int32 LandmarkLandPerWonder = 30;

	// --- 内容兜底（L9c 地图 M2，2026-10-30 用户定：缩图以后所有资源与神迹都要出现）---
	int32 GuaranteeLuxuryMin = 2;      // 每种奇珍至少几处
	int32 GuaranteeStrategicMin = 2;   // 每种战略资源至少几处
	int32 GuaranteeBonusMin = 3;       // 每种加成资源至少几处

	/** 大陆要多大才被纳入"每大陆至少一个"的约束 */
	int32 LandmarkContinentMinSize = 40;

	/**
	 * 局部重试的上限。
	 *
	 * ⚠️⚠️ **超了不会重生成整张图**（旧注释写错了）——
	 *    当前实现是放弃剩余名额，静默少放几个神迹。
	 *
	 * ⏳ **挂起：神迹内容设计缺口**（2026-09-10 用户定）。
	 *    神迹的模板与实例表至今未建（见 Core/XWId.h 的 FLandmarkId），
	 *    内容没定之前「少放几个」不影响任何已实现的系统，
	 *    所以暂不把它升级成硬失败。⭐ 等神迹设计落地时，
	 *    这里的放弃分支与 FWorldGenResult::Validate() 要一并重做。
	 */
	int32 LandmarkPlacementAttempts = 400;

	// --- Pass 12 起始点 -----------------------------------------------
	int32 CivilizationCount = 8;

	/** 各文明起始点之间的最小间距 */
	int32 StartMinDistance = 10;

	/**
	 * 起始点候选的分位**区间**（上下都封口）。
	 *
	 * 这是「纯公平分配」的实现方式：把候选限制在一条窄带里，
	 * 各起始点的评分自然接近，不必事后去改地形补偿弱起始点。
	 *
	 * ⚠️ **上限必须封口。** 早期版本只设了下限（"评分前 35%"），
	 *    区间从最好一路延伸到中等，而贪心又从最高分往下取 ——
	 *    结果第一个文明拿到全图最好的格、最后一个拿到区间底部的，
	 *    实测评分极差达到均值的 62%（106.8 vs 192.3），近乎两倍差距。
	 *
	 * 顺带把顶端那几格极端优质的地块排除在外，留给别的用途。
	 */
	float StartCandidateMinPercentile = 0.78f;
	float StartCandidateMaxPercentile = 0.96f;

	/** 起始点评分的权重 */
	float StartScoreFoodWeight = 1.0f;
	float StartScoreProductionWeight = 0.8f;
	float StartScoreFreshWaterWeight = 3.0f;

	/** 出生点尽量避开走不出去的高地：不在本块陆地「走得通的主体」里的格，评分乘这个数（2026-10-03 用户定「尽量避开」） */
	float StartScoreSeparatePieceFactor = 0.3f;
	float StartScoreResourceWeight = 1.5f;

	bool IsValid() const
	{
		return HexWidth > 0 && HexHeight > 0
			&& ResolutionMultiplier >= 1
			&& PlateCount >= 2;
	}

	int32 GetFieldWidth() const { return HexWidth * ResolutionMultiplier; }
	int32 GetFieldHeight() const { return HexHeight * ResolutionMultiplier; }
};
