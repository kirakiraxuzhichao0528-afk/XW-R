# 関係ネットワーク（关系网络）

<!-- AUTO:BEGIN（scripts/gen_docs_ja.py が生成。手で直さない） -->
| 項目 | 内容 |
| --- | --- |
| ID | `BASE.Network` |
| 系統 | 社会（`SOCIETY`） |
| 層 | L2 |
| 実装状況 | 一部実装 |
| 中国語の原本 | `DevDocs/2-Systems/SOCIETY/关系网络.md` |

### 依存関係

| 方向 | 系統 ID |
| --- | --- |
| 上流（これが呼ぶ・読む） | — |
| 下流（これを呼ぶ・読む） | `LAND.Government`、`YOG.Faith` |

### コードの場所

| 単位 | ファイル |
| --- | --- |
| `XWCore: World/Network` | `Source/XWCore/Public/World/Network.h`<br>`Source/XWCore/Private/World/Network.cpp` |
| `XWCore: World/Interests` | `Source/XWCore/Public/World/Interests.h`<br>`Source/XWCore/Private/World/Interests.cpp` |
| `XWCore: World/Territory` | `Source/XWCore/Public/World/Territory.h`<br>`Source/XWCore/Private/World/Territory.cpp` |

### データ表（`Content/XW/Data/`）

- `RelationKinds.csv`
- `RelationCounters.csv`
- `Interests.csv`
- `Params.csv#Network`

### 骨格（共有データ）との関係

なし
<!-- AUTO:END -->

## 概要

人・組織・文明・神・都市・興味のあいだの関係を一か所で「保存・照会・記帳」する系統で、骨格（共有データ）の一つでもある。自分では何も判断しない。関係を変える規則は各系統（関係規則、恋愛と一族、神の注視、官爵と派閥、外交など）が持ち、書き込みは必ず統一入口 `XWNetwork` を通る。
信仰・帰属意識・忠誠、城主や王の職守、聖職、血縁と婚姻、家族などの組織、神の注視、領地、国と国の関係はすべてここに入っている。どの関係にも「なぜそうなったか」の来歴が残り、人物パネルで理由として見える。
底層約束 `C0-13`：関係ネットワークのデータで支えられる機能は、ここから読み、ここへ書く。別の数値・カウンタ・固定期限・人選び規則を並行して立てない。

## 構成要素

| 種類 | 名前 | 役割 |
| --- | --- | --- |
| 列挙 | `ERelationModule` | 関係の九類（種類表の `Module` 列）：`Emotion`（情感）・`Bond`（絆）・`Kin`（血縁と出自）・`Organization`（組織と官爵）・`Stance`（立場）・`Self`（自己：心境・目標・好み）・`Divine`（神→人）・`Nation`（国際関係）・`Asset`（組織の資産） |
| 列挙 | `ENetNodeKind` | ネットワーク上の点の種類：`Person`・`Civilization`・`God`・`Self`（心境の対象＝自分）・`Organization`・`Interest`・`City` |
| 構造体 | `FNetNode` | 1 つの点。種類＋ハンドルの位置と世代番号で識別する（ハンドルは再利用されないので死者も識別できる）。`Of(...)`、`MakeSelf`、`OfOrganization`、`OfInterest` で作る |
| 構造体 | `FRelationKindDef` | `RelationKinds.csv` の 1 行：`Id`、`Module`、`Group`、`bLabel`（身分か数値か）、`Subject`、`Target`、`bExclusive`、`bSymmetric`、`bKeepOnDeath`、`DecayPerYear`、`DecaySlowedBy`、`Name`。`IsPost()` は「組織と官爵」の組 `Post`（職守）か |
| 構造体 | `FRelationCounterDef` | `RelationCounters.csv` の 1 行：カウンタの `Id`、主体と対象の種類、`Name` |
| 構造体 | `FRelationTie` | ある主体から 1 つの対象への 1 本（1 組 1 本）：`Target`、`FirstTurn` / `LastTurn`、数値 `Values`（`FRelationValue`）、身分 `Labels`、最近の来歴 `Recent`、あふれて捨てた来歴の件数 `ArchivedCount`、カウンタ `Counters`（`FRelationCounter`） |
| 構造体 | `FRelationSource` | 来歴 1 件：`Kind`、`Reason`（事由 Id）、`SinceTurn` ～ `Turn`、`Delta`（身分は +1 付与 / −1 撤去）、`By`（原因者） |
| 構造体 | `FRelationBook` | 1 主体の関係簿（`Ties`）。心境は対象が `Self` の 1 本 |
| 構造体 | `FNetNodeName` | 書いた時点の名前と所属文明名（死者・滅亡国の表示用） |
| 構造体 | `FNetOrganization` | 組織表の 1 行：`Id`（＝添字）、`Kind`（`Family`、体制の組織、機関、`Fief`、派閥 `Faction`、任務の隊 `Errand`）、`Name`、`Founder`、`FoundedTurn`、`bEnded`、`Pathway`。削除しない |
| 構造体 | `FRelationNetwork` | 世界全体の関係ネットワーク（`FXWWorld::Network`）：`Books`、`Names`、`Organizations`、逆引き `Holders` / `Inbound` / `LabelIn` |
| 構造体 | `FRelationWriteOptions` | 書き込みオプション：`Reason`、`By`、`MergeTurns`、`bQuiet` |
| 構造体 | `FNetChange` / `FNetChangeListenerRegistrar` | 変化の通知と、聞き手の登録口 |
| 構造体 | `FNetworkParams` | `Params.csv` の Network 段（`RecentSources`、`AdeptTurns`、`AcquaintanceCap`） |
| 構造体 | `FInterestDef` / `EInterestCategory` | 興味リスト `Interests.csv` の 1 行（`Id`、`Category`、`Reading`、`Name`）とカテゴリ |
| 構造体 | `FTasteParams` / `ETasteTier` | 好き嫌いの数値（`Params.csv` の Tastes 段）と段階（`Interests.h` に定義、規則は好みと欲求の系統） |

| 関数群 | 主な関数 |
| --- | --- |
| 定義表 | `XWNetwork::GetKinds`、`FindKind`、`FindCounter`、`GetModuleId`、`GetNodeKindId` |
| 書き込み | `XWNetwork::Add`（数値の加減）、`SetValue`、`SetLabel`（身分の付与・撤去）、`AddCount`、`CreateOrganization` |
| 読み取り | `XWNetwork::Get`、`HasLabel`、`HasLabelAny`、`GetCount`、`FindTie`、`FindBook`、`GetSubjects`（並べ替え済み、年次処理用）、`FindSubjectsToward`（逆引き）、`FindHolder`（職守の現職）、`Cares`、`GetNodeName`、`Describe`、`FindOrganization` / `FindOrganizationMutable` |
| 年次処理 | `XWNetwork::TickFade`（忘却）、`TrimAcquaintances`（知人の上限）、`PruneDead`（死者の関係簿の整理） |
| セーブ | `XWNetwork::SerializeBooks`、`SerializeOrganizations`、`RebuildHolders` |
| 興味 | `XWInterests::GetAll`、`Get`、`Find`；技芸の熟練 `AddProficiency` / `GetProficiency` / `IsAdept`；好き嫌いの読み書き `GetTaste` / `AddTaste` / `SetTaste` / `GetTasteTier` / `GetTastes` |
| 領地 | `XWTerritory::SetControl`（唯一の書き口）、`GetCities`、`GetControllers`、`GetSharedTerritory` |

処理の流れ：各系統の規則が `XWNetwork::Add` / `SetLabel` / `AddCount` を呼ぶ → 種類表で主体・対象・取り得る値を検査し、合わなければ書かずに理由を返す → 数値を 0 ～ 100 に挟み、実際に加わった量で来歴を残す（あふれた古い来歴は捨てて件数だけ数える）→ 登録済みの聞き手に変化を通知する。年頭には `TickFade` → `TrimAcquaintances` の順で整理する。

## 主なルール

| 規則 | 内容 |
| --- | --- |
| 役割分担 | ここは保存・照会・記帳だけ。「なぜ変わるか」は各系統が持つ：情感・身分・心境・信仰・帰属・忠誠は関係規則、血縁・婚姻・家族は恋愛と一族、注視は神の注視、職守と聖職は官爵と派閥 |
| 種類表 | `RelationKinds.csv`、現在 134 種。誰から誰への関係かで九類（`ERelationModule`、表の `Module` 列）に分ける。情感 11（人 → 人の数値：好意、嫌悪、信頼、尊敬、軽蔑、畏怖、恩義、憎悪、恋慕、対抗心、情欲）・絆 12（人 → 人の身分：友人、親友、恋人、最愛、義兄弟、婚姻禁止〔以上対称〕、血の仇、寵臣、弱み、耳目、昇格の名指し、人質）・血縁と出自 7（父、母、養親、配偶者、元配偶者、師匠、嫁いできた国 `MarriedFrom`〔人 → 元の国。政略結婚の一方が死んだとき両国の好意を減らす相手を引く〕）・組織と官爵 67（一員 `Member`・長 `Head`〔一族・任務の隊・派閥に共通。排他は組織の種類ごと〕、従属領主、聖職 54 種 `Office.*`〔組 Office〕、職守 10 種〔組 Post：城主、君主、世継ぎ、指定担当 7 種 `Duty.*`〕）・立場 7（帰属意識、国民、忠誠、信仰、恐れ、捕虜、駐在使節）・自己 17（心境 5〔組 Mood：悲嘆、怒り、恐怖、喜び、絶望〕、目標 8〔組 Aim：求愛、復讐、出世、蓄財、家族を守る、信仰、注視を求める、探求〕、好み・嫌悪・惹かれる〔人 → 興味〕、好むもの〔神 → 興味〕）・神→人 4（注視度、注視された、神に選ばれた、神の不興）・国際関係 7（好意、怨み、面識、同盟、従属国、禁輸、態度）・組織の資産 2（支配、所属）。名前は文字表 `RelationKinds.<Id>.Name` |
| 恨みは憎悪 | 恨みの種類はなく、受けた仕打ちも深い仇もすべて憎悪 `Hatred` に書く。派閥の不満は関係ではなく派閥自身の状態 `FFactionState::Discontent`（官爵と派閥の系統） |
| 組み合わせの検査 | 読み込み時に検査する。情感は人 → 人の数値。絆は人 → 人の身分、血縁と出自は人 → 人の身分（嫁いできた国だけ文明が対象）。立場の身分は文明・神・都市が対象のものだけ。組織と官爵は人 → 組織の身分、その組 Post（職守）は人 → 都市か文明の身分。組織の資産は組織 → 都市か文明の身分（数値は文明が対象のときだけ）。国際関係は文明が対象、神→人は人か文明が対象。自己のうち心境は自分への数値、目標は身分、好みと性向は興味への数値。自分を対象にできるのは心境と目標だけ。主体は国際関係が文明、神→人が神、好みと性向が神か人、組織の資産が組織、その他は人。対称にできるのは人同士・国同士の身分だけ。書き込み時にも種類・値・主体と対象の種類を照らし、合わないものや自分自身への関係は書かずに理由を返す |
| 1 組 1 本 | 主体ごとに関係簿 1 冊、対象ごとに `FRelationTie` 1 本。この 1 本がある＝交わりがあった |
| 数値 | 0 ～ 100。書き込み時に挟み、来歴には挟んだ後の実際の加算量を記す |
| 来歴 | 1 本につき最近 `Network.RecentSources` = 10 件。あふれた最古の 1 件は捨て、関係には捨てた件数 `ArchivedCount` だけを残す |
| 合流 | `MergeTurns` ≥ 0 のとき、直近の来歴が同じ種類・同じ事由・同じ原因者で、そのターン数以内なら合流する（開始ターンは据え置き、終了ターンを更新）。同居・忘却・一つの戦いが毎年 1 行ずつ積もらない。`bQuiet` は交わりとして数えない（忘却） |
| 対称と排他 | 対称の身分（友人、親友、恋人、義兄弟、最愛、婚姻禁止、国同士の同盟）は両側を同時に書き・外す。排他の種類は付与時に他の対象からの同種を外す |
| 職守 | 組織と官爵の組 `Post`（`FRelationKindDef::IsPost()`：城主 `Governs`、君主 `Rules`、世継ぎ `Heir`、指定担当 `Duty.*`）。人 → 都市 / 文明の身分で、1 対象に 1 人だけ。新任を書くと前任のラベルは自動で外れる（来歴を 1 件残す）。現職は逆引き `Holders` から `FindHolder` で引く |
| 聖職 | 官の Id ごとに 1 種（`Office.*`、組 Office）、「人 → 自国の機関（組織）」の身分として記録する（機関に属さない官は王庭）。兼官は複数の種類を持つこと |
| 領地 | 組織の資産「支配」`Controls`（組織 → 都市、ラベル）が領地。書くのは `XWTerritory::SetControl` だけ。規則側は `XWTerritory` で照会し、関係簿を直接めくらない。都市が消えても記録は残り、照会では飛ばす。体制の組織がどの国に属するかは「所属」`OrganOf`（組織 → 文明） |
| カウンタ | 関係ごとの回数（救った回数、共に戦った回数、初任官の年、熟練など）。`RelationCounters.csv` に登録された 54 種だけが使える。未登録、または主体・対象の種類が違うと書けず読むと 0、警告を 1 件残す。「このターン数内は重複して数えない」を指定できる。来歴は残さない |
| 変化通知 | 数値・身分・カウンタが変わるたびに登録済みの聞き手へ通知する（原因者 `By` 付き）。忘却とゼロ変化は通知しない。現在の聞き手は神の注視 |
| 気にかける | `XWNetwork::Cares`：好意が指定の線以上、恋人、親友、義兄弟、配偶者、実の親子・養親子、最愛、情欲が線以上 |
| 死者の名前 | 書くときに主体・対象の名前と所属文明名を `Names` に記録。`GetNodeName` は生者なら現在の名前、死者・滅亡国なら記録した名前を返す |
| 死者の関係簿 | 人が死ぬと `PruneDead` で本人の関係簿を消し、家系の身分（父、母、養親、配偶者、元配偶者）だけを身分とカウンタごと残す（数値と来歴は消す）。逆引きからも外す。他人から死者への関係は、その人も死ぬまで残す |
| 知人の上限 | 年頭の忘却の後 `TrimAcquaintances`：生者から生者への身分のない関係が `Network.AcquaintanceCap` = 50 を超えたら、数値がすべて 0 でカウンタもないものから、次に数値の絶対値とカウンタの合計が軽い順に消す（同点はハンドル順）。身分付き（血縁、婚姻、師匠、恋人、親友、義兄弟、職守など）は数えず消さない。死者・神・国・都市・興味への関係は対象外 |
| 忘却 | `TickFade`：毎年、生者の各数値を種類表の `DecayPerYear` だけ 0 に向けて戻す。`DecaySlowedBy` に傾向が書かれた種類はその性格係数で割る（憎悪と怒りは「恨みの深さ」、悲嘆は「情の厚さ」で遅くなる）。来歴「Fade」1 件にまとめ、交わりとは数えない。生きている神の関係簿も忘却する（性格係数なし）。死者・滅びた神の関係簿は変えない。信仰・帰属・忠誠は回落欄が空で、立場の規則が自分で管理する |
| 年ごとの回落率 | 情感：嫌悪 15%、好意・軽蔑・畏怖・対抗心 10%、信頼・恩義・恋慕 5%、尊敬 3%、憎悪 2%、情欲 20%。心境：怒り・恐怖・喜び 40%、悲嘆 25%、絶望 20%。注視度 10% |
| 興味 | 興味リスト `Interests.csv`（神と人で共用、現在 87 行）。行番号がノード番号なので末尾に追加するだけで、削除や並べ替えはしない（`C0-10`）。カテゴリは珍品・活動・事柄・原始の欲望・技芸・性向の対象・関係の変化 |
| 熟練 | 人 → 技芸の「熟練」カウンタ `Proficiency`。`Network.AdeptTurns` = 3 年以上で熟練者 |
| 確定性 | 乱数を振らない。セーブは点で並べ替えて書く（`C0-04`） |
| 開発コマンド | `XW.Net.Show <人>`、`XW.Net.Add <人> <種類> <self / civ:番号 / god:番号 / 人> <量>`（身分は > 0 で付与、それ以外で撤去。事由は Dev） |

## 状態とセーブ

| 項目 | 内容 |
| --- | --- |
| 持つ状態 | `FXWWorld::Network`（`FRelationNetwork`）：関係簿 `Books`（人が死んでも消さず、`PruneDead` で整理）、名前 `Names`、組織表 `Organizations`、逆引き `Holders`（職守：種類 → 対象 → 現職）・`Inbound`（対象 → 関係を持つ主体）・`LabelIn`（種類 → 対象 → その身分を持つ主体） |
| セーブ | 世界状態の `Network` 区画（`SerializeBooks`：関係簿と名前）、`Organizations` 区画（`SerializeOrganizations`）。いずれも並べ替えて書く。`FRelationTie` は `Target`、`FirstTurn`、`LastTurn`、`Values`、`Labels`、`Recent`、`ArchivedCount`、`Counters` の順。来歴は `Kind`、`Reason`、`Turn`、`SinceTurn`、`Delta`、`By`。組織は `Id`、`Kind`、`Name`、`Founder`、`FoundedTurn`、`bEnded`、`Pathway` |
| セーブに入らない | 逆引き 3 種（ロード時に `RebuildHolders` で関係簿から再構築）、種類表・カウンタ表・興味リスト（データ） |
| 版 | 形式が変わったらセーブ版 `FXWWorld::SaveStateVersion`（現在 210）を上げる。種類やカウンタの追加はデータなので形式は変わらない |
| ターン時序 | 年 1 回（`XWAging::IsNewYear`）、立場の漂移と離反判定の後に `TickFade` → `TrimAcquaintances`。その後に情愛、関係規則の身分線が続く |

## 文字表

| ファイル | キー接頭辞 |
| --- | --- |
| `Content/XW/Text/<言語>/Data.csv` | `RelationKinds.<Id>.Name`（関係の種類名。聖職は `RelationKinds.Office.*`、指定担当は `RelationKinds.Duty.*`）、`RelationCounters.<Id>.Name`（カウンタ名）、`Interests.<Id>.Name`（興味名。珍品は資源表の `Resources.<Id>.Name` を使う）、`RelationReason.<事由 Id>`（来歴の事由。人物パネルが読む） |
| `Content/XW/Text/<言語>/Core.csv` | `Network.Self`（心境の対象「自分」の表示名） |

言語は `zh-Hans` と `ja`。開発コマンドとログは英語で、文字表を使わない。

## 画面

| 画面 | 参照 |
| --- | --- |
| 人物パネルの「人の心」ページ：我が神と本国への態度（尊敬・畏怖・憎悪・恩義、忠誠、帰属意識、国民、信仰）、親しい人と仇（左クリックで最近の来歴を展開）、家族、心境と望み | `DocsJA/ui.md` の「人物パネル（人物面板）」行 |
| 人物パネルの身分欄：聖職・機関、爵・封地、派閥 | 同上 |
| 国際関係（好意・怨み・態度・同盟など）の表示 | `DocsJA/ui.md` の「外交パネル（外交面板）」行 |
