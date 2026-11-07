<!-- 自动生成：py -3 Scripts/devdocs.py。勿手改，改卡片后重新生成 -->

# 代码耦合

脚本扫描代码里的命名空间函数调用（`XWxxx::`）得出：设计依赖写在卡片 `upstream`，这里是代码的实际情况，两者的差就是解耦清单。没算 `FXWWorld` 的成员函数和只读类型，是下限。驱动与呈现层（`L5` / `L6`）调用谁都合理，不计入耦合。

## 汇总

| 指标 | 现在 | 基线 |
| --- | --- | --- |
| 互相调用（对） | 0 | 0 |
| 最大的环（个系统） | 5 | 5 |
| 向上层调用（条） | 0 | 0 |
| 规则层之间的调用（条） | 610 | 610 |
| 驱动与呈现层发出的调用（不计） | 605 | — |

指标只许降不许升：涨了 `devdocs.py` 会警告；降了之后跑 `py -3 Scripts/devdocs.py --ratchet` 记成新基线。

## 互相调用（0 对）

（无）

## 向上层调用（0 条）

（无）

## 环（2 个）

1. **5 个系统**：BASE.Bonds、BASE.Stances、COURT.Authority、LAND.Family、LAND.Governor
2. **3 个系统**：BASE.Effects、BASE.Movement、BASE.Spatial

## 每个系统

| 系统 | 调用（规则层） | 被调用（规则层） | 代码有、设计没声明 |
| --- | --- | --- | --- |
| [AGENT.Appeasement](GROWTH/安抚物.md) | BASE.Data、BASE.Items、BASE.Text | AGENT.Equipment、AGENT.Exploration、AGENT.Sequence、BASE.Story、LAND.Diplomacy、LAND.Market、YOG.Oracles | 3 |
| [AGENT.Equipment](GROWTH/装备与打造.md) | AGENT.Appeasement、AGENT.Sequence、BASE.Chronicle、BASE.Data、BASE.Effects、BASE.Items、BASE.Network、BASE.Person、BASE.Text、LAND.Progress、LAND.Resources、OUTER.Skills | BASE.Combat、BASE.Tastes、LAND.Diplomacy、LAND.Market、LAND.Monsters、LAND.Production、YOG.Oracles | 12 |
| [AGENT.Exploration](GROWTH/探索.md) | AGENT.Appeasement、BASE.Chronicle、BASE.Combat、BASE.Data、BASE.Effects、BASE.Errands、BASE.Items、BASE.Movement、BASE.Network、BASE.Personality、BASE.Stances、BASE.Text、COURT.Authority、LAND.Disasters、LAND.Landmarks、LAND.Monsters、LAND.Progress、LAND.Resources、LAND.Tile、OUTER.Skills、YOG.Gaze | BASE.Story、LAND.Production | 21 |
| [AGENT.Obedience](COURT/听令.md) | BASE.Chronicle、BASE.Data、BASE.Items、BASE.Network、BASE.Personality、BASE.Tastes、BASE.Text、COURT.Authority、LAND.Government、LAND.Governor、LAND.Resources | — | 11 |
| [AGENT.Sequence](GROWTH/序列与晋升.md) | AGENT.Appeasement、BASE.Chronicle、BASE.Data、BASE.Effects、BASE.Items、BASE.Network、BASE.Person、BASE.Text、LAND.Districts、LAND.Wonders、OUTER.Pathways、OUTER.Skills、YOG.Divinity、YOG.Gods | AGENT.Equipment、BASE.Tastes、YOG.Clamor、YOG.Oracles | 14 |
| [BASE.Bonds](SOCIETY/人际.md) | BASE.Chronicle、BASE.Data、BASE.Effects、BASE.Experience、BASE.Kin、BASE.Network、BASE.Person、BASE.Personality、BASE.Relations、BASE.Util、LAND.Government、LAND.Governor | BASE.Combat、BASE.Stances、BASE.Story、COURT.Authority、COURT.Edicts、LAND.CityGrowth、LAND.Diplomacy、LAND.Family、YOG.Faith、YOG.Oracles | 11 |
| [BASE.Chronicle](STORY/编年史与世界事件.md) | BASE.Data、BASE.Network、BASE.Text | AGENT.Equipment、AGENT.Exploration、AGENT.Obedience、AGENT.Sequence、BASE.Bonds、BASE.CityDefense、BASE.Combat、BASE.Era、BASE.Errands、BASE.Stances、BASE.Story、COURT.Edicts、LAND.Diplomacy、LAND.Disasters、LAND.Family、LAND.Government、LAND.Governor、LAND.Improvements、LAND.Loyalty、LAND.Market、LAND.Production、LAND.Trade、LAND.Wonders、LAND.Yields、OUTER.Skills、YOG.CivBirth、YOG.DivineState、YOG.Faith、YOG.Gaze、YOG.Oracles、YOG.OuterGods、YOG.YogStart | 3 |
| [BASE.CityDefense](NATIONS/城市攻防.md) | BASE.Chronicle、BASE.Effects、BASE.Items、BASE.Movement、BASE.Person、BASE.Relations、BASE.Text、LAND.Governor、LAND.Posts、LAND.Progress | BASE.Combat、LAND.Diplomacy、LAND.Loyalty、LAND.Market、LAND.Monsters、YOG.Faith | 10 |
| [BASE.Civilization](NATIONS/文明.md) | BASE.Data | — | 1 |
| [BASE.Combat](NATIONS/战斗.md) | AGENT.Equipment、BASE.Bonds、BASE.Chronicle、BASE.CityDefense、BASE.CombatState、BASE.Data、BASE.Effects、BASE.Errands、BASE.Items、BASE.Movement、BASE.Network、BASE.Person、BASE.Personality、BASE.Relations、BASE.Spatial、BASE.Text、BASE.Weights、COURT.Authority、LAND.Diplomacy、LAND.Disasters、LAND.Governor、LAND.Improvements、LAND.Landmarks、LAND.Serenity、OUTER.Skills、YOG.Faith、YOG.Gods | AGENT.Exploration、COURT.Edicts、LAND.Market、LAND.Monsters、YOG.Oracles | 27 |
| [BASE.CombatState](NATIONS/交战状态与数值.md) | — | BASE.Combat、BASE.Effects、BASE.Movement、LAND.GodSpecials、LAND.Governor、LAND.Monsters、LAND.Yields、OUTER.Skills、YOG.CivBirth、YOG.OuterGods | — |
| [BASE.Data](WORLD/数据与参数.md) | — | AGENT.Appeasement、AGENT.Equipment、AGENT.Exploration、AGENT.Obedience、AGENT.Sequence、BASE.Bonds、BASE.Chronicle、BASE.Civilization、BASE.Combat、BASE.Documents、BASE.Effects、BASE.Era、BASE.Errands、BASE.Experience、BASE.Items、BASE.Movement、BASE.Network、BASE.Person、BASE.Personality、BASE.Save、BASE.Spatial、BASE.Stances、BASE.Story、BASE.Tastes、BASE.Text、BASE.Vision、BASE.Weights、COURT.Authority、COURT.Dialogue、COURT.Edicts、LAND.Adjacency、LAND.City、LAND.Diplomacy、LAND.Disasters、LAND.Districts、LAND.Family、LAND.GodSpecials、LAND.Government、LAND.Governor、LAND.Improvements、LAND.Landmarks、LAND.MapGen、LAND.Market、LAND.Monsters、LAND.Posts、LAND.Production、LAND.Progress、LAND.Resources、LAND.Serenity、LAND.Wonders、LAND.Yields、OUTER.Pantheon、OUTER.Skills、YOG.CivBirth、YOG.Divinity、YOG.DoctrineSites、YOG.Faith、YOG.Gaze、YOG.Oracles、YOG.Religion、YOG.YogStart | — |
| [BASE.Documents](WORLD/文书.md) | BASE.Data、BASE.Network、BASE.Text | BASE.Save、COURT.Dialogue、COURT.Edicts、LAND.Diplomacy | 3 |
| [BASE.Effects](WORLD/效果.md) | BASE.CombatState、BASE.Data、BASE.Era、BASE.Network、BASE.Person、BASE.Relations、BASE.Spatial、BASE.Text、BASE.Util、LAND.Districts、LAND.Landmarks | AGENT.Equipment、AGENT.Exploration、AGENT.Sequence、BASE.Bonds、BASE.CityDefense、BASE.Combat、BASE.Errands、BASE.Movement、BASE.Stances、COURT.Authority、COURT.Edicts、LAND.CityGrowth、LAND.Diplomacy、LAND.Disasters、LAND.GodSpecials、LAND.Government、LAND.Governor、LAND.Improvements、LAND.Loyalty、LAND.Production、LAND.Progress、LAND.Serenity、LAND.Trade、LAND.Wonders、LAND.Yields、OUTER.Skills、YOG.Faith、YOG.Gaze、YOG.Oracles、YOG.Religion | 11 |
| [BASE.Entity](WORLD/实体表.md) | BASE.Text | — | 1 |
| [BASE.Era](GROWTH/时代.md) | BASE.Chronicle、BASE.Data、BASE.Text | BASE.Effects、LAND.Government、YOG.YogStart | 3 |
| [BASE.Errands](WORLD/差事.md) | BASE.Chronicle、BASE.Data、BASE.Effects、BASE.Items、BASE.Network、BASE.Text | AGENT.Exploration、BASE.Combat、BASE.Save、BASE.Story、COURT.Authority、COURT.Edicts、LAND.Improvements、LAND.Yields、YOG.Faith、YOG.Oracles | 6 |
| [BASE.Experience](SOCIETY/经历.md) | BASE.Data、BASE.Text | BASE.Bonds、BASE.Story | 2 |
| [BASE.Hex](WORLD/六边形网格.md) | — | — | — |
| [BASE.Items](ECON/道具.md) | BASE.Data、BASE.Text、YOG.Gods | AGENT.Appeasement、AGENT.Equipment、AGENT.Exploration、AGENT.Obedience、AGENT.Sequence、BASE.CityDefense、BASE.Combat、BASE.Errands、BASE.Save、BASE.Story、BASE.Tastes、COURT.Edicts、LAND.CityGrowth、LAND.Diplomacy、LAND.Family、LAND.GodSpecials、LAND.Government、LAND.Improvements、LAND.Market、LAND.Monsters、LAND.Production、LAND.Trade、LAND.Wonders、LAND.Yields、OUTER.Skills、YOG.CivBirth、YOG.DivineState、YOG.Oracles、YOG.YogStart | 3 |
| [BASE.Kin](SOCIETY/亲属.md) | BASE.Network | BASE.Bonds、BASE.Tastes、COURT.Authority、LAND.Diplomacy、LAND.Family、LAND.Governor、LAND.Loyalty、LAND.Market、LAND.Yields、YOG.CivBirth、YOG.Gaze、YOG.Oracles、YOG.YogStart | 1 |
| [BASE.Movement](WORLD/移动.md) | BASE.CombatState、BASE.Data、BASE.Effects、BASE.Relations、BASE.Text、LAND.Landmarks | AGENT.Exploration、BASE.CityDefense、BASE.Combat、BASE.Spatial、LAND.Diplomacy、LAND.MapGen、LAND.Monsters、YOG.CivBirth、YOG.Faith、YOG.YogStart | 6 |
| [BASE.Network](SOCIETY/关系网络.md) | BASE.Data、BASE.Personality、BASE.Text | AGENT.Equipment、AGENT.Exploration、AGENT.Obedience、AGENT.Sequence、BASE.Bonds、BASE.Chronicle、BASE.Combat、BASE.Documents、BASE.Effects、BASE.Errands、BASE.Kin、BASE.Relations、BASE.Save、BASE.Stances、BASE.Story、BASE.Tastes、COURT.Authority、COURT.Dialogue、COURT.Edicts、LAND.Diplomacy、LAND.Disasters、LAND.Family、LAND.GodSpecials、LAND.Government、LAND.Governor、LAND.Loyalty、LAND.Market、LAND.Posts、LAND.Production、LAND.Serenity、LAND.Yields、YOG.CivBirth、YOG.DivineState、YOG.DoctrineSites、YOG.Faith、YOG.Gaze、YOG.Oracles、YOG.Religion | 3 |
| [BASE.Person](SOCIETY/人.md) | BASE.Data、BASE.Personality、BASE.Text | AGENT.Equipment、AGENT.Sequence、BASE.Bonds、BASE.CityDefense、BASE.Combat、BASE.Effects、COURT.Edicts、LAND.CityGrowth、LAND.Diplomacy、LAND.Disasters、LAND.Family、LAND.Governor、LAND.Market、LAND.Trade、LAND.Yields、OUTER.Skills、YOG.CivBirth、YOG.Gaze、YOG.Oracles、YOG.YogStart | 3 |
| [BASE.PersonaTags](SOCIETY/角色词条.md) | — | — | — |
| [BASE.Personality](SOCIETY/性格.md) | BASE.Data、BASE.Text、BASE.Util | AGENT.Exploration、AGENT.Obedience、BASE.Bonds、BASE.Combat、BASE.Network、BASE.Person、BASE.Story、BASE.Tastes、COURT.Authority、LAND.Family、LAND.Governor、LAND.Loyalty、LAND.Yields | 3 |
| [BASE.Relations](NATIONS/文明关系.md) | BASE.Network | BASE.Bonds、BASE.CityDefense、BASE.Combat、BASE.Effects、BASE.Movement、BASE.Story、BASE.Tastes、COURT.Edicts、LAND.Diplomacy、LAND.GodSpecials、LAND.Improvements、LAND.Market、LAND.Monsters、LAND.Posts、LAND.Trade、LAND.Yields、OUTER.Skills、YOG.Oracles | 1 |
| [BASE.Save](META/存档.md) | BASE.Data、BASE.Documents、BASE.Errands、BASE.Items、BASE.Network、BASE.Text、LAND.MapGen、YOG.Gaze、YOG.Oracles | — | 9 |
| [BASE.Shell](META/游戏流程.md) | — | — | — |
| [BASE.Spatial](WORLD/空间查询.md) | BASE.Data、BASE.Movement | BASE.Combat、BASE.Effects、COURT.Authority、LAND.GodSpecials、LAND.Wonders、OUTER.Skills | 2 |
| [BASE.Stances](SOCIETY/立场.md) | BASE.Bonds、BASE.Chronicle、BASE.Data、BASE.Effects、BASE.Network | AGENT.Exploration、COURT.Authority、LAND.Family、LAND.GodSpecials、LAND.Loyalty、LAND.Posts、YOG.CivBirth、YOG.DoctrineSites、YOG.Faith、YOG.Gaze、YOG.Oracles、YOG.OuterGods、YOG.YogStart | 5 |
| [BASE.Story](STORY/剧情引擎.md) | AGENT.Appeasement、AGENT.Exploration、BASE.Bonds、BASE.Chronicle、BASE.Data、BASE.Errands、BASE.Experience、BASE.Items、BASE.Network、BASE.Personality、BASE.Relations、BASE.Text、LAND.Diplomacy、LAND.Resources、YOG.Gods、YOG.Oracles、YOG.YogStart | — | 11 |
| [BASE.Tastes](SOCIETY/爱好与需求.md) | AGENT.Equipment、AGENT.Sequence、BASE.Data、BASE.Items、BASE.Kin、BASE.Network、BASE.Personality、BASE.Relations、BASE.Text、BASE.Util、LAND.Resources、LAND.Serenity、YOG.Religion | AGENT.Obedience、LAND.Diplomacy | 13 |
| [BASE.Text](WORLD/文本.md) | BASE.Data | AGENT.Appeasement、AGENT.Equipment、AGENT.Exploration、AGENT.Obedience、AGENT.Sequence、BASE.Chronicle、BASE.CityDefense、BASE.Combat、BASE.Documents、BASE.Effects、BASE.Entity、BASE.Era、BASE.Errands、BASE.Experience、BASE.Items、BASE.Movement、BASE.Network、BASE.Person、BASE.Personality、BASE.Save、BASE.Story、BASE.Tastes、BASE.Vision、COURT.Authority、COURT.Dialogue、COURT.Edicts、LAND.Adjacency、LAND.CityGrowth、LAND.Diplomacy、LAND.Disasters、LAND.Districts、LAND.Family、LAND.Government、LAND.Governor、LAND.Improvements、LAND.Landmarks、LAND.Loyalty、LAND.MapGen、LAND.Market、LAND.Monsters、LAND.Production、LAND.Progress、LAND.Resources、LAND.Serenity、LAND.Tile、LAND.Trade、LAND.Wonders、LAND.Yields、OUTER.Pantheon、OUTER.Skills、YOG.CivBirth、YOG.DoctrineSites、YOG.Faith、YOG.Oracles、YOG.OuterGods、YOG.Religion、YOG.YogStart | 1 |
| [BASE.Turn](WORLD/回合.md) | — | — | — |
| [BASE.Util](WORLD/通用组件.md) | — | BASE.Bonds、BASE.Effects、BASE.Personality、BASE.Tastes、LAND.Disasters、LAND.GodSpecials、LAND.Government、YOG.Gaze、YOG.Oracles | — |
| [BASE.Vision](NATIONS/视野与认知.md) | BASE.Data、BASE.Text、LAND.Resources | — | 3 |
| [BASE.Weights](COURT/权重与方针表.md) | BASE.Data | BASE.Combat、LAND.CityGrowth、LAND.Government、LAND.Progress、LAND.Yields | 1 |
| [BASE.World](WORLD/世界状态.md) | — | — | — |
| [COURT.Authority](COURT/王的精力与威望.md) | BASE.Bonds、BASE.Data、BASE.Effects、BASE.Errands、BASE.Kin、BASE.Network、BASE.Personality、BASE.Spatial、BASE.Stances、BASE.Text、YOG.Religion | AGENT.Exploration、AGENT.Obedience、BASE.Combat、COURT.Dialogue、COURT.Edicts、LAND.Diplomacy、LAND.Disasters、LAND.Governor、LAND.Yields、YOG.Oracles | 11 |
| [COURT.CourtDay](COURT/御前日.md) | — | — | — |
| [COURT.Dialogue](COURT/对话.md) | BASE.Data、BASE.Documents、BASE.Network、BASE.Text、COURT.Authority、COURT.Edicts | — | 3 |
| [COURT.Edicts](COURT/敕令.md) | BASE.Bonds、BASE.Chronicle、BASE.Combat、BASE.Data、BASE.Documents、BASE.Effects、BASE.Errands、BASE.Items、BASE.Network、BASE.Person、BASE.Relations、BASE.Text、COURT.Authority、LAND.Diplomacy、LAND.Disasters、LAND.Family、LAND.Government、LAND.Governor、LAND.Production、LAND.Progress、LAND.Yields、YOG.CivBirth、YOG.Oracles、YOG.Religion | COURT.Dialogue | 24 |
| [DRIVE.Commands](DRIVE/指令层.md) | — | — | — |
| [DRIVE.LLM](DRIVE/大模型.md) | — | — | — |
| [DRIVE.Observation](DRIVE/观察层.md) | — | — | — |
| [DRIVE.PlayerEvents](COURT/玩家事件.md) | — | — | — |
| [DRIVE.PlayerInput](DRIVE/玩家输入与开发命令.md) | — | — | — |
| [DRIVE.Replay](DRIVE/重放.md) | — | — | — |
| [DRIVE.RuleAI](DRIVE/规则兜底.md) | — | — | — |
| [LAND.Adjacency](ECON/区域相邻加成.md) | BASE.Data、BASE.Text、LAND.Improvements、LAND.Landmarks | — | 4 |
| [LAND.City](ECON/城市.md) | BASE.Data、LAND.Landmarks | — | 2 |
| [LAND.CityGrowth](ECON/城市成长与领土.md) | BASE.Bonds、BASE.Effects、BASE.Items、BASE.Person、BASE.Text、BASE.Weights、LAND.Districts、LAND.Governor、YOG.Reason | — | 9 |
| [LAND.Diplomacy](NATIONS/外交.md) | AGENT.Appeasement、AGENT.Equipment、BASE.Bonds、BASE.Chronicle、BASE.CityDefense、BASE.Data、BASE.Documents、BASE.Effects、BASE.Items、BASE.Kin、BASE.Movement、BASE.Network、BASE.Person、BASE.Relations、BASE.Tastes、BASE.Text、COURT.Authority、LAND.Family、LAND.Government、LAND.Governor、LAND.Progress、LAND.Resources、OUTER.Skills、YOG.Gods | BASE.Combat、BASE.Story、COURT.Edicts、LAND.Market、LAND.Trade、YOG.Oracles | 24 |
| [LAND.Disasters](WORLD/灾害.md) | BASE.Chronicle、BASE.Data、BASE.Effects、BASE.Network、BASE.Person、BASE.Text、BASE.Util、COURT.Authority、LAND.Improvements、LAND.Trade | AGENT.Exploration、BASE.Combat、COURT.Edicts、LAND.Market | 10 |
| [LAND.Districts](ECON/区域与建筑.md) | BASE.Data、BASE.Text | AGENT.Sequence、BASE.Effects、LAND.CityGrowth、LAND.GodSpecials、LAND.Government、LAND.Governor、LAND.Posts、LAND.Production、LAND.Progress、YOG.DoctrineSites | 2 |
| [LAND.Family](SOCIETY/家族.md) | BASE.Bonds、BASE.Chronicle、BASE.Data、BASE.Items、BASE.Kin、BASE.Network、BASE.Person、BASE.Personality、BASE.Stances、BASE.Text | COURT.Edicts、LAND.Diplomacy、LAND.Governor | 10 |
| [LAND.GodSpecials](ECON/神的特色.md) | BASE.CombatState、BASE.Data、BASE.Effects、BASE.Items、BASE.Network、BASE.Relations、BASE.Spatial、BASE.Stances、BASE.Util、LAND.Districts、LAND.Governor、LAND.Improvements、YOG.Gaze、YOG.Gods | YOG.Faith | 14 |
| [LAND.Government](COURT/政体.md) | BASE.Chronicle、BASE.Data、BASE.Effects、BASE.Era、BASE.Items、BASE.Network、BASE.Text、BASE.Util、BASE.Weights、LAND.Districts、LAND.Progress、YOG.Gods、YOG.Religion | AGENT.Obedience、BASE.Bonds、COURT.Edicts、LAND.Diplomacy、LAND.Governor、LAND.Loyalty、LAND.Yields | 11 |
| [LAND.Governor](COURT/王与城主.md) | BASE.Chronicle、BASE.CombatState、BASE.Data、BASE.Effects、BASE.Kin、BASE.Network、BASE.Person、BASE.Personality、BASE.Text、COURT.Authority、LAND.Districts、LAND.Family、LAND.Government、LAND.Progress、YOG.Religion | AGENT.Obedience、BASE.Bonds、BASE.CityDefense、BASE.Combat、COURT.Edicts、LAND.CityGrowth、LAND.Diplomacy、LAND.GodSpecials、LAND.Loyalty、LAND.Market、LAND.Posts、LAND.Production、LAND.Serenity、LAND.Yields、YOG.CivBirth、YOG.Faith | 13 |
| [LAND.Improvements](ECON/改良.md) | BASE.Chronicle、BASE.Data、BASE.Effects、BASE.Errands、BASE.Items、BASE.Relations、BASE.Text、LAND.Progress、LAND.Resources、YOG.Gods、YOG.Religion | BASE.Combat、LAND.Adjacency、LAND.Disasters、LAND.GodSpecials、LAND.Monsters、LAND.Serenity、LAND.Wonders、LAND.Yields、YOG.DoctrineSites | 11 |
| [LAND.Landmarks](GODS/神迹.md) | BASE.Data、BASE.Text | AGENT.Exploration、BASE.Combat、BASE.Effects、BASE.Movement、LAND.Adjacency、LAND.City、LAND.MapGen、LAND.Production、LAND.Yields | 2 |
| [LAND.Loyalty](SOCIETY/倒戈.md) | BASE.Chronicle、BASE.CityDefense、BASE.Effects、BASE.Kin、BASE.Network、BASE.Personality、BASE.Stances、BASE.Text、LAND.Government、LAND.Governor、YOG.Religion | — | 11 |
| [LAND.MapGen](WORLD/地图生成.md) | BASE.Data、BASE.Movement、BASE.Text、LAND.Landmarks、LAND.Resources、OUTER.Skills | BASE.Save | 6 |
| [LAND.Market](ECON/集市与私下买卖.md) | AGENT.Appeasement、AGENT.Equipment、BASE.Chronicle、BASE.CityDefense、BASE.Combat、BASE.Data、BASE.Items、BASE.Kin、BASE.Network、BASE.Person、BASE.Relations、BASE.Text、LAND.Diplomacy、LAND.Disasters、LAND.Governor、LAND.Resources、OUTER.Skills | — | 17 |
| [LAND.Monsters](NATIONS/怪物.md) | AGENT.Equipment、BASE.CityDefense、BASE.Combat、BASE.CombatState、BASE.Data、BASE.Items、BASE.Movement、BASE.Relations、BASE.Text、LAND.Improvements、LAND.Resources、OUTER.Skills | AGENT.Exploration、YOG.Oracles | 12 |
| [LAND.Posts](ECON/建筑岗位.md) | BASE.Data、BASE.Network、BASE.Relations、BASE.Stances、LAND.Districts、LAND.Governor | BASE.CityDefense、LAND.Production | 6 |
| [LAND.Production](ECON/生产.md) | AGENT.Equipment、AGENT.Exploration、BASE.Chronicle、BASE.Data、BASE.Effects、BASE.Items、BASE.Network、BASE.Text、LAND.Districts、LAND.Governor、LAND.Landmarks、LAND.Posts、LAND.Progress、LAND.Wonders、OUTER.Skills | COURT.Edicts、LAND.Yields | 15 |
| [LAND.Progress](GROWTH/星位图.md) | BASE.Data、BASE.Effects、BASE.Text、BASE.Weights、LAND.Districts、LAND.Resources | AGENT.Equipment、AGENT.Exploration、BASE.CityDefense、COURT.Edicts、LAND.Diplomacy、LAND.Government、LAND.Governor、LAND.Improvements、LAND.Production、LAND.Trade、LAND.Wonders、OUTER.Skills、YOG.Faith、YOG.Oracles、YOG.Religion | 6 |
| [LAND.Resources](ECON/资源.md) | BASE.Data、BASE.Text | AGENT.Equipment、AGENT.Exploration、AGENT.Obedience、BASE.Story、BASE.Tastes、BASE.Vision、LAND.Diplomacy、LAND.Improvements、LAND.MapGen、LAND.Market、LAND.Monsters、LAND.Progress、LAND.Serenity、LAND.Yields、YOG.CivBirth | 2 |
| [LAND.Serenity](ECON/民心.md) | BASE.Data、BASE.Effects、BASE.Network、BASE.Text、LAND.Governor、LAND.Improvements、LAND.Resources | BASE.Combat、BASE.Tastes、YOG.Faith、YOG.Gaze、YOG.OuterGods | 7 |
| [LAND.Tile](WORLD/地块.md) | BASE.Text | AGENT.Exploration、YOG.CivBirth、YOG.OuterGods | 1 |
| [LAND.Trade](ECON/商路.md) | BASE.Chronicle、BASE.Effects、BASE.Items、BASE.Person、BASE.Relations、BASE.Text、LAND.Diplomacy、LAND.Progress | LAND.Disasters | 8 |
| [LAND.Wonders](ECON/构筑神迹.md) | BASE.Chronicle、BASE.Data、BASE.Effects、BASE.Items、BASE.Spatial、BASE.Text、LAND.Improvements、LAND.Progress、YOG.Religion | AGENT.Sequence、LAND.Production | 8 |
| [LAND.Yields](ECON/产出.md) | BASE.Chronicle、BASE.CombatState、BASE.Data、BASE.Effects、BASE.Errands、BASE.Items、BASE.Kin、BASE.Network、BASE.Person、BASE.Personality、BASE.Relations、BASE.Text、BASE.Weights、COURT.Authority、LAND.Government、LAND.Governor、LAND.Improvements、LAND.Landmarks、LAND.Production、LAND.Resources | COURT.Edicts | 20 |
| [OUTER.Pantheon](GODS/神谱与神的内容.md) | BASE.Data、BASE.Text、YOG.Gods | OUTER.Pathways、YOG.OuterGods | 3 |
| [OUTER.Pathways](GROWTH/途径.md) | OUTER.Pantheon | AGENT.Sequence | 1 |
| [OUTER.Skills](GROWTH/术式.md) | BASE.Chronicle、BASE.CombatState、BASE.Data、BASE.Effects、BASE.Items、BASE.Person、BASE.Relations、BASE.Spatial、BASE.Text、LAND.Progress、YOG.Gods | AGENT.Equipment、AGENT.Exploration、AGENT.Sequence、BASE.Combat、LAND.Diplomacy、LAND.MapGen、LAND.Market、LAND.Monsters、LAND.Production | 11 |
| [YOG.CivBirth](GODS/文明诞生.md) | BASE.Chronicle、BASE.CombatState、BASE.Data、BASE.Items、BASE.Kin、BASE.Movement、BASE.Network、BASE.Person、BASE.Stances、BASE.Text、LAND.Governor、LAND.Resources、LAND.Tile、YOG.Divinity、YOG.Gods、YOG.OuterGods、YOG.Reason | COURT.Edicts、YOG.Faith、YOG.YogStart | 17 |
| [YOG.Clamor](GODS/响动.md) | AGENT.Sequence、YOG.OuterGods | — | 2 |
| [YOG.DivineState](GODS/神的状态.md) | BASE.Chronicle、BASE.Items、BASE.Network | — | 3 |
| [YOG.Divinity](GODS/神性流动.md) | BASE.Data | AGENT.Sequence、YOG.CivBirth、YOG.Gaze、YOG.Oracles | 1 |
| [YOG.DoctrineSites](GODS/教义场所.md) | BASE.Data、BASE.Network、BASE.Stances、BASE.Text、LAND.Districts、LAND.Improvements、YOG.Religion | — | 4 |
| [YOG.Faith](GODS/信仰与传教.md) | BASE.Bonds、BASE.Chronicle、BASE.CityDefense、BASE.Data、BASE.Effects、BASE.Errands、BASE.Movement、BASE.Network、BASE.Stances、BASE.Text、LAND.GodSpecials、LAND.Governor、LAND.Progress、LAND.Serenity、YOG.CivBirth、YOG.Religion | BASE.Combat | 15 |
| [YOG.Gaze](GODS/神注视.md) | BASE.Chronicle、BASE.Data、BASE.Effects、BASE.Kin、BASE.Network、BASE.Person、BASE.Stances、BASE.Util、LAND.Serenity、YOG.Divinity、YOG.Gods、YOG.Religion | AGENT.Exploration、BASE.Save、LAND.GodSpecials、YOG.Oracles | 11 |
| [YOG.Gods](GODS/神.md) | — | AGENT.Sequence、BASE.Combat、BASE.Items、BASE.Story、LAND.Diplomacy、LAND.GodSpecials、LAND.Government、LAND.Improvements、OUTER.Pantheon、OUTER.Skills、YOG.CivBirth、YOG.Gaze、YOG.Oracles、YOG.YogStart | — |
| [YOG.Oracles](GODS/神谕.md) | AGENT.Appeasement、AGENT.Equipment、AGENT.Sequence、BASE.Bonds、BASE.Chronicle、BASE.Combat、BASE.Data、BASE.Effects、BASE.Errands、BASE.Items、BASE.Kin、BASE.Network、BASE.Person、BASE.Relations、BASE.Stances、BASE.Text、BASE.Util、COURT.Authority、LAND.Diplomacy、LAND.Monsters、LAND.Progress、YOG.Divinity、YOG.Gaze、YOG.Gods、YOG.Reason | BASE.Save、BASE.Story、COURT.Edicts | 25 |
| [YOG.OuterGods](GODS/外神.md) | BASE.Chronicle、BASE.CombatState、BASE.Stances、BASE.Text、LAND.Serenity、LAND.Tile、OUTER.Pantheon | YOG.CivBirth、YOG.Clamor | 7 |
| [YOG.Reason](GODS/理性池.md) | — | LAND.CityGrowth、YOG.CivBirth、YOG.Oracles、YOG.YogStart | — |
| [YOG.Religion](GODS/宗教体制.md) | BASE.Data、BASE.Effects、BASE.Network、BASE.Text、LAND.Progress | BASE.Tastes、COURT.Authority、COURT.Edicts、LAND.Government、LAND.Governor、LAND.Improvements、LAND.Loyalty、LAND.Wonders、YOG.DoctrineSites、YOG.Faith、YOG.Gaze | 3 |
| [YOG.YogStart](GODS/犹格开局.md) | BASE.Chronicle、BASE.Data、BASE.Era、BASE.Items、BASE.Kin、BASE.Movement、BASE.Person、BASE.Stances、BASE.Text、YOG.CivBirth、YOG.Gods、YOG.Reason | BASE.Story | 12 |
