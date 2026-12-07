// Copyright Epic Games, Inc. All Rights Reserved.

#include "World/Chronicle.h"
#include "World/Network.h"
#include "World/WorldEvents.h"

#include "Core/XWData.h"
#include "Core/XWText.h"
#include "Entity/CityRegistry.h"
#include "Entity/SequenceTable.h"
#include "Dom/JsonObject.h"
#include "World/Era.h"
#include "World/Diplomacy.h"
#include "Entity/CivilizationTypes.h"
#include "Entity/EntityRegistry.h"
#include "Entity/GodRegistry.h"
#include "Entity/PersonTypes.h"
#include "World/XWWorld.h"
#include "World/Governor.h"

const TCHAR* GetChronicleKindName(EChronicleKind Kind)
{
	switch (Kind)
	{
	case EChronicleKind::CityFounded:      return XWText::Ptr(TEXT("Enum.EChronicleKind.CityFounded"));
	case EChronicleKind::CityCaptured:     return XWText::Ptr(TEXT("Enum.EChronicleKind.CityCaptured"));
	case EChronicleKind::CityHeld:         return XWText::Ptr(TEXT("Enum.EChronicleKind.CityHeld"));
	case EChronicleKind::Disaster:         return XWText::Ptr(TEXT("Enum.EChronicleKind.Disaster"));
	case EChronicleKind::Married:          return XWText::Ptr(TEXT("Enum.EChronicleKind.Married"));
	case EChronicleKind::Divorced:         return XWText::Ptr(TEXT("Enum.EChronicleKind.Divorced"));
	case EChronicleKind::SwornOath:        return XWText::Ptr(TEXT("Enum.EChronicleKind.SwornOath"));
	case EChronicleKind::Born:             return XWText::Ptr(TEXT("Enum.EChronicleKind.Born"));
	case EChronicleKind::Favorite:         return XWText::Ptr(TEXT("Enum.EChronicleKind.Favorite"));
	case EChronicleKind::Scandal:          return XWText::Ptr(TEXT("Enum.EChronicleKind.Scandal"));
	case EChronicleKind::Offered:          return XWText::Ptr(TEXT("Enum.EChronicleKind.Offered"));
	case EChronicleKind::ElderAscended:    return XWText::Ptr(TEXT("Enum.EChronicleKind.ElderAscended"));
	case EChronicleKind::Cherished:        return XWText::Ptr(TEXT("Enum.EChronicleKind.Cherished"));
	case EChronicleKind::Auction:          return XWText::Ptr(TEXT("Enum.EChronicleKind.Auction"));
	case EChronicleKind::YogMadness:       return XWText::Ptr(TEXT("Enum.EChronicleKind.YogMadness"));
	case EChronicleKind::AzathothWakes:    return XWText::Ptr(TEXT("Enum.EChronicleKind.AzathothWakes"));
	case EChronicleKind::Unsealed:         return XWText::Ptr(TEXT("Enum.EChronicleKind.Unsealed"));
	case EChronicleKind::OuterOmen:        return XWText::Ptr(TEXT("Enum.EChronicleKind.OuterOmen"));
	case EChronicleKind::OuterLanded:      return XWText::Ptr(TEXT("Enum.EChronicleKind.OuterLanded"));
	case EChronicleKind::OldOneBound:      return XWText::Ptr(TEXT("Enum.EChronicleKind.OldOneBound"));
	case EChronicleKind::OldOneDescended:  return XWText::Ptr(TEXT("Enum.EChronicleKind.OldOneDescended"));
	case EChronicleKind::OuterSlain:       return XWText::Ptr(TEXT("Enum.EChronicleKind.OuterSlain"));
	case EChronicleKind::GodWarFailed:     return XWText::Ptr(TEXT("Enum.EChronicleKind.GodWarFailed"));
	case EChronicleKind::ShubSlain:        return XWText::Ptr(TEXT("Enum.EChronicleKind.ShubSlain"));
	case EChronicleKind::ShubExpeditionLost: return XWText::Ptr(TEXT("Enum.EChronicleKind.ShubExpeditionLost"));
	case EChronicleKind::UltimateCast:     return XWText::Ptr(TEXT("Enum.EChronicleKind.UltimateCast"));
	case EChronicleKind::InstitutionFounded: return XWText::Ptr(TEXT("Enum.EChronicleKind.InstitutionFounded"));
	case EChronicleKind::GoalYielded:      return XWText::Ptr(TEXT("Enum.EChronicleKind.GoalYielded"));
	case EChronicleKind::FamilyFounded:    return XWText::Ptr(TEXT("Enum.EChronicleKind.FamilyFounded"));
	case EChronicleKind::FamilyHeadChanged: return XWText::Ptr(TEXT("Enum.EChronicleKind.FamilyHeadChanged"));
	case EChronicleKind::CityRazed:        return XWText::Ptr(TEXT("Enum.EChronicleKind.CityRazed"));
	case EChronicleKind::CivilizationFell: return XWText::Ptr(TEXT("Enum.EChronicleKind.CivilizationFell"));
	case EChronicleKind::WarDeclared:      return XWText::Ptr(TEXT("Enum.EChronicleKind.WarDeclared"));
	case EChronicleKind::PeaceMade:        return XWText::Ptr(TEXT("Enum.EChronicleKind.PeaceMade"));
	case EChronicleKind::KingChanged:      return XWText::Ptr(TEXT("Enum.EChronicleKind.KingChanged"));
	case EChronicleKind::EraChanged:       return XWText::Ptr(TEXT("Enum.EChronicleKind.EraChanged"));
	case EChronicleKind::NotableDied:      return XWText::Ptr(TEXT("Enum.EChronicleKind.NotableDied"));
	case EChronicleKind::Promoted:         return XWText::Ptr(TEXT("Enum.EChronicleKind.Promoted"));
	case EChronicleKind::LandmarkCleared:  return XWText::Ptr(TEXT("Enum.EChronicleKind.LandmarkCleared"));
	case EChronicleKind::WonderBuilt:      return XWText::Ptr(TEXT("Enum.EChronicleKind.WonderBuilt"));
	case EChronicleKind::BarrierLifted:    return XWText::Ptr(TEXT("Enum.EChronicleKind.BarrierLifted"));
	case EChronicleKind::OracleFulfilled:     return XWText::Ptr(TEXT("Enum.EChronicleKind.OracleFulfilled"));
	case EChronicleKind::OracleExpired:       return XWText::Ptr(TEXT("Enum.EChronicleKind.OracleExpired"));
	case EChronicleKind::OracleBacklash:      return XWText::Ptr(TEXT("Enum.EChronicleKind.OracleBacklash"));
	case EChronicleKind::Preached:            return XWText::Ptr(TEXT("Enum.EChronicleKind.Preached"));
	case EChronicleKind::CityDefected:     return XWText::Ptr(TEXT("Enum.EChronicleKind.CityDefected"));
	case EChronicleKind::CityDisbanded:    return XWText::Ptr(TEXT("Enum.EChronicleKind.CityDisbanded"));
	case EChronicleKind::Defrocked:        return XWText::Ptr(TEXT("Enum.EChronicleKind.Defrocked"));
	default:                               return TEXT("?");
	}
}

/** 英文 Id：数据表、JSON 里认这个；显示名用 GetChronicleKindName */
const TCHAR* GetChronicleKindId(EChronicleKind Value)
{
	switch (Value)
	{
	case EChronicleKind::CityFounded: return TEXT("CityFounded");
	case EChronicleKind::CityCaptured: return TEXT("CityCaptured");
	case EChronicleKind::CityHeld: return TEXT("CityHeld");
	case EChronicleKind::Disaster: return TEXT("Disaster");
	case EChronicleKind::Married: return TEXT("Married");
	case EChronicleKind::Divorced: return TEXT("Divorced");
	case EChronicleKind::SwornOath: return TEXT("SwornOath");
	case EChronicleKind::Born: return TEXT("Born");
	case EChronicleKind::Favorite: return TEXT("Favorite");
	case EChronicleKind::Scandal: return TEXT("Scandal");
	case EChronicleKind::Offered: return TEXT("Offered");
	case EChronicleKind::ElderAscended: return TEXT("ElderAscended");
	case EChronicleKind::Cherished: return TEXT("Cherished");
	case EChronicleKind::Auction: return TEXT("Auction");
	case EChronicleKind::YogMadness: return TEXT("YogMadness");
	case EChronicleKind::AzathothWakes: return TEXT("AzathothWakes");
	case EChronicleKind::Unsealed: return TEXT("Unsealed");
	case EChronicleKind::OuterOmen: return TEXT("OuterOmen");
	case EChronicleKind::OuterLanded: return TEXT("OuterLanded");
	case EChronicleKind::OldOneBound: return TEXT("OldOneBound");
	case EChronicleKind::OldOneDescended: return TEXT("OldOneDescended");
	case EChronicleKind::OuterSlain: return TEXT("OuterSlain");
	case EChronicleKind::GodWarFailed: return TEXT("GodWarFailed");
	case EChronicleKind::ShubSlain: return TEXT("ShubSlain");
	case EChronicleKind::ShubExpeditionLost: return TEXT("ShubExpeditionLost");
	case EChronicleKind::UltimateCast: return TEXT("UltimateCast");
	case EChronicleKind::InstitutionFounded: return TEXT("InstitutionFounded");
	case EChronicleKind::GoalYielded: return TEXT("GoalYielded");
	case EChronicleKind::FamilyFounded: return TEXT("FamilyFounded");
	case EChronicleKind::FamilyHeadChanged: return TEXT("FamilyHeadChanged");
	case EChronicleKind::CityRazed: return TEXT("CityRazed");
	case EChronicleKind::CivilizationFell: return TEXT("CivilizationFell");
	case EChronicleKind::WarDeclared: return TEXT("WarDeclared");
	case EChronicleKind::PeaceMade: return TEXT("PeaceMade");
	case EChronicleKind::KingChanged: return TEXT("KingChanged");
	case EChronicleKind::EraChanged: return TEXT("EraChanged");
	case EChronicleKind::NotableDied: return TEXT("NotableDied");
	case EChronicleKind::Promoted: return TEXT("Promoted");
	case EChronicleKind::LandmarkCleared: return TEXT("LandmarkCleared");
	case EChronicleKind::WonderBuilt: return TEXT("WonderBuilt");
	case EChronicleKind::BarrierLifted: return TEXT("BarrierLifted");
	case EChronicleKind::OracleFulfilled: return TEXT("OracleFulfilled");
	case EChronicleKind::OracleExpired: return TEXT("OracleExpired");
	case EChronicleKind::OracleBacklash: return TEXT("OracleBacklash");
	case EChronicleKind::Preached: return TEXT("Preached");
	case EChronicleKind::CityDefected: return TEXT("CityDefected");
	case EChronicleKind::CityDisbanded: return TEXT("CityDisbanded");
	case EChronicleKind::Defrocked: return TEXT("Defrocked");
	default: return TEXT("?");
	}
}

int32 FChronicle::CountOf(EChronicleKind Kind) const
{
	int32 Count = 0;
	for (const FChronicleEntry& Entry : Entries)
	{
		Count += (Entry.Kind == Kind) ? 1 : 0;
	}
	return Count;
}

namespace
{
	XWChronicle::FPersonNameFn GPersonName = nullptr;

	/** 记事用的人名：家族登记了显示名就用它，没登记用原名 */
	FString PersonName(const FXWWorld& World, FPersonHandle Person)
	{
		if (GPersonName) { return GPersonName(World, Person); }
		const FPerson* P = World.GetEntities().FindPerson(Person);
		return P ? P->Name : FString();
	}
}

FXWChronicleNameRegistrar::FXWChronicleNameRegistrar(XWChronicle::FPersonNameFn Fn)
{
	GPersonName = Fn;
}

namespace XWChronicle
{

namespace
{
	// ---- 种类表（ChronicleKinds.csv，C1） ----

	const TCHAR* KindFile = TEXT("ChronicleKinds.csv");

	TArray<FKindInfo>& KindTable() { static TArray<FKindInfo> Table; return Table; }
	bool& KindsLoaded() { static bool bValue = false; return bValue; }

	bool ParseYesNo(const FXWCsvTable& T, int32 Row, int32 Col, const TCHAR* Column, bool& bOut, TArray<FString>& OutErrors)
	{
		const FString V = T.Get(Row, Col).TrimStartAndEnd();
		if (V == TEXT("Yes")) { bOut = true; return true; }
		if (V == TEXT("No")) { bOut = false; return true; }
		OutErrors.Add(T.Where(Row, Column) + TEXT(" must be Yes / No: ") + V);
		return false;
	}

	void LoadKinds(TArray<FString>& OutErrors)
	{
		static const TArray<FString> Required = { TEXT("Kind"), TEXT("Group"), TEXT("Importance"), TEXT("Audience"), TEXT("Notice"), TEXT("Digest"), TEXT("Threshold") };
		static const TArray<FString> Groups = { TEXT("Civ"), TEXT("Person"), TEXT("World"), TEXT("God") };
		TArray<FKindInfo> Out;
		Out.SetNum(static_cast<int32>(EChronicleKind::Num));
		TArray<bool> Seen;
		Seen.Init(false, static_cast<int32>(EChronicleKind::Num));
		FXWCsvTable T;
		XWData::LoadCsv(KindFile, Required, T, OutErrors);
		const int32 KindCol = T.FindColumn(TEXT("Kind"));
		const int32 GroupCol = T.FindColumn(TEXT("Group"));
		const int32 ImportanceCol = T.FindColumn(TEXT("Importance"));
		const int32 AudienceCol = T.FindColumn(TEXT("Audience"));
		const int32 NoticeCol = T.FindColumn(TEXT("Notice"));
		const int32 DigestCol = T.FindColumn(TEXT("Digest"));
		const int32 ThresholdCol = T.FindColumn(TEXT("Threshold"));
		for (int32 Row = 0; Row < T.Rows.Num(); ++Row)
		{
			EChronicleKind Kind;
			if (!XWData::FindEnumByName(T.Get(Row, KindCol).TrimStartAndEnd(), &GetChronicleKindId, Kind))
			{
				OutErrors.Add(T.Where(Row, TEXT("Kind")) + TEXT(" unknown kind: ") + T.Get(Row, KindCol));
				continue;
			}
			if (Seen[static_cast<int32>(Kind)]) { OutErrors.Add(T.Where(Row, TEXT("Kind")) + TEXT(" duplicate: ") + GetChronicleKindName(Kind)); continue; }
			FKindInfo Info;
			Info.Group = T.Get(Row, GroupCol).TrimStartAndEnd();
			if (!Groups.Contains(Info.Group)) { OutErrors.Add(T.Where(Row, TEXT("Group")) + TEXT(" must be Civ / Person / World / God: ") + Info.Group); continue; }
			if (!XWData::ParseInt(T, Row, ImportanceCol, Info.Importance, OutErrors)) { continue; }
			if (Info.Importance < 1 || Info.Importance > 3) { OutErrors.Add(T.Where(Row, TEXT("Importance")) + TEXT(" must be 1~3")); continue; }
			const FString Audience = T.Get(Row, AudienceCol).TrimStartAndEnd();
			if (Audience == TEXT("World")) { Info.bWorldWide = true; }
			else if (Audience != TEXT("Involved")) { OutErrors.Add(T.Where(Row, TEXT("Audience")) + TEXT(" must be World / Involved: ") + Audience); continue; }
			if (!ParseYesNo(T, Row, NoticeCol, TEXT("Notice"), Info.bNotice, OutErrors) || !ParseYesNo(T, Row, DigestCol, TEXT("Digest"), Info.bDigest, OutErrors)) { continue; }
			const FString Threshold = T.Get(Row, ThresholdCol).TrimStartAndEnd();
			if (!Threshold.IsEmpty())
			{
				ESequenceRank Rank;
				if (Kind != EChronicleKind::Promoted) { OutErrors.Add(T.Where(Row, TEXT("Threshold")) + TEXT(" this kind takes no threshold (only Promoted does: a rank Id)")); continue; }
				if (!XWData::FindEnumByName(Threshold, &GetSequenceRankId, Rank)) { OutErrors.Add(T.Where(Row, TEXT("Threshold")) + TEXT(" is not a rank Id: ") + Threshold); continue; }
				Info.Threshold = static_cast<int32>(Rank);
			}
			Out[static_cast<int32>(Kind)] = Info;
			Seen[static_cast<int32>(Kind)] = true;
		}
		for (int32 K = 0; K < static_cast<int32>(EChronicleKind::Num); ++K)
		{
			if (!Seen[K]) { OutErrors.Add(FString::Printf(TEXT("%s missing kind \"%s\""), KindFile, GetChronicleKindName(static_cast<EChronicleKind>(K)))); }
		}
		KindTable() = MoveTemp(Out);
		KindsLoaded() = true;
	}

	FXWDataTableRegistrar GKindTable(TEXT("ChronicleKinds"), [](TArray<FString>& OutErrors) { LoadKinds(OutErrors); });
}

namespace
{
	// ---- 句子（在文字表 Chronicle.csv：ChronicleText.<种类 Id>，按 Count 分句的 ChronicleText.<种类 Id>.<Count>，负数写 Neg1） ----

	FString TextKey(EChronicleKind Kind) { return FString(TEXT("ChronicleText.")) + GetChronicleKindId(Kind); }

	FString CountKey(EChronicleKind Kind, int32 Count)
	{
		return TextKey(Kind) + TEXT(".") + (Count < 0 ? FString::Printf(TEXT("Neg%d"), -Count) : FString::FromInt(Count));
	}

	/** 读表检查：每一类都要有一句（不带次数的那句） */
	void CheckText(TArray<FString>& OutErrors)
	{
		for (int32 K = 0; K < static_cast<int32>(EChronicleKind::Num); ++K)
		{
			if (!XWText::Has(*TextKey(static_cast<EChronicleKind>(K)))) { OutErrors.Add(FString::Printf(TEXT("Chronicle.csv missing %s"), *TextKey(static_cast<EChronicleKind>(K)))); }
		}
	}

	FXWDataTableRegistrar GTextTable(TEXT("ChronicleText"), [](TArray<FString>& OutErrors) { CheckText(OutErrors); });
}

FString DescribeId(FName Id)
{
	if (Id.IsNone()) { return FString(); }
	FString Base = Id.ToString();
	const bool bKept = Base.RemoveFromEnd(TEXT(".Kept"));
	const FString Key = TEXT("Chronicle.Id.") + Base;
	FString Out = XWText::Has(*Key) ? XWText::Str(*Key) : Base;
	if (bKept) { Out += XWText::Str(TEXT("Chronicle.Id.Kept")); }
	return Out;
}

FString Describe(const FChronicleEntry& Entry)
{
	// 按 Count 分句的先找带次数的那句，没有用不带次数的；当前语言缺的回退中文
	const FString ByCount = CountKey(Entry.Kind, Entry.Count);
	const FString Base = TextKey(Entry.Kind);
	const FString ByAgent = Base + TEXT(".Agent");   // 机构经手的：「某某奉命」那一句
	FString Text = !Entry.AgentName.IsEmpty() && XWText::Has(*ByAgent) ? XWText::Str(*ByAgent) : XWText::Has(*ByCount) ? XWText::Str(*ByCount) : XWText::Has(*Base) ? XWText::Str(*Base) : FString();
	if (Entry.Kind == EChronicleKind::EraChanged && !Entry.Person.IsSet() && XWText::Has(TEXT("ChronicleText.EraChanged.NoOne"))) { Text = XWText::Str(TEXT("ChronicleText.EraChanged.NoOne")); }   // 没记是谁的晋升（开发命令切时代）：不写空的「」的
	if (Text.IsEmpty()) { Text = XWText::Fmt(TEXT("Chronicle.Fallback"), TEXT("Kind"), FText::FromString(GetChronicleKindName(Entry.Kind))); }
	Text.ReplaceInline(TEXT("{Agent}"), *Entry.AgentName);
	// 记录里的 Id 是英文，显示名查文字表 `Chronicle.Id.<Id>`；`<原因>.Kept` = 原因 + 「进度保留」；表里没有的照原样
	auto DescribeId = [](FName Id) { return XWChronicle::DescribeId(Id); };
	auto RankName = [](int32 V) { return (V >= 0 && V < static_cast<int32>(ESequenceRank::Num)) ? FString(GetSequenceRankName(static_cast<ESequenceRank>(V))) : FString(); };
	auto EraName = [](int32 V) { return (V >= 0 && V < static_cast<int32>(EEra::Num)) ? FString(GetEraName(static_cast<EEra>(V))) : XWText::Fmt(TEXT("Chronicle.EraN"), TEXT("Index"), XWText::Int(V + 1)); };
	Text.ReplaceInline(TEXT("{Turn}"), *FString::FromInt(Entry.Turn));
	Text.ReplaceInline(TEXT("{Civ}"), *Entry.CivName);
	Text.ReplaceInline(TEXT("{Subject}"), *Entry.SubjectName);
	Text.ReplaceInline(TEXT("{Other}"), *Entry.OtherName);
	Text.ReplaceInline(TEXT("{Count}"), *FString::FromInt(Entry.Count));
	Text.ReplaceInline(TEXT("{Id}"), *DescribeId(Entry.Id));
	Text.ReplaceInline(TEXT("{Rank}"), *RankName(Entry.Count));
	Text.ReplaceInline(TEXT("{Era}"), *EraName(Entry.Count));
	Text.ReplaceInline(TEXT("{OldEra}"), *EraName(FMath::RoundToInt(Entry.Amount)));
	Text.ReplaceInline(TEXT("{Killer}"), Entry.OtherName.IsEmpty() ? TEXT("") : *XWText::Fmt(TEXT("Chronicle.Killer"), TEXT("Killer"), FText::FromString(Entry.OtherName)));
	return Text;
}

void DescribeParts(const FChronicleEntry& Entry, bool bPlain, TArray<FPart>& Out)
{
	Out.Reset();
	const FString Plain = TextKey(Entry.Kind) + TEXT(".Plain");
	const FString ByCount = CountKey(Entry.Kind, Entry.Count);
	const FString Base = TextKey(Entry.Kind);
	const FString ByAgent = Base + TEXT(".Agent");   // 机构经手的
	// 经手的那一句先；按个数的专句（.0 一件也没有之类）本来就不带数，再用它；再找去数的句子；再用原句
	FString Text = !Entry.AgentName.IsEmpty() && XWText::Has(*ByAgent) ? XWText::Str(*ByAgent) : XWText::Has(*ByCount) ? XWText::Str(*ByCount) : bPlain && XWText::Has(*Plain) ? XWText::Str(*Plain) : XWText::Has(*Base) ? XWText::Str(*Base) : FString();
	if (Entry.Kind == EChronicleKind::EraChanged && !Entry.Person.IsSet() && XWText::Has(TEXT("ChronicleText.EraChanged.NoOne"))) { Text = XWText::Str(TEXT("ChronicleText.EraChanged.NoOne")); }   // 没记是谁的晋升（开发命令切时代）：不写空的「」的
	if (Text.IsEmpty()) { Text = XWText::Fmt(TEXT("Chronicle.Fallback"), TEXT("Kind"), FText::FromString(GetChronicleKindName(Entry.Kind))); }
	Text.ReplaceInline(TEXT("{Agent}"), *Entry.AgentName);
	// 除了三个能做链接的占位符，其余照 Describe 先填好
	auto RankName = [](int32 V) { return (V >= 0 && V < static_cast<int32>(ESequenceRank::Num)) ? FString(GetSequenceRankName(static_cast<ESequenceRank>(V))) : FString(); };
	auto EraName = [](int32 V) { return (V >= 0 && V < static_cast<int32>(EEra::Num)) ? FString(GetEraName(static_cast<EEra>(V))) : XWText::Fmt(TEXT("Chronicle.EraN"), TEXT("Index"), XWText::Int(V + 1)); };
	Text.ReplaceInline(TEXT("{Turn}"), *FString::FromInt(Entry.Turn));
	Text.ReplaceInline(TEXT("{Count}"), *FString::FromInt(Entry.Count));
	Text.ReplaceInline(TEXT("{Id}"), *DescribeId(Entry.Id));
	Text.ReplaceInline(TEXT("{Rank}"), *RankName(Entry.Count));
	Text.ReplaceInline(TEXT("{Era}"), *EraName(Entry.Count));
	Text.ReplaceInline(TEXT("{OldEra}"), *EraName(FMath::RoundToInt(Entry.Amount)));
	Text.ReplaceInline(TEXT("{Killer}"), Entry.OtherName.IsEmpty() ? TEXT("") : *XWText::Fmt(TEXT("Chronicle.Killer"), TEXT("Killer"), FText::FromString(Entry.OtherName)));
	static const TCHAR* Names[] = { TEXT("{Civ}"), TEXT("{Subject}"), TEXT("{Other}") };
	int32 From = 0;
	while (From < Text.Len())
	{
		int32 Best = INDEX_NONE, Which = 0;
		for (int32 i = 0; i < 3; ++i)
		{
			const int32 At = Text.Find(Names[i], ESearchCase::CaseSensitive, ESearchDir::FromStart, From);
			if (At != INDEX_NONE && (Best == INDEX_NONE || At < Best)) { Best = At; Which = i; }
		}
		if (Best == INDEX_NONE) { Out.Add({ Text.Mid(From), EPartSlot::None }); break; }
		if (Best > From) { Out.Add({ Text.Mid(From, Best - From), EPartSlot::None }); }
		const FString& Name = Which == 0 ? Entry.CivName : Which == 1 ? Entry.SubjectName : Entry.OtherName;
		if (!Name.IsEmpty()) { Out.Add({ Name, static_cast<EPartSlot>(Which + 1) }); }
		From = Best + FCString::Strlen(Names[Which]);
	}
}

bool IsWar(EChronicleKind Kind)
{
	return Kind == EChronicleKind::WarDeclared || Kind == EChronicleKind::PeaceMade || Kind == EChronicleKind::CityCaptured
		|| Kind == EChronicleKind::CityRazed || Kind == EChronicleKind::CityHeld || Kind == EChronicleKind::CivilizationFell
		|| Kind == EChronicleKind::GoalYielded;
}

const FKindInfo& GetKindInfo(EChronicleKind Kind)
{
	if (!KindsLoaded())
	{
		TArray<FString> Errors;
		LoadKinds(Errors);
		XWData::LogErrors(TEXT("ChronicleKinds"), Errors);
	}
	static const FKindInfo Default;
	return KindTable().IsValidIndex(static_cast<int32>(Kind)) ? KindTable()[static_cast<int32>(Kind)] : Default;
}

int32 GetImportance(const FChronicleEntry& Entry)
{
	const FKindInfo& Info = GetKindInfo(Entry.Kind);
	if (Entry.Kind == EChronicleKind::Promoted && Info.Threshold != INDEX_NONE && Entry.Count >= Info.Threshold) { return 3; }
	return Info.Importance;
}

FCivilizationHandle FindPlayerCiv(const FXWWorld& World)
{
	TArray<FCivilizationHandle> Civs;
	World.GetEntities().GetAllCivilizations(Civs);
	for (FCivilizationHandle H : Civs)   // 注册表序：确定
	{
		const FCivilization* Civ = World.GetEntities().FindCivilization(H);
		const FGod* God = Civ ? World.GetGods().Find(Civ->PrimaryGod) : nullptr;
		if (God && God->bIsPlayerGod) { return H; }
	}
	return FCivilizationHandle();
}

bool IsVisibleTo(const FChronicleEntry& Entry, FCivilizationHandle Viewer)
{
	if (!Viewer.IsSet() || GetKindInfo(Entry.Kind).bWorldWide) { return true; }
	return Entry.Civ == Viewer || Entry.OtherCiv == Viewer;
}

void GetUrgentFor(const FXWWorld& World, FCivilizationHandle Civ, int32 Turn, TArray<FUrgentEvent>& Out)
{
	Out.Reset();
	static const TCHAR* Order[] = { TEXT("CityLost"), TEXT("OuterLanded"), TEXT("WarOnUs"), TEXT("CityTurned"), TEXT("Barrier"), TEXT("UltimateOnUs"), TEXT("Backlash"), TEXT("Unsealed"), TEXT("QuasiGod") };
	auto CardOf = [Civ](const FChronicleEntry& E) -> FName
	{
		switch (E.Kind)
		{
		case EChronicleKind::CityCaptured: case EChronicleKind::CityRazed: return E.OtherCiv == Civ ? FName(TEXT("CityLost")) : NAME_None;
		case EChronicleKind::OuterLanded: case EChronicleKind::OldOneDescended: return FName(TEXT("OuterLanded"));
		case EChronicleKind::WarDeclared: return E.OtherCiv == Civ ? FName(TEXT("WarOnUs")) : NAME_None;
		case EChronicleKind::CityDefected: return E.OtherCiv == Civ ? FName(TEXT("CityTurned")) : NAME_None;
		case EChronicleKind::CityDisbanded: return E.Civ == Civ ? FName(TEXT("CityTurned")) : NAME_None;
		case EChronicleKind::BarrierLifted: return FName(TEXT("Barrier"));
		case EChronicleKind::UltimateCast: return E.Civ != Civ ? FName(TEXT("UltimateOnUs")) : NAME_None;
		case EChronicleKind::OracleBacklash: return E.Count > 0 ? FName(TEXT("Backlash")) : NAME_None;
		case EChronicleKind::Unsealed: return FName(TEXT("Unsealed"));
		case EChronicleKind::Promoted: return E.Count == static_cast<int32>(ESequenceRank::QuasiGod) ? FName(TEXT("QuasiGod")) : NAME_None;
		case EChronicleKind::NotableDied: return E.Count >= static_cast<int32>(ESequenceRank::Angel) ? FName(TEXT("QuasiGod")) : NAME_None;
		default: return NAME_None;
		}
	};
	for (const FChronicleEntry& E : World.GetChronicle().GetEntries())
	{
		if (E.Turn != Turn || !IsVisibleTo(E, Civ)) { continue; }
		const FName Card = CardOf(E);
		if (!Card.IsNone()) { FUrgentEvent U; U.Card = Card; U.Entry = &E; Out.Add(U); }
	}
	auto Rank = [](FName Card) { for (int32 I = 0; I < UE_ARRAY_COUNT(Order); ++I) { if (Card == Order[I]) { return I; } } return 99; };
	Out.StableSort([&Rank](const FUrgentEvent& A, const FUrgentEvent& B) { return Rank(A.Card) < Rank(B.Card); });
}

bool ShouldNotice(const FChronicleEntry& Entry)
{
	return GetKindInfo(Entry.Kind).bNotice || (Entry.Kind == EChronicleKind::Promoted && GetImportance(Entry) >= 3);
}

void NotePersonDied(FXWWorld& World, FPersonHandle Handle, FPersonHandle Slayer)
{
	const FPerson* P = World.GetEntities().FindPerson(Handle);
	if (!P || P->IsMonster() || !P->Civilization.IsSet()) { return; }
	const bool bKing = XWGovernor::GetMonarch(World, P->Civilization) == Handle;
	bool bGovernor = false;
	TArray<FCityHandle> Cities;
	World.GetCities().GetCitiesOf(P->Civilization, Cities);
	for (FCityHandle C : Cities)
	{
		const FCity* City = World.GetCities().Find(C);
		if (City && XWNetwork::HasLabel(World, FNetNode::Of(Handle), TEXT("Governs"), FNetNode::Of(C))) { bGovernor = true; }   // 职守「城主」：直接读关系网络，编年史不调王与城主
	}
	if (!bKing && !bGovernor && P->Rank < ESequenceRank::Believer) { return; }   // 重要人物：王、城主、初阶及以上
	FChronicleEntry Entry;
	Entry.Kind = EChronicleKind::NotableDied;
	Entry.Person = Handle;
	Entry.Civ = P->Civilization;
	Entry.SubjectName = PersonName(World, Handle);   // 重名加括号
	Entry.Count = static_cast<int32>(P->Rank);
	Entry.Id = bKing ? FName(TEXT("King")) : (bGovernor ? FName(TEXT("Governor")) : NAME_None);   // 显示名在文字表 Chronicle.Id.<Id>
	Entry.Tile = P->IsOnMap() ? P->TileIndex : INDEX_NONE;
	if (const FPerson* S = Slayer.IsSet() ? World.GetEntities().FindPerson(Slayer) : nullptr) { Entry.OtherName = PersonName(World, Slayer); }
	Note(World, MoveTemp(Entry));
}

void Note(FXWWorld& World, FChronicleEntry&& Entry, bool bToEvents)
{
	Entry.Turn = World.GetCurrentTurn();
	if (Entry.CivName.IsEmpty() && Entry.Civ.IsSet())   // 文明名快照（C3）
	{
		if (const FCivilization* Civ = World.GetEntities().FindCivilization(Entry.Civ)) { Entry.CivName = Civ->Name; }
	}

	// --- **名字当场快照** ---
	//
	//   调用方可以只给句柄，由这里补名字 ——
	//      因为过了这一刻，那个实体就可能不存在了。
	if (Entry.SubjectName.IsEmpty())
	{
		if (Entry.God.IsSet())
		{
			if (const FGod* God = World.GetGods().Find(Entry.God))
			{
				Entry.SubjectName = God->Name;
			}
		}
		else if (Entry.City.IsSet())
		{
			if (const FCity* City = World.GetCities().Find(Entry.City))
			{
				Entry.SubjectName = City->Name;
			}
		}
		else if (Entry.Person.IsSet())
		{
			if (World.GetEntities().FindPerson(Entry.Person)) { Entry.SubjectName = PersonName(World, Entry.Person); }
		}
		else if (Entry.Civ.IsSet())
		{
			if (const FCivilization* Civ = World.GetEntities().FindCivilization(Entry.Civ))
			{
				Entry.SubjectName = Civ->Name;
			}
		}
	}

	// 调用方自己填了这个人的原名的，换成显示名（重名加括号；布告、编年史都读这里的快照）
	if (Entry.Person.IsSet() && !Entry.God.IsSet())
	{
		if (const FPerson* Person = World.GetEntities().FindPerson(Entry.Person); Person && Entry.SubjectName == Person->Name)
		{
			Entry.SubjectName = PersonName(World, Entry.Person);
		}
	}

	if (Entry.OtherName.IsEmpty() && Entry.OtherCiv.IsSet())
	{
		if (const FCivilization* Other =
			World.GetEntities().FindCivilization(Entry.OtherCiv))
		{
			Entry.OtherName = Other->Name;
		}
	}

	if (bToEvents)
	{
		FWorldEvent E;   // 最近发生的事（AI b5）：大事转一份
		E.Kind = EWorldEventKind::Chronicle;
		E.ChronicleKind = static_cast<uint8>(Entry.Kind);
		E.Civ = Entry.Civ;
		E.OtherCiv = Entry.OtherCiv;
		E.Person = Entry.Person;
		E.City = Entry.City;
		E.God = Entry.God;
		E.SubjectName = Entry.SubjectName;
		E.OtherName = Entry.OtherName;
		E.Amount = Entry.Amount;
		E.Count = Entry.Count;
		E.Id = Entry.Id;   // 神谕的模板、神迹……（剧情条件 `World.TriggerId`）
		XWEvents::Note(World, MoveTemp(E));
	}
	World.GetChronicle().Record(MoveTemp(Entry));
}

bool IsNotable(const FXWWorld& World, FPersonHandle Handle)
{
	const FPerson* P = World.GetEntities().FindPerson(Handle);
	if (!P || P->IsMonster() || !P->Civilization.IsSet()) { return false; }
	if (P->Rank >= ESequenceRank::Believer || XWGovernor::GetMonarch(World, P->Civilization) == Handle) { return true; }
	const FRelationBook* Book = XWNetwork::FindBook(World, FNetNode::Of(Handle));
	return Book && Book->Ties.ContainsByPredicate([](const FRelationTie& T) { return T.HasLabel(TEXT("Governs")); });   // 城主（职守，5a）
}

namespace
{
	/** 人的大事：两个人里有一个重要就记，主角取重要的那一个 */
	void NotePair(FXWWorld& World, EChronicleKind Kind, FPersonHandle A, FPersonHandle B, int32 Count = 0)
	{
		const bool bA = IsNotable(World, A);
		if (!bA && !IsNotable(World, B)) { return; }
		const FPersonHandle Main = bA ? A : B;
		const FPersonHandle Other = bA ? B : A;
		const FPerson* P = World.GetEntities().FindPerson(Main);
		FChronicleEntry Entry;
		Entry.Kind = Kind;
		Entry.Person = Main;
		Entry.Civ = P->Civilization;
		Entry.Count = Count;
		if (World.GetEntities().FindPerson(Other)) { Entry.OtherName = PersonName(World, Other); }
		Note(World, MoveTemp(Entry));
	}

	void NoteOne(FXWWorld& World, EChronicleKind Kind, FPersonHandle Who, int32 Count = 0)
	{
		const FPerson* P = World.GetEntities().FindPerson(Who);
		if (!P || P->IsMonster()) { return; }
		FChronicleEntry Entry;
		Entry.Kind = Kind;
		Entry.Person = Who;
		Entry.Civ = P->Civilization;
		Entry.Count = Count;
		Note(World, MoveTemp(Entry));
	}

	/** 族长更替：新族长是主角，前一位写对方名（前一位可能已经死了，名字照记） */
	void NoteHeadChanged(FXWWorld& World, FPersonHandle Heir, FPersonHandle Former)
	{
		const FPerson* P = World.GetEntities().FindPerson(Heir);
		if (!P || P->IsMonster()) { return; }
		FChronicleEntry Entry;
		Entry.Kind = EChronicleKind::FamilyHeadChanged;
		Entry.Person = Heir;
		Entry.Civ = P->Civilization;
		Entry.OtherName = PersonName(World, Former);
		Note(World, MoveTemp(Entry));
	}

	/** 编年史自己听的几件人的大事：写它们的系统不回头调编年史 */
	void OnChronicleEvent(FXWWorld& World, const FWorldEvent& Event)
	{
		switch (Event.Kind)
		{
		case EWorldEventKind::Married:   NotePair(World, EChronicleKind::Married, Event.Person, Event.Other, Event.Count); break;
		case EWorldEventKind::Divorced:  NotePair(World, EChronicleKind::Divorced, Event.Person, Event.Other); break;
		case EWorldEventKind::SwornOath: NotePair(World, EChronicleKind::SwornOath, Event.Person, Event.Other); break;
		case EWorldEventKind::FamilyFounded:     NoteOne(World, EChronicleKind::FamilyFounded, Event.Person); break;
		case EWorldEventKind::FamilyHeadChanged: NoteHeadChanged(World, Event.Person, Event.Other); break;
		case EWorldEventKind::EdictDone:
			if (Event.Id == TEXT("Favor")) { NoteOne(World, EChronicleKind::Favorite, Event.Person); }
			else if (Event.Id == TEXT("Scandal") && Event.Count == 1) { NoteOne(World, EChronicleKind::Scandal, Event.Person); }   // 只记揭发的；压下的没人知道
			break;
		default: break;
		}
	}

	/** 出生：父母有一位是重要人物才记 */
	void OnChronicleSignal(FXWWorld& World, const FString& Signal, FPersonHandle Subject)
	{
		if (Signal != TEXT("Born")) { return; }
		const FRelationBook* Book = XWNetwork::FindBook(World, FNetNode::Of(Subject));
		if (!Book) { return; }
		for (const FRelationTie& Tie : Book->Ties)
		{
			const FPersonHandle Parent = Tie.Target.AsPerson();
			if (!(Tie.HasLabel(TEXT("Father")) || Tie.HasLabel(TEXT("Mother"))) || !IsNotable(World, Parent)) { continue; }
			const FPerson* Kid = World.GetEntities().FindPerson(Subject);
			if (!Kid) { return; }
			FChronicleEntry Entry;
			Entry.Kind = EChronicleKind::Born;
			Entry.Person = Subject;
			Entry.Civ = Kid->Civilization;
			Entry.OtherName = PersonName(World, Parent);
			Note(World, MoveTemp(Entry));
			return;
		}
	}

	/** 献人：被献上死的（死因 Sacrifice、SacrificeWilling 心甘情愿被献上），对方名是主持的人 */
	void OnChronicleDeath(FXWWorld& World, FPersonHandle Dead, FPersonHandle Slayer, FName Cause)
	{
		const FPerson* P = World.GetEntities().FindPerson(Dead);
		if ((Cause != TEXT("Sacrifice") && Cause != TEXT("SacrificeWilling")) || !P || P->IsMonster()) { return; }
		FChronicleEntry Entry;
		Entry.Kind = EChronicleKind::Offered;
		Entry.Person = Dead;
		Entry.Civ = P->Civilization;
		if (World.GetEntities().FindPerson(Slayer)) { Entry.OtherName = PersonName(World, Slayer); }
		Note(World, MoveTemp(Entry));
	}

	FXWEventListenerRegistrar GChronicleListener(&OnChronicleEvent, &OnChronicleSignal, &OnChronicleDeath);
}


} // namespace XWChronicle

// ---- 人物面板的只读口（只读，不改规则） ----

namespace XWChronicle
{
	void GetAbout(const FXWWorld& World, FPersonHandle Person, FCivilizationHandle Viewer, TArray<const FChronicleEntry*>& Out)
	{
		Out.Reset();
		if (!Person.IsSet()) { return; }
		for (const FChronicleEntry& E : World.GetChronicle().GetEntries())
		{
			if (E.Person == Person && (!Viewer.IsSet() || IsVisibleTo(E, Viewer))) { Out.Add(&E); }
		}
	}
}
