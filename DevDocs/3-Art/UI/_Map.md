<!-- 自动生成：py -3 Scripts/devdocs.py。勿手改，改卡片后重新生成 -->

# 界面跳转图

箭头 = 能从这个界面打开那个界面（界面卡的 `opens`）。橙色 = 重做，虚线框 = 待定。

```mermaid
flowchart LR
  UI_BargainCard["讨价还价卡<br/>UI.BargainCard"]
  UI_BattleBar["出手顺序条<br/>UI.BattleBar"]
  UI_BattleView["观战<br/>UI.BattleView"]
  UI_CapitalPicker["选首都<br/>UI.CapitalPicker"]
  UI_CharacterMaker["角色工坊<br/>UI.CharacterMaker"]
  UI_CityPanel["城市面板<br/>UI.CityPanel"]
  UI_Court["临世页<br/>UI.Court"]
  UI_CourtShell["临世外壳<br/>UI.CourtShell"]
  UI_CraftPanel["打造弹窗<br/>UI.CraftPanel"]
  UI_DealTable["谈判桌<br/>UI.DealTable"]
  UI_Dialogue["召见对话框<br/>UI.Dialogue"]
  UI_DiploPanel["外交面板<br/>UI.DiploPanel"]
  UI_DocsPage["批阅文书页<br/>UI.DocsPage"]
  UI_EdictSheet["谕令单<br/>UI.EdictSheet"]
  UI_Errands["差事<br/>UI.Errands"]
  UI_EventCards["大事弹卡<br/>UI.EventCards"]
  UI_ExplorePanel["探索点与神迹<br/>UI.ExplorePanel"]
  UI_GameOver["失败画面<br/>UI.GameOver"]
  UI_GameUI["局内界面<br/>UI.GameUI"]
  UI_Lens["透镜<br/>UI.Lens"]
  UI_LoadPage["读档页<br/>UI.LoadPage"]
  UI_LogPanel["日志面板<br/>UI.LogPanel"]
  UI_MainMenu["主菜单<br/>UI.MainMenu"]
  UI_MapOverlay["地图叠加层<br/>UI.MapOverlay"]
  UI_Market["集市<br/>UI.Market"]
  UI_MemorialsPage["呈册页<br/>UI.MemorialsPage"]
  UI_NewGameWizard["开局向导<br/>UI.NewGameWizard"]
  UI_NoticeCard["布告<br/>UI.NoticeCard"]
  UI_NotifyBar["通知栏<br/>UI.NotifyBar"]
  UI_OraclePage["神谕页<br/>UI.OraclePage"]
  UI_OraclePanel["神谕面板<br/>UI.OraclePanel"]
  UI_PersonPanel["人物面板<br/>UI.PersonPanel"]
  UI_PolicyPanel["政令面板<br/>UI.PolicyPanel"]
  UI_PromotePanel["晋升弹窗<br/>UI.PromotePanel"]
  UI_RewardShatter["碎瓶结算<br/>UI.RewardShatter"]
  UI_SackChoice["城破处置<br/>UI.SackChoice"]
  UI_SavePage["存档页<br/>UI.SavePage"]
  UI_Settings["设置<br/>UI.Settings"]
  UI_StarChart["星位图<br/>UI.StarChart"]
  UI_StoryView["剧情界面<br/>UI.StoryView"]
  UI_Style["界面风格<br/>UI.Style"]
  UI_TalkWorkbench["群聊工作台<br/>UI.TalkWorkbench"]
  UI_TileCard["地块<br/>UI.TileCard"]
  UI_TopBar["顶栏<br/>UI.TopBar"]
  UI_TrialPanel["闯关弹窗<br/>UI.TrialPanel"]
  UI_WebLayer["网页界面层<br/>UI.WebLayer"]
  UI_Workshop["工坊<br/>UI.Workshop"]
  UI_YearReport["年报<br/>UI.YearReport"]
  UI_BattleView --> UI_LogPanel
  UI_BattleView --> UI_DiploPanel
  UI_CourtShell --> UI_StarChart
  UI_CourtShell --> UI_OraclePage
  UI_CourtShell --> UI_MemorialsPage
  UI_CourtShell --> UI_DocsPage
  UI_DocsPage --> UI_CourtShell
  UI_EdictSheet --> UI_CourtShell
  UI_Errands --> UI_PolicyPanel
  UI_ExplorePanel --> UI_CityPanel
  UI_GameUI --> UI_PolicyPanel
  UI_GameUI --> UI_OraclePanel
  UI_GameUI --> UI_StarChart
  UI_GameUI --> UI_PersonPanel
  UI_MemorialsPage --> UI_CourtShell
  UI_TalkWorkbench --> UI_CourtShell
  UI_TileCard --> UI_CityPanel
  UI_TileCard --> UI_ExplorePanel
  UI_YearReport --> UI_DocsPage
  classDef redo fill:#fde2c8,stroke:#d9822b
  classDef drop fill:#eeeeee,stroke:#999999,stroke-dasharray:4 3,color:#777777
  classDef tbd stroke-dasharray:4 3
  class UI_BattleBar redo
  class UI_Court redo
  class UI_CraftPanel tbd
  class UI_DealTable tbd
  class UI_Dialogue redo
  class UI_DiploPanel redo
  class UI_GameOver redo
  class UI_GameUI redo
  class UI_NotifyBar redo
  class UI_OraclePanel redo
  class UI_PersonPanel redo
  class UI_PolicyPanel redo
  class UI_PromotePanel tbd
  class UI_RewardShatter redo
  class UI_SackChoice tbd
  class UI_StarChart redo
  class UI_StoryView redo
  class UI_TrialPanel tbd
```
