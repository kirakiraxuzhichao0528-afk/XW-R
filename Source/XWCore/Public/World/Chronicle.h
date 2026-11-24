// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Entity/EntityHandles.h"

class FXWWorld;

/**
 * ============================================================================
 * 编年史 —— **一份可读的历史**（玩家最后带走的东西；观测层的数字是给开发看的）
 * ============================================================================
 *
 * 【存**结构化参数**，不存拼好的句子】
 *
 *   存成品句子的话面板能用，而大模型拿到的是一句**写死的话** —— 它只能转述。
 *
 *   存参数之后，同一条记录有两个出口：
 *
 *     面板    →  「第 312 回合  克图格亚陨落 —— 弑神者：无面者」
 *     大模型  →  让那位神**用它自己的语气**讲这件事
 *                （一个疯到 0 档的旧日和一位古神，说法完全不同）
 *
 * 【名字要**当场快照**】
 *
 *   神会陨落、文明会解散、人会死 —— 句柄迟早指向空。
 *   而历史里那句「克图格亚陨落」**不能因为它死了就显示不出来**。
 *      所以名字在**记录的那一刻**就存下来，不靠事后回查。
 *
 * 【记什么 / 不记什么】见 `EChronicleKind`。
 *   不记每回合的产出、每一次采集 —— 那是流水账，不是历史
 * ============================================================================
 */


/**
 * 一条记录属于哪一类。
 * 每一类的属性（分组、重要度、谁知道、弹不弹布告、进不进大事记）在 `Content/XW/Data/ChronicleKinds.csv`，按中文名对；
 * 种类本身留在代码里：每一类都要在代码里发生的那一刻去写。⚠️ 存档里存的是数值，改顺序要升存档版本。
 */
enum class EChronicleKind : uint8
{
	CityFounded = 0,   // 建城：City、Civ、Person = 开国者、Tile；经手人名（机构派的）
	CityCaptured,      // 城易主（f5 占城）：City、Civ 新主、OtherCiv 原主
	CityRazed,         // 摧毁城：Civ 动手的（城的主人）、主角名 = 城名、Tile
	CivilizationFell,  // 文明覆灭：Civ
	WarDeclared,       // 宣战（外交 w2）：Civ 宣战方、OtherCiv 被宣战方；Count：0 正式、1 突袭、2 圣战。w3 的关系值会读它
	PeaceMade,         // 议和（外交 w2）：Civ 提议方、OtherCiv 同意方
	KingChanged,       // 王更替：首都城主继承；Civ、City = 首都、Person = 新王
	EraChanged,        // 时代更替：Civ、Count = 新时代、Amount = 旧时代
	NotableDied,       // 重要人物死去（王、城主、初阶及以上）：Person、Civ、Id = 身份（王 / 城主 / 空）、Count = 序列、对方名 = 凶手
	Promoted,          // 晋升到初阶及以上（准神也在这里）：Person、Civ、Count = 新序列
	LandmarkCleared,   // 神迹通关：Civ、Id = 神迹、Tile、对方名 = 神迹名；经手人名（机构派的）
	WonderBuilt,       // 构筑神迹建成：Civ、City、Id = 神迹、Tile、对方名 = 神迹名
	BarrierLifted,     // 犹格撤去屏障：全世界
	OracleFulfilled,   // 神谕牌办成：Civ = 犹格之国、God = 犹格、主角名 = 神名、对方名 = 牌名、Id = 牌
	OracleExpired,     // 神谕牌到下一次临世结算还没办成：同上
	OracleBacklash,    // 神谕反噬（玩家介入 D-3c）：同上，对方名 = 牌名与罚了什么、Count = 等级（0 = 只警告）
	Preached,          // 传教（玩家介入 E-6c1）：Civ 传教者的文明、OtherCiv 城的主人、Person、City、主角名 = 传教者、对方名 = 城名、Tile；Count = 转过来几人，打断 = -1、Id = 原因
	CityDefected,      // 城倒戈：City、主角名 = 城名、Civ = 新主人、OtherCiv = 原主人
	CityDisbanded,     // 城散伙：City、主角名 = 城名、Civ = 原主人
	GodGazed,          // 神注视了一个人：Person、God、Civ = 他的文明、对方名 = 神名、Id = 是哪种欲望引来的
	Defrocked,         // 主教以上改信，掉回司祭（3c-2c）：Person、God = 原受封的神、对方名 = 神名、Count = 原序列
	CityHeld,          // 守住了城（补完 C3c）：City、Civ = 守方、OtherCiv = 攻方（怪物空着）；Count 1 = 攻方是文明、0 = 怪物或没文明的人
	Disaster,          // 天灾：City、Civ = 城的主人、Tile；Count 0 洪水 · 1 旱灾 · 2 火山 · 3 地震 · 4 火灾（`EDisasterKind`），Amount = 估的赈济金
	// 人的大事。结婚、离婚、结义、出生只记重要人物（王、城主、信徒及以上）
	Married,           // 结婚：Person、Civ = 他的文明、对方名 = 配偶；Count 1 = 赐婚
	Divorced,          // 离婚：Person、Civ、对方名 = 前配偶
	SwornOath,         // 结义：Person、Civ、对方名 = 结义的人
	Born,              // 重要人物的孩子出生：Person = 孩子、Civ、对方名 = 父或母（重要的那一位）
	Favorite,          // 得宠（敕令「宠信」）：Person、Civ
	Scandal,           // 丑闻揭发（敕令「丑闻」揭发）：Person、Civ
	Offered,           // 献人（被献给神）：Person、Civ、对方名 = 主持的人
	ElderAscended,     // 旧日变古神：God、主角名 = 神名
	Cherished,         // 被很多人在乎的人死了：Person、Civ、Count = 在乎他的人数、对方名 = 凶手
	Auction,           // 拍卖会开拍：主角名 = 拍卖会的名字、Count = 成交几件、Amount = 成交总价、对方名 = 最贵的那一件（谁、多少钱）
	YogMadness,        // 犹格失智，世界归于虚无：主角名 = 犹格
	AzathothWakes,     // 阿撒托斯苏醒
	Unsealed,          // 主角的禁制解开：Person、主角名
	OuterOmen,         // 外神的征兆：天上的光痕变了：主角名 = 外神名、Count = 还有几年
	OuterLanded,       // 外神落地：主角名 = 外神名、Tile
	OldOneBound,       // 古神缠住旧日：主角名 = 古神、对方名 = 旧日
	OldOneDescended,   // 旧日降临：主角名 = 旧日、Tile
	OuterSlain,        // 神战打死了在地上的神：God、Civ、主角名 = 神、对方名 = 出编队的国、Count = 几人
	GodWarFailed,      // 神战没打下：同上
	ShubSlain,         // 远征莎布赢了，结局：Civ、主角名 = 主角、Count = 几人
	ShubExpeditionLost, // 远征莎布输了，去的人都死：同上
	UltimateCast,      // 准神放了大招：Person、Civ、主角名 = 放的人、对方名 = 大招名、Tile、Count = 范围里几人
	InstitutionFounded, // 立机构：Civ、Id = 机构、对方名 = 机构名；Count 1 = 接替了旧机构，主角名 = 旧机构名
	GoalYielded,       // 被迫让步：宣战方实力是我两倍以上，我不战照给它的目标；Civ 宣战方、OtherCiv 照给方、Count / Id = 目标种类、主角名 = 城名 / 金币数 / 人名
	FamilyFounded,     // 开了家族：Person = 始祖、Civ = 他的文明
	FamilyHeadChanged, // 族长更替：Person = 新族长、Civ = 他的文明、对方名 = 前一位

	Num
};

XWCORE_API const TCHAR* GetChronicleKindName(EChronicleKind Kind);
XWCORE_API const TCHAR* GetChronicleKindId(EChronicleKind Kind);   // 英文 Id


/**
 * 一条编年史 —— **参数**，不是句子。
 *
 * 各字段按类别取用：不是每一类都用得上每一个。
 */
struct FChronicleEntry
{
	int32 Turn = 0;

	EChronicleKind Kind = EChronicleKind::CityFounded;

	/** 主角（文明 / 神 / 城 / 人）—— 可能已经不存在了 */
	FCivilizationHandle Civ;
	FCivilizationHandle OtherCiv;
	FGodHandle God;
	FCityHandle City;
	FPersonHandle Person;

	/**
	 * **当场快照的名字** —— 句柄会失效，名字不会。
	 *
	 * 「克图格亚陨落」这句话不能因为它死了就显示不出来。
	 */
	FString SubjectName;
	FString OtherName;

	/** 数量（神性 / 人数 / 特质份数…）—— 按类别解释 */
	float Amount = 0.0f;
	int32 Count = 0;

	/** 哪一个东西（方针、神迹、身份…）—— 按类别解释 */
	FName Id;

	/** 在哪发生（没有就 INDEX_NONE） */
	int32 Tile = INDEX_NONE;

	/** 文明名快照（`Civ` 的名字，记的那一刻由 `Note` 填；主角不是文明的那几类，句子里也要说是哪国） */
	FString CivName;

	/** 经手人名快照：建城、神迹通关是机构主事或被指派的人经手派的，句子写「某某奉命」（文字表 `<句>.Agent`）；王亲自下的空 */
	FString AgentName;

	friend FArchive& operator<<(FArchive& Ar, FChronicleEntry& E)
	{
		Ar << E.Turn;
		Ar << E.Kind;
		Ar << E.Civ;
		Ar << E.OtherCiv;
		Ar << E.God;
		Ar << E.City;
		Ar << E.Person;
		Ar << E.SubjectName;
		Ar << E.OtherName;
		Ar << E.Amount;
		Ar << E.Count;
		Ar << E.Id;     // 存档 68 起
		Ar << E.Tile;
		Ar << E.CivName;   // 存档 69 起
		Ar << E.AgentName;   // 存档 208 起
		return Ar;
	}
};


/**
 * 一局的编年史。
 *
 * **全留 + 进存档** ——
 *    它与决策记录不同：决策记录是**过程**（留 20 回合、不进存档），
 *    编年史是**产出物**，玩家最后带走的就是它。
 *
 * 量级：600 回合的大事约几百条 —— 很小。
 */
class XWCORE_API FChronicle
{
public:
	void Record(FChronicleEntry&& Entry) { Entries.Add(MoveTemp(Entry)); }

	int32 Num() const { return Entries.Num(); }
	void Reset() { Entries.Reset(); }

	const TArray<FChronicleEntry>& GetEntries() const { return Entries; }

	/** 某一类有几条 —— 观测层用 */
	int32 CountOf(EChronicleKind Kind) const;

	friend FArchive& operator<<(FArchive& Ar, FChronicle& C)
	{
		Ar << C.Entries;
		return Ar;
	}

private:
	// ⚠️ 按记录顺序（回合升序）—— 遍历确定性靠的就是它，别改成 map 或重排
	TArray<FChronicleEntry> Entries;
};


namespace XWChronicle
{
	// `GetChronicleKindName()` 是**枚举的名字**，不是句子；句子走 `Describe`（文字表 `ChronicleText.*`）。

	/**
	 * 记一条 —— 名字在这一刻快照。`bToEvents`：同时转一份给 AI 的「最近发生的事」
	 * （建城不转：它已经有自己的「建城」事件）
	 */
	XWCORE_API void Note(FXWWorld& World, FChronicleEntry&& Entry, bool bToEvents = true);

	/** 重要人物：王、城主、信徒及以上（死了记「重要人物去世」；结婚、离婚、结义、孩子出生只记重要人物的） */
	XWCORE_API bool IsNotable(const FXWWorld& World, FPersonHandle Handle);

	/** 一类记录的属性（`ChronicleKinds.csv`） */
	struct FKindInfo
	{
		/** Civ / Person / World / God（显示名在文字表 `Chronicle.Group.<Id>`） */
		FString Group;
		/** 1~3，3 = 改变世界格局 */
		int32 Importance = 1;
		/** 全世界都知道；false = 当事国知道 */
		bool bWorldWide = false;
		/** 弹布告（C2 用） */
		bool bNotice = false;
		/** 进大模型的「本国最近的大事」（C3 用） */
		bool bDigest = false;
		/** 门槛：晋升 = 升到这一档序列及以上按重要度 3（准神） */
		int32 Threshold = INDEX_NONE;
	};

	/** 这一类的属性（表读坏了返回默认值） */
	XWCORE_API const FKindInfo& GetKindInfo(EChronicleKind Kind);

	/** 这一条的重要度（晋升到门槛序列及以上按 3） */
	XWCORE_API int32 GetImportance(const FChronicleEntry& Entry);

	/** 玩家的文明（C2）：主神是「玩家的神」（犹格，`FGod::bIsPlayerGod`）的那个；局里没有就空 */
	XWCORE_API FCivilizationHandle FindPlayerCiv(const FXWWorld& World);

	/** Viewer 看不看得见这一条：全世界都知道的、或 Viewer 当事（`Civ` / `OtherCiv`）；Viewer 空 = 全看得见（C2） */
	XWCORE_API bool IsVisibleTo(const FChronicleEntry& Entry, FCivilizationHandle Viewer);
	/** 写到这个人的条目（Viewer 设了就只给它看得到的；人物面板「生平」） */
	XWCORE_API void GetAbout(const FXWWorld& World, FPersonHandle Person, FCivilizationHandle Viewer, TArray<const FChronicleEntry*>& Out);

	/** 要不要弹布告（C2）：种类表标了弹，或晋升到门槛序列（准神） */
	XWCORE_API bool ShouldNotice(const FChronicleEntry& Entry);

	/** 大事弹卡的一张：卡的种类（CityLost · OuterLanded · WarOnUs · CityTurned · Barrier · UltimateOnUs · Backlash · Unsealed · QuasiGod）与那一条 */
	struct FUrgentEvent
	{
		FName Card;
		const FChronicleEntry* Entry = nullptr;
	};
	/** 第 Turn 回合要弹的大事（只读；只挑这一国看得到、和它有关的，按卡的次序排；神谕反噬等级 0 不弹；化身遇刺规则没记，没有这一种） */
	XWCORE_API void GetUrgentFor(const FXWWorld& World, FCivilizationHandle Civ, int32 Turn, TArray<FUrgentEvent>& Out);

	/**
	 * 一条转成句子（C3）：文字表 `Chronicle.csv` 的 `ChronicleText.<种类 Id>`（日语版 T-6b），一类一句（宣战按 Count 分正式 / 突袭 / 圣战）。
	 * 占位符：{Turn} {Civ} {Subject} {Other} {Count} {Id} {Rank}（Count 当序列）{Era}（Count 当时代）{OldEra}（Amount 当时代）{Killer}（有凶手时「，死于 某某」）
	 */
	XWCORE_API FString Describe(const FChronicleEntry& Entry);

	/** 一句拆成几段（编年史页：国名做成链接）：Slot = None 平字，Civ / Subject / Other 是那个占位符填的名字 */
	enum class EPartSlot : uint8 { None, Civ, Subject, Other };
	struct FPart
	{
		FString Text;
		EPartSlot Slot = EPartSlot::None;
	};
	/** 同 Describe，bPlain = 没有按个数的专句时先找去数的句子 `ChronicleText.<种类 Id>.Plain`（数挪进悬停，U11；没有就用原句） */
	XWCORE_API void DescribeParts(const FChronicleEntry& Entry, bool bPlain, TArray<FPart>& Out);
	/** 算不算「战事」（编年史的筛选、外交「这场仗的编年史」）：宣战 · 议和 · 城易主 · 摧毁城 · 守住城 · 文明覆灭 · 被迫让步（同旧战报） */
	XWCORE_API bool IsWar(EChronicleKind Kind);
	/** 记录里的英文 Id（身份、传教打断原因…）的显示名：查文字表 `Chronicle.Id.<Id>`，`<原因>.Kept` 加「进度保留」；表里没有的照原样（日语版 T-1d / T-4e） */
	XWCORE_API FString DescribeId(FName Id);

	// ---- 各类的写入：调用方只管在发生的那一刻调 ----

	/** 重要人物死去：王、城主、初阶及以上才记；必须在人被移除之前调 */
	XWCORE_API void NotePersonDied(FXWWorld& World, FPersonHandle Person, FPersonHandle Slayer);

	/** 记事时人名怎么显示（重名加括号）：家族在自己的 cpp 里用 `FXWChronicleNameRegistrar` 登记，编年史不回头调家族；没登记时用原名 */
	using FPersonNameFn = FString (*)(const FXWWorld& World, FPersonHandle Person);
}

/** 在 .cpp 里用：`static FXWChronicleNameRegistrar GName(&DisplayName);` */
struct XWCORE_API FXWChronicleNameRegistrar
{
	explicit FXWChronicleNameRegistrar(XWChronicle::FPersonNameFn Fn);
};
