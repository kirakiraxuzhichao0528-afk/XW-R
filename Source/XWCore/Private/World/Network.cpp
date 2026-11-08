// Copyright Epic Games, Inc. All Rights Reserved.

#include "World/Network.h"
#include "Core/XWDiag.h"

#include "Core/XWArchive.h"
#include "Core/XWData.h"
#include "Core/XWParams.h"
#include "Core/XWText.h"
#include "Entity/Personality.h"
#include "Entity/GodRegistry.h"
#include "Entity/CityRegistry.h"
#include "World/Interests.h"
#include "World/XWWorld.h"

namespace
{
	const TCHAR* NetModuleIds[(int32)ERelationModule::Num] = { TEXT("Emotion"), TEXT("Bond"), TEXT("Stance"), TEXT("Mood"), TEXT("Nation"), TEXT("Kin"), TEXT("Marriage"), TEXT("Organization"), TEXT("Divine"), TEXT("Interest"), TEXT("Asset"), TEXT("Office"), TEXT("Aim") };
	const TCHAR* NetNodeKindIds[(int32)ENetNodeKind::Num] = { TEXT("None"), TEXT("Person"), TEXT("Civilization"), TEXT("God"), TEXT("Self"), TEXT("Organization"), TEXT("Interest"), TEXT("City") };

	TArray<FRelationKindDef>& NetKinds() { static TArray<FRelationKindDef> T; return T; }
	bool& NetKindsLoaded() { static bool b = false; return b; }
	TArray<FRelationCounterDef>& NetCounters() { static TArray<FRelationCounterDef> T; return T; }
	bool& NetCountersLoaded() { static bool b = false; return b; }

	/** 读 `RelationCounters.csv`（第一版落地 L1d）。名字在文字表 `RelationCounters.<Id>.Name` */
	void LoadRelationCounters(TArray<FString>& OutErrors)
	{
		static const TArray<FString> Required = { TEXT("Id"), TEXT("Subject"), TEXT("Target") };
		FXWCsvTable T;
		TArray<FRelationCounterDef> Out;
		if (XWData::LoadCsv(TEXT("RelationCounters.csv"), Required, T, OutErrors))
		{
			for (int32 Row = 0; Row < T.Rows.Num(); ++Row)
			{
				FRelationCounterDef Def;
				Def.Id = XWData::ParseIdCell(T, Row, TEXT("Id"));
				if (Def.Id.IsNone() || Out.ContainsByPredicate([&Def](const FRelationCounterDef& X) { return X.Id == Def.Id; })) { OutErrors.Add(FString::Printf(TEXT("%s empty or duplicate \"%s\""), *T.Where(Row, TEXT("Id")), *Def.Id.ToString())); continue; }
				if (!XWData::ParseEnumCell(T, Row, TEXT("Subject"), &XWNetwork::GetNodeKindId, Def.Subject, OutErrors)) { continue; }
				if (!XWData::ParseEnumCell(T, Row, TEXT("Target"), &XWNetwork::GetNodeKindId, Def.Target, OutErrors)) { continue; }
				Def.Name = XWData::Text(TEXT("RelationCounters"), Def.Id.ToString(), TEXT("Name"), &OutErrors);
				Out.Add(MoveTemp(Def));
			}
		}
		NetCounters() = MoveTemp(Out);
		NetCountersLoaded() = true;
	}

	FXWDataTableRegistrar GRelationCounters(TEXT("RelationCounters"), [](TArray<FString>& OutErrors) { LoadRelationCounters(OutErrors); });
	FXWTextRefreshRegistrar GRelationCounterText([]() { for (FRelationCounterDef& Def : NetCounters()) { Def.Name = XWData::Text(TEXT("RelationCounters"), Def.Id.ToString(), TEXT("Name")); } });

	/** 计数登记过、主体与对象的种类对得上；不对就记一条错（每种只记一次） */
	bool NetCounterOk(FNetNode Subject, FNetNode Target, FName Counter)
	{
		const FRelationCounterDef* Def = XWNetwork::FindCounter(Counter);
		if (Def && Def->Subject == Subject.Kind && Def->Target == Target.Kind) { return true; }
		static TSet<FName> Logged;
		if (!Logged.Contains(Counter)) { Logged.Add(Counter); UE_LOG(LogTemp, Warning, TEXT("[XWNetwork] counter %s is not in RelationCounters.csv or its subject / target kind does not match"), *Counter.ToString()); }
		return false;
	}

	/** 读 `RelationKinds.csv`（重做落地 1a）。名字在文字表 `RelationKinds.<Id>.Name` */
	void LoadRelationKinds(TArray<FString>& OutErrors)
	{
		static const TArray<FString> Required = { TEXT("Id"), TEXT("Module"), TEXT("Group"), TEXT("Label"), TEXT("Target"), TEXT("Exclusive"), TEXT("Symmetric"), TEXT("KeepOnDeath"), TEXT("DecayPerYear"), TEXT("DecaySlowedBy"), TEXT("Subject") };
		FXWCsvTable T;
		TArray<FRelationKindDef> Out;
		NetKindsLoaded() = true;
		if (!XWData::LoadCsv(TEXT("RelationKinds.csv"), Required, T, OutErrors)) { NetKinds().Reset(); return; }
		const int32 IdCol = T.FindColumn(TEXT("Id")), GroupCol = T.FindColumn(TEXT("Group")), LabelCol = T.FindColumn(TEXT("Label"));
		const int32 ExclusiveCol = T.FindColumn(TEXT("Exclusive")), SymmetricCol = T.FindColumn(TEXT("Symmetric")), KeepCol = T.FindColumn(TEXT("KeepOnDeath")), DecayCol = T.FindColumn(TEXT("DecayPerYear"));
		for (int32 Row = 0; Row < T.Rows.Num(); ++Row)
		{
			FRelationKindDef Def;
			const FString Id = T.Get(Row, IdCol).TrimStartAndEnd();
			if (Id.IsEmpty()) { OutErrors.Add(T.Where(Row) + TEXT(" needs Id")); continue; }
			Def.Id = FName(*Id);
			if (Out.ContainsByPredicate([&Def](const FRelationKindDef& X) { return X.Id == Def.Id; })) { OutErrors.Add(T.Where(Row) + TEXT(" duplicate Id: ") + Id); continue; }
			if (!XWData::ParseEnumCell(T, Row, TEXT("Module"), &XWNetwork::GetModuleId, Def.Module, OutErrors)) { continue; }
			if (!XWData::ParseEnumCell(T, Row, TEXT("Target"), &XWNetwork::GetNodeKindId, Def.Target, OutErrors)) { continue; }
			if (!XWData::ParseEnumCell(T, Row, TEXT("Subject"), &XWNetwork::GetNodeKindId, Def.Subject, OutErrors)) { continue; }
			Def.Group = FName(*T.Get(Row, GroupCol).TrimStartAndEnd());
			bool bOk = XWData::ParseBoolCell(T, Row, LabelCol, Def.bLabel, OutErrors);
			bOk &= XWData::ParseBoolCell(T, Row, ExclusiveCol, Def.bExclusive, OutErrors);
			bOk &= XWData::ParseBoolCell(T, Row, SymmetricCol, Def.bSymmetric, OutErrors);
			bOk &= XWData::ParseBoolCell(T, Row, KeepCol, Def.bKeepOnDeath, OutErrors);
			bOk &= XWData::ParseFloatOrZero(T, Row, DecayCol, Def.DecayPerYear, OutErrors);
			if (!bOk) { continue; }
			if (Def.DecayPerYear < 0.0f || Def.DecayPerYear > 100.0f) { OutErrors.Add(T.Where(Row, TEXT("DecayPerYear")) + TEXT(" must be a percent 0~100")); continue; }
			Def.DecayPerYear /= 100.0f;
			const FString SlowedBy = T.Get(Row, T.FindColumn(TEXT("DecaySlowedBy"))).TrimStartAndEnd();
			if (!SlowedBy.IsEmpty())
			{
				ETendency Trait = ETendency::Num;
				if (!XWData::FindEnumByName(SlowedBy, &GetTendencyId, Trait)) { OutErrors.Add(T.Where(Row, TEXT("DecaySlowedBy")) + TEXT(" unknown personality trait ") + SlowedBy); continue; }
				Def.DecaySlowedBy = (int8)Trait;
			}

			// 几条组合上的约束：身份只给人对人；心境的对象是自己、且是数值；对称只给人对人的身份
			const bool bPersonTarget = Def.Target == ENetNodeKind::Person;
			if (Def.Target == ENetNodeKind::None) { OutErrors.Add(T.Where(Row, TEXT("Target")) + TEXT(" must not be None")); continue; }
			if (Def.Module == ERelationModule::Bond && (!Def.bLabel || !bPersonTarget)) { OutErrors.Add(T.Where(Row) + TEXT(" Bond kinds are labels toward a Person")); continue; }
			// 身份只给人对人（Bond）；例外是立场里对文明的身份「国民」（重做落地 1e-2c-2）
			if (Def.bLabel && Def.Module != ERelationModule::Bond && Def.Module != ERelationModule::Nation && Def.Module != ERelationModule::Kin && Def.Module != ERelationModule::Marriage && Def.Module != ERelationModule::Organization && Def.Module != ERelationModule::Divine && Def.Module != ERelationModule::Asset && Def.Module != ERelationModule::Office && Def.Module != ERelationModule::Aim && !(Def.Module == ERelationModule::Stance && (Def.Target == ENetNodeKind::Civilization || Def.Target == ENetNodeKind::God || Def.Target == ENetNodeKind::City))) { OutErrors.Add(T.Where(Row, TEXT("Label")) + TEXT(" only Bond, Kin, Marriage, Nation kinds (and Stance kinds toward a Civilization) are labels")); continue; }
			// 组织关系（2d）：人对组织的标签
			if (Def.Module == ERelationModule::Organization && (!Def.bLabel || Def.Target != ENetNodeKind::Organization)) { OutErrors.Add(T.Where(Row) + TEXT(" Organization kinds are labels toward an Organization")); continue; }
			// 血缘、婚姻（2a）：人对人的标签
			if ((Def.Module == ERelationModule::Kin || Def.Module == ERelationModule::Marriage) && (!Def.bLabel || !bPersonTarget)) { OutErrors.Add(T.Where(Row) + TEXT(" Kin and Marriage kinds are labels toward a Person")); continue; }
			// 职守（5a）：人对城 / 文明的标签
			if (Def.Module == ERelationModule::Office && (!Def.bLabel || (Def.Target != ENetNodeKind::City && Def.Target != ENetNodeKind::Civilization))) { OutErrors.Add(T.Where(Row) + TEXT(" Office kinds are labels toward a City or a Civilization")); continue; }
			// 组织的资产（骨架-领地，5-0）：组织对城的标签
			if (Def.Module == ERelationModule::Asset && ((Def.Target != ENetNodeKind::City && Def.Target != ENetNodeKind::Civilization) || (!Def.bLabel && Def.Target != ENetNodeKind::Civilization))) { OutErrors.Add(T.Where(Row) + TEXT(" Asset kinds are labels toward a City or a Civilization (numbers only toward a Civilization)")); continue; }   // 文明：体制的组织隶属哪国（5b）；派系的不满是对文明的数值（L3d-5）
			// 国际关系（1g）：文明对文明
			if (Def.Module == ERelationModule::Nation && Def.Target != ENetNodeKind::Civilization) { OutErrors.Add(T.Where(Row, TEXT("Target")) + TEXT(" Nation kinds target a Civilization")); continue; }
			// 主体（3c-2a 写进数据）：国际关系是文明，神对人是神，兴趣是神或人，其余是人
			const ENetNodeKind WantSubject = Def.Module == ERelationModule::Nation ? ENetNodeKind::Civilization : Def.Module == ERelationModule::Divine ? ENetNodeKind::God
				: Def.Module == ERelationModule::Asset ? ENetNodeKind::Organization : ENetNodeKind::Person;
			if (Def.Module == ERelationModule::Interest ? (Def.Subject != ENetNodeKind::God && Def.Subject != ENetNodeKind::Person) : Def.Subject != WantSubject) { OutErrors.Add(T.Where(Row, TEXT("Subject")) + TEXT(" subject does not fit the module (Nation: Civilization; Divine: God; Interest: God or Person; Asset: Organization; others: Person)")); continue; }
			// 神对人（3c-2a）：对象是人；兴趣：对象是兴趣、是数值
			if (Def.Module == ERelationModule::Divine && !bPersonTarget && Def.Target != ENetNodeKind::Civilization) { OutErrors.Add(T.Where(Row, TEXT("Target")) + TEXT(" Divine kinds target a Person or a Civilization")); continue; }   // 神对国：神的不满（L1d）
			if (Def.Module == ERelationModule::Interest && (Def.bLabel || Def.Target != ENetNodeKind::Interest)) { OutErrors.Add(T.Where(Row) + TEXT(" Interest kinds are numbers toward an Interest")); continue; }
			if (Def.Module == ERelationModule::Mood && Def.Target != ENetNodeKind::Self) { OutErrors.Add(T.Where(Row, TEXT("Target")) + TEXT(" Mood kinds target Self")); continue; }
			if (Def.Target == ENetNodeKind::Self && Def.Module != ERelationModule::Mood && Def.Module != ERelationModule::Aim) { OutErrors.Add(T.Where(Row, TEXT("Target")) + TEXT(" only Mood and Aim kinds target Self")); continue; }   // 个人目标里对着自己的（往上爬、敛财……，L8c4）
			if (Def.bSymmetric && !(Def.bLabel && (bPersonTarget || Def.Module == ERelationModule::Nation))) { OutErrors.Add(T.Where(Row, TEXT("Symmetric")) + TEXT(" only labels between people or between civilizations can be symmetric")); continue; }   // 国与国：同盟（L1d）

			Def.Name = XWData::Text(TEXT("RelationKinds"), Id, TEXT("Name"), &OutErrors);
			Out.Add(MoveTemp(Def));
		}
		if (Out.Num() == 0) { OutErrors.Add(TEXT("RelationKinds.csv has no usable rows")); }
		NetKinds() = MoveTemp(Out);
	}

	FXWDataTableRegistrar GRelationKinds(TEXT("RelationKinds"), [](TArray<FString>& OutErrors) { LoadRelationKinds(OutErrors); });
	FXWTextRefreshRegistrar GRelationKindText([]()   // 切语言时重填名字
	{
		for (FRelationKindDef& Def : NetKinds()) { Def.Name = XWData::Text(TEXT("RelationKinds"), Def.Id.ToString(), TEXT("Name")); }
	});

	/** 活着的点现取名字；取不到返回 false */
	bool NetLiveName(const FXWWorld& World, FNetNode Node, FNetNodeName& Out)
	{
		switch (Node.Kind)
		{
		case ENetNodeKind::Person:
			if (const FPerson* P = World.GetEntities().FindPerson(Node.AsPerson()))
			{
				Out.Name = P->Name;
				const FCivilization* Civ = World.GetEntities().FindCivilization(P->Civilization);
				Out.CivName = Civ ? Civ->Name : FString();
				return true;
			}
			return false;
		case ENetNodeKind::Civilization:
			if (const FCivilization* Civ = World.GetEntities().FindCivilization(Node.AsCivilization())) { Out.Name = Civ->Name; return true; }
			return false;
		case ENetNodeKind::God:
			if (const FGod* God = World.GetGods().Find(Node.AsGod())) { Out.Name = God->Name; return true; }
			return false;
		case ENetNodeKind::Organization:
			if (World.Network.Organizations.IsValidIndex(Node.AsOrganization())) { Out.Name = World.Network.Organizations[Node.AsOrganization()].Name; return true; }
			return false;
		case ENetNodeKind::Interest:
			if (const FInterestDef* Def = XWInterests::Get(Node.AsInterest())) { Out.Name = Def->Name; return true; }
			return false;
		case ENetNodeKind::City:
			if (const FCity* City = World.GetCities().Find(Node.AsCity())) { Out.Name = City->Name; return true; }
			return false;
		default:
			return false;
		}
	}

	/** 写关系时顺手记下名字（人死、文明亡了以后照样显示得出） */
	void NetRememberName(FXWWorld& World, FNetNode Node)
	{
		FNetNodeName Name;
		if (NetLiveName(World, Node, Name)) { World.Network.Names.Add(Node, MoveTemp(Name)); }
	}

	/** 主体对对象的那一条；没有就开一条（有过交集） */
	FRelationTie& NetTouchTie(FXWWorld& World, FNetNode Subject, FNetNode Target, bool bQuiet = false)
	{
		const int32 Turn = World.GetCurrentTurn();
		FRelationBook& Book = World.Network.Books.FindOrAdd(Subject);
		FRelationTie* Tie = Book.FindTie(Target);
		if (!Tie)
		{
			Tie = &Book.Ties.AddDefaulted_GetRef();
			Tie->Target = Target;
			World.Network.Inbound.FindOrAdd(Target).Add(Subject);   // 反查（L8c1-1）
			Tie->FirstTurn = Turn;
			Tie->LastTurn = Turn;
		}
		if (!bQuiet) { Tie->LastTurn = Turn; }
		NetRememberName(World, Subject);
		NetRememberName(World, Target);
		return *Tie;
	}

	/** 记一笔来源（能并就并进最近一笔）；近期超过 N 笔，最旧的移进旧账 */
	void NetPushSource(FXWWorld& World, FNetNode Subject, FRelationTie& Tie, const FRelationSource& Source, int32 MergeTurns = -1)
	{
		if (MergeTurns >= 0)   // 往回找同一种、同一事由、同一人造成的那一笔（相处和淡忘每年交替，只看最后一笔就永远并不起来）
		{
			for (int32 I = Tie.Recent.Num() - 1; I >= 0; --I)
			{
				FRelationSource& Old = Tie.Recent[I];
				if (Old.Kind == Source.Kind && Old.Reason == Source.Reason && Old.By == Source.By)
				{
					if (Source.Turn - Old.Turn > MergeTurns) { break; }
					Old.Delta += Source.Delta;
					Old.Turn = Source.Turn;
					return;
				}
			}
		}
		Tie.Recent.Add(Source);
		const int32 Keep = FMath::Max(1, XWParams::Get<FNetworkParams>().RecentSources);
		while (Tie.Recent.Num() > Keep)
		{
			FArchivedRelationSource& Old = World.Network.Archive.FindOrAdd(Subject).AddDefaulted_GetRef();
			Old.Target = Tie.Target;
			Old.Source = Tie.Recent[0];
			Tie.Recent.RemoveAt(0);
			++Tie.ArchivedCount;
		}
	}

	/** 种类、主体、对象对不对得上；bLabel = 调用方要写的是身份 */
	const FRelationKindDef* NetCheckWrite(FNetNode Subject, FName Kind, FNetNode Target, bool bLabel, FString* OutWhy)
	{
		auto Fail = [OutWhy](const FString& Why) -> const FRelationKindDef* { if (OutWhy) { *OutWhy = Why; } return nullptr; };
		const FRelationKindDef* Def = XWNetwork::FindKind(Kind);
		if (!Def) { return Fail(FString::Printf(TEXT("unknown relation kind %s"), *Kind.ToString())); }
		const ENetNodeKind SubjectKind = Def->Subject;   // 主体写在种类表里（3c-2a）
		if (Subject.Kind != SubjectKind) { return Fail(FString::Printf(TEXT("the subject of %s must be a %s"), *Kind.ToString(), XWNetwork::GetNodeKindId(SubjectKind))); }
		if (Def->bLabel != bLabel) { return Fail(FString::Printf(TEXT("%s is a %s"), *Kind.ToString(), Def->bLabel ? TEXT("label (use SetLabel)") : TEXT("number (use Add / SetValue)"))); }
		if (Target.Kind != Def->Target) { return Fail(FString::Printf(TEXT("%s targets a %s, got a %s"), *Kind.ToString(), XWNetwork::GetNodeKindId(Def->Target), XWNetwork::GetNodeKindId(Target.Kind))); }
		if (Target == Subject) { return Fail(TEXT("no relation toward oneself (moods target Self)")); }
		return Def;
	}

	FRelationSource NetMakeSource(const FXWWorld& World, FName Kind, FName Reason, float Delta, FNetNode By)
	{
		FRelationSource S;
		S.Kind = Kind;
		S.Reason = Reason;
		S.Turn = World.GetCurrentTurn();
		S.SinceTurn = S.Turn;
		S.Delta = Delta;
		S.By = By;
		return S;
	}

	TArray<void (*)(FXWWorld&, const FNetChange&)>& NetChangeListeners() { static TArray<void (*)(FXWWorld&, const FNetChange&)> L; return L; }

	/** 通知听变化的人（神注视）；淡忘、零变化不通知 */
	void NetNotify(FXWWorld& World, const FNetChange& Change)
	{
		if (Change.Delta == 0.0f || Change.Reason == TEXT("Fade")) { return; }
		for (void (*Fn)(FXWWorld&, const FNetChange&) : NetChangeListeners()) { Fn(World, Change); }
	}

	/** 单写一边的身份（对称时调两次） */
	void NetWriteLabel(FXWWorld& World, const FRelationKindDef& Def, FNetNode Subject, FNetNode Target, bool bOn, FName Reason, FNetNode By)
	{
		if (bOn && Def.bExclusive)   // 排他：先撤掉别的对象身上的这一种
		{
			if (FRelationBook* Book = World.Network.Books.Find(Subject))
			{
				for (FRelationTie& Other : Book->Ties)
				{
					if (Other.Target != Target && Other.Labels.Remove(Def.Id) > 0)
					{
						if (TMap<FNetNode, TArray<FNetNode>>* ByTarget = World.Network.LabelIn.Find(Def.Id)) { if (TArray<FNetNode>* L = ByTarget->Find(Other.Target)) { L->Remove(Subject); } }
						NetPushSource(World, Subject, Other, NetMakeSource(World, Def.Id, Reason, -1.0f, By));
					}
				}
			}
		}
		if (Def.Module == ERelationModule::Office)   // 职守（5a）：一个对象只有一位——换人时先撤掉前任
		{
			TMap<FNetNode, FNetNode>& ByTarget = World.Network.Holders.FindOrAdd(Def.Id);
			const FNetNode* Holder = ByTarget.Find(Target);
			if (bOn && Holder && *Holder != Subject)
			{
				const FNetNode Previous = *Holder;
				ByTarget.Remove(Target);
				NetWriteLabel(World, Def, Previous, Target, false, Reason, By);
			}
			if (bOn) { World.Network.Holders.FindOrAdd(Def.Id).Add(Target, Subject); }
			else if (const FNetNode* Now = World.Network.Holders.FindOrAdd(Def.Id).Find(Target); Now && *Now == Subject) { World.Network.Holders.FindOrAdd(Def.Id).Remove(Target); }
		}
		FRelationTie& Tie = NetTouchTie(World, Subject, Target);
		const bool bHad = Tie.Labels.Contains(Def.Id);
		if (bOn && !bHad) { Tie.Labels.Add(Def.Id); World.Network.LabelIn.FindOrAdd(Def.Id).FindOrAdd(Target).Add(Subject); }
		if (!bOn && bHad)
		{
			Tie.Labels.Remove(Def.Id);
			if (TMap<FNetNode, TArray<FNetNode>>* ByTarget = World.Network.LabelIn.Find(Def.Id)) { if (TArray<FNetNode>* L = ByTarget->Find(Target)) { L->Remove(Subject); } }
		}
		if (bOn != bHad)
		{
			NetPushSource(World, Subject, Tie, NetMakeSource(World, Def.Id, Reason, bOn ? 1.0f : -1.0f, By));
			FNetChange Change;
			Change.Subject = Subject;
			Change.Kind = Def.Id;
			Change.Target = Target;
			Change.Delta = bOn ? 1.0f : -1.0f;
			Change.By = By;
			Change.Reason = Reason;
			Change.bLabel = true;
			NetNotify(World, Change);
		}
	}
}

FNetChangeListenerRegistrar::FNetChangeListenerRegistrar(void (*Fn)(FXWWorld&, const FNetChange&))
{
	if (Fn) { NetChangeListeners().Add(Fn); }
}

namespace XWNetwork
{
const TArray<FRelationKindDef>& GetKinds()
{
	if (!NetKindsLoaded())
	{
		TArray<FString> Errors;
		LoadRelationKinds(Errors);
		XWData::LogErrors(TEXT("RelationKinds"), Errors);
	}
	return NetKinds();
}

const FRelationKindDef* FindKind(FName Id)
{
	return GetKinds().FindByPredicate([Id](const FRelationKindDef& K) { return K.Id == Id; });
}

const FRelationCounterDef* FindCounter(FName Id)
{
	if (!NetCountersLoaded()) { TArray<FString> Errors; LoadRelationCounters(Errors); XWData::LogErrors(TEXT("RelationCounters"), Errors); }
	return NetCounters().FindByPredicate([Id](const FRelationCounterDef& C) { return C.Id == Id; });
}

const TCHAR* GetModuleId(ERelationModule Module)
{
	return (int32)Module < (int32)ERelationModule::Num ? NetModuleIds[(int32)Module] : TEXT("None");
}

const TCHAR* GetNodeKindId(ENetNodeKind Kind)
{
	return (int32)Kind < (int32)ENetNodeKind::Num ? NetNodeKindIds[(int32)Kind] : TEXT("None");
}

bool Add(FXWWorld& World, FNetNode Subject, FName Kind, FNetNode Target, float Delta, FName Reason, FNetNode By, FString* OutWhy)
{
	FRelationWriteOptions Options;
	Options.Reason = Reason;
	Options.By = By;
	return Add(World, Subject, Kind, Target, Delta, Options, OutWhy);
}

bool Add(FXWWorld& World, FNetNode Subject, FName Kind, FNetNode Target, float Delta, const FRelationWriteOptions& Options, FString* OutWhy)
{
	if (!NetCheckWrite(Subject, Kind, Target, /*bLabel*/ false, OutWhy)) { return false; }
	FRelationTie& Tie = NetTouchTie(World, Subject, Target, Options.bQuiet);
	FRelationValue* Value = Tie.Values.FindByPredicate([Kind](const FRelationValue& V) { return V.Kind == Kind; });
	if (!Value) { Value = &Tie.Values.AddDefaulted_GetRef(); Value->Kind = Kind; }
	const float Before = Value->Value;
	Value->Value = FMath::Clamp(Before + Delta, 0.0f, 100.0f);
	NetPushSource(World, Subject, Tie, NetMakeSource(World, Kind, Options.Reason, Value->Value - Before, Options.By), Options.MergeTurns);   // 记实际加上的（夹过之后）
	FNetChange Change;
	Change.Subject = Subject;
	Change.Kind = Kind;
	Change.Target = Target;
	Change.Delta = Value->Value - Before;
	Change.By = Options.By;
	Change.Reason = Options.Reason;
	NetNotify(World, Change);
	return true;
}

bool AddCount(FXWWorld& World, FNetNode Subject, FNetNode Target, FName Counter, int32 Delta, int32 MergeTurns)
{
	if (!Subject.IsSet() || !Target.IsSet() || Subject == Target) { return false; }
	if (!NetCounterOk(Subject, Target, Counter)) { return false; }
	const int32 Turn = World.GetCurrentTurn();
	FRelationTie& Tie = NetTouchTie(World, Subject, Target);
	FRelationCounter* C = Tie.Counters.FindByPredicate([Counter](const FRelationCounter& X) { return X.Id == Counter; });
	if (!C) { C = &Tie.Counters.AddDefaulted_GetRef(); C->Id = Counter; C->LastTurn = INT32_MIN / 2; }
	if (MergeTurns >= 0 && Turn - C->LastTurn <= MergeTurns) { return false; }
	C->Count += Delta;
	C->LastTurn = Turn;
	FNetChange Change;
	Change.Subject = Subject;
	Change.Kind = Counter;
	Change.Target = Target;
	Change.Delta = (float)Delta;
	Change.bCounter = true;
	NetNotify(World, Change);
	return true;
}

int32 GetCount(const FXWWorld& World, FNetNode Subject, FNetNode Target, FName Counter)
{
	if (!Subject.IsSet() || !Target.IsSet() || !NetCounterOk(Subject, Target, Counter)) { return 0; }
	const FRelationTie* Tie = FindTie(World, Subject, Target);
	return Tie ? Tie->GetCount(Counter) : 0;
}

void TickFade(FXWWorld& World)
{
	static const FName AffectionKindForFade(TEXT("Affection"));
	FRelationWriteOptions Options;
	Options.Reason = TEXT("Fade");
	Options.MergeTurns = 1 << 20;
	Options.bQuiet = true;
	TArray<FNetNode> Subjects;
	GetSubjects(World, Subjects);
	for (const FNetNode& S : Subjects)
	{
		const FPerson* Person = World.GetEntities().FindPerson(S.AsPerson());
		const FGod* God = S.Kind == ENetNodeKind::God ? World.GetGods().Find(S.AsGod()) : nullptr;   // 神的关系簿也淡忘（神对人的注视度，3c-2a）
		const FRelationBook* Book = (Person && !Person->IsMonster()) || (God && God->IsAlive()) ? FindBook(World, S) : nullptr;   // 死人、陨落的神的关系簿不再变
		if (!Book) { continue; }
		struct FFade { FNetNode Target; FName Kind; float Delta; };
		TArray<FFade> Fades;
		for (const FRelationTie& Tie : Book->Ties)
		{
			for (const FRelationValue& V : Tie.Values)
			{
				const FRelationKindDef* Def = FindKind(V.Kind);
				if (!Def || Def->DecayPerYear <= 0.0f || V.Value <= 0.0f) { continue; }
				if (V.Kind == AffectionKindForFade && Tie.Target.Kind == ENetNodeKind::Person && !World.GetEntities().FindPerson(Tie.Target.AsPerson())) { continue; }   // 怀念并进好感（2.0 落地 B4-6）：对死者的好感不再淡
				float Rate = Def->DecayPerYear;
				if (Def->DecaySlowedBy >= 0 && Person) { Rate /= XWPersonality::GetTrait(Person->Personality, (ETendency)Def->DecaySlowedBy); }
				const float Delta = -V.Value * Rate;
				if (Delta <= -0.01f) { Fades.Add({ Tie.Target, V.Kind, Delta }); }
			}
		}
		for (const FFade& F : Fades) { Add(World, S, F.Kind, F.Target, F.Delta, Options); }
	}
}

namespace
{
	/** 从反查索引里拿掉 Subject → 这条关系（关系本身由调用方删） */
	void UnindexTie(FRelationNetwork& Net, FNetNode Subject, const FRelationTie& Tie, bool bInbound)
	{
		for (const FName& Label : Tie.Labels)
		{
			if (TMap<FNetNode, TArray<FNetNode>>* ByTarget = Net.LabelIn.Find(Label)) { if (TArray<FNetNode>* L = ByTarget->Find(Tie.Target)) { L->Remove(Subject); } }
			if (TMap<FNetNode, FNetNode>* H = Net.Holders.Find(Label)) { if (const FNetNode* Now = H->Find(Tie.Target); Now && *Now == Subject) { H->Remove(Tie.Target); } }
		}
		if (bInbound) { if (TArray<FNetNode>* In = Net.Inbound.Find(Tie.Target)) { In->Remove(Subject); } }
	}
}

void TrimAcquaintances(FXWWorld& World)
{
	const int32 Cap = XWParams::Get<FNetworkParams>().AcquaintanceCap;
	if (Cap <= 0) { return; }
	FRelationNetwork& Net = World.Network;
	TArray<FNetNode> Subjects;
	Net.Books.GetKeys(Subjects);
	Subjects.Sort();   // 确定性
	for (const FNetNode& S : Subjects)
	{
		if (S.Kind != ENetNodeKind::Person) { continue; }
		const FPerson* Person = World.GetEntities().FindPerson(S.AsPerson());
		FRelationBook* Book = Person && !Person->IsMonster() ? Net.Books.Find(S) : nullptr;
		if (!Book) { continue; }
		struct FCand { int32 Index; bool bZero; float Weight; };
		TArray<FCand> Cands;
		for (int32 I = 0; I < Book->Ties.Num(); ++I)
		{
			const FRelationTie& Tie = Book->Ties[I];
			if (Tie.Target.Kind != ENetNodeKind::Person || Tie.Labels.Num() > 0 || !World.GetEntities().FindPerson(Tie.Target.AsPerson())) { continue; }   // 只数对活人、没有身份的
			float Weight = 0.0f;
			for (const FRelationValue& V : Tie.Values) { Weight += FMath::Abs(V.Value); }
			int32 Counts = 0;
			for (const FRelationCounter& C : Tie.Counters) { Counts += C.Count; }
			Cands.Add({ I, Weight < 0.01f && Counts == 0, Weight + Counts });
		}
		if (Cands.Num() <= Cap) { continue; }
		// 先清淡到 0 的，再按分量从轻到重；一样轻按对方句柄（确定）
		Cands.Sort([Book](const FCand& A, const FCand& B)
		{
			if (A.bZero != B.bZero) { return A.bZero; }
			if (A.Weight != B.Weight) { return A.Weight < B.Weight; }
			return Book->Ties[A.Index].Target < Book->Ties[B.Index].Target;
		});
		TSet<int32> Drop;
		for (int32 K = 0; K < Cands.Num() - Cap; ++K) { Drop.Add(Cands[K].Index); }
		TArray<FRelationTie> Kept;
		Kept.Reserve(Book->Ties.Num() - Drop.Num());
		for (int32 I = 0; I < Book->Ties.Num(); ++I)
		{
			if (Drop.Contains(I)) { UnindexTie(Net, S, Book->Ties[I], true); continue; }
			Kept.Add(MoveTemp(Book->Ties[I]));
		}
		Book->Ties = MoveTemp(Kept);
	}
}

void PruneDead(FXWWorld& World, FNetNode Subject)
{
	static const FName Keep[] = { FName(TEXT("Father")), FName(TEXT("Mother")), FName(TEXT("Adoptive")), FName(TEXT("Spouse")), FName(TEXT("ExSpouse")) };
	FRelationNetwork& Net = World.Network;
	FRelationBook* Book = Net.Books.Find(Subject);
	if (Book)
	{
		TArray<FRelationTie> Kept;
		for (FRelationTie& Tie : Book->Ties)
		{
			TArray<FName> KeepLabels;
			FRelationTie Gone;   // 要拿掉的那些身份，去索引用
			Gone.Target = Tie.Target;
			for (const FName& Label : Tie.Labels)
			{
				bool bKeep = false;
				for (const FName& K : Keep) { bKeep |= Label == K; }
				(bKeep ? KeepLabels : Gone.Labels).Add(Label);
			}
			UnindexTie(Net, Subject, Gone, KeepLabels.Num() == 0);
			if (KeepLabels.Num() == 0) { continue; }
			FRelationTie Slim;   // 只留家谱的身份：数值、计数、来源都不要了
			Slim.Target = Tie.Target;
			Slim.FirstTurn = Tie.FirstTurn;
			Slim.LastTurn = Tie.LastTurn;
			Slim.Labels = MoveTemp(KeepLabels);
			Slim.Counters = Tie.Counters;   // 亡配偶、政治联姻的来由记在计数上（2.0 落地 B4-6）
			Kept.Add(MoveTemp(Slim));
		}
		Book->Ties = MoveTemp(Kept);
		if (Book->Ties.Num() == 0) { Net.Books.Remove(Subject); }
	}
	Net.Archive.Remove(Subject);
}

void GetSubjects(const FXWWorld& World, TArray<FNetNode>& Out)
{
	World.Network.Books.GetKeys(Out);
	Out.Sort();
}

bool SetValue(FXWWorld& World, FNetNode Subject, FName Kind, FNetNode Target, float Value, FName Reason, FNetNode By, FString* OutWhy)
{
	return Add(World, Subject, Kind, Target, FMath::Clamp(Value, 0.0f, 100.0f) - Get(World, Subject, Kind, Target), Reason, By, OutWhy);
}

bool SetLabel(FXWWorld& World, FNetNode Subject, FName Kind, FNetNode Target, bool bOn, FName Reason, FNetNode By, FString* OutWhy)
{
	const FRelationKindDef* Def = NetCheckWrite(Subject, Kind, Target, /*bLabel*/ true, OutWhy);
	if (!Def) { return false; }
	NetWriteLabel(World, *Def, Subject, Target, bOn, Reason, By);
	if (Def->bSymmetric) { NetWriteLabel(World, *Def, Target, Subject, bOn, Reason, By); }
	return true;
}

const FRelationBook* FindBook(const FXWWorld& World, FNetNode Subject)
{
	return World.Network.Books.Find(Subject);
}

const FRelationTie* FindTie(const FXWWorld& World, FNetNode Subject, FNetNode Target)
{
	const FRelationBook* Book = FindBook(World, Subject);
	return Book ? Book->FindTie(Target) : nullptr;
}

float Get(const FXWWorld& World, FNetNode Subject, FName Kind, FNetNode Target)
{
	const FRelationTie* Tie = FindTie(World, Subject, Target);
	return Tie ? Tie->Get(Kind) : 0.0f;
}

bool HasLabel(const FXWWorld& World, FNetNode Subject, FName Kind, FNetNode Target)
{
	const FRelationTie* Tie = FindTie(World, Subject, Target);
	return Tie && Tie->HasLabel(Kind);
}

bool HasLabelAny(const FXWWorld& World, FNetNode Subject, FName Kind, FNetNode* OutTarget)
{
	const FRelationBook* Book = FindBook(World, Subject);
	if (!Book) { return false; }
	for (const FRelationTie& T : Book->Ties)
	{
		if (T.HasLabel(Kind)) { if (OutTarget) { *OutTarget = T.Target; } return true; }
	}
	return false;
}

bool Cares(const FXWWorld& World, FPersonHandle Who, FPersonHandle Other, float AffectionLine)
{
	if (!Who.IsSet() || !Other.IsSet() || Who == Other) { return false; }
	const FRelationTie* T = FindTie(World, FNetNode::Of(Who), FNetNode::Of(Other));
	if (T && (T->Get(TEXT("Affection")) >= AffectionLine || T->HasLabel(TEXT("Lover")) || T->HasLabel(TEXT("BestFriend")) || T->HasLabel(TEXT("SwornSibling"))
		|| T->HasLabel(TEXT("Spouse")) || T->HasLabel(TEXT("Father")) || T->HasLabel(TEXT("Mother")) || T->HasLabel(TEXT("Adoptive"))
		|| T->HasLabel(TEXT("Soulmate")) || T->Get(TEXT("Lust")) >= AffectionLine)) { return true; }   // 他的父母（标签记在子女对父母的关系上）；挚爱、情欲的对象、养父母（L6）
	const FRelationTie* Back = FindTie(World, FNetNode::Of(Other), FNetNode::Of(Who));
	return Back && (Back->HasLabel(TEXT("Father")) || Back->HasLabel(TEXT("Mother")) || Back->HasLabel(TEXT("Adoptive")));   // 他的子女（养子女照亲生，L6）
}

void FindSubjectsToward(const FXWWorld& World, FNetNode Target, FName Kind, TArray<FNetNode>& Out)
{
	XW_DIAG_SCOPE("Network::FindSubjectsToward");   // 长跑的分阶段计时（L8c1-3）
	// 只看反查里对它有关系的主体（第一版落地 L8c1-1，2026-10-26：原来现扫全部关系簿，长跑越跑越慢）
	Out.Reset();
	if (const FRelationKindDef* Def = FindKind(Kind); Def && Def->bLabel)   // 身份：直接读身份的反查（L8c1-1 补）
	{
		const TMap<FNetNode, TArray<FNetNode>>* ByTarget = World.Network.LabelIn.Find(Kind);
		if (const TArray<FNetNode>* Subjects = ByTarget ? ByTarget->Find(Target) : nullptr) { Out = *Subjects; }
		Out.Sort();
		return;
	}
	if (const TArray<FNetNode>* Subjects = World.Network.Inbound.Find(Target))
	{
		for (const FNetNode& Subject : *Subjects)
		{
			const FRelationBook* Book = World.Network.Books.Find(Subject);
			const FRelationTie* Tie = Book ? Book->FindTie(Target) : nullptr;
			if (Tie && (Tie->HasLabel(Kind) || Tie->Get(Kind) > 0.0f)) { Out.Add(Subject); }
		}
	}
	Out.Sort();
}

void GetArchived(const FXWWorld& World, FNetNode Subject, FNetNode Target, TArray<FArchivedRelationSource>& Out)
{
	Out.Reset();
	if (const TArray<FArchivedRelationSource>* All = World.Network.Archive.Find(Subject))
	{
		for (const FArchivedRelationSource& A : *All)
		{
			if (!Target.IsSet() || A.Target == Target) { Out.Add(A); }
		}
	}
}

FString GetNodeName(const FXWWorld& World, FNetNode Node)
{
	if (Node.Kind == ENetNodeKind::Self) { return XWText::Str(TEXT("Network.Self")); }
	FNetNodeName Name;
	if (NetLiveName(World, Node, Name)) { return Name.Name; }
	if (const FNetNodeName* Kept = World.Network.Names.Find(Node)) { return Kept->Name; }
	return TEXT("?");
}

void Describe(const FXWWorld& World, FNetNode Subject, TArray<FString>& OutLines)
{
	auto KindName = [](FName Kind) { const FRelationKindDef* Def = FindKind(Kind); return Def ? Def->Name : Kind.ToString(); };
	const FRelationBook* Book = FindBook(World, Subject);
	const TArray<FArchivedRelationSource>* Archived = World.Network.Archive.Find(Subject);
	OutLines.Add(FString::Printf(TEXT("%s: %d ties, %d archived sources"), *GetNodeName(World, Subject), Book ? Book->Ties.Num() : 0, Archived ? Archived->Num() : 0));
	if (!Book) { return; }
	for (const FRelationTie& Tie : Book->Ties)
	{
		FString Values;
		for (const FRelationValue& V : Tie.Values) { Values += FString::Printf(TEXT("%s%s %.0f"), Values.IsEmpty() ? TEXT("") : TEXT(", "), *KindName(V.Kind), V.Value); }
		FString Labels;
		for (const FName& L : Tie.Labels) { Labels += (Labels.IsEmpty() ? FString() : FString(TEXT(", "))) + KindName(L); }
		FString Counts;
		for (const FRelationCounter& Cn : Tie.Counters) { Counts += FString::Printf(TEXT("%s%s %d"), Counts.IsEmpty() ? TEXT("") : TEXT(", "), *Cn.Id.ToString(), Cn.Count); }
		OutLines.Add(FString::Printf(TEXT("  -> %s [%s] turns %d-%d | %s | %s | %s | recent %d, archived %d"),
			*GetNodeName(World, Tie.Target), GetNodeKindId(Tie.Target.Kind), Tie.FirstTurn, Tie.LastTurn,
			Values.IsEmpty() ? TEXT("-") : *Values, Labels.IsEmpty() ? TEXT("-") : *Labels, Counts.IsEmpty() ? TEXT("-") : *Counts, Tie.Recent.Num(), Tie.ArchivedCount));
		for (const FRelationSource& S : Tie.Recent)
		{
			const FString When = S.SinceTurn != S.Turn ? FString::Printf(TEXT("turns %d-%d"), S.SinceTurn, S.Turn) : FString::Printf(TEXT("turn %d"), S.Turn);
			OutLines.Add(FString::Printf(TEXT("       %s: %s %+.1f (%s%s)"), *When, *KindName(S.Kind), S.Delta, *S.Reason.ToString(),
				S.By.IsSet() ? *(TEXT(", by ") + GetNodeName(World, S.By)) : TEXT("")));
		}
	}
}

void SerializeBooks(FArchive& Ar, FRelationNetwork& Network)
{
	XWArchive::SerializeSorted(Ar, Network.Books);
	XWArchive::SerializeSorted(Ar, Network.Names);
	if (Ar.IsLoading()) { RebuildHolders(Network); }
}

FNetNode FindHolder(const FXWWorld& World, FName Kind, FNetNode Target)
{
	const TMap<FNetNode, FNetNode>* ByTarget = World.Network.Holders.Find(Kind);
	const FNetNode* Holder = ByTarget ? ByTarget->Find(Target) : nullptr;
	return Holder ? *Holder : FNetNode();
}

void RebuildHolders(FRelationNetwork& Network)
{
	Network.Holders.Reset();
	Network.Inbound.Reset();
	Network.LabelIn.Reset();
	TArray<FNetNode> Subjects;
	Network.Books.GetKeys(Subjects);
	Subjects.Sort();   // 确定性
	for (const FNetNode& Subject : Subjects)
	{
		for (const FRelationTie& Tie : Network.Books[Subject].Ties)
		{
			Network.Inbound.FindOrAdd(Tie.Target).Add(Subject);
			for (const FName& Label : Tie.Labels)
			{
				Network.LabelIn.FindOrAdd(Label).FindOrAdd(Tie.Target).Add(Subject);
				const FRelationKindDef* Def = FindKind(Label);
				if (Def && Def->Module == ERelationModule::Office) { Network.Holders.FindOrAdd(Label).Add(Tie.Target, Subject); }
			}
		}
	}
}

void SerializeArchive(FArchive& Ar, FRelationNetwork& Network)
{
	XWArchive::SerializeSorted(Ar, Network.Archive);
}

void SerializeOrganizations(FArchive& Ar, FRelationNetwork& Network)
{
	Ar << Network.Organizations;   // 下标就是 Id，按顺序存
}

FNetNode CreateOrganization(FXWWorld& World, FName Kind, const FString& Name, FPersonHandle Founder)
{
	FNetOrganization& O = World.Network.Organizations.AddDefaulted_GetRef();
	O.Id = World.Network.Organizations.Num() - 1;
	O.Kind = Kind;
	O.Name = Name;
	O.Founder = Founder;
	O.FoundedTurn = World.GetCurrentTurn();
	return FNetNode::OfOrganization(O.Id);
}

const FNetOrganization* FindOrganization(const FXWWorld& World, FNetNode Node)
{
	const int32 Id = Node.AsOrganization();
	return World.Network.Organizations.IsValidIndex(Id) ? &World.Network.Organizations[Id] : nullptr;
}

FNetOrganization* FindOrganizationMutable(FXWWorld& World, FNetNode Node)
{
	const int32 Id = Node.AsOrganization();
	return World.Network.Organizations.IsValidIndex(Id) ? &World.Network.Organizations[Id] : nullptr;
}
}
