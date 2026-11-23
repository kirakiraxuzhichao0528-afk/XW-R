// Copyright Epic Games, Inc. All Rights Reserved.

#include "World/XWWorld.h"
#include "Core/XWDiag.h"
#include "Core/XWLog.h"
#include "Progress/CivilizationProgress.h"
#include "Story/StoryEngine.h"
#include "World/Abyss.h"
#include "World/Adam.h"
#include "World/Aging.h"
#include "World/Aptitude.h"
#include "World/Assassination.h"
#include "World/Authority.h"
#include "World/BattleZones.h"
#include "World/Bonds.h"
#include "World/BuildingPosts.h"
#include "World/BuildingTiles.h"
#include "World/Captives.h"
#include "World/CityBorders.h"
#include "World/CityDefense.h"
#include "World/CityGrowth.h"
#include "World/CityPlans.h"
#include "World/CityYields.h"
#include "World/CivilizationBirth.h"
#include "World/Combat.h"
#include "World/Commerce.h"
#include "World/Dialogue.h"
#include "World/Diplomacy.h"
#include "World/Disasters.h"
#include "World/DivineState.h"
#include "World/DivinityFlow.h"
#include "World/Domains.h"
#include "World/Edicts.h"
#include "World/Entry.h"
#include "World/Equipping.h"
#include "World/Era.h"
#include "World/Errands.h"
#include "World/Exploration.h"
#include "World/Factions.h"
#include "World/Family.h"
#include "World/Gaze.h"
#include "World/GodKingdom.h"
#include "World/GodWar.h"
#include "World/Governor.h"
#include "World/Holdings.h"
#include "World/Improving.h"
#include "World/Institutions.h"
#include "World/Loyalty.h"
#include "World/Memorials.h"
#include "World/Missionary.h"
#include "World/Modifiers.h"
#include "World/Monsters.h"
#include "World/Morale.h"
#include "World/MoveOrders.h"
#include "World/Network.h"
#include "World/Nyarlathotep.h"
#include "World/Offices.h"
#include "World/Oracles.h"
#include "World/OuterGods.h"
#include "World/Pacts.h"
#include "World/PersonaTags.h"
#include "World/Policies.h"
#include "World/ProductionQueue.h"
#include "World/Projects.h"
#include "World/ReasonPool.h"
#include "World/Relocation.h"
#include "World/ResourceTypes.h"
#include "World/Revenue.h"
#include "World/Romance.h"
#include "World/Rules.h"
#include "World/Sequence.h"
#include "World/Serenity.h"
#include "World/SkillResearch.h"
#include "World/SkillSlots.h"
#include "World/Stances.h"
#include "World/TradeRoutes.h"
#include "World/Ultimates.h"
#include "World/Wonders.h"
#include "World/WorldEvents.h"
#include "World/WorldMovement.h"
#include "World/WorldVision.h"
#include "World/YogAbilities.h"

// ---------------------------------------------------------------------------
// 回合钩子
// ---------------------------------------------------------------------------

/** 城市结算 ①~⑤：派工、住房、产出、生产队列、边界扩张；返回这座城今年的产出 */
FYields FXWWorld::ResolveCityWork(FCityHandle CityHandle, const FYieldTable& Table, const TSet<FPersonHandle>& Away)
{
	// ① 先给闲置市民派工，否则新长出来的人白站着
	TSet<int32> HomeWorkable;   // 哈斯塔的人能耕本国的山
	XWBuildingTiles::GetHomeWorkable(*this, CityHandle, HomeWorkable);
	XWCityYields::AutoAssignCitizens(CityHandle, Cities, Entities, GetMap(),
		GetGrid(), CityParams, Table, GrowthParams, &Districts, &Away, &HomeWorkable);

	// ② 住房：城市中心的基底 + 建筑 + 区域 + 改良设施。
	//    每回合重算而不是增量累加 —— 建筑会被拆（维护费还不起时），
	//       增量累加迟早对不上账。
	//
	// ⚠️ 区域、改良设施的住房漏算的话 AI 会为住房一个接一个地建纯住房区域、住房纹丝不动，一直铺到领土没有空地。
	if (FCity* CityData = Cities.Find(CityHandle))
	{
			// ⚠️ 宫殿的住房也在建筑那一份里 —— 别再单独加一次
			CityData->Housing = XWCityGrowth::ComputeCityHousing(*this, CityHandle);
	}

	// ③ 算产出（含区域相邻加成与建筑）
	const FYields CityYields = XWCityYields::ComputeCityYields(*this, CityHandle);

	// ⚠️ AI 下单必须在 ④ **之前**：
	//    刚建完一项的城市，这一回合就该接上下一项，
	//    否则每两项之间会白白空一回合。
	// 特色区域盖途径在城市循环前后各做一次，不在每座城里扫一遍全部区域

	// 造楼由城主排产（规则兜底），上楼内工作岗由规则兜底 `StaffSpecialists`（Rules.cpp）每年排。

	// ④ 生产队列（生产力只投给队首）
	const FProductionTickResult BuildResult =
		XWProduction::TickProduction(CityHandle, CityYields.Get(EYieldType::Production),
			Cities, Districts, GetMap(), GetGrid(), DistrictParams);

	for (const FProductionItem& Built : BuildResult.FinishedBuildings)   // 楼：新建或原地升级
	{
		if (XWBuildingTiles::CanBuild(*this, CityHandle, Built.TargetTile, Built.BuildingId) == EDistrictPlacementResult::Ok)
		{
			XWBuildingTiles::Build(*this, CityHandle, Built.TargetTile, Built.BuildingId);
		}
	}

	// 构筑神迹投满了：交回世界层落地（全世界唯一、撤别城在建的、扩边）——
	for (const FProductionItem& Wonder : BuildResult.FinishedWonders)
	{
		XW_TICK(XWWonder::OnProductionFinished(*this, CityHandle, Wonder));
	}

	// 完成的项记进「最近发生的事」（`TickProduction` 只拿 registry，把完成的带回来在这儿记）
	for (const FProductionTickResult::FInvestment& Note : BuildResult.Investments)
	{
		if (Note.bCompleted)
		{
			FWorldEvent Done;   // 最近发生的事
			Done.Kind = EWorldEventKind::Built;
			Done.City = CityHandle;
			Done.Id = Note.Id;
			Done.Count = Note.EnqueuedTurn;   // 哪回合排进队列的（静守神谕只算接下以后开工的）
			XW_TICK(XWEvents::Note(*this, MoveTemp(Done)));
		}
	}

	// ⑤ 边界扩张——放在增长**之前**：
	//    这一回合刚扩到的格子，下一回合才会被市民工作，
	//    所以先扩后长与先长后扩在数值上没有差别；
	//    但放在前面能保证「人口涨了却没地可种」时至少先多一格。
	if (XWBorders::TickBorderGrowth(*this, CityHandle,
		CityYields.Get(EYieldType::Culture)))
	{
		FWorldEvent Grew;   // 最近发生的事
		Grew.Kind = EWorldEventKind::BorderGrew;
		Grew.City = CityHandle;
		XW_TICK(XWEvents::Note(*this, MoveTemp(Grew)));
	}
	return CityYields;
}

/** 城市结算 ⑥：增长、饿肚子、人口变化记事 */
void FXWWorld::ResolveCityGrowth(FCityHandle CityHandle, const FYields& CityYields)
{
	// ⑥ 增长（可能诞生新的人，并从全局池取理性）：夫妻生孩子 → 亚当；一年多生，每位母亲一年最多一个
	FPersonHandle BirthFather, BirthMother;
	TArray<FPersonHandle> MothersThisYear;
	auto BearChild = [this, CityHandle, &BirthFather, &BirthMother, &MothersThisYear](FPerson& OutChild) -> bool
	{
		if (!XWFamily::PickParents(*this, CityHandle, BirthFather, BirthMother, &MothersThisYear)) { return false; }
		MothersThisYear.Add(BirthMother);
		XW_TICK(XWFamily::MakeChild(*this, BirthFather, BirthMother, GetRandom(EXWRandom::Birth), OutChild));
		return true;
	};

	// 亚当生一个人：没有能生的夫妻、亚当还在生时；出生池先用
	bool bAdamFromPool = false;
	FAppearance AdamAppearance;
	auto AdamBear = [this, CityHandle, &bAdamFromPool, &AdamAppearance](FPerson& Out) -> bool
	{
		return XWAdam::BearForCity(*this, CityHandle, Out, bAdamFromPool, AdamAppearance);
	};

	// 外部的增长修正 = **安宁度 × 忠诚度**
	//    安宁度那一半受开关管（关着时是 1.0），忠诚度那一半一直生效
	//       —— 但实测忠诚度都在 100（忠诚档），所以当下也是 1.0。
	float ExternalGrowth = 1.0f;
	if (SerenityParams.bEffectsEnabled)
	{
		ExternalGrowth *= GetSerenityEffect(XWSerenity::ComputeCityMorale(CityHandle, *this).Level).GrowthMultiplier;   // 民心分档
	}

	const int32 PopBefore = Cities.Find(CityHandle) ? Cities.Find(CityHandle)->GetPopulation() : 0;
	auto OnBorn = [this, CityHandle, &BirthFather, &BirthMother, &bAdamFromPool, &AdamAppearance](FPersonHandle Newborn, bool bAdamBorn)
	{
		if (FPerson* Born = Entities.FindPerson(Newborn)) { Born->BirthCity = CityHandle; }   // 出生的城
		if (bAdamBorn)   // 亚当生的：记亚当为父、对王信任忠诚小 +；出生池里的人带作者版外观
		{
			if (bAdamFromPool) { Appearances.Add(Newborn, AdamAppearance); }
			XW_TICK(XWAdam::OnBornForCity(*this, Newborn, CityHandle));
			const FPerson* Joined = Entities.FindPerson(Newborn);
			UE_LOG(LogXWCore, Log, TEXT("[XW.World] Adam bore %s into %s"), Joined ? *Joined->Name : TEXT("?"), Cities.Find(CityHandle) ? *Cities.Find(CityHandle)->Name : TEXT("?"));
		}
		else   // 孩子落地：记父母、继承信仰度、混外观
		{
			XW_TICK(XWFamily::OnChildBorn(*this, Newborn, BirthFather, BirthMother, GetRandom(EXWRandom::Birth)));
			const FPerson* Kid = Entities.FindPerson(Newborn);
			UE_LOG(LogXWCore, Log, TEXT("[XW.World] %s was born in %s"), Kid ? *Kid->Name : TEXT("?"), Cities.Find(CityHandle) ? *Cities.Find(CityHandle)->Name : TEXT("?"));
		}
		XWAdam::NoteCivPeople(*this, CityHandle);   // 这一国活人到了 N，亚当不再给它生
		XWEvents::Signal(*this, TEXT("Born"), Newborn);   // 碎片剧情；在记父母之后发（神注视读父母）
	};
	XWCityGrowth::TickCityGrowth(CityHandle, CityYields, Cities, Entities,
		ReasonPool, GetRandom(EXWRandom::Birth), GrowthParams,
		ExternalGrowth,
		XWModifiers::Get(*this, FModifierTarget::OfCity(CityHandle), TEXT("GrowthFoodPct")).Percent,   // 效果骨架：家宅 −10%、教义 · 新生
		0.0f,   // 长人后留粮（蛇巢粮仓 随神的特色删）
		BearChild, AdamBear, OnBorn);
	if (FCity* Hungry = Cities.Find(CityHandle); Hungry && Hungry->bStarving)   // 饿肚子
	{
		const FPersonHandle Victim = XWCityGrowth::PickStarveVictim(*this, CityHandle);
		if (!Victim.IsSet()) { Hungry->bStarving = false; }   // 只剩王：没人可饿死
		else if (!IsPlayerControlled(Hungry->Civilization))   // 犹格的城留着，等玩家选谁（挡回合的「饿肚子」）
		{
			Hungry->bStarving = false;
			const FPerson* Dying = Entities.FindPerson(Victim);
			UE_LOG(LogXWCore, Log, TEXT("[XW.World] %s ran out of food; %s starved"), *Hungry->Name, Dying ? *Dying->Name : TEXT("?"));
			KillPerson(Victim);
		}
	}
	if (const FCity* Grown = Cities.Find(CityHandle); Grown && Grown->GetPopulation() != PopBefore)
	{
		FWorldEvent Pop;   // 最近发生的事
		Pop.Kind = EWorldEventKind::PopulationChanged;
		Pop.City = CityHandle;
		Pop.Count = Grown->GetPopulation() - PopBefore;
		XW_TICK(XWEvents::Note(*this, MoveTemp(Pop)));
	}
}

/** 一年里第 2 轮起的交战 */
void FXWWorld::ResolveBattleRounds()
{
	// 一年打几轮：上一回合排好的第一轮打完，再接着打 `BattleRoundsPerYear` − 1 轮。
	//   每轮：收尾（没出手的空过）→ 按还在交战的人重排区域 → 交战的人攻击次数、移动力补满，城能再出手 → 规则兜底出手。
	//   回合的其余结算（持续效果、术式状态、倒下计时）仍一年一次
	for (int32 Round = 1; Round < FMath::Max(1, CombatParams.BattleRoundsPerYear); ++Round)
	{
		XW_TICK(XWBattle::FinishRound(*this));
		XW_TICK(XWBattle::BeginRound(*this));
		if (BattleZones.Num() == 0) { break; }
		for (const FBattleZone& Zone : BattleZones)
		{
			for (int32 I = 0; I < Zone.Order.Num(); ++I)
			{
				if (const FCityHandle C = Zone.CityAt(I); C.IsSet())
				{
					if (FCity* City = Cities.Find(C)) { City->LastShotTurn = INDEX_NONE; }
					continue;
				}
				if (FPerson* P = Entities.FindPerson(Zone.Order[I])) { P->AttacksLeft = CombatParams.AttacksPerTurn; P->MovementLeft = P->MaxMovement; }
			}
		}
		XW_TICK(XWBattle::BeginRound(*this));   // 补满以后重排一次：城能出手了要排进队列
		XW_TICK(XWRules::ContinueBattles(*this));
	}
}

/** 战斗结算、术式状态、神与序列、灾害、外神与神战 */
void FXWWorld::ResolveCombatAndGods()
{
	// 这一轮各战斗区域里没轮到的人走完（没轮到的人空过），再结算战斗
	XW_TICK(XWBattle::FinishRound(*this));
	XW_TICK(XWCombat::TickCombat(*this));
	XW_TICK(XWGodKingdom::SyncAll(*this));   // 神国：准神交战掉的神性从国库扣、再对齐国库
	XW_TICK(XWCombat::TickPeriodic(*this));   // 持续效果跳一次：动摇掉神性、休整回兵
	XW_TICK(XWCombat::DispatchRoundEnd(*this));   // 回合结束：交战中的人身上监听它的触发器跑（雪刃近身）
	XW_TICK(XWCombat::ExpireDisengaged(*this));   // 维持到脱离交战的效果：脱离了就移除
	XW_TICK(Effects.TickRounds());   // 术式状态过一个世界回合
	XW_TICK(XWMonsters::TickNests(*this));   // 巢穴：开局 / 定期刷、补斥候、袭击放怪
	XW_TICK(XWSequence::TickServe(*this));   // 侍奉：圣地的专家对主信的神 +1（司祭的晋升条件）
	XW_TICK(XWBuildingPosts::TickTurn(*this));   // 建筑岗位：在岗的人加熟练、静修（拜师在入门）
	XW_TICK(XWSequence::TickCondense(*this));   // 凝聚：人的神性上限慢慢往上提，花他那座城的库里的神性
	XW_TICK(XWDivinityFlow::TickGods(*this));   // 神自己恢复神性、信徒供奉；神性 0 的陨落
	XW_TICK(XWGaze::TickTurn(*this));   // 神注视：按神所爱的原始欲望积累注视度、到线就注视
	XW_TICK(XWSequence::TickGodPick(*this));   // 神挑：旧日挑本途径注视最深的天使，被挑中的结了果实、带够叶子就容纳成准神
	XW_TICK(XWMissionary::TickPreaching(*this));   // 传教进度 +1、满了判定（在战斗之后，这回合进入战斗的会被打断）
	XW_TICK(XWCityDefense::TickSieges(*this));   // 城里的人脱战了、城还在手里 → 守住了城

	XW_TICK(XWSequence::TickMythicForms(*this));   // 准神神话形态烧理性
	XW_TICK(XWDisasters::TickTurn(*this));   // 灾害：洪水、旱灾、火山、地震、火灾的判定（回合 ② 全体结算）

	// 外神：外层开口后排队落地，在地上的（含降临的旧日）每年祸害周围的城
	XW_TICK(XWOuterGods::TickArrivals(*this));
	XW_TICK(XWOuterGods::TickHarm(*this));
	XW_TICK(XWUltimates::TickYear(*this));   // 大招：去年的神话形态关掉、别国准神照性格判要不要放
	XW_TICK(XWGodKingdom::SyncAll(*this));   // 神国：进神战前对齐国库
	XW_TICK(XWGodWar::TickYear(*this));   // 神战：结算每一场、别国照规则兜底组队
	XW_TICK(XWGodKingdom::SyncAll(*this));   // 神国：神战里神挨的打从国库扣
}

/** 每年结算（关系网络卡「模块分工」）：人际、立场、民心、盟约、情爱、官职、派系、年账、奏章、神谕 */
void FXWWorld::ResolveYear()
{
	XW_TICK(XWBonds::TickYearTogether(*this));   // 人际：相处、爱慕
	XW_TICK(XWLoyalty::TickYearPressure(*this));   // 倒戈：驻军压服（畏惧在立场算忠诚之前写进去）
	XW_TICK(XWAuthority::TickYear(*this));   // 名分：本国人对王的尊敬或轻蔑（同样在立场算忠诚之前）
	XW_TICK(XWMissionary::TickKinFaith(*this));   // 人传人：同城、同族群里在乎的人的信仰（立场的年度结算之前）
	XW_TICK(XWDivineState::TickYearSameFront(*this));   // 同一阵线：主信古神的人对犹格文明认同 +
	XW_TICK(XWStances::TickYear(*this));   // 立场：信仰、认同、忠诚的漂移
	XW_TICK(XWSerenity::TickYear(*this));   // 民心：设施来源给市民喜悦、民心档对认同的加减
	XW_TICK(XWLoyalty::TickYearJudge(*this));   // 倒戈：邻国吸引、本国照料写进认同，再抵抗、投票、倒戈、散伙
	XW_TICK(XWNetwork::TickFade(*this));   // 关系网络：淡忘（所有种类）
	XW_TICK(XWNetwork::TrimAcquaintances(*this));   // 熟人圈：每人约 50 个活人，超出的清最淡的
	XW_TICK(XWGaze::RefreshBoons(*this));   // 神注视：注视度回落了的收回恩赐
	XW_TICK(XWGaze::TickGifts(*this));   // 神的恩赐：被注视的人神性上限 +
	XW_TICK(XWPacts::TickYear(*this));   // 盟约：朝贡、藩属的人心与独立、借贷还款、被威胁的王找盟友
	XW_TICK(XWCaptives::TickYear(*this));   // 囚：原国关系值、规则兜底招降
	XW_TICK(XWRomance::TickYear(*this));   // 情爱：恋人同伴的年数、仰慕、情欲、结义、被冷落、嫉妒、殉情、禁忌之恋、收养（身份线之前：挚爱读恋人的年数）
	XW_TICK(XWBonds::TickYearBonds(*this));   // 人际：身份线
	XW_TICK(XWFamily::TickYear(*this));   // 家族：配对、离婚（身份线之后：今年刚成的恋人今年就能配）
	XW_TICK(XWBuildingPosts::TickYear(*this));   // 建筑岗位：朝见、方尖碑信仰场所
	XW_TICK(XWOffices::TickYear(*this));   // 官职：告老、补缺
	XW_TICK(XWInstitutions::TickYear(*this));   // 机构每年办事：审计院巡察……
	XW_TICK(XWFactions::TickYear(*this));   // 派系：谁入、头领、空了的散（职位之后）
	XW_TICK(XWLoyalty::TickYearPacify(*this));   // 攻下的城：怀柔、教化在管的结算
	XW_TICK(XWRevenue::TickYear(*this));   // 上交：档的人心、年账翻页并发「年账」（奏章之前，年终奏报读它）
	XW_TICK(XWGodKingdom::SyncAll(*this, true));   // 神国：年账之后对齐国库、国库回正的扶起来、灭国的陨落
	XW_TICK(XWMemorials::TickYear(*this));   // 奏章：年终奏报、请安、弹劾、告老、请愿、情爱（年头别的结算之后）
	XW_TICK(XWOracles::TickYear(*this));   // 神谕：犹格对主角的不满回落、满了反噬
}

/** 神的状态、屏障与世界尽头、亚当、奈亚、解封、众神时代 */
void FXWWorld::ResolveGodsAndEndings()
{
	// ⚠️ 犹格的理性 = 池子余额 —— **必须在状态推进之前**：
	//    下一行神的状态推进读理性对理智线，犹格的理性就是这一栏。
	//    人生出来 / 死掉都会动池子，所以这一栏**每回合都在变**。
	XW_TICK(XWReason::SyncPlayerGodReason(*this));

	// 神的状态推进—— 旧日 → 有限理性 → 古神，
	//    而**特质在成为古神那一刻分化出来**。
	XW_TICK(XWDivineState::TickGodStates(*this));

	// 屏障——
	//    紧跟在神的状态推进**之后**：首位古神就是在上一行诞生的。
	//    措辞是**撤去**不是破碎 —— 犹格的主动决策，堵不如疏。
	XW_TICK(XWOuterGods::TickBarrier(*this));
	XW_TICK(XWOuterGods::TickEndings(*this));   // 世界尽头：犹格失智、阿撒托斯苏醒
	XW_TICK(XWStoryEngine::OnWorldEnd(*this));   // 世界尽头的三种结局也拼本朝史（终结莎布在前面神战结算里定）
	XW_TICK(XWAdam::TickYear(*this));   // 亚当在囚：往主角个人账透神性
	XW_TICK(XWNyarlathotep::TickYear(*this));   // 奈亚附身：到年份挑一个关系紧张的国的王附几年，他的国对那一国记大怨
	XW_TICK(XWYogAbilities::TickUnseal(*this));   // 主角的禁制：别国出了准神、亚当已救出就解开
	XW_TICK(XWEra::TickGods(*this));   // 众神时代：同时活着的准神凑够就进（在解封之后，解封那一年就进）
}

/** ⑥ 国库与各项每回合的账：上交、规划、改良、差事、敕令、对话、国策、派系、奏章、主角的能力 */
void FXWWorld::ResolveTreasuryAndCourt()
{
	// ⑥ 国库累积与维护费 —— 金币/信仰/科技/文化/神性是文明级的，
	//    食物与生产力是城市级的，不进国库。
	XW_TICK(XWHoldings::TickTreasuries(*this));
	XW_TICK(XWRevenue::TickTurn(*this));   // 减免倒数、规则兜底的王给负了的城拨款
	XW_TICK(XWCityPlans::TickTurn(*this));   // 建城规划：建好的拿掉、排空了发事件（营建献策）
	XW_TICK(XWImprove::TickTileWorks(*this));   // 修改良、砍伐的人离开那一格就放弃
	XW_TICK(XWErrands::TickTurn(*this));   // 差事往前推一截：进度、败露、到期（回合卡「各文明结算」）
	XW_TICK(XWRomance::TickTurn(*this));   // 美人计派去的人弄假成真
	XW_TICK(XWRules::TickJobErrands(*this));   // 传教、出征的差事跟外派工作对一遍
	XW_TICK(XWEdicts::TickTurn(*this));   // 敕令：许诺到期、谋划判定、年号
	XW_TICK(XWDialogue::TickTurn(*this));   // 对话：这回合开的关掉，还在等回答的照规则那一档
	XW_TICK(XWPolicies::TickTurn(*this));   // 国策：分阶段推的那一条重算票、换政体作废
	XW_TICK(XWFactions::TickTurn(*this));   // 派系：攒不满、递联名上书、反扑到期
	XW_TICK(XWRules::TickDelegatedRescripts(*this));   // 代批的人批他那几组奏章
	XW_TICK(XWMemorials::TickTurn(*this));   // 奏章：外交来书、留中失望、过期、学者献策
	XW_TICK(XWYogAbilities::TickTurn(*this));   // 犹格·索托斯的能力：这一回合的面板、预兆、亲临清掉
}

void FXWWorld::OnCivilizationResolution(int32 Turn, ETurnPhase Phase)
{
	const FYieldTable& Table = FYieldTable::GetPlaceholder();

	// --- 决策记录 ----------------------------------------
	//
	//   先丢掉过期的（留最近 N 回合），
	//      再摆目标层与战略层 —— ⏳ 战略层现在是占位。
	//
	//   战术层（建造）在下面的城市循环里记。

	// 顺序确定：按注册表槽位遍历，不按哈希 —— 保证模拟可复现
	TArray<FCityHandle> AllCities;
	Cities.GetAllCities(AllCities);

	TSet<FPersonHandle> Away;   // 在办历练的人不耕地
	XW_TICK(XWErrands::GetOccupied(*this, Away));
	XW_TICK(XWOffices::GetSeated(*this, Away));   // 当官的人不耕地
	for (FCityHandle CityHandle : AllCities)
	{
		XW_DIAG_SCOPE("Cities: each city");   // 长跑的分阶段计时
		const FYields CityYields = ResolveCityWork(CityHandle, Table, Away);
		ResolveCityGrowth(CityHandle, CityYields);
	}

	ResolveBattleRounds();

	ResolveCombatAndGods();

	// 年龄与寿命：长岁、老死。放在文明的生与灭之前：老死空了的文明这回合就解散
	XW_TICK(XWEntry::TickYear(*this));   // 入门：去年满 12 岁、今年刚开始工作的人拜师（在长岁之前）
	XW_TICK(XWAging::Tick(*this));
	XW_TICK(XWPersonaTags::TickYear(*this));   // 角色词条：满 12 岁的抽出身与随机、后天的到了就得（长岁之后）
	if (XWAging::IsNewYear(*this))   // 每年结算的唯一入口（关系网络卡「模块分工」）；放在衰老之后，老死的人已经送走
	{
		ResolveYear();
	}

	// 文明的生与灭：放在外神逼近**之后**，这一回合刚降临的神有可能立刻被信奉。
	//    「文明灭亡 → 神无主 → **诞生新文明重新信仰它**」那条循环的**最后一段**；断了不报错。
	XW_TICK(XWCivBirth::TickCivilizationBirth(*this));

	// 改良：派人去修是一桩差事，在下面国库之后、差事推进之前查修的人还在不在那一格

	// 捡地上的道具在下面 `XWEquip::TickPickup`。

	// 贸易路线：商人走路、停留产出、踩出道路、渗透、回家
	if (bAITradePlanning && !AIParams.bRuleAI)   // 规则兜底开着时由城主下令开商路
	{
		XW_TICK(XWTrade::TickTradePlanning(*this));
	}
	XW_TICK(XWTrade::TickTradeRoutes(*this));

	// 补城主（不补的话城主死了就一直空着）。放在忠诚度之前：忠诚度要读城主。
	XW_TICK(XWGovernor::TickSuccession(*this));
	XW_TICK(XWInstitutions::TickTurn(*this));   // 机构：星亮了衙门建成、立机构，新旧交替
	XW_TICK(XWOffices::TickTurn(*this));   // 城主的职位对上：长老补职位、禅让制君王派武将谋臣
	XW_TICK(XWLoyalty::TickTurnPacify(*this));   // 攻下的城：AI 按城主性格下令怀柔 / 镇压 / 教化

	// 区域项目：祭祀换神性、有结果型项目走一回合（祭坛专家的皈依在传教里算）
	XW_TICK(XWProject::TickProjects(*this));
	XW_TICK(XWSkillResearch::TickCopies(*this));   // 图纸抄本：进了没有这张图纸的国就用掉（项目之后：这回合抄出来的、上一回合买进来的都算）
	XW_TICK(XWCommerce::TickTurn(*this));   // 供需系数年头回落；到了回合开拍卖会（规则兜底这回合开头出的价算数）

	// 术式槽：升了初阶、换了文明、表里删了的术式统一卸下
	XW_TICK(XWSkillSlots::TickValidate(*this));
	XW_TICK(XWAptitude::TickTurn(*this));   // 穿着装备的人重算加值（途径变了主属性打折跟着变）

	// 地上的东西（死者掉的装备等）：有文明的人站上去就捡，传回他文明最近的城
	XW_TICK(XWEquip::TickPickup(*this));
	XW_TICK(XWResources::TickGroundLoot(*this));   // 地上的资源堆

	// 探索：开局放探索点、走近发现、落叶之地探查与再落、各队的章节
	XW_TICK(XWExploration::TickTurn(*this));

	// 外交：议和提议过期、停战期到点回和平、厌战涨落
	XW_TICK(XWDiplomacy::TickDiplomacy(*this));
	XW_TICK(XWPacts::TickTurn(*this));   // 盟约：施压三段、召集到期、议和条款跟着提议
	XW_TICK(XWMorale::TickTurn(*this));   // 心气：崩溃到期、战斗加的恐惧退一截、振奋到期
	XW_TICK(XWCaptives::TickTurn(*this));   // 城破处置（规则兜底挑劫掠、屠城）、逃犯往国境外走
	XW_TICK(XWAssassins::TickTurn(*this));   // 刺客走向目标、到了动手（在差事推进之前）

	ResolveGodsAndEndings();

	ResolveTreasuryAndCourt();

	// ⑦ 理性不每回合恢复：理性是**盒子**，出生时一次性划走，中间不增不减；
	//    池子干了的时候，**后来出生的人盒子就小**（见 `XWReason::DrawCapacityFromPool`）。
}

void XWModifiers::RefreshAttributeBonuses(FXWWorld& World)
{
	TArray<FPersonHandle> People;
	World.GetEntities().GetAllPeople(People);
	for (FPersonHandle H : People)
	{
		FPerson* P = World.GetEntities().FindPerson(H);
		if (!P) { continue; }
		for (int32 A = 0; A < static_cast<int32>(EAttribute::Num); ++A)
		{
			P->ModifierAttrBonus[A] = P->IsMonster() ? 0.0f
				: XWModifiers::Apply(World, FModifierTarget::OfPerson(H), FName(*(FString(TEXT("Attr.")) + GetAttributeId(static_cast<EAttribute>(A)))), 0.0f);
		}
	}
}

void FXWWorld::OnTurnBegin(int32 Turn, ETurnPhase Phase)
{
	ReseedRandom(Turn);   // 每条随机流按「世界种子 + 用途 + 回合」重新播种：上一回合谁多掷少掷，影响不到这一回合
	XW_TICK(XWModifiers::RefreshAttributeBonuses(*this));   // 效果骨架给的四维加值：一回合定一次
	PendingBargains.Reset();   // 讨价还价只在开条件的那一回合有效

	XW_TICK(XWEvents::Prune(*this, AIParams.EventKeepTurns));   // 最近发生的事只留几回合

	// 平地疾行（星位图「造车」）：哪些文明会，先查一遍
	TSet<FCivilizationHandle> FlatlandDashCivs;
	Entities.ForEachCivilization(
		[this, &FlatlandDashCivs](FCivilizationHandle Handle, const FCivilization& Civ)
		{
			if (XWProgress::IsUnlocked(EUnlockType::Other, TEXT("FlatlandDash"), Civ.Progress, GetTrees()))
			{
				FlatlandDashCivs.Add(Handle);
			}
		});

	// 恢复所有人的移动力
	Entities.ForEachPersonMutable(
		[this, &FlatlandDashCivs](FPersonHandle Handle, FPerson& Person)
		{
			// 移动力上限按序列与有效敏捷重算；怪物、亚当（不能动）保持原样
			if (!Person.IsMonster() && !XWAdam::IsImmobile(*this, Handle)) { Person.MaxMovement = XWMovement::ComputeMaxMovement(*this, Person); }   // 在囚的亚当、看护者不动

			// 平时一年 4 ~ 20 格、交战里按战斗移动力；都加效果骨架 `Movement`
			Person.MovementLeft = XWMovement::GetTurnMovement(*this, Handle);
			Person.AttacksLeft = CombatParams.AttacksPerTurn;

			if (!Person.IsOnMap() || Person.Rank >= ESequenceRank::Angel) { return; }   // 城里的人、飞行的不管
			const FTile& Tile = GetMap().GetTile(Person.TileIndex);
			// 在海上畅行无阻（航海）
			if (Tile.IsWater()) { return; }

			// 站在平地（起伏分类，不看真实坡度）、脚下没有树林 / 雨林 → 本回合 +1。
			//    沼泽算平地（规则原文只排除树林、雨林、丘陵）
			if (Tile.Elevation == EElevationType::Flat
				&& Tile.Feature != EFeatureType::Forest && Tile.Feature != EFeatureType::Rainforest
				&& FlatlandDashCivs.Contains(Person.Civilization))
			{
				Person.MovementLeft += 1.0f;
			}
		});

	XW_TICK(XWExploration::HoldLost(*this));   // 落叶之地迷了路的：这一年回不了城

	// 重置之后分战斗区域、排出手队列：玩家在「回合开始」之后、结算之前行动（`RunTurns` 停在下一回合的回合开始）
	XW_TICK(XWDomains::BeginRound(*this));   // 领域：到回合数的收起、常驻效果按站位重算
	XW_TICK(XWCombat::DispatchRoundBegin(*this));   // 每回合开始的触发器跑
	XW_TICK(XWBattle::BeginRound(*this));

	// 回合开始统一刷新一次视野。
	// 移动时也会即时刷新，这里是兜底 —— 地形被改变、有人死亡等
	// 不经过移动接口的变化，靠这一次收拢。
	XWVision::RefreshAllKnowledge(*this);

	// 「前往」的人接着走：移动力已重置、视野已刷新，在规则之前（玩家下令的那个时间点）
	XW_TICK(XWMoveOrders::TickGoals(*this));
	XW_TICK(XWRelocation::TickTurn(*this));
	XW_TICK(XWAbyss::TickAdrift(*this));   // 漂流：被吞舟渊卷到海上的人往陆地漂、挨到了上岸   // 搬家：路上的人到了进城；新的一年住不下、没活干的人搬去本国有空的城（同样在规则之前）
	XW_TICK(XWMorale::FollowLeaders(*this));   // 小队的队员跟到队长身边

	XW_TICK(XWBuildingPosts::RefreshPostSlots(*this));   // 效果给的额外工作位：派工之前按今年的国策、星刷新

	// 规则兜底：和玩家行动同一个窗口——移动力重置、交战排好、视野刷新之后，结算之前。
	// 开着大模型时先停在这里，等大模型下完令由表现层调 `RunHeldRules` 补跑
	if (bHoldRuleAI) { bRuleAIPending = true; }
	else
	{
		XW_TICK(XWRules::RunTurn(*this));
		XW_TICK(XWStoryEngine::Resolve(*this, /*bTurnStart*/ true));   // 碎片剧情：规则兜底跑完那一刻结算
	}
}
