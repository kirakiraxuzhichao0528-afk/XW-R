// Copyright Epic Games, Inc. All Rights Reserved.

#include "World/Chronicle.h"
#include "World/WorldEvents.h"

#include "Core/XWData.h"
#include "Core/XWText.h"
#include "Entity/CityRegistry.h"
#include "Entity/SequenceTable.h"
#include "Dom/JsonObject.h"
#include "Progress/EraTypes.h"
#include "World/Diplomacy.h"
#include "Entity/CivilizationTypes.h"
#include "Entity/EntityRegistry.h"
#include "Entity/GodRegistry.h"
#include "Entity/PersonTypes.h"
#include "World/XWWorld.h"

const TCHAR* GetChronicleKindName(EChronicleKind Kind)
{
	switch (Kind)
	{
	case EChronicleKind::CityFounded:      return XWText::Ptr(TEXT("Enum.EChronicleKind.CityFounded"));
	case EChronicleKind::CityCaptured:     return XWText::Ptr(TEXT("Enum.EChronicleKind.CityCaptured"));
	case EChronicleKind::CityRazed:        return XWText::Ptr(TEXT("Enum.EChronicleKind.CityRazed"));
	case EChronicleKind::CivilizationFell: return XWText::Ptr(TEXT("Enum.EChronicleKind.CivilizationFell"));
	case EChronicleKind::WarDeclared:      return XWText::Ptr(TEXT("Enum.EChronicleKind.WarDeclared"));
	case EChronicleKind::PeaceMade:        return XWText::Ptr(TEXT("Enum.EChronicleKind.PeaceMade"));
	case EChronicleKind::KingChanged:      return XWText::Ptr(TEXT("Enum.EChronicleKind.KingChanged"));
	case EChronicleKind::DirectionChanged: return XWText::Ptr(TEXT("Enum.EChronicleKind.DirectionChanged"));
	case EChronicleKind::EraChanged:       return XWText::Ptr(TEXT("Enum.EChronicleKind.EraChanged"));
	case EChronicleKind::NotableDied:      return XWText::Ptr(TEXT("Enum.EChronicleKind.NotableDied"));
	case EChronicleKind::Promoted:         return XWText::Ptr(TEXT("Enum.EChronicleKind.Promoted"));
	case EChronicleKind::LandmarkCleared:  return XWText::Ptr(TEXT("Enum.EChronicleKind.LandmarkCleared"));
	case EChronicleKind::WonderBuilt:      return XWText::Ptr(TEXT("Enum.EChronicleKind.WonderBuilt"));
	case EChronicleKind::BarrierLifted:    return XWText::Ptr(TEXT("Enum.EChronicleKind.BarrierLifted"));
	case EChronicleKind::ProtagonistReturned: return XWText::Ptr(TEXT("Enum.EChronicleKind.ProtagonistReturned"));
	case EChronicleKind::OracleDealt:         return XWText::Ptr(TEXT("Enum.EChronicleKind.OracleDealt"));
	case EChronicleKind::OracleFulfilled:     return XWText::Ptr(TEXT("Enum.EChronicleKind.OracleFulfilled"));
	case EChronicleKind::OracleExpired:       return XWText::Ptr(TEXT("Enum.EChronicleKind.OracleExpired"));
	case EChronicleKind::OracleBacklash:      return XWText::Ptr(TEXT("Enum.EChronicleKind.OracleBacklash"));
	case EChronicleKind::Preached:            return XWText::Ptr(TEXT("Enum.EChronicleKind.Preached"));
	default:                               return TEXT("?");
	}
}

/** 英文 Id（日语版 T-1a）：数据表、JSON 里认这个；显示名用 GetChronicleKindName */
const TCHAR* GetChronicleKindId(EChronicleKind Value)
{
	switch (Value)
	{
	case EChronicleKind::CityFounded: return TEXT("CityFounded");
	case EChronicleKind::CityCaptured: return TEXT("CityCaptured");
	case EChronicleKind::CityRazed: return TEXT("CityRazed");
	case EChronicleKind::CivilizationFell: return TEXT("CivilizationFell");
	case EChronicleKind::WarDeclared: return TEXT("WarDeclared");
	case EChronicleKind::PeaceMade: return TEXT("PeaceMade");
	case EChronicleKind::KingChanged: return TEXT("KingChanged");
	case EChronicleKind::DirectionChanged: return TEXT("DirectionChanged");
	case EChronicleKind::EraChanged: return TEXT("EraChanged");
	case EChronicleKind::NotableDied: return TEXT("NotableDied");
	case EChronicleKind::Promoted: return TEXT("Promoted");
	case EChronicleKind::LandmarkCleared: return TEXT("LandmarkCleared");
	case EChronicleKind::WonderBuilt: return TEXT("WonderBuilt");
	case EChronicleKind::BarrierLifted: return TEXT("BarrierLifted");
	case EChronicleKind::ProtagonistReturned: return TEXT("ProtagonistReturned");
	case EChronicleKind::OracleDealt: return TEXT("OracleDealt");
	case EChronicleKind::OracleFulfilled: return TEXT("OracleFulfilled");
	case EChronicleKind::OracleExpired: return TEXT("OracleExpired");
	case EChronicleKind::OracleBacklash: return TEXT("OracleBacklash");
	case EChronicleKind::Preached: return TEXT("Preached");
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

namespace XWChronicle
{

namespace
{
	// ---- 种类表（ChronicleKinds.csv，C1） ----

	const TCHAR* KindFile = TEXT("ChronicleKinds.csv");

	TArray<FKindInfo>& KindTable() { static TArray<FKindInfo> Table; return Table; }
	bool& KindsLoaded() { static bool b = false; return b; }

	bool ParseYesNo(const FXWCsvTable& T, int32 Row, int32 Col, const TCHAR* Column, bool& Out, TArray<FString>& OutErrors)
	{
		const FString V = T.Get(Row, Col).TrimStartAndEnd();
		if (V == TEXT("Yes")) { Out = true; return true; }
		if (V == TEXT("No")) { Out = false; return true; }
		OutErrors.Add(T.Where(Row, Column) + TEXT(" must be Yes / No: ") + V);
		return false;
	}

	void LoadKinds(TArray<FString>& OutErrors)
	{
		static const TArray<FString> Required = { TEXT("Kind"), TEXT("Group"), TEXT("Importance"), TEXT("Audience"), TEXT("Notice"), TEXT("Digest"), TEXT("Threshold") };
		static const TArray<FString> Groups = { TEXT("Civ"), TEXT("Person"), TEXT("World"), TEXT("God") };
		TArray<FKindInfo> Out;
		Out.SetNum((int32)EChronicleKind::Num);
		TArray<bool> Seen;
		Seen.Init(false, (int32)EChronicleKind::Num);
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
			if (Seen[(int32)Kind]) { OutErrors.Add(T.Where(Row, TEXT("Kind")) + TEXT(" duplicate: ") + GetChronicleKindName(Kind)); continue; }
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
				Info.Threshold = (int32)Rank;
			}
			Out[(int32)Kind] = Info;
			Seen[(int32)Kind] = true;
		}
		for (int32 K = 0; K < (int32)EChronicleKind::Num; ++K)
		{
			if (!Seen[K]) { OutErrors.Add(FString::Printf(TEXT("%s missing kind \"%s\""), KindFile, GetChronicleKindName((EChronicleKind)K))); }
		}
		KindTable() = MoveTemp(Out);
		KindsLoaded() = true;
	}

	FXWDataTableRegistrar GKindTable(TEXT("ChronicleKinds"), [](TArray<FString>& OutErrors) { LoadKinds(OutErrors); });
}

namespace
{
	// ---- 文本表（Content/XW/Text/Chronicle.json，C3） ----

	const TCHAR* TextFile = TEXT("../Text/Chronicle.json");   // 相对 Content/XW/Data

	/** 一类的句子：Text；ByCount 非空时按 Count 取（取不到用 Text） */
	struct FKindText
	{
		FString Text;
		TMap<int32, FString> ByCount;
	};

	TArray<FKindText>& TextTable() { static TArray<FKindText> Table; return Table; }
	bool& TextLoaded() { static bool b = false; return b; }

	void LoadText(TArray<FString>& OutErrors)
	{
		TArray<FKindText> Out;
		Out.SetNum((int32)EChronicleKind::Num);
		TextTable() = Out;
		TextLoaded() = true;
		TSharedPtr<FJsonObject> Root;
		if (!XWData::LoadJson(TextFile, Root, OutErrors)) { return; }
		TArray<bool> Seen;
		Seen.Init(false, (int32)EChronicleKind::Num);
		for (const TPair<FString, TSharedPtr<FJsonValue>>& Field : Root->Values)
		{
			if (Field.Key.StartsWith(TEXT("_"))) { continue; }   // 说明
			EChronicleKind Kind;
			if (!XWData::FindEnumByName(Field.Key, &GetChronicleKindId, Kind)) { OutErrors.Add(FString::Printf(TEXT("Chronicle.json unknown kind: %s"), *Field.Key)); continue; }
			FKindText& T = Out[(int32)Kind];
			Seen[(int32)Kind] = true;
			FString Text;
			const TSharedPtr<FJsonObject>* Obj = nullptr;
			if (Field.Value->TryGetString(Text)) { T.Text = Text; }
			else if (Field.Value->TryGetObject(Obj))
			{
				for (const TPair<FString, TSharedPtr<FJsonValue>>& V : (*Obj)->Values)
				{
					FString Line;
					if (!V.Value->TryGetString(Line)) { OutErrors.Add(FString::Printf(TEXT("Chronicle.json %s: \"%s\" is not a string"), *Field.Key, *V.Key)); continue; }
					if (V.Key == TEXT("Text")) { T.Text = Line; }
					else if (V.Key.IsNumeric()) { T.ByCount.Add(FCString::Atoi(*V.Key), Line); }
					else { OutErrors.Add(FString::Printf(TEXT("Chronicle.json %s: keys must be numbers (by Count) or Text: %s"), *Field.Key, *V.Key)); }
				}
			}
			else { OutErrors.Add(FString::Printf(TEXT("Chronicle.json %s must be a string or an object"), *Field.Key)); }
		}
		for (int32 K = 0; K < (int32)EChronicleKind::Num; ++K)
		{
			if (!Seen[K]) { OutErrors.Add(FString::Printf(TEXT("Chronicle.json missing kind %s"), GetChronicleKindName((EChronicleKind)K))); }
		}
		TextTable() = MoveTemp(Out);
	}

	FXWDataTableRegistrar GTextTable(TEXT("ChronicleText"), [](TArray<FString>& OutErrors) { LoadText(OutErrors); });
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
	if (!TextLoaded())
	{
		TArray<FString> Errors;
		LoadText(Errors);
		XWData::LogErrors(TEXT("ChronicleText"), Errors);
	}
	FString Text;
	if (TextTable().IsValidIndex((int32)Entry.Kind))
	{
		const FKindText& T = TextTable()[(int32)Entry.Kind];
		const FString* ByCount = T.ByCount.Find(Entry.Count);
		Text = ByCount ? *ByCount : T.Text;
	}
	if (Text.IsEmpty()) { Text = XWText::Fmt(TEXT("Chronicle.Fallback"), TEXT("Kind"), FText::FromString(GetChronicleKindName(Entry.Kind))); }
	// 记录里的 Id 是英文（日语版 T-1d），显示名查文字表 `Chronicle.Id.<Id>`；`<原因>.Kept` = 原因 + 「进度保留」；表里没有的照原样
	auto DescribeId = [](FName Id) { return XWChronicle::DescribeId(Id); };
	auto RankName = [](int32 V) { return (V >= 0 && V < (int32)ESequenceRank::Num) ? FString(GetSequenceRankName((ESequenceRank)V)) : FString(); };
	auto EraName = [](int32 V) { return (V >= 0 && V < (int32)EEra::Num) ? FString(GetEraName((EEra)V)) : XWText::Fmt(TEXT("Chronicle.EraN"), TEXT("Index"), XWText::Int(V + 1)); };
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

const FKindInfo& GetKindInfo(EChronicleKind Kind)
{
	if (!KindsLoaded())
	{
		TArray<FString> Errors;
		LoadKinds(Errors);
		XWData::LogErrors(TEXT("ChronicleKinds"), Errors);
	}
	static const FKindInfo Default;
	return KindTable().IsValidIndex((int32)Kind) ? KindTable()[(int32)Kind] : Default;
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

bool ShouldNotice(const FChronicleEntry& Entry)
{
	return GetKindInfo(Entry.Kind).bNotice || (Entry.Kind == EChronicleKind::Promoted && GetImportance(Entry) >= 3);
}

void NotePersonDied(FXWWorld& World, FPersonHandle Handle, FPersonHandle Slayer)
{
	const FPerson* P = World.GetEntities().FindPerson(Handle);
	if (!P || P->IsMonster() || !P->Civilization.IsSet()) { return; }
	const bool bKing = XWDiplomacy::GetKing(World, P->Civilization) == Handle;
	bool bGovernor = false;
	TArray<FCityHandle> Cities;
	World.GetCities().GetCitiesOf(P->Civilization, Cities);
	for (FCityHandle C : Cities)
	{
		const FCity* City = World.GetCities().Find(C);
		if (City && City->Governor == Handle) { bGovernor = true; }
	}
	if (!bKing && !bGovernor && P->Rank < ESequenceRank::LowExtraordinary) { return; }   // 重要人物：王、城主、初阶及以上（用户 2026-10-06 定甲）
	FChronicleEntry Entry;
	Entry.Kind = EChronicleKind::NotableDied;
	Entry.Person = Handle;
	Entry.Civ = P->Civilization;
	Entry.SubjectName = P->Name;
	Entry.Count = (int32)P->Rank;
	Entry.Id = bKing ? FName(TEXT("King")) : (bGovernor ? FName(TEXT("Governor")) : NAME_None);   // 显示名在文字表 Chronicle.Id.<Id>
	Entry.Tile = P->IsOnMap() ? P->TileIndex : INDEX_NONE;
	if (const FPerson* S = Slayer.IsSet() ? World.GetEntities().FindPerson(Slayer) : nullptr) { Entry.OtherName = S->Name; }
	Note(World, MoveTemp(Entry));
}

void Note(FXWWorld& World, FChronicleEntry&& Entry, bool bToEvents)
{
	Entry.Turn = World.GetCurrentTurn();
	if (Entry.CivName.IsEmpty() && Entry.Civ.IsSet())   // 文明名快照（C3）
	{
		if (const FCivilization* Civ = World.GetEntities().FindCivilization(Entry.Civ)) { Entry.CivName = Civ->Name; }
	}

	// --- ⚠️⚠️ **名字当场快照** ---
	//
	//   ⭐ 调用方可以只给句柄，⚠️ 由这里补名字 ——
	//      ⭐⭐ 因为过了这一刻，那个实体就可能不存在了。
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
			if (const FPerson* Person = World.GetEntities().FindPerson(Entry.Person))
			{
				Entry.SubjectName = Person->Name;
			}
		}
		else if (Entry.Civ.IsSet())
		{
			if (const FCivilization* Civ = World.GetEntities().FindCivilization(Entry.Civ))
			{
				Entry.SubjectName = Civ->Name;
			}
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
		E.ChronicleKind = (uint8)Entry.Kind;
		E.Civ = Entry.Civ;
		E.OtherCiv = Entry.OtherCiv;
		E.Person = Entry.Person;
		E.City = Entry.City;
		E.God = Entry.God;
		E.SubjectName = Entry.SubjectName;
		E.OtherName = Entry.OtherName;
		E.Amount = Entry.Amount;
		E.Count = Entry.Count;
		XWEvents::Note(World, MoveTemp(E));
	}
	World.GetChronicle().Record(MoveTemp(Entry));
}


} // namespace XWChronicle
