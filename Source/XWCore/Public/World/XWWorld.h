// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Entity/EntityHandles.h"
#include "Entity/CityTypes.h"
#include "Entity/DistrictTypes.h"
#include "Movement/MovementRules.h"
#include "Vision/VisionTypes.h"
#include "World/LandmarkTypes.h"
#include "Entity/SequenceTable.h"
#include "World/CityPass.h"
#include "Core/XWRandom.h"
#include "Entity/ExperienceTypes.h"
#include "Entity/AuthoredCharacter.h"   // 出生池
#include "Entity/CityRegistry.h"
#include "World/Chronicle.h"
#include "Entity/DistrictRegistry.h"
#include "Entity/EntityRegistry.h"
#include "MapGen/WorldMapBuilder.h"
#include "Movement/MapOccupancy.h"
#include "Turn/TurnManager.h"
#include "Vision/CivilizationKnowledge.h"
#include "World/FaithParams.h"
#include "World/Monsters.h"
#include "World/BorderParams.h"
#include "World/BattleEffects.h"
#include "World/BattleZones.h"
#include "World/CityGrowthParams.h"
#include "World/RegimeParams.h"
#include "World/UnitActionParams.h"
#include "Entity/GodRegistry.h"
#include "World/LoyaltyParams.h"
#include "World/Obedience.h"
#include "World/DivineStateParams.h"
#include "World/PantheonParams.h"
#include "World/SerenityParams.h"
#include "World/TradeRoutes.h"
#include "World/OuterGods.h"
#include "World/CombatParams.h"
#include "World/Items.h"
#include "World/Exploration.h"
#include "World/WonderParams.h"
#include "World/SkillResearchParams.h"
#include "World/CraftingParams.h"
#include "World/EquipmentParams.h"
#include "World/CivBirthParams.h"
#include "World/DivinityFlow.h"
#include "World/AIUtility.h"
#include "World/SequenceParams.h"
#include "World/ResourceTypes.h"   // FGroundLoot
#include "World/Oracles.h"
#include "World/DiplomacyParams.h"
#include "World/Network.h"
#include "World/Era.h"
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
#include "World/CityPlans.h"
#include "World/Disasters.h"
#include "World/Pacts.h"
#include "World/Morale.h"
#include "World/Captives.h"
#include "World/Commands.h"
#include "World/WorldEvents.h"
#include "World/RuleStats.h"
#include "World/AIParams.h"
#include "Entity/AppearanceTypes.h"
#include "World/ReasonPool.h"
#include "World/Holdings.h"
#include "World/Errands.h"
#include "World/Documents.h"
#include "World/Dialogue.h"
#include "World/ExperienceParams.h"
#include "World/AgingParams.h"
#include "World/YogStartParams.h"
#include "Story/StoryEngine.h"
#include "World/WorldScratch.h"

class FMapGenContext;
struct FYields;
struct FYieldTable;
class FProgressTreeSet;
struct FRuleSkip;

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
 *   **感知归认知，执行归真相**（见 GetBelievedMapOf；规则正本在视野与认知卡「只读认知」）：
 *
 *     感知类判断（那边有没有资源、那块地能不能建城）→ 本国认知地图：
 *       `GetBelievedMapOf(Civ)` 与 `GetKnowledge(Civ)->GetBelievedMap()` 等价，同时要迷雾三态的直接拿认知对象。
 *       现在读它的：选城址的地块部分与建城复查、城址分、探路边缘、改良目标、闯神迹找神迹、观察层、扩边。
 *     城、领土、探索点认知里不存 → 读现状，但只算本国见过 / 认得的（`IsExplored`、`XWExploration::IsKnownBy`）：
 *       宣战目标（`XWPacts::PickGoal`）、王的开战理由「争东西」、出征认巢穴格、找敌人只认看得见的、传教、商路、交易挑城。
 *     自家领土上的事实结算（改良建好没、相邻加成多少）→ `GetMap()`
 *
 *   例外（读真相）：寻路花费、站不站得上去、高度层与带子 —— 静态地理，认知地图不抄；
 *     扩边在本国还没开认知时退回真相；见过的格上是谁的城、谁的领土读现状。
 *
 *   ⚠️ AI 的感知判断要是直接读了真相，认知照常刷新、测试照常全绿，看不出来 —— 加 AI 判断时读认知。
 * ============================================================================
 */
class XWCORE_API FXWWorld
{
public:
	FXWWorld();

	/**
	 * 用地图生成的结果开一局。
	 *
	 * @param PeoplePerCivilization 每个文明在起始点附近放几个人（验证移动与视野用）
	 */
	void InitializeFromGeneration(const FMapGenContext& Context,
		int32 PeoplePerCivilization = 3);

	/**
	 * **真开局**。
	 *
	 * > 用户原话：「开局什么都没有，开局之后才开始有人类活动……
	 * >   第一个外神来到，才会开始（形成文明和建城）」
	 * > 「**亚当开局在地球上，第一批人类都是亚当生的**」
	 *
	 * ```
	 * 回合 0   地球上  犹格 + 亚当（第一位准神，黑山羊特质）
	 *                  没有人类、没有文明、没有城
	 *          宇宙    所有神都在场外，正一位位靠近
	 *          屏障    立着
	 * ```
	 *
	 * 与 `InitializeFromGeneration` 的关系：**那个入口原样保留**。
	 *    它是测试与调试用的"直开局"（一上来就有文明、有人、有神）——
	 *       159 条测试里一大批依赖它，把它改掉会搅出一片
	 *          与本次改动毫无关系的红。
	 */
	void InitializeNewGame(const FMapGenContext& Context);

	/**
	 * **亚当** —— 第一位准神（黑山羊特质），玩家是第二位。
	 *
	 * 他的作用是**生人**：世界观文档 四「亚当通过自我交合，
	 *    将理性再度分化，诞生了人类」。
	 *
	 * 只有真开局才有；⏳ 直开局里是空句柄。
	 */
	FPersonHandle Adam;

	// 出生池与游标 —— 游标只增不减，"用过的不再用"
	TArray<FAuthoredCharacter> BirthPool;
	int32 BirthPoolCursor = 0;


	/** 池子耗尽的那一行日志只打一次 —— 每回合刷屏没有意义 */
	bool bBirthPoolExhaustedLogged = false;

	bool IsValid() const { return GenResult.IsValid(); }
	void Reset();

	// --- 各子系统 -----------------------------------------------------

	/** 真实地图。AI 不该读这个，见类注释 */
	const FWorldMap& GetMap() const { return GenResult.Map; }
	FWorldMap& GetMapMutable() { return GenResult.Map; }

	const FHexGrid& GetGrid() const { return GenResult.Map.GetGrid(); }
	const FWorldGenResult& GetGenResult() const { return GenResult; }
	/** 场景测试放神迹、给神迹配术式用 */
	FWorldGenResult& GetGenResultMutable() { return GenResult; }

	FEntityRegistry& GetEntities() { return Entities; }
	const FEntityRegistry& GetEntities() const { return Entities; }

	FCityRegistry& GetCities() { return Cities; }
	const FCityRegistry& GetCities() const { return Cities; }

	/**
	 * 神的注册表。
	 *
	 * 神是**一等实体**—— 文明灭亡后神还在，只是变成无主。
	 */
	FGodRegistry& GetGods() { return Gods; }
	const FGodRegistry& GetGods() const { return Gods; }


	FDistrictRegistry& GetDistricts() { return Districts; }
	const FDistrictRegistry& GetDistricts() const { return Districts; }

	/**
	 * 三棵树的内容表。
	 *
	 * ⚠️ 各处都从这里拿，别直接调 GetPlaceholderTrees() —— 换内容表时漏掉一处，
	 *    症状是"有的地方认得这个科技，有的地方不认得"。
	 */
	const FProgressTreeSet& GetTrees() const;

	/**
	 * 地块变了 → 把**它和它的邻居**的魅力度标脏。
	 *
	 * 要标邻居，是因为魅力度算的是"周围有什么" ——
	 *    只标自己的话，建一座矿山不会让**周围**变难看，
	 *    而那恰恰是这条规则的全部意义。
	 */

	// -----------------------------------------------------------------
	// 出生池 —— 亚当先把工坊里做好的那批人生出来
	// -----------------------------------------------------------------
	//
	//   设定：先在工坊做好 300 个角色，亚当生的就是他们；
	//      这批用完之后**回退到随机生成**。
	//
	//   池子由 **`XW` 层灌进来** —— `XWCore` 不依赖 `Json` 模块，
	//      读 `Saved/XW/Characters.json` 这件事只能在表现层做。
	//      所以这里只有"收下一份名单"，没有"去哪儿读名单"。

	/**
	 * 亚当的名字 —— **只此一处**。
	 *
	 * 它同时被三个地方用：开局造亚当、从出生池里把他挑出来、
	 *    以及名字表的排除断言。写成三个字面量的话，
	 *    改了一处忘了另一处**不会报错** —— 只会表现为"世界上有两个亚当"。
	 */
	static constexpr const TCHAR* AdamNameKey = TEXT("Name.Adam");   // 文字表的键（Content.csv）；名字表那边写的是同一个键


	/**
	 * 工坊里那条「亚当」—— **他不是亚当的孩子**。
	 *
	 *   亚当是开局就有的，不是放进去的。
	 *   不挑出来的话他会排在出生池里被亚当**生出来** ——
	 *      世界上就有两个亚当，而这件事不报错。
	 *
	 *   挑出来之后还有用：开局造亚当时**直接用他的数值与外观**，没有才随机滚。
	 *
	 * ⚠️ 由 `SetBirthPool` 填 —— 所以它必须在 `InitializeNewGame` **之前**调。
	 */
	TOptional<FAuthoredCharacter> AuthoredAdam;


	/** 正在跑的贸易路线 */
	TArray<FTradeRoute> TradeRoutes;


	// 特质归下面那张**全局道具表** `Items` 管（Category = "Trait"）——
	//    「有限、可抢、能当道具揣着」三件事共用一套搬运与审计。
	//    特质只在**旧日→古神**那一刻产生：没有古神就没有准神。

	/**
	 * **世界上所有道具**。
	 *
	 * 各类道具共用这一处：**审计与搬运各只写一次**，加一类道具不需要新容器、新审计分支、新存档字段。
	 */
	FItemRegistry Items;

	/** 持有的账：国库、城、人的金币、神性、信仰余额与流水 —— 规则在 `World/Holdings.h` */
	FXWHoldings Holdings;

	/** 差事：派出去办的事，进行中的与结束的都留着 —— 规则在 `World/Errands.h` */
	FXWErrands Errands;

	/** 文书：一个人说出口的话和他心里的那一半，奏章、神谕、对话、心声共用 —— 规则在 `World/Documents.h` */
	FXWDocuments Documents;

	/** 探索点与落叶之地（合并原挖宝与神迹闯关）：按生成顺序 —— 规则在 `World/Exploration.h` */
	FWorldExploration Exploration;

	
	/** 犹格的理性储备。活人越多，它越少 —— 「文明越繁盛，犹格越疯」 */
	/**
	 * 模拟用的随机流，按用途分开（`Core/XWRandom.h`）。
	 *
	 * ⚠️ 一切影响世界状态的掷点**都必须走它** —— 碰任何全局随机（FMath::Rand）都会让
	 *    「同种子必出同一局」当场作废。每条流每回合开始按「世界种子 + 用途 + 回合」重新播种。
	 */
	FRandomStream& GetRandom(EXWRandom Purpose) { return RandomStreams[static_cast<int32>(Purpose)]; }
	const FRandomStream& GetRandom(EXWRandom Purpose) const { return RandomStreams[static_cast<int32>(Purpose)]; }

	/** 世界种子：开局时由地图种子定，存档里存着；要「一辈子不变的随机」（外观、开局候选）时拿它做散列 */
	int32 GetWorldSeed() const { return WorldSeed; }

	FReasonPool& GetReasonPool() { return ReasonPool; }
	const FReasonPool& GetReasonPool() const { return ReasonPool; }


	/**
	 * 决策记录—— 最近 N 回合，每个文明每层每城一条。
	 *
	 */

	/**
	 * 编年史—— **一份可读的历史**。
	 *
	 * 与决策记录不同：那是**过程**（留 20 回合、不进存档），
	 *    这是**产出物** —— 玩家最后带走的就是它（全留 + 进存档）。
	 */
	FChronicle& GetChronicle() { return Chronicle; }
	const FChronicle& GetChronicle() const { return Chronicle; }


	/**
	 * 一个人死了 / 被献祭。
	 *
	 * ⚠️ 会先把他持有与绑定的理性**归还犹格**，再移除实体。
	 *    顺序反了那份理性就永远丢了，守恒会悄悄破掉。
	 *
	 * **他身上的特质有去处**：
	 *
	 * ```
	 * 有杀死者  →  特质**转进杀死者的道具栏**（拿到 ≠ 容纳）
	 * 没杀死者  →  回到"可抢"
	 * ```
	 *
	 * 不处理的话特质会锁在死人的句柄上（`IsAvailable()` 恒为 false），「杀掉对方的准神来抢特质」就不成立。
	 *
	 * @param Slayer 杀死他的人。⏳ 判定是**打出最后一击的那个**。
	 */
	bool KillPerson(FPersonHandle Person, FPersonHandle Slayer = FPersonHandle(), FName Cause = NAME_None);   // Cause：死因，给死亡通知（`XWEvents::NoteDeath`）

	FTurnManager& GetTurnManager() { return TurnManager; }
	const FTurnManager& GetTurnManager() const { return TurnManager; }

	const FMapOccupancy& GetOccupancy() const { return Occupancy; }

	/** 只给需要把人从地图上摘掉的少数几处用 */
	FMapOccupancy& GetOccupancyMutable() { return Occupancy; }
	const FKnowledgeSystem& GetKnowledgeSystem() const { return Knowledge; }

	/** 新文明诞生时要给它开一份认知快照—— 不开的话它对世界一无所知，且不报错 */
	FKnowledgeSystem& GetKnowledgeSystemMutable() { return Knowledge; }

	const FCivilizationKnowledge* GetKnowledge(FCivilizationHandle Civ) const
	{
		return Knowledge.Find(Civ);
	}

	/**
	 * 某个文明**以为的世界**。
	 *
	 * ⚠️ **AI 做「感知类」判断必须用这个，不能用 GetMap()。**
	 *    感知类 = 「那边有没有资源」「那块地能不能建城」这种**关于未知区域**的判断。
	 *    用真相的话，AI 会发现它从没探索过的东西 ——
	 *    「AI 会误判」就变成「AI 偶尔会误判」，而那比完全不误判更糟：
	 *       行为不可解释，也就没法调。
	 *
	 * **反过来，在自家领土上「执行动作」应当用 GetMap()**：
	 *    改良建好没有、区域相邻加成算多少、市民这一格产出多少 ——
	 *    那些是事实结算，不是感知，而且自家地块本来就一直可见。
	 *
	 * 没有认知记录时返回 nullptr，**不退回真相** ——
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

	/** 边界扩张：文化自动扩张与金币购买。两条路规则不同，见 CityBorders.h */
	FBorderParams BorderParams;
	FCityGrowthParams GrowthParams;
	FDistrictParams DistrictParams;
	FUnitActionParams UnitActionParams;


	/** 体制（政体、宗教体制）的可调参数 */
	FRegimeParams RegimeParams;

	/** 掷安抚物的可调参数 */

	/** 贸易的可调参数 */
	FTradeParams TradeParams;

	/** 构筑神迹 · 区域项目的可调参数（读 XWParams） */
	FWonderParams WonderParams;
	FSkillResearchParams SkillResearchParams;
	FEquipmentParams EquipmentParams;
	FCraftingParams CraftingParams;

	/** 星空谱布局的可调参数 */
	FPantheonParams PantheonParams;

	/** 神的状态机与神谕的可调参数 */
	FDivineStateParams DivineStateParams;

	/** 忠诚度的可调参数 */
	FLoyaltyParams LoyaltyParams;

	/** 安宁度。`bEffectsEnabled` **默认关** —— 见 `Serenity.h` */
	FSerenityParams SerenityParams;

	/** AI 要不要自己开贸易路线 */
	bool bAITradePlanning = true;

	/**
	 * AI 要不要自己派人去改良地块。
	 *
	 * 与 bAIBuildPlanning 同一个理由：调试面板要能关掉它，
	 *    否则手动驱动会被 AI 抢着做。
	 */
	bool bAIImprovePlanning = true;

	/**
	 * AI 要不要自己往生产队列里下单。
	 *
	 * 默认**开** —— 关着的话建造系统在长跑里等于不存在，
	 *
	 * 调试面板会把它关掉：面板存在的意义就是手动驱动，
	 *    AI 一直在抢区域名额的话，手动那条路根本走不到。
	 */
	bool bAIBuildPlanning = true;

	// 开局时犹格手里的理性总量在参数表 `Reason.Total`

	/**
	 * 每位神开局有多少自己的理性 —— **0**：神开局没有理性。
	 *
	 * 这个 0 不是"还没配"，是**设计**：开局给它理性，
	 *    等于白送一段驯化进度。
	 *
	 * ⚠️ 没有理性也不会陨落 —— 别加「理性归零 → 自我崩解」这条规则：所有神开局都是 0，
	 *    **第一回合结算时八位神会全部当场陨落**，且不报任何错。
	 */
	float InitialGodReason = 0.0f;

	/**
	 * 一位起始神开局持有多少神性。
	 *
	 * ⏳ 占位 1000 —— 于是开局清醒度 = 100/1000 = **0.1，落在档 0（嘶吼）**，
	 *    正对上「旧日语无伦次」。
	 *
	 * ⚠️ 这个字段**不能是 0**：清醒度是 `理性 / 神性`，
	 *    0 会让每位神一开局就是古神，而且是**静默地**发生。
	 */
	float InitialGodDivinity = 1000.0f;

	/** 外神逼近与降临的可调参数 */
	FOuterGodParams OuterGodParams;

	/** 文明生灭的可调参数 */
	FCivBirthParams CivBirthParams;

	/**
	 * ⏳ 战斗与人口维护费的可调参数。
	 *
	 * 演算规则是**占位**的（先用最简单的攻防血速）——
	 *    设计者那套来的时候，换掉的应该只有演算那一段。
	 */
	FCombatParams CombatParams;

	/** 巢穴参数 */
	FMonsterParams MonsterParams;

	/** 传教参数 */
	FFaithParams FaithParams;

	/** 中立怪物的巢穴（进存档） */
	TArray<FMonsterNest> MonsterNests;

	/** 下一次补巢穴的回合；INDEX_NONE = 还没放开局那批（进存档） */
	int32 NextNestTurn = INDEX_NONE;


	/**
	 * 最小版「AI 会去打」的总开关。
	 *
	 * 与 bAIBuildPlanning 同一个理由：调试面板要能关掉它，
	 *    而测试要能在一个**没人主动开战**的世界里单独验演算器。
	 */
	bool bAIWarPlanning = true;


	/** 上一次建城是哪一回合 —— 冷却用，免得同一回合连开好几座 */
	int32 LastCityFoundedTurn = -1000;

	/** 战斗区域与出手队列（`World/BattleZones.h`）。进存档 */
	TArray<FBattleZone> BattleZones;

	/** 推进队列时的重入闸（失控者自动行动里又打了人）。不进存档 */
	bool bAdvancingBattleZones = false;

	/**
	 * 术式挂在人身上的状态、修正、触发器。跨世界回合保留，每回合结算时剩余回合减 1；
	 * 人死了他身上的全部移除。进存档。执行见 `World/EffectExecutor.h`。
	 */
	FBattleEffects Effects;

	/** 这一次出手里谁打了谁（攻, 受），出手结束时 `XWCombat::FlushHits` 进队列；不进存档 */
	TArray<TPair<FPersonHandle, FPersonHandle>> PendingHits;

	/** 这一下出手里被打空的怪物（怪物, 击杀者）：出手收尾时 `XWMonsters::ResolveDeaths` 处理（不进存档，出手之间永远是空的） */
	TArray<TPair<FPersonHandle, FPersonHandle>> PendingMonsterDeaths;

	/** 怪物死亡的说明（给命令行打印；`XWCombat::Act` 开头清空；不进存档） */
	TArray<FString> MonsterDeathNotes;

	/** 场景测试用：术式几率一律当 100%（不进存档，游戏里永远是 false） */
	bool bDebugSkillsAlwaysFire = false;

	/** 场景测试用：写死的术式槽每回合不卸（不查解开 / 兵种；不进存档，游戏里永远是 false） */
	bool bDebugKeepSkillSlots = false;

	/** 场景测试用：伤害那一掷固定成这个数（< 0 = 照常掷；不进存档，游戏里永远是 -1） */
	float DebugFixedDamageRoll = -1.0f;

	/** 指令日志（`World/Commands.h`）：`XWCommand::Issue` 每下一条记一条。只在内存里、**不进存档**；游戏层每回合把新的追加写文件 */
	TArray<FCommandLogEntry> CommandLog;

	/** 最近发生的事：只留最近 `AIParams.EventKeepTurns` 回合，不进存档。由 `XWEvents::Note` 写 */
	TArray<FWorldEvent> RecentEvents;

	/** 规则兜底的统计（不进存档）：每个文明下了几条令，观察层累计耗时与跑了几回合 */
	TMap<FCivilizationHandle, FRuleStats> RuleStats;
	double RuleObserveSeconds = 0.0;
	int32 RuleTurns = 0;
	/** 听令的讨价还价：开了条件、等玩家答复的人（这一回合内有效，回合开始清掉；进存档） */
	TMap<FPersonHandle, FPendingBargain> PendingBargains;
	/** 关系网络：每人一本关系簿、旧账、写关系时记下的名字；进存档。读写只走 `XWNetwork`（`World/Network.h`） */
	FRelationNetwork Network;

	/** 世界的时代（全世界共用、只进不退；骨架「时代表」，`XWEra`） */
	FWorldEra Era;
	/** 主角的犹格·索托斯的能力：心声开关、冷却、这一回合开的面板、看过的预兆、亲临的那一格、回望过的事（读写走 `XWYogAbilities`） */
	FWorldYogAbilities YogAbilities;
	/** 亚当：救出没有、还在不在生、看护者、救主角的冷却（读写走 `XWAdam`） */
	FWorldAdam AdamState;
	/** 奈亚：藏了什么、附身记录（读写走 `XWNyarlathotep`） */
	FNyarlathotepState Nyarlathotep;
	/** 外神排队来：下一位是谁、哪年落地、第几批（读写走 `XWOuterGods`） */
	FOuterArrivals OuterArrivals;
	/** 神战：正在打的每一场（读写走 `XWGodWar`） */
	FGodWars GodWars;
	/** 大招：今年开了神话形态的人（读写走 `XWUltimates`） */
	FUltimateState Ultimates;
	/** 敕令：各国每道敕令上次下的回合、年号、谋划、过审许诺（读写走 `XWEdicts`） */
	FWorldEdicts Edicts;
	/** 奏章：奏章记录、代批的分工、年终奏报比的去年（读写走 `XWMemorials`） */
	FWorldMemorials Memorials;

	/** 派系的记账：拥立谁、反扑到哪回合、联名上书递了没有（组织、成员、不满在关系网络，读写走 `XWFactions`） */
	FWorldFactions Factions;
	/** 临世走到哪了（存档） */
	FCourtSession Court;
	/** 上交、俸禄：每座城的年账、罚俸、查出的贪污（余额在持有的账，读写走 `XWRevenue`） */
	FWorldRevenue Revenue;
	/** 建城规划：每座分城王定的规划、城主献策那一份（读写走 `XWCityPlans`） */
	FWorldCityPlans CityPlans;
	/** 灾害：每座城的瘟疫、旱灾、沃土、闭城，在路上染病的人，各国今年算过的凶兆（读写走 `XWDisasters`） */
	FWorldDisasters Disasters;
	/** 外交的盟约：施压（博弈升级）、待答复的召集、挂着的议和条款（同盟、藩属、禁运、互市、借贷在关系网络，读写走 `XWPacts`） */
	FWorldPacts Pacts;
	/** 战斗里的心气：崩溃、振奋、战斗加的恐惧、小队集火（读写走 `XWMorale`） */
	FWorldMorale Morale;
	/** 城破处置：这一回合攻下的城、处置过没有（囚在关系网络，读写走 `XWCaptives`） */
	FWorldCaptives Captives;
	/** 下一条指令的顺序号（一局里递增） */
	int32 NextCommandSeq = 0;

	/** 场景测试用：直接定两国之间的信仰摩擦（From, Toward → 值；现算的摩擦先看这里；不进存档） */
	TMap<TPair<FCivilizationHandle, FCivilizationHandle>, float> DebugFriction;

	/** 场景测试用：探索的骰子、落叶之地的判定与品级固定成这个值（0 ~ 1；骰面 = 1 + ⌊值 × 面数⌋；< 0 = 走世界随机流；不进存档，原挖宝那两掷） */
	float DebugExploreRoll = -1.0f;

	/** 场景测试用：灾害的每一掷（判定、传、毁改良、轻重、死人）固定成这个值（< 0 = 走世界随机流；不进存档） */
	float DebugDisasterRoll = -1.0f;

	/** 场景测试用：固定了掷值时，灾害是不是大的（1 = 大；别的 = 小；不进存档） */
	int32 DebugDisasterMajor = -1;

	/** 场景测试用：照常长岁，但不老死（一回合一年，几十回合的场景人会老死；场景默认开，写 "OldAge": true 才老死；不进存档） */
	bool bDebugNoOldAge = false;

	/** 场景测试用：不抽角色词条（词条带四维、忠诚等效果，老场景都按没有词条写的；场景默认开，写 "PersonaTags": true 才抽；不进存档） */
	bool bDebugNoPersonaTags = false;

	/** 故人：重要的人死后的一生记录，永久留；普通人死后只留名字和家谱（在关系网络里） */
	TMap<FPersonHandle, FDeceasedRecord> Deceased;

	/** 场景测试用：完美晋升那一掷固定成这个值（< 0 = 走世界随机流；不进存档） */
	float DebugPromotionRoll = -1.0f;

	/** 场景测试用：术式指令的「几率」与持续伤害的「每跳几率」那一掷固定成这个值（< 0 = 走世界随机流；不进存档） */
	float DebugOpRoll = -1.0f;

	/**
	 * **外观旁表**（人 → 外观）。
	 *
	 * **外观不放在 `FPerson` 上**，放这里 —— 三个理由：
	 *   1. 模拟层**一次都不读它** —— 产出、战斗、神性、AI 都不关心人长什么样。
	 *   2. `FPerson` 已经很胖，而外观是 18 个 `FName` + 4 个颜色；
	 *      塞进去会让**纯模拟测试也得带着外观跑**。
	 *   3. 部件目录在 `XW` 模块（依赖 Paper2D），
	 *      而 `XWCore` 存的只是**名字** —— 这层转译关系独立放着更清楚。
	 *
	 * ⚠️ 遍历前要**排序** —— TMap 的顺序不定，不排就不可复现。
	 */
	TMap<FPersonHandle, FAppearance> Appearances;


	/**
	 * **犹格的屏障**，两层：内层立着时外神落不了地；
	 * 第 `Reason.InnerBarrierLiftYear` 年内层撤去、外层开口，犹格失智两层一起撤。措辞是「撤去」不是「破碎」。
	 */
	FYogBarrier YogBarrier;

	/** 序列晋升的可调参数 */
	FSequenceParams SequenceParams;

	/** 晋升吃安抚物给的四维 */
	FPromotionParams PromotionParams;

	/** 神迹其余效果的数值 */
	FLandmarkParams LandmarkParams;

	/** 地上的资源堆（没有文明的击杀者、怪物倒下满回合自己死时的掉落；谁先站上去归谁） */
	TArray<FGroundLoot> GroundLoot;

	/** 神谕：反噬的首都减产 */
	FXWOracleState Oracles;
	/** 每位神今年从自己身上给出去的神性（神谕奖励、恩赐共用一份年度额度；`XWDivinityFlow::GetGiftBudget`） */
	FWorldGodGiving GodGiving;
	/** 规则兜底每人最近几次的决策记录（进存档；`XWAIUtility::Describe`、开发命令 `XW.AI.Why`） */
	mutable FWorldAIRecords AIRecords;   // mutable：规则兜底在常量世界里挑完也要记（只是日志与记账，不影响结果）
	mutable FWorldScratch Scratch;   // 各系统不进存档的缓存（`WorldScratch.h`）；读档时清空
	/** 对话：主角召见开的、这回合还开着的与最近关了的几场 */
	FWorldDialogues Dialogues;
	/** 角色档案：每人一生的大事，只给大模型看 */

	/** 供需涨落与拍卖会（`World/Commerce`） */
	FWorldCommerce Commerce;


	/** 宣战与议和的数值（外交） */
	FDiplomacyParams DiplomacyParams;

	/** 人的地图移动力：有效敏捷 × 序列范围 */
	FPersonMovementParams PersonMovementParams;

	/** 经历账本的数值 */
	FExperienceParams ExperienceParams;

	/** 年龄与寿命的数值 */
	FAgingParams AgingParams;

	/** 开局的数值（亚当之子几个候选、推荐几个城址） */
	FYogStartParams YogStartParams;

	/** 碎片剧情的状态：剧情的随机流、待结算的触发、发生过的记录、各文明认识谁。进存档 */
	FStoryState StoryState;

	/** 观察层的范围参数 */
	FAIParams AIParams;

	/**
	 * 回合开始先停在规则兜底之前（不进存档）。只有长跑「先停再补」与回放打开，正式游戏不停。
	 * 打开时回合开始的末尾不跑规则，只记 `bRuleAIPending`；调 `RunHeldRules` 补跑
	 */
	bool bHoldRuleAI = false;

	/** 这回合的规则兜底还没跑（`bHoldRuleAI` 时回合开始记上，`RunHeldRules` 清掉；不进存档，有它时不让存档） */
	bool bRuleAIPending = false;

	/**
	 * 托管的两个开关（都不进存档，开局与读档后由游戏模式设好）：
	 * bRulesRunPlayerCiv：犹格之国的人照规则兜底跑（派人建城、自动探索、个人行动；神授的人不归玩家）——正式游戏与托管长跑都开；
	 * bPlayerStandIn：主角由替身代办（王一级的事规则当场定、`XWAutopilot::RunTurn` 替他走临世与突发）——只有托管长跑（`XW.Sim.Autopilot 1`）与 `xw.game.autopilot 1` 开
	 */
	bool bRulesRunPlayerCiv = false;
	bool bPlayerStandIn = false;

	/** 剧情引擎开着（不进存档）。正式游戏关着；场景写 "Stories": true 才开 */
	bool bStoryEngine = false;

	/** 游戏结束：主角死了，灭亡结局（不进存档）。表现层看到它就不再结束回合 */
	bool bGameOver = false;
	/** 灭亡结局记下的：被谁杀的、死因（`KillPerson` 的 Cause：OldAge 老死、Sacrifice 献祭；空 = 有凶手算被杀，没有算其他）；不进存档 */
	FString EndingSlayer;
	FName EndingCause;


	/**
	 * 占位：文明开局的金币储备。
	 *
	 * 这是个**补丁**，不是设计。真正的问题是：
	 *    我们还没有金币的稳定来源，而文明6 的来源是**首都的宫殿**（+5 金币/回合）。
	 *    没有它，文明开局国库为 0、收入近乎 0，
	 *    于是建任何带维护费的楼都会在下一回合被强制拆掉 ——
	 *    整个建筑系统等于关闭，而且不报错。
	 *
	 * ⏳ 等首都/宫殿概念上线后，这个数应当回落甚至归零。
	 */
	float InitialTreasuryGold = 200.0f;

	// --- 高层操作 -----------------------------------------------------


	/**
	 * 这国的头：有王就是王；没有王（律令前）就是领头人 —— 首都的开国者还活着、还是本国的人就是他，
	 * 否则本国序列最高的人，同档取对本国认同最高的，再同取先登记的。立场的忠诚、民心、倒戈、人际事件表的 CivKing 都问它
	 */
	FPersonHandle GetRulerOf(FCivilizationHandle Civ) const;

	/** 代行者（主角，`FPerson::bProtagonist`）；没有返回空 */
	FPersonHandle GetProtagonist() const;

	/**
	 * 这个文明由玩家操控：犹格文明只能由玩家操控（没有开关）。
	 * 王、城主、普通人规则兜底和大模型都不替他们决定，等玩家下令（托管了的照工作做）。
	 * 犹格不投呓语圈，犹格文明只从开局玩家选首都来；无头长跑里没有犹格文明。
	 * 就是主神是犹格（`FGod::bIsPlayerGod`）的那个文明；它和别的文明一样能有多座城
	 */
	bool IsPlayerControlled(FCivilizationHandle Civ) const;


	// --- 存档 ---------------------------------------------------------

	// 世界状态的存档格式版本：状态成员或它们的序列化有不兼容改动时 +1；版本不同的旧存档一律拒绝读（`SerializeState` 返回 false）
	static constexpr int32 SaveStateVersion = 208;

	/**
	 * 把一局的完整状态写进 / 读出 Ar（实现在 XWWorldSave.cpp）。
	 *
	 * 【存什么】所有「下一回合会被读到」的状态：地图与生成结果、实体 / 城 / 区域 / 神 / 回合 /
	 *   认知 / 理性池 / 道具、各类在途工作与账本、响动与犹格、AI 战略状态与劳力持有、
	 *   上一回合的战斗与城防报告（AI 战略层先于战斗结算读它们）、编年史、占位表、随机数流。
	 * 【不存】纯日志与证据（决策记录、产能总账、若干只在本回合内先清后写的报告）。
	 * 【规则参数不存】读档后用代码当前值。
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

	/** 补跑这回合停下的规则兜底。没停着就什么都不做 */
	void RunHeldRules(const FRuleSkip& Skip);

	int32 GetCurrentTurn() const { return TurnManager.GetCurrentTurn(); }

private:
	/** 回合开始时：恢复移动力、刷新所有认知 */
	void OnTurnBegin(int32 Turn, ETurnPhase Phase);

	/**
	 * 阶段③ 各文明结算：每座城派工 → 产出 → 生产 → 增长，再结算战斗、神、每年的事、国库与各项账。
	 *
	 * 顺序有讲究：先派工才有产出，有产出才谈得上增长。
	 */
	void OnCivilizationResolution(int32 Turn, ETurnPhase Phase);
	// 各文明结算的各步（`XWWorldTurn.cpp`，按 OnCivilizationResolution 里的次序调）
	FYields ResolveCityWork(FCityHandle CityHandle, const FYieldTable& Table, const TSet<FPersonHandle>& Away);
	void ResolveCityGrowth(FCityHandle CityHandle, const FYields& CityYields);
	void ResolveBattleRounds();
	void ResolveCombatAndGods();
	void ResolveYear();
	void ResolveGodsAndEndings();
	void ResolveTreasuryAndCourt();


	/** 编年史。全留 —— 它是这一局的产出物 */
	FChronicle Chronicle;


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
	FRandomStream RandomStreams[static_cast<int32>(EXWRandom::Num)];

	/** 每条流按「世界种子 + 用途 + 回合」重新播种：开局（回合 0）与每回合开始 */
	void ReseedRandom(int32 Turn);

	// SerializeState 的各段（`XWWorldSave.cpp`，按存档里的次序调）
	void SerializeMapAndEntities(FArchive& Ar, TFunctionRef<void(const TCHAR*)> Mark);
	void SerializeLedgersAndGods(FArchive& Ar, TFunctionRef<void(const TCHAR*)> Mark);
	void SerializeLateSections(FArchive& Ar, TFunctionRef<void(const TCHAR*)> Mark);

	bool bHooksBound = false;
};
