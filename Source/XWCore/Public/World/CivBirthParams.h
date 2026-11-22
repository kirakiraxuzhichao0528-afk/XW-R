// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"

/** ⏳ 文明生灭的可调参数 —— 全是占位数值 */
struct FCivBirthParams
{
	// 数值全在 `Content/XW/Data/Params.csv` 的 CivBirth 段（ER-6-10D D-6），这里只有字段与说明；「真开局」开关 bHumanEmergence 不是可调数值，默认值留在这里

	// ⚠️⚠️ XY-7（2026-09-21）删掉了三个参数：
	//    `ChancePerTurn`（每回合 4% 诞生）、`bAllowFaithlessCityBirth`（无信仰之城那条路）、
	//    `MinDistanceFromExistingCity = 6`。
	//    ⭐ 文明只有「亚当生的始祖走到附近合适的地方建城」这一条路（2.0 落地 B1-11 起；原来是呓语信徒建城，呓语删了）。
	//    ⭐ 最小城距改用建城本身那个 `FCityFoundingParams::MinDistanceBetweenCities = 4`
	//       （用户定照抄文明6）—— ⚠️ 原先两个参数管同一件事、值还不一样（6 与 4）。

	/** ⭐ 关掉「开国者建城」这条路（⏳ 调试用）—— ⚠️ 关掉之后世界上不会再诞生任何文明 */
	bool bAllowWildlandBirth;

	/** 开国者以自己为中心、几格以内找城址（2.0 落地 B1-11：始祖和投影无关，单独撒开，世界构造第五节） */
	int32 FounderSearchRadius = 6;

	/** 亚当生始祖时撒开：离已有的城、始祖、树根至少这么远就够散了，再远不加分（格） */
	int32 FounderSpreadCap = 12;

	/** 生始祖的落脚处：周围两圈里每有一格那位神偏爱的地形（`Pathways.csv` 的 `FounderTerrain`）加几分（和「离得远」的分同一把尺） */
	float FounderTerrainBonus = 1.0f;

	/** 城址被外人占着时，开国者最多等几回合再重选（ER-6-11d d1-a；同一边的人会让路，不用等） */
	int32 FounderWaitTurns;

	/**
	 * ⭐⭐ 城址打分的权重 —— **照抄文明6** `AiFavoredItems` 表的 `StandardSettlePlot`。
	 *
	 * ⚠️⚠️ **公开的只有权重，不是公式**（每一项怎么算在引擎 DLL 里）——
	 *    ⭐ 所以每一项的**计算口径是本作自定的**，写在 `XWCivBirth::ScoreCitySite` 里。
	 *    ⚠️ 别把那些口径当成「文明6 就是这么算的」去引用。
	 *
	 * ⭐ 没搬的：马/铁/硝石（本作资源内容不同）、死海（无此地貌）、
	 *    异大陆与最近友城（⚠️ 都是给**扩张第二座城**用的，开国者没有「本国」）。
	 */
	struct FSiteWeights
	{
		// Total Yield（REGIONAL YIELD）—— 生产 2，其余 1（⚠️ 原表没有金币）
		float RegionalProduction;
		float RegionalFood;
		float RegionalScience;
		float RegionalCulture;

		// Inner Ring Yield —— 食物 2、生产 2，其余 1
		float InnerFood;
		float InnerProduction;
		float InnerScience;
		float InnerCulture;

		float FreshWater;
		float Coastal;
		float NewResource;
		float StrategicResource;  // ⭐ 本作的「神性载体材料」
		float Ice;

		/** ⏳ 本作自定：「区域」= 半径 3（= 城市工作范围 37 格） */
		int32 RegionalRadius;
		/** ⏳ 本作自定：「内环」= 半径 1（7 格） */
		int32 InnerRadius;
	};

	FSiteWeights SiteWeights;

	// --- ⭐⭐ 人类涌现（M6.6-R4）------------------------------------------

	/**
	 * ⭐ 亚当在不在生人。
	 *
	 * ⚠️ **默认关**：只有真开局（`InitializeNewGame`）才打开 ——
	 *    ⭐ 测试用的直开局一上来就有文明有人，再涌现只会把长跑数据搅乱。
	 */
	bool bHumanEmergence = false;



	/** ⏳ 亚当那条占位途径 —— ⚠️ 莎布本体之后再设计（用户定） */
	FName AdamPathway;

	/** 占领无信仰之城（重做落地 1e-2c-2）：城里的人对来者的态度（对来者那国认同 + 对来者好感）÷ 2 的平均到这个才接纳 */
	float ShelterAttitude;

	/** 接纳后入籍，对新国的认同至少这么多 */
	float ShelterIdentity;

};
