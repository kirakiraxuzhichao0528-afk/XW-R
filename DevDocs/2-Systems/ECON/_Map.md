<!-- 自动生成：py -3 Scripts/devdocs.py。勿手改，改卡片后重新生成 -->

# ECON · 支撑 · 经济 · 框架图

框套框是父子系统；箭头从被依赖的系统指向依赖它的系统。虚线圆是别的组。橙色 = 重做，灰色虚线 = 删除，虚线框 = 待定。

```mermaid
flowchart LR
  BASE_Items["道具<br/>BASE.Items"]
  subgraph G_LAND_City["城市"]
    LAND_City["城市<br/>LAND.City"]
    LAND_CityGrowth["城市成长与领土<br/>LAND.CityGrowth"]
    LAND_Production["生产<br/>LAND.Production"]
    LAND_Serenity["民心<br/>LAND.Serenity"]
  end
  subgraph G_LAND_Districts["区域与建筑"]
    LAND_Districts["区域与建筑<br/>LAND.Districts"]
    LAND_Adjacency["周边加成<br/>LAND.Adjacency"]
    LAND_GodSpecials["神的特色<br/>LAND.GodSpecials"]
  end
  LAND_Improvements["地块经营<br/>LAND.Improvements"]
  LAND_Posts["建筑岗位<br/>LAND.Posts"]
  LAND_Resources["资源<br/>LAND.Resources"]
  LAND_Trade["商路<br/>LAND.Trade"]
  LAND_Wonders["构筑神迹<br/>LAND.Wonders"]
  subgraph G_LAND_Yields["产出"]
    LAND_Yields["产出<br/>LAND.Yields"]
    LAND_Market["集市与拍卖会<br/>LAND.Market"]
  end
  X_GODS -.-> LAND_Wonders
  X_GODS(("GODS"))
  classDef redo fill:#fde2c8,stroke:#d9822b
  classDef drop fill:#eeeeee,stroke:#999999,stroke-dasharray:4 3,color:#777777
  classDef tbd stroke-dasharray:4 3
  class LAND_Adjacency redo
  class LAND_City redo
  class LAND_CityGrowth redo
  class LAND_Districts redo
  class LAND_GodSpecials drop
  class LAND_Improvements redo
  class LAND_Market redo
  class LAND_Posts redo
  class LAND_Production redo
  class LAND_Trade redo
  class LAND_Wonders redo
  class LAND_Yields redo
```
