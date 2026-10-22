<!-- 自动生成：py -3 Scripts/devdocs.py。勿手改，改卡片后重新生成 -->

# 系统总框架图

六条线和线之间的依赖。箭头从被依赖的线指向依赖它的线，数字是跨线依赖的条数。
BASE 与 DRIVE 人人都用，只占一层，不画箭头。线之间流动的三种量（产出、理性、响动）见 `DevDocs/README.md`。

```mermaid
flowchart TB
  DRIVE["DRIVE · 驱动<br/>7 个系统"]
  subgraph Lines[" "]
    direction LR
    LAND["LAND · 横1 · 地块循环<br/>25 个系统"]
    YOG["YOG · 横2 · 犹格棋局<br/>14 个系统"]
    AGENT["AGENT · 横3 · 代行者<br/>10 个系统"]
  end
  OUTER["OUTER · 竖 · 外神谱系<br/>3 个系统（注入见 OUTER/注入矩阵）"]
  BASE["BASE · 底座<br/>32 个系统"]
  DRIVE ~~~ Lines
  Lines ~~~ OUTER
  OUTER ~~~ BASE
  LAND -->|1| YOG
  YOG -->|2| LAND
```
