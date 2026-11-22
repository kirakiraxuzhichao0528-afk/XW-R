// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"

/** 宣战与议和的数值（`Params.csv` 的 Diplomacy 段） */
struct FDiplomacyParams
{
	/** 正式宣战前要先戒备满几回合 */
	int32 GuardTurnsBeforeWar = 5;
	/** 议和提议几回合没人答复就作废 */
	int32 PeaceOfferTurns = 5;
	/** 议和后停战几回合 */
	int32 TruceTurns = 20;
	/** 开战后至少几回合才能提议和（L9c 相遇与打仗） */
	int32 PeaceMinTurns = 8;
	/** 听闻（L9c 相遇与打仗）：我认识 B、B 认识 C，两段都在之后满这么多年，我也认识 C */
	int32 HearsayYears = 10;
	/** 厌战由心境推出（重做落地 1g-2）：宣战时宣战方本国的人绝望一次性加多少：正式 / 突袭（圣战按 HolyWarWearinessScale） */
	float WearinessDespairFormalWar = 10.0f;
	float WearinessDespairSurpriseWar = 15.0f;
	/** 自己宣的仗每打一回合，本国的人绝望加多少（几场仗叠加） */
	float WearinessDespairPerWarTurn = 1.0f;

	/**
	 * 信仰摩擦现算（2.0 落地 B8-2，世界构造第十二节 2；不存、不累积、不回落）：
	 * 本国城里信对方神的人占几成 × FrictionShareWeight + 对方正在本国城传教的人数 × FrictionPerPreacher + 两国的神是神谱宿怨 FrictionGodFeud
	 */
	float FrictionShareWeight = 200.0f;
	float FrictionPerPreacher = 10.0f;
	float FrictionGodFeud = 15.0f;
	/** 寻访邻国（2.0 落地 B8-4）：首都这么多格内有还没认识的国，外交与宗教部每年派人去找 */
	int32 SeekNeighborDistance = 20;
	/** 第一道线：自动戒备、解不了戒备 */
	float FrictionGuardLine = 20.0f;
	/** 第二道线：能宣圣战 */
	float FrictionHolyWarLine = 50.0f;
	/** 圣战的厌战（宣战那一下和每回合）按正式宣战的几成算 */
	float HolyWarWearinessScale = 0.5f;

	/** 关系值记账（w3）：对我宣战（正式 / 突袭 / 圣战）、对别国宣战（第三方看）、占我一座城、和我议和 */
	float OpinionWarOnUsFormal = -30.0f;
	float OpinionWarOnUsSurprise = -45.0f;
	float OpinionWarOnUsHoly = -15.0f;
	float OpinionWarOnOthersFormal = -6.0f;
	float OpinionWarOnOthersSurprise = -9.0f;
	float OpinionWarOnOthersHoly = -3.0f;
	float OpinionCityTaken = -15.0f;
	/** 关系值记账：被施压照给（实力不到宣战方的一半、不战照给目标；五种目标一样，攻下城的一半，用户 11-16 第 86 问甲） */
	float OpinionGoalYielded = -7.5f;
	/** 关系值记账：把我建的城解放还给我（玩家介入 A-1） */
	float OpinionCityLiberated = 20.0f;
	float OpinionPeaceMade = 10.0f;
	/** 记账部分在和平 / 戒备时每回合留下几成（交战时不回落） */
	float OpinionRetain = 0.97f;
	/** 关系值现状：正在交战、对方在我这有代表团、对方通往我城的商路每条（封顶）、我对它的信仰摩擦每 1 点 */
	float OpinionAtWar = -20.0f;
	float OpinionEnvoy = 5.0f;
	float OpinionPerTradeRoute = 2.0f;
	float OpinionTradeRouteMax = 6.0f;
	float OpinionPerFriction = -0.5f;
	/** 同一阵线（第一版落地 L5c）：主信古神的文明对犹格文明 + */
	float OpinionSameFront = 20.0f;
	/** 边境摩擦（L8c8-2）：两国的城相距不超过几格（格距）算一对；每对加多少（负）、最多加到多少（负） */
	int32 OpinionBorderTiles = 6;
	float OpinionBorderPerPair = -6.0f;
	float OpinionBorderMax = -30.0f;
	/** 政体不同（L8c8-2）：两国政体不在同一脉 */
	/** 神谱宿怨（L9c 相遇与打仗）：两国主信的神在神谱上刻意拉远（`PantheonRelations.csv` Near 0） */
	float OpinionGodFeud = -15.0f;
	/** 同一阵线：主信古神的人对犹格文明认同每年 + */
	float SameFrontIdentityPerYear = 2.0f;
	/** 关系值总数夹在 ± 这个数 */
	float OpinionLimit = 100.0f;
	/** 档位（只用于显示）：≥ 友好线是友好，≤ 敌视线是敌视 */
	float OpinionFriendlyLine = 30.0f;
	float OpinionHostileLine = -30.0f;
	/** 使节（2.0 落地 B8-5）：常驻的那座首都周围这么多格本国看得见 */
	int32 EnvoySightRadius = 2;
	/** 开战那一年对方扣下我方使节的几率（百分数；没扣就放回本国首都）；扣下的当年被杀的几率（百分数；没杀的关进对方首都） */
	float EnvoySeizeChance = 30.0f;
	float EnvoyKillChance = 5.0f;
	/** 我方使节被扣下、被杀：我对对方记的怨 */
	float GrievanceEnvoyHeld = 20.0f;
	float GrievanceEnvoyKilled = 40.0f;

	/** 交易（w4）：30 回合协议有多长、提议几回合没答复作废 */
	int32 DealTurns = 30;
	int32 DealOfferTurns = 5;
	/** 关系值记账（w4）：做成一份交易（双方）、对我违约、向我索要（被索要方）、拒绝我的索要（索要方） */
	float OpinionTraded = 5.0f;
	float OpinionBrokeDeal = -30.0f;
	float OpinionDemanded = -10.0f;
	float OpinionDemandRejected = -10.0f;

	/** 交易估价（玩家介入 E-4a，全是占位）：每回合金币打几折、奇珍（自己没有 / 已有）每份、战略资源每份、物品底价与每点凝固理性、图纸按品级 D~S */
	float DealPerTurnDiscount = 0.7f;
	float DealLuxuryNewValue = 20.0f;
	float DealLuxuryOwnedValue = 8.0f;
	float DealStrategicValue = 10.0f;
	float DealItemBaseValue = 10.0f;
	float DealItemReasonValue = 0.1f;
	/** 安抚物、装备本国有人用得上（补上谁的晋升或装备需求），估价乘这个；收进来、交出去都乘（补完 C3e） */
	float DealNeedScale = 1.5f;
	float DealBlueprintValues[5] = { 20.0f, 30.0f, 45.0f, 68.0f, 100.0f };
	/** 城：底价 + 每人口 */
	float DealCityBase = 300.0f;
	float DealCityPerPop = 50.0f;
	/** 开放边界：别人对我开放值多少 / 我对别人开放的成本（对方的人正在我这里传教时翻倍） */
	float DealOpenBordersGain = 10.0f;
	float DealOpenBordersCost = 15.0f;
	/** 不传教承诺：对方承诺值多少（再加我对它的信仰摩擦） / 我承诺的成本 / 我正在对它传教时的成本 */
	float DealNoPreachGain = 10.0f;
	float DealNoPreachCost = 10.0f;
	float DealNoPreachCostPreaching = 40.0f;
	/** 接受门槛：收到 − 给出 ≥ 给出 × 百分比 + 定额；友好 0，中立、敌视各一档 */
	float DealMarginNeutralPercent = 10.0f;
	float DealMarginNeutralFlat = 5.0f;
	float DealMarginHostilePercent = 50.0f;
	float DealMarginHostileFlat = 20.0f;
};
