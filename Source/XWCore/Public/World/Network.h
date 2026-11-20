// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Entity/EntityHandles.h"

class FXWWorld;

/**
 * ============================================================================
 * 关系网络：存储与统一入口（重做落地 1a，2026-10-17 用户定）
 * ============================================================================
 *
 * 只「存、查、记账」，不判断。改关系的规则留在各自的系统里，通过这里的入口写；要用关系的系统来这里读。
 * 设计见 `DevDocs/2-Systems/BASE/关系网络.md` 第十一节。
 *
 * 【每对一条】（用户定 1 甲，借 Neighborly / TDRS）
 *   每个主体一本关系簿；他和每个打过交道的对象各一条（`FRelationTie`），条里放各项数值、各个身份、
 *   第一次与最近一次交集的回合、最近几笔来源。有这一条 = 两人有过交集。人死了关系簿不删（记住所有）。
 *
 * 【四个模块】情感（人对人的数值）· 身份（人对人的标签）· 立场（对文明 / 人 / 神的数值）· 心境（对象是自己）。
 *   种类在 `RelationKinds.csv`：模块、组、取值、对象、排他、对称（借 flecs 的关系特性）。规则按模块与组读（`C0-12`）。
 *
 * 【来源】每条留最近 N 笔（`Params.csv` 的 Network 段，默认 10）；更早的移进旧账（`Archive`）：
 *   和关系簿分开存、平常不读，要「为什么」时再调（`GetArchived`）。旧账写进存档里单独一段（用户定 5 甲）。
 *
 * 【死者】写关系时顺手记下对象（和主体）的名字与文明（`Names`），人死后照样显示得出。
 * ============================================================================
 */

/** 关系的模块 */
enum class ERelationModule : uint8
{
	/** 情感：人对人，数值（好感、信任、怨恨……） */
	Emotion = 0,
	/** 身份：人对人，标签（挚友、恋人、宿敌……） */
	Bond,
	/** 立场：对文明、对人（君主、城主）、对神，数值（认同、忠诚、信仰……） */
	Stance,
	/** 心境：对象是自己，数值（悲痛、愤怒……） */
	Mood,
	/** 国际关系：文明对文明（主体是文明），数值（关系值的各类记账、信仰摩擦；重做落地 1g） */
	Nation,
	/** 血缘：人对人，标签（孩子 → 父、母；只存这两条，别的亲属现推；第 2 步 2a） */
	Kin,
	/** 婚姻：人对人，标签（配偶、前配偶、亡配偶、政治联姻；2a） */
	Marriage,
	/** 组织关系：人对组织，标签（家族成员、族长；第 2 步 2d，第 5 步政体的职位也放这里） */
	Organization,
	/** 神对人：神 → 人（注视度、被注视；重做落地 3c-2a） */
	Divine,
	/** 兴趣：神或人 → 兴趣（神所爱的原始欲望；以后人的好恶；3c-2a） */
	Interest,
	/** 组织的资产：组织 → 城，标签（控制；骨架-领地，第 5 步 5-0） */
	Asset,
	/** 职守：人 → 城 / 文明，标签（城主、君主；一个对象只有一位，网络里有反查；第 5 步 5a） */
	Office,
	/** 个人目标：人 → 对象 / 自己 / 神，标签、排他（求爱、复仇、往上爬……；规则兜底每年想，第一版落地 L8c4） */
	Aim,

	Num
};

/** 关系网络里一个点是什么 */
enum class ENetNodeKind : uint8
{
	None = 0,
	Person,
	Civilization,
	God,
	/** 心境的对象：主体自己 */
	Self,
	/** 组织（家族；第 5 步还有元老院、王庭……）：Index = 组织表里的 Id（2d） */
	Organization,

	/** 兴趣（兴趣清单 `Interests.csv` 的一行）：Index = 行号，表只能往后加（`C0-10`；3c-2a） */
	Interest,
	/** 城（组织的资产「控制」的对象；骨架-领地，第 5 步 5-0） */
	City,

	Num
};

/** 关系网络里的一个点：按种类 + 句柄的位置与世代号认（句柄不复用，人死了照样认得出） */
struct FNetNode
{
	ENetNodeKind Kind = ENetNodeKind::None;
	int32 Index = INDEX_NONE;
	int32 Generation = 0;

	static FNetNode Of(FPersonHandle H) { return H.IsSet() ? FNetNode{ ENetNodeKind::Person, H.Index, H.Generation } : FNetNode(); }
	static FNetNode Of(FCivilizationHandle H) { return H.IsSet() ? FNetNode{ ENetNodeKind::Civilization, H.Index, H.Generation } : FNetNode(); }
	static FNetNode Of(FGodHandle H) { return H.IsSet() ? FNetNode{ ENetNodeKind::God, H.Index, H.Generation } : FNetNode(); }
	static FNetNode MakeSelf() { return FNetNode{ ENetNodeKind::Self, INDEX_NONE, 0 }; }
	static FNetNode OfOrganization(int32 Id) { return Id != INDEX_NONE ? FNetNode{ ENetNodeKind::Organization, Id, 0 } : FNetNode(); }
	static FNetNode OfInterest(int32 Index) { return Index != INDEX_NONE ? FNetNode{ ENetNodeKind::Interest, Index, 0 } : FNetNode(); }
	static FNetNode Of(FCityHandle H) { return H.IsSet() ? FNetNode{ ENetNodeKind::City, H.Index, H.Generation } : FNetNode(); }

	bool IsSet() const { return Kind != ENetNodeKind::None; }
	FPersonHandle AsPerson() const { return Kind == ENetNodeKind::Person ? FPersonHandle(Index, Generation) : FPersonHandle(); }
	FCivilizationHandle AsCivilization() const { return Kind == ENetNodeKind::Civilization ? FCivilizationHandle(Index, Generation) : FCivilizationHandle(); }
	int32 AsOrganization() const { return Kind == ENetNodeKind::Organization ? Index : INDEX_NONE; }
	int32 AsInterest() const { return Kind == ENetNodeKind::Interest ? Index : INDEX_NONE; }
	FGodHandle AsGod() const { return Kind == ENetNodeKind::God ? FGodHandle(Index, Generation) : FGodHandle(); }
	FCityHandle AsCity() const { return Kind == ENetNodeKind::City ? FCityHandle(Index, Generation) : FCityHandle(); }

	friend bool operator==(const FNetNode& A, const FNetNode& B) { return A.Kind == B.Kind && A.Index == B.Index && A.Generation == B.Generation; }
	friend bool operator!=(const FNetNode& A, const FNetNode& B) { return !(A == B); }
	/** 存档时排序用：同样的内容永远写出同样的字节 */
	friend bool operator<(const FNetNode& A, const FNetNode& B)
	{
		if (A.Kind != B.Kind) { return A.Kind < B.Kind; }
		if (A.Index != B.Index) { return A.Index < B.Index; }
		return A.Generation < B.Generation;
	}
	friend uint32 GetTypeHash(const FNetNode& N) { return HashCombine(HashCombine(::GetTypeHash((uint8)N.Kind), ::GetTypeHash(N.Index)), ::GetTypeHash(N.Generation)); }
	friend FArchive& operator<<(FArchive& Ar, FNetNode& N)
	{
		uint8 K = (uint8)N.Kind;
		Ar << K << N.Index << N.Generation;
		N.Kind = (ENetNodeKind)K;
		return Ar;
	}
};

/** `RelationKinds.csv` 的一行 */
struct FRelationKindDef
{
	FName Id;
	ERelationModule Module = ERelationModule::Emotion;
	/** 组（亲疏、信任、地位……；英文 Id，规则按组读） */
	FName Group;
	/** true = 身份（有或没有）；false = 数值 0~100 */
	bool bLabel = false;
	/** 主体是什么（表里 Subject 列：人 / 文明 / 神；3c-2a 起写进数据） */
	ENetNodeKind Subject = ENetNodeKind::Person;
	/** 对象是什么 */
	ENetNodeKind Target = ENetNodeKind::Person;
	/** 排他：同一时间只能对一个对象有（第一版都不排他） */
	bool bExclusive = false;
	/** 对称：写一边，两边都有（人对人、国与国的身份；国与国 L1d 放开） */
	bool bSymmetric = false;
	/** 对象死后保留（第一版全部保留，「记住所有」）；删除的处理以后接 */
	bool bKeepOnDeath = true;
	/** 每年往 0 回落的比例（0~1；表里写百分数，淡忘用）；身份不用 */
	float DecayPerYear = 0.0f;
	/** 回落按哪个性格系数放慢（`ETendency` 的下标；-1 = 不放慢）：回落比例除以主体的这个系数 */
	int8 DecaySlowedBy = -1;
	/** 显示名（文字表 `RelationKinds.<Id>.Name`） */
	FString Name;
};

/** `RelationCounters.csv` 的一行（第一版落地 L1d）：关系上可以带的一种计数 */
struct FRelationCounterDef
{
	FName Id;
	ENetNodeKind Subject = ENetNodeKind::Person;
	ENetNodeKind Target = ENetNodeKind::Person;
	/** 显示名（文字表 `RelationCounters.<Id>.Name`） */
	FString Name;
};

/** 一笔来源：哪件事、哪一回合、加了多少、谁造成的 */
struct FRelationSource
{
	/** 改的是哪一种 */
	FName Kind;
	/** 哪件事（规则写进来的事由 Id；开发命令写 Dev） */
	FName Reason;
	/** 最近一次的回合；合并过的来源从 SinceTurn 到 Turn（1b） */
	int32 Turn = 0;
	int32 SinceTurn = 0;
	/** 数值加了多少；身份：+1 设上、-1 撤掉 */
	float Delta = 0.0f;
	/** 谁造成的（可以没有） */
	FNetNode By;

	friend FArchive& operator<<(FArchive& Ar, FRelationSource& S)
	{
		Ar << S.Kind << S.Reason << S.Turn << S.SinceTurn << S.Delta << S.By;
		return Ar;
	}
};

/** 一项数值 */
struct FRelationValue
{
	FName Kind;
	float Value = 0.0f;

	friend FArchive& operator<<(FArchive& Ar, FRelationValue& V)
	{
		Ar << V.Kind << V.Value;
		return Ar;
	}
};

/** 一个计数：两人一起经历某件事的次数（一起打过几仗、救过几次；1b 身份的条件读） */
struct FRelationCounter
{
	FName Id;
	int32 Count = 0;
	/** 最近一次加的回合（同一场仗不重复算） */
	int32 LastTurn = 0;

	friend FArchive& operator<<(FArchive& Ar, FRelationCounter& C)
	{
		Ar << C.Id << C.Count << C.LastTurn;
		return Ar;
	}
};

/** 主体对一个对象的一条（每对一条） */
struct FRelationTie
{
	FNetNode Target;
	/** 第一次、最近一次写这一条的回合 */
	int32 FirstTurn = 0;
	int32 LastTurn = 0;
	/** 各项数值（按第一次写的先后） */
	TArray<FRelationValue> Values;
	/** 各个身份 */
	TArray<FName> Labels;
	/** 最近几笔来源，旧的在前 */
	TArray<FRelationSource> Recent;
	/** 移进旧账的笔数 */
	int32 ArchivedCount = 0;
	/** 一起经历过的事的次数 */
	TArray<FRelationCounter> Counters;

	/** 某一项的数值；没有 = 0 */
	float Get(FName Kind) const
	{
		const FRelationValue* V = Values.FindByPredicate([Kind](const FRelationValue& X) { return X.Kind == Kind; });
		return V ? V->Value : 0.0f;
	}
	bool HasLabel(FName Kind) const { return Labels.Contains(Kind); }
	int32 GetCount(FName Id) const
	{
		const FRelationCounter* C = Counters.FindByPredicate([Id](const FRelationCounter& X) { return X.Id == Id; });
		return C ? C->Count : 0;
	}

	friend FArchive& operator<<(FArchive& Ar, FRelationTie& T)
	{
		Ar << T.Target << T.FirstTurn << T.LastTurn << T.Values << T.Labels << T.Recent << T.ArchivedCount << T.Counters;
		return Ar;
	}
};

/** 一个主体的关系簿（心境就是对象为 `Self` 的那一条） */
struct FRelationBook
{
	/** 按第一次交集的先后 */
	TArray<FRelationTie> Ties;

	const FRelationTie* FindTie(const FNetNode& Target) const { return Ties.FindByPredicate([&Target](const FRelationTie& T) { return T.Target == Target; }); }
	FRelationTie* FindTie(const FNetNode& Target) { return Ties.FindByPredicate([&Target](const FRelationTie& T) { return T.Target == Target; }); }

	friend FArchive& operator<<(FArchive& Ar, FRelationBook& B)
	{
		Ar << B.Ties;
		return Ar;
	}
};

/** 旧账里的一笔：对哪个对象 + 那一笔来源 */
struct FArchivedRelationSource
{
	FNetNode Target;
	FRelationSource Source;

	friend FArchive& operator<<(FArchive& Ar, FArchivedRelationSource& A)
	{
		Ar << A.Target << A.Source;
		return Ar;
	}
};

/** 写关系时记下的名字（人死、文明亡了以后照样显示得出） */
struct FNetNodeName
{
	FString Name;
	/** 人：当时所属文明的名字（无文明为空） */
	FString CivName;

	friend FArchive& operator<<(FArchive& Ar, FNetNodeName& N)
	{
		Ar << N.Name << N.CivName;
		return Ar;
	}
};

/** 一个组织（第 2 步 2d：家族；第 5 步政体的元老院、王庭也是）。在关系网络里是一个点（`FNetNode::OfOrganization(Id)`） */
struct FNetOrganization
{
	int32 Id = INDEX_NONE;
	/** 种类：Family（家族）…… */
	FName Kind;
	/** 名字（家族：「始祖名家」） */
	FString Name;
	/** 始祖 / 创立者 */
	FPersonHandle Founder;
	int32 FoundedTurn = 0;
	/** 断绝了（家族里一个活人都没有）；记录留着 */
	bool bEnded = false;
	/** 教会、教派（5j）：哪位神的途径 */
	FName Pathway;

	friend FArchive& operator<<(FArchive& Ar, FNetOrganization& O)
	{
		Ar << O.Id << O.Kind << O.Name << O.Founder << O.FoundedTurn << O.bEnded << O.Pathway;   // 教派的教义 2026-11-08 删（D2-6）
		return Ar;
	}
};

/** 全世界的关系网络（`FXWWorld::Network`；关系簿与名字一段、旧账另一段、组织表一段进存档） */
struct FRelationNetwork
{
	TMap<FNetNode, FRelationBook> Books;
	/** 旧账：主体 → 移出近期的来源（旧的在前）。平常不读 */
	TMap<FNetNode, TArray<FArchivedRelationSource>> Archive;
	TMap<FNetNode, FNetNodeName> Names;
	/** 组织表（2d）：Id 就是下标，不删（断绝了也留着） */
	TArray<FNetOrganization> Organizations;
	/** 职守的反查（5a）：种类 → 对象 → 谁担任；不进存档，读档时从关系簿重建（`RebuildHolders`） */
	TMap<FName, TMap<FNetNode, FNetNode>> Holders;
	/** 反查（第一版落地 L8c1-1，2026-10-26）：对象 → 对它有关系的主体（关系只建不删，开关系时记）；不进存档，读档时从关系簿重建（`RebuildHolders`） */
	TMap<FNetNode, TArray<FNetNode>> Inbound;
	/** 身份的反查（L8c1-1 补）：种类 → 对象 → 带这个身份的主体；写身份时增删，不进存档，读档时重建 */
	TMap<FName, TMap<FNetNode, TArray<FNetNode>>> LabelIn;

	void Reset()
	{
		Books.Reset();
		Archive.Reset();
		Names.Reset();
		Organizations.Reset();
		Holders.Reset();
		Inbound.Reset();
		LabelIn.Reset();
	}
};

/** 关系网络的数值（`Params.csv` 的 Network 段） */
struct FNetworkParams
{
	/** 每条关系留在近期的来源笔数；更早的移进旧账（用户定 10） */
	int32 RecentSources = 10;
	/** 技艺熟练到这么多（在岗回合数）算熟手（3d-2，用户定 10，与侍奉一样） */
	int32 AdeptTurns = 10;
	/** 熟人圈（2.0 落地 B4-1，世界构造第八节）：每人对活人的关系最多留几个（不算带身份的）；淡忘之后超出的清掉最淡的 */
	int32 AcquaintanceCap = 50;
};

/** 写一笔时的选项（1b） */
struct FRelationWriteOptions
{
	/** 哪件事 */
	FName Reason;
	/** 谁造成的 */
	FNetNode By;
	/** >= 0：最近一笔是同一种、同一事由、同一个人造成，且不超过这么多回合，就并进那一笔（相处、淡忘、一场仗） */
	int32 MergeTurns = -1;
	/** 不算一次交集：不改「最近一次交集」的回合（淡忘） */
	bool bQuiet = false;
};

/**
 * 关系网络里写了一笔变化（L9c 神性与理性：神看「他在关系网络里造成的变化」）。低层只管通知（`C1-14`），
 * 听的人（神注视）在自己的 cpp 里用 `FNetChangeListenerRegistrar` 登记。淡忘不通知；数值记夹过之后实际加上的
 */
struct FNetChange
{
	FNetNode Subject;
	/** 关系种类；计数时是计数 Id（bCounter） */
	FName Kind;
	FNetNode Target;
	/** 数值：实际加上的；身份：设上 +1、撤掉 -1；计数：加了多少 */
	float Delta = 0.0f;
	/** 谁造成的（写的人给了才有） */
	FNetNode By;
	FName Reason;
	bool bLabel = false;
	bool bCounter = false;
};

/** 在 .cpp 里用：`static FNetChangeListenerRegistrar GListen(&OnChange);` */
struct XWCORE_API FNetChangeListenerRegistrar
{
	explicit FNetChangeListenerRegistrar(void (*Fn)(FXWWorld&, const FNetChange&));
};

namespace XWNetwork
{
	XWCORE_API const TArray<FRelationKindDef>& GetKinds();
	XWCORE_API const FRelationKindDef* FindKind(FName Id);
	/** 登记过的计数（`RelationCounters.csv`）；没登记的计数写不进去、读出来是 0，并记一条错 */
	XWCORE_API const FRelationCounterDef* FindCounter(FName Id);
	XWCORE_API const TCHAR* GetModuleId(ERelationModule Module);
	XWCORE_API const TCHAR* GetNodeKindId(ENetNodeKind Kind);

	/**
	 * 加减一项数值，夹在 0~100，记一笔来源。种类必须是数值、对象类型必须对得上，否则不写并返回 false（OutWhy 写原因）。
	 * Delta 为 0 也记一笔（表示有过交集）。
	 */
	XWCORE_API bool Add(FXWWorld& World, FNetNode Subject, FName Kind, FNetNode Target, float Delta, FName Reason, FNetNode By = FNetNode(), FString* OutWhy = nullptr);
	XWCORE_API bool Add(FXWWorld& World, FNetNode Subject, FName Kind, FNetNode Target, float Delta, const FRelationWriteOptions& Options, FString* OutWhy = nullptr);

	/** 直接设成某个值（记一笔，差值当 Delta） */
	XWCORE_API bool SetValue(FXWWorld& World, FNetNode Subject, FName Kind, FNetNode Target, float Value, FName Reason, FNetNode By = FNetNode(), FString* OutWhy = nullptr);

	/** 设上 / 撤掉一个身份；对称的两边一起写，排他的先撤掉别的对象身上的这一种 */
	XWCORE_API bool SetLabel(FXWWorld& World, FNetNode Subject, FName Kind, FNetNode Target, bool bOn, FName Reason, FNetNode By = FNetNode(), FString* OutWhy = nullptr);

	/**
	 * 计数加一笔（一起打过几仗、救过几次）；不记来源。MergeTurns >= 0 时，上次加在这么多回合以内就不再加（同一场仗）。
	 * 返回加了没有
	 */
	XWCORE_API bool AddCount(FXWWorld& World, FNetNode Subject, FNetNode Target, FName Counter, int32 Delta = 1, int32 MergeTurns = -1);
	XWCORE_API int32 GetCount(const FXWWorld& World, FNetNode Subject, FNetNode Target, FName Counter);

	/**
	 * 每年淡忘（所有种类通用，1c 从人际挪来）：活人的每项数值往 0 回落 DecayPerYear，按 DecaySlowedBy 的性格系数放慢；
	 * 并成一笔「Fade」，不算一次交集。死人的关系簿不再变。年头由 `FXWWorld` 判断
	 */
	XWCORE_API void TickFade(FXWWorld& World);

	/** 人死了（2.0 落地 B3-12，世界构造第七节「死人」）：清掉他自己的关系簿，只留家谱那几种身份（父、母、养父母、配偶、前配偶；亡配偶 2.0 落地 B4-6 并进前配偶）；
	 *  活人对他的关系照旧留着，等那个活人也死了才跟着清；名字照旧记着。他的旧账一起删 */
	XWCORE_API void PruneDead(FXWWorld& World, FNetNode Subject);

	/** 熟人圈（2.0 落地 B4-1）：年头淡忘之后，每个活人对活人的关系里，没有身份的超过 `AcquaintanceCap` 就清掉多出来的——
	 *  先清数值都淡到 0 的，再按各项数值绝对值之和（加上计数）从低到高清；带身份的（血缘、婚姻、师父、恋人、挚友、结义……）不算名额、也不清（汇总第 23 条甲） */
	XWCORE_API void TrimAcquaintances(FXWWorld& World);

	/** 有关系簿的主体，排好序（每年结算按这个顺序走：读档前后一样） */
	XWCORE_API void GetSubjects(const FXWWorld& World, TArray<FNetNode>& Out);

	XWCORE_API const FRelationBook* FindBook(const FXWWorld& World, FNetNode Subject);
	XWCORE_API const FRelationTie* FindTie(const FXWWorld& World, FNetNode Subject, FNetNode Target);
	/** 一项数值；没有 = 0 */
	XWCORE_API float Get(const FXWWorld& World, FNetNode Subject, FName Kind, FNetNode Target);
	XWCORE_API bool HasLabel(const FXWWorld& World, FNetNode Subject, FName Kind, FNetNode Target);
	/** Subject 对任何一方有这种身份吗（个人目标这类，第一版落地 L8c6-7）；有就把对象写进 OutTarget（按关系簿的顺序取第一个） */
	XWCORE_API bool HasLabelAny(const FXWWorld& World, FNetNode Subject, FName Kind, FNetNode* OutTarget = nullptr);

	/** Who 在乎 Other 吗（第一版落地 L3d）：好感到 AffectionLine、恋人、挚友、结义、配偶、亲生父母子女；L6 起加挚爱、养父母子女、情欲到 AffectionLine（听令、派系的黏合剂读） */
	XWCORE_API bool Cares(const FXWWorld& World, FPersonHandle Who, FPersonHandle Other, float AffectionLine);

	// 保留：1e（倒戈、民心等读方要反查「谁对他忠诚 / 谁恨他」）
	/** 反查：谁对 Target 有这一种（数值 > 0 或身份在），按主体排序 */
	XWCORE_API void FindSubjectsToward(const FXWWorld& World, FNetNode Target, FName Kind, TArray<FNetNode>& Out);

	/** 调旧账：主体对这个对象移出近期的来源（旧的在前）；Target 不设 = 主体的全部旧账 */
	XWCORE_API void GetArchived(const FXWWorld& World, FNetNode Subject, FNetNode Target, TArray<FArchivedRelationSource>& Out);

	/** 一个点的名字：活着的现取，死了 / 亡了的用写关系时记下的；Self 是「自己」 */
	XWCORE_API FString GetNodeName(const FXWWorld& World, FNetNode Node);

	/** 一个主体的关系簿写成几行（开发命令 `XW.Net.Show`）：每条一行，下面是近期来源 */
	XWCORE_API void Describe(const FXWWorld& World, FNetNode Subject, TArray<FString>& OutLines);

	/** 存档：关系簿与名字一段、旧账一段（`FXWWorld::SerializeState` 调） */
	XWCORE_API void SerializeBooks(FArchive& Ar, FRelationNetwork& Network);
	XWCORE_API void SerializeArchive(FArchive& Ar, FRelationNetwork& Network);
	XWCORE_API void SerializeOrganizations(FArchive& Ar, FRelationNetwork& Network);

	/** 建一个组织（2d），返回它在关系网络里的点 */
	XWCORE_API FNetNode CreateOrganization(FXWWorld& World, FName Kind, const FString& Name, FPersonHandle Founder);

	/** 职守（5a）：谁担任这个对象的这种职守（城主、君主……）；没有返回空 */
	XWCORE_API FNetNode FindHolder(const FXWWorld& World, FName Kind, FNetNode Target);
	/** 读档后从关系簿重建职守的反查 */
	XWCORE_API void RebuildHolders(FRelationNetwork& Network);
	XWCORE_API const FNetOrganization* FindOrganization(const FXWWorld& World, FNetNode Node);
	XWCORE_API FNetOrganization* FindOrganizationMutable(FXWWorld& World, FNetNode Node);
}
