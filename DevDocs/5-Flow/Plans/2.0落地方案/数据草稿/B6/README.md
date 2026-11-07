# B6 数据草稿

> 系统梳理 3 写，2026-11-08。**草稿，没进 `Content/`、没改代码。** 轮到 B6 那一棒时，把这里的文件搬进 `Content/XW/Data/` 与文字表、改下面列的读表代码。
> 依据：[内容-术式与装备](../../../方案草稿/世界模拟/内容-术式与装备.md)、[内容-术式重排](../../../方案草稿/世界模拟/内容-术式重排.md)（第十节用户答复）、[内容-星位清单](../../../方案草稿/世界模拟/内容-星位清单.md)、[D7-6 星位](../../../方案草稿/虚无之前2.0-D7-6-星位.md)、[世界构造](../../../方案草稿/世界模拟/世界构造.md)第十五节、[B6 方案](../../B6.md)、[汇总](../../汇总.md)第四节（第 29、30 条照推荐）；名字照[名词矫正](../../../方案草稿/名词矫正/) A、C、E、F（用户已定）。
> 数值都是占位（`C0-20`：落地前在模型里算，用户 11-05 定「供需账落地前再算」）。生成脚本在会话 scratchpad，没进仓库；表是脚本从上面几份 md 和现有表拼出来的，改了源头要重新对一遍。

## 一、文件

| 文件 | 替换或扩展哪张表 | 行数 | 说明 |
| --- | --- | --- | --- |
| `NeutralSkills.csv` | 替换 `Data/NeutralSkills.csv`（234 行 → 125 行） | 125 | D 15 · C 18 · B 22 · A 50 · S 20；领域 16 |
| `SignatureSkills.csv` | 替换 `Data/SignatureSkills.csv`（158 行 → 63 行） | 63 | 7 位神 × 3 种打法 × 3 条 |
| `Playstyles.csv` | 替换 `Data/Playstyles.csv`（27 行 → 21 行） | 21 | 删 Gaze、Torpor；加流派列 |
| `SkillEffects-changes.csv` | `Data/SkillEffects.json` 的 188 条怎么动（**不写 Ops**） | 188 | Keep 50 · Retune 47 · Rewrite 65 · New 26 |
| `Affixes-changes.csv` | `Data/SkillEffects.json` 的 `Affix.*` 怎么动 | 30 | 二级 15、三级 14，删 `Affix.Dot` |
| `Equipment.csv` | 替换 `Data/Equipment.csv`（9 行 → 11 行） | 11 | 加火枪、胸甲；按时代的料；词条池按流派 |
| `Resources-rows.csv` | `Data/Resources.csv` 只改 3 行 | 3 | 铜改战略资源；硝石、煤挂星 |
| `FallenLeafKinds.csv` | 替换 `Data/FallenLeafKinds.csv` | 8 | 删瘟疫列 |
| `ProgressTree.json` | 替换 `Data/ProgressTree.json`（58 颗 → 76 颗） | 76 | 树干 32 · 果实树枝 15 · 树叶树枝 29 |
| `Text-zh.csv` | 分进 `Text/zh-Hans/` 各表（文件头写了哪个前缀进哪张） | 1109 | 术式 188 × 5 字段、词条 29 × 2、装备、理性之叶 15、星 76 等 |

`AppeasementKinds.csv`（理性之叶 15 种）结构不动，只换名字，所以没放文件，名字在 `Text-zh.csv`。

## 二、要改读表代码的新列与新写法

| 表 | 新列或改动 | 读表代码 | 谁读 |
| --- | --- | --- | --- |
| 两张术式表 | 删 `SourceName`；加 `School`（Assault · Bulwark · Swift · Stratagem · General）、`Link`（ApplyBleed · ApplyBurn · ApplyControl · ReadBleed · ReadBurn · ReadControl · Stack） | `World/NeutralSkillPool.cpp`、`World/SignatureSkills.cpp` 的读表；`FSkillDef` 加两个字段；`XWConsoleCommands.cpp` 两处打印 `SourceName` 删 | 配装 +10%（B6-20）读 `School`；`Link` 现在只给面板和 AI 挑术式用，执行仍看 Ops |
| `NeutralSkills.csv` | `Origin`（Neutral · Reference）只是来历，代码可以不读 | — | — |
| `Playstyles.csv` | 加 `School` | 打法读表（`SignatureSkills.cpp` 附近） | 晋升挑打法时可按流派挑；界面不显示打法 |
| `Equipment.csv` | `Class` 改四类 Melee · Polearm · Ranged · Focus、防具空；加 `Era`、`School`、`StrategicResource` | `EGearClass` 8 → 4（`EquipmentTypes.h`）；`World/Aptitude.cpp`（擅长四类）；`Crafting.cpp` 料单按 `StrategicResource` 扣那一种 | 打造、擅长、配装 |
| `FallenLeafKinds.csv` | 删 `PlagueChance` | `World/Exploration.cpp` 落叶之地读表 | — |
| `ProgressTree.json` | 删 `constellations`、`layer`、`boost`；加 `kind`、`era`、`fruit` 与顶层 `fruits`；`unlocks.type` 加 `Institution` | `Progress/ProgressContent.cpp`、`ProgressTypes`；`Sequence.cpp` 的 `CanPromote` 读果实 | 研究、晋升、读表校验 |
| 词条 | 新键 `Affix.<Id>.Name` | 装备面板写「名字：效果」（界面在 C 段） | — |

## 三、怎么排的（草稿自己定的小处）

| 项 | 怎么排 | 依据 |
| --- | --- | --- |
| 参照补来的 26 条的 Id | 沿用率土参照 Id（`Skill.200834` 等），和现有 Id 的取法一样；现在表里没有这些 Id，不撞 | F 批写「落地时新开 Id」；沿用参照 Id 就是新开 |
| 中立池 S 级 20 条 | 现表里是「只有名字」的行，草稿当作参照补来（距离、目标、发动率取率土参照） | 术式重排第三节 |
| 术式的目标、发动率、吃什么属性 | 留下的照现在文字表；参照补来的取率土参照、「敌军」写「敌」 | — |
| 「先控再打」 | 记成 `ReadControl`（先控制、再打被控制的人） | 术式重排第三节联动表 |
| 打法 | 只留 `Playstyles.csv` 的 Id 给规则；文字表删 21 个 `Playstyles.*.Name` | F 批第二节（用户定不显示） |
| 装备的料 | 远古 4 份 / 40 金，古典 5 / 56，蒸汽 6 / 78（相邻 1.4 倍）；件数、奇珍照旧 2 | 定稿第五节「同类差距不超过 1.5 倍」 |
| 火枪、胸甲的四维 | 火枪 敏捷 3.2 · 力量 2.8（比弓高约 1.3 倍）；胸甲 耐力 3.6 · 力量 1.8 | 同类梯度平缓（`C2-03`） |
| 装备的词条池 | 直接把「本流派 + 通用」的 Id 写进 `Affixes2`、`Affixes3`，抽词条的代码不用改 | 术式重排第六节 |
| 星的花费 | 照 `Scripts/econ/model_world.py` 的 `FRUIT_COST` 累计摊开：到各颗果实要点的星合计 60 · 1380 · 11840 · 46440 · 159440（模型 60 · 1500 · 12000 · 46000 · 160000） | 模型-第一轮（准神果实 16 万）；模型现在科技、文化是一个池子，分开以后重算 |
| 星的时代 | 树干：科 1 ~ 3、文 1 ~ 3 远古；科 4 ~ 7、文 4 ~ 7 古典；科 8 ~ 12、文 8 ~ 12 蒸汽；禁 1 ~ 5 禁忌之学；文 13 ~ 15 众神；树枝跟挂点 | 星位清单第一、二节 |
| 准神果实 | 不另立树枝星，要的就是树干上的禁 2、禁 3、文 13 三颗（C 批「三根点完」的总称叫「容纳之仪」） | 星位清单第三节 |
| 敕令 | 星上不再挂敕令（92 条跟机构走） | D7-6 第五节「拿掉的星」、B7 |
| 宫务大臣府（文 1） | 花费 0，开局就亮 | D7-6「司礼监（开局）」 |
| 术式研究的星 | 泥板与芦笔（D）→ 秘符抄本（C）→ 贤者之塔（B，另要科 4 常备军，所以是古典）；A 级在科 9 印刷术，S 级在禁 1 禁断秘典（沿用 `Star.ForbiddenTome` 这个 Id） | 定稿第四节；C 批 |
| 精耕细作 | 并进原「骑手之路」「林地领主」的效果；营地那条去掉（牧场、营地并成牧猎场，B5-4） | D7-6 精耕；B5-4 |

## 四、还没定的分叉（大的不自己定）

| # | 分叉 | 草稿暂时怎么写 | 另一种 | 谁定 |
| --- | --- | --- | --- | --- |
| 1 | **古典装备挂铁还是马**：定稿只写「古典 3 种挂铁或马」 | 魔晶、重甲挂铁，法杖挂马 | 三件都挂铁，马不用 | 用户 |
| 2 | **长矛是远古**（定稿第五节）但「长矛与重甲」那颗星在科 4（古典） | 长矛挪到科 2 青铜冶炼，和匕首、剑盾一起；科 4 那颗只剩重甲，**名字「长矛与重甲」就不对了** | 那颗星改名「重甲」；或者长矛照旧在科 4、改成古典 | 用户（名字是 C 批定的） |
| 3 | 魔晶、法杖是古典（定稿第五节）但原来挂在远古的术式星上 | 都挪到贤者之塔（B 级那颗，另要科 4） | 另立一颗古典的「法器」树叶星 | 主会话核 |
| 4 | **四条短线的蒸汽楼**（粮仓、船坞、斗场、舞台）挂哪颗星 | 没挂（B5 说名字和效果出装备清单前补，还没补） | 粮仓挂轮作与新犁、船坞挂铁路与汽船、斗场和舞台挂印报传闻 | B5 补名字时一起定 |
| 5 | **血槽、余烬**两条词条要分开算流血、燃烧的伤害；现在伤害结算只有一种「持续伤害」（`SkillEffects.json` 的 `Affix.Dot` 注：装备重核时用户定甲，伤害结算不分燃烧） | 照 E 批分成两条（新 Id `Affix.BleedDot`、`Affix.BurnDot`） | 并回一条「持续伤害 +10%」，二级少一条（猛攻、谋略各 2 条） | 用户（推翻过旧决定） |
| 6 | 「火器战法」解锁「火枪的词条池」：词条池现在按流派、所有装备一样 | 写成能力 `MusketAffixes`：没点这颗，打出的火枪不带二、三级词条 | 换成别的效果（例如火枪打造少一份硝石） | 主会话核 |
| 7 | 落叶之地「迷路」：原来是多站一回合，一回合一年以后没意义 | `LostChance` 改义：找入口没过时迷路，这一年回不了城 | 删掉迷路，只留掉神性 | 主会话核 |
| 8 | 新能力、机构、国策、楼的 Id 是占位 | `Institution`：`Chamberlain` 等 12 个；`Policy.Land` · `Policy.Commerce` · `Policy.Military` · `Policy.Peerage`；楼的标签 `Unlock.Battery` · `Unlock.Armory` · `Unlock.PrintHouse` · `Unlock.SteamForge` · `Unlock.Exchange` · `Unlock.SkyWatchTower` · `Unlock.PrayerHall` · `Unlock.LeafAltar`；能力 `ScoutFallenLeaf` · `MasterAndDisciple` · `BuildPathWonder` · `BuildPathWonderClassical` · `FasterCopy` · `SteamTravel` · `FasterSeaRoutes` · `CraftMythicGear` · `LeafCallingPlus` · `GodWarAscent` · `PactAgainstOuterGods` · `ExpeditionShub` · `GodWarMobilize` · `EarlyCivContact` | — | 机构等 B7-1、国策等 D7-2c 落表、楼等 B5-1；搬表时对一遍 |
| 9 | 神迹营造两颗各开哪几座神迹 | 写成能力，不列神迹 | 照 D7-6 把 18 座分到两颗 | B9（众神）与 B2（神迹）定神迹表时 |

## 五、这份草稿没做的

| 项 | 为什么 | 落地时 |
| --- | --- | --- |
| 188 条术式的 Ops（`SkillEffects.json`） | 体力活，按 `SkillEffects-changes.csv`：Keep 不动、Retune 改数、Rewrite 与 New 照 `Text-zh.csv` 的 Effect 写 | B6-18 |
| 29 条词条的 Ops | 新 6 条、改 4 条，见 `Affixes-changes.csv` | B6-23 |
| 怪物表 `Monster.RotWolf` 的疾锋（200179）换补刀（200108）；怪物、神迹守卫加流派一栏 | 怪物表不在这份的范围 | B6-18，术式重排第八节 |
| 天使异化用的词条（`Mutations.csv`）换名；删两位神的异化 | 序列卡那边 | B6-23 |
| 项目表两行：`HiddenOracle` 改感应落叶（楼改探查所、花神性）、`CondenseReason` 改招叶（主教主持、花神性） | 项目表的列跟 B5 楼表一起改（`District` 列要去掉），楼 Id 还没定；神性这一轴等 D4 并掉信仰 | B6-10、B6-12 |
| 30 个场景里的 34 个旧术式 Id | 测试清理 | B6 大步末 |
| 日文 | 用户 10-24 定占位文字先只写中文 | 定稿后统一翻 |
