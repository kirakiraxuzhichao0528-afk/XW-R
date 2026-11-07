<!-- 自动生成：py -3 Scripts/devdocs.py。勿手改，改卡片后重新生成 -->

# COURT · 核心 · 朝廷 · 框架图

框套框是父子系统；箭头从被依赖的系统指向依赖它的系统。虚线圆是别的组。橙色 = 重做，灰色虚线 = 删除，虚线框 = 待定。

```mermaid
flowchart LR
  AGENT_Obedience["听令<br/>AGENT.Obedience"]
  BASE_Weights["权重与方针表<br/>BASE.Weights"]
  COURT_Authority["王的精力与威望<br/>COURT.Authority"]
  COURT_CourtDay["御前日<br/>COURT.CourtDay"]
  COURT_Dialogue["对话<br/>COURT.Dialogue"]
  COURT_Edicts["敕令<br/>COURT.Edicts"]
  DRIVE_PlayerEvents["玩家事件<br/>DRIVE.PlayerEvents"]
  LAND_Government["政体<br/>LAND.Government"]
  LAND_Governor["王与城主<br/>LAND.Governor"]
  COURT_Edicts --> COURT_Dialogue
  COURT_Authority --> COURT_Dialogue
  X_SOCIETY -.-> LAND_Government
  X_GROWTH -.-> LAND_Government
  LAND_Government -.-> X_GODS
  LAND_Government --> LAND_Governor
  X_GODS -.-> LAND_Governor
  X_GODS(("GODS"))
  X_GROWTH(("GROWTH"))
  X_SOCIETY(("SOCIETY"))
  classDef redo fill:#fde2c8,stroke:#d9822b
  classDef drop fill:#eeeeee,stroke:#999999,stroke-dasharray:4 3,color:#777777
  classDef tbd stroke-dasharray:4 3
  class AGENT_Obedience redo
  class COURT_Authority redo
  class COURT_CourtDay redo
  class COURT_Dialogue redo
  class COURT_Edicts redo
  class DRIVE_PlayerEvents redo
  class LAND_Government redo
  class LAND_Governor redo
```
