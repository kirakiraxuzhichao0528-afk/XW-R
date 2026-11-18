// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Core/XWRandom.h"
#include "Entity/ExperienceTypes.h"
#include "Entity/AuthoredCharacter.h"   // ⭐ 出生池
#include "Entity/CityRegistry.h"
#include "World/Chronicle.h"
#include "World/ProductionLedger.h"
#include "Entity/DistrictRegistry.h"
#include "Entity/EntityRegistry.h"
#include "MapGen/WorldMapBuilder.h"
#include "Movement/HexPathfinder.h"
#include "Movement/MapOccupancy.h"
#include "Turn/TurnManager.h"
#include "Vision/CivilizationKnowledge.h"
#include "World/Missionary.h"
#include "World/Monsters.h"
#include "World/CityBorders.h"
#include "World/BattleEffects.h"
#include "World/BattleZones.h"
#include "World/CityGrowth.h"
#include "World/CityYields.h"
#include "Progress/CivilizationProgress.h"
#include "World/RegimeTypes.h"
#include "Progress/ProgressTree.h"
#include "World/AppeasementRoll.h"
#include "World/UnitActions.h"
#include "World/Improving.h"
#include "Entity/GodRegistry.h"
#include "World/Loyalty.h"
#include "World/Obedience.h"
#include "World/DivineState.h"
#include "World/Pantheon.h"
#include "World/Serenity.h"
#include "World/TradeRoutes.h"
#include "World/OuterGods.h"
#include "World/CombatStats.h"
#include "World/Combat.h"
#include "World/Items.h"
#include "World/Exploration.h"
#include "World/Wonders.h"
#include "World/ProjectTypes.h"
#include "World/SkillResearch.h"
#include "World/SkillSlots.h"
#include "World/Crafting.h"
#include "World/EquipmentTypes.h"
#include "World/CivilizationBirth.h"
#include "World/DivinityFlow.h"
#include "World/AIUtility.h"
#include "World/Sequence.h"
#include "World/ResourceTypes.h"   // FGroundLoot
#include "World/Oracles.h"
#include "World/Diplomacy.h"
#include "World/Network.h"
#include "World/Era.h"
#include "World/Authority.h"
#include "World/YogAbilities.h"
#include "World/Adam.h"
#include "World/Nyarlathotep.h"
#include "World/GodWar.h"
#include "World/Ultimates.h"
#include "World/Edicts.h"
#include "World/Memorials.h"
#include "World/Factions.h"
#include "World/CourtDay.h"
#include "World/Revenue.h"
#include "World/Commerce.h"
#include "World/Aptitude.h"
#include "World/CityPlans.h"
#include "World/Disasters.h"
#include "World/Pacts.h"
#include "World/Morale.h"
#include "World/Captives.h"
#include "World/Commands.h"
#include "World/WorldEvents.h"
#include "World/Rules.h"
#include "World/Observation.h"
#include "World/ProductionQueue.h"
#include "Entity/AppearanceTypes.h"
#include "World/ReasonPool.h"
#include "World/Holdings.h"
#include "World/Errands.h"
#include "World/Documents.h"
#include "World/Dialogue.h"
#include "World/Dossier.h"
#include "World/Experience.h"
#include "World/Aging.h"
#include "World/YogStart.h"
#include "Story/StoryEngine.h"

class FMapGenContext;

/** 出城 / 进城的结果（2026-09-26） */
enum class ECityPassResult : uint8
{
	Ok = 0,
	NoPerson,          // 人不存在
	Incapacitated,     // 重伤走不了（出城）
	NotInCity,         // 不在任何城里（出城）
	NotOnMap,          // 不在地图上（进城）
	NotAtOwnCity,      // 没站在自家文明的城周围一格（进城）
	CenterFull,        // 城周围一格都站不了（出城；名字沿用旧的「市中心满了」）
	BadTile,           // 指定的出城格不在城周围一格或站不了（出城）

	Num
};

XWCORE_API const TCHAR* GetCityPassResultName(ECityPassResult Result);

/**
 * ⭐ 一回合里三棵树的进展。给面板与测试看。
 *
 * ⚠️ 存在的理由与外泄总账相同：**可观测性**。
 *    "这回合研完了什么、谁的时代变了"若只能靠翻每个文明的状态去猜，
 *    长跑里就永远看不出树到底在不在动。
 */
struct FResearchTurnReport
{
	/** 本回合研完的节点 */
	TArray<FName> Completed;

	// 新达成的灵感 L2a-4 起在世界事件发生时当场记（`XWBoost`），这里不再另列

	void Reset()
	{
		Completed.Reset();
	}
};

/**
 * ============================================================================
 * FXWWorld —— 一局游戏的世界状态
 * ============================================================================
 *
 * 把地图、实体、回合、占位索引、认知系统绑在一起，并提供跨系统的高层操作。
 *
 * 【为什么需要这一层】
 *   "移动一个人"这件事要同时改四处：人的位置、占位索引、移动力、以及重算视野。
 *   若让调用方自己按顺序做这四件事，迟早会漏一处 ——
 *   而漏掉占位索引或视野刷新，症状是"AI 看到了不该看到的"或"控制区失效"，
 *   都极难追查。
 *
 *   所以跨系统的操作一律收在这里，各子系统只管自己那摊。
 *
 * 【AI 与表现层的分界】
 *   ⚠️⚠️ **感知归认知，执行归真相**（2026-09-10 定，见 GetBelievedMapOf）：
 *
 *     感知类判断（那边有没有资源、那块地能不能建城）→ `GetBelievedMapOf(Civ)`
 *     自家领土上的事实结算（改良建好没、相邻加成多少）→ `GetMap()`
 *
 *   ⭐ 这条纪律 M1.4 就写下了，但 M8 建 AI 时没接上 ——
 *      认知系统每回合照常刷新、测试照常全绿，而 AI 一次都没读过它。
 *      2026-09-10 已把两处越权改回来。
 * ============================================================================
 */
class XWCORE_API FXWWorld
{
public:
	FXWWorld();

	/**
	 * 用地图生成的结果开一局。
	 *
	 * @param PeoplePerCivilization 每个文明在起始点附近放几个人（M1 用来验证移动与视野）
	 */
	void InitializeFromGeneration(const FMapGenContext& Context,
		int32 PeoplePerCivilization = 3);

	/**
	 * ⭐⭐ **真开局**（M6.6-R4，2026-09-05 用户定）。
	 *
	 * > 用户原话：「开局什么都没有，开局之后才开始有人类活动……
	 * >   第一个外神来到，才会开始（形成文明和建城）」
	 * > 「**亚当开局在地球上，第一批人类都是亚当生的**」
	 *
	 * ```
	 * 回合 0   地球上  ⭐ 犹格 + ⭐⭐ 亚当（第一位准神，黑山羊特质）
	 *                  ⚠️ 没有人类、没有文明、没有城
	 *          宇宙    ⭐ 所有神都在场外，正一位位靠近
	 *          屏障    立着
	 * ```
	 *
	 * ⚠️⚠️ 与 `InitializeFromGeneration` 的关系：**那个入口原样保留**。
	 *    ⭐ 它是测试与调试用的"直开局"（一上来就有文明、有人、有神）——
	 *       ⚠️ 159 条测试里一大批依赖它，把它改掉会搅出一片
	 *          与本次改动毫无关系的红。
	 */
	void InitializeNewGame(const FMapGenContext& Context);

	/**
	 * ⭐⭐ **亚当** —— 第一位准神（黑山羊特质），⚠️ 玩家是第二位。
	 *
	 * ⭐ 他的作用是**生人**：世界观文档 四「亚当通过自我交合，
	 *    将理性再度分化，诞生了人类」。
	 *
	 * ⚠️ 只有真开局才有；⏳ 直开局里是空句柄。
	 */
	FPersonHandle Adam;

	// ⭐ 出生池与游标 —— ⚠️ 游标只增不减，"用过的不再用"
	TArray<FAuthoredCharacter> BirthPool;
	int32 BirthPoolCursor = 0;


	/** ⚠️ 池子耗尽的那一行日志只打一次 —— ⭐ 每回合刷屏没有意义 */
	bool bBirthPoolExhaustedLogged = false;

	bool IsValid() const { return GenResult.IsValid(); }
	void Reset();

	// --- 各子系统 -----------------------------------------------------

	/** ⚠️ 真实地图。AI 不该读这个，见类注释 */
	const FWorldMap& GetMap() const { return GenResult.Map; }
	FWorldMap& GetMapMutable() { return GenResult.Map; }

	const FHexGrid& GetGrid() const { return GenResult.Map.GetGrid(); }
	const FWorldGenResult& GetGenResult() const { return GenResult; }
	/** 场景测试放神迹、给神迹配术式用（玩家介入 B-g） */
	FWorldGenResult& GetGenResultMutable() { return GenResult; }

	FEntityRegistry& GetEntities() { return Entities; }
	const FEntityRegistry& GetEntities() const { return Entities; }

	FCityRegistry& GetCities() { return Cities; }
	const FCityRegistry& GetCities() const { return Cities; }

	/**
	 * ⭐⭐ 神的注册表（M6.1）。
	 *
	 * ⚠️ 神是**一等实体**（L1-0）—— 文明灭亡后神还在，只是变成无主。
	 */
	FGodRegistry& GetGods() { return Gods; }
	const FGodRegistry& GetGods() const { return Gods; }

	/**
	 * ⭐⭐ 这个人的移动参数 —— ⚠️ **天使会飞**（M6.5）。
	 *
	 * ```
	 * Rank >= Angel  →  bFlying：无视地形消耗 + 能跨水域（用户定：丙）
	 * ```
	 *
	 * ⚠️⚠️ **凡是给某个人算路的地方都要走这个函数**，别直接用 `MovementParams` ——
	 *    ⭐ 直接用的话，天使会按凡人的规则走：飞行标记摆在那儿**从来不生效**，
	 *       而且**不报错**（第十个休眠件就是这么来的）。
	 */
	FMovementCostParams GetMovementParamsFor(FPersonHandle Person) const;

	/** 世界的移动参数，路按现在的世界时代（内容审核第 9 批：路随时代升级，全世界的路一起升） */
	FMovementCostParams GetBaseMovementParams() const;

	/** ⭐ 某个文明信的是哪位神。⚠️ 可能没有 —— 那是合法状态（文明比神多） */
	FGodHandle FindGodOf(FCivilizationHandle Civilization) const;

	/**
	 * ⭐⭐ 这个人**实际**走的是哪条途径（M6.3-1）。
	 *
	 * ```
	 * 有单独指派  →  用指派的（⏳ 只有玩家能指派，M9）
	 * 没有指派    →  ⭐ 跟着他的文明所信之神走 —— 这是**常态**
	 * ```
	 *
	 * > 用户 2026-09-04：「正常文明的途径只有一条。」
	 *
	 * ⚠️⚠️ **要问途径就用这个函数，别去读 `FPerson::AssignedPathway`** ——
	 *    ⭐ 那个字段绝大多数时候是空的，直接读会把几乎所有人读成"没有途径"，
	 *       而且**不会报错**：技能学不上、半疯判不出来，看起来只是"没触发"。
	 *
	 * ⭐ 之所以做成推导而不是出生时写死：文明改信别的神时，
	 *    所有人的途径**自动跟着变** —— ⚠️ 一行同步代码都不用写，
	 *    也就没有"忘了同步"这种 bug。
	 *
	 * @return 途径 id；⚠️ 无主文明的人返回 `NAME_None`（合法状态）
	 */
	FName GetPathwayOf(FPersonHandle Person) const;

	/**
	 * ⭐⭐ 反向：把一个人身上的神性**还给神**（M6.2-3）。
	 *
	 *   神性回到神 → 神的 `Divinity` 上升 → ⚠️ 清醒度**下降**（可能跌下古神）。
	 *
	 * ⚠️⚠️ **这根管子必须是双向的。**
	 *    ⭐ L5-3 记的三个事件雏形（归还理性 / 吞噬神性同归于尽 / 索取神性）
	 *       全都走反向；只写正向的话，那三个事件**永远做不出来**，
	 *       而且是"代码全绿、只是做不出来"的那种堵死。
	 *
	 * @return 实际还回去多少
	 */
	float ReturnDivinityToGod(FPersonHandle Person, FGodHandle God, float Amount);

	FDistrictRegistry& GetDistricts() { return Districts; }
	const FDistrictRegistry& GetDistricts() const { return Districts; }

	/**
	 * ⭐ 三棵树的内容表。
	 *
	 * ⚠️ 有这个访问器，是因为 XWWorld / BuildPlanner / 面板 一度各自
	 *    直接调 GetPlaceholderTrees()。换成真内容表时那要改三处 ——
	 *    而漏掉一处的症状是"有的地方认得这个科技，有的地方不认得"。
	 */
	const FProgressTreeSet& GetTrees() const { return XWProgress::GetPlaceholderTrees(); }

	// --- ⭐ 采集冷却（M5.1）------------------------------------------
	//
	// ⚠️ 用稀疏 TMap 而不是每格一个 int：
	//    几千格里同时在冷却的通常只有个位数，铺满一个数组纯属浪费。
	// ⚠️ 这是**游戏状态**，要进存档 —— 不是派生数据。

	/** 每回合减一。⚠️ 归零的要**从表里删掉**，否则这张表只会越长越大 */
	/**
	 * ⭐⭐ 地块变了 → 把**它和它的邻居**的魅力度标脏（M5.4）。
	 *
	 * ⚠️ 要标邻居，是因为魅力度算的是"周围有什么" ——
	 *    只标自己的话，建一座矿山不会让**周围**变难看，
	 *    而那恰恰是这条规则的全部意义。
	 */
	/**
	 * ⭐⭐ 开局造出这一局的神谱（M6.1）。
	 * ⚠️ 要在文明都建好之后调 —— 神与文明的绑定是双向的。
	 */
	/**
	 * 造亚当（2.0 落地 B1-8）：黑山羊途径的准神，囚在理性之树投影正中那一格（`XWAdam::FindTreeRootTile`），移动力 0；
	 * 两位看护者守在边上（`XWAdam::SeedGuardians`）。真开局调一次；场景用 `{"Do":"SpawnAdam"}`。已经有亚当就不再造
	 */
	void SpawnAdam();

	// -----------------------------------------------------------------
	// ⭐⭐ 出生池 —— 亚当先把工坊里做好的那批人生出来（S5，2026-09-20）
	// -----------------------------------------------------------------
	//
	//   ⭐ 用户设定：先在工坊做好 300 个角色，亚当生的就是他们；
	//      这批用完之后**回退到随机生成**（用户 2026-09-20 定）。
	//
	//   ⚠️⚠️ 池子由 **`XW` 层灌进来** —— ⭐ `XWCore` 不依赖 `Json` 模块，
	//      读 `Saved/XW/Characters.json` 这件事只能在表现层做（旧 H-13）。
	//      ⚠️ 所以这里只有"收下一份名单"，没有"去哪儿读名单"。

	/**
	 * ⭐⭐ 亚当的名字 —— **只此一处**。
	 *
	 * ⚠️⚠️ 它同时被三个地方用：开局造亚当、从出生池里把他挑出来、
	 *    以及名字表的排除断言。⭐ 写成三个字面量的话，
	 *    改了一处忘了另一处**不会报错** —— 只会表现为"世界上有两个亚当"。
	 */
	static constexpr const TCHAR* AdamNameKey = TEXT("Name.Adam");   // 文字表的键（Content.csv）；名字表那边写的是同一个键

	/** ⭐ 灌入出生池。⚠️ 会**清空**原有的池子与游标 */
	void SetBirthPool(TArray<FAuthoredCharacter>&& Characters);

	/**
	 * ⭐⭐ 工坊里那条「亚当」—— ⚠️ **他不是亚当的孩子**。
	 *
	 *   ⭐ 用户 2026-09-20：「亚当是开局就有的，不是放进去的」。
	 *   ⚠️⚠️ 不挑出来的话他会排在出生池里被亚当**生出来** ——
	 *      ⭐⭐ 世界上就有两个亚当，而这件事不报错。
	 *
	 *   ⭐ 挑出来之后还有用：开局造亚当时**直接用他的数值与外观**
	 *      （用户 2026-09-20 定），没有才随机滚。
	 *
	 * ⚠️ 由 `SetBirthPool` 填 —— 所以它必须在 `InitializeNewGame` **之前**调。
	 */
	TOptional<FAuthoredCharacter> AuthoredAdam;

	/** 池子里还剩几个没被生出来 */
	int32 GetBirthPoolRemaining() const
	{
		return FMath::Max(0, BirthPool.Num() - BirthPoolCursor);
	}

	/**
	 * ⭐⭐ 从池子里取下一个人 —— **取完为止**。
	 *
	 * ⚠️ 池子空了返回 `false`，调用方应当退回 `XWPersonTemplates::RollDefault`。
	 *    ⭐ 不在这里自己退回：⚠️ 那样调用方就分不清"这个人是设计好的"
	 *    还是"随机滚出来的"，而那正是日志里最该说清的一句。
	 */
	bool TakeFromBirthPool(FPerson& OutPerson, FAppearance& OutAppearance);

	void CreatePantheon(bool bBindToCivilizations);

	/**
	 * ⭐⭐⭐ 把犹格的 `FGod::Reason` 同步成**理性池余额**（2026-09-20）。
	 *
	 * > 用户：「尤格的理性要**远超神性**要不他很容易就疯了」
	 *
	 * 【⚠️⚠️ 为什么非同步不可】
	 *
	 *   ⭐ 有没有理智看理性到没到理智线（`FGod::IsLucid`，2026-11-07 起），
	 *      而犹格的 `Reason` 原来一直写死是 0，读数就错了。
	 *
	 * 【⭐ 为什么是同步，不是特判】
	 *
	 *   ⭐⭐ 「犹格的理性**就是池子**」这句话本来只写在注释里 ——
	 *      ⚠️ 让字段真的等于池子，读它的地方**一处都不用特判**。
	 *   ⚠️ 不会双重记账：`FReasonPool::Audit` **本来就跳过犹格**
	 *      （`ReasonPool.cpp`，理由就是这一条）。
	 *
	 * 【⭐⭐ 一条设定就此变成真机制】
	 *
	 *   `ReasonPool.h` 开头写着「文明越繁盛，犹格越疯」——
	 *   ⭐ 现在它有数了：一个人中位划走 450，池子降到 9000 时
	 *      清醒度跌破 1.0，**约 202 人**。
	 *
	 *   ⏳ 用户说「理性池子可以不写死，让他的理性根据需要上限调高」——
	 *      ⚠️⚠️ 那条**本轮不做**：自动扩容会把上面这条设定**掐死**
	 *      （永远疯不了）。🔗 Q-032
	 */
	void SyncPlayerGodReason();

	/** ⭐ 地图上第一块站得住的地 —— ⚠️ 只在真开局给亚当找落脚点时用 */
	int32 FindFirstPassableTile() const;

	/** 地块变更的订阅回调：周围区域的相邻加成标脏 */
	void OnTileChangedForAdjacency(int32 TileIndex, ETileChangeFlags Changes);


	/** ⭐ 正在跑的贸易路线（M5.3） */
	TArray<FTradeRoute> TradeRoutes;

	/**
	 * ⭐ 信仰渗透的**累计统计**：这座城一共被渗透了多少。
	 *
	 * ⚠️⚠️ **它不再是忠诚度的压力来源**（2026-09-12 按文明6 改）——
	 *    ⭐ 压力现在数的是「**此刻**正在渗透这座城的商路条数」，每回合重算。
	 *    ⚠️ 原先用这个累计值当压力，于是商路断了那笔账还留在城头上，
	 *       ⭐⭐ 而且只增不减 —— 那是本作唯一一条**存量式**的压力源，它是异类。
	 *
	 * ⭐ 留着它只当**史料**：「这座城被渗透过多久」。⚠️ 别再把它接回压力。
	 */
	TMap<FCityHandle, float> PenetrationLedger;

	// ⭐⭐ 特质归下面那张**全局道具表** `Items` 管（Category = "Trait"）——
	//    ⭐ 「有限、可抢、能当道具揣着」三件事共用一套搬运与审计。
	//    ⚠️ 特质只在**旧日→古神**那一刻产生：没有古神就没有准神。

	/**
	 * ⭐⭐⭐ **世界上所有道具**（M7.6）。
	 *
	 * ⚠️⚠️ 在这之前安抚物与特质各有一套存储 —— ⭐ 而两套的方向正好相反
	 *    （一个"容器装物品"，一个"物品记容器"），⚠️ 再来第三类就是第三套。
	 *
	 * ⭐⭐ 收在这里之后：**审计与搬运各只写一次** ——
	 *    ⚠️ 加一类道具不再需要新容器、新审计分支、新存档字段。
	 */
	FItemRegistry Items;

	/** 持有的账（第一版落地 L1a）：国库、城、人的金币、神性、信仰余额与流水 —— 规则在 `World/Holdings.h` */
	FXWHoldings Holdings;

	/** 差事（第一版落地 L1b）：派出去办的事，进行中的与结束的都留着 —— 规则在 `World/Errands.h` */
	FXWErrands Errands;

	/** 文书（第一版落地 L1c）：一个人说出口的话和他心里的那一半，奏章、神谕、对话、心声共用 —— 规则在 `World/Documents.h` */
	FXWDocuments Documents;

	/** 探索点与落叶之地（第一版落地 L5d，合并原挖宝与神迹闯关）：按生成顺序 —— 规则在 `World/Exploration.h` */
	FWorldExploration Exploration;

	
	/** ⭐ 犹格的理性储备。活人越多，它越少 —— 「文明越繁盛，犹格越疯」 */
	/**
	 * ⭐ 模拟用的随机流，按用途分开（`Core/XWRandom.h`，2026-10-17 取代原来全世界共用的一条）。
	 *
	 * ⚠️⚠️ 一切影响世界状态的掷点**都必须走它** —— 碰任何全局随机（FMath::Rand）都会让
	 *    「同种子必出同一局」当场作废。每条流每回合开始按「世界种子 + 用途 + 回合」重新播种。
	 */
	FRandomStream& GetRandom(EXWRandom Purpose) { return RandomStreams[(int32)Purpose]; }
	const FRandomStream& GetRandom(EXWRandom Purpose) const { return RandomStreams[(int32)Purpose]; }

	/** 世界种子：开局时由地图种子定，存档里存着；要「一辈子不变的随机」（外观、开局候选）时拿它做散列 */
	int32 GetWorldSeed() const { return WorldSeed; }

	FReasonPool& GetReasonPool() { return ReasonPool; }
	const FReasonPool& GetReasonPool() const { return ReasonPool; }

	/** ⭐ 上一回合三棵树的进展 */
	const FResearchTurnReport& GetLastResearchReport() const { return LastResearchReport; }

	/**
	 * ⭐⭐ 决策记录（M8.1）—— 最近 N 回合，⚠️ 每个文明每层每城一条。
	 *
	 */

	/**
	 * ⭐⭐⭐ 编年史（M8.5）—— **一份可读的历史**。
	 *
	 * ⚠️ 与决策记录不同：⭐ 那是**过程**（留 20 回合、不进存档），
	 *    ⭐⭐ 这是**产出物** —— 玩家最后带走的就是它（全留 + 进存档）。
	 */
	FChronicle& GetChronicle() { return Chronicle; }
	const FChronicle& GetChronicle() const { return Chronicle; }

	/** ⭐⭐ 产能总账（M8.3-8）。⏳ 不进存档 —— ⚠️ 它是证据不是事实 */
	FProductionLedger& GetProductionLedger() { return ProductionLedger; }
	const FProductionLedger& GetProductionLedger() const { return ProductionLedger; }

	/** ⭐ 一整局被强拆了几栋楼（M8.7-1）—— ⚠️ 拆楼会带走专家岗位 */
	int32 GetForcedSaleCount() const { return ForcedSaleCount; }


	/** 某文明这一回合的总产出（各城累加） */
	FYields ComputeCivilizationYields(FCivilizationHandle Civ) const;

	/** 某座城这一回合的产出 */
	FYields ComputeCityYields(FCityHandle City) const;

	/**
	 * 当场重新派工（在建占格，2026-10-07 用户定甲）：收回耕着区域格、在建占着的格的人，再给闲着的人派工。
	 * 排区域、排构筑神迹成功后调，让那一格的产出从排的那一刻就停（不等回合结算）
	 */
	void ReassignCitizensNow(FCityHandle City);

	/**
	 * ⭐ 这座城**领土上的改良设施**一共给多少住房（2026-09-11 补）。
	 *
	 * ⚠️ 农场 / 牧场 / 营地 / 种植园 / 渔船各 0.5（文明6 真值），
	 *    ⚠️⚠️ 而 `FImprovementDef::Housing` 这个字段在此之前**零个读取点**。
	 */
	float GetCityImprovementHousing(FCityHandle City) const;

	/** 城的总住房：基础 + 建筑 + 区域 + 改良 + 构筑神迹 + 信条（近水而居 / 门扉，ER-6-11f b2）。每回合重算时用它 */
	float ComputeCityHousing(FCityHandle City) const;

	/** 城临水吗：市中心挨着海岸、湖泊或河流（信条 · 近水而居 / 随波，ER-6-11f） */
	bool IsCityByWater(FCityHandle City) const;

	/**
	 * 建城。三个同文明的人站在同一格即可 —— **不消耗任何人**。
	 * @return 新城句柄；条件不满足时无效
	 */
	/**
	 * @param Founder ⭐⭐ **建这座城的那个人 —— 他就是第一任城主**（Q-064）。
	 *   ⚠️ 用户 2026-09-21 定：「第一位建立文明和城市的那个信徒就是城主」，
	 *   ⭐ 后续的城则是**被指定为开拓者的那个单位**。
	 *   ⏳ 留空是允许的（⚠️ 测试与占位路径会这么用），⭐ 那样城一建起来就是空缺。
	 */
	FCityHandle FoundCityAt(int32 TileIndex, FCivilizationHandle Civ,
		const FString& CityName, FPersonHandle Founder = FPersonHandle());


	/**
	 * 一个人死了 / 被献祭。
	 *
	 * ⚠️ 会先把他持有与绑定的理性**归还犹格**，再移除实体。
	 *    顺序反了那份理性就永远丢了，守恒会悄悄破掉。
	 *
	 * ⭐⭐ **他身上的特质有去处**（M7.5，2026-09-07 用户定）：
	 *
	 * ```
	 * 有杀死者  →  ⭐ 特质**转进杀死者的道具栏**（⚠️ 拿到 ≠ 容纳）
	 * 没杀死者  →  ⭐ 回到"可抢"
	 * ```
	 *
	 * ⚠️⚠️ M7.5 之前这里**什么都不做** —— ⭐ 于是杀掉一位准神，
	 *    他的特质**永远锁在一个死人的句柄上**，`IsAvailable()` 恒为 false，
	 *    ⚠️ 那份特质**从世界上消失了**。而 M6.5 白纸黑字写着
	 *    「杀掉对方的准神来抢特质」—— ⭐⭐ **那句话在此之前是假的**。
	 *
	 * @param Slayer ⭐ 杀死他的人。⏳ 判定是**打出最后一击的那个**（用户认可）。
	 */
	bool KillPerson(FPersonHandle Person, FPersonHandle Slayer = FPersonHandle(), FName Cause = NAME_None);   // Cause：死因，给死亡通知（`XWEvents::NoteDeath`，重做落地 1b）

	FTurnManager& GetTurnManager() { return TurnManager; }
	const FTurnManager& GetTurnManager() const { return TurnManager; }

	const FMapOccupancy& GetOccupancy() const { return Occupancy; }

	/** ⚠️ 只给需要把人从地图上摘掉的少数几处用（M6.7 的登临神位） */
	FMapOccupancy& GetOccupancyMutable() { return Occupancy; }
	const FKnowledgeSystem& GetKnowledgeSystem() const { return Knowledge; }

	/** ⭐ 新文明诞生时要给它开一份认知快照（M6.6-4）—— ⚠️ 不开的话它对世界一无所知，且不报错 */
	FKnowledgeSystem& GetKnowledgeSystemMutable() { return Knowledge; }

	const FCivilizationKnowledge* GetKnowledge(FCivilizationHandle Civ) const
	{
		return Knowledge.Find(Civ);
	}

	/**
	 * ⭐⭐ 某个文明**以为的世界**。
	 *
	 * ⚠️⚠️ **AI 做「感知类」判断必须用这个，不能用 GetMap()。**
	 *    感知类 = 「那边有没有资源」「那块地能不能建城」这种**关于未知区域**的判断。
	 *    用真相的话，AI 会发现它从没探索过的东西 ——
	 *    ⭐ 「AI 会误判」就变成「AI 偶尔会误判」，而那比完全不误判更糟：
	 *       行为不可解释，也就没法调。
	 *
	 * ⭐ **反过来，在自家领土上「执行动作」应当用 GetMap()**：
	 *    改良建好没有、区域相邻加成算多少、市民这一格产出多少 ——
	 *    那些是事实结算，不是感知，而且自家地块本来就一直可见。
	 *
	 * ⚠️ 没有认知记录时返回 nullptr，**不退回真相** ——
	 *    退回去等于给这条纪律又开一个口子，而且是最难发现的那种。
	 */
	const FWorldMap* GetBelievedMapOf(FCivilizationHandle Civ) const
	{
		const FCivilizationKnowledge* Found = Knowledge.Find(Civ);
		return (Found && Found->IsValid()) ? &Found->GetBelievedMap() : nullptr;
	}

	// --- 参数 ---------------------------------------------------------

	FMovementCostParams MovementParams;
	FVisionParams VisionParams;
	FCityFoundingParams CityParams;

	/** 边界扩张：文化自动扩张与金币购买（M2.6）。⚠️ 两条路规则不同，见 CityBorders.h */
	FBorderParams BorderParams;
	FCityGrowthParams GrowthParams;
	FDistrictParams DistrictParams;
	FUnitActionParams UnitActionParams;
	FReasonTraitParams ReasonParams;


	/** 体制（政体、宗教体制）的可调参数（第 5 步 5b） */
	FRegimeParams RegimeParams;

	/** ⭐ 掷安抚物的可调参数（M5.1） */

	/** ⭐ 贸易的可调参数（M5.3） */
	FTradeParams TradeParams;

	/** 构筑神迹 · 区域项目的可调参数（ER-6-10D D-6 从代码里的常数收拢；挖宝那份 L5d 并进落叶之地，读 XWParams） */
	FWonderParams WonderParams;
	FSkillResearchParams SkillResearchParams;   // ER-6-11a
	FEquipmentParams EquipmentParams;           // ER-6-11c
	FCraftingParams CraftingParams;             // ER-6-11c

	/** ⭐ 星空谱布局的可调参数（M6.1） */
	FPantheonParams PantheonParams;

	/** ⭐ 神的状态机与神谕的可调参数（M6.2） */
	FDivineStateParams DivineStateParams;

	/** ⭐ 忠诚度的可调参数（M5.4） */
	FLoyaltyParams LoyaltyParams;

	/** ⭐ 魅力度的可调参数（M5.4，文明6 真值） */

	/** ⭐ 安宁度（旧 H-98）。⚠️⚠️ `bEffectsEnabled` **默认关** —— 见 `Serenity.h` */
	FSerenityParams SerenityParams;

	/** ⭐ AI 要不要自己开贸易路线（M5.3） */
	bool bAITradePlanning = true;

	/**
	 * ⭐ AI 要不要自己派人去改良地块（M5.2）。
	 *
	 * ⚠️ 与 bAIBuildPlanning 同一个理由：调试面板要能关掉它，
	 *    否则手动驱动会被 AI 抢着做。
	 */
	bool bAIImprovePlanning = true;

	/**
	 * ⭐ AI 要不要自己往生产队列里下单（M3.7）。
	 *
	 * ⚠️ 默认**开** —— 关着的话建造系统在长跑里等于不存在，
	 *    而那正是 M3.7 补的那个洞。
	 *
	 * ⭐ 调试面板会把它关掉：面板存在的意义就是手动驱动，
	 *    AI 一直在抢区域名额的话，手动那条路根本走不到。
	 */
	bool bAIBuildPlanning = true;

	// 开局时犹格手里的理性总量：参数表 `Reason.Total`（2026-10-30 由这里写死的 10 万挪出去、改 30 万；来龙去脉见理性池卡）

	/**
	 * ⭐⭐ 每位神开局有多少自己的理性 —— **0**（2026-09-04 用户定：「神开局应该没有理性」）。
	 *
	 * ⚠️⚠️ 这个 0 不是"还没配"，是**设计**：⭐ 开局给它理性，
	 *    等于白送一段驯化进度。
	 *
	 * ⚠️⚠️ **神目前没有任何理性来源** —— ⭐ 于是清醒度不会动，
	 *    ⚠️ 不会再有神成为古神。🔗 旧 H-5。
	 *
	 * ⚠️⚠️ 配套的一条：「理性归零 → 自我崩解」这条路径**已经删掉了**
	 *    （用户定：「没有理性也不会陨落」）——
	 *    ⭐ 不删的话，判定是 `Reason <= 0`，而所有神开局都是 0，
	 *       **第一回合结算时八位神会全部当场陨落**，且不报任何错。
	 */
	float InitialGodReason = 0.0f;

	/**
	 * ⭐ 一位起始神开局持有多少神性（M6.2-2）。
	 *
	 * ⏳ 占位 1000 —— ⭐ 于是开局清醒度 = 100/1000 = **0.1，落在档 0（嘶吼）**，
	 *    正对上「旧日语无伦次」。
	 *
	 * ⚠️⚠️ 这个字段**不能是 0**：清醒度是 `理性 / 神性`，
	 *    ⭐ 0 会让每位神一开局就是古神，而且是**静默地**发生。
	 */
	float InitialGodDivinity = 1000.0f;

	/** ⭐ 途径养成的可调参数（M6.3-3） */
	// ⭐ 2026-09-21：`FPathwayTrainingParams` 随养成废除整个删掉（五个字段全是养成的）。

	/** ⭐⭐ 外神逼近与降临的可调参数（M6.6） */
	FOuterGodParams OuterGodParams;

	/** ⭐⭐ 文明生灭的可调参数（M6.6-4，L1-0 那条循环） */
	FCivBirthParams CivBirthParams;

	/**
	 * ⏳ AI 建城的可调参数（M6.8）。
	 *
	 */

	/**
	 * ⏳ 战斗与人口维护费的可调参数（M7.1）。
	 *
	 * ⚠️ 演算规则是**占位**的（用户定：先用最简单的攻防血速）——
	 *    ⭐ 设计者那套来的时候，换掉的应该只有演算那一段。
	 */
	FCombatParams CombatParams;

	/** 巢穴参数（ER-6-11d d4-d） */
	FMonsterParams MonsterParams;

	/** 传教参数（ER-6-11e） */
	FFaithParams FaithParams;

	/** 中立怪物的巢穴（d4-d，进存档） */
	TArray<FMonsterNest> MonsterNests;

	/** 下一次补巢穴的回合；INDEX_NONE = 还没放开局那批（d4-d，进存档） */
	int32 NextNestTurn = INDEX_NONE;

	/**
	 * ⭐⭐ 这一回合的战斗总结算（M7.3）—— ⚠️ **观测层**，不参与判定。
	 *
	 * ⚠️ 打了几场、几个人倒下、几个人被处决、几个人站起来 ——
	 *    ⭐ 「长跑里真的打起来过吗」只能靠它回答。
	 */
	FCombatTurnReport LastCombatReport;


	/**
	 * ⭐ 最小版「AI 会去打」的总开关（M7.3）。
	 *
	 * ⚠️ 与 bAIBuildPlanning 同一个理由：⭐ 调试面板要能关掉它，
	 *    ⚠️ 而测试要能在一个**没人主动开战**的世界里单独验演算器。
	 */
	bool bAIWarPlanning = true;


	// ⚠️ 2026-09-26：旧城防参数随 `CityDefense` 整套删除（城市攻防按规格 07 重做，旧 H-123）

	// ⚠️ 2026-09-26：旧城防的回合报告随 `CityDefense` 删除

	/** ⭐ 上一次建城是哪一回合 —— ⚠️ 冷却用，免得同一回合连开好几座 */
	int32 LastCityFoundedTurn = -1000;

	/** 战斗区域与出手队列（ER-6-11d d2-a，`World/BattleZones.h`）。进存档 */
	TArray<FBattleZone> BattleZones;

	/** 推进队列时的重入闸（失控者自动行动里又打了人）。不进存档 */
	bool bAdvancingBattleZones = false;

	/**
	 * 术式挂在人身上的状态、修正、触发器（ER-6-11d d2-c）。跨世界回合保留，每回合结算时剩余回合减 1；
	 * 人死了他身上的全部移除。进存档。执行见 `World/EffectExecutor.h`。
	 */
	FBattleEffects Effects;

	/** 这一次出手里谁打了谁（攻, 受），出手结束时 `XWCombat::FlushHits` 进队列；不进存档 */
	TArray<TPair<FPersonHandle, FPersonHandle>> PendingHits;

	/** 这一下出手里被打空的怪物（怪物, 击杀者）：出手收尾时 `XWMonsters::ResolveDeaths` 处理（d4-b；不进存档，出手之间永远是空的） */
	TArray<TPair<FPersonHandle, FPersonHandle>> PendingMonsterDeaths;

	/** 怪物死亡的说明（给命令行打印；`XWCombat::Act` 开头清空；不进存档） */
	TArray<FString> MonsterDeathNotes;

	/** 场景测试用：术式几率一律当 100%（不进存档，游戏里永远是 false） */
	bool bDebugSkillsAlwaysFire = false;

	/** 场景测试用：写死的术式槽每回合不卸（不查解开 / 兵种；不进存档，游戏里永远是 false） */
	bool bDebugKeepSkillSlots = false;

	/** 场景测试用：伤害那一掷固定成这个数（< 0 = 照常掷；不进存档，游戏里永远是 -1） */
	float DebugFixedDamageRoll = -1.0f;

	/** 指令日志（AI 第 a 步，`World/Commands.h`）：`XWCommand::Issue` 每下一条记一条。只在内存里、**不进存档**；游戏层每回合把新的追加写文件 */
	TArray<FCommandLogEntry> CommandLog;

	/** 最近发生的事（AI 第 b5 步）：只留最近 `AIParams.EventKeepTurns` 回合，不进存档。由 `XWEvents::Note` 写 */
	TArray<FWorldEvent> RecentEvents;

	/** 规则兜底的统计（AI 第 c 步；不进存档）：每个文明下了几条令，观察层累计耗时与跑了几回合 */
	TMap<FCivilizationHandle, FRuleStats> RuleStats;
	double RuleObserveSeconds = 0.0;
	int32 RuleTurns = 0;
	/** 听令的讨价还价：开了条件、等玩家答复的人（重做落地 1e-3b；这一回合内有效，回合开始清掉；进存档） */
	TMap<FPersonHandle, FPendingBargain> PendingBargains;
	/** 关系网络（重做落地 1a）：每人一本关系簿、旧账、写关系时记下的名字；进存档。读写只走 `XWNetwork`（`World/Network.h`） */
	FRelationNetwork Network;

	/** 世界的时代（重做落地 3a：全世界共用、只进不退；骨架「时代表」，`XWEra`） */
	FWorldEra Era;
	/** 主角的犹格·索托斯的能力：心声开关、冷却、这一回合开的面板、看过的预兆、亲临的那一格、回望过的事（第一版落地 L5f；读写走 `XWYogAbilities`） */
	FWorldYogAbilities YogAbilities;
	/** 亚当：救出没有、还在不在生、看护者、救主角的冷却（2.0 落地 B1-8；读写走 `XWAdam`） */
	FWorldAdam AdamState;
	/** 奈亚：藏了什么、附身记录（2.0 落地 B1-10；读写走 `XWNyarlathotep`） */
	FNyarlathotepState Nyarlathotep;
	/** 外神排队来：下一位是谁、哪年落地、第几批（2.0 落地 B9-4；读写走 `XWOuterGods`） */
	FOuterArrivals OuterArrivals;
	/** 神战：正在打的每一场（2.0 落地 B9-5；读写走 `XWGodWar`） */
	FGodWars GodWars;
	/** 大招：今年开了神话形态的人（2.0 落地 B9-7；读写走 `XWUltimates`） */
	FUltimateState Ultimates;
	/** 敕令：各国每道敕令上次下的回合、年号、谋划、过审许诺（第一版落地 L3b；读写走 `XWEdicts`） */
	FWorldEdicts Edicts;
	/** 奏章：奏章记录、代批的分工、年终奏报比的去年（第一版落地 L3c；读写走 `XWMemorials`） */
	FWorldMemorials Memorials;

	/** 派系的记账：拥立谁、反扑到哪回合、联名上书递了没有（第一版落地 L3d-5；组织、成员、不满在关系网络，读写走 `XWFactions`） */
	FWorldFactions Factions;
	/** 临世走到哪了（2.0 落地 C1-1，存档） */
	FCourtSession Court;
	/** 上交、俸禄：每座城的年账、罚俸、查出的贪污（第一版落地 L4；余额在持有的账，读写走 `XWRevenue`） */
	FWorldRevenue Revenue;
	/** 建城规划：每座分城王定的规划、城主献策那一份（第一版落地 L4-8；读写走 `XWCityPlans`） */
	FWorldCityPlans CityPlans;
	/** 灾害：每座城的瘟疫、旱灾、沃土、闭城，在路上染病的人，各国今年算过的凶兆（第一版落地 L7c；读写走 `XWDisasters`） */
	FWorldDisasters Disasters;
	/** 外交的盟约：施压（博弈升级）、待答复的召集、挂着的议和条款（第一版落地 L7a；同盟、藩属、禁运、互市、借贷在关系网络，读写走 `XWPacts`） */
	FWorldPacts Pacts;
	/** 战斗里的心气：崩溃、振奋、战斗加的恐惧、小队集火（第一版落地 L7b；读写走 `XWMorale`） */
	FWorldMorale Morale;
	/** 城破处置：这一回合攻下的城、处置过没有（第一版落地 L7b；囚在关系网络，读写走 `XWCaptives`） */
	FWorldCaptives Captives;
	/** 下一条指令的顺序号（一局里递增） */
	int32 NextCommandSeq = 0;

	/** 场景测试用：直接定两国之间的信仰摩擦（From, Toward → 值；现算的摩擦先看这里，2.0 落地 B8-2；不进存档） */
	TMap<TPair<FCivilizationHandle, FCivilizationHandle>, float> DebugFriction;

	/** 场景测试用：探索的骰子、落叶之地的判定与品级固定成这个值（0 ~ 1；骰面 = 1 + ⌊值 × 面数⌋；< 0 = 走世界随机流；不进存档；第一版落地 L5d，原挖宝那两掷） */
	float DebugExploreRoll = -1.0f;

	/** 场景测试用：灾害的每一掷（判定、传、毁改良、轻重、死人）固定成这个值（< 0 = 走世界随机流；不进存档；第一版落地 L7c） */
	float DebugDisasterRoll = -1.0f;

	/** 场景测试用：固定了掷值时，灾害是不是大的（1 = 大；别的 = 小；不进存档；2.0 落地 B8b） */
	int32 DebugDisasterMajor = -1;

	/** 场景测试用：照常长岁，但不老死（2.0 落地 B0 起一回合一年，几十回合的场景人会老死；场景默认开，写 "OldAge": true 才老死；不进存档） */
	bool bDebugNoOldAge = false;

	/** 场景测试用：不抽角色词条（2.0 落地 B3-9：词条带四维、忠诚等效果，老场景都按没有词条写的；场景默认开，写 "PersonaTags": true 才抽；不进存档） */
	bool bDebugNoPersonaTags = false;

	/** 故人（2.0 落地 B3-12）：重要的人死后的一生记录，永久留（存档 180）；普通人死后只留名字和家谱（在关系网络里） */
	TMap<FPersonHandle, FDeceasedRecord> Deceased;

	/** 场景测试用：完美晋升那一掷固定成这个值（< 0 = 走世界随机流；不进存档；ER-6-11g b） */
	float DebugPromotionRoll = -1.0f;

	/** 场景测试用：术式指令的「几率」与持续伤害的「每跳几率」那一掷固定成这个值（< 0 = 走世界随机流；不进存档；ER-6-11g c2） */
	float DebugOpRoll = -1.0f;

	// 散落在地图上的神性、血肉融合体计时、登临神位的参数 2026-10-25 删了（第一版落地 L5a-1：人死、神死，神性消散）

	/**
	 * ⭐⭐ **外观旁表**（人 → 外观，2026-09-19，重构日志 旧 H-12）。
	 *
	 * ⚠️⚠️ **外观不放在 `FPerson` 上**，放这里 —— 三个理由：
	 *   1. ⭐ 模拟层**一次都不读它** —— 产出、战斗、神性、AI 都不关心人长什么样。
	 *   2. ⚠️ `FPerson` 已经很胖，而外观是 18 个 `FName` + 4 个颜色；
	 *      ⭐ 塞进去会让**纯模拟测试也得带着外观跑**。
	 *   3. ⭐⭐ 部件目录在 `XW` 模块（依赖 Paper2D），
	 *      ⚠️ 而 `XWCore` 存的只是**名字** —— 这层转译关系独立放着更清楚。
	 *
	 * ⚠️ 遍历前要**排序** —— TMap 的顺序不定，⭐ 不排就不可复现。
	 */
	TMap<FPersonHandle, FAppearance> Appearances;

	/** ⭐ 查一个人的外观。⚠️ 没有就返回空的（合法：还没滚过） */
	const FAppearance* FindAppearance(FPersonHandle Person) const
	{
		return Appearances.Find(Person);
	}

	/**
	 * ⭐⭐ 取一个人的外观，**没有就当场滚一张并记下来**。
	 *
	 * ⚠️⚠️ 为什么是懒滚而不是在四个出生点各滚一遍：
	 *   ⭐ 出生点有四处（城市增长 / 文明诞生 / 直开局 / 亚当），
	 *      ⚠️ 而其中 `CityGrowth` 根本拿不到 `FXWWorld` —— 要接就得给它
	 *      多传一个参数，⭐ 而那又是一个模拟层根本不关心的东西。
	 *   ⭐⭐ 更要紧的：四处各接一遍，**漏一处就是一批没脸的人**，
	 *      ⚠️ 而那不报错，只会在画面上表现为"有些人是透明的"。
	 *
	 * ⭐ 随机流用（世界种子 + 人的句柄）播种 ——
	 *    ⚠️ 所以**什么时候滚都一样**，不依赖调用顺序，
	 *    ⭐ 也不会把主模拟流的位置拨乱（那会让整局结果跟着变）。
	 *
	 * ⚠️ 玩家在工坊里捏过的人，直接往 `Appearances` 里写就行 ⭐ 这里不会覆盖它。
	 */
	const FAppearance& GetOrRollAppearance(FPersonHandle Person);

	/**
	 * ⭐⭐ **犹格之力** —— 整局最多九次（M6.6，用户定）。
	 *
	 * ⚠️⚠️ 它是**一本总账**，不是"驱逐次数" ——
	 *    ⭐ 用户明说了「不仅可以作用于驱逐，还有其他方式」。
	 *       ⚠️ 按用途各记一本的话，「整局九次」这条设计会悄悄失效。
	 */
	// 犹格之力（整局九次）2026-10-25 删了（第一版落地 L5a-4，Q-043）

	/**
	 * ⭐⭐ **犹格的屏障**（M6.6-R）—— 新手保护期。
	 *
	 * ⚠️ 立着的时候，到达的外神一律被挡在天上（`Star`），⭐ 不走交涉。
	 * ⭐ 撤去是犹格的**主动决策**（首位古神诞生，或兜底时代）——
	 *    ⚠️ 措辞是"撤去"不是"破碎"。
	 */
	FYogBarrier YogBarrier;

	/** ⭐ 序列晋升的可调参数（M6.5） */
	FSequenceParams SequenceParams;

	/** 晋升吃安抚物给的四维（ER-6-11g a） */
	FPromotionParams PromotionParams;

	/** 神迹其余效果的数值（ER-4-5c） */
	FLandmarkParams LandmarkParams;

	/** 地上的资源堆（D-2a：没有文明的击杀者、怪物倒下满回合自己死时的掉落；谁先站上去归谁） */
	TArray<FGroundLoot> GroundLoot;

	/** 神谕：反噬的首都减产（模板神谕、座 2026-11-07 删，D1-7） */
	FXWOracleState Oracles;
	/** 每位神今年从自己身上给出去的神性（神谕奖励、恩赐共用一份年度额度，2026-10-26；`XWDivinityFlow::GetGiftBudget`） */
	FWorldGodGiving GodGiving;
	/** 规则兜底每人最近几次的决策记录（第一版落地 L8c3，进存档，用户定；`XWAIUtility::Describe`、开发命令 `XW.AI.Why`） */
	mutable FWorldAIRecords AIRecords;
	/** 对话（第一版落地 L8b-5）：主角召见开的、这回合还开着的与最近关了的几场 */
	FWorldDialogues Dialogues;   // mutable：规则兜底在常量世界里挑完也要记（只是日志与记账，不影响结果）
	/** 角色档案（第一版落地 L8b-6）：每人一生的大事，只给大模型看 */

	/** 供需涨落与拍卖会（第一版落地 L9c T2、T5，`World/Commerce`） */
	FWorldCommerce Commerce;




	/** 宣战与议和的数值（外交 w2） */
	FDiplomacyParams DiplomacyParams;

	/** 人的地图移动力：有效敏捷 × 序列范围（2026-10-03） */
	FPersonMovementParams PersonMovementParams;

	/** 经历账本的数值（玩家介入 A-3e） */
	FExperienceParams ExperienceParams;

	/** 年龄与寿命的数值（玩家介入 A-3h） */
	FAgingParams AgingParams;

	/** 开局的数值（玩家介入 A-4a：亚当之子几个候选、推荐几个城址） */
	FYogStartParams YogStartParams;

	/** 碎片剧情的状态（玩家介入 A-3f1）：剧情的随机流、待结算的触发、发生过的记录、各文明认识谁。进存档 */
	FStoryState StoryState;

	/** 观察层的范围参数（AI 第 b 步） */
	FAIParams AIParams;

	/**
	 * 回合开始先停在规则兜底之前（AI 第 g2 步；不进存档）。现在只有长跑「先停再补」与回放打开（第 116 问甲：大模型不再挑决策，正式游戏不停）。
	 * 打开时回合开始的末尾不跑规则，只记 `bRuleAIPending`；调 `RunHeldRules` 补跑
	 */
	bool bHoldRuleAI = false;

	/** 这回合的规则兜底还没跑（`bHoldRuleAI` 时回合开始记上，`RunHeldRules` 清掉；不进存档，有它时不让存档） */
	bool bRuleAIPending = false;

	/**
	 * 托管的两个开关（C3 10b-1 甲，原来的 bAutopilot 拆开；都不进存档，开局与读档后由游戏模式设好）：
	 * bRulesRunPlayerCiv：犹格之国的人照规则兜底跑（派人建城、自动探索、个人行动；神授的人不归玩家）——正式游戏与托管长跑都开；
	 * bPlayerStandIn：主角由替身代办（王一级的事规则当场定、`XWAutopilot::RunTurn` 替他走临世与突发）——只有托管长跑（`XW.Sim.Autopilot 1`）与 `xw.game.autopilot 1` 开
	 */
	bool bRulesRunPlayerCiv = false;
	bool bPlayerStandIn = false;

	/** 剧情引擎开着（玩家介入 A-3g2；不进存档）。2026-11-04 用户定先关：游戏循环做完再结合小说重写全部剧情。场景写 "Stories": true 才开 */
	bool bStoryEngine = false;

	// 第 116 问甲：大模型不再挑决策，「新发生的剧情等大模型选」bModelPicksStories 删了

	/** 游戏结束：主角死了，灭亡结局（第一版落地 L2d；原来是犹格文明覆灭；不进存档）。表现层看到它就不再结束回合 */
	bool bGameOver = false;
	/** 灭亡结局记下的：死的是谁、被谁杀的、死因（`KillPerson` 的 Cause：OldAge 老死、Sacrifice 献祭；空 = 有凶手算被杀，没有算其他）；不进存档 */
	FString EndingWho;
	FString EndingSlayer;
	FName EndingCause;

	/** 这个人这回合的移动力上限：有效敏捷算出 1~5，夹进序列范围，会飞再加（信条等加成不在这里）。怪物返回自己现有的 */
	float ComputeMaxMovement(const FPerson& Person) const;

	/** 平时一年能走多远（2.0 落地 B5：4 ~ 20 格，按有效敏捷分档；怪物照旧用 MaxMovement） */
	float ComputeYearlyMovement(const FPerson& Person) const;

	/** 这个人这一回合满的移动力：在交战里是战斗移动力（MaxMovement），平时是一年的路程；都加效果骨架 Movement */
	float GetTurnMovement(FPersonHandle Handle) const;


	/** 一格楼叫什么：现在这一级的楼名（2.0 落地 B5） */
	FString GetDistrictName(const FDistrict& District) const;

	/** 生产队列里一项的显示（同 `FProductionItem::Describe`） */
	FString DescribeProduction(FCityHandle City, const FProductionItem& Item) const;



	/**
	 * ⚠️⚠️ 占位：文明开局的金币储备。
	 *
	 * ⭐ 这是个**补丁**，不是设计。真正的问题是：
	 *    我们还没有金币的稳定来源，而文明6 的来源是**首都的宫殿**（+5 金币/回合）。
	 *    没有它，文明开局国库为 0、收入近乎 0，
	 *    于是建任何带维护费的楼都会在下一回合被强制拆掉（L3-2）——
	 *    整个建筑系统等于关闭，而且不报错。
	 *
	 * ⏳ 等首都/宫殿概念上线后，这个数应当回落甚至归零。
	 */
	float InitialTreasuryGold = 200.0f;

	// --- 高层操作 -----------------------------------------------------

	/**
	 * 规划一条路径（不实际移动）。
	 *
	 * @param bAvoidBlocked ⭐ XY-6：把「这个人站不上去的格子」当障碍绕开。
	 *                      ⚠️ 默认关 —— 现有调用方行为不变。
	 */
	FPathResult PlanPath(FPersonHandle Person, int32 GoalTile,
		bool bRespectMovementBudget = true, bool bAvoidBlocked = false) const;

	/**
	 * 把人移到目标格，消耗移动力。
	 *
	 * 会一并处理：位置、占位索引、移动力扣减、该文明的视野刷新。
	 *
	 * @return 是否发生了移动。无路可达或移动力不足时返回 false
	 *
	 * ⭐⭐ **移动成功时会顺手把原格上同文明的重伤者一起带走**
	 *    （2026-09-19 用户定，阶段 5）：
	 *
	 * ```
	 * 赢了 / 平局  →  重伤的人**跟随队伍移动**（回城恢复伤兵、脱离重伤）
	 * 输了（全队重伤）→  ⚠️ 没人带得动 → 躺在原地等处置
	 *                    ⭐ 但别的队伍走过来仍然可以把他们带回城
	 * ```
	 *
	 * ⚠️⚠️ 这是**跟随**，不是自主移动 —— ⭐「重伤不能移动」那道闸仍然在，
	 *    ⚠️ 挡的是他自己走；被队友带走是另一回事。
	 */
	bool MovePersonTo(FPersonHandle Person, int32 GoalTile);

	/** 直接把人放到某格（初始化、传送、事件用），不消耗移动力 */
	bool PlacePersonAt(FPersonHandle Person, int32 TileIndex);

	/**
	 * 出城（2026-09-26 用户定：人有城中 / 城外两种形态）。
	 *
	 * 撤专家岗、撤地块工作、摘出市民名单，站到市中心格上。出城的人**不算这座城的人口**。
	 * 城主出城不空缺，加成照旧；但他不在城中，就不当守军、不进继承人选。
	 */
	ECityPassResult LeaveCity(FPersonHandle Person, int32 PreferredTile = INDEX_NONE);

	/** 出城的检查（不改世界；`LeaveCity` 先调它）。OutTile = 会站到哪一格（AI 第 b2 步抽出来） */
	ECityPassResult CanLeaveCity(FPersonHandle Person, int32 PreferredTile = INDEX_NONE, int32* OutTile = nullptr) const;

	/** 这一格是不是某座城的市中心（ER-6-11d d3-0：市中心不能停、不能路过） */
	bool IsCityCenter(int32 TileIndex) const;

	/**
	 * 这国的头（重做落地 1e-2c-4，用户定甲）：有王就是王；没有王（律令前）就是领头人 —— 首都的开国者还活着、还是本国的人就是他，
	 * 否则本国序列最高的人，同档取对本国认同最高的，再同取先登记的。立场的忠诚、民心、倒戈、人际事件表的 CivKing 都问它
	 */
	/** 王：关系网络的职守「君主」（第 5 步 5b；君主坐镇首都，由首都城主同步） */
	FPersonHandle GetKingOf(FCivilizationHandle Civ) const;
	FPersonHandle GetRulerOf(FCivilizationHandle Civ) const;

	/** 代行者（主角，`FPerson::bProtagonist`）；没有返回空 */
	FPersonHandle GetProtagonist() const;

	/**
	 * 这个文明由玩家操控：犹格文明只能由玩家操控（玩家介入 A-2b，2026-10-08 用户定，没有开关）。
	 * 王、城主、普通人规则兜底和大模型都不替他们决定，等玩家下令（托管了的照工作做；A-2）。
	 * 犹格不投呓语圈，犹格文明只从开局玩家选首都来（A-4）；无头长跑里没有犹格文明。
	 * 就是主神是犹格（`FGod::bIsPlayerGod`）的那个文明；它和别的文明一样能有多座城（2026-10-25 放开）
	 */
	bool IsPlayerControlled(FCivilizationHandle Civ) const;

	/** 进城：站在**自家文明任意一座城**的市中心格上就能进，成为那座城的市民，离开地图 */
	ECityPassResult EnterCity(FPersonHandle Person);

	/** 进城的检查（不改世界；`EnterCity` 先调它）。OutCity = 会进哪座城；bOutCapture = 要先占下它（AI 第 b2 步抽出来） */
	ECityPassResult CanEnterCity(FPersonHandle Person, FCityHandle* OutCity = nullptr, bool* bOutCapture = nullptr) const;

	/**
	 * ⭐ 把人从地图上**撤下来**（XY-9：排队的人不占格）。
	 *
	 * ⚠️ 只清坐标与占位，**不改状态、不改归属** —— ⭐ 于是 `IsOnMap()` 为 false，
	 *    游荡、呓语、开国者几步都会自动跳过他，不需要新的状态值。
	 */
	bool TakePersonOffMap(FPersonHandle Person);

	/**
	 * ⭐⭐ 这个人**站得上**那一格吗（L5-2 的 1UPT / 3 人同格，M7.2）。
	 *
	 * > 「**结队时最多 3 个角色共占一格**，否则 1UPT」
	 *
	 * ```
	 * 同文明  →  ⭐ 最多 3 个（一支队伍）
	 * 异文明  →  ⚠️ 一个都不行（这才是 1UPT 的本意）
	 * ```
	 *
	 * ⚠️⚠️ 在 M7.2 之前 `FMapOccupancy` **没有任何上限** ——
	 *    ⭐ 一格上想站几个站几个，1UPT 从来没被约束过。
	 *
	 * ⚠️ 无归属的人（外神化身、亚当、流浪者）算**各自独立的一方**：
	 *    ⭐ 他们不结队，所以一格只容得下一个。
	 */
	bool CanStandAt(FPersonHandle Person, int32 TileIndex) const;

	/** ⭐ 一格最多站几个同文明的人 */
	int32 GetTileStackLimit() const { return CombatParams.TileStackLimit; }

	/** 该文明此刻能看见哪些格 */
	void GetVisibleTiles(FCivilizationHandle Civ, TSet<int32>& OutTiles) const;

	/** 刷新某文明的认知 */
	void RefreshKnowledge(FCivilizationHandle Civ);

	/** 刷新所有文明的认知 */
	void RefreshAllKnowledge();

	/** 重算每个人身上效果骨架给的四维加值缓存（`FPerson::ModifierAttrBonus`，效果 `Attr.*`；5d-1）：每回合开头、换体制、读档后调 */
	void RefreshAttributeBonuses();

	// --- 存档（MF.7）----------------------------------------------------

	/**
	 * 世界状态的存档格式版本：状态成员或它们的序列化有不兼容改动时 +1。
	 *
	 * ⚠️ 2 ← 1（2026-09-19）：`FGod::Avatar` 删除，神的序列化布局变了。
	 * ⚠️ 3 ← 2（2026-09-19）：`FPerson` 加了四维 `Attributes`。
	 * ⚠️ 4 ← 3（2026-09-19）：`FPerson` 加了性别 / 年龄 / 身高 / 体重。
	 *    ⭐ 版本不符是**硬拒绝加载**（见 XWWorldSave.cpp），不会静默读错位。
	 */
	// ⭐ 5（2026-09-20）：加了**出生池**（S5），并删了 `EmergenceRadius`。
	//    ⚠️ 旧存档会被硬拒 —— 用户 2026-09-20 确认没关系。
	// ⭐ 6（2026-09-20）：亚当改成只投一次，存档要带 `bAdamSeeded`。
	// ⚠️ 7（2026-09-20，BD-1-0）：`FDistrictBuilding::bActive` 删除，旧档不兼容。
	// ⭐⭐ 8（2026-09-21，XY-1）：**多信仰**。`FCivilization::God` 改名
	//    `PrimaryGod` 并新增 `Gods`；`FGod::BelieverCivilization` 改名
	//    `PrimaryBeliever` 并新增 `SecondaryBelievers`。⚠️ 两处都是布局变化。
	// ⭐⭐ 9（2026-09-21，XY-4 / XY-5）：**呓语**。`FGod` 加 `ProjectionTile`，
	//    `FPerson` 加 `WhisperSource` / `WhisperTurns`。⚠️ 两处都是布局变化。
	// ⭐⭐ 10（2026-09-21，BD-7）：**神性溢出整套删除**。`FPerson` 去掉
	//    `DivinityStrain`（布局变化），⚠️⚠️ 且规则指纹里少混了一项
	//    `FDivinityOverflowParams` —— ⭐ 指纹变了，旧档本来就读不了。
	// ⭐⭐ 11（2026-09-21，XY-7）：`FPerson` 加 `FounderSite`（开国者选好的城址）。
	// ⭐⭐ 12（2026-09-21，XY-9）：`FCity` 加 `ImmigrantQueue`；`FPerson` 加 `ImmigrantCity` / `QueueReturnTile`。
	// ⚠️ 13（2026-09-21）：养成废除 —— `FPerson` 删掉 `TrainingPathway` /
	//    `PathwayProgress` / `bBathedInGrace` 三个字段，旧档不兼容。
	// ⚠️ 15（2026-09-22）：**神迹轨整个删除** —— `FDistrict::Track`、
	//    `FProductionItem::Track` / `FaithCost` 一并从存档里去掉，旧档不兼容。
	// ⚠️ 2026-09-22：`FItemInstance::Effects` 删除 —— ⭐ 15 → 16。
	// ⚠️⚠️ 同日：采集与背包整套删除（`GatherCooldowns` 出存档、`EItemPlace`
	//    与 `EUnitAction` 两个枚举都少了一项 → **数值位移**）—— ⭐ 16 → 17。
	// ⚠️ 2026-09-23：`FGod::SecondaryBelievers` 删除 —— 17 → 18。
	// ⭐ 2026-09-25：神迹实例表 `FWorldGenResult::Landmarks` 进存档，`FTile::Landmark` 改存种类下标 —— 18 → 19。
	// ⭐ 同日：挖宝术式池 `FWorldGenResult::TreasureSkills` 进存档 —— 19 → 20。
	// ⚠️ 2026-09-26（ER-6-3）：区域清场，`EDistrictType` 只留远古六种（**数值位移**）；
	//    旧的 41 个进步节点全换成星位图 —— 20 → 21，旧档不兼容。
	// ⚠️ 同日（ER-6-4）：政体换新逻辑 —— `FCivilizationPolicies` 改成王令 / 城令一组槽、删神学槽与冻结理性；
	//    `FCity` 加 `Founder` / `FoundedTurn` —— 21 → 22。
	// ⚠️ 同日（ER-6-5 3-b）：旧城防删除，`FCity` 去掉 `Garrison` / `WallHealth` —— 22 → 23。
	// ⚠️ 同日（ER-6-5 3-c）：旧神迹设施残留删除 —— `FCity::StoredDivinity`、`FProductionItem::DivinityCost`、
	//    响动的「神迹设施」一栏（`FClamor::BySource` 位移）—— 23 → 24。
	// ⚠️ 同日：神性账本（`FDivinityLedger`）整个删除，文件改名 DivinityFlow —— 24 → 25。
	// ⚠️ 同日（ER-6-6）：`FCity::Projects`、`FPerson::ConversionTurns` —— 25 → 26。
	// ⭐ 同日（ER-6-7）：藏宝点 `TreasureSites` 进存档 —— 26 → 27。
	// ⭐ 同日（ER-6-8 6-a）：地图多了高度层与坡（`FWorldMap` 的 `FTileTerrace` 数组）—— 27 → 28。
	// ⭐ 同日（ER-6-8 6-d）：`FTileTerrace::LandDistance`（近海涉水）—— 28 → 29。
	// ⭐ 同日（ER-6-9）：地图上的构筑神迹稀疏表；生产条目多了 `Wonder` 一类（追加在末尾）—— 29 → 30。
	// ⭐ 2026-09-27（ER-6-11a）：文明的通用点数库 `Points` 与术式图纸 `SkillBlueprints` —— 30 → 31。
	// ⚠️ 同日（ER-6-11a d）：`FPerson::Skills` 作废删除，换成 4 个术式槽 `SkillSlots` —— 31 → 32。
	// ⭐ 同日（ER-6-11c c）：挂着的项目带打造单子、道具实例带装备三项（套 / 加值 / 越级件数）—— 32 → 33。
	// ⭐ 同日（ER-6-11c d）：`FPerson` 加装备三槽与加值缓存，道具位置追加「穿在身上」—— 33 → 34。
	// ⭐ 同日（ER-6-11d d1-a）：`FPerson::FounderWaitTurns`（每格 1 人后开国者等城址让出）—— 34 → 35。
	// ⭐ 同日（ER-6-11d d1-b）：`FPerson::AttacksLeft` / `LastEngagedTurn`（攻击次数、交战状态）—— 35 → 36。
	// ⭐ 同日（ER-6-11d d1-e）：`FPerson::DownedTurn`（倒下满 5 回合直接死）—— 36 → 37。
	// ⚠️ 同日（ER-6-11d d1-g）：神性外泄与超载失控整套删除 —— 存档去掉外泄队列 `QueuedLeaks`、失控峰值 `MassRoguePeaks`，编年史去掉「大规模失控」一类 —— 37 → 38。
	// ⭐ 2026-09-29（ER-6-11d d2-a）：战斗区域与出手队列 `BattleZones` 进存档 —— 38 → 39。
	// ⭐ 同日（d2-c）：术式状态容器 `Effects`（效果实例带指令）进存档 —— 39 → 40。
	// ⭐ 同日（d3-b）：`FCity::LastShotTurn`（城每回合出手一次）、`FBattleZone::Cities`（队列里的城）—— 40 → 41。
	// ⭐ 同日（d3-d）：`FCity::CapturedTurn`（占下那一回合才能摧毁）—— 41 → 42。
	// ⭐ 2026-09-30（d4-a）：`FPerson::MonsterSpecies` / `MonsterMaxBlood`（中立怪物）—— 42 → 43。
	// ⭐ 同日（d4-d）：中立怪物巢穴 `MonsterNests` / `NextNestTurn` —— 43 → 44。
	// ⭐ 同日（d4-e）：`ScatteredSince`（散落神性计时，血肉融合体）—— 44 → 45。
	// ⭐ 同日（ER-6-11e b）：`FPerson::PreachCity` / `PreachTurns`（传教进度）—— 45 → 46。
	// ⭐ 同日（ER-6-11e d）：`FCity::UnrestGod` / `UnrestTurn`（信仰动荡）—— 46 → 47。
	// ⭐ 2026-10-01（ER-6-11f a）：`FCivilization::Creeds`（万神殿信条）—— 47 → 48。
	// ⭐ 同日（ER-6-11f b3）：`FPerson::bPreachPaused`（信条 · 注视）—— 48 → 49。
	// ⭐ 同日（ER-6-11g c2）：`FEffectOp::TickChance`、`FOpCondition::bSameSkill`（持续伤害）—— 49 → 50。
	// ⭐ 同日（ER-6-11g c3b）：`FEffectOp::DecayPerHit`（递减的减伤）—— 50 → 51。
	// ⭐ 同日（ER-6-11g c3c）：`FEffectOp::Uses` / `AddStacks` / `HpLines`（叠层、血线）—— 51 → 52。
	// ⭐ 同日（ER-6-11g c4）：`FEffectOp::UsesMax`（次数掷骰）—— 52 → 53。
	// ⭐ 同日（ER-6-11g c5b）：`FPerson::EngagedSinceTurn`（交战回合）、`FEffectOp::MagnitudeMax` / `PickRange` —— 53 → 54。
	// ⭐ 同日（ER-6-11g c5c）：`FPerson::SkillWeaponOff`（被动常驻加成的兵种门槛）—— 54 → 55。
	// ⭐ 同日（ER-6-11g d）：`FCivilization::PeakRank`（信条层 2~7 曾经到过就算）—— 55 → 56。
	// ⭐ 2026-10-02（远古收尾盘点 R3）：`FPerson::bLandmarkRecovery`（到过回春泉）—— 56 → 57。
	// ⭐ 同日（远古收尾盘点 R2）：`FCivilization::LandmarkTrials`（神迹闯关进度）—— 57 → 58。
	// ⭐ 同日（远古收尾盘点 R4）：`FTreasureSite::bRevealed` / `Guardian`（古冢）—— 58 → 59。
	// ⭐ 同日（外交 w1）：`FCivilization::Relations`（和平 / 戒备 / 交战）—— 59 → 60。
	// ⭐ 同日（外交 w2）：`Relations` 的值换成 `FDiplomaticTie`（停战期、谁宣的战、议和提议），加 `FCivilization::WarWeariness` —— 60 → 61。
	// ⭐ 2026-10-03（外交 w2b）：`FCivilization::FaithFriction`（信仰摩擦）、`FDiplomaticTie::bHolyWar` —— 61 → 62。
	// ⭐ 同日（外交 w3）：`FCivilization::OpinionMemory`（关系值记账）、`DelegationsSent`（代表团）—— 62 → 63。
	// ⭐ 同日（外交 w4）：`FCivilization::DealOffers` / `Agreements`（交易），`FOpinionMemory` 4 类 → 8 类 —— 63 → 64。
	// ⭐ 2026-10-04（AI d2）：改良瞬间建好，删掉在建工程表 `ImprovementWorks`；外派的工作 `PersonJobs` 进存档 —— 64 → 65。
	// ⭐ 同日（AI d7）：`FPersonJob::Misses`（闯神迹连败次数）—— 65 → 66。
	// ⭐ 2026-10-06（AI g5d）：`FCivilization::Directions` / `DirectionTurn`（王的方针）—— 66 → 67。
	// ⭐ 同日（编年史重构 C1）：`EChronicleKind` 重排（删 6 类、加 8 类），`FChronicleEntry` 加 `Id` / `Tile` —— 67 → 68。
	// ⭐ 同日（编年史重构 C3）：`FXWWorld::ModelMemory`（个人记忆）、`FChronicleEntry::CivName` —— 68 → 69。
	// ⭐ 2026-10-08（玩家介入 A-1）：`FCity::FoundingCivilization` / `CapturedFrom`（解放要知道原主），`FOpinionMemory` 8 类 → 9 类（解放了我的城）—— 69 → 70。
	// ⭐ 同日（玩家介入 A-3e）：`FPerson::Experiences`（经历账本）—— 70 → 71。
	// ⭐ 同日（玩家介入 A-3f1）：`FXWWorld::StoryState`（碎片剧情）、`FPerson::bEverLeftCity` —— 71 → 72。
	// ⭐ 同日（玩家介入 A-3f2）：`FStoryRecord::bAwaitingPlayer`（等玩家选的剧情）—— 72 → 73。
	// ⭐ 同日（玩家介入 A-3f3）：`FStoryRecord::CivName`（文明名快照）—— 73 → 74。
	// ⭐ 同日（玩家介入 A-3g1）：剧情的后果（响动来源「剧情」`PendingStoryClamor`、关系值来源「剧情里的事」 9 → 10 类）、
	//    待结算触发和记录带上触发的城 / 文明、「安排剧情」—— 74 → 75。
	// ⭐ 2026-10-09（玩家介入 A-7c）：`FPerson::bStandby`（待命）—— 77 → 78。
	// ⭐ 同日（玩家介入 A-8a）：`FCity::ShelvedProduction`（撤下的生产项与进度）—— 78 → 79。
	// ⭐ 2026-10-10（玩家介入 A-8f）：`FPerson::bAdamChild`（亚当之子）—— 79 → 80。
	// ⭐ 同日（玩家介入 A-9b）：`FCivilizationProgress::ResearchQueue`（研究队列）—— 80 → 81。
	// ⭐ 同日（玩家介入 B-c）：`FXWWorld::LandmarkClaims`（神迹被谁拿走）、`FCivilization::LandmarkSkills`（神迹术式）—— 81 → 82。
	// ⭐ 同日（玩家介入 B-d）：`FCity::bStarving`（饿肚子等玩家选人）、`FCivilization::PutOffEvents`（先不管）—— 82 → 83。
	// ⭐ 同日（玩家介入 B-e）：`FCivilizationPolicies::FreeSwaps`（次数）换成 `bFreeSwapWindow`（窗口）—— 83 → 84。
	// ⭐ 同日（玩家介入 C-1a）：`FPerson::bProtagonist`（主角 · 犹格·索托斯）、`FXWWorld::ProtagonistCooldowns`（能力冷却）—— 84 → 85。
	// ⭐ 同日（玩家介入 C-1c）：`ProtagonistReturns`、`PendingProtagonistClamor`，响动来源加「主角」（`FClamorState::BySource` 多一格），编年史加「门后归来」—— 85 → 86。
	// ⭐ 同日（玩家介入 C-1d）：`ProtagonistIntelUntil`、认知的额外视野 `FCivilizationKnowledge::ExtraSights` —— 86 → 87。
	// ⭐ 同日（玩家介入 C-1g）：`ProtagonistVisited`（主角去过的格）、`SealedPeople`（关在门与门之间的人）—— 87 → 88。
	// ⭐ 同日（玩家介入 C-1h）：`ProtagonistRewindTurns`（回溯用过的回合）—— 88 → 89。
	// ⭐ 同日（玩家介入 C-4）：`AdamOffers`、`AdamOfferEras`、`AdamChildrenBorn`（亚当每个时代孕育一人）—— 89 → 90。
	// ⭐ 同日（玩家介入 D-2a）：`Rituals`（进行中的献祭）、`GroundLoot`（地上的资源堆）—— 90 → 91。
	// ⭐ 同日（玩家介入 D-2b）：`FCity::PrayerKind / PrayerUntil`（祈愿）、`FRitualRun::TargetCity / Choice` —— 91 → 92。
	// ⭐ 同日（玩家介入 D-2c）：`FPerson::FromCity`（出发城）—— 92 → 93。
	// ⭐ 同日（玩家介入 D-3a）：`FRitualRun::Item / InCity / Luxuries`（供奉、城里献祭、附带奇珍）—— 93 → 94。
	// ⭐ 同日（玩家介入 D-3b）：`OracleHands`（各文明手上的神谕）、编年史加「神谕降下 / 完成 / 到期」—— 94 → 95。
	// ⭐ 同日（玩家介入 D-3c）：`FOracleHand::Defiance`（背离次数）、编年史加「神谕反噬」—— 95 → 96。
	// ⭐ 同日：清醒度不分档、古神跌回旧日不再自爆（用户定）——`FGod` 删 `OracleCount / bBurnedOut / bHasBeenElder / DeathCountdown` —— 96 → 97。
	// ⭐ 同日（玩家介入 D-3d）：神谕删「门」，`EOracleTheme` 少一格（`FOracleHand::LastDrawn` 跟着变）—— 97 → 98。
	// ⭐ 同日（玩家介入 E-3a）：政令槽多了工农 / 科文 / 秘仪三类神令槽，`FPolicyInfluence::SlotBias` 跟着变长 —— 98 → 99。
	// ⭐ 2026-10-13（日语版 T-1c）：剧情记录、待结算的触发、安排的剧情里存的剧情 Id、角色名、触发点改成英文 —— 99 → 100（旧存档作废，用户定）。
	// ⭐ 同日（日语版 T-1d）：战斗状态名、编年史记录里的身份与传教打断原因改成英文 Id —— 100 → 101。
	// ⭐ 2026-10-17（重做落地 0a / 0r）：性格从四根轴换成荣格八维 + 十六型（`FPersonality`）；随机流按用途分开，存世界种子与每条流的状态 —— 101 → 102。
	// ⭐ 同日（重做落地 1a）：关系网络 `FXWWorld::Network`（关系簿与名字一段、旧账一段）—— 102 → 103。
	// ⭐ 同日（重做落地 1b）：关系来源记起止回合（合并）、每条关系加计数（一起打过几仗、救过几次）—— 103 → 104。
	static constexpr int32 SaveStateVersion = 206;   // 206：大模型不再挑决策（第 116 问甲，2026-11-18：删决策记录的 `FAIRecord::bModel`、剧情记录的 bAwaitingModel、bByModel、ModelReason）；205：差事记从哪座城出发（搬家，城市面板「今年迁出」，第 94 问甲，2026-11-18）；204：神谕牌记完成时实际发的神性与奖池那一件的句柄（C3 第 7 步 7-3 甲，2026-11-17）；203：落叶之地加神话叶子保底的天使与途径（数值统一调，用户 11-13）；202：神谕牌同时只开一张、期限一次临世（牌删期限，加结算过与恩赐那一件；用户 11-12）；201：内容审核第 1 批补大赦民心回暖（城的年账加大赦到哪回合）、第 2 批案的处理（差事记出自哪卷案、案记谁拟的与哪回合拟的）、第 7 批删 4 个效果动词（ExtraAction、Recast、PayTroops、EnemyDuel，后面的序号前移，存着的效果读回来会错位，2026-11-12）；200：内容审核第 1 批 敕令（城的年账加赈灾到哪回合、案加巡察一事查过没有与查出不实、故人档案加追授的爵与赐葬，2026-11-12）；199：C3-9 外神征兆那年就挑好落地格（`FOuterArrivals::NextTile`）。198：2.0 落地 C1-7 群聊工作台一次换版（对话改成「场」：种类、议题、在场的人与立场、群文件、公告、喜怒不形于色、定下来的处理；每句记引用、立场、动作、王的脸色、提的办法；指令加「群聊」，2026-11-12）；197：删城墙（用户 11-11 定甲：城墙线三级删了，城防改由星给全国每座城；兴趣「守卫」删了；旧档里的城墙楼读回来认不出，2026-11-11）；196：2.0 落地 C2 一次换版（权能加看这个人与加价计数，2026-11-11）；195：2.0 落地 C1 一次换版（C1-1 世界加临世一段 Court，2026-11-11）；194：2.0 落地 B10 亚当按国生到 N 人（文明加 bAdamDone，亚当的状态删 bBearing，2026-11-11）；193：2.0 落地 B9 收尾删神上没人写的 BanishCount（2026-11-10）；192：2.0 落地 B9-7 世界加大招状态（2026-11-10）；191：2.0 落地 B9-9 神战记是不是远征莎布（2026-11-10）；190：2.0 落地 B9-5 世界加神战（2026-11-10）；189：2.0 落地 B9-2、B9-4 神加落在哪一格、古神缠住谁，世界加外神排队，外神随机流改用来落点（2026-11-10）；188：2.0 落地 B9-3 神加外层外的外神 Id 与批次（2026-11-09）；187：2.0 落地 B8c 一次换版（外派工作 PersonJobs 从世界挪进差事账的一段 Walks；B2-7 地图南边加隐藏带子、格子的标记字节多两位、探索点记占的战场；2026-11-09）；186：2.0 落地 B8b 一次换版（地图多存每格离板块边界多近；灾害加火山、地震、火灾三种，城的灾害状态加火山活跃、焦土、矿藏露出，凶兆的年份跟着变长）；185：2.0 落地 B8 一次换版（国与国的账并成恩、怨，态度一个数；信仰摩擦、代表团、宣称、血脉几种关系删了，加驻使；意见来源加大招、删联姻血脉；盟约段的施压与议和条款换成打着的仗（战争目标、战果）；奈亚的附身记要打的国、下一次的年份；指令、敕令少了施压四道；B8 中途存的档不保证能读，2026-11-09）；184：2.0 落地 B7 一次换版（职位换成官职：旧政体的 13 种职位关系删了、官职一官一种关系、机构是关系网络的组织；编年史加「设立机构」、世界事件加「告老」；关系计数加第一次当官；2026-11-09）；183：2.0 落地 B6 一次换版（B6-1 城删信仰动荡 UnrestGod、UnrestTurn；B6-10 ~ B6-13 落叶之地删 ExploreTurns、ExtraTurns，加招叶多给的件数与品级、迷路的人 Lost；B6-14 文明进度删这一手、上一手，奏章删学者献策的星；B6-19 术式图纸删 bUnlocked；B6-23 世界删装备适性的定型段 Aptitudes；指令、项目结果、拍品、伤害类型、战斗事件几个枚举有删有加；B6 中途存的档不保证能读，2026-11-09）；182：2.0 落地 B5 一次换版（区域换成楼格：一格一栋、原地升级，FDistrict 只存楼与在里面工作的人；生产项删区域一种、目标格写在楼上；解锁种类删区域；B5 其余存档改动都算在这一版）；181：2.0 落地 B4 一次换版（关系种类删对头、宿敌、怨恨、战友、猜疑、怀念、亡配偶、政治联姻，计数删挨打、眼看着倒下、加丧偶与政治联姻；旧档里这些种类读回来没人认，2026-11-08）；180：2.0 落地 B3 一次换版（B3-6 人加出生的城；B3-9 人加角色词条；B3-11 角色档案并进人身上的一生记录、世界删 Dossiers 一段；B3-12 世界加故人 Deceased 一段；B3 中途存的档不保证能读，2026-11-08）；179：2.0 落地 B2 一次换版（B2-5 落叶删「探完再落」、记上次每年落叶的年份；B2-6 探索点删各文明的章与线索、等谁选、目标与低语的神，世界事件少了「探索请示」一项、后面的序号前移，2026-11-08）；178：2.0 落地 B1 一次换版（B2-3、B2-4 地图生成结果记树根；B0 屏障两层、人的个人账；B1 人加术式被封，世界加亚当的状态与奈亚，神删投影，存档删 bAdamSeeded，权能枚举换了、指令加无处不在、世界事件与编年史加解封，随机流加奈亚，2026-11-08）；177：2.0 落地 D1 ~ D4 一次换版（D1 删响动、清醒度、精力与劳累、神选等；D2 删政体、教会教派、圣训、方针、志向、传颂；D3 删神的特色、相邻缓存、买地；D4 删瘟疫与闭城、四种探索点，产出少了信仰一轴，2026-11-08）；176：神授（人加 bGranted、bPostLocked，2026-11-01）；175：谋划的献策（奏章加 Scheme 与 Bundle，2026-11-01）；174：神谕重构（`FOracleGoal` 加相对自身的底数，`FOracleSeat` 加注视座与发过的模板，线加「注视」，种类加「履约」，L9c 神谕重构）；173：神谕的阶梯（`FOracleGoal` 加这一阶、交战对象、作罢，L9c 神谕过期）；172：私下买卖删了（指令 TradeItem、世界事件 ItemTraded 两个枚举少一项，后面的序号前移；L9c 货物流通收拢 G2）；171：装备适性（L9c）：世界一段 Aptitudes（神赐定型了的人的八个档）；170：交易第二轮（L9c）：世界一段 Commerce 加拍卖会的城、寄卖、个人身上的奇珍；169：交易与拍卖（第一版落地 L9c）：道具记指向的内容（图纸抄本抄的术式）、图纸记是不是抄本得来的、世界一段 Commerce（供需系数、拍品、出价、下一场）；168：角色档案的条目删了嵌入向量（本地模型与嵌入 2026-10-29 用户定去掉）；167：删大模型的个人记忆（世界一段 ModelMemory，旧的一文明一请求 2026-10-29 删了，角色档案接替）；166：人删了传教暂停（`FPerson::bPreachPaused`，2026-10-29 用户定删死状态）；165：角色档案（世界一段 Dossiers，第一版落地 L8b-6）；164：决策记录记是不是大模型挑的（`FAIRecord::bModel`，第一版落地 L8b-2）、差事记规划网的子目标与做法（L8b-3）、对话（世界一段 Dialogues，L8b-5）；163：城里挂着的打造记出钱的人（`FActiveProject::Patron`，个人持有打造，第一版落地 L8c6-6）；162：神谕记小阿卡纳的点数（`FOracleTask::SuitPips`，第一版落地 L8c5t）；161：王的状态加别国的王这回合花的精力（第一版落地 L8c5）；160：个人目标（关系网络加「个人目标」模块的种类；决策记录一段加个人目标定下的回合、要重想的人，第一版落地 L8c4）；159：规则兜底的决策记录（世界一段 AIRecords，每人最近几次、每次前 3 名，第一版落地 L8c3）；158：神今年给出去的神性从神谕挪到神性流动（世界一段 GodGiving，恩赐也记进去，2026-10-26）；157：主角的能力删了回望、预兆（能力的状态少了看过的预兆、回望过的条目，冷却按下标存的能力少了三种；用户 2026-10-26 定，回溯也删了：读档就是普通读档）；156：施压记录加反要求（L7a 待审 g14，2026-10-26）；155：战斗补充（第一版落地 L7b：心气的崩溃与振奋、战斗加的恐惧、小队集火、城破处置记录）；154：剧情（第一版落地 L8a：剧情记录记触发的 Id、计数与张力，删「认识」的记录，加标签、本朝史、结局的死因）；153：族群与营地（第一版落地 L5c：删人的呓语来源与回合、入城队列挪进关系网络，神记从犹格文明拿到的理性，随机流「游荡」退役）；152：外交（第一版落地 L7a：代表团、协议搬进关系网络，交易提议改成文书，FCivilization 删这三样；盟约一段：施压、召集、议和条款）；151：探索（第一版落地 L5d：探索点与落叶之地取代藏宝点与神迹闯关进度、神迹被谁拿走，文明删闯关进度与神迹术式）；150：神谕重写（第一版落地 L5b：神谕的座、三选一、神选、欺瞒、反噬减产，删仪式献祭与城的祈愿，随机流加「神谕」）；149：灾害（第一版落地 L7c：瘟疫、旱灾、沃土、闭城、染病的人、凶兆，随机流加「灾害」）；148：理性之树与神性（第一版落地 L5a：人的神性上限、神的出生上限，删散落神性与融合体计时、犹格之力）；147：三级持有（第一版落地 L4：城的年账、罚俸、查出的贪污、建城规划，奏章的提议带对象城）；146：听令、王与城主、政体（第一版落地 L3d：国策取代方略与方针、文明删方针字段，敕令记抗旨与保他，讨价还价记保谁，派系的不满）；145：奏章（第一版落地 L3c）；144：敕令（冷却、年号、谋划、许诺）与外派工作对应的差事（第一版落地 L3b）；143：王的精力与劳累、折寿、各国传颂点数（第一版落地 L3a）；142：时代记下各时代已经升到那一阶的人（3 个人晋升进下个时代，第一版落地 L2d）；141：删地块的魅力（魅力整套删了），改良与地块动作改成差事（第一版落地 L2a-5）；140：星位图的这一手、上一手、志向（研究队列删了），随机流加「星位图」（第一版落地 L2a-4）；139：星位图换成星座版（文明进度里记的节点 Id 全换了，第一版落地 L2a）；138：文书（第一版落地 L1c）；137：差事、随机流加「差事」（第一版落地 L1b）；136：国库搬进持有的账，城、人也能持有（第一版落地 L1a）；135：城记攻城开始的回合与攻方（守住了城，补完 C3c）；134：讨价还价的条件记要的东西（补完 C3b-2）；133：道具加主人、位置加「带在身上」（个人持有，补完 C3b-0）；132：删主角能力的状态（冷却、归来次数、主角响动、情报到期、去过的格、关在门里的人、回溯回合、额外视野）与失控（`FPerson::bRogue`），响动来源去掉失控、主角两项；131：删文明的已解锁途径（没人读）；130：天使的异化（第 6 步 6d）；129：人身上装备的词条（装备重核 6g-2）；128：装备品级换成三档、删道具的套与越级件数（装备重核 6g-1）；127：天使绑的构筑神迹（第 6 步 6c）；126：构筑神迹换成每条途径 3 座（地图上记的神迹 Id 变了，第 6 步 6a）；125：城记攻下后下的令（怀柔 / 镇压 / 教化，第 5 步 5k）；124：城记教义建筑的改建（第 5 步 5j）；123：组织记途径与教义（教会、教派，第 5 步 5j）；122：城记家主选的方略（世袭贵族制，第 5 步 5i）；121：拆掉宗教体制，文明只记政体与它的换体制回合，教义改名圣训（第 5 步 5e）；120：删文明的万神殿信条与到过的最高序列，信条改成本神教义记在方略里（第 5 步 5c）；119：政体与政令换成体制（文明的政体、宗教体制、换体制的回合、方略），君主写进关系网络的职守「君主」（第 5 步 5b）；118：城主从城上的字段搬进关系网络的职守「城主」（第 5 步 5a）；117：关系网络的城节点、组织的资产「控制」（骨架-领地，第 5 步 5-0）；116：装备两格（武器 · 防具）、人身上的术式兵种掩码删了（第 4 步 4c）；115：状态词条改名、合并（效果实例里存的状态名变了，第 4 步 4a）；114：关系种类「受封」、侍奉计数（新晋升条件，重做落地 3c-2c）；113：关系网络的神对人、兴趣节点（神注视，重做落地 3c-2a）；112：序列重排（凡人 · 信徒 · 司祭 · 主教 · 天使 · 准神 · 神，重做落地 3b）；111：世界时代，删每个文明的时代与屏障的兜底时代（重做落地 3a）；110：删人的罢工标记（重做落地 2e）；109：组织表（家族，重做落地 2d）；108：关系值、信仰摩擦进关系网络的国际关系，删厌战（重做落地 1g）；107：删皈依神启的回合计数（重做落地 1h）；106：听令的待答复条件（重做落地 1e-3b）；105：删城的忠诚度（1e-2b）

	/**
	 * ⭐ 把一局的完整状态写进 / 读出 Ar（实现在 XWWorldSave.cpp）。
	 *
	 * 【存什么】所有「下一回合会被读到」的状态：地图与生成结果、实体 / 城 / 区域 / 神 / 回合 /
	 *   认知 / 理性池 / 道具、各类在途工作与账本、响动与犹格、AI 战略状态与劳力持有、
	 *   上一回合的战斗与城防报告（AI 战略层先于战斗结算读它们）、编年史、占位表、随机数流。
	 * 【不存】纯日志与证据（决策记录、产能总账、若干只在本回合内先清后写的报告）。
	 * 【⚠️ 规则参数不存】（用户 2026-09-17 定 B）读档后用代码当前值。
	 *   为防止参数结构变了还读旧档，存一个参数结构指纹，对不上就拒绝读。
	 *   唯一例外是 CivBirthParams.bHumanEmergence：它是「真开局」打开的开局方式，不是可调规则。
	 *
	 * ⚠️ 读档必须在一个**全新构造**的 FXWWorld 上调：Reset() 并不清所有成员。
	 * @return 读档时版本或指纹不符返回 false（此时世界处于不可用状态）
	 */
	bool SerializeState(FArchive& Ar, TArray<TPair<FString, int64>>* OutSectionOffsets = nullptr);

	/** 规则参数结构的指纹（各参数结构 sizeof 的组合）—— 参数结构增删字段时会变 */
	static uint32 GetRuleParamsFingerprint();

	// --- 回合 ---------------------------------------------------------

	/** 开局。会挂好回合钩子并做第一次视野刷新 */
	void StartGame();

	/** 推进到下一回合（会走完所有阶段） */
	void AdvanceTurn();

	/** 补跑这回合停下的规则兜底（AI 第 g2 步）。没停着就什么都不做 */
	void RunHeldRules(const FRuleSkip& Skip);

	int32 GetCurrentTurn() const { return TurnManager.GetCurrentTurn(); }

private:
	/** ⭐ `MovePersonTo` 的本体 —— ⚠️ 别直接调，外面那层还要带走伤员 */
	bool MovePersonToInternal(FPersonHandle Person, int32 GoalTile);

	/**
	 * ⭐⭐ 把 `FromTile` 上**同文明的重伤者**一起挪到 `ToTile`（阶段 5）。
	 *
	 * ⚠️ 只在 `MovePersonTo` 真的发生了移动之后调 ——
	 *    ⭐ 收在一处，⚠️ 免得哪条 `return true` 的路径漏掉（那不会报错）。
	 */
	void CarryFallenAlong(int32 FromTile, int32 ToTile, FCivilizationHandle Civ);

	/** 回合开始时：恢复移动力、刷新所有认知 */
	void OnTurnBegin(int32 Turn, ETurnPhase Phase);

	/**
	 * 阶段③ 各文明结算：市民自动派工 → 产出 → 增长 → 理性恢复 → 神性压力。
	 *
	 * 顺序有讲究：先派工才有产出，有产出才谈得上增长；
	 * 神性压力放在理性恢复之后，否则刚汲取的理性要等下一回合才算数。
	 */
	void OnCivilizationResolution(int32 Turn, ETurnPhase Phase);

	/** 国库累积与维护费。⚠️ 金币耗尽时会强制拆建筑（L3-2） */
	/**
	 * 建城后把**城市中心**变成一个真的区域，并给首都装上宫殿。
	 *
	 * ⚠️ 城市中心此前是隐式的，但建筑必须挂在区域上，
	 *    而宫殿是一栋真实的建筑（带安抚物格子）。
	 */
	void GrantCityCenterAndPalace(FCityHandle City);

	void TickTreasuries();

	/** ⭐ 三棵树的研究推进（M4） */
	void TickResearch(FCivilizationHandle Civ, const FYields& CivYields);


	FResearchTurnReport LastResearchReport;

	/** ⭐⭐ 编年史（M8.5）。⭐ 全留 —— ⚠️ 它是这一局的产出物 */
	FChronicle Chronicle;

	/** ⭐⭐ 产能总账（M8.3-8）。⏳ 不进存档 */
	FProductionLedger ProductionLedger;

	/**
	 * ⭐⭐ 一整局被**强拆**了几栋楼（M8.7-1）—— ⚠️ 还不起维护费那条路。
	 *
	 * ⚠️⚠️ 加这一栏是因为拆楼**以前完全不可见**：⭐ 一栋楼凭空消失，
	 *    而它带走的是**专家岗位**（岗位来自建筑，不是区域）。
	 * ⏳ 不进存档 —— ⭐ 它是观测量，不是状态。
	 */
	int32 ForcedSaleCount = 0;

	void BindTurnHooks();

	FWorldGenResult GenResult;
	FEntityRegistry Entities;
	FCityRegistry Cities;
	FDistrictRegistry Districts;
	FGodRegistry Gods;
	FTurnManager TurnManager;
	FMapOccupancy Occupancy;
	FKnowledgeSystem Knowledge;
	FReasonPool ReasonPool;

	/** 世界种子（地图种子 ^ 0x5EED5EED） */
	int32 WorldSeed = 0;

	/** 按用途分开的随机流（下标是 `EXWRandom`） */
	FRandomStream RandomStreams[(int32)EXWRandom::Num];

	/** 每条流按「世界种子 + 用途 + 回合」重新播种：开局（回合 0）与每回合开始 */
	void ReseedRandom(int32 Turn);

	bool bHooksBound = false;
};
