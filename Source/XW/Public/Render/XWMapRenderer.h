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
 * 河流的画法。
 *
 * ⚠️ 2026-09-15：方案 A（沿边窄条）与方案 B（整格河道）均已按用户要求**删除**。
 *    A 没有河床细节；B 把河画到了格心，且一条边被两格共享导致河面两倍宽。
 *
 * ⭐ 现行做法 = 用户提的思路：**不加任何几何**，在地块材质里沿河流边刷一条水带。
 *    河流仍然严格是**边属性**，宽度可调，顶点处用「取最近边距离」天然过渡，
 *    不会在两条河交汇的角上叠出双倍浓度。
 */
UENUM(BlueprintType)
enum class EKayKitRiverMode : uint8
{
	/** 不画河流 */
	Off          UMETA(DisplayName = "不画"),

	/** ⭐ 在地块材质上沿边刷水带，河流保持边属性 */
	EdgeMask     UMETA(DisplayName = "沿边材质水带（河流即边）"),
};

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

	// --- 像素地块（2026-10-18，计划 `5-Flow/Plans/像素化3D落地.md` L-1；美术总纲 A0-02 / A1-01）---------
	// 在 KayKit 路径里，地块不再叠 KayKit 块，改成自己生成的无缝六棱柱 + 像素地表混合（`M_XWPixelTerrain`）；
	// 河流画在地表上 + 沿边一条薄水面，不再凿穿地块。水面、地貌装饰、城市模型照旧。
	// 默认开（用户 2026-10-18 看过对比图后定）；要看回 KayKit 叠块就在面板上关掉。命令行 `-XWPixelTerrain` 强制开。

	UPROPERTY(EditAnywhere, Category = "XW|像素地块", meta = (DisplayName = "启用像素地块"))
	bool bPixelTerrain = true;

	UPROPERTY(EditAnywhere, Category = "XW|像素地块", meta = (DisplayName = "1 像素 = 几厘米", ClampMin = "0.5"))
	float PixelTerrainPixelCm = 4.0f;

	/** 地形交界处坐标扰动的幅度：越大交界越不规则 */
	UPROPERTY(EditAnywhere, Category = "XW|像素地块", meta = (DisplayName = "交界扰动（厘米）", ClampMin = "0"))
	float PixelTerrainNoiseCm = 28.0f;

	UPROPERTY(EditAnywhere, Category = "XW|像素地块", meta = (DisplayName = "沙滩宽（厘米）", ClampMin = "0"))
	float PixelTerrainBeachCm = 26.0f;

	UPROPERTY(EditAnywhere, Category = "XW|像素地块", meta = (DisplayName = "河流半宽（厘米）", ClampMin = "0"))
	float PixelTerrainRiverCm = 20.0f;

	UPROPERTY(EditAnywhere, Category = "XW|像素地块", meta = (DisplayName = "格线浓度", ClampMin = "0", ClampMax = "1"))
	float PixelTerrainGridAlpha = 0.18f;

	/** 丘陵格在画面上额外加高（只改画面，模拟层的高度层不变；站位跟着加；坡格不加）。美术总纲 A1-07：起伏靠高度差 */
	UPROPERTY(EditAnywhere, Category = "XW|像素地块", meta = (DisplayName = "丘陵加高（厘米）", ClampMin = "0"))
	float PixelHillLiftCm = 50.0f;

	/** 山脉格在画面上额外加高，四周自动补崖壁；山脉不能通行，人不会站上去 */
	UPROPERTY(EditAnywhere, Category = "XW|像素地块", meta = (DisplayName = "山脉加高（厘米）", ClampMin = "0"))
	float PixelMountainLiftCm = 100.0f;

	/**
	 * 地块顶面与崖壁用哪个材质（低模地图美术 M-3b，用户 2026-10-19 定「甲：平涂加大尺度明暗」）：
	 * 开 = 风格化地表 `M_XWTerrain`（`Scripts/create_xw_terrain.py`）；关 = 像素地表 `M_XWPixelTerrain`（M-6 清理）。几何不变
	 */
	UPROPERTY(EditAnywhere, Category = "XW|画面", meta = (DisplayName = "风格化地表"))
	bool bStylizedTerrain = true;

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

	/** 地貌（M-3f）：丘陵格上地貌模型的大小乘这个数 */
	UPROPERTY(EditAnywhere, Category = "XW|画面", meta = (DisplayName = "丘陵地貌大小倍数", ClampMin = "0.1", ClampMax = "1"))
	float HillFeatureSizeScale = 0.85f;

	/** 风格化地表：格线浓度（0 = 不画） */
	UPROPERTY(EditAnywhere, Category = "XW|画面", meta = (DisplayName = "地表格线浓度", ClampMin = "0", ClampMax = "1"))
	float TerrainGridAlpha = 0.12f;

	/** 属性或命令行任一打开即走像素地块 */
	bool UsePixelTerrain() const;

	/** 丘陵 / 山脉在画面上额外加多高（平地 0） */
	float PixelReliefLift(EElevationType Elevation) const;

	// --- 像素化后处理（2026-10-18，L-2；美术总纲 A0-02）---------------------------------
	// 渲染器自带一个不限范围的后处理组件，挂 `M_XWArtStylePixelPost`（移植溪间四时，MIT）：
	// 按块取样、墨线（轮廓 + 深度分离 + 弱折痕，线落在近的一侧、只压暗）、色阶 + 4×4 Bayer。
	// 叠在观感关卡的后处理之后；界面不受影响。控制台 `XW.Look.Pixel -1/0/1`、`XW.Look.PixelBlock <n>` 临时覆盖。

	// ⚠️ 默认关（用户 2026-10-19：不走像素渲染，改用 three.js 搭的低模 + 风格化材质）；代码留到新地面落地后一起清理
	UPROPERTY(EditAnywhere, Category = "XW|像素化", meta = (DisplayName = "启用像素化"))
	bool bPixelPost = false;

	UPROPERTY(EditAnywhere, Category = "XW|像素化", meta = (DisplayName = "格子大小（屏幕像素）", ClampMin = "1", ClampMax = "12"))
	float PixelBlockPx = 3.0f;

	UPROPERTY(EditAnywhere, Category = "XW|像素化", meta = (DisplayName = "墨色"))
	FLinearColor PixelInkColor = FLinearColor(0.157f, 0.141f, 0.169f);

	/** 相对深度差从多少开始描线、到多少画满 */
	UPROPERTY(EditAnywhere, Category = "XW|像素化", meta = (DisplayName = "深度分离起点", ClampMin = "0"))
	float PixelSepLow = 0.02f;

	UPROPERTY(EditAnywhere, Category = "XW|像素化", meta = (DisplayName = "深度分离画满", ClampMin = "0"))
	float PixelSepHigh = 0.06f;

	UPROPERTY(EditAnywhere, Category = "XW|像素化", meta = (DisplayName = "折痕强度", ClampMin = "0", ClampMax = "1"))
	float PixelCreaseStrength = 0.075f;

	/**
	 * 画面曝光补偿（低模地图美术 M-3a，2026-10-19）：挂在常开的「画面」后处理组件上（`LookPostComponent`，优先级 90，
	 * 盖过观感关卡里的曝光补偿），与像素后期开不开无关。依据：像素路线时远景平均亮度 230 / 255、六成近纯白，用户看着「糊」。
	 * 控制台 `XW.Look.Exposure <值>` 临时覆盖（99 = 听这个属性）
	 */
	UPROPERTY(EditAnywhere, Category = "XW|画面", meta = (DisplayName = "曝光补偿", ClampMin = "-4", ClampMax = "2"))
	float ExposureBias = -0.5f;

	/**
	 * 卡通分级光照（低模地图美术 M-3c，先出对比图给用户定，默认关）：参照 three.js MeshToonMaterial，
	 * 后处理 `M_XWToonPost` 把光照按「每 ToonStepEV 档曝光一级」分级再乘回底色；水面、天空不动。控制台 `XW.Look.Toon -1/0/1`
	 */
	UPROPERTY(EditAnywhere, Category = "XW|画面", meta = (DisplayName = "卡通分级光照"))
	bool bToonLight = false;

	UPROPERTY(EditAnywhere, Category = "XW|画面", meta = (DisplayName = "卡通分级：每级几档曝光", ClampMin = "0.25", ClampMax = "4"))
	float ToonStepEV = 1.0f;

	/** 按上面的参数（与控制台覆盖）刷新常开的「画面」后处理 */
	void ApplyLook();

	UPROPERTY(Transient)
	TObjectPtr<class UMaterialInstanceDynamic> ToonPostMaterial;

	/**
	 * 按上面的参数（与控制台覆盖）开关并刷新像素化后处理。
	 * ⚠️ 开着时关掉抗锯齿（`r.AntiAliasingMethod 0`），关掉 / 结束时还原（L-4f，2026-10-18 实测）：
	 *    时间性抗锯齿每帧把画面错开一点，后处理按错开的深度画勾边，勾边每帧跳一下，用户看着「一直在闪」；
	 *    镜头不动连拍三帧，陆地像素帧间变化 0.6% → 关掉后 0.02% ~ 0.08%，画面并排看不出差别（后处理本来就切成大块）
	 */
	void ApplyPixelPost();

	/** 开像素后期之前的抗锯齿方式；INDEX_NONE = 没改过 */
	int32 SavedAntiAliasingMethod = INDEX_NONE;

	/** 还原被像素后期关掉的抗锯齿 */
	void RestoreAntiAliasing();

	/**
	 * 像素对齐（L-2b）：镜头每帧报焦点距离与镜头位置，后处理据此把像素格钉在世界上；0 = 格子固定在屏幕上。
	 * 焦点距离一变（缩放过渡中）就把锚点设成镜头当前位置，格子暂时固定在屏幕上；停下后锚点不动，平移时格子跟着地面走
	 * （L-4f，2026-10-18 用户实机：缩放后晃一小会儿——拿世界原点算零头，格长一变零头就乱跳）
	 */
	void SetPixelPostFocusDistance(float Distance, const FVector& CameraLocation);

	float LastPixelFocusDistance = -1.0f;
	FVector PixelGridAnchor = FVector::ZeroVector;

	/**
	 * 地块缩放 —— 也就是**格子之间留多少缝**。
	 *
	 * ⚠️⚠️ `hex_grass` 是上小下大的棱台：顶面外接圆 109.70、底面 115.47。
	 *    底面严丝合缝，顶面之间天然留约 11.5 cm 的缝 —— 那正是 KayKit 的
	 *    「一块一块」的观感，**不是缺陷**。
	 *    2026-09-15 曾把它设成 1.0526 去消缝，结果底面互相压、断崖处露出
	 *    橘色三角穿模（用户截图），已改回 1.0。
	 * ⭐ 调小 → 缝更大、地块感更强；调大 → 贴得更紧，超过 1.05 会开始穿模。
	 */
	UPROPERTY(EditAnywhere, Category = "XW|KayKit 素材",
		meta = (DisplayName = "地块缩放（越小缝越大）", ClampMin = "0.7", ClampMax = "1.05"))
	float KayKitTileScale = 1.0f;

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

	/** 河流的画法 */
	UPROPERTY(EditAnywhere, Category = "XW|KayKit 水域",
		meta = (DisplayName = "河流画法"))
	EKayKitRiverMode KayKitRiverMode = EKayKitRiverMode::EdgeMask;

	/**
	 * 河带半宽（厘米）—— 从河流边往两侧各铺多少。
	 *
	 * ⭐ 边到格心的距离是内切圆半径 100，所以这个值最大只有意义到 100；
	 *    20 大约是格子的五分之一宽，接近用户说的「±20」。
	 * ⚠️ 一条边被两格共享，两侧各铺一半，合起来就是完整河宽 2×该值。
	 */
	UPROPERTY(EditAnywhere, Category = "XW|KayKit 水域",
		meta = (DisplayName = "河带半宽（厘米）", ClampMin = "2.0", ClampMax = "90.0"))
	float KayKitRiverWidth = 20.0f;

	/**
	 * 河岸羽化宽度（厘米）。0 = 硬边。
	 * ⭐ 材质里按「到最近一条有河的边的距离」做 smoothstep，
	 *    所以两条河在顶点交汇时是取 min 而非相加 —— 不会叠出双倍浓度。
	 */
	UPROPERTY(EditAnywhere, Category = "XW|KayKit 水域",
		meta = (DisplayName = "河岸羽化（厘米）", ClampMin = "0.0", ClampMax = "40.0"))
	float KayKitRiverFeather = 6.0f;

	/**
	 * ⭐⭐ 河水**贯穿整摞堆叠**：水体从水面一路延伸到所有几何的最底部。
	 *
	 * ⚠️⚠️ 用户 2026-09-15 反复指出：地图是好几层六棱柱堆起来的，
	 *    水体只盖住最上面一层，下面几层是干的，**地图边缘看过去很奇怪**。
	 *    先前试过「延伸到最低邻居」，但**地图边缘根本没有邻居**，仍然不够。
	 * ⭐ 打开后直接量到 Actor 原点（`GetGeometryZLift` 保证所有几何都在其上），
	 *    无论堆了几层都一定贯通。
	 * ⚠️ 代价：水很深时 `SINGLE_LAYER_WATER` 的吸收会让水色明显变浓，
	 *    若嫌太暗就关掉它、改用下面的固定河深。
	 */
	UPROPERTY(EditAnywhere, Category = "XW|KayKit 水域",
		meta = (DisplayName = "河水贯穿堆叠（到底）"))
	bool bKayKitRiverThroughStack = true;

	/**
	 * ⭐⭐ 河水深度（厘米）—— 与海深各管各的。
	 * ⚠️ 「贯穿堆叠」打开时，这个值只作为**最小**深度。
	 *
	 *   用户 2026-09-15 定的做法：**河流就按海面那一套处理**。
	 *   沿河流边嵌一个**水盒子**：顶面停在地面，向下延伸这么深，
	 *   侧面与底面被地块裹住 —— 等效于把六边形在河道处切掉一条。
	 *   `SINGLE_LAYER_WATER` 于是有了真实的水深可算，折射/吸收才成立。
	 * ⭐ 调深 → 水色更浓；调浅 → 更像浅溪。
	 */
	UPROPERTY(EditAnywhere, Category = "XW|KayKit 水域",
		meta = (DisplayName = "河水深度（厘米）", ClampMin = "2.0", ClampMax = "120.0"))
	float KayKitRiverDepth = 25.0f;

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
	 * ⭐ 在海面之下再铺一层不透明海底。
	 *
	 * ⚠️ 用户 2026-09-15：「海面下是空的，水体效果不好」。
	 *    `SINGLE_LAYER_WATER` 靠水底的深度算吸收与折射，底下没东西就只剩一片蓝。
	 *    开启后水域格变成两层：下面一块不透明海底，上面一张水面。
	 */
	UPROPERTY(EditAnywhere, Category = "XW|KayKit 水域",
		meta = (DisplayName = "铺海底（水体效果所需）"))
	bool bKayKitSeaBed = true;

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
	 * ⚠️ 调深会让临海陆地的「扎到海底」填充块变多，大地图上要留意性能。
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

	/**
	 * 河流水面薄片相对地面的**抬升**量（厘米）。
	 *
	 * ⚠️⚠️ 2026-09-15：这里原本叫「下沉」、默认 6，结果薄片被埋进实心地块里，
	 *    画面上**完全看不到**（用户清空河流材质后画面毫无变化，才定位到）。
	 *    `Plane` 是零厚度的面，一旦沉到地面以下就必然被遮住。
	 * ⭐ 现改为抬升，默认 1 cm —— 刚好浮在地面之上、又不至于看出悬空；
	 *    太小会与地面 z-fighting 闪烁。
	 */
	UPROPERTY(EditAnywhere, Category = "XW|KayKit 水域",
		meta = (DisplayName = "河面抬升（厘米）", ClampMin = "0.1", ClampMax = "30.0"))
	float KayKitRiverSurfaceDrop = 1.0f;

	// --- 装饰 ------------------------------------------------------------

	/** 树木 / 礁石 / 云等装饰层总开关 */
	UPROPERTY(EditAnywhere, Category = "XW|KayKit 装饰",
		meta = (DisplayName = "启用装饰层"))
	bool bKayKitDecorations = true;

	/** 每格植被数量的下限 */
	UPROPERTY(EditAnywhere, Category = "XW|KayKit 装饰",
		meta = (DisplayName = "每格植被下限", ClampMin = "0", ClampMax = "8"))
	int32 KayKitFoliageMin = 2;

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
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;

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
	int32 MapWidth = 168;

	UPROPERTY(EditAnywhere, Category = "XW|生成参数",
		meta = (DisplayName = "地图高（格）"))
	int32 MapHeight = 108;

	UPROPERTY(EditAnywhere, Category = "XW|生成参数",
		meta = (DisplayName = "陆地占比"))
	float TargetLandRatio = 0.30f;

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
	 * 战争迷雾（玩家介入 E-5）：按 Viewer 的认知在地块上面盖一层——没探索过的格盖不透明的深色块（从这一格地面 / 水面往上立，四边围边垂到全图最低处），
	 * 探索过但看不见的格盖半透明灰纱。数值在 `Content/XW/Data/Fog.csv`，材质 `M_XWFogSolid` / `M_XWFog`（`Scripts/create_xw_fog_material.py`）。
	 * Viewer 空 = 不盖。视野和上次一样就不重建
	 */
	void RefreshFog(const class FXWWorld& InWorld, FCivilizationHandle Viewer);

	/** ⭐ 切某一层的显隐（快捷键用） */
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

	/** 战争迷雾的网格（E-5）：区 0 深色块、区 1 灰纱 */
	UPROPERTY()
	TObjectPtr<UProceduralMeshComponent> FogMeshComponent;
	/** 上一次盖的每格一档（0 不盖 · 1 块 · 2 纱） */
	TArray<uint8> FogState;

	/** 像素地块（L-1）：按 16 × 16 格分块，一块一个网格段 */
	UPROPERTY()
	TObjectPtr<UProceduralMeshComponent> PixelTerrainComponent;

	/** 像素地块的河流水面：沿河流边的薄带 */
	UPROPERTY()
	TObjectPtr<UProceduralMeshComponent> PixelRiverComponent;

	/** 格子信息图：一格一像素，R 地形 · G 地貌 · B 河流边 · A 临水边（位序 = EHexDirection） */
	UPROPERTY(Transient)
	TObjectPtr<class UTexture2D> PixelTileInfo;

	UPROPERTY(Transient)
	TObjectPtr<class UMaterialInstanceDynamic> PixelTerrainMaterial;

	/** 像素化后处理（L-2）：不限范围，挂 `M_XWArtStylePixelPost` 的动态实例 */
	UPROPERTY()
	TObjectPtr<class UPostProcessComponent> PixelPostComponent;

	/** 「画面」后处理（M-3a）：不限范围、常开，放曝光补偿这类不属于像素化的画面参数 */
	UPROPERTY()
	TObjectPtr<class UPostProcessComponent> LookPostComponent;

	UPROPERTY(Transient)
	TObjectPtr<class UMaterialInstanceDynamic> PixelPostMaterial;

	/** 生成像素地块与河流水面；高度层与坡向由 BuildKayKitTiles 从模拟层取好传进来 */
	void BuildPixelTerrain(const struct FWorldGenResult& Result, const TArray<int32>& Tiers,
		const TMap<int32, EHexDirection>& SlopeDirs);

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
	 * ⭐ 城市不再是白膜 —— 换成 KayKit 真模型（BV-1，2026-09-23）。
	 * 一座城的模型由「是否首都 × 文明色」决定，最多 8 种组合，装不进一个
	 * `UInstancedStaticMeshComponent`，改用 `KayKitLayers`（与地块同一套
	 * 「按 Mesh 分层」基础设施），层键形如 `City_castle_Blue`。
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
