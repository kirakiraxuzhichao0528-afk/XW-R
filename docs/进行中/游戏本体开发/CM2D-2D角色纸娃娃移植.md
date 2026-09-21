# CM2D · 2D 角色纸娃娃移植（Layer Lab「2D Minimal - Character Maker」1.0.7）

把一个 Unity 资产包移植进 UE，做成《虚无之前》可用的分层纸娃娃角色。
用户 2026-09-18 定的范围是**全量**：贴图 + 换装系统 + 16 个动画；
用途两条都要：**3D 世界里的 2D 角色**，以及**独立的捏人 / 换装界面**。

**源包事实**（解包后实测，不是从商店页抄的）：

| 项 | 数量 | 说明 |
| --- | --- | --- |
| PNG | 899 | 443 部件图 + 401 缩略图 + 55 UI/其它 |
| `.anim` | 16 | Idle / Walk / Run / Attack / Jump / Roll / Dead1-3 / Stun / Victory 等 |
| `.cs` | 23 | 运行时 + 编辑器脚本，**不可移植，只能重写** |
| `.prefab` | 2 | `Character.prefab` = 43 节点纸娃娃树 |
| `.unity` | 1 | `DemoScene.unity`，内含已 Auto Setup 完成的部件表 |
| `.asset` | 4 | `PresetData` + 3 个 TMP 字体 |

**三条定调**（详见 [决策记录](../../系统设计-决策记录.md) 2026-09-18 各条）：

1. 渲染底座用 **Paper2D**，不用自建 quad —— 部件像素尺寸各异，`PaperSprite` 自带尺寸与 pivot。
2. **不需要 UE 动画状态机** —— `_Controller.controller` 的 `m_AnimatorParameters` 为空，
   16 个状态之间没有任何过渡条件，原包就是代码 `Play("Idle")` 硬切。
3. 这套东西依赖 `UPaperSpriteComponent`，**只能进 `XW` 模块，不能进 `XWCore`**。

---

## CM2D.S1 资产入库

### 【方案】

- 还原后的源树放 `RawAssets/2DMinimal-CharacterMaker/`，连 `.meta` 一起留
  （prefab / PresetData 引用贴图靠 GUID，S2 要拿 `.meta` 里的 guid 建映射）。
- 写 `Scripts/import_2d_charactermaker.py`（UE Python，照工程既有 `import_kaykit_*.py` 的路子），
  导到 `Content/XW/CharacterMaker2D/`，保留源包的分类结构。
- 443 张部件图额外出 `PaperSprite`；401 张缩略图和 55 张 UI 图**只出 Texture2D**
  —— 它们是 UMG brush，各建一个 PaperSprite 就是 456 个死资产。
- 纹理设置跟源包 `.meta` 对齐（无 mipmap、sRGB、pivot 居中、100 PPU），
  外加一条自己的判断：压缩组用 **UserInterface2D（无压缩）**。
  这一条是针对画风定的 —— 全是黑描边加抗锯齿边缘的扁平矢量图，DXT5 在这种高对比边界上明显糊边。
  同理 sprite 用 translucent 材质而非 masked，masked 会把抗锯齿边缘硬切。
- `PixelsPerUnrealUnit = 1`（写在 `Config/DefaultEngine.ini`），1 源像素 = 1 uu，
  Unity 的 1.0 个单位 = 100 uu。**最终显示大小交给使用方用 Actor 缩放决定，不烘进资产**。

### 【验收】

- [x] 899 张 Texture2D 全部导入，0 缺失
- [x] 443 个 PaperSprite 全部建成
      ⚠️ **S3 时修正为 448**：`Common/Sprites/Other` 的 5 张（Bone / Gravestone / Ghost /
      Eye_Defeat / Eye_Stun）当初按目录判成「UI 图只要 Texture」，其实是角色身上的精灵。
- [x] 443 个 sprite 的 `SourceDimension` 与源 PNG 文件头（IHDR）逐一吻合，0 不符
- [x] 443 个 sprite **都有渲染几何**（actor bounds 非零，且控制组证明量法有效）
- [x] 纹理设置抽查：`TC_EDITOR_ICON` / `TMGS_NO_MIPMAPS` / sRGB
- [x] sprite 抽查：`ppu=1.0`、`pivot=CENTER_CENTER`
- [x] 脚本可重跑（幂等）：孤儿资产自动清理
- [x] 7 张代表性纹理导出回 PNG，与 `RawAssets` 里的源文件**逐像素一致**（含 alpha 通道）
      —— 覆盖 44×48 到 128×128、含 37×6 的极细弓弦
- [x] 肉眼看过导出的贴图：黑描边完整、抗锯齿边缘干净、透明背景正确
- [ ] **sprite 的材质渲染效果没看过**：translucent 对抗锯齿边缘的实际表现，
      要在编辑器里打开 sprite 资产看，或等 S3 组装出角色。
      ⚠️ 自动截图这条路不通 —— 命令行无头模式下 `SceneCaptureComponent2D` 拍不出画面
      （摆在画面里的控制组立方体同样全黑），见踩坑日志。

### 【实际落地】 2026-09-18

**899 Texture + 443 PaperSprite = 1342 个资产，S1 VERDICT: PASS。**
⚠️ 后经 S3 修正为 **448 个 PaperSprite（1347 个资产）**，原因见 S3。

改动：

| 文件 | 改动 |
| --- | --- |
| `XW.uproject` | 启用 `Paper2D` 插件 |
| `Config/DefaultEngine.ini` | 新增 `[/Script/Paper2D.PaperRuntimeSettings]`，`DefaultPixelsPerUnrealUnit=1.0` |
| `RawAssets/2DMinimal-CharacterMaker/` | 新增，954 文件 + 955 个 `.meta` |
| `RawAssets/.../_parsed/guid_map.json` | 新增，954 条 guid → 相对路径 |
| `Scripts/import_2d_charactermaker.py` | 新增，导入脚本 |
| `Scripts/verify_2d_charactermaker.py` | 新增，验证脚本（含控制组） |
| `Scripts/probe_papersprite_geometry.py` | 新增，探针脚本（定位问题用，可保留作参考） |
| `Content/XW/CharacterMaker2D/` | 新增 1342 个资产 |

**游戏核心（XWCore）这一步没有改动，C++ 一行没动。**

验证实测：

```
textures on disk : {'Character': 90, 'Common': 55, 'Parts': 353, 'Thumbnail': 401} (total 899)
sprites  on disk : {'Character': 90, 'Parts': 353} (total 443)
counts match     : True
dimensions checked : 443      dimension mismatch : 0      missing texture : 0
control DummySprite: set_sprite=True extent=38.7 x 41.0
sprites measured : 443        zero geometry    : 0
S1 VERDICT       : PASS
```

#### 一处教训：验证要有控制组，否则分不清「资产坏了」和「尺子坏了」

这一步报了两次假绿、又报了一次假红，三次都出在验证本身而不是资产上。
经过与避法见 [踩坑日志](../../踩坑日志.md) 2026-09-18 两条。

#### 顺带查清的两件事（S2 要用）

- **`PresetData.asset` 里没有 GUID**：预设存的是 `type`（PartsType 序号）+ `index`（类别数组下标）
  + 4 个染色目标的 RGBA。18 条 index 全部落在对应类别的实际图数范围内。
- **`DemoScene.unity` 里存着已 Auto Setup 完成的 `categories`**：18 个类别的渲染器绑定、
  按正确顺序排好的 sprite 数组、缩略图数组、以及 `canToggle` / `canChangeColor` / `colorTarget` / `isCommon`。
  ⭐ 这意味着 S2 **不必复刻** `PartsManagerEditor.cs` 那套扫描 / 排序 / 过滤逻辑去重新推导 index。

---

## CM2D.S2 层级与部件表

### 【方案】

分两步，先出**纯文本中间产物**再进引擎 —— 部件编号错位的表现只是「角色穿错装备」，
在画面上像美术问题，很难回溯；让数据先以可读、可 diff 的形式过一遍人眼，比编译完再查便宜得多。

1. `Scripts/unity_yaml.py` + `Scripts/parse_unity_charactermaker.py`（纯 Python，零依赖，不进 UE）
   读 `Character.prefab` / `DemoScene.unity` / `PresetData.asset` / `guid_map.json`，
   输出 `rig.json` / `parts.json` / `presets.json` 到 `_parsed/`。
2. C++ 类型（`XW` 模块）+ `Scripts/import_2d_cm_data.py` 灌成 UE 资产。

⭐ **部件表从 `DemoScene.unity` 读，不复刻 `PartsManagerEditor.cs` 的扫描排序逻辑** ——
场景里那份是原作者实跑 Auto Setup 的结果，是事实；复刻是重新推导，
要重新实现弩的 body/`_Down` 配对、弓的 Line 过滤、`OrdinalIgnoreCase` 排序，多一层出错机会。
详见 [决策记录](../../系统设计-决策记录.md) 2026-09-18 各条。

### 【验收】

- [x] 43 个骨架节点，父子闭合、0 孤儿、1 个根
- [x] 18 个类别、426 件可选部件、450 个精灵引用**全部解析**（0 未解析 GUID）
- [x] 25 个渲染器**全部映射到 prefab 节点名**（0 未解析）
- [x] 1271 个 UE 资产路径**在磁盘上逐一存在**（防止路径拼得像样却指向空气）
- [x] 10 套预设、180 个部件槽、40 项染色全部解析
- [x] 数字闭合：426 + 2（弓弦）+ 2（弩弦）+ 10（弩 `_Down`）+ 3（Skin 底图）= 443 张部件图
- [x] 解析器 13 项自检 + 导入端 13 项回读自检，全过
- [x] Build Succeeded；全量回归 **225 / 0**，与基线一致
- [ ] **没有在编辑器里翻看过这三个资产** —— 全部是脚本读数
- [x] ⚠️ **精灵引用的「内容」** —— S2 当时只验了数量（450）和抽查；
      ⭐ **已由 S3 补上**：十套预设逐节点比对，0 处不符。
      ⚠️ 同时 S3 暴露了 S2 的一处遗漏：骨架没导出 prefab 的默认精灵（见 S3）。

### 【实际落地】 2026-09-18

**43 节点骨架 + 18 行部件表 + 10 行预设表，全部检查通过。**

新增：

| 文件 | 说明 |
| --- | --- |
| `Source/XW/Public/CharacterMaker2D/XWCM2DTypes.h` | 3 个 enum + 5 个 USTRUCT，⚠️ 枚举序号与 Unity 钉死 |
| `Source/XW/Public/CharacterMaker2D/XWCM2DRigAsset.h` | `UXWCM2DRigAsset` + `FXWCM2DRigNode` |
| `Scripts/unity_yaml.py` | Unity YAML 子集解析器，零依赖，⭐ S4 解析 `.anim` 复用 |
| `Scripts/parse_unity_charactermaker.py` | 三个 JSON 的生成器，含 13 项自检 |
| `Scripts/import_2d_cm_data.py` | 灌进 UE 资产，含 13 项回读自检 |
| `Scripts/probe_datatable_api.py` | DataTable Python API 探测（连猜错两次后写的） |
| `Content/XW/CharacterMaker2D/Data/` | `DA_CM2D_Rig` / `DT_CM2D_Parts` / `DT_CM2D_Presets` |

修改：`Source/XW/XW.Build.cs` 加 `Paper2D` 公共依赖。

**游戏核心（XWCore）这一步没有改动。**

验证实测：

```
rig nodes 43/43   rig roots 1/1   rig nodes with renderer 36/36   Shadow alpha 0.333/0.333
parts rows 18/18  parts total 426/426   sprite refs in table 450/450
Bow renderer nodes in row True   Bow part 0 present True
preset rows 10/10  preset part rows 180/180  preset clamped rows 4/4
S2 DATA: all 13 checks passed
```

#### 一处教训：连猜两次 API 就该停下来写探测

UE Python 的 DataTable 写入连撞四个坑，每个坑都要重启一次编辑器。
经过与避法见 [踩坑日志](../../踩坑日志.md) 2026-09-18「UE Python 写 DataTable」。

#### 源包自身的两处数据陈旧（已按原包行为处理）

- **Arrow 的 15 个缩略图引用全部指向不存在的资源**，且数量 15 与实际 10 件对不上。
  → 直接丢弃不写进表（Arrow 不进捏人界面，没有任何地方读它们）。
- **四套预设的 Arrow 下标是 10，越界**。
  → 按 `PartsManager.cs:532` 回退到 0，同时把 `Index` / `UsedIndex` / `bClamped` 三个值都记下来。

推测作者原本 Arrow 有 15 件、后来删到 10 件，两处都没跟着更新。

---

## CM2D.S3 换装运行时

### 【方案】

`UXWCM2DCharacterComponent`（`USceneComponent` 子类）按 `DA_CM2D_Rig` 建组件树，
用 `DT_CM2D_Parts` 换装染色、`DT_CM2D_Presets` 套预设。移植自原包 `PartsManager.cs`。
另加一个薄 Actor `AXWCM2DCharacterActor` 用于摆进关卡和给验证脚本落脚。

⭐ 三条**照搬原包**的规则（不照搬会得到「看着像 bug、其实是行为不一致」）：
短数组回退下标 0、箭的节点级联动、头发/头盔三态切换。

⭐ 两处**与原包不同**（用户 2026-09-18 定）：互斥做进组件、Eye 参与染色。
详见 [决策记录](../../系统设计-决策记录.md)。

### 【验收】

- [x] 43 个节点建成组件树，路径与骨架逐一吻合
- [x] **36 个精灵节点全部有图**（可换的来自部件表，13 个不可换的来自 prefab 默认值）
- [x] **十套预设逐节点比对，0 处不符** —— ⭐ 这是第一次验证 S2 那 450 个精灵引用的**内容**
- [x] 短数组回退：装第 9 款弓，两根弓弦仍保有各自唯一的那张图
- [x] 箭的联动：装弓 → `Arrow` 显 `Bolt` 藏；装弩 → 反过来；换组时旧武器自动藏
- [x] 头发三态：无盔显 `Hair`／戴盔显 `Hair_Helmet`／关掉头发两个都藏；换发型时头盔版跟着换
- [x] 染色四组（含决定开启的 Eye）；⚠️ `Shadow` 的 alpha 0.333 在染色后仍保留
- [x] Build Succeeded；**S3 验证 30 项全过**；全量回归 **225 / 0**
- [x] **编辑器可用性**（S3 补做）：`BuildRig` 加 `CallInEditor` 出按钮，
      Actor 构造函数里默认指好三个数据资产 —— 拖进关卡点一下就能建。7 项自检全过。
- [ ] **画面仍然没看过** —— 全部是通过组件查询接口读回的数据。
      ⭐ 现在可以看了：内容浏览器 Settings 勾 **Show C++ Classes** →
      `C++ Classes/XW/CharacterMaker2D/XWCM2DCharacterActor` 拖进关卡 → 细节面板点 **Build Rig**。

### 【实际落地】 2026-09-18

**30 项验证全过。角色第一次真正拼了出来。**

新增：

| 文件 | 说明 |
| --- | --- |
| `Public/CharacterMaker2D/XWCM2DCharacterComponent.h` / `Private/….cpp` | 主组件，约 520 行 |
| `Public/CharacterMaker2D/XWCM2DCharacterActor.h` / `Private/….cpp` | 薄 Actor |
| `Scripts/verify_2d_cm_character.py` | 30 项验证 |

修改：`XWCM2DRigAsset.h`（加 `Path` / `DefaultSprite`，查找函数改为按路径 / 按精灵短名）、
`import_2d_charactermaker.py`（`Common/Other` 补建 PaperSprite，443 → **448**）、
`parse_unity_charactermaker.py`（导出 `path` 与 `defaultSprite`，自检 16 → **19** 项）、
`import_2d_cm_data.py`（写入这两个字段）。

**游戏核心（XWCore）这一步没有改动。**

#### 两处教训：都是「拼起来才暴露」的问题

1. **节点名不唯一**：分组节点 `Bow` 底下的精灵节点也叫 `Bow`，Unity 允许、UE 直接 Fatal。
2. **默认外观整条线没接**：角色建出来没有身体、没有头、没有影子 ——
   13 个节点的图只存在于 prefab 的默认值里，而 S2 漏掉了 `m_Sprite`。

两条的经过与避法见 [踩坑日志](../../踩坑日志.md) 2026-09-18 末尾两条。
⭐ 共同点：S2 当时只能验证引用的**数量**，内容与完整性都要等 S3 把东西真正用起来才暴露。

---

## CM2D.S4 动画

### 【方案】

原包 16 个片段是 372 条 Transform 曲线加 `m_Color.a`，`m_PPtrCurves` 全空；
Animator Controller 没有任何过渡条件。所以**不接 UE 动画系统**，自己存曲线、
按 Unity 的三次 Hermite 求值，`PlayAnimation(FName)` 硬切 —— 与原包行为一致。
详见 [决策记录](../../系统设计-决策记录.md) 2026-09-18 三条。

用户定：一个 AnimSet 装 16 个片段、组件自己 Tick 推进、动画事件挂多播委托。

### 【验收】

- [x] 16 个片段、372 条轨道、3536 个通道条目、4 个事件全部导入
- [x] 372 条轨道**全部指向骨架里真实存在的节点**
- [x] ⭐ **求值器交叉验证**：Python 侧独立实现一遍 Hermite，与 C++ 实际落到组件上的值
      比对 **1800 个通道采样，最大偏差 0.00002**
- [x] 绘制序的深度偏移在位置曲线下**没有被冲掉**
- [x] alpha 轨道驱动到精灵颜色（Dead1 的 Ghost 淡入）
- [x] `StopAnimation` 恢复骨架静态姿势
- [x] 469 个关键帧带非零切线，往返后仍在（没被压成线性）
- [x] Build Succeeded；全量回归 **225 / 0**
- [ ] ⚠️ **动画事件的委托没有被实际触发过**：事件派发在 Tick 里，
      而命令行 commandlet 不推进 Tick。逻辑写了、没跑过。
- [ ] ⚠️ **动作好不好看完全没验** —— 全是数值比对，没有任何人看过角色动起来。

### 【实际落地】 2026-09-18

**S4 验证 9 项全过，交叉验证最大偏差 2×10⁻⁵。**

新增：

| 文件 | 说明 |
| --- | --- |
| `Public/CharacterMaker2D/XWCM2DAnimAsset.h` | 曲线 / 轨道 / 片段类型 + Hermite 求值 |
| `Scripts/parse_unity_cm_anims.py` | 16 个 `.anim` → `anims.json`，11 项自检 |
| `Scripts/import_2d_cm_anims.py` | 灌进 `DA_CM2D_Anims`，6 项回读自检 |
| `Scripts/verify_2d_cm_anims.py` | 交叉验证，9 项 |
| `Scripts/probe_cm2d_anim_props.py` | 属性名探测（`in_slope` 找不到之后写的） |
| `Content/XW/CharacterMaker2D/Data/DA_CM2D_Anims` | 16 片段 |

修改：`XWCM2DCharacterComponent`（Tick、`PlayAnimation` / `StopAnimation` /
`SetAnimationTime`、事件委托、三个变换读取接口）、`unity_yaml.py`（**修了一个嵌套列表解析 bug**）。

**游戏核心（XWCore）这一步没有改动。**

#### 一处先于代码的修正：YAML 解析器漏掉了轨道路径

调研阶段统计出来的数字明显不对（只有 2 个路径、16 个关键帧）。
真因是 `unity_yaml.py` 对「列表项的第一个字段是空值、后面跟更深缩进块」这种结构
用 `indent + 2` 当子块缩进，把同级的 `path` 吞进了 `curve` 里。
⚠️ S2 没受影响（那边列表项第一个字段都带值，走的是另一条分支），但 S4 全靠这个结构。
修完重跑 S2 解析器确认 22 项仍然全过。

#### 两处教训

- **UE Python 剥掉 `In` 前缀**：`InSlope` 在 Python 里叫 `slope`。字段改名 `ArriveTangent` / `LeaveTangent`。
- **`FRotator` 的 Pitch 只有 [−90, 90]**：136.1° 读回来是 43.9°，交叉验证一度报 92.2 度的差。
  568 个欧拉关键帧有 75 个超过 ±90°。

两条都在 [踩坑日志](../../踩坑日志.md) 2026-09-18 末尾。

---

## CM2D.S5a 3D 世界里的 billboard 角色

### 【方案】

角色只在水平面内转向相机、始终竖直站立（HD-2D 那种做法），朝向用整体水平翻转表达。
详见 [决策记录](../../系统设计-决策记录.md) 2026-09-18 的四条，其中一条是**推翻 L8**。

⭐ 这套美术每个部件**只有一套图**（没有正面 / 侧面 / 背面），原包也完全不处理朝向
（`Player.cs` 一共 46 行，没有 flip、没有 direction）—— billboard 不是一个选项，是唯一能用的方式。

### 【验收】

- [x] 朝向计算在四个方位角下正确（−Y→0°、+X→90°、+Y→180°、−X→270°）
- [x] 相机高度不影响朝向（只看水平分量）
- [x] `FaceCamera` 后 Pitch / Roll 恒为 0 —— 俯视时角色不会躺倒
- [x] 翻转：`Scale.X` ±1 正确，翻转后部件的图没有丢
- [x] ⭐ **精灵材质确认是双面**（`TranslucentUnlitSpriteMaterial` 的 TwoSided
      继承自 `DefaultSpriteMaterial`）—— 负缩放不会让角色消失，不必另做材质
- [x] 尺寸：角色实测 **100.3 uu**，格子半径 115.47，比值 **0.87**
- [x] billboard 没有破坏换装与动画（预设仍能套、动画仍能播）
- [x] Build Succeeded；全量回归 **225 / 0**
- [x] **PIE 可用性**（补做）：`BeginPlay` 自动 `BuildRig`、`AnimSet` 默认值、`AutoPlayClip`。
      ⚠️ 必须有 —— `BuildRig` 建的是运行时组件**不存进关卡**，
      编辑器里点按钮建好的那套，PIE 一启动关卡重载就没了。10 项自检全过。
- [ ] ⚠️ **转着相机看的效果没人看过** —— 朝向数学对了，但"转起来是否自然"只能靠眼睛
- [ ] ⚠️ **朝左的角色没人看过**：材质双面已确认，但镜像后的观感（武器换手）要看了才知道

### 【实际落地】 2026-09-18

**S5a 验证 17 项全过。**

修改：`XWCM2DCharacterComponent`（`bBillboard` / `SetFacingRight` /
`ComputeBillboardYaw` / `FaceCamera` / `GetCharacterHeight`，Tick 里先摆朝向再求值动画）。
新增 `Scripts/verify_2d_cm_billboard.py`（17 项）。

**没有改动相机**（`bFreeLook` 保持 true），**游戏核心（XWCore）也没有改动。**

#### 一处更正：尺寸问题其实不存在

⚠️ S1–S4 的记录里一直写「角色约 70–80 uu，放进体素地图大概率偏小」，
那个数字**只算了身体和头，漏了头盔和影子**。
实测包围盒 **100.3 uu**，格子半径 115.47 —— 比值 0.87，**1:1 直接用就合适**。

---

## CM2D.S5b 捏人界面（首版）

### 【方案】

⭐ **这不是给玩家的捏人器，是给自己预制角色的工具**（用户 2026-09-18：
「用来建立一些默认存在的角色」）。所以首版虽只做「预览 + 分类 + 部件列表 + 换装」，
仍把**保存**一并做了 —— 没有保存，这个关卡捏完就丢，达不到它存在的目的。

- 独立关卡 `L_XWMaker` + `AXWCM2DMakerGameMode`
- 七格六边形平台（中心 + 六个邻居，用户选的排列），角色站中心
- Slate 面板浮在视口上，做法照搬开局向导（`AddViewportWidgetContent` + ZOrder）
- 保存：当前装扮 → 一条预设 → `authored_characters.json`

详见 [决策记录](../../系统设计-决策记录.md) 2026-09-18 末尾四条。

### 【验收】

- [x] 关卡 `L_XWMaker` 建成，GameMode 挂上（回读关卡资产确认）
- [x] ⭐ **往返验证**：十套预设逐一套上再导出，**150 个部件槽 0 处不符**
- [x] 导出结构：18 个部件槽 + 4 个染色目标
- [x] 卸下的类别导出成 −1（与原包预设里 −1 的含义一致）
- [x] Build Succeeded；全量回归 **225 / 0**
- [ ] ⚠️ **Slate 面板一次都没跑过**：它要真实的 PlayerController 和视口，
      commandlet 里没有。界面长什么样、点击有没有反应，**完全没有验证**。
- [ ] ⚠️ **JSON 落盘没跑过**：同上，要真实世界才能触发。
- [ ] ⚠️ 七格平台、灯光、相机取景**都没人看过**。

### 【实际落地】 2026-09-18

**后端 7 项检查全过；界面部分一次没跑过。**

新增：

| 文件 | 说明 |
| --- | --- |
| `Public/CharacterMaker2D/XWCM2DMakerGameMode.h` / `Private/….cpp` | 平台 / 角色 / 灯光 / 相机 / 保存 |
| `Public/CharacterMaker2D/SXWCM2DMakerPanel.h` / `Private/….cpp` | Slate 面板，约 330 行 |
| `Scripts/create_xw_maker_level.py` | 建关卡 |
| `Scripts/verify_2d_cm_maker.py` | 往返验证，7 项 |
| `Content/XW/Maps/L_XWMaker` | 关卡（几乎空的，内容全在 BeginPlay 生成） |

修改：`XWCM2DCharacterComponent` 加 `ExportCurrentAsPreset`。
**游戏核心（XWCore）没有改动。**

#### 一处教训：UE Python 的改名规律，一天踩了四次

`SubItem` 在 Python 里是 `SUB_ITEM`，`"SubItem".upper()` 查不到 ——
150 个槽位全报 `None`，看起来像导出坏了，实际是查表的键错了。
连同前三次（`b` 前缀、Rotator 参数顺序、`In` 前缀）汇总进
[踩坑日志](../../踩坑日志.md) 2026-09-18 末尾那条。

---

## 第二批 · 未开工

| 内容 | 说明 |
| --- | --- |
| 染色界面 | 4 个染色目标 + 调色板，美术已在 S1 导入（`picker_*` 10 张） |
| 预设翻页 | 十套预设，美术已导入（`preset_*` 4 张） |
| 动画切换 | 16 个片段，`button_animation_*` 已导入 |
| `authored_characters.json` → DataTable | 等真有角色存下来之后再写导入脚本 |
| 随机 / 重置 | `button_dice_white` / `button_reset` 已导入 |

### 遗留

- ⏳ 动画事件委托仍未实测（commandlet 不推进 Tick）。
- ⏳ **画面只被看过一次**（S3 的静态姿势，看出了武器躺平并已修）。
  动起来、转起来、朝左、捏人界面，都还没人看过 —— 用户 2026-09-18 说「最后一起看」。
- ⏳ 建筑上 2.5D 美术时，L8 关于「建筑做公告板会假」的顾虑要重新议。

---

## S5b 补丁 · 捏人关卡取景（2026-09-19）

首版实机后用户反馈「镜头太近 / 角色不在格子中间」。取景和落地原来都是手填的常数，
这次全部改成**量出来再算**。

### 落地：两头都量

| 量什么 | 怎么量 | 实测 |
| --- | --- | --- |
| 平台顶面 | `BuildPlatform` 里 `Tile->GetBounds()` 的 `Origin.Z + BoxExtent.Z` | `hex_grass` 盒子 −100 ~ 0，**顶面 Z = 0** |
| 角色脚底 | 建完骨架后 `GetVisibleBoundsWorldZ` 的下界 | 本地 **−18.69** |
| 落地偏移 | `AddActorWorldOffset(顶面 − 脚底)` | +18.69，脚底落到 **−0.00** |

⚠️ 角色**原点不是脚底**：原点在影子那一层，脚还在下面一截。
按原点对齐顶面必然浮空 —— 首版写死的 `Z = 20` 就是这么来的（碰巧只差 1.3 uu）。

### 取景：距离由占屏比反推

```
可见高度 = 角色高 / CharacterScreenFraction
距离     = 可见高度 / 2 / tan(CameraFOV / 2)
```

| 参数 | 默认 | 说明 |
| --- | --- | --- |
| `CharacterScreenFraction` | 0.25 | 角色占画面高度的比例，**调小=拉远** |
| `CameraFOV` | 35° | |
| `CameraPitch` | −12° | 俯角，未改 |

实测角色高 100.29 → 距离 **636**（首版写死 420），可见 401 × 713 uu。
七格平台横向占 600 uu，放得下。相机瞄 `(MinZ+MaxZ)/2 = 50.14`，不再瞄写死的 60。

⭐ 三个参数都是 `UPROPERTY(EditAnywhere)`，PIE 里能直接调，不用重编。

### 新增的组件接口

```cpp
// XWCM2DCharacterComponent.h
bool GetVisibleBoundsWorldZ(float& OutMinZ, float& OutMaxZ) const;
```

只数 `IsVisible() && GetSprite()` 的精灵节点。`GetCharacterHeight()` 改成调它，
落地与取景共用同一把尺，不再各写一份。

⚠️⚠️ **不能拿 `GetActorBounds` 代替**：没装备的武器和 Dead 组只是 `SetVisibility(false)`，
组件还在，照样被算进包围盒 —— 实测 **144.60 uu vs 可见的 100.29 uu，差 44%**。
照它取景相机会一直偏远、瞄点一直偏高。

### ⚠️ 仍未解决

「角色在格子中间」这条**大概率没解决**：落地只挪了 1.3 uu，说明首版本来就没真浮空。
两个未动的嫌疑（俯角 12° 把格顶压成窄边、影子是竖 billboard 而非平铺地面）
写在 `docs/Claude开发日志.md` 2026-09-19（续）条目里，平铺影子会动到角色骨架，
按约定要先核对方案。

---

## 弓弦染色（2026-09-19）

原包**没有**弦的颜色数据：四张弦的原图是纯白 (255,255,255)，
prefab 里 36 个 SpriteRenderer 的 `m_Color` 全是白色（只有 alpha 有 1 / 0 / 0.33333334），
染色目标只有 Skin / Hair / Eye / Beard。染深色是用户定的**主动偏离**。

```cpp
// XWCM2DCharacterComponent.h
UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "CM2D|Character")
FLinearColor BowstringColor = FLinearColor::Black;
static bool IsBowstringNode(FName NodeName);
```

涉及四个节点：`Bow_Line_Up` / `Bow_Line_Down` / `Crossbow_Line_Up` / `Crossbow_Line_Down`。

`BuildRig` 建组件时，弦取 `BowstringColor` 的 RGB，其余仍是白：

```cpp
const FLinearColor BaseRGB = IsBowstringNode(Node.Name) ? BowstringColor : FLinearColor::White;
Sprite->SetSpriteColor(FLinearColor(BaseRGB.R, BaseRGB.G, BaseRGB.B, Node.DefaultAlpha));
```

⚠️ **alpha 必须继续走 `DefaultAlpha`** —— 动画会改 alpha，写死会让淡入淡出失效。

⭐ 染色不会被后续流程洗掉，三条链路都查过：
`SetColorTarget` 保 alpha 改 RGB（弦不是染色目标，不会被选中）、
动画保 RGB 改 alpha、`ApplySprites` 只 `SetSprite` 不碰颜色。

**取值依据**：扫弓身贴图里 alpha>200 且 max(r,g,b)<90 的像素，
纯黑 (0,0,0) 出现 **2737 次**，是这套美术自己的描边色。不是拍脑袋挑的。

**验证**：`Scripts/verify_2d_cm_bowstring.py`，16 项全过 —— 四根弦 rgba=(0,0,0,1)、
其它节点仍白、Shadow 的 alpha 0.333 未被动、换 3 把弓后弦仍是黑。
⚠️ 画面没看过。

---

## ⚠️ 原包美术的两个既成事实（查明，不改）

### 手臂画在衣甲贴图里，57 件中有 23 件没画

骨架里**没有手臂节点** —— `HandRight` / `HandLeft` 是 `hasRenderer=false` 的纯分组节点，
只负责挂武器。身体本体 `Body.png` 只有 44×48，也没有手臂。
Chest 分类**只有一个渲染槽**（节点 `Chest`，57 张图）。

57 张衣甲贴图尺寸全是 78×70，但**不透明宽度**分成两群：

| 不透明宽 | 件数 | 含义 |
| --- | --- | --- |
| 41 | **23** | 只盖住身体，**没有手臂** |
| 45~52 | 12 | 小肩甲 |
| 59~63 | 22 | 肩甲 + 手臂 |

默认件 `FA_Chest_001_Silver` 正是宽 41 的。
⭐ 所以「换武器手还在、换衣服手没了」是原包美术如此，**不是导入丢了东西**。
用户 2026-09-19 定：**照原样保留**。

### 相机只在 BeginPlay 框一次

`SetupCamera()` 用开场那身装扮的高度（100.3 uu）算距离 636.1。
换上大帽子和长武器后角色涨到约 150 uu，又填满画面。
⏳ 用户定「之后改」，**挂起**。修法：换装后重算取景 + 死区防抖，俯角 −12° → −25°。

---

## CM2D.S6 地图上的纸娃娃（2026-09-21）

### 【起因】用户：「投放的角色在地图上还不可见啊」

查下来是**两件事叠在一起**，两件都做了。

### ⚠️⚠️ ① 白膜标记一直用错了高度（真 bug）

`AXWMapRenderer::RefreshMarkers()` 算高度用的是 `FlatHeight / HillHeight /
MountainHeight`（20 / 90 / 260）—— ⭐ 那是**程序化网格路径**的顶面高度。

⚠️ 但 demo 跑的是 **KayKit 路径**（`FXWNewGameConfig::bUseKayKitMeshes = true`），
那条路径的顶面是 `Tier × KayKitLayerHeight`，默认 `MaxTiers 7 × 100` → **0 ~ 700**。

| | 平地 | 丘陵 / 山地 |
| --- | --- | --- |
| `GetTileTopHeight()`（程序化） | 20 | 90 / 260 |
| KayKit 实际顶面（`Tier×100`） | 0 | 100 ~ 700 |
| 改之前把人摆在 | 60 | 60 |

⭐⭐ 于是**除了最低一层的格子，人、城、区域全部埋在地块柱子里** ——
⚠️⚠️ 而它不报错，表现就是「地图上看不见人」。城市多半建在低地，所以还看得见，
⭐ 人满世界乱走，于是最先被发现的是人。

**改法**：两条路径的正确顶面**建图时已经缓存在 `TileTopZCache` 里**
（产出图标那条路 `GetTileIconAnchor()` 早就在用），白膜层改成一起读它。
新增 `GetTileStandLocalZ()` / `GetTileStandAnchor()`，⭐ 水域取**海床**那一条也收进去，
⚠️ 让白膜层与纸娃娃层**共用同一条地面高度** —— 各算一遍迟早会错开。

顺带三处：

| 改了什么 | 为什么 |
| --- | --- |
| 白膜原点抬 `50 × 缩放` | ⭐ 引擎基础形状原点在**包围盒中心**，不抬就半截埋进地里 |
| 人的尺寸 0.25 / 0.5 → **0.6 / 0.9** | ⚠️ 格子半径 115，25 uu 的锥子俯视下是个点 |
| 区域 0.35 → 0.5 | 同上 |
| 神的高度 `MountainHeight + 900` → **全图最高顶面 + 900** | ⚠️ KayKit 的山最高 700，会戳到神身上 |

### ⭐⭐ ② 地图上**根本没有纸娃娃**（S5a 一直没接进游戏）

S5a 做出了 billboard 角色组件，S5b 做出了捏人关卡 —— ⚠️ 但**没有任何地方**
把模拟层的人接到 `AXWCM2DCharacterActor` 上。⭐ 游戏地图上能出现的只有四层白膜。

**新增 `AXWMapCharacterLayer`**（`Source/XW/{Public,Private}/Render/XWMapCharacterLayer.*`）：

- 遍历在地图上的人 → 每人一个 `AXWCM2DCharacterActor`
- 外观走 `FXWWorld::GetOrRollAppearance()`（外观旁表 H-12）+ `XWCM2DAppearance::ApplyToCharacter()`
- 位置走 `AXWMapRenderer::GetTileStandAnchor()`（⭐ 与白膜同一条高度）
- 一律播 `Idle`，`bBillboard` 开着

**三条设计**：

| | 做法 | 为什么 |
| --- | --- | --- |
| ① | **按人复用 Actor，不每回合重建** | ⚠️ `BuildRig` 一次建 43 个组件，50 人就是 2000 多个 |
| ② | **有上限**（`MaxCharacters = 120`） | ⚠️ 人会越来越多；⭐ 超上限时**白膜层保持开着**，多出来的人仍然看得见 |
| ③ | **摆不出来就退回白膜** | ⚠️⚠️ 素材缺失时宁可看见锥子，也不能「一个人都没有」 |

⭐ 调用方只有一个入口：`AXWDemoGameMode::RefreshView()`（开局 / 每回合 / 读档三处共用），
⚠️ 它按纸娃娃层的返回值决定 `Renderer->bDrawPersonMarkers`。

⚠️⚠️ **换世界（开新局 / 读档）必须 `ReleaseAll()`** —— ⭐ 句柄是「槽位 + 代次」，
新世界会把槽位从头再用，⚠️ 旧表里的句柄可能对上**另一个人**，
表现为「读档后有人顶着别人的脸」，⭐ 而这不报错。

### ⭐ 顺带新增一条控制台命令

```
XW.Turn.Step [回合=1]    让**正在跑的这一局**往前走几回合
```

⚠️ 与 `XW.Sim.Run` 不是一回事：那条自己另起一个世界、跑完就扔，**碰不到渲染器**。
⭐⭐ 而亚当那 50 个人是**第一回合**才投放的 —— 在那之前地图上只有他自己（还在海底），
⚠️ 没有这条命令就没法无头验证「人到底摆出来没有」。

### 【验证】 2026-09-21

- 编译：⭐ **绿**（`Build.bat XWEditor Win64 Development`，`Result: Succeeded`）
- 测试：⭐ **21/21 全过，0 失败**
- ⭐⭐ **无头实机**（`-game -NullRHI` 跑 `L_XWGame` + `XW.Turn.Step 10`）：

```
[XWMapCharacterLayer] 纸娃娃 1 个（地图上 1 人｜池子里闲着 0 个）   ← 开局只有亚当
[XWMapCharacterLayer] 纸娃娃 51 个（地图上 51 人｜池子里闲着 0 个） ← 第 1 回合投放之后
```

⭐ 51 = 亚当 + 投放的 50 个，**一个不少**；⚠️ 外观桥**零警告**（18 个槽全解析得到）。

| 时机 | 刷新耗时 |
| --- | --- |
| 第 1 回合（现生 50 个 Actor） | **464 ms**（一次性） |
| 之后每回合 | **14 ms** |

⭐ 14 ms 是先量了 30 ms 之后改出来的：脚底偏移**量一次存下来**（原来每回合对 51 人
各遍历 36 个精灵组件），外加**没挪窝的人不重设变换**。

### ⏳ 未完成 / 接手建议

- ⚠️⚠️ **画面没人看过** —— 无头模式证明的是「Actor 摆出来了、位置算对了」，
  ⭐ **不是**「看着对」。缩放、朝向、影子、与地块的比例都要真开编辑器看。
- ⏳ **走动没有动画**：人每回合是瞬移的，一律 `Idle`。要走路得在两个格子之间插值。
- ⏳ **失控者看不出来**：白膜层里失控者画大一圈，⚠️ 纸娃娃层没有对应表达。
- ⏳ **远看仍然很小**：满地图取景时一格才十几像素，⭐ 角色 100 uu ≈ 半格。
  要不要做「按镜头距离放大」（文明式）是个设计决定，**没做**。
- ⏳ `MaxCharacters = 120` 是**拍的**，⚠️ 上限附近的帧数没量过。
