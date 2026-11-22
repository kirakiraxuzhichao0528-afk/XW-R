<!-- 自动生成：py -3 Scripts/devdocs.py。勿手改，改卡片后重新生成 -->

# 代码耦合

脚本扫描代码里的命名空间函数调用（`XWxxx::`）得出：设计依赖写在卡片 `upstream`，这里是代码的实际情况，两者的差就是解耦清单。没算 `FXWWorld` 的成员函数和只读类型，是下限。驱动与呈现层（`L5` / `L6`）调用谁都合理，不计入耦合。

## 汇总

| 指标 | 现在 | 基线 |
| --- | --- | --- |
| 互相调用（对） | 16 | 16 |
| 最大的环（个系统） | 31 | 31 |
| 向上层调用（条） | 6 | 6 |
| 规则层之间的调用（条） | 479 | 479 |
| 驱动与呈现层发出的调用（不计） | 736 | — |

指标只许降不许升：涨了 `devdocs.py` 会警告；降了之后跑 `py -3 Scripts/devdocs.py --ratchet` 记成新基线。

## 互相调用（16 对）

| 系统 A | 系统 B | A 调 B 经由 | B 调 A 经由 |
| --- | --- | --- | --- |
| [AGENT.Appeasement](GROWTH/安抚物与装备.md) | [AGENT.Sequence](GROWTH/序列与晋升.md) | `XWSequence` | `XWAppeasement`、`XWAppeasementKinds` |
| [AGENT.Appeasement](GROWTH/安抚物与装备.md) | [LAND.Progress](GROWTH/星位图.md) | `XWProgress` | `XWEquipment` |
| [AGENT.Exploration](GROWTH/探索.md) | [AGENT.Sequence](GROWTH/序列与晋升.md) | `XWSequence`、`XWSequencePromotion` | `XWExploration` |
| [AGENT.Sequence](GROWTH/序列与晋升.md) | [BASE.Effects](WORLD/效果.md) | `XWModifiers` | `XWEra` |
| [BASE.Bonds](SOCIETY/关系规则.md) | [LAND.Districts](ECON/建筑.md) | `XWBuildingPosts` | `XWStances` |
| [BASE.Bonds](SOCIETY/关系规则.md) | [LAND.Family](SOCIETY/情爱与家族.md) | `XWKin` | `XWBonds`、`XWStances` |
| [BASE.Bonds](SOCIETY/关系规则.md) | [LAND.Governor](COURT/官爵与朋党.md) | `XWGovernor` | `XWEntry` |
| [BASE.Chronicle](STORY/编年史与世界事件.md) | [LAND.Governor](COURT/官爵与朋党.md) | `XWGovernor` | `XWChronicle`、`XWEvents` |
| [BASE.Combat](NATIONS/战斗.md) | [LAND.Governor](COURT/官爵与朋党.md) | `XWOffices` | `XWCaptives` |
| [LAND.Districts](ECON/建筑.md) | [LAND.Improvements](ECON/改良.md) | `XWPlacement` | `XWBuildingTiles` |
| [LAND.Family](SOCIETY/情爱与家族.md) | [LAND.Governor](COURT/官爵与朋党.md) | `XWGovernor`、`XWOffices` | `XWFamily`、`XWKin` |
| [LAND.Government](COURT/制度.md) | [LAND.Progress](GROWTH/星位图.md) | `XWProgress` | `XWPolicies` |
| [LAND.Improvements](ECON/改良.md) | [LAND.Progress](GROWTH/星位图.md) | `XWProgress` | `XWImprovements` |
| [LAND.Production](ECON/生产.md) | [LAND.Progress](GROWTH/星位图.md) | `XWProgress` | `XWProject` |
| [LAND.Progress](GROWTH/星位图.md) | [LAND.Wonders](ECON/构筑神迹.md) | `XWWonder` | `XWProgress` |
| [YOG.Gods](GODS/神.md) | [YOG.Reason](WORLD/账.md) | `XWHoldings`、`XWItems` | `XWPantheonContent` |

## 向上层调用（6 条）

按卡片的 `layer` 判断；层本身在第 4 步还会调整。

| 调用方 | 层 | 被调方 | 层 | 经由 |
| --- | --- | --- | --- | --- |
| [BASE.Chronicle](STORY/编年史与世界事件.md) | L2 | [LAND.Governor](COURT/官爵与朋党.md) | L3 | `XWGovernor` |
| [BASE.Effects](WORLD/效果.md) | L2 | [AGENT.Sequence](GROWTH/序列与晋升.md) | L3 | `XWEra` |
| [BASE.Effects](WORLD/效果.md) | L2 | [LAND.Districts](ECON/建筑.md) | L3 | `XWBuilding`、`XWBuildingTiles` |
| [BASE.Experience](SOCIETY/经历.md) | L2 | [LAND.Governor](COURT/官爵与朋党.md) | L3 | `XWGovernor` |
| [BASE.Save](META/存档.md) | L4 | [COURT.CourtDay](COURT/御前日与召见.md) | L5 | `XWCourtDay` |
| [YOG.Reason](WORLD/账.md) | L2 | [YOG.Gods](GODS/神.md) | L3 | `XWPantheonContent` |

## 环（1 个）

1. **31 个系统**：AGENT.Appeasement、AGENT.Exploration、AGENT.Sequence、BASE.Bonds、BASE.Chronicle、BASE.CityDefense、BASE.Combat、BASE.Effects、BASE.Errands、BASE.Experience、BASE.Tastes、COURT.Authority、LAND.City、LAND.Diplomacy、LAND.Disasters、LAND.Districts、LAND.Family、LAND.Government、LAND.Governor、LAND.Improvements、LAND.Monsters、LAND.Production、LAND.Progress、LAND.Wonders、LAND.Yields、OUTER.Skills、YOG.CivBirth、YOG.Faith、YOG.Gods、YOG.OuterGods、YOG.Reason

## 每个系统

| 系统 | 调用（规则层） | 被调用（规则层） | 代码有、设计没声明 |
| --- | --- | --- | --- |
| [AGENT.Appeasement](GROWTH/安抚物与装备.md) | AGENT.Sequence、BASE.Chronicle、BASE.Data、BASE.Effects、BASE.Network、BASE.Person、LAND.Progress、LAND.Resources、OUTER.Skills、YOG.Reason | AGENT.Exploration、AGENT.Sequence、BASE.Combat、BASE.Tastes、LAND.Diplomacy、LAND.Monsters、LAND.Production、LAND.Progress、LAND.Trade、YOG.Oracles | 10 |
| [AGENT.Exploration](GROWTH/探索.md) | AGENT.Appeasement、AGENT.Sequence、BASE.Chronicle、BASE.Data、BASE.Effects、BASE.Errands、BASE.Movement、BASE.Network、BASE.Spatial、LAND.Landmarks、LAND.Monsters、LAND.Progress、OUTER.Skills、YOG.CivBirth、YOG.Reason | AGENT.Sequence、BASE.Story、LAND.Production、YOG.OuterGods | 15 |
| [AGENT.Obedience](COURT/听令.md) | BASE.Chronicle、BASE.Data、BASE.Network、BASE.Person、BASE.Tastes、COURT.Authority、LAND.Government、LAND.Governor、LAND.Resources、YOG.Reason | — | 10 |
| [AGENT.Sequence](GROWTH/序列与晋升.md) | AGENT.Appeasement、AGENT.Exploration、BASE.Chronicle、BASE.Data、BASE.Effects、BASE.Network、BASE.Person、LAND.Districts、LAND.Progress、LAND.Wonders、LAND.Yields、OUTER.Skills、YOG.Gods、YOG.Reason | AGENT.Appeasement、AGENT.Exploration、BASE.Effects、BASE.PersonaTags、BASE.Save、BASE.Story、BASE.Tastes、COURT.Authority、YOG.Oracles、YOG.OuterGods | 14 |
| [BASE.Bonds](SOCIETY/关系规则.md) | BASE.Chronicle、BASE.CombatState、BASE.Data、BASE.Effects、BASE.Errands、BASE.Experience、BASE.Network、BASE.Person、LAND.Districts、LAND.Family、LAND.Governor | BASE.Combat、BASE.Story、COURT.Authority、COURT.Edicts、LAND.City、LAND.Districts、LAND.Family、LAND.Governor、LAND.Loyalty、YOG.CivBirth、YOG.Faith、YOG.Gaze、YOG.Oracles | 10 |
| [BASE.Chronicle](STORY/编年史与世界事件.md) | BASE.Data、BASE.Network、LAND.Governor | AGENT.Appeasement、AGENT.Exploration、AGENT.Obedience、AGENT.Sequence、BASE.Bonds、BASE.CityDefense、BASE.Combat、BASE.Errands、BASE.Story、COURT.Authority、COURT.Edicts、LAND.Diplomacy、LAND.Disasters、LAND.Family、LAND.Finance、LAND.Government、LAND.Governor、LAND.Improvements、LAND.Loyalty、LAND.Production、LAND.Trade、LAND.Wonders、OUTER.Skills、YOG.CivBirth、YOG.Faith、YOG.Gaze、YOG.Gods、YOG.Oracles、YOG.OuterGods | 3 |
| [BASE.CityDefense](NATIONS/城市攻防.md) | BASE.Chronicle、BASE.CombatState、BASE.Data、BASE.Effects、BASE.Movement、BASE.Person、BASE.Vision、LAND.Districts、LAND.Governor、LAND.Progress、YOG.Reason | BASE.Combat、COURT.Authority、LAND.Diplomacy、LAND.Loyalty、LAND.Monsters、LAND.Trade、YOG.CivBirth、YOG.OuterGods | 11 |
| [BASE.Combat](NATIONS/战斗.md) | AGENT.Appeasement、BASE.Bonds、BASE.Chronicle、BASE.CityDefense、BASE.CombatState、BASE.Data、BASE.Effects、BASE.Errands、BASE.Movement、BASE.Network、BASE.Person、BASE.Spatial、BASE.Vision、BASE.Weights、COURT.Authority、LAND.City、LAND.Diplomacy、LAND.Governor、LAND.Improvements、LAND.Landmarks、OUTER.Skills、YOG.CivBirth、YOG.Faith、YOG.Gods、YOG.Reason | COURT.Edicts、LAND.Governor、LAND.Monsters、LAND.Trade、YOG.Oracles | 25 |
| [BASE.CombatState](NATIONS/敌我与交战.md) | BASE.Network | BASE.Bonds、BASE.CityDefense、BASE.Combat、BASE.Effects、BASE.Movement、BASE.Story、BASE.Tastes、COURT.Authority、COURT.Edicts、LAND.Diplomacy、LAND.Districts、LAND.Finance、LAND.Improvements、LAND.Monsters、LAND.Trade、OUTER.Skills、YOG.CivBirth、YOG.OuterGods | 1 |
| [BASE.Data](WORLD/数据与工具.md) | — | AGENT.Appeasement、AGENT.Exploration、AGENT.Obedience、AGENT.Sequence、BASE.Bonds、BASE.Chronicle、BASE.CityDefense、BASE.Combat、BASE.Documents、BASE.Effects、BASE.Entity、BASE.Errands、BASE.Experience、BASE.Movement、BASE.Network、BASE.Person、BASE.PersonaTags、BASE.Save、BASE.Spatial、BASE.Story、BASE.Tastes、BASE.Vision、BASE.Weights、COURT.Authority、COURT.Edicts、LAND.City、LAND.Diplomacy、LAND.Disasters、LAND.Districts、LAND.Family、LAND.Finance、LAND.Government、LAND.Governor、LAND.Improvements、LAND.Landmarks、LAND.Loyalty、LAND.MapGen、LAND.Monsters、LAND.Production、LAND.Progress、LAND.Resources、LAND.Tile、LAND.Trade、LAND.Wonders、LAND.Yields、OUTER.Skills、YOG.CivBirth、YOG.Faith、YOG.Gaze、YOG.Gods、YOG.Oracles、YOG.OuterGods、YOG.Reason | — |
| [BASE.Documents](WORLD/文书与案.md) | BASE.Data、BASE.Network | BASE.Save、COURT.Edicts、LAND.Diplomacy | 2 |
| [BASE.Effects](WORLD/效果.md) | AGENT.Sequence、BASE.CombatState、BASE.Data、BASE.Network、BASE.Person、BASE.Spatial、LAND.Districts、LAND.Landmarks | AGENT.Appeasement、AGENT.Exploration、AGENT.Sequence、BASE.Bonds、BASE.CityDefense、BASE.Combat、BASE.Errands、BASE.PersonaTags、BASE.Save、COURT.Authority、COURT.Edicts、LAND.City、LAND.Diplomacy、LAND.Disasters、LAND.Finance、LAND.Government、LAND.Governor、LAND.Improvements、LAND.Loyalty、LAND.Production、LAND.Progress、LAND.Trade、LAND.Wonders、LAND.Yields、OUTER.Skills、YOG.Faith、YOG.Gaze | 8 |
| [BASE.Entity](WORLD/实体表.md) | BASE.Data | — | 1 |
| [BASE.Errands](WORLD/差事.md) | BASE.Chronicle、BASE.Data、BASE.Effects、BASE.Network、YOG.Reason | AGENT.Exploration、BASE.Bonds、BASE.Combat、BASE.Save、BASE.Story、COURT.Authority、COURT.Edicts、LAND.City、LAND.Finance、LAND.Improvements、LAND.Trade、YOG.Faith | 5 |
| [BASE.Experience](SOCIETY/经历.md) | BASE.Data、BASE.Network、LAND.Governor | BASE.Bonds、BASE.Story | 3 |
| [BASE.Movement](WORLD/移动.md) | BASE.CombatState、BASE.Data、LAND.Landmarks | AGENT.Exploration、BASE.CityDefense、BASE.Combat、BASE.Spatial、COURT.Authority、COURT.Edicts、LAND.City、LAND.Diplomacy、LAND.Loyalty、LAND.MapGen、LAND.Monsters、LAND.Trade、YOG.CivBirth、YOG.OuterGods | 3 |
| [BASE.Network](SOCIETY/关系网络.md) | BASE.Data、BASE.Person | AGENT.Appeasement、AGENT.Exploration、AGENT.Obedience、AGENT.Sequence、BASE.Bonds、BASE.Chronicle、BASE.Combat、BASE.CombatState、BASE.Documents、BASE.Effects、BASE.Errands、BASE.Experience、BASE.PersonaTags、BASE.Save、BASE.Story、BASE.Tastes、COURT.Authority、COURT.Edicts、LAND.City、LAND.Diplomacy、LAND.Disasters、LAND.Districts、LAND.Family、LAND.Finance、LAND.Government、LAND.Governor、LAND.Loyalty、LAND.Production、YOG.CivBirth、YOG.Faith、YOG.Gaze、YOG.Gods、YOG.Oracles、YOG.OuterGods | 2 |
| [BASE.Person](SOCIETY/人.md) | BASE.Data | AGENT.Appeasement、AGENT.Obedience、AGENT.Sequence、BASE.Bonds、BASE.CityDefense、BASE.Combat、BASE.Effects、BASE.Network、BASE.PersonaTags、BASE.Story、COURT.Edicts、LAND.City、LAND.Diplomacy、LAND.Family、LAND.Finance、LAND.Governor、LAND.Loyalty、LAND.Trade、LAND.Yields、OUTER.Skills、YOG.CivBirth、YOG.Gaze、YOG.OuterGods | 1 |
| [BASE.PersonaTags](SOCIETY/角色词条.md) | AGENT.Sequence、BASE.Data、BASE.Effects、BASE.Network、BASE.Person、LAND.Districts、LAND.Family、LAND.Governor、LAND.Improvements、YOG.CivBirth、YOG.Gaze、YOG.Reason | YOG.Oracles | 12 |
| [BASE.Save](META/存档.md) | AGENT.Sequence、BASE.Data、BASE.Documents、BASE.Effects、BASE.Errands、BASE.Network、COURT.CourtDay、LAND.Districts、LAND.MapGen、YOG.Gaze、YOG.Oracles、YOG.Reason | — | 12 |
| [BASE.Shell](META/游戏流程.md) | — | — | — |
| [BASE.Spatial](WORLD/空间查询.md) | BASE.Data、BASE.Movement | AGENT.Exploration、BASE.Combat、BASE.Effects、COURT.Authority、LAND.Wonders | 2 |
| [BASE.Story](STORY/剧情引擎.md) | AGENT.Exploration、AGENT.Sequence、BASE.Bonds、BASE.Chronicle、BASE.CombatState、BASE.Data、BASE.Errands、BASE.Experience、BASE.Network、BASE.Person、LAND.Diplomacy、LAND.Family、LAND.Resources、YOG.CivBirth、YOG.Gods、YOG.OuterGods、YOG.Reason | — | 11 |
| [BASE.Tastes](SOCIETY/爱好与需求.md) | AGENT.Appeasement、AGENT.Sequence、BASE.CombatState、BASE.Data、BASE.Network、LAND.City、LAND.Family、LAND.Resources、YOG.Reason | AGENT.Obedience、LAND.Diplomacy | 9 |
| [BASE.Vision](NATIONS/视野与认知.md) | BASE.Data、LAND.Resources | BASE.CityDefense、BASE.Combat、COURT.Authority、LAND.Loyalty、YOG.CivBirth、YOG.OuterGods | 2 |
| [BASE.Weights](DRIVE/规则AI权重表.md) | BASE.Data | BASE.Combat、LAND.City、LAND.Districts、LAND.Government、LAND.Progress、LAND.Yields | 1 |
| [BASE.World](WORLD/世界与回合.md) | — | — | — |
| [COURT.Authority](COURT/王的威望与权能.md) | AGENT.Sequence、BASE.Bonds、BASE.Chronicle、BASE.CityDefense、BASE.CombatState、BASE.Data、BASE.Effects、BASE.Errands、BASE.Movement、BASE.Network、BASE.Spatial、BASE.Vision、YOG.CivBirth、YOG.Gods、YOG.OuterGods、YOG.Reason | AGENT.Obedience、BASE.Combat、COURT.Edicts、LAND.Disasters、LAND.Finance、LAND.Governor、YOG.Oracles | 16 |
| [COURT.CourtDay](COURT/御前日与召见.md) | — | BASE.Save | — |
| [COURT.Edicts](COURT/敕令.md) | BASE.Bonds、BASE.Chronicle、BASE.Combat、BASE.CombatState、BASE.Data、BASE.Documents、BASE.Effects、BASE.Errands、BASE.Movement、BASE.Network、BASE.Person、COURT.Authority、LAND.Diplomacy、LAND.Family、LAND.Finance、LAND.Government、LAND.Governor、LAND.Production、LAND.Trade、YOG.CivBirth、YOG.Reason | YOG.Oracles | 21 |
| [DRIVE.Commands](DRIVE/指令与观察.md) | — | — | — |
| [DRIVE.CourtAI](DRIVE/别国朝廷AI.md) | — | — | — |
| [DRIVE.LLM](DRIVE/大模型.md) | — | — | — |
| [DRIVE.PlayerEvents](COURT/呈报.md) | — | — | — |
| [DRIVE.PlayerInput](DRIVE/开发与长跑工具.md) | — | — | — |
| [DRIVE.RuleAI](DRIVE/规则AI.md) | — | — | — |
| [LAND.City](ECON/城市.md) | BASE.Bonds、BASE.Data、BASE.Effects、BASE.Errands、BASE.Movement、BASE.Network、BASE.Person、BASE.Weights、LAND.Districts、LAND.Governor、LAND.Improvements、LAND.Landmarks、LAND.Production、LAND.Resources、LAND.Yields、YOG.Reason | BASE.Combat、BASE.Tastes、LAND.Loyalty、YOG.Faith | 16 |
| [LAND.Diplomacy](NATIONS/外交.md) | AGENT.Appeasement、BASE.Chronicle、BASE.CityDefense、BASE.CombatState、BASE.Data、BASE.Documents、BASE.Effects、BASE.Movement、BASE.Network、BASE.Person、BASE.Tastes、LAND.Family、LAND.Government、LAND.Governor、LAND.Progress、LAND.Resources、OUTER.Skills、YOG.Gods、YOG.Reason | BASE.Combat、BASE.Story、COURT.Edicts、LAND.Trade | 19 |
| [LAND.Disasters](WORLD/灾害.md) | BASE.Chronicle、BASE.Data、BASE.Effects、BASE.Network、COURT.Authority、LAND.Governor、LAND.Improvements | YOG.OuterGods | 7 |
| [LAND.Districts](ECON/建筑.md) | BASE.Bonds、BASE.CombatState、BASE.Data、BASE.Network、BASE.Weights、LAND.Governor、LAND.Improvements、YOG.Gods | AGENT.Sequence、BASE.Bonds、BASE.CityDefense、BASE.Effects、BASE.PersonaTags、BASE.Save、LAND.City、LAND.Improvements、LAND.Production、LAND.Progress、LAND.Yields、YOG.OuterGods | 8 |
| [LAND.Family](SOCIETY/情爱与家族.md) | BASE.Bonds、BASE.Chronicle、BASE.Data、BASE.Network、BASE.Person、LAND.Governor、YOG.Reason | BASE.Bonds、BASE.PersonaTags、BASE.Story、BASE.Tastes、COURT.Edicts、LAND.Diplomacy、LAND.Finance、LAND.Governor、LAND.Loyalty、LAND.Trade、YOG.CivBirth | 7 |
| [LAND.Finance](ECON/财政.md) | BASE.Chronicle、BASE.CombatState、BASE.Data、BASE.Effects、BASE.Errands、BASE.Network、BASE.Person、COURT.Authority、LAND.Family、LAND.Government、LAND.Governor、YOG.Reason | COURT.Edicts | 12 |
| [LAND.Government](COURT/制度.md) | BASE.Chronicle、BASE.Data、BASE.Effects、BASE.Network、BASE.Weights、LAND.Progress | AGENT.Obedience、COURT.Edicts、LAND.Diplomacy、LAND.Finance、LAND.Governor、LAND.Loyalty、LAND.Progress | 4 |
| [LAND.Governor](COURT/官爵与朋党.md) | BASE.Bonds、BASE.Chronicle、BASE.Combat、BASE.Data、BASE.Effects、BASE.Network、BASE.Person、COURT.Authority、LAND.Family、LAND.Government、LAND.Yields、YOG.Gods | AGENT.Obedience、BASE.Bonds、BASE.Chronicle、BASE.CityDefense、BASE.Combat、BASE.Experience、BASE.PersonaTags、COURT.Edicts、LAND.City、LAND.Diplomacy、LAND.Disasters、LAND.Districts、LAND.Family、LAND.Finance、LAND.Loyalty、LAND.Production、LAND.Trade、YOG.CivBirth、YOG.Faith、YOG.Oracles、YOG.OuterGods | 11 |
| [LAND.Improvements](ECON/改良.md) | BASE.Chronicle、BASE.CombatState、BASE.Data、BASE.Effects、BASE.Errands、LAND.Districts、LAND.Progress、LAND.Resources、YOG.Reason | BASE.Combat、BASE.PersonaTags、LAND.City、LAND.Disasters、LAND.Districts、LAND.Monsters、LAND.Progress、LAND.Wonders、LAND.Yields | 9 |
| [LAND.Landmarks](GROWTH/神迹.md) | BASE.Data | AGENT.Exploration、BASE.Combat、BASE.Effects、BASE.Movement、LAND.City、LAND.MapGen、LAND.Production、LAND.Yields、YOG.OuterGods | 1 |
| [LAND.Loyalty](SOCIETY/倒戈.md) | BASE.Bonds、BASE.Chronicle、BASE.CityDefense、BASE.Data、BASE.Effects、BASE.Movement、BASE.Network、BASE.Person、BASE.Vision、LAND.City、LAND.Family、LAND.Government、LAND.Governor | YOG.Oracles | 13 |
| [LAND.MapGen](WORLD/地图生成.md) | BASE.Data、BASE.Movement、LAND.Landmarks、LAND.Resources、OUTER.Skills | BASE.Save | 5 |
| [LAND.Monsters](NATIONS/怪物.md) | AGENT.Appeasement、BASE.CityDefense、BASE.Combat、BASE.CombatState、BASE.Data、BASE.Movement、LAND.Improvements、LAND.Resources、OUTER.Skills、YOG.Reason | AGENT.Exploration、YOG.OuterGods | 10 |
| [LAND.Production](ECON/生产.md) | AGENT.Appeasement、AGENT.Exploration、BASE.Chronicle、BASE.Data、BASE.Effects、BASE.Network、LAND.Districts、LAND.Governor、LAND.Landmarks、LAND.Progress、LAND.Wonders、OUTER.Skills、YOG.Reason | COURT.Edicts、LAND.City、LAND.Progress、LAND.Yields | 13 |
| [LAND.Progress](GROWTH/星位图.md) | AGENT.Appeasement、BASE.Data、BASE.Effects、BASE.Weights、LAND.Districts、LAND.Government、LAND.Improvements、LAND.Production、LAND.Resources、LAND.Wonders | AGENT.Appeasement、AGENT.Exploration、AGENT.Sequence、BASE.CityDefense、LAND.Diplomacy、LAND.Government、LAND.Improvements、LAND.Production、LAND.Trade、LAND.Wonders、OUTER.Skills、YOG.Faith | 10 |
| [LAND.Resources](ECON/资源.md) | BASE.Data | AGENT.Appeasement、AGENT.Obedience、BASE.Story、BASE.Tastes、BASE.Vision、LAND.City、LAND.Diplomacy、LAND.Improvements、LAND.MapGen、LAND.Monsters、LAND.Progress、LAND.Trade、LAND.Yields、YOG.CivBirth | 1 |
| [LAND.Tile](WORLD/地图.md) | BASE.Data | — | 1 |
| [LAND.Trade](ECON/商路与集市.md) | AGENT.Appeasement、BASE.Chronicle、BASE.CityDefense、BASE.Combat、BASE.CombatState、BASE.Data、BASE.Effects、BASE.Errands、BASE.Movement、BASE.Person、LAND.Diplomacy、LAND.Family、LAND.Governor、LAND.Progress、LAND.Resources、OUTER.Skills、YOG.Reason | COURT.Edicts | 17 |
| [LAND.Wonders](ECON/构筑神迹.md) | BASE.Chronicle、BASE.Data、BASE.Effects、BASE.Spatial、LAND.Improvements、LAND.Progress、YOG.Reason | AGENT.Sequence、LAND.Production、LAND.Progress | 7 |
| [LAND.Yields](ECON/产出.md) | BASE.Data、BASE.Effects、BASE.Person、BASE.Weights、LAND.Districts、LAND.Improvements、LAND.Landmarks、LAND.Production、LAND.Resources | AGENT.Sequence、LAND.City、LAND.Governor | 9 |
| [OUTER.Skills](GROWTH/术式.md) | BASE.Chronicle、BASE.CombatState、BASE.Data、BASE.Effects、BASE.Person、LAND.Progress、YOG.Gods、YOG.Reason | AGENT.Appeasement、AGENT.Exploration、AGENT.Sequence、BASE.Combat、LAND.Diplomacy、LAND.MapGen、LAND.Monsters、LAND.Production、LAND.Trade、YOG.Oracles | 8 |
| [YOG.CivBirth](GODS/开局与建国.md) | BASE.Bonds、BASE.Chronicle、BASE.CityDefense、BASE.CombatState、BASE.Data、BASE.Movement、BASE.Network、BASE.Person、BASE.Vision、LAND.Family、LAND.Governor、LAND.Resources、YOG.Gods、YOG.OuterGods、YOG.Reason | AGENT.Exploration、BASE.Combat、BASE.PersonaTags、BASE.Story、COURT.Authority、COURT.Edicts、YOG.Oracles | 15 |
| [YOG.Faith](GODS/信仰.md) | BASE.Bonds、BASE.Chronicle、BASE.Data、BASE.Effects、BASE.Errands、BASE.Network、LAND.City、LAND.Governor、LAND.Progress | BASE.Combat | 6 |
| [YOG.Gaze](GODS/神注视.md) | BASE.Bonds、BASE.Chronicle、BASE.Data、BASE.Effects、BASE.Network、BASE.Person、YOG.Gods | BASE.PersonaTags、BASE.Save | 7 |
| [YOG.Gods](GODS/神.md) | BASE.Chronicle、BASE.Data、BASE.Network、YOG.Reason | AGENT.Sequence、BASE.Combat、BASE.Story、COURT.Authority、LAND.Diplomacy、LAND.Districts、LAND.Governor、OUTER.Skills、YOG.CivBirth、YOG.Gaze、YOG.Oracles、YOG.OuterGods、YOG.Reason | 4 |
| [YOG.Oracles](GODS/神谕.md) | AGENT.Appeasement、AGENT.Sequence、BASE.Bonds、BASE.Chronicle、BASE.Combat、BASE.Data、BASE.Network、BASE.PersonaTags、COURT.Authority、COURT.Edicts、LAND.Governor、LAND.Loyalty、OUTER.Skills、YOG.CivBirth、YOG.Gods、YOG.OuterGods、YOG.Reason | BASE.Save | 17 |
| [YOG.OuterGods](GODS/外神.md) | AGENT.Exploration、AGENT.Sequence、BASE.Chronicle、BASE.CityDefense、BASE.CombatState、BASE.Data、BASE.Movement、BASE.Network、BASE.Person、BASE.Vision、LAND.Disasters、LAND.Districts、LAND.Governor、LAND.Landmarks、LAND.Monsters、YOG.Gods、YOG.Reason | BASE.Story、COURT.Authority、YOG.CivBirth、YOG.Oracles | 17 |
| [YOG.Reason](WORLD/账.md) | BASE.Data、YOG.Gods | AGENT.Appeasement、AGENT.Exploration、AGENT.Obedience、AGENT.Sequence、BASE.CityDefense、BASE.Combat、BASE.Errands、BASE.PersonaTags、BASE.Save、BASE.Story、BASE.Tastes、COURT.Authority、COURT.Edicts、LAND.City、LAND.Diplomacy、LAND.Family、LAND.Finance、LAND.Improvements、LAND.Monsters、LAND.Production、LAND.Trade、LAND.Wonders、OUTER.Skills、YOG.CivBirth、YOG.Gods、YOG.Oracles、YOG.OuterGods | 2 |
