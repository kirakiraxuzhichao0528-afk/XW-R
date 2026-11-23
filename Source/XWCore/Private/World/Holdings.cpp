// Copyright Epic Games, Inc. All Rights Reserved.

#include "World/Holdings.h"
#include "Core/XWArchive.h"
#include "Core/XWParams.h"
#include "Entity/CityRegistry.h"
#include "Entity/EntityRegistry.h"
#include "World/Aging.h"
#include "World/XWWorld.h"

namespace
{
	/** 人的神性不是钱包：读写他身上的当前神性，对账时当成外面 */
	bool HoldIsBodyDivinity(FHolder Holder, EYieldType Yield)
	{
		return Holder.Kind == EHolderKind::Person && Yield == EYieldType::Divinity;
	}

	bool HoldIsWallet(FHolder Holder, EYieldType Yield)
	{
		return Holder.IsSet() && Holder.Kind != EHolderKind::World && !HoldIsBodyDivinity(Holder, Yield);
	}

	int32 HoldYearOf(int32 Turn)
	{
		return Turn / FMath::Max(1, XWParams::Get<FAgingParams>().TurnsPerYear);
	}

	uint32 HoldMergeKey(const FLedgerEntry& E)
	{
		uint32 H = HashCombine(::GetTypeHash(E.Year), GetTypeHash(E.From));
		H = HashCombine(H, GetTypeHash(E.To));
		H = HashCombine(H, ::GetTypeHash(static_cast<uint8>(E.Yield)));
		H = HashCombine(H, GetTypeHash(E.Reason));
		H = HashCombine(H, GetTypeHash(E.Agent));
		return HashCombine(H, ::GetTypeHash(E.bSecret));
	}

	bool HoldSameKey(const FLedgerEntry& A, const FLedgerEntry& B)
	{
		return A.Year == B.Year && A.From == B.From && A.To == B.To && A.Yield == B.Yield
			&& A.Reason == B.Reason && A.Agent == B.Agent && A.bSecret == B.bSecret;
	}

	void HoldRebuildMergeIndex(FXWHoldings& H)
	{
		H.MergeIndex.Reset();
		for (int32 I = 0; I < H.Entries.Num(); ++I) { H.MergeIndex.FindOrAdd(HoldMergeKey(H.Entries[I])).Add(I); }
		H.bMergeIndexValid = true;
	}

	/** 超出 DetailYears 的细账并进按年合计（按发生顺序，确定性） */
	void HoldRollOldYears(FXWHoldings& H, int32 Year)
	{
		const int32 Keep = FMath::Max(1, XWParams::Get<FHoldingsParams>().DetailYears);
		const int32 Oldest = Year - Keep + 1;
		if (H.Entries.Num() == 0 || H.Entries[0].Year >= Oldest) { return; }

		TArray<FLedgerYearSum> Rolled;
		auto AddTo = [&Rolled](FHolder Holder, const FLedgerEntry& E, bool bIn)
		{
			if (!Holder.IsSet() || Holder.Kind == EHolderKind::World) { return; }
			FLedgerYearSum* Sum = Rolled.FindByPredicate([&](const FLedgerYearSum& S)
				{ return S.Holder == Holder && S.Yield == E.Yield && S.Reason == E.Reason && S.Year == E.Year; });
			if (!Sum)
			{
				Sum = &Rolled.AddDefaulted_GetRef();
				Sum->Holder = Holder;
				Sum->Yield = E.Yield;
				Sum->Reason = E.Reason;
				Sum->Year = E.Year;
			}
			(bIn ? Sum->In : Sum->Out) += E.Amount;
		};
		int32 Cut = 0;
		while (Cut < H.Entries.Num() && H.Entries[Cut].Year < Oldest)
		{
			AddTo(H.Entries[Cut].From, H.Entries[Cut], false);
			AddTo(H.Entries[Cut].To, H.Entries[Cut], true);
			++Cut;
		}
		H.Entries.RemoveAt(0, Cut);
		H.Sums.Append(MoveTemp(Rolled));
		H.bMergeIndexValid = false;
	}

	/** 首都的城持有就是国库 */
	FHolder HoldResolve(const FXWWorld& World, FHolder Holder)
	{
		if (Holder.Kind != EHolderKind::City) { return Holder; }
		const FCity* City = World.GetCities().Find(Holder.AsCity());
		return City && City->bIsCapital && City->Civilization.IsSet() ? FHolder::Treasury(City->Civilization) : Holder;
	}

	void HoldAddBalance(FXWWorld& World, FHolder Holder, EYieldType Yield, float Delta)
	{
		if (!Holder.IsSet() || Holder.Kind == EHolderKind::World) { return; }
		if (HoldIsBodyDivinity(Holder, Yield))
		{
			if (FPerson* P = World.GetEntities().FindPerson(Holder.AsPerson())) { P->BoundReason += Delta; }
			return;
		}
		World.Holdings.Balances.FindOrAdd(Holder).Values[static_cast<int32>(Yield)] += Delta;
	}
}

namespace XWHoldings
{
namespace
{
	void HoldTransferRaw(FXWWorld& World, FHolder From, FHolder To, EYieldType Yield, float Amount, FName Reason, FPersonHandle Agent, bool bSecret);
}

FHolder OfCity(const FXWWorld& World, FCityHandle City)
{
	return HoldResolve(World, FHolder::OfCity(City));
}

void MergeCapitals(FXWWorld& World)
{
	TArray<TPair<FHolder, FHolder>> Moves;
	for (const TPair<FHolder, FYields>& Pair : World.Holdings.Balances)
	{
		const FHolder To = HoldResolve(World, Pair.Key);
		if (To != Pair.Key) { Moves.Add({ Pair.Key, To }); }
	}
	Moves.Sort([](const TPair<FHolder, FHolder>& A, const TPair<FHolder, FHolder>& B) { return A.Key < B.Key; });   // 确定性
	for (const TPair<FHolder, FHolder>& M : Moves)
	{
		const FYields Left = World.Holdings.Balances.FindRef(M.Key);
		for (int32 Y = 0; Y < static_cast<int32>(EYieldType::Num); ++Y)
		{
			if (Left.Get(static_cast<EYieldType>(Y)) != 0.0f) { HoldTransferRaw(World, M.Key, M.Value, static_cast<EYieldType>(Y), Left.Get(static_cast<EYieldType>(Y)), TEXT("CapitalMerge"), FPersonHandle(), false); }
		}
		World.Holdings.Balances.Remove(M.Key);
	}
}

float Get(const FXWWorld& World, FHolder Holder, EYieldType Yield)
{
	if (Yield == EYieldType::Num) { return 0.0f; }   // 不花钱的项目（CostYield = Num）
	Holder = HoldResolve(World, Holder);
	if (HoldIsBodyDivinity(Holder, Yield))
	{
		const FPerson* P = World.GetEntities().FindPerson(Holder.AsPerson());
		return P ? P->GetHeldDivinity() : 0.0f;
	}
	const FYields* Found = World.Holdings.Balances.Find(Holder);
	return Found ? Found->Get(Yield) : 0.0f;
}

FYields GetAll(const FXWWorld& World, FHolder Holder)
{
	Holder = HoldResolve(World, Holder);
	const FYields* Found = World.Holdings.Balances.Find(Holder);
	FYields Out = Found ? *Found : FYields();
	if (Holder.Kind == EHolderKind::Person) { Out.Set(EYieldType::Divinity, Get(World, Holder, EYieldType::Divinity)); }
	return Out;
}

void Transfer(FXWWorld& World, FHolder From, FHolder To, EYieldType Yield, float Amount, FName Reason, FPersonHandle Agent, bool bSecret)
{
	HoldTransferRaw(World, HoldResolve(World, From), HoldResolve(World, To), Yield, Amount, Reason, Agent, bSecret);
}

namespace
{
void HoldTransferRaw(FXWWorld& World, FHolder From, FHolder To, EYieldType Yield, float Amount, FName Reason, FPersonHandle Agent, bool bSecret)
{
	if (Amount < 0.0f) { Swap(From, To); Amount = -Amount; }
	if (Amount == 0.0f || From == To || !From.IsSet() || !To.IsSet() || Yield == EYieldType::Num) { return; }

	HoldAddBalance(World, From, Yield, -Amount);
	HoldAddBalance(World, To, Yield, Amount);

	FXWHoldings& H = World.Holdings;
	const bool bFromWallet = HoldIsWallet(From, Yield), bToWallet = HoldIsWallet(To, Yield);
	if (bFromWallet && !bToWallet) { H.WalletOut.Add(Yield, Amount); }
	if (!bFromWallet && bToWallet) { H.WalletIn.Add(Yield, Amount); }

	const int32 Turn = World.GetCurrentTurn();
	FLedgerEntry E;
	E.Year = HoldYearOf(Turn);
	E.FirstTurn = Turn;
	E.LastTurn = Turn;
	E.From = From;
	E.To = To;
	E.Yield = Yield;
	E.Amount = Amount;
	E.Reason = Reason;
	E.Agent = Agent;
	E.bSecret = bSecret;
	E.Count = 1;

	HoldRollOldYears(H, E.Year);
	if (!H.bMergeIndexValid) { HoldRebuildMergeIndex(H); }
	const uint32 Key = HoldMergeKey(E);
	if (const TArray<int32>* Candidates = H.MergeIndex.Find(Key))
	{
		for (int32 I : *Candidates)
		{
			FLedgerEntry& Old = H.Entries[I];
			if (!HoldSameKey(Old, E)) { continue; }
			Old.Amount += Amount;
			Old.LastTurn = Turn;
			++Old.Count;
			return;
		}
	}
	H.MergeIndex.FindOrAdd(Key).Add(H.Entries.Num());
	H.Entries.Add(MoveTemp(E));
}
}

void Earn(FXWWorld& World, FHolder Holder, EYieldType Yield, float Amount, FName Reason)
{
	Transfer(World, FHolder::OfWorld(), Holder, Yield, Amount, Reason);
}

void Spend(FXWWorld& World, FHolder Holder, EYieldType Yield, float Amount, FName Reason)
{
	Transfer(World, Holder, FHolder::OfWorld(), Yield, Amount, Reason);
}

void Set(FXWWorld& World, FHolder Holder, EYieldType Yield, float Value, FName Reason)
{
	Earn(World, Holder, Yield, Value - Get(World, Holder, Yield), Reason);
}

void DescribeCities(const FXWWorld& World, int32 Year, TArray<FString>& OutLines)
{
	if (Year == INDEX_NONE)
	{
		for (const FLedgerEntry& E : World.Holdings.Entries) { Year = FMath::Max(Year, E.Year); }
		Year -= 1;
	}
	TArray<FCityHandle> All;
	World.GetCities().GetAllCities(All);
	for (FCityHandle H : All)
	{
		const FCity* City = World.GetCities().Find(H);
		if (!City) { continue; }
		const FHolder Purse = OfCity(World, H);
		TMap<FName, float> In, Out;
		for (const FLedgerEntry& E : World.Holdings.Entries)
		{
			if (E.Year != Year || E.Yield != EYieldType::Gold) { continue; }
			if (E.To == Purse) { In.FindOrAdd(E.Reason) += E.Amount; }
			if (E.From == Purse) { Out.FindOrAdd(E.Reason) += E.Amount; }
		}
		auto Join = [](const TMap<FName, float>& M)
		{
			TArray<FName> Keys;
			M.GetKeys(Keys);
			Keys.Sort(FNameLexicalLess());
			FString S;
			float Sum = 0.0f;
			for (FName K : Keys) { S += FString::Printf(TEXT(" %s %.1f"), *K.ToString(), M[K]); Sum += M[K]; }
			return FString::Printf(TEXT("%.1f |%s"), Sum, *S);
		};
		OutLines.Add(FString::Printf(TEXT("year %d %s%s pop %d | in %s | out %s | balance %.1f"), Year, *City->Name, City->bIsCapital ? TEXT(" (capital = treasury)") : TEXT(""), City->GetPopulation(),
			*Join(In), *Join(Out), Get(World, Purse, EYieldType::Gold)));
	}
}

float GetYearFlow(const FXWWorld& World, FHolder Holder, EYieldType Yield, int32 Year, TArray<TPair<FName, float>>& OutByReason)
{
	OutByReason.Reset();
	TMap<FName, float> By;
	for (const FLedgerEntry& E : World.Holdings.Entries)
	{
		if (E.Year != Year || E.Yield != Yield || E.bSecret) { continue; }
		if (E.To == Holder) { By.FindOrAdd(E.Reason) += E.Amount; }
		if (E.From == Holder) { By.FindOrAdd(E.Reason) -= E.Amount; }
	}
	for (const FLedgerYearSum& S : World.Holdings.Sums)
	{
		if (S.Year != Year || S.Yield != Yield || !(S.Holder == Holder)) { continue; }
		By.FindOrAdd(S.Reason) += S.In - S.Out;
	}
	TArray<FName> Reasons;   // 按名字排再累加（CS-10-01：浮点累加的先后固定）
	By.GetKeys(Reasons);
	Reasons.Sort(FNameLexicalLess());
	float Net = 0.0f;
	for (FName R : Reasons) { const float V = By[R]; if (FMath::Abs(V) > KINDA_SMALL_NUMBER) { OutByReason.Emplace(R, V); Net += V; } }
	OutByReason.StableSort([](const TPair<FName, float>& A, const TPair<FName, float>& B) { return FMath::Abs(A.Value) > FMath::Abs(B.Value); });   // 同额按名字（上面已排）
	return Net;
}

void ForEachEntry(const FXWWorld& World, TFunctionRef<void(const FLedgerEntry&)> Visit)
{
	for (const FLedgerEntry& E : World.Holdings.Entries) { Visit(E); }
}

float Audit(const FXWWorld& World, FString* OutDetail)
{
	FYields Sum;
	TArray<FHolder> Keys;
	World.Holdings.Balances.GetKeys(Keys);
	Keys.Sort();   // 求和顺序固定
	for (const FHolder& K : Keys) { Sum += World.Holdings.Balances[K]; }

	float Worst = 0.0f;
	for (int32 Y = 0; Y < static_cast<int32>(EYieldType::Num); ++Y)
	{
		const float Expected = World.Holdings.WalletIn.Values[Y] - World.Holdings.WalletOut.Values[Y];
		Worst = FMath::Max(Worst, FMath::Abs(Sum.Values[Y] - Expected));
		if (OutDetail && (Sum.Values[Y] != 0.0f || Expected != 0.0f))
		{
			*OutDetail += FString::Printf(TEXT("%s balances %.2f, in - out %.2f; "), GetYieldId(static_cast<EYieldType>(Y)), Sum.Values[Y], Expected);
		}
	}
	return Worst;
}

void Serialize(FArchive& Ar, FXWHoldings& Holdings)
{
	XWArchive::SerializeSorted(Ar, Holdings.Balances);
	Ar << Holdings.Entries;
	Ar << Holdings.Sums;
	Ar << Holdings.WalletIn << Holdings.WalletOut;
	if (Ar.IsLoading())
	{
		Holdings.MergeIndex.Reset();
		Holdings.bMergeIndexValid = false;
	}
	Ar << Holdings.Luxuries;   // 个人身上的奇珍
}


int32 GetOwnLuxury(const FXWWorld& World, FPersonHandle Person, FName Resource)
{
	const FPersonalLuxury* L = World.Holdings.Luxuries.FindByPredicate([Person, Resource](const FPersonalLuxury& X) { return X.Person == Person && X.Resource == Resource; });
	return L ? L->Units : 0;
}

void AddOwnLuxury(FXWWorld& World, FPersonHandle Person, FName Resource, int32 Units)
{
	if (!Person.IsSet() || Resource.IsNone() || Units == 0) { return; }
	TArray<FPersonalLuxury>& All = World.Holdings.Luxuries;
	FPersonalLuxury* L = All.FindByPredicate([Person, Resource](const FPersonalLuxury& X) { return X.Person == Person && X.Resource == Resource; });
	if (!L)
	{
		if (Units < 0) { return; }
		L = &All.AddDefaulted_GetRef();
		L->Person = Person;
		L->Resource = Resource;
	}
	L->Units = FMath::Max(0, L->Units + Units);
	All.RemoveAll([](const FPersonalLuxury& X) { return X.Units <= 0; });
}

void GetOwnLuxuries(const FXWWorld& World, FPersonHandle Person, TArray<TPair<FName, int32>>& Out)
{
	Out.Reset();
	for (const FPersonalLuxury& L : World.Holdings.Luxuries) { if (L.Person == Person && L.Units > 0) { Out.Add({ L.Resource, L.Units }); } }
}

const TArray<FPersonalLuxury>& GetAllOwnLuxuries(const FXWWorld& World) { return World.Holdings.Luxuries; }
}
