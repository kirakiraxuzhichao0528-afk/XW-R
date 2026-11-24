# 恋愛と一族（情爱与家族）

<!-- AUTO:BEGIN（scripts/gen_docs_ja.py が生成。手で直さない） -->
| 項目 | 内容 |
| --- | --- |
| ID | `LAND.Family` |
| 系統 | 社会（`SOCIETY`） |
| 層 | L3 |
| 実装状況 | 一部実装 |
| 中国語の原本 | `DevDocs/2-Systems/SOCIETY/情爱与家族.md` |

### 依存関係

| 方向 | 系統 ID |
| --- | --- |
| 上流（これが呼ぶ・読む） | — |
| 下流（これを呼ぶ・読む） | — |

### コードの場所

| 単位 | ファイル |
| --- | --- |
| `XWCore: World/Family` | `Source/XWCore/Public/World/Family.h`<br>`Source/XWCore/Private/World/Family.cpp` |
| `XWCore: World/Romance` | `Source/XWCore/Public/World/Romance.h`<br>`Source/XWCore/Private/World/Romance.cpp` |
| `XWCore: World/Kin` | `Source/XWCore/Public/World/Kin.h`<br>`Source/XWCore/Private/World/Kin.cpp` |

### データ表（`Content/XW/Data/`）

- `Params.csv#Family`

### 骨格（共有データ）との関係

| 骨格 | 読み書き |
| --- | --- |
| `BASE.Network` | 読み書き |
| `BASE.Chronicle` | 読み書き |
| `DRIVE.Commands` | 読み書き |
| `YOG.Reason` | 読み書き |
<!-- AUTO:END -->

## 概要

人がどこから来て、誰と家庭を持ち、誰が誰を継ぎ、一族がどう生まれるかを扱う。血縁・婚姻・一族はすべて関係ネットワークに置き、この系統はそれを書き換える規則を持つ。
3 つの単位からなる：血縁と婚姻の読み書き（`World/Kin`）、婚姻・出産・一族の組織（`World/Family`）、感情が選択を動かす規則（恋慕・情欲・義兄弟・嫉妬・殉情・婚俗・養子など、`World/Romance`）。
恋愛・婚姻・出産はすべて 18 歳から（`LifeStage.RomanceAge`）。12 歳の成人は人物特性が定まるだけで、恋愛の対象にはならない。主人公は無性で、恋も結婚もせず、慕われるだけである。

## 構成要素

### データ構造

| 名前 | 場所 | 中身 |
| --- | --- | --- |
| `FFamilyParams` | `World/Family.h` | `Params.csv` の Family 段：`FertileMotherMax`、`FertileFatherMax`、`ChildAttributeSpread`、`ChildFaithShare`、`ChildFaithMin`、`MarryAffectionLine`、`LoverMarryTrust`、`DivorceAffectionBelow`、`DivorceDislikeLine`、`DivorceHatredLine` |
| `FRomanceParams` | `World/Romance.h` | `Params.csv` の Romance 段：情欲、出産の父親、暗恋、仰慕、冷遇、義兄弟、殉情、血の仇、嫉妬、寵臣の粛清、禁じられた恋、養子、遺産争い、色仕掛け、身内を人質に取る、の各数 |
| `FNetOrganization` | `World/Network.h`（関係ネットワーク） | 一族そのもの：`Id`、`Kind`（`Family`）、`Name`、`Founder`、`FoundedTurn`、`bEnded` |
| `MarriageCustoms.csv` | `Content/XW/Data/` | 婚俗：`Subject`（Default / God）・`Id`・`SameSex`（Allow / Forbid） |

### 関数

| 単位 | 関数 | 役割 |
| --- | --- | --- |
| `XWKin`（読み） | `GetFather` / `GetMother` / `GetChildren` / `GetSiblings` / `GetGrandparents` / `GetGrandchildren` / `GetAdoptiveParents` / `GetSpouse` / `GetExSpouses` / `GetLateSpouses` / `IsPoliticalMarriage` / `IsCloseKin` / `IsAdamChild` | 親族の読み出し。アダムは読み口では「いない」扱い |
| `XWKin`（書き） | `SetParent` / `SetAdamAsParent` / `Adopt` / `Marry` / `Divorce` | 親・養親・婚姻・離婚の記録 |
| `XWFamily` | `IsAdult` / `CanMarry` / `Wed` | 結婚の可否と挙式（世界事件「結婚」） |
| `XWFamily` | `TickYear` / `TickFamilies` | 年頭：一族の結算 → 各城の組み合わせ → 不倫の発覚 → 離婚 |
| `XWFamily` | `PickParents` / `MakeChild` / `OnChildBorn` | 城の人口増加時の出産：父母選び、子の生成、誕生後の記録 |
| `XWFamily` | `GetLineParent` / `GetFamily` / `GetFamilyHead` / `GetFamilyMembers` / `GetDisplayName` | どちらの親に属すか、一族・族長・成員、同名時の表示名 |
| `XWRomance` | `AllowsSameSex` / `GodForbidsSameSex` / `CustomAllows` | 婚俗の判定 |
| `XWRomance` | `HasCrush` / `IsJealousEnough` / `IsAdmirer` / `IsRoyal` / `HasSecretRomance` / `ExposeSecretRomance` / `GetMostCherished` / `BreakOath` | 感情の計算と、他系統（醜聞・監視・勅令）からの呼び口 |
| `XWRomance` | `TickYear` / `TickTurn` / `DescribePair` | 年次・ターン次の結算、二人の関係の情愛の行（開発コマンド `XW.Net.Rules` の続き） |
| `XWDialogue`（謁見） | `FindCrushOf` | 謁見の意図「痴情を利用する」用：その人が暗恋している相手のうち恋慕が最も深い人 |
| `XWYogAbilities`（心の声） | `GetSecrets` | 心の声の隠し事。欲望（`Lust`）はこの系統の情欲を読む |

### 処理の流れ（`XWWorldTurn.cpp` の年頭 `FXWWorld::ResolveYear`）

| 順 | 処理 |
| --- | --- |
| 1 | `XWRomance::TickYear`（関係ネットワークの忘却の後、身分線の前）：恋人・同伴の年数 → 仰慕 → 情欲と一夜の契り → 義兄弟 → 仰慕者の嫉妬と冷遇 → 恋敵の嫉妬 → 殉情 → 禁じられた恋の露見 → 養子 |
| 2 | `XWBonds::TickYearBonds`（身分線） |
| 3 | `XWFamily::TickYear`：`TickFamilies`（入族・一族の創設・族長の補充）→ 各城の組み合わせ → 不倫の発覚 → 離婚 |
| 毎ターン | `XWRomance::TickTurn`：色仕掛けで送り込んだ者が本気になる判定 |
| 城の増加 | `PickParents` → `MakeChild`（乱数流 `EXWRandom::Birth`）→ `OnChildBorn`。両親を選べなければアダムが生む（`XWAdam::BearForCity`、アダムがまだ生んでいる間） |
| 死亡 | 死亡イベントの受け手：配偶者を元配偶者に書き換え、族長の継承、遺産争い、城内で死んだ人の私財の相続 |

## 主なルール

### 血縁と婚姻（`World/Kin`）

| 項目 | 内容 |
| --- | --- |
| 血縁 | 子 → 父、子 → 母だけを保存（各 1 人、排他）。開局の投入者と各時代に孕まれるアダムの子は、アダムを父かつ母として記録（`SetAdamAsParent`） |
| 養親 | 子 → 養親の `Adoptive`（排他でない。同性夫婦なら 2 人とも）。実の親の記録も残す。子・近親・気にかける人の計算には実子と同じく入るが、兄弟姉妹・祖父母・孫は実の親だけで見る |
| その場で求める親族 | 子（逆引き）、兄弟姉妹（同父か同母。`bFullOnly` で同父同母のみ）、祖父母、孫 |
| 近親 | 3 代以内：二人それぞれ自分・親（養親含む）・祖父母を取り、重なれば近親。近親は結婚できない |
| 結婚 | 二人とも現配偶者がいないときだけ（重婚なし）。配偶者は対称・排他。政略結婚はその関係上の計数「政略結婚」`Political` で表す |
| 離婚 | 双方の配偶者を元配偶者に変える |
| 死別 | 死亡イベントで、生き残った側の配偶者を元配偶者に変え、計数「死別」`Widowed` を記録（生者 → 故人）。`GetExSpouses` は離婚分だけ、`GetLateSpouses` は死別分だけを返す |
| 嫁ぎ元 | 国同士の婚姻同盟（盟約の勅令 `MarriageAlliance`、外交カード）で相手国の王族と結婚した人には、人 → 元の文明のラベル `MarriedFrom`（Kin 類、組 Origin）が付く。その人は相手国の籍に入り首都へ移る。夫婦の一方が死ぬと、両国の恩が減る |
| アダムの子 | 読み口（父・母・兄弟姉妹・祖父母・近親）はアダムを飛ばし、アダムには子がいない扱い。したがってアダムの子同士は結婚でき、それぞれが自分の一族の始祖になる。`IsAdamChild` だけが別に問う |

### 婚姻（`World/Family`）

| 項目 | 内容 |
| --- | --- |
| 結婚の可否 | `CanMarry`：ともに生存、怪物でない、18 歳以上（`LifeStage.RomanceAge` ＝ 18）、ともに現配偶者なし、別人、近親でない、婚俗が許す（同性婚・信じる神・王の婚姻禁止）。不可の理由は `Gone` / `NotAdult` / `Married` / `SamePerson` / `CloseKin` / `Forbidden` / `Faith` / `Banned`。同性も結婚できる（子は生まれない） |
| 結納・持参金 | ない（結婚でお金は動かない） |
| 自動の組み合わせ | 毎年頭、各城で組み合わせ可能な市民（18 歳以上、未婚、主人公でない）を二人ずつ見る。恋人同士が先（双方の恋慕の小さい方が高い組から）だが、互いの信頼がそれぞれ自分の線（`LoverMarryTrust` ＝ 50 ÷ 自分の「従順さ」）を超えたときだけ結婚し、届かなければ恋人のまま。恋人のいない人は、双方の好意がそれぞれの線（`MarryAffectionLine` ＝ 20 ÷ 自分の「従順さ」）に届けば結婚（連れ合い、事由 Match）。1 人 1 年 1 回まで |
| 不倫の発覚 | 毎年頭、組み合わせの後・離婚の前：既婚者に別の恋人がいて、配偶者がその人と同じ城の市民なら発覚（第三者ごとに 1 回、計数 `AffairFound`）。婚外の子が生まれたらその場で必ず発覚。世界事件 `Cheated`（Count 1 ＝ 恋人、2 ＝ 婚外の子）と `RivalFound` を発し、反応は人際事件表による |
| 離婚 | 毎年頭：どちらかの好意が `DivorceAffectionBelow` ＝ 10 未満で、かつ嫌悪が `DivorceDislikeLine` ＝ 50 以上または憎悪が `DivorceHatredLine` ＝ 30 以上なら離婚（事由 Sour） |
| 賜婚 | 指令 `ArrangeMarriage`（王が下す文明の指令）：自国の二人を結婚させ、政略結婚になる。プレイヤーが下すと聴令を通る（`Obedience.csv` の危険度 5、賜婚される一人目で判定）ので、引き延ばし・交渉・拒否がありうる |
| 結婚の結果 | 世界事件「結婚」`Married`（Count 1 ＝ 賜婚）・「離婚」`Divorced`。人際事件表：新婚の二人に喜び ＋20・互いの好意 ＋10、双方の親に喜び ＋10 |
| 至親の扱い | 配偶者・亡き配偶者・親子は「気にかける人」（死去で哀悼）であり、Cherished（至親の死の悲嘆）で、気にかける度合いに `CareCloseBonus` が加わる |

### 出産と一族（`World/Family`）

| 項目 | 内容 |
| --- | --- |
| 母 | 城の人口が増えるとき、その城の市民で 18 歳 ～ `FertileMotherMax` ＝ 45 歳の女性。子の少ない母が先（同数なら母のハンドル順）。母 1 人は 1 年に 1 人まで |
| 父 | 配偶者・恋人、または互いの情欲が `Romance.ChildLustLine` ＝ 30 以上の人のうち、母の恋慕が最も深い人（同じなら配偶者が先）。男性、18 歳 ～ `FertileFatherMax` ＝ 60 歳、同じ城。誰もいなければ代替として同じ城の成人男性（18 ～ 60 歳、立っている、怪物でも主人公でもない、母の 3 代以内の近親でない、母からの憎悪か恐れが `Romance.ChildAvoidLine` ＝ 40 未満）から、母の「好意＋気にかける度合い」が最も高い人（同じならハンドルの小さい方） |
| 夫婦でない場合 | 婚外の子になる。どちらかが既婚なら、その場で配偶者に発覚する |
| 両親がいないとき | アダムがまだ生んでいれば、アダムがその城に 1 人生む |
| 子 | `MakeChild`：0 歳。性別・名前・性格はランダム（性格は遺伝しない）。四能力 ＝ 両親の平均 ×［1 − `ChildAttributeSpread`, 1 ＋ それ］（0.1） |
| 誕生後 | `OnChildBorn`：父母を記録。各神への信仰度 ＝ 両親の平均 × `ChildFaithShare` ＝ 0.5（`ChildFaithMin` ＝ 0.5 未満は記録しない）。外見はまずランダム、肌・髪・目の色は項目ごとに父か母から。文明は生まれた城の文明、理性は理性プールから割り当て。属する側の親に一族があれば入族。両親には経歴「子をもうけた」（人際事件表 `ExpHadChild`） |
| どちらに属すか | `GetLineParent`：序列の高い親、同じなら父。故人は凡人扱い。片方しか記録がなければその親 |
| 一族とは | 関係ネットワークの組織（`ENetNodeKind::Organization`、種類 `Family`）。成員は人 → 一族の `Member` ラベル（排他）、族長は `Head` ラベル（ともに Organization 類、組 Member） |
| 一族の創設 | 毎年頭 `TickFamilies`：ある人の属する親（親世代）と、その親の属する親（祖父母世代）の両方に一族がなければ、祖父母世代を始祖として一族を開き、名前は「始祖名＋家」（文字キー `Family.Name`）。始祖と、属する側をたどった子孫（未入族の人）を全員入れる。開局の人には親がいないので、一族は 3 代目の誕生から現れる |
| 入族 | 子は誕生時に属する親の一族へ。毎年頭にも補い、最大 4 代まで下へ伝える |
| 族長 | 創設時、始祖が生きている成人なら始祖、そうでなければ最年長の成人成員。毎年頭に補う。族長が死ねば一族内で最年長の成人の子（男女問わず）、いなければ最年長の成人成員、それもいなければ空席。生きた成員がいなくなれば断絶（記録は残る）。世界事件 `FamilyFounded`（Person ＝ 始祖）・`FamilyHeadChanged`（Person ＝ 新族長、Other ＝ 前任）、Count ＝ 一族 Id |
| 年代記 | 一族の創設と族長の交代はそれぞれ年代記に 1 件記す（`ChronicleKinds.csv` の `FamilyFounded`：始祖、`FamilyHeadChanged`：新族長、相手名は前任）。人物の部、重要度 1、当事国向け、布告は出さず、年報の要約に入る。年代記に載った人は「重要人物」（`XWExperience::IsNotable`）となり、死後に故人の記録が残る |
| 表示名 | `GetDisplayName`：生きている別人と同名のときだけ括弧を付ける。一族があれば「名（某家）」、なければ父の記録で「名（父名の息子／娘）」、それもなければ「名（いる城）」、城外なら所属文明。故人は関係ネットワークに記録した名前のまま。人物パネル、都市パネルの市民一覧、年代記・布告の人名（記録時点の写し）などで使う |
| 相続 | 城内で死んだ人の私財は、配偶者 → 子（年長順）→ 親の順に、誰もいなければ自国首都の国庫へ。地図上で死んだ場合はその場に落ちる |

### 恋愛と絆（`World/Romance`）

状態はすべて関係ネットワーク（感情・身分・計数）に置き、この単位は何も保存しない。確率はハンドル＋ターンのハッシュで振り、乱数流は使わない。対象はすべて 18 歳以上。

| 感情 | 内容 |
| --- | --- |
| 性的指向 | 18 歳になった年頭に決め、「人 → 興味 男性／女性」への惹かれ（100 / 0）として保存。基本の割合は異性 `Bonds.OrientHetero` ＝ 60、両性 `OrientBi` ＝ 20、同性 `OrientHomo` ＝ 15、無性 `OrientAce` ＝ 5（％）。性格や育った国の婚俗、同性の養親で倍率がかかる。恋慕は惹かれる性別に向けてだけ育ち、無性の人は恋慕も情欲も育たない |
| 暗恋 | 計算：自分の恋慕が `CrushLine` ＝ 40 以上で、相手からは 40 未満（`HasCrush`） |
| 痴情を利用する | 謁見で、誰かを暗恋している人にだけ選べる意図 `ExploitCrush`（`DialogueIntents.csv`、見る傾向は「貪」）。王がその暗恋の相手を持ち出す：好の段 ＝ 信頼 ＋4・感謝 ＋6、中 ＝ 信頼 ＋2、悪 ＝ 憎悪 ＋4・信頼 −3。暗恋の相手（暗恋のうち恋慕が最も深い 1 人、`XWDialogue::FindCrushOf`）も同席していれば、その人の王への嫌悪 ＋`Dialogue.ExploitCrushDislike` ＝ 5。暗恋の相手がいなければ選べない（`Command.DialogueNoCrush`） |
| 欲望（心の声） | 王が心の声を聴くと、隠し事に「欲望」が加わる：情欲が最も強い 1 人（配偶者・恋人は除く）で、`YogAbilities.InnerVoiceLine` ＝ 20 に届いたときだけ載る（`XWYogAbilities::GetSecrets` の `Lust`）。心の声の台詞にも「{Name}を手に入れられたら。」（`Voice.Lust`）として出る |
| 最愛 | 身分 `Soulmate`（対称）：恋人になって 4 年（計数 `LoverYears`）、双方の恋慕 90 以上、信頼 70 以上（`BondRules.csv`）。恋慕が 40 未満で外れる。最愛の死は悲嘆がさらに ＋50 |
| 情欲 | 感情 `Lust`（毎年 20% 減衰）：同じ城、惹かれる、相性 `LustNeedAffinity` ＝ 0.2 以上なら、毎年 ＋`LustPerYear` ＝ 15 × 性格「貪」。`FlingLine` ＝ 60 に届き、相手も惹かれ、恋人でなければ一夜の契り（1 人 1 年 1 回）：情欲はゼロに戻り、互いの好意 ＋`FlingAffection` ＝ 5、計数 `Fling`、世界事件 `Fling`。配偶者が同じ城にいれば発覚 |
| 友情 | 親友は好意 20 未満で外れ、その時点で仲違い：互いの憎悪 ＋`Bonds.FallOutHatred` ＝ 10、対抗心を `FallOutRivalry` ＝ 60 まで引き上げる（事件 `FellOut`。宿敵の身分は別に持たない） |
| 義兄弟 | 自ら結ぶものだけ：同伴（`SwornBattles` ＝ 2 回以上ともに戦った）として `SwornComradeYears` ＝ 3 年、互いの信頼 `SwornTrust` ＝ 70 以上、同性か互いに惹かれない → 年頭に `SwornSibling`。片方が相手に害をなす勅令の担当者や小隊になると誓いを破ったことになり、義兄弟が外れて相手の憎悪 ＋`OathBrokenHatred` ＝ 15 |
| 目上への憧れ | 自国の王や自城の城主への尊敬が `AdmireRespect` ＝ 60 以上で惹かれるなら、恋慕が毎年 ＋`AdmireLovePerYear` ＝ 5（相手の好意は問わない） |

| 感情が動かすこと | 内容 |
| --- | --- |
| 仰慕者 | 自国の王への恋慕が `AdmirerLine` ＝ 60 以上。王の寵臣・側近への対抗心が毎年 ＋`AdmirerEnvyPerYear` ＝ 10。`NeglectYears` ＝ 2 年続けて謁見も褒賞も恩寵もなければ、恋慕 −`NeglectLove` ＝ 10、王への憎悪 ＋`NeglectHatred` ＝ 5 |
| 殉情 | 最愛か義兄弟が死ぬと（計数 `Bereaved`）、次の年頭に `GriefDeathChance` ＝ 10% × 「情に厚い」で後を追う（死因 `Grief`） |
| 至親の仇 | 至親が殺されると憎悪がさらに ＋20 して血の仇になる。犯人が他国人なら `Vengeance` を記録し、`VengeanceYears` ＝ 4 年の間、犯人が生きていればすべての命令に背く（理由 `Vengeance`） |
| 生贄が最愛 | 献人の生贄を悼む者のうち、生贄の最愛だった人は王への憎悪がさらに ＋10（人際事件表 `SacrificeResentSoulmate`） |
| 嫉妬 | 同じ人を恋慕する者同士（ともに `JealousyLoveLine` ＝ 40 以上）は対抗心が毎年 ＋`JealousyPerYear` ＝ 15。`JealousyImpeachLine` ＝ 60 で自国の神官が恋敵を弾劾する上奏を出す |
| 私的な暗殺 | 個人目標「復讐」が特定の人（恋敵・血の仇）に向き、憎悪 70 以上なら、年頭に自分で金貨 30 を出して暗殺任務を立てる（規則は「規則 AI」カード）。露見すると狙われた側の憎悪 ＋30、自国の王の信頼 −20 |
| 寵臣の粛清 | 規則 AI の国で王が代わると、前王の寵臣で職位のある者は `PurgeFavoriteChance` ＝ 50% で降職。プレイヤーの国では自動では起きない |
| 遺産争い | 親が死んだとき、成人した子同士で好意が `QuarrelAffectionBelow` ＝ 30 未満なら互いの憎悪 ＋`QuarrelHatred` ＝ 5 |
| 色仕掛けが本気に | 色仕掛け任務の途中、送り込まれた者が毎ターン `SeducedChance` ＝ 0.1855 の確率で標的への恋慕 ＋`SeducedLove` ＝ 10（計数 `Seduced`）。`SeducedDefectLine` ＝ 60 に届くとすべての命令に背く（理由 `Seduced`） |
| 戦場 | 感情は戦闘に影響しない |

| 婚俗 | 内容 |
| --- | --- |
| 表 | `MarriageCustoms.csv`：`Default` 行（国、現在は同性婚を許可）と、神（途径）ごとの行（現在は `Path.Scale`・`Path.Ember` が禁止）。国は一律 `Default` |
| 結婚への影響 | 国が許さないか、信じる神が禁じ、かつ信仰度が `ForbiddenFaithLine` ＝ 80 以上の本人は結婚しない。王の婚姻禁止（身分 `MarriageBanned`）も阻む。勅令「婚姻の許可」は婚俗を見ない（禁じる神の信者の自国民は王への軽蔑 ＋`PermitContempt` ＝ 5） |
| 禁じられた恋 | 婚俗が禁じる同性の恋人も恋人にはなれるが結婚できない。二人が同じ城にいれば露見（1 組 1 回、計数 `ForbiddenFound`）：禁じる神を信じる同国人が二人への軽蔑 ＋`ForbiddenContempt` ＝ 10 |
| 秘めた情事 | 既婚で恋人がいる、一夜の契りがあった、未露見の禁じられた恋、のいずれか（`HasSecretRomance`）。醜聞と監視が読み、醜聞の「暴露」は配偶者の発覚または禁じられた恋の露見になる |
| 養子 | 同性の夫婦、または子を産めない夫婦（妻が出産年齢を過ぎ子がいない）は毎年 `AdoptChance` ＝ 20% で、自城の両親（養親含む）が亡い子を 1 人養子にする：養親を記録し、養親から子への好意 ＋`AdoptAffection` ＝ 40 |

## 状態とセーブ

この系統に専用のセーブ項目はない。

| 状態 | 置き場所 | セーブ |
| --- | --- | --- |
| 父・母・養親・配偶者・元配偶者 | 関係ネットワークの人 → 人のラベル（`RelationKinds.csv` の Kin 類：組 Kin ＝ `Father`・`Mother`・`Adoptive`、組 Marriage ＝ `Spouse`・`ExSpouse`）。忘却せず、死後も残る | 関係ネットワークと一緒に保存 |
| 嫁ぎ元 | 人 → 文明のラベル `MarriedFrom`（Kin 類、組 Origin。書くのは盟約の婚姻同盟） | 関係ネットワークと一緒に保存 |
| 政略結婚・死別 | 関係上の計数 `Political`・`Widowed`（`RelationCounters.csv`） | 関係ネットワークと一緒に保存 |
| 一族（名前・始祖・創設ターン・断絶） | `XWNetwork` の `Organizations`（`FNetOrganization`） | 入る（`Network.Organizations`、セーブ版 109 で追加） |
| 成員・族長 | 関係ネットワークのラベル `Member` / `Head`（Organization 類） | 関係ネットワークと一緒に保存 |
| 一族の創設・族長の交代の記録 | 年代記（`FamilyFounded`・`FamilyHeadChanged`） | 年代記と一緒に保存 |
| 恋慕・情欲・最愛・義兄弟などの感情と身分、各計数 | 関係ネットワーク | 関係ネットワークと一緒に保存 |
| 生まれた城 | `FPerson::BirthCity`（城の出産時に書く） | 入る（人物のセーブ） |
| 婚俗表・パラメータ | `MarriageCustoms.csv`、`Params.csv` の Family・Romance 段 | 入らない |

## 文字表

| ファイル（`zh-Hans` / `ja` 共通） | キー | 用途 |
| --- | --- | --- |
| `Data.csv` | `Family.Name`（`{Founder}`） | 一族名「某家」 |
| `Data.csv` | `Name.WithFamily`・`Name.SonOf`・`Name.DaughterOf`・`Name.InPlace` | 同名時の表示名 |
| `Data.csv` | `RelationKinds.<種類>.Name`、`RelationCounters.<計数>.Name` | 父母・配偶者・恋慕・情欲・最愛など、関係ネットワークの種類名（関係ネットワーク系統の文字） |
| `UI_Person.csv` | `UI.Person.Parents`・`Spouse`・`Children`・`SpouseIs`・`KidsN`・`FamilyHead`・`TreeHead`・`TreeParents`・`TreeChildren` など | 人物パネルの家族欄と家系図（画面側のキー） |
| `Chronicle.csv` | `ChronicleText.FamilyFounded`・`ChronicleText.FamilyHeadChanged` | 年代記の一族の創設・族長の交代 |
| `Enums.csv` | `Enum.EChronicleKind.FamilyFounded`・`FamilyHeadChanged`、`Enum.EWorldEventKind.FamilyFounded`・`FamilyHeadChanged` | 年代記・世界事件の種類名 |
| `UI.csv`・`Core.csv` | `UI.Talk.Intent.ExploitCrush`、`Dialogue.Ask.ExploitCrush`・`Dialogue.Reply.ExploitCrush.<段>.Said / .Inner`、`Command.DialogueNoCrush` | 謁見の意図「痴情を利用する」 |
| `UI_Person.csv`・`Voice.csv` | `UI.Person.Secret.Lust`・`UI.Person.SecretLine.Lust`、`Voice.Lust` | 心の声の欲望 |

## 画面

| 画面 | 内容 |
| --- | --- |
| `DocsJA/ui.md` の「人物パネル（人物面板）」行 | 人心ページの「家人」（要約＋「家系図」）。家系図の弾出し層：一族・族長・4 代の人数、両親・同世代（配偶者含む、元配偶者は灰色）・子・孫。アダムの子は「アダムの子」と表示 |
| `DocsJA/ui.md` の「都市パネル（城市面板）」行 | 市民一覧・餓死者一覧の人名に `GetDisplayName` を使う |
| 人物パネルの心の声 | 隠し事の「欲望」と、その相手 |
| 謁見の対話窓（`SXWTalkWindow`） | 意図「痴情を利用する」は暗恋の相手がいる人にだけ並ぶ |
