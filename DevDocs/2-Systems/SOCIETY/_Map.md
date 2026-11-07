<!-- 自动生成：py -3 Scripts/devdocs.py。勿手改，改卡片后重新生成 -->

# SOCIETY · 支撑 · 人与社会 · 框架图

框套框是父子系统；箭头从被依赖的系统指向依赖它的系统。虚线圆是别的组。橙色 = 重做，灰色虚线 = 删除，虚线框 = 待定。

```mermaid
flowchart LR
  BASE_Bonds["人际<br/>BASE.Bonds"]
  BASE_Experience["经历<br/>BASE.Experience"]
  subgraph G_BASE_Network["关系网络"]
    BASE_Network["关系网络<br/>BASE.Network"]
    BASE_Kin["亲属<br/>BASE.Kin"]
  end
  BASE_Person["人<br/>BASE.Person"]
  BASE_PersonaTags["角色词条<br/>BASE.PersonaTags"]
  BASE_Personality["性格<br/>BASE.Personality"]
  BASE_Stances["立场<br/>BASE.Stances"]
  BASE_Tastes["爱好与需求<br/>BASE.Tastes"]
  LAND_Family["家族<br/>LAND.Family"]
  LAND_Loyalty["倒戈<br/>LAND.Loyalty"]
  BASE_Experience --> BASE_Bonds
  BASE_Bonds -.-> X_STORY
  BASE_Experience -.-> X_STORY
  BASE_Network -.-> X_COURT
  BASE_Network -.-> X_GODS
  BASE_Network -.-> X_GODS
  BASE_Stances -.-> X_GODS
  X_COURT(("COURT"))
  X_GODS(("GODS"))
  X_STORY(("STORY"))
  classDef redo fill:#fde2c8,stroke:#d9822b
  classDef drop fill:#eeeeee,stroke:#999999,stroke-dasharray:4 3,color:#777777
  classDef tbd stroke-dasharray:4 3
  class BASE_Bonds redo
  class BASE_Experience redo
  class BASE_Network redo
  class BASE_Person redo
  class BASE_PersonaTags redo
  class BASE_Personality redo
  class LAND_Family redo
```
