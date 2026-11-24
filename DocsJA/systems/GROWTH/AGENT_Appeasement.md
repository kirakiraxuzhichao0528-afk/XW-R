# 理性の葉と装備（安抚物与装备）

<!-- AUTO:BEGIN（scripts/gen_docs_ja.py が生成。手で直さない） -->
| 項目 | 内容 |
| --- | --- |
| ID | `AGENT.Appeasement` |
| 系統 | 成長（`GROWTH`） |
| 層 | L3 |
| 実装状況 | 稼働中 |
| 中国語の原本 | `DevDocs/2-Systems/GROWTH/安抚物与装备.md` |

### 依存関係

| 方向 | 系統 ID |
| --- | --- |
| 上流（これが呼ぶ・読む） | — |
| 下流（これを呼ぶ・読む） | — |

### コードの場所

| 単位 | ファイル |
| --- | --- |
| `XWCore: World/AppeasementTypes` | `Source/XWCore/Public/World/AppeasementTypes.h`<br>`Source/XWCore/Private/World/AppeasementTypes.cpp` |
| `XWCore: World/AppeasementKinds` | `Source/XWCore/Public/World/AppeasementKinds.h`<br>`Source/XWCore/Private/World/AppeasementKinds.cpp` |
| `XWCore: World/AppeasementRoll` | `Source/XWCore/Public/World/AppeasementRoll.h`<br>`Source/XWCore/Private/World/AppeasementRoll.cpp` |
| `XWCore: World/EquipmentTypes` | `Source/XWCore/Public/World/EquipmentTypes.h`<br>`Source/XWCore/Private/World/EquipmentTypes.cpp` |
| `XWCore: World/EquipmentParams` | `Source/XWCore/Public/World/EquipmentParams.h` |
| `XWCore: World/Equipping` | `Source/XWCore/Public/World/Equipping.h`<br>`Source/XWCore/Private/World/Equipping.cpp` |
| `XWCore: World/Crafting` | `Source/XWCore/Public/World/Crafting.h`<br>`Source/XWCore/Private/World/Crafting.cpp` |
| `XWCore: World/CraftingParams` | `Source/XWCore/Public/World/CraftingParams.h` |
| `XWCore: World/Aptitude` | `Source/XWCore/Public/World/Aptitude.h`<br>`Source/XWCore/Private/World/Aptitude.cpp` |

### データ表（`Content/XW/Data/`）

- `AppeasementKinds.csv`
- `AppeasementTiers.csv`
- `Equipment.csv`
- `Params.csv#Equipment`
- `Params.csv#Crafting`
- `Params.csv#Aptitude`

### 骨格（共有データ）との関係

| 骨格 | 読み書き |
| --- | --- |
| `YOG.Reason` | 読み書き |
| `BASE.Effects` | 読み |
| `BASE.Chronicle` | 書き |
| `AGENT.Sequence` | 読み |
<!-- AUTO:END -->

## 概要

理性が固まった結晶「理性の葉」（コード上の旧名は安抚物 / `Appeasement`）と、それを材料に鍛造する装備を扱う系統。
葉は入手時に品級を振って決まる一点物で、使い道は「装備に鍛造する」か「食べて昇格する」の二つだけ。持ち歩いても効果はない。
葉に固まった理性はヨグの理性池から差し引かれ、破棄されれば池へ戻る（理性保存、`C0-01`）。
装備は武器・防具の二枠で、四維の加算値と詞条を持ち、着る人の得意分野（S〜C）と途径で効き目が変わる。
プレイヤーにとっては、限られた葉を昇格に回すか装備に回すかが人材育成の中心的な取捨になる。

## 構成要素

### データ構造

| 名前 | 中身 | ファイル |
| --- | --- | --- |
| `EAppeasementTier` | 葉の品級 6 段：`Common` 並 · `Fine` 良品 · `Flawless` 無瑕 · `Perfect` 完璧 · `Legendary` 伝説 · `Mythic` 神話。セーブには数値で入るので後ろにしか足せない | `World/AppeasementTypes.h` |
| `FAppeasementKindDef` | 葉の種類 1 行：`Id`、出る地貌 `Features` · 起伏 `Elevations` · 地形 `Terrains`、四維の並び `Attributes`（先頭が「第一属性」） | `World/AppeasementKinds.h` |
| `EEquipSlot` | `Weapon` / `Armor` | `World/EquipmentTypes.h` |
| `EGearClass` | 武器の得意分野の類：`Melee` 近接 · `Polearm` 長柄 · `Ranged` 射撃 · `Focus` 法具。防具は `Num`（分類なし） | 同上 |
| `EGearTier` | 装備の品級 3 段：`Common` 精製 · `Perfect` 秘紋 · `Mythic` 神鋳（道具の `Tier` に装備はこれを入れる） | 同上 |
| `FEquipmentDef` | 装備 1 行：`Slot`、`Range`、属性タグ `Tags`、`GearClass`、流派 `School`、`Era`、`StrategicResource`、底値 `Bonus`、材料（`Appeasements` / `StrategicUnits` / `LuxuryUnits` / `GoldCost`）、詞条プール `AffixPool2` / `AffixPool3` | 同上 |
| `FEquipmentParams` | `TierMultiplier[6]`（葉の品級ごとの倍率） | `World/EquipmentParams.h` |
| `EEquipResult` | 着脱の結果（`NotInOwnCity`、`NotInVault` など） | `World/Equipping.h` |
| `FCraftingParams` | `AdeptSmithBonus`、精製の減料 `CommonAppeasements` / `CommonStrategicUnits` / `CommonLuxuryUnits` | `World/CraftingParams.h` |
| `FCraftRecipe` | その品級で要る料（葉・戦略資源・珍品の数） | `World/Crafting.h` |
| `FCraftOrder` | 鍛造の注文：`Equipment`、使う葉 `Appeasements`、`Luxury`、`Strategics`、出資者 `Patron` | 同上 |
| `ECraftCheck` | 鍛造の可否（`NotUnlocked`、`NoSmith`、`MixedTiers`、`WrongAppeasementKind`、`BadStrategic` など） | 同上 |
| `FAptitudeParams` / `EAptitudeGrade` | 得意分野の線と倍率、等級 `S` / `A` / `B` / `C` | `World/Aptitude.h` |

### 関数群

| 名前空間 | 主な関数 | 役割 |
| --- | --- | --- |
| `XWAppeasement` | `MakeAtTier`、`GetTierStoredReason`、`PickTier` | 品級を指定して葉を 1 枚作る・品級表の行から品級を選ぶ（理性の差し引きは呼び出し側） |
| `XWAppeasementKinds` | `GetAll`、`Find`、`FindForTile` | 種類表の参照、マスから種類を決める（地貌 → 起伏 → 地形） |
| `XWEquipment` | `GetAll`、`Find`、`GetPieceAttribute`、`DescribePieces`、`GetLeadAttribute`、`GetMainAttribute`（ほか自由関数 `GetGearTierOf`） | 装備表の参照、材料の属性合わせ |
| `XWEquip` | `CanEquip` / `Equip`、`CanUnequip` / `Unequip`、`GetWorn`、`GetWeaponRange`、`SetNaturalRange`、`RecomputeBonus`、`TickPickup` | 着脱・射程・加算値の再計算・落とし物の拾得 |
| `XWCrafting` | `CanCraftAt`、`GetSmithBonus`、`GetRecipe`、`Check`、`GetGearTier`、`ComputeBonus`、`GetGoldCost`、`GetPatronPurchaseCost`、`SetPatronMarket`、`CanSettle`、`Settle`、`MakeGift` | 鍛造の検査と決済、神託の贈り物の装備 |
| `XWAptitude` | `GetParams`、`GetScore`、`GetGrade`、`GetGearMultiplier`、`GetBestWeaponClass`、`GetWeaponSchool`、`GetSchoolMatch`、`TickTurn` | 得意分野と流派一致 |

### 処理の流れ

| 段 | 内容 |
| --- | --- |
| 入手 | 落ち葉の地を掘る（探索系統）・神託の報酬で、`PickTier` → `MakeAtTier`。呼び出し側がヨグの池から理性を差し引く |
| 保管 | 首都庫か本人の身の上。昇格や鍛造に使えるのは本人が持っているものだけ（国庫のものは王が賜るか市場で買う） |
| 使う | 昇格で食べる（`AGENT.Sequence`）か、工匠区で鍛造（`Check` → 項目を掛ける → 1 年後 `Settle`） |
| 着る | `Equip` → `RecomputeBonus`（`FPerson::EquipBonus`、`GearAffixes`）。毎年 `XWAptitude::TickTurn` が得意分野の倍率を掛け直す |
| 死亡 | 身に着けた物はその場に落ち、文明のある人がそのマスに立つと `TickPickup` で拾って最寄りの自国の城へ送る |

## 主なルール

### 理性の葉

| ルール | 内容 |
| --- | --- |
| 用途 | 鍛造と、食べて昇格するだけ。持っていても効果はない |
| 品級を振る | 入手時に振る。乱数は渡された乱数流を使い、再現できる。`AppeasementTiers.csv` の 1 行を引く：落ち葉の地は「難度 + 落ち葉の地の種類の補正」行、神託の報酬は「時代 + 1」行（太古 1 〜 神々 4）。範囲外は両端の行 |
| 理性保存 | 振った理性はヨグの池から差し引く（呼び出し側の責任）。破棄されれば池へ戻る。食べれば理性容量へ全額移る |
| 入手経路 | 地図には置かれない。落ち葉の地（探索系統）と神託の報酬だけ。落ち葉の地は 1 か所で `FallenLeaf.AppeasementsPerSite` 2 枚、探査した人が出発した城に「葉探しの館」（`LeafSeeker`）があればさらに +3（人の効果 `FallenLeafPieces`）、召葉で落とした所は城の効果 `CondensePieces`（森の修道院 +1）の分も多い。1 枚目の種類はそのマスの地形で決まり、2 枚目からは別の種類。召葉（召葉の祭壇の項目、司祭以上が主宰、項目 Id は旧名 `CondenseReason`）は葉そのものでなく自国領に落ち葉の地を落とし、宝の地図を直接渡す |
| 種類 | `AppeasementKinds.csv` の 15 種。各種が四維の並びを持ち、先頭が第一属性。鍛造と昇格は第一属性で材料を求める |
| 道具として登録 | 葉は `FXWItemKindRegistrar` で道具内容表の序号 1、装備は序号 2（表示名「名前（品級）」も登録） |
| 神託の贈り物 | 神託の報酬の抽選から理性の葉・装備・枯れぬ葉が出る（いずれも首都庫へ）。装備は `XWCrafting::MakeGift`：自国で解放済みの図面から 1 件、同品級の葉 2 枚分の理性を池から取り、四維は鍛造と同じ倍率、詞条なし。枯れぬ葉（分類 `StableLeaf`）は理性の葉ではなく、持っていれば理性容量の判定に加わり、昇格で食べられず件数にも数えない |
| 年頭の返却 | 規則 AI が動かす人は、次の昇格に使える分だけ手元に残し、残りは自国の城の市場に委託販売する。プレイヤー文明の人は返さない（全自動の長時間シミュレーションを除く） |

品級ごとの数値（`Params.csv`）：

| 品級 | 凝固した理性 `Promotion.TierStoredReason` | 装備の品級 | 装備倍率 `Equipment.TierMultiplier` |
| --- | --- | --- | --- |
| 並 | 10 | 精製 | 1.00 |
| 良品 | 20 | 精製 | 1.30 |
| 無瑕 | 40 | 秘紋 | 1.69 |
| 完璧 | 80 | 秘紋 | 2.20 |
| 伝説 | 160 | 神鋳 | 2.86 |
| 神話 | 320 | 神鋳 | 3.71 |

品級の重み（`AppeasementTiers.csv`、並 | 良品 | 無瑕 | 完璧 | 伝説 | 神話）：

| 難度 | 重み |
| --- | --- |
| 1 | 100 \| 40 \| 8 \| 0 \| 0 \| 0 |
| 2 | 60 \| 60 \| 25 \| 6 \| 0 \| 0 |
| 3 | 30 \| 50 \| 40 \| 15 \| 4 \| 3 |
| 4 | 10 \| 30 \| 40 \| 30 \| 12 \| 12 |

昇格で食べる数（`SequencePromotion.csv`）：凡人 → 信徒 並 2 枚（`AnyAttribute`：第一属性を問わない）· 信徒 → 司祭 良品 2 · 司祭 → 主教 無瑕 2 · 主教 → 天使 完璧 2 · 天使（容納儀式）神話 2。求める品級以上なら代用でき、上回る分は「完璧な昇格」の 1 枚に数える（詳細は `AGENT_Sequence.md`）。

### 装備

| ルール | 内容 |
| --- | --- |
| 枠 | 武器 1 枠・防具 1 枠。どの武器とどの防具も組み合わせられる。重鎧は敏捷の減算で釣り合いを取る |
| 着用 | 自分の身の上にある物だけを着られる（国庫の物は王が賜るか市場で買う）。序列は問わない。脱いだ物は身の上へ戻る |
| 加算値 | 最終値として足す（成長は掛けない）。四維はすべて `FPerson::GetEffectiveAttribute` 経由で読む |
| 射程 | `GetWeaponRange`：生まれつきの射程が登録され 0 より大きい者（怪物、`SetNaturalRange`）はそれ、ほかは武器の `Range`、素手は 1 |
| 鍛造の場所 | 工匠区の項目。建物の効果 `Craft`（鍛冶屋など）があること、工匠区の持ち場に人がいること（`NoSmith`）。1 年で決済、必ず成功。決済時に料が欠けていれば項目を取り下げ、費用は取らない。使った葉の理性は装備へ移る |
| 料 | 葉 2 · 珍品 2 · 戦略資源と金貨は時代ごと：太古 4 / 40 · 古典 5 / 56 · 蒸気 6 / 78。装備表の `StrategicResource` の 1 種だけを差し引く（ほかを指定すると `BadStrategic`） |
| 精製の減料 | 並・良品の葉で打つ精製は `Crafting.CommonAppeasements` 1 枚 · `CommonStrategicUnits` 3 · `CommonLuxuryUnits` 1（`GetRecipe`）。2 枚渡しても受け付け、四維は平均 |
| 品級 | 2 枚の葉は同じ帯であること（並・良品 → 精製、無瑕・完璧 → 秘紋、伝説・神話 → 神鋳）。帯をまたぐと `MixedTiers`。成功率・失敗・格上げはない |
| 材料の属性 | 1 枚目の第一属性は装備の 1 番目の属性タグ、2 枚目は 2 番目（タグが 1 つならどちらもそれ）。順不同、同じ種類 2 枚も可。合わなければ `WrongAppeasementKind` |
| 四維 | 各次元 = 底値 `Bonus` × 2 枚の装備倍率の平均、小数 1 桁。主属性（`Tags` の先頭）に鍛冶師加算を足す |
| 鍛冶師加算 | 城の効果 `CraftBonus`（点数を合算）+ 持ち場に熟練の鍛冶師がいれば `Crafting.AdeptSmithBonus` 1（何人いても 1 回） |
| 詞条 | 精製は四維のみ。秘紋は決済時に装備の二級プールから 1 条、神鋳はさらに三級プールから 1 条（プール = 同流派 + 共通）。道具の `Affixes` に保存し、着脱時に `FPerson::GearAffixes` へ（同名は 1 回だけ数える）。戦闘では被動効果として読む。マスケット銃の二・三級詞条は星「銃兵戦術」（能力 `MusketAffixes`）が要る |
| 個人出資 | 注文に `Patron` を付けると本人の金貨で払い、出来た装備は本人の身の上へ。葉は本人の手持ちか首都の市場の出品、足りない料は首都の市場価格でその場で買う（`GetPatronPurchaseCost`）。買えなければ打てない |

装備表（`Equipment.csv`、11 件）：

| Id | 枠 | 距離 | 類 `Class` | 流派 `School` | 時代 / 戦略資源 | 底値 |
| --- | --- | --- | --- | --- | --- | --- |
| `Dagger` 短剣 | 武器 | 1 | Melee | Assault（猛攻） | 太古 / 銅 | 敏 3 · 力 2.4 |
| `SwordShield` 剣と盾 | 武器 | 1 | Melee | Assault | 太古 / 銅 | 力 2.8 · 耐 2.6 |
| `Spear` 長槍 | 武器 | 2 | Polearm | Bulwark（堅守） | 太古 / 銅 | 力 3 · 耐 2 |
| `Bow` 弓 | 武器 | 3 | Ranged | Swift（迅撃） | 太古 / 銅 | 敏 2.6 · 力 2 |
| `ClothArmor` 布鎧 | 防具 | — | — | Stratagem（謀略） | 太古 / 銅 | 耐 2.8 · 知 1.6 |
| `LightArmor` 軽鎧 | 防具 | — | — | Swift | 太古 / 銅 | 耐 3 · 敏 1.4 |
| `ManaCrystal` 魔晶石 | 武器 | 2 | Focus | Stratagem | 古典 / 鉄 | 知 2.6 · 耐 2.4 |
| `Staff` 魔法の杖 | 武器 | 3 | Focus | Stratagem | 古典 / 馬 | 知 4.6 |
| `HeavyArmor` 重鎧 | 防具 | — | — | Bulwark | 古典 / 鉄 | 耐 4.6 · 敏 −1.2 |
| `Musket` マスケット銃 | 武器 | 3 | Ranged | Swift | 蒸気 / 硝石 | 敏 3.2 · 力 2.8 |
| `Cuirass` 胸当て | 防具 | — | — | Assault | 蒸気 / 石炭 | 耐 3.6 · 力 1.8 |

### 得意分野と流派

| ルール | 内容 |
| --- | --- |
| 得点 | 武器の類ごとに、その類の属性タグの重み（1 番目 `Aptitude.TagLead` 0.6、2 番目 0.4、1 つだけなら 1。類に複数件あれば平均）× その人の四維の成長 ÷ 四維成長の平均。成長（天賦）だけを見るので、昇格・装備・術式では変わらない |
| 等級 | `GradeS` 1.45 以上 S · `GradeA` 1.15 以上 A · `GradeB` 0.95 以上 B · それ未満 C。防具は類がなく A 扱い |
| 倍率 | 着ている装備の四維加算 × S `MultS` 1.15 · A `MultA` 1.0 · B `MultB` 0.9 · C `MultC` 0.8。装備の主属性が途径の主属性と合わなければさらに × `PathwayMismatch` 0.9（凡人は途径がないので掛けない）。毎年着ている人について掛け直す |
| 流派一致 | 着ている武器の流派と術式の流派が同じなら、その術式の与ダメージ × (1 + `Aptitude.SchoolMatch` 0.1)。回復も同じ倍率（戦闘側で効果文脈 `HealScale` に入れる） |
| 規則 AI の評価 | 装備の良し悪しは「加算値 × その人の得意分野の倍率」で比べる（着替え・市場での売買・オークション）。自費の鍛造は得意分野 A 以上の類だけ |

## 状態とセーブ

この系統は世界に独自の区画を持たない。葉と装備はどちらも道具の実体 `FItemInstance` として道具系統に入り、道具と一緒にセーブされる。

| 置き場 | 項目 | セーブ |
| --- | --- | --- |
| `FItemInstance` | `DefId`（葉は種類 Id、装備は装備 Id）、場所 `Where`、凝固した理性 `StoredReason`、品級 `Tier`（葉は `EAppeasementTier`、装備は `EGearTier`）、`Owner`、詞条 `Affixes`、`EquipmentBonus[4]` | 道具とともに |
| `FPerson` | 装備枠 `EquipSlots`、合算の加算値 `EquipBonus`、詞条 `GearAffixes` | 人物の `operator<<` で保存（`GearAffixes` はセーブ版 129 から） |
| `FActiveProject` | 鍛造の注文 `FCraftOrder`（出資者 `Patron` はセーブ版 163 から） | 城の項目とともに |
| 得意分野 | 毎回計算し直す。保存しない（旧「神賜で固定した得意分野」の区画 `Aptitudes` は削除済み） | — |

## 文字表

`Content/XW/Text/zh-Hans/` と `Content/XW/Text/ja/` の同名ファイル。

| ファイル | キー接頭辞 | 用途 |
| --- | --- | --- |
| `Data.csv` | `AppeasementKinds.<Id>.Name` | 葉の種類名（15、`XWData::Text`） |
| `Data.csv` | `Equipment.<Id>.Name` | 装備名（11） |
| `Enums.csv` | `Enum.EAppeasementTier.` | 葉の品級（並〜神話） |
| `Enums.csv` | `Enum.EGearTier.` / `Enum.EGearClass.` / `Enum.EEquipSlot.` | 装備の品級・類・枠 |
| `Enums.csv` | `Enum.EEquipResult.` / `Enum.ECraftCheck.` | 着脱と鍛造の結果 |
| `Core.csv` | `Item.Equipment` | 装備の全名「{Name}（{Tier}）」 |
| `Core.csv` | `Affix.<名>.Text` | 詞条の効果文（装備・天使の異化が共用） |
| `UI_Person.csv` | `UI.Person.Gear` / `UI.Person.Aptitude` / `UI.Person.AptItem` / `UI.Person.AptTip` | 人物パネルの装備欄と得意分野（画面側のキー） |
| `UI_City.csv` | `UI.City.Craft` / `UI.City.Treasury` | 都市パネルの鍛造と国庫（画面側のキー） |

## 画面

この系統を `reads:` に挙げた画面カードはまだない。関係する画面は次のとおり。

| 画面 | 何を見せるか |
| --- | --- |
| `DocsJA/ui.md` の「人物パネル（人物面板）」行 | 装備欄：武器 4 類の得意分野の等級、着ている装備に掛かった倍率、武器の流派（流派一致） |
| `DocsJA/ui.md` の「都市パネル（城市面板）」行 | 国庫ページ（首都庫の葉と装備）、鍛造 |
| `DocsJA/ui.md` の「市場（集市）」行 | 葉と装備の売買・委託販売・オークション |
