---
id: BASE.Weights
name: 规则 AI 权重表
line: DRIVE
layer: L1
parent: 
upstream: []
downstream: []
code:
  - XWCore: World/AIRules
data:
  - AIRules.csv
backbones: []
refactor: 保留
status: 在跑
---

# 规则 AI 权重表

`AIRules.csv` 的权重与阈值；国策的倾向由国策登记进来：只存取、按文明立着的国策调值，不做判断。规则兜底各步、别国朝廷（`AICourt`）、个人决策（`AIDecisions`、`AIUtility`）、私下暗害、市民分配（`CityYields`）、文化扩边（`CityBorders`）、建筑岗位（`BuildingPosts`）、进步内容（`ProgressContent`）、国策、地图透镜与外交页都读它。

> 规则层要读这张表，所以它在骨架这一层；命名空间叫 `XWAIRules`，与表名对应。

## 新设计（待落地）

2026-10-23 自上而下重新设计（[游戏设计总纲](../../1-Canon/游戏设计总纲.md)）：国策这一类敕令改的就是犹格之国的方针（AI 按方针调权重）。

2026-10-16 重做设计牵动：新增 AI 权重：政体与方略的选择、婚配、提议与审批。

### 落地核对 6b（2026-10-24 用户定）

王的方针并进国策表（[敕令](敕令.md)「国策」）；方针、方略的发展倾向表跟着国策走。第一版落地 L3d-2（2026-10-25）已落地：原来的方针表与方略倾向表删了，并进国策表 `Policies.csv` 的 `Leans` 列（[政体](政体.md)「国策」）。

## 拥有的状态

`AIRules.csv` 的权重与阈值。

| 状态 | 说明 |
| --- | --- |
| 权重与阈值 | 类别 → 键 → 值（研究解锁 `ResearchUnlock` · 研究加分 `ResearchBonus` · 星的效果分 `ResearchEffect` · 产出权重 `YieldWeight` · 排产楼线 `LinePriority` · 阈值 `Threshold`）；产出权重六项（信仰并进神性以后 `EYieldType` 6 种）、阈值清单一行都不能少，读表时检查 |
| 国策的倾向（L3d-2） | 不在这里存：国策表 `Policies.csv` 由 `World/Policies` 读，经 `SetPolicySources` 登记一个来源（一个文明立着的国策的倾向；方针 2026-11-08 删，D2-2）；这张卡不回头调国策 |

文明立了哪几条国策存在文明的体制上（`FCivilization::Regimes.Policies`），不归这张卡。

## 规则

| 规则 | 说明 |
| --- | --- |
| 国策的倾向（第 5 步 5h 方略的倾向，L3d-2 并进国策表的 `Leans`） | 每条国策若干项「类别 键 ×系数」或「阈值 键 +数」（`ParseAdjustList` 解析）；文明立着这条国策就一直按它调规则兜底的权重与阈值；能调的阈值多了构筑神迹分 `WonderScore`、闯神迹队数 `MaxTrialTeams`、闯神迹距离 `TrialMaxDistance`（调用点已传文明） |
| 表的内容 | 一行一条「类别、键、值」：研究解锁（解锁种类含「体制」Regime、「敕令」Edict、「机构」Institution 3、「国策」Policy 1——后两行数值统一调第一组 11-12 补，原来没有，文化树干 0 分不研）、研究加分、产出权重、排产区域、阈值、挑体制；国策按国策表的 `AIWeight` 挑，不在这张表 |
| 决策框架的阈值（第一版落地 L8c3） | `KeepRatio` 0.5（双效用去掉远不如最好的）· `InertiaBonus` 1.3（惯性）· `TendencyFactorSpan` 0.25（倾向换乘数的幅度）· `GripMoodLine` 60 · `GripBoost` 30（劣势功能失控）· `AIRecordsPerPerson` 5（决策记录）；读的是[规则AI](规则AI.md)「决策框架」 |
| 挑体制（第 5 步 5b） | 2026-11-08 删（D2-7）：政体固定一套，类别 `RegimeLean` 与阈值 `RegimeNoNewCityPenalty`、`RegimeFewCities`、`RegimeManyCitiesFactor` 一起删 |
| `GetKeys` | 一类里写了的全部键（按名排序），跨表校验用 |
| 不判断 | 只存取、调值；规则兜底、市民分配、文化扩边都来读（解耦 J1 从规则兜底拆出） |

| 查询 | 规则 |
| --- | --- |
| `GetWeight` / `GetThreshold` | 传了文明就按它立着的国策调：系数先乘、加数后加，几条一起算；没立或里面没有这一项，原样返回表里的值 |
| `WeightedYield` | 一份产出按「产出权重」折成一个数（市民分配、文化扩边、城主排产共用） |

## 回合时序

无。

无。表在读表时载入，热重载走 `XWData` 的注册。

## 存档字段

无（文明立的国策存在文明的体制上）。

无。

## 测试

场景 `c-2-王的规则`、`c-3-城主的规则` 间接覆盖。

## 触碰的约束

`C0-09`

## 呈现需求

无。

## 挂起

