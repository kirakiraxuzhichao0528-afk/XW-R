<!-- 自动生成：py -3 Scripts/devdocs.py。勿手改，改卡片后重新生成 -->

# DRIVE · 驱动 · 框架图

框套框是父子系统；箭头从被依赖的系统指向依赖它的系统。虚线圆是别的组。橙色 = 重做，灰色虚线 = 删除，虚线框 = 待定。

```mermaid
flowchart LR
  DRIVE_Commands["指令层<br/>DRIVE.Commands"]
  DRIVE_LLM["大模型<br/>DRIVE.LLM"]
  DRIVE_Observation["观察层<br/>DRIVE.Observation"]
  DRIVE_PlayerInput["玩家输入与开发命令<br/>DRIVE.PlayerInput"]
  DRIVE_Replay["重放<br/>DRIVE.Replay"]
  DRIVE_RuleAI["规则兜底<br/>DRIVE.RuleAI"]
  X_SOCIETY -.-> DRIVE_LLM
  X_GODS -.-> DRIVE_RuleAI
  X_ECON -.-> DRIVE_RuleAI
  X_ECON(("ECON"))
  X_GODS(("GODS"))
  X_SOCIETY(("SOCIETY"))
  classDef redo fill:#fde2c8,stroke:#d9822b
  classDef drop fill:#eeeeee,stroke:#999999,stroke-dasharray:4 3,color:#777777
  classDef tbd stroke-dasharray:4 3
  class DRIVE_Commands redo
  class DRIVE_LLM redo
  class DRIVE_Observation redo
  class DRIVE_PlayerInput redo
  class DRIVE_RuleAI redo
```
