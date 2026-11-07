<!-- 自动生成：py -3 Scripts/devdocs.py。勿手改，改卡片后重新生成 -->

# NATIONS · 支撑 · 国与国 · 框架图

框套框是父子系统；箭头从被依赖的系统指向依赖它的系统。虚线圆是别的组。橙色 = 重做，灰色虚线 = 删除，虚线框 = 待定。

```mermaid
flowchart LR
  BASE_Civilization["文明<br/>BASE.Civilization"]
  subgraph G_BASE_Combat["战斗"]
    BASE_Combat["战斗<br/>BASE.Combat"]
    BASE_CityDefense["城市攻防<br/>BASE.CityDefense"]
  end
  BASE_CombatState["交战状态与数值<br/>BASE.CombatState"]
  BASE_Relations["文明关系<br/>BASE.Relations"]
  BASE_Vision["视野与认知<br/>BASE.Vision"]
  LAND_Diplomacy["外交<br/>LAND.Diplomacy"]
  LAND_Monsters["怪物<br/>LAND.Monsters"]
  classDef redo fill:#fde2c8,stroke:#d9822b
  classDef drop fill:#eeeeee,stroke:#999999,stroke-dasharray:4 3,color:#777777
  classDef tbd stroke-dasharray:4 3
  class BASE_Combat redo
  class BASE_Vision redo
  class LAND_Diplomacy redo
```
