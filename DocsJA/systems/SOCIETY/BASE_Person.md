# 人物（人）

<!-- AUTO:BEGIN（scripts/gen_docs_ja.py が生成。手で直さない） -->
| 項目 | 内容 |
| --- | --- |
| ID | `BASE.Person` |
| 系統 | 社会（`SOCIETY`） |
| 層 | L1 |
| 実装状況 | 一部実装 |
| 中国語の原本 | `DevDocs/2-Systems/SOCIETY/人.md` |

### 依存関係

| 方向 | 系統 ID |
| --- | --- |
| 上流（これが呼ぶ・読む） | — |
| 下流（これを呼ぶ・読む） | — |

### コードの場所

| 単位 | ファイル |
| --- | --- |
| `XWCore: Entity/PersonTypes` | `Source/XWCore/Public/Entity/PersonTypes.h`<br>`Source/XWCore/Private/Entity/PersonTypes.cpp` |
| `XWCore: Entity/PersonFactory` | `Source/XWCore/Public/Entity/PersonFactory.h`<br>`Source/XWCore/Private/Entity/PersonFactory.cpp` |
| `XWCore: Entity/PersonTemplate` | `Source/XWCore/Public/Entity/PersonTemplate.h`<br>`Source/XWCore/Private/Entity/PersonTemplate.cpp` |
| `XWCore: Entity/AttributeTypes` | `Source/XWCore/Public/Entity/AttributeTypes.h`<br>`Source/XWCore/Private/Entity/AttributeTypes.cpp` |
| `XWCore: Entity/NameTable` | `Source/XWCore/Public/Entity/NameTable.h` |
| `XWCore: Entity/NameContent` | `Source/XWCore/Private/Entity/NameContent.cpp` |
| `XWCore: Entity/AppearanceTypes` | `Source/XWCore/Public/Entity/AppearanceTypes.h` |
| `XWCore: Entity/AppearanceContent` | `Source/XWCore/Private/Entity/AppearanceContent.cpp` |
| `XWCore: Entity/AppearanceRoll` | `Source/XWCore/Private/Entity/AppearanceRoll.cpp` |
| `XWCore: Entity/AuthoredCharacter` | `Source/XWCore/Public/Entity/AuthoredCharacter.h`<br>`Source/XWCore/Private/Entity/AuthoredCharacter.cpp` |
| `XWCore: Entity/RollDistribution` | `Source/XWCore/Public/Entity/RollDistribution.h`<br>`Source/XWCore/Private/Entity/RollDistribution.cpp` |
| `XWCore: Entity/LifeStage` | `Source/XWCore/Public/Entity/LifeStage.h`<br>`Source/XWCore/Private/Entity/LifeStage.cpp` |
| `XWCore: World/Aging` | `Source/XWCore/Public/World/Aging.h`<br>`Source/XWCore/Private/World/Aging.cpp` |
| `XWCore: World/AgingParams` | `Source/XWCore/Public/World/AgingParams.h` |
| `XWCore: Entity/Personality` | `Source/XWCore/Public/Entity/Personality.h`<br>`Source/XWCore/Private/Entity/Personality.cpp` |
| `XWCore: Entity/PersonalityTypes` | `Source/XWCore/Public/Entity/PersonalityTypes.h` |

### データ表（`Content/XW/Data/`）

- `Params.csv#LifeStage`
- `PersonTemplates.json`
- `Names.csv`
- `Palettes.csv`
- `Params.csv#Aging`
- `AI/Tendencies.csv`
- `Params.csv#Appearance`
- `zh-Hans/Names.csv`
- `PersonalityQuestions.csv`
- `PersonalityTypes.csv`
- `Licenses/TypeJung-LICENSE.txt`
- `Params.csv#Personality`

### 骨格（共有データ）との関係

| 骨格 | 読み書き |
| --- | --- |
| `AGENT.Sequence` | 読み |
<!-- AUTO:END -->

## 概要

本作のユニットはすべて具体的な一人の人物である。この系統は人物そのものを定義する：四能力（筋力・耐久・知力・敏捷）、理性容量と体内の神性、序列、性格（ユングの 8 機能と十六タイプ）、外観、名前、年齢と寿命、都市の中にいるか地図上にいるか。
人の生まれ方（出生プール・テンプレート・親からの継承）、成年（12 歳）と情愛の年齢（18 歳）、毎年の加齢と衰え、死の扱いもここで決まる。社会関係・立場・血縁・婚姻・家族は人物のフィールドではなく、関係ネットワークにある。
性格は「何をしたがるか」の傾向表に換算され、関係規則・関係ネットワークの忘却・命令への従い方・ルール AI の判断に係数として効く。プレイヤーはキャラクター工房で設問に答えるかランダムで性格を決め、人物パネルで人物を見る。

## 構成要素

| 種類 | 名前 | 役割 |
| --- | --- | --- |
| 構造体 | `FPerson` | 人物 1 人。`Name`、`Civilization`、`Rank`（序列）、`Personality`、`Gender`、`Age`、`Height`、`Weight`、`Attributes`、`ReasonCapacity`（理性容量）、`BoundReason`（体内の神性）、`DivinityCap`（神性の上限）、`MainGod`（主信のキャッシュ）、`State`、`TileIndex`、`MoveGoal`、`BirthCity`、`LifespanLost`（寿命の損失）、`Experiences`（生涯の記録）、`PersonaTags`、`SkillSlots`、`EquipSlots`、`MonsterSpecies`、`bProtagonist`、`bSkillsSealed` など |
| 列挙 | `EPersonState` | 存在形態：`InCity`（都市の中）・`OnMap`（地図上） |
| 構造体 | `FAttributes` | 四能力の現在値 `Values` と成長 `Growth`。永久加算は `AddBonus`（成長を掛ける、不可逆） |
| 列挙 | `EGender`、`EAttribute`、`EScalingAttribute` | 性別、四能力、ダメージが依存する能力 |
| 構造体 | `FPersonality` | 8 機能の点数 `Functions`（Ni Ne Si Se Ti Te Fi Fe、各 0 ～ 100）と十六タイプ `Type`。機能の序列と 4 文字は型から導く |
| 列挙 | `ECognitiveFunction`、`EPersonalityAxis` | 8 機能、4 軸（E/I・S/N・T/F・J/P） |
| 列挙 | `ETendency` | 傾向 11 項：外向性・胆力・慈悲・貪欲・信義・理性・恨みの深さ・好奇心・野心・従順・情の厚さ |
| 構造体 | `FPersonalityQuestion`、`FPersonalityTypeDef`、`EPersonalityTier` | 設問 1 問、十六タイプの定義（機能の序列と人口比 `Weight`）、設問の 3 段階（簡易・標準・詳細） |
| 構造体 | `FPersonalityParams` | `Params.csv` の Personality 段 |
| 構造体 | `FAppearance`、`EAppearanceSlot`、`EAppearanceColor`、`FAppearanceParams` | 外観（部品と色）、部品の枠、色の対象、空き枠の確率 |
| 構造体 | `FPersonTemplate`、`FRollDistribution`、`FRollBand`、`ERollShape` | 人物テンプレート（`PersonTemplates.json`）と、その分布（一様・正規・低い側に偏る） |
| 構造体 | `FAuthoredCharacter` | 出生プール（キャラクター工房で作った人）の 1 件：`Id`、`Name`、身体、`ReasonCapacity`、`AttributeGrowth`、`Personality`、`Appearance` |
| 構造体 | `FLifeStageParams`、`FAgingParams` | `Params.csv` の LifeStage 段・Aging 段 |

| 関数群 | 主な関数 |
| --- | --- |
| 生成 | `XWPersonTemplates::Roll`、`RollDefault`、`Find`、`GetDefault`、`RollMortalDivinity`；`XWPersonFactory::RollPersonality`；`XWAppearance::Roll`；親のいない都市への投入 `XWAdam::BearForCity` |
| 名前 | `XWNames::GetAll`、`Roll`、`Localize`（名前表で現在の言語に置き換える） |
| 能力 | `FPerson::GetEffectiveAttribute`（四能力を読むときは必ずこれ） |
| 人生の段階 | `XWLifeStage::GetAdultAge`、`IsAdult`、`GetRomanceAge`、`IsRomanceAge` |
| 加齢 | `XWAging::IsNewYear`（年頭か。毎年の精算の唯一の判定）、`GetLifespan`、`Tick` |
| 性格 | `XWPersonality::GetTypes`、`FindType`、`GetQuestions`、`Score`（回答から採点）、`Roll`（人口比で抽選）、`GetTemplate`、`MatchType`、`GetTendencyScore`、`GetTrait`、`DescribeForPrompt`、`DescribeStack`、`DescribeDominant` |
| 人物パネル（C3） | `XWC3Person::Open`、`OpenFamily`、`ShowMenu`、`MakeMenu`、`NameLink`、`NameOf`、`DevShow`（`Source/XW/Private/UI/C3/XWC3Person.*`）。読み口は各系統のもの：`XWSequence::GetPromotionGates`、`XWYogAbilities::GetSecrets`、`XWOffices::GetFiefsOf`、`XWErrands::GetActiveOf`、`XWChronicle::GetAbout`、`XWExperience::FindDeceased`、`XWAging::GetLifespan`、`XWEntry::GetMentor`、`XWBonds::GetCare` / `GetGrudge`、`XWKin::*` など |

処理の流れ：人はアダムの投入（出生プール）か都市の親からの出生で生まれる → 毎年の年頭に `XWAging::Tick` で全員（怪物以外）が 1 歳加齢し、寿命を越えた人は老死判定 → 死は `FXWWorld::KillPerson` だけを通る。

## 主なルール

### 人物

| 規則 | 内容 |
| --- | --- |
| 有効な四能力 | `GetEffectiveAttribute` = 底値 + 装備の加算 + 効果骨格の四能力加算（`ModifierAttrBonus`、毎ターンの初め・ロード後に再計算、セーブしない）+ 受動術式 + 恩寵（`Boons`、キャッシュのみ） |
| 四能力の加算 | 昇格などの永久加算は `FAttributes::AddBonus`（成長を掛け、取り消せない）。装備・効果・恩寵は底値に入れない |
| 凡人の神性 | 出生時に 1 ～ 99 の一様乱数（`PersonTemplates.json` の `mortalDivinity`） |
| 身長と体重 | テンプレートで作る人は、身長を性別ごとの正規分布（男性 中心 176・偏差 7、女性 中心 166・偏差 6）で引き、体重 = BMI（男性 中心 22.6、女性 中心 20.7、偏差 2.5）× 身長（m）² を整数に丸める。工房で作った人は保存値のまま |
| 都市の中と外 | 都市の中：市民名簿にいてマスを占めない。耕作・建物での仕事・守備・城主の継承・人口の計算はこちらだけ。地図上：どの都市の人口にも数えない。切り替えは `LeaveCity` / `EnterCity` だけ |
| 生まれ方 | アダムの投入とアダムの子は出生プール（`Saved/XW/Characters.json`）から取り、名前を現在の言語に置き換える（`XWNames::Localize`）。それ以外は都市の親から生まれる。親を選べない都市にはアダムが投入する（`XWAdam::BearForCity`）。理性はヨグの池から割り当てる |
| 親からの継承 | 血縁は父と母だけを保存する。子の四能力 = 両親の平均 × [0.9, 1.1]、各神への信仰度 = 両親の平均 × 0.5、外観は項目ごとに父か母から、性格はランダム（遺伝しない）、家族は序列の高い親の側 |
| 怪物 | 種族を持つ人（`MonsterSpecies`）。どの文明にも属さず、理性容量 0、常に成人扱い |
| 心の声 | 人物パネルの心の声の一言（`XWC3Person` の `VoiceLine`）。恨み・恋慕・妬み・欲望（配偶者・恋人以外への情欲）のうち `YogAbilities.InnerVoiceLine` = 20 以上で最も強いもの（`Voice.Grudge` / `Love` / `Envy` / `Lust`）。どれもなければ近 `InnerVoiceExpYears` = 10 年の目立つ経歴のうち最も新しいもの（`Voice.Exp.<経歴 Id>`、経歴の系統を参照）。それもなければ十六タイプごとのぼやき（`Voice.Type.<型>.1` / `.2`、年ごとに交互） |

### 年齢と寿命

| 規則 | 内容 |
| --- | --- |
| 年齢 | 1 ターン 1 年（`Aging.TurnsPerYear` = 1）。新生児は 0 歳 |
| 成年 | `LifeStage.AdultAge` = 12 歳（`XWLifeStage::IsAdult`）。実体層に置き、上下どの層からもここに問う |
| 情愛の年齢 | `LifeStage.RomanceAge` = 18 歳（`XWLifeStage::IsRomanceAge`）。婚姻・恋愛・恋慕・情欲・性向・出産はすべて 18 歳から。12 歳は人格の定まる年で、働き始める年 |
| 未成年 | 都市の人口には数える（食料と住居を消費）。耕作に割り当てない、守備しない、城主にならない、商人にならない。個人への命令と探索の同伴は不可（`Command.Minor`）、ルール AI も都市の外へ出さない |
| 寿命 | 序列表 `Sequences.csv` の `Lifespan`：凡人 60、信徒 160、司祭 300、主教 600、天使 2000、準神以上は老死しない。凡人だけ ± `Aging.MortalVariance` = 50 の三角分布（ハンドルから決める 2 つの一様数の和、世界の乱数列は動かさない）。寿命の損失 `LifespanLost` を引く（0 未満にはならない） |
| 老死 | 寿命を越えると毎年、越えた年数 × `Aging.DeathChancePerYear` = 0.1 の確率で老死 |
| 衰え | 寿命の `Aging.DeclineStartShare` = 0.8333（凡人の中央値 60 なら 50 歳、12 歳より早くはない）を過ぎると、四能力の現在値が毎年 `DeclinePerYear` = 1% 落ちる。寿命の `DeclineLateShare` = 0.9 以降は毎年 `DeclineLatePerYear` = 3%。老死しない人は衰えない |
| 死 | `FXWWorld::KillPerson` だけを通る。理性は、主信の神（ヨグ以外で存命）がいれば `Reason.SoulToGodShare` = 0.5 をその神へ、残りをヨグの池へ戻す（主信がない・ヨグ・滅びた神なら全額を池へ）。体内の神性は散る。特性は殺した人の国の首都の庫へ（殺した人に国がなければその場に落ちる）、装備はその場（都市の中で死ねば都市の中心マス）に落ち、職位と城主は継承で補い、重要人物は年代記に記す。死の直前に死亡通知を出す（関係規則・親族が聞く） |
| 死者の残し方 | 死の前に「重要な人」か判定する（王、関係ネットワークで職守（組織と官爵の組 Post：城主・世継ぎ・指定担当など）か聖職 `Office.*` の身分を持つ、主教以上、年代記に登場したことがある：`XWExperience::IsNotable`）。重要な人は名前・死亡時の序列と国・生没ターン・死因・生涯の記録全体を世界の「故人」`FXWWorld::Deceased` に永久保存する。本人の関係簿は家系の身分だけを残して整理される（`XWNetwork::PruneDead`） |

### 性格

| 規則 | 内容 |
| --- | --- |
| 設問 | `PersonalityQuestions.csv`、TypeJung（MIT）を元に中日に翻訳。簡易 28 問（8 機能 各 3 ＋ 内外向 4）、標準 56 問（各 6 ＋ 8）、詳細 132 問（各 11 の平常 ＋ 4 のストレス下 ＋ 内外向 12）。ライセンス全文 `Licenses/TypeJung-LICENSE.txt` はゲーム内に残す |
| 出題順 | 段階ごとに固定：測るもの（8 機能＋内外向）で組に分け、組内は表の順、組を順番に 1 問ずつ取る（`XWPersonality::GetQuestions`） |
| 回答 | 1 問 5 段階 0 ～ 4。未回答は採点しない。1 問も答えなければ性格を変えない。機能の点 = 平常問の平均。ストレス下の問があれば平常 7 割・ストレス下の逆点 3 割。0 ～ 100 に換算 |
| 型を決める | 8 機能の点を十六タイプの標準点と比べ、相関係数が最も高い型（同点は内外向の問で決める） |
| 標準点 | 主機能 80・補助機能 65・第三機能 50・劣等機能 35、残り 4 つの影の機能 25（`Personality.DominantBase` / `AuxiliaryBase` / `TertiaryBase` / `InferiorBase` / `ShadowBase`） |
| ランダム | 人口比（`PersonalityTypes.csv` の `Weight`）で型を抽選し、標準点に ±`Personality.Noise` = 10 以内の揺れを加える。子の乱数列で振るので、外の乱数列は 1 回分しか進まない |
| 4 文字 | 型から導く。4 軸も文字から ±1 で導く。物語の条件はもう 4 軸を読まない |
| 大モデル向けの人物像 | `XWPersonality::DescribeForPrompt`：型、機能の序列、主機能の「平常の姿」と「ストレスで劣等機能が暴走した姿」の 2 文 |
| 物語の条件 | `Personality.Type`（文字）・`Personality.Dominant / Auxiliary / Tertiary / Inferior`（機能 Id）・`Personality.Ni` … `Personality.Fe`（0 ～ 100）。旧来の `Personality.Extraversion / Intuition / Feeling / Perceiving` も使える |
| 出生プール | `Saved/XW/Characters.json` に型と 8 機能を保存。旧形式の人は Id から種を決めて再抽選する（世界の乱数列は動かさない）。形式を上げるときは `XW.Characters.Rewrite` で読み込み順のまま書き戻す。長期シミュレーションの分岐を避けるため手で直さない |
| 傾向 | 「何をしたがるか」の 11 項の読み。各項 = 50 + Σ 重み × (その人の機能点 − 50) + 型の文字（外向性の行だけ E +15・I −15）、0 ～ 100 に挟む。重みは `AI/Tendencies.csv`、計算は `XWPersonality::GetTendencyScore`。ルール AI は追い詰められたときの劣等機能の暴走を加えて読む |
| 性格係数 | `XWPersonality::GetTrait` = `Personality.TraitBase` 0.8 + `TraitSpan` 0.45 × 傾向 ÷ 100（0.8 ～ 1.25）。8 機能だけを見て、型の文字も暴走も加えない。関係規則（出来事の増幅・同居の速さ）、関係ネットワークの忘却（`RelationKinds.csv` の `DecaySlowedBy`）、駆け引き（`BargainTerms.csv` の `Trait`）が共用する |
| 呼び方 | ゲーム内では「ユングの 8 機能」「十六タイプ」と書き、MBTI とは書かない（登録商標） |
| 診断 | `XW.Sim.PersonalityProbe N`：長期シミュレーションの最後に先頭 N 人の型・8 機能・人物像を出力（ログ `[XW.Personality]`、ベースライン比較には入れない） |

## 状態とセーブ

| 項目 | 内容 |
| --- | --- |
| 持つ状態 | 人物ごとの `FPerson`（実体登録簿）。外観は世界の別表 `FXWWorld::Appearances`（模擬層は外観を読まない）。故人は `FXWWorld::Deceased` |
| セーブ（人物） | `FPerson::operator<<`（`Entity/PersonTypes.cpp`）：`Name`、`Civilization`、`Rank`、`Personality`（8 機能＋`Type`）、`Attributes`、`Gender`、`Age`、`Height`、`Weight`、`ReasonCapacity`、`BoundReason`、`PathwayHistory`、`State`、`TileIndex`、術式と装備の枠、`MainGod`、`MonsterSpecies`、`Experiences`、`MoveGoal`、`bProtagonist`、`LifespanLost`、`DivinityCap`、`bSkillsSealed`、`BirthCity`、`PersonaTags`、`bPersonaRolled` ほか（順序は定義のとおり） |
| セーブ（世界） | `Appearances` 区画（外観の別表）、`Deceased` 区画（故人） |
| セーブに入らない | 効果骨格の四能力加算 `ModifierAttrBonus`、恩寵による加算（どちらも再計算） |
| 版 | 現在のセーブ版は `FXWWorld::SaveStateVersion` = 210 |
| ターン時序 | 年頭に入門（`XWEntry::TickYear`）→ 加齢（`XWAging::Tick`）→ 人物特性 → 各系統の毎年の精算。性格は人を作った時点で決まり、ターン処理はない |

## 文字表

| ファイル | キー接頭辞 |
| --- | --- |
| `Content/XW/Text/<言語>/Core.csv` | `Personality.Function.<機能>.Trait` / `.Stress`（機能の平常 / ストレス下の 1 文）、`Personality.TypeName`、`Personality.Stack`、`Personality.Role.<0～3>`、`Personality.Tier.<段階>`、`Prompt.Personality`（大モデル向け人物像の枠） |
| `Content/XW/Text/<言語>/Data.csv` | `PersonalityQuestions.<Id>.Prompt`（設問文） |
| `Content/XW/Text/<言語>/Enums.csv` | `Enum.EAttribute.*`、`Enum.EGender.*`、`Enum.ECognitiveFunction.*`、`Enum.EPersonalityAxis.*`、`Enum.EAppearanceSlot.*`、`Enum.EAppearanceColor.*` |
| `Content/XW/Text/<言語>/Content.csv` | `Name.Adam`、`Name.Eve`（固有名） |
| `Content/XW/Text/<言語>/Voice.csv` | `Voice.Grudge` / `Voice.Love` / `Voice.Envy` / `Voice.Lust`（心の声の心事）、`Voice.Exp.<経歴 Id>`（経歴の一言）、`Voice.Type.<型>.1` / `.2`（十六タイプのぼやき） |
| `Content/XW/Text/<言語>/Names.csv` | `Names.<Id>.Name`（出生プールの名前表 `Names.csv` の各名の表示名。`XWNames::Localize` が中国語名から現在の言語に置き換える） |
| `Content/XW/Text/<言語>/UI_Person.csv` | `UI.Person.*`（人物パネル） |

言語は `zh-Hans` と `ja`。開発コマンドとログは英語で、文字表を使わない。

## 画面

| 画面 | 参照 |
| --- | --- |
| 人物パネル（才能ページ：四能力と得意、性格の型と主機能、熟練者と師匠、昇格、装備と術式、身体（傷・壮年 / 衰え・寿命の損失）。主人公は神性と権能。12 歳未満は四能力だけ）。ヘッダに序列・位階・年齢（故人は享年・没年・死因） | `DocsJA/ui.md` の「人物パネル（人物面板）」行 |
| キャラクター工房の「性格」ページ（型、機能の序列、2 文の説明、8 機能の棒グラフ、ランダムか段階を選んで回答） | `DocsJA/ui.md` の「キャラクター工房（角色工坊）」行 |
| 工房（出生プールの一括生成と管理、ランダム候補の各行末に型） | `DocsJA/ui.md` の「工房（工坊）」行 |
