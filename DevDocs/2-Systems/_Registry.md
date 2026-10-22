<!-- 自动生成：py -3 Scripts/devdocs.py。勿手改，改卡片后重新生成 -->

# 系统注册表
每个系统一行。改卡片头部，不改这里。

## BASE · 底座（32）

| Id | 名称 | 层 | 父 | 代码 | 数据 | 重构 | 状态 |
| --- | --- | --- | --- | --- | --- | --- | --- |
| [BASE.Bonds](BASE/人际.md) | 人际 | L3 |  | XWCore: World/Bonds | RelationEvents.csv<br>SocialRules.csv<br>BondRules.csv<br>TypeRelations.csv<br>TypeRelationKinds.csv<br>Params.csv#Bonds | 保留 | 部分 |
| [BASE.Chronicle](BASE/编年史与世界事件.md) | 编年史与世界事件 | L2 |  | XWCore: World/Chronicle<br>XWCore: World/WorldEvents | ChronicleKinds.csv<br>Chronicle.csv | 保留 | 在跑 |
| [BASE.CityDefense](BASE/城市攻防.md) | 城市攻防 | L3 | BASE.Combat | XWCore: World/CityDefense |  | 保留 | 在跑 |
| [BASE.Civilization](BASE/文明.md) | 文明 | L1 |  | XWCore: Entity/CivilizationTypes |  | 保留 | 在跑 |
| [BASE.Combat](BASE/战斗.md) | 战斗 | L3 |  | XWCore: World/Combat<br>XWCore: World/CombatAction<br>XWCore: World/BattleZones | Params.csv#Combat | 重做 | 在跑 |
| [BASE.CombatState](BASE/交战状态与数值.md) | 交战状态与数值 | L2 |  | XWCore: World/BattleState<br>XWCore: World/CombatStats |  | 保留 | 在跑 |
| [BASE.Data](BASE/数据与参数.md) | 数据与参数 | L0 |  | XWCore: Core/XWData<br>XWCore: Core/XWParams<br>XWCore: Core/XWId<br>XWCore: Core/XWArchive | Params.csv | 保留 | 在跑 |
| [BASE.Effects](BASE/效果.md) | 效果 | L2 |  | XWCore: World/EffectExecutor<br>XWCore: World/EffectRules<br>XWCore: World/BattleEffects<br>XWCore: Entity/SkillOps<br>XWCore: Entity/StatusTable<br>XWCore: World/EffectHost<br>XWCore: World/Modifiers<br>XWCore: World/BuildingModifiers | ModifierEffects.csv<br>Statuses.csv | 重做 | 在跑 |
| [BASE.Entity](BASE/实体表.md) | 实体表 | L1 |  | XWCore: Entity/EntityRegistry<br>XWCore: Entity/EntityHandles<br>XWCore: Entity/UnitQuery<br>XWCore: Entity/XWHandle |  | 保留 | 在跑 |
| [BASE.Era](BASE/时代.md) | 时代 | L2 |  | XWCore: World/Era | Eras.csv | 重做 | 部分 |
| [BASE.Experience](BASE/经历.md) | 经历 | L2 |  | XWCore: World/Experience<br>XWCore: Entity/ExperienceTypes | Experiences.csv<br>Params.csv#Experience | 保留 | 在跑 |
| [BASE.Hex](BASE/六边形网格.md) | 六边形网格 | L0 |  | XWCore: Hex/*<br>XWCore: Render/HexRaster |  | 保留 | 在跑 |
| [BASE.Items](BASE/道具.md) | 道具 | L1 |  | XWCore: World/Items<br>XWCore: World/ItemTypes<br>XWCore: World/ItemContent |  | 保留 | 在跑 |
| [BASE.Kin](BASE/亲属.md) | 亲属 | L3 | BASE.Network | XWCore: World/Kin |  | 保留 | 部分 |
| [BASE.Movement](BASE/移动.md) | 移动 | L2 |  | XWCore: Movement/*<br>XWCore: World/MoveOrders | Params.csv#Movement<br>Params.csv#PersonMovement | 保留 | 在跑 |
| [BASE.Network](BASE/关系网络.md) | 关系网络 | L2 |  | XWCore: World/Network<br>XWCore: World/Interests<br>XWCore: World/Territory | RelationKinds.csv<br>Interests.csv<br>Params.csv#Network | 重做 | 部分 |
| [BASE.Newspaper](BASE/报纸.md) | 报纸 | L4 |  | XWCore: World/Newspaper | Newspaper.csv<br>Params.csv#Newspaper | 删除 | 在跑 |
| [BASE.Person](BASE/人.md) | 人 | L1 |  | XWCore: Entity/PersonTypes<br>XWCore: Entity/PersonFactory<br>XWCore: Entity/PersonTemplate<br>XWCore: Entity/AttributeTypes<br>XWCore: Entity/NameTable<br>XWCore: Entity/NameContent<br>XWCore: Entity/AppearanceTypes<br>XWCore: Entity/AppearanceContent<br>XWCore: Entity/AppearanceRoll<br>XWCore: Entity/AuthoredCharacter<br>XWCore: Entity/RollDistribution<br>XWCore: Entity/LifeStage<br>XWCore: World/Aging | Params.csv#LifeStage<br>PersonTemplates.json<br>Names.csv<br>Palettes.csv<br>Params.csv#Aging<br>Params.csv#Appearance<br>zh-Hans/Names.csv | 保留 | 在跑 |
| [BASE.Persona](BASE/人格对抗.md) | 人格对抗 | L3 | BASE.Person | XWCore: World/Persona |  | 删除 | 部分 |
| [BASE.Personality](BASE/性格.md) | 性格 | L1 |  | XWCore: Entity/Personality | PersonalityQuestions.csv<br>PersonalityTypes.csv<br>Licenses/TypeJung-LICENSE.txt<br>Params.csv#Personality | 保留 | 部分 |
| [BASE.Relations](BASE/文明关系.md) | 文明关系 | L2 |  | XWCore: World/Relations |  | 保留 | 在跑 |
| [BASE.Save](BASE/存档.md) | 存档 | L4 |  | XWCore: World/XWWorldSave<br>XW: Game/XWSaveFile<br>XW: Game/XWNewGameConfigIO |  | 保留 | 在跑 |
| [BASE.Shell](BASE/游戏流程.md) | 游戏流程 | L6 |  | XW: Game/XWDemoGameMode<br>XW: Game/XWSessionSubsystem<br>XW: Game/XWGameUserSettings<br>XW: Frontend/XWFrontGameMode | zh-Hans/Menu.csv<br>zh-Hans/Settings.csv | 保留 | 在跑 |
| [BASE.Spatial](BASE/空间查询.md) | 空间查询 | L2 |  | XWCore: World/Spatial | Ranges.csv | 保留 | 部分 |
| [BASE.Stances](BASE/立场.md) | 立场 | L3 |  | XWCore: World/Stances | Params.csv#Stances | 保留 | 部分 |
| [BASE.Story](BASE/剧情引擎.md) | 剧情引擎 | L4 |  | XWCore: Story/* | Story/*.json | 重做 | 在跑 |
| [BASE.Text](BASE/文本.md) | 文本 | L0 |  | XWCore: Core/XWText | Core.csv<br>Enums.csv<br>Content.csv<br>zh-Hans/Data.csv | 保留 | 在跑 |
| [BASE.Turn](BASE/回合.md) | 回合 | L0 |  | XWCore: Turn/* |  | 保留 | 在跑 |
| [BASE.Util](BASE/通用组件.md) | 通用组件 | L0 |  | XWCore: World/ThresholdAccumulator<br>XWCore: Core/XWRandom |  | 保留 | 在跑 |
| [BASE.Vision](BASE/视野与认知.md) | 视野与认知 | L2 |  | XWCore: Vision/* | Params.csv#Vision | 保留 | 在跑 |
| [BASE.Weights](BASE/权重与方针表.md) | 权重与方针表 | L1 |  | XWCore: World/AIRules | AIRules.csv<br>AI/Directions.csv<br>AI/MethodLeans.csv | 保留 | 在跑 |
| [BASE.World](BASE/世界状态.md) | 世界状态 | L5 |  | XWCore: World/XWWorld<br>XWCore: XWCoreModule |  | 保留 | 在跑 |

## LAND · 横1 · 地块循环（25）

| Id | 名称 | 层 | 父 | 代码 | 数据 | 重构 | 状态 |
| --- | --- | --- | --- | --- | --- | --- | --- |
| [LAND.Adjacency](LAND/区域相邻加成.md) | 区域相邻加成 | L3 | LAND.Districts | XWCore: World/DistrictAdjacency | DistrictAdjacency.csv | 重做 | 在跑 |
| [LAND.Appeal](LAND/魅力.md) | 魅力 | L2 | LAND.Tile | XWCore: World/TileAppeal | Params.csv#Appeal | 删除 | 在跑 |
| [LAND.City](LAND/城市.md) | 城市 | L1 |  | XWCore: Entity/CityTypes<br>XWCore: Entity/CityRegistry | Params.csv#CityFounding | 保留 | 在跑 |
| [LAND.CityGrowth](LAND/城市成长与领土.md) | 城市成长与领土 | L3 | LAND.City | XWCore: World/CityGrowth<br>XWCore: World/CityBorders<br>XWCore: Entity/SpecialistTypes | Params.csv#CityGrowth<br>Params.csv#Border<br>Params.csv#Specialist | 重做 | 在跑 |
| [LAND.Diplomacy](LAND/外交.md) | 外交 | L3 |  | XWCore: World/Diplomacy | LeaderLines.csv<br>Params.csv#Diplomacy | 重做 | 在跑 |
| [LAND.Districts](LAND/区域与建筑.md) | 区域与建筑 | L1 |  | XWCore: Entity/DistrictTypes<br>XWCore: Entity/BuildingTypes<br>XWCore: Entity/DistrictRegistry<br>XWCore: World/GodSpecials | Buildings.csv<br>Districts.csv<br>Params.csv#District | 重做 | 在跑 |
| [LAND.Family](LAND/家族.md) | 家族 | L3 |  | XWCore: World/Family | Params.csv#Family | 重做 | 部分 |
| [LAND.Government](LAND/政体.md) | 政体 | L3 |  | XWCore: World/Regime<br>XWCore: World/RegimeTypes | Regimes.csv<br>RegimeOffices.csv<br>RegimeMethods.csv<br>Params.csv#Regime | 重做 | 部分 |
| [LAND.Governor](LAND/王与城主.md) | 王与城主 | L3 | LAND.City | XWCore: World/Governor<br>XWCore: World/Offices |  | 保留 | 在跑 |
| [LAND.Improvements](LAND/改良.md) | 改良 | L3 |  | XWCore: World/ImprovementTypes<br>XWCore: World/ImprovementContent<br>XWCore: World/Improving<br>XWCore: World/Placement | Improvements.csv | 重做 | 在跑 |
| [LAND.Landmarks](LAND/神迹.md) | 神迹 | L1 |  | XWCore: World/LandmarkTypes<br>XWCore: World/LandmarkContent | NaturalWonders.csv<br>Params.csv#Landmark | 保留 | 在跑 |
| [LAND.Loyalty](LAND/倒戈.md) | 倒戈 | L3 | LAND.City | XWCore: World/Loyalty | Params.csv#Loyalty | 保留 | 部分 |
| [LAND.MapGen](LAND/地图生成.md) | 地图生成 | L4 |  | XWCore: MapGen/*<br>XWCore: MapGen/Passes/* | MapGenParams.csv | 保留 | 在跑 |
| [LAND.Monsters](LAND/怪物.md) | 怪物 | L3 |  | XWCore: World/Monsters | Monsters.csv<br>MonsterDrops.csv<br>Params.csv#Monster<br>Eras.csv | 重做 | 在跑 |
| [LAND.Posts](LAND/建筑岗位.md) | 建筑岗位 | L3 |  | XWCore: World/BuildingPosts | Params.csv#Posts | 保留 | 在跑 |
| [LAND.Production](LAND/生产.md) | 生产 | L3 | LAND.City | XWCore: World/ProductionQueue<br>XWCore: World/ProductionItem<br>XWCore: World/ProductionLedger |  | 重做 | 在跑 |
| [LAND.Progress](LAND/星位图.md) | 星位图 | L3 |  | XWCore: Progress/ProgressTree<br>XWCore: Progress/ProgressTypes<br>XWCore: Progress/ProgressContent<br>XWCore: Progress/CivilizationProgress<br>XWCore: Progress/BoostDetector | ProgressTree.json<br>UnlockTexts.csv<br>Params.csv#Progress | 重做 | 在跑 |
| [LAND.Projects](LAND/区域项目.md) | 区域项目 | L3 | LAND.Districts | XWCore: World/Projects<br>XWCore: World/ProjectTypes | Projects.csv | 删除 | 在跑 |
| [LAND.Resources](LAND/资源.md) | 资源 | L1 |  | XWCore: World/ResourceTypes<br>XWCore: World/ResourceContent | Resources.csv | 保留 | 在跑 |
| [LAND.Serenity](LAND/民心.md) | 民心 | L3 | LAND.City | XWCore: World/Serenity | Params.csv#Serenity<br>MoraleTiers.csv | 保留 | 在跑 |
| [LAND.Tile](LAND/地块.md) | 地块 | L1 |  | XWCore: World/WorldMap<br>XWCore: World/TileTypes<br>XWCore: World/TilePalette |  | 保留 | 在跑 |
| [LAND.TileActions](LAND/地块动作.md) | 地块动作 | L3 | LAND.Improvements | XWCore: World/UnitActions | Params.csv#UnitAction | 删除 | 在跑 |
| [LAND.Trade](LAND/商路.md) | 商路 | L3 | LAND.Diplomacy | XWCore: World/TradeRoutes | Params.csv#Trade | 保留 | 在跑 |
| [LAND.Wonders](LAND/构筑神迹.md) | 构筑神迹 | L3 |  | XWCore: World/Wonders | Wonders.csv<br>WonderDoctrineEffects.csv<br>Params.csv#Wonder | 重做 | 在跑 |
| [LAND.Yields](LAND/产出.md) | 产出 | L3 |  | XWCore: World/YieldTypes<br>XWCore: World/CityYields |  | 保留 | 在跑 |

## YOG · 横2 · 犹格棋局（14）

| Id | 名称 | 层 | 父 | 代码 | 数据 | 重构 | 状态 |
| --- | --- | --- | --- | --- | --- | --- | --- |
| [YOG.CivBirth](YOG/文明诞生.md) | 文明诞生 | L3 |  | XWCore: World/CivilizationBirth | Params.csv#CivBirth | 重做 | 在跑 |
| [YOG.Clamor](YOG/响动.md) | 响动 | L3 |  | XWCore: World/Clamor |  | 重做 | 在跑 |
| [YOG.DivineState](YOG/神的状态.md) | 神的状态 | L3 | YOG.Gods | XWCore: World/DivineState |  | 重做 | 在跑 |
| [YOG.Divinity](YOG/神性流动.md) | 神性流动 | L2 |  | XWCore: World/DivinityFlow |  | 保留 | 在跑 |
| [YOG.DoctrineSites](YOG/教义场所.md) | 教义场所 | L3 | YOG.Religion | XWCore: World/DoctrineSites | Params.csv#Church | 保留 | 在跑 |
| [YOG.Faith](YOG/信仰与传教.md) | 信仰与传教 | L3 |  | XWCore: World/Missionary | Params.csv#Faith | 保留 | 在跑 |
| [YOG.Gaze](YOG/神注视.md) | 神注视 | L3 |  | XWCore: World/Gaze | GodInterests.csv<br>GazeBoons.csv<br>Params.csv#Gaze | 重做 | 部分 |
| [YOG.Gods](YOG/神.md) | 神 | L1 |  | XWCore: Entity/GodTypes<br>XWCore: Entity/GodRegistry |  | 保留 | 在跑 |
| [YOG.Oracles](YOG/神谕.md) | 神谕 | L3 |  | XWCore: World/Oracles | Oracles.csv<br>Params.csv#Oracle | 重做 | 在跑 |
| [YOG.OuterGods](YOG/外神.md) | 外神 | L3 |  | XWCore: World/OuterGods |  | 重做 | 在跑 |
| [YOG.Reason](YOG/理性池.md) | 理性池 | L2 |  | XWCore: World/ReasonPool |  | 保留 | 在跑 |
| [YOG.Religion](YOG/宗教体制.md) | 教会 | L3 |  | XWCore: World/Church | Doctrines.csv<br>DoctrineAffinity.csv<br>AI/DoctrineLeans.csv<br>Params.csv#Church | 重做 | 部分 |
| [YOG.Wandering](YOG/游荡.md) | 游荡 | L3 | YOG.OuterGods | XWCore: World/Wandering |  | 删除 | 在跑 |
| [YOG.YogStart](YOG/犹格开局.md) | 犹格开局 | L3 |  | XWCore: World/YogStart | Params.csv#YogStart | 保留 | 在跑 |

## AGENT · 横3 · 代行者（10）

| Id | 名称 | 层 | 父 | 代码 | 数据 | 重构 | 状态 |
| --- | --- | --- | --- | --- | --- | --- | --- |
| [AGENT.Appeasement](AGENT/安抚物.md) | 安抚物 | L2 |  | XWCore: World/AppeasementTypes<br>XWCore: World/AppeasementKinds<br>XWCore: World/AppeasementRoll | AppeasementKinds.csv<br>Eras.csv | 保留 | 在跑 |
| [AGENT.Equipment](AGENT/装备与打造.md) | 装备与打造 | L3 |  | XWCore: World/EquipmentTypes<br>XWCore: World/Equipping<br>XWCore: World/Crafting | Equipment.csv<br>Params.csv#Equipment<br>Params.csv#Crafting | 重做 | 在跑 |
| [AGENT.Exploration](AGENT/探索.md) | 探索 | L3 |  |  |  | 重做 | 未做 |
| [AGENT.Obedience](AGENT/听令.md) | 听令 | L3 |  | XWCore: World/Obedience | Obedience.csv<br>BargainTerms.csv<br>Params.csv#Obedience | 保留 | 在跑 |
| [AGENT.Protagonist](AGENT/主角能力.md) | 主角能力 | L3 |  | XWCore: World/ProtagonistAbilities | ProtagonistAbilities.csv<br>Protagonist.json | 保留 | 在跑 |
| [AGENT.Rituals](AGENT/仪式献祭.md) | 仪式献祭 | L3 |  | XWCore: World/Rituals | Rituals.csv<br>Params.csv#Ritual | 重做 | 在跑 |
| [AGENT.Sequence](AGENT/序列与晋升.md) | 序列与晋升 | L3 |  | XWCore: World/Sequence<br>XWCore: World/SequencePromotion<br>XWCore: Entity/SequenceTable<br>XWCore: World/Mutations | SequencePromotion.csv<br>Params.csv#Promotion<br>Sequences.csv<br>Mutations.csv | 重做 | 在跑 |
| [AGENT.Treasure](AGENT/挖宝.md) | 挖宝 | L3 |  | XWCore: World/Treasure | Params.csv#Treasure | 删除 | 在跑 |
| [AGENT.Trials](AGENT/神迹闯关.md) | 神迹闯关 | L3 |  | XWCore: World/LandmarkTrials | LandmarkTrialRewards.csv<br>Params.csv#LandmarkTrial | 删除 | 在跑 |
| [AGENT.Truth](AGENT/真理问答.md) | 真理问答 | L3 | AGENT.Protagonist | XWCore: World/ProtagonistTruth | TruthQuestions.csv | 删除 | 在跑 |

## OUTER · 竖 · 外神谱系（3）

| Id | 名称 | 层 | 父 | 代码 | 数据 | 重构 | 状态 |
| --- | --- | --- | --- | --- | --- | --- | --- |
| [OUTER.Pantheon](OUTER/神谱与神的内容.md) | 神谱与神的内容 | L2 |  | XWCore: Entity/GodContent<br>XWCore: World/Pantheon | OracleGods.csv | 保留 | 在跑 |
| [OUTER.Pathways](OUTER/途径.md) | 途径 | L3 |  | XWCore: World/PathwayTraining |  | 保留 | 在跑 |
| [OUTER.Skills](OUTER/术式.md) | 术式 | L3 |  | XWCore: World/SignatureSkills<br>XWCore: World/NeutralSkillPool<br>XWCore: World/SkillEffects<br>XWCore: World/SkillResearch<br>XWCore: World/SkillSlots<br>XWCore: World/Domains | SignatureSkills.csv<br>Playstyles.csv<br>NeutralSkills.csv<br>SkillEffects.json<br>Params.csv#SkillResearch<br>zh-Hans/Skills.csv | 重做 | 在跑 |

## DRIVE · 驱动（7）

| Id | 名称 | 层 | 父 | 代码 | 数据 | 重构 | 状态 |
| --- | --- | --- | --- | --- | --- | --- | --- |
| [DRIVE.Commands](DRIVE/指令层.md) | 指令层 | L5 |  | XWCore: World/Commands |  | 重做 | 在跑 |
| [DRIVE.LLM](DRIVE/大模型.md) | 大模型 | L5 |  | XWCore: World/ModelPrompt<br>XWCore: World/ModelMemory<br>XW: LLM/* | LLM.csv<br>AI/Decisions.csv<br>AI/Gods.csv<br>AI/Prompt_*.md | 重做 | 在跑 |
| [DRIVE.Observation](DRIVE/观察层.md) | 观察层 | L5 |  | XWCore: World/Observation |  | 重做 | 在跑 |
| [DRIVE.PlayerEvents](DRIVE/玩家事件.md) | 玩家事件 | L5 |  | XWCore: World/PlayerEvents | PlayerEvents.csv | 重做 | 在跑 |
| [DRIVE.PlayerInput](DRIVE/玩家输入与开发命令.md) | 玩家输入与开发命令 | L5 |  | XW: Game/XWDemoPlayerController<br>XW: Game/XWDevCommands<br>XW: Game/XWConsoleCommands |  | 保留 | 在跑 |
| [DRIVE.Replay](DRIVE/重放.md) | 重放 | L5 |  | XWCore: World/Replay |  | 保留 | 在跑 |
| [DRIVE.RuleAI](DRIVE/规则兜底.md) | 规则兜底 | L5 |  | XWCore: World/Rules<br>XWCore: World/AITactics<br>XWCore: World/BehaviorTree<br>XWEditorTools: AITree/*<br>XWEditorTools: XWEditorToolsModule | AI/*.json<br>AI/Tactics.csv<br>Params.csv#AI | 重做 | 在跑 |
