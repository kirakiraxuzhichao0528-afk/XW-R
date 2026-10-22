// Copyright Epic Games, Inc. All Rights Reserved.

#include "World/Church.h"

#include "Core/XWData.h"
#include "Core/XWParams.h"
#include "Core/XWText.h"
#include "Entity/CityRegistry.h"
#include "Entity/EntityRegistry.h"
#include "Entity/GodRegistry.h"
#include "World/Interests.h"
#include "World/Modifiers.h"
#include "World/Network.h"
#include "World/XWWorld.h"

namespace XWChurch
{

namespace
{
	const FChurchParams& Params() { return XWParams::Get<FChurchParams>(); }

	const FName ChurchKind(TEXT("Church"));
	const FName SectKind(TEXT("Sect"));
	const FName StateChurchOfKind(TEXT("StateChurchOf"));
	const FName ChurchMemberKind(TEXT("ChurchMember"));
	const FName SectMemberKind(TEXT("SectMember"));
	const FName SectHeadKind(TEXT("SectHead"));
	const FName SectAideKind(TEXT("SectAide"));

	/** 谁能传教 */
	enum class EPreachWho : uint8 { None, Leaders, All };

	/** 一种教义（`Doctrines.csv`） */
	struct FDoctrineDef
	{
		FName Id;
		TArray<FModifierEntry> Effects;        // 国教的加成
		TArray<FModifierEntry> HeadCityEffects; // 最强那一派的一级所在的城另加（神言）
		float HeadlessScale = 1.0f;            // 最强那一派没有一级时国教加成乘几（神言 0.5）
		EPreachWho Preach = EPreachWho::Leaders;
		FString Tier1By;                       // 一级看什么
		FString Tier2By;                       // 二级怎么来
		int32 Tier2Max = 0;                    // 一级挑的二级最多几人（0 = 按条件自动，不限）
		FString DisplayName;
	};

	/** 倾向表的一行（`DoctrineAffinity.csv`）：分 += 权重 × max(0, 读数 − 起点) */
	struct FAffinityRow { FName Doctrine; FString Source; float Weight = 0.0f; float Offset = 0.0f; };

	/** 工作倾向（`AI/DoctrineLeans.csv`） */
	struct FLeanRow { FName Doctrine; FName Job; float Mult = 1.0f; };

	TArray<FDoctrineDef>& Doctrines() { static TArray<FDoctrineDef> T; return T; }
	TArray<FAffinityRow>& Affinity() { static TArray<FAffinityRow> T; return T; }
	TArray<FLeanRow>& Leans() { static TArray<FLeanRow> T; return T; }
	bool& Loaded() { static bool b = false; return b; }

	void ParseEffects(const FXWCsvTable& T, int32 Row, const TCHAR* Column, TArray<FModifierEntry>& Out, TArray<FString>& OutErrors)
	{
		const FString Text = T.Get(Row, T.FindColumn(Column));
		FString Error;
		if (!Text.IsEmpty() && !XWModifiers::ParseEntries(Text, Out, Error)) { OutErrors.Add(T.Where(Row, Column) + TEXT(" ") + Error); }
	}

	void Load(TArray<FString>& OutErrors)
	{
		TArray<FDoctrineDef> Defs;
		{
			static const TArray<FString> Required = { TEXT("Id"), TEXT("Effects"), TEXT("HeadCityEffects"), TEXT("HeadlessScale"), TEXT("Preach"), TEXT("Tier1By"), TEXT("Tier2By"), TEXT("Tier2Max") };
			FXWCsvTable T;
			XWData::LoadCsv(TEXT("Doctrines.csv"), Required, T, OutErrors);
			for (int32 Row = 0; Row < T.Rows.Num(); ++Row)
			{
				FDoctrineDef D;
				D.Id = FName(*T.Get(Row, T.FindColumn(TEXT("Id"))));
				ParseEffects(T, Row, TEXT("Effects"), D.Effects, OutErrors);
				ParseEffects(T, Row, TEXT("HeadCityEffects"), D.HeadCityEffects, OutErrors);
				XWData::ParseFloat(T, Row, T.FindColumn(TEXT("HeadlessScale")), D.HeadlessScale, OutErrors);
				const FString Preach = T.Get(Row, T.FindColumn(TEXT("Preach")));
				D.Preach = Preach == TEXT("None") ? EPreachWho::None : Preach == TEXT("All") ? EPreachWho::All : EPreachWho::Leaders;
				if (Preach != TEXT("None") && Preach != TEXT("All") && Preach != TEXT("Leaders")) { OutErrors.Add(T.Where(Row, TEXT("Preach")) + TEXT(" must be None / Leaders / All")); }
				D.Tier1By = T.Get(Row, T.FindColumn(TEXT("Tier1By")));
				D.Tier2By = T.Get(Row, T.FindColumn(TEXT("Tier2By")));
				XWData::ParseInt(T, Row, T.FindColumn(TEXT("Tier2Max")), D.Tier2Max, OutErrors);
				static const TArray<FString> Tier2Kinds = { TEXT("Pick"), TEXT("HolySite"), TEXT("Intelligence"), TEXT("Faith"), TEXT("Promoted") };
				if (!Tier2Kinds.Contains(D.Tier2By) && !D.Tier2By.StartsWith(TEXT("Reading:"))) { OutErrors.Add(T.Where(Row, TEXT("Tier2By")) + TEXT(" must be Pick / HolySite / Intelligence / Faith / Promoted / Reading:<X>")); }
				if ((D.Tier2By == TEXT("Pick")) != (D.Tier2Max > 0)) { OutErrors.Add(T.Where(Row, TEXT("Tier2Max")) + TEXT(" set it (and only it) when the head picks tier 2 (Tier2By = Pick)")); }
				if (D.Id.IsNone() || Defs.ContainsByPredicate([&D](const FDoctrineDef& X) { return X.Id == D.Id; })) { OutErrors.Add(T.Where(Row, TEXT("Id")) + TEXT(" empty or duplicate")); continue; }
				Defs.Add(MoveTemp(D));
			}
		}
		auto Has = [&Defs](FName Id) { return Defs.ContainsByPredicate([Id](const FDoctrineDef& D) { return D.Id == Id; }); };
		TArray<FAffinityRow> Aff;
		{
			static const TArray<FString> Required = { TEXT("Doctrine"), TEXT("Source"), TEXT("Weight"), TEXT("Offset") };
			FXWCsvTable T;
			XWData::LoadCsv(TEXT("DoctrineAffinity.csv"), Required, T, OutErrors);
			for (int32 Row = 0; Row < T.Rows.Num(); ++Row)
			{
				FAffinityRow R;
				R.Doctrine = FName(*T.Get(Row, T.FindColumn(TEXT("Doctrine"))));
				R.Source = T.Get(Row, T.FindColumn(TEXT("Source")));
				XWData::ParseFloat(T, Row, T.FindColumn(TEXT("Weight")), R.Weight, OutErrors);
				XWData::ParseFloatOrZero(T, Row, T.FindColumn(TEXT("Offset")), R.Offset, OutErrors);
				if (!Has(R.Doctrine)) { OutErrors.Add(T.Where(Row, TEXT("Doctrine")) + TEXT(" not in Doctrines.csv")); continue; }
				Aff.Add(MoveTemp(R));
			}
		}
		TArray<FLeanRow> Lean;
		{
			static const TArray<FString> Required = { TEXT("Doctrine"), TEXT("Job"), TEXT("Mult") };
			FXWCsvTable T;
			XWData::LoadCsv(TEXT("AI/DoctrineLeans.csv"), Required, T, OutErrors);
			for (int32 Row = 0; Row < T.Rows.Num(); ++Row)
			{
				FLeanRow R;
				R.Doctrine = FName(*T.Get(Row, T.FindColumn(TEXT("Doctrine"))));
				R.Job = FName(*T.Get(Row, T.FindColumn(TEXT("Job"))));
				XWData::ParseFloat(T, Row, T.FindColumn(TEXT("Mult")), R.Mult, OutErrors);
				if (!Has(R.Doctrine)) { OutErrors.Add(T.Where(Row, TEXT("Doctrine")) + TEXT(" not in Doctrines.csv")); continue; }
				Lean.Add(MoveTemp(R));
			}
		}
		for (FDoctrineDef& D : Defs) { D.DisplayName = XWData::Text(TEXT("Doctrines"), D.Id.ToString(), TEXT("Name")); }
		Doctrines() = MoveTemp(Defs);
		Affinity() = MoveTemp(Aff);
		Leans() = MoveTemp(Lean);
		Loaded() = true;
	}

	FXWDataTableRegistrar GTable(TEXT("Doctrines"), [](TArray<FString>& OutErrors) { Load(OutErrors); });
	FXWTextRefreshRegistrar GText([]() { for (FDoctrineDef& D : Doctrines()) { D.DisplayName = XWData::Text(TEXT("Doctrines"), D.Id.ToString(), TEXT("Name")); } });

	void Ensure()
	{
		if (Loaded()) { return; }
		TArray<FString> Errors;
		Load(Errors);
		XWData::LogErrors(TEXT("Doctrines"), Errors);
	}

	const FDoctrineDef* FindDoctrine(FName Id)
	{
		Ensure();
		return Doctrines().FindByPredicate([Id](const FDoctrineDef& D) { return D.Id == Id; });
	}

	/** 信仰度、被注视：直接读关系网络（不经立场、神注视，免得教会被王与城主、政体读时绕成环） */
	float FaithOf(const FXWWorld& World, FPersonHandle H, FGodHandle God) { return God.IsSet() ? XWNetwork::Get(World, FNetNode::Of(H), TEXT("Faith"), FNetNode::Of(God)) : 0.0f; }
	bool GazedBy(const FXWWorld& World, FGodHandle God, FPersonHandle H) { return XWNetwork::HasLabel(World, FNetNode::Of(God), TEXT("Gazed"), FNetNode::Of(H)); }

	/** 欲望读数由神注视登记 */
	FReadingSource& ReadingSource() { static FReadingSource Fn = nullptr; return Fn; }

	const FNetOrganization* Org(const FXWWorld& World, int32 Id) { return Id == INDEX_NONE ? nullptr : XWNetwork::FindOrganization(World, FNetNode::OfOrganization(Id)); }

	/** 这个人对某组织有某个身份的那个组织（只找没断绝的）；没有返回 INDEX_NONE */
	int32 LabelOrg(const FXWWorld& World, FPersonHandle Person, FName Kind)
	{
		const FRelationBook* Book = XWNetwork::FindBook(World, FNetNode::Of(Person));
		for (const FRelationTie& Tie : Book ? Book->Ties : TArray<FRelationTie>())
		{
			if (Tie.Target.Kind != ENetNodeKind::Organization || !Tie.Labels.Contains(Kind)) { continue; }
			const FNetOrganization* O = Org(World, Tie.Target.Index);
			if (O && !O->bEnded) { return Tie.Target.Index; }
		}
		return INDEX_NONE;
	}

	/** 某组织里有某个身份的人（活着的，按句柄序） */
	void Holders(const FXWWorld& World, int32 OrgId, FName Kind, TArray<FPersonHandle>& Out)
	{
		TArray<FNetNode> Nodes;
		XWNetwork::FindSubjectsToward(World, FNetNode::OfOrganization(OrgId), Kind, Nodes);
		for (const FNetNode& N : Nodes) { if (World.GetEntities().FindPerson(N.AsPerson())) { Out.Add(N.AsPerson()); } }
		Out.Sort([](const FPersonHandle& A, const FPersonHandle& B) { return A.Index < B.Index; });
	}

	/** 某人对某组织只留一个这种身份（Target 空 = 全撤） */
	void SetOnly(FXWWorld& World, FPersonHandle Person, FName Kind, int32 Target, FName Reason)
	{
		const FRelationBook* Book = XWNetwork::FindBook(World, FNetNode::Of(Person));
		TArray<FNetNode> Drop;
		for (const FRelationTie& Tie : Book ? Book->Ties : TArray<FRelationTie>()) { if (Tie.Labels.Contains(Kind) && Tie.Target.Index != Target) { Drop.Add(Tie.Target); } }
		for (const FNetNode& N : Drop) { XWNetwork::SetLabel(World, FNetNode::Of(Person), Kind, N, false, Reason); }
		if (Target != INDEX_NONE && !XWNetwork::HasLabel(World, FNetNode::Of(Person), Kind, FNetNode::OfOrganization(Target))) { XWNetwork::SetLabel(World, FNetNode::Of(Person), Kind, FNetNode::OfOrganization(Target), true, Reason); }
	}

	FGodHandle GodOfPathway(const FXWWorld& World, FName Pathway)
	{
		FGodHandle Found;
		World.GetGods().ForEachGod([&Found, Pathway](FGodHandle H, const FGod& G) { if (!Found.IsSet() && G.Pathway == Pathway) { Found = H; } });
		return Found;
	}

	FGodHandle GodOfChurch(const FXWWorld& World, int32 Church) { const FNetOrganization* O = Org(World, Church); return O ? GodOfPathway(World, O->Pathway) : FGodHandle(); }

	/** 教会里那一派（没有返回 INDEX_NONE） */
	int32 FindSect(const FXWWorld& World, FName Pathway, FName Doctrine)
	{
		for (const FNetOrganization& O : World.Network.Organizations) { if (O.Kind == SectKind && !O.bEnded && O.Pathway == Pathway && O.Doctrine == Doctrine) { return O.Id; } }
		return INDEX_NONE;
	}

	int32 FindChurch(const FXWWorld& World, FName Pathway)
	{
		for (const FNetOrganization& O : World.Network.Organizations) { if (O.Kind == ChurchKind && !O.bEnded && O.Pathway == Pathway) { return O.Id; } }
		return INDEX_NONE;
	}

	float Feel(const FXWWorld& World, FPersonHandle From, const TCHAR* Kind, FPersonHandle To) { return XWNetwork::Get(World, FNetNode::Of(From), FName(Kind), FNetNode::Of(To)); }

	float Opinion(const FXWWorld& World, FPersonHandle From, FPersonHandle To)
	{
		return Feel(World, From, TEXT("Respect"), To) + Feel(World, From, TEXT("Trust"), To) + Feel(World, From, TEXT("Affection"), To)
			- Feel(World, From, TEXT("Contempt"), To) - Feel(World, From, TEXT("Dislike"), To);
	}

	/** 一项读数（倾向表与两级的规则共用） */
	float Read(const FXWWorld& World, FPersonHandle H, const FPerson& P, FGodHandle God, const FString& Source)
	{
		FString Kind, Name;
		if (!Source.Split(TEXT(":"), &Kind, &Name)) { Kind = Source; }
		if (Kind == TEXT("Stance")) { return XWNetwork::Get(World, FNetNode::Of(H), FName(*Name), FNetNode::Of(God)); }
		if (Kind == TEXT("Mood")) { return XWNetwork::Get(World, FNetNode::Of(H), FName(*Name), FNetNode::MakeSelf()); }
		if (Kind == TEXT("Reading")) { return ReadingSource() ? ReadingSource()(World, H, FName(*Name)) : 0.0f; }
		if (Kind == TEXT("Faith")) { return FaithOf(World, H, God); }
		if (Kind == TEXT("Rank")) { return (float)P.Rank; }
		if (Kind == TEXT("Promoted")) { return P.Rank != ESequenceRank::Mortal ? 1.0f : 0.0f; }
		if (Kind == TEXT("Gazed")) { return GazedBy(World, God, H) ? 1.0f : 0.0f; }
		if (Kind == TEXT("Gaze")) { return XWNetwork::Get(World, FNetNode::Of(God), TEXT("Gaze"), FNetNode::Of(H)); }
		if (Kind == TEXT("Attr"))
		{
			for (int32 A = 0; A < (int32)EAttribute::Num; ++A) { if (Name == GetAttributeId((EAttribute)A)) { return P.GetEffectiveAttribute((EAttribute)A); } }
		}
		if (Kind == TEXT("Craft")) { return (float)XWInterests::GetProficiency(World, H, FName(*Name)); }   // 技艺熟练（窥星读学术、役神读仪式，5j 用户定甲）
		if (Kind == TEXT("RankIntelligence")) { return (float)P.Rank * 100.0f + P.GetEffectiveAttribute(EAttribute::Intelligence); }   // 序列优先，同序列比智力
		return 0.0f;
	}

	/** 几项读数相加（两级的规则用 `+` 连，例 迎归 `Reading:Despair+Reading:Rage`） */
	float ReadSum(const FXWWorld& World, FPersonHandle H, const FPerson& P, FGodHandle God, const FString& Sources)
	{
		TArray<FString> Parts;
		Sources.ParseIntoArray(Parts, TEXT("+"));
		float Sum = 0.0f;
		for (const FString& S : Parts) { Sum += Read(World, H, P, God, S.TrimStartAndEnd()); }
		return Sum;
	}

	float Score(const FXWWorld& World, FPersonHandle H, const FPerson& P, FGodHandle God, FName Doctrine)
	{
		float S = 0.0f;
		for (const FAffinityRow& R : Affinity()) { if (R.Doctrine == Doctrine) { S += R.Weight * FMath::Max(0.0f, Read(World, H, P, God, R.Source) - R.Offset); } }
		return S;
	}

	/** 最强那一派：成员信仰度合计最高（同分取先成立的） */
	int32 StrongestSect(const FXWWorld& World, int32 Church)
	{
		const FNetOrganization* C = Org(World, Church);
		return C ? FindSect(World, C->Pathway, C->Doctrine) : INDEX_NONE;
	}

	/** 某一派的两级：一级按教义的 Tier1By 挑分最高的（神言：没被注视的人不算）；二级按 Tier2By */
	void TickTiers(FXWWorld& World, int32 Sect, const FDoctrineDef& D, FGodHandle God)
	{
		const FChurchParams& P = Params();
		TArray<FPersonHandle> Members;
		Holders(World, Sect, SectMemberKind, Members);
		FPersonHandle Head;
		float Best = -1.0f;
		for (FPersonHandle H : Members)
		{
			const FPerson* Pe = World.GetEntities().FindPerson(H);
			if (D.Tier1By == TEXT("Gaze") && !GazedBy(World, God, H)) { continue; }
			const float S = ReadSum(World, H, *Pe, God, D.Tier1By);
			if (S > Best) { Best = S; Head = H; }
		}
		for (FPersonHandle H : Members) { if (H != Head && XWNetwork::HasLabel(World, FNetNode::Of(H), SectHeadKind, FNetNode::OfOrganization(Sect))) { XWNetwork::SetLabel(World, FNetNode::Of(H), SectHeadKind, FNetNode::OfOrganization(Sect), false, TEXT("SectHead")); } }
		if (Head.IsSet()) { SetOnly(World, Head, SectHeadKind, Sect, TEXT("SectHead")); }

		TArray<FPersonHandle> Aides;
		if (D.Tier2Max > 0)   // 一级挑：现有的留着，补到上限，挑一级看法最高的
		{
			for (FPersonHandle H : Members) { if (H != Head && XWNetwork::HasLabel(World, FNetNode::Of(H), SectAideKind, FNetNode::OfOrganization(Sect))) { Aides.Add(H); } }
			while (Head.IsSet() && Aides.Num() < D.Tier2Max)
			{
				FPersonHandle Pick;
				float PickS = -TNumericLimits<float>::Max();
				for (FPersonHandle H : Members)
				{
					if (H == Head || Aides.Contains(H)) { continue; }
					if (D.Tier2By == TEXT("HolySite") && !World.GetDistricts().GetSpecialistDistrict(H).IsSet()) { continue; }
					const float S = Opinion(World, Head, H);
					if (S > PickS) { PickS = S; Pick = H; }
				}
				if (!Pick.IsSet()) { break; }
				Aides.Add(Pick);
			}
		}
		else   // 按条件：符合的都是
		{
			for (FPersonHandle H : Members)
			{
				const FPerson* Pe = World.GetEntities().FindPerson(H);
				if (H == Head || !Pe) { continue; }
				bool bOk = false;
				if (D.Tier2By == TEXT("HolySite")) { const FDistrictHandle Post = World.GetDistricts().GetSpecialistDistrict(H); const FDistrict* Di = World.GetDistricts().Find(Post); bOk = Di && Di->Type == EDistrictType::HolySite; }
				else if (D.Tier2By == TEXT("Intelligence")) { bOk = Pe->GetEffectiveAttribute(EAttribute::Intelligence) >= P.Tier2IntelligenceLine; }
				else if (D.Tier2By == TEXT("Faith")) { bOk = FaithOf(World, H, God) >= P.Tier2FaithLine; }
				else if (D.Tier2By == TEXT("Promoted")) { bOk = Pe->Rank != ESequenceRank::Mortal; }
				else if (D.Tier2By.StartsWith(TEXT("Reading:"))) { bOk = ReadSum(World, H, *Pe, God, D.Tier2By) >= P.Tier2ReadingLine; }
				if (bOk) { Aides.Add(H); }
			}
		}
		for (FPersonHandle H : Members)
		{
			const bool bWant = Aides.Contains(H);
			const bool bHas = XWNetwork::HasLabel(World, FNetNode::Of(H), SectAideKind, FNetNode::OfOrganization(Sect));
			if (bWant != bHas) { XWNetwork::SetLabel(World, FNetNode::Of(H), SectAideKind, FNetNode::OfOrganization(Sect), bWant, TEXT("SectAide")); }
		}
	}

	/** 国教的加成（5j）：读一格、一座城、一个文明、一个人时，交出所属文明国教现在的教义（最强那一派）的条目；神言另给最强那一派一级所在的城 */
	void ProvideChurch(const FXWWorld& World, const FModifierTarget& Target, TArray<FModifierHit>& Out)
	{
		FCivilizationHandle Civ;
		switch (Target.Scope)
		{
		case EModifierScope::Tile: if (const FCity* C = World.GetCities().Find(World.GetCities().GetTileOwner(Target.Tile))) { Civ = C->Civilization; } break;
		case EModifierScope::City: if (const FCity* C = World.GetCities().Find(Target.City)) { Civ = C->Civilization; } break;
		case EModifierScope::Civ: Civ = Target.Civ; break;
		case EModifierScope::Person: if (const FPerson* P = World.GetEntities().FindPerson(Target.Person); P && !P->IsMonster()) { Civ = P->Civilization; } break;
		default: break;
		}
		const int32 Church = Civ.IsSet() ? GetStateChurch(World, Civ) : INDEX_NONE;
		const FNetOrganization* C = Org(World, Church);
		const FDoctrineDef* D = C ? FindDoctrine(C->Doctrine) : nullptr;
		if (!D) { return; }
		const int32 Sect = StrongestSect(World, Church);
		TArray<FPersonHandle> Heads;
		if (Sect != INDEX_NONE) { Holders(World, Sect, SectHeadKind, Heads); }
		const float Scale = Heads.Num() > 0 ? 1.0f : D->HeadlessScale;
		auto Emit = [&](const TArray<FModifierEntry>& List, float Mult)
		{
			for (const FModifierEntry& E : List)
			{
				const FModifierEffectDef* Effect = XWModifiers::FindEffect(E.Effect);
				if (!Effect || Effect->Scope != Target.Scope) { continue; }
				FModifierHit& Hit = Out.AddDefaulted_GetRef();
				Hit.SourceKind = TEXT("Church");
				Hit.SourceId = D->Id;
				Hit.SourceName = D->DisplayName;
				Hit.Entry = E;
				Hit.Entry.Value *= Mult;
			}
		};
		Emit(D->Effects, Scale);
		if (Target.Scope == EModifierScope::City && Heads.Num() > 0 && World.GetCities().GetCityOf(Heads[0]) == Target.City) { Emit(D->HeadCityEffects, 1.0f); }
	}

	FXWModifierProviderRegistrar GChurchProvider(&ProvideChurch);

	/** 条件「信仰度至少 N」（人：对他主信的神；狂信的国教加成用） */
	bool CondFaithDegree(const FXWWorld& World, const FModifierTarget& S, FName Name)
	{
		const FPerson* P = World.GetEntities().FindPerson(S.Person);
		return P && P->MainGod.IsSet() && FaithOf(World, S.Person, P->MainGod) >= FCString::Atof(*Name.ToString());
	}
	bool CheckNumberName(FName Name) { return Name.ToString().IsNumeric(); }
	FXWModifierConditionRegistrar GFaithDegree(TEXT("FaithDegreeAtLeast"), &CondFaithDegree, ModifierRangeBit(EModifierScope::Person), true, &CheckNumberName);

	/** 君主：直接读关系网络的职守「君主」（不经王与城主，免得职位 ↔ 教会互相调用） */
	FPersonHandle Monarch(const FXWWorld& World, FCivilizationHandle Civ) { return XWNetwork::FindHolder(World, TEXT("Rules"), FNetNode::Of(Civ)).AsPerson(); }

	FTheocracyCheck& TheocracyCheck() { static FTheocracyCheck Fn = nullptr; return Fn; }

	/** 这个文明是不是神授君主制（职位模块登记的判断；没登记 = 不是） */
	bool IsTheocracy(const FXWWorld& World, FCivilizationHandle Civ) { return Civ.IsSet() && TheocracyCheck() && TheocracyCheck()(World, Civ); }

	/** 国教是这座教会的那个文明（一位神一个教会、一个文明一位主神，所以至多一个） */
	FCivilizationHandle CivOfChurch(const FXWWorld& World, int32 Church)
	{
		FCivilizationHandle Found;
		World.GetEntities().ForEachCivilization([&](FCivilizationHandle H, const FCivilization&) { if (!Found.IsSet() && GetStateChurch(World, H) == Church) { Found = H; } });
		return Found;
	}
}

void SetReadingSource(FReadingSource Source)
{
	ReadingSource() = Source;
}

void SetTheocracyCheck(FTheocracyCheck Check)
{
	TheocracyCheck() = Check;
}

int32 GetStateChurch(const FXWWorld& World, FCivilizationHandle Civ)
{
	TArray<FNetNode> Nodes;
	XWNetwork::FindSubjectsToward(World, FNetNode::Of(Civ), StateChurchOfKind, Nodes);
	for (const FNetNode& N : Nodes) { const FNetOrganization* O = Org(World, N.Index); if (O && !O->bEnded && O->Kind == ChurchKind) { return N.Index; } }
	return INDEX_NONE;
}

FString GetChurchName(const FXWWorld& World, int32 Church)
{
	const FNetOrganization* O = Org(World, Church);
	return O ? O->Name : FString();
}

FString GetDoctrineName(FName Doctrine)
{
	const FDoctrineDef* D = FindDoctrine(Doctrine);
	return D ? D->DisplayName : FString();
}

void GetSects(const FXWWorld& World, int32 Church, TArray<FSectView>& Out)
{
	Ensure();
	const FNetOrganization* C = Org(World, Church);
	if (!C) { return; }
	const FGodHandle God = GodOfPathway(World, C->Pathway);
	for (const FDoctrineDef& D : Doctrines())
	{
		const int32 Sect = FindSect(World, C->Pathway, D.Id);
		if (Sect == INDEX_NONE) { continue; }
		FSectView& V = Out.AddDefaulted_GetRef();
		V.Sect = Sect;
		V.Doctrine = D.Id;
		V.Name = Org(World, Sect)->Name;
		V.bStrongest = C->Doctrine == D.Id;
		Holders(World, Sect, SectMemberKind, V.Members);
		for (FPersonHandle H : V.Members) { V.FaithSum += FaithOf(World, H, God); }
		TArray<FPersonHandle> Heads;
		Holders(World, Sect, SectHeadKind, Heads);
		if (Heads.Num() > 0) { V.Head = Heads[0]; }
		Holders(World, Sect, SectAideKind, V.Aides);
	}
}

int32 CountMembers(const FXWWorld& World, int32 Church)
{
	TArray<FPersonHandle> Members;
	if (Church != INDEX_NONE) { Holders(World, Church, ChurchMemberKind, Members); }
	return Members.Num();
}

bool AllowsEdify(const FXWWorld& World, FCivilizationHandle Civ)
{
	const FCivilization* C = World.GetEntities().FindCivilization(Civ);
	if (!C || !C->PrimaryGod.IsSet()) { return false; }
	const FDoctrineDef* D = FindDoctrine(GetStateDoctrine(World, Civ));
	return !D || D->Preach != EPreachWho::None;
}

bool IsDoctrine(FName Id)
{
	return FindDoctrine(Id) != nullptr;
}

FName GetStateDoctrine(const FXWWorld& World, FCivilizationHandle Civ)
{
	const FNetOrganization* C = Org(World, GetStateChurch(World, Civ));
	return C ? C->Doctrine : NAME_None;
}

int32 GetSect(const FXWWorld& World, FPersonHandle Person)
{
	return LabelOrg(World, Person, SectMemberKind);
}

FPersonHandle GetChurchHead(const FXWWorld& World, int32 Church)
{
	const FCivilizationHandle Civ = CivOfChurch(World, Church);
	if (IsTheocracy(World, Civ)) { return Monarch(World, Civ); }   // 神授君主制：国教的首领是君王（集权）
	const int32 Sect = StrongestSect(World, Church);
	TArray<FPersonHandle> Heads;
	if (Sect != INDEX_NONE) { Holders(World, Sect, SectHeadKind, Heads); }
	return Heads.Num() > 0 ? Heads[0] : FPersonHandle();
}

bool MayPreach(const FXWWorld& World, FPersonHandle Person)
{
	const int32 Sect = GetSect(World, Person);
	const FNetOrganization* S = Org(World, Sect);
	const FDoctrineDef* D = S ? FindDoctrine(S->Doctrine) : nullptr;
	if (!D || D->Preach == EPreachWho::None) { return false; }
	if (D->Preach == EPreachWho::All) { return true; }
	return XWNetwork::HasLabel(World, FNetNode::Of(Person), SectHeadKind, FNetNode::OfOrganization(Sect))
		|| XWNetwork::HasLabel(World, FNetNode::Of(Person), SectAideKind, FNetNode::OfOrganization(Sect));
}

float GetJobLean(const FXWWorld& World, FPersonHandle Person, FName Job)
{
	const int32 Sect = GetSect(World, Person);
	const FNetOrganization* S = Org(World, Sect);
	if (!S) { return 1.0f; }
	Ensure();
	const FLeanRow* Row = Leans().FindByPredicate([S, Job](const FLeanRow& R) { return R.Doctrine == S->Doctrine && R.Job == Job; });
	if (!Row) { return 1.0f; }
	const FPerson* P = World.GetEntities().FindPerson(Person);
	if (!P) { return 1.0f; }
	if (IsTheocracy(World, P->Civilization) && GetStateChurch(World, P->Civilization) == FindChurch(World, S->Pathway)) { return Row->Mult; }   // 神授、信国教：两头是一个人
	const FPersonHandle King = Monarch(World, P->Civilization);
	const float Faith = FaithOf(World, Person, GodOfPathway(World, S->Pathway));
	const float Loyalty = King.IsSet() ? XWNetwork::Get(World, FNetNode::Of(Person), TEXT("Loyalty"), FNetNode::Of(King)) : 0.0f;
	const float W = Faith + Loyalty > 0.0f ? Faith / (Faith + Loyalty) : 0.5f;
	return FMath::Pow(FMath::Max(0.01f, Row->Mult), W);
}

FPersonHandle ElectKing(const FXWWorld& World, FCivilizationHandle Civ, FPersonHandle OldKing, const TArray<FPersonHandle>& Candidates)
{
	const int32 Church = GetStateChurch(World, Civ);
	const FNetOrganization* C = Org(World, Church);
	if (!C || Candidates.Num() == 0) { return FPersonHandle(); }
	TArray<FPersonHandle> Electors;   // 国教在本国的各派一级
	for (const FNetOrganization& O : World.Network.Organizations)
	{
		if (O.Kind != SectKind || O.bEnded || O.Pathway != C->Pathway) { continue; }
		TArray<FPersonHandle> Heads;
		Holders(World, O.Id, SectHeadKind, Heads);
		for (FPersonHandle H : Heads) { const FPerson* P = World.GetEntities().FindPerson(H); if (P && P->Civilization == Civ && H != OldKing) { Electors.AddUnique(H); } }
	}
	if (Electors.Num() == 0) { return FPersonHandle(); }
	TMap<FPersonHandle, int32> Votes;
	for (FPersonHandle E : Electors)
	{
		FPersonHandle Pick;
		float Best = -TNumericLimits<float>::Max();
		for (FPersonHandle C2 : Candidates) { if (C2 == E) { continue; } const float S = Opinion(World, E, C2); if (S > Best) { Best = S; Pick = C2; } }
		if (Pick.IsSet()) { ++Votes.FindOrAdd(Pick); }
	}
	FPersonHandle Winner;
	int32 Most = 0;
	for (FPersonHandle C2 : Candidates) { const int32* V = Votes.Find(C2); if (V && *V > Most) { Most = *V; Winner = C2; } }   // 候选人序：同票取靠前的
	return Winner;
}

namespace
{
	/** 这位神的教会：有就用，没有就建（名字按途径取文字表） */
	int32 EnsureChurch(FXWWorld& World, FName Pathway, FPersonHandle Founder)
	{
		int32 Church = FindChurch(World, Pathway);
		if (Church != INDEX_NONE) { return Church; }
		const FString Name = XWData::Text(TEXT("Churches"), Pathway.ToString(), TEXT("Name"));
		const FNetNode N = XWNetwork::CreateOrganization(World, ChurchKind, Name, Founder);
		if (FNetOrganization* O = XWNetwork::FindOrganizationMutable(World, N)) { O->Pathway = Pathway; }
		return N.Index;
	}
}

int32 FoundStateChurch(FXWWorld& World, FCivilizationHandle Civ)
{
	const FCivilization* C = World.GetEntities().FindCivilization(Civ);
	const FGod* God = C ? World.GetGods().Find(C->PrimaryGod) : nullptr;
	if (!God) { return INDEX_NONE; }
	if (const int32 Existing = GetStateChurch(World, Civ); Existing != INDEX_NONE) { return Existing; }
	const int32 Church = EnsureChurch(World, God->Pathway, World.GetKingOf(Civ));
	XWNetwork::SetLabel(World, FNetNode::OfOrganization(Church), StateChurchOfKind, FNetNode::Of(Civ), true, TEXT("Founded"));
	UE_LOG(LogTemp, Log, TEXT("[XW] %s founds %s as its state church"), *C->Name, *GetChurchName(World, Church));
	return Church;
}

bool JoinSectForDev(FXWWorld& World, FPersonHandle Person, FName Doctrine, bool bHead)
{
	const FPerson* P = World.GetEntities().FindPerson(Person);
	const FGod* God = P ? World.GetGods().Find(P->MainGod) : nullptr;
	if (!God || !FindDoctrine(Doctrine)) { return false; }
	World.DebugFreezeChurch = true;
	const int32 Church = EnsureChurch(World, God->Pathway, Person);
	int32 Sect = FindSect(World, God->Pathway, Doctrine);
	if (Sect == INDEX_NONE)
	{
		const FString Name = XWText::Fmt(TEXT("Church.SectName"), TEXT("Church"), FText::FromString(GetChurchName(World, Church)), TEXT("Doctrine"), FText::FromString(GetDoctrineName(Doctrine)));
		const FNetNode N = XWNetwork::CreateOrganization(World, SectKind, Name, Person);
		Sect = N.Index;
		if (FNetOrganization* O = XWNetwork::FindOrganizationMutable(World, N)) { O->Pathway = God->Pathway; O->Doctrine = Doctrine; }
	}
	SetOnly(World, Person, ChurchMemberKind, Church, TEXT("Dev"));
	SetOnly(World, Person, SectMemberKind, Sect, TEXT("Dev"));
	if (bHead) { SetOnly(World, Person, SectHeadKind, Sect, TEXT("Dev")); }
	return true;
}

void DescribeAffinity(const FXWWorld& World, TArray<FString>& OutLines)
{
	Ensure();
	const float Line = Params().AffinityThreshold;
	TArray<FPersonHandle> People;
	World.GetEntities().GetAllPeople(People);
	TMap<FString, float> SourceSum;   // 各项读数的平均（全部成员）
	for (const FNetOrganization& C : World.Network.Organizations)
	{
		if (C.Kind != ChurchKind || C.bEnded) { continue; }
		const FGodHandle God = GodOfPathway(World, C.Pathway);
		TArray<float> Sum, Top;
		TArray<int32> Over, Best;
		Sum.Init(0.0f, Doctrines().Num()); Over.Init(0, Doctrines().Num()); Best.Init(0, Doctrines().Num());
		int32 N = 0;
		for (FPersonHandle H : People)
		{
			const FPerson* P = World.GetEntities().FindPerson(H);
			if (!P || P->IsMonster() || P->MainGod != God) { continue; }
			++N;
			int32 BestI = INDEX_NONE;
			float BestS = -1.0f;
			for (int32 I = 0; I < Doctrines().Num(); ++I)
			{
				const float S = Score(World, H, *P, God, Doctrines()[I].Id);
				Sum[I] += S;
				Over[I] += S >= Line;
				if (S > BestS) { BestS = S; BestI = I; }
			}
			if (BestI != INDEX_NONE && BestS >= Line) { ++Best[BestI]; }
			for (const FAffinityRow& R : Affinity()) { SourceSum.FindOrAdd(R.Source) += Read(World, H, *P, God, R.Source); }
		}
		FString Text = FString::Printf(TEXT("%s (%d believers):"), *C.Name, N);
		for (int32 I = 0; I < Doctrines().Num(); ++I) { Text += FString::Printf(TEXT(" %s avg %.1f over %d top %d;"), *Doctrines()[I].Id.ToString(), N ? Sum[I] / N : 0.0f, Over[I], Best[I]); }
		OutLines.Add(Text);
	}
	int32 All = 0;
	for (FPersonHandle H : People) { const FPerson* P = World.GetEntities().FindPerson(H); All += P && !P->IsMonster() && P->MainGod.IsSet(); }
	FString Sources = TEXT("source averages over all believers:");
	TArray<FString> Keys;
	SourceSum.GetKeys(Keys);
	Keys.Sort();
	for (const FString& K : Keys) { Sources += FString::Printf(TEXT(" %s %.1f;"), *K, All ? SourceSum[K] / All : 0.0f); }
	OutLines.Add(Sources);
}

void TickYear(FXWWorld& World)
{
	Ensure();
	const FChurchParams& P = Params();

	// ① 立教会：研完盟约、本国人对主神信仰度合计够了、这位神还没有教会
	TArray<FCivilizationHandle> Civs;
	World.GetEntities().ForEachCivilization([&Civs](FCivilizationHandle H, const FCivilization&) { Civs.Add(H); });
	for (FCivilizationHandle Civ : Civs)
	{
		const FCivilization* C = World.GetEntities().FindCivilization(Civ);
		const FGod* God = C ? World.GetGods().Find(C->PrimaryGod) : nullptr;
		if (!God || GetStateChurch(World, Civ) != INDEX_NONE || !C->Progress.HasResearched(TEXT("Extra.Covenant"))) { continue; }
		float Sum = 0.0f;
		for (FPersonHandle H : C->People) { const FPerson* Pe = World.GetEntities().FindPerson(H); if (Pe && !Pe->IsMonster()) { Sum += FaithOf(World, H, C->PrimaryGod); } }
		if (Sum < P.FoundFaith) { continue; }
		FoundStateChurch(World, Civ);
	}
	if (World.DebugFreezeChurch) { return; }   // 场景手放了教派：不重算（5m）

	// ② 每个教会：入会、倾向、教派、两级、最强的派
	TArray<int32> Churches;
	for (const FNetOrganization& O : World.Network.Organizations) { if (O.Kind == ChurchKind && !O.bEnded) { Churches.Add(O.Id); } }
	TArray<FPersonHandle> People;
	World.GetEntities().GetAllPeople(People);   // 注册表序：确定
	for (int32 Church : Churches)
	{
		const FName Pathway = Org(World, Church)->Pathway;
		const FGodHandle God = GodOfPathway(World, Pathway);
		TMap<FName, TArray<FPersonHandle>> Leaning;
		for (FPersonHandle H : People)
		{
			const FPerson* Pe = World.GetEntities().FindPerson(H);
			const bool bBeliever = Pe && !Pe->IsMonster() && God.IsSet() && Pe->MainGod == God;
			const bool bMember = XWNetwork::HasLabel(World, FNetNode::Of(H), ChurchMemberKind, FNetNode::OfOrganization(Church));
			if (bBeliever != bMember) { XWNetwork::SetLabel(World, FNetNode::Of(H), ChurchMemberKind, FNetNode::OfOrganization(Church), bBeliever, TEXT("Belief")); }
			if (!bBeliever)
			{
				if (const int32 Old = LabelOrg(World, H, SectMemberKind); Old != INDEX_NONE && Org(World, Old)->Pathway == Pathway) { SetOnly(World, H, SectMemberKind, INDEX_NONE, TEXT("Belief")); }
				continue;
			}
			// 倾向：最高且过门槛；在派里的，别的要高出一截才改投（用户定）
			const int32 OldSect = LabelOrg(World, H, SectMemberKind);
			const FName Cur = OldSect != INDEX_NONE ? Org(World, OldSect)->Doctrine : NAME_None;
			FName BestId;
			float BestS = -1.0f, CurS = -1.0f;
			for (const FDoctrineDef& D : Doctrines())   // 表序：同分取靠前的
			{
				const float S = Score(World, H, *Pe, God, D.Id);
				if (D.Id == Cur) { CurS = S; }
				if (S > BestS) { BestS = S; BestId = D.Id; }
			}
			FName Want = BestS >= P.AffinityThreshold ? BestId : NAME_None;
			if (!Cur.IsNone() && CurS >= P.AffinityThreshold && Want != Cur && BestS < CurS + P.SwitchMargin) { Want = Cur; }
			if (!Want.IsNone()) { Leaning.FindOrAdd(Want).Add(H); }
			else if (OldSect != INDEX_NONE) { SetOnly(World, H, SectMemberKind, INDEX_NONE, TEXT("NoLeaning")); }
		}
		for (const FDoctrineDef& D : Doctrines())
		{
			const TArray<FPersonHandle>* Who = Leaning.Find(D.Id);
			int32 Sect = FindSect(World, Pathway, D.Id);
			if (!Who || Who->Num() < P.SectMinMembers)   // 人不够：散了（倾向它的人不在任何派）
			{
				if (Sect != INDEX_NONE)
				{
					TArray<FPersonHandle> Left;
					Holders(World, Sect, SectMemberKind, Left);
					for (FPersonHandle H : Left) { SetOnly(World, H, SectMemberKind, INDEX_NONE, TEXT("SectEnded")); }
					if (FNetOrganization* O = XWNetwork::FindOrganizationMutable(World, FNetNode::OfOrganization(Sect))) { O->bEnded = true; }
				}
				for (FPersonHandle H : Who ? *Who : TArray<FPersonHandle>()) { SetOnly(World, H, SectMemberKind, INDEX_NONE, TEXT("TooFew")); }
				continue;
			}
			if (Sect == INDEX_NONE)
			{
				const FString Name = XWText::Fmt(TEXT("Church.SectName"), TEXT("Church"), FText::FromString(Org(World, Church)->Name), TEXT("Doctrine"), FText::FromString(D.DisplayName));
				const FNetNode N = XWNetwork::CreateOrganization(World, SectKind, Name, (*Who)[0]);
				Sect = N.Index;
				if (FNetOrganization* O = XWNetwork::FindOrganizationMutable(World, N)) { O->Pathway = Pathway; O->Doctrine = D.Id; }
			}
			for (FPersonHandle H : *Who) { SetOnly(World, H, SectMemberKind, Sect, TEXT("Joined")); }
			TickTiers(World, Sect, D, God);
		}
		// 最强的派：成员信仰度合计最高
		FName Strongest;
		float BestSum = 0.0f;
		for (const FDoctrineDef& D : Doctrines())
		{
			const int32 Sect = FindSect(World, Pathway, D.Id);
			if (Sect == INDEX_NONE) { continue; }
			TArray<FPersonHandle> Members;
			Holders(World, Sect, SectMemberKind, Members);
			float Sum = 0.0f;
			for (FPersonHandle H : Members) { Sum += FaithOf(World, H, God); }
			if (Sum > BestSum) { BestSum = Sum; Strongest = D.Id; }
		}
		if (FNetOrganization* O = XWNetwork::FindOrganizationMutable(World, FNetNode::OfOrganization(Church))) { O->Doctrine = Strongest; }
	}
}

} // namespace XWChurch
