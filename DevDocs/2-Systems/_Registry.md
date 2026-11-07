<!-- 自动生成：py -3 Scripts/devdocs.py。勿手改，改卡片后重新生成 -->

# 系统注册表
每个系统一行。改卡片头部，不改这里。

## COURT · 核心 · 朝廷（9）

| Id | 名称 | 层 | 父 | 代码 | 数据 | 重构 | 状态 |
| --- | --- | --- | --- | --- | --- | --- | --- |
| [AGENT.Obedience](COURT/听令.md) | 听令 | L3 |  | XWCore: World/Obedience | Obedience.csv<br>BargainTerms.csv<br>Params.csv#Obedience | 重做 | 在跑 |
| [BASE.Weights](COURT/权重与方针表.md) | 权重与方针表 | L1 |  | XWCore: World/AIRules | AIRules.csv | 保留 | 在跑 |
| [COURT.Authority](COURT/王的精力与威望.md) | 王的精力与威望 | L3 |  | XWCore: World/Authority<br>XWCore: World/YogAbilities | EnergyKinds.csv<br>EnergyCosts.csv<br>Params.csv#Authority<br>Sequences.csv<br>YogAbilities.csv<br>Params.csv#YogAbilities<br>zh-Hans/YogAbilities.csv | 重做 | 部分 |
| [COURT.CourtDay](COURT/御前日.md) | 御前日 | L5 |  | XWCore: World/CourtDay | Params.csv#Aging | 重做 | 部分 |
| [COURT.Dialogue](COURT/对话.md) | 对话 | L3 |  | XWCore: World/Dialogue | DialogueIntents.csv<br>Params.csv#Dialogue | 重做 | 部分 |
| [COURT.Edicts](COURT/敕令.md) | 敕令 | L3 |  | XWCore: World/Edicts<br>XWCore: World/EdictActions<br>XWCore: World/EdictsShared<br>XWCore: World/Tarot | Edicts.csv<br>SchemeGoals.csv<br>MemorialCauses.csv#SchemeAdvice<br>ReignNames.csv<br>Params.csv#Edicts | 重做 | 部分 |
| [DRIVE.PlayerEvents](COURT/玩家事件.md) | 玩家事件 | L5 |  | XWCore: World/PlayerEvents<br>XWCore: World/Memorials | PlayerEvents.csv<br>MemorialCauses.csv<br>Params.csv#Memorials | 重做 | 部分 |
| [LAND.Government](COURT/政体.md) | 政体 | L3 |  | XWCore: World/Regime<br>XWCore: World/RegimeTypes<br>XWCore: World/Policies | Regimes.csv<br>RegimeOffices.csv<br>RegimeMethods.csv<br>Policies.csv<br>Params.csv#Regime | 重做 | 部分 |
| [LAND.Governor](COURT/王与城主.md) | 王与城主 | L3 | LAND.City | XWCore: World/Governor<br>XWCore: World/Offices<br>XWCore: World/Factions | Params.csv#Factions | 重做 | 在跑 |

## STORY · 核心 · 剧情与记录（2）

| Id | 名称 | 层 | 父 | 代码 | 数据 | 重构 | 状态 |
| --- | --- | --- | --- | --- | --- | --- | --- |
| [BASE.Chronicle](STORY/编年史与世界事件.md) | 编年史与世界事件 | L2 |  | XWCore: World/Chronicle<br>XWCore: World/WorldEvents | ChronicleKinds.csv<br>Chronicle.csv | 保留 | 在跑 |
| [BASE.Story](STORY/剧情引擎.md) | 剧情引擎 | L4 |  | XWCore: Story/* | Story/*.json<br>Story.csv<br>Params.csv#Story | 重做 | 部分 |

## ECON · 支撑 · 经济（15）

| Id | 名称 | 层 | 父 | 代码 | 数据 | 重构 | 状态 |
| --- | --- | --- | --- | --- | --- | --- | --- |
| [BASE.Items](ECON/道具.md) | 道具 | L1 |  | XWCore: World/Items<br>XWCore: World/ItemTypes<br>XWCore: World/ItemContent<br>XWCore: World/Holdings | Params.csv#Holdings | 保留 | 在跑 |
| [LAND.Adjacency](ECON/区域相邻加成.md) | 周边加成 | L3 | LAND.Districts | XWCore: World/DistrictAdjacency | DistrictAdjacency.csv | 重做 | 在跑 |
| [LAND.City](ECON/城市.md) | 城市 | L1 |  | XWCore: Entity/CityTypes<br>XWCore: Entity/CityRegistry | Params.csv#CityFounding | 重做 | 在跑 |
| [LAND.CityGrowth](ECON/城市成长与领土.md) | 城市成长与领土 | L3 | LAND.City | XWCore: World/CityGrowth<br>XWCore: World/CityBorders<br>XWCore: Entity/SpecialistTypes | Params.csv#CityGrowth<br>Params.csv#Border<br>Params.csv#Specialist | 重做 | 在跑 |
| [LAND.Districts](ECON/区域与建筑.md) | 区域与建筑 | L1 |  | XWCore: Entity/DistrictTypes<br>XWCore: Entity/BuildingTypes<br>XWCore: Entity/DistrictRegistry | Buildings.csv<br>Districts.csv<br>Params.csv#District<br>Params.csv#Specialist | 重做 | 在跑 |
| [LAND.GodSpecials](ECON/神的特色.md) | 神的特色 | L3 | LAND.Districts | XWCore: World/GodSpecials<br>XWCore: World/GodDistricts | GodDistricts.csv<br>Buildings.csv#Effects<br>Improvements.csv#Specials | 删除 | 在跑 |
| [LAND.Improvements](ECON/改良.md) | 地块经营 | L3 |  | XWCore: World/ImprovementTypes<br>XWCore: World/ImprovementContent<br>XWCore: World/Improving<br>XWCore: World/UnitActions<br>XWCore: World/Placement | Improvements.csv<br>ErrandKinds.csv<br>Params.csv#District<br>Params.csv#UnitAction | 重做 | 在跑 |
| [LAND.Market](ECON/集市与私下买卖.md) | 集市与拍卖会 | L3 | LAND.Yields | XWCore: World/Market<br>XWCore: World/Commerce | Params.csv#Market<br>Params.csv#Commerce | 重做 | 在跑 |
| [LAND.Posts](ECON/建筑岗位.md) | 建筑岗位 | L3 |  | XWCore: World/BuildingPosts | Params.csv#Posts | 重做 | 在跑 |
| [LAND.Production](ECON/生产.md) | 生产 | L3 | LAND.City | XWCore: World/ProductionQueue<br>XWCore: World/ProductionItem<br>XWCore: World/ProductionLedger<br>XWCore: World/Projects<br>XWCore: World/ProjectTypes<br>XWCore: World/CityPlans | Projects.csv | 重做 | 在跑 |
| [LAND.Resources](ECON/资源.md) | 资源 | L1 |  | XWCore: World/ResourceTypes<br>XWCore: World/ResourceContent | Resources.csv | 保留 | 在跑 |
| [LAND.Serenity](ECON/民心.md) | 民心 | L3 | LAND.City | XWCore: World/Serenity | Params.csv#Serenity<br>MoraleTiers.csv | 保留 | 在跑 |
| [LAND.Trade](ECON/商路.md) | 商路 | L3 | LAND.Diplomacy | XWCore: World/TradeRoutes | Params.csv#Trade | 重做 | 在跑 |
| [LAND.Wonders](ECON/构筑神迹.md) | 构筑神迹 | L3 |  | XWCore: World/Wonders | Wonders.csv<br>WonderDoctrineEffects.csv<br>Params.csv#Wonder | 重做 | 在跑 |
| [LAND.Yields](ECON/产出.md) | 产出 | L3 |  | XWCore: World/YieldTypes<br>XWCore: World/CityYields<br>XWCore: World/Revenue | Params.csv#Revenue<br>TerrainYields.csv | 重做 | 在跑 |

## GROWTH · 支撑 · 成长（8）

| Id | 名称 | 层 | 父 | 代码 | 数据 | 重构 | 状态 |
| --- | --- | --- | --- | --- | --- | --- | --- |
| [AGENT.Appeasement](GROWTH/安抚物.md) | 安抚物 | L2 |  | XWCore: World/AppeasementTypes<br>XWCore: World/AppeasementKinds<br>XWCore: World/AppeasementRoll | AppeasementKinds.csv<br>AppeasementTiers.csv | 保留 | 在跑 |
| [AGENT.Equipment](GROWTH/装备与打造.md) | 装备与打造 | L3 |  | XWCore: World/EquipmentTypes<br>XWCore: World/Equipping<br>XWCore: World/Crafting<br>XWCore: World/Aptitude | Equipment.csv<br>Params.csv#Equipment<br>Params.csv#Crafting<br>Params.csv#Aptitude | 保留 | 在跑 |
| [AGENT.Exploration](GROWTH/探索.md) | 探索 | L3 |  | XWCore: World/Exploration<br>XWCore: World/ExplorationContent | ExploreTemplates.csv<br>ExploreChapters.csv<br>ExploreChoices.csv<br>FallenLeafKinds.csv<br>AppeasementTiers.csv<br>Params.csv#Exploration<br>Params.csv#FallenLeaf<br>zh-Hans/Explore.csv | 重做 | 在跑 |
| [AGENT.Sequence](GROWTH/序列与晋升.md) | 序列与晋升 | L3 |  | XWCore: World/Sequence<br>XWCore: World/SequencePromotion<br>XWCore: Entity/SequenceTable<br>XWCore: World/Mutations | SequencePromotion.csv<br>Params.csv#Promotion<br>Sequences.csv<br>Mutations.csv | 重做 | 在跑 |
| [BASE.Era](GROWTH/时代.md) | 时代 | L2 |  | XWCore: World/Era | Params.csv#Era<br>Sequences.csv | 重做 | 部分 |
| [LAND.Progress](GROWTH/星位图.md) | 星位图 | L3 |  | XWCore: Progress/ProgressTree<br>XWCore: Progress/ProgressTypes<br>XWCore: Progress/ProgressContent<br>XWCore: Progress/CivilizationProgress<br>XWCore: Progress/BoostDetector<br>XWCore: Progress/StarDraw | ProgressTree.json<br>UnlockTexts.csv<br>Params.csv#Progress | 重做 | 在跑 |
| [OUTER.Pathways](GROWTH/途径.md) | 途径 | L3 |  | XWCore: World/PathwayTraining |  | 重做 | 在跑 |
| [OUTER.Skills](GROWTH/术式.md) | 术式 | L3 |  | XWCore: World/SignatureSkills<br>XWCore: World/NeutralSkillPool<br>XWCore: World/SkillEffects<br>XWCore: World/SkillResearch<br>XWCore: World/SkillSlots<br>XWCore: World/Domains | SignatureSkills.csv<br>Playstyles.csv<br>NeutralSkills.csv<br>SkillEffects.json<br>Params.csv#SkillResearch<br>zh-Hans/Skills.csv | 保留 | 在跑 |

## SOCIETY · 支撑 · 人与社会（11）

| Id | 名称 | 层 | 父 | 代码 | 数据 | 重构 | 状态 |
| --- | --- | --- | --- | --- | --- | --- | --- |
| [BASE.Bonds](SOCIETY/人际.md) | 人际 | L3 |  | XWCore: World/Bonds<br>XWCore: World/Romance | MarriageCustoms.csv<br>RelationEvents.csv<br>SocialRules.csv<br>BondRules.csv<br>TypeRelations.csv<br>TypeRelationKinds.csv<br>Params.csv#Bonds<br>Params.csv#Romance | 重做 | 部分 |
| [BASE.Experience](SOCIETY/经历.md) | 经历 | L2 |  | XWCore: World/Experience<br>XWCore: Entity/ExperienceTypes<br>XWCore: World/Dossier | RelationEvents.csv<br>Params.csv#Experience<br>DossierEvents.csv<br>Params.csv#Dossier | 重做 | 在跑 |
| [BASE.Kin](SOCIETY/亲属.md) | 亲属 | L3 | BASE.Network | XWCore: World/Kin |  | 保留 | 部分 |
| [BASE.Network](SOCIETY/关系网络.md) | 关系网络 | L2 |  | XWCore: World/Network<br>XWCore: World/Interests<br>XWCore: World/Territory | RelationKinds.csv<br>RelationCounters.csv<br>Interests.csv<br>Params.csv#Network | 重做 | 部分 |
| [BASE.Person](SOCIETY/人.md) | 人 | L1 |  | XWCore: Entity/PersonTypes<br>XWCore: Entity/PersonFactory<br>XWCore: Entity/PersonTemplate<br>XWCore: Entity/AttributeTypes<br>XWCore: Entity/NameTable<br>XWCore: Entity/NameContent<br>XWCore: Entity/AppearanceTypes<br>XWCore: Entity/AppearanceContent<br>XWCore: Entity/AppearanceRoll<br>XWCore: Entity/AuthoredCharacter<br>XWCore: Entity/RollDistribution<br>XWCore: Entity/LifeStage<br>XWCore: World/Aging | Params.csv#LifeStage<br>PersonTemplates.json<br>Names.csv<br>Palettes.csv<br>Params.csv#Aging<br>Params.csv#Appearance<br>zh-Hans/Names.csv | 重做 | 在跑 |
| [BASE.PersonaTags](SOCIETY/角色词条.md) | 角色词条 | L3 |  |  |  | 重做 | 未做 |
| [BASE.Personality](SOCIETY/性格.md) | 性格 | L1 |  | XWCore: Entity/Personality | PersonalityQuestions.csv<br>PersonalityTypes.csv<br>Licenses/TypeJung-LICENSE.txt<br>Params.csv#Personality | 重做 | 部分 |
| [BASE.Stances](SOCIETY/立场.md) | 立场 | L3 |  | XWCore: World/Stances | Params.csv#Stances | 保留 | 部分 |
| [BASE.Tastes](SOCIETY/爱好与需求.md) | 爱好与需求 | L3 |  | XWCore: World/Tastes | TasteSeeds.csv<br>Params.csv#Tastes | 保留 | 部分 |
| [LAND.Family](SOCIETY/家族.md) | 家族 | L3 |  | XWCore: World/Family | Params.csv#Family | 重做 | 部分 |
| [LAND.Loyalty](SOCIETY/倒戈.md) | 倒戈 | L3 | LAND.City | XWCore: World/Loyalty | Params.csv#Loyalty | 保留 | 部分 |

## NATIONS · 支撑 · 国与国（8）

| Id | 名称 | 层 | 父 | 代码 | 数据 | 重构 | 状态 |
| --- | --- | --- | --- | --- | --- | --- | --- |
| [BASE.CityDefense](NATIONS/城市攻防.md) | 城市攻防 | L3 | BASE.Combat | XWCore: World/CityDefense |  | 保留 | 在跑 |
| [BASE.Civilization](NATIONS/文明.md) | 文明 | L1 |  | XWCore: Entity/CivilizationTypes |  | 保留 | 在跑 |
| [BASE.Combat](NATIONS/战斗.md) | 战斗 | L3 |  | XWCore: World/Combat<br>XWCore: World/CombatAction<br>XWCore: World/BattleZones<br>XWCore: World/Morale<br>XWCore: World/Captives<br>XWCore: World/Assassination | Params.csv#Combat<br>Params.csv#Morale<br>Params.csv#Captives<br>Params.csv#Assassins | 重做 | 在跑 |
| [BASE.CombatState](NATIONS/交战状态与数值.md) | 交战状态与数值 | L2 |  | XWCore: World/BattleState<br>XWCore: World/CombatStats |  | 保留 | 在跑 |
| [BASE.Relations](NATIONS/文明关系.md) | 文明关系 | L2 |  | XWCore: World/Relations |  | 保留 | 在跑 |
| [BASE.Vision](NATIONS/视野与认知.md) | 视野与认知 | L2 |  | XWCore: Vision/* | Params.csv#Vision | 重做 | 在跑 |
| [LAND.Diplomacy](NATIONS/外交.md) | 外交 | L3 |  | XWCore: World/Diplomacy<br>XWCore: World/Pacts | LeaderLines.csv<br>Params.csv#Diplomacy<br>Params.csv#Pacts | 重做 | 在跑 |
| [LAND.Monsters](NATIONS/怪物.md) | 怪物 | L3 |  | XWCore: World/Monsters | Monsters.csv<br>MonsterDrops.csv<br>NestTiers.csv<br>Params.csv#Monster | 保留 | 在跑 |

## GODS · 支撑 · 诸神（15）

| Id | 名称 | 层 | 父 | 代码 | 数据 | 重构 | 状态 |
| --- | --- | --- | --- | --- | --- | --- | --- |
| [LAND.Landmarks](GODS/神迹.md) | 神迹 | L1 |  | XWCore: World/LandmarkTypes<br>XWCore: World/LandmarkContent | NaturalWonders.csv<br>Params.csv#Landmark | 保留 | 在跑 |
| [OUTER.Pantheon](GODS/神谱与神的内容.md) | 神谱与神的内容 | L2 |  | XWCore: Entity/GodContent<br>XWCore: World/Pantheon | OracleGods.csv<br>Pathways.csv<br>PantheonRelations.csv | 重做 | 在跑 |
| [YOG.CivBirth](GODS/文明诞生.md) | 文明诞生 | L3 |  | XWCore: World/CivilizationBirth<br>XWCore: World/Camps | Params.csv#CivBirth<br>Params.csv#Camps | 重做 | 在跑 |
| [YOG.Clamor](GODS/响动.md) | 响动 | L3 |  | XWCore: World/Clamor |  | 重做 | 在跑 |
| [YOG.DivineState](GODS/神的状态.md) | 神的状态 | L3 | YOG.Gods | XWCore: World/DivineState |  | 保留 | 在跑 |
| [YOG.Divinity](GODS/神性流动.md) | 神性流动 | L2 |  | XWCore: World/DivinityFlow | Params.csv#DivinityFlow | 保留 | 在跑 |
| [YOG.DoctrineSites](GODS/教义场所.md) | 教义场所 | L3 | YOG.Religion | XWCore: World/DoctrineSites | Params.csv#Church | 保留 | 在跑 |
| [YOG.Faith](GODS/信仰与传教.md) | 信仰与传教 | L3 |  | XWCore: World/Missionary | Params.csv#Faith | 保留 | 在跑 |
| [YOG.Gaze](GODS/神注视.md) | 神注视 | L3 |  | XWCore: World/Gaze | GodInterests.csv<br>GazeBoons.csv<br>Params.csv#Gaze | 重做 | 部分 |
| [YOG.Gods](GODS/神.md) | 神 | L1 |  | XWCore: Entity/GodTypes<br>XWCore: Entity/GodRegistry |  | 保留 | 在跑 |
| [YOG.Oracles](GODS/神谕.md) | 神谕 | L3 |  | XWCore: World/Oracles | Oracles.csv<br>OracleGods.csv<br>OracleArcana.csv<br>RewardPools.csv<br>Params.csv#Oracle | 重做 | 在跑 |
| [YOG.OuterGods](GODS/外神.md) | 外神 | L3 |  | XWCore: World/OuterGods |  | 重做 | 在跑 |
| [YOG.Reason](GODS/理性池.md) | 理性池 | L2 |  | XWCore: World/ReasonPool | Params.csv#Reason | 重做 | 在跑 |
| [YOG.Religion](GODS/宗教体制.md) | 教会 | L3 |  | XWCore: World/Church | Doctrines.csv<br>DoctrineAffinity.csv<br>AI/DoctrineLeans.csv<br>Params.csv#Church | 保留 | 部分 |
| [YOG.YogStart](GODS/犹格开局.md) | 犹格开局 | L3 |  | XWCore: World/YogStart | Params.csv#YogStart<br>Protagonist.json | 重做 | 在跑 |

## DRIVE · 驱动（6）

| Id | 名称 | 层 | 父 | 代码 | 数据 | 重构 | 状态 |
| --- | --- | --- | --- | --- | --- | --- | --- |
| [DRIVE.Commands](DRIVE/指令层.md) | 指令层 | L5 |  | XWCore: World/Commands |  | 重做 | 在跑 |
| [DRIVE.LLM](DRIVE/大模型.md) | 大模型 | L5 |  | XWCore: World/ModelDesk<br>XW: LLM/* | LLM.csv<br>zh-Hans/Prompt.csv | 重做 | 在跑 |
| [DRIVE.Observation](DRIVE/观察层.md) | 观察层 | L5 |  | XWCore: World/Observation |  | 重做 | 在跑 |
| [DRIVE.PlayerInput](DRIVE/玩家输入与开发命令.md) | 玩家输入与开发命令 | L5 |  | XW: Game/XWDemoPlayerController<br>XW: Game/XWDemoPlayerControllerShell<br>XW: Game/XWDevCommands<br>XW: Game/XWConsoleCommands |  | 重做 | 在跑 |
| [DRIVE.Replay](DRIVE/重放.md) | 重放 | L5 |  | XWCore: World/Replay |  | 保留 | 在跑 |
| [DRIVE.RuleAI](DRIVE/规则兜底.md) | 规则兜底 | L5 |  | XWCore: World/Rules<br>XWCore: World/BehaviorTree<br>XWCore: World/SimStats<br>XWCore: World/AIUtility<br>XWCore: World/AIDecisions<br>XWCore: World/AICourt<br>XWCore: World/Autopilot<br>XWEditorTools: XWEditorToolsModule | AI/*.json<br>AI/Coverage.csv<br>AI/Tendencies.csv<br>AI/Considerations.csv<br>AI/Options.csv<br>AI/OracleEdicts.csv<br>AI/EdictBundles.csv<br>AI/SchemeAdvice.csv<br>AI/DirectionFlavors.csv<br>AI/PolicyFlavors.csv<br>AI/AttackLeans.csv<br>Params.csv#AI | 重做 | 在跑 |

## WORLD · 底座 · 世界（15）

| Id | 名称 | 层 | 父 | 代码 | 数据 | 重构 | 状态 |
| --- | --- | --- | --- | --- | --- | --- | --- |
| [BASE.Data](WORLD/数据与参数.md) | 数据与参数 | L0 |  | XWCore: Core/XWData<br>XWCore: Core/XWParams<br>XWCore: Core/XWId<br>XWCore: Core/XWArchive | Params.csv | 保留 | 在跑 |
| [BASE.Documents](WORLD/文书.md) | 文书 | L2 |  | XWCore: World/Documents | Params.csv#Documents | 重做 | 部分 |
| [BASE.Effects](WORLD/效果.md) | 效果 | L2 |  | XWCore: World/EffectExecutor<br>XWCore: World/EffectRules<br>XWCore: World/BattleEffects<br>XWCore: Entity/SkillOps<br>XWCore: Entity/StatusTable<br>XWCore: World/EffectHost<br>XWCore: World/Modifiers<br>XWCore: World/BuildingModifiers<br>XWCore: World/LandmarkModifiers | ModifierEffects.csv<br>Statuses.csv | 重做 | 在跑 |
| [BASE.Entity](WORLD/实体表.md) | 实体表 | L1 |  | XWCore: Entity/EntityRegistry<br>XWCore: Entity/EntityHandles<br>XWCore: Entity/UnitQuery<br>XWCore: Entity/XWHandle |  | 保留 | 在跑 |
| [BASE.Errands](WORLD/差事.md) | 差事 | L2 |  | XWCore: World/Errands<br>XWCore: World/ErrandPlans | ErrandKinds.csv<br>ErrandPlans.json<br>RewardPools.csv<br>Params.csv#Errands | 重做 | 部分 |
| [BASE.Hex](WORLD/六边形网格.md) | 六边形网格 | L0 |  | XWCore: Hex/*<br>XWCore: Render/HexRaster |  | 保留 | 在跑 |
| [BASE.Movement](WORLD/移动.md) | 移动 | L2 |  | XWCore: Movement/*<br>XWCore: World/MoveOrders | Params.csv#Movement<br>Params.csv#PersonMovement | 重做 | 在跑 |
| [BASE.Spatial](WORLD/空间查询.md) | 空间查询 | L2 |  | XWCore: World/Spatial | Ranges.csv | 保留 | 部分 |
| [BASE.Text](WORLD/文本.md) | 文本 | L0 |  | XWCore: Core/XWText | Core.csv<br>Enums.csv<br>Content.csv<br>zh-Hans/Data.csv | 保留 | 在跑 |
| [BASE.Turn](WORLD/回合.md) | 回合 | L0 |  | XWCore: Turn/* |  | 重做 | 在跑 |
| [BASE.Util](WORLD/通用组件.md) | 通用组件 | L0 |  | XWCore: World/ThresholdAccumulator<br>XWCore: Core/XWRandom<br>XWCore: Core/XWDiag |  | 保留 | 在跑 |
| [BASE.World](WORLD/世界状态.md) | 世界状态 | L5 |  | XWCore: World/XWWorld<br>XWCore: XWCoreModule |  | 重做 | 在跑 |
| [LAND.Disasters](WORLD/灾害.md) | 灾害 | L3 | LAND.Tile | XWCore: World/Disasters | Disasters.csv<br>Params.csv#Disaster<br>Data.csv#Disasters.* | 重做 | 在跑 |
| [LAND.MapGen](WORLD/地图生成.md) | 地图生成 | L4 |  | XWCore: MapGen/*<br>XWCore: MapGen/Passes/* | MapGenParams.csv | 重做 | 在跑 |
| [LAND.Tile](WORLD/地块.md) | 地块 | L1 |  | XWCore: World/WorldMap<br>XWCore: World/TileTypes<br>XWCore: World/TilePalette |  | 重做 | 在跑 |

## META · 底座 · 元系统（2）

| Id | 名称 | 层 | 父 | 代码 | 数据 | 重构 | 状态 |
| --- | --- | --- | --- | --- | --- | --- | --- |
| [BASE.Save](META/存档.md) | 存档 | L4 |  | XWCore: World/XWWorldSave<br>XW: Game/XWSaveFile<br>XW: Game/XWNewGameConfigIO |  | 重做 | 在跑 |
| [BASE.Shell](META/游戏流程.md) | 游戏流程 | L6 |  | XW: Game/XWDemoGameMode<br>XW: Game/XWSessionSubsystem<br>XW: Game/XWGameUserSettings<br>XW: Frontend/XWFrontGameMode | zh-Hans/Menu.csv<br>zh-Hans/Settings.csv | 重做 | 在跑 |
