# YI · 地块产出图标

> **这是工作稿**，不是规格。现行规格在 [`12-外壳与呈现`](../12-外壳与呈现.md)，冲突时以规格为准。

> 2026-09-20 立。把 Codex 交付的七张产出图标 PNG 接到地图上，**照搬文明6 的显示规则**。
>
> ⚠️ 这一卷**不改模拟规则** —— 只读 `ComputeTileYields`，同一种子跑出来的结果一个字不变。
> 设计理由在 [决策记录](../../系统设计-决策记录.md) 的「L9 · 游戏本体 UI」一节。

---

## 一、规则：先核实，再实现

用户口述的规则是「小图标代表 +1，到 +5 换成大图标」，并要求先确定。

 **核实结果：文明6 没有「大图标 = 5」这个档位。** 依据是 Civ6 的 UI 源码
`Assets/UI/WorldView/PlotInfo.lua` 里的 `GetPlotYields`，逐行读过：

```lua
local clampedYieldAmount:number = yieldAmt > 5 and 5 or yieldAmt;
local yieldType:string = YIELD_VARIATION_MAP[row.YieldType] .. clampedYieldAmount;
...
-- Variations are used to overlay a number from 6 - 12 on top of largest yield icon (5)
if yieldAmt > 5 then
    if yieldAmt > 11 then  table.insert(plots.variations, { YIELD_VARIATION_MANY, plotId });
    else                   table.insert(plots.variations, { YIELD_NUMBER_VARIATION .. yieldAmt, plotId });
```

| 产出值 | Civ6 画什么 |
| --- | --- |
| 0 | 不画 |
| 1–5 | `Yield_Food_1` … `Yield_Food_5` —— **五张各自预先画好的簇图**，不是把一个小图标重复 N 次 |
| 6–11 | 用 `_5` 那张，再叠数字变体 `Yield_Variation_6` … `_11` |
| ≥12 | 用 `_5` 那张，叠 `Yield_Variation_Many` |

另外两条一并照搬：

- **格上有区域且非市中心 → 整格不画。** `districtType ~= -1 and ~= CITY_CENTER` 直接 `return`。
 ⚠️ 这条**跟归属、视野都没有关系**，自己的区域一样不画 —— 区域产出由区域自己的 UI 呈现。
- **Civ6 不按归属过滤。** `GetPlotYields` 里没有 owner 检查，`InitYieldIcons` 遍历全图每一格；
 过滤发生在下游 `UILens.SetLayerHexesArea(..., Game.GetLocalPlayer(), ...)`，按**视野**遮罩。
 是「没探索过的看不到」，不是「别人的地看不到」。

⚠️ Codex 交付素材时写的那套「小=1 大=5」显示建议**已作废并改写**
（`Content/XW/ArtAssets/YieldIcons/资源表与使用说明.md`，原件备份在
`docs/.backup/20260920-产出图标显示规则改为实测Civ6/`）。

### 照搬不了的三处

| Civ6 | 我们 |
| --- | --- |
| 1~5 是美术预先画好的五张簇图 | 只有七张**单符号** PNG，簇位由代码排：1 居中 / 2 左右 / 3 品字 / 4 田字 / 5 梅花。⚠️ 观感与 Civ6 不会一样 |
| 数字叠加是图集贴图 | 用 Slate 字体画；≥12 画「多」 |
| 产出恒为整数 | `FYields` 是 float，**四舍五入**后分档。⏳ 小数原值等悬浮详情那一步 |

---

## 二、画法：Slate 自绘叠加层

现有 UI 全是 Slate C++（`Source/XW/Private/UI/SXW*.cpp`），没有 UMG，所以走 Slate。

 **整层只有一个控件**：`SXWTileYieldLayer`（`SLeafWidget`），几百个图标全在
`OnPaint` 里逐个 `FSlateDrawElement::MakeBox` 画出来，不是几百个子控件。

每帧：

1. `ULocalPlayer::GetProjectionData` 取一次视图投影矩阵。
2. 逐格 `FSceneView::ProjectWorldToScreen`，相机背后 / 屏幕外的跳过。
3. 产出值**按回合缓存**，不每帧重算。

 **视口像素 → Slate 本地单位**的换算没有去问 DPI 接口，而是
`本控件本地尺寸 / 视口像素` 自己量 —— 这个比值本来就等于 DPI 缩放，
且本控件按 Fill 铺满视口，自量比外部接口稳。

 **拉太远不画**的阈值也不是相机高度，而是**直接量一格在屏幕上有多宽**
（投影 0 号格心与它右移一个列间距的点，比较屏幕距离）：换镜头、换视场角、
换六边形半径都不用回来重调。⚠️ 用 0 号格当探针，斜视角下各处比例不同，是近似值。

### 素材走 PNG，不走 .uasset

`FSlateImageBrush` 可以直接吃磁盘上的图片文件，所以七张 PNG **不需要导入成 Texture2D**。

- 运行时用 `Content/XW/ArtAssets/YieldIcons/Runtime/` 下缩到 **256²** 的那份
 （原图 1254²，七张全尺寸 RGBA 约 44 MB 显存）。缩略图缺失时退回原图。
- ⚠️ **代价：打包后这批 PNG 不会自动进 pak。** 要在项目设置的
 「Additional Non-Asset Directories to Package」里加上那个目录，否则打包版本图标全空。
 ⏳ 本轮没有验证打包路径，PIE 与编辑器不受影响。

---

## 三、视角：自由视角 + 各文明视角（2026-09-20 用户定）

用户第一版方案确认后追加：「干脆做个视角切换吧，有自由视角和切换到不同文明视角」
「自由视角可以看到全世界产出」「视角这个做成 UI」。

| 视角 | 效果 |
| --- | --- |
| **自由视角**（句柄未设，默认） | 不过滤，看全世界的产出 |
| 某个文明 | 按该文明 `GetKnowledge()` 过滤掉 `Unexplored` 的格 |

 **不另立 `bFree` 布尔**：句柄未设就是自由视角。两个字段表示同一件事，迟早不同步。

### ⚠️ 状态放在 PlayerController，不埋进控件

`AXWDemoPlayerController::ViewpointCiv` 持有它，`SXWViewpointBar` 只负责显示与点击，
`SXWTileYieldLayer` 只负责读。

 理由：**视角是个比产出图标大的概念** —— 以后地形迷雾、单位可见性都要读同一个。
⚠️ 埋进某个 UI 控件里，别的地方就复用不了。这一条同时解掉挂起 **H-77**。

### UI：左上角竖排按钮列

```
视角
  自由视角（看全世界）
  克图格亚之民（克图格亚）
  <某文明>（犹格索托斯·玩家的神）
  …
```

- 用现成的 `SXWPanel` + `SXWButton(Kind=ListItem)`，当前项走 `bSelected` 高亮。
- 右下角是回合条、上方中间是提示条，左上角是空的。
- 信奉犹格的那个文明单独标「玩家的神」—— 用户要找的就是那一行。
- ⚠️ 文明会在无主之地上**随时诞生**，也会灭亡：名单**按回合**重收一次，
 句柄与显示名都比对过才重建控件（文明可以改名而句柄不变）。
- ⚠️ 当前视角的文明若已不在名单里（灭亡 / 读了别的档）→ **自动回退自由视角**。

### ⚠️ 已知的割裂感：切文明视角只有图标会消失

`XWCore/Private/World/TilePalette.cpp` 的 `ApplyFog()` **全工程零调用**，
渲染路径里也没有任何 `GetVisibility` / `IsExplored` —— **地图根本没有战争迷雾**（H-76）。

 所以切到文明视角时，没探索过的地方**地形仍然看得清清楚楚**，只是产出图标没了。
⏳ 等迷雾接进渲染，两者才会一起暗下去。⚠️ 这一条已当面告知用户，用户要求先这样做。

---

## 四、落地了什么

### 新增

| 文件 | 内容 |
| --- | --- |
| `Source/XW/Public/UI/SXWTileYieldLayer.h` | 叠加层控件声明；规则出处、三处照搬不了、视野与视角文明的限制全写在类注释里 |
| `Source/XW/Private/UI/SXWTileYieldLayer.cpp` | 簇位表、缓存、投影、绘制 |
| `Source/XW/Public/UI/SXWViewpointBar.h` / `Private/UI/SXWViewpointBar.cpp` | 左上角视角切换条 |
| `Content/XW/ArtAssets/YieldIcons/Runtime/T_Yield_*.png` | 七张 256² 缩略图（原件保留不动） |

### 改动

| 文件 | 改了什么 |
| --- | --- |
| `Public/Render/XWMapRenderer.h` `Private/Render/XWMapRenderer.cpp` | 新增 `TileTopZCache`（建图时逐格记顶面局部 Z）与公有 `GetTileIconAnchor()` |
| `Public/UI/XWStyle.h` `Private/UI/XWStyle.cpp` | 注册七个 `XW.Yield.*` 图片笔刷 + `YieldIcon(int32)` 取用；`static_assert` 与 `EYieldType::Num` 对齐 |
| `Public/Game/XWDemoGameMode.h` | 新增 `GetSimWorld()` / `GetMapRenderer()` 两个只读访问器 |
| `Public/Game/XWDemoPlayerController.h` `Private/Game/XWDemoPlayerController.cpp` | 新增 `ViewpointCiv`（未设 = 自由视角）+ 取用/设置；挂载产出图标层（ZOrder 5，压在 HUD 之下）与左上角视角条（ZOrder 10）；**Y 键**切图标显隐 |
| `Content/XW/ArtAssets/YieldIcons/资源表与使用说明.md` | 显示规则一节整段改写为实测的 Civ6 规则 |

### ⚠️ 两个名字很像但不是一回事

`AXWMapRenderer::GetTileWorldLocation()` 名字里带 World，**返回的其实是 Actor 局部坐标**
（只算行列偏移，从不乘 Actor 变换）—— 它的调用者 `RefreshMarkers` / `AddTileMesh`
写的都是实例的**相对**变换，所以一直没暴露问题。

 新加的 `GetTileIconAnchor()` 乘过 `GetActorTransform()`，返回真正的世界坐标，
能直接喂给 `FSceneView::ProjectWorldToScreen`。

### ⚠️ 顶面高度只能在建图时记

两条渲染路径算高度的方式完全不同：程序化网格路径可能走**平滑高度场**
（`SmoothHeights`），KayKit 路径走的是**层级**（`TierTopZ`）。
`GetTileTopHeight()` 那三档（平地/丘陵/山脉）**只对程序化路径的非平滑分支成立**。

所以 `TileTopZCache` 在两条路径里各填一次，事后算不出来。
⚠️ KayKit 路径记的是**层顶**，不是坡块下移之后的基座 Z —— 那个下移只为让素材两端咬合。

---

## 五、参数（⏳ 全是拍的，等实机调）

| 参数 | 初值 | 说明 |
| --- | --- | --- |
| 图标边长 | 18 逻辑像素 | ⚠️ 固定，不随产出数量缩放 |
| 轴间距 | 1.3 × 图标宽 | 多轴产出横向排开，整体以格心为中心 |
| 图标离顶面 | 40 cm | 世界单位 |
| 停画阈值 | 一格窄于 46 逻辑像素 | 拉远会糊成噪点 |
| 屏幕外余量 | 64 逻辑像素 | 免得边缘格子的图标半截被切时突然消失 |

---

## 六、验证状态

见 [Claude 开发日志](../../Claude开发日志.md) 2026-09-20 当轮条目。

⚠️ 按本条线的硬约束第 3 条：**界面的验证只有实机一条路**，
「编译通过 + 测试通过」对这一卷基本不说明任何事。
