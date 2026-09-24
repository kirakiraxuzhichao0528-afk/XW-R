# MF · 游戏外壳（主菜单 / 开局设置 / 存读档 / 设置 / 暂停菜单）

> **这是工作稿**，不是规格。现行规格在 [`12-外壳与呈现`](../12-外壳与呈现.md)，冲突时以规格为准。
>
> ⚠️ 已知过期：同上。

> 2026-09-16 立。转入游戏本体开发后的第一个里程碑，**不属于 M9「玩家进场」**：
> 这一期没有玩家文明，开局后仍是**观察者模式**（用户定）。
> 设计理由在 [决策记录](../../系统设计-决策记录.md) 的「L9 · 游戏本体 UI」一节。
>
> ⚠️ 本卷 MF.0 ~ MF.6 已完成，其余为**方案**。
> 每个子步骤开工前再单独展开一次，确认后再动代码。

---

## 总方案（2026-09-16 用户确认）

### 已定的六条

| # | 决定 |
| --- | --- |
| ① | 界面用 **Slate C++** 写，不用 UMG 蓝图 |
| ② | 地图调试器迁进游戏后，**编辑器面板保留，只留批量统计**；参数表抽成两边共用的一份 |
| ③ | 水体预设**不再改写水深**，水深单独默认 500 |
| ④ | 存档**连规则参数一起存**；读到格式版本不兼容的存档**直接拒绝**（demo 阶段） |
| ⑤ | 默认观感关卡 `XWLook_DaySunny`（= 素材包 `Demo_1`） |
| ⑥ | 里程碑命名 **MF · 游戏外壳** |

### 视觉

墨黑 · 朱砂 · 赤金，霞鹜文楷，装饰版（双线描边 + 回纹角花 + 印章），样稿在 `docs/UI样稿/`。
 用户：「先服务于功能再服务于视觉」—— UI 在开发过程中产出，后面再优化。

### 子步骤

| # | 内容 | 状态 |
| --- | --- | --- |
| MF.0 | 默认值：水深 500 · 装饰云 0 | ✅ |
| MF.1 | 地基：前端关卡 + 游戏关卡 · 观感关卡流式加载 · Slate 样式表 · 角落版本号 · demo GameMode · 回合条 · 暂停菜单（提前） | ✅ |
| MF.2 | 主菜单：继续 / 新游戏 / 读档 / 设置 / 退出（二次确认）；天空盒背景 · 开局向导外框（三页占位） | ✅ |
| MF.3 | 设置：画面（分辨率 / 窗口模式 / 画质 / 垂直同步）· 界面缩放 · 自动存档间隔 | ✅ |
| MF.4 | 开局第一页：地图生成（迁移调试器，参数表抽到 XWCore；编辑器面板只留批量统计；真开局不校验起始点） | ✅ |
| MF.5 | 向导搬进游戏关卡；页序改为 地图 · 规则 · 美术；第三页「美术」（观感 + 24 项美术参数，左侧一条 + 右侧真 3D 地图） | ✅ |
| MF.6 | 开局第二页「规则」继续占位（用户定 A）；第一、三页「恢复默认」；记住上次的开局设置 | ✅ |
| MF.7 | 存档核心：`FXWWorld` 整体存读 + 格式版本号（临时入口 F5 / F9） | ✅ |
| MF.8 | 读档页 + 自动存档 + 继续游戏 | ✅ |
| MF.9 | 暂停菜单补齐：存档页（起名 / 覆盖）· 读档页；读档不影响开局向导（设置在 MF.3 已接上） | ✅ |

### 立项时读码查到的前提（2026-09-16）

- 调试器 `SMapGenDebugPanel` 是 Slate，用到的 `SSpinBox` / `SExpandableArea` / `SComboBox` 都在运行时 Slate 模块里。
 依赖编辑器的只有三处：批量统计用的 `FScopedSlowTask`、往编辑器关卡生成地图、编辑器样式。
- 观察者 GameMode 把开局参数写死了：地图 48×32、文明 6、每文明 4 人、栅格倍率 3、每秒 2 回合、600 回合停。
- 渲染器 `bUseKayKitMeshes` 默认关；关卡里没摆渲染器时，GameMode 生成的默认实例画的是白膜。
- 观察者调用 `BuildFromWorld(World->GetGenResult())` 时**没传** `GenContext`。连续高度分层要读 `GenContext->HexHeight`，
 ⏳ 现在是否退回了三档起伏，**未核实**；读档后同样没有 `GenContext`，MF.7 要处理。
- XWCore 有 35 处 `operator<<(FArchive&)`，5 个测试文件里有往返测试；但 `FXWWorld` **没有整体存读入口**，
 二十来个状态成员没接上（劳力分配、商路、道具、神性账本、泄漏队列、犹格权柄与屏障、响动、`SimulationStream` 等）。
 决策记录、战略状态、产能总账明确标着「不进存档」。
- 九张 `XWLook_*` 都**不是** World Partition 关卡（`Content/__ExternalActors__/` 下没有它们的目录，umap 里也搜不到 `WorldPartition`），
 可以作为子关卡流式加载。⚠️ 切换后要重跑渲染器的 `HideLevelSkyActors()` 与 `UpdateWaterSunDirection()`。
- `UPROPERTY` 的 `DisplayName` / `ClampMin` 等元数据**打包后不存在**，所以第二页的参数表也要手写，不能靠反射。
- 引擎默认地图仍是模板 `/Engine/Maps/Templates/OpenWorld`。

---

## MF.0 默认值：水深 500 · 装饰云 0 ✅

用户 2026-09-16：「记得以后 3D 地图生成默认海平面水深改成 500，装饰云的数量为 0」。

### 改动

| 文件 | 改了什么 |
| --- | --- |
| `Source/XW/Public/Render/XWMapRenderer.h` | `KayKitSeaBedDepth` 默认 100 → **500**，`ClampMax` 400 → **1000**，面板名去掉「由水体预设自动填」；`KayKitCloudSparsity` 默认 47 → **0**；`EXWWaterPreset` 各项显示名从「海底 N」改为「水深需 ≥ N」；相关注释改写 |
| `Source/XW/Private/Render/XWMapRenderer.cpp` | 预设表 `FXWWaterRow` 删掉 `SeaBedDepth` 列（实测值留在注释里，作为水深下限）；`ApplyWaterPreset()` 不再写 `KayKitSeaBedDepth` |
| `Scripts/verify_xw_water_presets.py` | 断言从「水深 = 该族预设值」改为「切换 10 组预设后水深**始终是 500**」 |
| `docs/美术方案-定稿.md` · `docs/实施记录/M0c-…` | 表格与参数默认值同步 |

⚠️ 为什么不能只改默认值：`BuildFromWorld()` 在海面材质为空时会先调 `ApplyWaterPreset()`，
新拖进关卡的渲染器永远会走到这一步。只改默认值的话，500 一生成就被冲回 100。

### 验证（本轮实跑）

| 项 | 结果 |
| --- | --- |
| `Build.bat XWEditor Win64 Development` | **Succeeded**（30 s，11 个 action） |
| `Automation RunTests XW` | **217 通过 / 0 失败** |
| `verify_xw_water_presets.py` | **ALL OK**：5 风格 × 2 河流变体 = 10 组，材质全对、水深全是 500.0；`XW_MPCSUN` 写回一致 |

⚠️ 未验证的两条：
- 画面没有目视确认：水深从 100 变成 500，海色会明显变浓。
- 已经摆在关卡里的渲染器实例，如果水深存过非默认值（比如被经典预设填成 250），会保留旧值，不会自动变成 500。
 哪些关卡里有这类实例、存的是什么值，这轮没查。

---

## MF.1 地基：关卡 · demo GameMode · 样式表 · 回合条 · 暂停菜单 ✅

### 与立项方案相比，开工前改过的地方（用户定）

- `L_XWGame` **不沿用**测试观察者，新写 `AXWDemoGameMode`。`AXWGameModeBase` 原样保留给测试关卡，`GlobalDefaultGameMode` 仍然指向它。
- 开局用**真开局** `InitializeNewGame`；地图照抄生成器默认的 **168×108**，种子是默认值 0。
- 回合**只有手动单步**，不做自动推进，也不设停止回合。
- **暂停菜单提前到这一步**（原排在 MF.9）；顶栏产出、响动表以后再做。

### 落地结构

| 位置 | 内容 |
| --- | --- |
| `Source/XW/XW.Build.cs` | Public 加 `Slate`、`SlateCore`；Private 加 `EngineSettings`（读版本号） |
| `Source/XW/XW.cpp` | `FXWGameModule`：只在 `ShutdownModule` 里注销样式表 |
| `UI/XWStyle` | `FXWStyle`：颜色令牌 `XWColors`、五档字号 `EXWFontSize`（10/12/14/18/30 pt）、三种按钮样式、面板与压暗笔刷。**第一次 `Get()` 时才建** |
| `UI/XWWidgets` | `SXWPanel`（背景模糊 + 墨底 + 双线描边 + 四角回纹）· `SXWButton`（主 / 次 / 列表项）· `SXWVersionLabel` · `SXWConfirmDialog` |
| `UI/SXWGameUI` | `SXWTurnBar`（第 N 回合 + 下一回合）· `SXWPauseMenu`（主页 / 光照列表 / 退出确认三页，Esc 逐层退） |
| `Look/XWLookSubsystem` | `EXWLook` 九项 + 中文名；`UXWLookSubsystem`（WorldSubsystem，只在 Game/PIE 世界建）用 `ULevelStreamingDynamic::LoadLevelInstance` 换关卡，`OnLevelShown` 时通知所有渲染器 |
| `Game/XWSessionSubsystem` | `FXWNewGameConfig`（MapGen / Look / bUseKayKitMeshes）；GameInstance 子系统跨关卡保存；`XWMaps::Front/Game` 路径常量 |
| `Game/XWDemoGameMode` | 读配置 → 挂观感 → 生成 → 真开局 → 延迟生成渲染器 → `BuildFromWorld(结果, GenContext)` → 镜头对中；`StepTurn()` 记耗时 |
| `Game/XWDemoPlayerController` | 挂回合条；→ 单步、Esc 开菜单；开菜单时切 UIOnly 并锁镜头，关掉恢复 GameAndUI |
| `Frontend/XWFrontGameMode` | 前端：无 Pawn；PlayerController 生成 `ACameraActor`（高 300、仰 8°），每秒转 0.5°；右下角版本号 |
| `Render/XWMapRenderer` | 新增 `OnLookLevelChanged()`、`bSkipBeginPlayRegenerate` |
| `Render/XWMapCameraPawn` | 新增 `bInputLocked` |
| `Tests/ShellTests.cpp` | `XW.Shell.Style` / `XW.Shell.Assets` / `XW.Shell.NewGameDefaults` |
| `Config/DefaultEngine.ini` | `GameDefaultMap=/Game/XW/Maps/L_XWFront` |
| `Config/DefaultGame.ini` | `ProjectVersion=0.1.0` |

**资产与脚本**

| 资产 | 生成方式 |
| --- | --- |
| `/Game/XW/Maps/L_XWFront`、`L_XWGame` | `Scripts/create_xw_frontend_levels.py`：空关卡、非 World Partition，GameMode 覆盖写进 WorldSettings，从磁盘读回校验 |
| `/Game/XW/UI/Fonts/FF_LXGWWenKai_{Regular,Medium}` | `Scripts/import_xw_ui_fonts.py`，源文件在 `RawAssets/Fonts/LXGWWenKai/`（v1.522 + `OFL.txt`）。⚠️ 必须用完整编辑器 `-ExecutePythonScript` 跑 |
| `M_KayKit_Palette`、`M_KayKit_Palette_Opaque` 的实例化标记 | `Scripts/fix_kaykit_material_usage.py`；三份材质生成脚本也已补上这一行 |

### 与方案不符、以落地为准的地方

1. **字体没以 .ttf 原文件放进 `Content/`**，而是导入成 FontFace 资产。
 引擎默认开着 `bMonitorContentDirectories`、`bAutoCreateAssets`、`bDetectChangesOnStartup`，散放的 .ttf 会被编辑器自动导入。
2. **角花没用 SVG**，改在 `SXWPanel::OnPaint` 里画线，原因同上。
3. **渲染器那两个私有函数没改成公开**，而是加了一个公开的包装 `OnLookLevelChanged()`，暴露面更小。
4. **加了 `bSkipBeginPlayRegenerate`**：KayKit 路径不往 `MeshComponent` 写网格，`BeginPlay` 里「没网格就按自身参数重建」永远会触发，
 GameMode 生成的渲染器会先白白生成另一张 168×108 的图。
5. **顺手修了 M0c 的材质标记**（用户定现在修，不挂起），见下。

### 修掉的 M0c 问题：地块在独立进程里会显示成默认材质

`-game` 日志：`Material ... missing bUsedWithInstancedStaticMeshes=True! Default Material will be used in game.`
编辑器（含 PIE）会在内存里自动补上这个标记，所以编辑器里看不出问题；独立进程和打包版里，所有 KayKit 地块都会显示成默认材质。
修复后再用 `-game -RenderOffScreen` 跑一次，**该警告 0 条**。

### 验证

| 项 | 结果 | 来源 |
| --- | --- | --- |
| `Build.bat XWEditor Win64 Development` | Succeeded | 本轮实跑 |
| `Automation RunTests XW` | **220 / 0**（217 + 新增 3） | 本轮实跑 |
| 两张关卡脚本 · 字体脚本 · 材质标记脚本 | 全部 ALL OK | 本轮实跑（材质脚本由用户在编辑器里跑，Claude 读日志） |
| `-game -RenderOffScreen` 启动 `L_XWGame` | 开局 585～670 ms（生成 ~300 · 真开局 2～4 · 渲染 ~300）；`LoadMap` 0.74 s；默认材质警告修后 0 条 | 本轮实跑 |
| PIE：画面、回合条、单步 | 用户确认「都可以」；第 2～6 回合每回合模拟 0.1～0.2 ms（开局地球近乎空，不代表后期） | 用户实机 + 日志 |
| 前端：天空盒背景、旋转镜头 | 用户确认 ok | 用户实机 |
| 暂停菜单、切换光照与天空 | 用户确认没问题（编辑器「停止」快捷键改掉后测的） | 用户实机 |

### 已知问题

- ⏳ **用户从编辑器点「独立进程运行」时窗口没弹出来**。用同样的启动参数、换成离屏渲染复现了两次，都能正常开局，没找到原因。
 猜测窗口被压在编辑器后面没抢到前台，**未证实**。
- ⚠️ **视口内 PIE 里 Esc 会被编辑器拿去停止运行**。用户已把自己编辑器的「停止」快捷键改掉；其他协作者要么也这样改，要么用独立进程测试。
- `C_Fog` / `C_SkyLight` 的线性曲线警告来自天空盒素材包本身，与本项目无关。

---

## MF.2 主菜单 + 开局向导外框 ✅

### 方案（2026-09-16 用户确认）

- 主菜单：初版是**左侧一竖列**；用户实机后改为**整组在窗口下方 —— 标题居中在上，按钮在下横向排开**（见下「布局修订」）。
- 菜单项：继续游戏、读取存档置灰（MF.8）· **新游戏**（朱砂主按钮）· 设置置灰（MF.3）· 退出游戏（二次确认）。按钮统一宽 260。
- 新游戏 → **三页向导外框**：页头「一 地图 · 二 美术 · 三 规则」、返回、上一步、下一步 / 开始游戏；三页内容先占位，
 「开始游戏」用默认配置进游戏。MF.4～6 只往里填内容。
- Esc：主页弹「退出游戏」确认，确认框里再按 Esc 取消；向导里 Esc = 返回主页（最后这条是 Claude 定的）。
- 代码放 `UI/SXWMainMenu`，由前端 PlayerController 挂上去。

### 落地

| 位置 | 内容 |
| --- | --- |
| `UI/SXWMainMenu.h/.cpp` | `SXWMainMenu`：主页 / 向导 / 退出确认 / 正在开局 四态；`OnPaint` 在左侧画一条宽 620 px、墨黑到透明的压暗带，保证文字压在亮天空上读得清；点空白处 `SetUserFocus` 把焦点拿回来，防止 Esc 失效。`SXWNewGameWizard`：`PageCount = 3`，页头可直接点跳页，占位页写明各自在哪一步接入 |
| `UI/XWStyle` | 新增笔刷 `XW.Brush.Seal`（朱砂底 + 淡米白描边） |
| `Frontend/XWFrontGameMode` | 前端 PlayerController 挂 `SXWMainMenu`，键盘焦点给菜单；`StartNewGame()`：开局配置重置为默认 → 显示「正在开局……」→ `SetTimerForNextTick` 再 `OpenLevel(L_XWGame)`，保证遮罩先画出一帧 |

⚠️ 向导放在前端只是临时宿主。MF.5 第二页要看真 3D 地图，到时再决定是把渲染器搬进前端，还是把向导挪进游戏关卡。
向导本身只抛 `OnBack` / `OnStart`，不认识任何关卡。

### 验证（本轮实跑）

| 项 | 结果 |
| --- | --- |
| `Build.bat XWEditor Win64 Development` | Succeeded |
| `Automation RunTests XW` | **220 / 0**（这一步没新增测试：界面逻辑只有翻页，需要实机点） |
| `-game -RenderOffScreen` 启动 `L_XWFront` | 观感加载正常；日志里没有 `LogMaterial` 警告、Ensure、`LogSlate` 警告 |
| 画面与交互 | ✅ 用户实机「都测试了 ok」：置灰提示、向导翻页、开始游戏跳转、回主菜单、Esc 退出确认 |

### 布局修订（2026-09-16，用户实机验收后）

用户：交互「都测试了 ok」；布局改成「在窗口最下方横向排开」「标题的位置在按钮的中上方，总体也是在窗口下方」。

- `BuildMainPage()`：外层 `SBox` 底部居中（距底 72）；竖排：印章 + 标题（居中）→ 与按钮行同宽的分隔线 → 横排五个按钮（宽 260，间距 16；「退出游戏」前隔 40，防误点）。
- 压暗带从左侧竖条（宽 620）改为**底部横条**（高 460，自上而下透明 → 0.5 → 0.82）。
 ⚠️ `MakeGradient` 的方向容易搞反：`Orient_Vertical` 是**左右**渐变（读 X），`Orient_Horizontal` 才是**上下**渐变（读 Y），已按引擎源码 `ElementBatcher.cpp` 核对。
- 验证：Build Succeeded；`-game -RenderOffScreen` 启动前端，没有警告；新布局用户确认「搞好了」。RunTests 这次没重跑：只改了界面布局，没有测试覆盖它。

---

## MF.3 设置 ✅

### 方案（2026-09-16 用户确认）

- 主菜单与暂停菜单的「设置」共用一个面板，分三页：画面（分辨率、窗口模式、画质、垂直同步）· 界面（界面缩放、语言）· 游戏（自动存档间隔）。
- **改完点「应用」才生效**；分辨率或窗口模式变了，弹「保留此显示设置？」，15 秒不点自动还原。
- 自动存档：默认**每 10 回合**，**保留最近 5 个**（用户定）。档位：关闭 / 1 / 2 / 5 / 10。
- 界面缩放：75% / 90% / 100% / 110% / 125% / 150%，默认 100%。
- 语言：中文 / 日本語（文化名 `zh-Hans` / `ja`），默认中文，点「应用」立即生效。选项名用各自的语言写、不参与翻译。**「恢复默认」不动语言**（用户定）。日语只覆盖外壳文字（`Content/Localization/Game/ja/Game.locres`）；游戏内容与布告仍是中文。
- Claude 定、用户同意的：所有选项用「‹ 值 ›」左右切换；不做帧率上限、音量、按键；编辑器内退出游戏时界面缩放还原；
 主菜单里整页切换，暂停菜单里替换中间面板。

### 落地

| 位置 | 内容 |
| --- | --- |
| `Game/XWGameUserSettings.h/.cpp` | `UXWGameUserSettings : UGameUserSettings`：新增 `UIScale`、`AutosaveIntervalTurns`、`AutosaveKeepCount` 三个 config 项；设值时吸附到最近档位；`LoadSettings` 读回后再校正；`ApplyNonResolutionSettings` 时顺带应用界面缩放和语言；`ApplyUIScale()` 写 `UUserInterfaceSettings::ApplicationScale`；`RestoreEditorUIScale()` 在编辑器内还原成 1。`Language`（config，只收 `zh-Hans` / `ja`，别的值落回默认）；`ApplyLanguage()` 打包版调 `FInternationalization::SetCurrentLanguage`，**编辑器内改走 `FTextLocalizationManager::EnableGameLocalizationPreview`**（直接切会连编辑器一起切）；`RestoreEditorLanguage()` 关掉预览。⚠️ 基类构造只会调基类版 `SetToDefaults`，所以构造函数里自己再设一遍默认值 |
| `UI/SXWSettingsPanel.h/.cpp` | 三页 + 底栏（恢复默认 · 返回 · 应用）。改动记在 `Pending`，「应用」在有改动时才可点；分辨率列表：全屏用 `GetSupportedFullscreenResolutions`，窗口用 `GetConvenientWindowedResolutions`，切换窗口模式后吸到新列表里面积最接近的一档；无边框窗口显示「跟随桌面」且不可调；15 秒确认走引擎自带的 `ConfirmVideoMode` / `RevertVideoMode`，倒计时用 Slate 的 `RegisterActiveTimer`，不依赖 World |
| `UI/SXWMainMenu`、`UI/SXWGameUI` | 两处的「设置」按钮点亮，新增 `EPage::Settings`；Esc 转给 `SXWSettingsPanel::HandleEscape()`（确认框在时 = 还原，否则 = 返回） |
| `UI/XWWidgets` | `SXWConfirmDialog::Message` 从参数改成属性，倒计时文字才能每帧刷新 |
| 两个 PlayerController | `BeginPlay` 时应用界面缩放和语言；`EndPlay` 调 `RestoreEditorUIScale()` 与 `RestoreEditorLanguage()` |
| `Config/DefaultEngine.ini` | `[/Script/Engine.Engine] GameUserSettingsClassName=/Script/XW.XWGameUserSettings` |
| `Tests/ShellTests.cpp` | 新增 `XW.Shell.Settings`：类已注册；默认值 100% / 10 / 5；档位吸附与越界；恢复默认 |

### 与方案不符、以落地为准的地方

- **编辑器内「应用」不改分辨率和窗口模式**，只应用其余项并存盘，也不弹 15 秒确认；画面页底部会显示提示。
 理由：编辑器里的视口不归游戏管，`ApplyResolutionSettings` 会去改 `r.SetRes`。
- **「保留个数」只存在设置类里，界面上没有这一项**（Claude 定）。用户给的是默认值，MF.8 真正存档时用到。
- 「返回」会直接丢弃没应用的改动，不再询问。

### 验证

| 项 | 结果 |
| --- | --- |
| `Build.bat XWEditor Win64 Development` | Succeeded |
| `Automation RunTests XW` | **221 / 0**（220 + `XW.Shell.Settings`） |
| `-game -RenderOffScreen` 启动前端和游戏关卡 | 两边都没有材质、Ensure、Slate 警告；游戏开局 571 ms |
| 设置存盘 | `Saved/Config/WindowsEditor/GameUserSettings.ini` 里出现 `[/Script/XW.XWGameUserSettings]` 节，值为 1.0 / 10 / 5 |
| 画面与交互 | ✅ 用户实机「都ok了」 |

---

## MF.4 开局第一页「地图」 ✅

### 方案（2026-09-16 用户确认）

- 把编辑器地图调试器迁进开局向导第一页；参数表抽成一份。
- 编辑器面板**只留批量统计**，用**生成器默认参数**跑（用户定 A；MF.6 有「记住上次」后再改读上次的参数）。
- 「文明数量」**不放进游戏页**（用户：「这个是测试用的」）。
- Claude 定、用户同意：数值用 Slate 数值框；改完停 0.25 s 后台线程生成、丢弃过期结果；向导四周边距收到 40。

### 读码前提

- 调试器原有 **74 个参数、16 组**（⚠️ 方案里写的「17 组」数错了，写测试时发现）。
- 预览着色 `XWMapGenDebug::BuildViewPixels` 本来就在 XWCore，14 种视图。
- **真开局用不上起始点，但原来的 `FWorldGenResult::Validate()` 仍要求起始点数 ≥ `CivilizationCount`**（默认 8）。
 已按用户定改掉，见下「真开局去掉起始点校验」。
### 落地

| 位置 | 内容 |
| --- | --- |
| `XWCore/Public/MapGen/MapGenParamTable.h` + `Private/.../MapGenParamTable.cpp` | `FMapGenParamEntry`（名称 / 读写 / 范围 / 整数）、`FMapGenParamGroup`；`XWMapGenParams::GetGroups()`（73 项 16 组，从编辑器面板原样搬出，本地化命名空间仍是 `XWMapGenDebug`）；`BuildStatsSummary()`（原面板那三行统计）；`XWMapGenDebug::GetViewDisplayName()`（14 种视图的中文名）。只依赖 Core |
| `XWCore/Public/MapGen/WorldMapBuilder.h` | `FWorldGenResult::Validate()` 加 `XWCORE_API` 导出（XW 模块要调） |
| `XWEditor/SMapGenDebugPanel.*` | 重写成只剩批量统计：张数、起始种子、「批量统计」按钮、报告区；删掉参数栏、预览、「在关卡中生成 3D 地图」；标签页改名「XW 地图批量统计」 |
| `XW/UI/SXWMapGenPage.*` | 左：「换个种子」「重新生成」+ 可折叠分组（▾ / ▸）+ 数值框；右：视图「‹ 名称 ›」、预览（`SScaleBox` 等比缩放，贴图 `TStrongObjectPtr` 持有）、状态（生成中 / 尺寸与耗时）、统计、开局校验（✓ 金 / ✗ 朱砂）。生成：`MarkDirty` 递增版本号 → 活动定时器等 0.25 s → `Async(ThreadPool)` 里生成 + 建图 + 校验 + 统计 → `AsyncTask(GameThread)` 回来，版本不是最新就丢掉 |
| `XW/UI/SXWMainMenu.*` | 向导三页改成 `SWidgetSwitcher` 常驻（翻页不重建）；第一页是 `SXWMapGenPage`，参数直接指向会话配置里的 `MapGen`；「开始游戏」要 `IsValidForStart()` 才能点，悬停显示原因；主菜单与向导新增 `Config` 参数；边距 72/64 → 40 |
| `XW/UI/XWStyle.*` | 新增数值框样式 `XW.SpinBox` |
| `XW/Frontend/XWFrontGameMode.cpp` | 把会话配置指针传给主菜单；`StartNewGame()` **不再重置**开局配置 |
| `XWCore/Private/Tests/MapGenParamTableTests.cpp` | `XW.MapGen.ParamTable`：73 项、16 组、名称不重复、默认值在范围内、每项读写往返且只改到自己、不碰文明数量 |

### 验证

| 项 | 结果 |
| --- | --- |
| `Build.bat XWEditor Win64 Development` | Succeeded。第一次链接失败：`FWorldGenResult::Validate` 没导出，补上 `XWCORE_API` 后通过 |
| `Automation RunTests XW` | **222 / 0**。⚠️ 第一次跑 221 / 1，失败的就是新测试里写错的「17 组」，改成 16 后通过 |
| `-game -RenderOffScreen` 前端与游戏关卡 | 两边都没有警告；游戏开局 730 ms |
| 画面与交互 | 2026-09-17 用户指示「直接进 MF.5」，按验收通过处理。⚠️ 用户没有逐项回报实机结果，下列几项没有得到明确确认：预览刷新、折叠、切视图、换种子、校验置灰、开局地图与预览一致、编辑器批量统计标签页 |

### 真开局去掉起始点校验（MF.4 内追加，2026-09-16 用户定）

用户：「真开局用不上起始点，那就去掉校验」；并同意 Claude 提的「改查亚当有没有地方降生」。

| 位置 | 改动 |
| --- | --- |
| `XWCore/Public/MapGen/WorldMapBuilder.h/.cpp` | 新增 `FWorldGenResult::ValidateForNewGame(const FMovementCostParams&)` 与无参重载（默认移动规则）：① 地图成形 ② 至少一块 `XWMovement::IsPassable` 的地，否则报「亚当无处降生」。**不查起始点**。原 `Validate()` 不动（直开局、测试观察者、`XW.MapGen.*` 测试仍用） |
| `XWCore/Private/World/XWWorld.cpp` | `InitializeNewGame` 改调 `ValidateForNewGame(MovementParams)`；`InitializeFromGeneration` 仍调 `Validate()` |
| `XW/Private/UI/SXWMapGenPage.cpp` | 第一页校验改调 `ValidateForNewGame()`（开局前还没有 `FXWWorld`，用默认移动规则，与世界初始值一致） |
| `XWCore/Private/Tests/WorldMapBuilderTests.cpp` | 新测试 `XW.World.ValidateForNewGame`：20×14 配 60 个文明 → `Validate()` 不通过、`ValidateForNewGame()` 通过；整图改成大洋 → `ValidateForNewGame()` 不通过且原因提到亚当 |

验证（本轮实跑）：Build Succeeded；RunTests **223 / 0**（`XW.CivBirth.*` 真开局相关测试全部通过）。

---

## MF.5 向导搬进游戏关卡 · 第三页「美术」 ✅

### 方案（2026-09-17 用户确认）

- **向导从前端搬进 `L_XWGame`**（用户选 B）：主菜单「新游戏」→ 游戏关卡的「开局设置」状态 → 向导 → 「开始游戏」直接用第一页生成好的地图真开局，不再生成第二遍。
- **页序改为「一 地图 · 二 规则 · 三 美术」**（用户：前两页就能用同一套 UI）。
- **美术只放 24 项美术向参数**（用户选 A）。
- **第三页布局**：左侧一条（宽约 520：光照与天空 + 参数分组）+ 窗口上下两条细条（页头 / 底栏）+ 右边露出 3D 地图。第一、二页保持整块面板。
- Claude 定、用户同意：参数改完停 0.4 s 重建；第一页改过参数才在进第三页时重建；光照与天空立刻切；枚举 / 开关用「‹ 值 ›」；镜头操作同游戏；开局设置里 → 键不推进回合；从暂停菜单回主菜单再「新游戏」时保留上次参数。

### 落地

| 位置 | 内容 |
| --- | --- |
| `Render/XWRenderParamTable.h/.cpp` | `FXWRenderSettings`：24 个字段（起伏 7 · 水域 11 · 装饰 4 · 地块 2）+ `ApplyTo(Renderer)`（含重新套水体预设）+ `FromRenderer()`；参数表 `XWRenderParams::GetGroups()`，条目分 Float / Int / Bool / Enum 四类，统一用 float 读写，枚举带选项名。水体风格只列 5 个风格族，不含「自定义」 |
| `Render/XWMapRenderer.h` | 新增公开的 `ReapplyWaterPreset()`：材质栏填过之后 `BuildFromWorld` 不会再自己套预设，运行时换风格必须显式调它 |
| `Game/XWSessionSubsystem.h` | 开局配置新增 `FXWRenderSettings Render`；新增 `RequestSetup()` / `ConsumeSetupRequest()`（读一次即清） |
| `Game/XWDemoGameMode.*` | `BeginPlay` 先 `PrepareScene()`（挂观感、生成渲染器但不画）；有「开局设置」标记就进开局设置并通知 PlayerController，否则（编辑器里直接运行本关卡）按会话配置立即开局。新增 `RebuildPreview(Context, Settings)`、`StartFromSetup(Context)`；开局时先应用美术参数再画地图；镜头只在第一次画图时对中 |
| `Game/XWDemoPlayerController.*` | 由 GameMode 调 `EnterSetup()` / `EnterGame()`（两者的 BeginPlay 先后没有保证，PlayerController 的 BeginPlay 里也补查一次）。开局设置：挂向导，Esc = 回主菜单，→ 不推进，镜头只在第三页解锁；开始游戏：卸掉向导、挂回合条、恢复暂停菜单 |
| `UI/SXWNewGameWizard.*`（从 `SXWMainMenu` 拆出） | 整块面板（第一、二页，`SWidgetSwitcher`）与「上细条 + 左侧一条 + 下细条」（第三页）两套布局按页切换；自身与布局容器用 `SelfHitTestInvisible`，右侧透明区的鼠标事件漏给视口。第三页预览：美术参数版本或第一页结果版本变了，停 0.4 s → 先让「重建中……」画一帧 → 下一轮发 `OnRebuildPreview`。每轮还调 `MapPage->FlushPendingGeneration()`（见下） |
| `UI/SXWLookPage.*` | 光照与天空「‹ 名称 ›」（点了立刻切观感）+ 状态行 + 24 项参数分组（▾ / ▸ 折叠，数值框或「‹ 值 ›」） |
| `UI/SXWMapGenPage.*` | 新增 `GetLatestContext()`、`GetResultRevision()`、`FlushPendingGeneration()` |
| `UI/SXWMainMenu.*` | 去掉向导页和 `Config` 参数；「新游戏」只抛 `OnNewGame`；遮罩文字改为「正在进入……」 |
| `Frontend/XWFrontGameMode.cpp` | `StartNewGame()` 改为置 `RequestSetup()` 后切到 `L_XWGame`，不再传配置给主菜单 |
| `Look/XWLookSubsystem.h` | `FOnXWLookSelected` 委托从 `SXWGameUI.h` 挪到这里（暂停菜单与第三页共用） |
| `Tests/RenderParamTableTests.cpp` | `XW.Render.ParamTable`：默认值等于渲染器类默认值；24 项、4 组；名称不重复；默认值在范围内；枚举选项数正确；每项读写往返且只改到自己 |

### 实现中发现、方案里没写到的

- **折叠起来的控件不跑 Slate 活动定时器**：第一页的「停 0.25 s 后发起生成」靠活动定时器。刚改完参数就跳到第三页的话，第一页被折叠，生成永远不会开始，第三页会一直等。
 所以第一页加了 `FlushPendingGeneration()`，第三页的向导每轮替它调一次。
- **「开始游戏」时再画一次地图**：第三页最后一次改动可能还在 0.4 s 的等待里，开局时先应用美术参数再画，保证开出来的就是面板上的值。代价是开局多 0.3～0.4 s。

### 验证

| 项 | 结果 |
| --- | --- |
| `Build.bat XWEditor Win64 Development` | Succeeded（一次通过） |
| `Automation RunTests XW` | **224 / 0**（223 + `XW.Render.ParamTable`） |
| `-game -RenderOffScreen` 前端 | 没有警告 |
| `-game -RenderOffScreen` 直接运行 `L_XWGame`（不经主菜单 → 走「立即开局」分支） | 生成 398 ms、真开局 4 ms、渲染 428 ms，没有警告 |
| 开局设置整条流程 | ✅ 用户实机。首测「改水体风格和水深没有变化」：风格是真 bug（见下「验收中修的缺陷」），水深是用户看错、实际有变化 |

### 验收中修的缺陷：运行时换水体风格画面不变（M0c 原有缺陷）

- **症状**：第三页换水体风格后，重建确实触发了（日志有「重建 3D 预览」），但水面还是第一次的风格。
- **根因**：`AXWMapRenderer::GetOrCreateKayKitLayer` 按 Key 复用实例层，水面层的 Key 只标了「是水面」（`_W`），没标是哪一种水材质。
 重建时复用了同名层，层上的动态材质实例还是第一次建层时的来源。河流水面层同理。编辑器面板上改水体预设也会中招。
- **修法**：复用已有层前，比对它材质的来源（动态实例的 `Parent`）是不是这次要用的材质，不是就重新创建动态实例并套上参数。
- **验证**：用户实机确认「换水体也 ok 了」。Build Succeeded。
 ⚠️ 曾加过一个回归测试 `XW.Render.WaterPresetSwitch`，按用户要求**已删除**（「别搞这个测试了，没意义」）。
 删除后在 MF.6 编译时重跑全量：**224 / 0**，与预期一致。

---

## MF.6 恢复默认 · 记住上次的开局设置 ✅

### 方案（2026-09-17 用户确认）

- 第二页「规则」**继续占位**（用户选 A：那些参数都还是没调过的占位值，等 M12 平衡阶段再说）。
- 第一页、第三页各有「恢复默认」，只恢复当前页；种子也恢复成默认的 0。
- 记住上次的开局设置：**只在点「开始游戏」时存**（用户定），游戏启动时读回会话配置。
- 编辑器批量统计改读上次参数：**不做**（用户定）。
- Claude 定：不新增测试；文件带版本号，不兼容就整份忽略。

### 落地

| 位置 | 内容 |
| --- | --- |
| `XWCore/.../MapGenParamTable.h/.cpp` | `FMapGenParamEntry` 加稳定键名 `Key`；宏把原来的本地化键（`"Seed"`、`"HexWidth"`……）同时用作键名。73 个键名无重复（改前用脚本核对过） |
| `XW/Render/XWRenderParamTable.h/.cpp` | `FXWRenderParamEntry` 同样加 `Key`，24 个键名无重复 |
| `XW/Game/XWNewGameConfigIO.h/.cpp`（新增） | `Save` / `Load`，文件在 `Saved/XW/LastNewGame.json`。格式为 `{ Version: 1, Look: "XWLook_…", MapGen: { 键: 值 }, Render: { 键: 值 } }`。读取时从当前配置（默认值）起步，只覆盖认得出的键，数值夹进参数表范围；版本不对或 JSON 坏了就整份忽略 |
| `XW/Game/XWSessionSubsystem.h` + `.cpp`（新增 cpp） | `Initialize` 里 `Load`；新增 `SaveLastConfig()` |
| `XW/Game/XWDemoGameMode.cpp` | `StartFromSetup` 里先存再开局（编辑器直接运行 `L_XWGame` 走的「立即开局」分支不存） |
| `XW/UI/SXWMapGenPage.cpp` | 顶部按钮行加第三个「恢复默认」：`*Params = FMapGenParams()` 并立即重新生成 |
| `XW/UI/SXWLookPage.cpp` | 「光照与天空」上方右侧加「恢复默认」：美术参数与观感回默认，并立即切观感、标记预览要重建 |
| `XW/XW.Build.cs` | 私有依赖加 `Json` |

### 验证

| 项 | 结果 |
| --- | --- |
| `Build.bat XWEditor Win64 Development` | Succeeded |
| `Automation RunTests XW` | **224 / 0**（没有新增测试；MF.5 删掉 `XW.Render.WaterPresetSwitch` 后数目回到 224） |
| 存读文件、恢复默认 | ✅ 用户实机后指示「可以进行下一项了」 |

---

## MF.7 存档核心 ✅

### 方案（2026-09-17 用户确认）

- **规则参数不进存档**（用户选 B）：读档时用代码当前值；存档带格式版本号，参数结构变了就拒绝读。等 M12 规则页真开放再补。
- 下一回合会读到的 AI 状态和上回合战报**要存**（Claude 提，用户同意）。
- 文件：二进制，魔数 + 版本 + 摘要 JSON + 世界状态。
- 验收测试 `XW.Save.RoundTrip`（用户批准新增这一项）。
- 临时入口：MF.8 之前没有界面，游戏里 **F5 快速存档 / F9 快速读档**，存到 `Saved/XW/Saves/Quick.xwsave`。

### 落地

| 位置 | 内容 |
| --- | --- |
| `XWCore/.../World/XWWorld.h` | `SaveStateVersion = 1`；`SerializeState(FArchive&, 可选的分段偏移表)`；`GetRuleParamsFingerprint()` |
| `XWCore/Private/World/XWWorldSave.cpp`（新增） | 存读入口。依次写：世界状态版本、规则参数指纹 → 生成结果（地图、起始点、地标、语义标签、大陆）→ 实体、城市、区域、神、回合管理、知识、理性池、道具、占位 → 劳力与改良、商路、渗透账本、魅力脏块、采集冷却 → 响动、犹格权柄与屏障、亚当、神性账本与散落神性、泄漏队列、战斗响动、上次建城回合、群体失控峰值 → AI 战略状态、劳力账本、上回合战报与守城报告 → 编年史 → 随机数流种子 → `bHumanEmergence`。读时版本或指纹不符直接 `SetError` 返回 false；读完用种子重新初始化随机数流，重挂回合钩子和地块变更委托 |
| `XWCore/Public/Core/XWArchive.h`（新增） | `SerializeSorted(Ar, TMap / TSet)`：存的时候拷一份按键排序再写；`FSortLess<T>`，`FName` 特化成 `LexicalLess` |
| `XWCore` 多处 `operator<<` | 新增：战报、守城报告、AI 战略状态、劳力持有、神性泄漏、语义标签（表）、`FMapOccupancy`（按键排序）。<br>改成排序写：城市注册表两张索引、城市工作分配、战略储备、人物技能与已过试炼、文明研究 / 投入 / 已达成加成、政策倾向、知识表与情报等级、战报里的集合。<br>`XWHandle.h` 加 `operator<` |
| `XWCore/Private/Tests/SaveTests.cpp`（新增） | `XW.Save.RoundTrip`：40×26 真开局跑 10 回合 → 两位神降临并在荒野建城 → 再跑 30 回合 → 存 → 读进新世界 → 立刻再存必须逐字节相同 → 两边各跑 30 回合，每回合比对快照，不一致时报出第一个不同的分段 |
| `XW/Game/XWSaveFile.h/.cpp`（新增） | 文件格式：`uint32 'XWSV'`、`int32 FileVersion = 1`、摘要 JSON 字符串（回合、文明数、保存时间、游戏版本、开局配置）、世界状态。`Save` / `Load` / `ReadSummary`（只读文件头，给 MF.8 列表用）。目录 `Saved/XW/Saves/` |
| `XW/Game/XWNewGameConfigIO.h/.cpp` | 拆出 `ToJson` / `FromJson`，「上次的开局设置」和存档摘要共用 |
| `XW/Game/XWDemoGameMode.h/.cpp` | `SaveGameTo(Path)`（开局设置里返回 false）；`LoadGameFrom(Path)`：先读进一个新世界，成功才替换；会话配置换成存档里的（保留本机的 `bUseKayKitMeshes`）；按存档的地图参数重新生成 `GenContext` 只用来画高度；切观感、套美术参数、重画地图与标记 |
| `XW/Game/XWDemoPlayerController.cpp` | 游戏中（非开局设置、暂停菜单没开）F5 / F9，屏幕左上角提示成功或失败 |

### 实现中发现、方案里没写到的

- **TMap / TSet 按内部顺序写出，同样的内容会写出不同的字节**：往返测试先报「占位」段不同，修了又报「城市」段不同，
 两次两边**总大小都相同**（60875 / 60875、61449 / 61449）—— 内容一样，只是原世界与读档世界的容器内部顺序不同，写出来的字节顺序不同。
 改成**所有无序容器按键排序后写**，同样的状态永远写出同样的字节，逐字节比对才有意义。
 这些表原本就有 `operator<<`，以前的往返测试只比读回来的字段，发现不了。
 ⚠️ 模拟本身没有因为顺序分叉：原世界内存里的顺序没变，读档世界是排序后的顺序，两边此后 30 回合逐字节一致。这只说明这个场景下没问题，不是证明模拟与顺序无关。
- 占位表 `FMapOccupancy` 直接存，没有从实体重建：少一条「重建」路径要维护，也不用担心重建逻辑与原世界的写法有出入。
- 生成上下文（`GenContext`）不进存档：读档按摘要里的地图参数重新生成，生成器是确定性的。
 本卷开头「读档后没有 `GenContext`，MF.7 要处理」一条就此处理。
 渲染器在上下文格数与地图对不上时自己退回三档起伏，不会越界。

### 验证

| 项 | 结果 |
| --- | --- |
| `Build.bat XWEditor Win64 Development` | Succeeded，无警告 |
| `Automation RunTests XW` | **225 / 0**（新增 `XW.Save.RoundTrip`） |
| 离屏直接运行 `L_XWGame` | 开局正常，无错误 |
| F5 / F9 实机 | ⚠️ 用户指示「可以直接进下一阶段」，**没有回报实机结果**；按完成处理 |

---

## MF.8 读档页 · 自动存档 · 继续游戏 ✅

### 方案（2026-09-17 用户确认）

- 读档页 `SXWLoadPage`：列出全部存档，新的在上；不兼容的置灰写原因、可删不可读；删除二次确认；双击读取；不做缩略图。
- 主菜单读档：会话里置读档请求 → 「正在读取……」→ 切游戏关卡 → 游戏模式读档；读失败退回主菜单并提示原因。
- 继续游戏 = 最新的一个可读存档（快速、自动都算）；没有时置灰。
- 自动存档：回合数能被间隔整除就存 `Auto_<回合>`，只留最新 5 个；存完闪一行提示。
- 用户定：**F5 / F9 保留**；**开局那一刻（第 0 回合）也自动存**；**读档页与暂停菜单共用一个控件**（暂停菜单在 MF.9 接）。
- 不新增测试。

### 落地

| 位置 | 内容 |
| --- | --- |
| `XW/Game/XWSaveFile.h/.cpp` | 新增 `EXWSaveCompat`（Ok / 损坏 / 文件版本 / 状态版本 / 规则结构）；摘要加 `Path`、`SlotName`、`Compat`。<br>`ReadHeader` 读完摘要后**偷看世界状态开头的版本号与规则指纹再 Seek 回去**，列表不读整个世界就知道能不能读；`Load` 要求 `Compat == Ok`。<br>新增 `ListSaves`（新的在前；摘要读不出的也列出，时间取文件修改时间）、`FindLatestLoadable`、`DeleteSave`、`PruneAutosaves`（按文件修改时间留最新 N 个）、`GetAutosaveSlotName`（`Auto_0010`）、`GetDisplayName`、`GetCompatText` |
| `XW/UI/SXWLoadPage.h/.cpp`（新增） | 面板：标题 · 列表（高 400，可滚动）· 删除 / 返回 / 读取。每行：名字 · 第几回合与文明数（不兼容时换成朱砂色原因）· 尺寸与种子 · 保存时间与游戏版本。行用 `SBorder` 做（`SButton` 会吞掉双击）。默认选中最上面一个能读的。`HandleEscape`：删除确认在时取消，否则返回 |
| `XW/UI/SXWMainMenu.h/.cpp` | 新增 `OnLoadSave` 事件、`Load` 页（宽 980）、`ShowNotice`（按钮行下方一行朱砂字）、`ShowLoading(文字)`。「继续游戏」每次回到主页扫一次目录，悬停显示「名字 · 第 N 回合 · 时间」；「读取存档」开读档页 |
| `XW/Frontend/XWFrontGameMode.h/.cpp` | 新增 `LoadGame(Path)`；与 `StartNewGame` 共用 `OpenGameLevel(遮罩文字)`；进前端时把会话里的提示交给主菜单 |
| `XW/Game/XWSessionSubsystem.h` | `RequestLoad` / `ConsumeLoadRequest`；`SetFrontEndNotice` / `ConsumeFrontEndNotice` |
| `XW/Game/XWDemoGameMode.h/.cpp` | `BeginPlay` 先看读档请求：读摘要把开局配置换成存档里的 → `PrepareScene` → `LoadGameFrom` → `EnterGame`；失败置提示并回主菜单。<br>新增 `TryAutosave`：`StartFromSetup` 末尾（第 0 回合）与 `StepTurn` 末尾调用；间隔为 0 或开局设置中不存；存完 `PruneAutosaves(保留个数)` 并让控制器弹提示 |
| `XW/Game/XWDemoPlayerController.h/.cpp` | 新增提示条 `ShowToast(文字, 是否错误)`：上方居中，3 秒后隐藏；F5 / F9 的结果从引擎调试字改成提示条 |

### 实现中定下的细节

- 编辑器里直接运行 `L_XWGame`（调试用的立即开局）**不存第 0 回合**，免得调试时往存档目录里塞档；之后按间隔照常自动存。
- ~~读档后会话里的开局配置换成了存档里的，之后点「新游戏」向导显示的是那份存档的参数~~ —— 用户定 B，MF.9 已改（见 MF.9）。
- 读档后继续走、回合数与已有自动存档重合时，直接覆盖同名文件。

### 验证

| 项 | 结果 |
| --- | --- |
| `Build.bat XWEditor Win64 Development` | Succeeded，无警告 |
| `Automation RunTests XW` | **225 / 0**（没有新增测试） |
| 离屏启动 `L_XWFront`、直接运行 `L_XWGame` | 无错误 |
| 实机（用户 2026-09-17，从日志核对） | 开局 → 第 10 回合自动存档 ✅ · F5 快速存档 ✅ · 读档 4 次 ✅ · 删除存档 ✅。读取是 F9 还是读档页，日志分不出 |
| 168×108 一次存档耗时 | **2～3 ms**，文件约 300 KB；读档 1 ms，读档后重建上下文与渲染约 390 ms —— 同步存档没有问题 |
| ⚠️ 实机发现：开局那一刻没有存档 | 开局是**第 1 回合**（`FTurnManager::StartGame` 置 `CurrentTurn = 1`），按间隔整除永远轮不到。MF.9 收尾时修：`TryAutosave(bOpening)`，开局这次不看间隔（自动存档关闭时照样不存），文件名 `Auto_0001`。**修后未实机** |

---

## MF.9 暂停菜单：保存游戏 · 读取存档 ✅（已编译、回归 225 / 0；用户指示收尾，**未实机**）

### 方案（2026-09-17 用户确认）

- 保存游戏用**存档页**（用户选 B）：名字输入框（默认「第 N 回合」）+ 已有手动存档列表；选旧档则覆盖（二次确认）。
- 读取存档复用 MF.8 读档页；**读档不重新加载关卡**，直接替换当前这一局。
- 暂停菜单读档**不确认**「未保存进度会丢失」；回主菜单 / 退出**不加**未保存提醒（用户定）。
- **读档不影响开局向导**（用户定 B）：读档用到的配置单独放一份，只给正在进行的这一局用。
- 不新增测试。

### 落地

| 位置 | 内容 |
| --- | --- |
| `XW/Game/XWSaveFile.h/.cpp` | 摘要加 `Name`（JSON 加字段，**不升文件版本**，旧档读出来为空）；`Save(..., Name)`；手动存档槽名 `Save_<年月日_时分秒>`（`MakeManualSlotName`，同一秒重名时加序号）；`MaxNameLength = 24`；`ListSaves(Out, 槽名前缀)`；`GetDisplayName` 先用 `Name` |
| `XW/UI/SXWSavePage.h/.cpp`（新增） | 标题 · 存档名输入框 · 列表（首行「＋ 新建存档」，下面只列手动存档）· 删除 / 错误提示 / 返回 / 保存（选中旧档时变「覆盖」）。选旧档把名字填进输入框；输入框回车 = 保存；名字清空按默认名存；覆盖与删除共用一个确认框。存成功由宿主关页，失败页面上显示「保存失败」 |
| `XW/UI/SXWLoadPage.h/.cpp` | 行抽成公开静态函数 `MakeSaveRow`，存档页共用；不兼容的行在回合数后面接原因 |
| `XW/UI/XWStyle.h/.cpp` | 新增 `EditableTextBox` 样式：墨底 + 淡金描边，悬停金、聚焦亮金。字体由控件自己设（样式表建立时字体资产可能还没加载） |
| `XW/UI/SXWGameUI.h/.cpp` | 暂停菜单加 `Save` / `Load` 两页（宽 980）、`CurrentTurn` 属性、`OnSaveGame` / `OnLoadSave` 事件；两个按钮去掉置灰；Esc 转给页面；退出确认文字改为「上次保存之后的进度不会保留」 |
| `XW/Game/XWDemoGameMode.h/.cpp` | `RunningConfig`：`StartWithContext` 时从会话拷一份，`LoadGameFrom` 时换成存档里的，存档 / 重画都用它，**不再改会话**。`PrepareScene(配置)` 改为传参；主菜单读档时用存档摘要的配置搭场景。去掉 `FindConfig`。新增 `SaveManual(已有路径, 名字)`、`SetRunningLook`、`GetRunningConfig`；`TryAutosave(bOpening)` |
| `XW/Game/XWDemoPlayerController.cpp` | 暂停菜单接 `CurrentTurn` / `OnSaveGame`（成功提示「已保存：名字」）/ `OnLoadSave`（成功关菜单并提示；失败菜单不关、朱砂提示）；切换光照改走 `SetRunningLook`（之后存档带上新观感）；提示条层级提到 200，盖在暂停菜单上面 |

### 验证

| 项 | 结果 |
| --- | --- |
| `Build.bat XWEditor Win64 Development` | Succeeded，无警告（改开局存档后再编一次，同样通过） |
| `Automation RunTests XW` | **225 / 0**（两次：MF.9 编完、修开局存档后各一次） |
| 离屏直接运行 `L_XWGame` | 两次均无错误 |
| 离屏启动 `L_XWFront` | ⚠️ **4 次里崩 2 次**，引擎渲染线程致命错误，见下方挂起项 |
| 存档页、暂停菜单读档、读档后向导参数、开局那一刻自动存档 | ⏳ **未实机**：用户指示收尾进入新阶段 |

### ⏳ 挂起：前端关卡离屏启动时偶发渲染崩溃

- **症状**：`-game -RenderOffScreen` 启动 `L_XWFront`，第 11 / 79 帧致命错误：
 `FAmbientCubemapCompositePS's required shader parameter FParameters::AmbientCubemap::AmbientCubemap was not set.`
 调用栈在 `FDeferredShadingSceneRenderer::RenderDiffuseIndirectAndAmbientOcclusion` 的环境立方体贴图合成 pass。
- **频率**：2026-09-17 共 5 次离屏启动前端：MF.8 那次没崩；MF.9 后 4 次崩 2 次（第 1、4 次），中间两次重试正常。
- **已排除 / 已知**：
 - 游戏关卡离屏启动从没出现过。
 - 用户实机窗口的日志（`Saved/Logs/`）里一次都没有。
 - MF.8 / MF.9 没有改任何渲染、观感关卡或材质。
- **推测（未证实）**：观感关卡后处理里的环境立方体贴图，在离屏模式下贴图还没就绪时就被渲染。
- **归属**：观感关卡 / 渲染设置，不是存读档。按「跨里程碑问题挂起」处理，没有继续追。
