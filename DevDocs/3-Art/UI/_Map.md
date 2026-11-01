<!-- 自动生成：py -3 Scripts/devdocs.py。勿手改，改卡片后重新生成 -->

# 界面跳转图

箭头 = 能从这个界面打开那个界面（界面卡的 `opens`）。橙色 = 重做，虚线框 = 待定。

```mermaid
flowchart LR
  UI_AdamChildPicker["亚当之子选人卡<br/>UI.AdamChildPicker"]
  UI_BargainCard["讨价还价卡<br/>UI.BargainCard"]
  UI_BattleBar["出手顺序条<br/>UI.BattleBar"]
  UI_CapitalPicker["选首都<br/>UI.CapitalPicker"]
  UI_CharacterMaker["角色工坊<br/>UI.CharacterMaker"]
  UI_CityPanel["城市面板<br/>UI.CityPanel"]
  UI_CraftPanel["打造弹窗<br/>UI.CraftPanel"]
  UI_DealTable["谈判桌<br/>UI.DealTable"]
  UI_Dialogue["召见对话框<br/>UI.Dialogue"]
  UI_DiploPanel["外交面板<br/>UI.DiploPanel"]
  UI_GameOver["失败画面<br/>UI.GameOver"]
  UI_GameUI["局内界面<br/>UI.GameUI"]
  UI_Lens["透镜<br/>UI.Lens"]
  UI_LoadPage["读档页<br/>UI.LoadPage"]
  UI_LogPanel["日志面板<br/>UI.LogPanel"]
  UI_MainMenu["主菜单<br/>UI.MainMenu"]
  UI_MapOverlay["地图叠加层<br/>UI.MapOverlay"]
  UI_Market["集市<br/>UI.Market"]
  UI_NewGameWizard["开局向导<br/>UI.NewGameWizard"]
  UI_NoticeCard["布告<br/>UI.NoticeCard"]
  UI_NotifyBar["通知栏<br/>UI.NotifyBar"]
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
  UI_TopBar["顶栏<br/>UI.TopBar"]
  UI_TrialPanel["闯关弹窗<br/>UI.TrialPanel"]
  UI_ViewpointBar["视角条<br/>UI.ViewpointBar"]
  UI_WebLayer["网页界面层<br/>UI.WebLayer"]
  UI_Workshop["工坊<br/>UI.Workshop"]
  UI_GameUI --> UI_PolicyPanel
  UI_GameUI --> UI_OraclePanel
  UI_GameUI --> UI_StarChart
  UI_GameUI --> UI_PersonPanel
  classDef redo fill:#fde2c8,stroke:#d9822b
  classDef drop fill:#eeeeee,stroke:#999999,stroke-dasharray:4 3,color:#777777
  classDef tbd stroke-dasharray:4 3
  class UI_AdamChildPicker tbd
  class UI_BattleBar tbd
  class UI_CapitalPicker tbd
  class UI_CharacterMaker tbd
  class UI_CityPanel tbd
  class UI_CraftPanel tbd
  class UI_DealTable tbd
  class UI_Dialogue tbd
  class UI_DiploPanel tbd
  class UI_GameOver tbd
  class UI_GameUI tbd
  class UI_Lens tbd
  class UI_LoadPage tbd
  class UI_LogPanel tbd
  class UI_MainMenu tbd
  class UI_MapOverlay tbd
  class UI_NewGameWizard tbd
  class UI_NoticeCard tbd
  class UI_NotifyBar tbd
  class UI_OraclePanel tbd
  class UI_PersonPanel tbd
  class UI_PolicyPanel tbd
  class UI_PromotePanel tbd
  class UI_RewardShatter tbd
  class UI_SackChoice tbd
  class UI_SavePage tbd
  class UI_Settings tbd
  class UI_StarChart tbd
  class UI_StoryView tbd
  class UI_Style tbd
  class UI_TopBar tbd
  class UI_TrialPanel tbd
  class UI_ViewpointBar tbd
  class UI_WebLayer tbd
  class UI_Workshop tbd
```
