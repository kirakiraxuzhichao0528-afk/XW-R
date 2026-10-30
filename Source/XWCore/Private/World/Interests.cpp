// Copyright Epic Games, Inc. All Rights Reserved.

#include "World/Interests.h"

#include "Core/XWData.h"
#include "Core/XWParams.h"
#include "World/Network.h"
#include "World/XWWorld.h"

const TCHAR* GetInterestCategoryId(EInterestCategory Category)
{
	switch (Category)
	{
	case EInterestCategory::Luxury:       return TEXT("Luxury");
	case EInterestCategory::Appeasement:  return TEXT("Appeasement");
	case EInterestCategory::Activity:     return TEXT("Activity");
	case EInterestCategory::Matter:       return TEXT("Matter");
	case EInterestCategory::PrimalDesire: return TEXT("PrimalDesire");
	case EInterestCategory::Craft:        return TEXT("Craft");
	case EInterestCategory::Attraction:   return TEXT("Attraction");
	case EInterestCategory::Change:       return TEXT("Change");
	default:                              return TEXT("Unknown");
	}
}

const TCHAR* GetTasteTierId(ETasteTier Tier)
{
	switch (Tier)
	{
	case ETasteTier::Hate:    return TEXT("Hate");
	case ETasteTier::Dislike: return TEXT("Dislike");
	case ETasteTier::Neutral: return TEXT("Neutral");
	case ETasteTier::Like:    return TEXT("Like");
	case ETasteTier::Love:    return TEXT("Love");
	default:                  return TEXT("Unknown");
	}
}

namespace XWInterests
{

namespace
{
	TArray<FInterestDef>& InterestRows() { static TArray<FInterestDef> Rows; return Rows; }
	bool& InterestLoaded() { static bool b = false; return b; }

	/** 显示名：奇珍类直接用资源表的名字（补完 C3a，不重复写），其余在 `Interests.<Id>.Name` */
	FString InterestName(const FInterestDef& D, TArray<FString>* OutErrors)
	{
		return D.Category == EInterestCategory::Luxury
			? XWData::Text(TEXT("Resources"), D.Id.ToString(), TEXT("Name"), OutErrors)
			: XWData::Text(TEXT("Interests"), D.Id.ToString(), TEXT("Name"), OutErrors);
	}

	void InterestLoad(TArray<FString>& OutErrors)
	{
		static const TArray<FString> Required = { TEXT("Id"), TEXT("Category"), TEXT("Reading") };
		FXWCsvTable T;
		XWData::LoadCsv(TEXT("Interests.csv"), Required, T, OutErrors);
		TArray<FInterestDef> Out;
		for (int32 Row = 0; Row < T.Rows.Num(); ++Row)
		{
			FInterestDef D;
			const FString Id = T.Get(Row, T.FindColumn(TEXT("Id"))).TrimStartAndEnd();
			if (Id.IsEmpty()) { OutErrors.Add(T.Where(Row) + TEXT(" needs Id")); continue; }
			D.Id = FName(*Id);
			if (Out.ContainsByPredicate([&D](const FInterestDef& X) { return X.Id == D.Id; })) { OutErrors.Add(T.Where(Row) + TEXT(" duplicate Id: ") + Id); continue; }
			if (!XWData::ParseEnumCell(T, Row, TEXT("Category"), &GetInterestCategoryId, D.Category, OutErrors)) { continue; }
			const FString Reading = T.Get(Row, T.FindColumn(TEXT("Reading"))).TrimStartAndEnd();
			D.Reading = Reading.IsEmpty() ? NAME_None : FName(*Reading);
			if ((D.Category == EInterestCategory::PrimalDesire || D.Category == EInterestCategory::Change) && D.Reading.IsNone()) { OutErrors.Add(T.Where(Row, TEXT("Reading")) + TEXT(" a primal desire needs a Reading")); continue; }
			D.Name = InterestName(D, &OutErrors);
			Out.Add(MoveTemp(D));
		}
		InterestRows() = MoveTemp(Out);
		InterestLoaded() = true;
	}

	FXWDataTableRegistrar GInterestTable(TEXT("Interests"), [](TArray<FString>& OutErrors) { InterestLoad(OutErrors); });
	FXWTextRefreshRegistrar GInterestText([]()   // 切语言时重填名字
	{
		for (FInterestDef& D : InterestRows()) { D.Name = InterestName(D, nullptr); }
	});
}

const TArray<FInterestDef>& GetAll()
{
	if (!InterestLoaded())   // 没经过统一读表（测试）时第一次用自己读
	{
		TArray<FString> Errors;
		InterestLoad(Errors);
		XWData::LogErrors(TEXT("Interests"), Errors);
	}
	return InterestRows();
}

const FInterestDef* Get(int32 Index)
{
	const TArray<FInterestDef>& All = GetAll();
	return All.IsValidIndex(Index) ? &All[Index] : nullptr;
}

int32 Find(FName Id)
{
	return GetAll().IndexOfByPredicate([Id](const FInterestDef& D) { return D.Id == Id; });
}

namespace
{
	const FName InterestProficiencyCounter(TEXT("Proficiency"));

	int32 CraftIndex(FName Craft)
	{
		const int32 Index = Find(Craft);
		const FInterestDef* D = Get(Index);
		return D && D->Category == EInterestCategory::Craft ? Index : INDEX_NONE;
	}
}

bool AddProficiency(FXWWorld& World, FPersonHandle Person, FName Craft, int32 Delta)
{
	const int32 Index = CraftIndex(Craft);
	if (Index == INDEX_NONE || !Person.IsSet()) { return false; }
	return XWNetwork::AddCount(World, FNetNode::Of(Person), FNetNode::OfInterest(Index), InterestProficiencyCounter, Delta);
}

int32 GetProficiency(const FXWWorld& World, FPersonHandle Person, FName Craft)
{
	const int32 Index = CraftIndex(Craft);
	if (Index == INDEX_NONE || !Person.IsSet()) { return 0; }
	return XWNetwork::GetCount(World, FNetNode::Of(Person), FNetNode::OfInterest(Index), InterestProficiencyCounter);
}

bool IsAdept(const FXWWorld& World, FPersonHandle Person, FName Craft)
{
	return GetProficiency(World, Person, Craft) >= XWParams::Get<FNetworkParams>().AdeptTurns;
}

namespace
{
	const FName FondnessKind(TEXT("Fondness"));
	const FName AversionKind(TEXT("Aversion"));
}

float GetTaste(const FXWWorld& World, FPersonHandle Person, int32 Index)
{
	if (!Get(Index)) { return 0.0f; }
	const FNetNode Me = FNetNode::Of(Person), It = FNetNode::OfInterest(Index);
	return XWNetwork::Get(World, Me, FondnessKind, It) - XWNetwork::Get(World, Me, AversionKind, It);
}

void AddTaste(FXWWorld& World, FPersonHandle Person, int32 Index, float Delta, FName Reason)
{
	if (!Get(Index) || Delta == 0.0f) { return; }
	XWNetwork::Add(World, FNetNode::Of(Person), Delta > 0.0f ? FondnessKind : AversionKind, FNetNode::OfInterest(Index), FMath::Abs(Delta), Reason);
}

void SetTaste(FXWWorld& World, FPersonHandle Person, int32 Index, float Value, FName Reason)
{
	if (!Get(Index)) { return; }
	const FNetNode Me = FNetNode::Of(Person), It = FNetNode::OfInterest(Index);
	const FName Keep = Value >= 0.0f ? FondnessKind : AversionKind, Clear = Value >= 0.0f ? AversionKind : FondnessKind;
	if (XWNetwork::Get(World, Me, Clear, It) > 0.0f) { XWNetwork::SetValue(World, Me, Clear, It, 0.0f, Reason); }   // 没有的那一边不写，免得每人多出一堆空关系
	if (Value != 0.0f || XWNetwork::Get(World, Me, Keep, It) > 0.0f) { XWNetwork::SetValue(World, Me, Keep, It, FMath::Clamp(FMath::Abs(Value), 0.0f, 100.0f), Reason); }
}

ETasteTier GetTasteTier(float Taste)
{
	const FTasteParams& P = XWParams::Get<FTasteParams>();
	if (Taste >= P.LoveLine) { return ETasteTier::Love; }
	if (Taste >= P.LikeLine) { return ETasteTier::Like; }
	if (Taste <= -P.LoveLine) { return ETasteTier::Hate; }
	if (Taste <= -P.LikeLine) { return ETasteTier::Dislike; }
	return ETasteTier::Neutral;
}

void GetTastes(const FXWWorld& World, FPersonHandle Person, TArray<TPair<int32, float>>& Out)
{
	Out.Reset();
	const int32 Num = GetAll().Num();
	for (int32 Index = 0; Index < Num; ++Index)   // 行号序：确定性
	{
		const float Taste = GetTaste(World, Person, Index);
		if (GetTasteTier(Taste) != ETasteTier::Neutral) { Out.Emplace(Index, Taste); }
	}
	Out.StableSort([](const TPair<int32, float>& A, const TPair<int32, float>& B) { return A.Value > B.Value; });
}

} // namespace XWInterests
