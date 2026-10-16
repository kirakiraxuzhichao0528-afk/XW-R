<!-- 自动生成：py -3 Scripts/devdocs.py。勿手改，改卡片后重新生成 -->

# AGENT · 横3 · 代行者 · 框架图

框套框是父子系统；箭头从被依赖的系统指向依赖它的系统。虚线圆是别的线。橙色 = 重做，灰色虚线 = 删除，虚线框 = 待定。

```mermaid
flowchart LR
  AGENT_Appeasement["安抚物<br/>AGENT.Appeasement"]
  AGENT_Decrees["神令<br/>AGENT.Decrees"]
  AGENT_Equipment["装备与打造<br/>AGENT.Equipment"]
  AGENT_Exploration["探索<br/>AGENT.Exploration"]
  subgraph G_AGENT_Protagonist["主角能力"]
    AGENT_Protagonist["主角能力<br/>AGENT.Protagonist"]
    AGENT_Truth["真理问答<br/>AGENT.Truth"]
  end
  AGENT_Rituals["仪式献祭<br/>AGENT.Rituals"]
  AGENT_Sequence["序列与晋升<br/>AGENT.Sequence"]
  AGENT_Treasure["挖宝<br/>AGENT.Treasure"]
  AGENT_Trials["神迹闯关<br/>AGENT.Trials"]
  classDef redo fill:#fde2c8,stroke:#d9822b
  classDef drop fill:#eeeeee,stroke:#999999,stroke-dasharray:4 3,color:#777777
  classDef tbd stroke-dasharray:4 3
  class AGENT_Appeasement tbd
  class AGENT_Decrees drop
  class AGENT_Equipment redo
  class AGENT_Exploration redo
  class AGENT_Protagonist tbd
  class AGENT_Rituals tbd
  class AGENT_Sequence redo
  class AGENT_Treasure drop
  class AGENT_Trials drop
  class AGENT_Truth drop
```
