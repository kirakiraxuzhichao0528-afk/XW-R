<!-- 自动生成：py -3 Scripts/devdocs.py。勿手改，改卡片后重新生成 -->

# 代码耦合

脚本扫描代码里的命名空间函数调用（`XWxxx::`）得出：设计依赖写在卡片 `upstream`，这里是代码的实际情况，两者的差就是解耦清单。没算 `FXWWorld` 的成员函数和只读类型，是下限。驱动与呈现层（`L5` / `L6`）调用谁都合理，不计入耦合。

## 汇总

| 指标 | 现在 | 基线 |
| --- | --- | --- |
| 互相调用（对） | 0 | 0 |
| 最大的环（个系统） | 6 | 6 |
| 向上层调用（条） | 2 | 2 |
| 规则层之间的调用（条） | 448 | 448 |
| 驱动与呈现层发出的调用（不计） | 496 | — |

指标只许降不许升：涨了 `devdocs.py` 会警告；降了之后跑 `py -3 Scripts/devdocs.py --ratchet` 记成新基线。

## 互相调用（0 对）

（无）

## 向上层调用（2 条）

按卡片的 `layer` 判断；层本身在第 4 步还会调整。

| 调用方 | 层 | 被调方 | 层 | 经由 |
| --- | --- | --- | --- | --- |
| [BASE.Save](BASE/存档.md) | L4 | [ART.MapRenderer](../3-Art/Visual/地图渲染器.md) |  | `XWLooks`、`XWRenderParams` |
| [BASE.Save](BASE/存档.md) | L4 | [UI.LogPanel](../3-Art/UI/日志面板.md) |  | `XWNoticeLog` |

## 环（3 个）

1. **6 个系统**：AGENT.Equipment、AGENT.Rituals、BASE.Combat、LAND.Monsters、LAND.Serenity、YOG.Faith
2. **4 个系统**：BASE.Bonds、BASE.Stances、LAND.Family、LAND.Governor
3. **3 个系统**：BASE.Effects、BASE.Movement、BASE.Spatial

## 每个系统

| 系统 | 调用（规则层） | 被调用（规则层） | 代码有、设计没声明 |
| --- | --- | --- | --- |
| [AGENT.Appeasement](AGENT/安抚物.md) | BASE.Data、BASE.Era、BASE.Items、BASE.Text | AGENT.Equipment、AGENT.Sequence、AGENT.Treasure、AGENT.Trials、BASE.Story | 4 |
| [AGENT.Equipment](AGENT/装备与打造.md) | AGENT.Appeasement、BASE.Chronicle、BASE.Data、BASE.Effects、BASE.Items、BASE.Network、BASE.Text、LAND.Improvements、LAND.Monsters、LAND.Progress、LAND.Resources | BASE.Combat、LAND.Projects | 11 |
| [AGENT.Exploration](AGENT/探索.md) | — | — | — |
| [AGENT.Obedience](AGENT/听令.md) | BASE.Data、BASE.Network、BASE.Personality、BASE.Text | — | 4 |
| [AGENT.Protagonist](AGENT/主角能力.md) | AGENT.Truth、BASE.Chronicle、BASE.Combat、BASE.Data、BASE.Movement、BASE.Relations、BASE.Text、BASE.Weights、LAND.Diplomacy、LAND.Governor | — | 10 |
| [AGENT.Rituals](AGENT/仪式献祭.md) | BASE.Combat、BASE.CombatState、BASE.Data、BASE.Effects、BASE.Experience、BASE.Items、BASE.Text、LAND.Governor、LAND.Monsters、LAND.Resources | LAND.Serenity、YOG.Oracles | 10 |
| [AGENT.Sequence](AGENT/序列与晋升.md) | AGENT.Appeasement、BASE.Chronicle、BASE.Data、BASE.Effects、BASE.Items、BASE.Network、BASE.Person、BASE.Text、OUTER.Pathways、OUTER.Skills、YOG.Gods | BASE.Combat、YOG.Clamor | 11 |
| [AGENT.Treasure](AGENT/挖宝.md) | AGENT.Appeasement、BASE.Chronicle、BASE.Items、BASE.Movement、BASE.Text、LAND.Monsters、LAND.Progress | AGENT.Trials、LAND.Projects | 7 |
| [AGENT.Trials](AGENT/神迹闯关.md) | AGENT.Appeasement、AGENT.Treasure、BASE.Chronicle、BASE.Data、BASE.Effects、BASE.Era、BASE.Items、BASE.Text、LAND.Landmarks、OUTER.Skills | — | 10 |
| [AGENT.Truth](AGENT/真理问答.md) | BASE.Data、BASE.Era、BASE.Experience、BASE.Items、BASE.Relations、BASE.Text、BASE.Weights、LAND.Diplomacy、LAND.Governor、LAND.Landmarks、LAND.Progress、LAND.Resources、OUTER.Skills | AGENT.Protagonist | 13 |
| [BASE.Bonds](BASE/人际.md) | BASE.Data、BASE.Kin、BASE.Network、BASE.Personality、BASE.Relations、LAND.Governor | BASE.Combat、BASE.Stances、LAND.CityGrowth、YOG.Wandering | 6 |
| [BASE.Chronicle](BASE/编年史与世界事件.md) | BASE.Data、BASE.Experience、BASE.Network、BASE.Text | AGENT.Equipment、AGENT.Protagonist、AGENT.Sequence、AGENT.Treasure、AGENT.Trials、BASE.CityDefense、BASE.Combat、BASE.Era、BASE.Newspaper、BASE.Stances、LAND.Diplomacy、LAND.Family、LAND.Governor、LAND.Loyalty、LAND.Monsters、LAND.Projects、LAND.Serenity、LAND.Trade、LAND.Wonders、OUTER.Skills、YOG.CivBirth、YOG.Faith、YOG.Gaze、YOG.Oracles、YOG.OuterGods、YOG.YogStart | 4 |
| [BASE.CityDefense](BASE/城市攻防.md) | BASE.Chronicle、BASE.Effects、BASE.Era、BASE.Items、BASE.Movement、BASE.Person、BASE.Relations、BASE.Text、LAND.Governor、LAND.Posts、LAND.Progress | BASE.Combat、LAND.Diplomacy、LAND.Loyalty、LAND.Monsters、YOG.Faith | 11 |
| [BASE.Civilization](BASE/文明.md) | BASE.Data | — | 1 |
| [BASE.Combat](BASE/战斗.md) | AGENT.Equipment、AGENT.Sequence、BASE.Bonds、BASE.Chronicle、BASE.CityDefense、BASE.CombatState、BASE.Data、BASE.Effects、BASE.Experience、BASE.Items、BASE.Movement、BASE.Person、BASE.Relations、BASE.Spatial、BASE.Text、LAND.Landmarks、OUTER.Skills、YOG.Faith | AGENT.Protagonist、AGENT.Rituals、LAND.Monsters、LAND.Serenity | 18 |
| [BASE.CombatState](BASE/交战状态与数值.md) | — | AGENT.Rituals、BASE.Combat、BASE.Effects、BASE.Movement、LAND.Governor、LAND.Monsters、OUTER.Skills、YOG.CivBirth、YOG.OuterGods | — |
| [BASE.Data](BASE/数据与参数.md) | — | AGENT.Appeasement、AGENT.Equipment、AGENT.Obedience、AGENT.Protagonist、AGENT.Rituals、AGENT.Sequence、AGENT.Trials、AGENT.Truth、BASE.Bonds、BASE.Chronicle、BASE.Civilization、BASE.Combat、BASE.Effects、BASE.Era、BASE.Experience、BASE.Movement、BASE.Network、BASE.Newspaper、BASE.Person、BASE.Personality、BASE.Save、BASE.Spatial、BASE.Stances、BASE.Story、BASE.Text、BASE.Vision、BASE.Weights、LAND.Adjacency、LAND.City、LAND.Districts、LAND.Family、LAND.Government、LAND.Improvements、LAND.Landmarks、LAND.MapGen、LAND.Monsters、LAND.Posts、LAND.Production、LAND.Progress、LAND.Projects、LAND.Resources、LAND.Serenity、LAND.Wonders、OUTER.Skills、YOG.DoctrineSites、YOG.Faith、YOG.Gaze、YOG.Oracles、YOG.Religion、YOG.YogStart | — |
| [BASE.Effects](BASE/效果.md) | BASE.CombatState、BASE.Data、BASE.Era、BASE.Person、BASE.Relations、BASE.Spatial、BASE.Text、LAND.Districts | AGENT.Equipment、AGENT.Rituals、AGENT.Sequence、AGENT.Trials、BASE.CityDefense、BASE.Combat、BASE.Movement、BASE.Stances、LAND.CityGrowth、LAND.Diplomacy、LAND.Government、LAND.Governor、LAND.Improvements、LAND.Loyalty、LAND.Serenity、LAND.Trade、LAND.Yields、OUTER.Pantheon、OUTER.Skills、YOG.Faith、YOG.Gaze、YOG.Religion | 8 |
| [BASE.Entity](BASE/实体表.md) | BASE.Text | — | 1 |
| [BASE.Era](BASE/时代.md) | BASE.Chronicle、BASE.Data、BASE.Text | AGENT.Appeasement、AGENT.Trials、AGENT.Truth、BASE.CityDefense、BASE.Effects、LAND.Government、LAND.Governor、LAND.Improvements、LAND.Monsters、LAND.Posts、LAND.TileActions、OUTER.Skills、YOG.Oracles、YOG.OuterGods、YOG.YogStart | 3 |
| [BASE.Experience](BASE/经历.md) | BASE.Data | AGENT.Rituals、AGENT.Truth、BASE.Chronicle、BASE.Combat、BASE.Story | 1 |
| [BASE.Hex](BASE/六边形网格.md) | — | — | — |
| [BASE.Items](BASE/道具.md) | BASE.Text、YOG.Gods | AGENT.Appeasement、AGENT.Equipment、AGENT.Rituals、AGENT.Sequence、AGENT.Treasure、AGENT.Trials、AGENT.Truth、BASE.CityDefense、BASE.Combat、BASE.Story、LAND.Diplomacy、YOG.DivineState | 2 |
| [BASE.Kin](BASE/亲属.md) | BASE.Network | BASE.Bonds、LAND.Family、LAND.Governor、LAND.Loyalty、YOG.Gaze、YOG.Wandering | 1 |
| [BASE.Movement](BASE/移动.md) | BASE.CombatState、BASE.Data、BASE.Effects、BASE.Relations、BASE.Text、LAND.Landmarks | AGENT.Protagonist、AGENT.Treasure、BASE.CityDefense、BASE.Combat、BASE.Spatial、LAND.Diplomacy、LAND.MapGen、LAND.Monsters、LAND.Serenity、YOG.CivBirth、YOG.Faith、YOG.Wandering、YOG.YogStart | 6 |
| [BASE.Network](BASE/关系网络.md) | BASE.Data、BASE.Personality、BASE.Text | AGENT.Equipment、AGENT.Obedience、AGENT.Sequence、BASE.Bonds、BASE.Chronicle、BASE.Kin、BASE.Relations、BASE.Save、BASE.Stances、LAND.Diplomacy、LAND.Family、LAND.Government、LAND.Governor、LAND.Loyalty、LAND.Posts、LAND.Serenity、YOG.CivBirth、YOG.DoctrineSites、YOG.Gaze、YOG.Religion、YOG.Wandering | 3 |
| [BASE.Newspaper](BASE/报纸.md) | BASE.Chronicle、BASE.Data、BASE.Text | — | 3 |
| [BASE.Person](BASE/人.md) | BASE.Data、BASE.Personality、BASE.Text | AGENT.Sequence、BASE.CityDefense、BASE.Combat、BASE.Effects、LAND.CityGrowth、LAND.Family、LAND.Governor、LAND.Serenity、LAND.Trade、LAND.Yields、OUTER.Skills、YOG.CivBirth、YOG.Gaze、YOG.YogStart | 3 |
| [BASE.Persona](BASE/人格对抗.md) | BASE.Text | — | 1 |
| [BASE.Personality](BASE/性格.md) | BASE.Data、BASE.Text、BASE.Util | AGENT.Obedience、BASE.Bonds、BASE.Network、BASE.Person、BASE.Story、LAND.Family、LAND.Loyalty | 3 |
| [BASE.Relations](BASE/文明关系.md) | BASE.Network | AGENT.Protagonist、AGENT.Truth、BASE.Bonds、BASE.CityDefense、BASE.Combat、BASE.Effects、BASE.Movement、LAND.Diplomacy、LAND.Monsters、LAND.Posts、LAND.Trade、OUTER.Skills | 1 |
| [BASE.Save](BASE/存档.md) | ART.MapRenderer、BASE.Data、BASE.Network、BASE.Text、LAND.MapGen、UI.LogPanel、YOG.Gaze | — | 7 |
| [BASE.Shell](BASE/游戏流程.md) | — | — | — |
| [BASE.Spatial](BASE/空间查询.md) | BASE.Data、BASE.Movement | BASE.Combat、BASE.Effects、OUTER.Skills | 2 |
| [BASE.Stances](BASE/立场.md) | BASE.Bonds、BASE.Chronicle、BASE.Data、BASE.Effects、BASE.Network、LAND.Governor | LAND.Family、LAND.Loyalty、LAND.Posts、YOG.CivBirth、YOG.DoctrineSites、YOG.Faith、YOG.Gaze、YOG.Oracles、YOG.OuterGods、YOG.YogStart | 6 |
| [BASE.Story](BASE/剧情引擎.md) | AGENT.Appeasement、BASE.Data、BASE.Experience、BASE.Items、BASE.Personality、BASE.Text、LAND.Diplomacy、LAND.Resources、YOG.Gods | — | 9 |
| [BASE.Text](BASE/文本.md) | BASE.Data | AGENT.Appeasement、AGENT.Equipment、AGENT.Obedience、AGENT.Protagonist、AGENT.Rituals、AGENT.Sequence、AGENT.Treasure、AGENT.Trials、AGENT.Truth、BASE.Chronicle、BASE.CityDefense、BASE.Combat、BASE.Effects、BASE.Entity、BASE.Era、BASE.Items、BASE.Movement、BASE.Network、BASE.Newspaper、BASE.Person、BASE.Persona、BASE.Personality、BASE.Save、BASE.Story、BASE.Vision、BASE.Weights、LAND.Adjacency、LAND.CityGrowth、LAND.Diplomacy、LAND.Districts、LAND.Family、LAND.Government、LAND.Governor、LAND.Improvements、LAND.Landmarks、LAND.Loyalty、LAND.MapGen、LAND.Monsters、LAND.Production、LAND.Progress、LAND.Projects、LAND.Resources、LAND.Serenity、LAND.Tile、LAND.TileActions、LAND.Trade、LAND.Wonders、LAND.Yields、OUTER.Pantheon、OUTER.Skills、YOG.CivBirth、YOG.DoctrineSites、YOG.Faith、YOG.Oracles、YOG.OuterGods、YOG.Religion、YOG.YogStart | 1 |
| [BASE.Turn](BASE/回合.md) | — | — | — |
| [BASE.Util](BASE/通用组件.md) | — | BASE.Personality | — |
| [BASE.Vision](BASE/视野与认知.md) | BASE.Data、BASE.Text、LAND.Resources | — | 3 |
| [BASE.Weights](BASE/权重与方针表.md) | BASE.Data、BASE.Text | AGENT.Protagonist、AGENT.Truth、LAND.CityGrowth、LAND.Government、LAND.Yields | 2 |
| [BASE.World](BASE/世界状态.md) | — | — | — |
| [DRIVE.Commands](DRIVE/指令层.md) | — | — | — |
| [DRIVE.LLM](DRIVE/大模型.md) | — | — | — |
| [DRIVE.Observation](DRIVE/观察层.md) | — | — | — |
| [DRIVE.PlayerEvents](DRIVE/玩家事件.md) | — | — | — |
| [DRIVE.PlayerInput](DRIVE/玩家输入与开发命令.md) | — | — | — |
| [DRIVE.Replay](DRIVE/重放.md) | — | — | — |
| [DRIVE.RuleAI](DRIVE/规则兜底.md) | — | — | — |
| [LAND.Adjacency](LAND/区域相邻加成.md) | BASE.Data、BASE.Text、LAND.Improvements、LAND.Landmarks | — | 4 |
| [LAND.Appeal](LAND/魅力.md) | LAND.Landmarks | — | 1 |
| [LAND.City](LAND/城市.md) | BASE.Data、LAND.Landmarks | — | 2 |
| [LAND.CityGrowth](LAND/城市成长与领土.md) | BASE.Bonds、BASE.Effects、BASE.Person、BASE.Text、BASE.Weights、LAND.Governor、YOG.Reason | LAND.Wonders | 7 |
| [LAND.Diplomacy](LAND/外交.md) | BASE.Chronicle、BASE.CityDefense、BASE.Effects、BASE.Items、BASE.Movement、BASE.Network、BASE.Relations、BASE.Text、LAND.Governor、LAND.Resources、OUTER.Skills | AGENT.Protagonist、AGENT.Truth、BASE.Story、LAND.Trade | 11 |
| [LAND.Districts](LAND/区域与建筑.md) | BASE.Data、BASE.Text、YOG.Gods | BASE.Effects、LAND.Government、LAND.Governor、LAND.Posts、LAND.Production、LAND.Progress、LAND.Projects、YOG.DoctrineSites | 3 |
| [LAND.Family](LAND/家族.md) | BASE.Chronicle、BASE.Data、BASE.Kin、BASE.Network、BASE.Person、BASE.Personality、BASE.Stances、BASE.Text | LAND.Governor | 8 |
| [LAND.Government](LAND/政体.md) | BASE.Data、BASE.Effects、BASE.Era、BASE.Network、BASE.Text、BASE.Weights、LAND.Districts、LAND.Progress、YOG.Gods、YOG.Religion | LAND.Governor、LAND.Loyalty | 8 |
| [LAND.Governor](LAND/王与城主.md) | BASE.Chronicle、BASE.CombatState、BASE.Effects、BASE.Era、BASE.Kin、BASE.Network、BASE.Person、BASE.Text、LAND.Districts、LAND.Family、LAND.Government、YOG.Religion | AGENT.Protagonist、AGENT.Rituals、AGENT.Truth、BASE.Bonds、BASE.CityDefense、BASE.Stances、LAND.CityGrowth、LAND.Diplomacy、LAND.Loyalty、LAND.Posts、LAND.Serenity、YOG.CivBirth、YOG.Faith | 10 |
| [LAND.Improvements](LAND/改良.md) | BASE.Data、BASE.Effects、BASE.Era、BASE.Text、LAND.Progress、LAND.Resources、YOG.Gods、YOG.Religion | AGENT.Equipment、LAND.Adjacency、LAND.Monsters、LAND.Serenity、LAND.Wonders、LAND.Yields、YOG.DoctrineSites | 8 |
| [LAND.Landmarks](LAND/神迹.md) | BASE.Data、BASE.Text | AGENT.Trials、AGENT.Truth、BASE.Combat、BASE.Movement、LAND.Adjacency、LAND.Appeal、LAND.City、LAND.MapGen、LAND.Production、LAND.Serenity、LAND.Trade、LAND.Yields | 2 |
| [LAND.Loyalty](LAND/倒戈.md) | BASE.Chronicle、BASE.CityDefense、BASE.Effects、BASE.Kin、BASE.Network、BASE.Personality、BASE.Stances、BASE.Text、LAND.Government、LAND.Governor、LAND.Serenity、YOG.Religion | — | 12 |
| [LAND.MapGen](LAND/地图生成.md) | BASE.Data、BASE.Movement、BASE.Text、LAND.Landmarks、LAND.Resources、OUTER.Skills | BASE.Save | 6 |
| [LAND.Monsters](LAND/怪物.md) | BASE.Chronicle、BASE.CityDefense、BASE.Combat、BASE.CombatState、BASE.Data、BASE.Era、BASE.Movement、BASE.Relations、BASE.Text、LAND.Improvements、LAND.Resources、OUTER.Skills、YOG.Divinity | AGENT.Equipment、AGENT.Rituals、AGENT.Treasure、YOG.Oracles | 13 |
| [LAND.Posts](LAND/建筑岗位.md) | BASE.Data、BASE.Era、BASE.Network、BASE.Relations、BASE.Stances、LAND.Districts、LAND.Governor | BASE.CityDefense | 7 |
| [LAND.Production](LAND/生产.md) | BASE.Data、BASE.Text、LAND.Districts、LAND.Landmarks、LAND.Progress | LAND.Yields | 5 |
| [LAND.Progress](LAND/星位图.md) | BASE.Data、BASE.Text、LAND.Districts | AGENT.Equipment、AGENT.Treasure、AGENT.Truth、BASE.CityDefense、LAND.Government、LAND.Improvements、LAND.Production、LAND.Projects、LAND.TileActions、LAND.Trade、LAND.Wonders、YOG.Faith、YOG.Oracles | 3 |
| [LAND.Projects](LAND/区域项目.md) | AGENT.Equipment、AGENT.Treasure、BASE.Chronicle、BASE.Data、BASE.Text、LAND.Districts、LAND.Progress、LAND.Wonders、OUTER.Skills | — | 9 |
| [LAND.Resources](LAND/资源.md) | BASE.Data、BASE.Text | AGENT.Equipment、AGENT.Rituals、AGENT.Truth、BASE.Story、BASE.Vision、LAND.Diplomacy、LAND.Improvements、LAND.MapGen、LAND.Monsters、LAND.Serenity、LAND.TileActions、LAND.Wonders、LAND.Yields、YOG.CivBirth | 2 |
| [LAND.Serenity](LAND/民心.md) | AGENT.Rituals、BASE.Chronicle、BASE.Combat、BASE.Data、BASE.Effects、BASE.Movement、BASE.Network、BASE.Person、BASE.Text、LAND.Governor、LAND.Improvements、LAND.Landmarks、LAND.Resources、LAND.Wonders | LAND.Loyalty、YOG.Faith、YOG.Gaze、YOG.OuterGods | 14 |
| [LAND.Tile](LAND/地块.md) | BASE.Text | YOG.CivBirth、YOG.OuterGods | 1 |
| [LAND.TileActions](LAND/地块动作.md) | BASE.Era、BASE.Text、LAND.Progress、LAND.Resources、LAND.Wonders | — | 5 |
| [LAND.Trade](LAND/商路.md) | BASE.Chronicle、BASE.Effects、BASE.Person、BASE.Relations、BASE.Text、LAND.Diplomacy、LAND.Landmarks、LAND.Progress | — | 8 |
| [LAND.Wonders](LAND/构筑神迹.md) | BASE.Chronicle、BASE.Data、BASE.Text、LAND.CityGrowth、LAND.Improvements、LAND.Progress、LAND.Resources | LAND.Projects、LAND.Serenity、LAND.TileActions、YOG.Faith | 7 |
| [LAND.Yields](LAND/产出.md) | BASE.Effects、BASE.Person、BASE.Text、BASE.Weights、LAND.Improvements、LAND.Landmarks、LAND.Production、LAND.Resources | — | 8 |
| [OUTER.Pantheon](OUTER/神谱与神的内容.md) | BASE.Effects、BASE.Text、YOG.Gods | OUTER.Pathways、YOG.OuterGods | 3 |
| [OUTER.Pathways](OUTER/途径.md) | OUTER.Pantheon | AGENT.Sequence | 1 |
| [OUTER.Skills](OUTER/术式.md) | BASE.Chronicle、BASE.CombatState、BASE.Data、BASE.Effects、BASE.Era、BASE.Person、BASE.Relations、BASE.Spatial、BASE.Text、YOG.Gods | AGENT.Sequence、AGENT.Trials、AGENT.Truth、BASE.Combat、LAND.Diplomacy、LAND.MapGen、LAND.Monsters、LAND.Projects | 10 |
| [YOG.CivBirth](YOG/文明诞生.md) | BASE.Chronicle、BASE.CombatState、BASE.Movement、BASE.Network、BASE.Person、BASE.Stances、BASE.Text、LAND.Governor、LAND.Resources、LAND.Tile、YOG.Divinity、YOG.Gods、YOG.OuterGods、YOG.Reason | YOG.YogStart | 14 |
| [YOG.Clamor](YOG/响动.md) | AGENT.Sequence、YOG.OuterGods | — | 2 |
| [YOG.DivineState](YOG/神的状态.md) | BASE.Items | — | 1 |
| [YOG.Divinity](YOG/神性流动.md) | — | LAND.Monsters、YOG.CivBirth | — |
| [YOG.DoctrineSites](YOG/教义场所.md) | BASE.Data、BASE.Network、BASE.Stances、BASE.Text、LAND.Districts、LAND.Improvements、YOG.Religion | — | 4 |
| [YOG.Faith](YOG/信仰与传教.md) | BASE.Chronicle、BASE.CityDefense、BASE.Data、BASE.Effects、BASE.Movement、BASE.Stances、BASE.Text、LAND.Governor、LAND.Progress、LAND.Serenity、LAND.Wonders、YOG.Religion | BASE.Combat | 11 |
| [YOG.Gaze](YOG/神注视.md) | BASE.Chronicle、BASE.Data、BASE.Effects、BASE.Kin、BASE.Network、BASE.Person、BASE.Stances、LAND.Serenity、YOG.Religion | BASE.Save | 8 |
| [YOG.Gods](YOG/神.md) | — | AGENT.Sequence、BASE.Items、BASE.Story、LAND.Districts、LAND.Government、LAND.Improvements、OUTER.Pantheon、OUTER.Skills、YOG.CivBirth、YOG.YogStart | — |
| [YOG.Oracles](YOG/神谕.md) | AGENT.Rituals、BASE.Chronicle、BASE.Data、BASE.Era、BASE.Stances、BASE.Text、LAND.Monsters、LAND.Progress | — | 8 |
| [YOG.OuterGods](YOG/外神.md) | BASE.Chronicle、BASE.CombatState、BASE.Era、BASE.Stances、BASE.Text、LAND.Serenity、LAND.Tile、OUTER.Pantheon | YOG.CivBirth、YOG.Clamor、YOG.Wandering | 8 |
| [YOG.Reason](YOG/理性池.md) | — | LAND.CityGrowth、YOG.CivBirth、YOG.YogStart | — |
| [YOG.Religion](YOG/宗教体制.md) | BASE.Data、BASE.Effects、BASE.Network、BASE.Text | LAND.Government、LAND.Governor、LAND.Improvements、LAND.Loyalty、YOG.DoctrineSites、YOG.Faith、YOG.Gaze | 2 |
| [YOG.Wandering](YOG/游荡.md) | BASE.Bonds、BASE.Kin、BASE.Movement、BASE.Network、YOG.OuterGods | — | 5 |
| [YOG.YogStart](YOG/犹格开局.md) | BASE.Chronicle、BASE.Data、BASE.Era、BASE.Movement、BASE.Person、BASE.Stances、BASE.Text、YOG.CivBirth、YOG.Gods、YOG.Reason | — | 10 |
