// Copyright Epic Games, Inc. All Rights Reserved.

#include "World/Loyalty.h"
#include "World/WorldEvents.h"
#include "World/Modifiers.h"
#include "World/Era.h"
#include "World/Chronicle.h"
#include "World/CityDefense.h"
#include "World/Diplomacy.h"
#include "World/Governor.h"
#include "World/Offices.h"
#include "World/Regime.h"
#include "World/Aging.h"
#include "World/Kin.h"
#include "World/Stances.h"
#include "Entity/Personality.h"
#include "Core/XWText.h"
#include "World/Territory.h"

#include "Entity/CityRegistry.h"
#include "Entity/DistrictRegistry.h"
#include "Entity/EntityRegistry.h"
#include "Entity/SequenceTable.h"
#include "World/Network.h"
#include "World/Serenity.h"
#include "World/XWWorld.h"
#include "World/WorldMovement.h"
#include "World/WorldVision.h"
#include "Core/XWDiag.h"
#include "Core/XWLog.h"

const TCHAR* GetPacifyResultName(EPacifyResult Result)
{
	switch (Result)
	{
	case EPacifyResult::Ok:             return XWText::Ptr(TEXT("Enum.EPacifyResult.Ok"));
	case EPacifyResult::NoCity:         return XWText::Ptr(TEXT("Enum.EPacifyResult.NoCity"));
	case EPacifyResult::NotCaptured:    return XWText::Ptr(TEXT("Enum.EPacifyResult.NotCaptured"));
	case EPacifyResult::AlreadyChosen:  return XWText::Ptr(TEXT("Enum.EPacifyResult.AlreadyChosen"));
	case EPacifyResult::BadKind:        return XWText::Ptr(TEXT("Enum.EPacifyResult.BadKind"));
	case EPacifyResult::EdifyForbidden: return XWText::Ptr(TEXT("Enum.EPacifyResult.EdifyForbidden"));
	default:                            return XWText::Ptr(TEXT("Enum.EPacifyResult.Default"));
	}
}

namespace XWLoyalty
{

namespace
{
	const FName IdentityKind(TEXT("Identification"));
	const FName LoyaltyKind(TEXT("Loyalty"));
	const FName FearKind(TEXT("Fear"));
	const FName TerrorKind(TEXT("Terror"));
	constexpr int32 MergeAlways = 1 << 20;

	/**
	 * 公民压力（文明6 的做法：邻近城市的人口 ÷ 距离）：返回本国这一边 —— 本城自己的人口先算一份
	 * （一座城首先向着它自己的人；漏了它，孤城永远只有外压），再加本国邻城；外国各自的压力写进 OutForeign
	 */
	float ComputeCitizenPressure(FCityHandle CityHandle, const FCity& City, const FXWWorld& World,
		TMap<FCivilizationHandle, float>& OutForeign)
	{
		const FLoyaltyParams& Params = World.LoyaltyParams;
		float Own = Params.CitizenPressureScale * (float)City.GetPopulation();

		TArray<FCityHandle> AllCities;
		World.GetCities().GetAllCities(AllCities);   // 注册表序：确定
		for (FCityHandle Other : AllCities)
		{
			if (Other == CityHandle) { continue; }
			const FCity* OtherCity = World.GetCities().Find(Other);
			if (!OtherCity) { continue; }

			const int32 Distance = World.GetGrid().GetDistance(City.CenterTile, OtherCity->CenterTile);
			if (Distance <= 0 || Distance > Params.CitizenPressureRange) { continue; }

			const float Magnitude = Params.CitizenPressureScale * (float)OtherCity->GetPopulation() / (float)Distance;
			if (OtherCity->Civilization == City.Civilization) { Own += Magnitude; }
			else { OutForeign.FindOrAdd(OtherCity->Civilization) += Magnitude; }
		}
		return Own;
	}

	enum class ELean : uint8 { Loyal, Neutral, Leaning };

	/** 他对哪个外国认同最高（只看还在的文明；打平取编号小的），返回那个认同值（没有为 0） */
	float GetBestForeign(const FXWWorld& World, FNetNode Me, FCivilizationHandle Own, FCivilizationHandle& OutBest)
	{
		OutBest = FCivilizationHandle();
		float BestValue = 0.0f;
		if (const FRelationBook* Book = XWNetwork::FindBook(World, Me))
		{
			for (const FRelationTie& Tie : Book->Ties)
			{
				const FCivilizationHandle C = Tie.Target.AsCivilization();
				if (!C.IsSet() || C == Own || !World.GetEntities().FindCivilization(C)) { continue; }
				const float V = Tie.Get(IdentityKind);
				if (V > BestValue || (V > 0.0f && V == BestValue && C.Index < OutBest.Index)) { OutBest = C; BestValue = V; }
			}
		}
		return BestValue;
	}

	/** 一个人对本国的态度（见头文件开头）；倒向时 OutToward 是对他认同最高的外国（打平取编号小的） */
	ELean GetLean(const FXWWorld& World, FPersonHandle H, const FPerson& Person, FCivilizationHandle Own, FPersonHandle King,
		FCivilizationHandle& OutToward)
	{
		OutToward = FCivilizationHandle();
		if (Person.bProtagonist || H == King) { return ELean::Loyal; }   // 主角、王不倒向别国

		const FNetNode Me = FNetNode::Of(H);
		const float OwnIdentity = XWNetwork::Get(World, Me, IdentityKind, FNetNode::Of(Own));
		FCivilizationHandle Best;
		const float BestValue = GetBestForeign(World, Me, Own, Best);

		const float Threshold = World.LoyaltyParams.LeanLoyaltyBelow;
		const float Loyalty = King.IsSet() ? XWNetwork::Get(World, Me, LoyaltyKind, FNetNode::Of(King)) : 0.0f;
		if (Best.IsSet() && BestValue > OwnIdentity && (!King.IsSet() || Loyalty < Threshold))
		{
			OutToward = Best;
			return ELean::Leaning;
		}
		if (OwnIdentity >= BestValue && (!King.IsSet() || Loyalty >= Threshold)) { return ELean::Loyal; }
		return ELean::Neutral;
	}

	/** 倒戈：忠于本国的人出城，其余的人跟城换国（`XWCityDefense::ChangeOwner`），编年史「城倒戈」 */
	void Defect(FXWWorld& World, FCityHandle CityHandle, FCivilizationHandle To)
	{
		const FCity* City = World.GetCities().Find(CityHandle);
		if (!City) { return; }
		const FCivilizationHandle From = City->Civilization;
		const FPersonHandle King = World.GetRulerOf(From);
		const FString Name = City->Name;

		const TArray<FPersonHandle> People = City->Citizens;
		for (FPersonHandle H : People)
		{
			const FPerson* Person = World.GetEntities().FindPerson(H);
			if (!Person || Person->IsMonster() || Person->Civilization != From) { continue; }
			FCivilizationHandle Unused;
			if (GetLean(World, H, *Person, From, King, Unused) == ELean::Loyal)
			{
				XWMovement::LeaveCity(World, H);   // 出不了城（周围没空地）就留下，算中立、跟城走（用户定甲）
			}
		}
		if (FCity* After = World.GetCities().Find(CityHandle); After && XWGovernor::GetGovernor(World, *After).IsSet() && !After->Citizens.Contains(XWGovernor::GetGovernor(World, *After)))
		{
			XWGovernor::SetGovernor(World, CityHandle, FPersonHandle(), TEXT("Defected"));   // 城主没跟城走：空缺，等新主人继承
		}
		if (!XWCityDefense::ChangeOwner(World, CityHandle, To)) { return; }

		const FCivilization* ToCiv = World.GetEntities().FindCivilization(To);
		const FCivilization* FromCiv = World.GetEntities().FindCivilization(From);
		UE_LOG(LogXWCore, Log, TEXT("[XW.Loyalty] %s defected to %s (formerly %s)"), *Name, ToCiv ? *ToCiv->Name : TEXT("?"), FromCiv ? *FromCiv->Name : TEXT("?"));

		FChronicleEntry Entry;
		Entry.Kind = EChronicleKind::CityDefected;
		Entry.City = CityHandle;
		Entry.SubjectName = Name;
		Entry.Civ = To;
		Entry.OtherCiv = From;
		XWChronicle::Note(World, MoveTemp(Entry));
	}

	/** 压服的对象：这国的头（有王是王，没有是领头人，1e-2c-4） */
	FPersonHandle GetRuler(const FXWWorld& World, const FCity& City)
	{
		return World.GetRulerOf(City.Civilization);
	}

	/**
	 * 把城里本国的人分开：心向别国的（OutLeaning，带上对那国与本国认同之差）、驻军强度（心向本国、站得起来的人按序列）。
	 * 只数本国的人、不数怪物；市民数组序 —— 确定
	 */
	FCityGarrison CollectGarrison(const FXWWorld& World, const FCity& City, TArray<TPair<FPersonHandle, float>>* OutLeaning)
	{
		FCityGarrison G;
		if (!City.Civilization.IsSet()) { return G; }
		const FNetNode Civ = FNetNode::Of(City.Civilization);
		const FPersonHandle Ruler = GetRuler(World, City);
		for (FPersonHandle H : City.Citizens)
		{
			const FPerson* P = World.GetEntities().FindPerson(H);
			if (!P || P->IsMonster() || P->Civilization != City.Civilization) { continue; }
			++G.People;
			const FNetNode Me = FNetNode::Of(H);
			FCivilizationHandle Unused;
			const float Own = XWNetwork::Get(World, Me, IdentityKind, Civ);
			const float Foreign = GetBestForeign(World, Me, City.Civilization, Unused);
			if (Foreign > Own && !P->bProtagonist)
			{
				++G.Leaning;
				if (!Ruler.IsSet() || XWNetwork::Get(World, Me, FearKind, FNetNode::Of(Ruler)) < World.LoyaltyParams.CowedFear) { ++G.Resisters; }
				if (OutLeaning) { OutLeaning->Add({ H, Foreign - Own }); }
			}
			else if (!P->IsIncapacitated())
			{
				G.Strength += GetSequenceGarrisonWeight(P->Rank);
			}
		}
		return G;
	}

	/**
	 * 人心散了：过半的人对谁都没有归属 —— 对本国、对任何外国的认同都低于线（按人头，只数本国的人、不数怪物）。
	 * 心向旧主的被占者、心向旧国的迁徙者不算（他们走倒戈或留着）
	 */
	/** 这座城的民心档（2.0 落地 B7-10） */
	int32 MoraleTierOf(const FXWWorld& World, const FCity& City)
	{
		TArray<FCityHandle> All;
		World.GetCities().GetAllCities(All);
		for (FCityHandle H : All) { if (World.GetCities().Find(H) == &City) { return FMath::Clamp((int32)XWSerenity::ComputeCityMorale(H, World).Level, 0, 4); } }
		return 1;
	}

	bool IsFallingApart(const FXWWorld& World, const FCity& City)
	{
		const float Line = World.LoyaltyParams.DisbandIdentityBelow * World.LoyaltyParams.DisbandLineByMorale[MoraleTierOf(World, City)];   // 民心越乱散伙线越高（B7-10）
		int32 Count = 0, Low = 0;
		const FNetNode Civ = FNetNode::Of(City.Civilization);
		for (FPersonHandle H : City.Citizens)
		{
			const FPerson* P = World.GetEntities().FindPerson(H);
			if (!P || P->IsMonster() || P->Civilization != City.Civilization) { continue; }
			++Count;
			const FNetNode Me = FNetNode::Of(H);
			FCivilizationHandle Unused;
			if (XWNetwork::Get(World, Me, IdentityKind, Civ) < Line && GetBestForeign(World, Me, City.Civilization, Unused) < Line) { ++Low; }
		}
		return Count > 0 && (float)Low > World.LoyaltyParams.DisbandShare * (float)Count;
	}

	/**
	 * 散伙（用户定甲）：城脱离本国，成了无信仰之城（与文明覆灭同一种城，别的文明照「占领」规则能拿走）；
	 * 忠于本国的人出城，其余本国的人留在城里变成无归属的人；区域、建筑、道具不动；城主空缺；是首都就另选
	 */
	void Disband(FXWWorld& World, FCityHandle CityHandle)
	{
		const FCity* City = World.GetCities().Find(CityHandle);
		if (!City) { return; }
		const FCivilizationHandle From = City->Civilization;
		const FPersonHandle King = World.GetRulerOf(From);
		const FString Name = City->Name;
		const bool bWasCapital = City->bIsCapital;

		XWCityDefense::EvacuateLoyalists(World, CityHandle);   // 犹格的城散伙：主角与非凡者先出城（L2d）
		City = World.GetCities().Find(CityHandle);
		const TArray<FPersonHandle> People = City->Citizens;
		for (FPersonHandle H : People)
		{
			const FPerson* Person = World.GetEntities().FindPerson(H);
			if (!Person || Person->IsMonster() || Person->Civilization != From) { continue; }
			FCivilizationHandle Unused;
			const bool bAdrift = XWNetwork::Get(World, FNetNode::Of(H), IdentityKind, FNetNode::Of(From)) < World.LoyaltyParams.DisbandIdentityBelow;   // 对本国也没了归属的人不算忠于本国
			if (!bAdrift && GetLean(World, H, *Person, From, King, Unused) == ELean::Loyal) { XWMovement::LeaveCity(World, H); }   // 出不了城的留下，变成无归属的人
		}
		FCity* After = World.GetCities().Find(CityHandle);
		const TArray<FPersonHandle> Staying = After->Citizens;
		for (FPersonHandle H : Staying)
		{
			const FPerson* Person = World.GetEntities().FindPerson(H);
			if (Person && Person->Civilization == From) { World.GetEntities().ReassignPerson(H, FCivilizationHandle()); }
		}
		XWGovernor::SetGovernor(World, CityHandle, FPersonHandle(), TEXT("Faithless"));
		After->Civilization = FCivilizationHandle();
		After->bFaithless = true;
		After->bUnclaimed = false;   // 有人，不是空城
		After->bIsCapital = false;
		XWVision::RefreshKnowledge(World, From);
		if (bWasCapital) { XWCityDefense::PickCapital(World, From); }

		const FCivilization* FromCiv = World.GetEntities().FindCivilization(From);
		UE_LOG(LogXWCore, Log, TEXT("[XW.Loyalty] %s disbanded: it left %s and became a faithless city"), *Name, FromCiv ? *FromCiv->Name : TEXT("?"));

		FChronicleEntry Entry;
		Entry.Kind = EChronicleKind::CityDisbanded;
		Entry.City = CityHandle;
		Entry.SubjectName = Name;
		Entry.Civ = From;
		XWChronicle::Note(World, MoveTemp(Entry));
	}
}

FCityCare GetCityCare(FCityHandle CityHandle, const FXWWorld& World)
{
	FCityCare Care;
	const FCity* City = World.GetCities().Find(CityHandle);
	if (!City) { return Care; }
	Care.Governance = 0.0f;   // 职位的效果随政体职位删了（2.0 落地 B7）；照料的「政体」一项留着显示 0
	Care.Buildings = XWModifiers::Apply(World, FModifierTarget::OfCity(CityHandle), TEXT("IdentityPerYear"), 0.0f) - Care.Governance;   // 效果骨架的其余来源：旧日方尖碑（3d-3）、教义（5c）、体制整体效果（5d-1）
	return Care;
}

namespace
{
	/** 一座城自己投（按本国政体：城主占比、主信本国主神的市民的票重，5k）；各国得票（占全城的比例）。Voters = 投票的人数（含城主） */
	void TallyCity(FCityHandle CityHandle, const FXWWorld& World, TMap<FCivilizationHandle, float>& Votes, int32& OutVoters)
	{
		OutVoters = 0;
		const FCity* City = World.GetCities().Find(CityHandle);
		if (!City || !City->Civilization.IsSet()) { return; }
		const FCivilizationHandle Own = City->Civilization;
		const FPersonHandle King = World.GetRulerOf(Own);
		const FRegimeDef* Polity = XWRegime::GetCurrent(World, Own, ERegimeKind::Polity);
		const FCivilization* OwnCiv = World.GetEntities().FindCivilization(Own);
		const float FaithWeight = Polity ? Polity->DefectFaithWeight : 1.0f;

		// 城主（在任才算，出城的不算；主角例外，见 `IsGovernorPresent`）
		const FPerson* Governor = XWGovernor::IsGovernorPresent(CityHandle, World) ? World.GetEntities().FindPerson(XWGovernor::GetGovernor(World, *City)) : nullptr;
		if (Governor && (Governor->IsMonster() || Governor->Civilization != Own)) { Governor = nullptr; }

		TArray<FPersonHandle> Voters;   // 市民，不含城主
		float WeightSum = 0.0f;
		auto WeightOf = [&World, OwnCiv, FaithWeight](const FPerson& P) { return OwnCiv && OwnCiv->PrimaryGod.IsSet() && P.MainGod == OwnCiv->PrimaryGod ? FaithWeight : 1.0f; };   // 神授：主信本国主神的一票算 1.25
		for (FPersonHandle H : City->Citizens)
		{
			const FPerson* P = World.GetEntities().FindPerson(H);
			if (!P || P->IsMonster() || P->Civilization != Own || (Governor && H == XWGovernor::GetGovernor(World, *City))) { continue; }
			Voters.Add(H);
			WeightSum += WeightOf(*P);
		}
		const float BaseShare = Polity && Polity->DefectGovernorShare >= 0.0f ? Polity->DefectGovernorShare : World.LoyaltyParams.GovernorShare;
		const float GovernorShare = Governor ? (Voters.IsEmpty() ? 1.0f : BaseShare) : 0.0f;
		OutVoters = Voters.Num() + (Governor ? 1 : 0);

		auto Cast = [&World, &Votes, Own, King](FPersonHandle H, const FPerson& P, float Weight)
		{
			FCivilizationHandle To;
			if (GetLean(World, H, P, Own, King, To) == ELean::Leaning) { Votes.FindOrAdd(To) += Weight; }
		};
		if (Governor) { Cast(XWGovernor::GetGovernor(World, *City), *Governor, GovernorShare); }
		for (FPersonHandle H : Voters)
		{
			const FPerson& P = *World.GetEntities().FindPerson(H);
			Cast(H, P, WeightSum > 0.0f ? (1.0f - GovernorShare) * WeightOf(P) / WeightSum : 0.0f);
		}
	}

	/** 得票最多的那国（同票取编号小的） */
	void PickTop(const TMap<FCivilizationHandle, float>& Votes, FDefectionPoll& Out)
	{
		TArray<FCivilizationHandle> Keys;
		Votes.GetKeys(Keys);
		Keys.Sort([](FCivilizationHandle A, FCivilizationHandle B) { return A.Index < B.Index; });   // 同票取编号小的
		for (FCivilizationHandle C : Keys)
		{
			if (Votes[C] > Out.Share) { Out.Share = Votes[C]; Out.LeaningTo = C; }
		}
	}

	/** 只看这一座城（不合领地；「不分心」用） */
	FDefectionPoll PollCity(FCityHandle CityHandle, const FXWWorld& World)
	{
		FDefectionPoll Out;
		TMap<FCivilizationHandle, float> Votes;
		int32 Voters = 0;
		TallyCity(CityHandle, World, Votes, Voters);
		PickTop(Votes, Out);
		return Out;
	}
}

FDefectionPoll Poll(FCityHandle CityHandle, const FXWWorld& World)
{
	FDefectionPoll Out;
	const FCity* City = World.GetCities().Find(CityHandle);
	if (!City || !City->Civilization.IsSet()) { return Out; }
	const FRegimeDef* Polity = XWRegime::GetCurrent(World, City->Civilization, ERegimeKind::Polity);
	TArray<FCityHandle> Group = { CityHandle };
	if (Polity && Polity->bDefectTerritory)   // 封建、贵族：同一片领地的本国城合起来投一次，按投票人数加权（5k）
	{
		TArray<FCityHandle> Shared;
		XWTerritory::GetSharedTerritory(World, CityHandle, Shared);
		for (FCityHandle C : Shared) { const FCity* O = World.GetCities().Find(C); if (O && O->Civilization == City->Civilization) { Group.AddUnique(C); } }
		Group.Sort([](FCityHandle A, FCityHandle B) { return A.Index < B.Index; });
	}
	TMap<FCivilizationHandle, float> Total;
	int32 TotalVoters = 0;
	for (FCityHandle C : Group)
	{
		TMap<FCivilizationHandle, float> Votes;
		int32 Voters = 0;
		TallyCity(C, World, Votes, Voters);
		for (const TPair<FCivilizationHandle, float>& V : Votes) { Total.FindOrAdd(V.Key) += V.Value * (float)Voters; }
		TotalVoters += Voters;
	}
	if (TotalVoters > 0) { for (TPair<FCivilizationHandle, float>& V : Total) { V.Value /= (float)TotalVoters; } }
	PickTop(Total, Out);
	Out.Cities = Group.Num();
	return Out;
}

FCityGarrison GetGarrison(FCityHandle CityHandle, const FXWWorld& World)
{
	const FCity* City = World.GetCities().Find(CityHandle);
	return City ? CollectGarrison(World, *City, nullptr) : FCityGarrison();
}

void TickYearPressure(FXWWorld& World)
{
	const FLoyaltyParams& Params = World.LoyaltyParams;
	TArray<FCityHandle> Cities;
	World.GetCities().GetAllCities(Cities);   // 注册表序：确定
	for (FCityHandle CityHandle : Cities)
	{
		const FCity* City = World.GetCities().Find(CityHandle);
		if (!City || !City->Civilization.IsSet()) { continue; }
		TArray<TPair<FPersonHandle, float>> Leaning;
		const FCityGarrison G = CollectGarrison(World, *City, &Leaning);
		const FPersonHandle Ruler = GetRuler(World, *City);
		if (Leaning.IsEmpty() || G.Strength <= 0.0f || !Ruler.IsSet()) { continue; }
		const float Fear = FMath::Min(Params.GarrisonFearMax, Params.GarrisonFearPerStrength * G.Strength / (float)Leaning.Num());
		FRelationWriteOptions Options;
		Options.Reason = TEXT("Garrison");
		Options.MergeTurns = MergeAlways;
		for (const TPair<FPersonHandle, float>& L : Leaning)
		{
			const FNetNode Me = FNetNode::Of(L.Key);
			XWNetwork::Add(World, Me, FearKind, FNetNode::Of(Ruler), Fear, Options);
			XWNetwork::Add(World, Me, TerrorKind, FNetNode::MakeSelf(), Params.GarrisonTerrorPerYear, Options);
		}
	}
}

void TickYearJudge(FXWWorld& World)
{
	const FLoyaltyParams& Params = World.LoyaltyParams;

	TArray<FCityHandle> Cities;
	World.GetCities().GetAllCities(Cities);   // 注册表序：确定

	// --- 城对人心的拉扯写进认同 ---
	for (FCityHandle CityHandle : Cities)
	{
		const FCity* City = World.GetCities().Find(CityHandle);
		if (!City || !City->Civilization.IsSet()) { continue; }
		const FCivilizationHandle Civ = City->Civilization;

		// 邻国吸引：外国 X 的压力大过本国这一边时，对 X + 两者之差（封顶）
		TMap<FCivilizationHandle, float> Foreign;
		const float Own = ComputeCitizenPressure(CityHandle, *City, World, Foreign);
		TArray<TPair<FCivilizationHandle, float>> Pulls;
		for (const TPair<FCivilizationHandle, float>& F : Foreign)
		{
			if (F.Value > Own) { Pulls.Add({ F.Key, FMath::Min(Params.PullMaxPerYear, F.Value - Own) }); }
		}
		Pulls.Sort([](const TPair<FCivilizationHandle, float>& A, const TPair<FCivilizationHandle, float>& B) { return A.Key.Index < B.Key.Index; });

		// 本国的照料（每年）
		const FCityCare Care = GetCityCare(CityHandle, World);
		const TPair<const TCHAR*, float> Cares[] = {
			{ TEXT("Buildings"), Care.Buildings }, { TEXT("Governance"), Care.Governance } };

		const TArray<FPersonHandle> People = City->Citizens;
		for (FPersonHandle H : People)
		{
			const FPerson* Person = World.GetEntities().FindPerson(H);
			if (!Person || Person->IsMonster() || Person->Civilization != Civ) { continue; }
			const FNetNode Me = FNetNode::Of(H);
			FRelationWriteOptions Options;
			Options.MergeTurns = MergeAlways;
			Options.Reason = TEXT("NeighborPull");
			for (const TPair<FCivilizationHandle, float>& P : Pulls)
			{
				XWNetwork::Add(World, Me, IdentityKind, FNetNode::Of(P.Key), P.Value, Options);
			}
			for (const TPair<const TCHAR*, float>& C : Cares)
			{
				if (C.Value == 0.0f) { continue; }
				Options.Reason = C.Key;
				XWNetwork::Add(World, Me, IdentityKind, FNetNode::Of(Civ), C.Value, Options);
			}
		}
	}

	// --- 投票：先全部判完再倒戈、散伙，边判边改会让后判的城看到已经变了的世界 ---
	TArray<TPair<FCityHandle, FCivilizationHandle>> Defections;
	TArray<FCityHandle> Disbands;
	for (FCityHandle CityHandle : Cities)
	{
		const FCity* City = World.GetCities().Find(CityHandle);
		if (!City || !City->Civilization.IsSet()) { continue; }
		const FDefectionPoll Result = Poll(CityHandle, World);
		if (Result.LeaningTo.IsSet() && Result.Share > Params.DefectThreshold * Params.DefectLineByMorale[MoraleTierOf(World, *City)])   // 民心越低倒戈门槛越低（B7-10）
		{
			Defections.Add({ CityHandle, Result.LeaningTo });
		}
		else if (IsFallingApart(World, *City))
		{
			Disbands.Add(CityHandle);
		}
	}
	for (const TPair<FCityHandle, FCivilizationHandle>& D : Defections)
	{
		Defect(World, D.Key, D.Value);
	}
	for (FCityHandle C : Disbands)
	{
		Disband(World, C);
	}
}

namespace
{
	/** 效果骨架的条件「不分心」：全城没有人倒向别国（旧日方尖碑 +1 文化；3d-3 由建筑表的 CultureWhenUndivided 改来） */
	bool LoyaltyCondUndivided(const FXWWorld& World, const FModifierTarget& Target, FName)
	{
		return Target.City.IsSet() && PollCity(Target.City, World).Share <= 0.0f;
	}
	FXWModifierConditionRegistrar GLoyaltyUndivided(TEXT("Undivided"), &LoyaltyCondUndivided, ModifierRangeBit(EModifierScope::City), false);
}

// ---------------- 攻下的城：怀柔 / 镇压 / 教化（第 5 步 5k） ----------------

namespace
{
	const FName ConciliateKind(TEXT("Conciliate"));
	const FName SuppressKind(TEXT("Suppress"));
	const FName EdifyKind(TEXT("Edify"));

	int32 TurnsPerYear(const FXWWorld& World) { return FMath::Max(1, World.AgingParams.TurnsPerYear); }

	/** 对外国的认同里最高的那份（倒向别国的程度；镇压挑带头人用） */
	float ForeignPull(const FXWWorld& World, FPersonHandle H, FCivilizationHandle Own)
	{
		float Best = 0.0f;
		if (const FRelationBook* Book = XWNetwork::FindBook(World, FNetNode::Of(H)))
		{
			for (const FRelationTie& Tie : Book->Ties)
			{
				if (Tie.Target.Kind == ENetNodeKind::Civilization && Tie.Target.AsCivilization() != Own) { Best = FMath::Max(Best, Tie.Get(IdentityKind)); }
			}
		}
		return Best;
	}

	/** 城里本国的人（不含怪物） */
	void OwnPeople(const FXWWorld& World, const FCity& City, TArray<FPersonHandle>& Out)
	{
		for (FPersonHandle H : City.Citizens)
		{
			const FPerson* P = World.GetEntities().FindPerson(H);
			if (P && !P->IsMonster() && P->Civilization == City.Civilization) { Out.Add(H); }
		}
	}

	void Suppress(FXWWorld& World, FCityHandle CityHandle)
	{
		const FLoyaltyParams& P = World.LoyaltyParams;
		const FCity* City = World.GetCities().Find(CityHandle);
		const FCivilizationHandle Own = City->Civilization;
		const FPersonHandle King = World.GetRulerOf(Own);
		const FPersonHandle Governor = XWGovernor::GetGovernor(World, *City);
		TArray<FPersonHandle> People;
		OwnPeople(World, *City, People);
		TArray<TPair<float, FPersonHandle>> Ranked;
		for (FPersonHandle H : People) { if (H != King && H != Governor) { const float F = ForeignPull(World, H, Own); if (F > 0.0f) { Ranked.Emplace(F, H); } } }
		Ranked.StableSort([](const TPair<float, FPersonHandle>& A, const TPair<float, FPersonHandle>& B) { return A.Key > B.Key; });   // 同分按市民名单序
		TArray<FPersonHandle> Executed;
		for (int32 I = 0; I < Ranked.Num() && I < P.SuppressCount; ++I) { Executed.Add(Ranked[I].Value); }

		// 记仇的人：死者的父母、子女、兄弟姐妹、配偶，和把他当朋友、挚友、恋人的人（先算好，人死了关系还在）
		TArray<FPersonHandle> Mourners;
		for (FPersonHandle D : Executed)
		{
			TArray<FPersonHandle> Kin;
			XWKin::GetChildren(World, D, Kin);
			XWKin::GetSiblings(World, D, Kin);
			Kin.Add(XWKin::GetFather(World, D));
			Kin.Add(XWKin::GetMother(World, D));
			Kin.Add(XWKin::GetSpouse(World, D));
			for (const TCHAR* Bond : { TEXT("Friend"), TEXT("BestFriend"), TEXT("Lover") })
			{
				TArray<FNetNode> Nodes;
				XWNetwork::FindSubjectsToward(World, FNetNode::Of(D), Bond, Nodes);
				for (const FNetNode& N : Nodes) { Kin.Add(N.AsPerson()); }
			}
			for (FPersonHandle K : Kin) { if (K.IsSet() && !Executed.Contains(K)) { Mourners.AddUnique(K); } }
		}
		for (FPersonHandle D : Executed) { World.KillPerson(D, Governor, TEXT("Suppressed")); }
		for (FPersonHandle M : Mourners)
		{
			if (!World.GetEntities().FindPerson(M)) { continue; }
			if (Governor.IsSet() && Governor != M) { XWNetwork::Add(World, FNetNode::Of(M), TEXT("Hatred"), FNetNode::Of(Governor), P.SuppressHatred, TEXT("Suppressed")); }
			if (King.IsSet() && King != M && King != Governor) { XWNetwork::Add(World, FNetNode::Of(M), TEXT("Hatred"), FNetNode::Of(King), P.SuppressHatred, TEXT("Suppressed")); }
		}
		TArray<FPersonHandle> Rest;
		if (const FCity* After = World.GetCities().Find(CityHandle)) { OwnPeople(World, *After, Rest); }
		for (FPersonHandle H : Rest)
		{
			if (H == King || H == Governor) { continue; }
			if (King.IsSet()) { XWNetwork::Add(World, FNetNode::Of(H), FearKind, FNetNode::Of(King), P.SuppressFear, TEXT("Suppressed")); }
			XWNetwork::Add(World, FNetNode::Of(H), TerrorKind, FNetNode::MakeSelf(), P.SuppressTerror, TEXT("Suppressed"));
		}
		UE_LOG(LogXWCore, Log, TEXT("[XW.Loyalty] suppression in city %d: %d executed, %d mourners"), CityHandle.Index, Executed.Num(), Mourners.Num());
	}

	/** 怀柔的产出折扣（效果骨架提供方，城的各项产出 %） */
	void ProvidePacify(const FXWWorld& World, const FModifierTarget& Target, const FModifierQuery& Query, TArray<FModifierHit>& Out)
	{
		XW_DIAG_SCOPE("Mod: Pacify");   // 性能取样（L9c 加成提速）
		if (Target.Scope != EModifierScope::City) { return; }
		const FCity* City = World.GetCities().Find(Target.City);
		if (!City || City->PacifyKind != ConciliateKind || World.GetCurrentTurn() >= City->PacifyUntil) { return; }
		static const TCHAR* Yields[] = { TEXT("YieldPct.Food"), TEXT("YieldPct.Production"), TEXT("YieldPct.Gold"), TEXT("YieldPct.Science"), TEXT("YieldPct.Culture"), TEXT("YieldPct.Divinity") };
		for (const TCHAR* Y : Yields)
		{
			if (!Query.Wants(FName(Y))) { continue; }
			FModifierHit& Hit = Out.AddDefaulted_GetRef();
			Hit.SourceKind = TEXT("Pacify");
			Hit.SourceId = ConciliateKind;
			if (Query.bNames) { Hit.SourceName = XWText::Str(TEXT("Pacify.Conciliate")); }
			Hit.Entry.Effect = FName(Y);
			Hit.Entry.Value = World.LoyaltyParams.ConciliateYieldPct;
		}
	}
	FXWModifierProviderRegistrar GPacifyProvider(&ProvidePacify);
}

int32 GetPacifyTurnsLeft(const FXWWorld& World, FCityHandle CityHandle)
{
	const FCity* City = World.GetCities().Find(CityHandle);
	if (!City || City->CapturedTurn == INDEX_NONE || !City->PacifyKind.IsNone()) { return 0; }
	return FMath::Max(0, City->CapturedTurn + World.LoyaltyParams.PacifyWindowYears * TurnsPerYear(World) - World.GetCurrentTurn());
}

EPacifyResult CanPacify(const FXWWorld& World, FCityHandle CityHandle, FName Kind)
{
	const FCity* City = World.GetCities().Find(CityHandle);
	if (!City || !City->Civilization.IsSet()) { return EPacifyResult::NoCity; }
	if (Kind != ConciliateKind && Kind != SuppressKind && Kind != EdifyKind) { return EPacifyResult::BadKind; }
	if (!City->PacifyKind.IsNone()) { return EPacifyResult::AlreadyChosen; }
	if (GetPacifyTurnsLeft(World, CityHandle) <= 0) { return EPacifyResult::NotCaptured; }
	if (Kind == EdifyKind)   // 教化要本国有主神（守眠教义不传那一条随教会 2026-11-08 删，D2-6）
	{
		const FCivilization* Civ = World.GetEntities().FindCivilization(City->Civilization);
		if (!Civ || !Civ->PrimaryGod.IsSet()) { return EPacifyResult::EdifyForbidden; }
	}
	return EPacifyResult::Ok;
}

EPacifyResult Pacify(FXWWorld& World, FCityHandle CityHandle, FName Kind)
{
	const EPacifyResult R = CanPacify(World, CityHandle, Kind);
	if (R != EPacifyResult::Ok) { return R; }
	FCity* City = World.GetCities().Find(CityHandle);
	City->PacifyKind = Kind;
	City->PacifyUntil = Kind == SuppressKind ? World.GetCurrentTurn() : World.GetCurrentTurn() + World.LoyaltyParams.PacifyYears * TurnsPerYear(World);
	if (Kind == SuppressKind) { Suppress(World, CityHandle); }
	{
		FWorldEvent Done;   // 内容审核第 3 批：神谕「城破后怀柔」听它
		Done.Kind = EWorldEventKind::CityPacified;
		Done.Civ = World.GetCities().Find(CityHandle)->Civilization;
		Done.City = CityHandle;
		Done.Id = Kind;
		XWEvents::Note(World, MoveTemp(Done));
	}
	return EPacifyResult::Ok;
}

void TickTurnPacify(FXWWorld& World)
{
	TArray<FCityHandle> Cities;
	World.GetCities().GetAllCities(Cities);
	for (FCityHandle H : Cities)
	{
		const FCity* City = World.GetCities().Find(H);
		if (!City || World.IsPlayerControlled(City->Civilization) || GetPacifyTurnsLeft(World, H) <= 0) { continue; }
		const FPerson* Gov = World.GetEntities().FindPerson(XWGovernor::GetGovernor(World, *City));
		if (!Gov) { continue; }   // 等城主到任再定
		const FCivilization* Civ = World.GetEntities().FindCivilization(City->Civilization);
		const float Faith = Civ ? XWStances::GetFaith(World, XWGovernor::GetGovernor(World, *City), Civ->PrimaryGod) : 0.0f;
		// 性格系数 0.8 ~ 1.25；信仰度 0 ~ 100 换到同一个范围比
		const TPair<FName, float> Options[] = {
			{ ConciliateKind, XWPersonality::GetTrait(Gov->Personality, ETendency::Warmth) },
			{ SuppressKind, XWPersonality::GetTrait(Gov->Personality, ETendency::Vengeance) },
			{ EdifyKind, World.LoyaltyParams.EdifyPickBase + World.LoyaltyParams.EdifyPickFaith * Faith / 100.0f } };
		FName Pick;
		float Best = -1.0f;
		for (const TPair<FName, float>& O : Options)   // 同分取靠前的
		{
			if (O.Value > Best && CanPacify(World, H, O.Key) == EPacifyResult::Ok) { Best = O.Value; Pick = O.Key; }
		}
		if (!Pick.IsNone()) { Pacify(World, H, Pick); }
	}
}

void TickYearPacify(FXWWorld& World)
{
	const FLoyaltyParams& P = World.LoyaltyParams;
	TArray<FCityHandle> Cities;
	World.GetCities().GetAllCities(Cities);
	for (FCityHandle H : Cities)
	{
		const FCity* City = World.GetCities().Find(H);
		if (!City || World.GetCurrentTurn() >= City->PacifyUntil || (City->PacifyKind != ConciliateKind && City->PacifyKind != EdifyKind)) { continue; }
		const FCivilization* Civ = World.GetEntities().FindCivilization(City->Civilization);
		const FPersonHandle King = World.GetRulerOf(City->Civilization);
		const bool bConciliate = City->PacifyKind == ConciliateKind;
		TArray<FPersonHandle> People;
		OwnPeople(World, *City, People);
		for (FPersonHandle Who : People)
		{
			if (Who == King) { continue; }
			if (bConciliate && King.IsSet())
			{
				XWNetwork::Add(World, FNetNode::Of(Who), TEXT("Affection"), FNetNode::Of(King), P.ConciliateAffection, TEXT("Conciliate"));
				XWNetwork::Add(World, FNetNode::Of(Who), TEXT("Trust"), FNetNode::Of(King), P.ConciliateTrust, TEXT("Conciliate"));
			}
			else if (!bConciliate && Civ && Civ->PrimaryGod.IsSet())
			{
				XWStances::AddFaith(World, Who, Civ->PrimaryGod, P.EdifyFaith, TEXT("Edify"));
			}
		}
	}
}

} // namespace XWLoyalty
