<!-- 自动生成：py -3 Scripts/devdocs.py。勿手改，改卡片后重新生成 -->

# 代码耦合

脚本扫描代码里的命名空间函数调用（`XWxxx::`）得出：设计依赖写在卡片 `upstream`，这里是代码的实际情况，两者的差就是解耦清单。没算 `FXWWorld` 的成员函数和只读类型，是下限。驱动与呈现层（`L5` / `L6`）调用谁都合理，不计入耦合。

## 汇总

| 指标 | 现在 | 基线 |
| --- | --- | --- |
| 互相调用（对） | 22 | 22 |
| 最大的环（个系统） | 30 | 30 |
| 向上层调用（条） | 22 | 22 |
| 规则层之间的调用（条） | 343 | 343 |
| 驱动与呈现层发出的调用（不计） | 222 | — |

指标只许降不许升：涨了 `devdocs.py` 会警告；降了之后跑 `py -3 Scripts/devdocs.py --ratchet` 记成新基线。

## 互相调用（22 对）

| 系统 A | 系统 B | A 调 B 经由 | B 调 A 经由 |
| --- | --- | --- | --- |
| [AGENT.Decrees](AGENT/神令.md) | [OUTER.Creeds](OUTER/万神殿信条.md) | `XWCreeds` | `XWDecrees` |
| [AGENT.Equipment](AGENT/装备与打造.md) | [BASE.Items](BASE/道具.md) | `XWItems` | `XWEquipment` |
| [AGENT.Equipment](AGENT/装备与打造.md) | [LAND.Progress](LAND/星位图.md) | `XWProgress` | `XWEquipment` |
| [AGENT.Equipment](AGENT/装备与打造.md) | [OUTER.Skills](OUTER/术式.md) | `XWSkillSlots` | `XWEquip` |
| [AGENT.Rituals](AGENT/献祭.md) | [BASE.Combat](BASE/战斗.md) | `XWBattle` | `XWRituals` |
| [AGENT.Rituals](AGENT/献祭.md) | [LAND.Monsters](LAND/怪物.md) | `XWMonsters` | `XWRituals` |
| [AGENT.Rituals](AGENT/献祭.md) | [YOG.Oracles](YOG/神谕.md) | `XWOracles` | `XWRituals` |
| [BASE.Chronicle](BASE/编年史与世界事件.md) | [LAND.Diplomacy](LAND/外交.md) | `XWDiplomacy` | `XWChronicle`、`XWEvents` |
| [BASE.CityDefense](BASE/城市攻防.md) | [LAND.Diplomacy](LAND/外交.md) | `XWDiplomacy` | `XWCityDefense` |
| [BASE.Combat](BASE/战斗.md) | [BASE.Effects](BASE/效果.md) | `XWEffectExec`、`XWStatusTable` | `XWBattle`、`XWCombat` |
| [BASE.Combat](BASE/战斗.md) | [BASE.Movement](BASE/移动.md) | `XWMovement` | `XWBattle`、`XWCombat` |
| [BASE.Combat](BASE/战斗.md) | [LAND.Monsters](LAND/怪物.md) | `XWMonsters` | `XWCombat` |
| [BASE.Data](BASE/数据与参数.md) | [BASE.Text](BASE/文本.md) | `XWText` | `XWData` |
| [BASE.Effects](BASE/效果.md) | [OUTER.Skills](OUTER/术式.md) | `XWNeutralSkills` | `XWStatusTable` |
| [BASE.Movement](BASE/移动.md) | [LAND.Diplomacy](LAND/外交.md) | `XWDiplomacy` | `XWMovement` |
| [LAND.Improvements](LAND/改良.md) | [LAND.Production](LAND/生产.md) | `XWProduction` | `XWImprovements` |
| [LAND.Improvements](LAND/改良.md) | [LAND.Progress](LAND/星位图.md) | `XWProgress` | `XWImprovements` |
| [LAND.Policy](LAND/政体与政令.md) | [LAND.Progress](LAND/星位图.md) | `XWProgress` | `XWPolicy` |
| [LAND.Production](LAND/生产.md) | [LAND.Wonders](LAND/构筑神迹.md) | `XWWonder` | `XWProduction` |
| [LAND.Progress](LAND/星位图.md) | [LAND.Projects](LAND/区域项目.md) | `XWProject` | `XWProgress` |
| [LAND.Progress](LAND/星位图.md) | [LAND.Wonders](LAND/构筑神迹.md) | `XWWonder` | `XWProgress` |
| [YOG.CivBirth](YOG/文明诞生.md) | [YOG.OuterGods](YOG/外神.md) | `XWOuterGods` | `XWCivBirth` |

## 向上层调用（22 条）

按卡片的 `layer` 判断；层本身在第 4 步还会调整。

| 调用方 | 层 | 被调方 | 层 | 经由 |
| --- | --- | --- | --- | --- |
| [AGENT.Protagonist](AGENT/主角能力.md) | L3 | [DRIVE.Commands](DRIVE/指令层.md) | L5 | `XWCommand` |
| [AGENT.Protagonist](AGENT/主角能力.md) | L3 | [DRIVE.Observation](DRIVE/观察层.md) | L5 | `XWObserve` |
| [AGENT.Protagonist](AGENT/主角能力.md) | L3 | [DRIVE.RuleAI](DRIVE/规则兜底.md) | L5 | `XWAIRules` |
| [AGENT.Truth](AGENT/真理问答.md) | L3 | [DRIVE.RuleAI](DRIVE/规则兜底.md) | L5 | `XWAIRules` |
| [BASE.Chronicle](BASE/编年史与世界事件.md) | L2 | [BASE.Story](BASE/剧情引擎.md) | L4 | `XWStoryEngine` |
| [BASE.Chronicle](BASE/编年史与世界事件.md) | L2 | [LAND.Diplomacy](LAND/外交.md) | L3 | `XWDiplomacy` |
| [BASE.Effects](BASE/效果.md) | L2 | [BASE.Combat](BASE/战斗.md) | L3 | `XWBattle`、`XWCombat` |
| [BASE.Effects](BASE/效果.md) | L2 | [LAND.Diplomacy](LAND/外交.md) | L3 | `XWDiplomacy` |
| [BASE.Effects](BASE/效果.md) | L2 | [OUTER.Skills](OUTER/术式.md) | L3 | `XWNeutralSkills` |
| [BASE.Entity](BASE/实体表.md) | L1 | [LAND.Progress](LAND/星位图.md) | L3 | `XWProgress` |
| [BASE.Items](BASE/道具.md) | L1 | [AGENT.Appeasement](AGENT/安抚物.md) | L2 | `XWAppeasementKinds` |
| [BASE.Items](BASE/道具.md) | L1 | [AGENT.Equipment](AGENT/装备与打造.md) | L3 | `XWEquipment` |
| [BASE.Movement](BASE/移动.md) | L2 | [BASE.Combat](BASE/战斗.md) | L3 | `XWBattle`、`XWCombat` |
| [BASE.Movement](BASE/移动.md) | L2 | [LAND.Diplomacy](LAND/外交.md) | L3 | `XWDiplomacy` |
| [BASE.Movement](BASE/移动.md) | L2 | [OUTER.Creeds](OUTER/万神殿信条.md) | L3 | `XWCreeds` |
| [LAND.Appeal](LAND/魅力.md) | L2 | [LAND.Improvements](LAND/改良.md) | L3 | `XWImprovements` |
| [LAND.CityGrowth](LAND/城市成长与领土.md) | L3 | [DRIVE.RuleAI](DRIVE/规则兜底.md) | L5 | `XWAIRules` |
| [LAND.Districts](LAND/区域与建筑.md) | L1 | [LAND.Adjacency](LAND/区域相邻加成.md) | L3 | `XWAdjacency` |
| [LAND.Districts](LAND/区域与建筑.md) | L1 | [LAND.CityGrowth](LAND/城市成长与领土.md) | L3 | `XWSpecialist` |
| [LAND.Yields](LAND/产出.md) | L3 | [DRIVE.RuleAI](DRIVE/规则兜底.md) | L5 | `XWAIRules` |
| [YOG.CivBirth](YOG/文明诞生.md) | L3 | [BASE.Story](BASE/剧情引擎.md) | L4 | `XWStoryEngine` |
| [YOG.YogStart](YOG/犹格开局.md) | L3 | [BASE.Story](BASE/剧情引擎.md) | L4 | `XWStoryEngine` |

## 环（4 个）

1. **30 个系统**：AGENT.Equipment、AGENT.Rituals、AGENT.Treasure、BASE.Chronicle、BASE.CityDefense、BASE.Combat、BASE.Effects、BASE.Items、BASE.Movement、BASE.Story、LAND.Adjacency、LAND.CityGrowth、LAND.Diplomacy、LAND.Districts、LAND.Governor、LAND.Improvements、LAND.Loyalty、LAND.Monsters、LAND.Policy、LAND.Production、LAND.Progress、LAND.Projects、LAND.Serenity、LAND.Wonders、OUTER.Pantheon、OUTER.Pathways、OUTER.Skills、YOG.Faith、YOG.Oracles、YOG.Sequence
2. **2 个系统**：AGENT.Decrees、OUTER.Creeds
3. **2 个系统**：BASE.Data、BASE.Text
4. **2 个系统**：YOG.CivBirth、YOG.OuterGods

## 每个系统

| 系统 | 调用（规则层） | 被调用（规则层） | 代码有、设计没声明 |
| --- | --- | --- | --- |
| [AGENT.Appeasement](AGENT/安抚物.md) | BASE.Data、BASE.Text、LAND.Resources | AGENT.Equipment、AGENT.Treasure、AGENT.Trials、BASE.Items、BASE.Story、YOG.Sequence | 3 |
| [AGENT.Decrees](AGENT/神令.md) | BASE.Data、BASE.Text、OUTER.Creeds | AGENT.Protagonist、AGENT.Rituals、LAND.Policy、LAND.Progress、OUTER.Creeds、YOG.Oracles | 3 |
| [AGENT.Equipment](AGENT/装备与打造.md) | AGENT.Appeasement、BASE.Chronicle、BASE.Data、BASE.Items、BASE.Text、LAND.Districts、LAND.Improvements、LAND.Monsters、LAND.Progress、LAND.Resources、OUTER.Skills | BASE.Combat、BASE.Items、LAND.Progress、LAND.Projects、OUTER.Skills | 11 |
| [AGENT.PlayerEvents](AGENT/玩家事件.md) | — | — | — |
| [AGENT.Protagonist](AGENT/主角能力.md) | AGENT.Decrees、AGENT.Truth、BASE.Chronicle、BASE.Combat、BASE.Data、BASE.Movement、BASE.Text、DRIVE.Commands、DRIVE.Observation、DRIVE.RuleAI、LAND.Diplomacy | — | 11 |
| [AGENT.Rituals](AGENT/献祭.md) | AGENT.Decrees、BASE.Combat、BASE.Data、BASE.Experience、BASE.Items、BASE.Text、LAND.Diplomacy、LAND.Governor、LAND.Monsters、LAND.Resources、YOG.Oracles | BASE.Combat、LAND.Monsters、LAND.Serenity、YOG.Oracles | 11 |
| [AGENT.Treasure](AGENT/挖宝.md) | AGENT.Appeasement、BASE.Chronicle、BASE.Items、BASE.Movement、BASE.Text、LAND.Monsters、LAND.Progress | AGENT.Trials、LAND.Projects | 7 |
| [AGENT.Trials](AGENT/神迹闯关.md) | AGENT.Appeasement、AGENT.Treasure、BASE.Chronicle、BASE.Data、BASE.Items、BASE.Text、LAND.Landmarks、OUTER.Skills | — | 8 |
| [AGENT.Truth](AGENT/真理问答.md) | BASE.Data、BASE.Experience、BASE.Items、BASE.Text、DRIVE.RuleAI、LAND.Diplomacy、LAND.Landmarks、LAND.Progress、LAND.Resources、OUTER.Skills | AGENT.Protagonist | 10 |
| [BASE.Chronicle](BASE/编年史与世界事件.md) | BASE.Data、BASE.Experience、BASE.Story、BASE.Text、LAND.Diplomacy | AGENT.Equipment、AGENT.Protagonist、AGENT.Treasure、AGENT.Trials、BASE.CityDefense、BASE.Combat、BASE.Newspaper、LAND.Diplomacy、LAND.Governor、LAND.Monsters、LAND.Projects、LAND.Serenity、LAND.Trade、LAND.Wonders、YOG.CivBirth、YOG.Faith、YOG.Oracles、YOG.OuterGods、YOG.Sequence | 5 |
| [BASE.CityDefense](BASE/城市攻防.md) | BASE.Chronicle、BASE.Items、BASE.Movement、BASE.Person、BASE.Text、LAND.Diplomacy、LAND.Districts、LAND.Loyalty、LAND.Progress、OUTER.Creeds | BASE.Combat、LAND.Diplomacy、LAND.Monsters、YOG.Faith | 10 |
| [BASE.Civilization](BASE/文明.md) | BASE.Data | — | 1 |
| [BASE.Combat](BASE/战斗.md) | AGENT.Equipment、AGENT.Rituals、BASE.Chronicle、BASE.CityDefense、BASE.Data、BASE.Effects、BASE.Experience、BASE.Items、BASE.Movement、BASE.Person、BASE.Text、LAND.Diplomacy、LAND.Districts、LAND.Landmarks、LAND.Monsters、OUTER.Creeds、OUTER.Skills、YOG.Faith、YOG.Sequence | AGENT.Protagonist、AGENT.Rituals、BASE.Effects、BASE.Movement、LAND.Governor、LAND.Monsters、LAND.Serenity、YOG.CivBirth、YOG.OuterGods | 19 |
| [BASE.Data](BASE/数据与参数.md) | BASE.Text | AGENT.Appeasement、AGENT.Decrees、AGENT.Equipment、AGENT.Protagonist、AGENT.Rituals、AGENT.Trials、AGENT.Truth、BASE.Chronicle、BASE.Civilization、BASE.Combat、BASE.Effects、BASE.Experience、BASE.Movement、BASE.Newspaper、BASE.Person、BASE.Save、BASE.Story、BASE.Text、BASE.Vision、LAND.Adjacency、LAND.City、LAND.Districts、LAND.Improvements、LAND.Landmarks、LAND.MapGen、LAND.Monsters、LAND.Policy、LAND.Production、LAND.Progress、LAND.Projects、LAND.Resources、LAND.Wonders、OUTER.Creeds、OUTER.Skills、YOG.Oracles、YOG.Sequence、YOG.YogStart | 1 |
| [BASE.Effects](BASE/效果.md) | BASE.Combat、BASE.Data、BASE.Person、BASE.Text、LAND.Diplomacy、OUTER.Skills | BASE.Combat、OUTER.Pantheon、OUTER.Skills | 6 |
| [BASE.Entity](BASE/实体表.md) | BASE.Text、LAND.Progress | — | 2 |
| [BASE.Experience](BASE/经历.md) | BASE.Data | AGENT.Rituals、AGENT.Truth、BASE.Chronicle、BASE.Combat、BASE.Story | 1 |
| [BASE.Hex](BASE/六边形网格.md) | — | — | — |
| [BASE.Items](BASE/道具.md) | AGENT.Appeasement、AGENT.Equipment、BASE.Text、YOG.Gods | AGENT.Equipment、AGENT.Rituals、AGENT.Treasure、AGENT.Trials、AGENT.Truth、BASE.CityDefense、BASE.Combat、BASE.Story、LAND.Diplomacy、LAND.Loyalty、YOG.DivineState、YOG.Sequence | 4 |
| [BASE.Movement](BASE/移动.md) | BASE.Combat、BASE.Data、BASE.Text、LAND.Diplomacy、LAND.Landmarks、OUTER.Creeds | AGENT.Protagonist、AGENT.Treasure、BASE.CityDefense、BASE.Combat、LAND.Diplomacy、LAND.MapGen、LAND.Monsters、LAND.Serenity、YOG.CivBirth、YOG.Faith、YOG.Wandering、YOG.YogStart | 6 |
| [BASE.Newspaper](BASE/报纸.md) | BASE.Chronicle、BASE.Data、BASE.Text | — | 3 |
| [BASE.Person](BASE/人.md) | BASE.Data、BASE.Text | BASE.CityDefense、BASE.Combat、BASE.Effects、LAND.CityGrowth、YOG.CivBirth、YOG.YogStart | 2 |
| [BASE.Persona](BASE/人格对抗.md) | BASE.Text | — | 1 |
| [BASE.Save](BASE/存档.md) | BASE.Data、BASE.Text、LAND.MapGen | — | 3 |
| [BASE.Shell](BASE/游戏流程.md) | — | — | — |
| [BASE.Story](BASE/剧情引擎.md) | AGENT.Appeasement、BASE.Data、BASE.Experience、BASE.Items、BASE.Text、LAND.Diplomacy、LAND.Resources、YOG.Gods | BASE.Chronicle、YOG.CivBirth、YOG.YogStart | 8 |
| [BASE.Text](BASE/文本.md) | BASE.Data | AGENT.Appeasement、AGENT.Decrees、AGENT.Equipment、AGENT.Protagonist、AGENT.Rituals、AGENT.Treasure、AGENT.Trials、AGENT.Truth、BASE.Chronicle、BASE.CityDefense、BASE.Combat、BASE.Data、BASE.Effects、BASE.Entity、BASE.Items、BASE.Movement、BASE.Newspaper、BASE.Person、BASE.Persona、BASE.Save、BASE.Story、BASE.Turn、BASE.Util、BASE.Vision、LAND.Adjacency、LAND.Appeal、LAND.CityGrowth、LAND.Diplomacy、LAND.Districts、LAND.Governor、LAND.Improvements、LAND.Landmarks、LAND.Loyalty、LAND.MapGen、LAND.Monsters、LAND.Policy、LAND.Production、LAND.Progress、LAND.Projects、LAND.Resources、LAND.Serenity、LAND.Tile、LAND.TileActions、LAND.Trade、LAND.Wonders、LAND.Yields、OUTER.Creeds、OUTER.Pantheon、OUTER.Skills、YOG.CivBirth、YOG.Clamor、YOG.Divinity、YOG.Faith、YOG.Oracles、YOG.OuterGods、YOG.Sequence、YOG.YogStart | 1 |
| [BASE.Turn](BASE/回合.md) | BASE.Text | — | 1 |
| [BASE.Util](BASE/通用组件.md) | BASE.Text | — | 1 |
| [BASE.Vision](BASE/视野与认知.md) | BASE.Data、BASE.Text、LAND.Resources | — | 3 |
| [BASE.World](BASE/世界状态.md) | — | — | — |
| [DRIVE.Commands](DRIVE/指令层.md) | — | AGENT.Protagonist | — |
| [DRIVE.LLM](DRIVE/大模型.md) | — | — | — |
| [DRIVE.Observation](DRIVE/观察层.md) | — | AGENT.Protagonist | — |
| [DRIVE.PlayerInput](DRIVE/玩家输入与开发命令.md) | — | — | — |
| [DRIVE.Replay](DRIVE/重放.md) | — | — | — |
| [DRIVE.RuleAI](DRIVE/规则兜底.md) | — | AGENT.Protagonist、AGENT.Truth、LAND.CityGrowth、LAND.Yields | — |
| [LAND.Adjacency](LAND/区域相邻加成.md) | BASE.Data、BASE.Text、LAND.Improvements、LAND.Landmarks | LAND.Districts | 4 |
| [LAND.Appeal](LAND/魅力.md) | BASE.Text、LAND.Improvements、LAND.Landmarks | — | 3 |
| [LAND.City](LAND/城市.md) | BASE.Data、LAND.Landmarks | — | 2 |
| [LAND.CityGrowth](LAND/城市成长与领土.md) | BASE.Person、BASE.Text、DRIVE.RuleAI、LAND.Diplomacy、LAND.Governor、OUTER.Creeds、YOG.Reason | LAND.Districts、LAND.Wonders | 7 |
| [LAND.Diplomacy](LAND/外交.md) | BASE.Chronicle、BASE.CityDefense、BASE.Items、BASE.Movement、BASE.Text、LAND.Resources、OUTER.Skills | AGENT.Protagonist、AGENT.Rituals、AGENT.Truth、BASE.Chronicle、BASE.CityDefense、BASE.Combat、BASE.Effects、BASE.Movement、BASE.Story、LAND.CityGrowth、LAND.Loyalty、LAND.Monsters、LAND.Trade、YOG.Faith、YOG.Oracles | 7 |
| [LAND.Districts](LAND/区域与建筑.md) | BASE.Data、BASE.Text、LAND.Adjacency、LAND.CityGrowth、LAND.Resources | AGENT.Equipment、BASE.CityDefense、BASE.Combat、LAND.Production、LAND.Progress、LAND.Projects、OUTER.Skills | 5 |
| [LAND.Governor](LAND/王与城主.md) | BASE.Chronicle、BASE.Combat、BASE.Text、LAND.Policy | AGENT.Rituals、LAND.CityGrowth、LAND.Loyalty、LAND.Trade | 4 |
| [LAND.Improvements](LAND/改良.md) | BASE.Data、BASE.Text、LAND.Production、LAND.Progress、LAND.Resources、OUTER.Creeds | AGENT.Equipment、LAND.Adjacency、LAND.Appeal、LAND.Monsters、LAND.Production、LAND.Progress、LAND.Serenity、LAND.Wonders、LAND.Yields | 6 |
| [LAND.Landmarks](LAND/神迹.md) | BASE.Data、BASE.Text | AGENT.Trials、AGENT.Truth、BASE.Combat、BASE.Movement、LAND.Adjacency、LAND.Appeal、LAND.City、LAND.MapGen、LAND.Production、LAND.Serenity、LAND.Trade、LAND.Yields | 2 |
| [LAND.Loyalty](LAND/忠诚度.md) | BASE.Items、BASE.Text、LAND.Diplomacy、LAND.Governor、LAND.Serenity、OUTER.Creeds | BASE.CityDefense | 6 |
| [LAND.MapGen](LAND/地图生成.md) | BASE.Data、BASE.Movement、BASE.Text、LAND.Landmarks、LAND.Resources、OUTER.Skills | BASE.Save | 6 |
| [LAND.Monsters](LAND/怪物.md) | AGENT.Rituals、BASE.Chronicle、BASE.CityDefense、BASE.Combat、BASE.Data、BASE.Movement、BASE.Text、LAND.Diplomacy、LAND.Improvements、LAND.Resources、OUTER.Skills、YOG.Divinity | AGENT.Equipment、AGENT.Rituals、AGENT.Treasure、BASE.Combat、YOG.Oracles | 12 |
| [LAND.Policy](LAND/政体与政令.md) | AGENT.Decrees、BASE.Data、BASE.Text、LAND.Progress | LAND.Governor、LAND.Progress | 4 |
| [LAND.Production](LAND/生产.md) | BASE.Data、BASE.Text、LAND.Districts、LAND.Improvements、LAND.Landmarks、LAND.Progress、LAND.Wonders、OUTER.Creeds | LAND.Improvements、LAND.Wonders、LAND.Yields | 8 |
| [LAND.Progress](LAND/星位图.md) | AGENT.Decrees、AGENT.Equipment、BASE.Data、BASE.Text、LAND.Districts、LAND.Improvements、LAND.Policy、LAND.Projects、LAND.Wonders | AGENT.Equipment、AGENT.Treasure、AGENT.Truth、BASE.CityDefense、BASE.Entity、LAND.Improvements、LAND.Policy、LAND.Production、LAND.Projects、LAND.TileActions、LAND.Trade、LAND.Wonders、YOG.Faith、YOG.Oracles | 9 |
| [LAND.Projects](LAND/区域项目.md) | AGENT.Equipment、AGENT.Treasure、BASE.Chronicle、BASE.Data、BASE.Text、LAND.Districts、LAND.Progress、LAND.Wonders、OUTER.Skills | LAND.Progress | 9 |
| [LAND.Resources](LAND/资源.md) | BASE.Data、BASE.Text | AGENT.Appeasement、AGENT.Equipment、AGENT.Rituals、AGENT.Truth、BASE.Story、BASE.Vision、LAND.Diplomacy、LAND.Districts、LAND.Improvements、LAND.MapGen、LAND.Monsters、LAND.Serenity、LAND.TileActions、LAND.Wonders、LAND.Yields、YOG.CivBirth | 2 |
| [LAND.Serenity](LAND/安宁度.md) | AGENT.Rituals、BASE.Chronicle、BASE.Combat、BASE.Movement、BASE.Text、LAND.Improvements、LAND.Landmarks、LAND.Resources、LAND.Wonders、OUTER.Creeds | LAND.Loyalty | 10 |
| [LAND.Tile](LAND/地块.md) | BASE.Text | — | 1 |
| [LAND.TileActions](LAND/地块动作.md) | BASE.Text、LAND.Progress、LAND.Resources、LAND.Wonders | — | 4 |
| [LAND.Trade](LAND/商路.md) | BASE.Chronicle、BASE.Text、LAND.Diplomacy、LAND.Governor、LAND.Landmarks、LAND.Progress、OUTER.Creeds | — | 7 |
| [LAND.Wonders](LAND/构筑神迹.md) | BASE.Chronicle、BASE.Data、BASE.Text、LAND.CityGrowth、LAND.Improvements、LAND.Production、LAND.Progress、LAND.Resources | LAND.Production、LAND.Progress、LAND.Projects、LAND.Serenity、LAND.TileActions | 8 |
| [LAND.Yields](LAND/产出.md) | BASE.Text、DRIVE.RuleAI、LAND.Improvements、LAND.Landmarks、LAND.Production、LAND.Resources | — | 6 |
| [OUTER.Creeds](OUTER/万神殿信条.md) | AGENT.Decrees、BASE.Data、BASE.Text、YOG.Gods | AGENT.Decrees、BASE.CityDefense、BASE.Combat、BASE.Movement、LAND.CityGrowth、LAND.Improvements、LAND.Loyalty、LAND.Production、LAND.Serenity、LAND.Trade、YOG.Faith | 4 |
| [OUTER.Pantheon](OUTER/神谱与神的内容.md) | BASE.Effects、BASE.Text、YOG.Gods | OUTER.Pathways、YOG.OuterGods | 3 |
| [OUTER.Pathways](OUTER/途径.md) | OUTER.Pantheon | YOG.Sequence | 1 |
| [OUTER.Skills](OUTER/术式.md) | AGENT.Equipment、BASE.Data、BASE.Effects、BASE.Text、LAND.Districts、YOG.Gods | AGENT.Equipment、AGENT.Trials、AGENT.Truth、BASE.Combat、BASE.Effects、LAND.Diplomacy、LAND.MapGen、LAND.Monsters、LAND.Projects、YOG.Sequence | 6 |
| [YOG.CivBirth](YOG/文明诞生.md) | BASE.Chronicle、BASE.Combat、BASE.Movement、BASE.Person、BASE.Story、BASE.Text、LAND.Resources、YOG.Divinity、YOG.Gods、YOG.OuterGods、YOG.Reason | YOG.OuterGods、YOG.YogStart | 11 |
| [YOG.Clamor](YOG/响动.md) | BASE.Text、YOG.OuterGods、YOG.Sequence | — | 3 |
| [YOG.DivineState](YOG/神的状态.md) | BASE.Items | — | 1 |
| [YOG.Divinity](YOG/神性流动.md) | BASE.Text | LAND.Monsters、YOG.CivBirth | 1 |
| [YOG.Faith](YOG/信仰与传教.md) | BASE.Chronicle、BASE.CityDefense、BASE.Movement、BASE.Text、LAND.Diplomacy、LAND.Progress、OUTER.Creeds | BASE.Combat | 7 |
| [YOG.Gods](YOG/神.md) | — | BASE.Items、BASE.Story、OUTER.Creeds、OUTER.Pantheon、OUTER.Skills、YOG.CivBirth、YOG.Sequence、YOG.YogStart | — |
| [YOG.Oracles](YOG/神谕.md) | AGENT.Decrees、AGENT.Rituals、BASE.Chronicle、BASE.Data、BASE.Text、LAND.Diplomacy、LAND.Monsters、LAND.Progress | AGENT.Rituals | 8 |
| [YOG.OuterGods](YOG/外神.md) | BASE.Chronicle、BASE.Combat、BASE.Text、OUTER.Pantheon、YOG.CivBirth | YOG.CivBirth、YOG.Clamor、YOG.Wandering | 5 |
| [YOG.Reason](YOG/理性池.md) | — | LAND.CityGrowth、YOG.CivBirth、YOG.Sequence、YOG.YogStart | — |
| [YOG.Sequence](YOG/序列与晋升.md) | AGENT.Appeasement、BASE.Chronicle、BASE.Data、BASE.Items、BASE.Text、OUTER.Pathways、OUTER.Skills、YOG.Gods、YOG.Reason | BASE.Combat、YOG.Clamor | 9 |
| [YOG.Wandering](YOG/游荡.md) | BASE.Movement、YOG.OuterGods | — | 2 |
| [YOG.YogStart](YOG/犹格开局.md) | BASE.Data、BASE.Movement、BASE.Person、BASE.Story、BASE.Text、YOG.CivBirth、YOG.Gods、YOG.Reason | — | 8 |
