// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Entity/EntityHandles.h"

class FXWWorld;

/** 建筑岗位的参数（`Params.csv` 的 Posts 段；重做落地 3d-4，数值占位，用户定以后再调） */
struct FPostsParams
{
	/** 有熟手守卫在岗时城墙减伤 + 这么多个百分点 */
	float GuardAdeptWallBonus = 5.0f;
	/** 每个在岗学者给研究点「智力 ÷ 这个数」 */
	float ScholarIntelligenceDivisor = 50.0f;
	/** 熟手的岗位效果乘这个数 */
	float AdeptScale = 1.5f;
	/** 学徒每回合加的熟练（普通在岗 +1） */
	int32 ApprenticeRate = 2;
	/** 拜师时学徒对师父、师父对学徒的好感 + */
	float MentorAffectionApprentice = 15.0f;
	float MentorAffectionMentor = 5.0f;
	/** 古树林静修：每回合信仰度、喜悦 + */
	float HermitFaithPerTurn = 1.0f;
	float HermitJoyPerTurn = 1.0f;
	/** 王座大厅朝见：每年城主对王忠诚、好感 + */
	float AudienceLoyalty = 2.0f;
	float AudienceAffection = 2.0f;
	/** 旧日方尖碑信仰场所：每年城里每个市民对本国主神信仰度 + */
	float MonumentFaithPerYear = 3.0f;
	/** 比武场（3d-6）：输的人对赢的人竞争 +、赢的人对输的人尊敬 +（原「所爱杀戮 / 狂怒的神对赢的人注视」L9c 删了：神所爱改成关系变化） */
	float ArenaRivalry = 10.0f;
	float ArenaRespect = 5.0f;
	/** 比武几年一届 */
	int32 ArenaEveryYears = 2;
	/** 贤者学院：城里每位熟手学者再给的研究点 */
	float SageAdeptPoints = 1.0f;
	/** 行会会馆：每年开到这座城的外国商路让对方对本国好感 + */
	float GuildHallGoodwill = 5.0f;
	/** 行会会馆给的好感封顶：对方对本国的恩到这么多就不再加（2.0 落地 B8-3：原来接壤的国靠商路好感一律顶成朋友） */
	float TradeGoodwillCap = 10.0f;
	/** 行会会馆：熟手商人在岗时，这座城发出的商路金币 + */
	float TraderAdeptGold = 2.0f;
	/** 有结果型区域项目：这座城里每位对应岗位技艺（`Projects.csv` 的 PostCraft）的熟手在岗，少这么多回合；最少 ProjectMinTurns（第一版落地 L2a-5c） */
	int32 ProjectTurnsPerAdept = 1;
	int32 ProjectMinTurns = 2;
	/** 骑士团驻所：英灵殿岗位上有熟手教官时，从这座城出征的人第一场战斗造成伤害再 +%（第 4 步 4d-2） */
	float DrillAdeptFirstBattlePct = 10.0f;
};

/**
 * 建筑岗位（重做落地 3d-4，2026-10-20；卡片 LAND.Posts）。
 *
 * 专家槽就是岗位：在岗的人练这个区域里建筑的技艺（`Buildings.csv` 的 Craft），攒熟练、成熟手、带学徒；
 * 远古各栋的特色功能（守卫、学者、隐修、朝见、信仰场所）的规则也在这里。
 * 熟练记在关系网络「人 → 技艺」的计数上（`XWInterests::AddProficiency`）。
 */
namespace XWBuildingPosts
{
	/** 这个区域的岗位练哪门技艺（区域里第一栋写了 Craft 的楼；没有返回 NAME_None） */
	XWCORE_API FName GetPostCraft(const FXWWorld& World, FDistrictHandle District);

	/** 这座城里练某门技艺的在岗的人（按区域、名单顺序） */
	XWCORE_API void GetPostHolders(const FXWWorld& World, FCityHandle City, FName Craft, TArray<FPersonHandle>& Out);

	/** 每回合：在岗的人加熟练、自动拜师、静修 */
	XWCORE_API void TickTurn(FXWWorld& World);

	/** 每年：朝见、方尖碑信仰场所 */
	XWCORE_API void TickYear(FXWWorld& World);

	/** 诊断：各城每个岗位上的人、熟练、熟手、师父，末尾一行全世界合计（开发命令 XW.Posts、长跑 XW.Sim.PostsProbe） */
	XWCORE_API void Describe(const FXWWorld& World, TArray<FString>& OutLines);

	/** 效果给的楼内额外工作位（`PostSlots.<线>`，冗余审计第 139 问甲）按效果骨架重算、写进登记表；每年派工前与读档后各一次 */
	XWCORE_API void RefreshPostSlots(FXWWorld& World);
}
