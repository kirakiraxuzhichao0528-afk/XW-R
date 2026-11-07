# 名词矫正 · D 资源与地形

> 依据：[名词矫正](../名词矫正.md)第三节规则、第六节用户答复；[世界构造](../世界模拟/世界构造.md)第六节（石油、铝、铀删，奇珍 34 种全留）、第十四节（各神的地形）。只写对照表，没改文字表。
> 资源的键在 `Content/XW/Text/zh-Hans/Data.csv`（只有 `.Name`）；地形、地貌、起伏、资源类在 `Enums.csv`。要删的不列：石油、铝、铀（D4 删）；安抚物这一类不上地图，归 A 批。
> 已对照 [A 批](A.md)：资源类名（加成资源、战略资源、奇珍）照它写；理由里的「粮」照 A 批的「粮食」。

资源本来就是实物，多数照旧；只改看不懂、地图上说不通、或叫法不统一的。

## 一、资源

### 加成资源（11 种）

| 键 | 旧名 | 新名 | 理由 |
| --- | --- | --- | --- |
| `Resources.Wheat.Name` | 小麦 | 小麦 | 直白 |
| `Resources.Rice.Name` | 稻米 | 稻米 | 直白 |
| `Resources.Maize.Name` | 玉米 | 玉米 | 直白 |
| `Resources.Bananas.Name` | 香蕉 | 香蕉 | 直白 |
| `Resources.Cattle.Name` | 牛 | 牛群 | 地图上是一群牛，和「绵羊」「鹿」一样看得出是一片 |
| `Resources.Sheep.Name` | 绵羊 | 羊群 | 同上 |
| `Resources.Deer.Name` | 鹿 | 鹿群 | 同上 |
| `Resources.Fish.Name` | 鱼 | 鱼群 | 同上 |
| `Resources.Crabs.Name` | 螃蟹 | 螃蟹 | 直白 |
| `Resources.Stone.Name` | 石材 | 石料 | 地上是采出来的石头，「石材」偏建材 |
| `Resources.Copper.Name` | 铜 | 铜矿 | 地图上是矿脉，和「铁矿」一致 |

### 战略资源（4 种，石油、铝、铀已删）

| 键 | 旧名 | 新名 | 理由 |
| --- | --- | --- | --- |
| `Resources.Horses.Name` | 马 | 马群 | 同牛群 |
| `Resources.Iron.Name` | 铁 | 铁矿 | 地图上是矿脉 |
| `Resources.Niter.Name` | 硝石 | 硝石 | 直白；火药要它 |
| `Resources.Coal.Name` | 煤炭 | 煤矿 | 地图上是矿脉 |

### 奇珍（34 种）

| 键 | 旧名 | 新名 | 理由 |
| --- | --- | --- | --- |
| `Resources.Lux.Citrus.Name` | 柑橘 | 柑橘 | 直白 |
| `Resources.Lux.Cocoa.Name` | 可可 | 可可 | 直白（是否近代见第三节） |
| `Resources.Lux.Coffee.Name` | 咖啡 | 咖啡 | 同上 |
| `Resources.Lux.Cotton.Name` | 棉花 | 棉花 | 直白 |
| `Resources.Lux.Dyes.Name` | 染料 | 染料草 | 地上长的是能出染料的草木 |
| `Resources.Lux.Incense.Name` | 熏香 | 乳香 | 地上是产香脂的树；乳香是中世纪最常见的香 |
| `Resources.Lux.Olives.Name` | 橄榄 | 橄榄 | 直白 |
| `Resources.Lux.Silk.Name` | 丝绸 | 蚕丝 | 地上是桑蚕，丝绸是织出来的东西 |
| `Resources.Lux.Spices.Name` | 香料 | 胡椒 | 「香料」是统称，和丁香、肉桂重叠；中世纪最贵的香料就是胡椒 |
| `Resources.Lux.Sugar.Name` | 糖 | 甘蔗 | 地上长的是甘蔗 |
| `Resources.Lux.Tea.Name` | 茶叶 | 茶叶 | 直白 |
| `Resources.Lux.Tobacco.Name` | 烟草 | 烟草 | 直白（是否近代见第三节） |
| `Resources.Lux.Wine.Name` | 葡萄酒 | 葡萄 | 地上是葡萄园，酒是酿出来的 |
| `Resources.Lux.Amber.Name` | 琥珀 | 琥珀 | 直白 |
| `Resources.Lux.Diamonds.Name` | 钻石 | 钻石 | 直白 |
| `Resources.Lux.Jade.Name` | 玉石 | 翡翠 | 「玉石」偏东方；翡翠通俗，西幻里也常见 |
| `Resources.Lux.Mercury.Name` | 汞 | 水银 | 「汞」是化学名；炼金术里叫水银 |
| `Resources.Lux.Salt.Name` | 盐 | 盐矿 | 地图上是盐矿或盐田 |
| `Resources.Lux.Silver.Name` | 白银 | 银矿 | 和铁矿、铜矿一致 |
| `Resources.Lux.Furs.Name` | 毛皮 | 毛皮 | 直白 |
| `Resources.Lux.Honey.Name` | 蜂蜜 | 蜂蜜 | 直白 |
| `Resources.Lux.Ivory.Name` | 象牙 | 象牙 | 直白 |
| `Resources.Lux.Truffles.Name` | 松露 | 松露 | 直白 |
| `Resources.Lux.Gypsum.Name` | 石膏 | 石膏 | 直白 |
| `Resources.Lux.Marble.Name` | 大理石 | 大理石 | 直白 |
| `Resources.Lux.Pearls.Name` | 珍珠 | 珍珠 | 直白 |
| `Resources.Lux.Turtles.Name` | 海龟 | 海龟 | 直白 |
| `Resources.Lux.Whales.Name` | 鲸鱼 | 鲸 | 鲸不是鱼；书面一字就够 |
| `Resources.Lux.Musk.Name` | 麝香 | 麝香 | 直白 |
| `Resources.Lux.Flax.Name` | 亚麻 | 亚麻 | 直白 |
| `Resources.Lux.Sandalwood.Name` | 檀香 | 檀香木 | 地上是树 |
| `Resources.Lux.Perfume.Name` | 香水 | 香花 | 地上长的是花，香水是做出来的 |
| `Resources.Lux.Cinnamon.Name` | 肉桂 | 肉桂 | 直白 |
| `Resources.Lux.Cloves.Name` | 丁香 | 丁香 | 直白 |

**注意：** 改名后好恶、装备料单、集市页都跟着显示新名；数据里的英文 Id 不动。

## 二、地形、地貌、起伏

### 地形（`Enum.ETerrainType.*`）

| 键 | 旧名 | 新名 | 理由 |
| --- | --- | --- | --- |
| `Enum.ETerrainType.Grassland` | 草原 | 草原 | 直白 |
| `Enum.ETerrainType.Plains` | 平原 | 平原 | 直白 |
| `Enum.ETerrainType.Desert` | 沙漠 | 沙漠 | 直白 |
| `Enum.ETerrainType.Tundra` | 苔原 | 冻土 | 世界构造、卡里都写「冻土」，一物一名 |
| `Enum.ETerrainType.Snow` | 雪原 | 雪原 | 直白 |
| `Enum.ETerrainType.Coast` | 海岸 | 近海 | 这是水格，「海岸」读着像岸上的陆地；世界构造第十四节写「近海」 |
| `Enum.ETerrainType.Ocean` | 大洋 | 深海 | 世界构造第十四节（克苏鲁）写「深海」，一物一名 |
| `Enum.ETerrainType.Lake` | 湖泊 | 湖 | 卡里多写「湖」；一字就懂 |

### 地貌（`Enum.EFeatureType.*`）

| 键 | 旧名 | 新名 | 理由 |
| --- | --- | --- | --- |
| `Enum.EFeatureType.None` | 无 | 空地 | 界面上写「无」看不懂是什么没有 |
| `Enum.EFeatureType.Floodplains` | 泛滥平原 | 河滩 | 通俗；一看就知道是河边会淹的地 |
| `Enum.EFeatureType.Forest` | 森林 | 森林 | 直白 |
| `Enum.EFeatureType.Rainforest` | 雨林 | 雨林 | 直白 |
| `Enum.EFeatureType.Marsh` | 沼泽 | 沼泽 | 直白 |
| `Enum.EFeatureType.Oasis` | 绿洲 | 绿洲 | 直白 |
| `Enum.EFeatureType.Reef` | 礁石 | 暗礁 | 水下的礁，和岸上的石头分开 |
| `Enum.EFeatureType.Ice` | 冰 | 浮冰 | 海上的冰，「冰」一个字太泛 |
| `Enum.EFeatureType.GeothermalFissure` | 地热裂缝 | 地热裂隙 | 书面一点，意思不变；也可以不改（见第三节） |
| `Enum.EFeatureType.Volcano` | 火山 | 火山 | 直白 |
| `Enum.EFeatureType.VolcanicSoil` | 火山土 | 火山土 | 直白；世界构造也这么写 |

### 起伏（`Enum.EElevationType.*`）

| 键 | 旧名 | 新名 | 理由 |
| --- | --- | --- | --- |
| `Enum.EElevationType.Flat` | 平地 | 平地 | 直白 |
| `Enum.EElevationType.Hills` | 丘陵 | 丘陵 | 直白 |
| `Enum.EElevationType.Mountains` | 山脉 | 山 | 一格是一座山，不是一条山脉；世界构造写「山」 |

### 资源类（`Enum.EResourceClass.*`）

| 键 | 旧名 | 新名 | 理由 |
| --- | --- | --- | --- |
| `Enum.EResourceClass.Bonus` | 奖励 | 加成资源 | 照 A 批：「奖励」听着像任务奖励，这类资源是让地块多产出 |
| `Enum.EResourceClass.Strategic` | 战略 | 战略资源 | 单独「战略」两个字不成词 |
| `Enum.EResourceClass.Luxury` | 奇珍 | 奇珍 | 本作术语（A 批不改） |

## 三、有分歧的

| # | 哪里 | 分歧 | 我的选择 | 另一种 |
| --- | --- | --- | --- | --- |
| 1 | 可可、咖啡、烟草 | 都是美洲或近代才进欧洲的东西，西幻味不足 | 留：名字直白，34 种奇珍用户定全留 | 改成本作自己的东西，比如「黑豆」「醒神果」「烟叶」 |
| 2 | 海岸 → 近海 | 卡、代码注释里「海岸格」写了很多 | 近海（世界构造已经这么写） | 留海岸 |
| 3 | 泛滥平原 → 河滩 | 「泛滥平原」准确，河滩略口语 | 河滩 | 留泛滥平原 |
| 4 | 苔原 → 冻土 | 苔原是正式地理名词 | 冻土（文档一直这么写） | 留苔原，把文档改成苔原 |
| 5 | 香料 → 胡椒 | 资源本来是统称 | 胡椒：和丁香、肉桂分得开 | 留香料 |
| 6 | 玉石 → 翡翠 | 翡翠也有东方味 | 翡翠 | 留玉石 |
| 7 | 地热裂缝 → 地热裂隙 | 改动很小 | 改 | 不改 |
