// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Entity/EntityHandles.h"
#include "World/YieldTypes.h"

class FXWWorld;

/** 持有的数值（`Params.csv` 的 Holdings 段；第一版落地 L1a，2026-10-24 用户定） */
struct FHoldingsParams
{
	/** 细账留几年；更早的按「持有者 × 产出 × 事由 × 年」并成合计 */
	int32 DetailYears = 5;
};

/** 谁持有（第一版落地 L1a）。「世界」是凭空来、凭空去的那一头：产出、维护费、奖励都记成和它之间的一笔 */
enum class EHolderKind : uint8
{
	None = 0,
	World,
	/** 国库：文明那一份；首都的城持有就是国库（第一版落地 L4-1：读写首都的城持有一律落到这里） */
	Treasury,
	City,
	Person,
	/** 人的个人账（2.0 落地 B0-8）：人那一格的神性读写的是他身上的神性，账上的神性另记在这里（权能、官俸、送礼花它；不算兵力，D7-2b） */
	PersonAccount,
};

struct FHolder
{
	EHolderKind Kind = EHolderKind::None;
	int32 Index = INDEX_NONE;
	int32 Generation = 0;

	static FHolder OfWorld() { return FHolder{ EHolderKind::World, INDEX_NONE, 0 }; }
	static FHolder Treasury(FCivilizationHandle H) { return H.IsSet() ? FHolder{ EHolderKind::Treasury, H.Index, H.Generation } : FHolder(); }
	static FHolder OfCity(FCityHandle H) { return H.IsSet() ? FHolder{ EHolderKind::City, H.Index, H.Generation } : FHolder(); }
	static FHolder OfPerson(FPersonHandle H) { return H.IsSet() ? FHolder{ EHolderKind::Person, H.Index, H.Generation } : FHolder(); }
	/** 人的个人账（账上的神性，2.0 落地 B0-8；人那一格的神性是身上的） */
	static FHolder AccountOf(FPersonHandle H) { return H.IsSet() ? FHolder{ EHolderKind::PersonAccount, H.Index, H.Generation } : FHolder(); }

	bool IsSet() const { return Kind != EHolderKind::None; }
	FCivilizationHandle AsCivilization() const { return Kind == EHolderKind::Treasury ? FCivilizationHandle(Index, Generation) : FCivilizationHandle(); }
	FCityHandle AsCity() const { return Kind == EHolderKind::City ? FCityHandle(Index, Generation) : FCityHandle(); }
	FPersonHandle AsPerson() const { return Kind == EHolderKind::Person ? FPersonHandle(Index, Generation) : FPersonHandle(); }
	FPersonHandle AsAccountOwner() const { return Kind == EHolderKind::PersonAccount ? FPersonHandle(Index, Generation) : FPersonHandle(); }

	friend bool operator==(const FHolder& A, const FHolder& B) { return A.Kind == B.Kind && A.Index == B.Index && A.Generation == B.Generation; }
	friend bool operator!=(const FHolder& A, const FHolder& B) { return !(A == B); }
	/** 存档时排序用：同样的内容永远写出同样的字节 */
	friend bool operator<(const FHolder& A, const FHolder& B)
	{
		if (A.Kind != B.Kind) { return A.Kind < B.Kind; }
		if (A.Index != B.Index) { return A.Index < B.Index; }
		return A.Generation < B.Generation;
	}
	friend uint32 GetTypeHash(const FHolder& H) { return HashCombine(HashCombine(::GetTypeHash((uint8)H.Kind), ::GetTypeHash(H.Index)), ::GetTypeHash(H.Generation)); }
	friend FArchive& operator<<(FArchive& Ar, FHolder& H)
	{
		uint8 Kind = (uint8)H.Kind;
		Ar << Kind << H.Index << H.Generation;
		H.Kind = (EHolderKind)Kind;
		return Ar;
	}
};

/**
 * 一笔流水：从谁到谁、哪种、多少、为什么、谁经手、公开还是暗中。
 * 同一年、同一对持有者、同一事由、同一经手人、同样公开或暗中的并成一条（借关系网络的合并），`Count` 记并了几笔
 */
struct FLedgerEntry
{
	int32 Year = 0;
	int32 FirstTurn = 0;
	int32 LastTurn = 0;
	FHolder From;
	FHolder To;
	EYieldType Yield = EYieldType::Gold;
	float Amount = 0.0f;
	FName Reason;
	/** 经手人：截留、贪、巡查用（L4 起有人写） */
	FPersonHandle Agent;
	/** 暗中：贪、私下给的钱；国库与奏章看不到（L4 起有人写） */
	bool bSecret = false;
	int32 Count = 0;

	friend FArchive& operator<<(FArchive& Ar, FLedgerEntry& E)
	{
		uint8 Yield = (uint8)E.Yield;
		Ar << E.Year << E.FirstTurn << E.LastTurn << E.From << E.To << Yield << E.Amount << E.Reason << E.Agent << E.bSecret << E.Count;
		E.Yield = (EYieldType)Yield;
		return Ar;
	}
};

/** 早年的合计：一个持有者、一种产出、一个事由、一年，进多少、出多少 */
struct FLedgerYearSum
{
	FHolder Holder;
	EYieldType Yield = EYieldType::Gold;
	FName Reason;
	int32 Year = 0;
	float In = 0.0f;
	float Out = 0.0f;

	friend FArchive& operator<<(FArchive& Ar, FLedgerYearSum& S)
	{
		uint8 Yield = (uint8)S.Yield;
		Ar << S.Holder << Yield << S.Reason << S.Year << S.In << S.Out;
		S.Yield = (EYieldType)Yield;
		return Ar;
	}
};

/** 持有的账（骨架「理性、道具与持有」的「持有」那一半）：余额 + 流水 + 早年合计 */
/** 个人身上的奇珍份数（L9c 交易第二轮，用户定 4 乙）：一人一种一行。奇珍原来只在国库（文明的资源存量），这是个人那一级 */
struct FPersonalLuxury
{
	FPersonHandle Person;
	FName Resource;
	int32 Units = 0;

	friend FArchive& operator<<(FArchive& Ar, FPersonalLuxury& L) { Ar << L.Person << L.Resource << L.Units; return Ar; }
};

struct FXWHoldings
{
	/** 人、城、国库的余额。人的神性不在这里：个人持有的神性就是他身上的当前神性 */
	TMap<FHolder, FYields> Balances;
	/** 最近 `DetailYears` 年的细账，按发生顺序 */
	TArray<FLedgerEntry> Entries;
	/** 更早的按年合计 */
	TArray<FLedgerYearSum> Sums;
	/** 从开局起，钱包（人、城、国库；人的神性除外）从外面进来、出到外面的合计：对账用 */
	FYields WalletIn;
	FYields WalletOut;
	/** 个人身上的奇珍（登记序；L9c 交易第二轮） */
	TArray<FPersonalLuxury> Luxuries;

	/** 不进存档：细账的合并索引，读档后第一次记账时重建 */
	TMap<uint32, TArray<int32>> MergeIndex;
	bool bMergeIndexValid = false;
};

/**
 * 持有（第一版落地 L1a）：金币、神性、信仰在国库、城、人之间的余额，和每一笔的来龙去脉。
 * 读写一律走这里。L4-1 起城的产出、维护费、本城的花销记在城持有；首都的城持有就是国库（每个入口先把首都换成国库）。
 */
namespace XWHoldings
{
	/** 这座城的库：首都是国库，别的城是它自己的城持有（L4-1） */
	XWCORE_API FHolder OfCity(const FXWWorld& World, FCityHandle City);

	/** 回合开头：刚成为首都的城，原来城持有里的余额并进国库（首都迁走后旧首都从空的城持有起，L4-1） */
	XWCORE_API void MergeCapitals(FXWWorld& World);

	/** 余额。人的神性读他身上的当前神性 */
	XWCORE_API float Get(const FXWWorld& World, FHolder Holder, EYieldType Yield);
	/** 一个持有者的全部余额（人的神性同上） */
	XWCORE_API FYields GetAll(const FXWWorld& World, FHolder Holder);

	/**
	 * 从 From 转到 To（任一头可以是「世界」）。Amount < 0 时两头对调。
	 * 不夹到 0：余额可以是负数（欠债），照原来的国库。给人神性时写进他身上的当前神性
	 */
	XWCORE_API void Transfer(FXWWorld& World, FHolder From, FHolder To, EYieldType Yield, float Amount, FName Reason,
		FPersonHandle Agent = FPersonHandle(), bool bSecret = false);
	/** 凭空进账（世界 → 持有者） */
	XWCORE_API void Earn(FXWWorld& World, FHolder Holder, EYieldType Yield, float Amount, FName Reason);
	/** 凭空花掉（持有者 → 世界） */
	XWCORE_API void Spend(FXWWorld& World, FHolder Holder, EYieldType Yield, float Amount, FName Reason);
	/** 直接设成某个数（开局、开发命令、场景），差额记成和世界之间的一笔 */
	XWCORE_API void Set(FXWWorld& World, FHolder Holder, EYieldType Yield, float Value, FName Reason);

	/** 诊断（L4 定上交比例、俸禄用）：每座城某一年（INDEX_NONE = 上一个整年）的金币进出按事由合计与余额，一城一行 */
	XWCORE_API void DescribeCities(const FXWWorld& World, int32 Year, TArray<FString>& OutLines);

	/** 细账逐条（按发生顺序） */
	XWCORE_API void ForEachEntry(const FXWWorld& World, TFunctionRef<void(const FLedgerEntry&)> Visit);
	/** 一个持有者一年的净变化与按事由的拆分（只读，C3 第 8 步年报读数；暗中的不算；细账与早年的合计都看）。返回净变化，OutByReason 每个事由一项（进为正、出为负） */
	XWCORE_API float GetYearFlow(const FXWWorld& World, FHolder Holder, EYieldType Yield, int32 Year, TArray<TPair<FName, float>>& OutByReason);
	/**
	 * 对账：每种产出，人、城、国库的余额之和应等于和「世界」之间进出的差（人的神性不算，它不是钱包）。
	 * 返回最大的差；OutDetail 写每种产出的两边
	 */
	XWCORE_API float Audit(const FXWWorld& World, FString* OutDetail = nullptr);

	XWCORE_API void Serialize(FArchive& Ar, FXWHoldings& Holdings);

	// --- 个人身上的奇珍（L9c 交易第二轮）---
	XWCORE_API int32 GetOwnLuxury(const FXWWorld& World, FPersonHandle Person, FName Resource);
	/** 加减（减到 0 删掉这一行）；不会减成负数 */
	XWCORE_API void AddOwnLuxury(FXWWorld& World, FPersonHandle Person, FName Resource, int32 Units);
	/** 他身上的全部（资源 Id → 份数，登记序） */
	XWCORE_API void GetOwnLuxuries(const FXWWorld& World, FPersonHandle Person, TArray<TPair<FName, int32>>& Out);
	/** 全部（诊断用） */
	XWCORE_API const TArray<FPersonalLuxury>& GetAllOwnLuxuries(const FXWWorld& World);

	/** 国库累积与维护费。⚠️ 金币耗尽时会强制拆建筑（L3-2） */
	XWCORE_API void TickTreasuries(FXWWorld& World);
}
