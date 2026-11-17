// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Entity/EntityHandles.h"

class FXWWorld;

/**
 * 最近发生的事（AI 第 b5 步，2026-10-04，规格 `14-AI与指令`「事件」）。
 *
 * 给观察层「上回合以来发生的事」用：各系统在已经算出结果的地方记一条，只记录、不改行为。
 * 存结构化参数，不存拼好的句子（同编年史）；名字当场快照，句柄失效了也显示得出来。
 * 只在内存里留最近 `EventKeepTurns` 回合，不进存档（同指令日志；用户 2026-10-04 定甲）。
 */
enum class EWorldEventKind : uint8
{
	// --- 个人 ---
	Attacked = 0,        // Person 挨打：Other 打的人，Amount 掉的神性（同一回合同一对人合并，Count = 几下）
	Downed,              // Person 倒下：Other 打倒他的人
	Rescued,             // Person 被 Other 救回 City
	Executed,            // Person 被 Other 处决
	EnteredBattle,       // Person 进入交战
	LeftBattle,          // Person 离开交战
	Promoted,            // Person 在 City 晋升，Count = 新序列（ESequenceRank）
	PreachDone,          // Person 对 City 传教完成，Count = 转过来几人
	PreachInterrupted,   // Person 对 City 的传教被打断
	ExploreDone,         // Person 在落叶之地 Tile 探查完：Count 1 开出东西（OtherName）/ 0 什么都没拿到（第一版落地 L5d，原挖宝）
	TrialDone,           // 探索点一章的结果（L5d，原神迹闯关）：Person 队长，Civ，Id 神迹或模板，Tile，Amount 探索点 Id，Count 0 没进展 / 1 线索或突破一章 / 2 这一处办成（OtherName 收获）
	ExploreFound,        // 一个文明发现了一处探索点：Civ，Count 探索点 Id，Tile，Id 神迹或模板，OtherName 名字（L5d）
	Deported,            // Person 从 Tile 被送出境
	PickedUp,            // Person 捡到 OtherName，送回 City

	// --- 城 ---
	Built,               // City 建成 Id（区域 / 建筑 / 构筑神迹 / 修复）
	ProjectDelivered,    // City 的项目 Id 交出了东西
	PopulationChanged,   // City 人口变化 Count（正负）
	BorderGrew,          // City 扩边
	CityAttacked,        // City 的守军 Person 挨打：Other 打的人，Amount（同一回合同一对人合并）
	ImprovementPillaged, // Tile 的改良 Id 被 Other 破坏；City = 那一格的城
	TradeRouteOpened,    // City 开往 OtherCity 的商路建立（Person 商人）
	TradeRouteEnded,     // City 开往 OtherCity 的商路结束
	CityFounded,         // Civ 建了 City（Person 建城的人；编年史的「建城」没人写，这里另记）

	// --- 文明 ---
	ResearchDone,        // Civ 研究完成 Id
	DealOffered,         // Civ 向 OtherCiv 提交易（Count 1 = 索要）
	DealAccepted,        // Civ（提议方）与 OtherCiv 的交易成交
	DealBroken,          // Civ 对 OtherCiv 违约（Count = EDealItemKind）
	AgreementExpired,    // Civ 给 OtherCiv 的协议到期（Count = EDealItemKind）
	DelegationArrived,   // Civ 的代表团到了 OtherCiv
	Chronicle,           // 编年史的大事转一份（ChronicleKind = EChronicleKind）

	// --- 个人（后加的，排在最后免得挪动前面的编号） ---
	Evaded,              // Person 规避了 Other 的一下（玩家介入 A-6c：只为飘字记，规则、观察层都不读）
	Sheltered,           // 无信仰之城 City 的人愿意接纳，入籍 Civ；Person = 站到城边的来者（重做落地 1e-2c-2）
	PreachStarted,       // Person 开始对 City 传教（Civ = 传教者的文明，OtherCiv = 城的主人；外交听它查「承诺不对我传教」，重做落地 1g）
	Married,             // Person 与 Other 结婚（Count 1 = 赐婚，算政治联姻；第 2 步 2b）
	Divorced,            // Person 与 Other 离婚（2b）
	FamilyFounded,       // Person 为始祖开了家族（Count = 组织 Id；2d）
	FamilyHeadChanged,   // Person 当了族长，Other 是前一位（Count = 组织 Id；2d）
	EraChanged,          // 世界进入新时代：Count = 新时代（EEra），Person = 是谁的晋升带进来的（重做落地 3a）
	CivMet,              // Civ 第一次认识 OtherCiv（关系网络国际关系的身份「认识」，1g-3）
	CityChangedHands,    // City 易主：Civ 新主、OtherCiv 原主；Count 1 = 攻下、2 = 解放、0 = 别的（倒戈、迁徙让出）；外交听它记关系值（1g）
	GodGazed,            // God 注视了 Person：Id = 是哪种欲望引来的（兴趣 Id），Civ = 他的文明（重做落地 3c-2a）
	Cheated,             // Person 发现配偶 Other 有了别人：Count 1 = 有了恋人、2 = 婚外生了孩子（家族，2026-10-19）
	RivalFound,          // Person 发现了配偶的那个人 Other（第三者）：Count 同上
	GovernorAppointed,   // Person 当上 City 的城主（首都以外；Civ = 那国，人际按它写对王的感恩，2026-10-19）
	BeliefChanged,       // Person 的主信换成 God（空 = 不再信；立场 SetBelief 发，序列听：主教以上改信掉回司祭，3c-2c）
	DomainDeployed,      // Person 展开领域 Id（第 4 步 4e-2a：只为飘字记）
	DomainRetracted,     // Person 收起领域 Id（4e-2a）
	ErrandStarted,       // 差事开始：Person 队长，Civ 受益的国，Id 种类，Count 差事 Id，Tile 目标格（第一版落地 L1b）
	ErrandAdvanced,      // 差事进到下一阶（每 25 进度）：Amount 进度
	ErrandExposed,       // 暗中的差事败露一次：Amount 累计败露次数
	ErrandEnded,         // 差事结束：Amount 评价（办成，EErrandGrade 的下标）或 -1（失败、放弃）；状态读差事记录
	EdictIssued,         // 下了一道敕令：Civ 下令的国，Id 敕令，Person 承办人或对象，Other 第二个对象，OtherCiv / City 对方（第一版落地 L3b）；Count 小阿卡纳的花色 ETarotSuit、Amount 点数（L8c5t）
	EdictDone,           // 敕令办成：同上，Count 档（赏赐 1 小 2 重；丑闻 1 揭发 2 压下；差事的是评价 + 1）；人际按 `EdictDone.<敕令>` 写情感
	EdictDistorted,      // 敕令走样（承办人不卖力）：Person 承办人，Amount 卖力系数
	EdictRejected,       // 过审没过：Count 赞成票，Amount 反对票
	EdictForced,         // 强行颁布被驳的敕令：Amount 掉的名分
	EdictExposed,        // 暗中的敕令（密谕）败露失败：Person 目标，Other 承办人，OtherCiv 目标国
	SchemeEnded,         // 谋划结束：Id 目标种类，Count 谋划 Id，Amount 1 成 / 0 没成 / −1 作废或放弃
	MemorialSubmitted,   // 一本奏章递到王手里：Person 上奏的人，Other 说的是谁，Id 事由，Count 奏章 Id（第一版落地 L3c）
	MemorialRescripted,  // 朱批了：Person 上奏的人，Other 批的人（王或代批的人），Id 事由，Count 奏章 Id，Amount 朱批（EMemorialVerdict 下标）
	MemorialSeenThrough, // 王用心声看穿了一本不实的奏章：Person 上奏的人，Count 奏章 Id
	Defied,             // 抗旨：Person 抗旨的人，Other 为了谁（在乎的人；空 = 不是为情），Civ 他的国（第一版落地 L3d-4）
	DefiedForLove,      // 为情抗旨：同上，Other 一定有（星位图「夜莺」的灵感听它）
	SpareVowed,         // 王答应「保他」：Person 讨价还价的人，Other 要保的人，Amount 几年
	PolicyEnacted,      // 立了一条国策：Civ，Id 国策（L3d-2）
	PolicyRevoked,      // 撤了一条国策：Civ，Id 国策
	PolicyBlocked,      // 国策推行被审的人挡了：Civ，Id 国策，Count 挡了几次，Amount 1 = 三次失败
	FactionFormed,      // 派系结成：Civ，Count 派系组织 Id，Person 头领，Id 要求（L3d-5）
	FactionPetition,    // 派系递联名上书（主角的国，奏章听它）：Civ，Count 派系组织 Id，Person 头领，Id 要撤的国策（空 = 要立储），Other 要立的人
	FactionEnded,       // 派系散了：Civ，Count 派系组织 Id，Amount 1 = 王准了联名上书
	InspectFound,       // 巡查查明一本不实的奏章：Civ，City 查的城，Person 上奏的人，Count 奏章 Id，Amount 1 = 故意瞒报（L3d-6）
	RemissionRequested, // 城主请示少交（主角的国，奏章听它）：Civ，City，Person 城主（第一版落地 L4-2）
	CityPlanEmptied,    // 一座城的建城规划排空（或新城还没规划）：Civ，City（L4-8，营建献策听它）
	TaxYear,            // 一座城的年账翻页：Civ，City，Person 城主，Other 今年贪了的人，Amount 交了的金币，Count 该交的金币，Id Short = 截留或贪了（L4-4，奏章听它）
	Fling,              // 露水情缘：Person 与 Other，City 在哪座城（第一版落地 L6）
	FellOut,            // 挚友反目：Person 与 Other（L6）
	SwornOath,          // 结义：Person 与 Other（L6）
	OathBroken,         // 背誓：Person 背誓的人，Other 被背弃的结义兄弟（L6）
	SoulmateLost,       // 失去挚爱：Person 活着的一方，Other 死去的挚爱（L6，经历「失去挚爱」听它）
	ForbiddenLoveFound, // 禁忌之恋败露：Person 与 Other，City 在哪座城（L6）
	Adopted,            // 收养：Person 孩子，Other 养父母之一，City（L6）
	PactChanged,        // 盟约变了：Civ、OtherCiv，Id 是哪一种（Alliance / Betrayed / Vassalize / MarriageAlliance / Embargo / Pressure.* ……），Count 施压的 Id 或数额（第一版落地 L7a）
	SacrificePlea,      // 求情：Person 要被献上的本国人，Other 王，God 献给的神，Id 神的途径 Id（第一版落地 L5b，奏章听它：准了不献，驳了照献）
	MoraleBroke,        // 心气崩溃：Person，Civ，Id 哪一种（Flee / Berserk / Freeze / Surrender；第一版落地 L7b）
	MoraleInspired,     // 振奋：Person，Civ（L7b）
	Captured,           // 成了囚：Person 囚，Other 俘获他的人，City 关在哪，Civ 关押国，OtherCiv 他的国，Id 缘由（Captured / CityFell / Imprisoned / CaughtAssassin；L7b）
	CaptiveFreed,       // 放出来：Person，City 原来关在哪，Id 缘由（Released / Ransomed / Recruited / CityRetaken；L7b）
	FledSacrifice,      // 被献的人逃了：Person，Id 空 = 刚逃 / Escaped = 出了国境脱籍（L7b）
	CitySacked,         // 城破处置：Person 攻下城的人，City，Civ 攻方，Id Pillage 劫掠 / Massacre 屠城（L7b）
	BecameLovers,       // 成了恋人：Person 与 Other（神谕「色欲」听它，L6 待审 f1，2026-10-26）
	FactionBacklash,    // 派系反扑：Civ，Person 头领，Count 派系组织 Id，Amount 实力，Id Throne = 拥立派系（L7b 刺杀主角听它）

	ItemBought,         // 在集市买了：Person 买的人，City 哪座城的集市，Id 道具种类，Amount 金币（第一版落地 L8c6b）
	ItemSold,           // 卖给城：Person 卖的人，City，Id，Amount（L8c6b）
	ItemAuctioned,      // 拍卖会成交：Person 买方，Other 卖方，Civ 买方的国，Id 道具种类（奇珍、原件写资源、术式 Id），Amount 成交价（第一版落地 L9c T5）
	Born,               // 生了孩子：Person 孩子，Other 母亲，City 生在哪座城（神的专属区域「深潮圣所」听它，神的专属区域）
	Unsealed,           // 主角的禁制解开：Person 主角，Id 给的那条神赐（2.0 落地 B1-5；众神时代 B9 读）
	OfficialRetired,    // 官员告老：Person、Civ（2.0 落地 B7-3）
	AdamFreed,          // 亚当救出：Civ 救他的国（内容审核第 3 批：神谕「解救亚当」听它）
	CityPacified,       // 攻下的城下了令：Civ、City、Id = Conciliate / Suppress / Edify（内容审核第 3 批：神谕「城破后怀柔」听它）
	DutyTakenOver,      // 立了的机构接手一件原来指派专人办的事：Civ、Person 原来指派的人、Id = 那件事（内容审核第 4 批；神谕「托管给机构」听它）
	FiefVacant,         // 世袭的封地待袭（袭爵与封地上限，用户 11-11）：Person 死了的封君，Other 最年长的成年子女，City 封地主城，Civ；犹格之国等王在临世里准或改立
	Num
};

XWCORE_API const TCHAR* GetWorldEventKindName(EWorldEventKind Kind);
XWCORE_API const TCHAR* GetWorldEventKindId(EWorldEventKind Kind);   // 英文 Id（日语版 T-1a）

struct FWorldEvent
{
	int32 Turn = 0;
	EWorldEventKind Kind = EWorldEventKind::Attacked;
	/** Kind = Chronicle 时：EChronicleKind */
	uint8 ChronicleKind = 0;

	FCivilizationHandle Civ;
	FCivilizationHandle OtherCiv;
	FPersonHandle Person;
	FPersonHandle Other;
	FCityHandle City;
	FCityHandle OtherCity;
	FGodHandle God;
	int32 Tile = INDEX_NONE;
	FName Id;
	/** 细目（内容审核第 3 批）：下了敕令时是任的哪个官职、宣战的哪种目标；神谕的「@限定」照它比 */
	FName Detail;

	/** 当场快照的名字：主角（人 / 城 / 文明）、对方（人 / 文明） */
	FString SubjectName;
	FString OtherName;
	float Amount = 0.0f;
	int32 Count = 0;
};

namespace XWEvents
{
	/**
	 * 记一条。回合、名字、格子没填的这里补（格子：人在地图上取他的格，否则取城中心）；
	 * 挨打 / 城防挨打同一回合同一对人合并成一条。
	 */
	XWCORE_API void Note(FXWWorld& World, FWorldEvent&& Event);

	/** 回合开始：只留最近 KeepTurns 回合（含这一回合） */
	XWCORE_API void Prune(FXWWorld& World, int32 KeepTurns);

	/**
	 * 订阅（解耦 J2）：低层只管通知，听的人（剧情引擎）在自己的 cpp 里用 `FXWEventListenerRegistrar` 登记，
	 * 不用谁去绑。都是当场同步叫，时机与直接调用相同。
	 */
	/** 听世界事件：`Note` 记一条时、经历账本之后、记进列表之前，按登记顺序叫（合并进旧条目的不叫） */
	using FEventListener = void (*)(FXWWorld& World, const FWorldEvent& Event);
	/** 听信号：`Signal` 发出时按登记顺序叫 */
	using FSignalListener = void (*)(FXWWorld& World, const FString& Signal, FPersonHandle Subject);

	/** 听死亡：`NoteDeath` 时按登记顺序叫；死者这时还在注册表里（重做落地 1b） */
	using FDeathListener = void (*)(FXWWorld& World, FPersonHandle Dead, FPersonHandle Slayer, FName Cause);

	XWCORE_API void AddListener(FEventListener Listener);
	XWCORE_API void AddSignalListener(FSignalListener Listener);
	XWCORE_API void AddDeathListener(FDeathListener Listener);
	/** 逐条听（C3 第 19 步观战记录）：`Note` 一进来、补好回合之后就叫，挨打合并进旧条目的也叫；只许读，不许改世界 */
	XWCORE_API void AddRawListener(FEventListener Listener);

	/**
	 * 一个人死了（`FXWWorld::KillPerson` 在移除之前叫）：只转给听的人，不进事件列表 —— 观察层、规则看到的东西不变。
	 * Cause：死因（空 = 一般；`Sacrifice` = 仪式献祭，Slayer 是主持者）
	 */
	XWCORE_API void NoteDeath(FXWWorld& World, FPersonHandle Dead, FPersonHandle Slayer, FName Cause);

	/**
	 * 发一个不进事件列表的信号，只转给听的人。游戏里发生的事要告诉剧情引擎，一律走这里或 `Note`，不直接调它。
	 * 现有信号：`Born`（生了一个人：凡人出生、文明诞生生人、亚当生人）、`FirstOut`（第一次出城）
	 */
	XWCORE_API void Signal(FXWWorld& World, const TCHAR* Name, FPersonHandle Subject);
}

/** 在 .cpp 里用：`static FXWEventListenerRegistrar GListen(&OnEvent, &OnSignal);`（不听的那种传 nullptr）；第三个是死亡 */
struct XWCORE_API FXWEventListenerRegistrar
{
	FXWEventListenerRegistrar(XWEvents::FEventListener OnEvent, XWEvents::FSignalListener OnSignal, XWEvents::FDeathListener OnDeath = nullptr);
};
