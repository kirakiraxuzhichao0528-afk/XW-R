// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "MapGen/WorldMapBuilder.h"
#include "Hex/HexGrid.h"
#include "Entity/EntityHandles.h"
#include "XWMapRenderer.generated.h"

class UProceduralMeshComponent;
class UMaterialInterface;
class FMapGenContext;

/**
 * 水体预设 —— **一条 = Stylized Water 素材包的一个风格族**。
 *
 * ⭐ 素材包本身就是按风格分好的：`Materials/Presets/{Classic,Fantasy,Lightweight,
 *    Pirate,Retro}/`，每族都有 `MI_Water_X`（水面）、`MI_Water_X_River`（河流）、
 *    `MI_Water_X_Ocean`（外海）。选一条会同时填好「海面材质」「河流材质」。
 *
 * ⚠️⚠️ 水深**不再**由预设填（2026-09-16 用户定：默认水深 500）。
 *    每个风格的 `Shallow Damping Depth` 不同（2026-09-15 实测 Classic 250 /
 *    Fantasy 300 / Lightweight 100 / Pirate 100 / Retro 400），海比它浅，
 *    整片水都落在"浅水阻尼"区间里，吸收色与散射色**基本不生效**。
 *    ⭐ 500 比五族都深，所以换哪个风格都不用再跟着改水深。
 *    （2026-09-15 ~ 16 之间曾由预设自动填成上面那组值。）
 *
 * ⚠️ `Lightweight` 是唯一**不做位移波**的一族（没开 `WaterDisplacement?`）。
 *    其余四族开着位移波，但我们的水面网格顶点太少，波推不出来 ——
 *    详见「主浪高度」那一项的说明。
 */
UENUM(BlueprintType)
enum class EXWWaterPreset : uint8
{
	/** ⭐ 最省，且本来就不做位移波，与我们的低面数水面天然相容 */
	Lightweight  UMETA(DisplayName = "轻量（Lightweight，水深需 ≥ 100）"),

	Classic      UMETA(DisplayName = "经典（Classic，水深需 ≥ 250）"),
	Fantasy      UMETA(DisplayName = "奇幻（Fantasy，水深需 ≥ 300）"),
	Pirate       UMETA(DisplayName = "海盗（Pirate，水深需 ≥ 100）"),
	Retro        UMETA(DisplayName = "复古（Retro，水深需 ≥ 400）"),

	/** 不套预设，直接用下面「海面材质」「河流材质」当前的值 */
	Custom       UMETA(DisplayName = "自定义（不套预设）"),
};

/**
 * ============================================================================
 * AXWMapRenderer —— 把 FWorldMap 画成 3D 六边形地块
 * ============================================================================
 *
 * 【为什么用 ProceduralMeshComponent 而不是 HISM】
 *   原方案写的是 HISM（每格一个六棱柱实例）。但 HISM 需要一个**六棱柱静态网格资产**，
 *   而这个工作流产不出 .uasset；运行时构建 UStaticMesh 又有 API 风险。
 *
 *   改成整张地图一个程序化网格：零资产依赖、一次绘制调用、顶点色直接带地形颜色。
 *   固定视角的 2.5D 下，这个选择其实比 HISM 更合适 ——
 *   反正不需要每格独立的变换，也不需要实例化剔除。
 *
 * 【⚠️ 横向环绕的视觉处理：2026-09-10 起默认只画一张】
 *   地图逻辑上横向环绕成筒状。原先左右各再画一份（共三份）让接缝连续，
 *   但拉远时会**同时看见三张图**，像地图拼接 —— 用户实机反馈的正是这个。
 *   ⭐ 现在默认只画一张，相机改为自由镜头且不再横向回卷。
 *   ⏳ bDrawWrapCopies 打开即可恢复三份，代价是三倍三角形
 *      （4500 格 × 18 三角 = 8 万，三份 24 万，性能上无压力）。
 *
 * 【几何】
 *   尖顶六边形，每格一个从基准面拉起的棱柱：
 *   顶面 6 个三角（中心扇形）+ 6 圈侧裙。高度由起伏决定。
 * ============================================================================
 */
UCLASS()
class XW_API AXWMapRenderer : public AActor
{
	GENERATED_BODY()

public:
	AXWMapRenderer();

	/**
	 * 六边形的外接圆半径（格心到顶点），单位厘米。
	 *
	 * ⭐ 2026-09-14：由 100.0 改为 115.4701，对齐 KayKit 六边形素材。
	 *    素材按「平边间距 = 200 cm」的整数规格建模，故外接圆半径 R = 200/√3 = 115.4701。
	 *    校验（与 Content/XW/KayKit/Tiles/Base 实测包围盒逐项吻合）：
	 *      ColumnSpacing = √3 × R = 200.000  ← 正好等于素材平边宽度
	 *      RowSpacing    = 1.5  × R = 173.205
	 *      角点偏移 X    = ±√3/2 × R = ±100.00   （实测 sizeX/2 = 100.00）
	 *      角点偏移 Y    = ±R        = ±115.47   （实测 sizeY/2 = 115.47）
	 *
	 */
	UPROPERTY(EditAnywhere, Category = "XW|地图",
		meta = (DisplayName = "六边形外接圆半径（厘米）"))
	float HexRadius = 115.4701f;

	/** 平地/丘陵/山脉的抬升高度。⚠️ 仅程序化网格路径用，KayKit 路径走「起伏」那组 */
	UPROPERTY(EditAnywhere, Category = "XW|地图",
		meta = (DisplayName = "平地高度（仅程序化网格）"))
	float FlatHeight = 20.0f;

	UPROPERTY(EditAnywhere, Category = "XW|地图",
		meta = (DisplayName = "丘陵高度（仅程序化网格）"))
	float HillHeight = 90.0f;

	UPROPERTY(EditAnywhere, Category = "XW|地图",
		meta = (DisplayName = "山脉高度（仅程序化网格）"))
	float MountainHeight = 260.0f;

	/** 水面相对基准面的高度（负值 = 下凹） */
	UPROPERTY(EditAnywhere, Category = "XW|地图",
		meta = (DisplayName = "水面高度（负值下凹）"))
	float WaterDepth = -30.0f;

	/**
	 * 是否在左右各复制一份地图，让横向环绕看起来连续。
	 *
	 * ⚠️ 2026-09-10 改为**默认关**：拉远时会同时看见三张图，像地图拼接。
	 *    ⭐ 相机同日改为自由镜头 + 单张地图，不再做横向回卷。
	 *    ⏳ 将来若要恢复筒状世界的视觉连续，把这条打开，
	 *       并把相机的 bLimitZoomToMapWidth 一起打开。
	 */
	UPROPERTY(EditAnywhere, Category = "XW|地图",
		meta = (DisplayName = "左右复制地图（横向环绕）"))
	bool bDrawWrapCopies = false;

	// =====================================================================
	// ⭐ KayKit 素材渲染（2026-09-14 起）
	//
	//   面板上按用途分了四组，全部带中文名。改完点面板的
	//   「在关卡中生成 3D 地图」就能看到效果，**不用重新编译**。
	// =====================================================================

	/**
	 * 用 KayKit 六边形素材渲染地块，取代程序化网格。
	 *
	 * ⚠️ **默认关**：`XW.Render.MapRenderer` 验的是程序化网格的顶点排布，
	 *    开着会让它拿到一个空网格。面板的「在关卡中生成 3D 地图」会显式打开，
	 *    所以走面板的流程看到的是 KayKit，跑测试的走原路径，两边互不干扰。
	 */
	UPROPERTY(EditAnywhere, Category = "XW|KayKit 素材",
		meta = (DisplayName = "启用 KayKit 素材"))
	bool bUseKayKitMeshes = false;

	// --- 地块几何（2026-10-18 像素化尝试 L-1 起；名字里的 Pixel 是那时留下的，指的就是现在的地块几何，用户 2026-10-19 定不改名）---
	// 在 KayKit 路径里，地块不再叠 KayKit 块，改成自己生成的无缝六棱柱，顶面与崖壁用风格化地表 `M_XWTerrain`（低模地图美术 M-3b）；
	// 河流画在地表上 + 沿边一条薄水面，不再凿穿地块。水面、地貌装饰、城市模型照旧。
	// KayKit 叠块的旧画法在低模地图美术 M-7b 删了（靠 Git 兜底），KayKit 路径一律走这套几何。

	UPROPERTY(EditAnywhere, Category = "XW|像素地块", meta = (DisplayName = "沙滩宽（厘米）", ClampMin = "0"))
	float PixelTerrainBeachCm = 26.0f;

	// --- 河流（DevDocs/5-Flow/Plans/河流.md；2026-11-01 用户在样张 Scripts/three/river.html 里定的数）---
	// 河边按顶点连成河道，中线切角平滑、左右摆动、宽窄起伏；水面贴河边高度上 1 厘米，高度变了挂水帘；地表按到中线的距离画河床与湿土

	/** 2026-11-02 用户定 20（原 60） */
	UPROPERTY(EditAnywhere, Category = "XW|河流", meta = (DisplayName = "水宽（厘米）", ClampMin = "4"))
	float RiverWidthCm = 20.0f;

	UPROPERTY(EditAnywhere, Category = "XW|河流", meta = (DisplayName = "摆动（厘米）", ClampMin = "0"))
	float RiverMeanderCm = 8.0f;

	UPROPERTY(EditAnywhere, Category = "XW|河流", meta = (DisplayName = "宽窄起伏（比例）", ClampMin = "0", ClampMax = "0.8"))
	float RiverWidthVariance = 0.4f;

	UPROPERTY(EditAnywhere, Category = "XW|河流", meta = (DisplayName = "拐角圆滑（切角次数）", ClampMin = "0", ClampMax = "6"))
	int32 RiverSmoothPasses = 4;

	UPROPERTY(EditAnywhere, Category = "XW|河流", meta = (DisplayName = "湿岸（厘米）", ClampMin = "0"))
	float RiverWetCm = 7.0f;

	UPROPERTY(EditAnywhere, Category = "XW|河流", meta = (DisplayName = "跌水白沫", ClampMin = "0", ClampMax = "1"))
	float RiverFoam = 0.3f;

	// --- 卡通水（画风重做，用户 2026-11-02 定，样张 Scripts/three/style_water.html）---
	// 海、河都换成自做的 M_XWToonWater（Scripts/create_xw_river_fx.py）：不透明、不读深度，「离岸多远」读距离图；没见过的格子挖掉

	UPROPERTY(EditAnywhere, Category = "XW|卡通水", meta = (DisplayName = "自做卡通水（关掉回到素材包水）"))
	bool bToonWater = true;

	/** 0 青绿、1 墨蓝、2 血潮（用户 2026-11-02 定血潮） */
	UPROPERTY(EditAnywhere, Category = "XW|卡通水", meta = (DisplayName = "色调（0 青绿 1 墨蓝 2 血潮）", ClampMin = "0", ClampMax = "2"))
	int32 ToonWaterPalette = 2;

	UPROPERTY(EditAnywhere, Category = "XW|卡通水", meta = (DisplayName = "白沫", ClampMin = "0", ClampMax = "1"))
	float ToonWaterFoam = 0.6f;

	UPROPERTY(EditAnywhere, Category = "XW|卡通水", meta = (DisplayName = "浪圈", ClampMin = "0", ClampMax = "1"))
	float ToonWaterRings = 0.6f;

	UPROPERTY(EditAnywhere, Category = "XW|卡通水", meta = (DisplayName = "流纹", ClampMin = "0", ClampMax = "1"))
	float ToonWaterStreak = 0.6f;

	/** 丘陵格在画面上额外加高（只改画面，模拟层的高度层不变；站位跟着加；坡格不加）。美术总纲 A1-07：起伏靠高度差 */
	UPROPERTY(EditAnywhere, Category = "XW|像素地块", meta = (DisplayName = "丘陵加高（厘米）", ClampMin = "0"))
	float PixelHillLiftCm = 50.0f;

	/** 山脉格在画面上额外加高，四周自动补崖壁；山脉不能通行，人不会站上去 */
	UPROPERTY(EditAnywhere, Category = "XW|像素地块", meta = (DisplayName = "山脉加高（厘米）", ClampMin = "0"))
	float PixelMountainLiftCm = 100.0f;

	/** 风格化地表：地形交界被噪声推弯的幅度（厘米） */
	UPROPERTY(EditAnywhere, Category = "XW|画面", meta = (DisplayName = "地表交界扰动（厘米）", ClampMin = "0"))
	float TerrainEdgeNoiseCm = 22.0f;

	/**
	 * 成组单体（低模地图美术 M-3e）：`MapDecor.csv` 的 Ground 行按地形每格摆几组；0 = 不按距离裁（组是大个的单体，远处也要看得到）。
	 * 大于 0 时实例离镜头超过这个距离就不画
	 */
	UPROPERTY(EditAnywhere, Category = "XW|画面", meta = (DisplayName = "地表组可见距离（厘米，0 = 不裁）", ClampMin = "0"))
	float GroundDecorCullCm = 0.0f;

	/** 地貌（低模地图美术 M-3f）：丘陵格上 `MapDecor.csv` 地貌行的数量乘这个数（四舍五入，至少 1），树林在坡上稀一些、高低差看得清 */
	UPROPERTY(EditAnywhere, Category = "XW|画面", meta = (DisplayName = "丘陵地貌数量倍数", ClampMin = "0", ClampMax = "1"))
	float HillFeatureCountScale = 0.6f;

	/** 内城主体分档（画风重做 G-5）：人口到这几个数就换高一档的主体（MapModels.csv 的 CityBody 行，Tier 1 起） */
	UPROPERTY(EditAnywhere, Category = "XW|画面", meta = (DisplayName = "内城主体分档门槛（人口）"))
	TArray<int32> CityTierPopulation = { 1, 3, 6, 10 };

	/** 地貌（M-3f）：丘陵格上地貌模型的大小乘这个数 */
	UPROPERTY(EditAnywhere, Category = "XW|画面", meta = (DisplayName = "丘陵地貌大小倍数", ClampMin = "0.1", ClampMax = "1"))
	float HillFeatureSizeScale = 0.85f;

	/** 风格化地表：格线浓度（0 = 不画） */
	UPROPERTY(EditAnywhere, Category = "XW|画面", meta = (DisplayName = "地表格线浓度", ClampMin = "0", ClampMax = "1"))
	float TerrainGridAlpha = 0.12f;

	/** 丘陵 / 山脉在画面上额外加多高（平地 0） */
	float PixelReliefLift(EElevationType Elevation) const;

	/** 这一格在画面上额外加多高：同 PixelReliefLift，火山格交给整座火山模型时是 0（C3-9） */
	float TileReliefLift(const FTile& Tile) const;

	/** `MapModels.csv` 有 `Landmark,Volcano`：火山格的山体由模型给，地形不加高、不撒火山口（建图时定，C3-9） */
	bool bVolcanoByModel = false;

	/**
	 * 画面曝光补偿（低模地图美术 M-3a，2026-10-19）：挂在常开的「画面」后处理组件上（`LookPostComponent`，优先级 90，
	 * 盖过观感关卡里的曝光补偿）。依据：像素路线时远景平均亮度 230 / 255、六成近纯白，用户看着「糊」。
	 * 控制台 `XW.Look.Exposure <值>` 临时覆盖（99 = 听这个属性）
	 */
	UPROPERTY(EditAnywhere, Category = "XW|画面", meta = (DisplayName = "曝光补偿", ClampMin = "-4", ClampMax = "2"))
	float ExposureBias = -0.5f;

	/** 按上面的参数（与控制台覆盖）刷新常开的「画面」后处理 */
	void ApplyLook();

	// --- 起伏 ------------------------------------------------------------

	/**
	 * 每层的高度。⭐ 取素材地块的厚度（100），堆叠裙块才首尾相接。
	 * ⚠️ 改成非 100 的值会让 `hex_grass_bottom` 之间出现缝或重叠。
	 */
	UPROPERTY(EditAnywhere, Category = "XW|KayKit 起伏",
		meta = (DisplayName = "每层高度（厘米）"))
	float KayKitLayerHeight = 100.0f;

	// ⚠️ 2026-09-26（ER-6-8 6-a）：「连续高度分层 / 最高层数 / 高度曲线 / 丘陵层数 / 山地层数 /
	//    层边缘放坡块 / 放坡比例」七项删掉 —— 高度层与坡搬进模拟层（`FTileTerrace`，地图生成 Pass 15），
	//    其中三项改成地图生成参数 `FMapGenParams::Terrace*`，开局定死。渲染器照着 `FWorldMap::GetTerrace` 画。

	// --- 水域 ------------------------------------------------------------

	/**
	 * ⭐⭐ 水体预设 —— 一条 = Stylized Water 的一个风格族。
	 *
	 * 换水色**改这一栏就够了**：选完会自动把下面「海面材质」「河流材质」
	 * 两栏填成该风格的材质，之后想微调就直接改那两栏。
	 * ⚠️ 2026-09-16 起**不再动「水深」**，水深单独默认 500，见那一栏。
	 */
	UPROPERTY(EditAnywhere, Category = "XW|KayKit 水域",
		meta = (DisplayName = "水体预设（= 一个风格族）"))
	EXWWaterPreset XWWaterPreset = EXWWaterPreset::Lightweight;

	/**
	 * 河流是否改用该风格的 **`_River` 变体**。
	 *
	 * ⚠️⚠️ 默认**关**。`_River` 变体开着 `River?` 开关，靠
	 *    `River Coordinate ScaleX/Y` + `River Lines ScaleX/Y` 做流动条纹，
	 *    而**流向来自网格沿河走向的 UV**（素材包用的是沿样条拉伸的 `SM_WaterRiver08`）。
	 *    我们的河水是贴在轴对齐 `Cube` 上的盒式 UV —— 开了之后条纹方向
	 *    **和六边形的边没有任何关系**，会乱跑。
	 * ⭐ 关着时河流用与海面同一个 `MI_Water_X`：没有流动条纹，但方向不会错，水质感一样。
	 */
	UPROPERTY(EditAnywhere, Category = "XW|KayKit 水域",
		meta = (DisplayName = "河流用 _River 变体（条纹方向会乱）"))
	bool bXWWaterUseRiverVariant = false;

	/**
	 * 海面材质 —— 留空则用 KayKit 调色板自带的水色。
	 * ⭐ 通常不用手填：上面的「水体预设」会自动填这一栏。
	 *
	 * ⚠️ 这类材质是 `SINGLE_LAYER_WATER` 着色模型，**必须下方有不透明水底**
	 *    才能算折射与吸收 —— 所以下面那个「铺海底」要一起开着。
	 */
	UPROPERTY(EditAnywhere, Category = "XW|KayKit 水域",
		meta = (DisplayName = "海面材质（留空=调色板水色）"))
	TObjectPtr<UMaterialInterface> KayKitWaterMaterial = nullptr;

	/**
	 * ⭐ 水深：海底比水面低多少（厘米）。
	 * 越深，`SINGLE_LAYER_WATER` 的吸收越强、水色越浓。
	 *
	 * ⚠️⚠️ **不能比水体风格的 `Shallow Damping Depth` 浅**
	 *    （实测 Classic 250 / Fantasy 300 / Lightweight 100 / Pirate 100 / Retro 400）。
	 *    水比它浅，整片水就都落在"浅水阻尼"区间里，吸收色与散射色**基本不生效**。
	 * ⭐ 默认 500（用户 2026-09-16 定）：比五族都深，换风格不用跟着改。
	 *    历史：最早固定 70（比最浅的一族还浅，水色出不来）→ 2026-09-15 改由水体预设
	 *    自动填 → 2026-09-16 预设不再动它，改为独立默认 500。
	 */
	UPROPERTY(EditAnywhere, Category = "XW|KayKit 水域",
		meta = (DisplayName = "水深（厘米）", ClampMin = "5.0", ClampMax = "1000.0"))
	float KayKitSeaBedDepth = 500.0f;

	/**
	 * 水面薄片厚度比例（相对 `hex_water` 原本 80 cm 的厚度）。
	 *
	 * ⚠️ 用户 2026-09-15：整个六棱柱被刷成水材质很怪。水面应该是**一张薄片**，
	 *    体积感交给下面的海底块去表现。
	 * ⭐ 0.08 ≈ 6 cm 厚；调到 1.0 就退回原来的整块六棱柱。
	 */
	UPROPERTY(EditAnywhere, Category = "XW|KayKit 水域",
		meta = (DisplayName = "水面薄片厚度（比例）", ClampMin = "0.02", ClampMax = "1.0"))
	float KayKitWaterSurfaceThickness = 0.08f;

	/**
	 * 水面横向内缩比例 —— 修**陆海交界那一圈的闪烁**。
	 *
	 * ⚠️⚠️ 成因：`hex_water` 是直柱（外接圆 115.47），陆地块底面也是 115.47，
	 *    两者在格子边界处**正好贴面**；而水面的高度（约 −28）又落在陆块
	 *    z 范围 [−100, 0] 之内，于是侧面直接相交 → z-fighting，
	 *    表现就是海岸线那一圈闪（用户 2026-09-15）。
	 * ⭐ 把水面横向缩一点点，让它退回自己格子里，交界处就不再打架。
	 *    0.97 ≈ 每边退 3.5 cm，俯视几乎看不出来。
	 */
	UPROPERTY(EditAnywhere, Category = "XW|KayKit 水域",
		meta = (DisplayName = "水面内缩（修海岸闪烁）", ClampMin = "0.85", ClampMax = "1.0"))
	float KayKitWaterSurfaceInset = 0.97f;

	/**
	 * ⭐ 河流水面材质 —— 沿河流边摆一层**薄片几何**，贴上真正的水材质。
	 *
	 * ⚠️⚠️ 为什么非得加这层几何：着色模型（`SINGLE_LAYER_WATER`）是**材质级**的，
	 *    不是逐像素的。所以在陆地材质里无论怎么混合，河都只能是「一块蓝色」——
	 *    这正是用户 2026-09-15 说的「是颜色而不是材质」。
	 *    要波纹/反射/折射，河流就必须有自己的面去承载那个材质。
	 * ⭐ 建议指向 `/Game/SoStylized/.../Presets/Classic/MI_Water_Classic_River`。
	 *    留空则不铺这层，只剩河床色。
	 */
	UPROPERTY(EditAnywhere, Category = "XW|KayKit 水域",
		meta = (DisplayName = "河流水面材质（留空=只有河床色）"))
	TObjectPtr<UMaterialInterface> KayKitRiverMaterial = nullptr;

	// --- 装饰 ------------------------------------------------------------

	/** 树木 / 礁石 / 云等装饰层总开关 */
	UPROPERTY(EditAnywhere, Category = "XW|KayKit 装饰",
		meta = (DisplayName = "启用装饰层"))
	bool bKayKitDecorations = true;

	/** 每格植被数量的上限 */
	UPROPERTY(EditAnywhere, Category = "XW|KayKit 装饰",
		meta = (DisplayName = "每格植被上限", ClampMin = "0", ClampMax = "8"))
	int32 KayKitFoliageMax = 4;

	/**
	 * 云的稀疏度：每约 N 格一朵。0 = 不放云
	 * ⭐ 默认 0（用户 2026-09-16 定：装饰云数量为 0）。原默认 47。
	 */
	UPROPERTY(EditAnywhere, Category = "XW|KayKit 装饰",
		meta = (DisplayName = "云稀疏度（每 N 格一朵，0=不放）", ClampMin = "0"))
	int32 KayKitCloudSparsity = 0;

	// --- 边界高亮（BV-3，2026-09-23）----------------------------------------
	//
	// ⭐ 沿六边形拼接边缘描线（不是铺满色块，用户 2026-09-23 定）：一格的六条边里，
	//   凡邻格归属不同（含无主 / 地图边缘）的边，摆一段染色细条。颜色取城市所属
	//   文明的配色，与 BV-1/BV-2 城市模型那份 4 色循环共用同一张表。
	// ⚠️ 只画"我方 vs 非我方"那一圈，同文明相邻城市之间的内部分界线不画
	//   （用户 2026-09-23 定，同文明6）。
	// ⚠️ 不跟着 `RefreshMarkers` 无脑重建——靠 `FCityRegistry::GetBorderVersion()`
	//   判断地块归属有没有变，没变就跳过（用户 2026-09-23 定）。

	/**
	 * 边界画进地表（画风重做，用户 2026-11-02 定「甲 · 染边」，样张 Scripts/three/style_border.html）：
	 * 地表与卡通水的海面读 DistrictInfo 的 G（归哪个文明配色 + 1）、B（六条边里哪几条是边界），领土内沿边淡染 + 实线 + 深描边，
	 * 贴着地面、崖上崖下各画各的。开着时不再摆下面那种抬高的平色条
	 */
	UPROPERTY(EditAnywhere, Category = "XW|边界高亮", meta = (DisplayName = "边界画进地表（染边）"))
	bool bPaintedBorder = true;

	/** 描边线的半宽（厘米） */
	UPROPERTY(EditAnywhere, Category = "XW|边界高亮",
		meta = (DisplayName = "描边线半宽（厘米）", ClampMin = "1.0", ClampMax = "40.0"))
	float BorderLineHalfWidth = 8.0f;

	/**
	 * 描边线相对地面的抬升（厘米）。
	 * ⭐ 参照河面抬升的做法（避免和地形 z-fighting）：默认抬高一点，
	 *    不贴地（用户 2026-09-23 定）。
	 */
	UPROPERTY(EditAnywhere, Category = "XW|边界高亮",
		meta = (DisplayName = "描边线抬升（厘米）", ClampMin = "0.0", ClampMax = "20.0"))
	float BorderLineLift = 3.0f;

	// --- 神迹色块（ER-4 占位外观，2026-09-25）-------------------------------
	//
	// ⭐ 神迹还没有专属模型：先在每个神迹格上方盖一块按类别上色的六边形
	//   （丰饶金黄 · 余辉橙 · 启示紫 · 庇护青 · 灾厄红）。用户 2026-09-25 定「先用颜色做渲染」。

	/** 显示神迹色块 */
	UPROPERTY(EditAnywhere, Category = "XW|神迹",
		meta = (DisplayName = "显示神迹色块"))
	bool bShowLandmarkOverlay = true;

	/** 色块相对格子的大小（1 = 铺满整格），留一圈边能看出底下的地形 */
	UPROPERTY(EditAnywhere, Category = "XW|神迹",
		meta = (DisplayName = "神迹色块大小", ClampMin = "0.2", ClampMax = "1.0"))
	float LandmarkOverlayScale = 0.8f;

	/** 色块相对地面的抬升（厘米），避免与地形 z-fighting */
	UPROPERTY(EditAnywhere, Category = "XW|神迹",
		meta = (DisplayName = "神迹色块抬升（厘米）", ClampMin = "0.0", ClampMax = "40.0"))
	float LandmarkOverlayLift = 5.0f;

	// --- 天空与灯光 --------------------------------------------------------
	//
	// ⭐⭐ 天空与灯光**完全交给关卡**，本类不再自己合成任何一套。
	//    用 `Scripts/create_xw_look_levels.py` 生成的 `/Game/XW/Looks/XWLook_*`：
	//    那是素材包 demo 关卡**整张复制**过来、只删掉地板/方块/植被的结果，
	//    灯光 / 雾 / 后处理 / `BP_Skybox_Static` 全是 demo 原件 ——
	//    实测 456 个可比字段与 `Demo_1` 逐一相同。
	//
	// ⚠️⚠️ 这里曾有一整套"合成路线"：自建天空盒组件 + 日光/天光/雾/后处理组件，
	//    外加「天空预设」「灯光预设」两个下拉（共 30 条）与十几个材质参数。
	//    2026-09-15 **整组删除**（用户定）。它是**照着 dump 抄字段**实现的，
	//    抄漏一项画面就不对：雾漏了 `FogCutoffDistance`（默认 0 = 不截断），
	//    把 250 km 外的天空盒整个糊掉；后处理 52 项差异只搬了 10 项。
	//    ⭐ **复制对象永远比复制属性值可靠**，所以只保留 Look 关卡这一条路。
	/**
	 * ⭐ 生成时自动隐藏关卡自带的默认天空件。
	 *
	 * 隐藏三类：`SkyAtmosphere` / `VolumetricCloud` / 名字含 `SkySphere` 的 Actor。
	 * ⚠️⚠️ 关卡模板默认就带着它们，会**盖在 demo 的天空盒上** ——
	 *    画面上是一条斜的分界线，一半星空一半灰白（用户 2026-09-15 图一）。
	 * ⚠️ `VolumetricCloud` 也必须隐：体积云依赖 `SkyAtmosphere` 才正常，
	 *    而大气已被隐掉，留着它会闪烁。
	 *
	 * ⭐⭐ **只隐这三类**。关卡里的 `DirectionalLight` / `SkyLight` /
	 *    `ExponentialHeightFog` / `PostProcessVolume` **一个都不碰** ——
	 *    那几个正是 `XWLook_*` 里要用的 demo 原件。
	 * ⭐ 只隐藏不删除，关掉这个开关就全放回来（只放回**我们隐过的**那些）。
	 */
	UPROPERTY(EditAnywhere, Category = "XW|天空与灯光",
		meta = (DisplayName = "隐藏关卡自带的默认天空件（大气/体积云/天空球）"))
	bool bXWHideLevelSky = true;

	// ⚠️⚠️ 这里曾有一组「铺地平面」参数（`bXWGroundPlane` / 颜色 / 高度 / 半径），
	//    用一张 40 km 的不透明面去挡天空盒下半球的黑。2026-09-15 已**整组删除**：
	//    ⭐ 真正的原因是**前提就不成立** —— 采样 `T_Skybox_v3_Day_1_D` 发现底面
	//    本来就有画（`#8EBBD4`），「下半球是黑的」从未被证明过。
	//    ⚠️ 糊一张巨大的不透明面还会引出新麻烦 —— 它一度摆在海底之上，
	//    把整片海挡掉了。


	/** 仅用于材质适配验证；留空时继续使用原有顶点色调试材质。 */
	UPROPERTY(EditAnywhere, Category = "XW|材质验证",
		meta = (DisplayName = "预览材质覆盖"))
	TObjectPtr<UMaterialInterface> PreviewMaterial = nullptr;

	/** 小世界原型：用生成时的连续 HexHeight 插值公共角点。 */
	UPROPERTY(EditAnywhere, Category = "XW|材质验证",
		meta = (DisplayName = "平滑地形预览"))
	bool bSmoothTerrainPreview = false;

	virtual void BeginPlay() override;

	/** 用生成结果重建整张地图的网格 */
	void BuildFromWorld(const FWorldGenResult& Result, const FMapGenContext* GenContext = nullptr);

	/**
	 * 用自身记录的生成参数重新生成一张地图并重建网格。
	 *
	 * PIE 的兜底路径：程序化网格的数据理论上会随关卡复制进 PIE，
	 * 但万一没有（或这个 Actor 是手放进关卡的），BeginPlay 会调这个，
	 * 保证一按 Play 至少有张图，而不是空场景。
	 */
	UFUNCTION(BlueprintCallable, CallInEditor, Category = "XW|生成参数",
		meta = (DisplayName = "重新生成地图"))
	void RegenerateFromStoredParams();

	// --- 生成参数（面板放置时会写进来，PIE 靠它重建同一张图） -------------

	UPROPERTY(EditAnywhere, Category = "XW|生成参数",
		meta = (DisplayName = "种子"))
	int32 Seed = 0;

	// 2026-09-14 与 FMapGenParams 同步，每边 ×2。
	UPROPERTY(EditAnywhere, Category = "XW|生成参数",
		meta = (DisplayName = "地图宽（格）"))
	int32 MapWidth = 80;    // L9c 地图 M2 由 168 缩

	UPROPERTY(EditAnywhere, Category = "XW|生成参数",
		meta = (DisplayName = "地图高（格）"))
	int32 MapHeight = 52;   // L9c 地图 M2 由 108 缩

	UPROPERTY(EditAnywhere, Category = "XW|生成参数",
		meta = (DisplayName = "陆地占比"))
	float TargetLandRatio = 0.50f;   // 2.0 B2-1：同 FMapGenParams 默认值（开局抄给 GenParams）

	/** 最后一次构建所用的地图尺寸。相机靠它算环绕与限位 */
	int32 GetLastMapWidth() const { return LastMapWidth; }
	int32 GetLastMapHeight() const { return LastMapHeight; }

	/** 一格在世界空间中的中心位置 */
	FVector GetTileWorldLocation(int32 TileIndex, int32 InMapWidth, int32 InMapHeight) const;

	/** 整张地图在世界空间中的横向宽度（用于环绕复制与相机限位） */
	float GetMapWorldWidth(int32 InMapWidth) const;

	/**
	 * ⭐ 一格**顶面中心**在真正的世界空间里的位置 —— 屏幕叠加层（产出图标）拿它投屏。
	 *
	 * ⚠️⚠️ 与名字很像的 `GetTileWorldLocation()` **不是**一回事：那个返回的是
	 *    **Actor 局部坐标**（只算行列偏移，从不乘 Actor 变换），因为它的调用者
	 *    `RefreshMarkers` / `AddTileMesh` 写的都是实例的**相对**变换。
	 *    ⭐ 这里乘过 `GetActorTransform()`，返回值能直接喂给
	 *       `FSceneView::ProjectWorldToScreen`。
	 *
	 * ⚠️ 顶面高度取自建图时缓存的 `TileTopZCache` —— 两条渲染路径算高度的方式
	 *    完全不同，只有建图那一刻知道。没建过图时退回局部 Z = 0。
	 */
	FVector GetTileIconAnchor(int32 TileIndex) const;

	/**
	 * ⭐⭐ 一格上「**站着的东西该把脚放在哪**」，世界空间 —— 纸娃娃层拿它落地。
	 *
	 * ⚠️ 与 `GetTileIconAnchor()` 只差一处：**水域取海床**（`WaterDepth −
	 *    KayKitSeaBedDepth`）而不是水面 —— ⭐ 人站在海底，不是浮在海面上。
	 *
	 * ⚠️⚠️ 白膜层与纸娃娃层共用同一条高度 —— ⭐ 两层各算一遍迟早会错开，
	 *    而错开的症状是「切换显示方式，人就挪了位置」。
	 */
	FVector GetTileStandAnchor(int32 TileIndex, bool bWaterTile) const;

	/** ⭐ 同上，但返回 Actor **局部** Z（白膜层写的是实例的相对变换）。 */
	float GetTileStandLocalZ(int32 TileIndex, bool bWaterTile) const;

	/**
	 * 鼠标拾取（玩家介入 A-4b）：一条世界空间的射线（`DeprojectMousePositionToWorld` 给的）打到哪一格。
	 * 地块没有碰撞，按建图时缓存的每格顶面高度沿射线步进：第一个顶面高过射线的格就是它——
	 * 高处挡住低处时选到高处；点到断崖侧面，算那面墙所属的高处那格。打不到地图返回 INDEX_NONE
	 */
	int32 PickTile(const FVector& WorldOrigin, const FVector& WorldDirection) const;

	/** 世界坐标那一点的地块顶面（世界 Z）；图外按水面。镜头仰望时离地兜底用（第一版落地 L9d） */
	float GetGroundWorldZ(const FVector& WorldPoint) const;

	/**
	 * 点一格（地图美术重做 R-8）：这格上的模型按类别动一下（枝叶沙沙、窗一圈圈亮起来、水起涟漪、岩浆翻涌，房子不弹，见 M_XWPrimVC）、
	 * 常驻粒子与特殊着色面跟着翻涌、灯亮一下、只在点击时出现的粒子（落叶、钟声的金光）冒一阵。
	 * 返回这格的低语（神迹的「……谁在看着源头？」，`ModelFX.json`；没有为空），OutWhisperAt = 低语浮在哪（模型顶上，世界坐标）
	 */
	FString ReactTile(int32 TileIndex, FVector& OutWhisperAt);

	virtual void Tick(float DeltaSeconds) override;

	/** 效果层的点光亮度：three.js 里的强度 × 这个数 = UE 的坎德拉（R-8；网页与 UE 的曝光不同，按实机调） */
	UPROPERTY(EditAnywhere, Category = "XW|效果", meta = (DisplayName = "效果灯亮度倍数", ClampMin = "0"))
	float FXLightScale = 30.0f;

	/** 效果层最多几盏点光（多了只是不再加灯，粒子、着色面照画） */
	UPROPERTY(EditAnywhere, Category = "XW|效果", meta = (DisplayName = "效果灯上限", ClampMin = "0"))
	int32 FXLightLimit = 96;

	/**
	 * 粒子大小：three.js 的 size × 这个数 = 朝镜头面片的半边（厘米）。0.1 对上网页点精灵的世界尺寸（s × 320 / 距离、竖直视角 34°、画面高约 1000 像素），
	 * 但游戏镜头比展示页远，0.1 的烟在城上几乎看不见；0.3 是细细一缕（2026-10-26 实机对比）
	 */
	UPROPERTY(EditAnywhere, Category = "XW|效果", meta = (DisplayName = "粒子大小倍数", ClampMin = "0"))
	float FXParticleScale = 0.3f;

	/**
	 * 一格顶面的 6 个角（世界空间，顺序同国界线：从正上方那个角起顺时针），高亮层投屏用。
	 * 角 N → 角 N+1 那条边正对的邻格方向见 `GetEdgeDirection`。Lift = 往上抬多少（免得和地面打架）。没建过图返回 false
	 */
	bool GetTileTopCorners(int32 TileIndex, float Lift, FVector OutCorners[6], FVector& OutCentre) const;

	/** 角 N → 角 N+1 那条边正对的邻格方向（N = 0..5） */
	static EHexDirection GetEdgeDirection(int32 Corner);

	/** 文明的国界线颜色（城市横幅的文明色条也用它，A-6c） */
	static FColor GetCivBorderColor(int32 CivIndex);

	// --- ⭐⭐ 观察者模式的**白膜层**（M8.9-4）---------------------------
	//
	//   > 用户 2026-09-09：「⭐ 所有都要。⚠️ 但是需要的模型**用白膜就好了**」
	//
	//   ⭐⭐ 白膜是刻意的：⚠️ 这一步要验的是
	//      「**AI 自己跑起来好不好看**」，⭐ 不是「美术行不行」。
	//   ⏳ 四层各用一个 `InstancedStaticMesh` + 引擎自带的基础形状。

	/** ⭐ 按当前世界状态刷新四层标记 —— ⚠️ 每回合调一次就够 */
	void RefreshMarkers(const class FXWWorld& InWorld);

	/**
	 * ⭐ 人那一层画不画白膜锥子。
	 *
	 * ⚠️ 纸娃娃层（`AXWMapCharacterLayer`）真的把人摆出来之后会把它关掉 ——
	 *    ⭐⭐ 但只在**摆成功**的那一帧关：素材缺失、超过上限时它保持开着，
	 *    ⚠️ 否则症状是「地图上一个人都没有」，而那比白膜难查得多。
	 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "XW|标记")
	bool bDrawPersonMarkers = true;

	/** 战争迷雾的视角（玩家介入 E-5）：设了就只画这个文明自己的人和它正看得见的格上的人（白膜人标）；空 = 全画 */
	FCivilizationHandle FogViewer;

	/**
	 * 战争迷雾（玩家介入 E-5；迷雾 F-1 / F-2b 起）：按 Viewer 的认知交给 `FogComponent`——后处理（见过降饱和压暗、没见过的地面压成云底色）
	 * 和云海（没见过的地方盖云，边缘卷下去）。数值在 `Content/XW/Data/Fog.csv`。Viewer 空 = 不画
	 */
	void RefreshFog(const class FXWWorld& InWorld, FCivilizationHandle Viewer);

	/** ⭐ 切某一层的显隐（快捷键用） */
	// 保留：之后看别国视角时用（用户 2026-10-23 定）
	void ToggleLayer(int32 LayerIndex);

	/**
	 * ⭐ 边界高亮总开关（BV-3）。关掉即清空当前描边、不再重建，
	 * 直到重新打开才会按当前领土状态补画一次。
	 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "XW|边界高亮",
		meta = (DisplayName = "显示边界高亮"))
	bool bShowBorderHighlights = true;

	// --- MF.1 游戏外壳（2026-09-16）-----------------------------------------

	/**
	 * ⭐ 观感关卡（天空 + 光照）换过之后调用：重新隐藏默认天空件、重写水面太阳方向。
	 * 由 UXWLookSubsystem 在新关卡显示出来时自动调。
	 */
	void OnLookLevelChanged();

	/**
	 * ⚠️ 为 true 时 BeginPlay 不再按自身参数重建一张图。
	 *
	 * KayKit 路径不往 MeshComponent 里写网格，所以 BeginPlay 里的「没网格就重建」
	 * 永远会触发 —— 由 GameMode 生成、马上要 BuildFromWorld 的渲染器会先白白生成一张
	 * 168×108 的**另一张图**。demo GameMode 生成时把它设为 true（SpawnActorDeferred）。
	 */
	bool bSkipBeginPlayRegenerate = false;

	/**
	 * MF.5：按当前 XWWaterPreset / bXWWaterUseRiverVariant 重新填海面与河流材质。
	 * ⚠️ BuildFromWorld 只在材质栏为空时才会自己套预设 —— 运行时换风格必须显式调这个。
	 * 「自定义」什么都不做。
	 */
	void ReapplyWaterPreset() { ApplyWaterPreset(XWWaterPreset); }

private:
	UPROPERTY(VisibleAnywhere, Category = "XW|地图",
		meta = (DisplayName = "地图网格组件"))
	TObjectPtr<UProceduralMeshComponent> MeshComponent;

	/**
	 * ⭐ 边界描边的专用网格组件（BV-3）——与 `MeshComponent`（地形）分开，
	 * 因为两者的重建节奏不一样：地形整图重建才动，边界靠 `GetBorderVersion()`
	 * 判断"变没变"、按需重建，不想被地形重建的生命周期拖着走。
	 */
	UPROPERTY()
	TObjectPtr<UProceduralMeshComponent> BorderMeshComponent;

	/** 迷雾图、后处理、云海（迷雾 F-1 / F-2b，`Render/XWMapFog`） */
	UPROPERTY()
	TObjectPtr<class UXWMapFogComponent> FogComponent;

	/** 理性之树与天空屏障（第一版落地 L9d，`Render/XWReasonTree`） */
	UPROPERTY(VisibleAnywhere, Category = "XW|理性之树")
	TObjectPtr<class UXWReasonTreeComponent> ReasonTreeComponent;
	/** 上一次的观察文明；换了、或刚建完图，迷雾直接到位不插值 */
	FCivilizationHandle LastFogViewer;
	bool bFogSnapNext = true;

	/** 像素地块（L-1）：按 16 × 16 格分块，一块一个网格段 */
	UPROPERTY()
	TObjectPtr<UProceduralMeshComponent> PixelTerrainComponent;

	/** 像素地块的河流水面：沿河流边的薄带 */
	UPROPERTY()
	TObjectPtr<UProceduralMeshComponent> PixelRiverComponent;

	/** 深渊的崖壁（画风重做）：见过的格子朝没见过一侧（和地图南北边）的格边，往下一直落进深渊；写自定义深度，迷雾后处理不压它 */
	UPROPERTY()
	TObjectPtr<UProceduralMeshComponent> AbyssSkirtComponent;
	/** 上一次建崖壁时每格见没见过（变了才重建） */
	TArray<uint8> AbyssExploredCache;
	void RebuildAbyssSkirt(const FXWWorld& InWorld, const class FCivilizationKnowledge* Knowledge);

	/** 格子信息图：一格一像素，R 地形 · G 地貌 · B 河流边 · A 临水边（位序 = EHexDirection） */
	UPROPERTY(Transient)
	TObjectPtr<class UTexture2D> PixelTileInfo;

	UPROPERTY(Transient)
	TObjectPtr<class UMaterialInstanceDynamic> PixelTerrainMaterial;

	/** 区域图（画风重做）：一格一像素，R = 有区域；地表材质按它画区域格踩实的土（边缘晕开、相邻的连成一片） */
	UPROPERTY(Transient)
	TObjectPtr<class UTexture2D> DistrictInfoTexture;
	/** 刷新区域图与季节（地表色板四季交叉、冬天的土压雪）；标记刷新时调用 */
	void UpdateTerrainDistrictsAndSeason(const FXWWorld& InWorld);

	/** 「画面」后处理（M-3a）：不限范围、常开，放曝光补偿这类画面参数 */
	UPROPERTY()
	TObjectPtr<class UPostProcessComponent> LookPostComponent;

	/** 自做的灯光与天空（画风重做 G-2 / G-4 / G-7，`Render/XWLambLook`）：替代演示关卡 `XWLook_*` */
	UPROPERTY(VisibleAnywhere, Category = "XW|画面")
	TObjectPtr<class UXWLambLookComponent> LambLookComponent;

	/** 生成像素地块与河流水面；高度层与坡向由 BuildKayKitTiles 从模拟层取好传进来 */
	void BuildPixelTerrain(const struct FWorldGenResult& Result, const TArray<int32>& Tiers,
		const TMap<int32, EHexDirection>& SlopeDirs);

	/** 河流（河流 R-2 ~ R-4）：河道中线、水面、水帘与崖脚白沫、到河道的距离图；读 PixelCornerZ / PixelCenterZ */
	void BuildRivers(const struct FWorldGenResult& Result, float ZLift);

	/** 跌水：水帘（段 0）、崖脚与崖顶的白沫和白沫球（段 1） */
	UPROPERTY()
	TObjectPtr<UProceduralMeshComponent> RiverFallComponent;

	/** 水帘、白沫的材质实例：刷新迷雾时填迷雾图，没见过的格子上不画（画风重做的深渊） */
	UPROPERTY(Transient)
	TObjectPtr<UMaterialInstanceDynamic> RiverFallMID;
	UPROPERTY(Transient)
	TObjectPtr<UMaterialInstanceDynamic> RiverFoamMID;
	/** 给水帘、白沫、卡通水的材质填迷雾参数（建图、刷新迷雾时） */
	void ApplyRiverFxFog(const class UTexture* FogTex, bool bFogOn);

	/** 卡通水的海面：水格拼成的一整片平六边形面（开着卡通水时代替 hex_water 薄片） */
	UPROPERTY(VisibleAnywhere, Category = "XW|卡通水")
	TObjectPtr<UProceduralMeshComponent> ToonSeaComponent;

	/** 卡通水：海、河各一个实例（同一个 M_XWToonWater，IsSea 分开） */
	UPROPERTY(Transient)
	TObjectPtr<UMaterialInstanceDynamic> ToonSeaMID;
	UPROPERTY(Transient)
	TObjectPtr<UMaterialInstanceDynamic> ToonRiverMID;
	/** 到海岸（水格与陆格的公共边）的距离图，厘米，编码 d ∈ [0, 127.5] → 0 ~ 255；海面的深浅、白沫、浪圈读它 */
	UPROPERTY(Transient)
	TObjectPtr<class UTexture2D> CoastSdfTexture;
	/** 建图前：建卡通水的两个实例、烘海岸距离图、填色调与地图参数 */
	void PrepareToonWater(const struct FWorldGenResult& Result);
	/** 色调、白沫等参数填进卡通水与水帘的实例 */
	void ApplyToonWaterLook(UMaterialInstanceDynamic* Mid) const;

	/** 到河道的距离图（厘米，< 0 = 水面下），地表材质读它画河床、湿土 */
	UPROPERTY(Transient)
	TObjectPtr<class UTexture2D> RiverSdfTexture;

	/** 同一张距离图的 CPU 一份（装饰让开河），格距 RiverSdfStep */
	TArray<float> RiverSdfCm;
	FVector2D RiverSdfMin = FVector2D::ZeroVector;
	int32 RiverSdfW = 0;
	int32 RiverSdfH = 0;
	static constexpr float RiverSdfStep = 10.0f;

	/** 地块几何每格 6 个角与格心的高度（局部，未加 ZLift），BuildPixelTerrain 填 */
	TArray<float> PixelCornerZ;
	TArray<float> PixelCenterZ;

	/** 局部坐标一点的地块顶面高度（未加 ZLift；按格心 + 六角扇形插值）；没建过图返回很低的值 */
	float PixelGroundZ(float X, float Y) const;

	/** 局部坐标一点到河道的距离（厘米，< 0 = 水面下）；没有河返回很大的值 */
	float RiverSdfAt(float X, float Y) const;

	/** 上一次画边界时看到的 `FCityRegistry::GetBorderVersion()`。−1 保证首次必建 */
	int32 LastBorderVersion = -1;

	/** 按当前世界状态重建边界描边；`GetBorderVersion()` 没变时直接跳过 */
	void RebuildBorderHighlights(const class FXWWorld& InWorld);

	/**
	 * ⭐ 神迹色块的专用网格组件（2026-09-25，ER-4 占位外观）。
	 *    神迹还没有专属模型，先在每个神迹格上方盖一块按类别上色的六边形。
	 *    只在建图时重建一次（神迹开局就定了）。
	 */
	UPROPERTY()
	TObjectPtr<UProceduralMeshComponent> LandmarkMeshComponent;

	/** 按地图上的神迹重建色块；`WonderLook.csv` 里有外观的神迹改画地标（`AddWonderLook`） */
	void RebuildLandmarkOverlay(const struct FWorldGenResult& Result);

	/**
	 * 天然神迹的地标（像素化 3D 落地 L-4e，2026-10-18）：一个神迹横跨它的全部格子画成一组模型，按表里每行的摆法放
	 * （整组中心 / 每格 / 朝水的格边 / 地面薄片），实例进 `KayKitLayers` 的 `WL_*` 层。规则见 `XWWonderLook.h`
	 */
	void AddWonderLook(const struct FWorldGenResult& Result, const struct FLandmarkInstance& Instance,
		const TArray<const struct FXWWonderLookRow*>& Rows);

	/**
	 * 构筑神迹的占位外观（2026-09-26，ER-6-9）：照天然神迹在格上盖一块色块，单用银白。
	 * 画在 `LandmarkMeshComponent` 的第 1 段（天然神迹占第 0 段）。游戏里会新建成，所以随 `RefreshMarkers` 每回合重画。
	 */
	void RebuildConstructedWonderOverlay(const class FXWWorld& InWorld);

	/**
	 * 此前被本 Actor 隐藏的关卡 Actor。
	 * ⚠️ 必须记下来：还原时只能放回**我们隐的那些**，
	 *    不能把场景里所有同类 Actor 都打开 —— 用户自己隐的东西不该被我们擅自显示。
	 */
	UPROPERTY()
	TArray<TWeakObjectPtr<AActor>> HiddenSkyActors;

	/** 生成时隐藏关卡自带的天空类 Actor（只隐藏，不删除；会先还原上一轮的） */
	void HideLevelSkyActors();

	/** 把此前隐藏的关卡 Actor 放回来 */
	void RestoreLevelSkyActors();

	/**
	 * 把关卡里那盏 `DirectionalLight` 的朝向写进 Stylized Water 的
	 * `MPC_GlobalEnvironment`。
	 * ⚠️ 水材质的高光方向读的是这个全局参数集合而**不是场景里的灯**，
	 *    默认值 `(0,0,1)` 朝正天顶；没人写它水面高光就永远不对。
	 */
	void UpdateWaterSunDirection();

	/**
	 * 把某条水体预设的海面材质 / 河流材质写进面板两栏（2026-09-16 起不再写水深）。
	 * 返回 false 表示该条是「自定义」或材质加载失败，此时两栏保持原样。
	 */
	bool ApplyWaterPreset(EXWWaterPreset Preset);

#if WITH_EDITOR
	virtual void PostEditChangeProperty(FPropertyChangedEvent& PropertyChangedEvent) override;
#endif

	/**
	 * 内城格的模型（底座、王座大厅等楼、城墙、民居）放在 `KayKitLayers` 里
	 * 键以 `City_` 开头的层（低模地图美术 M-8；与地块同一套「按 Mesh 分层」基础设施）。
	 * 这个 bool 只记"城市层现在该不该可见"，供 `ToggleLayer(0)` 与
	 * `RefreshMarkers` 新建层时对齐可见性。
	 */
	bool bCityMarkersVisible = true;

	/** 区域与改良图层开关（BV-6 ~ BV-8：`KayKitLayers` 里的 `District_*`、`Improvement_*`、`Construction_*` 层，和区域的白膜兜底层一起切） */
	bool bDistrictMarkersVisible = true;

	/** ⭐ 人 / 区域 / 神 —— ⚠️ 顺序即 `ToggleLayer` 的下标（城市已从这组白膜挪出，见上） */
	UPROPERTY()
	TObjectPtr<class UInstancedStaticMeshComponent> PersonMarkers;

	UPROPERTY()
	TObjectPtr<class UInstancedStaticMeshComponent> DistrictMarkers;

	UPROPERTY()
	TObjectPtr<class UInstancedStaticMeshComponent> GodMarkers;

	/** ⚠️ 四层一起建，⭐ 免得漏一个而它安静地什么都不画 */
	void SetupMarkerLayers();

	/** 顶点色材质。找不到时退回默认材质（地形会是灰的，但几何仍可见） */
	void ApplyVertexColorMaterial();

	/**
	 * ⭐ 整张图的抬升量：让最低的裙底正好落在 Actor 原点。
	 *
	 * ⚠️ 网格与白膜标记**必须用同一个值** —— 只抬一边的话，
	 *    标记会陷进地形里或者浮在半空。
	 */
	float GetGeometryZLift() const;

	float GetTileTopHeight(const struct FTile& Tile) const;

	// --- ⭐ KayKit 渲染路径（2026-09-14）--------------------------------

	/** 用 KayKit 素材铺地块 + 装饰层。⚠️ 与程序化网格互斥，同时只走一条 */
	void BuildKayKitTiles(const struct FWorldGenResult& Result,
		const FMapGenContext* GenContext);

	/** 清空全部 KayKit 实例层（重建前调一次，免得越堆越多） */
	void ClearKayKitLayers();

	/** 自定义实例数据填完后统一标脏 —— 逐个标会把大地图构建拖垮 */
	void FlushKayKitCustomData();

	/** ⭐ 把面板上的参数推进动态材质实例。⚠️ 每次重建都要重推，否则改了没反应 */
	void ApplyKayKitMaterialParams(class UMaterialInstanceDynamic* MID) const;

	/**
	 * 取（或按需新建）一个 HISM 层。
	 *
	 * ⭐ 按「网格 × 材质」分层：404 个素材共用一张调色板，
	 *    所以层数只由地形种类决定，实际不过十几个 —— draw call 完全够用。
	 */
	class UHierarchicalInstancedStaticMeshComponent* GetOrCreateKayKitLayer(
		FName Key, UStaticMesh* Mesh, UMaterialInterface* Material);

	UPROPERTY()
	TMap<FName, TObjectPtr<class UHierarchicalInstancedStaticMeshComponent>> KayKitLayers;

	/** 每格撒下的装饰实例（层 + 下标）：建了区域的格子把它们缩成 0 藏起来。重建地图时清空 */
	TMultiMap<int32, TPair<TWeakObjectPtr<class UHierarchicalInstancedStaticMeshComponent>, int32>> DecorInstancesByTile;

	/** 已经藏过装饰的格子 */
	TSet<int32> DecorHiddenTiles;

	// --- 效果层（地图美术重做 R-8；`XWModelFX.h`、`Scripts/import_prim_fx.py`）---------------------------------
	//   两组：0 = 地图层（装饰、天然神迹，重建地图时清），1 = 标记层（区域、楼、改良、构筑神迹，刷新标记时清）
	struct FXWReactRef
	{
		TWeakObjectPtr<class UInstancedStaticMeshComponent> Layer;
		int32 Id = INDEX_NONE;
		/** 点击时刻写进第几个实例数据：模型 3（M_XWPrimVC）、粒子 6、着色面 1 */
		int32 ClickIndex = 3;
		/** 是效果（粒子、着色面），不是模型本身：藏装饰时一起藏 */
		bool bFX = false;
	};
	struct FXWPlacedFX
	{
		const struct FXWModelFX* FX = nullptr;
		FTransform Xf;
		/** 模型顶上（世界坐标），低语浮在这 */
		FVector Top = FVector::ZeroVector;
	};
	struct FXWFXLight
	{
		TWeakObjectPtr<class UPointLightComponent> Light;
		float Base = 0.0f;
		float Pulse = 0.0f;
		float Flash = 0.0f;
		float Phase = 0.0f;
		TArray<int32> Tiles;
		int32 Set = 0;
	};
	TMultiMap<int32, FXWReactRef> ReactByTile[2];
	TMultiMap<int32, FXWPlacedFX> PlacedFXByTile[2];
	TArray<FXWFXLight> FXLights;
	/** 只在点击时出现的粒子（落叶、钟声）：放完这一阵就清 */
	double BurstUntil = -1.0;

	/** 一个模型摆下去以后：照 ModelFX.json 生成灯、粒子、雾、着色面，登记到这几格（点哪格都反应）。Set 见上 */
	void SpawnModelFX(class UStaticMesh* Mesh, class UInstancedStaticMeshComponent* Layer, int32 InstanceId, const FTransform& Xf, const TArray<int32>& Tiles, int32 Set);
	void ClearModelFX(int32 Set);
	/** 效果层的实例层：Which 0 粒子（加亮）· 1 粒子（普通）· 2 着色面；Set 2 = 点击时冒一阵的粒子 */
	class UHierarchicalInstancedStaticMeshComponent* GetFXLayer(int32 Set, int32 Which);
	/** 一组粒子摆成实例（一颗一个），返回加进了哪层的哪几个 */
	void AddFXParticles(const struct FXWModelFXItem& Item, const FTransform& Xf, const TArray<int32>& Tiles, int32 Set, float ClickTime, uint32 RandSeed);

	/** 藏掉一格的地貌装饰（区域格、内城格） */
	void HideDecorOnTile(int32 TileIndex);

	UPROPERTY()
	/**
	 * ⭐ 每格**顶面**的局部 Z（已含 `GetGeometryZLift()`），建图时逐格填。
	 *
	 * ⚠️ 不能事后算：程序化网格路径可能走平滑高度场，KayKit 路径走的是层级，
	 *    `GetTileTopHeight()` 那三档只对程序化路径的非平滑分支成立。
	 */
	TArray<float> TileTopZCache;

	int32 LastMapWidth = 0;

	UPROPERTY()
	int32 LastMapHeight = 0;

	/** 局部 XY → 格子（尖顶 odd-r 的逆运算）；出了地图返回 INDEX_NONE（画了左右复制时按横向环绕折回） */
	int32 LocalPointToTile(float X, float Y) const;
};
