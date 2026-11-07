# three.js 工具链

用户 2026-11-01：「都下载，而且可以下更多工具链，让我们做个强大的 three.js 工具」。three.js 在本作的用途是**做模型与渲染效果、导回 UE**，地图与建筑仍在 UE 里跑（见当天日志「更正：three.js 的用途」）。现在的做法在 [美术工作流](../../4-Engineering/美术工作流.md)「three.js 低模」，规格在 [地图模型卡](../../3-Art/Visual/地图模型.md)。

## 口径

| 项 | 内容 |
| --- | --- |
| 目标 | `Scripts/three/lib.mjs` 现在只能用自带几何体「拼」：不能挖洞、屋顶靠手摆、楼群靠手排、导出后不检查。补上布尔、平面图（墙与屋顶）、布局、散布、植被、导出检查、顶点 AO、调参面板 |
| 不碰 | 顶点色加平面着色（`A1-02`）、调色板 `PAL`、尺度（`A0-03`）、导出格式（glb，厘米缩成米）、UE 导入脚本与母材质 `M_XWPrimVC`、UV0 动画标记 |
| 旧模型 | 已有的 251 个**不回头改**。美术升级排在低模之后（用户 10 月定），工具先做好，到美术升级时再用；新做的模型可以直接用 |
| 第三方库 | 已下载打包，清单与许可见 `Scripts/three/vendor/lib/README.md` |

## 参考（`C0-18`）

| 参考 | 借什么 |
| --- | --- |
| [three-bvh-csg](https://github.com/gkjohnson/three-bvh-csg) | 布尔：输入必须封闭；结果靠 drawRange 截取，导出前要转成普通几何 |
| [manifold](https://github.com/elalish/manifold) | 结果保证封闭的布尔、距离场转网格 |
| [straight-skeleton v1](https://github.com/StrandedKitty/straight-skeleton/tree/v1)、[str8 屋顶示例](https://github.com/matthewjacobson/str8) | 骨架顶点到外轮廓的距离直接当屋顶高度 |
| [CityEngine 形状文法](https://doc.arcgis.com/en/cityengine/latest/tutorials/tutorial-6-basic-shape-grammar.htm)、[cgajs](https://github.com/gromgull/cgajs) | 楼按「分层 → 分段 → 挂部件」写规则，同类楼结构相同、参数不同（`C2-03`） |
| [Townscaper 的 WFC 做法](https://discourse.threejs.org/t/building-a-high-performance-wave-function-collapse-solver-for-three-js/81704) | 按邻接规则排楼群 |
| [watabou 城镇生成器](https://github.com/watabou/TownGeneratorOS) | Voronoi 分街区（GPL，只借思路） |
| [glTF-Transform](https://gltf-transform.dev/cli) | 合并顶点、统计、简化 |
| [three.js 论坛：顶点色烘焙 AO](https://discourse.threejs.org/t/how-would-i-begin-to-bake-lighting-ao-into-vertex-color-data/48689) | 每个顶点打射线，按被挡住的比例压暗 |
| [ez-tree](https://github.com/dgreenheck/ez-tree) | 分枝算法 |

## 步骤总表

| 步 | 内容 | 用到的库 | 状态 |
| --- | --- | --- | --- |
| T-0 | 下载打包：13 个库（连依赖 21 个 npm 包）打成 `vendor/lib/` 9 个单文件 ESM（含依赖，许可原文在 `licenses/`）+ three r180 附加库 13 个；`vendor_fetch.py` 下载、`vendor_build.mjs` 打包；Node 里逐个试载，每个跑一次小运算 | 全部 | 完成（2026-11-01） |
| T-1 | **布尔**：`lib.mjs` 加 `cut(主体, ...刀具)` / `fuse(...)`，保留顶点色与 UV0 动画标记，结果转成普通几何再导出；三角形数检查；manifold 作后备（封闭性有问题时），再加 `sdf(距离函数, 范围, 步长)` 出有机形体 | bvh.js、manifold | 待定 |
| T-2 | **墙与屋顶**：平面图（二维多边形）→ `walls(平面, 墙厚, 高, 洞口)`（外扩内缩 + T-1 开洞）、`roof(平面, { 坡度, 出檐 })`（直骨架 + 外扩出檐）、`plinth(平面, 层数)` 台基 | clipper、straight-skeleton | 待定 |
| T-3 | **布局**：Voronoi 分地块 / 铺石板 / 裂纹；WFC 排区域周边一圈楼（先查 `city.mjs` 现在怎么排）；Cellular 噪声出卵石、色斑 | d3-delaunay、wfc、fastnoise-lite | 待定 |
| T-4 | **散布与植被**：按表面面积 + 噪声密度撒草、石、苔藓；ez-tree 低模化（减分段、叶团换凸包团、顶点色），接 `flora.mjs` | MeshSurfaceSampler、ez-tree | 待定 |
| T-5 | **导出检查**：`build_models.mjs` 导出后用 glTF-Transform 合并重复顶点，报告三角形数、包围盒、开放边（不封闭）、超出面数预算（`地图模型.md`「面数」）的件 | gltf-transform | 待定 |
| T-6 | **顶点 AO**：射线烘焙，乘进顶点色 RGB（A 通道是自发光 / 文明色开关，不动）；按模型开关、默认关 | bvh.js | 待定 |
| T-7 | **调参预览**：模型声明参数 → 预览页 lil-gui 滑块实时重建；GLTFLoader 读回导出的 glb，和代码建的并排对比 | lil-gui、GLTFLoader | 待定 |
| T-8 | 文档：美术工作流「栈」与「写一个模型」、地图模型卡、日志 | — | 待定 |

## 待定

| # | 问题 | 推荐 |
| --- | --- | --- |
| 1 | 先做哪几步 | T-5、T-1、T-7：都只在现有写法上加东西，马上能用；T-2 墙与屋顶对建筑提升最大，排第二批 |
| 2 | 远景 LOD 要不要由这边导出 | 不要：低模几百到两千面，用不上；真要的话 UE 自己生成 LOD |
| 3 | T-6 顶点 AO 开了会改变模型的观感 | 工具做好、默认关；开不开等美术升级时统一看（观感问题攒到最后） |
| 4 | 立体文字要字体文件（typeface json） | 用到时再下，下之前单独问 |

## 已知问题

| 问题 | 说明 |
| --- | --- |
| three-bvh-csg 每次运算打两行 `maxLeafSize` 弃用警告 | 它内部用了 three-mesh-bvh 的旧参数名，结果不受影响；T-1 包一层时压掉 |
| gltf-transform 不能处理贴图缩放 | 打包时把 ndarray-pixels（Node 版要 sharp）换成了报错的空实现；我们的模型只带顶点色，用不到 |
| ez-tree 默认参数一棵树约 1.6 万顶点（树枝）+ 6 千顶点（叶） | T-4 要按低模重配 |
| 网页里用这些库 | 只在 Node 里试过；预览页靠 importmap 解析 `three`，manifold 在网页里按相对路径取 wasm，T-7 时再核 |
