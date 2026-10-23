<!-- 自动生成：py -3 Scripts/devdocs.py。勿手改，改卡片后重新生成 -->

# GODS · 支撑 · 诸神 · 框架图

框套框是父子系统；箭头从被依赖的系统指向依赖它的系统。虚线圆是别的组。橙色 = 重做，灰色虚线 = 删除，虚线框 = 待定。

```mermaid
flowchart LR
  AGENT_Rituals["仪式献祭<br/>AGENT.Rituals"]
  LAND_Landmarks["神迹<br/>LAND.Landmarks"]
  OUTER_Pantheon["神谱与神的内容<br/>OUTER.Pantheon"]
  YOG_CivBirth["文明诞生<br/>YOG.CivBirth"]
  YOG_Clamor["响动<br/>YOG.Clamor"]
  YOG_Divinity["神性流动<br/>YOG.Divinity"]
  YOG_Faith["信仰与传教<br/>YOG.Faith"]
  YOG_Gaze["神注视<br/>YOG.Gaze"]
  subgraph G_YOG_Gods["神"]
    YOG_Gods["神<br/>YOG.Gods"]
    YOG_DivineState["神的状态<br/>YOG.DivineState"]
  end
  YOG_Oracles["神谕<br/>YOG.Oracles"]
  subgraph G_YOG_OuterGods["外神"]
    YOG_OuterGods["外神<br/>YOG.OuterGods"]
    YOG_Wandering["游荡<br/>YOG.Wandering"]
  end
  YOG_Reason["理性池<br/>YOG.Reason"]
  subgraph G_YOG_Religion["教会"]
    YOG_Religion["教会<br/>YOG.Religion"]
    YOG_DoctrineSites["教义场所<br/>YOG.DoctrineSites"]
  end
  YOG_YogStart["犹格开局<br/>YOG.YogStart"]
  YOG_Religion --> YOG_DoctrineSites
  X_SOCIETY -.-> YOG_DoctrineSites
  X_SOCIETY -.-> YOG_DoctrineSites
  YOG_Religion --> YOG_Faith
  YOG_Religion --> YOG_Gaze
  X_COURT -.-> YOG_Religion
  X_SOCIETY -.-> YOG_Religion
  YOG_Religion -.-> X_COURT
  YOG_Religion -.-> X_ECON
  X_COURT(("COURT"))
  X_ECON(("ECON"))
  X_SOCIETY(("SOCIETY"))
  classDef redo fill:#fde2c8,stroke:#d9822b
  classDef drop fill:#eeeeee,stroke:#999999,stroke-dasharray:4 3,color:#777777
  classDef tbd stroke-dasharray:4 3
  class AGENT_Rituals drop
  class YOG_CivBirth redo
  class YOG_Clamor redo
  class YOG_DivineState redo
  class YOG_Faith redo
  class YOG_Oracles redo
  class YOG_OuterGods redo
  class YOG_Wandering drop
  class YOG_YogStart redo
```
