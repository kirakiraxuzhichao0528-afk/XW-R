# 開局と建国（开局与建国）

<!-- AUTO:BEGIN（scripts/gen_docs_ja.py が生成。手で直さない） -->
| 項目 | 内容 |
| --- | --- |
| ID | `YOG.CivBirth` |
| 系統 | 神々（`GODS`） |
| 層 | L3 |
| 実装状況 | 稼働中 |
| 中国語の原本 | `DevDocs/2-Systems/GODS/开局与建国.md` |

### 依存関係

| 方向 | 系統 ID |
| --- | --- |
| 上流（これが呼ぶ・読む） | — |
| 下流（これを呼ぶ・読む） | `BASE.Story` |

### コードの場所

| 単位 | ファイル |
| --- | --- |
| `XWCore: World/CivilizationBirth` | `Source/XWCore/Public/World/CivilizationBirth.h`<br>`Source/XWCore/Private/World/CivilizationBirth.cpp` |
| `XWCore: World/CivBirthParams` | `Source/XWCore/Public/World/CivBirthParams.h` |
| `XWCore: World/YogStart` | `Source/XWCore/Public/World/YogStart.h`<br>`Source/XWCore/Private/World/YogStart.cpp` |
| `XWCore: World/YogStartParams` | `Source/XWCore/Public/World/YogStartParams.h` |
| `XWCore: World/Adam` | `Source/XWCore/Public/World/Adam.h`<br>`Source/XWCore/Private/World/Adam.cpp` |

### データ表（`Content/XW/Data/`）

- `Params.csv#CivBirth`
- `Params.csv#YogStart`
- `Params.csv#Adam`
- `Protagonist.json`

### 骨格（共有データ）との関係

| 骨格 | 読み書き |
| --- | --- |
| `AGENT.Sequence` | 読み |
| `BASE.Chronicle` | 読み書き |
| `YOG.Reason` | 読み書き |
| `BASE.Network` | 読み書き |
<!-- AUTO:END -->

## 概要

ゲームの始まりと、文明の誕生・滅亡を受け持つ系統。真開局では、プレイヤーが 5 つの候補地から首都を選ぶと主人公（代行者、門の鍵の準神）がヨグの国を建て、アダムがその場で首都に最初の一人を産む。

アダムは理性の樹の投影の中心（樹根）に囚われた準神で、人類はすべて彼が産む。旧支配者ごとに始祖を一人ずつ産み、始祖は自分で城址を選んで歩いて行き、建国して王になる。

国が城をすべて失えば、人々は国籍のない信徒に戻り、信仰度の一番高い者が再建を率いる。人が死に絶えれば城は無主の城、主神が滅びれば無信仰の城になる。

プレイヤーにとっては「首都選び → 最初の一人 → 周りに他国が生まれていく」という序盤の流れそのもの。アダムは在囚中、ヨグの国に神性を漏らし、倒れかけた主人公を救い、権能を貸す。こうした関わりはナイアーラトテップの「隠し事」として扱われる。

## 構成要素

### データ構造

| 名前 | 場所 | 内容 |
| --- | --- | --- |
| `FCivBirthParams` | `World/CivBirthParams.h` | `Params.csv` の CivBirth 段。開国者の城址探し、始祖のばらまき、城址評価の重み（`FSiteWeights`）、無信仰の城の受け入れ線など。`bHumanEmergence`（アダムが人を産むか）は調整値ではなく、真開局でだけ立つ |
| `ECivBirthSeed` | `World/CivilizationBirth.h` | 新文明がどこから生まれたか：`Wildland`（無主の地）／`FaithlessCity`（無信仰の城） |
| `FCivBirthResult` | 同上 | 一回の誕生の結果（文明・神・城・種・収容人数） |
| `FProtagonistDef` | `World/YogStart.h` | 主人公の固定データ（`Protagonist.json`）：性別・年齢・四維の成長・理性容量 |
| `FYogStartParams` | `World/YogStartParams.h` | `Params.csv` の YogStart 段 |
| `EYogStartResult` | `World/YogStart.h` | 首都建設の結果：`Ok` / `AlreadyFounded` / `NoPlayerGod` / `BadSite` / `EmptyName` / `NoCivilization` / `NoRoom` |
| `FAdamParams` | `World/Adam.h` | `Params.csv` の Adam 段 |
| `FWorldAdam` | 同上 | アダムの状態（セーブの `AdamState`） |

### 関数群

| 名前空間 | 関数 | 役割 |
| --- | --- | --- |
| `XWYogStart` | `GetProtagonist`、`FindYogCivilization` | 主人公の固定データ、ヨグの国の取得 |
| `XWYogStart` | `RecommendSites`、`GetCandidateAreas` | 首都の候補地 5 か所と、その周囲の見える範囲 |
| `XWYogStart` | `WhyNotSite`、`CheckFound`、`SuggestCityName` | 首都にできない理由、建てられるかの判定、都市名の提案 |
| `XWYogStart` | `Found` | 首都建設：ヨグの国を作り、主人公を造って首都に入れ、cpp 内の静的関数 `BirthFirstPerson` でアダムが最初の一人を産む |
| `XWCivBirth` | `TickCivilizationBirth` | 毎年の文明の生滅処理（下の流れ） |
| `XWCivBirth` | `ReapFallenGods`、`IsCivilizationDefunct`、`DisbandCivilization` | 滅んだ神の後始末、人が死に絶えた文明の解散 |
| `XWCivBirth` | `GetUnclaimedCities`、`GetFaithlessCities`、`TickOccupation` | 無主の城・無信仰の城の一覧、誰かが入った城の帰属変更 |
| `XWCivBirth` | `ScoreCitySite`、`ScoreCitySiteSeenBy`、`ChooseFounderSite` | 城址の評価（文明 6 の `StandardSettlePlot` の重みを流用、算出方法は本作独自）と開国者の城址選び |
| `XWCivBirth` | `TickHumanEmergence`、`TickFounders` | アダムが始祖を産む／開国者が歩いて建国する |
| `XWCivBirth` | `FoundCityAt` | 指定タイルに城を建てる（建てた人が最初の城主）。開国者の建国・首都建設・指令の建城が共用 |
| `XWAdam` | `FindTreeRootTile`、`SeedGuardians` | 樹根のタイル、看守の天使の配置 |
| `XWAdam` | `IsCaged`、`IsFreed`、`IsGuardian`、`IsImmobile` | 状態の問い合わせ（在囚のアダムと看守は移動力を回復しない） |
| `XWAdam` | `TryRescueHero`、`Free`、`TickYear` | 主人公の救命、救出、毎年の神性漏出 |
| `XWAdam` | `BearForCity`、`OnBornForCity`、`NoteCivPeople` | 夫婦のいない城に食糧でアダムが人を産む、産んだ後の処理、国の人数の記録 |
| `XWAdam` | `SpawnAdam` | 真開局でアダムと看守を造る（すでにいれば造らない。シナリオでは `{"Do":"SpawnAdam"}`） |
| `XWAdam` | `SetBirthPool`、`GetBirthPoolRemaining`、`TakeFromBirthPool` | 出生池（設計済みの人物）の投入・残数・取り出し。池が空なら呼び出し側が既定テンプレートの乱数生成に戻る |

### 毎年の処理の流れ（`TickCivilizationBirth`）

| 順 | 処理 | 生まれるもの |
| --- | --- | --- |
| 1 | `ReapFallenGods` | 主神が滅びた文明 → 無信仰の城、国籍のない人 |
| 2 | 人が死に絶えた文明を `DisbandCivilization` で解散 | 無主の城 |
| 3 | 城をすべて失った文明（プレイヤーの国を除く）を解く | 国籍のない信徒（信仰はそのまま）、年代記「文明の覆滅」 |
| 4 | `TickOccupation` | 無主の城に入った人による帰属変更 |
| 5 | `TickHumanEmergence` | 始祖 |
| 6 | `TickFounders`（`bAllowWildlandBirth` が立っているとき） | 新しい文明 |

## 主なルール

| ルール | 内容 |
| --- | --- |
| 開局 | プレイヤーは候補地 5 か所（`YogStart.RecommendedSites` 5、互いに `YogStart.RecommendedSpacing` 6 タイル以上離す）からしか選べない。各候補地の `YogStart.CandidateSight` 3 タイル以内だけが見え、建都後この 5 か所はヨグの国の既知範囲として残る |
| 主人公 | `Protagonist.json` の固定データ（男・20 歳・四維成長 3.5・理性容量 2800、名前は文字表）で造る。最初から門の鍵の準神（ヨグに受封、術式は封印、神性は準神の閾値まで、維持費なし）。ヨグを信じ、首都を建てた瞬間から城主（王）になる |
| 最初の一人 | 首都建設の直後、アダムが首都に一人を産む（テンプレート `AdamChild`、ヨグを信じ、アダムを親として記録）。生まれると `XWEvents::Signal("Born")` で物語エンジンに知らせる |
| 乱数 | 主人公と最初の一人は世界の初期シードから作る独立した乱数列を使い、世界の乱数列を消費しない。同じ地図なら同じ人が生まれる |
| 開局資金 | 国庫に初期金貨と、`YogAbilities.StartDivinity`（300）の神性が入る |
| アダムと看守 | 黒山羊の途径（`Path.Shub`、神は生成しない）の準神。樹根の中心タイルに移動力 0 で囚われ、看守の天使 `Adam.GuardianCount`（2）柱が隣のタイルで動かずに守る |
| 在囚中の恩恵 | 毎年 `Adam.LeakDivinity`（20）の神性をヨグの国の国庫へ漏らす。主人公が倒れかけると主人公の神性上限 × `Adam.RescueShare`（0.5）を国庫へ注ぎ込む（アダム自身の神性が上限）。その後 `Adam.RescueCooldown`（10）年は救えない。万子同感・血脈牽引の権能を主人公に貸す |
| アダムの救出 | 樹根に「樹根の下のアダムの牢」という神跡の探索点（テンプレート `Adam.Prison`、難度 5）がある。樹根の中心から 1 タイル以内に立てば到着（浮遊地塊で断崖に囲まれ、飛べる者しか登れない）。看守と神跡と同じやり方で戦い、看守が全員倒れれば `XWAdam::Free` でアダムは隊長の国に入籍し、移動力が戻る。以後は神性の漏出・権能の貸与・救命をしない |
| 始祖 | 毎年、文明も生きた無国籍の信徒も持たない旧支配者（滅んでおらず、ヨグでもない）一柱ごとに、アダムが始祖を一人産む。出生池から先に使い、年齢 `Adam.BornMinAge` ～ `BornMaxAge`（18 ～ 24）、その旧支配者を信じ、アダムを父とする |
| 始祖の置き場所 | 既存の城・始祖・樹根から離れた所ほど高評価（`CivBirth.FounderSpreadCap` 12 タイルまで）。周囲 2 リングにある、その神の好む地形（`Pathways.csv` の `FounderTerrain`）1 タイルごとに `CivBirth.FounderTerrainBonus`（1）を加える。足元は建城可能で、樹根ではないこと |
| 建国 | 開国者は自分から `CivBirth.FounderSearchRadius`（6）タイル以内で城址を選ぶ（建城と同じ合法判定、樹根は不可）。なければ範囲を倍にして最大 2 回探し直す。毎年城址へ歩き、着けば建城して王になる。その神の他の無国籍信徒も一緒に入籍する |
| 城址の待ち | 城址が不正になればその年に選び直す。同じ側の者は道を譲り、他人が立っていれば最大 `CivBirth.FounderWaitTurns`（2）年待ってから選び直す |
| 守られた開国者 | 城址を選び建国するまでの開国者は、負傷しても神性 1 で止まり瀕死にならない（ヨグの国の者が攻撃したときは除く） |
| アダムが城に産む | 産める夫婦のいない城では、アダムが食糧で成人を産んで入れる（無信仰、王への信頼・忠誠 +`Adam.BornTrust` / `BornLoyalty` 各 10）。国の生存者が `Adam.StopAtPeople`（10）人に達するとその国には産まなくなる。滅亡後に再建した国は数え直し |
| 滅亡と再建 | 国が城をすべて失う → 人は無国籍の信徒に戻り、信仰度の最も高い者が再建を率いる。信徒が全滅 → アダムが新しい始祖を産む（救出後も同じ）。神が滅びていれば再建しない |
| 覆滅 | 人が死に絶えた文明は「文明の覆滅」を記録し、城は無主の城になる。主神が滅びた文明の城は無信仰の城になる。プレイヤーの国は城を失っても解散しない（主人公の滅びは神の系統の「神国」を参照） |
| 無信仰の城の占領 | 城内の無所属の人の、来た者への態度（来た国への帰属意識 + 来た者への好感）÷ 2 の平均が `CivBirth.ShelterAttitude`（20）以上なら受け入れて入籍し、新しい国への帰属意識は最低 `CivBirth.ShelterIdentity`（30）。詳細は寝返りの系統 |
| 猶予期間 | 最初の `YogStart.GraceTurns`（5）年は、他国がヨグの国に宣戦せず、巣はヨグの城を狙わない。真開局では他国同士も宣戦せず、巣はどの城も狙わない |

## 状態とセーブ

| 状態 | 場所 | セーブ |
| --- | --- | --- |
| アダムの状態（救出済みか、救出した年、看守、次に救命できる年、城に産んだ人数） | `FWorldAdam`（`FXWWorld::AdamState`） | セクション `AdamState`（`bFreed`、`FreedTurn`、`Guardians`、`RescueReadyTurn`、`Births`） |
| アダム本人 | `FXWWorld::Adam`（人のハンドル） | セクション `Adam` |
| 開国者が選んだ城址・待った年数 | `FPerson::FounderSite`、`FounderWaitTurns` | 人の項目に含まれる |
| その国にアダムがもう産まないか | `FCivilization::bAdamDone` | 文明の項目に含まれる |
| アダムが産んだ人の印 | 関係ネットワークの親族（父・母ともにアダム、理由 `AdamChild`）。判定は `XWKin::IsAdamChild` | 関係ネットワークのセクション |
| 主人公の固定データ | `Protagonist.json` | セーブしない（データ表） |

世界セーブの版は 210（`FXWWorld::SaveStateVersion`）。

## 文字表

| ファイル（`Content/XW/Text/<言語>/`） | キー | 用途 |
| --- | --- | --- |
| `Core.csv` | `YogStart.*`（`NotOnMap`、`Water`、`Mountains`、`Landmark`、`Territory`、`Occupied`、`NotStandable`、`TooClose`、`Invalid`） | 首都にできない理由（`WhyNotSite`） |
| `Enums.csv` | `Enum.EYogStartResult.*`、`Enum.ECivBirthSeed.*` | 結果コードと誕生の種の表示名 |
| `Data.csv` | `Protagonist.Name` | 主人公の名前（日本語「代行者」） |
| `Content.csv` | `Name.AdamGuardian`、`Name.PeopleOf`、`Name.DefaultCapital` | 看守の名前、無国籍の民の呼び名、既定の首都名 |
| `Content.csv` | `God.<途径>.AncientCiv` | 首都名の提案（`SuggestCityName`） |
| `Chronicle.csv` | `ChronicleText.CivilizationFell` | 年代記「文明の覆滅」 |

## 画面

| 画面 | 関係 |
| --- | --- |
| `DocsJA/ui.md` の「首都選び（选首都）」の行 | 候補地 5 か所の表示と首都の選択（`WhyNotSite`、`SuggestCityName`、`CheckFound`、`Found`） |
| `DocsJA/ui.md` の「開局ウィザード（开局向导）」の行 | 首都選びに至る開局の手順 |
| `DocsJA/ui.md` の「探索点と神跡（探索点与神迹）」の行 | 樹根のアダムの牢（看守の数と状態） |
| `DocsJA/ui.md` の「人物パネル（人物面板）」の行 | アダムが産んだ人（`XWKin::IsAdamChild`）の印 |
