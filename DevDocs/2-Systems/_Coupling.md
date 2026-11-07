<!-- 自动生成：py -3 Scripts/devdocs.py。勿手改，改卡片后重新生成 -->

# 代码耦合

脚本扫描代码里的命名空间函数调用（`XWxxx::`）得出：设计依赖写在卡片 `upstream`，这里是代码的实际情况，两者的差就是解耦清单。没算 `FXWWorld` 的成员函数和只读类型，是下限。驱动与呈现层（`L5` / `L6`）调用谁都合理，不计入耦合。

## 汇总

| 指标 | 现在 | 基线 |
| --- | --- | --- |
| 互相调用（对） | 10 | 10 |
| 最大的环（个系统） | 22 | 22 |
| 向上层调用（条） | 3 | 3 |
| 规则层之间的调用（条） | 460 | 460 |
| 驱动与呈现层发出的调用（不计） | 535 | — |

指标只许降不许升：涨了 `devdocs.py` 会警告；降了之后跑 `py -3 Scripts/devdocs.py --ratchet` 记成新基线。

## 互相调用（10 对）

| 系统 A | 系统 B | A 调 B 经由 | B 调 A 经由 |
| --- | --- | --- | --- |
| [AGENT.Appeasement](GROWTH/安抚物与装备.md) | [AGENT.Sequence](GROWTH/序列与晋升.md) | `XWSequence` | `XWAppeasementKinds` |
| [AGENT.Sequence](GROWTH/序列与晋升.md) | [BASE.Effects](WORLD/效果.md) | `XWModifiers` | `XWEra` |
| [BASE.Bonds](SOCIETY/关系规则.md) | [LAND.Family](SOCIETY/情爱与家族.md) | `XWKin` | `XWBonds`、`XWStances` |
| [BASE.Effects](WORLD/效果.md) | [LAND.Districts](ECON/建筑.md) | `XWBuilding` | `XWBuildingModifiers`、`XWModifiers` |
| [LAND.Disasters](WORLD/灾害.md) | [LAND.Trade](ECON/商路与集市.md) | `XWTrade` | `XWDisasters` |
| [LAND.Districts](ECON/建筑.md) | [LAND.Governor](COURT/官爵与朋党.md) | `XWGovernor` | `XWBuilding` |
| [LAND.Family](SOCIETY/情爱与家族.md) | [LAND.Governor](COURT/官爵与朋党.md) | `XWGovernor`、`XWOffices` | `XWFamily`、`XWKin` |
| [LAND.Governor](COURT/官爵与朋党.md) | [YOG.Faith](GODS/信仰.md) | `XWChurch` | `XWGovernor` |
| [LAND.Improvements](ECON/改良.md) | [YOG.Faith](GODS/信仰.md) | `XWChurch` | `XWImprove`、`XWImprovements` |
| [YOG.Gods](GODS/神.md) | [YOG.Reason](WORLD/账.md) | `XWItems` | `XWPantheonContent` |

## 向上层调用（3 条）

按卡片的 `layer` 判断；层本身在第 4 步还会调整。

| 调用方 | 层 | 被调方 | 层 | 经由 |
| --- | --- | --- | --- | --- |
| [BASE.Effects](WORLD/效果.md) | L2 | [AGENT.Sequence](GROWTH/序列与晋升.md) | L3 | `XWEra` |
| [BASE.Effects](WORLD/效果.md) | L2 | [LAND.Districts](ECON/建筑.md) | L3 | `XWBuilding` |
| [YOG.Reason](WORLD/账.md) | L2 | [YOG.Gods](GODS/神.md) | L3 | `XWPantheonContent` |

## 环（3 个）

1. **22 个系统**：AGENT.Appeasement、AGENT.Sequence、BASE.Bonds、BASE.CityDefense、BASE.Effects、BASE.Errands、BASE.Movement、BASE.Spatial、COURT.Authority、LAND.City、LAND.Districts、LAND.Family、LAND.Government、LAND.Governor、LAND.Improvements、LAND.Progress、LAND.Wonders、OUTER.Skills、YOG.CivBirth、YOG.Faith、YOG.Gaze、YOG.OuterGods
2. **3 个系统**：BASE.Combat、LAND.Disasters、LAND.Trade
3. **2 个系统**：YOG.Gods、YOG.Reason

## 每个系统

| 系统 | 调用（规则层） | 被调用（规则层） | 代码有、设计没声明 |
| --- | --- | --- | --- |
| [AGENT.Appeasement](GROWTH/安抚物与装备.md) | AGENT.Sequence、BASE.Chronicle、BASE.Data、BASE.Effects、BASE.Network、BASE.Person、LAND.Progress、LAND.Resources、OUTER.Skills、YOG.Reason | AGENT.Exploration、AGENT.Sequence、BASE.Combat、BASE.Story、BASE.Tastes、LAND.Diplomacy、LAND.Monsters、LAND.Production、LAND.Trade、YOG.Oracles | 10 |
| [AGENT.Exploration](GROWTH/探索.md) | AGENT.Appeasement、BASE.Bonds、BASE.Chronicle、BASE.Combat、BASE.Data、BASE.Effects、BASE.Errands、BASE.Movement、BASE.Network、BASE.Person、COURT.Authority、LAND.Disasters、LAND.Landmarks、LAND.Monsters、LAND.Progress、LAND.Resources、LAND.Tile、OUTER.Skills、YOG.Gaze、YOG.Reason | BASE.Story、LAND.Production | 20 |
| [AGENT.Obedience](COURT/听令.md) | BASE.Chronicle、BASE.Data、BASE.Network、BASE.Person、BASE.Tastes、COURT.Authority、LAND.Government、LAND.Governor、LAND.Resources、YOG.Reason | — | 10 |
| [AGENT.Sequence](GROWTH/序列与晋升.md) | AGENT.Appeasement、BASE.Chronicle、BASE.Data、BASE.Effects、BASE.Network、BASE.Person、LAND.Districts、LAND.Wonders、OUTER.Skills、YOG.Gods、YOG.Reason | AGENT.Appeasement、BASE.Effects、BASE.Tastes、LAND.Government、YOG.CivBirth、YOG.Oracles、YOG.OuterGods | 11 |
| [BASE.Bonds](SOCIETY/关系规则.md) | BASE.Chronicle、BASE.CombatState、BASE.Data、BASE.Effects、BASE.Experience、BASE.Network、BASE.Person、LAND.Family | AGENT.Exploration、BASE.Combat、BASE.Story、COURT.Authority、COURT.Edicts、LAND.City、LAND.Districts、LAND.Family、LAND.Loyalty、YOG.CivBirth、YOG.Faith、YOG.Gaze、YOG.Oracles、YOG.OuterGods | 7 |
| [BASE.Chronicle](STORY/编年史与世界事件.md) | BASE.Data、BASE.Network | AGENT.Appeasement、AGENT.Exploration、AGENT.Obedience、AGENT.Sequence、BASE.Bonds、BASE.CityDefense、BASE.Combat、BASE.Errands、BASE.Story、COURT.Edicts、LAND.Diplomacy、LAND.Disasters、LAND.Family、LAND.Finance、LAND.Government、LAND.Governor、LAND.Improvements、LAND.Loyalty、LAND.Production、LAND.Trade、LAND.Wonders、OUTER.Skills、YOG.CivBirth、YOG.Faith、YOG.Gaze、YOG.Gods、YOG.Oracles、YOG.OuterGods | 2 |
| [BASE.CityDefense](NATIONS/城市攻防.md) | BASE.Chronicle、BASE.CombatState、BASE.Data、BASE.Effects、BASE.Movement、BASE.Person、LAND.Districts、LAND.Governor、LAND.Progress、YOG.Reason | BASE.Combat、LAND.Diplomacy、LAND.Loyalty、LAND.Monsters、LAND.Trade、YOG.Faith | 10 |
| [BASE.Combat](NATIONS/战斗.md) | AGENT.Appeasement、BASE.Bonds、BASE.Chronicle、BASE.CityDefense、BASE.CombatState、BASE.Data、BASE.Effects、BASE.Errands、BASE.Movement、BASE.Network、BASE.Person、BASE.Spatial、BASE.Weights、COURT.Authority、LAND.City、LAND.Diplomacy、LAND.Disasters、LAND.Family、LAND.Governor、LAND.Improvements、LAND.Landmarks、OUTER.Skills、YOG.Faith、YOG.Gods、YOG.Reason | AGENT.Exploration、COURT.Edicts、LAND.Monsters、LAND.Trade、YOG.Oracles | 25 |
| [BASE.CombatState](NATIONS/敌我与交战.md) | BASE.Network | BASE.Bonds、BASE.CityDefense、BASE.Combat、BASE.Effects、BASE.Movement、BASE.Story、BASE.Tastes、COURT.Edicts、LAND.Diplomacy、LAND.Districts、LAND.Finance、LAND.Governor、LAND.Improvements、LAND.Monsters、LAND.Trade、OUTER.Skills、YOG.CivBirth、YOG.Oracles、YOG.OuterGods | 1 |
| [BASE.Data](WORLD/数据与工具.md) | — | AGENT.Appeasement、AGENT.Exploration、AGENT.Obedience、AGENT.Sequence、BASE.Bonds、BASE.Chronicle、BASE.CityDefense、BASE.Combat、BASE.Documents、BASE.Effects、BASE.Entity、BASE.Errands、BASE.Experience、BASE.Movement、BASE.Network、BASE.Person、BASE.Save、BASE.Spatial、BASE.Story、BASE.Tastes、BASE.Vision、BASE.Weights、COURT.Authority、COURT.Edicts、LAND.City、LAND.Diplomacy、LAND.Disasters、LAND.Districts、LAND.Family、LAND.Finance、LAND.Government、LAND.Governor、LAND.Improvements、LAND.Landmarks、LAND.Loyalty、LAND.MapGen、LAND.Monsters、LAND.Production、LAND.Progress、LAND.Resources、LAND.Tile、LAND.Trade、LAND.Wonders、LAND.Yields、OUTER.Skills、YOG.CivBirth、YOG.Faith、YOG.Gaze、YOG.Gods、YOG.Oracles、YOG.OuterGods、YOG.Reason | — |
| [BASE.Documents](WORLD/文书与案.md) | BASE.Data、BASE.Network | BASE.Save、COURT.Edicts、LAND.Diplomacy | 2 |
| [BASE.Effects](WORLD/效果.md) | AGENT.Sequence、BASE.CombatState、BASE.Data、BASE.Network、BASE.Person、BASE.Spatial、LAND.Districts、LAND.Landmarks | AGENT.Appeasement、AGENT.Exploration、AGENT.Sequence、BASE.Bonds、BASE.CityDefense、BASE.Combat、BASE.Errands、BASE.Movement、COURT.Authority、COURT.Edicts、LAND.City、LAND.Diplomacy、LAND.Disasters、LAND.Districts、LAND.Finance、LAND.Government、LAND.Governor、LAND.Improvements、LAND.Loyalty、LAND.Production、LAND.Progress、LAND.Trade、LAND.Wonders、LAND.Yields、OUTER.Skills、YOG.Faith、YOG.Gaze、YOG.Oracles | 8 |
| [BASE.Entity](WORLD/实体表.md) | BASE.Data | — | 1 |
| [BASE.Errands](WORLD/差事.md) | BASE.Chronicle、BASE.Data、BASE.Effects、BASE.Network、YOG.Reason | AGENT.Exploration、BASE.Combat、BASE.Save、BASE.Story、COURT.Authority、COURT.Edicts、LAND.Finance、LAND.Improvements、YOG.Faith、YOG.Oracles | 5 |
| [BASE.Experience](SOCIETY/经历.md) | BASE.Data | BASE.Bonds、BASE.Story | 1 |
| [BASE.Movement](WORLD/移动.md) | BASE.CombatState、BASE.Data、BASE.Effects、LAND.Landmarks | AGENT.Exploration、BASE.CityDefense、BASE.Combat、BASE.Spatial、LAND.Diplomacy、LAND.MapGen、LAND.Monsters、YOG.CivBirth、YOG.Faith | 4 |
| [BASE.Network](SOCIETY/关系网络.md) | BASE.Data、BASE.Person | AGENT.Appeasement、AGENT.Exploration、AGENT.Obedience、AGENT.Sequence、BASE.Bonds、BASE.Chronicle、BASE.Combat、BASE.CombatState、BASE.Documents、BASE.Effects、BASE.Errands、BASE.Save、BASE.Story、BASE.Tastes、COURT.Authority、COURT.Edicts、LAND.City、LAND.Diplomacy、LAND.Disasters、LAND.Districts、LAND.Family、LAND.Finance、LAND.Government、LAND.Governor、LAND.Loyalty、LAND.Production、LAND.Trade、YOG.CivBirth、YOG.Faith、YOG.Gaze、YOG.Gods、YOG.Oracles | 2 |
| [BASE.Person](SOCIETY/人.md) | BASE.Data | AGENT.Appeasement、AGENT.Exploration、AGENT.Obedience、AGENT.Sequence、BASE.Bonds、BASE.CityDefense、BASE.Combat、BASE.Effects、BASE.Network、BASE.Story、BASE.Tastes、COURT.Authority、COURT.Edicts、LAND.City、LAND.Diplomacy、LAND.Disasters、LAND.Family、LAND.Finance、LAND.Governor、LAND.Loyalty、LAND.Trade、LAND.Yields、OUTER.Skills、YOG.CivBirth、YOG.Gaze、YOG.Oracles | 1 |
| [BASE.PersonaTags](SOCIETY/角色词条.md) | — | — | — |
| [BASE.Save](META/存档.md) | BASE.Data、BASE.Documents、BASE.Errands、BASE.Network、LAND.MapGen、YOG.Gaze、YOG.Oracles、YOG.Reason | — | 8 |
| [BASE.Shell](META/游戏流程.md) | — | — | — |
| [BASE.Spatial](WORLD/空间查询.md) | BASE.Data、BASE.Movement | BASE.Combat、BASE.Effects、COURT.Authority、LAND.Districts、LAND.Wonders、OUTER.Skills | 2 |
| [BASE.Story](STORY/剧情引擎.md) | AGENT.Appeasement、AGENT.Exploration、BASE.Bonds、BASE.Chronicle、BASE.CombatState、BASE.Data、BASE.Errands、BASE.Experience、BASE.Network、BASE.Person、LAND.Diplomacy、LAND.Family、LAND.Resources、YOG.CivBirth、YOG.Gods、YOG.Oracles、YOG.Reason | — | 11 |
| [BASE.Tastes](SOCIETY/爱好与需求.md) | AGENT.Appeasement、AGENT.Sequence、BASE.CombatState、BASE.Data、BASE.Network、BASE.Person、LAND.City、LAND.Family、LAND.Resources、YOG.Faith、YOG.Reason | AGENT.Obedience、LAND.Diplomacy | 11 |
| [BASE.Vision](NATIONS/视野与认知.md) | BASE.Data、LAND.Resources | — | 2 |
| [BASE.Weights](DRIVE/规则AI权重表.md) | BASE.Data | BASE.Combat、LAND.City、LAND.Government、LAND.Progress、LAND.Yields | 1 |
| [BASE.World](WORLD/世界与回合.md) | — | — | — |
| [COURT.Authority](COURT/王的威望与权能.md) | BASE.Bonds、BASE.Data、BASE.Effects、BASE.Errands、BASE.Network、BASE.Person、BASE.Spatial、LAND.Family、YOG.Faith | AGENT.Exploration、AGENT.Obedience、BASE.Combat、COURT.Edicts、LAND.Diplomacy、LAND.Disasters、LAND.Finance、LAND.Governor、YOG.Oracles | 9 |
| [COURT.CourtDay](COURT/御前日与召见.md) | — | — | — |
| [COURT.Edicts](COURT/敕令.md) | BASE.Bonds、BASE.Chronicle、BASE.Combat、BASE.CombatState、BASE.Data、BASE.Documents、BASE.Effects、BASE.Errands、BASE.Network、BASE.Person、COURT.Authority、LAND.Diplomacy、LAND.Disasters、LAND.Family、LAND.Finance、LAND.Government、LAND.Governor、LAND.Production、LAND.Progress、YOG.CivBirth、YOG.Faith、YOG.Oracles、YOG.Reason | — | 23 |
| [DRIVE.Commands](DRIVE/指令与观察.md) | — | — | — |
| [DRIVE.CourtAI](DRIVE/别国朝廷AI.md) | — | — | — |
| [DRIVE.LLM](DRIVE/大模型.md) | — | — | — |
| [DRIVE.PlayerEvents](COURT/呈报.md) | — | — | — |
| [DRIVE.PlayerInput](DRIVE/开发与长跑工具.md) | — | — | — |
| [DRIVE.RuleAI](DRIVE/规则AI.md) | — | — | — |
| [LAND.City](ECON/城市.md) | BASE.Bonds、BASE.Data、BASE.Effects、BASE.Network、BASE.Person、BASE.Weights、LAND.Districts、LAND.Governor、LAND.Improvements、LAND.Landmarks、LAND.Resources、YOG.Reason | BASE.Combat、BASE.Tastes、YOG.Faith、YOG.Gaze、YOG.OuterGods | 12 |
| [LAND.Diplomacy](NATIONS/外交.md) | AGENT.Appeasement、BASE.Chronicle、BASE.CityDefense、BASE.CombatState、BASE.Data、BASE.Documents、BASE.Effects、BASE.Movement、BASE.Network、BASE.Person、BASE.Tastes、COURT.Authority、LAND.Family、LAND.Government、LAND.Governor、LAND.Progress、LAND.Resources、OUTER.Skills、YOG.Gods、YOG.Reason | BASE.Combat、BASE.Story、COURT.Edicts、LAND.Trade、YOG.Oracles | 20 |
| [LAND.Disasters](WORLD/灾害.md) | BASE.Chronicle、BASE.Data、BASE.Effects、BASE.Network、BASE.Person、COURT.Authority、LAND.Improvements、LAND.Trade | AGENT.Exploration、BASE.Combat、COURT.Edicts、LAND.Trade | 8 |
| [LAND.Districts](ECON/建筑.md) | BASE.Bonds、BASE.CombatState、BASE.Data、BASE.Effects、BASE.Network、BASE.Spatial、LAND.Governor、LAND.Improvements、LAND.Landmarks、YOG.Gaze、YOG.Gods、YOG.Reason | AGENT.Sequence、BASE.CityDefense、BASE.Effects、LAND.City、LAND.Government、LAND.Governor、LAND.Production、LAND.Progress、YOG.Faith | 12 |
| [LAND.Family](SOCIETY/情爱与家族.md) | BASE.Bonds、BASE.Chronicle、BASE.Data、BASE.Network、BASE.Person、LAND.Government、LAND.Governor、YOG.Reason | BASE.Bonds、BASE.Combat、BASE.Story、BASE.Tastes、COURT.Authority、COURT.Edicts、LAND.Diplomacy、LAND.Finance、LAND.Governor、LAND.Loyalty、LAND.Trade、YOG.CivBirth、YOG.Gaze、YOG.Oracles | 8 |
| [LAND.Finance](ECON/财政.md) | BASE.Chronicle、BASE.CombatState、BASE.Data、BASE.Effects、BASE.Errands、BASE.Network、BASE.Person、COURT.Authority、LAND.Family、LAND.Government、LAND.Governor、YOG.Reason | COURT.Edicts | 12 |
| [LAND.Government](COURT/制度.md) | AGENT.Sequence、BASE.Chronicle、BASE.Data、BASE.Effects、BASE.Network、BASE.Weights、LAND.Districts、LAND.Progress、YOG.Faith、YOG.Gods、YOG.Reason | AGENT.Obedience、COURT.Edicts、LAND.Diplomacy、LAND.Family、LAND.Finance、LAND.Governor、LAND.Loyalty | 9 |
| [LAND.Governor](COURT/官爵与朋党.md) | BASE.Chronicle、BASE.CombatState、BASE.Data、BASE.Effects、BASE.Network、BASE.Person、COURT.Authority、LAND.Districts、LAND.Family、LAND.Government、LAND.Progress、YOG.Faith | AGENT.Obedience、BASE.CityDefense、BASE.Combat、COURT.Edicts、LAND.City、LAND.Diplomacy、LAND.Districts、LAND.Family、LAND.Finance、LAND.Loyalty、LAND.Production、LAND.Trade、YOG.CivBirth、YOG.Faith | 10 |
| [LAND.Improvements](ECON/改良.md) | BASE.Chronicle、BASE.CombatState、BASE.Data、BASE.Effects、BASE.Errands、LAND.Progress、LAND.Resources、YOG.Faith、YOG.Gods、YOG.Reason | BASE.Combat、LAND.City、LAND.Disasters、LAND.Districts、LAND.Monsters、LAND.Wonders、LAND.Yields、YOG.Faith | 10 |
| [LAND.Landmarks](GROWTH/神迹.md) | BASE.Data | AGENT.Exploration、BASE.Combat、BASE.Effects、BASE.Movement、LAND.City、LAND.Districts、LAND.MapGen、LAND.Production、LAND.Yields | 1 |
| [LAND.Loyalty](SOCIETY/倒戈.md) | BASE.Bonds、BASE.Chronicle、BASE.CityDefense、BASE.Data、BASE.Effects、BASE.Network、BASE.Person、LAND.Family、LAND.Government、LAND.Governor、YOG.Faith | — | 11 |
| [LAND.MapGen](WORLD/地图生成.md) | BASE.Data、BASE.Movement、LAND.Landmarks、LAND.Resources、OUTER.Skills | BASE.Save | 5 |
| [LAND.Monsters](NATIONS/怪物.md) | AGENT.Appeasement、BASE.CityDefense、BASE.Combat、BASE.CombatState、BASE.Data、BASE.Movement、LAND.Improvements、LAND.Resources、OUTER.Skills、YOG.Reason | AGENT.Exploration、YOG.Oracles | 10 |
| [LAND.Production](ECON/生产.md) | AGENT.Appeasement、AGENT.Exploration、BASE.Chronicle、BASE.Data、BASE.Effects、BASE.Network、LAND.Districts、LAND.Governor、LAND.Landmarks、LAND.Progress、LAND.Wonders、OUTER.Skills、YOG.Reason | COURT.Edicts、LAND.Yields | 13 |
| [LAND.Progress](GROWTH/星位图.md) | BASE.Data、BASE.Effects、BASE.Weights、LAND.Districts、LAND.Resources | AGENT.Appeasement、AGENT.Exploration、BASE.CityDefense、COURT.Edicts、LAND.Diplomacy、LAND.Government、LAND.Governor、LAND.Improvements、LAND.Production、LAND.Trade、LAND.Wonders、OUTER.Skills、YOG.Faith、YOG.Oracles | 5 |
| [LAND.Resources](ECON/资源.md) | BASE.Data | AGENT.Appeasement、AGENT.Exploration、AGENT.Obedience、BASE.Story、BASE.Tastes、BASE.Vision、LAND.City、LAND.Diplomacy、LAND.Improvements、LAND.MapGen、LAND.Monsters、LAND.Progress、LAND.Trade、LAND.Yields、YOG.CivBirth | 1 |
| [LAND.Tile](WORLD/地图.md) | BASE.Data | AGENT.Exploration、YOG.CivBirth、YOG.OuterGods | 1 |
| [LAND.Trade](ECON/商路与集市.md) | AGENT.Appeasement、BASE.Chronicle、BASE.CityDefense、BASE.Combat、BASE.CombatState、BASE.Data、BASE.Effects、BASE.Network、BASE.Person、LAND.Diplomacy、LAND.Disasters、LAND.Family、LAND.Governor、LAND.Progress、LAND.Resources、OUTER.Skills、YOG.Reason | LAND.Disasters | 17 |
| [LAND.Wonders](ECON/构筑神迹.md) | BASE.Chronicle、BASE.Data、BASE.Effects、BASE.Spatial、LAND.Improvements、LAND.Progress、YOG.Faith、YOG.Reason | AGENT.Sequence、LAND.Production | 7 |
| [LAND.Yields](ECON/产出.md) | BASE.Data、BASE.Effects、BASE.Person、BASE.Weights、LAND.Improvements、LAND.Landmarks、LAND.Production、LAND.Resources | — | 8 |
| [OUTER.Skills](GROWTH/术式.md) | BASE.Chronicle、BASE.CombatState、BASE.Data、BASE.Effects、BASE.Person、BASE.Spatial、LAND.Progress、YOG.Gods、YOG.Reason | AGENT.Appeasement、AGENT.Exploration、AGENT.Sequence、BASE.Combat、LAND.Diplomacy、LAND.MapGen、LAND.Monsters、LAND.Production、LAND.Trade | 9 |
| [YOG.CivBirth](GODS/开局与建国.md) | AGENT.Sequence、BASE.Bonds、BASE.Chronicle、BASE.CombatState、BASE.Data、BASE.Movement、BASE.Network、BASE.Person、LAND.Family、LAND.Governor、LAND.Resources、LAND.Tile、YOG.Gods、YOG.OuterGods、YOG.Reason | BASE.Story、COURT.Edicts、YOG.Faith | 15 |
| [YOG.Faith](GODS/信仰.md) | BASE.Bonds、BASE.Chronicle、BASE.CityDefense、BASE.Data、BASE.Effects、BASE.Errands、BASE.Movement、BASE.Network、LAND.City、LAND.Districts、LAND.Governor、LAND.Improvements、LAND.Progress、YOG.CivBirth | BASE.Combat、BASE.Tastes、COURT.Authority、COURT.Edicts、LAND.Government、LAND.Governor、LAND.Improvements、LAND.Loyalty、LAND.Wonders、YOG.Gaze | 11 |
| [YOG.Gaze](GODS/神注视.md) | BASE.Bonds、BASE.Chronicle、BASE.Data、BASE.Effects、BASE.Network、BASE.Person、LAND.City、LAND.Family、YOG.Faith、YOG.Gods | AGENT.Exploration、BASE.Save、LAND.Districts、YOG.Oracles | 9 |
| [YOG.Gods](GODS/神.md) | BASE.Chronicle、BASE.Data、BASE.Network、YOG.Reason | AGENT.Sequence、BASE.Combat、BASE.Story、LAND.Diplomacy、LAND.Districts、LAND.Government、LAND.Improvements、OUTER.Skills、YOG.CivBirth、YOG.Gaze、YOG.Oracles、YOG.OuterGods、YOG.Reason | 4 |
| [YOG.Oracles](GODS/神谕.md) | AGENT.Appeasement、AGENT.Sequence、BASE.Bonds、BASE.Chronicle、BASE.Combat、BASE.CombatState、BASE.Data、BASE.Effects、BASE.Errands、BASE.Network、BASE.Person、COURT.Authority、LAND.Diplomacy、LAND.Family、LAND.Monsters、LAND.Progress、YOG.Gaze、YOG.Gods、YOG.Reason | BASE.Save、BASE.Story、COURT.Edicts | 19 |
| [YOG.OuterGods](GODS/外神.md) | AGENT.Sequence、BASE.Bonds、BASE.Chronicle、BASE.CombatState、BASE.Data、LAND.City、LAND.Tile、YOG.Gods | YOG.CivBirth | 8 |
| [YOG.Reason](WORLD/账.md) | BASE.Data、YOG.Gods | AGENT.Appeasement、AGENT.Exploration、AGENT.Obedience、AGENT.Sequence、BASE.CityDefense、BASE.Combat、BASE.Errands、BASE.Save、BASE.Story、BASE.Tastes、COURT.Edicts、LAND.City、LAND.Diplomacy、LAND.Districts、LAND.Family、LAND.Finance、LAND.Government、LAND.Improvements、LAND.Monsters、LAND.Production、LAND.Trade、LAND.Wonders、OUTER.Skills、YOG.CivBirth、YOG.Gods、YOG.Oracles | 2 |
