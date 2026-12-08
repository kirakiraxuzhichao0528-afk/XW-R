// Copyright Epic Games, Inc. All Rights Reserved.

#include "World/Offices.h"

#include "Core/XWLog.h"
#include "Core/XWData.h"
#include "Core/XWParams.h"
#include "Core/XWText.h"
#include "Entity/CityRegistry.h"
#include "Entity/EntityRegistry.h"
#include "Entity/LifeStage.h"
#include "World/Aging.h"
#include "World/Captives.h"
#include "World/Chronicle.h"
#include "Entity/GodRegistry.h"
#include "Entity/GodTypes.h"
#include "World/Governor.h"
#include "World/Institutions.h"
#include "World/Kin.h"
#include "World/Modifiers.h"
#include "World/Family.h"
#include "World/Network.h"
#include "World/Policies.h"
#include "World/Regime.h"
#include "World/Territory.h"
#include "World/WorldEvents.h"
#include "World/XWWorld.h"
#include "World/CityYields.h"
#include "Entity/CityTypes.h"

const TCHAR* GetAppointOfficeResultName(EAppointOfficeResult Result)
{
	switch (Result)
	{
	case EAppointOfficeResult::Ok:           return XWText::Ptr(TEXT("Enum.EAppointOfficeResult.Ok"));
	case EAppointOfficeResult::NoOffice:     return XWText::Ptr(TEXT("Enum.EAppointOfficeResult.NoOffice"));
	case EAppointOfficeResult::Locked:       return XWText::Ptr(TEXT("Enum.EAppointOfficeResult.Locked"));
	case EAppointOfficeResult::Full:         return XWText::Ptr(TEXT("Enum.EAppointOfficeResult.Full"));
	case EAppointOfficeResult::BadPerson:    return XWText::Ptr(TEXT("Enum.EAppointOfficeResult.BadPerson"));
	case EAppointOfficeResult::NotInCapital: return XWText::Ptr(TEXT("Enum.EAppointOfficeResult.NotInCapital"));
	case EAppointOfficeResult::NotAdult:     return XWText::Ptr(TEXT("Enum.EAppointOfficeResult.NotAdult"));
	case EAppointOfficeResult::OtherCiv:     return XWText::Ptr(TEXT("Enum.EAppointOfficeResult.OtherCiv"));
	case EAppointOfficeResult::IsRuler:      return XWText::Ptr(TEXT("Enum.EAppointOfficeResult.IsRuler"));
	case EAppointOfficeResult::AlreadyHolds: return XWText::Ptr(TEXT("Enum.EAppointOfficeResult.AlreadyHolds"));
	case EAppointOfficeResult::TooOld:       return XWText::Ptr(TEXT("Enum.EAppointOfficeResult.TooOld"));
	default:                                 return TEXT("?");
	}
}

const TCHAR* GetReplaceOfficerResultName(EReplaceOfficerResult Result)
{
	switch (Result)
	{
	case EReplaceOfficerResult::Ok:        return XWText::Ptr(TEXT("Enum.EReplaceOfficerResult.Ok"));
	case EReplaceOfficerResult::NoOffice:  return XWText::Ptr(TEXT("Enum.EReplaceOfficerResult.NoOffice"));
	case EReplaceOfficerResult::BadPerson: return XWText::Ptr(TEXT("Enum.EReplaceOfficerResult.BadPerson"));
	case EReplaceOfficerResult::NotInCity: return XWText::Ptr(TEXT("Enum.EReplaceOfficerResult.NotInCity"));
	default:                               return XWText::Ptr(TEXT("Enum.EReplaceOfficerResult.Default"));
	}
}

const TCHAR* GetOfficeLineId(EOfficeLine Line)
{
	switch (Line)
	{
	case EOfficeLine::Civil:    return TEXT("Civil");
	case EOfficeLine::Military: return TEXT("Military");
	case EOfficeLine::Governor: return TEXT("Governor");
	case EOfficeLine::Envoy:    return TEXT("Envoy");
	default:                    return TEXT("?");
	}
}

namespace XWOffices
{

namespace
{
	// --- 表 ---

	TArray<FOfficeDef>& OfficeRows() { static TArray<FOfficeDef> A; return A; }
	TArray<FOfficeGradeDef>& GradeRows() { static TArray<FOfficeGradeDef> A; return A; }
	bool& OfficesLoaded() { static bool bValue = false; return bValue; }
	bool& GradesLoaded() { static bool bValue = false; return bValue; }
	TArray<FPeerageDef>& PeerRows() { static TArray<FPeerageDef> A; return A; }
	bool& PeersLoaded() { static bool bValue = false; return bValue; }

	void LoadOffices(TArray<FString>& OutErrors)
	{
		TArray<FOfficeDef> Out;
		FXWCsvTable T;
		if (XWData::LoadCsv(TEXT("Offices.csv"), { TEXT("Id"), TEXT("Institution"), TEXT("Grade"), TEXT("Junior"), TEXT("Seats"), TEXT("Head"), TEXT("Line") }, T, OutErrors))
		{
			for (int32 Row = 0; Row < T.Rows.Num(); ++Row)
			{
				FOfficeDef& D = Out.AddDefaulted_GetRef();
				D.Id = FName(T.Get(Row, T.FindColumn(TEXT("Id"))));
				D.Institution = FName(T.Get(Row, T.FindColumn(TEXT("Institution"))));
				D.Grade = FCString::Atoi(*T.Get(Row, T.FindColumn(TEXT("Grade"))));
				D.bJunior = T.Get(Row, T.FindColumn(TEXT("Junior"))) == TEXT("Yes");
				const FString Seats = T.Get(Row, T.FindColumn(TEXT("Seats")));
				D.Seats = Seats == TEXT("City") ? FOfficeDef::SeatsPerCity : Seats == TEXT("Civ") ? FOfficeDef::SeatsPerCiv : FCString::Atoi(*Seats);
				D.bHead = T.Get(Row, T.FindColumn(TEXT("Head"))) == TEXT("Yes");
				if (!XWData::FindEnumByName(T.Get(Row, T.FindColumn(TEXT("Line"))), &GetOfficeLineId, D.Line)) { OutErrors.Add(T.Where(Row, TEXT("Line")) + TEXT(" unknown line")); }
				D.DisplayName = XWData::Text(TEXT("Offices"), D.Id.ToString(), TEXT("Name"), &OutErrors);
				if (D.Grade < 1 || D.Grade > 10) { OutErrors.Add(T.Where(Row, TEXT("Grade")) + TEXT(" grade must be 1 ~ 10")); }
				if (!D.Institution.IsNone() && !XWInstitutions::Find(D.Institution)) { OutErrors.Add(T.Where(Row, TEXT("Institution")) + TEXT(" unknown institution ") + D.Institution.ToString()); }
			}
		}
		OfficeRows() = MoveTemp(Out);
		OfficesLoaded() = true;
	}

	void LoadGrades(TArray<FString>& OutErrors)
	{
		TArray<FOfficeGradeDef> Out;
		FXWCsvTable T;
		if (XWData::LoadCsv(TEXT("OfficeGrades.csv"), { TEXT("Grade"), TEXT("Gold"), TEXT("Divinity") }, T, OutErrors))
		{
			for (int32 Row = 0; Row < T.Rows.Num(); ++Row)
			{
				FOfficeGradeDef& D = Out.AddDefaulted_GetRef();
				D.Grade = FCString::Atoi(*T.Get(Row, T.FindColumn(TEXT("Grade"))));
				D.Gold = FCString::Atof(*T.Get(Row, T.FindColumn(TEXT("Gold"))));
				D.Divinity = FCString::Atof(*T.Get(Row, T.FindColumn(TEXT("Divinity"))));
			}
		}
		GradeRows() = MoveTemp(Out);
		GradesLoaded() = true;
	}

	FXWDataTableRegistrar GOffices(TEXT("Offices"), [](TArray<FString>& OutErrors) { LoadOffices(OutErrors); });
	void LoadPeerages(TArray<FString>& OutErrors)
	{
		TArray<FPeerageDef> Out;
		FXWCsvTable T;
		if (XWData::LoadCsv(TEXT("Peerages.csv"), { TEXT("Id"), TEXT("Rank"), TEXT("SharePct"), TEXT("ObedienceBonus"), TEXT("MaxFiefs"), TEXT("ExecuteRespect") }, T, OutErrors))
		{
			for (int32 Row = 0; Row < T.Rows.Num(); ++Row)
			{
				FPeerageDef& D = Out.AddDefaulted_GetRef();
				D.Id = FName(*T.Get(Row, T.FindColumn(TEXT("Id"))));
				D.Rank = FCString::Atoi(*T.Get(Row, T.FindColumn(TEXT("Rank"))));
				D.SharePct = FCString::Atof(*T.Get(Row, T.FindColumn(TEXT("SharePct"))));
				D.ObedienceBonus = FCString::Atof(*T.Get(Row, T.FindColumn(TEXT("ObedienceBonus"))));
				D.MaxFiefs = FCString::Atoi(*T.Get(Row, T.FindColumn(TEXT("MaxFiefs"))));
				D.ExecuteRespect = FCString::Atof(*T.Get(Row, T.FindColumn(TEXT("ExecuteRespect"))));
				if (D.Rank < 1 || D.Rank > 5 || D.SharePct < 0.0f) { OutErrors.Add(T.Where(Row, TEXT("Rank")) + TEXT(" Rank must be 1~5, SharePct >= 0")); }
			}
		}
		for (int32 R = 1; R <= 5; ++R) { if (!Out.ContainsByPredicate([R](const FPeerageDef& D) { return D.Rank == R; })) { OutErrors.Add(FString::Printf(TEXT("Peerages.csv: missing rank %d"), R)); } }
		PeerRows() = MoveTemp(Out);
		PeersLoaded() = true;
	}

	FXWDataTableRegistrar GGrades(TEXT("OfficeGrades"), [](TArray<FString>& OutErrors) { LoadGrades(OutErrors); });
	FXWDataTableRegistrar GPeerages(TEXT("Peerages"), [](TArray<FString>& OutErrors) { LoadPeerages(OutErrors); });
	FXWTextRefreshRegistrar GOfficeText([]() { for (FOfficeDef& D : OfficeRows()) { D.DisplayName = XWData::Text(TEXT("Offices"), D.Id.ToString(), TEXT("Name")); } });

	// --- 小工具 ---

	const FName GovernorOffice(TEXT("Office.Governor"));
	XWOffices::FEnvoySeatCounter& EnvoySeatCounter() { static XWOffices::FEnvoySeatCounter C = nullptr; return C; }

	bool IsAdultMortal(const FPerson* P) { return P && !P->IsMonster() && P->Age >= XWLifeStage::GetAdultAge(); }
	/** 能任官职（圣职、武官、总督、使节）：凡人、满婚恋那个岁数（18，用户 12-08 定，和婚恋一致）；继承、封地仍只看成年 */
	bool IsOfficeAge(const FPerson* P) { return IsAdultMortal(P) && P->Age >= XWLifeStage::GetRomanceAge(); }

	/** 读关系网络里的情感值（直接读，不经人际的社会规则修正） */
	float Feel(const FXWWorld& World, FPersonHandle From, const TCHAR* Kind, FPersonHandle To) { return XWNetwork::Get(World, FNetNode::Of(From), FName(Kind), FNetNode::Of(To)); }

	/** 看法：尊敬 + 信任 + 好感 − 轻视 − 厌恶 */
	float Opinion(const FXWWorld& World, FPersonHandle From, FPersonHandle To)
	{
		if (!From.IsSet()) { return 0.0f; }
		return Feel(World, From, TEXT("Respect"), To) + Feel(World, From, TEXT("Trust"), To) + Feel(World, From, TEXT("Affection"), To)
			- Feel(World, From, TEXT("Contempt"), To) - Feel(World, From, TEXT("Dislike"), To);
	}

	/** 看重：尊敬 + 信任（王挑人用） */
	float Regard(const FXWWorld& World, FPersonHandle From, FPersonHandle To) { return From.IsSet() ? Feel(World, From, TEXT("Respect"), To) + Feel(World, From, TEXT("Trust"), To) : 0.0f; }

	float Eff(const FPerson& P, EAttribute A) { return P.GetEffectiveAttribute(A); }
	float IntStr(const FPerson& P) { return Eff(P, EAttribute::Intelligence) + Eff(P, EAttribute::Strength); }
	/** 这个官看重的四维：武官、总督看力量 + 敏捷，文官看智力 + 体质 */
	float Fit(const FPerson& P, const FOfficeDef& O)
	{
		return O.Line == EOfficeLine::Military ? Eff(P, EAttribute::Strength) + Eff(P, EAttribute::Agility)
			: Eff(P, EAttribute::Intelligence) + Eff(P, EAttribute::Endurance);
	}

	/** 按分挑一个：分高的赢，同分看 Tie 高的，再同就取名单里靠前的 */
	template <typename FScore, typename FTie>
	FPersonHandle PickBest(const FXWWorld& World, const TArray<FPersonHandle>& Cands, FScore Score, FTie Tie)
	{
		FPersonHandle Best;
		float BestS = 0.0f, BestT = 0.0f;
		for (FPersonHandle C : Cands)
		{
			const FPerson* P = World.GetEntities().FindPerson(C);
			if (!P) { continue; }
			const float S = Score(C, *P), T = Tie(*P);
			if (!Best.IsSet() || S > BestS || (S == BestS && T > BestT)) { Best = C; BestS = S; BestT = T; }
		}
		return Best;
	}

	/** 这个人管着本国哪座城（没有返回空） */
	FCityHandle GovernedCity(const FXWWorld& World, FPersonHandle Person, FCivilizationHandle Civ)
	{
		TArray<FCityHandle> Cs;
		World.GetCities().GetCitiesOf(Civ, Cs);
		for (FCityHandle C : Cs) { const FCity* City = World.GetCities().Find(C); if (City && XWGovernor::GetGovernor(World, *City) == Person) { return C; } }
		return FCityHandle();
	}

	/** 某人搬进一座城接一个城主之位：原来管的城空出来、迁进去 */
	void MoveInto(FXWWorld& World, FPersonHandle Person, FCityHandle City, FCivilizationHandle Civ, FName Reason)
	{
		if (const FCityHandle Old = GovernedCity(World, Person, Civ); Old.IsSet() && Old != City) { XWGovernor::SetGovernor(World, Old, FPersonHandle(), Reason); }
		if (World.GetCities().GetCityOf(Person) != City) { World.GetCities().AddCitizen(City, Person, World.GetEntities()); }
	}

	/** 这个官挂在哪个组织上：它的机构；不挂机构的挂本国朝廷 */
	FNetNode OrgFor(const FXWWorld& World, FCivilizationHandle Civ, const FOfficeDef& O)
	{
		if (!O.Institution.IsNone())
		{
			const int32 Org = XWInstitutions::GetOrganization(World, Civ, O.Institution);
			return Org != INDEX_NONE ? FNetNode::OfOrganization(Org) : FNetNode();
		}
		const FRegimeDef* Polity = XWRegime::GetCurrent(World, Civ, ERegimeKind::Polity);
		const int32 Org = Polity ? XWRegime::GetOrganization(World, Civ, Polity->Organization) : INDEX_NONE;
		return Org != INDEX_NONE ? FNetNode::OfOrganization(Org) : FNetNode();
	}

	// --- 封地（组织 + 封君，带爵） ---

	const FName FiefKind(TEXT("Fief"));
	const FName FiefLordKind(TEXT("FiefLord"));
	const FName PeerRankCounter(TEXT("PeerRank"));   // 爵：封君 → 封地的计数，1 男 ~ 5 公
	const FName HereditaryCounter(TEXT("Hereditary"));   // 世袭：封君 → 封地的计数，1 = 世袭
	const FName TitleRankCounter(TEXT("TitleRank"));   // 没有封地的爵：人 → 本国的计数，1 男 ~ 5 公
	const FName PeerLostCounter(TEXT("PeerLost"));     // 削过几等：人 → 本国

	int32 FiefOf(const FXWWorld& World, FPersonHandle Lord)
	{
		const FRelationBook* Book = XWNetwork::FindBook(World, FNetNode::Of(Lord));
		for (const FRelationTie& Tie : Book ? Book->Ties : TArray<FRelationTie>()) { if (Tie.Target.Kind == ENetNodeKind::Organization && Tie.Labels.Contains(FiefLordKind)) { return Tie.Target.Index; } }
		return INDEX_NONE;
	}

	FPersonHandle LordOf(const FXWWorld& World, int32 Fief)
	{
		TArray<FNetNode> Nodes;
		XWNetwork::FindSubjectsToward(World, FNetNode::OfOrganization(Fief), FiefLordKind, Nodes);
		for (const FNetNode& N : Nodes) { if (World.GetEntities().FindPerson(N.AsPerson())) { return N.AsPerson(); } }
		return FPersonHandle();
	}

	int32 FiefOfCity(const FXWWorld& World, FCityHandle City)
	{
		TArray<int32> Orgs;
		XWTerritory::GetControllers(World, City, Orgs);
		for (int32 Org : Orgs)
		{
			const FNetOrganization* O = XWNetwork::FindOrganization(World, FNetNode::OfOrganization(Org));
			if (O && O->Kind == FiefKind && !O->bEnded) { return Org; }
		}
		return INDEX_NONE;
	}

	/** 最年长的成年、活着、同一文明的子女（同岁取名单靠前的）；没有返回空 */
	FPersonHandle EldestChild(const FXWWorld& World, FPersonHandle Parent, FCivilizationHandle Civ)
	{
		TArray<FPersonHandle> Kids;
		XWKin::GetChildren(World, Parent, Kids);
		FPersonHandle Best;
		int32 BestAge = -1;
		for (FPersonHandle K : Kids)
		{
			const FPerson* P = World.GetEntities().FindPerson(K);
			if (IsAdultMortal(P) && P->Civilization == Civ && P->Age > BestAge) { Best = K; BestAge = P->Age; }
		}
		return Best;
	}

	/** 封给他：当封君、建封地组织、记控制，迁进那座城 */
	bool SeatFief(FXWWorld& World, FCityHandle CityHandle, FPersonHandle Lord)
	{
		const FCity* City = World.GetCities().Find(CityHandle);
		if (!City || !Lord.IsSet()) { return false; }
		DismissFrom(World, Lord, GovernorOffice, TEXT("Enfeoffed"));
		const FNetNode Org = XWNetwork::CreateOrganization(World, FiefKind, XWText::Fmt(TEXT("Regime.FiefName"), TEXT("City"), FText::FromString(City->Name)), Lord);
		XWNetwork::SetLabel(World, FNetNode::Of(Lord), FiefLordKind, Org, true, TEXT("Enfeoffed"));
		if (XWNetwork::GetCount(World, FNetNode::Of(Lord), Org, PeerRankCounter) <= 0)   // 新封的给男爵；有没有封地的爵的照那一等起
		{
			const int32 Title = City->Civilization.IsSet() ? XWNetwork::GetCount(World, FNetNode::Of(Lord), FNetNode::Of(City->Civilization), TitleRankCounter) : 0;
			XWNetwork::AddCount(World, FNetNode::Of(Lord), Org, PeerRankCounter, FMath::Clamp(Title, 1, 5));
		}
		XWTerritory::SetControl(World, Org.Index, CityHandle, true, TEXT("Enfeoffed"));
		MoveInto(World, Lord, CityHandle, City->Civilization, TEXT("Enfeoffed"));
		return true;
	}

	/** 诸子分封（国策）：封君死时，长子之外的成年子女各分到封地里的一座城，各自另立封地；分到的人与长子都对王感恩 */
	void PartitionFief(FXWWorld& World, int32 Fief, FPersonHandle Dead, FPersonHandle Heir, FCityHandle HeirSeat)
	{
		const FCity* Seat = World.GetCities().Find(HeirSeat);
		if (!Seat) { return; }
		const FCivilizationHandle Civ = Seat->Civilization;
		const FPersonHandle King = XWGovernor::GetMonarch(World, Civ);
		TArray<FPersonHandle> Kids;
		XWKin::GetChildren(World, Dead, Kids);
		Kids.RemoveAll([&World, Civ, Heir](FPersonHandle K) { const FPerson* P = World.GetEntities().FindPerson(K); return K == Heir || !IsAdultMortal(P) || P->Civilization != Civ || FiefOf(World, K) != INDEX_NONE; });
		Kids.StableSort([&World](FPersonHandle A, FPersonHandle B) { return World.GetEntities().FindPerson(A)->Age > World.GetEntities().FindPerson(B)->Age; });
		TArray<FCityHandle> Cities;
		XWTerritory::GetCities(World, Fief, Cities);
		Cities.Remove(HeirSeat);
		Cities.Sort([](const FCityHandle& A, const FCityHandle& B) { return A.Index < B.Index; });   // 确定性
		const float Gratitude = World.RegimeParams.PartitionGratitude;
		if (King.IsSet()) { XWNetwork::Add(World, FNetNode::Of(Heir), TEXT("Gratitude"), FNetNode::Of(King), Gratitude, TEXT("FiefPartition")); }
		for (int32 I = 0; I < FMath::Min(Kids.Num(), Cities.Num()); ++I)
		{
			XWTerritory::SetControl(World, Fief, Cities[I], false, TEXT("FiefPartition"));
			if (!SeatFief(World, Cities[I], Kids[I])) { continue; }
			XWGovernor::SetGovernor(World, Cities[I], Kids[I], TEXT("FiefPartition"));
			if (King.IsSet()) { XWNetwork::Add(World, FNetNode::Of(Kids[I]), TEXT("Gratitude"), FNetNode::Of(King), Gratitude, TEXT("FiefPartition")); }
		}
	}

	void DissolveFief(FXWWorld& World, int32 Fief)
	{
		TArray<FCityHandle> Cities;
		XWTerritory::GetCities(World, Fief, Cities);
		for (FCityHandle C : Cities) { XWTerritory::SetControl(World, Fief, C, false, TEXT("FiefEnded")); }
		if (FNetOrganization* O = XWNetwork::FindOrganizationMutable(World, FNetNode::OfOrganization(Fief))) { O->bEnded = true; }
	}

	// --- 继承（世袭、禅让、选举、神授，按主神定；世界构造第十一节第 2 条） ---

	const FName HeirKind(TEXT("Heir"));
	const FName HeirYearsCounter(TEXT("HeirYears"));

	/** 选举：本国三品以上的官投票，候选是首都里的人与三品以上的官，各投看法最高的（不投自己）；得票最多的当选，平票看智力 + 力量。没有选举人返回空 */
	FPersonHandle Elect(const FXWWorld& World, FCivilizationHandle Civ, const TArray<FPersonHandle>& Cands)
	{
		const FCivilization* C = World.GetEntities().FindCivilization(Civ);
		TArray<FPersonHandle> Electors;
		for (FPersonHandle H : C ? C->People : TArray<FPersonHandle>()) { if (IsHighOfficial(World, H)) { Electors.Add(H); } }
		if (Electors.Num() == 0) { return FPersonHandle(); }   // 没有三品以上的官：选不了，照「首都里智力 + 力量最高」
		const FCity* Capital = World.GetCities().Find(World.GetCities().GetCapitalOf(Civ));
		TArray<FPersonHandle> Pool = Cands.FilterByPredicate([&World, Capital](FPersonHandle X) { return (Capital && Capital->Citizens.Contains(X)) || IsHighOfficial(World, X); });   // 候选：首都里的人与三品以上的官
		TMap<FPersonHandle, int32> Votes;
		for (FPersonHandle E : Electors)
		{
			TArray<FPersonHandle> Others = Pool;
			Others.Remove(E);
			const FPersonHandle Pick = PickBest(World, Others, [&World, E](FPersonHandle X, const FPerson&) { return Opinion(World, E, X); }, [](const FPerson& P) { return IntStr(P); });
			if (Pick.IsSet()) { ++Votes.FindOrAdd(Pick); }
		}
		return PickBest(World, Pool, [&Votes](FPersonHandle X, const FPerson&) { const int32* V = Votes.Find(X); return V ? static_cast<float>(*V) : 0.0f; }, [](const FPerson& P) { return IntStr(P); });
	}

	/** 本国能接王位的成年凡人（不是旧王）：首都里的人、三品以上的官、旧王的子女；在外头办事、打仗的别的人不算（不把人从半路叫回来） */
	void HeirCandidates(const FXWWorld& World, FCivilizationHandle Civ, FPersonHandle Old, TArray<FPersonHandle>& Out)
	{
		const FCivilization* C = World.GetEntities().FindCivilization(Civ);
		const FCity* Capital = World.GetCities().Find(World.GetCities().GetCapitalOf(Civ));
		TArray<FPersonHandle> Kids;
		if (Old.IsSet()) { XWKin::GetChildren(World, Old, Kids); }
		for (FPersonHandle H : C ? C->People : TArray<FPersonHandle>())
		{
			const FPerson* P = World.GetEntities().FindPerson(H);
			if (H == Old || !IsAdultMortal(P) || P->Civilization != Civ || XWCaptives::IsCaptive(World, H)) { continue; }
			if ((Capital && Capital->Citizens.Contains(H)) || IsHighOfficial(World, H) || Kids.Contains(H)) { Out.Add(H); }
		}
	}

	/** 按本国的继承方式挑下一位王（Old 是上一任，死了也行）；挑不出返回空 */
	FPersonHandle PickKing(FXWWorld& World, FCivilizationHandle Civ, FPersonHandle Old)
	{
		const FName Rule = GetSuccessionRule(World, Civ);
		TArray<FPersonHandle> Cands;
		HeirCandidates(World, Civ, Old, Cands);
		FPersonHandle New;
		if (Rule == TEXT("Hereditary"))   // 王指定的人，没指定是最年长的成年子女
		{
			if (const FPersonHandle Named = XWNetwork::FindHolder(World, HeirKind, FNetNode::Of(Civ)).AsPerson(); Named.IsSet() && Cands.Contains(Named)) { New = Named; }
			if (!New.IsSet() && Old.IsSet()) { New = EldestChild(World, Old, Civ); }
		}
		else if (Rule == TEXT("Abdication"))   // 王最信任的成年人（关系在人死后还留着）
		{
			TArray<FPersonHandle> Trusted = Cands.FilterByPredicate([&World, Old](FPersonHandle X) { return Old.IsSet() && Feel(World, Old, TEXT("Trust"), X) > 0.0f; });   // 王从没信任过的人不算
			New = PickBest(World, Trusted, [&World, Old](FPersonHandle X, const FPerson&) { return Feel(World, Old, TEXT("Trust"), X); }, [](const FPerson& P) { return IntStr(P); });
		}
		else if (Rule == TEXT("Divine"))   // 本国信主神、序列最高的人，同阶比被主神注视的深浅
		{
			const FCivilization* C = World.GetEntities().FindCivilization(Civ);
			const FGodHandle God = C ? C->PrimaryGod : FGodHandle();
			TArray<FPersonHandle> Faithful = Cands.FilterByPredicate([&World, God](FPersonHandle X) { const FPerson* P = World.GetEntities().FindPerson(X); return God.IsSet() && P && P->MainGod == God; });
			New = PickBest(World, Faithful, [&World, God](FPersonHandle X, const FPerson& P) { return static_cast<float>(P.Rank) * 1000.0f + XWNetwork::Get(World, FNetNode::Of(God), TEXT("Gaze"), FNetNode::Of(X)); }, [](const FPerson& P) { return IntStr(P); });
		}
		if (!New.IsSet() && Rule != TEXT("Protagonist")) { New = Elect(World, Civ, Cands); }   // 没人可接：照选举兜底
		if (const FPersonHandle Named = XWNetwork::FindHolder(World, HeirKind, FNetNode::Of(Civ)).AsPerson(); Named.IsSet()) { XWNetwork::SetLabel(World, FNetNode::Of(Named), HeirKind, FNetNode::Of(Civ), false, TEXT("Succession")); }
		return New;
	}

	FPersonHandle FillCapital(FXWWorld& World, FCityHandle CityHandle)
	{
		const FCivilizationHandle Civ = World.GetCities().Find(CityHandle)->Civilization;
		const FPersonHandle Old = XWGovernor::GetMonarch(World, Civ);   // 职守在人死后还留着：上一任
		const FPersonHandle New = PickKing(World, Civ, Old);
		if (!New.IsSet()) { return XWGovernor::PickSuccessor(CityHandle, World); }
		Dismiss(World, New, TEXT("Succession"));   // 王不当官
		MoveInto(World, New, CityHandle, Civ, TEXT("Succession"));
		return New;
	}

	/** 死了的封君（封地上最后一位）；还活着的封君返回空 */
	FPersonHandle DeadLordOf(const FXWWorld& World, int32 Fief)
	{
		if (LordOf(World, Fief).IsSet()) { return FPersonHandle(); }
		TArray<FNetNode> Old;
		XWNetwork::FindSubjectsToward(World, FNetNode::OfOrganization(Fief), FiefLordKind, Old);
		return Old.Num() > 0 ? Old.Last().AsPerson() : FPersonHandle();
	}

	/** 袭爵：他接这块封地，爵与世袭随之承袭；诸子分封（国策）照旧 */
	void DoInherit(FXWWorld& World, int32 Fief, FPersonHandle Dead, FPersonHandle Heir, FCityHandle Seat, FCivilizationHandle Civ)
	{
		const FNetNode Org = FNetNode::OfOrganization(Fief);
		Dismiss(World, Heir, TEXT("Inherited"));
		XWNetwork::SetLabel(World, FNetNode::Of(Heir), FiefLordKind, Org, true, TEXT("Inherited"));
		const int32 Drop = FMath::Max(0, FMath::RoundToInt(XWModifiers::Apply(World, FModifierTarget::OfCiv(Civ), TEXT("InheritRankDrop"), 0.0f)));   // 降等袭爵制：一代降一等，每次袭爵继承的人记王一笔
		if (Drop > 0) { XWNetwork::Add(World, FNetNode::Of(Heir), TEXT("Hatred"), FNetNode::Of(World.GetRulerOf(Civ)), XWParams::Get<FRegimeParams>().InheritDropHatred, TEXT("InheritDrop")); }
		if (const int32 Rank = XWNetwork::GetCount(World, FNetNode::Of(Dead), Org, PeerRankCounter) - Drop; Rank > XWNetwork::GetCount(World, FNetNode::Of(Heir), Org, PeerRankCounter))   // 爵随封地承袭
		{
			XWNetwork::AddCount(World, FNetNode::Of(Heir), Org, PeerRankCounter, Rank - XWNetwork::GetCount(World, FNetNode::Of(Heir), Org, PeerRankCounter));
		}
		const FCity* SeatCity = World.GetCities().Find(Seat);
		const bool bNewCity = SeatCity && SeatCity->CapturedTurn != INDEX_NONE && World.GetCurrentTurn() - SeatCity->CapturedTurn <= XWParams::Get<FRegimeParams>().NewCityYears * FMath::Max(1, World.AgingParams.TurnsPerYear);
		const bool bNoHeir = bNewCity && XWModifiers::Apply(World, FModifierTarget::OfCiv(Civ), TEXT("NoHeirOnCaptured"), 0.0f) > 0.0f;   // 异族归化令：新占的城不许世袭
		if (!bNoHeir && XWNetwork::GetCount(World, FNetNode::Of(Dead), Org, HereditaryCounter) > 0 && XWNetwork::GetCount(World, FNetNode::Of(Heir), Org, HereditaryCounter) <= 0) { XWNetwork::AddCount(World, FNetNode::Of(Heir), Org, HereditaryCounter, 1); }   // 世袭随之承袭
		if (XWModifiers::Apply(World, FModifierTarget::OfCiv(Civ), TEXT("FiefPartition"), 0.0f) > 0.0f) { PartitionFief(World, Fief, Dead, Heir, Seat); }   // 诸子分封（国策）
		MoveInto(World, Heir, Seat, Civ, TEXT("Inherited"));
	}

	/** 封地里主城以外的城挑家臣当城主：这座城里本国的成年凡人、不当官、不是王，封君看得最上的那位 */
	FPersonHandle PickRetainer(const FXWWorld& World, FCityHandle CityHandle, FPersonHandle Lord)
	{
		const FCity* City = World.GetCities().Find(CityHandle);
		if (!City) { return FPersonHandle(); }
		const FCivilizationHandle Civ = City->Civilization;
		const FPersonHandle King = XWGovernor::GetMonarch(World, Civ);
		TArray<FPersonHandle> Cands;
		for (FPersonHandle H : City->Citizens)
		{
			const FPerson* P = World.GetEntities().FindPerson(H);
			if (IsOfficeAge(P) && P->Civilization == Civ && H != King && H != Lord && !GetOffice(World, H) && FiefOf(World, H) == INDEX_NONE) { Cands.Add(H); }
		}
		return PickBest(World, Cands, [&World, Lord](FPersonHandle C, const FPerson&) { return Regard(World, Lord, C); }, [](const FPerson& P) { return IntStr(P); });
	}

	/** 首都以外的城空出来：封地的城——封君还在就他回去；死了的封君世袭的，长子接（犹格之国递袭爵的案、等临世；袭爵与封地上限），不世袭的撤封地；其余王派一位总督（犹格之国王一级的事等临世） */
	FPersonHandle PickGovernor(FXWWorld& World, FCityHandle CityHandle)
	{
		const FCity* City = World.GetCities().Find(CityHandle);
		if (!City) { return FPersonHandle(); }
		if (City->bIsCapital) { return FillCapital(World, CityHandle); }
		const FCivilizationHandle Civ = City->Civilization;
		if (const int32 Fief = FiefOfCity(World, CityHandle); Fief != INDEX_NONE)
		{
			const FPersonHandle Lord = LordOf(World, Fief);
			if (Lord.IsSet() && World.GetEntities().FindPerson(Lord)->Civilization == Civ)
			{
				if (!GovernedCity(World, Lord, Civ).IsSet() || GovernedCity(World, Lord, Civ) == CityHandle) { MoveInto(World, Lord, CityHandle, Civ, TEXT("FiefSeat")); return Lord; }
				const FPersonHandle Retainer = PickRetainer(World, CityHandle, Lord);   // 封君已经坐着主城：这座挑家臣
				if (Retainer.IsSet()) { MoveInto(World, Retainer, CityHandle, Civ, TEXT("Retainer")); return Retainer; }
				return FPersonHandle();
			}
			const FPersonHandle Dead = DeadLordOf(World, Fief);
			const bool bHereditary = Dead.IsSet() && XWNetwork::GetCount(World, FNetNode::Of(Dead), FNetNode::OfOrganization(Fief), HereditaryCounter) > 0;
			const FPersonHandle Heir = bHereditary ? EldestChild(World, Dead, Civ) : FPersonHandle();
			if (Heir.IsSet())
			{
				if (!KingDecidesNow(World, Civ))   // 犹格之国：递袭爵的案，等王在临世里准或改立
				{
					FWorldEvent E;
					E.Kind = EWorldEventKind::FiefVacant;
					E.Civ = Civ;
					E.Person = Dead;
					E.Other = Heir;
					E.City = CityHandle;
					XWEvents::Note(World, MoveTemp(E));
					return FPersonHandle();
				}
				DoInherit(World, Fief, Dead, Heir, CityHandle, Civ);
				return Heir;
			}
			DissolveFief(World, Fief);
		}
		if (!KingDecidesNow(World, Civ)) { return FPersonHandle(); }   // 犹格之国：总督是王一级的事，等临世
		const FPersonHandle King = XWGovernor::GetMonarch(World, Civ);
		auto Exclude = [&World, Civ, King](FPersonHandle H) { return H == King || GetOffice(World, H) != nullptr || GovernedCity(World, H, Civ).IsSet() || XWCaptives::IsCaptive(World, H); };
		TArray<FPersonHandle> Cands;   // 从本城挑；本城没有合适的人就空着，不从别处调人
		for (FPersonHandle H : City->Citizens)
		{
			const FPerson* P = World.GetEntities().FindPerson(H);
			if (IsOfficeAge(P) && P->Civilization == Civ && !Exclude(H)) { Cands.Add(H); }
		}
		const FPersonHandle Pick = PickBest(World, Cands, [&World, King](FPersonHandle C, const FPerson&) { return Regard(World, King, C); }, [](const FPerson& P) { return IntStr(P); });
		if (!Pick.IsSet()) { return XWGovernor::PickSuccessor(CityHandle, World); }
		MoveInto(World, Pick, CityHandle, Civ, TEXT("Appointed"));
		return Pick;
	}

	struct FPickerRegistrar { FPickerRegistrar() { XWGovernor::SetGovernorPicker(&PickGovernor); } } GPicker;
	struct FDoerRegistrar { FDoerRegistrar() { XWInstitutions::SetDoerResolver(&GetHead); } } GDoer;   // 机构每年办事由主事办

	/** 国策的得利、记恨记号对上的人；王与主角不算。记号没接上的（商人、农人、铁匠、学者、海边城主、诸子、长子）现在找不到人 */
	bool MatchesStake(const FXWWorld& World, FPersonHandle H, const FPerson& P, FCivilizationHandle Civ, FName Tag)
	{
		const FString S = Tag.ToString();
		if (S.StartsWith(TEXT("Inst."))) { return ServesIn(World, H, Tag); }
		if (Tag == TEXT("People")) { return true; }
		if (Tag == TEXT("Governor")) { return GovernedCity(World, H, Civ).IsSet(); }
		if (Tag == TEXT("Official")) { return GetOffice(World, H) != nullptr; }
		if (Tag == TEXT("Peer")) { return FiefOf(World, H) != INDEX_NONE; }
		if (Tag == TEXT("Commoner")) { return GetOffice(World, H) != nullptr && FiefOf(World, H) == INDEX_NONE; }
		if (Tag == TEXT("General")) { const FOfficeDef* O = GetOffice(World, H); return O && O->Line == EOfficeLine::Military; }
		if (Tag == TEXT("Warrior")) { return Eff(P, EAttribute::Strength) >= FMath::Max3(Eff(P, EAttribute::Intelligence), Eff(P, EAttribute::Endurance), Eff(P, EAttribute::Agility)); }
		if (Tag == TEXT("Clerk")) { TArray<const FOfficeDef*> All; GetOffices(World, H, All); return All.ContainsByPredicate([](const FOfficeDef* D) { return D->Id == TEXT("Office.CountingClerk") || D->Id.ToString().EndsWith(TEXT(".Officer")); }); }
		if (Tag == TEXT("LowRank")) { return P.Rank < ESequenceRank::Priest; }
		if (Tag == TEXT("HighRank")) { return P.Rank >= ESequenceRank::Priest; }
		if (Tag == TEXT("ConqueredPeople")) { const FCity* C = World.GetCities().Find(World.GetCities().GetCityOf(H)); return C && C->CapturedTurn != INDEX_NONE; }
		return false;
	}

	void WriteStakeholders(FXWWorld& World, FCivilizationHandle Civ, const FPolicyDef& Def, bool bEnacted)
	{
		const FCivilization* C = World.GetEntities().FindCivilization(Civ);
		const FPersonHandle King = World.GetRulerOf(Civ);
		if (!C || !King.IsSet()) { return; }
		const float Sign = bEnacted ? 1.0f : -1.0f;
		const FName Why = bEnacted ? FName(TEXT("PolicyEnacted")) : FName(TEXT("PolicyRevoked"));
		for (FPersonHandle H : C->People)   // 名单序：确定
		{
			const FPerson* P = World.GetEntities().FindPerson(H);
			if (!IsAdultMortal(P) || H == King || P->bProtagonist) { continue; }
			const bool bGain = Def.Gainers.ContainsByPredicate([&](FName T) { return MatchesStake(World, H, *P, Civ, T); });
			const bool bLose = Def.Losers.ContainsByPredicate([&](FName T) { return MatchesStake(World, H, *P, Civ, T); });
			if (bGain == bLose) { continue; }   // 两边都沾或都不沾：不写
			if (bGain == bEnacted) { XWNetwork::Add(World, FNetNode::Of(H), TEXT("Affection"), FNetNode::Of(King), World.RegimeParams.PolicyGainerAffection, Why); }
			else { XWNetwork::Add(World, FNetNode::Of(H), TEXT("Hatred"), FNetNode::Of(King), World.RegimeParams.PolicyLoserHatred, Why); }
		}
		(void)Sign;
	}

	struct FStakeRegistrar { FStakeRegistrar() { XWPolicies::SetStakeholderWriter(&WriteStakeholders); } } GStake;

	/** 这个人该告老了：岁数到了寿命的 `Regime.RetireLifeShare`（超凡者按各自寿命比例），且至少满 `Aging.RetireMinAge` 岁 */
	bool ShouldRetire(const FXWWorld& World, FPersonHandle H, const FPerson& P)
	{
		const float Life = XWAging::GetLifespan(World, H, P);
		return Life > 0.0f && P.Age >= Life * World.RegimeParams.RetireLifeShare && P.Age >= World.AgingParams.RetireMinAge;
	}
}

const TArray<FOfficeDef>& GetAll()
{
	if (!OfficesLoaded()) { TArray<FString> E; LoadOffices(E); XWData::LogErrors(TEXT("Offices"), E); }
	return OfficeRows();
}

const FOfficeDef* Find(FName Office)
{
	return GetAll().FindByPredicate([Office](const FOfficeDef& D) { return D.Id == Office; });
}

const FOfficeGradeDef* FindGrade(int32 Grade)
{
	if (!GradesLoaded()) { TArray<FString> E; LoadGrades(E); XWData::LogErrors(TEXT("OfficeGrades"), E); }
	return GradeRows().FindByPredicate([Grade](const FOfficeGradeDef& D) { return D.Grade == Grade; });
}

void GetOffices(const FXWWorld& World, FPersonHandle Person, TArray<const FOfficeDef*>& Out)
{
	const FPerson* P = World.GetEntities().FindPerson(Person);
	if (!P || P->IsMonster() || !P->Civilization.IsSet()) { return; }
	const FRelationBook* Book = XWNetwork::FindBook(World, FNetNode::Of(Person));
	for (const FRelationTie& Tie : Book ? Book->Ties : TArray<FRelationTie>())
	{
		if (Tie.Target.Kind != ENetNodeKind::Organization) { continue; }
		const FNetOrganization* Org = XWNetwork::FindOrganization(World, Tie.Target);
		if (!Org || Org->bEnded) { continue; }
		for (FName L : Tie.Labels)
		{
			if (const FOfficeDef* D = Find(L); D && OrgFor(World, P->Civilization, *D) == Tie.Target) { Out.AddUnique(D); }
		}
	}
	Out.StableSort([](const FOfficeDef& A, const FOfficeDef& B) { return A.Grade < B.Grade; });
}

const FOfficeDef* GetOffice(const FXWWorld& World, FPersonHandle Person)
{
	TArray<const FOfficeDef*> All;
	GetOffices(World, Person, All);
	return All.Num() > 0 ? All[0] : nullptr;
}

bool HoldsOffice(const FXWWorld& World, FPersonHandle Person, FName Office)
{
	TArray<const FOfficeDef*> All;
	GetOffices(World, Person, All);
	return All.ContainsByPredicate([Office](const FOfficeDef* D) { return D->Id == Office; });
}

bool ServesIn(const FXWWorld& World, FPersonHandle Person, FName Institution)
{
	TArray<const FOfficeDef*> All;
	GetOffices(World, Person, All);
	return All.ContainsByPredicate([Institution](const FOfficeDef* D) { return D->Institution == Institution; });
}

bool IsHighOfficial(const FXWWorld& World, FPersonHandle Person)
{
	const FOfficeDef* O = GetOffice(World, Person);
	return O && O->Grade <= World.RegimeParams.KingGradeLine;
}

void GetHolders(const FXWWorld& World, FCivilizationHandle Civ, FName Office, TArray<FPersonHandle>& Out)
{
	const FOfficeDef* D = Find(Office);
	const FNetNode Org = D ? OrgFor(World, Civ, *D) : FNetNode();
	if (!Org.IsSet()) { return; }
	TArray<FNetNode> Nodes;
	XWNetwork::FindSubjectsToward(World, Org, Office, Nodes);
	for (const FNetNode& N : Nodes)
	{
		const FPerson* P = World.GetEntities().FindPerson(N.AsPerson());
		if (P && P->Civilization == Civ) { Out.AddUnique(N.AsPerson()); }
	}
}

FPersonHandle GetHead(const FXWWorld& World, FCivilizationHandle Civ, FName Institution)
{
	if (!XWInstitutions::IsFounded(World, Civ, Institution)) { return FPersonHandle(); }
	FPersonHandle Acting;
	int32 ActingGrade = MAX_int32;
	for (const FOfficeDef& O : GetAll())   // 表序：同品取先列的
	{
		if (O.Institution != Institution) { continue; }
		TArray<FPersonHandle> Holders;
		GetHolders(World, Civ, O.Id, Holders);
		if (Holders.Num() == 0) { continue; }
		if (O.bHead) { return Holders[0]; }
		const int32 Rank = O.Grade * 2 + (O.bJunior ? 1 : 0);
		if (Rank < ActingGrade) { Acting = Holders[0]; ActingGrade = Rank; }
	}
	return Acting;   // 主事空缺：品最高的官照办
}

int32 GetSeatLimit(const FXWWorld& World, FCivilizationHandle Civ, const FOfficeDef& Office)
{
	if (Office.Seats >= 0) { return Office.Seats; }
	if (Office.Seats == FOfficeDef::SeatsPerCity)
	{
		TArray<FCityHandle> Cs;
		World.GetCities().GetCitiesOf(Civ, Cs);
		int32 N = 0;
		for (FCityHandle C : Cs) { const FCity* City = World.GetCities().Find(C); N += City && !City->bIsCapital && FiefOfCity(World, C) == INDEX_NONE; }
		return N;
	}
	// 使节：每个认识了、没在打仗的国一位（外交那边登记的数）
	return EnvoySeatCounter() ? EnvoySeatCounter()(World, Civ) : 0;
}

void SetEnvoySeatCounter(FEnvoySeatCounter Counter) { EnvoySeatCounter() = Counter; }

namespace
{
	/** 成年人 × OfficialShare − 在任的官（总督不算） */
	int32 OfficialRoom(const FXWWorld& World, FCivilizationHandle Civ)
	{
		const FCivilization* C = World.GetEntities().FindCivilization(Civ);
		if (!C) { return 0; }
		int32 Adults = 0, Seated = 0;
		for (FPersonHandle H : C->People)
		{
			const FPerson* P = World.GetEntities().FindPerson(H);
			if (!IsAdultMortal(P)) { continue; }
			++Adults;
			const FOfficeDef* O = GetOffice(World, H);
			Seated += O && O->Line != EOfficeLine::Governor;
		}
		return FMath::FloorToInt(Adults * World.RegimeParams.OfficialShare) - Seated;
	}
}

bool HasOfficialRoom(const FXWWorld& World, FCivilizationHandle Civ) { return OfficialRoom(World, Civ) > 0; }

void GetOfficialCount(const FXWWorld& World, FCivilizationHandle Civ, int32& OutUsed, int32& OutCap)
{
	OutUsed = 0;
	OutCap = 0;
	const FCivilization* C = World.GetEntities().FindCivilization(Civ);
	if (!C) { return; }
	int32 Adults = 0;
	for (FPersonHandle H : C->People)
	{
		const FPerson* P = World.GetEntities().FindPerson(H);
		if (!IsAdultMortal(P)) { continue; }
		++Adults;
		const FOfficeDef* O = GetOffice(World, H);
		OutUsed += O && O->Line != EOfficeLine::Governor;
	}
	OutCap = FMath::FloorToInt(Adults * World.RegimeParams.OfficialShare);
}

namespace
{
	/** 效果条件「有爵」（世袭荫庇制的听令；听令不往官职调） */
	bool CondPeer(const FXWWorld& World, const FModifierTarget& S, FName) { return GetPeerRank(World, S.Person) > 0; }
	FXWModifierConditionRegistrar GPeerCondition(TEXT("Peer"), &CondPeer, ModifierRangeBit(EModifierScope::Person), false);
}

FPersonHandle PickForOffice(const FXWWorld& World, FCivilizationHandle Civ, const FOfficeDef& Office, FPersonHandle Picker, const TSet<FPersonHandle>* Exclude)
{
	const FCity* Cap = World.GetCities().Find(World.GetCities().GetCapitalOf(Civ));
	const FPersonHandle King = XWGovernor::GetMonarch(World, Civ);
	TArray<FPersonHandle> Cands;
	for (FPersonHandle H : Cap ? Cap->Citizens : TArray<FPersonHandle>())
	{
		const FPerson* P = World.GetEntities().FindPerson(H);
		if (!IsOfficeAge(P) || P->Civilization != Civ || H == King || P->bProtagonist || GetOffice(World, H) || GovernedCity(World, H, Civ).IsSet()
			|| FiefOf(World, H) != INDEX_NONE || XWCaptives::IsCaptive(World, H) || ShouldRetire(World, H, *P) || (Exclude && Exclude->Contains(H))) { continue; }   // Exclude：已经被荐去别的缺、还没批的
		Cands.Add(H);
	}
	// 国策：登用试炼制寒门加分；世袭荫庇制有爵人家的子弟加分、能力看得轻
	const FModifierTarget CivT = FModifierTarget::OfCiv(Civ);
	const float HeirBonus = XWModifiers::Apply(World, CivT, TEXT("CandidateHeirBonus"), 0.0f);
	const float CommonerBonus = XWModifiers::Apply(World, CivT, TEXT("CandidateCommonerBonus"), 0.0f);
	const float FitMult = FMath::Max(0.0f, 1.0f + XWModifiers::Get(World, CivT, TEXT("CandidateAbilityPct")).Percent / 100.0f);
	return PickBest(World, Cands, [&World, Picker, &Office, HeirBonus, CommonerBonus, FitMult](FPersonHandle X, const FPerson& P)
	{
		const FPersonHandle Parent = XWFamily::GetLineParent(World, X);
		const bool bPeerKid = Parent.IsSet() && GetPeerRank(World, Parent) > 0;
		return Opinion(World, Picker, X) + Fit(P, Office) * FitMult + (bPeerKid ? HeirBonus : CommonerBonus);
	}, [](const FPerson& P) { return IntStr(P); });
}

bool IsOfficeOpen(const FXWWorld& World, FCivilizationHandle Civ, const FOfficeDef& Office)
{
	return Office.Institution.IsNone() || XWInstitutions::IsFounded(World, Civ, Office.Institution);
}

bool IsKingLevel(const FOfficeDef& Office)
{
	return Office.Grade <= XWParams::Get<FRegimeParams>().KingGradeLine || Office.Line == EOfficeLine::Governor;
}

bool KingDecidesNow(const FXWWorld& World, FCivilizationHandle Civ)
{
	return !World.IsPlayerControlled(Civ) || World.bPlayerStandIn;   // 正式游戏里王一级的事递案等临世
}

bool Appoint(FXWWorld& World, FPersonHandle Person, FName Office, FName Reason)
{
	const FOfficeDef* D = Find(Office);
	const FPerson* P = World.GetEntities().FindPerson(Person);
	if (!D || !IsOfficeAge(P) || !P->Civilization.IsSet() || Person == World.GetRulerOf(P->Civilization)) { return false; }
	const FCivilizationHandle Civ = P->Civilization;
	if (D->Institution.IsNone()) { XWRegime::EnsureOrganization(World, Civ); }
	const FNetNode Org = OrgFor(World, Civ, *D);
	if (!Org.IsSet() || HoldsOffice(World, Person, Office)) { return false; }
	TArray<FPersonHandle> Holders;
	GetHolders(World, Civ, Office, Holders);
	if (Holders.Num() >= GetSeatLimit(World, Civ, *D)) { return false; }
	if (XWNetwork::GetCount(World, FNetNode::Of(Person), FNetNode::Of(Civ), TEXT("FirstOffice")) == 0) { XWNetwork::AddCount(World, FNetNode::Of(Person), FNetNode::Of(Civ), TEXT("FirstOffice"), World.GetCurrentTurn() + 1); }   // 第一次当官的回合 + 1（同期读它）
	return XWNetwork::SetLabel(World, FNetNode::Of(Person), Office, Org, true, Reason);
}

void DismissFrom(FXWWorld& World, FPersonHandle Person, FName Office, FName Reason)
{
	const FPerson* P = World.GetEntities().FindPerson(Person);
	const FOfficeDef* D = Find(Office);
	if (!P || !D || !P->Civilization.IsSet()) { return; }
	const FNetNode Org = OrgFor(World, P->Civilization, *D);
	if (Org.IsSet() && XWNetwork::HasLabel(World, FNetNode::Of(Person), Office, Org)) { XWNetwork::SetLabel(World, FNetNode::Of(Person), Office, Org, false, Reason); }
}

void Dismiss(FXWWorld& World, FPersonHandle Person, FName Reason)
{
	TArray<const FOfficeDef*> All;
	GetOffices(World, Person, All);
	for (const FOfficeDef* D : All) { DismissFrom(World, Person, D->Id, Reason); }
}

void Demote(FXWWorld& World, FPersonHandle Person, FName Reason)
{
	const FPerson* P = World.GetEntities().FindPerson(Person);
	const FOfficeDef* O = P ? GetOffice(World, Person) : nullptr;
	if (!O) { return; }
	DismissFrom(World, Person, O->Id, Reason);
	if (O->Line == EOfficeLine::Governor)   // 总督撤职连城主之位一起撤（城里按规则重新挑）
	{
		if (const FCityHandle Seat = GovernedCity(World, Person, P->Civilization); Seat.IsSet()) { XWGovernor::SetGovernor(World, Seat, FPersonHandle(), Reason); }
	}
}

EReplaceOfficerResult CanReplace(const FXWWorld& World, FPersonHandle Old, FPersonHandle New)
{
	const FPerson* OldP = World.GetEntities().FindPerson(Old);
	const FOfficeDef* Office = OldP ? GetOffice(World, Old) : nullptr;
	if (!Office) { return EReplaceOfficerResult::NoOffice; }
	const FPerson* NewP = World.GetEntities().FindPerson(New);
	if (!IsOfficeAge(NewP) || NewP->Civilization != OldP->Civilization || New == Old || New == World.GetRulerOf(OldP->Civilization) || HoldsOffice(World, New, Office->Id)) { return EReplaceOfficerResult::BadPerson; }
	return EReplaceOfficerResult::Ok;
}

EReplaceOfficerResult Replace(FXWWorld& World, FPersonHandle Old, FPersonHandle New)
{
	const EReplaceOfficerResult R = CanReplace(World, Old, New);
	if (R != EReplaceOfficerResult::Ok) { return R; }
	const FName Reason(TEXT("Appointed"));
	const FCivilizationHandle Civ = World.GetEntities().FindPerson(Old)->Civilization;
	const FOfficeDef* Office = GetOffice(World, Old);
	const FCityHandle City = Office->Line == EOfficeLine::Governor ? GovernedCity(World, Old, Civ) : FCityHandle();
	DismissFrom(World, Old, Office->Id, Reason);
	Appoint(World, New, Office->Id, Reason);
	if (City.IsSet())
	{
		MoveInto(World, New, City, Civ, Reason);
		XWGovernor::SetGovernor(World, City, New, Reason);
	}
	return EReplaceOfficerResult::Ok;
}

EAppointOfficeResult CanAppointOffice(const FXWWorld& World, FCivilizationHandle Civ, FPersonHandle Person, FName Office)
{
	const FOfficeDef* D = Find(Office);
	if (!D || D->Seats == 0) { return EAppointOfficeResult::NoOffice; }
	if (!IsOfficeOpen(World, Civ, *D)) { return EAppointOfficeResult::Locked; }
	const FPerson* P = World.GetEntities().FindPerson(Person);
	if (!P || P->IsMonster()) { return EAppointOfficeResult::BadPerson; }   // 原因分开写（原来四种都写「人选不符合条件」）
	if (!IsOfficeAge(P)) { return EAppointOfficeResult::NotAdult; }   // 不满 18（任官的岁数）
	if (P->Civilization != Civ) { return EAppointOfficeResult::OtherCiv; }
	if (Person == World.GetRulerOf(Civ)) { return EAppointOfficeResult::IsRuler; }
	if (HoldsOffice(World, Person, Office)) { return EAppointOfficeResult::AlreadyHolds; }
	if (ShouldRetire(World, Person, *P)) { return EAppointOfficeResult::TooOld; }   // 任了年头就告老：玩家与规则兜底挑人同一道线
	TArray<FPersonHandle> Holders;
	GetHolders(World, Civ, Office, Holders);
	if (Holders.Num() >= GetSeatLimit(World, Civ, *D)) { return EAppointOfficeResult::Full; }
	return EAppointOfficeResult::Ok;
}

EAppointOfficeResult AppointOffice(FXWWorld& World, FCivilizationHandle Civ, FPersonHandle Person, FName Office)
{
	const EAppointOfficeResult R = CanAppointOffice(World, Civ, Person, Office);
	if (R != EAppointOfficeResult::Ok) { return R; }
	return Appoint(World, Person, Office, TEXT("Appointed")) ? R : EAppointOfficeResult::NoOffice;
}

bool CanEnfeoffTo(const FXWWorld& World, FCityHandle CityHandle, FPersonHandle Lord)
{
	const FCity* City = World.GetCities().Find(CityHandle);
	const FPerson* P = World.GetEntities().FindPerson(Lord);
	if (!City || City->bIsCapital || !IsAdultMortal(P) || P->Civilization != City->Civilization || Lord == World.GetRulerOf(City->Civilization)) { return false; }
	if (FiefOfCity(World, CityHandle) != INDEX_NONE) { return false; }
	const int32 Fief = FiefOf(World, Lord);
	if (Fief == INDEX_NONE) { return true; }
	TArray<FCityHandle> Cities;   // 已经有封地：城数没到爵位的上限才能再封
	XWTerritory::GetCities(World, Fief, Cities);
	const FPeerageDef* Peer = FindPeerage(GetPeerRank(World, Lord));
	return Cities.Num() < (Peer ? Peer->MaxFiefs : 1);
}

bool EnfeoffTo(FXWWorld& World, FCityHandle CityHandle, FPersonHandle Lord)
{
	if (!CanEnfeoffTo(World, CityHandle, Lord)) { return false; }
	if (const int32 Fief = FiefOf(World, Lord); Fief != INDEX_NONE)   // 并进他的封地，这座城挑家臣当城主
	{
		XWTerritory::SetControl(World, Fief, CityHandle, true, TEXT("Enfeoffed"));
		const FPersonHandle Retainer = PickRetainer(World, CityHandle, Lord);
		if (Retainer.IsSet() && Retainer != XWGovernor::GetGovernor(World, CityHandle))
		{
			if (const FPersonHandle Old = XWGovernor::GetGovernor(World, CityHandle); Old.IsSet()) { DismissFrom(World, Old, GovernorOffice, TEXT("Enfeoffed")); }
			XWGovernor::SetGovernor(World, CityHandle, Retainer, TEXT("Retainer"));
		}
		return true;
	}
	const FPersonHandle Old = XWGovernor::GetGovernor(World, CityHandle);
	if (!SeatFief(World, CityHandle, Lord)) { return false; }
	if (Old.IsSet() && Old != Lord) { DismissFrom(World, Old, GovernorOffice, TEXT("Enfeoffed")); }
	XWGovernor::SetGovernor(World, CityHandle, Lord, TEXT("Enfeoffed"));
	return true;
}

const FPeerageDef* FindPeerage(int32 Rank)
{
	if (!PeersLoaded()) { TArray<FString> E; LoadPeerages(E); XWData::LogErrors(TEXT("Peerages"), E); }
	return PeerRows().FindByPredicate([Rank](const FPeerageDef& D) { return D.Rank == Rank; });
}

int32 GetPeerRank(const FXWWorld& World, FPersonHandle Person)
{
	const int32 Fief = FiefOf(World, Person);
	if (Fief == INDEX_NONE) { return 0; }
	return FMath::Clamp(XWNetwork::GetCount(World, FNetNode::Of(Person), FNetNode::OfOrganization(Fief), PeerRankCounter), 1, 5);   // 承袭来的没记数：至少男爵
}

FPersonHandle GetFiefLord(const FXWWorld& World, FCityHandle City)
{
	const int32 Fief = FiefOfCity(World, City);
	return Fief != INDEX_NONE ? LordOf(World, Fief) : FPersonHandle();
}

bool CanChangePeerage(const FXWWorld& World, FCivilizationHandle Civ, FPersonHandle Person, int32 Delta)
{
	const FPerson* P = World.GetEntities().FindPerson(Person);
	if (!P || P->Civilization != Civ || Delta == 0) { return false; }
	const int32 Rank = GetPeerRank(World, Person);
	return Rank > 0 && (Delta > 0 ? Rank < 5 : true);
}

bool ChangePeerage(FXWWorld& World, FCivilizationHandle Civ, FPersonHandle Person, int32 Delta)
{
	if (!CanChangePeerage(World, Civ, Person, Delta)) { return false; }
	if (Delta < 0) { XWNetwork::AddCount(World, FNetNode::Of(Person), FNetNode::Of(Civ), PeerLostCounter, -Delta); }   // 复爵读
	const int32 Fief = FiefOf(World, Person);
	const int32 Rank = GetPeerRank(World, Person);
	if (Rank + Delta <= 0)   // 男爵再削就除爵：封地撤掉
	{
		XWNetwork::SetLabel(World, FNetNode::Of(Person), FiefLordKind, FNetNode::OfOrganization(Fief), false, TEXT("Attainted"));
		DissolveFief(World, Fief);
		return true;
	}
	const int32 Now = XWNetwork::GetCount(World, FNetNode::Of(Person), FNetNode::OfOrganization(Fief), PeerRankCounter);
	XWNetwork::AddCount(World, FNetNode::Of(Person), FNetNode::OfOrganization(Fief), PeerRankCounter, FMath::Clamp(Rank + Delta, 1, 5) - Now);
	if (Delta < 0)   // 削爵：超过新爵上限的城收回（主城留着；后封的先收）
	{
		const FPeerageDef* Peer = FindPeerage(FMath::Clamp(Rank + Delta, 1, 5));
		ensureMsgf(Peer, TEXT("[XW.Offices] Peerages.csv has no rank %d"), FMath::Clamp(Rank + Delta, 1, 5));   // 读表时已查过 1 ~ 5 都在
		const FCityHandle Seat = GovernedCity(World, Person, Civ);
		TArray<FCityHandle> Cities;
		XWTerritory::GetCities(World, Fief, Cities);
		Cities.Remove(Seat);
		Cities.Sort([](const FCityHandle& A, const FCityHandle& B) { return A.Index < B.Index; });   // 确定性
		const int32 Keep = FMath::Max(0, (Peer ? Peer->MaxFiefs : 1) - (Seat.IsSet() ? 1 : 0));
		for (int32 I = Cities.Num() - 1; I >= Keep; --I) { XWTerritory::SetControl(World, Fief, Cities[I], false, TEXT("Stripped")); }
	}
	return true;
}

bool CanMoveFief(const FXWWorld& World, FCivilizationHandle Civ, FPersonHandle Lord, FCityHandle To)
{
	const FCity* City = World.GetCities().Find(To);
	const int32 Fief = FiefOf(World, Lord);
	if (Fief == INDEX_NONE || !City || City->Civilization != Civ || City->bIsCapital || FiefOfCity(World, To) != INDEX_NONE) { return false; }
	return GovernedCity(World, Lord, Civ).IsSet();
}

bool MoveFief(FXWWorld& World, FCivilizationHandle Civ, FPersonHandle Lord, FCityHandle To, float& OutYieldDiff)
{
	OutYieldDiff = 0.0f;
	if (!CanMoveFief(World, Civ, Lord, To)) { return false; }
	const int32 Fief = FiefOf(World, Lord);
	const FCityHandle Seat = GovernedCity(World, Lord, Civ);
	auto Total = [&World](FCityHandle C) { const FYields Y = XWCityYields::ComputeCityYields(World, C); float Sum = 0.0f; for (int32 T = 0; T < static_cast<int32>(EYieldType::Num); ++T) { Sum += Y.Get(static_cast<EYieldType>(T)); } return Sum; };
	OutYieldDiff = Total(To) - Total(Seat);
	XWTerritory::SetControl(World, Fief, Seat, false, TEXT("MovedFief"));
	XWTerritory::SetControl(World, Fief, To, true, TEXT("MovedFief"));
	if (const FPersonHandle Old = XWGovernor::GetGovernor(World, To); Old.IsSet() && Old != Lord) { DismissFrom(World, Old, GovernorOffice, TEXT("MovedFief")); }
	MoveInto(World, Lord, To, Civ, TEXT("MovedFief"));   // 原来的主城空出来，年头补缺补上总督
	XWGovernor::SetGovernor(World, To, Lord, TEXT("MovedFief"));
	return true;
}

int32 GetTitleRank(const FXWWorld& World, FPersonHandle Person)
{
	const FPerson* P = World.GetEntities().FindPerson(Person);
	return P && P->Civilization.IsSet() ? FMath::Clamp(XWNetwork::GetCount(World, FNetNode::Of(Person), FNetNode::Of(P->Civilization), TitleRankCounter), 0, 5) : 0;
}

void GrantTitle(FXWWorld& World, FCivilizationHandle Civ, FPersonHandle Person, int32 Rank)
{
	const int32 Now = XWNetwork::GetCount(World, FNetNode::Of(Person), FNetNode::Of(Civ), TitleRankCounter);
	const int32 Want = FMath::Clamp(Rank, 0, 5);
	if (Want > Now) { XWNetwork::AddCount(World, FNetNode::Of(Person), FNetNode::Of(Civ), TitleRankCounter, Want - Now); }
}

int32 GetPeerLost(const FXWWorld& World, FCivilizationHandle Civ, FPersonHandle Person)
{
	return XWNetwork::GetCount(World, FNetNode::Of(Person), FNetNode::Of(Civ), PeerLostCounter);
}

bool RestorePeerage(FXWWorld& World, FCivilizationHandle Civ, FPersonHandle Person)
{
	const FPerson* P = World.GetEntities().FindPerson(Person);
	if (!P || P->Civilization != Civ || GetPeerLost(World, Civ, Person) <= 0) { return false; }
	if (FiefOf(World, Person) != INDEX_NONE)
	{
		if (!CanChangePeerage(World, Civ, Person, 1)) { return false; }
		const int32 Fief = FiefOf(World, Person);
		XWNetwork::AddCount(World, FNetNode::Of(Person), FNetNode::OfOrganization(Fief), PeerRankCounter, 1);   // 不走 ChangePeerage：那条只在削的时候记削过几等
	}
	else { GrantTitle(World, Civ, Person, GetTitleRank(World, Person) + 1); }   // 除爵了的：先还成没有封地的爵，封地另走封赏
	XWNetwork::AddCount(World, FNetNode::Of(Person), FNetNode::Of(Civ), PeerLostCounter, -1);
	return true;
}

FPersonHandle GetEldestChild(const FXWWorld& World, FPersonHandle Parent, FCivilizationHandle Civ)
{
	return EldestChild(World, Parent, Civ);
}

void SetHereditary(FXWWorld& World, FPersonHandle Lord, bool bHereditary)
{
	const int32 Fief = FiefOf(World, Lord);
	if (Fief == INDEX_NONE) { return; }
	const FNetNode Org = FNetNode::OfOrganization(Fief);
	const int32 Now = XWNetwork::GetCount(World, FNetNode::Of(Lord), Org, HereditaryCounter);
	const int32 Want = bHereditary ? 1 : 0;
	if (Now != Want) { XWNetwork::AddCount(World, FNetNode::Of(Lord), Org, HereditaryCounter, Want - Now); }
}

bool IsHereditary(const FXWWorld& World, FPersonHandle Lord)
{
	const int32 Fief = FiefOf(World, Lord);
	return Fief != INDEX_NONE && XWNetwork::GetCount(World, FNetNode::Of(Lord), FNetNode::OfOrganization(Fief), HereditaryCounter) > 0;
}

bool CanInheritFief(const FXWWorld& World, FCityHandle Seat, FPersonHandle Heir)
{
	const FCity* City = World.GetCities().Find(Seat);
	const int32 Fief = City ? FiefOfCity(World, Seat) : INDEX_NONE;
	const FPerson* P = World.GetEntities().FindPerson(Heir);
	if (Fief == INDEX_NONE || !DeadLordOf(World, Fief).IsSet() || !IsAdultMortal(P) || P->Civilization != City->Civilization) { return false; }
	return Heir != World.GetRulerOf(City->Civilization) && FiefOf(World, Heir) == INDEX_NONE;
}

bool IsFiefAwaitingHeir(const FXWWorld& World, FCityHandle City)
{
	const int32 Fief = World.GetCities().Find(City) ? FiefOfCity(World, City) : INDEX_NONE;
	return Fief != INDEX_NONE && DeadLordOf(World, Fief).IsSet();
}

bool InheritFief(FXWWorld& World, FCityHandle Seat, FPersonHandle Heir)
{
	if (!CanInheritFief(World, Seat, Heir)) { return false; }
	const int32 Fief = FiefOfCity(World, Seat);
	const FCivilizationHandle Civ = World.GetCities().Find(Seat)->Civilization;
	DoInherit(World, Fief, DeadLordOf(World, Fief), Heir, Seat, Civ);
	XWGovernor::SetGovernor(World, Seat, Heir, TEXT("Inherited"));
	return true;
}

bool IsFiefSeat(const FXWWorld& World, FCityHandle CityHandle)
{
	const FCity* City = World.GetCities().Find(CityHandle);
	const int32 Fief = City ? FiefOfCity(World, CityHandle) : INDEX_NONE;
	return Fief != INDEX_NONE && LordOf(World, Fief) == XWGovernor::GetGovernor(World, *City);
}

FName GetSuccessionRule(const FXWWorld& World, FCivilizationHandle Civ)
{
	const FCivilization* C = World.GetEntities().FindCivilization(Civ);
	const FGod* God = C && C->PrimaryGod.IsSet() ? World.GetGods().Find(C->PrimaryGod) : nullptr;
	const FPathwayDef* Path = God ? XWPantheonContent::FindPathway(God->Pathway) : nullptr;
	return Path && !Path->Succession.IsNone() ? Path->Succession : FName(TEXT("Election"));
}

bool CanNameHeir(const FXWWorld& World, FCivilizationHandle Civ, FPersonHandle Person)
{
	const FPerson* P = World.GetEntities().FindPerson(Person);
	return IsAdultMortal(P) && P->Civilization == Civ && Person != World.GetRulerOf(Civ);
}

bool NameHeir(FXWWorld& World, FCivilizationHandle Civ, FPersonHandle Person)
{
	if (!CanNameHeir(World, Civ, Person)) { return false; }
	const FNetNode CivNode = FNetNode::Of(Civ);
	XWNetwork::SetLabel(World, FNetNode::Of(Person), HeirKind, CivNode, true, TEXT("HeirNamed"));   // 职守：一国一位，前任自动撤掉
	XWNetwork::AddCount(World, FNetNode::Of(Person), CivNode, HeirYearsCounter, -XWNetwork::GetCount(World, FNetNode::Of(Person), CivNode, HeirYearsCounter));
	return true;
}

namespace
{
	/** 旧机构作废了（被新机构接替）：它的官转到接替者同一位置的官——主事接主事，其余挑新机构里品最近、还有空位的；都没有就不当了 */
	void TransferReplaced(FXWWorld& World, FCivilizationHandle Civ)
	{
		for (const FInstitutionDef& New : XWInstitutions::GetAll())
		{
			if (New.Replaces.Num() == 0 || !XWInstitutions::IsFounded(World, Civ, New.Id)) { continue; }
			for (FName From : New.Replaces)
			{
				for (const FNetOrganization& Org : World.Network.Organizations)   // 组织 Id 序：确定
				{
					if (Org.Kind != From || !Org.bEnded || !XWNetwork::HasLabel(World, FNetNode::OfOrganization(Org.Id), TEXT("OrganOf"), FNetNode::Of(Civ))) { continue; }
					for (const FOfficeDef& Old : GetAll())
					{
						if (Old.Institution != From) { continue; }
						TArray<FNetNode> Nodes;
						XWNetwork::FindSubjectsToward(World, FNetNode::OfOrganization(Org.Id), Old.Id, Nodes);
						for (const FNetNode& N : Nodes)
						{
							XWNetwork::SetLabel(World, N, Old.Id, FNetNode::OfOrganization(Org.Id), false, TEXT("InstitutionReplaced"));
							const FPerson* P = World.GetEntities().FindPerson(N.AsPerson());
							if (!P || P->Civilization != Civ) { continue; }
							const FOfficeDef* Best = nullptr;
							for (const FOfficeDef& Cand : GetAll())
							{
								if (Cand.Institution != New.Id || Cand.Seats <= 0) { continue; }
								TArray<FPersonHandle> Now;
								GetHolders(World, Civ, Cand.Id, Now);
								if (Now.Num() >= GetSeatLimit(World, Civ, Cand)) { continue; }
								const bool bSameRole = Cand.bHead == Old.bHead;
								const bool bBestSameRole = Best && Best->bHead == Old.bHead;
								if (!Best || (bSameRole && !bBestSameRole) || (bSameRole == bBestSameRole && FMath::Abs(Cand.Grade - Old.Grade) < FMath::Abs(Best->Grade - Old.Grade))) { Best = &Cand; }
							}
							if (Best) { Appoint(World, N.AsPerson(), Best->Id, TEXT("InstitutionReplaced")); }
						}
					}
				}
			}
		}
	}
}

void TickTurn(FXWWorld& World)
{
	TArray<FCivilizationHandle> AllCivs;
	World.GetEntities().ForEachCivilization([&AllCivs](FCivilizationHandle H, const FCivilization&) { AllCivs.Add(H); });
	for (FCivilizationHandle Civ : AllCivs) { TransferReplaced(World, Civ); }   // 新旧交替

	TArray<FCityHandle> Cities;
	World.GetCities().GetAllCities(Cities);   // 注册表序：确定
	for (FCityHandle CityHandle : Cities)   // 在任的非首都城主补上总督之职（开新城的人就是第一位总督；封君不是总督）
	{
		const FCity* City = World.GetCities().Find(CityHandle);
		if (!City || City->bIsCapital) { continue; }
		const FPersonHandle Gov = XWGovernor::GetGovernor(World, *City);
		if (!World.GetEntities().FindPerson(Gov) || IsFiefSeat(World, CityHandle) || HoldsOffice(World, Gov, GovernorOffice)) { continue; }
		Appoint(World, Gov, GovernorOffice, TEXT("Seated"));
	}
	TArray<FCivilizationHandle> Civs;
	World.GetEntities().ForEachCivilization([&Civs](FCivilizationHandle H, const FCivilization&) { Civs.Add(H); });
	for (FCivilizationHandle Civ : Civs)   // 不再管城的总督撤职
	{
		TArray<FPersonHandle> Holders;
		GetHolders(World, Civ, GovernorOffice, Holders);
		for (FPersonHandle H : Holders) { if (!GovernedCity(World, H, Civ).IsSet()) { DismissFrom(World, H, GovernorOffice, TEXT("NoCity")); } }
	}
}

void TickYear(FXWWorld& World)
{
	TArray<FCivilizationHandle> Civs;
	World.GetEntities().ForEachCivilization([&Civs](FCivilizationHandle H, const FCivilization&) { Civs.Add(H); });
	for (FCivilizationHandle Civ : Civs)
	{
		const FCivilization* C = World.GetEntities().FindCivilization(Civ);
		const FCityHandle Capital = World.GetCities().GetCapitalOf(Civ);
		if (!C || !Capital.IsSet()) { continue; }
		const FPersonHandle King = XWGovernor::GetMonarch(World, Civ);

		// 告老：寿命快到的官自己告老；总督连城一起交出来
		for (FPersonHandle H : C->People)   // 名单序：确定
		{
			const FPerson* P = World.GetEntities().FindPerson(H);
			if (!P || H == King || !GetOffice(World, H) || !ShouldRetire(World, H, *P)) { continue; }
			const bool bGovernor = HoldsOffice(World, H, GovernorOffice);
			UE_LOG(LogXWCore, Log, TEXT("[XW.Offices] %s retires from office (age %d)"), *P->Name, P->Age);
			Dismiss(World, H, TEXT("Retired"));
			if (bGovernor) { if (const FCityHandle Seat = GovernedCity(World, H, Civ); Seat.IsSet()) { XWGovernor::SetGovernor(World, Seat, FPersonHandle(), TEXT("Retired")); } }
			FWorldEvent E;
			E.Kind = EWorldEventKind::OfficialRetired;
			E.Person = H;
			E.Civ = Civ;
			XWEvents::Note(World, MoveTemp(E));
		}

		// 禅让：王到 `Regime.AbdicateAge` 岁就把王位传给最信任的成年人（主角终身在位不让）
		if (GetSuccessionRule(World, Civ) == TEXT("Abdication") && King.IsSet() && King != World.GetProtagonist())
		{
			const FPerson* K = World.GetEntities().FindPerson(King);
			if (K && K->Age >= World.RegimeParams.AbdicateAge)
			{
				if (const FPersonHandle New = PickKing(World, Civ, King); New.IsSet())
				{
					Dismiss(World, New, TEXT("Abdication"));
					MoveInto(World, New, Capital, Civ, TEXT("Abdication"));
					XWGovernor::SetGovernor(World, Capital, New, TEXT("Abdication"));   // 王跟着首都城主同步
					FChronicleEntry Entry;
					Entry.Kind = EChronicleKind::KingChanged;
					Entry.Civ = Civ;
					Entry.City = Capital;
					Entry.Person = New;
					if (const FPerson* NP = World.GetEntities().FindPerson(New)) { Entry.SubjectName = NP->Name; }
					XWChronicle::Note(World, MoveTemp(Entry));
				}
			}
		}

		// 补缺：主事先补，其余品高的先补；王一级的王挑（犹格之国等临世），其余内政部的主事挑（没立就是王）；在任的官（总督不算）不超过成年人的 OfficialShare
		int32 Room = OfficialRoom(World, Civ);
		TArray<const FOfficeDef*> Order;
		for (const FOfficeDef& O : GetAll()) { if (O.Seats > 0 && IsOfficeOpen(World, Civ, O)) { Order.Add(&O); } }
		Order.StableSort([](const FOfficeDef& A, const FOfficeDef& B) { return A.bHead != B.bHead ? A.bHead : A.Grade < B.Grade; });
		for (const FOfficeDef* O : Order)
		{
			const FPersonHandle Interior = GetHead(World, Civ, TEXT("Inst.Interior"));
			const bool bKing = IsKingLevel(*O) || !Interior.IsSet();
			if (bKing && !KingDecidesNow(World, Civ)) { continue; }
			const FPersonHandle Picker = bKing ? King : Interior;
			for (int32 Guard = 0; Guard < 4 && Room > 0; ++Guard)
			{
				TArray<FPersonHandle> Holders;
				GetHolders(World, Civ, O->Id, Holders);
				if (Holders.Num() >= GetSeatLimit(World, Civ, *O)) { break; }
				const FPersonHandle Pick = PickForOffice(World, Civ, *O, Picker);
				if (!Pick.IsSet() || !Appoint(World, Pick, O->Id, bKing ? TEXT("KingAppointed") : TEXT("InteriorAppointed"))) { break; }
				--Room;
			}
		}
	}
}

void OnCityLost(FXWWorld& World, FCityHandle CityHandle)
{
	const FCity* City = World.GetCities().Find(CityHandle);
	if (!City) { return; }
	const FCivilizationHandle Civ = City->Civilization;
	if (const int32 Fief = FiefOfCity(World, CityHandle); Fief != INDEX_NONE) { XWTerritory::SetControl(World, Fief, CityHandle, false, TEXT("CityLost")); }   // 封地少一座城
	const FPersonHandle Gov = XWGovernor::GetGovernor(World, *City);
	if (Gov.IsSet())   // 打了败仗：本国三品以上的官看轻守城的城主；王亲自守的看轻王（少一些）
	{
		const bool bKing = Gov == XWGovernor::GetMonarch(World, Civ);
		const float Contempt = bKing ? World.RegimeParams.LostCityKingContempt : World.RegimeParams.LostCityContempt;
		const FCivilization* C = World.GetEntities().FindCivilization(Civ);
		for (FPersonHandle H : C ? C->People : TArray<FPersonHandle>())
		{
			if (H != Gov && World.GetEntities().FindPerson(H) && IsHighOfficial(World, H)) { XWNetwork::Add(World, FNetNode::Of(H), TEXT("Contempt"), FNetNode::Of(Gov), Contempt, TEXT("CityLost")); }
		}
	}
	if (!HoldsOffice(World, Gov, GovernorOffice)) { return; }
	const FCityHandle Capital = World.GetCities().GetCapitalOf(Civ);
	if (!Capital.IsSet() || Capital == CityHandle) { return; }
	XWGovernor::SetGovernor(World, CityHandle, FPersonHandle(), TEXT("CityLost"));
	DismissFrom(World, Gov, GovernorOffice, TEXT("CityLost"));
	if (World.GetCities().GetCityOf(Gov) == CityHandle) { World.GetCities().AddCitizen(Capital, Gov, World.GetEntities()); }   // 回首都，不跟着城走
}

void OnCityCaptured(FXWWorld& World, FCityHandle CityHandle, FPersonHandle Attacker)
{
	if (const int32 Fief = FiefOf(World, Attacker); Fief != INDEX_NONE) { XWTerritory::SetControl(World, Fief, CityHandle, true, TEXT("Conquered")); }   // 封君攻下的城归他的封地
}

void GetSeated(const FXWWorld& World, TSet<FPersonHandle>& Out)
{
	World.GetEntities().ForEachCivilization([&World, &Out](FCivilizationHandle, const FCivilization& C)
	{
		for (FPersonHandle H : C.People) { const FOfficeDef* O = GetOffice(World, H); if (O && O->Line != EOfficeLine::Governor) { Out.Add(H); } }   // 总督住在他管的城里照旧干活
	});
}

} // namespace XWOffices

// ---- 人物面板的只读口（只读，不改规则） ----

namespace XWOffices
{
	void GetFiefsOf(const FXWWorld& World, FPersonHandle Lord, TArray<FCityHandle>& Out)
	{
		Out.Reset();
		if (!Lord.IsSet()) { return; }
		World.GetCities().ForEachCity([&World, Lord, &Out](FCityHandle H, const FCity&)
		{
			if (GetFiefLord(World, H) == Lord) { Out.Add(H); }
		});
	}
}
