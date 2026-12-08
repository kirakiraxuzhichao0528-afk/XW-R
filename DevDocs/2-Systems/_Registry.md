<!-- 自动生成：py -3 Scripts/devdocs.py。勿手改，改卡片后重新生成 -->

# 系统注册表
每个系统一行。改卡片头部，不改这里。

## COURT · 核心 · 教廷（7）

| Id | 名称 | 层 | 父 | 代码 | 数据 | 重构 | 状态 |
| --- | --- | --- | --- | --- | --- | --- | --- |
| [AGENT.Obedience](COURT/听令.md) | 听令 | L3 |  | XWCore: World/Obedience | Obedience.csv<br>BargainTerms.csv<br>Params.csv#Obedience | 保留 | 在跑 |
| [COURT.Authority](COURT/王的威望与权能.md) | 王的威望与权能 | L3 |  | XWCore: World/Authority<br>XWCore: World/AuthorityScratch<br>XWCore: World/YogAbilities | Params.csv#Authority<br>Sequences.csv<br>YogAbilities.csv<br>Params.csv#YogAbilities<br>zh-Hans/YogAbilities.csv | 保留 | 部分 |
| [COURT.CourtDay](COURT/御前日与召见.md) | 御前日与召见 | L5 |  | XWCore: World/CourtDay<br>XWCore: World/Dialogue<br>XWCore: World/YearReport<br>XW: UI/C3/XWC3Court<br>XW: UI/C3/SXWCourtShell<br>XW: UI/C3/SXWCourtHub<br>XW: UI/C3/SXWCourtDialogs<br>XW: UI/C3/SXWMemorialsPage<br>XW: UI/C3/SXWPetitionPaper<br>XW: UI/C3/SXWDocsPage<br>XW: UI/C3/SXWTalkWindow<br>XW: UI/C3/SXWTalkPages | Params.csv#Aging<br>CourtSegments.csv<br>DialogueIntents.csv<br>TalkKinds.csv<br>TalkFaces.csv<br>TalkWritebacks.csv<br>Params.csv#Dialogue | 保留 | 部分 |
| [COURT.Edicts](COURT/敕令.md) | 敕令 | L3 |  | XWCore: World/Edicts<br>XWCore: World/EdictActions<br>XWCore: World/EdictActionsShared<br>XWCore: World/EdictDuties<br>XWCore: World/EdictChecks<br>XWCore: World/EdictInstant<br>XWCore: World/EdictSchemes<br>XWCore: World/EdictsShared<br>XWCore: World/EdictFields | Edicts.csv<br>EdictKinds.csv<br>SchemeGoals.csv<br>MemorialCauses.csv#SchemeAdvice<br>ReignNames.csv<br>Params.csv#Edicts | 保留 | 部分 |
| [DRIVE.PlayerEvents](COURT/呈报.md) | 呈报 | L5 |  | XWCore: World/PlayerEvents<br>XWCore: World/Alerts<br>XWCore: World/Memorials<br>XWCore: World/MemorialsShared<br>XWCore: World/MemorialsInspect<br>XWCore: World/MemorialsBatches<br>XWCore: World/MemorialsEvents<br>XWCore: World/Cases | PlayerEvents.csv<br>MemorialCauses.csv<br>CaseKinds.csv<br>CaseAsks.csv<br>CaseActions.csv<br>CaseDramas.csv<br>Params.csv#Memorials | 保留 | 部分 |
| [LAND.Government](COURT/制度.md) | 制度 | L3 |  | XWCore: World/Regime<br>XWCore: World/RegimeTypes<br>XWCore: World/RegimeParams<br>XWCore: World/Institutions<br>XWCore: World/Policies | Regimes.csv<br>Institutions.csv<br>InstitutionDuties.csv<br>Policies.csv<br>Params.csv#Regime | 保留 | 部分 |
| [LAND.Governor](COURT/官爵与朋党.md) | 官爵与朋党 | L3 | LAND.City | XWCore: World/Governor<br>XWCore: World/Offices<br>XWCore: World/Factions | Offices.csv<br>OfficeGrades.csv<br>Peerages.csv<br>Params.csv#Regime<br>Params.csv#Factions | 保留 | 在跑 |

## STORY · 核心 · 剧情与记录（2）

| Id | 名称 | 层 | 父 | 代码 | 数据 | 重构 | 状态 |
| --- | --- | --- | --- | --- | --- | --- | --- |
| [BASE.Chronicle](STORY/编年史与世界事件.md) | 编年史与世界事件 | L2 |  | XWCore: World/Chronicle<br>XWCore: World/WorldEvents | ChronicleKinds.csv<br>Chronicle.csv | 保留 | 在跑 |
| [BASE.Story](STORY/剧情引擎.md) | 剧情引擎 | L4 |  | XWCore: Story/* | Story/*.json<br>Story.csv<br>Params.csv#Story | 重做 | 部分 |

## ECON · 支撑 · 经济（9）

| Id | 名称 | 层 | 父 | 代码 | 数据 | 重构 | 状态 |
| --- | --- | --- | --- | --- | --- | --- | --- |
| [LAND.City](ECON/城市.md) | 城市 | L3 |  | XWCore: Entity/CityTypes<br>XWCore: Entity/CityRegistry<br>XWCore: World/CityGrowth<br>XWCore: World/CityGrowthParams<br>XWCore: World/CityBorders<br>XWCore: World/BorderParams<br>XWCore: World/Serenity<br>XWCore: World/SerenityParams<br>XWCore: World/Relocation | Params.csv#CityFounding<br>Params.csv#CityGrowth<br>Params.csv#Border<br>Params.csv#Serenity<br>MoraleTiers.csv<br>Params.csv#Relocation<br>CityNames.csv<br>zh-Hans/CityNames.csv | 保留 | 在跑 |
| [LAND.Districts](ECON/建筑.md) | 建筑 | L3 |  | XWCore: Entity/DistrictTypes<br>XWCore: Entity/BuildingTypes<br>XWCore: Entity/DistrictRegistry<br>XWCore: World/BuildingPosts<br>XWCore: World/BuildingTiles | Buildings.csv<br>HomeBuildSites.csv<br>Params.csv#District<br>Params.csv#Posts<br>Buildings.csv#Effects | 保留 | 在跑 |
| [LAND.Finance](ECON/财政.md) | 财政 | L3 |  | XWCore: World/Revenue | Params.csv#Revenue | 保留 | 在跑 |
| [LAND.Improvements](ECON/改良.md) | 地块经营 | L3 |  | XWCore: World/ImprovementTypes<br>XWCore: World/ImprovementContent<br>XWCore: World/Improving<br>XWCore: World/UnitActions<br>XWCore: World/UnitActionParams<br>XWCore: World/Placement | Improvements.csv<br>ErrandKinds.csv<br>Params.csv#District<br>Params.csv#UnitAction | 保留 | 在跑 |
| [LAND.Production](ECON/生产.md) | 生产 | L3 | LAND.City | XWCore: World/ProductionQueue<br>XWCore: World/ProductionItem<br>XWCore: World/Projects<br>XWCore: World/ProjectTypes<br>XWCore: World/CityPlans | Projects.csv | 保留 | 在跑 |
| [LAND.Resources](ECON/资源.md) | 资源 | L1 |  | XWCore: World/ResourceTypes<br>XWCore: World/ResourceContent | Resources.csv | 保留 | 在跑 |
| [LAND.Trade](ECON/商路与集市.md) | 商路与集市 | L3 | LAND.Diplomacy | XWCore: World/TradeRoutes<br>XWCore: World/Market<br>XWCore: World/Commerce | Params.csv#Trade<br>Params.csv#Market<br>Params.csv#Commerce | 保留 | 在跑 |
| [LAND.Wonders](ECON/构筑神迹.md) | 构筑神迹 | L3 |  | XWCore: World/Wonders<br>XWCore: World/WonderParams | Wonders.csv<br>Params.csv#Wonder | 保留 | 在跑 |
| [LAND.Yields](ECON/产出.md) | 产出 | L3 |  | XWCore: World/YieldTypes<br>XWCore: World/CityYields<br>XWCore: World/Revenue | Params.csv#Revenue<br>TerrainYields.csv | 保留 | 在跑 |

## GROWTH · 支撑 · 成长（6）

| Id | 名称 | 层 | 父 | 代码 | 数据 | 重构 | 状态 |
| --- | --- | --- | --- | --- | --- | --- | --- |
| [AGENT.Appeasement](GROWTH/安抚物与装备.md) | 安抚物与装备 | L3 |  | XWCore: World/AppeasementTypes<br>XWCore: World/AppeasementKinds<br>XWCore: World/AppeasementRoll<br>XWCore: World/EquipmentTypes<br>XWCore: World/EquipmentParams<br>XWCore: World/Equipping<br>XWCore: World/Crafting<br>XWCore: World/CraftingParams<br>XWCore: World/Aptitude | AppeasementKinds.csv<br>AppeasementTiers.csv<br>Equipment.csv<br>Params.csv#Equipment<br>Params.csv#Crafting<br>Params.csv#Aptitude | 保留 | 在跑 |
| [AGENT.Exploration](GROWTH/探索.md) | 探索 | L3 |  | XWCore: World/Exploration<br>XWCore: World/ExplorationContent | ExploreTemplates.csv<br>FallenLeafKinds.csv<br>LeafRings.csv<br>AppeasementTiers.csv<br>Params.csv#Exploration<br>Params.csv#FallenLeaf<br>Params.csv#MythicGift<br>zh-Hans/Explore.csv | 保留 | 在跑 |
| [AGENT.Sequence](GROWTH/序列与晋升.md) | 序列与晋升 | L3 |  | XWCore: World/Sequence<br>XWCore: World/SequenceParams<br>XWCore: World/SequencePromotion<br>XWCore: Entity/SequenceTable<br>XWCore: World/Mutations<br>XWCore: World/Era | SequencePromotion.csv<br>Params.csv#Promotion<br>Sequences.csv<br>Mutations.csv<br>Params.csv#Era | 保留 | 部分 |
| [LAND.Landmarks](GROWTH/神迹.md) | 神迹 | L1 |  | XWCore: World/LandmarkTypes<br>XWCore: World/LandmarkContent | NaturalWonders.csv<br>Params.csv#Landmark | 保留 | 在跑 |
| [LAND.Progress](GROWTH/星位图.md) | 星位图 | L3 |  | XWCore: Progress/ProgressTree<br>XWCore: Progress/ProgressTypes<br>XWCore: Progress/ProgressContent<br>XWCore: Progress/CivilizationProgress<br>XWCore: Progress/UnlockTexts | ProgressTree.json<br>UnlockTexts.csv | 保留 | 在跑 |
| [OUTER.Skills](GROWTH/术式.md) | 术式 | L3 |  | XWCore: World/SignatureSkills<br>XWCore: World/NeutralSkillPool<br>XWCore: World/SkillEffects<br>XWCore: World/SkillResearch<br>XWCore: World/SkillResearchParams<br>XWCore: World/SkillSlots<br>XWCore: World/Domains | SignatureSkills.csv<br>Playstyles.csv<br>NeutralSkills.csv<br>SkillEffects.json<br>Params.csv#SkillResearch<br>zh-Hans/Skills.csv | 保留 | 在跑 |

## SOCIETY · 支撑 · 人与社会（8）

| Id | 名称 | 层 | 父 | 代码 | 数据 | 重构 | 状态 |
| --- | --- | --- | --- | --- | --- | --- | --- |
| [BASE.Bonds](SOCIETY/关系规则.md) | 关系规则 | L3 |  | XWCore: World/Entry<br>XWCore: World/Bonds<br>XWCore: World/Stances | MarriageCustoms.csv<br>RelationEvents.csv<br>SocialRules.csv<br>BondRules.csv<br>TypeRelations.csv<br>TypeRelationKinds.csv<br>Params.csv#Bonds<br>Params.csv#Romance<br>Params.csv#Stances | 保留 | 部分 |
| [BASE.Experience](SOCIETY/经历.md) | 经历 | L2 |  | XWCore: World/Experience<br>XWCore: World/ExperienceParams<br>XWCore: Entity/ExperienceTypes<br>XWCore: World/Dossier | RelationEvents.csv<br>Params.csv#Experience<br>DossierEvents.csv<br>Params.csv#Dossier<br>zh-Hans/Dossier.csv | 保留 | 在跑 |
| [BASE.Network](SOCIETY/关系网络.md) | 关系网络 | L2 |  | XWCore: World/Network<br>XWCore: World/Interests<br>XWCore: World/Territory | RelationKinds.csv<br>RelationCounters.csv<br>Interests.csv<br>Params.csv#Network | 保留 | 部分 |
| [BASE.Person](SOCIETY/人.md) | 人 | L1 |  | XWCore: Entity/PersonTypes<br>XWCore: Entity/PersonFactory<br>XWCore: Entity/PersonTemplate<br>XWCore: Entity/AttributeTypes<br>XWCore: Entity/NameTable<br>XWCore: Entity/NameContent<br>XWCore: Entity/AppearanceTypes<br>XWCore: Entity/AppearanceContent<br>XWCore: Entity/AppearanceRoll<br>XWCore: Entity/AuthoredCharacter<br>XWCore: Entity/RollDistribution<br>XWCore: Entity/LifeStage<br>XWCore: World/Aging<br>XWCore: World/AgingParams<br>XWCore: Entity/Personality<br>XWCore: Entity/PersonalityTypes | Params.csv#LifeStage<br>PersonTemplates.json<br>Names.csv<br>Palettes.csv<br>Params.csv#Aging<br>AI/Tendencies.csv<br>Params.csv#Appearance<br>zh-Hans/Names.csv<br>PersonalityQuestions.csv<br>PersonalityTypes.csv<br>Licenses/TypeJung-LICENSE.txt<br>Params.csv#Personality | 保留 | 部分 |
| [BASE.PersonaTags](SOCIETY/角色词条.md) | 角色词条 | L3 |  | XWCore: World/PersonaTags | PersonaTags.csv<br>Params.csv#PersonaTags | 保留 | 部分 |
| [BASE.Tastes](SOCIETY/爱好与需求.md) | 爱好与需求 | L3 |  | XWCore: World/Tastes | Params.csv#Tastes | 保留 | 部分 |
| [LAND.Family](SOCIETY/情爱与家族.md) | 情爱与家族 | L3 |  | XWCore: World/Family<br>XWCore: World/Romance<br>XWCore: World/Kin | Params.csv#Family | 保留 | 部分 |
| [LAND.Loyalty](SOCIETY/倒戈.md) | 倒戈 | L3 | LAND.City | XWCore: World/Loyalty<br>XWCore: World/LoyaltyParams | Params.csv#Loyalty | 保留 | 部分 |

## NATIONS · 支撑 · 国与国（6）

| Id | 名称 | 层 | 父 | 代码 | 数据 | 重构 | 状态 |
| --- | --- | --- | --- | --- | --- | --- | --- |
| [BASE.CityDefense](NATIONS/城市攻防.md) | 城市攻防 | L3 | BASE.Combat | XWCore: World/CityDefense |  | 保留 | 在跑 |
| [BASE.Combat](NATIONS/战斗.md) | 战斗 | L3 |  | XWCore: World/Combat<br>XWCore: World/CombatAction<br>XWCore: World/BattleZones<br>XWCore: World/Morale<br>XWCore: World/Captives<br>XWCore: World/Assassination<br>XWCore: World/BattleLog<br>XWCore: World/BattleLogScratch | Params.csv#Combat<br>Params.csv#Morale<br>Params.csv#Captives<br>Params.csv#Assassins | 保留 | 在跑 |
| [BASE.CombatState](NATIONS/敌我与交战.md) | 敌我与交战 | L2 |  | XWCore: World/BattleState<br>XWCore: World/CombatStats<br>XWCore: World/CombatParams<br>XWCore: World/Relations |  | 保留 | 在跑 |
| [BASE.Vision](NATIONS/视野与认知.md) | 视野与认知 | L2 |  | XWCore: Vision/* | Params.csv#Vision | 保留 | 在跑 |
| [LAND.Diplomacy](NATIONS/外交.md) | 外交 | L3 |  | XWCore: World/Diplomacy<br>XWCore: World/DiplomacyParams<br>XWCore: World/DiplomacyAcquaintance<br>XWCore: World/DiplomacyDeals<br>XWCore: World/DiplomacyShared<br>XWCore: World/Pacts | Params.csv#Diplomacy<br>Params.csv#Pacts<br>Params.csv#War<br>WarGoals.csv | 保留 | 在跑 |
| [LAND.Monsters](NATIONS/怪物.md) | 怪物 | L3 |  | XWCore: World/Monsters | Monsters.csv<br>MonsterDrops.csv<br>NestTiers.csv<br>Params.csv#Monster | 保留 | 在跑 |

## GODS · 支撑 · 诸神（6）

| Id | 名称 | 层 | 父 | 代码 | 数据 | 重构 | 状态 |
| --- | --- | --- | --- | --- | --- | --- | --- |
| [YOG.CivBirth](GODS/开局与建国.md) | 开局与建国 | L3 |  | XWCore: World/CivilizationBirth<br>XWCore: World/CivBirthParams<br>XWCore: World/YogStart<br>XWCore: World/YogStartParams<br>XWCore: World/Adam | Params.csv#CivBirth<br>Params.csv#YogStart<br>Params.csv#Adam<br>Protagonist.json | 保留 | 在跑 |
| [YOG.Faith](GODS/信仰.md) | 信仰 | L3 |  | XWCore: World/Missionary<br>XWCore: World/FaithParams | Params.csv#Faith | 保留 | 部分 |
| [YOG.Gaze](GODS/神注视.md) | 神注视 | L3 |  | XWCore: World/Gaze | GodInterests.csv<br>GazeBoons.csv<br>Params.csv#Gaze | 保留 | 部分 |
| [YOG.Gods](GODS/神.md) | 神 | L3 |  | XWCore: Entity/GodTypes<br>XWCore: Entity/GodRegistry<br>XWCore: World/DivineState<br>XWCore: World/DivineStateParams<br>XWCore: Entity/GodContent<br>XWCore: World/Pantheon<br>XWCore: World/PantheonParams<br>XWCore: World/DivinityFlow<br>XWCore: World/GodKingdom<br>XWCore: World/HomeTerrain | Pathways.csv<br>PantheonRelations.csv<br>Params.csv#DivinityFlow<br>Params.csv#Pathway | 保留 | 在跑 |
| [YOG.Oracles](GODS/神谕.md) | 神谕 | L3 |  | XWCore: World/Oracles<br>XW: UI/C3/SXWOraclePage<br>XW: UI/C3/SXWOracleReveal | Params.csv#Oracle<br>OracleArcana.csv<br>OracleItems.csv<br>OracleRewards.csv | 保留 | 在跑 |
| [YOG.OuterGods](GODS/外神.md) | 外神 | L3 |  | XWCore: World/OuterGods<br>XWCore: World/Nyarlathotep<br>XWCore: World/GodWar<br>XWCore: World/Ultimates | Params.csv#Nyar<br>Params.csv#OuterGods<br>OuterGodsBeyond.csv<br>Params.csv#StarBattle<br>Params.csv#Expedition<br>Params.csv#Ultimate<br>Ultimates.csv<br>Monsters.csv | 保留 | 在跑 |

## DRIVE · 驱动（6）

| Id | 名称 | 层 | 父 | 代码 | 数据 | 重构 | 状态 |
| --- | --- | --- | --- | --- | --- | --- | --- |
| [BASE.Weights](DRIVE/规则AI权重表.md) | 规则 AI 权重表 | L1 |  | XWCore: World/AIRules | AIRules.csv | 保留 | 在跑 |
| [DRIVE.Commands](DRIVE/指令与观察.md) | 指令与观察 | L5 |  | XWCore: World/Commands<br>XWCore: World/Observation<br>XWCore: World/ObservationActions<br>XWCore: World/ObservationJson<br>XWCore: World/AIParams<br>XWCore: World/Replay |  | 保留 | 在跑 |
| [DRIVE.CourtAI](DRIVE/别国朝廷AI.md) | 别国朝廷 AI | L5 |  | XWCore: World/AICourt | AI/EdictBundles.csv<br>AI/SchemeAdvice.csv<br>AI/PolicyFlavors.csv<br>WarReasons.csv | 保留 | 在跑 |
| [DRIVE.LLM](DRIVE/大模型.md) | 大模型 | L5 |  | XWCore: World/ModelDesk<br>XW: LLM/XWLLMClient<br>XW: LLM/XWModelDesk<br>XW: LLM/XWLLMCommands | LLM.csv<br>zh-Hans/Prompt.csv | 保留 | 在跑 |
| [DRIVE.PlayerInput](DRIVE/开发与长跑工具.md) | 开发与长跑工具 | L5 |  | XW: Game/XWDemoPlayerController<br>XW: Game/XWDemoPlayerControllerShell<br>XW: Game/XWDevCommands<br>XW: Game/XWDevCommandsCity<br>XW: Game/XWDevCommandsPeople<br>XW: Game/XWDevCommandsUI<br>XW: Game/XWDevCommandsWar<br>XW: Game/XWDevCommandsWorld<br>XW: Game/XWDevDrive<br>XW: Game/XWConsoleCommands<br>XWCore: World/SimStats<br>XWCore: World/Autopilot<br>XWEditorTools: XWEditorToolsModule | Sandbox/era-promotion.json | 保留 | 在跑 |
| [DRIVE.RuleAI](DRIVE/规则AI.md) | 规则 AI | L5 |  | XWCore: World/Rules<br>XWCore: World/Rules/RulesTurn<br>XWCore: World/Rules/RulesKing<br>XWCore: World/Rules/RulesGovernor<br>XWCore: World/Rules/RulesPeople<br>XWCore: World/Rules/RulesDispatch<br>XWCore: World/Rules/RulesExpansion<br>XWCore: World/Rules/RulesCombat<br>XWCore: World/Rules/RulesPromotion<br>XWCore: World/Rules/RulesDispatchTree<br>XWCore: World/Rules/RulesTrade<br>XWCore: World/Rules/RulesShared<br>XWCore: World/RulesScratch<br>XWCore: World/RuleStats<br>XWCore: World/BehaviorTree<br>XWCore: World/AIUtility<br>XWCore: World/AIDecisions | AI/*.json<br>AI/Coverage.csv<br>AI/Tendencies.csv<br>AI/Considerations.csv<br>AI/Options.csv<br>Params.csv#AI | 保留 | 在跑 |

## WORLD · 底座 · 世界（12）

| Id | 名称 | 层 | 父 | 代码 | 数据 | 重构 | 状态 |
| --- | --- | --- | --- | --- | --- | --- | --- |
| [BASE.Data](WORLD/数据与工具.md) | 数据与工具 | L0 |  | XWCore: Core/XWData<br>XWCore: Core/XWParams<br>XWCore: Core/XWId<br>XWCore: Core/XWArchive<br>XWCore: Core/XWText<br>XWCore: Core/XWRandom<br>XWCore: Core/XWDiag<br>XWCore: Core/XWLog<br>XWCore: XWCorePCH<br>XW: Game/XWGameLog | Params.csv<br>Core.csv<br>Enums.csv<br>Content.csv<br>zh-Hans/Data.csv | 保留 | 在跑 |
| [BASE.Documents](WORLD/文书与案.md) | 文书与案 | L2 |  | XWCore: World/Documents | Params.csv#Documents | 保留 | 部分 |
| [BASE.Effects](WORLD/效果.md) | 效果 | L2 |  | XWCore: World/EffectExecutor<br>XWCore: World/EffectRules<br>XWCore: World/BattleEffects<br>XWCore: Entity/SkillOps<br>XWCore: Entity/SkillOpTypes<br>XWCore: Entity/StatusTable<br>XWCore: World/EffectHost<br>XWCore: World/Modifiers<br>XWCore: World/DevModifierScratch<br>XWCore: World/BuildingModifiers<br>XWCore: World/LandmarkModifiers | ModifierEffects.csv<br>Statuses.csv | 保留 | 在跑 |
| [BASE.Entity](WORLD/实体表.md) | 实体表 | L1 |  | XWCore: Entity/EntityRegistry<br>XWCore: Entity/EntityHandles<br>XWCore: Entity/UnitQuery<br>XWCore: Entity/XWHandle<br>XWCore: Entity/CivilizationTypes |  | 保留 | 在跑 |
| [BASE.Errands](WORLD/差事.md) | 差事 | L2 |  | XWCore: World/Errands<br>XWCore: World/ErrandPlans | ErrandKinds.csv<br>ErrandPlans.json<br>Params.csv#Errands | 保留 | 部分 |
| [BASE.Movement](WORLD/移动.md) | 移动 | L2 |  | XWCore: Movement/*<br>XWCore: World/MoveOrders | Params.csv#Movement<br>Params.csv#PersonMovement<br>Params.csv#Abyss | 保留 | 在跑 |
| [BASE.Spatial](WORLD/空间查询.md) | 空间查询 | L2 |  | XWCore: World/Spatial | Ranges.csv | 保留 | 部分 |
| [BASE.World](WORLD/世界与回合.md) | 世界与回合 | L5 |  | XWCore: World/XWWorld<br>XWCore: World/XWWorldGenesis<br>XWCore: World/XWWorldCities<br>XWCore: World/XWWorldTurn<br>XWCore: World/XWWorldTreasury<br>XWCore: World/WorldMovement<br>XWCore: World/WorldVision<br>XWCore: World/WorldAppearance<br>XWCore: World/CityPass<br>XWCore: World/WorldScratch<br>XWCore: World/Abyss<br>XWCore: XWCoreModule<br>XWCore: Turn/* |  | 保留 | 在跑 |
| [LAND.Disasters](WORLD/灾害.md) | 灾害 | L3 | LAND.Tile | XWCore: World/Disasters | Disasters.csv<br>Params.csv#Disaster<br>Data.csv#Disasters.* | 保留 | 在跑 |
| [LAND.MapGen](WORLD/地图生成.md) | 地图生成 | L4 |  | XWCore: MapGen/*<br>XWCore: MapGen/Passes/* | MapGenParams.csv | 保留 | 在跑 |
| [LAND.Tile](WORLD/地图.md) | 地图 | L1 |  | XWCore: World/WorldMap<br>XWCore: World/TileTypes<br>XWCore: World/TilePalette<br>XWCore: Hex/*<br>XWCore: Render/HexRaster |  | 保留 | 在跑 |
| [YOG.Reason](WORLD/账.md) | 账 | L2 |  | XWCore: World/ReasonPool<br>XWCore: World/Items<br>XWCore: World/ItemsScratch<br>XWCore: World/ItemTypes<br>XWCore: World/ItemContent<br>XWCore: World/Holdings | Params.csv#Reason<br>Params.csv#Holdings | 保留 | 在跑 |

## META · 底座 · 元系统（2）

| Id | 名称 | 层 | 父 | 代码 | 数据 | 重构 | 状态 |
| --- | --- | --- | --- | --- | --- | --- | --- |
| [BASE.Save](META/存档.md) | 存档 | L4 |  | XWCore: World/XWWorldSave<br>XW: Game/XWSaveFile<br>XW: Game/XWNewGameConfigIO |  | 保留 | 在跑 |
| [BASE.Shell](META/游戏流程.md) | 游戏流程 | L6 |  | XW: Game/XWDemoGameMode<br>XW: Game/XWSessionSubsystem<br>XW: Game/XWGameUserSettings<br>XW: Frontend/XWFrontGameMode | zh-Hans/Menu.csv<br>zh-Hans/Settings.csv | 保留 | 在跑 |
