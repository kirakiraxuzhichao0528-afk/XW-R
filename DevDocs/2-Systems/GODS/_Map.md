<!-- 自动生成：py -3 Scripts/devdocs.py。勿手改，改卡片后重新生成 -->

# GODS · 支撑 · 诸神 · 框架图

框套框是父子系统；箭头从被依赖的系统指向依赖它的系统。虚线圆是别的组。橙色 = 重做，灰色虚线 = 删除，虚线框 = 待定。

```mermaid
flowchart LR
  YOG_CivBirth["开局与建国<br/>YOG.CivBirth"]
  YOG_Faith["信仰<br/>YOG.Faith"]
  YOG_Gaze["神注视<br/>YOG.Gaze"]
  YOG_Gods["神<br/>YOG.Gods"]
  YOG_Oracles["神谕<br/>YOG.Oracles"]
  YOG_OuterGods["外神<br/>YOG.OuterGods"]
  YOG_CivBirth -.-> X_STORY
  X_COURT -.-> YOG_Faith
  X_SOCIETY -.-> YOG_Faith
  X_SOCIETY -.-> YOG_Faith
  YOG_Faith -.-> X_COURT
  YOG_Faith -.-> X_ECON
  YOG_Faith --> YOG_Gaze
  YOG_Oracles -.-> X_STORY
  YOG_OuterGods -.-> X_STORY
  X_COURT(("COURT"))
  X_ECON(("ECON"))
  X_SOCIETY(("SOCIETY"))
  X_STORY(("STORY"))
  classDef redo fill:#fde2c8,stroke:#d9822b
  classDef drop fill:#eeeeee,stroke:#999999,stroke-dasharray:4 3,color:#777777
  classDef tbd stroke-dasharray:4 3
  class YOG_CivBirth redo
  class YOG_Gaze redo
  class YOG_Gods redo
  class YOG_Oracles redo
  class YOG_OuterGods redo
```
