<!-- 自动生成：py -3 Scripts/devdocs.py。勿手改，改卡片后重新生成 -->

# WORLD · 底座 · 世界 · 框架图

框套框是父子系统；箭头从被依赖的系统指向依赖它的系统。虚线圆是别的组。橙色 = 重做，灰色虚线 = 删除，虚线框 = 待定。

```mermaid
flowchart LR
  BASE_Data["数据与参数<br/>BASE.Data"]
  BASE_Documents["文书<br/>BASE.Documents"]
  BASE_Effects["效果<br/>BASE.Effects"]
  BASE_Entity["实体表<br/>BASE.Entity"]
  BASE_Errands["差事<br/>BASE.Errands"]
  BASE_Hex["六边形网格<br/>BASE.Hex"]
  BASE_Movement["移动<br/>BASE.Movement"]
  BASE_Spatial["空间查询<br/>BASE.Spatial"]
  BASE_Text["文本<br/>BASE.Text"]
  BASE_Turn["回合<br/>BASE.Turn"]
  BASE_Util["通用组件<br/>BASE.Util"]
  BASE_World["世界状态<br/>BASE.World"]
  LAND_MapGen["地图生成<br/>LAND.MapGen"]
  subgraph G_LAND_Tile["地块"]
    LAND_Tile["地块<br/>LAND.Tile"]
    LAND_Disasters["灾害<br/>LAND.Disasters"]
  end
  BASE_Documents -.-> X_COURT
  BASE_Effects -.-> X_GODS
  X_COURT(("COURT"))
  X_GODS(("GODS"))
  classDef redo fill:#fde2c8,stroke:#d9822b
  classDef drop fill:#eeeeee,stroke:#999999,stroke-dasharray:4 3,color:#777777
  classDef tbd stroke-dasharray:4 3
  class BASE_Documents redo
  class BASE_Effects redo
  class BASE_Errands redo
  class BASE_Movement redo
  class BASE_Turn redo
  class BASE_World redo
  class LAND_Disasters redo
  class LAND_MapGen redo
  class LAND_Tile redo
```
