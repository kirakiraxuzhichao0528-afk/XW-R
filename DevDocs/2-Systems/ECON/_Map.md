<!-- 自动生成：py -3 Scripts/devdocs.py。勿手改，改卡片后重新生成 -->

# ECON · 支撑 · 经济 · 框架图

框套框是父子系统；箭头从被依赖的系统指向依赖它的系统。虚线圆是别的组。橙色 = 重做，灰色虚线 = 删除，虚线框 = 待定。

```mermaid
flowchart LR
  BASE_Items["道具<br/>BASE.Items"]
  LAND_Appeal["魅力<br/>LAND.Appeal"]
  subgraph G_LAND_City["城市"]
    LAND_City["城市<br/>LAND.City"]
    LAND_CityGrowth["城市成长与领土<br/>LAND.CityGrowth"]
    LAND_Production["生产<br/>LAND.Production"]
    LAND_Serenity["民心<br/>LAND.Serenity"]
  end
  subgraph G_LAND_Districts["区域与建筑"]
    LAND_Districts["区域与建筑<br/>LAND.Districts"]
    LAND_Adjacency["区域相邻加成<br/>LAND.Adjacency"]
    LAND_Projects["区域项目<br/>LAND.Projects"]
  end
  subgraph G_LAND_Improvements["改良"]
    LAND_Improvements["改良<br/>LAND.Improvements"]
    LAND_TileActions["地块动作<br/>LAND.TileActions"]
  end
  LAND_Posts["建筑岗位<br/>LAND.Posts"]
  LAND_Resources["资源<br/>LAND.Resources"]
  LAND_Trade["商路<br/>LAND.Trade"]
  LAND_Wonders["构筑神迹<br/>LAND.Wonders"]
  LAND_Yields["产出<br/>LAND.Yields"]
  X_GODS -.-> LAND_Wonders
  X_GODS(("GODS"))
  classDef redo fill:#fde2c8,stroke:#d9822b
  classDef drop fill:#eeeeee,stroke:#999999,stroke-dasharray:4 3,color:#777777
  classDef tbd stroke-dasharray:4 3
  class LAND_Adjacency redo
  class LAND_Appeal drop
  class LAND_Districts redo
  class LAND_Improvements redo
  class LAND_Production redo
  class LAND_Projects drop
  class LAND_TileActions drop
```
