// Copyright Epic Games, Inc. All Rights Reserved.

#include "World/Loyalty.h"
#include "World/Modifiers.h"
#include "World/Era.h"
#include "World/Chronicle.h"
#include "World/CityDefense.h"
#include "World/Diplomacy.h"
#include "World/Governor.h"
#include "World/Offices.h"
#include "World/Regime.h"
#include "World/Territory.h"

#include "Entity/CityRegistry.h"
#include "Entity/DistrictRegistry.h"
#include "Entity/EntityRegistry.h"
#include "Entity/SequenceTable.h"
#include "World/Network.h"
#include "World/Serenity.h"
#include "World/XWWorld.h"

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
				World.LeaveCity(H);   // 出不了城（周围没空地）就留下，算中立、跟城走（用户定甲）
			}
		}
		if (FCity* After = World.GetCities().Find(CityHandle); After && XWGovernor::GetGovernor(World, *After).IsSet() && !After->Citizens.Contains(XWGovernor::GetGovernor(World, *After)))
		{
			XWGovernor::SetGovernor(World, CityHandle, FPersonHandle(), TEXT("Defected"));   // 城主没跟城走：空缺，等新主人继承
		}
		if (!XWCityDefense::ChangeOwner(World, CityHandle, To)) { return; }

		const FCivilization* ToCiv = World.GetEntities().FindCivilization(To);
		const FCivilization* FromCiv = World.GetEntities().FindCivilization(From);
		UE_LOG(LogTemp, Log, TEXT("[XW] %s defected to %s (formerly %s)"), *Name, ToCiv ? *ToCiv->Name : TEXT("?"), FromCiv ? *FromCiv->Name : TEXT("?"));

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
	bool IsFallingApart(const FXWWorld& World, const FCity& City)
	{
		int32 Count = 0, Low = 0;
		const FNetNode Civ = FNetNode::Of(City.Civilization);
		for (FPersonHandle H : City.Citizens)
		{
			const FPerson* P = World.GetEntities().FindPerson(H);
			if (!P || P->IsMonster() || P->Civilization != City.Civilization) { continue; }
			++Count;
			const FNetNode Me = FNetNode::Of(H);
			FCivilizationHandle Unused;
			const float Line = World.LoyaltyParams.DisbandIdentityBelow;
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

		const TArray<FPersonHandle> People = City->Citizens;
		for (FPersonHandle H : People)
		{
			const FPerson* Person = World.GetEntities().FindPerson(H);
			if (!Person || Person->IsMonster() || Person->Civilization != From) { continue; }
			FCivilizationHandle Unused;
			const bool bAdrift = XWNetwork::Get(World, FNetNode::Of(H), IdentityKind, FNetNode::Of(From)) < World.LoyaltyParams.DisbandIdentityBelow;   // 对本国也没了归属的人不算忠于本国
			if (!bAdrift && GetLean(World, H, *Person, From, King, Unused) == ELean::Loyal) { World.LeaveCity(H); }   // 出不了城的留下，变成无归属的人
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
		World.RefreshKnowledge(From);
		if (bWasCapital) { XWCityDefense::PickCapital(World, From); }

		const FCivilization* FromCiv = World.GetEntities().FindCivilization(From);
		UE_LOG(LogTemp, Log, TEXT("[XW] %s disbanded: it left %s and became a faithless city"), *Name, FromCiv ? *FromCiv->Name : TEXT("?"));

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
	Care.Governance = XWOffices::GetSeatEffect(CityHandle, TEXT("IdentityPerYear"), World);   // 职位给的「本城认同」，按任职者缩放（5f 起在职位表，也在骨架里，这里只拆出来显示）
	Care.Buildings = XWModifiers::Apply(World, FModifierTarget::OfCity(CityHandle), TEXT("IdentityPerYear"), 0.0f) - Care.Governance;   // 效果骨架的其余来源：旧日方尖碑（3d-3）、教义（5c）、体制整体效果（5d-1）
	if (World.IsPlayerControlled(City->Civilization) && City->UnrestGod.IsSet())   // 犹格的城信仰动荡拖着（B-b）
	{
		Care.FaithUnrest = -World.FaithParams.YogUnrestIdentityPerYear;
	}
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
			{ TEXT("Buildings"), Care.Buildings }, { TEXT("Governance"), Care.Governance },
			{ TEXT("FaithUnrest"), Care.FaithUnrest } };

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

	// --- 抵抗：没被压服的心向别国者按几率变成反抗者（失控者，1e-2c）---
	for (FCityHandle CityHandle : Cities)
	{
		const FCity* City = World.GetCities().Find(CityHandle);
		if (!City || !City->Civilization.IsSet()) { continue; }
		TArray<TPair<FPersonHandle, float>> Leaning;
		CollectGarrison(World, *City, &Leaning);
		const FPersonHandle Ruler = GetRuler(World, *City);
		for (const TPair<FPersonHandle, float>& L : Leaning)
		{
			if (Ruler.IsSet() && XWNetwork::Get(World, FNetNode::Of(L.Key), FearKind, FNetNode::Of(Ruler)) >= Params.CowedFear) { continue; }   // 压服了
			if (World.GetRandom(EXWRandom::Loyalty).FRand() >= Params.RebelChance * L.Value / 100.0f) { continue; }
			XWSerenity::SpawnRogue(World, CityHandle, L.Key, EXWRandom::Loyalty);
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
		if (Result.LeaningTo.IsSet() && Result.Share > Params.DefectThreshold
			&& !World.IsOneCityCivilization(Result.LeaningTo))   // 只能有一座城的文明（犹格）接不了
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

} // namespace XWLoyalty
