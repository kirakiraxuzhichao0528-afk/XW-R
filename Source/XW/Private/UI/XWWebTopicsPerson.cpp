// Copyright Epic Games, Inc. All Rights Reserved.

/**
 * 人物面板的话题 `person`（第一版落地 L9a-6）：见 `UI/XWWebTopicsPerson.h`。只读世界。
 * 按钮、槽、换…列表照 `XWPersonPanel::Build`（下令仍走控制器的 `OnPersonPanelAction` / `OnPersonPanelSlot`，网页只报第几个），
 * 其余是给网页画关系图、族谱、闪卡的结构。
 */

#include "UI/XWWebTopicsPerson.h"

#include "UI/SXWPersonPanel.h"
#include "World/YieldTypes.h"
#include "World/ResourceTypes.h"
#include "World/Market.h"
#include "World/ItemTypes.h"
#include "World/Items.h"
#include "World/Holdings.h"
#include "World/EquipmentTypes.h"
#include "World/Aptitude.h"
#include "World/PersonaTags.h"
#include "Entity/LifeStage.h"
#include "Core/XWText.h"
#include "Entity/AttributeTypes.h"
#include "Entity/CityRegistry.h"
#include "Entity/EntityRegistry.h"
#include "Entity/GodRegistry.h"
#include "Entity/Personality.h"
#include "Entity/PersonTypes.h"
#include "Entity/SequenceTable.h"
#include "World/Chronicle.h"
#include "World/Commands.h"
#include "World/Disasters.h"
#include "World/Errands.h"
#include "World/Experience.h"
#include "World/Family.h"
#include "World/Gaze.h"
#include "World/Governor.h"
#include "World/Interests.h"
#include "World/Kin.h"
#include "World/Network.h"
#include "World/Oracles.h"
#include "World/Serenity.h"
#include "World/XWWorld.h"
#include "World/YogAbilities.h"

namespace XWWebPersonTopic
{
	FString WebHandle(FPersonHandle H) { return H.IsSet() ? FString::Printf(TEXT("%d.%d"), H.Index, H.Generation) : FString(); }

	FString GodName(const FXWWorld& World, FGodHandle H)
	{
		const FGod* God = World.GetGods().Find(H);
		return God ? God->Name : FString();
	}

	TSharedRef<FJsonObject> ActionJson(const FXWPanelAction& A)
	{
		const TSharedRef<FJsonObject> O = MakeShared<FJsonObject>();
		O->SetStringField(TEXT("label"), A.Label);
		O->SetBoolField(TEXT("ok"), A.bEnabled);
		O->SetStringField(TEXT("why"), A.Reason);
		// 网页按它挑图标：选目标、弹窗的几种先认，其余用指令的英文 Id
		const TCHAR* Kind = A.bAimMove ? TEXT("Move") : A.bAimAttack ? TEXT("Attack") : A.bLeaveCity ? TEXT("LeaveCity") : A.bPromote ? TEXT("Promote")
			: A.bPreach ? TEXT("Preach") : A.bTrial ? TEXT("Trial") : A.bHasCommand ? GetCommandVerbId(A.Command.Verb) : TEXT("");
		O->SetStringField(TEXT("kind"), Kind);
		return O;
	}

	TSharedRef<FJsonObject> SlotJson(const FXWPanelSlotRow& R)
	{
		const TSharedRef<FJsonObject> O = MakeShared<FJsonObject>();
		O->SetStringField(TEXT("slot"), R.Slot);
		O->SetStringField(TEXT("content"), R.Content);
		O->SetStringField(TEXT("note"), R.Note);
		O->SetBoolField(TEXT("choose"), R.bCanChoose);
		O->SetBoolField(TEXT("gift"), R.bGift);
		if (R.Remove.bHasCommand) { O->SetObjectField(TEXT("remove"), ActionJson(R.Remove)); }
		return O;
	}

	/** 关系页的一个人：名字、身份、最强的三种情感（数）、为什么 */
	TSharedRef<FJsonObject> RelationJson(const FXWWorld& World, FPersonHandle Me, const FXWRelationRow& Row)
	{
		const TSharedRef<FJsonObject> O = MakeShared<FJsonObject>();
		O->SetStringField(TEXT("h"), WebHandle(Row.Person));
		O->SetStringField(TEXT("name"), XWFamily::GetDisplayName(World, Row.Person));
		O->SetBoolField(TEXT("dead"), World.GetEntities().FindPerson(Row.Person) == nullptr);
		TArray<TSharedPtr<FJsonValue>> Labels, Emotions, Why;
		if (const FRelationTie* Tie = XWNetwork::FindTie(World, FNetNode::Of(Me), FNetNode::Of(Row.Person)))
		{
			for (const FName& L : Tie->Labels)
			{
				const FRelationKindDef* Def = XWNetwork::FindKind(L);
				Labels.Add(MakeShared<FJsonValueString>(Def && !Def->Name.IsEmpty() ? Def->Name : L.ToString()));
			}
			TArray<const FRelationValue*> Values;
			for (const FRelationValue& V : Tie->Values)
			{
				const FRelationKindDef* Def = XWNetwork::FindKind(V.Kind);
				if (Def && Def->Module == ERelationModule::Emotion && V.Value >= 0.5f) { Values.Add(&V); }
			}
			Values.Sort([](const FRelationValue& A, const FRelationValue& B) { return A.Value > B.Value; });
			for (int32 I = 0; I < FMath::Min(3, Values.Num()); ++I)
			{
				const FRelationKindDef* Def = XWNetwork::FindKind(Values[I]->Kind);
				const TSharedRef<FJsonObject> E = MakeShared<FJsonObject>();
				E->SetStringField(TEXT("id"), Values[I]->Kind.ToString());
				E->SetStringField(TEXT("name"), Def && !Def->Name.IsEmpty() ? Def->Name : Values[I]->Kind.ToString());
				E->SetNumberField(TEXT("v"), FMath::RoundToInt(Values[I]->Value));
				Emotions.Add(MakeShared<FJsonValueObject>(E));
			}
		}
		for (const FString& W : Row.Why) { Why.Add(MakeShared<FJsonValueString>(W)); }
		O->SetArrayField(TEXT("labels"), Labels);
		O->SetArrayField(TEXT("emo"), Emotions);
		O->SetArrayField(TEXT("why"), Why);
		return O;
	}

	/** 族谱上的一个人：名字、身份词、性别、年龄、已故、能不能点（活着的本国人） */
	TSharedPtr<FJsonValue> KinNode(const FXWWorld& World, FPersonHandle Who, const TCHAR* RoleKey, FCivilizationHandle Civ)
	{
		const FPerson* P = World.GetEntities().FindPerson(Who);
		const TSharedRef<FJsonObject> O = MakeShared<FJsonObject>();
		O->SetStringField(TEXT("h"), WebHandle(Who));
		O->SetStringField(TEXT("name"), XWFamily::GetDisplayName(World, Who));
		O->SetStringField(TEXT("role"), RoleKey ? XWText::Str(RoleKey) : FString());
		O->SetBoolField(TEXT("dead"), P == nullptr);
		if (P)
		{
			O->SetStringField(TEXT("sex"), GetGenderName(P->Gender));
			O->SetNumberField(TEXT("age"), P->Age);
			O->SetBoolField(TEXT("pick"), P->Civilization == Civ);
		}
		return MakeShared<FJsonValueObject>(O);
	}

	TArray<TSharedPtr<FJsonValue>> KinList(const FXWWorld& World, TArray<FPersonHandle> People, const TCHAR* RoleKey, FCivilizationHandle Civ)
	{
		People.Sort([](const FPersonHandle& A, const FPersonHandle& B) { return A.Index < B.Index; });   // 句柄序 ≈ 出生先后（同家族页）
		TArray<TSharedPtr<FJsonValue>> Out;
		for (FPersonHandle H : People) { Out.Add(KinNode(World, H, RoleKey, Civ)); }
		return Out;
	}

	TSharedRef<FJsonObject> FamilyJson(const FXWWorld& World, FPersonHandle H, const FXWPersonPanelData& D, FCivilizationHandle Civ)
	{
		const TSharedRef<FJsonObject> O = MakeShared<FJsonObject>();
		O->SetStringField(TEXT("line"), D.FamilyLine);
		const bool bAdam = XWKin::IsAdamChild(World, H);
		O->SetBoolField(TEXT("adam"), bAdam);   // 父母是亚当：父母一栏写「亚当之子」，几百个兄弟姐妹不一一列出（L5c）
		TArray<TSharedPtr<FJsonValue>> Parents;
		if (!bAdam)
		{
			if (const FPersonHandle F = XWKin::GetFather(World, H); F.IsSet()) { Parents.Add(KinNode(World, F, TEXT("PersonPanel.FamFather"), Civ)); }
			if (const FPersonHandle M = XWKin::GetMother(World, H); M.IsSet()) { Parents.Add(KinNode(World, M, TEXT("PersonPanel.FamMother"), Civ)); }
		}
		O->SetArrayField(TEXT("parents"), Parents);
		TArray<TSharedPtr<FJsonValue>> Spouses;
		if (const FPersonHandle S = XWKin::GetSpouse(World, H); S.IsSet())
		{
			const TSharedPtr<FJsonValue> V = KinNode(World, S, TEXT("PersonPanel.FamSpouse"), Civ);
			V->AsObject()->SetBoolField(TEXT("political"), XWKin::IsPoliticalMarriage(World, H, S));
			Spouses.Add(V);
		}
		TArray<FPersonHandle> List;
		XWKin::GetExSpouses(World, H, List);
		Spouses.Append(KinList(World, List, TEXT("PersonPanel.FamExSpouse"), Civ));
		XWKin::GetLateSpouses(World, H, List);
		Spouses.Append(KinList(World, List, TEXT("PersonPanel.FamLateSpouse"), Civ));
		O->SetArrayField(TEXT("spouses"), Spouses);
		XWKin::GetChildren(World, H, List);
		O->SetArrayField(TEXT("children"), KinList(World, List, nullptr, Civ));
		if (bAdam) { O->SetArrayField(TEXT("siblings"), TArray<TSharedPtr<FJsonValue>>()); }
		else { XWKin::GetSiblings(World, H, List); O->SetArrayField(TEXT("siblings"), KinList(World, List, nullptr, Civ)); }
		XWKin::GetGrandchildren(World, H, List);
		O->SetArrayField(TEXT("grandchildren"), KinList(World, List, nullptr, Civ));
		return O;
	}

	/** 人生：经历（每段一条）与编年史里写到他的，按回合排（新的在前） */
	TArray<TSharedPtr<FJsonValue>> LifeJson(const FXWWorld& World, FPersonHandle H, const FPerson& P)
	{
		struct FEntry { int32 Turn; int32 Order; TSharedPtr<FJsonObject> O; };
		TArray<FEntry> Entries;
		for (int32 I = 0; I < P.Experiences.Segments.Num(); ++I)
		{
			const FExperienceSegment& S = P.Experiences.Segments[I];
			const FExperienceDef* Def = XWExperience::FindById(S.Kind);
			const TSharedRef<FJsonObject> O = MakeShared<FJsonObject>();
			O->SetStringField(TEXT("kind"), TEXT("exp"));
			O->SetNumberField(TEXT("turn"), S.FirstTurn);
			O->SetNumberField(TEXT("last"), S.LastTurn);
			O->SetNumberField(TEXT("count"), S.Count);
			O->SetStringField(TEXT("text"), Def ? Def->Name : S.Kind.ToString());
			FString Other = S.Other.IsSet() ? XWFamily::GetDisplayName(World, S.Other) : FString();
			if (Other.IsEmpty() && S.City.IsSet()) { if (const FCity* C = World.GetCities().Find(S.City)) { Other = C->Name; } }
			if (Other.IsEmpty() && S.Civ.IsSet()) { Other = XWNetwork::GetNodeName(World, FNetNode::Of(S.Civ)); }
			O->SetStringField(TEXT("other"), Other);
			O->SetStringField(TEXT("oh"), S.Other.IsSet() && World.GetEntities().FindPerson(S.Other) ? WebHandle(S.Other) : FString());
			Entries.Add({ S.FirstTurn, I, O });
		}
		for (int32 I = 0; I < P.Experiences.Notes.Num(); ++I)   // 一生记录里的句子（原角色档案，2.0 落地 B3-11）
		{
			const FDossierEntry& N = P.Experiences.Notes[I];
			const TSharedRef<FJsonObject> O = MakeShared<FJsonObject>();
			O->SetStringField(TEXT("kind"), TEXT("note"));
			O->SetNumberField(TEXT("turn"), N.Turn);
			O->SetStringField(TEXT("text"), N.Text);
			Entries.Add({ N.Turn, 50000 + I, O });
		}
		const TArray<FChronicleEntry>& Chronicle = World.GetChronicle().GetEntries();
		for (int32 I = 0; I < Chronicle.Num(); ++I)
		{
			if (Chronicle[I].Person != H) { continue; }
			const TSharedRef<FJsonObject> O = MakeShared<FJsonObject>();
			O->SetStringField(TEXT("kind"), TEXT("chr"));
			O->SetNumberField(TEXT("turn"), Chronicle[I].Turn);
			O->SetStringField(TEXT("text"), XWChronicle::Describe(Chronicle[I]));
			Entries.Add({ Chronicle[I].Turn, 100000 + I, O });
		}
		Entries.Sort([](const FEntry& A, const FEntry& B) { return A.Turn != B.Turn ? A.Turn > B.Turn : A.Order > B.Order; });
		TArray<TSharedPtr<FJsonValue>> Out;
		for (int32 I = 0; I < FMath::Min(60, Entries.Num()); ++I) { Out.Add(MakeShared<FJsonValueObject>(Entries[I].O.ToSharedRef())); }
		return Out;
	}

	/** 他心里（心声开着才有，`GetInnerView`；别国的人也给，用户定 P5 甲） */
	TSharedPtr<FJsonObject> InnerJson(const FXWWorld& World, FPersonHandle H)
	{
		FInnerView V;
		if (!XWYogAbilities::GetInnerView(World, H, V)) { return nullptr; }
		const TSharedRef<FJsonObject> O = MakeShared<FJsonObject>();
		O->SetNumberField(TEXT("affection"), FMath::RoundToInt(V.KingAffection));
		O->SetNumberField(TEXT("grace"), FMath::RoundToInt(V.Regard.Grace));
		O->SetNumberField(TEXT("dread"), FMath::RoundToInt(V.Regard.Dread));
		O->SetNumberField(TEXT("hate"), FMath::RoundToInt(V.Regard.Hate));
		auto Who = [&](const TCHAR* Field, FPersonHandle P, float Value)
		{
			if (!P.IsSet() || Value < 0.5f) { return; }
			const TSharedRef<FJsonObject> E = MakeShared<FJsonObject>();
			E->SetStringField(TEXT("h"), WebHandle(P));
			E->SetStringField(TEXT("name"), XWFamily::GetDisplayName(World, P));
			E->SetNumberField(TEXT("v"), FMath::RoundToInt(Value));
			O->SetObjectField(Field, E);
		};
		Who(TEXT("grudge"), V.Grudge, V.GrudgeValue);
		Who(TEXT("love"), V.Love, V.LoveValue);
		Who(TEXT("envy"), V.Envy, V.EnvyValue);
		O->SetStringField(TEXT("god"), GodName(World, V.Belief));
		O->SetNumberField(TEXT("faith"), FMath::RoundToInt(V.Faith));
		O->SetNumberField(TEXT("lead"), FMath::RoundToInt(V.FaithLead));
		return O;
	}

	TSharedPtr<FJsonObject> Build(const FXWWorld& World, FCivilizationHandle Civ, FPersonHandle Who, const FXWPersonPanelData& D)
	{
		const TSharedRef<FJsonObject> O = MakeShared<FJsonObject>();
		const bool bVoice = XWYogAbilities::IsInnerVoiceOn(World);
		O->SetBoolField(TEXT("voice"), bVoice);
		const FPerson* P = World.GetEntities().FindPerson(Who);
		if (!P || !D.bValid || D.Person != Who) { return O; }
		const bool bOwn = P->Civilization == Civ;
		const bool bSee = bOwn || XWYogAbilities::IsRevealed(World, Who);   // 别国的人：看了面板这一回合全开
		O->SetStringField(TEXT("h"), WebHandle(Who));
		O->SetStringField(TEXT("name"), D.Name);
		O->SetNumberField(TEXT("rank"), (int32)P->Rank);
		O->SetStringField(TEXT("rankName"), D.Rank);
		O->SetStringField(TEXT("civ"), P->Civilization.IsSet() ? XWNetwork::GetNodeName(World, FNetNode::Of(P->Civilization)) : FString());
		O->SetBoolField(TEXT("own"), bOwn);
		O->SetBoolField(TEXT("see"), bSee);
		O->SetBoolField(TEXT("protagonist"), P->bProtagonist);
		O->SetBoolField(TEXT("granted"), P->bGranted);   // 神授（L9c）：玩家直接操控
		O->SetBoolField(TEXT("locked"), P->bPostLocked);
		O->SetBoolField(TEXT("canGrant"), bOwn && !P->bProtagonist && XWLifeStage::IsAdult(*P) && !P->IsMonster());
		O->SetBoolField(TEXT("monster"), P->IsMonster());
		O->SetStringField(TEXT("sex"), GetGenderName(P->Gender));
		O->SetNumberField(TEXT("age"), P->Age);
		if (const FCity* Birth = World.GetCities().Find(P->BirthCity)) { O->SetStringField(TEXT("birthCity"), Birth->Name); }   // 出生的城（2.0 落地 B3-6；界面 C3 再画）
		if (XWLifeStage::IsAdult(*P))   // 角色词条（2.0 落地 B3-9、B3-10；藏着的不给；界面 C3 再画）
		{
			TArray<XWPersonaTags::FDisplayedTag> Tags;
			XWPersonaTags::GetDisplayed(World, Who, false, Tags);
			TArray<TSharedPtr<FJsonValue>> TagJson;
			for (const XWPersonaTags::FDisplayedTag& T : Tags)
			{
				const TSharedRef<FJsonObject> E = MakeShared<FJsonObject>();
				E->SetStringField(TEXT("name"), T.Name);
				E->SetStringField(TEXT("polarity"), T.Polarity.ToString());
				TagJson.Add(MakeShared<FJsonValueObject>(E));
			}
			O->SetArrayField(TEXT("tags"), TagJson);
		}
		O->SetStringField(TEXT("god"), GodName(World, P->MainGod));
		O->SetStringField(TEXT("status"), D.Status);
		O->SetBoolField(TEXT("inCity"), D.bInCity);
		O->SetBoolField(TEXT("onMap"), P->IsOnMap());
		O->SetStringField(TEXT("model"), P->Rank >= ESequenceRank::Bishop ? TEXT("Wizard") : P->Gender == EGender::Female ? TEXT("Cleric") : TEXT("Warrior"));   // 闪卡立绘（先用三张低模，美术升级时换分层立绘）

		if (!bOwn && !bSee)
		{
			// 看面板（神事 1）：能不能下按指令层的检查
			FXWCommand C;
			C.Verb = ECommandVerb::YogPanel;
			C.Issuer = World.GetProtagonist();
			C.Target = Who;
			C.Source = ECommandSource::Player;
			const FCommandResult R = XWCommand::Check(World, C);
			const TSharedRef<FJsonObject> V = MakeShared<FJsonObject>();
			V->SetBoolField(TEXT("ok"), R.bOk);
			V->SetStringField(TEXT("why"), R.bOk ? FString() : R.Text);
			O->SetObjectField(TEXT("panel"), V);
		}
		if (bVoice) { if (const TSharedPtr<FJsonObject> In = InnerJson(World, Who)) { O->SetObjectField(TEXT("inner"), In); } }
		if (!bSee) { return O; }

		// 概况：四维、性格、技艺、神性、神注视
		O->SetNumberField(TEXT("div"), FMath::RoundToInt(D.Health));
		O->SetNumberField(TEXT("cap"), FMath::RoundToInt(P->GetDivinityCeiling()));
		O->SetNumberField(TEXT("wounded"), FMath::RoundToInt(D.Wounded));
		O->SetNumberField(TEXT("moveLeft"), D.MoveLeft);
		O->SetNumberField(TEXT("moveMax"), D.MoveMax);
		O->SetNumberField(TEXT("attacks"), D.AttacksLeft);
		O->SetNumberField(TEXT("range"), D.Range);
		TArray<TSharedPtr<FJsonValue>> Attrs;
		for (int32 A = 0; A < (int32)EAttribute::Num; ++A)
		{
			const TSharedRef<FJsonObject> E = MakeShared<FJsonObject>();
			E->SetStringField(TEXT("name"), GetAttributeName((EAttribute)A));
			E->SetNumberField(TEXT("v"), FMath::RoundToInt(P->GetEffectiveAttribute((EAttribute)A)));
			Attrs.Add(MakeShared<FJsonValueObject>(E));
		}
		O->SetArrayField(TEXT("attrs"), Attrs);
		if (const FPersonalityTypeDef* Type = XWPersonality::FindType(P->Personality.Type))
		{
			const TSharedRef<FJsonObject> E = MakeShared<FJsonObject>();
			E->SetStringField(TEXT("type"), Type->Id.ToString());
			TArray<TSharedPtr<FJsonValue>> Stack;
			for (ECognitiveFunction F : Type->Stack)
			{
				const TSharedRef<FJsonObject> S = MakeShared<FJsonObject>();
				S->SetStringField(TEXT("id"), GetCognitiveFunctionId(F));
				S->SetStringField(TEXT("name"), GetCognitiveFunctionName(F));
				S->SetNumberField(TEXT("v"), FMath::RoundToInt(P->Personality.Functions[(int32)F]));
				Stack.Add(MakeShared<FJsonValueObject>(S));
			}
			E->SetArrayField(TEXT("stack"), Stack);
			E->SetStringField(TEXT("usual"), XWPersonality::DescribeDominant(P->Personality, false));
			E->SetStringField(TEXT("stress"), XWPersonality::DescribeDominant(P->Personality, true));
			O->SetObjectField(TEXT("mbti"), E);
		}
		TArray<TSharedPtr<FJsonValue>> Crafts;
		for (const FInterestDef& I : XWInterests::GetAll())
		{
			if (I.Category != EInterestCategory::Craft) { continue; }
			const int32 V = XWInterests::GetProficiency(World, Who, I.Id);
			if (V <= 0) { continue; }
			const TSharedRef<FJsonObject> E = MakeShared<FJsonObject>();
			E->SetStringField(TEXT("name"), I.Name);
			E->SetNumberField(TEXT("v"), V);
			E->SetBoolField(TEXT("adept"), XWInterests::IsAdept(World, Who, I.Id));
			Crafts.Add(MakeShared<FJsonValueObject>(E));
		}
		O->SetArrayField(TEXT("crafts"), Crafts);
		TArray<TSharedPtr<FJsonValue>> Mentors;
		if (const FRelationBook* Book = XWNetwork::FindBook(World, FNetNode::Of(Who)))
		{
			for (const FRelationTie& Tie : Book->Ties)
			{
				if (Tie.Target.Kind == ENetNodeKind::Person && Tie.HasLabel(TEXT("Mentor"))) { Mentors.Add(MakeShared<FJsonValueString>(XWFamily::GetDisplayName(World, Tie.Target.AsPerson()))); }
			}
		}
		O->SetArrayField(TEXT("mentors"), Mentors);
		TArray<TSharedPtr<FJsonValue>> Gaze;
		World.GetGods().ForEachGod([&](FGodHandle G, const FGod& God)
		{
			const float V = XWNetwork::Get(World, FNetNode::Of(G), TEXT("Gaze"), FNetNode::Of(Who));
			const bool bGazed = XWGaze::IsGazedBy(World, G, Who);
			if (V < 0.5f && !bGazed) { return; }
			const FString Boon = FString(TEXT("Boon.Gaze.")) + God.Pathway.ToString();
			const TSharedRef<FJsonObject> E = MakeShared<FJsonObject>();
			E->SetStringField(TEXT("god"), God.Name);
			E->SetStringField(TEXT("path"), God.Pathway.ToString());
			E->SetNumberField(TEXT("v"), FMath::RoundToInt(V));
			E->SetBoolField(TEXT("gazed"), bGazed);
			E->SetBoolField(TEXT("boon"), P->Boons.Contains(FName(*Boon)));
			E->SetBoolField(TEXT("mark"), P->Boons.Contains(FName(*(Boon + TEXT(".Mark")))));
			Gaze.Add(MakeShared<FJsonValueObject>(E));
		});
		O->SetArrayField(TEXT("gaze"), Gaze);

		// 正在办的差事（修改良、敕令的差事……）
		if (const FErrand* E = XWErrands::FindActiveOf(World, Who))
		{
			const FErrandKindDef* K = XWErrands::FindKind(E->Kind);
			const TSharedRef<FJsonObject> V = MakeShared<FJsonObject>();
			V->SetStringField(TEXT("kind"), K ? K->DisplayName : E->Kind.ToString());
			V->SetStringField(TEXT("target"), E->Target.IsSet() ? XWNetwork::GetNodeName(World, E->Target) : FString());
			V->SetNumberField(TEXT("progress"), E->Progress);
			const float PerTurn = XWErrands::GetProgressPerTurn(World, *E);
			V->SetNumberField(TEXT("eta"), PerTurn > 0.0f ? FMath::CeilToInt((100.0f - E->Progress) / PerTurn) : -1);
			V->SetNumberField(TEXT("deadline"), E->Deadline);
			V->SetBoolField(TEXT("leader"), E->Leader == Who);
			V->SetBoolField(TEXT("tile"), E->TargetTile != INDEX_NONE && E->TargetTile == P->TileIndex);   // 修改良这类：离开这一格就放弃
			O->SetObjectField(TEXT("errand"), V);
		}

		// 关系页（只给本国的人与看过面板的；`BuildRelations` 现算好的）
		if (D.bHasRelations)
		{
			const TSharedRef<FJsonObject> R = MakeShared<FJsonObject>();
			const FPersonHandle Ruler = World.GetRulerOf(P->Civilization);
			const FCity* City = World.GetCities().Find(World.GetCities().GetCityOf(Who));
			const FPersonHandle Governor = City && City->Civilization == P->Civilization ? XWGovernor::GetGovernor(World, *City) : FPersonHandle();
			float FromStances = 0.0f, FromMoods = 0.0f;
			const float Morale = XWSerenity::GetCitizenMorale(World, Who, P->Civilization, Ruler, Governor, &FromStances, &FromMoods);
			R->SetNumberField(TEXT("morale"), FMath::RoundToInt(Morale));
			R->SetStringField(TEXT("level"), GetSerenityLevelName(XWSerenity::GetMoraleLevel(Morale)));
			R->SetNumberField(TEXT("fromStances"), FMath::RoundToInt(FromStances));
			R->SetNumberField(TEXT("fromMoods"), FMath::RoundToInt(FromMoods));
			R->SetStringField(TEXT("moods"), D.MoodLine);
			R->SetStringField(TEXT("tastes"), D.TasteLine);
			R->SetStringField(TEXT("needs"), D.NeedLine);
			TArray<TSharedPtr<FJsonValue>> Stances, Cared, Grudges;
			for (const FString& L : D.StanceLines) { Stances.Add(MakeShared<FJsonValueString>(L)); }
			for (const FXWRelationRow& Row : D.Cared) { Cared.Add(MakeShared<FJsonValueObject>(RelationJson(World, Who, Row))); }
			for (const FXWRelationRow& Row : D.Grudges) { Grudges.Add(MakeShared<FJsonValueObject>(RelationJson(World, Who, Row))); }
			R->SetArrayField(TEXT("stances"), Stances);
			R->SetArrayField(TEXT("cared"), Cared);
			R->SetArrayField(TEXT("grudges"), Grudges);
			TArray<TSharedPtr<FJsonValue>> Others;
			for (int32 I = 0; I < FMath::Min(40, D.Others.Num()); ++I) { Others.Add(MakeShared<FJsonValueString>(D.Others[I].Line)); }
			R->SetArrayField(TEXT("others"), Others);
			R->SetNumberField(TEXT("otherCount"), D.Others.Num());
			O->SetObjectField(TEXT("rel"), R);
		}
		if (D.bHasFamily) { O->SetObjectField(TEXT("family"), FamilyJson(World, Who, D, P->Civilization)); }
		O->SetArrayField(TEXT("life"), LifeJson(World, Who, *P));

		// 装备、术式槽、展开着的换…列表、能做的事（下令走控制器，网页只报序号）
		TArray<TSharedPtr<FJsonValue>> Gear, Skills, Options, Actions;
		for (const FXWPanelSlotRow& R : D.GearRows) { Gear.Add(MakeShared<FJsonValueObject>(SlotJson(R))); }
		for (const FXWPanelSlotRow& R : D.SkillRows) { Skills.Add(MakeShared<FJsonValueObject>(SlotJson(R))); }
		O->SetArrayField(TEXT("gear"), Gear);
		O->SetArrayField(TEXT("skills"), Skills);
		if (D.ChooserKind != 0)
		{
			const TSharedRef<FJsonObject> C = MakeShared<FJsonObject>();
			C->SetNumberField(TEXT("kind"), D.ChooserKind);
			C->SetNumberField(TEXT("slot"), D.ChooserSlot);
			C->SetStringField(TEXT("title"), D.ChooserTitle);
			for (const FXWPanelAction& A : D.ChooserOptions) { Options.Add(MakeShared<FJsonValueObject>(ActionJson(A))); }
			C->SetArrayField(TEXT("options"), Options);
			O->SetObjectField(TEXT("chooser"), C);
		}
		if (bOwn) { for (const FXWPanelAction& A : D.Actions) { Actions.Add(MakeShared<FJsonValueObject>(ActionJson(A))); } }   // 别国的人不能下他的指令（只能送礼）
		O->SetArrayField(TEXT("actions"), Actions);

		// 适性（L9c 配装，界面统一更新 B7）：五类武器、三种甲的档与分数，定没定型；穿着的合不合身、武器 × 术式的搭配
		if (bSee)
		{
			TArray<TSharedPtr<FJsonValue>> Apt, Fits;
			for (int32 K = 0; K < (int32)EGearClass::Num; ++K)
			{
				const EGearClass Cls = (EGearClass)K;
				const TSharedRef<FJsonObject> E = MakeShared<FJsonObject>();
				E->SetStringField(TEXT("name"), GetGearClassName(Cls));
				E->SetStringField(TEXT("grade"), GetAptitudeGradeId(XWAptitude::GetGrade(World, Who, Cls)));
				E->SetNumberField(TEXT("score"), XWAptitude::GetScore(World, Who, Cls));
				E->SetBoolField(TEXT("armor"), IsArmorClass(Cls));
				Apt.Add(MakeShared<FJsonValueObject>(E));
			}
			for (FItemHandle Item : P->EquipSlots)
			{
				const FItemInstance* It = World.Items.Find(Item);
				const FEquipmentDef* Def = It ? XWEquipment::Find(It->DefId) : nullptr;
				if (!Def) { continue; }
				const EAptitudeGrade G = XWAptitude::GetGrade(World, Who, Def->GearClass);
				const TSharedRef<FJsonObject> E = MakeShared<FJsonObject>();
				E->SetStringField(TEXT("name"), XWItems::Describe(World, Item));
				E->SetStringField(TEXT("cls"), GetGearClassName(Def->GearClass));
				E->SetStringField(TEXT("grade"), GetAptitudeGradeId(G));
				E->SetNumberField(TEXT("mult"), XWAptitude::GetGearMultiplier(World, Who, *It));
				Fits.Add(MakeShared<FJsonValueObject>(E));
				if (!IsArmorClass(Def->GearClass) && G <= EAptitudeGrade::A) { O->SetStringField(TEXT("synergy"), GetGearClassId(Def->GearClass)); }   // 武器适性 ≥ A 时这一类的搭配生效
			}
			O->SetArrayField(TEXT("aptitude"), Apt);
			O->SetArrayField(TEXT("fits"), Fits);
			O->SetBoolField(TEXT("frozen"), XWAptitude::IsFrozen(World, Who));
		}
		// 个人持有（B7、C1 人物那半）：金币、身上的奇珍份数、带着的东西（主角、神授的人能寄卖到他所在的城）
		if (bOwn)
		{
			O->SetNumberField(TEXT("gold"), XWHoldings::Get(World, FHolder::OfPerson(Who), EYieldType::Gold));
			TArray<TPair<FName, int32>> Lux;
			XWHoldings::GetOwnLuxuries(World, Who, Lux);
			TArray<TSharedPtr<FJsonValue>> LuxJson, HeldJson;
			for (const TPair<FName, int32>& L : Lux)
			{
				const FResourceDefinition* Res = XWResources::Find(L.Key);
				const TSharedRef<FJsonObject> E = MakeShared<FJsonObject>();
				E->SetStringField(TEXT("name"), Res ? Res->DisplayName : L.Key.ToString());
				E->SetNumberField(TEXT("units"), L.Value);
				LuxJson.Add(MakeShared<FJsonValueObject>(E));
			}
			const FCityHandle Here = World.GetCities().GetCityOf(Who);
			const bool bDirected = P->bProtagonist || P->bGranted;
			TArray<FItemHandle> Held;
			XWItems::GetHeldBy(World, Who, Held);
			for (FItemHandle Item : Held)
			{
				const bool bConsigned = XWMarket::IsConsigned(World, Item);
				const FCityHandle At = bConsigned ? XWMarket::GetListingCity(World, Item) : Here;
				const FCommandResult Check = XWMarket::CheckConsign(World, Who, Item, At, bConsigned);
				const TSharedRef<FJsonObject> E = MakeShared<FJsonObject>();
				E->SetStringField(TEXT("item"), FString::Printf(TEXT("%d.%d"), Item.Index, Item.Generation));
				E->SetStringField(TEXT("name"), XWItems::Describe(World, Item));
				E->SetStringField(TEXT("city"), FString::Printf(TEXT("%d.%d"), At.Index, At.Generation));
				E->SetBoolField(TEXT("consigned"), bConsigned);
				E->SetBoolField(TEXT("ok"), bDirected && Check.bOk);
				E->SetStringField(TEXT("why"), Check.bOk ? FString() : Check.Text);
				HeldJson.Add(MakeShared<FJsonValueObject>(E));
			}
			O->SetArrayField(TEXT("qizhen"), LuxJson);
			O->SetArrayField(TEXT("held"), HeldJson);
		}
		return O;
	}
}
