<!-- 自动生成：py -3 Scripts/devdocs.py。勿手改，改卡片后重新生成 -->

# 系统总框架图

四档十组和组之间的依赖。箭头从被依赖的组指向依赖它的组，数字是跨组依赖的条数。
驱动与底座人人都用，不画箭头。分组的来历见 `DevDocs/5-Flow/Plans/_Done/自上而下重新设计.md`，玩法见 `DevDocs/1-Canon/游戏设计总纲.md`。

```mermaid
flowchart TB
  subgraph T0["核心"]
    direction LR
    COURT["核心 · 朝廷<br/>7 个系统"]
    STORY["核心 · 剧情与记录<br/>2 个系统"]
  end
  subgraph T1["支撑"]
    direction LR
    ECON["支撑 · 经济<br/>15 个系统"]
    GROWTH["支撑 · 成长<br/>8 个系统"]
    SOCIETY["支撑 · 人与社会<br/>10 个系统"]
    NATIONS["支撑 · 国与国<br/>8 个系统"]
    GODS["支撑 · 诸神<br/>15 个系统"]
  end
  subgraph T2["驱动"]
    direction LR
    DRIVE["驱动<br/>6 个系统"]
  end
  subgraph T3["底座"]
    direction LR
    WORLD["底座 · 世界<br/>15 个系统"]
    META["底座 · 元系统<br/>2 个系统"]
  end
  T0 ~~~ T1
  T1 ~~~ T2
  T2 ~~~ T3
  COURT -->|1| GODS
  GODS -->|1| COURT
  GODS -->|1| ECON
  GODS -->|2| STORY
  GROWTH -->|1| COURT
  GROWTH -->|1| STORY
  SOCIETY -->|1| COURT
  SOCIETY -->|3| GODS
  SOCIETY -->|2| STORY
```
