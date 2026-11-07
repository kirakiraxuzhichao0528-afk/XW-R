<!-- 自动生成：py -3 Scripts/devdocs.py。勿手改，改卡片后重新生成 -->

# 骨架 × 系统卡

代码逻辑一线（骨架）与游戏逻辑一线（系统卡）的交叉（`文档框架.md` 4.9）。格子：卡头声明的读写；「旧」= 代码还在用这个骨架要替换掉的旧数 / 旧读法（准则的待改项）；「例外」= 骨架卡 `exempt` 里登记的底层，用到旧数不算违例；⚠️ = 代码与卡头不一致。

## 骨架

| 骨架 | 准则 | 状态 | 重叠的系统卡 | 声明读写的卡 | 还在用旧数的卡 | 例外 |
| --- | --- | --- | --- | --- | --- | --- |
| [案](0-Backbone/案.md) | `C0-17` | 未建 | — | 0 | 0 | — |
| [指令层](0-Backbone/指令层.md) | `C0-08` | 在跑 | DRIVE.Commands | 13 | 0 | — |
| [文书](0-Backbone/文书.md) | `C0-17` | 部分 | BASE.Documents | 8 | 0 | — |
| [效果与加成](0-Backbone/效果与加成.md) | `C0-14` | 部分 | BASE.Effects | 41 | 1 | — |
| [差事](0-Backbone/差事.md) | `C0-17` | 部分 | BASE.Errands | 12 | 7 | — |
| [世界事件](0-Backbone/世界事件.md) | `C1-14` | 部分 | BASE.Chronicle | 49 | 0 | — |
| [理性、道具与持有](0-Backbone/理性与道具.md) | `C1-06` | 在跑 | YOG.Reason、BASE.Items | 38 | 0 | — |
| [关系网络](0-Backbone/关系网络.md) | `C0-13` | 部分 | BASE.Network、BASE.Bonds、BASE.Stances | 42 | 8 | — |
| [观察层](0-Backbone/观察层.md) | `C1-05` | 在跑 | DRIVE.Observation | 4 | 0 | — |
| [序列表](0-Backbone/序列表.md) | `C1-13` | 部分 | AGENT.Sequence | 14 | 0 | — |
| [空间影响](0-Backbone/空间影响.md) | `C0-15` | 部分 | BASE.Hex | 9 | 33 | 7 |

## 交叉表

| 系统卡 | 案 | 指令层 | 文书 | 效果与加成 | 差事 | 世界事件 | 理性、道具与持有 | 关系网络 | 观察层 | 序列表 | 空间影响 |
| --- | --- | --- | --- | --- | --- | --- | --- | --- | --- | --- | --- |
| [AGENT.Appeasement](GROWTH/安抚物.md) |  |  |  |  |  |  | 读 |  |  |  |  |
| [AGENT.Equipment](GROWTH/装备与打造.md) |  |  |  | 读 |  | 写 | 读写 |  |  | 读 | 旧 |
| [AGENT.Exploration](GROWTH/探索.md) |  |  |  | 读 | 读写 | 写 | 读写 | 读写 |  |  | 旧 |
| [AGENT.Obedience](COURT/听令.md) |  |  |  |  |  | 写 | 读写 | 读写 |  |  | 旧 |
| [AGENT.Sequence](GROWTH/序列与晋升.md) |  |  |  | 读写 |  | 读写 | 读写 | 读写 |  | 本身·读 |  |
| [BASE.Bonds](SOCIETY/人际.md) |  |  |  | 读 |  | 读写 |  | 本身·读写 |  |  | 旧 |
| [BASE.Chronicle](STORY/编年史与世界事件.md) |  |  |  |  |  | 本身·读写 |  | 读 |  |  |  |
| [BASE.CityDefense](NATIONS/城市攻防.md) |  |  |  | 读写 |  | 读写 | 读写 |  |  |  | 旧 |
| [BASE.Civilization](NATIONS/文明.md) |  |  |  |  |  |  |  | 旧 |  |  |  |
| [BASE.Combat](NATIONS/战斗.md) |  |  |  | 读写 | 读写·旧 | 读写 | 读写 | 读写 |  | 读 | 读·旧 |
| [BASE.CombatState](NATIONS/交战状态与数值.md) |  |  |  |  |  |  |  |  |  | 读 |  |
| [BASE.Documents](WORLD/文书.md) |  |  | 本身·读写 |  |  |  |  | 读 |  |  |  |
| [BASE.Effects](WORLD/效果.md) |  |  |  | 本身·读写 |  |  |  | 写 |  |  | 读·旧 |
| [BASE.Entity](WORLD/实体表.md) |  |  |  |  |  |  |  |  |  | 读 |  |
| [BASE.Era](GROWTH/时代.md) |  |  |  |  |  | 读写 |  |  |  | 读 |  |
| [BASE.Errands](WORLD/差事.md) |  |  |  | 读 | 本身·读写 | 写 | 读写 | 读写 |  |  |  |
| [BASE.Experience](SOCIETY/经历.md) |  |  |  |  |  | 读 |  |  |  |  |  |
| [BASE.Hex](WORLD/六边形网格.md) |  |  |  |  |  |  |  |  |  |  | 本身·例外 |
| [BASE.Items](ECON/道具.md) |  |  |  |  |  |  | 本身 |  |  |  |  |
| [BASE.Kin](SOCIETY/亲属.md) |  |  |  |  |  | 读 |  | 读写 |  |  |  |
| [BASE.Movement](WORLD/移动.md) |  |  |  | 读 |  |  |  |  |  |  | 例外 |
| [BASE.Network](SOCIETY/关系网络.md) |  |  |  |  |  |  |  | 本身·读写 |  |  |  |
| [BASE.Person](SOCIETY/人.md) |  |  |  |  |  |  |  |  |  | 读 |  |
| [BASE.PersonaTags](SOCIETY/角色词条.md) |  |  |  | 读 |  |  |  | 读 |  |  |  |
| [BASE.Relations](NATIONS/文明关系.md) |  |  |  | 写 |  |  |  | 读写·旧 |  |  |  |
| [BASE.Save](META/存档.md) |  |  |  |  | 旧 |  |  |  |  |  |  |
| [BASE.Shell](META/游戏流程.md) |  | 写 |  |  |  | 读 |  |  |  |  |  |
| [BASE.Spatial](WORLD/空间查询.md) |  |  |  | 写 |  |  |  |  |  |  | 读写·例外 |
| [BASE.Stances](SOCIETY/立场.md) |  |  |  | 读 |  | 写 |  | 本身·读写 |  |  |  |
| [BASE.Story](STORY/剧情引擎.md) |  |  |  |  | 读 | 读写 | 写 | 读写 |  |  |  |
| [BASE.Tastes](SOCIETY/爱好与需求.md) |  |  |  |  |  | 读 | 读写 | 读写 |  |  |  |
| [BASE.Vision](NATIONS/视野与认知.md) |  |  |  |  |  |  |  |  |  |  | 例外 |
| [BASE.World](WORLD/世界状态.md) |  |  |  | 读 | 旧 | 写 | 读写 | 读 |  | 读 | 例外 |
| [COURT.Authority](COURT/王的精力与威望.md) |  | 读写 | 读 | 读 | 读写 | 读 |  | 读写 |  | 读 | 读·旧 |
| [COURT.Dialogue](COURT/对话.md) |  | 读写 | 读写 |  |  |  |  | 读写 |  |  |  |
| [COURT.Edicts](COURT/敕令.md) |  | 读写 | 写 | 读写 | 读写·旧 | 读写 | 读写 | 读写 |  |  | 旧 |
| [DRIVE.Commands](DRIVE/指令层.md) |  | 本身·读写 |  | 读 | 读·旧 | 写 | 读写 |  |  |  | 旧 |
| [DRIVE.LLM](DRIVE/大模型.md) |  | 读写 | 读写 |  |  | 读 | 读 | 读 | 读 |  |  |
| [DRIVE.Observation](DRIVE/观察层.md) |  | 读 |  | 读 |  | 读 | 读 | 旧 | 本身 |  | 旧 |
| [DRIVE.PlayerEvents](COURT/玩家事件.md) |  | 读写 | 读写 |  | 读·旧 | 读写 | 读 | 读写·旧 | 读 |  |  |
| [DRIVE.PlayerInput](DRIVE/玩家输入与开发命令.md) |  | 读写 | 读写 | 读写 | 读写 | 读 | 读写 | 读写·旧 | 读 | 读 | 读·例外 |
| [DRIVE.RuleAI](DRIVE/规则兜底.md) |  | 读写 |  | 读 | 读写·旧 | 读 | 读写 | 读写 | 读 | 读 | 读·旧 |
| [LAND.Adjacency](ECON/区域相邻加成.md) |  |  |  |  |  |  |  |  |  |  | 旧 |
| [LAND.City](ECON/城市.md) |  |  |  |  |  |  |  |  |  |  | 旧 |
| [LAND.CityGrowth](ECON/城市成长与领土.md) |  |  |  | 读 |  |  | 读写 |  |  |  | 旧 |
| [LAND.Diplomacy](NATIONS/外交.md) |  |  | 读写 | 读 |  | 读写 | 读写 | 读写·旧 |  |  | 旧 |
| [LAND.Disasters](WORLD/灾害.md) |  |  |  | 读写 |  | 写 | 读写 | 写 |  |  | 旧 |
| [LAND.Districts](ECON/区域与建筑.md) |  |  |  |  |  |  |  |  |  |  | 旧 |
| [LAND.Family](SOCIETY/家族.md) |  | 读写 |  |  |  | 读写 | 读写 | 读写 |  |  |  |
| [LAND.GodSpecials](ECON/神的特色.md) |  |  |  | 读写 |  | 读 | 写 | 读写 |  |  | 读·旧 |
| [LAND.Government](COURT/政体.md) |  |  |  | 读写 |  | 读写 | 写 | 读写 |  |  |  |
| [LAND.Governor](COURT/王与城主.md) |  |  |  | 读写 |  | 写 |  | 读写 |  |  |  |
| [LAND.Improvements](ECON/改良.md) |  |  |  | 读写 | 读写 | 读写 | 读写 |  |  |  | 旧 |
| [LAND.Landmarks](GODS/神迹.md) |  |  |  |  |  |  |  |  |  |  | 旧 |
| [LAND.Loyalty](SOCIETY/倒戈.md) |  |  |  | 读写 |  | 写 |  | 读写 |  | 读 | 旧 |
| [LAND.MapGen](WORLD/地图生成.md) |  |  |  |  |  |  |  |  |  |  | 例外 |
| [LAND.Market](ECON/集市与私下买卖.md) |  | 读写 |  |  |  | 读写 | 读写 | 读写 |  |  | 旧 |
| [LAND.Monsters](NATIONS/怪物.md) |  |  |  |  |  | 写 | 写 |  |  |  | 旧 |
| [LAND.Posts](ECON/建筑岗位.md) |  |  |  | 写 |  |  |  | 读写 |  |  |  |
| [LAND.Production](ECON/生产.md) |  |  |  | 读 |  | 写 | 读写 |  |  |  |  |
| [LAND.Progress](GROWTH/星位图.md) |  |  |  | 写 |  | 读 |  |  |  |  |  |
| [LAND.Serenity](ECON/民心.md) |  |  |  | 读·旧 |  | 写 |  | 读写 |  |  |  |
| [LAND.Trade](ECON/商路.md) |  |  |  | 读 |  | 写 | 写 |  |  |  |  |
| [LAND.Wonders](ECON/构筑神迹.md) |  |  |  | 写 |  | 写 | 写 |  |  |  | 读·旧 |
| [LAND.Yields](ECON/产出.md) |  |  |  | 读 |  | 读写 | 读写 | 读写 |  |  | 旧 |
| [OUTER.Pantheon](GODS/神谱与神的内容.md) |  |  |  | 读 |  |  |  |  |  |  |  |
| [OUTER.Skills](GROWTH/术式.md) |  |  |  | 读写 |  | 读写 | 读写 |  |  | 读 | 读·旧 |
| [YOG.CivBirth](GODS/文明诞生.md) |  |  |  |  |  | 写 | 读写 | 读写 |  |  | 旧 |
| [YOG.DivineState](GODS/神的状态.md) |  |  |  |  |  | 写 | 读写 | 写 |  |  |  |
| [YOG.Divinity](GODS/神性流动.md) |  |  |  |  |  |  | 写 |  |  |  |  |
| [YOG.DoctrineSites](GODS/教义场所.md) |  |  |  |  |  |  |  | 读写 |  |  | 旧 |
| [YOG.Faith](GODS/信仰与传教.md) |  |  |  | 读 | ⚠️读 | 写 |  | 读⚠️读写 |  |  | 旧 |
| [YOG.Gaze](GODS/神注视.md) |  |  |  | 读 |  | 读写 |  | 读写 |  |  |  |
| [YOG.Gods](GODS/神.md) |  |  |  |  |  |  |  | 旧 |  |  |  |
| [YOG.Oracles](GODS/神谕.md) |  | 写 |  | 读写 | 读写 | 读写 | 读写 | 读写 |  | 读 | 旧 |
| [YOG.OuterGods](GODS/外神.md) |  |  |  |  |  | 写 |  | 旧 |  |  | 旧 |
| [YOG.Reason](GODS/理性池.md) |  |  |  |  |  |  | 本身·写 |  |  |  |  |
| [YOG.Religion](GODS/宗教体制.md) |  |  |  | 读写 |  |  |  | 读写 |  |  |  |
| [YOG.YogStart](GODS/犹格开局.md) |  |  |  |  |  | 读写 | 写 |  |  |  | 旧 |
