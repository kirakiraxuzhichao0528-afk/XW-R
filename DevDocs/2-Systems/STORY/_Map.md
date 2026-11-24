<!-- 自动生成：py -3 Scripts/devdocs.py。勿手改，改卡片后重新生成 -->

# STORY · 核心 · 剧情与记录 · 框架图

框套框是父子系统；箭头从被依赖的系统指向依赖它的系统。虚线圆是别的组。橙色 = 重做，灰色虚线 = 删除，虚线框 = 待定。

```mermaid
flowchart LR
  BASE_Chronicle["编年史与世界事件<br/>BASE.Chronicle"]
  BASE_Story["剧情引擎<br/>BASE.Story"]
  BASE_Chronicle --> BASE_Story
  X_SOCIETY -.-> BASE_Story
  X_SOCIETY -.-> BASE_Story
  X_SOCIETY -.-> BASE_Story
  X_GODS -.-> BASE_Story
  X_GROWTH -.-> BASE_Story
  X_GODS -.-> BASE_Story
  X_GODS -.-> BASE_Story
  X_GODS(("GODS"))
  X_GROWTH(("GROWTH"))
  X_SOCIETY(("SOCIETY"))
  classDef redo fill:#fde2c8,stroke:#d9822b
  classDef drop fill:#eeeeee,stroke:#999999,stroke-dasharray:4 3,color:#777777
  classDef tbd stroke-dasharray:4 3
  class BASE_Story redo
```
