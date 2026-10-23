<!-- 自动生成：py -3 Scripts/devdocs.py。勿手改，改卡片后重新生成 -->

# GROWTH · 支撑 · 成长 · 框架图

框套框是父子系统；箭头从被依赖的系统指向依赖它的系统。虚线圆是别的组。橙色 = 重做，灰色虚线 = 删除，虚线框 = 待定。

```mermaid
flowchart LR
  AGENT_Appeasement["安抚物<br/>AGENT.Appeasement"]
  AGENT_Equipment["装备与打造<br/>AGENT.Equipment"]
  AGENT_Exploration["探索<br/>AGENT.Exploration"]
  AGENT_Sequence["序列与晋升<br/>AGENT.Sequence"]
  AGENT_Treasure["挖宝<br/>AGENT.Treasure"]
  AGENT_Trials["神迹闯关<br/>AGENT.Trials"]
  BASE_Era["时代<br/>BASE.Era"]
  LAND_Progress["星位图<br/>LAND.Progress"]
  OUTER_Pathways["途径<br/>OUTER.Pathways"]
  OUTER_Skills["术式<br/>OUTER.Skills"]
  LAND_Progress -.-> X_COURT
  X_COURT(("COURT"))
  classDef redo fill:#fde2c8,stroke:#d9822b
  classDef drop fill:#eeeeee,stroke:#999999,stroke-dasharray:4 3,color:#777777
  classDef tbd stroke-dasharray:4 3
  class AGENT_Exploration redo
  class AGENT_Treasure drop
  class AGENT_Trials drop
  class LAND_Progress redo
```
