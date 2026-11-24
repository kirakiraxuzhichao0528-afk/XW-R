// Copyright Epic Games, Inc. All Rights Reserved.

#include "World/Bonds.h"
#include "Core/XWDiag.h"
#include "World/Interests.h"
#include "World/Kin.h"
#include "Entity/LifeStage.h"
#include "Entity/DistrictRegistry.h"
#include "Entity/DistrictTypes.h"

#include "Core/XWData.h"
#include "Core/XWParams.h"
#include "Core/XWText.h"
#include "Entity/Personality.h"
#include "World/Chronicle.h"
#include "World/Experience.h"
#include "World/Modifiers.h"
#include "World/Network.h"
#include "World/Relations.h"
#include "World/WorldEvents.h"
#include "World/XWWorld.h"
#include "World/Governor.h"

namespace
{
	// ------------------------------------------------------------------
	// 表
	// ------------------------------------------------------------------

	/** 关系事件的「谁」 */
	enum class EBondWho : uint8 { Subject = 0, Other, Comrades, Acquaintances, ZonePeople, Mourners, King, CityPeople, Civ, OtherCiv, God, Governor, Self, CivKing, Protagonist, Parents, Victors, Party, Defenders, Defended, CivPeople, OtherCivPeople, OtherCivKing, Num };
	const TCHAR* BondWhoIds[static_cast<int32>(EBondWho::Num)] = { TEXT("Subject"), TEXT("Other"), TEXT("Comrades"), TEXT("Acquaintances"), TEXT("ZonePeople"), TEXT("Mourners"), TEXT("King"),
		TEXT("CityPeople"), TEXT("Civ"), TEXT("OtherCiv"), TEXT("God"), TEXT("Governor"), TEXT("Self"), TEXT("CivKing"), TEXT("Protagonist"), TEXT("Parents"), TEXT("Victors"), TEXT("Party"), TEXT("Defenders"), TEXT("Defended"), TEXT("CivPeople"), TEXT("OtherCivPeople"), TEXT("OtherCivKing") };
	/** 这个「谁」是哪一类点：文明、神，其余是人 */
	ENetNodeKind GetBondWhoNodeKind(EBondWho W)
	{
		if (W == EBondWho::Civ || W == EBondWho::OtherCiv) { return ENetNodeKind::Civilization; }
		if (W == EBondWho::God) { return ENetNodeKind::God; }
		if (W == EBondWho::Self) { return ENetNodeKind::Self; }   // 心境：写在 From 自己身上
		return ENetNodeKind::Person;
	}
	const TCHAR* GetBondWhoId(EBondWho W) { return static_cast<int32>(W) < static_cast<int32>(EBondWho::Num) ? BondWhoIds[static_cast<int32>(W)] : TEXT("None"); }

	/** 关系事件的附加条件 */
	enum class EBondCondition : uint8 { None = 0, CountIs2, SamePathwayPeer, Cherished, IfNone, PlayerCiv, CountIs1, Soulmate, CountIs0, CountAtLeast1, KinSlayer, AmountIs3, AmountBelow0, AmountAtLeast1, Num };
	const TCHAR* BondConditionIds[static_cast<int32>(EBondCondition::Num)] = { TEXT("None"), TEXT("CountIs2"), TEXT("SamePathwayPeer"), TEXT("Cherished"), TEXT("IfNone"), TEXT("PlayerCiv"), TEXT("CountIs1"), TEXT("Soulmate"),
		TEXT("CountIs0"), TEXT("CountAtLeast1"), TEXT("KinSlayer"), TEXT("AmountIs3"), TEXT("AmountBelow0"), TEXT("AmountAtLeast1") };   // CountIs0、CountAtLeast1：按事件的 Count 筛；KinSlayer：他是死者的「在乎他的人」（杀了自己的亲人）
	const TCHAR* GetBondConditionId(EBondCondition C) { return static_cast<int32>(C) < static_cast<int32>(EBondCondition::Num) ? BondConditionIds[static_cast<int32>(C)] : TEXT("None"); }

	/** 社会规则的前提 */
	enum class ESocialCondition : uint8 { SameGod = 0, DifferentGod, SamePathway, TargetRankAbove2, AtWar, Num };
	const TCHAR* SocialConditionIds[static_cast<int32>(ESocialCondition::Num)] = { TEXT("SameGod"), TEXT("DifferentGod"), TEXT("SamePathway"), TEXT("TargetRankAbove2"), TEXT("AtWar") };
	const TCHAR* GetSocialConditionId(ESocialCondition C) { return static_cast<int32>(C) < static_cast<int32>(ESocialCondition::Num) ? SocialConditionIds[static_cast<int32>(C)] : TEXT("None"); }

	/** `RelationEvents.csv` 的一行 */
	struct FBondEventRow
	{
		FName Id;
		/** 世界事件的英文 Id、Chronicle.<编年史种类 Id>，或 Death / Sacrifice */
		FString Event;
		EBondWho From = EBondWho::Subject;
		EBondWho To = EBondWho::Other;
		/** 关系种类；计数时为空 */
		FName Kind;
		bool bLabel = false;
		/** Count.<计数> 时的计数 Id */
		FName Counter;
		/** Experience.<经历 Id> 时的经历（记在 From 身上，对方是 To 里的第一个人） */
		FName Experience;
		float Amount = 0.0f;
		EBondCondition Condition = EBondCondition::None;
		int32 MergeTurns = -1;
		/** 谁造成的（`Causer` 列：神看他在关系网络里造成的变化）；Num = 没填（感情冲着谁就算谁） */
		EBondWho Causer = EBondWho::Num;
	};

	/** `SocialRules.csv` 的一行 */
	struct FSocialRuleRow
	{
		FName Id;
		ESocialCondition Condition = ESocialCondition::SameGod;
		FName Kind;
		float Amount = 0.0f;
	};

	/** 身份线的一条：种类或计数 比较 数 */
	struct FBondTerm
	{
		FName What;
		bool bCounter = false;
		bool bAtLeast = true;   // >= ；否则 <
		float Value = 0.0f;
	};

	/** `BondRules.csv` 的一行 */
	struct FBondRuleRow
	{
		FName Bond;
		bool bSymmetric = false;
		TArray<FBondTerm> Need, Also, Unless, Clear;
	};

	TMap<FName, TMap<FName, FName>>& BondTypeRelations() { static TMap<FName, TMap<FName, FName>> M; return M; }
	TMap<FName, float>& BondRelationAffinity() { static TMap<FName, float> M; return M; }
	TArray<FBondEventRow>& BondEventRows() { static TArray<FBondEventRow> T; return T; }
	TArray<FSocialRuleRow>& BondSocialRows() { static TArray<FSocialRuleRow> T; return T; }
	TArray<FBondRuleRow>& BondRuleRows() { static TArray<FBondRuleRow> T; return T; }
	bool& BondTablesLoaded() { static bool b = false; return b; }

	void LoadTypeRelationKinds(TArray<FString>& OutErrors)
	{
		static const TArray<FString> Required = { TEXT("Id"), TEXT("Affinity") };
		FXWCsvTable T;
		TMap<FName, float> Out;
		if (XWData::LoadCsv(TEXT("TypeRelationKinds.csv"), Required, T, OutErrors))
		{
			const int32 IdCol = T.FindColumn(TEXT("Id")), AffCol = T.FindColumn(TEXT("Affinity"));
			for (int32 Row = 0; Row < T.Rows.Num(); ++Row)
			{
				const FName Id(*T.Get(Row, IdCol).TrimStartAndEnd());
				float Aff = 0.0f;
				if (Id.IsNone() || !XWData::ParseFloat(T, Row, AffCol, Aff, OutErrors)) { continue; }
				if (Aff < -1.0f || Aff > 1.0f) { OutErrors.Add(T.Where(Row, TEXT("Affinity")) + TEXT(" must be -1 ~ 1")); continue; }
				XWData::Text(TEXT("TypeRelationKinds"), Id.ToString(), TEXT("Name"), &OutErrors);
				Out.Add(Id, Aff);
			}
		}
		BondRelationAffinity() = MoveTemp(Out);
	}

	void LoadTypeRelations(TArray<FString>& OutErrors)
	{
		static const TArray<FString> Required = { TEXT("Type") };
		FXWCsvTable T;
		TMap<FName, TMap<FName, FName>> Out;
		if (XWData::LoadCsv(TEXT("TypeRelations.csv"), Required, T, OutErrors))
		{
			const TArray<FPersonalityTypeDef>& Types = XWPersonality::GetTypes();
			const int32 TypeCol = T.FindColumn(TEXT("Type"));
			for (int32 Row = 0; Row < T.Rows.Num(); ++Row)
			{
				const FName Mine(*T.Get(Row, TypeCol).TrimStartAndEnd());
				if (!XWPersonality::FindType(Mine)) { OutErrors.Add(T.Where(Row, TEXT("Type")) + TEXT(" unknown type ") + Mine.ToString()); continue; }
				TMap<FName, FName>& Line = Out.FindOrAdd(Mine);
				for (const FPersonalityTypeDef& Other : Types)
				{
					const int32 Col = T.FindColumn(*Other.Id.ToString());
					if (Col == INDEX_NONE) { OutErrors.Add(FString::Printf(TEXT("TypeRelations.csv has no column %s"), *Other.Id.ToString())); continue; }
					const FName Rel(*T.Get(Row, Col).TrimStartAndEnd());
					if (!BondRelationAffinity().Contains(Rel)) { OutErrors.Add(T.Where(Row, *Other.Id.ToString()) + TEXT(" unknown relation ") + Rel.ToString()); continue; }
					Line.Add(Other.Id, Rel);
				}
			}
			for (const FPersonalityTypeDef& Type : Types)
			{
				if (!Out.Contains(Type.Id)) { OutErrors.Add(FString::Printf(TEXT("TypeRelations.csv has no row %s"), *Type.Id.ToString())); }
			}
		}
		BondTypeRelations() = MoveTemp(Out);
	}

	void LoadRelationEvents(TArray<FString>& OutErrors)
	{
		static const TArray<FString> Required = { TEXT("Id"), TEXT("Event"), TEXT("From"), TEXT("To"), TEXT("Kind"), TEXT("Amount"), TEXT("Condition"), TEXT("MergeTurns") };
		FXWCsvTable T;
		TArray<FBondEventRow> Out;
		if (XWData::LoadCsv(TEXT("RelationEvents.csv"), Required, T, OutErrors))
		{
			const int32 IdCol = T.FindColumn(TEXT("Id")), EventCol = T.FindColumn(TEXT("Event")), KindCol = T.FindColumn(TEXT("Kind"));
			const int32 AmountCol = T.FindColumn(TEXT("Amount")), MergeCol = T.FindColumn(TEXT("MergeTurns"));
			for (int32 Row = 0; Row < T.Rows.Num(); ++Row)
			{
				FBondEventRow R;
				R.Id = FName(*T.Get(Row, IdCol).TrimStartAndEnd());
				R.Event = T.Get(Row, EventCol).TrimStartAndEnd();
				if (R.Id.IsNone() || R.Event.IsEmpty()) { OutErrors.Add(T.Where(Row) + TEXT(" needs Id and Event")); continue; }
				bool bKnownEvent = R.Event == TEXT("Death") || R.Event == TEXT("Sacrifice") || R.Event == TEXT("MonsterSlain") || (R.Event.StartsWith(TEXT("Signal.")) && R.Event.Len() > 7)
					|| (R.Event.StartsWith(TEXT("EdictDone.")) && R.Event.Len() > 10);   // 敕令 Id 的校验在敕令那边（人际不回头调敕令）；Signal.<信号名>（如 Signal.Born）
				for (int32 K = 0; !bKnownEvent && K < static_cast<int32>(EWorldEventKind::Num); ++K) { bKnownEvent = R.Event == GetWorldEventKindId(static_cast<EWorldEventKind>(K)); }
				for (int32 K = 0; !bKnownEvent && K < static_cast<int32>(EChronicleKind::Num); ++K) { bKnownEvent = R.Event == FString(TEXT("Chronicle.")) + GetChronicleKindId(static_cast<EChronicleKind>(K)); }
				if (!bKnownEvent) { OutErrors.Add(T.Where(Row, TEXT("Event")) + TEXT(" unknown event ") + R.Event); continue; }
				if (!XWData::ParseEnumCell(T, Row, TEXT("From"), &GetBondWhoId, R.From, OutErrors)) { continue; }
				if (!XWData::ParseEnumCell(T, Row, TEXT("To"), &GetBondWhoId, R.To, OutErrors)) { continue; }
				if (!XWData::ParseEnumCell(T, Row, TEXT("Condition"), &GetBondConditionId, R.Condition, OutErrors, /*bAllowEmpty*/ true, EBondCondition::None)) { continue; }
				if (T.FindColumn(TEXT("Causer")) != INDEX_NONE && !XWData::ParseEnumCell(T, Row, TEXT("Causer"), &GetBondWhoId, R.Causer, OutErrors, /*bAllowEmpty*/ true, EBondWho::Num)) { continue; }
				if (R.Causer != EBondWho::Num && R.Causer != EBondWho::Subject && R.Causer != EBondWho::Other) { OutErrors.Add(T.Where(Row, TEXT("Causer")) + TEXT(" must be Subject or Other")); continue; }
				if (GetBondWhoNodeKind(R.From) != ENetNodeKind::Person) { OutErrors.Add(T.Where(Row, TEXT("From")) + TEXT(" must be people")); continue; }
				const ENetNodeKind ToKind = GetBondWhoNodeKind(R.To);
				const FString Kind = T.Get(Row, KindCol).TrimStartAndEnd();
				if (Kind.StartsWith(TEXT("Experience.")))   // 经历
				{
					R.Experience = FName(*Kind.Mid(11));
					if (!XWExperience::FindById(R.Experience)) { OutErrors.Add(T.Where(Row, TEXT("Kind")) + TEXT(" unknown experience (needs a name Experiences.<Id>.Name in Data.csv): ") + Kind); continue; }
				}
				else if (Kind.StartsWith(TEXT("Count.")))
				{
					if (ToKind != ENetNodeKind::Person) { OutErrors.Add(T.Where(Row, TEXT("To")) + TEXT(" counters are between people")); continue; }
					R.Counter = FName(*Kind.Mid(6));
					if (!XWNetwork::FindCounter(R.Counter)) { OutErrors.Add(T.Where(Row, TEXT("Kind")) + TEXT(" counter is not in RelationCounters.csv")); continue; }
				}
				else
				{
					const FRelationKindDef* Def = XWNetwork::FindKind(FName(*Kind));
					if (!Def || Def->Target != ToKind) { OutErrors.Add(T.Where(Row, TEXT("Kind")) + FString::Printf(TEXT(" must be a relation kind toward a %s (To %s), or Count.<counter>: "), XWNetwork::GetNodeKindId(ToKind), GetBondWhoId(R.To)) + Kind); continue; }
					R.Kind = Def->Id;
					R.bLabel = Def->bLabel;
				}
				if (!XWData::ParseFloat(T, Row, AmountCol, R.Amount, OutErrors)) { continue; }
				if (!T.Get(Row, MergeCol).TrimStartAndEnd().IsEmpty() && !XWData::ParseInt(T, Row, MergeCol, R.MergeTurns, OutErrors)) { continue; }
				Out.Add(MoveTemp(R));
			}
		}
		BondEventRows() = MoveTemp(Out);
	}

	void LoadSocialRules(TArray<FString>& OutErrors)
	{
		static const TArray<FString> Required = { TEXT("Id"), TEXT("Condition"), TEXT("Kind"), TEXT("Amount") };
		FXWCsvTable T;
		TArray<FSocialRuleRow> Out;
		if (XWData::LoadCsv(TEXT("SocialRules.csv"), Required, T, OutErrors))
		{
			const int32 IdCol = T.FindColumn(TEXT("Id")), KindCol = T.FindColumn(TEXT("Kind")), AmountCol = T.FindColumn(TEXT("Amount"));
			for (int32 Row = 0; Row < T.Rows.Num(); ++Row)
			{
				FSocialRuleRow R;
				R.Id = FName(*T.Get(Row, IdCol).TrimStartAndEnd());
				if (!XWData::ParseEnumCell(T, Row, TEXT("Condition"), &GetSocialConditionId, R.Condition, OutErrors)) { continue; }
				const FRelationKindDef* Def = XWNetwork::FindKind(FName(*T.Get(Row, KindCol).TrimStartAndEnd()));
				if (!Def || Def->bLabel || Def->Target != ENetNodeKind::Person) { OutErrors.Add(T.Where(Row, TEXT("Kind")) + TEXT(" must be a number kind toward a Person")); continue; }
				R.Kind = Def->Id;
				if (!XWData::ParseFloat(T, Row, AmountCol, R.Amount, OutErrors)) { continue; }
				Out.Add(MoveTemp(R));
			}
		}
		BondSocialRows() = MoveTemp(Out);
	}

	/** 「Affection>=50 | Rescues>=1」→ 几条 */
	bool ParseBondTerms(const FXWCsvTable& T, int32 Row, const TCHAR* Column, TArray<FBondTerm>& Out, TArray<FString>& OutErrors)
	{
		TArray<FString> Parts;
		XWData::SplitList(T.Get(Row, T.FindColumn(Column)), Parts);
		for (const FString& Raw : Parts)
		{
			FBondTerm Term;
			int32 At = Raw.Find(TEXT(">="));
			Term.bAtLeast = At != INDEX_NONE;
			if (!Term.bAtLeast) { At = Raw.Find(TEXT("<")); }
			if (At == INDEX_NONE) { OutErrors.Add(T.Where(Row, Column) + TEXT(" needs >= or <: ") + Raw); return false; }
			const FString What = Raw.Left(At).TrimStartAndEnd();
			const FString Number = Raw.Mid(At + (Term.bAtLeast ? 2 : 1)).TrimStartAndEnd();
			if (!Number.IsNumeric()) { OutErrors.Add(T.Where(Row, Column) + TEXT(" bad number: ") + Raw); return false; }
			Term.Value = FCString::Atof(*Number);
			const FRelationKindDef* Def = XWNetwork::FindKind(FName(*What));
			if (Def && !Def->bLabel) { Term.What = Def->Id; }
			else if (XWNetwork::FindCounter(FName(*What))) { Term.What = FName(*What); Term.bCounter = true; }   // 登记过的计数（RelationCounters.csv）
			else { OutErrors.Add(T.Where(Row, Column) + TEXT(" unknown kind or counter: ") + What); return false; }
			Out.Add(Term);
		}
		return true;
	}

	void LoadBondRules(TArray<FString>& OutErrors)
	{
		static const TArray<FString> Required = { TEXT("Bond"), TEXT("Need"), TEXT("Also"), TEXT("Unless"), TEXT("Clear") };
		FXWCsvTable T;
		TArray<FBondRuleRow> Out;
		if (XWData::LoadCsv(TEXT("BondRules.csv"), Required, T, OutErrors))
		{
			const int32 BondCol = T.FindColumn(TEXT("Bond"));
			for (int32 Row = 0; Row < T.Rows.Num(); ++Row)
			{
				FBondRuleRow R;
				const FRelationKindDef* Def = XWNetwork::FindKind(FName(*T.Get(Row, BondCol).TrimStartAndEnd()));
				if (!Def || !Def->bLabel) { OutErrors.Add(T.Where(Row, TEXT("Bond")) + TEXT(" must be a Bond kind")); continue; }
				R.Bond = Def->Id;
				R.bSymmetric = Def->bSymmetric;
				bool bOk = ParseBondTerms(T, Row, TEXT("Need"), R.Need, OutErrors);
				bOk &= ParseBondTerms(T, Row, TEXT("Also"), R.Also, OutErrors);
				bOk &= ParseBondTerms(T, Row, TEXT("Unless"), R.Unless, OutErrors);
				bOk &= ParseBondTerms(T, Row, TEXT("Clear"), R.Clear, OutErrors);
				if (!bOk) { continue; }
				if (R.Need.Num() == 0 && R.Also.Num() == 0) { OutErrors.Add(T.Where(Row) + TEXT(" needs Need or Also")); continue; }
				Out.Add(MoveTemp(R));
			}
		}
		BondRuleRows() = MoveTemp(Out);
	}

	void LoadAllBondTables(TArray<FString>& OutErrors)
	{
		BondTablesLoaded() = true;
		LoadTypeRelationKinds(OutErrors);
		LoadTypeRelations(OutErrors);
		LoadRelationEvents(OutErrors);
		LoadSocialRules(OutErrors);
		LoadBondRules(OutErrors);
	}

	void EnsureBondTables()
	{
		if (BondTablesLoaded()) { return; }
		TArray<FString> Errors;
		LoadAllBondTables(Errors);
		XWData::LogErrors(TEXT("Bonds"), Errors);
	}

	FXWDataTableRegistrar GBondTables(TEXT("Bonds"), [](TArray<FString>& OutErrors) { LoadAllBondTables(OutErrors); });

	// ------------------------------------------------------------------
	// 小工具
	// ------------------------------------------------------------------

	const FBondsParams& BondParams() { return XWParams::Get<FBondsParams>(); }

	/** 活着、不是怪物的人 */
	const FPerson* BondPerson(const FXWWorld& World, FPersonHandle H)
	{
		const FPerson* P = World.GetEntities().FindPerson(H);
		return P && !P->IsMonster() ? P : nullptr;
	}

	/** 一次事件里的当事人 */
	struct FBondContext
	{
		FPersonHandle Subject;
		FPersonHandle Other;
		FCityHandle City;
		FCivilizationHandle Civ;
		FCivilizationHandle OtherCiv;
		FGodHandle God;
		int32 Count = 0;
		/** 事件的 Amount（差事结束的评价、巡察查明是不是故意瞒） */
		float Amount = 0.0f;
	};

	/** 对 Dead 来说「在乎他的人」：好感过线，或是他的恋人、挚友、朋友（排好序） */
	void FindMourners(const FXWWorld& World, FPersonHandle Dead, TArray<FPersonHandle>& Out)
	{
		const FNetNode DeadNode = FNetNode::Of(Dead);
		TArray<FNetNode> Subjects;
		XWNetwork::GetSubjects(World, Subjects);
		for (const FNetNode& S : Subjects)
		{
			const FPersonHandle H = S.AsPerson();
			if (H == Dead || !BondPerson(World, H)) { continue; }
			const FRelationTie* Tie = XWNetwork::FindTie(World, S, DeadNode);
			if (!Tie) { continue; }
			if (Tie->Get(TEXT("Affection")) >= BondParams().MournAffection || Tie->HasLabel(TEXT("Lover")) || Tie->HasLabel(TEXT("BestFriend")) || Tie->HasLabel(TEXT("Friend")) || Tie->HasLabel(TEXT("SwornSibling"))
				|| Tie->HasLabel(TEXT("Spouse")) || (Tie->HasLabel(TEXT("ExSpouse")) && Tie->GetCount(TEXT("Widowed")) > 0) || (Dead != World.Adam && (Tie->HasLabel(TEXT("Father")) || Tie->HasLabel(TEXT("Mother")))))   // 配偶、子女；亚当的孩子不算他的子女
			{
				Out.Add(H);
			}
		}
		TArray<FPersonHandle> Parents = { XWKin::GetFather(World, Dead), XWKin::GetMother(World, Dead) };   // 父母：父母对子女不一定有一条关系
		XWKin::GetAdoptiveParents(World, Dead, Parents);   // 养父母
		for (FPersonHandle Parent : Parents)
		{
			if (Parent.IsSet() && Parent != Dead && BondPerson(World, Parent) && !Out.Contains(Parent)) { Out.Add(Parent); }
		}
		Out.Sort([](const FPersonHandle& A, const FPersonHandle& B) { return A.Index < B.Index; });
	}

	/** Around 附近（`Bonds.ComradeRadius` 格内）、在地图上、正在交战的人；Civ 设了就只要这个文明的；排除 A、B */
	void FindEngagedNear(const FXWWorld& World, const FPerson& Around, FCivilizationHandle Civ, FPersonHandle A, FPersonHandle B, TArray<FPersonHandle>& Out)
	{
		if (!Around.IsOnMap()) { return; }
		const int32 Turn = World.GetCurrentTurn();
		const int32 Keep = FMath::Max(1, World.CombatParams.DisengageTurns);
		TArray<FPersonHandle> People;
		World.GetEntities().GetAllPeople(People);   // 注册表序：确定
		for (FPersonHandle H : People)
		{
			const FPerson* P = BondPerson(World, H);
			if (!P || H == A || H == B || !P->IsOnMap() || P->LastEngagedTurn == INDEX_NONE || Turn - P->LastEngagedTurn >= Keep) { continue; }
			if (Civ.IsSet() && P->Civilization != Civ) { continue; }
			if (World.GetGrid().GetDistance(Around.TileIndex, P->TileIndex) <= BondParams().ComradeRadius) { Out.Add(H); }
		}
	}

	/** 守住城的人：这次攻城开始（城上 `SiegeStartTurn`）以来交过手的，这座城的市民，或城中心附近（`Bonds.ComradeRadius` 格内）地图上的本国人 */
	void FindDefenders(const FXWWorld& World, const FBondContext& Ctx, TArray<FPersonHandle>& Out)
	{
		const FCity* City = World.GetCities().Find(Ctx.City);
		if (!City || City->SiegeStartTurn == INDEX_NONE) { return; }
		TArray<FPersonHandle> People;
		World.GetEntities().GetAllPeople(People);   // 注册表序：确定
		for (FPersonHandle H : People)
		{
			const FPerson* P = BondPerson(World, H);
			if (!P || P->LastEngagedTurn == INDEX_NONE || P->LastEngagedTurn < City->SiegeStartTurn) { continue; }
			const bool bCitizen = City->Citizens.Contains(H);
			const bool bNear = P->IsOnMap() && Ctx.Civ.IsSet() && P->Civilization == Ctx.Civ
				&& World.GetGrid().GetDistance(City->CenterTile, P->TileIndex) <= BondParams().ComradeRadius;
			if (bCitizen || bNear) { Out.Add(H); }
		}
	}

	void ResolveWhoPeople(const FXWWorld& World, EBondWho Who, const FBondContext& Ctx, TArray<FPersonHandle>& Out);

	/** 「谁」落成几个点：人、文明、神 */
	void ResolveWho(const FXWWorld& World, EBondWho Who, const FBondContext& Ctx, TArray<FNetNode>& Out)
	{
		Out.Reset();
		switch (Who)
		{
		case EBondWho::Civ:      if (Ctx.Civ.IsSet()) { Out.Add(FNetNode::Of(Ctx.Civ)); } return;
		case EBondWho::OtherCiv: if (Ctx.OtherCiv.IsSet()) { Out.Add(FNetNode::Of(Ctx.OtherCiv)); } return;
		case EBondWho::God:      if (Ctx.God.IsSet()) { Out.Add(FNetNode::Of(Ctx.God)); } return;
		case EBondWho::Self:     Out.Add(FNetNode::MakeSelf()); return;
		default: break;
		}
		TArray<FPersonHandle> People;
		ResolveWhoPeople(World, Who, Ctx, People);
		for (FPersonHandle H : People) { Out.Add(FNetNode::Of(H)); }
	}

	/** Comrades：同一文明、在他附近、也在交战中的人（交战区域要到下一回合才编好，按距离认） */
	void FindComrades(const FXWWorld& World, const FBondContext& Ctx, TArray<FPersonHandle>& Out)
	{
		const FPerson* Me = BondPerson(World, Ctx.Subject);
		if (Me && Me->Civilization.IsSet()) { FindEngagedNear(World, *Me, Me->Civilization, Ctx.Subject, Ctx.Other, Out); }
	}

	/** Victors：打下这座城的人：Civ 那国、城中心附近、也在交战中的人（一起打赢） */
	void FindVictors(const FXWWorld& World, const FBondContext& Ctx, TArray<FPersonHandle>& Out)
	{
		const FCity* City = World.GetCities().Find(Ctx.City);
		if (City && Ctx.Civ.IsSet())
		{
			FPerson Center;
			Center.State = EPersonState::OnMap;
			Center.TileIndex = City->CenterTile;
			FindEngagedNear(World, Center, Ctx.Civ, FPersonHandle(), FPersonHandle(), Out);
		}
	}

	/** Defended：城里没上阵的人：这座城的市民里不算守城的 */
	void FindDefended(const FXWWorld& World, const FBondContext& Ctx, TArray<FPersonHandle>& Out)
	{
		const FCity* City = World.GetCities().Find(Ctx.City);
		if (!City) { return; }
		TArray<FPersonHandle> Fought;
		FindDefenders(World, Ctx, Fought);
		for (FPersonHandle H : City->Citizens) { if (BondPerson(World, H) && !Fought.Contains(H)) { Out.Add(H); } }
	}

	/** Party：同队：当事人附近（Bonds.ComradeRadius 格内）、在地图上的本国人，不要求交战 */
	void FindParty(const FXWWorld& World, const FBondContext& Ctx, TArray<FPersonHandle>& Out)
	{
		const FPerson* Me = BondPerson(World, Ctx.Subject);
		if (!Me || !Me->IsOnMap() || !Me->Civilization.IsSet()) { return; }
		TArray<FPersonHandle> People;
		World.GetEntities().GetAllPeople(People);
		for (FPersonHandle H : People)
		{
			const FPerson* P = BondPerson(World, H);
			if (!P || H == Ctx.Subject || !P->IsOnMap() || P->Civilization != Me->Civilization) { continue; }
			if (World.GetGrid().GetDistance(Me->TileIndex, P->TileIndex) <= BondParams().ComradeRadius) { Out.Add(H); }
		}
	}

	/** Acquaintances：对当事人有关系的人 */
	void FindAcquaintances(const FXWWorld& World, const FBondContext& Ctx, TArray<FPersonHandle>& Out)
	{
		const FNetNode Target = FNetNode::Of(Ctx.Subject);
		TArray<FNetNode> Subjects;
		XWNetwork::GetSubjects(World, Subjects);
		for (const FNetNode& S : Subjects)
		{
			const FPersonHandle H = S.AsPerson();
			if (H != Ctx.Subject && BondPerson(World, H) && XWNetwork::FindTie(World, S, Target)) { Out.Add(H); }
		}
	}

	/** King：对方所属文明的王 */
	void FindOtherKing(const FXWWorld& World, const FBondContext& Ctx, TArray<FPersonHandle>& Out)
	{
		const FPerson* Other = World.GetEntities().FindPerson(Ctx.Other);
		const FPersonHandle King = Other ? XWGovernor::GetMonarch(World, Other->Civilization) : FPersonHandle();
		if (King.IsSet()) { Out.Add(King); }
	}

	/** CivPeople / OtherCivPeople：Civ 那国活着的人 */
	void FindCivPeople(const FXWWorld& World, FCivilizationHandle Civ, TArray<FPersonHandle>& Out)
	{
		if (!Civ.IsSet()) { return; }
		TArray<FPersonHandle> People;
		World.GetEntities().GetAllPeople(People);   // 注册表序：确定
		for (FPersonHandle H : People)
		{
			const FPerson* P = BondPerson(World, H);
			if (P && P->Civilization == Civ) { Out.Add(H); }
		}
	}

	/** Parents：当事人与对方的父母（结婚时父母也高兴） */
	void FindPairParents(const FXWWorld& World, const FBondContext& Ctx, TArray<FPersonHandle>& Out)
	{
		for (FPersonHandle Kid : { Ctx.Subject, Ctx.Other })
		{
			if (!Kid.IsSet()) { continue; }
			for (FPersonHandle Parent : { XWKin::GetFather(World, Kid), XWKin::GetMother(World, Kid) })
			{
				if (Parent.IsSet() && BondPerson(World, Parent)) { Out.AddUnique(Parent); }
			}
		}
	}

	/** CityPeople：事件那座城的市民 */
	void FindCityPeople(const FXWWorld& World, const FBondContext& Ctx, TArray<FPersonHandle>& Out)
	{
		if (const FCity* City = World.GetCities().Find(Ctx.City))
		{
			for (FPersonHandle H : City->Citizens) { if (BondPerson(World, H)) { Out.Add(H); } }
		}
	}

	/** Governor：事件那座城的城主 */
	void FindCityGovernor(const FXWWorld& World, const FBondContext& Ctx, TArray<FPersonHandle>& Out)
	{
		const FPersonHandle Gov = World.GetCities().Find(Ctx.City) ? XWNetwork::FindHolder(World, TEXT("Governs"), FNetNode::Of(Ctx.City)).AsPerson() : FPersonHandle();   // 城主读关系网络（不调城主系统，免得依赖成环）
		if (Gov.IsSet() && BondPerson(World, Gov)) { Out.Add(Gov); }
	}

	void ResolveWhoPeople(const FXWWorld& World, EBondWho Who, const FBondContext& Ctx, TArray<FPersonHandle>& Out)
	{
		Out.Reset();
		switch (Who)
		{
		case EBondWho::Subject: if (Ctx.Subject.IsSet()) { Out.Add(Ctx.Subject); } break;
		case EBondWho::Other:   if (Ctx.Other.IsSet()) { Out.Add(Ctx.Other); } break;
		case EBondWho::Comrades: FindComrades(World, Ctx, Out); break;
		case EBondWho::Victors: FindVictors(World, Ctx, Out); break;
		case EBondWho::Defenders: FindDefenders(World, Ctx, Out); break;   // 守住城的人
		case EBondWho::Defended: FindDefended(World, Ctx, Out); break;
		case EBondWho::Party: FindParty(World, Ctx, Out); break;
		case EBondWho::ZonePeople:   // 对方附近、在交战中的其他人（在场的人，不分文明）
		{
			if (const FPerson* There = BondPerson(World, Ctx.Other)) { FindEngagedNear(World, *There, FCivilizationHandle(), Ctx.Subject, Ctx.Other, Out); }
			break;
		}
		case EBondWho::Acquaintances: FindAcquaintances(World, Ctx, Out); break;
		case EBondWho::Mourners: FindMourners(World, Ctx.Subject, Out); break;
		case EBondWho::King: FindOtherKing(World, Ctx, Out); break;
		case EBondWho::CivKing:   // 事件里 Civ 那国的头（有王是王，没有是领头人）
		case EBondWho::OtherCivKing:   // OtherCiv 那国的头（丢城的王）
		{
			const FPersonHandle King = World.GetRulerOf(Who == EBondWho::CivKing ? Ctx.Civ : Ctx.OtherCiv);
			if (King.IsSet()) { Out.Add(King); }
			break;
		}
		case EBondWho::CivPeople:        // Civ 那国的人（打赢的一方）
		case EBondWho::OtherCivPeople:   // OtherCiv 那国的人（丢城的一方）
			FindCivPeople(World, Who == EBondWho::CivPeople ? Ctx.Civ : Ctx.OtherCiv, Out);
			break;
		case EBondWho::Parents: FindPairParents(World, Ctx, Out); break;
		case EBondWho::Protagonist:   // 主角
		{
			const FPersonHandle P = World.GetProtagonist();
			if (P.IsSet()) { Out.Add(P); }
			break;
		}
		case EBondWho::CityPeople: FindCityPeople(World, Ctx, Out); break;
		case EBondWho::Governor: FindCityGovernor(World, Ctx, Out); break;
		default: break;
		}
	}

	bool CheckRowCondition(const FXWWorld& World, const FBondEventRow& Row, const FBondContext& Ctx, FPersonHandle From, FNetNode To)
	{
		switch (Row.Condition)
		{
		case EBondCondition::KinSlayer:   // 他（凶手）是死者的「在乎他的人」：杀了自己的亲人
		{
			if (!Ctx.Subject.IsSet() || From != Ctx.Other) { return false; }
			TArray<FPersonHandle> Mourners;
			FindMourners(World, Ctx.Subject, Mourners);
			return Mourners.Contains(From);
		}
		case EBondCondition::CountIs2: return Ctx.Count == 2;
		case EBondCondition::CountIs1: return Ctx.Count == 1;
		case EBondCondition::CountIs0: return Ctx.Count == 0;
		case EBondCondition::CountAtLeast1: return Ctx.Count >= 1;
		case EBondCondition::AmountIs3: return FMath::IsNearlyEqual(Ctx.Amount, 3.0f);   // 差事拿了最高评价（完美）
		case EBondCondition::AmountBelow0: return Ctx.Amount < 0.0f;   // 差事办砸
		case EBondCondition::AmountAtLeast1: return Ctx.Amount >= 1.0f;   // 巡察查明是故意瞒
		case EBondCondition::PlayerCiv:   // 他是玩家（犹格文明）的人，对象不是他自己
		{
			const FPerson* P = World.GetEntities().FindPerson(From);
			return P && World.IsPlayerControlled(P->Civilization) && To != FNetNode::Of(From);
		}
		case EBondCondition::IfNone:   // 这一种还没有过才写（比如城被占后对新文明的认同从 10 起）
		{
			const FRelationTie* Tie = XWNetwork::FindTie(World, FNetNode::Of(From), To);
			return !Tie || !Tie->Values.ContainsByPredicate([&Row](const FRelationValue& V) { return V.Kind == Row.Kind; });
		}
		case EBondCondition::SamePathwayPeer:
		{
			const FPerson* A = World.GetEntities().FindPerson(From);
			const FPerson* B = World.GetEntities().FindPerson(To.AsPerson());
			// 同辈：同途径、晋升前和他同一阶的人（事件在升阶之后发，他的阶已经是新的）；只算同一阶，免得熟人人人都是对头（Q-135）
			return A && B && !A->GetLatestPathway().IsNone() && A->GetLatestPathway() == B->GetLatestPathway() && static_cast<int32>(A->Rank) == static_cast<int32>(B->Rank) - 1;
		}
		case EBondCondition::Cherished:
		{
			const FRelationTie* Tie = XWNetwork::FindTie(World, FNetNode::Of(From), FNetNode::Of(Ctx.Subject));
			if (Tie && (Tie->HasLabel(TEXT("Lover")) || Tie->HasLabel(TEXT("BestFriend")) || Tie->HasLabel(TEXT("Spouse")) || (Tie->HasLabel(TEXT("ExSpouse")) && Tie->GetCount(TEXT("Widowed")) > 0)
				|| Tie->HasLabel(TEXT("Father")) || Tie->HasLabel(TEXT("Mother")) || Tie->HasLabel(TEXT("Adoptive"))
				|| Tie->HasLabel(TEXT("SwornSibling")) || Tie->HasLabel(TEXT("Soulmate")))) { return true; }   // 配偶、父母；结义、挚爱、养父母
			TArray<FPersonHandle> Adoptive;
			XWKin::GetAdoptiveParents(World, Ctx.Subject, Adoptive);
			return XWKin::GetFather(World, Ctx.Subject) == From || XWKin::GetMother(World, Ctx.Subject) == From || Adoptive.Contains(From);   // 子女、养子女
		}
		case EBondCondition::Soulmate:   // From 和当事人或对方是挚爱（对方：拆散的两个人）
		{
			for (FPersonHandle Who : { Ctx.Subject, Ctx.Other })
			{
				if (Who.IsSet() && Who != From && XWNetwork::HasLabel(World, FNetNode::Of(From), TEXT("Soulmate"), FNetNode::Of(Who))) { return true; }
			}
			return false;
		}
		default: return true;
		}
	}

	/** 按性格放大：恨、愤怒按记仇，感恩、好感、悲痛按念旧情；心情再乘词条的效果（悲痛、心情波动） */
	float EventFactor(const FXWWorld& World, FPersonHandle H, const FPerson& From, FName Kind)
	{
		const bool bGrief = Kind == TEXT("Grief");
		if (H.IsSet() && (bGrief || Kind == TEXT("Anger") || Kind == TEXT("Terror")))
		{
			const FModifierTarget T = FModifierTarget::OfPerson(H);
			float Pct = XWModifiers::Get(World, T, TEXT("MoodSwingPct")).Percent;
			if (bGrief) { Pct += XWModifiers::Get(World, T, TEXT("GriefPct")).Percent; }
			if (Pct != 0.0f) { return FMath::Max(0.0f, 1.0f + Pct / 100.0f) * EventFactor(World, FPersonHandle(), From, Kind); }
		}
		if (Kind == TEXT("Hatred")) { return XWPersonality::GetTrait(From.Personality, ETendency::Vengeance); }
		if (Kind == TEXT("Gratitude") || Kind == TEXT("Affection")) { return XWPersonality::GetTrait(From.Personality, ETendency::Warmth); }
		if (Kind == TEXT("Anger")) { return XWPersonality::GetTrait(From.Personality, ETendency::Vengeance); }   // 心境：记仇的人更容易愤怒
		if (Kind == TEXT("Grief")) { return XWPersonality::GetTrait(From.Personality, ETendency::Warmth); }   // 念旧情的人更悲痛
		return 1.0f;
	}

	/** 传递：From 因为一件事对 To 恨 / 感恩涨了 Delta，From 的挚友、恋人对 To 跟着厌恶 / 有好感 */
	void SpreadToClose(FXWWorld& World, FPersonHandle From, FPersonHandle To, FName Kind, float Delta)
	{
		FName Echo;
		if (Kind == TEXT("Hatred")) { Echo = TEXT("Dislike"); }
		else if (Kind == TEXT("Gratitude")) { Echo = TEXT("Affection"); }
		if (Echo.IsNone() || Delta <= 0.0f) { return; }
		const FRelationBook* Book = XWNetwork::FindBook(World, FNetNode::Of(From));
		if (!Book) { return; }
		TArray<FPersonHandle> Close;
		for (const FRelationTie& Tie : Book->Ties)
		{
			const FPersonHandle C = Tie.Target.AsPerson();
			if (C.IsSet() && C != To && BondPerson(World, C) && (Tie.HasLabel(TEXT("BestFriend")) || Tie.HasLabel(TEXT("Lover")))) { Close.Add(C); }
		}
		Close.Sort();
		FRelationWriteOptions Options;
		Options.Reason = TEXT("Hearsay");
		Options.By = FNetNode::Of(From);
		for (FPersonHandle C : Close)
		{
			XWNetwork::Add(World, FNetNode::Of(C), Echo, FNetNode::Of(To), Delta * BondParams().SpreadShare, Options);
		}
		if (Kind == TEXT("Gratitude"))   // 恩人的孩子我也有好感
		{
			TArray<FPersonHandle> Kids;
			XWKin::GetChildren(World, To, Kids);
			Kids.Sort();
			for (FPersonHandle K : Kids)
			{
				if (K != From && BondPerson(World, K)) { XWNetwork::Add(World, FNetNode::Of(From), TEXT("Affection"), FNetNode::Of(K), Delta * BondParams().SpreadShare, Options); }
			}
		}
	}

	/** 一行事件规则落到 From → To 身上 */
	void ApplyRow(FXWWorld& World, const FBondEventRow& Row, const FBondContext& Ctx, FPersonHandle From, FNetNode B)
	{
		const FPerson* FromPerson = BondPerson(World, From);
		const FNetNode A = FNetNode::Of(From);
		if (!FromPerson || !B.IsSet() || A == B) { return; }
		const FPersonHandle To = B.AsPerson();
		if (B.Kind == ENetNodeKind::Person)
		{
			const FPerson* ToPerson = World.GetEntities().FindPerson(To);
			if (!ToPerson || ToPerson->IsMonster()) { return; }
		}
		if (!CheckRowCondition(World, Row, Ctx, From, B)) { return; }
		XWDiag::Count(TEXT("RelationEvent"), Row.Id, FromPerson->Civilization.IsSet() ? FromPerson->Civilization.Index : INDEX_NONE);   // 长跑的覆盖表

		if (!Row.Counter.IsNone()) { XWNetwork::AddCount(World, A, B, Row.Counter, FMath::RoundToInt(Row.Amount), Row.MergeTurns); return; }

		const FNetNode By = Row.Causer == EBondWho::Subject ? FNetNode::Of(Ctx.Subject) : Row.Causer == EBondWho::Other ? FNetNode::Of(Ctx.Other)
			: Row.To == EBondWho::King ? FNetNode::Of(Ctx.Other) : (B.Kind == ENetNodeKind::Person ? B : FNetNode());
		if (Row.bLabel) { XWNetwork::SetLabel(World, A, Row.Kind, B, Row.Amount > 0.0f, Row.Id, By); return; }

		FRelationWriteOptions Options;
		Options.Reason = Row.Id;
		Options.By = By;
		Options.MergeTurns = Row.MergeTurns;
		const float Before = XWNetwork::Get(World, A, Row.Kind, B);
		float Amount = Row.Amount * EventFactor(World, From, *FromPerson, Row.Kind);
		XWNetwork::Add(World, A, Row.Kind, B, Amount, Options);
		if (To.IsSet()) { SpreadToClose(World, From, To, Row.Kind, XWNetwork::Get(World, A, Row.Kind, B) - Before); }
	}

	void ApplyEvent(FXWWorld& World, const FString& EventId, const FBondContext& Ctx)
	{
		EnsureBondTables();
		TArray<FPersonHandle> Froms;
		TArray<FNetNode> Tos;
		for (const FBondEventRow& Row : BondEventRows())
		{
			if (Row.Event != EventId) { continue; }
			ResolveWhoPeople(World, Row.From, Ctx, Froms);
			ResolveWho(World, Row.To, Ctx, Tos);
			if (!Row.Experience.IsNone())   // 经历：同一张表里排在关系后面，关系先变
			{
				const FExperienceDef* Def = XWExperience::FindById(Row.Experience);
				if (!ensureMsgf(Def, TEXT("[XW.Bonds] unknown experience %s"), *Row.Experience.ToString())) { continue; }   // 读表时已校验过
				const FPersonHandle Other = Tos.Num() > 0 ? Tos[0].AsPerson() : FPersonHandle();
				for (FPersonHandle From : Froms)
				{
					if (Def && CheckRowCondition(World, Row, Ctx, From, Tos.Num() > 0 ? Tos[0] : FNetNode()))
					{
						XWExperience::Record(World, From, *Def, Other, Ctx.City, Ctx.Civ);
						const FPerson* FP = World.GetEntities().FindPerson(From);
						XWDiag::Count(TEXT("RelationEvent"), Row.Id, FP && FP->Civilization.IsSet() ? FP->Civilization.Index : INDEX_NONE);   // 长跑的覆盖表
					}
				}
				continue;
			}
			for (FPersonHandle From : Froms)
			{
				for (const FNetNode& To : Tos) { ApplyRow(World, Row, Ctx, From, To); }
			}
		}
	}

	void OnBondEvent(FXWWorld& World, const FWorldEvent& Event)
	{
		FBondContext Ctx;
		Ctx.Subject = Event.Person;
		Ctx.Other = Event.Other;
		Ctx.City = Event.City;
		Ctx.Civ = Event.Civ;
		Ctx.OtherCiv = Event.OtherCiv;
		Ctx.God = Event.God;
		Ctx.Count = Event.Count;
		Ctx.Amount = Event.Amount;
		const FString Id = Event.Kind == EWorldEventKind::Chronicle
			? FString(TEXT("Chronicle.")) + GetChronicleKindId(static_cast<EChronicleKind>(Event.ChronicleKind))
			: Event.Kind == EWorldEventKind::EdictDone ? FString(TEXT("EdictDone.")) + Event.Id.ToString()   // 敕令办成按敕令分
			: FString(GetWorldEventKindId(Event.Kind));
		ApplyEvent(World, Id, Ctx);
	}

	/** 隔代恩怨：人死时（死人的关系簿清掉之前），他对活人的恨 ≥ `InheritHateLine`，
	 *  按「恨 × InheritHateShare」写给他每个活着的子女对同一个人的恨，来源记「父辈的恩怨」；子女再死时同样传，所以每代自然打折 */
	void InheritFeuds(FXWWorld& World, FPersonHandle Dead)
	{
		const FBondsParams& P = BondParams();
		const FRelationBook* Book = XWNetwork::FindBook(World, FNetNode::Of(Dead));
		if (!Book || P.InheritHateShare <= 0.0f) { return; }
		TArray<FPersonHandle> Children;
		XWKin::GetChildren(World, Dead, Children);
		if (Children.Num() == 0) { return; }
		TArray<TPair<FPersonHandle, float>> Feuds;
		for (const FRelationTie& Tie : Book->Ties)
		{
			if (Tie.Target.Kind != ENetNodeKind::Person || !World.GetEntities().FindPerson(Tie.Target.AsPerson())) { continue; }
			const float Hate = Tie.Get(TEXT("Hatred"));
			if (Hate >= P.InheritHateLine) { Feuds.Emplace(Tie.Target.AsPerson(), Hate); }
		}
		FRelationWriteOptions Options;
		Options.Reason = TEXT("InheritedFeud");
		Options.By = FNetNode::Of(Dead);
		for (FPersonHandle Child : Children)
		{
			if (!BondPerson(World, Child)) { continue; }
			for (const TPair<FPersonHandle, float>& F : Feuds)
			{
				if (F.Key == Child) { continue; }
				XWNetwork::Add(World, FNetNode::Of(Child), TEXT("Hatred"), FNetNode::Of(F.Key), F.Value * P.InheritHateShare, Options);
			}
		}
	}

	void OnBondDeath(FXWWorld& World, FPersonHandle Dead, FPersonHandle Slayer, FName Cause)
	{
		const FPerson* DeadPerson = World.GetEntities().FindPerson(Dead);
		if (!DeadPerson) { return; }
		FBondContext Ctx;
		Ctx.Subject = Dead;
		Ctx.Other = Slayer;
		if (DeadPerson->IsMonster())   // 怪物被杀（献上的不算）：表里只有经历「杀过怪物」听它
		{
			if (Slayer.IsSet() && Cause != TEXT("Sacrifice")) { ApplyEvent(World, TEXT("MonsterSlain"), Ctx); }
			return;
		}
		ApplyEvent(World, TEXT("Death"), Ctx);
		if (Cause == TEXT("Sacrifice")) { ApplyEvent(World, TEXT("Sacrifice"), Ctx); }
		InheritFeuds(World, Dead);
	}

	/** 信号（如出生 Born）：事件表里写 Signal.<信号名>；Civ = 当事人的文明 */
	void OnBondSignal(FXWWorld& World, const FString& Signal, FPersonHandle Subject)
	{
		const FPerson* P = World.GetEntities().FindPerson(Subject);
		if (!P || P->IsMonster()) { return; }
		FBondContext Ctx;
		Ctx.Subject = Subject;
		Ctx.Civ = P->Civilization;
		ApplyEvent(World, FString(TEXT("Signal.")) + Signal, Ctx);
	}

	FXWEventListenerRegistrar GBondListener(&OnBondEvent, &OnBondSignal, &OnBondDeath);

	// ------------------------------------------------------------------
	// 性向
	// ------------------------------------------------------------------

	FSameSexCustomLookup& SameSexLookup() { static FSameSexCustomLookup L = nullptr; return L; }

	/** 从句柄推一个 [0, 1) 的数（同 `XWAging` 的做法）：同一个人永远一样，不动随机流 */
	float OrientHash(FPersonHandle Handle, int32 Salt)
	{
		const uint32 H = HashCombine(GetTypeHash(Handle), ::GetTypeHash(Salt * 2654435761u + 0x5BD1E995u));
		return (H % 1000000u) / 1000000.0f;
	}

	FNetNode AttractNode(EGender Gender)
	{
		const FName Id = Gender == EGender::Female ? FName(TEXT("Attract.Female")) : FName(TEXT("Attract.Male"));
		const int32 Index = XWInterests::Find(Id);
		ensureMsgf(Index != INDEX_NONE, TEXT("[XW.Bonds] unknown interest %s"), *Id.ToString());
		return FNetNode::OfInterest(Index);
	}

	/** 存下的性向；没定过 = Undecided */
	ESexualOrientation StoredOrientation(const FXWWorld& World, const FPerson& P, FPersonHandle H)
	{
		const FRelationTie* ToMale = XWNetwork::FindTie(World, FNetNode::Of(H), AttractNode(EGender::Male));
		const FRelationTie* ToFemale = XWNetwork::FindTie(World, FNetNode::Of(H), AttractNode(EGender::Female));
		if (!ToMale || !ToFemale) { return ESexualOrientation::Undecided; }
		const bool bMale = ToMale->Get(TEXT("Attraction")) > 0.0f, bFemale = ToFemale->Get(TEXT("Attraction")) > 0.0f;
		if (bMale && bFemale) { return ESexualOrientation::Bi; }
		if (!bMale && !bFemale) { return ESexualOrientation::Ace; }
		const bool bSameSex = (P.Gender == EGender::Male) == bMale;
		return bSameSex ? ESexualOrientation::Homo : ESexualOrientation::Hetero;
	}

	/** 养父母是同性伴侣吗 */
	bool SameSexParents(const FXWWorld& World, FPersonHandle H)
	{
		TArray<FPersonHandle> Parents;
		XWKin::GetAdoptiveParents(World, H, Parents);
		if (Parents.Num() < 2) { return false; }
		const FPerson* A = World.GetEntities().FindPerson(Parents[0]);
		const FPerson* B = World.GetEntities().FindPerson(Parents[1]);
		return A && B && A->Gender == B->Gender;
	}

	/** 照现在的八维、长大的国、父母掷一份性向（成年那一刻定） */
	ESexualOrientation RollOrientation(const FXWWorld& World, const FPerson& P, FPersonHandle H)
	{
		const FBondsParams& Pa = BondParams();
		float Hetero = Pa.OrientHetero, Bi = Pa.OrientBi, Homo = Pa.OrientHomo;
		const float Ace = Pa.OrientAce;
		float Queer = 1.0f;
		const float* F = P.Personality.Functions;
		if (F[static_cast<int32>(ECognitiveFunction::Se)] >= Pa.OrientHighLine || F[static_cast<int32>(ECognitiveFunction::Ne)] >= Pa.OrientHighLine) { Queer *= Pa.OrientExtravertPerceiving; }
		if (SameSexLookup())
		{
			const int32 Custom = SameSexLookup()(World, P.Civilization);
			if (Custom == 1) { Queer *= Pa.OrientAllowed; }
			else if (Custom == 0) { Queer *= Pa.OrientForbidden; }
		}
		if (SameSexParents(World, H)) { Queer *= Pa.OrientSameSexParents; }
		const float Moved = (Bi + Homo) * (Queer - 1.0f);   // 双性、同性多出来（或少了）的从异性里挪
		Bi *= Queer;
		Homo *= Queer;
		Hetero = FMath::Max(0.0f, Hetero - Moved);
		if (F[static_cast<int32>(ECognitiveFunction::Si)] >= Pa.OrientHighLine) { Hetero *= Pa.OrientIntrovertSensing; }
		const float Sum = Hetero + Bi + Homo + Ace;
		if (Sum <= 0.0f) { return ESexualOrientation::Hetero; }
		const float Roll = OrientHash(H, 17) * Sum;
		if (Roll < Hetero) { return ESexualOrientation::Hetero; }
		if (Roll < Hetero + Bi) { return ESexualOrientation::Bi; }
		if (Roll < Hetero + Bi + Homo) { return ESexualOrientation::Homo; }
		return ESexualOrientation::Ace;
	}

	/** 到了情爱的年纪还没定的定下来（年头相处之前；18 岁那年定） */
	void DecideOrientations(FXWWorld& World)
	{
		TArray<FPersonHandle> People;
		World.GetEntities().GetAllPeople(People);   // 注册表序：确定
		for (FPersonHandle H : People)
		{
			const FPerson* P = BondPerson(World, H);
			if (!P || P->bProtagonist || !XWLifeStage::IsRomanceAge(*P) || StoredOrientation(World, *P, H) != ESexualOrientation::Undecided) { continue; }
			XWBonds::SetOrientation(World, H, RollOrientation(World, *P, H), TEXT("ComingOfAge"));
		}
	}

	/** 挚友反目：挚友撤掉的那一刻（好感跌到 20 以下）互相恨、竞争补到线（对头不另存） */
	void FallOut(FXWWorld& World, FNetNode A, FNetNode B)
	{
		const FBondsParams& Pa = BondParams();
		FRelationWriteOptions Options;
		Options.Reason = TEXT("FellOut");
		for (const TPair<FNetNode, FNetNode>& Pair : { TPair<FNetNode, FNetNode>(A, B), TPair<FNetNode, FNetNode>(B, A) })
		{
			Options.By = Pair.Value;
			XWNetwork::Add(World, Pair.Key, TEXT("Hatred"), Pair.Value, Pa.FallOutResentment, Options);
			const float Rivalry = XWNetwork::Get(World, Pair.Key, TEXT("Rivalry"), Pair.Value);
			if (Rivalry < Pa.FallOutRivalry) { XWNetwork::Add(World, Pair.Key, TEXT("Rivalry"), Pair.Value, Pa.FallOutRivalry - Rivalry, Options); }
		}
		FWorldEvent E;
		E.Kind = EWorldEventKind::FellOut;
		E.Person = A.AsPerson();
		E.Other = B.AsPerson();
		XWEvents::Note(World, MoveTemp(E));
	}

	// ------------------------------------------------------------------
	// 每年
	// ------------------------------------------------------------------

	constexpr int32 MergeAlways = 1 << 20;

	/** 同一个家：配偶、父母子女、兄弟姐妹（相处的场合之一） */
	bool SameHome(const FXWWorld& World, FPersonHandle A, FPersonHandle B)
	{
		if (XWKin::GetSpouse(World, A) == B || XWKin::GetFather(World, A) == B || XWKin::GetMother(World, A) == B
			|| XWKin::GetFather(World, B) == A || XWKin::GetMother(World, B) == A) { return true; }
		TArray<FPersonHandle> Siblings;
		XWKin::GetSiblings(World, A, Siblings);
		return Siblings.Contains(B);
	}

	/** 同城住一年：按合拍度涨好感或厌恶，单靠相处最高到 TogetherCap；同工作、同一个家再叠倍数、封顶 TogetherCloseCap */
	void TickTogether(FXWWorld& World)
	{
		const FBondsParams& P = BondParams();
		TArray<FCityHandle> Cities;
		World.GetCities().GetAllCities(Cities);
		FRelationWriteOptions Options;
		Options.Reason = TEXT("Together");
		Options.MergeTurns = MergeAlways;
		// 按城分组：同城的人一起过日子
		TArray<TPair<FCityHandle, TArray<FPersonHandle>>> Groups;
		for (FCityHandle CityHandle : Cities) { if (const FCity* City = World.GetCities().Find(CityHandle)) { Groups.Emplace(CityHandle, City->Citizens); } }
		for (const TPair<FCityHandle, TArray<FPersonHandle>>& Group : Groups)
		{
			const FCityHandle CityHandle = Group.Key;
			const TArray<FPersonHandle>& People = Group.Value;
			TMap<FPersonHandle, FDistrictHandle> WorkAt;   // 在哪个区域工作（同工作）
			TArray<FDistrictHandle> Districts;
			if (CityHandle.IsSet()) { World.GetDistricts().GetDistrictsOf(CityHandle, Districts); }
			for (FDistrictHandle DH : Districts)
			{
				if (const FDistrict* D = World.GetDistricts().Find(DH)) { for (FPersonHandle S : D->Workers) { WorkAt.Add(S, DH); } }
			}
			for (FPersonHandle A : People)
			{
				const FPerson* PA = BondPerson(World, A);
				if (!PA) { continue; }
				for (FPersonHandle B : People)
				{
					const FPerson* PB = BondPerson(World, B);
					if (A == B || !PB) { continue; }
					const float Affinity = XWBonds::GetTypeAffinity(PA->Personality.Type, PB->Personality.Type);
					if (FMath::IsNearlyZero(Affinity)) { continue; }
					const FName Kind = Affinity > 0.0f ? FName(TEXT("Affection")) : FName(TEXT("Dislike"));
					const FDistrictHandle* WA = WorkAt.Find(A);
					const FDistrictHandle* WB = WorkAt.Find(B);
					const bool bWork = WA && WB && *WA == *WB;
					const bool bHome = SameHome(World, A, B);
					const float Times = 1.0f + (bWork ? P.TogetherWorkBonus : 0.0f) + (bHome ? P.TogetherHomeBonus : 0.0f);
					const float Cap = bWork || bHome ? P.TogetherCloseCap : P.TogetherCap;
					const float Social = FMath::Abs(Affinity) * XWPersonality::GetTrait(PA->Personality, ETendency::Extraversion) * Times;
					const float Now = XWNetwork::Get(World, FNetNode::Of(A), Kind, FNetNode::Of(B));
					const float Gain = FMath::Min(P.TogetherPerYear * Social, Cap - Now);
					if (Gain > 0.0f) { XWNetwork::Add(World, FNetNode::Of(A), Kind, FNetNode::Of(B), Gain, Options); }
					if (Affinity > 0.0f)   // 合得来的人住久了也互相信任（住久了能自己成朋友）
					{
						const float TrustNow = XWNetwork::Get(World, FNetNode::Of(A), TEXT("Trust"), FNetNode::Of(B));
						const float TrustGain = FMath::Min(P.TogetherTrustPerYear * Social, Cap - TrustNow);
						if (TrustGain > 0.0f) { XWNetwork::Add(World, FNetNode::Of(A), TEXT("Trust"), FNetNode::Of(B), TrustGain, Options); }
					}
					else   // 合不来的人住久了信任往下掉：涨的 TogetherDistrustShare 倍，最低到 0（关系网络的值在 0 ~ 100；合不来的感觉由厌恶、恨表现，信任不往负走）
					{
						const float TrustNow = XWNetwork::Get(World, FNetNode::Of(A), TEXT("Trust"), FNetNode::Of(B));
						const float TrustLoss = FMath::Min(P.TogetherTrustPerYear * P.TogetherDistrustShare * Social, TrustNow);
						if (TrustLoss > 0.0f) { XWNetwork::Add(World, FNetNode::Of(A), TEXT("Trust"), FNetNode::Of(B), -TrustLoss, Options); }
					}
				}
			}
		}
	}

	/** 双方好感都过线、我对他合拍度够、我被他吸引（性向）：爱慕每年涨 */
	void TickLove(FXWWorld& World)
	{
		const FBondsParams& P = BondParams();
		FRelationWriteOptions Options;
		Options.Reason = TEXT("Attraction");
		Options.MergeTurns = MergeAlways;
		TArray<FNetNode> Subjects;
		XWNetwork::GetSubjects(World, Subjects);
		for (const FNetNode& S : Subjects)
		{
			const FPerson* PA = BondPerson(World, S.AsPerson());
			const FRelationBook* Book = PA ? XWNetwork::FindBook(World, S) : nullptr;
			if (!Book) { continue; }
			TArray<FNetNode> Targets;
			for (const FRelationTie& Tie : Book->Ties) { if (Tie.Target.Kind == ENetNodeKind::Person) { Targets.Add(Tie.Target); } }
			for (const FNetNode& T : Targets)
			{
				const FPerson* PB = BondPerson(World, T.AsPerson());
				if (!PB) { continue; }
				// 读有效好感（含社会规则的修正，比如同信仰 +10）
				if (XWBonds::GetEffective(World, S.AsPerson(), TEXT("Affection"), T.AsPerson()) < P.LoveNeedAffection
					|| XWBonds::GetEffective(World, T.AsPerson(), TEXT("Affection"), S.AsPerson()) < P.LoveNeedAffection) { continue; }
				if (XWBonds::GetTypeAffinity(PA->Personality.Type, PB->Personality.Type) < P.LoveNeedAffinity) { continue; }
					if (!XWBonds::IsAttracted(World, S.AsPerson(), T.AsPerson())) { continue; }   // 性向：只朝被吸引的性别涨
				if (!XWLifeStage::IsRomanceAge(*PA) || !XWLifeStage::IsRomanceAge(*PB)) { continue; }   // 爱慕 18 岁起
				XWNetwork::Add(World, S, TEXT("Love"), T, P.LovePerYear, Options);
			}
		}
	}

	bool TermHolds(const FXWWorld& World, const FBondTerm& Term, FNetNode A, FNetNode B)
	{
		const float V = Term.bCounter ? static_cast<float>(XWNetwork::GetCount(World, A, B, Term.What)) : XWNetwork::Get(World, A, Term.What, B);
		return Term.bAtLeast ? V >= Term.Value : V < Term.Value;
	}

	bool RuleMet(const FXWWorld& World, const FBondRuleRow& Rule, FNetNode A, FNetNode B)
	{
		for (const FBondTerm& T : Rule.Need) { if (!TermHolds(World, T, A, B)) { return false; } }
		if (Rule.Also.Num() > 0 && !Rule.Also.ContainsByPredicate([&](const FBondTerm& T) { return TermHolds(World, T, A, B); })) { return false; }
		for (const FBondTerm& T : Rule.Unless) { if (TermHolds(World, T, A, B)) { return false; } }
		return true;
	}

	bool RuleCleared(const FXWWorld& World, const FBondRuleRow& Rule, FNetNode A, FNetNode B)
	{
		return Rule.Clear.ContainsByPredicate([&](const FBondTerm& T) { return TermHolds(World, T, A, B); });
	}

	/** 身份：过线设上、过撤销线撤掉；对称的两边都满足才设上，任一边过撤销线就撤；对象死了不再变 */
	void TickBondLabels(FXWWorld& World)
	{
		TArray<FNetNode> Subjects;
		XWNetwork::GetSubjects(World, Subjects);
		for (const FBondRuleRow& Rule : BondRuleRows())
		{
			for (const FNetNode& S : Subjects)
			{
				const FRelationBook* Book = BondPerson(World, S.AsPerson()) ? XWNetwork::FindBook(World, S) : nullptr;
				if (!Book) { continue; }
				TArray<FNetNode> Targets;
				for (const FRelationTie& Tie : Book->Ties) { if (Tie.Target.Kind == ENetNodeKind::Person) { Targets.Add(Tie.Target); } }
				for (const FNetNode& T : Targets)
				{
					if (!BondPerson(World, T.AsPerson())) { continue; }
					if (Rule.bSymmetric && !(S < T)) { continue; }   // 对称的每对只看一次（两边一起写）
					const bool bHas = XWNetwork::HasLabel(World, S, Rule.Bond, T);
					const bool bMet = RuleMet(World, Rule, S, T) && (!Rule.bSymmetric || RuleMet(World, Rule, T, S));
					const bool bCleared = RuleCleared(World, Rule, S, T) || (Rule.bSymmetric && RuleCleared(World, Rule, T, S));
					if (!bHas && bMet)
					{
						XWNetwork::SetLabel(World, S, Rule.Bond, T, true, TEXT("Bond"));
						if (Rule.Bond == TEXT("Lover"))   // 成了恋人（发世界事件 BecameLovers）
						{
							FWorldEvent E;
							E.Kind = EWorldEventKind::BecameLovers;
							E.Person = S.AsPerson();
							E.Other = T.AsPerson();
							XWEvents::Note(World, MoveTemp(E));
						}
					}
					else if (bHas && bCleared)
					{
						const bool bFallOut = Rule.Bond == TEXT("BestFriend");   // 挚友撤掉就是反目
						XWNetwork::SetLabel(World, S, Rule.Bond, T, false, bFallOut ? FName(TEXT("FellOut")) : FName(TEXT("Bond")));
						if (bFallOut) { FallOut(World, S, T); }
					}
				}
			}
		}
	}

	bool SocialConditionHolds(const FXWWorld& World, ESocialCondition Condition, const FPerson& S, const FPerson& T)
	{
		switch (Condition)
		{
		case ESocialCondition::SameGod: return S.MainGod.IsSet() && S.MainGod == T.MainGod;
		case ESocialCondition::DifferentGod: return S.MainGod.IsSet() && T.MainGod.IsSet() && S.MainGod != T.MainGod;
		case ESocialCondition::SamePathway: return !S.GetLatestPathway().IsNone() && S.GetLatestPathway() == T.GetLatestPathway();
		case ESocialCondition::TargetRankAbove2: return static_cast<int32>(T.Rank) >= static_cast<int32>(S.Rank) + 2;
		case ESocialCondition::AtWar: return S.Civilization.IsSet() && T.Civilization.IsSet() && S.Civilization != T.Civilization && XWRelations::IsAtWar(World.GetEntities(), S.Civilization, T.Civilization);
		default: return false;
		}
	}
}

const TCHAR* GetOrientationId(ESexualOrientation Orientation)
{
	static const TCHAR* Ids[static_cast<int32>(ESexualOrientation::Num)] = { TEXT("Undecided"), TEXT("Hetero"), TEXT("Homo"), TEXT("Bi"), TEXT("Ace") };
	return static_cast<int32>(Orientation) < static_cast<int32>(ESexualOrientation::Num) ? Ids[static_cast<int32>(Orientation)] : TEXT("None");
}

namespace XWBonds
{
FName GetTypeRelation(FName MyType, FName OtherType)
{
	EnsureBondTables();
	const TMap<FName, FName>* Line = BondTypeRelations().Find(MyType);
	const FName* Rel = Line ? Line->Find(OtherType) : nullptr;
	return Rel ? *Rel : NAME_None;
}

float GetTypeAffinity(FName MyType, FName OtherType)
{
	const FName Rel = GetTypeRelation(MyType, OtherType);
	const float* Aff = Rel.IsNone() ? nullptr : BondRelationAffinity().Find(Rel);
	return Aff ? *Aff : 0.0f;
}

float GetCare(const FXWWorld& World, FPersonHandle Subject, FPersonHandle Target)
{
	const FPerson* P = World.GetEntities().FindPerson(Subject);
	const FRelationTie* Tie = P ? XWNetwork::FindTie(World, FNetNode::Of(Subject), FNetNode::Of(Target)) : nullptr;
	TArray<FPersonHandle> Adoptive;
	XWKin::GetAdoptiveParents(World, Target, Adoptive);
	const bool bMyChild = P && (XWKin::GetFather(World, Target) == Subject || XWKin::GetMother(World, Target) == Subject || Adoptive.Contains(Subject));   // 父母对子女不一定有一条关系；养子女也算
	if (!Tie && !bMyChild) { return 0.0f; }
	const FBondsParams& Pa = XWParams::Get<FBondsParams>();
	float Care = Tie ? Tie->Get(TEXT("Affection")) : 0.0f;
	if (bMyChild || (Tie && (Tie->HasLabel(TEXT("Lover")) || Tie->HasLabel(TEXT("BestFriend")) || Tie->HasLabel(TEXT("Spouse")) || Tie->HasLabel(TEXT("Father")) || Tie->HasLabel(TEXT("Mother"))
		|| Tie->HasLabel(TEXT("Adoptive")) || Tie->HasLabel(TEXT("SwornSibling")) || Tie->HasLabel(TEXT("Soulmate"))))) { Care += Pa.CareCloseBonus; }   // 配偶、父母子女算至亲；结义、挚爱、养父母也算
	else if (Tie->HasLabel(TEXT("Friend"))) { Care += Pa.CareFriendBonus; }
	return Care * XWPersonality::GetTrait(P->Personality, ETendency::Warmth);
}

float GetHate(const FXWWorld& World, FPersonHandle Subject, FPersonHandle Target)
{
	return GetEffective(World, Subject, TEXT("Hatred"), Target);   // 只有一种恨（Hatred）
}

float GetGrudge(const FXWWorld& World, FPersonHandle Subject, FPersonHandle Target)
{
	const FPerson* P = World.GetEntities().FindPerson(Subject);
	const FRelationTie* Tie = P ? XWNetwork::FindTie(World, FNetNode::Of(Subject), FNetNode::Of(Target)) : nullptr;
	if (!Tie) { return 0.0f; }
	const FBondsParams& Pa = XWParams::Get<FBondsParams>();
	float Grudge = GetHate(World, Subject, Target);
	if (Tie->Get(TEXT("Hatred")) >= Pa.NemesisHatred || Tie->HasLabel(TEXT("BloodFeud"))) { Grudge += Pa.GrudgeFeudBonus; }   // 宿敌不另存，读恨到线
	return Grudge * XWPersonality::GetTrait(P->Personality, ETendency::Vengeance);
}

float GetEffective(const FXWWorld& World, FPersonHandle Subject, FName Kind, FPersonHandle Target)
{
	EnsureBondTables();
	float Value = XWNetwork::Get(World, FNetNode::Of(Subject), Kind, FNetNode::Of(Target));
	const FPerson* S = World.GetEntities().FindPerson(Subject);
	const FPerson* T = World.GetEntities().FindPerson(Target);
	if (S && T)
	{
		for (const FSocialRuleRow& Rule : BondSocialRows())
		{
			if (Rule.Kind == Kind && SocialConditionHolds(World, Rule.Condition, *S, *T)) { Value += Rule.Amount; }
		}
	}
	return FMath::Clamp(Value, 0.0f, 100.0f);
}

void DescribePair(const FXWWorld& World, FPersonHandle Subject, FPersonHandle Target, TArray<FString>& OutLines)
{
	EnsureBondTables();
	const FPerson* S = World.GetEntities().FindPerson(Subject);
	const FPerson* T = World.GetEntities().FindPerson(Target);
	if (!S || !T) { OutLines.Add(TEXT("both must be alive")); return; }
	const FName Rel = GetTypeRelation(S->Personality.Type, T->Personality.Type);
	OutLines.Add(FString::Printf(TEXT("%s (%s) -> %s (%s): type relation %s (%s), affinity %+.1f | grudge %.2f, sociability %.2f, warmth %.2f"),
		*S->Name, *S->Personality.GetLetters(), *T->Name, *T->Personality.GetLetters(), *Rel.ToString(),
		Rel.IsNone() ? TEXT("-") : *XWData::Text(TEXT("TypeRelationKinds"), Rel.ToString(), TEXT("Name")),
		GetTypeAffinity(S->Personality.Type, T->Personality.Type), XWPersonality::GetTrait(S->Personality, ETendency::Vengeance),
		XWPersonality::GetTrait(S->Personality, ETendency::Extraversion), XWPersonality::GetTrait(S->Personality, ETendency::Warmth)));
	for (const FSocialRuleRow& Rule : BondSocialRows())
	{
		if (SocialConditionHolds(World, Rule.Condition, *S, *T))
		{
			OutLines.Add(FString::Printf(TEXT("  social rule %s: %s %+.0f"), *Rule.Id.ToString(), *Rule.Kind.ToString(), Rule.Amount));
		}
	}
}

void TickYearTogether(FXWWorld& World)
{
	EnsureBondTables();
	DecideOrientations(World);   // 性向：成年了还没定的先定
	TickTogether(World);
	TickLove(World);
}

void TickYearBonds(FXWWorld& World)
{
	EnsureBondTables();
	TickBondLabels(World);
}

ESexualOrientation GetOrientation(const FXWWorld& World, FPersonHandle Person)
{
	const FPerson* P = World.GetEntities().FindPerson(Person);
	if (!P || P->IsMonster() || P->bProtagonist) { return ESexualOrientation::Ace; }   // 主角无性
	const ESexualOrientation Stored = StoredOrientation(World, *P, Person);
	return Stored != ESexualOrientation::Undecided ? Stored : RollOrientation(World, *P, Person);
}

void SetOrientation(FXWWorld& World, FPersonHandle Person, ESexualOrientation Orientation, FName Reason)
{
	const FPerson* P = World.GetEntities().FindPerson(Person);
	if (!P || Orientation == ESexualOrientation::Undecided || Orientation == ESexualOrientation::Num) { return; }
	const bool bLikesSame = Orientation == ESexualOrientation::Homo || Orientation == ESexualOrientation::Bi;
	const bool bLikesOther = Orientation == ESexualOrientation::Hetero || Orientation == ESexualOrientation::Bi;
	const bool bMale = P->Gender == EGender::Male;
	XWNetwork::SetValue(World, FNetNode::Of(Person), TEXT("Attraction"), AttractNode(EGender::Male), (bMale ? bLikesSame : bLikesOther) ? 100.0f : 0.0f, Reason);
	XWNetwork::SetValue(World, FNetNode::Of(Person), TEXT("Attraction"), AttractNode(EGender::Female), (bMale ? bLikesOther : bLikesSame) ? 100.0f : 0.0f, Reason);
}

bool IsAttracted(const FXWWorld& World, FPersonHandle From, FPersonHandle To)
{
	const FPerson* A = World.GetEntities().FindPerson(From);
	const FPerson* B = World.GetEntities().FindPerson(To);
	if (!A || !B || From == To || A->IsMonster() || B->IsMonster()) { return false; }
	switch (GetOrientation(World, From))
	{
	case ESexualOrientation::Bi: return true;
	case ESexualOrientation::Hetero: return A->Gender != B->Gender;
	case ESexualOrientation::Homo: return A->Gender == B->Gender;
	default: return false;
	}
}

void SetSameSexCustomLookup(FSameSexCustomLookup Lookup) { SameSexLookup() = Lookup; }

void DescribeWorld(const FXWWorld& World, TArray<FString>& OutLines)
{
	int32 Books = 0, Ties = 0, PersonTies = 0, Sources = 0, Archived = 0;
	TMap<FName, int32> Labels;
	TMap<FName, int32> ValueCount;
	TMap<FName, float> ValueSum;
	TArray<FNetNode> Subjects;
	World.Network.Books.GetKeys(Subjects);
	Subjects.Sort();   // 浮点累加要定序：按主体排（读档后映射的顺序会变，CS-10-01）
	for (const FNetNode& Subject : Subjects)
	{
		++Books;
		for (const FRelationTie& Tie : World.Network.Books.FindChecked(Subject).Ties)
		{
			++Ties;
			PersonTies += Tie.Target.Kind == ENetNodeKind::Person ? 1 : 0;
			Sources += Tie.Recent.Num();
			for (const FName& L : Tie.Labels) { ++Labels.FindOrAdd(L); }
			for (const FRelationValue& V : Tie.Values)
			{
				if (V.Value <= 0.0f) { continue; }
				++ValueCount.FindOrAdd(V.Kind);
				ValueSum.FindOrAdd(V.Kind) += V.Value;
			}
		}
	}
	for (const TPair<FNetNode, FRelationBook>& Pair : World.Network.Books) { for (const FRelationTie& T : Pair.Value.Ties) { Archived += T.ArchivedCount; } }   // 来源超过上限丢掉的笔数
	OutLines.Add(FString::Printf(TEXT("Network: %d books, %d ties (%d toward people), %d recent sources, %d archived"), Books, Ties, PersonTies, Sources, Archived));
	FString LabelLine;
	TArray<FName> LabelKeys;
	Labels.GetKeys(LabelKeys);
	LabelKeys.Sort(FNameLexicalLess());
	for (const FName& K : LabelKeys) { LabelLine += FString::Printf(TEXT("%s%s %d"), LabelLine.IsEmpty() ? TEXT("") : TEXT(", "), *K.ToString(), Labels[K]); }
	OutLines.Add(TEXT("Network bonds: ") + (LabelLine.IsEmpty() ? FString(TEXT("none")) : LabelLine));
	FString ValueLine;
	TArray<FName> ValueKeys;
	ValueCount.GetKeys(ValueKeys);
	ValueKeys.Sort(FNameLexicalLess());
	for (const FName& K : ValueKeys) { ValueLine += FString::Printf(TEXT("%s%s %d (avg %.1f)"), ValueLine.IsEmpty() ? TEXT("") : TEXT(", "), *K.ToString(), ValueCount[K], ValueSum[K] / ValueCount[K]); }
	OutLines.Add(TEXT("Network values: ") + (ValueLine.IsEmpty() ? FString(TEXT("none")) : ValueLine));
}
}
