<!-- 自动生成：py -3 Scripts/devdocs.py。勿手改，改卡片后重新生成 -->

# BASE · 底座 · 框架图

框套框是父子系统；箭头从被依赖的系统指向依赖它的系统。虚线圆是别的线。橙色 = 重做，灰色虚线 = 删除，虚线框 = 待定。

```mermaid
flowchart LR
  BASE_Bonds["人际<br/>BASE.Bonds"]
  BASE_Chronicle["编年史与世界事件<br/>BASE.Chronicle"]
  BASE_Civilization["文明<br/>BASE.Civilization"]
  subgraph G_BASE_Combat["战斗"]
    BASE_Combat["战斗<br/>BASE.Combat"]
    BASE_CityDefense["城市攻防<br/>BASE.CityDefense"]
  end
  BASE_CombatState["交战状态与数值<br/>BASE.CombatState"]
  BASE_Data["数据与参数<br/>BASE.Data"]
  BASE_Effects["效果<br/>BASE.Effects"]
  BASE_Entity["实体表<br/>BASE.Entity"]
  BASE_Era["时代<br/>BASE.Era"]
  BASE_Experience["经历<br/>BASE.Experience"]
  BASE_Hex["六边形网格<br/>BASE.Hex"]
  BASE_Items["道具<br/>BASE.Items"]
  BASE_Movement["移动<br/>BASE.Movement"]
  subgraph G_BASE_Network["关系网络"]
    BASE_Network["关系网络<br/>BASE.Network"]
    BASE_Kin["亲属<br/>BASE.Kin"]
  end
  BASE_Newspaper["报纸<br/>BASE.Newspaper"]
  subgraph G_BASE_Person["人"]
    BASE_Person["人<br/>BASE.Person"]
    BASE_Persona["人格对抗<br/>BASE.Persona"]
  end
  BASE_Personality["性格<br/>BASE.Personality"]
  BASE_Relations["文明关系<br/>BASE.Relations"]
  BASE_Save["存档<br/>BASE.Save"]
  BASE_Shell["游戏流程<br/>BASE.Shell"]
  BASE_Spatial["空间查询<br/>BASE.Spatial"]
  BASE_Stances["立场<br/>BASE.Stances"]
  BASE_Story["剧情引擎<br/>BASE.Story"]
  BASE_Text["文本<br/>BASE.Text"]
  BASE_Turn["回合<br/>BASE.Turn"]
  BASE_Util["通用组件<br/>BASE.Util"]
  BASE_Vision["视野与认知<br/>BASE.Vision"]
  BASE_Weights["权重与方针表<br/>BASE.Weights"]
  BASE_World["世界状态<br/>BASE.World"]
  BASE_Effects -.-> X_YOG
  BASE_Network -.-> X_LAND
  BASE_Network -.-> X_YOG
  BASE_Network -.-> X_YOG
  BASE_Stances -.-> X_YOG
  X_LAND(("LAND"))
  X_YOG(("YOG"))
  classDef redo fill:#fde2c8,stroke:#d9822b
  classDef drop fill:#eeeeee,stroke:#999999,stroke-dasharray:4 3,color:#777777
  classDef tbd stroke-dasharray:4 3
  class BASE_Combat redo
  class BASE_Effects redo
  class BASE_Era redo
  class BASE_Network redo
  class BASE_Newspaper drop
  class BASE_Person redo
  class BASE_Persona drop
  class BASE_Save redo
  class BASE_Story redo
```
