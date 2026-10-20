<!-- 自动生成：py -3 Scripts/devdocs.py。勿手改，改卡片后重新生成 -->

# 呈现覆盖

每个系统被哪些界面展示、用了哪些美术资产。重构 → 视觉 → UI 三个阶段之间的交接单。

| 系统 | 线 | 状态 | 重构 | 界面 | 美术 | 提示 |
| --- | --- | --- | --- | --- | --- | --- |
| [BASE.Bonds](../2-Systems/BASE/人际.md) | BASE | 部分 | 保留 | [UI.PersonPanel](UI/人物面板.md) | — |  |
| [BASE.Chronicle](../2-Systems/BASE/编年史与世界事件.md) | BASE | 在跑 | 保留 | [UI.LogPanel](UI/日志面板.md)、[UI.NoticeCard](UI/布告.md)、[UI.NotifyBar](UI/通知栏.md) | — |  |
| [BASE.CityDefense](../2-Systems/BASE/城市攻防.md) | BASE | 在跑 | 保留 | [UI.CityPanel](UI/城市面板.md) | — |  |
| [BASE.Civilization](../2-Systems/BASE/文明.md) | BASE | 在跑 | 保留 | [UI.TopBar](UI/顶栏.md) | — |  |
| [BASE.Combat](../2-Systems/BASE/战斗.md) | BASE | 在跑 | 重做 | [UI.BattleBar](UI/出手顺序条.md)、[UI.PersonPanel](UI/人物面板.md) | — |  |
| [BASE.CombatState](../2-Systems/BASE/交战状态与数值.md) | BASE | 在跑 | 保留 | [UI.BattleBar](UI/出手顺序条.md)、[UI.PersonPanel](UI/人物面板.md) | — |  |
| [BASE.Data](../2-Systems/BASE/数据与参数.md) | BASE | 在跑 | 保留 | — | — | 没有界面展示 |
| [BASE.Effects](../2-Systems/BASE/效果.md) | BASE | 在跑 | 重做 | — | — | 没有界面展示 |
| [BASE.Entity](../2-Systems/BASE/实体表.md) | BASE | 在跑 | 保留 | — | — | 没有界面展示 |
| [BASE.Era](../2-Systems/BASE/时代.md) | BASE | 部分 | 重做 | — | — |  |
| [BASE.Experience](../2-Systems/BASE/经历.md) | BASE | 在跑 | 保留 | — | — | 没有界面展示 |
| [BASE.Hex](../2-Systems/BASE/六边形网格.md) | BASE | 在跑 | 保留 | — | — | 没有界面展示 |
| [BASE.Items](../2-Systems/BASE/道具.md) | BASE | 在跑 | 保留 | — | — | 没有界面展示 |
| [BASE.Kin](../2-Systems/BASE/亲属.md) | BASE | 部分 | 保留 | [UI.PersonPanel](UI/人物面板.md) | — |  |
| [BASE.Movement](../2-Systems/BASE/移动.md) | BASE | 在跑 | 保留 | — | — | 没有界面展示 |
| [BASE.Network](../2-Systems/BASE/关系网络.md) | BASE | 部分 | 重做 | [UI.PersonPanel](UI/人物面板.md) | — |  |
| [BASE.Newspaper](../2-Systems/BASE/报纸.md) | BASE | 在跑 | 删除 | [UI.Newspaper](UI/报纸.md) | — | 系统要删，界面要连带改 |
| [BASE.Person](../2-Systems/BASE/人.md) | BASE | 在跑 | 重做 | [UI.Workshop](UI/工坊.md) | [ART.PaperDoll](Visual/角色纸娃娃.md) |  |
| [BASE.Persona](../2-Systems/BASE/人格对抗.md) | BASE | 部分 | 删除 | — | — |  |
| [BASE.Personality](../2-Systems/BASE/性格.md) | BASE | 部分 | 保留 | [UI.PersonPanel](UI/人物面板.md) | — |  |
| [BASE.Relations](../2-Systems/BASE/文明关系.md) | BASE | 在跑 | 保留 | — | — | 没有界面展示 |
| [BASE.Save](../2-Systems/BASE/存档.md) | BASE | 在跑 | 重做 | [UI.LoadPage](UI/读档页.md)、[UI.SavePage](UI/存档页.md) | — |  |
| [BASE.Shell](../2-Systems/BASE/游戏流程.md) | BASE | 在跑 | 保留 | [UI.GameOver](UI/失败画面.md)、[UI.MainMenu](UI/主菜单.md)、[UI.NewGameWizard](UI/开局向导.md)、[UI.Settings](UI/设置.md) | — |  |
| [BASE.Spatial](../2-Systems/BASE/空间查询.md) | BASE | 部分 | 保留 | — | — |  |
| [BASE.Stances](../2-Systems/BASE/立场.md) | BASE | 部分 | 保留 | [UI.PersonPanel](UI/人物面板.md) | — |  |
| [BASE.Story](../2-Systems/BASE/剧情引擎.md) | BASE | 在跑 | 重做 | [UI.LogPanel](UI/日志面板.md)、[UI.NoticeCard](UI/布告.md)、[UI.StoryView](UI/剧情界面.md) | — |  |
| [BASE.Text](../2-Systems/BASE/文本.md) | BASE | 在跑 | 保留 | — | — | 没有界面展示 |
| [BASE.Turn](../2-Systems/BASE/回合.md) | BASE | 在跑 | 保留 | [UI.TopBar](UI/顶栏.md) | — |  |
| [BASE.Util](../2-Systems/BASE/通用组件.md) | BASE | 在跑 | 保留 | — | — | 没有界面展示 |
| [BASE.Vision](../2-Systems/BASE/视野与认知.md) | BASE | 在跑 | 保留 | [UI.ViewpointBar](UI/视角条.md) | [ART.MapRenderer](Visual/地图渲染器.md) |  |
| [BASE.Weights](../2-Systems/BASE/权重与方针表.md) | BASE | 在跑 | 保留 | — | — | 没有界面展示 |
| [BASE.World](../2-Systems/BASE/世界状态.md) | BASE | 在跑 | 保留 | — | — | 没有界面展示 |
| [LAND.Adjacency](../2-Systems/LAND/区域相邻加成.md) | LAND | 在跑 | 重做 | — | — | 没有界面展示 |
| [LAND.Appeal](../2-Systems/LAND/魅力.md) | LAND | 在跑 | 删除 | — | — | 没有界面展示 |
| [LAND.City](../2-Systems/LAND/城市.md) | LAND | 在跑 | 保留 | [UI.CityPanel](UI/城市面板.md)、[UI.MapOverlay](UI/地图叠加层.md) | [ART.MapModels](Visual/地图模型.md) |  |
| [LAND.CityGrowth](../2-Systems/LAND/城市成长与领土.md) | LAND | 在跑 | 重做 | — | — | 没有界面展示 |
| [LAND.Diplomacy](../2-Systems/LAND/外交.md) | LAND | 在跑 | 重做 | [UI.DealTable](UI/谈判桌.md)、[UI.DiploPanel](UI/外交面板.md) | — |  |
| [LAND.Districts](../2-Systems/LAND/区域与建筑.md) | LAND | 在跑 | 重做 | — | [ART.MapModels](Visual/地图模型.md) | 没有界面展示 |
| [LAND.Family](../2-Systems/LAND/家族.md) | LAND | 部分 | 重做 | [UI.CityPanel](UI/城市面板.md)、[UI.PersonPanel](UI/人物面板.md) | — |  |
| [LAND.Government](../2-Systems/LAND/政体.md) | LAND | 未做 | 重做 | — | — |  |
| [LAND.Governor](../2-Systems/LAND/王与城主.md) | LAND | 在跑 | 重做 | — | — | 没有界面展示 |
| [LAND.Improvements](../2-Systems/LAND/改良.md) | LAND | 在跑 | 重做 | — | [ART.MapModels](Visual/地图模型.md) | 没有界面展示 |
| [LAND.Landmarks](../2-Systems/LAND/神迹.md) | LAND | 在跑 | 保留 | — | — | 没有界面展示 |
| [LAND.Loyalty](../2-Systems/LAND/倒戈.md) | LAND | 部分 | 保留 | [UI.CityPanel](UI/城市面板.md) | — |  |
| [LAND.MapGen](../2-Systems/LAND/地图生成.md) | LAND | 在跑 | 保留 | [UI.NewGameWizard](UI/开局向导.md) | [ART.MapRenderer](Visual/地图渲染器.md) |  |
| [LAND.Monsters](../2-Systems/LAND/怪物.md) | LAND | 在跑 | 重做 | — | — | 没有界面展示 |
| [LAND.Policy](../2-Systems/LAND/政体与政令.md) | LAND | 在跑 | 删除 | [UI.PolicyPanel](UI/政令面板.md) | — | 系统要删，界面要连带改 |
| [LAND.Posts](../2-Systems/LAND/建筑岗位.md) | LAND | 在跑 | 保留 | — | — | 没有界面展示 |
| [LAND.Production](../2-Systems/LAND/生产.md) | LAND | 在跑 | 重做 | [UI.CityPanel](UI/城市面板.md) | — |  |
| [LAND.Progress](../2-Systems/LAND/星位图.md) | LAND | 在跑 | 重做 | [UI.StarChart](UI/星位图.md) | — |  |
| [LAND.Projects](../2-Systems/LAND/区域项目.md) | LAND | 在跑 | 删除 | — | — | 没有界面展示 |
| [LAND.Resources](../2-Systems/LAND/资源.md) | LAND | 在跑 | 保留 | [UI.MapOverlay](UI/地图叠加层.md) | — |  |
| [LAND.Serenity](../2-Systems/LAND/民心.md) | LAND | 在跑 | 保留 | [UI.CityPanel](UI/城市面板.md)、[UI.PersonPanel](UI/人物面板.md) | — |  |
| [LAND.Tile](../2-Systems/LAND/地块.md) | LAND | 在跑 | 保留 | [UI.Lens](UI/透镜.md)、[UI.MapOverlay](UI/地图叠加层.md) | [ART.MapModels](Visual/地图模型.md)、[ART.MapRenderer](Visual/地图渲染器.md) |  |
| [LAND.TileActions](../2-Systems/LAND/地块动作.md) | LAND | 在跑 | 删除 | — | — | 没有界面展示 |
| [LAND.Trade](../2-Systems/LAND/商路.md) | LAND | 在跑 | 保留 | — | — | 没有界面展示 |
| [LAND.Wonders](../2-Systems/LAND/构筑神迹.md) | LAND | 在跑 | 重做 | — | [ART.MapModels](Visual/地图模型.md) | 没有界面展示 |
| [LAND.Yields](../2-Systems/LAND/产出.md) | LAND | 在跑 | 保留 | [UI.CityPanel](UI/城市面板.md)、[UI.MapOverlay](UI/地图叠加层.md) | — |  |
| [YOG.CivBirth](../2-Systems/YOG/文明诞生.md) | YOG | 在跑 | 重做 | — | — | 没有界面展示 |
| [YOG.Clamor](../2-Systems/YOG/响动.md) | YOG | 在跑 | 重做 | — | — | 没有界面展示 |
| [YOG.DivineState](../2-Systems/YOG/神的状态.md) | YOG | 在跑 | 重做 | — | — | 没有界面展示 |
| [YOG.Divinity](../2-Systems/YOG/神性流动.md) | YOG | 在跑 | 保留 | — | — | 没有界面展示 |
| [YOG.Faith](../2-Systems/YOG/信仰与传教.md) | YOG | 在跑 | 重做 | — | — | 没有界面展示 |
| [YOG.Gaze](../2-Systems/YOG/神注视.md) | YOG | 部分 | 重做 | — | — |  |
| [YOG.Gods](../2-Systems/YOG/神.md) | YOG | 在跑 | 保留 | — | — | 没有界面展示 |
| [YOG.Oracles](../2-Systems/YOG/神谕.md) | YOG | 在跑 | 重做 | [UI.OraclePanel](UI/献祭与神谕面板.md) | — |  |
| [YOG.OuterGods](../2-Systems/YOG/外神.md) | YOG | 在跑 | 重做 | — | — | 没有界面展示 |
| [YOG.Reason](../2-Systems/YOG/理性池.md) | YOG | 在跑 | 保留 | [UI.TopBar](UI/顶栏.md) | — |  |
| [YOG.Religion](../2-Systems/YOG/宗教体制.md) | YOG | 未做 | 重做 | — | — |  |
| [YOG.Wandering](../2-Systems/YOG/游荡.md) | YOG | 在跑 | 删除 | — | — | 没有界面展示 |
| [YOG.YogStart](../2-Systems/YOG/犹格开局.md) | YOG | 在跑 | 保留 | [UI.AdamChildPicker](UI/亚当之子选人卡.md)、[UI.CapitalPicker](UI/选首都.md) | — |  |
| [AGENT.Appeasement](../2-Systems/AGENT/安抚物.md) | AGENT | 在跑 | 保留 | — | — | 没有界面展示 |
| [AGENT.Decrees](../2-Systems/AGENT/神令.md) | AGENT | 在跑 | 删除 | [UI.PolicyPanel](UI/政令面板.md) | — | 系统要删，界面要连带改 |
| [AGENT.Equipment](../2-Systems/AGENT/装备与打造.md) | AGENT | 在跑 | 重做 | [UI.CraftPanel](UI/打造弹窗.md) | — |  |
| [AGENT.Exploration](../2-Systems/AGENT/探索.md) | AGENT | 未做 | 重做 | — | — |  |
| [AGENT.Obedience](../2-Systems/AGENT/听令.md) | AGENT | 在跑 | 保留 | [UI.BargainCard](UI/讨价还价卡.md) | — |  |
| [AGENT.Protagonist](../2-Systems/AGENT/主角能力.md) | AGENT | 在跑 | 保留 | — | — | 没有界面展示 |
| [AGENT.Rituals](../2-Systems/AGENT/仪式献祭.md) | AGENT | 在跑 | 重做 | [UI.OraclePanel](UI/献祭与神谕面板.md) | — |  |
| [AGENT.Sequence](../2-Systems/AGENT/序列与晋升.md) | AGENT | 在跑 | 重做 | [UI.PromotePanel](UI/晋升弹窗.md) | — |  |
| [AGENT.Treasure](../2-Systems/AGENT/挖宝.md) | AGENT | 在跑 | 删除 | — | — | 没有界面展示 |
| [AGENT.Trials](../2-Systems/AGENT/神迹闯关.md) | AGENT | 在跑 | 删除 | [UI.TrialPanel](UI/闯关弹窗.md) | — | 系统要删，界面要连带改 |
| [AGENT.Truth](../2-Systems/AGENT/真理问答.md) | AGENT | 在跑 | 删除 | — | — | 没有界面展示 |
| [OUTER.Creeds](../2-Systems/OUTER/万神殿信条.md) | OUTER | 在跑 | 删除 | [UI.PolicyPanel](UI/政令面板.md) | — | 系统要删，界面要连带改 |
| [OUTER.Pantheon](../2-Systems/OUTER/神谱与神的内容.md) | OUTER | 在跑 | 保留 | — | — | 没有界面展示 |
| [OUTER.Pathways](../2-Systems/OUTER/途径.md) | OUTER | 在跑 | 保留 | — | — | 没有界面展示 |
| [OUTER.Skills](../2-Systems/OUTER/术式.md) | OUTER | 在跑 | 重做 | [UI.PromotePanel](UI/晋升弹窗.md) | — |  |
| [DRIVE.Commands](../2-Systems/DRIVE/指令层.md) | DRIVE | 在跑 | 重做 | — | — | 没有界面展示 |
| [DRIVE.LLM](../2-Systems/DRIVE/大模型.md) | DRIVE | 在跑 | 重做 | [UI.Settings](UI/设置.md) | — |  |
| [DRIVE.Observation](../2-Systems/DRIVE/观察层.md) | DRIVE | 在跑 | 重做 | — | — | 没有界面展示 |
| [DRIVE.PlayerEvents](../2-Systems/DRIVE/玩家事件.md) | DRIVE | 在跑 | 重做 | [UI.NotifyBar](UI/通知栏.md) | — |  |
| [DRIVE.PlayerInput](../2-Systems/DRIVE/玩家输入与开发命令.md) | DRIVE | 在跑 | 保留 | — | — | 没有界面展示 |
| [DRIVE.Replay](../2-Systems/DRIVE/重放.md) | DRIVE | 在跑 | 保留 | — | — | 没有界面展示 |
| [DRIVE.RuleAI](../2-Systems/DRIVE/规则兜底.md) | DRIVE | 在跑 | 重做 | — | — | 没有界面展示 |
