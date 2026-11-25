# 《虚無の前》日本語ドキュメント

2026-11-18 作成、2026-11-24 更新。中国語の原本は DevDocs/ にある。食い違うときは DevDocs が正。

UE 5.7・C++ で作っているゲーム《虚無の前》（中国語原題《虚无之前》、ゲーム内の日本語表記「虚無之前」）の日本語による解説ドキュメント。開発の正本は中国語の `DevDocs/` で、ここはその要約と翻訳。

| 約束 | 内容 |
| --- | --- |
| 正本 | `DevDocs/`（中国語）。ここと食い違えば DevDocs が正 |
| 時点 | 2026-11-24（コード規約の適用 A・B・D・C 段とその長時間シミュレーション `ara` まで反映）。以後の変更はすぐには反映されない |
| 識別子 | 系統 ID、ファイル名、関数名、データ表名は原文のまま |
| 用語 | 人名・神名はカタカナ、自作語は意味で訳す。`docs/基地/4-参照/日语术语表.md` と `DevDocs/5-Flow/Plans/2.0落地方案/C3/日语功能字与术语补表.md` に従う |
| 設計と現状 | 2.0（作り直し）の設計はほぼコードに落ちた。各系統ページは現状の規則を書き、まだ落ちていない設計が残る系統だけ「新設計」を分けて書く |
| 「未確認」 | 執筆時に確認できなかったこと。推測では書かない |

---

## 一、目次

| ファイル | 内容 | 最初に読むなら |
| --- | --- | --- |
| [00-学習ガイド](00-学習ガイド.md) | Git・GitHub から UE 5.7、C++、本作が使う機能と道具、コードの読み方までの学習の順番。説明は短く、公式ドキュメントと YouTube へのリンク中心 | 新しく参加する人（最初に読む） |
| [01-ゲーム背景](01-ゲーム背景.md) | 世界観（アザトース、三柱神、外なる神、障壁、理性の樹、アダム）、主人公と権能、神々と国、開局、結末、デザインの柱 | 企画・シナリオ・美術の人 |
| [02-システム構成](02-システム構成.md) | ゲームの循環（年 → 年報 → 五年ごとの臨世）、二つの入口（臨世と謁見）、資源の帳簿、10 系統と層、骨格（共有データ）、系統間の依存 | 全員 |
| [03-実装方針](03-実装方針.md) | モジュール構成、コード規約（命名・コメント・ログ分類・決定性・浮動小数点）、データ駆動、文字表、Slate UI、規則 AI と LLM、長時間シミュレーション、セーブ、開発コマンド、テスト、ドキュメント運用、開発制約 `C0` | プログラマ |
| [04-ディレクトリとビルド](04-ディレクトリとビルド.md) | リポジトリのディレクトリ表、ビルドとテストのコマンド、Git LFS、言語の切り替え | プログラマ・新しく参加する人 |
| [05-文字表一覧](05-文字表一覧.md) | `Content/XW/Text/` の全 csv（件数・内容・キー接頭辞）、翻訳状況 | ローカライズ担当 |
| [ui](ui.md) | 画面の一覧（C3 で作り直した UI） | UI・ローカライズ担当 |
| [systems/](#二系統ページ) | 64 系統の詳細ページ | 各系統の担当 |

## 二、系統ページ

ファイル名は `systems/<組>/<系統 ID>.md`（ID の `.` を `_` に置き換え）。2026-11-24 に 64 ファイルすべての実在とリンクを確認した。ID の接頭辞（`BASE` `LAND` `YOG` `AGENT` `OUTER` `DRIVE` `COURT`）は旧分類の名残で、所属組とは一致しないことがある。

| 区分 | 組 | 日本語名 | カード数 |
| --- | --- | --- | --- |
| 核心 | `COURT` | 教廷・朝政 | 7 |
| 核心 | `STORY` | 物語 | 2 |
| 支援 | `ECON` | 経済・都市建設 | 9 |
| 支援 | `GROWTH` | 成長 | 6 |
| 支援 | `SOCIETY` | 社会 | 8 |
| 支援 | `NATIONS` | 国家 | 6 |
| 支援 | `GODS` | 神々 | 6 |
| 駆動 | `DRIVE` | 駆動 | 6 |
| 基盤 | `WORLD` | 世界基盤 | 12 |
| 基盤 | `META` | 進行 | 2 |

### COURT 教廷・朝政（7）

| ID | 日本語名 | 中国語原名 | 一行説明 |
| --- | --- | --- | --- |
| [AGENT.Obedience](systems/COURT/AGENT_Obedience.md) | 聴令 | 听令 | 命令を受けた人が従うか、条件交渉・言い逃れ・拒否をするか、その理由 |
| [COURT.Authority](systems/COURT/COURT_Authority.md) | 王の威望と権能 | 王的威望与权能 | 王の威望（勅令がどこまで届くか）、正統性、主人公の権能 |
| [COURT.CourtDay](systems/COURT/COURT_CourtDay.md) | 臨世と謁見 | 御前日与召见 | ゲームの循環。王の入口は臨世と謁見の二つだけ |
| [COURT.Edicts](systems/COURT/COURT_Edicts.md) | 勅令 | 敕令 | 王が自国に下す命令 |
| [DRIVE.PlayerEvents](systems/COURT/DRIVE_PlayerEvents.md) | 上奏 | 呈报 | ヨグの国でいま処理すべき事柄、上奏、案件 |
| [LAND.Government](systems/COURT/LAND_Government.md) | 制度 | 制度 | 権力の組み立て方：12 段の機構、国策、集権 |
| [LAND.Governor](systems/COURT/LAND_Governor.md) | 官爵と派閥 | 官爵与朋党 | 聖職、城主、継承、封地、派閥 |

### STORY 物語（2）

| ID | 日本語名 | 中国語原名 | 一行説明 |
| --- | --- | --- | --- |
| [BASE.Chronicle](systems/STORY/BASE_Chronicle.md) | 年代記と世界事件 | 编年史与世界事件 | 読める歴史と、AI 向けの「最近の出来事」（骨格） |
| [BASE.Story](systems/STORY/BASE_Story.md) | 物語エンジン | 剧情引擎 | 主幹・断片・創発の三層、語り手、開幕と導入、滅亡の結末と本朝史 |

### ECON 経済・都市建設（9）

| ID | 日本語名 | 中国語原名 | 一行説明 |
| --- | --- | --- | --- |
| [LAND.City](systems/ECON/LAND_City.md) | 都市 | 城市 | 都市、都市の建設、都市の登録、民心 |
| [LAND.Districts](systems/ECON/LAND_Districts.md) | 建物（区画） | 建筑 | 都市の一マスに一棟、機能線ごとに一マスで現地改築 |
| [LAND.Finance](systems/ECON/LAND_Finance.md) | 財政 | 财政 | 人・都市・国庫の間の金の流れ：上納、着服、俸給、未払い、予算配分 |
| [LAND.Improvements](systems/ECON/LAND_Improvements.md) | 土地の経営 | 地块经营 | マスに人を送って改良を作る・直す、伐採、湿地の整地、資源の収穫 |
| [LAND.Production](systems/ECON/LAND_Production.md) | 生産 | 生产 | 生産の予定、購入、生産力の総帳、都市のプロジェクト |
| [LAND.Resources](systems/ECON/LAND_Resources.md) | 資源 | 资源 | 加算資源・戦略資源・珍品（奇珍） |
| [LAND.Trade](systems/ECON/LAND_Trade.md) | 交易路と市場 | 商路与集市 | 交易路の開設、交易路の金貨、浸透、市場 |
| [LAND.Wonders](systems/ECON/LAND_Wonders.md) | 構築神跡 | 构筑神迹 | 人造の奇観の配置と完成 |
| [LAND.Yields](systems/ECON/LAND_Yields.md) | 産出 | 产出 | 産出の軸、マスと都市の産出、三段階の持ち分 |

### GROWTH 成長（6）

| ID | 日本語名 | 中国語原名 | 一行説明 |
| --- | --- | --- | --- |
| [AGENT.Appeasement](systems/GROWTH/AGENT_Appeasement.md) | 理性の葉と装備 | 安抚物与装备 | 固まった理性（品級つき）。装備にするか食べるだけ |
| [AGENT.Exploration](systems/GROWTH/AGENT_Exploration.md) | 探索 | 探索 | 探索地への派遣、章ごとの探索と戦闘、落ち葉の地 |
| [AGENT.Sequence](systems/GROWTH/AGENT_Sequence.md) | 序列と昇格 | 序列与晋升 | 八段の序列、昇格、突破、準神の育成（序列表の骨格） |
| [LAND.Landmarks](systems/GROWTH/LAND_Landmarks.md) | 神跡（天然） | 神迹 | 天然の奇観。ヨグに滅ぼされた外なる神の残骸 |
| [LAND.Progress](systems/GROWTH/LAND_Progress.md) | 星位図 | 星位图 | 科学・文化の二本の幹。あらゆる解放の源 |
| [OUTER.Skills](systems/GROWTH/OUTER_Skills.md) | 術式 | 术式 | 自前・中立の構築・神賜の術式、術式の枠、研究 |

### SOCIETY 社会（8）

| ID | 日本語名 | 中国語原名 | 一行説明 |
| --- | --- | --- | --- |
| [BASE.Bonds](systems/SOCIETY/BASE_Bonds.md) | 関係規則 | 关系规则 | 人と人の感情と身分がどう生まれ、どう変わるか |
| [BASE.Experience](systems/SOCIETY/BASE_Experience.md) | 経歴 | 经历 | 人に経歴を記録する（記帳のみ） |
| [BASE.Network](systems/SOCIETY/BASE_Network.md) | 関係ネットワーク | 关系网络 | 人・組織・文明の間の関係を保存・照会・記帳する（骨格、核心） |
| [BASE.Person](systems/SOCIETY/BASE_Person.md) | 人 | 人 | 一単位が一人：能力値、理性容量、性格、外見、名前、年齢 |
| [BASE.PersonaTags](systems/SOCIETY/BASE_PersonaTags.md) | 人物の詞条 | 角色词条 | 人に付く短い詞条。物語の人選び・規則 AI・LLM の材料 |
| [BASE.Tastes](systems/SOCIETY/BASE_Tastes.md) | 好みと欲求 | 爱好与需求 | 関心事への好き嫌い、いま何が足りないか |
| [LAND.Family](systems/SOCIETY/LAND_Family.md) | 情愛と家族 | 情爱与家族 | 人の出自、誰と家族になるか、継承、分家 |
| [LAND.Loyalty](systems/SOCIETY/LAND_Loyalty.md) | 離反 | 倒戈 | 都市が誰に属するか。住民の立場の投票で決まる |

### NATIONS 国家（6）

| ID | 日本語名 | 中国語原名 | 一行説明 |
| --- | --- | --- | --- |
| [BASE.CityDefense](systems/NATIONS/BASE_CityDefense.md) | 都市の攻防 | 城市攻防 | 城の守り、守備兵、都市の攻撃、占領、破壊 |
| [BASE.Combat](systems/NATIONS/BASE_Combat.md) | 戦闘 | 战斗 | 地図上の単位同士の戦い：攻撃、ダメージ、瀕死、処刑、救助 |
| [BASE.CombatState](systems/NATIONS/BASE_CombatState.md) | 敵味方と交戦 | 敌我与交战 | 「この人は戦闘中か」などの読み取り専用の照会 |
| [BASE.Vision](systems/NATIONS/BASE_Vision.md) | 視界と認知 | 视野与认知 | 各文明が「そう思っている世界」 |
| [LAND.Diplomacy](systems/NATIONS/LAND_Diplomacy.md) | 外交 | 外交 | 関係値、宣戦と講和、使節、取引、情報 |
| [LAND.Monsters](systems/NATIONS/LAND_Monsters.md) | 怪物 | 怪物 | 巣、出現、ドロップ、融合 |

### GODS 神々（6）

| ID | 日本語名 | 中国語原名 | 一行説明 |
| --- | --- | --- | --- |
| [YOG.CivBirth](systems/GODS/YOG_CivBirth.md) | 開局と建国 | 开局与建国 | アダムによる人の投入、文明の誕生、都市の建設地選び、解散 |
| [YOG.Faith](systems/GODS/YOG_Faith.md) | 信仰 | 信仰 | 信仰の三つの経路：親から子、身近な人から、布教 |
| [YOG.Gaze](systems/GODS/YOG_Gaze.md) | 神の注視 | 神注视 | 神が好む関係の変化を起こした人を注視する |
| [YOG.Gods](systems/GODS/YOG_Gods.md) | 神 | 神 | 神の実体：神性、理性（正気の線）、信者、途径、神国 |
| [YOG.Oracles](systems/GODS/YOG_Oracles.md) | 神託 | 神谕 | ヨグが主人公に与える札。臨世ごとに一枚 |
| [YOG.OuterGods](systems/GODS/YOG_OuterGods.md) | 外なる神 | 外神 | 外なる神の接近と降臨、障壁 |

### DRIVE 駆動（6）

| ID | 日本語名 | 中国語原名 | 一行説明 |
| --- | --- | --- | --- |
| [BASE.Weights](systems/DRIVE/BASE_Weights.md) | 規則 AI の重み表 | 规则 AI 权重表 | `AIRules.csv` の重みと閾値 |
| [DRIVE.Commands](systems/DRIVE/DRIVE_Commands.md) | コマンド層と観察層 | 指令与观察 | プレイヤー・規則・LLM が共通に使う動詞、権限、ログ（骨格） |
| [DRIVE.CourtAI](systems/DRIVE/DRIVE_CourtAI.md) | 他国朝廷 AI | 别国朝廷 AI | 他国の王の判断 |
| [DRIVE.LLM](systems/DRIVE/DRIVE_LLM.md) | 大規模言語モデル | 大模型 | オンのとき候補から選び、上奏文を書き、会話を演じる |
| [DRIVE.PlayerInput](systems/DRIVE/DRIVE_PlayerInput.md) | 開発と長時間シミュレーションのツール | 开发与长跑工具 | プレイヤーの命令の出し方、コンソールと開発コマンド |
| [DRIVE.RuleAI](systems/DRIVE/DRIVE_RuleAI.md) | 規則 AI | 规则 AI | 確定的な AI（行動木）。交戦はすべて規則 |

### WORLD 世界基盤（12）

| ID | 日本語名 | 中国語原名 | 一行説明 |
| --- | --- | --- | --- |
| [BASE.Data](systems/WORLD/BASE_Data.md) | データとツール | 数据与工具 | CSV / JSON の読み込み、表をまたぐ検査、再読込、`Params.csv` |
| [BASE.Documents](systems/WORLD/BASE_Documents.md) | 文書と案件 | 文书与案 | 事実と二層の言葉（骨格） |
| [BASE.Effects](systems/WORLD/BASE_Effects.md) | 効果 | 效果 | 指令の集合、衝突、寿命、状態。戦闘・神の能力・術式の土台（骨格） |
| [BASE.Entity](systems/WORLD/BASE_Entity.md) | 実体表 | 实体表 | 人・都市・文明・神のハンドルと追加削除 |
| [BASE.Errands](systems/WORLD/BASE_Errands.md) | 任務 | 差事 | 人を派遣する共通の流れ（骨格） |
| [BASE.Movement](systems/WORLD/BASE_Movement.md) | 移動 | 移动 | 経路探索、進入コスト、高低差、占有、複数ターンの移動 |
| [BASE.Spatial](systems/WORLD/BASE_Spatial.md) | 空間クエリ | 空间查询 | 周囲何マスへの影響、距離と減衰（骨格・ツール） |
| [BASE.World](systems/WORLD/BASE_World.md) | 世界とターン | 世界与回合 | 全状態の容器 `FXWWorld`、ターン進行時に各系統を順に呼ぶ |
| [LAND.Disasters](systems/WORLD/LAND_Disasters.md) | 災害 | 灾害 | 洪水・旱魃・火山・地震・火災。被害と後の恵み |
| [LAND.MapGen](systems/WORLD/LAND_MapGen.md) | 地図生成 | 地图生成 | 多段の工程で開局の世界を作る |
| [LAND.Tile](systems/WORLD/LAND_Tile.md) | 地図 | 地图 | 地形、起伏、地貌、川、高さの層 |
| [YOG.Reason](systems/WORLD/YOG_Reason.md) | 帳簿 | 账 | 理性の総量保存、道具、持ち分（骨格） |

### META 進行（2）

| ID | 日本語名 | 中国語原名 | 一行説明 |
| --- | --- | --- | --- |
| [BASE.Save](systems/META/BASE_Save.md) | セーブ | 存档 | 世界状態の直列化、セーブファイル、自動セーブ、開局設定 |
| [BASE.Shell](systems/META/BASE_Shell.md) | ゲームの流れ | 游戏流程 | 開局、ターン進行、セーブとロード、タイトルへ戻る、設定 |

## 三、読み方

| 目的 | 順番 |
| --- | --- |
| ゲームの全体像を知りたい | 01 → 02 → 気になる組の系統ページ |
| コードを触る | 04 → 03 → 担当系統のページ → 原本の系統カード（`DevDocs/2-Systems/<組>/*.md`）とコード |
| ローカライズ | 05 → ui → 用語表（`docs/基地/4-参照/日语术语表.md`、`DevDocs/5-Flow/Plans/2.0落地方案/C3/日语功能字与术语补表.md`） |
| 最新の経緯を知りたい | 中国語の開発日誌 `DevDocs/5-Flow/Logs/<日付>.md`（最近数日分） |

## 四、原本の主な入口（中国語）

| 知りたいこと | 原本 |
| --- | --- |
| 全体の索引 | `DevDocs/README.md` |
| 世界観・設計の最上位 | `DevDocs/1-Canon/世界观总纲.md`、`游戏设计总纲.md` |
| 開発制約 | `DevDocs/1-Canon/开发约束.md` |
| コード規約 | `DevDocs/4-Engineering/代码规范.md` |
| 系統の一覧（コード・データ表つき） | `DevDocs/2-Systems/_Registry.md` |
| ファイル → 系統の逆引き | `DevDocs/2-Systems/_Lookup.md` |
| 画面ごとの仕様 | `DevDocs/3-Art/UI/*.md` |
| 保留中の問題 | `DevDocs/5-Flow/_Issues.md` |
| 協業の約束 | `AGENTS.md` |
