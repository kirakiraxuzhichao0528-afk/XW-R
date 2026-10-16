<!-- 自动生成：py -3 Scripts/devdocs.py。勿手改，改卡片后重新生成 -->

# LAND · 横1 · 地块循环 · 框架图

框套框是父子系统；箭头从被依赖的系统指向依赖它的系统。虚线圆是别的线。橙色 = 重做，灰色虚线 = 删除，虚线框 = 待定。

```mermaid
flowchart LR
  subgraph G_LAND_City["城市"]
    LAND_City["城市<br/>LAND.City"]
    LAND_CityGrowth["城市成长与领土<br/>LAND.CityGrowth"]
    LAND_Governor["王与城主<br/>LAND.Governor"]
    LAND_Loyalty["忠诚度<br/>LAND.Loyalty"]
    LAND_Production["生产<br/>LAND.Production"]
    LAND_Serenity["安宁度<br/>LAND.Serenity"]
  end
  subgraph G_LAND_Diplomacy["外交"]
    LAND_Diplomacy["外交<br/>LAND.Diplomacy"]
    LAND_Trade["商路<br/>LAND.Trade"]
  end
  subgraph G_LAND_Districts["区域与建筑"]
    LAND_Districts["区域与建筑<br/>LAND.Districts"]
    LAND_Adjacency["区域相邻加成<br/>LAND.Adjacency"]
    LAND_Projects["区域项目<br/>LAND.Projects"]
  end
  LAND_Family["家族<br/>LAND.Family"]
  LAND_Government["政体<br/>LAND.Government"]
  subgraph G_LAND_Improvements["改良"]
    LAND_Improvements["改良<br/>LAND.Improvements"]
    LAND_TileActions["地块动作<br/>LAND.TileActions"]
  end
  LAND_Landmarks["神迹<br/>LAND.Landmarks"]
  LAND_MapGen["地图生成<br/>LAND.MapGen"]
  LAND_Monsters["怪物<br/>LAND.Monsters"]
  subgraph G_LAND_Progress["星位图"]
    LAND_Progress["星位图<br/>LAND.Progress"]
    LAND_Policy["政体与政令<br/>LAND.Policy"]
  end
  LAND_Resources["资源<br/>LAND.Resources"]
  subgraph G_LAND_Tile["地块"]
    LAND_Tile["地块<br/>LAND.Tile"]
    LAND_Appeal["魅力<br/>LAND.Appeal"]
  end
  LAND_Wonders["构筑神迹<br/>LAND.Wonders"]
  LAND_Yields["产出<br/>LAND.Yields"]
  classDef redo fill:#fde2c8,stroke:#d9822b
  classDef drop fill:#eeeeee,stroke:#999999,stroke-dasharray:4 3,color:#777777
  classDef tbd stroke-dasharray:4 3
  class LAND_Adjacency redo
  class LAND_Appeal drop
  class LAND_City tbd
  class LAND_CityGrowth redo
  class LAND_Diplomacy tbd
  class LAND_Districts tbd
  class LAND_Family redo
  class LAND_Government redo
  class LAND_Governor redo
  class LAND_Improvements redo
  class LAND_Landmarks tbd
  class LAND_Loyalty drop
  class LAND_MapGen tbd
  class LAND_Monsters redo
  class LAND_Policy drop
  class LAND_Production redo
  class LAND_Progress redo
  class LAND_Projects drop
  class LAND_Resources tbd
  class LAND_Serenity drop
  class LAND_Tile tbd
  class LAND_TileActions drop
  class LAND_Trade tbd
  class LAND_Wonders redo
  class LAND_Yields tbd
```
