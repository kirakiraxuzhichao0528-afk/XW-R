# M0.7 KayKit 堆叠地形与天空盒

⭐ 2026-09-15 因 `M0-网格与世界生成.md` 超过 60 KB，M0.7 整节切到本卷。
主文件保留索引。内容含堆叠地形的重叠块清理、天空盒接管关卡天空。

## M0.7 KayKit 堆叠地形：重叠块清理与天空盒接管 🔨 画面待验收

（2026-09-15，`Source/XW/Private/Render/XWMapRenderer.cpp` / `Public/Render/XWMapRenderer.h`）

### 顶块占用范围显式化：`TopBottomTier`

堆叠逻辑原先隐含假设「顶块只占 `Tier` 这一层，裙块从 `Tier-1` 起补」。
坡块打破了这个假设：素材本体是 −100..+100（下半截完整六棱柱基座、上半截坡面），
代码又把它整体下移一层（`TopZ -= LayerH`）才能咬合低侧，于是基座占掉了 `Tier-1`。

改法：新增局部变量 `TopBottomTier`，平地块为 `Tier`、坡块为 `Tier - 1`，随后两处都改用它——

```cpp
// 断崖裙块
for (int32 T = TopBottomTier - 1; T > LowestNeighborTier; --T) { ... }

// 临水陆地扎到海底：起点取「已铺几何的最低一层」
const int32 LowestPlacedTier =
    FMath::Min(TopBottomTier, FMath::Max(LowestNeighborTier + 1, 0));
float SkirtTopZ = TierTopZ(LowestPlacedTier) - LayerH;
```

⚠️ 第二处的 `FMath::Min` 是海岸闪烁的修复点：水邻居的 `NTier` 被 `FMath::Max(..., 0)`
抬成 0，Tier = 0 的海岸格因此算出的起点正好压在自己顶面上，凭空多铺一块完全共面的裙块。

### 隐藏关卡自带的天空件

- `HideLevelSkyActors()`：按类名隐藏 `SkyAtmosphere` / `VolumetricCloud`，
  按名字隐藏 `*SkySphere*`；由 `bXWHideLevelSky` 控制，只隐藏不删除，
  还原走 `RestoreLevelSkyActors()`（只还原我们自己隐的那些）。
  ⚠️ **2026-09-16 更正**：本节原先写「按类名隐藏 …/`ExponentialHeightFog`」，
  那是 09-15 收窄前的旧范围。现在关卡的
  `DirectionalLight` / `SkyLight` / `ExponentialHeightFog` / `PostProcessVolume`
  **一个都不碰** —— 那几个正是 `XWLook_*` 里要用的 demo 原件。
- ⚠️ **2026-09-16 删除**：这里原有一条 `UpdateGroundPlane()`（铺一张不透明地平面补
  「天空盒下半球的黑」，`XWGroundPlaneZ` 默认 −140）。**前提是假的**，
  整组参数与函数已于 2026-09-15 删除，见本卷「已废弃 · 天空与灯光的三次尝试」。

### 探针：`Scripts/probe_kaykit_overlap.py`

按「网格包围盒 × 实例缩放」还原每个实例真正占用的 Z 段，按六边形列分桶，输出
① 不透明块两两重叠的对数（含完全重合数）、② 同一列内的纵向缝隙数。
⚠️ 排除项：`KKD_`（装饰）、`_W` 后缀（水材质层）、河流水盒（`Cube`），
以及**按网格名排除 `hex_water`** —— 默认没挂水材质时它会落进普通地形层、没有 `_W` 后缀，
不排除会把「海底顶面到薄水面之间的海水」误报成 400 处缝隙。

### 验证（2026-09-15 实测）

| 项 | 修复前 | 修复后 |
| --- | --- | --- |
| 不透明块重叠对数 | 23（完全重合 10） | **0** |
| 同一列纵向缝隙 | — | **0** |
| 总实例数（32×20） | 942 | 924 |
| 顶块数 | 384 / 384 | 384 / 384 |

修复前的数字是**临时回退代码重新编译实测**的，不是推算。
`RunTests XW` **217 通过 / 0 失败**；`XW_CARVE violations = 0`、`badSlots = 0`。
⚠️ 画面观感（天空盒下半球、地平面、海岸是否真的不闪）**未目视确认**。

### ⚠️ 已废弃 · 天空与灯光的三次尝试（2026-09-15，同日全部推翻并删除）

原先这里有四整节，逐节记着「改用 `MI_XW_Skybox` + `DownColor?` 静态开关」
「天空预设下拉 21 条 `EXWSkyPreset`」「灯光预设 9 套 `GXWLightingPresets`」的做法。
⚠️ **这三条路线已于 2026-09-15 由用户拍板整条删除**（「天空盒/灯光只留最后 ok 的那一版」），
2026-09-16 压缩成本节 —— 留经过，不留做法，免得有人照着删掉的接口改代码。

**删掉了什么**（代码实测已不存在）：
`EXWSkyPreset`(21) / `EXWLightingPreset`(9) 两个枚举与预设表 · 自建的
天空盒 / 日光 / 天光 / 雾 / 后处理五个组件 · `UpdateSkybox()` / `UpdateLightingPreset()` /
`ApplySkyPreset()` / `LevelAlreadyHasSkybox()` / `UpdateGroundPlane()` · 15 个面板参数 ·
资产 `MI_XW_Skybox` · 脚本 `create_xw_skybox_material.py` / `verify_xw_skybox.py` /
`verify_xw_sky_presets.py` / `verify_xw_lighting_presets.py` /
`probe_skybox_demo.py` / `probe_skybox_presets.py` / `probe_skybox_textures.py`。

**每一轮错在哪**（教训已进 [踩坑日志](../踩坑日志.md)，这里只留一句）：
1. **自建 `MI_XW_Skybox` 打开 `DownColor?`** —— 前提「下半球是黑的」**从未被证明**，
   事后采样贴图发现底面本来就有画（`T_Skybox_v3_Day_1_D` 下面 `#8EBBD4`）。
   ⭐ 用户一句「你就不能完全使用 demo 里的参数吗」点破：**照示例做就是照抄**。
2. **天空预设 / 灯光预设两个下拉** —— 素材包 `SKy_1..20` 是 20 张天但一盏灯都没有，
   `Demo_1..20` 有完整灯光但全用同一张天，所以只能拆成两个独立下拉，组合并不等价于任何一张 demo。
3. **把 demo 的字段抄进 C++ 表** —— 雾有 12+ 字段只搬了 3 个
   （漏掉 `FogCutoffDistance`，默认 0 = 不截断，把 250 km 外的天空盒整个糊掉）；
   后处理 52 项差异只搬了 10 项。⭐ **抄字段的正确率没有上限保证。**

### ⭐ 现行做法：整张复制 demo 关卡（2026-09-15 定，至今有效）

`Scripts/create_xw_look_levels.py` **整张复制 demo 关卡**，只删场景道具，
灯光 / 雾 / 后处理 / 天空盒蓝图全是 demo 原件 → `/Game/XW/Looks/XWLook_*`（9 张）。
实测 **456 个可比字段与 `Demo_1` 逐一相同**。

- 渲染器**不建任何天空/灯光组件**，天空与灯光完全由关卡负责，**没有开关**
  （曾有过的 `bXWUseLevelLookAsIs` 也随合成路线一起删了 —— 现在这是唯一行为）。
- 唯一还做的事：`HideLevelSkyActors()` 隐藏**关卡模板自带**的
  `SkyAtmosphere` / `VolumetricCloud` / `*SkySphere*` 三类，由 `bXWHideLevelSky` 控制；
  关卡的 `DirectionalLight` / `SkyLight` / `ExponentialHeightFog` / `PostProcessVolume`
  **一个都不碰**。还原路径是 `RestoreLevelSkyActors()`，只还原我们自己隐的那些。
- 换观感 = 换关卡，不是点下拉。**保真优先于便利。**

**验证**：`Scripts/verify_xw_look_levels.py` **ALL OK** —— 456 个可比字段全同；
渲染器 `none built` / `none hidden`；先放进去的 `SkyAtmosphere` + `VolumetricCloud`
实测 `hidden = True`，demo 的日光/天光/雾/后处理 `none hidden`。
⚠️ 画面观感未目视确认。

### 水体预设：一条 = Stylized Water 的一个风格族（2026-09-15）

素材包本身按风格分族（`Materials/Presets/{Classic,Fantasy,Lightweight,Pirate,Retro}/`），
每族有 `MI_Water_X` / `_River` / `_Ocean` / `_Stencil` / `_Particle` / `_Underwater` / `_Waterfall`。
`EXWWaterPreset` 一条 = 一族；`ApplyWaterPreset()` 把**海面材质 + 河流材质**两栏填好。

> ⚠️ **2026-09-16 改**：`ApplyWaterPreset()` 不再写 `KayKitSeaBedDepth`，预设表删掉了 `SeaBedDepth` 列；
> 水深独立默认 **500**，`ClampMax` 400 → 1000；同时云稀疏度默认 47 → **0**。详见 [MF · 游戏外壳](../进行中/游戏本体开发/MF-游戏外壳.md) MF.0。
> 下表数字仍然成立，但含义变成**水深下限**。

| 风格 | `Shallow Damping Depth`（水深下限；2026-09-15 ~ 16 曾由预设直接填入） |
| --- | ---: |
| Lightweight | 100 |
| Classic | 250 |
| Fantasy | 300 |
| Pirate | 100 |
| Retro | 400 |

⚠️ 水深必须跟着风格走：水比 `Shallow Damping Depth` 浅，整片水都落在浅水阻尼区间，
吸收色与散射色基本不生效。旧的固定值 70 比最浅的一族还浅。

**新开关**「河流用 `_River` 变体」，⭐ 默认关。`_River` 的流动条纹靠**沿河走向的 UV**
（素材包用沿样条拉伸的 `SM_WaterRiver08`），而我们的河水贴在轴对齐 `Cube` 上是盒式 UV，
开了条纹方向与六边形边无关。关着时河流与海面共用 `MI_Water_X`。

**`MPC_GlobalEnvironment` 的太阳方向**：`M_StylizedWater` 的高光方向读全局参数
`Sun Light Direction`（默认 `(0,0,1)` 朝正上），demo 靠 `BP_SetStylizedSunDirection` 写它。
⭐ 由 **`UpdateWaterSunDirection()`** 负责（⚠️ 2026-09-16 更正：原先写在
`UpdateLightingPreset()` 末尾，那个函数已随灯光预设一起删除）。
现在改从**关卡里那盏 `DirectionalLight`** 取朝向 —— 换 `XWLook_*` 关卡时水面高光跟着走。
⚠️ 关卡里没有灯时该函数提前返回、什么也不写。
⚠️ python 无法读 MPC，所以写完在 C++ 里**读回并打日志**（`XW_MPCSUN`）供验证脚本核对。

**⚠️ 未做：细分水面网格**。曾经能生成正确几何（217 顶点 / 384 三角、平面、外接圆与
`hex_water` 一致），但法线恒为 (0,0,0)：python 绑定的 `StaticMeshDescription` 没有
`set_vertex_instance_normal`，而 `build_from_static_mesh_descriptions` 不代算
（`recompute_normals`、`fast_build=False`、调整设置顺序均无效；同一读法下
`hex_water` / `SM_WaterPlane_16` 法线正常，排除了读数问题）。
⭐ 生成的废资产与生成脚本 `create_xw_water_mesh.py` 均已删除。
替代方案：照 demo 改成**整张地图一块大水面**、直接用 `SM_WaterPlane_16`，待定。

**验证**：`Scripts/verify_xw_water_presets.py` 5 风格 × 2 开关 = **10 组全部 OK**；
`XW_MPCSUN wrote=(0.443,0.537,-0.718) readback=同值`；`RunTests XW` 217 通过 / 0 失败。
⚠️ 画面未目视确认；水深 70→100 会明显改变海色。

---

## ⭐⭐ 2026-09-16 收尾：美术方案已定稿

本卷是**改动经过**的流水记录。最终落地的方案（含 41 项面板参数全表、
验证基线与复跑方式、已知限制、体素版的四处冲突）整理在独立文档：

> **[美术方案 · 定稿](../美术方案-定稿.md)**

⭐ 接手美术相关的改动**先读那一份**；本卷保留下来是为了追溯「为什么变成现在这样」。

定稿后的状态一句话：地块用 KayKit 素材 HISM 堆叠，河流是**边属性**、
靠材质 OpacityMask 凿出河道再填水盒子，水体走 Stylized Water 五个风格族预设，
**天空与灯光完全由 `XWLook_*` 关卡负责**（渲染器只隐藏关卡自带的大气/体积云/天空球）。
