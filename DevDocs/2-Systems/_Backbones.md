<!-- 自动生成：py -3 Scripts/devdocs.py。勿手改，改卡片后重新生成 -->

# 骨架 × 系统卡

代码逻辑一线（骨架）与游戏逻辑一线（系统卡）的交叉（`文档框架.md` 4.9）。格子：卡头声明的读写；「旧」= 代码还在用这个骨架要替换掉的旧数 / 旧读法（准则的待改项）；「例外」= 骨架卡 `exempt` 里登记的底层，用到旧数不算违例；⚠️ = 代码与卡头不一致。

## 骨架

| 骨架 | 准则 | 状态 | 重叠的系统卡 | 声明读写的卡 | 还在用旧数的卡 | 例外 |
| --- | --- | --- | --- | --- | --- | --- |
| [指令层](0-Backbone/指令层.md) | `C0-08` | 在跑 | DRIVE.Commands | 6 | 0 | — |
| [效果与加成](0-Backbone/效果与加成.md) | `C0-14` | 部分 | BASE.Effects | 16 | 12 | — |
| [时代表](0-Backbone/时代表.md) | `C1-15` | 部分 | BASE.Era | 19 | 0 | — |
| [世界事件](0-Backbone/世界事件.md) | `C1-14` | 部分 | BASE.Chronicle | 36 | 3 | — |
| [理性与道具](0-Backbone/理性与道具.md) | `C1-06` | 在跑 | YOG.Reason、BASE.Items | 19 | 0 | — |
| [关系网络](0-Backbone/关系网络.md) | `C0-13` | 部分 | BASE.Network、BASE.Bonds、BASE.Stances | 21 | 6 | — |
| [观察层](0-Backbone/观察层.md) | `C1-05` | 在跑 | DRIVE.Observation | 4 | 0 | — |
| [序列表](0-Backbone/序列表.md) | `C1-13` | 部分 | AGENT.Sequence | 11 | 3 | — |
| [空间影响](0-Backbone/空间影响.md) | `C0-15` | 部分 | BASE.Hex | 6 | 35 | 7 |

## 交叉表

| 系统卡 | 指令层 | 效果与加成 | 时代表 | 世界事件 | 理性与道具 | 关系网络 | 观察层 | 序列表 | 空间影响 |
| --- | --- | --- | --- | --- | --- | --- | --- | --- | --- |
| [AGENT.Appeasement](AGENT/安抚物.md) |  |  | 读 |  | 读 |  |  |  |  |
| [AGENT.Equipment](AGENT/装备与打造.md) |  | 读 |  | 写 | 读写 |  |  | 读 | 旧 |
| [AGENT.Obedience](AGENT/听令.md) |  |  |  |  |  | 读写 |  |  | 旧 |
| [AGENT.Protagonist](AGENT/主角能力.md) |  |  |  | 写 |  |  |  |  | 旧 |
| [AGENT.Rituals](AGENT/仪式献祭.md) |  |  |  | 旧 | 读写 |  |  |  | 旧 |
| [AGENT.Sequence](AGENT/序列与晋升.md) |  |  |  | 读写 | 读写 | 读写 |  | 本身·读 |  |
| [AGENT.Treasure](AGENT/挖宝.md) |  |  | 读 | 写 | 读写 |  |  |  | 旧 |
| [AGENT.Trials](AGENT/神迹闯关.md) |  |  | 读 | 写 | 读写 |  |  |  | 旧 |
| [AGENT.Truth](AGENT/真理问答.md) |  |  | 读 |  |  |  |  |  | 旧 |
| [BASE.Bonds](BASE/人际.md) |  |  |  | 读 |  | 本身·读写 |  |  | 旧 |
| [BASE.Chronicle](BASE/编年史与世界事件.md) |  |  |  | 本身·读写·旧 |  | 读 |  |  |  |
| [BASE.CityDefense](BASE/城市攻防.md) |  | 读写·旧 | 读 | 写 | 读写 |  |  |  | 旧 |
| [BASE.Combat](BASE/战斗.md) |  | 读写·旧 |  | 写·旧 | 读写 |  |  | 读 | 读·旧 |
| [BASE.CombatState](BASE/交战状态与数值.md) |  |  |  |  |  |  |  | 读 |  |
| [BASE.Data](BASE/数据与参数.md) |  |  |  |  |  | 旧 |  | 旧 |  |
| [BASE.Effects](BASE/效果.md) |  | 本身·读写 | 读 |  |  |  |  |  | 读·旧 |
| [BASE.Entity](BASE/实体表.md) |  |  |  |  |  |  |  | 读 |  |
| [BASE.Era](BASE/时代.md) |  |  | 本身·读写 | 读写 |  |  |  |  |  |
| [BASE.Hex](BASE/六边形网格.md) |  |  |  |  |  |  |  |  | 本身·例外 |
| [BASE.Items](BASE/道具.md) |  |  |  |  | 本身 |  |  |  |  |
| [BASE.Kin](BASE/亲属.md) |  |  |  | 读 |  | 读写 |  |  |  |
| [BASE.Movement](BASE/移动.md) |  |  |  |  |  |  |  |  | 例外 |
| [BASE.Network](BASE/关系网络.md) |  |  |  |  |  | 本身·读写 |  |  |  |
| [BASE.Newspaper](BASE/报纸.md) |  |  |  | 读 |  |  |  |  |  |
| [BASE.Person](BASE/人.md) |  |  |  |  |  | 旧 |  | 读 |  |
| [BASE.Relations](BASE/文明关系.md) |  | 写 |  |  |  | 读写 |  |  |  |
| [BASE.Shell](BASE/游戏流程.md) | 写 |  |  | 读 |  |  |  |  |  |
| [BASE.Spatial](BASE/空间查询.md) |  | 写 |  |  |  |  |  |  | 读写·例外 |
| [BASE.Stances](BASE/立场.md) |  |  |  | 写 |  | 本身·读写 |  |  |  |
| [BASE.Story](BASE/剧情引擎.md) |  |  |  | 读 | 写 |  |  |  |  |
| [BASE.Vision](BASE/视野与认知.md) |  |  |  |  |  |  |  |  | 例外 |
| [BASE.World](BASE/世界状态.md) |  | 读·旧 | 读 | 写 | 写 | 读 |  | 读 | 例外 |
| [DRIVE.Commands](DRIVE/指令层.md) | 本身 |  |  | 写 |  |  |  |  | 旧 |
| [DRIVE.LLM](DRIVE/大模型.md) | 读 |  |  | 读 |  |  | 读 |  | 旧 |
| [DRIVE.Observation](DRIVE/观察层.md) | 读 | 旧 | 读 | 读 | 读 |  | 本身 |  | 旧 |
| [DRIVE.PlayerEvents](DRIVE/玩家事件.md) |  |  |  |  |  |  | 读 |  | 旧 |
| [DRIVE.PlayerInput](DRIVE/玩家输入与开发命令.md) | 读写 | 读写 | 写 | 读 | 读写 | 读写 | 读 | 读 | 读·例外 |
| [DRIVE.RuleAI](DRIVE/规则兜底.md) | 读写 |  | 读 |  | 读 | 旧 | 读 | 读·旧 | 读·旧 |
| [LAND.Adjacency](LAND/区域相邻加成.md) |  |  |  |  |  |  |  |  | 旧 |
| [LAND.Appeal](LAND/魅力.md) |  |  |  |  |  |  |  |  | 旧 |
| [LAND.City](LAND/城市.md) |  |  |  |  |  |  |  |  | 旧 |
| [LAND.CityGrowth](LAND/城市成长与领土.md) |  | 旧 |  |  | 写 |  |  |  | 旧 |
| [LAND.Diplomacy](LAND/外交.md) |  |  |  | 读写 | 读写 | 读写 |  |  | 旧 |
| [LAND.Districts](LAND/区域与建筑.md) |  |  |  |  |  |  |  |  | 旧 |
| [LAND.Family](LAND/家族.md) | 读写 |  |  | 读写 |  | 读写 |  |  |  |
| [LAND.Government](LAND/政体.md) |  |  | 读 |  |  | 读写 |  |  |  |
| [LAND.Governor](LAND/王与城主.md) |  |  |  | 写 |  | 读写 |  |  |  |
| [LAND.Improvements](LAND/改良.md) |  | 写·旧 |  |  |  |  |  |  |  |
| [LAND.Landmarks](LAND/神迹.md) |  |  |  |  |  |  |  |  | 旧 |
| [LAND.Loyalty](LAND/倒戈.md) |  | 读写·旧 | 读 | 写 |  | 读写 |  | 读 | 旧 |
| [LAND.MapGen](LAND/地图生成.md) |  |  |  |  |  |  |  |  | 例外 |
| [LAND.Monsters](LAND/怪物.md) |  |  | 读 | 写 |  |  |  |  | 旧 |
| [LAND.Posts](LAND/建筑岗位.md) |  | 写 |  |  |  | 读写 |  |  |  |
| [LAND.Production](LAND/生产.md) |  | 旧 |  |  |  |  |  |  |  |
| [LAND.Projects](LAND/区域项目.md) |  |  |  | 写 |  |  |  |  |  |
| [LAND.Serenity](LAND/民心.md) |  | 读·旧 |  | 写 |  | 读写 |  |  |  |
| [LAND.TileActions](LAND/地块动作.md) |  |  | 读 |  |  |  |  |  |  |
| [LAND.Trade](LAND/商路.md) |  | 读·旧 |  | 写 |  |  |  |  |  |
| [LAND.Wonders](LAND/构筑神迹.md) |  |  |  | 写 |  |  |  |  | 旧 |
| [LAND.Yields](LAND/产出.md) |  |  |  |  |  |  |  |  | 旧 |
| [OUTER.Creeds](OUTER/万神殿信条.md) |  | 旧 |  |  |  |  |  |  |  |
| [OUTER.Pantheon](OUTER/神谱与神的内容.md) |  | 读 |  |  |  |  |  |  |  |
| [OUTER.Skills](OUTER/术式.md) |  | 读写 | 读 | 读写 |  |  |  | 读 | 读·旧 |
| [YOG.CivBirth](YOG/文明诞生.md) |  |  |  | 写 | 写 | 读 |  |  | 旧 |
| [YOG.DivineState](YOG/神的状态.md) |  |  |  |  | 读写 |  |  |  |  |
| [YOG.Divinity](YOG/神性流动.md) |  |  |  |  |  |  |  |  | 旧 |
| [YOG.Faith](YOG/信仰与传教.md) |  | 旧 |  | 写 |  | 旧 |  | 旧 | 旧 |
| [YOG.Gaze](YOG/神注视.md) |  | 读 |  | 读写 |  | 读写 |  |  |  |
| [YOG.Gods](YOG/神.md) |  |  |  |  |  | 旧 |  |  |  |
| [YOG.Oracles](YOG/神谕.md) |  |  | 读 | 写 |  |  |  |  | 旧 |
| [YOG.OuterGods](YOG/外神.md) |  |  | 读 | 写 |  | 旧 |  |  | 旧 |
| [YOG.Reason](YOG/理性池.md) |  |  |  |  | 本身·写 |  |  |  |  |
| [YOG.Religion](YOG/宗教体制.md) |  |  |  |  |  | 读写 |  |  |  |
| [YOG.Wandering](YOG/游荡.md) |  |  |  |  |  | 读 |  |  | 旧 |
| [YOG.YogStart](YOG/犹格开局.md) |  |  | 读 | 读写 | 写 |  |  |  | 旧 |
