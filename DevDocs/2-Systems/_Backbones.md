<!-- 自动生成：py -3 Scripts/devdocs.py。勿手改，改卡片后重新生成 -->

# 骨架 × 系统卡

代码逻辑一线（骨架）与游戏逻辑一线（系统卡）的交叉（`文档框架.md` 4.9）。格子：卡头声明的读写；「旧」= 代码还在用这个骨架要替换掉的旧数 / 旧读法（准则的待改项）；「例外」= 骨架卡 `exempt` 里登记的底层，用到旧数不算违例；⚠️ = 代码与卡头不一致。

## 骨架

| 骨架 | 准则 | 状态 | 重叠的系统卡 | 声明读写的卡 | 还在用旧数的卡 | 例外 |
| --- | --- | --- | --- | --- | --- | --- |
| [序列与晋升](GROWTH/序列与晋升.md)（工具） | `C1-13` | 部分 | — | 13 | 0 | — |
| [编年史与世界事件](STORY/编年史与世界事件.md) | `C1-14` | 在跑 | — | 44 | 0 | — |
| [文书与案](WORLD/文书与案.md) | `C0-17` | 部分 | — | 7 | 0 | — |
| [效果](WORLD/效果.md) | `C0-14` | 在跑 | — | 38 | 0 | — |
| [差事](WORLD/差事.md) | `C0-17` | 部分 | — | 15 | 9 | — |
| [关系网络](SOCIETY/关系网络.md) | `C0-13` | 部分 | — | 39 | 7 | — |
| [空间查询](WORLD/空间查询.md)（工具） | `C0-15` | 部分 | — | 9 | 28 | 7 |
| [指令与观察](DRIVE/指令与观察.md) | `C0-08、C1-05` | 在跑 | — | 11 | 0 | — |
| [账](WORLD/账.md) | `C1-06` | 在跑 | — | 36 | 0 | — |

## 交叉表

| 系统卡 | 序列与晋升 | 编年史与世界事件 | 文书与案 | 效果 | 差事 | 关系网络 | 空间查询 | 指令与观察 | 账 |
| --- | --- | --- | --- | --- | --- | --- | --- | --- | --- |
| [AGENT.Appeasement](GROWTH/安抚物与装备.md) | 读 | 写 |  | 读 |  |  | 旧 |  | 读写 |
| [AGENT.Exploration](GROWTH/探索.md) |  | 写 |  | 读 | 读写 | 读写 | 旧 |  | 读写 |
| [AGENT.Obedience](COURT/听令.md) |  | 写 |  |  |  | 读写 | 旧 |  | 读写 |
| [AGENT.Sequence](GROWTH/序列与晋升.md) | 本身·⚠️读 | 读写 |  | 读写 |  | 读写 |  |  | 读写 |
| [BASE.Bonds](SOCIETY/关系规则.md) |  | 读写 |  | 读 | 读 | 读写 | 旧 |  |  |
| [BASE.Chronicle](STORY/编年史与世界事件.md) |  | 本身·⚠️读写 |  |  |  | 读 |  |  |  |
| [BASE.CityDefense](NATIONS/城市攻防.md) |  | 读写 |  | 读写 |  |  | 旧 |  | 读写 |
| [BASE.Combat](NATIONS/战斗.md) | 读 | 读写 |  | 读写 | 读写·旧 | 读写 | 读·旧 |  | 读写 |
| [BASE.CombatState](NATIONS/敌我与交战.md) | 读 |  |  | 写 |  | 读写·旧 |  |  |  |
| [BASE.Documents](WORLD/文书与案.md) |  |  | 本身 |  |  | 读 |  |  |  |
| [BASE.Effects](WORLD/效果.md) |  |  |  | 本身·⚠️读写 |  | 写 | 读·旧 |  |  |
| [BASE.Entity](WORLD/实体表.md) | 读 |  |  |  |  | 旧 |  |  |  |
| [BASE.Errands](WORLD/差事.md) |  | 写 |  | 读 | 本身·⚠️读 | 读写 |  |  | 读写 |
| [BASE.Experience](SOCIETY/经历.md) |  | 读 |  |  |  | 读写 |  |  |  |
| [BASE.Movement](WORLD/移动.md) |  |  |  | 读 |  |  | 例外 |  |  |
| [BASE.Network](SOCIETY/关系网络.md) |  |  |  |  |  | 本身·⚠️读写 |  |  |  |
| [BASE.Person](SOCIETY/人.md) | 读 |  |  |  |  |  |  |  |  |
| [BASE.PersonaTags](SOCIETY/角色词条.md) |  |  |  | 读写 |  | 读 |  |  | 读 |
| [BASE.Save](META/存档.md) |  |  |  |  | 旧 |  |  |  |  |
| [BASE.Shell](META/游戏流程.md) |  | 读 |  |  |  |  |  | 写 |  |
| [BASE.Spatial](WORLD/空间查询.md) |  |  |  | 写 |  |  | 本身·例外 |  |  |
| [BASE.Story](STORY/剧情引擎.md) |  | 读写 |  |  | 读 | 读写 |  |  | 写 |
| [BASE.Tastes](SOCIETY/爱好与需求.md) |  | 读 |  |  |  | 读写 |  |  | 读写 |
| [BASE.Vision](NATIONS/视野与认知.md) |  |  |  |  |  |  | 例外 |  |  |
| [BASE.World](WORLD/世界与回合.md) | 读 | 写 |  | 读 | 旧 | 读 | 例外 |  | 读写 |
| [COURT.Authority](COURT/王的威望与权能.md) | 读 | 读写 | 读 | 读 | 读写 | 读写 | 读·旧 | 读写 | 读写 |
| [COURT.CourtDay](COURT/御前日与召见.md) |  |  | 读写 |  |  | 读写 |  | 读写 |  |
| [COURT.Edicts](COURT/敕令.md) |  | 读写 | 写 | 读写 | 读写·旧 | 读写 | 旧 | 读写 | 读写 |
| [DRIVE.Commands](DRIVE/指令与观察.md) |  | 读写 |  | 读 | 读·旧 | 旧 | 旧 | 本身·⚠️读写 | 读写 |
| [DRIVE.CourtAI](DRIVE/别国朝廷AI.md) | 读 | 读 |  | 读 | 读写 | 读写 | 读·旧 | 读写 | 读写 |
| [DRIVE.LLM](DRIVE/大模型.md) |  | 读 | 读写 |  |  | 读 |  | 读写 | 读 |
| [DRIVE.PlayerEvents](COURT/呈报.md) |  | 读写 | 读写 |  | 读·旧 | 读写·旧 |  | 读写 | 读 |
| [DRIVE.PlayerInput](DRIVE/开发与长跑工具.md) | 读 | 读 | 读写 | 读写 | 读写 | 读写·旧 | 读·例外 | 读写 | 读写 |
| [DRIVE.RuleAI](DRIVE/规则AI.md) | 读 | 读 |  | 读 | 读写·旧 | 读写 | 读·旧 | 读写 | 读写 |
| [LAND.City](ECON/城市.md) |  | 写 |  | 读 | 读写·旧 | 读写 | 旧 |  | 读写 |
| [LAND.Diplomacy](NATIONS/外交.md) |  | 读写 | 读写 | 读 | 旧 | 读写·旧 | 旧 |  | 读写 |
| [LAND.Disasters](WORLD/灾害.md) |  | 写 |  | 读写 |  | 写 | 旧 |  | 读写 |
| [LAND.Districts](ECON/建筑.md) |  | 读 |  | 读写 |  | 读写 | 读·旧 |  | 写 |
| [LAND.Family](SOCIETY/情爱与家族.md) |  | 读写 |  |  |  | 读写 |  | 读写 | 读写 |
| [LAND.Finance](ECON/财政.md) |  | 读写 |  | 读 |  | 读写 | 旧 |  | 读写 |
| [LAND.Government](COURT/制度.md) |  | 读写 |  | 读写 |  | 读写 |  |  | 写 |
| [LAND.Governor](COURT/官爵与朋党.md) |  | 写 |  | 读写 |  | 读写 |  |  |  |
| [LAND.Improvements](ECON/改良.md) |  | 读写 |  | 读写 | 读写 |  | 旧 |  | 读写 |
| [LAND.Landmarks](GROWTH/神迹.md) |  |  |  |  |  |  | 旧 |  |  |
| [LAND.Loyalty](SOCIETY/倒戈.md) | 读 | 写 |  | 读写 |  | 读写 | 旧 |  |  |
| [LAND.MapGen](WORLD/地图生成.md) |  |  |  |  |  |  | 例外 |  |  |
| [LAND.Monsters](NATIONS/怪物.md) |  | 写 |  |  |  |  | 旧 |  | 写 |
| [LAND.Production](ECON/生产.md) |  | 写 |  | 读 |  |  |  |  | 读写 |
| [LAND.Progress](GROWTH/星位图.md) |  | 读 |  | 写 |  |  |  |  |  |
| [LAND.Resources](ECON/资源.md) |  |  |  | 读写 |  |  |  |  |  |
| [LAND.Tile](WORLD/地图.md) |  |  |  |  |  |  | 例外 |  |  |
| [LAND.Trade](ECON/商路与集市.md) |  | 读写 |  | 读 | 读写 | 读写 | 旧 | 读写 | 读写 |
| [LAND.Wonders](ECON/构筑神迹.md) |  | 写 |  | 写 |  |  | 读·旧 |  | 写 |
| [LAND.Yields](ECON/产出.md) |  | 读写 |  | 读 |  | 读写 | 旧 |  | 读写 |
| [OUTER.Skills](GROWTH/术式.md) | 读 | 读写 |  | 读写 |  |  | 读·旧 |  | 读写 |
| [YOG.CivBirth](GODS/开局与建国.md) | 读 | 读写 |  |  |  | 读写 | 旧 |  | 读写 |
| [YOG.Faith](GODS/信仰.md) |  | 写 |  | 读写 | 读 | 读写 | 旧 |  |  |
| [YOG.Gaze](GODS/神注视.md) |  | 读写 |  | 读 |  | 读写 |  |  |  |
| [YOG.Gods](GODS/神.md) |  | 写 |  | 读写 |  | 写·旧 |  |  | 读写 |
| [YOG.Oracles](GODS/神谕.md) |  | 写 |  | 写 |  | 读写 | 旧 |  | 读写 |
| [YOG.OuterGods](GODS/外神.md) |  | 写 |  |  |  |  |  |  |  |
| [YOG.Reason](WORLD/账.md) |  |  |  |  |  |  |  |  | 本身·⚠️写 |
