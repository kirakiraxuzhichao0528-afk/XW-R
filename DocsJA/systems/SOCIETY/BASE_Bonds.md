# 関係規則（关系规则）

<!-- AUTO:BEGIN（scripts/gen_docs_ja.py が生成。手で直さない） -->
| 項目 | 内容 |
| --- | --- |
| ID | `BASE.Bonds` |
| 系統 | 社会（`SOCIETY`） |
| 層 | L3 |
| 実装状況 | 一部実装 |
| 中国語の原本 | `DevDocs/2-Systems/SOCIETY/关系规则.md` |

### 依存関係

| 方向 | 系統 ID |
| --- | --- |
| 上流（これが呼ぶ・読む） | `BASE.Experience` |
| 下流（これを呼ぶ・読む） | `BASE.Story`、`YOG.Faith` |

### コードの場所

| 単位 | ファイル |
| --- | --- |
| `XWCore: World/Entry` | `Source/XWCore/Public/World/Entry.h`<br>`Source/XWCore/Private/World/Entry.cpp` |
| `XWCore: World/Bonds` | `Source/XWCore/Public/World/Bonds.h`<br>`Source/XWCore/Private/World/Bonds.cpp` |
| `XWCore: World/Stances` | `Source/XWCore/Public/World/Stances.h`<br>`Source/XWCore/Private/World/Stances.cpp` |

### データ表（`Content/XW/Data/`）

- `MarriageCustoms.csv`
- `RelationEvents.csv`
- `SocialRules.csv`
- `BondRules.csv`
- `TypeRelations.csv`
- `TypeRelationKinds.csv`
- `Params.csv#Bonds`
- `Params.csv#Romance`
- `Params.csv#Stances`

### 骨格（共有データ）との関係

| 骨格 | 読み書き |
| --- | --- |
| `BASE.Chronicle` | 読み書き |
| `BASE.Network` | 読み書き |
| `BASE.Effects` | 読み |
| `BASE.Errands` | 読み |
<!-- AUTO:END -->

## 概要

人が人をどう思うか（情感・身分・心境）と、国・王・神への立場（帰属意識・忠誠・信仰）が、何をきっかけにどう変わるかを決める規則の系統である。関係ネットワークは保存と照会だけを担い、ここが変化の規則を持つ。書き込みはすべて関係ネットワークの統一入口を通る。
変化のきっかけは 5 つ：出来事（関係イベント表）、同じ都市での同居、その場で計算する社会規則、親しい人からの伝播、毎年の忘却（忘却そのものは関係ネットワーク側）。身分（友人・親友・恋人・最愛）は毎年の線で付け外しする。
ここで作られた関係が、離反・民心・命令に従うか・戦闘での仇選び・物語・大モデルの人物設定など、ほぼすべての「人の心」の読み手を支える。入門（師匠を持つ）の規則もこの系統のコード `World/Entry` にある。

## 構成要素

| 種類 | 名前 | 役割 |
| --- | --- | --- |
| 構造体 | `FBondsParams` | `Params.csv` の Bonds 段（同居・恋慕・伝播・気にかける度・性向など） |
| 列挙 | `ESexualOrientation` | 性向：`Undecided`・`Hetero`・`Homo`・`Bi`・`Ace`。関係ネットワークの「人 → 興味 `Attract.Male` / `Attract.Female`」への「惹かれる」として保存 |
| 型 | `FSameSexCustomLookup` | 国が同性婚を許すかを婚俗側から登録する口（関係規則から情愛側を直接呼ばない） |
| 構造体 | `FStancesParams` | `Params.csv` の Stances 段（信仰・帰属意識・忠誠） |

| 関数群 | 主な関数 |
| --- | --- |
| 型間関係 | `XWBonds::GetTypeRelation`（十六タイプ同士の型間関係 Id）、`GetTypeAffinity`（相性 −1 ～ 1） |
| 共通の読み口 | `XWBonds::GetEffective`（保存値＋社会規則の補正）、`GetCare`（気にかける度）、`GetHate`（憎悪の量）、`GetGrudge`（恨みの度） |
| 年次処理 | `XWBonds::TickYearTogether`（性向の決定・同居・恋慕）、`TickYearBonds`（身分線） |
| 性向 | `XWBonds::GetOrientation`、`SetOrientation`、`IsAttracted`、`SetSameSexCustomLookup` |
| 診断 | `XWBonds::DescribePair`（開発コマンド `XW.Net.Rules`）、`DescribeWorld`（`XW.Sim.NetworkProbe`） |
| 立場 | `XWStances::SetBelief`（主信を書く唯一の口）、`AddFaith`、`GetFaith`、`GetMainGod`、`GetMainGodByFaith`、`GetCityMajorityGod`、`CountBeliefMismatches`、`GetLoyaltyTarget`、`Naturalize`、`TickYear` |
| 入門 | `XWEntry::TickYear`（師匠選び）、`GetMentor`、`AreTownsfolk`（同郷）、`AreCohort`（同期） |

処理の流れ：出来事は世界イベント（`XWEvents::Note`）・死亡通知（`XWEvents::NoteDeath`）・信号を聞いて、関係イベント表の行順にその場で精算する（同じ出来事では関係を先に書き、表末尾の経歴行は後）。年頭は `XWEntry::TickYear`（加齢の前）→ 加齢 → `XWBonds::TickYearTogether` → … → `XWStances::TickYear` → … → 関係ネットワークの忘却 → 情愛の年次処理 → `XWBonds::TickYearBonds` → 家族、の順。

## 主なルール

### 共通の読み口

| 読み口 | 内容 |
| --- | --- |
| 有効値 `GetEffective` | 保存値＋社会規則の補正、0 ～ 100 に挟む。読み手（1e 以降の系統）はこれを使う。身分線は補正なしの保存値を読む |
| 気にかける度 `GetCare` | 相手への好意＋恋人・親友・配偶者・親子（養親子含む）・義兄弟・最愛なら `Bonds.CareCloseBonus` = 30、友人なら `CareFriendBonus` = 15、それに「情の厚さ」を掛ける。救助・同行・駆け引きの同伴者選びはこれを使う |
| 憎悪 `GetHate` | 憎悪 `Hatred` の有効値だけを読む（恨みは憎悪に統合済み） |
| 恨みの度 `GetGrudge` | 憎悪＋（憎悪が `Bonds.NemesisHatred` = 70 以上、または血の仇なら `GrudgeFeudBonus` = 40）に「恨みの深さ」を掛ける。戦闘で仇を選ぶときに読む。宿敵は別に保存しない |
| 同じ家 | 同居の「同じ家」には配偶者・親子・兄弟姉妹に加え、開局時の同じ部族の人も入る。野営地の同族も同居として好意・信頼が毎年伸びる |

### 一、出来事（関係イベント表）

`RelationEvents.csv`（現在 168 行）。1 行が「どの出来事で、誰から誰への、どの関係を、どれだけ」。出来事は世界イベント、`Death`・`Sacrifice`、`Signal.<名>`（例：`Signal.Born`）、`Chronicle.<種類>`、`EdictDone.<勅令 Id>` を取れる。選人は当事者・相手・気にかける人（`Mourners`）・戦友（`Comrades`）・国の頭（`CivKing`）・代行者（`Protagonist`）など。条件列と `Count.*`（カウンタ加算）、`Causer`（心境の原因者）を持つ。主な行：

| 出来事 | 誰 → 誰 | 変化 |
| --- | --- | --- |
| 攻撃される | 受けた人 → 攻撃者 | 憎悪 +1.5 |
| 瀕死 | 倒れた人 → 倒した人 | 憎悪 +7.5、畏怖 +5。自分に恐怖 +20、怒り +10 |
| 救助される | 救われた人 → 救った人 | 恩義 +25、信頼 +15、好意 +10。救った側は好意 +5。双方「救った回数」+1。自分に喜び +15 |
| 交戦に入る | 本人 ↔ 3 マス内の同国の交戦中の戦友 | 信頼 +3、好意 +2、「共に戦った回数」+1（2 回合以内は合流） |
| 昇格 | 知人 → 本人 | 尊敬 +5。同じ途径で昇格前に同じ階の同輩は対抗心 +8。本人に喜び +30 |
| 処刑 | 周囲の人 → 処刑者 | 畏怖 +25、自分に恐怖 +15 |
| 処刑・死亡（殺害者あり） | 死者を気にかける人 → 処刑者・殺害者 | 憎悪 +40。死者が大切な人（`Cherished`）ならさらに +20 と血の仇 |
| 死亡 | 死者を気にかける人 | 自分に悲嘆 +40（大切な人なら +20、最愛なら +50 を追加）。死者への好意は忘却しない |
| 死亡：世代を越えた恨み | 死者の存命の子 → 死者が恨んでいた生者 | 死者の憎悪が `Bonds.InheritHateLine` = 60 以上なら、憎悪 + 死者の憎悪 × `InheritHateShare` = 0.5（事由 `InheritedFeud`）。死者の関係簿が消される前に計算 |
| 献上（生贄） | 気にかける人 → 命じた王 | 憎悪 +10、畏怖 +10。自分に怒り +20、絶望 +10 |
| 不倫の発覚 | 裏切られた配偶者 → 不倫した人 / 第三者 | 好意 −25、嫌悪 +30、信頼 −30（婚外子がいれば倍）/ 第三者へ憎悪 +20（婚外子で倍）。裏切られた人に怒り +20・悲嘆 +10、不倫した人に悲嘆 +10 |
| 結婚・出生 | 夫婦 / 親 → 子 / 親同士 | 結婚：互いに好意 +10、喜び +20。出生：親 → 子 好意 +40、親同士 好意 +10 |
| 都市の攻略・防衛 | 攻略した人同士 / 守った人同士 / 戦わなかった市民 → 守った人 | 好意 +5、信頼 +5 / 好意 +5、信頼 +5 / 恩義 +5 |
| 都市を奪われる | 市民 → 新しい主の国・王 | 国民の身分、帰属意識は 10 から（なければ）、新しい王へ畏怖 +30。自分に絶望 +25、恐怖 +15、怒り +10 |
| 都市を得た・失った国 | 国民 → 自国の頭 | 得た：尊敬 +5・畏怖 +5、失った：尊敬 −5・畏怖 −5 |
| 神託の成就・奇観の完成 | 国民 → 自国の頭 | 尊敬 +10 / +5 |
| 城主の任命 | 新城主 → 王 | 恩義 +15、好意 +5 |
| 命令拒否 | 王 → 本人 | 信頼 −15 |
| 勅令の完了 | `EdictDone.<勅令 Id>` | 賞賜、恩寵、降格、離間、醜聞などそれぞれの行（表末尾） |
| ヨグの国の出生 | 新生児 → 代行者 / 国の頭 | 信頼 50 / 忠誠 40 |

「気にかける人」は死者への好意が `Bonds.MournAffection` = 50 以上、または恋人・親友・友人・親族。怪物は関わらない。「戦友」「周囲の人」は `Bonds.ComradeRadius` = 3 マス以内で数える。心境の悲嘆・怒り・恐怖は性格で増幅したあと、さらに本人の効果「心境の振れ幅」`MoodSwingPct`（悲嘆は「悲嘆」`GriefPct` も）だけ倍率を上げる。

### 二、同居（毎年）

| 規則 | 内容 |
| --- | --- |
| 基本 | 同じ都市に住む 2 人は、型間関係の相性が正なら好意が毎年 `Bonds.TogetherPerYear` = 6 × 相性 × 外向性、信頼が `TogetherTrustPerYear` = 2 × 相性 × 外向性だけ伸びる。負なら嫌悪が好意と同じ量で伸び、信頼は信頼の伸びの `TogetherDistrustShare` = 0.5 倍の量で下がる（0 未満にはならない）。来歴は「Together」1 件に合流 |
| 上限 | 同居だけで伸びるのは `Bonds.TogetherCap` = 60 まで。同じ建物で働く・同じ家なら `TogetherWorkBonus` / `TogetherHomeBonus` = 1 倍ずつ加算し、上限は `TogetherCloseCap` = 75 |
| 未婚の同居 | 都市の効果 `UnwedTogetherPct`（ダゴンの浴場など）があると、未婚同士で相性が正の 2 人の好意がその割合だけ増える |
| 型間関係 | `TypeRelations.csv`（16 × 16、socionics の型間関係表を十六タイプに換算）と `TypeRelationKinds.csv`（相性：双対 1.0、活性 0.8、鏡像 0.6、同一 0.5、半双対 0.4、幻想 0.3、受益（受け手）0.3、業務・類似 0.2、受益（与え手）・監督（監督側）0、準同一 −0.1、反対 −0.3、超自我 −0.5、監督（される側）−0.6、衝突 −1.0） |
| 恋慕 | 自分が相手に惹かれ（性向）、双方の有効な好意が `Bonds.LoveNeedAffection` = 45 以上、自分から相手への相性が `LoveNeedAffinity` = 0.3 以上なら、恋慕が毎年 `LovePerYear` = 10 伸びる。性別は問わない。情愛・生育は `LifeStage.RomanceAge` = 18 歳から |
| 性向 | 18 歳になった年に決める（ハンドルのハッシュで決め、乱数列を動かさない）。基数は異性 `OrientHetero` = 60、両性 `OrientBi` = 20、同性 `OrientHomo` = 15、無性 `OrientAce` = 5（％）。外向的感覚・外向的直観が高い（`OrientHighLine` = 65 以上）と両性・同性 × 1.5、内向的感覚が高いと異性 × 1.2、育った国が同性婚を許す / 禁じると両性・同性 × 1.3 / × 0.7、親が同性カップルならさらに × 1.2。主人公と怪物は無性 |

### 三、社会規則（その場で計算、保存しない）

`SocialRules.csv`。`GetEffective` を読むたびに前提を判定して補正する。

| 前提 | 補正 |
| --- | --- |
| 同じ神を信じる | 好意 +10 |
| どちらも神を信じるが神が違う | 信頼 −10 |
| 同じ途径 | 尊敬 +5 |
| 相手の序列が自分より 2 段以上高い | 畏怖 +10、尊敬 +10 |
| 両国が交戦中 | 信頼 −20 |

「誰を信じるか」は `FPerson::MainGod`（主信のキャッシュ）を読む。

### 四、伝播（一段だけ）

出来事で自分の誰かへの憎悪が増えると、自分の親友・恋人のその人への嫌悪が同じ量の `Bonds.SpreadShare` = 30% 増える。恩義も同様に好意として伝わり、さらに恩人の子それぞれへの好意も 30% 増える。事由は `Hearsay`、原因者は自分。出来事のときだけ伝わり、同居と忘却は伝わらない。

### 五、忘却

関係ネットワークの `XWNetwork::TickFade` が全種類まとめて行う（年ごとの回落率は関係ネットワークの文書を参照）。憎悪と怒りは「恨みの深さ」、悲嘆は「情の厚さ」で遅くなる。

### 六、身分線（毎年）

`BondRules.csv`。Need をすべて満たし、Also のどれか 1 つ（空なら不要）を満たし、Unless を 1 つも満たさなければ付与。Clear のどれかを満たせば撤去。対称の身分は両側が満たして初めて付与し、どちらかが撤去線を割れば外す。対象が死んだら変えない。

| 身分 | 付与 | 撤去 |
| --- | --- | --- |
| 友人 | 好意 ≥ 50 かつ 信頼 ≥ 30 | 好意 < 30 |
| 親友 | 好意 ≥ 70 かつ 信頼 ≥ 50、かつ救った回数 ≥ 1 または共に戦った回数 ≥ 3 | 好意 < 20（このとき仲違い：互いに憎悪 + `Bonds.FallOutResentment` = 10、対抗心を `FallOutRivalry` = 60 まで補う） |
| 恋人 | 恋慕 ≥ 70（結婚は不要） | 恋慕 < 40 |
| 最愛 | 恋慕 ≥ 90、信頼 ≥ 70、恋人として 4 年以上 | 恋慕 < 40 |
| 血の仇 | 出来事でその場で付与 | 外さない |

宿敵・好敵手・戦友は保存しない。使う側が数値を読む：対抗心 ≥ 60 で好敵手、憎悪 ≥ 70 で宿敵、戦友は「共に戦った回数」（義兄弟の条件は `Romance.SwornBattles` = 2 回以上）。義兄弟・情欲・憧れ・嫉妬・後追いなどの情愛の規則は `World/Romance`（恋愛と一族）が持つ。

### 七、心境

心境は関係簿のうち対象が「自分」の 1 本（悲嘆・怒り・恐怖・喜び・絶望）。関係イベント表で対象 `Self` と書いて付け、忘却は関係ネットワーク。読み手は民心（士気）、神の注視（欲望の読み）、厭戦（悲嘆＋絶望）など。

### 八、性格係数

`XWPersonality::GetTrait`（人物の傾向表から換算、0.8 ～ 1.25）。関係規則は 3 つを読む。

| 傾向 | 主に見る機能 | 作用 |
| --- | --- | --- |
| 恨みの深さ `Vengeance` | Fi | 出来事の憎悪・怒りに掛ける。忘却では割る |
| 外向性 `Extraversion` | 外向 4 機能の平均 − 内向 4 機能の平均 | 同居の変化量に掛ける |
| 情の厚さ `Warmth` | Fe | 出来事の恩義・好意・悲嘆に掛ける。悲嘆の忘却では割る |

### 九、立場（信仰・帰属意識・忠誠）

| 規則 | 内容 |
| --- | --- |
| 改宗の入口 | 改宗は必ず `XWStances::SetBelief(人, 神, 事由)`。新しい神の信仰度を少なくとも `Stances.FaithOnConvert` = 60 に上げ、それ以上の他の神は 60 − 10 に下げて新しい神を最高にする。どの神も信じなくなるときは、信仰線を越えている神を `Stances.FaithDropTo` = 30 に下げる。主信が変わると世界イベント `BeliefChanged` を出す |
| 累積型の信仰 | `XWStances::AddFaith`：信仰度（0 ～ 100）だけを加減し、同じ事由の来歴は 1 件にまとめる。加えた結果「最高かつ `Stances.FaithLine` = 40 以上」の神が変われば `SetBelief` で改宗 |
| 主信 | 「信仰度が最高で信仰線以上の神」。`FPerson::MainGod` にキャッシュし、書くのは `SetBelief` だけ（コミット前フックの `Scripts/check_maingod.py` が守る）。`GetMainGod` はキャッシュ、`GetMainGodByFaith` はその場で計算 |
| 信仰（毎年） | 主信の神は +2（`FaithDevotionPerYear`、上限 `FaithMax` = 100）、他の神は 5% 回落（`FaithCoolingPercent`、事由 Cooling） |
| 帰属意識（毎年） | 自国の「国民」でなければ入籍（`XWStances::Naturalize`：身分を付け、帰属意識を少なくとも `Stances.IdentityStart` = 50 に）。国民になった後は毎年 +2（`IdentityPerYear`）で 80（`IdentityMax`）まで |
| 信仰による帰属 | 主信の神が自国の主神でなければ自国へ毎年 −2（`IdentityOtherFaithPerYear`、事由 OtherFaith）。その神が他国の主神ならその国へ +2（`IdentitySharedFaithPerYear`、事由 SharedFaith） |
| 他国への帰属の回落 | 自国でない文明への帰属意識は、過去 1 年に回落以外の来歴がなければ毎年 −5（`IdentityCoolingPerYear`） |
| 国の頭 | `FXWWorld::GetRulerOf`：王がいれば王、いなければ首都の建国者（存命で自国の人なら）、それ以外は自国で序列最高の人（同点は帰属意識が高い順、さらに登録順）。毎年の年頭に一度決める |
| 忠誠（毎年） | 国の頭と自分の都市の城主へ（頭が城主を兼ねれば 1 回）。目標 = `Stances.LoyaltyBase` 30 + 0.3 × 尊敬 + 0.2 × 好意 + 0.2 × 信頼 + 0.2 × 畏怖 − 0.6 × 憎悪（有効値で読む）、国の頭への目標には効果「王への忠誠目標」`LoyaltyTarget` を加え、0 ～ 100 に挟む。毎年目標へ `LoyaltyApproach` = 20% 近づき、その頭に初めて向けるときは目標値をそのまま取る |
| 都市の主流信仰 | `XWStances::GetCityMajorityGod` がここで計算する（伝道・主人公の能力が呼ぶ）。自分の都市の城主は関係ネットワークの職守「城主」`Governs` を読む |

### 十、入門（`World/Entry`）

| 規則 | 内容 |
| --- | --- |
| 師弟 | 毎年の年頭（加齢の前）、去年 12 歳になり今年働き始めた人が、同じ都市で同じ仕事（同じ建物の持ち場、同じ耕地、同じ種類の派遣任務）をする成人から師匠を 1 人選ぶ。その仕事の熟練が最高の人、同点なら本人の好意が高い人、さらに登録順。関係ネットワークに「師匠」`Mentor` を書き、弟子 → 師匠の好意 + `Posts.MentorAffectionApprentice` = 15、師匠 → 弟子 + `MentorAffectionMentor` = 5。見つからなければ入門せず、後から補わない |
| 同郷 | 生まれた都市 `FPerson::BirthCity` が同じ（`XWEntry::AreTownsfolk`、保存しない） |
| 同期 | 同じ国で、初任官の年（関係カウンタ `FirstOffice`）が同じ（`XWEntry::AreCohort`） |

## 状態とセーブ

| 項目 | 内容 |
| --- | --- |
| 持つ状態 | 自分の状態はない。情感・身分・心境・立場・カウンタ・来歴はすべて関係ネットワークにある（性向も「人 → 興味 `Attract.Male` / `Attract.Female`」への「惹かれる」）。表はメモリ上の読み込み結果 |
| 主信のキャッシュ | `FPerson::MainGod`（人物のセーブに含まれる）。書くのは `XWStances::SetBelief` だけ |
| セーブ | 独自の区画はない。関係ネットワークの `Network` / `NetworkArchive` 区画に入る。種類・カウンタ・興味の追加はデータなので形式は変わらない |
| 確定性 | 乱数を振らない。年次処理は並べ替えた主体の順で回すので、ロード前後で同じ結果になる |

## 文字表

| ファイル | キー接頭辞 |
| --- | --- |
| `Content/XW/Text/<言語>/Data.csv` | `TypeRelationKinds.<Id>.Name`（型間関係の名前）、`RelationReason.<行 Id>`（関係イベント表の行ごとの事由。人物パネルの来歴で表示）、`Interests.Attract.Male.Name` / `Interests.Attract.Female.Name`（性向の対象） |

言語は `zh-Hans` と `ja`。関係の種類名・カウンタ名は関係ネットワークのキー（`RelationKinds.*`、`RelationCounters.*`）を使う。開発コマンドとログは英語で、文字表を使わない。

## 画面

| 画面 | 参照 |
| --- | --- |
| 人物パネルの「人の心」ページ：我が神と本国への態度（尊敬・畏怖・憎悪・恩義、忠誠、帰属意識、国民、信仰）、親しい人と仇（`XWBonds::GetCare` / `GetGrudge` で並べ、左クリックで来歴の事由を展開）、同郷、心境と望み | `DocsJA/ui.md` の「人物パネル（人物面板）」行 |
| 人物パネルの才能ページ：熟練者と師匠 | 同上 |
