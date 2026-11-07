<!-- 自动生成：py -3 Scripts/devdocs.py。勿手改，改卡片后重新生成 -->

# 呈现覆盖

每个系统被哪些界面展示、用了哪些美术资产。重构 → 视觉 → UI 三个阶段之间的交接单。

| 系统 | 线 | 状态 | 重构 | 界面 | 美术 | 提示 |
| --- | --- | --- | --- | --- | --- | --- |
| [AGENT.Obedience](../2-Systems/COURT/听令.md) | COURT | 在跑 | 重做 | [UI.BargainCard](UI/讨价还价卡.md)、[UI.Market](UI/集市.md) | — |  |
| [BASE.Weights](../2-Systems/COURT/权重与方针表.md) | COURT | 在跑 | 保留 | — | — | 没有界面展示 |
| [COURT.Authority](../2-Systems/COURT/王的精力与威望.md) | COURT | 部分 | 重做 | [UI.GameUI](UI/局内界面.md)、[UI.MapOverlay](UI/地图叠加层.md)、[UI.OraclePanel](UI/献祭与神谕面板.md)、[UI.TopBar](UI/顶栏.md)、[UI.WebLayer](UI/网页界面层.md) | — |  |
| [COURT.CourtDay](../2-Systems/COURT/御前日.md) | COURT | 部分 | 重做 | — | — |  |
| [COURT.Dialogue](../2-Systems/COURT/对话.md) | COURT | 部分 | 重做 | [UI.Dialogue](UI/召见对话框.md) | — |  |
| [COURT.Edicts](../2-Systems/COURT/敕令.md) | COURT | 部分 | 重做 | [UI.TopBar](UI/顶栏.md) | — |  |
| [DRIVE.PlayerEvents](../2-Systems/COURT/玩家事件.md) | COURT | 部分 | 重做 | [UI.GameUI](UI/局内界面.md)、[UI.NotifyBar](UI/通知栏.md)、[UI.WebLayer](UI/网页界面层.md) | — |  |
| [LAND.Government](../2-Systems/COURT/政体.md) | COURT | 部分 | 重做 | [UI.PolicyPanel](UI/政令面板.md) | — |  |
| [LAND.Governor](../2-Systems/COURT/王与城主.md) | COURT | 在跑 | 重做 | — | — | 没有界面展示 |
| [BASE.Chronicle](../2-Systems/STORY/编年史与世界事件.md) | STORY | 在跑 | 保留 | [UI.LogPanel](UI/日志面板.md)、[UI.NoticeCard](UI/布告.md)、[UI.NotifyBar](UI/通知栏.md)、[UI.PersonPanel](UI/人物面板.md) | — |  |
| [BASE.Story](../2-Systems/STORY/剧情引擎.md) | STORY | 部分 | 重做 | [UI.GameOver](UI/失败画面.md)、[UI.LogPanel](UI/日志面板.md)、[UI.NoticeCard](UI/布告.md)、[UI.StoryView](UI/剧情界面.md) | — |  |
| [BASE.Items](../2-Systems/ECON/道具.md) | ECON | 在跑 | 保留 | — | — | 没有界面展示 |
| [LAND.Adjacency](../2-Systems/ECON/区域相邻加成.md) | ECON | 在跑 | 重做 | — | — | 没有界面展示 |
| [LAND.City](../2-Systems/ECON/城市.md) | ECON | 在跑 | 重做 | [UI.CityPanel](UI/城市面板.md)、[UI.MapOverlay](UI/地图叠加层.md)、[UI.Market](UI/集市.md) | [ART.MapModels](Visual/地图模型.md) |  |
| [LAND.CityGrowth](../2-Systems/ECON/城市成长与领土.md) | ECON | 在跑 | 重做 | — | — | 没有界面展示 |
| [LAND.Districts](../2-Systems/ECON/区域与建筑.md) | ECON | 在跑 | 重做 | [UI.NotifyBar](UI/通知栏.md) | [ART.MapModels](Visual/地图模型.md) |  |
| [LAND.GodSpecials](../2-Systems/ECON/神的特色.md) | ECON | 在跑 | 删除 | — | — | 没有界面展示 |
| [LAND.Improvements](../2-Systems/ECON/改良.md) | ECON | 在跑 | 重做 | — | [ART.MapModels](Visual/地图模型.md) | 没有界面展示 |
| [LAND.Market](../2-Systems/ECON/集市与私下买卖.md) | ECON | 在跑 | 重做 | [UI.Market](UI/集市.md) | — |  |
| [LAND.Posts](../2-Systems/ECON/建筑岗位.md) | ECON | 在跑 | 重做 | — | — | 没有界面展示 |
| [LAND.Production](../2-Systems/ECON/生产.md) | ECON | 在跑 | 重做 | [UI.CityPanel](UI/城市面板.md) | — |  |
| [LAND.Resources](../2-Systems/ECON/资源.md) | ECON | 在跑 | 保留 | [UI.MapOverlay](UI/地图叠加层.md) | — |  |
| [LAND.Serenity](../2-Systems/ECON/民心.md) | ECON | 在跑 | 保留 | [UI.CityPanel](UI/城市面板.md)、[UI.PersonPanel](UI/人物面板.md) | — |  |
| [LAND.Trade](../2-Systems/ECON/商路.md) | ECON | 在跑 | 重做 | — | — | 没有界面展示 |
| [LAND.Wonders](../2-Systems/ECON/构筑神迹.md) | ECON | 在跑 | 重做 | — | [ART.MapModels](Visual/地图模型.md) | 没有界面展示 |
| [LAND.Yields](../2-Systems/ECON/产出.md) | ECON | 在跑 | 重做 | [UI.CityPanel](UI/城市面板.md)、[UI.MapOverlay](UI/地图叠加层.md) | — |  |
| [AGENT.Appeasement](../2-Systems/GROWTH/安抚物.md) | GROWTH | 在跑 | 保留 | — | — | 没有界面展示 |
| [AGENT.Equipment](../2-Systems/GROWTH/装备与打造.md) | GROWTH | 在跑 | 保留 | [UI.CraftPanel](UI/打造弹窗.md) | — |  |
| [AGENT.Exploration](../2-Systems/GROWTH/探索.md) | GROWTH | 在跑 | 重做 | [UI.MapOverlay](UI/地图叠加层.md)、[UI.RewardShatter](UI/碎瓶结算.md)、[UI.TrialPanel](UI/闯关弹窗.md) | — |  |
| [AGENT.Sequence](../2-Systems/GROWTH/序列与晋升.md) | GROWTH | 在跑 | 重做 | [UI.PromotePanel](UI/晋升弹窗.md) | — |  |
| [BASE.Era](../2-Systems/GROWTH/时代.md) | GROWTH | 部分 | 重做 | [UI.NoticeCard](UI/布告.md)、[UI.TopBar](UI/顶栏.md) | — |  |
| [LAND.Progress](../2-Systems/GROWTH/星位图.md) | GROWTH | 在跑 | 重做 | [UI.StarChart](UI/星位图.md) | — |  |
| [OUTER.Pathways](../2-Systems/GROWTH/途径.md) | GROWTH | 在跑 | 重做 | — | — | 没有界面展示 |
| [OUTER.Skills](../2-Systems/GROWTH/术式.md) | GROWTH | 在跑 | 保留 | [UI.PromotePanel](UI/晋升弹窗.md) | — |  |
| [BASE.Bonds](../2-Systems/SOCIETY/人际.md) | SOCIETY | 部分 | 重做 | [UI.PersonPanel](UI/人物面板.md) | — |  |
| [BASE.Experience](../2-Systems/SOCIETY/经历.md) | SOCIETY | 在跑 | 重做 | [UI.PersonPanel](UI/人物面板.md) | — |  |
| [BASE.Kin](../2-Systems/SOCIETY/亲属.md) | SOCIETY | 部分 | 保留 | [UI.PersonPanel](UI/人物面板.md) | — |  |
| [BASE.Network](../2-Systems/SOCIETY/关系网络.md) | SOCIETY | 部分 | 重做 | [UI.PersonPanel](UI/人物面板.md) | — |  |
| [BASE.Person](../2-Systems/SOCIETY/人.md) | SOCIETY | 在跑 | 重做 | [UI.Workshop](UI/工坊.md) | [ART.PaperDoll](Visual/角色纸娃娃.md) |  |
| [BASE.PersonaTags](../2-Systems/SOCIETY/角色词条.md) | SOCIETY | 未做 | 重做 | — | — |  |
| [BASE.Personality](../2-Systems/SOCIETY/性格.md) | SOCIETY | 部分 | 重做 | [UI.PersonPanel](UI/人物面板.md) | — |  |
| [BASE.Stances](../2-Systems/SOCIETY/立场.md) | SOCIETY | 部分 | 保留 | [UI.PersonPanel](UI/人物面板.md) | — |  |
| [BASE.Tastes](../2-Systems/SOCIETY/爱好与需求.md) | SOCIETY | 部分 | 保留 | — | — |  |
| [LAND.Family](../2-Systems/SOCIETY/家族.md) | SOCIETY | 部分 | 重做 | [UI.CityPanel](UI/城市面板.md)、[UI.PersonPanel](UI/人物面板.md) | — |  |
| [LAND.Loyalty](../2-Systems/SOCIETY/倒戈.md) | SOCIETY | 部分 | 保留 | [UI.CityPanel](UI/城市面板.md) | — |  |
| [BASE.CityDefense](../2-Systems/NATIONS/城市攻防.md) | NATIONS | 在跑 | 保留 | [UI.CityPanel](UI/城市面板.md)、[UI.SackChoice](UI/城破处置.md) | — |  |
| [BASE.Civilization](../2-Systems/NATIONS/文明.md) | NATIONS | 在跑 | 保留 | [UI.TopBar](UI/顶栏.md) | — |  |
| [BASE.Combat](../2-Systems/NATIONS/战斗.md) | NATIONS | 在跑 | 重做 | [UI.BattleBar](UI/出手顺序条.md)、[UI.PersonPanel](UI/人物面板.md) | — |  |
| [BASE.CombatState](../2-Systems/NATIONS/交战状态与数值.md) | NATIONS | 在跑 | 保留 | [UI.BattleBar](UI/出手顺序条.md)、[UI.PersonPanel](UI/人物面板.md) | — |  |
| [BASE.Relations](../2-Systems/NATIONS/文明关系.md) | NATIONS | 在跑 | 保留 | — | — | 没有界面展示 |
| [BASE.Vision](../2-Systems/NATIONS/视野与认知.md) | NATIONS | 在跑 | 重做 | — | [ART.MapRenderer](Visual/地图渲染器.md) | 没有界面展示 |
| [LAND.Diplomacy](../2-Systems/NATIONS/外交.md) | NATIONS | 在跑 | 重做 | [UI.DealTable](UI/谈判桌.md)、[UI.DiploPanel](UI/外交面板.md) | — |  |
| [LAND.Monsters](../2-Systems/NATIONS/怪物.md) | NATIONS | 在跑 | 保留 | — | — | 没有界面展示 |
| [LAND.Landmarks](../2-Systems/GODS/神迹.md) | GODS | 在跑 | 保留 | — | — | 没有界面展示 |
| [OUTER.Pantheon](../2-Systems/GODS/神谱与神的内容.md) | GODS | 在跑 | 重做 | — | — | 没有界面展示 |
| [YOG.CivBirth](../2-Systems/GODS/文明诞生.md) | GODS | 在跑 | 重做 | — | — | 没有界面展示 |
| [YOG.Clamor](../2-Systems/GODS/响动.md) | GODS | 在跑 | 重做 | — | — | 没有界面展示 |
| [YOG.DivineState](../2-Systems/GODS/神的状态.md) | GODS | 在跑 | 保留 | — | — | 没有界面展示 |
| [YOG.Divinity](../2-Systems/GODS/神性流动.md) | GODS | 在跑 | 保留 | — | — | 没有界面展示 |
| [YOG.DoctrineSites](../2-Systems/GODS/教义场所.md) | GODS | 在跑 | 保留 | — | — | 没有界面展示 |
| [YOG.Faith](../2-Systems/GODS/信仰与传教.md) | GODS | 在跑 | 保留 | — | — | 没有界面展示 |
| [YOG.Gaze](../2-Systems/GODS/神注视.md) | GODS | 部分 | 重做 | — | — |  |
| [YOG.Gods](../2-Systems/GODS/神.md) | GODS | 在跑 | 保留 | — | — | 没有界面展示 |
| [YOG.Oracles](../2-Systems/GODS/神谕.md) | GODS | 在跑 | 重做 | [UI.OraclePanel](UI/献祭与神谕面板.md)、[UI.RewardShatter](UI/碎瓶结算.md) | — |  |
| [YOG.OuterGods](../2-Systems/GODS/外神.md) | GODS | 在跑 | 重做 | — | [ART.MapRenderer](Visual/地图渲染器.md) | 没有界面展示 |
| [YOG.Reason](../2-Systems/GODS/理性池.md) | GODS | 在跑 | 重做 | [UI.TopBar](UI/顶栏.md) | [ART.MapRenderer](Visual/地图渲染器.md) |  |
| [YOG.Religion](../2-Systems/GODS/宗教体制.md) | GODS | 部分 | 保留 | [UI.PolicyPanel](UI/政令面板.md) | — |  |
| [YOG.YogStart](../2-Systems/GODS/犹格开局.md) | GODS | 在跑 | 重做 | [UI.AdamChildPicker](UI/亚当之子选人卡.md)、[UI.CapitalPicker](UI/选首都.md) | — |  |
| [DRIVE.Commands](../2-Systems/DRIVE/指令层.md) | DRIVE | 在跑 | 重做 | — | — | 没有界面展示 |
| [DRIVE.LLM](../2-Systems/DRIVE/大模型.md) | DRIVE | 在跑 | 重做 | [UI.Settings](UI/设置.md) | — |  |
| [DRIVE.Observation](../2-Systems/DRIVE/观察层.md) | DRIVE | 在跑 | 重做 | — | — | 没有界面展示 |
| [DRIVE.PlayerInput](../2-Systems/DRIVE/玩家输入与开发命令.md) | DRIVE | 在跑 | 重做 | — | — | 没有界面展示 |
| [DRIVE.Replay](../2-Systems/DRIVE/重放.md) | DRIVE | 在跑 | 保留 | — | — | 没有界面展示 |
| [DRIVE.RuleAI](../2-Systems/DRIVE/规则兜底.md) | DRIVE | 在跑 | 重做 | — | — | 没有界面展示 |
| [BASE.Data](../2-Systems/WORLD/数据与参数.md) | WORLD | 在跑 | 保留 | — | — | 没有界面展示 |
| [BASE.Documents](../2-Systems/WORLD/文书.md) | WORLD | 部分 | 重做 | — | — |  |
| [BASE.Effects](../2-Systems/WORLD/效果.md) | WORLD | 在跑 | 重做 | — | — | 没有界面展示 |
| [BASE.Entity](../2-Systems/WORLD/实体表.md) | WORLD | 在跑 | 保留 | — | — | 没有界面展示 |
| [BASE.Errands](../2-Systems/WORLD/差事.md) | WORLD | 部分 | 重做 | [UI.MapOverlay](UI/地图叠加层.md)、[UI.OraclePanel](UI/献祭与神谕面板.md)、[UI.RewardShatter](UI/碎瓶结算.md) | — |  |
| [BASE.Hex](../2-Systems/WORLD/六边形网格.md) | WORLD | 在跑 | 保留 | — | — | 没有界面展示 |
| [BASE.Movement](../2-Systems/WORLD/移动.md) | WORLD | 在跑 | 重做 | — | — | 没有界面展示 |
| [BASE.Spatial](../2-Systems/WORLD/空间查询.md) | WORLD | 部分 | 保留 | — | — |  |
| [BASE.Text](../2-Systems/WORLD/文本.md) | WORLD | 在跑 | 保留 | — | — | 没有界面展示 |
| [BASE.Turn](../2-Systems/WORLD/回合.md) | WORLD | 在跑 | 重做 | [UI.TopBar](UI/顶栏.md) | — |  |
| [BASE.Util](../2-Systems/WORLD/通用组件.md) | WORLD | 在跑 | 保留 | — | — | 没有界面展示 |
| [BASE.World](../2-Systems/WORLD/世界状态.md) | WORLD | 在跑 | 重做 | — | — | 没有界面展示 |
| [LAND.Disasters](../2-Systems/WORLD/灾害.md) | WORLD | 在跑 | 重做 | [UI.MapOverlay](UI/地图叠加层.md) | — |  |
| [LAND.MapGen](../2-Systems/WORLD/地图生成.md) | WORLD | 在跑 | 重做 | [UI.NewGameWizard](UI/开局向导.md) | [ART.MapRenderer](Visual/地图渲染器.md) |  |
| [LAND.Tile](../2-Systems/WORLD/地块.md) | WORLD | 在跑 | 重做 | [UI.Lens](UI/透镜.md)、[UI.MapOverlay](UI/地图叠加层.md) | [ART.MapModels](Visual/地图模型.md)、[ART.MapRenderer](Visual/地图渲染器.md) |  |
| [BASE.Save](../2-Systems/META/存档.md) | META | 在跑 | 重做 | [UI.LoadPage](UI/读档页.md)、[UI.SavePage](UI/存档页.md) | — |  |
| [BASE.Shell](../2-Systems/META/游戏流程.md) | META | 在跑 | 重做 | [UI.GameOver](UI/失败画面.md)、[UI.MainMenu](UI/主菜单.md)、[UI.NewGameWizard](UI/开局向导.md)、[UI.Settings](UI/设置.md) | — |  |
