// Copyright Epic Games, Inc. All Rights Reserved.

#include "UI/SXWPersonPanel.h"
#include "World/Network.h"
#include "World/Domains.h"
#include "World/Interests.h"
#include "World/BattleState.h"

#include "UI/XWStyle.h"
#include "UI/XWWidgets.h"

#include "Entity/AttributeTypes.h"
#include "Entity/EntityRegistry.h"
#include "Entity/PersonTypes.h"
#include "Entity/Personality.h"
#include "Entity/SequenceTable.h"
#include "World/BattleZones.h"
#include "World/Combat.h"
#include "World/Modifiers.h"
#include "World/EquipmentTypes.h"
#include "World/Equipping.h"
#include "World/Mutations.h"
#include "World/Wonders.h"
#include "World/ImprovementTypes.h"
#include "World/Improving.h"
#include "World/Items.h"
#include "World/Missionary.h"
#include "World/MoveOrders.h"
#include "World/NeutralSkillPool.h"
#include "World/Rules.h"
#include "UI/SXWPromotePanel.h"
#include "UI/SXWTrialPanel.h"
#include "World/LandmarkTypes.h"
#include "World/SignatureSkills.h"
#include "World/SkillResearch.h"
#include "World/SkillSlots.h"
#include "Entity/CityRegistry.h"
#include "Entity/DistrictRegistry.h"
#include "World/ItemTypes.h"
#include "World/UnitActions.h"
#include "World/XWWorld.h"

#include "Widgets/Layout/SBorder.h"
#include "Widgets/Layout/SBox.h"
#include "Widgets/Layout/SWrapBox.h"
#include "Widgets/Layout/SScrollBox.h"
#include "Widgets/SBoxPanel.h"
#include "Widgets/SOverlay.h"
#include "Widgets/Text/STextBlock.h"
#include "Core/XWText.h"
#include "World/Family.h"
#include "World/ResourceTypes.h"
#include "World/YogStart.h"
#include "World/Authority.h"
#include "Core/XWParams.h"
#include "World/Tastes.h"


FString FXWPersonPanelData::SlotSignature() const
{
	FString S = Person.ToString() + FString::Printf(TEXT("#%d:%d:%s"), ChooserKind, ChooserSlot, *ChooserTitle);
	for (const TArray<FXWPanelSlotRow>* Rows : { &GearRows, &SkillRows })
	{
		for (const FXWPanelSlotRow& R : *Rows) { S += FString::Printf(TEXT("|%s:%s:%s:%d:%s:%d"), *R.Slot, *R.Content, *R.Note, R.bCanChoose ? 1 : 0, *R.Remove.Reason, R.Remove.bEnabled ? 1 : 0); }
	}
	for (const FXWPanelAction& A : ChooserOptions) { S += FString::Printf(TEXT("|%s:%d:%s"), *A.Label, A.bEnabled ? 1 : 0, *A.Reason); }
	return S;
}

FString FXWPersonPanelData::FamilySignature() const
{
	if (!bHasFamily) { return FString(); }
	FString S = Person.ToString() + TEXT("|") + FamilyLine;
	for (const FXWFamilyGroup& G : FamilyGroups)
	{
		S += TEXT("#") + G.Title + TEXT(":") + G.Empty;
		for (const FXWFamilyRow& R : G.Rows) { S += TEXT("|") + R.Line + (R.bCanSelect ? TEXT("+") : TEXT("")); }
	}
	return S;
}

FString FXWPersonPanelData::RelationSignature() const
{
	if (!bHasRelations) { return FString(); }
	FString S = MoraleLine + TEXT("|") + MoodLine + TEXT("|") + TasteLine + TEXT("|") + NeedLine + TEXT("|") + FString::Join(StanceLines, TEXT("|"));
	for (const TArray<FXWRelationRow>* List : { &Cared, &Grudges, &Others })
	{
		S += TEXT("#");
		for (const FXWRelationRow& R : *List) { S += R.Line + TEXT("~") + FString::Join(R.Why, TEXT("~")) + TEXT("|"); }
	}
	return S;
}

FString FXWPersonPanelData::ActionSignature() const
{
	FString S = Person.ToString();
	for (const FXWPanelAction& A : Actions) { S += FString::Printf(TEXT("|%s:%d:%s"), *A.Label, A.bEnabled ? 1 : 0, *A.Reason); }
	return S;
}

// ---------------------------------------------------------------------------
// 现算面板
// ---------------------------------------------------------------------------

namespace
{
	/** 按指令层检查做一个按钮（亮不亮、灰着的原因） */
	FXWPanelAction AddCheckResult(const FXWWorld& World, const FString& Label, FXWCommand Command)
	{
		FXWPanelAction A;
		A.Label = Label;
		A.bHasCommand = true;
		A.Command = MoveTemp(Command);
		const FCommandResult Check = XWCommand::Check(World, A.Command);
		A.bEnabled = Check.bOk;
		A.Reason = Check.bOk ? FString() : Check.Text;
		return A;
	}
}

void XWPersonPanel::Build(const FXWWorld& World, FPersonHandle Handle, FXWPersonPanelData& Out, int32 ChooserKind, int32 ChooserSlot)
{
	Out = FXWPersonPanelData();
	const FPerson* P = World.GetEntities().FindPerson(Handle);
	if (!P) { return; }
	Out.bValid = true;
	Out.Person = Handle;
	Out.Name = XWFamily::GetDisplayName(World, Handle);   // 重名加括号（重做落地 2f）
	Out.Rank = GetSequenceRankName(P->Rank);
	TSet<FPersonHandle> Elites;
	if (P->Civilization.IsSet()) { XWRules::GetElitesOfCivilization(World, P->Civilization, Elites); }
	Out.bElite = Elites.Contains(Handle);
	Out.bAdamChild = P->bAdamChild;
	Out.bProtagonist = P->bProtagonist;
	BuildRelations(World, Handle, Out);   // 关系页（重做落地 1f-1）
	BuildFamily(World, Handle, Out);   // 家族页（重做落地 2f）
	// 状态：倒下 › 交战中 › 前往
	const int32 Turn = World.GetCurrentTurn();
	if (P->IsIncapacitated() && P->DownedTurn != INDEX_NONE)
	{
		Out.Status = XWText::Fmt(TEXT("MapLabel.Downed"), TEXT("Turns"), XWText::Int(FMath::Max(0, World.CombatParams.DownedDeathTurns - (Turn - P->DownedTurn))));
	}
	else if (P->IsIncapacitated()) { Out.Status = XWText::Str(TEXT("PersonPanel.Downed")); }
	else if (P->IsOnMap() && (XWBattleState::FindZoneOf(World, Handle) != INDEX_NONE
		|| (P->LastEngagedTurn != INDEX_NONE && Turn - P->LastEngagedTurn < World.CombatParams.DisengageTurns)))
	{
		Out.Status = XWText::Str(TEXT("CityPanel.Engaged"));
	}
	else if (const FCity* Target = P->PreachCity.IsSet() ? World.GetCities().Find(P->PreachCity) : nullptr)   // 传教（E-6c1）
	{
		Out.Status = XWText::Fmt(P->bPreachPaused ? TEXT("PersonPanel.PreachPaused") : TEXT("PersonPanel.Preaching"), TEXT("City"), FText::FromString(Target->Name),
			TEXT("Done"), XWText::Int(P->PreachTurns), TEXT("Turns"), XWText::Int(XWMissionary::GetMissionTurns(World, Handle)));
	}
	else if (P->MoveGoal != INDEX_NONE)
	{
		const FMovePlan Plan = XWMoveOrders::Plan(World, Handle, P->MoveGoal);
		Out.Status = Plan.bOk ? XWText::Fmt(TEXT("PersonPanel.GoingTurns"), TEXT("Tile"), XWText::Int(P->MoveGoal), TEXT("Turns"), XWText::Int(Plan.Turns)) : XWText::Fmt(TEXT("PersonPanel.GoingBlocked"), TEXT("Tile"), XWText::Int(P->MoveGoal), TEXT("Reason"), FText::FromString(Plan.WhyNot));
	}
	else if (const FPersonJob* Job = World.PersonJobs.Find(Handle)) { Out.Status = XWText::Fmt(TEXT("PersonPanel.Delegated"), TEXT("Job"), FText::FromString(GetPersonJobKindName(Job->Kind))); }   // A-7d
	else if (P->bStandby) { Out.Status = XWText::Str(TEXT("PersonPanel.StandingBy")); }   // A-7c
	const FCityHandle InCity = P->IsOnMap() ? FCityHandle() : World.GetCities().GetCityOf(Handle);
	if (const FCity* City = World.GetCities().Find(InCity))   // 城里的人（E-6a）
	{
		Out.bInCity = true;
		FString Doing = XWText::Str(TEXT("CityPanel.Idle"));
		if (const int32* Work = City->WorkAssignments.Find(Handle)) { const FHexOffset O = World.GetGrid().ToOffset(*Work); Doing = XWText::Fmt(TEXT("CityPanel.Working"), TEXT("Col"), XWText::Int(O.Col), TEXT("Row"), XWText::Int(O.Row)); }
		else if (World.GetDistricts().GetSpecialistDistrict(Handle).IsSet()) { Doing = XWText::Str(TEXT("PersonPanel.Specialist")); }
		Out.Status = XWText::Fmt(TEXT("PersonPanel.InCity"), TEXT("City"), FText::FromString(City->Name), TEXT("Doing"), FText::FromString(Doing));
	}

	Out.Health = XWCombat::GetHealth(*P, World.CombatParams);
	Out.Wounded = P->WoundedTroops;
	Out.MoveLeft = P->MovementLeft;
	Out.MoveMax = P->MaxMovement;
	Out.AttacksLeft = P->AttacksLeft;
	Out.Range = XWEquip::GetWeaponRange(World, Handle);
	for (int32 A = 0; A < (int32)EAttribute::Num; ++A)
	{
		Out.Attributes += FString::Printf(TEXT("%s%s %.0f"), Out.Attributes.IsEmpty() ? TEXT("") : TEXT(" · "), GetAttributeName((EAttribute)A), P->GetEffectiveAttribute((EAttribute)A));
	}
	{   // 技艺熟练与师父（建筑岗位，3d-4）
		FString Crafts;
		const TArray<FInterestDef>& Interests = XWInterests::GetAll();
		for (const FInterestDef& I : Interests)
		{
			if (I.Category != EInterestCategory::Craft) { continue; }
			const int32 Proficiency = XWInterests::GetProficiency(World, Handle, I.Id);
			if (Proficiency <= 0) { continue; }
			Crafts += FString::Printf(TEXT("%s%s %d%s"), Crafts.IsEmpty() ? TEXT("") : TEXT(" · "), *I.Name, Proficiency,
				XWInterests::IsAdept(World, Handle, I.Id) ? *(TEXT(" ") + XWText::Str(TEXT("PersonPanel.Adept"))) : TEXT(""));
		}
		if (const FRelationBook* Book = XWNetwork::FindBook(World, FNetNode::Of(Handle)))
		{
			for (const FRelationTie& Tie : Book->Ties)
			{
				if (Tie.Target.Kind != ENetNodeKind::Person || !Tie.HasLabel(TEXT("Mentor"))) { continue; }
				if (const FPerson* Mentor = World.GetEntities().FindPerson(Tie.Target.AsPerson()))
				{
					Crafts += (Crafts.IsEmpty() ? FString() : FString(TEXT(" · "))) + XWText::Fmt(TEXT("PersonPanel.Mentor"), TEXT("Name"), FText::FromString(Mentor->Name));
				}
			}
		}
		if (!Crafts.IsEmpty()) { Out.Attributes += FString(TEXT("\n")) + XWText::Fmt(TEXT("PersonPanel.Crafts"), TEXT("List"), FText::FromString(Crafts)); }
	}
	if (const FPersonalityTypeDef* Type = XWPersonality::FindType(P->Personality.Type))   // 性格（重做落地 0d）
	{
		Out.Personality = XWText::Fmt(TEXT("PersonPanel.Personality"), TEXT("Type"), FText::FromName(Type->Id),
			TEXT("Dominant"), FText::FromString(GetCognitiveFunctionName(Type->Stack[0])));
		FString Scores;
		for (int32 F = 0; F < (int32)ECognitiveFunction::Num; ++F)
		{
			Scores += FString::Printf(TEXT("%s%s %.0f"), Scores.IsEmpty() ? TEXT("") : TEXT(" · "),
				GetCognitiveFunctionId((ECognitiveFunction)F), P->Personality.Functions[F]);
		}
		Out.PersonalityTip = XWText::Fmt(TEXT("Personality.Stack"), TEXT("Stack"), FText::FromString(XWPersonality::DescribeStack(P->Personality)))
			+ TEXT("\n") + XWText::Fmt(TEXT("Personality.Trait"), TEXT("Text"), FText::FromString(XWPersonality::DescribeDominant(P->Personality, false)))
			+ TEXT("\n") + XWText::Fmt(TEXT("Personality.Stress"), TEXT("Text"), FText::FromString(XWPersonality::DescribeDominant(P->Personality, true)))
			+ TEXT("\n") + Scores;
	}
	for (int32 S = 0; S < FPerson::EquipSlotCount; ++S)
	{
		Out.Gear += FString::Printf(TEXT("%s%s %s"), Out.Gear.IsEmpty() ? TEXT("") : TEXT(" · "), GetEquipSlotName((EEquipSlot)S),
			*(P->EquipSlots[S].IsSet() ? XWItems::Describe(World, P->EquipSlots[S]) : XWText::Str(TEXT("CityPanel.Empty"))));
	}
	for (int32 S = 0; S < FPerson::SkillSlotCount; ++S)
	{
		const FNeutralSkillDef* Def = XWNeutralSkills::FindAny(P->SkillSlots[S]);
		Out.Skills += (Out.Skills.IsEmpty() ? FString() : FString(TEXT(" · "))) + XWText::Fmt(TEXT("PersonPanel.SkillSlot"), TEXT("Slot"), XWText::Int(S + 1), TEXT("Skill"),
			FText::FromString(Def ? Def->Name : (P->SkillSlots[S].IsNone() ? XWText::Str(TEXT("CityPanel.Empty")) : P->SkillSlots[S].ToString())));
	}

	// --- 装备三槽、术式四槽、展开的「换…」列表（E-6a）---
	auto SlotCommand = [Handle](ECommandVerb Verb, int32 Slot, FName Id = NAME_None, FItemHandle Item = FItemHandle())
	{
		FXWCommand C;
		C.Verb = Verb;
		C.Issuer = Handle;
		C.Slot = Slot;
		C.Id = Id;
		C.Item = Item;
		return C;
	};
	auto Checked = [&World](const FString& Label, FXWCommand Command)
	{
		FXWPanelAction A;
		A.Label = Label;
		A.bHasCommand = true;
		A.Command = MoveTemp(Command);
		const FCommandResult Check = XWCommand::Check(World, A.Command);
		A.bEnabled = Check.bOk;
		A.Reason = Check.bOk ? FString() : Check.Text;
		return A;
	};
	for (int32 S = 0; S < FPerson::EquipSlotCount; ++S)
	{
		FXWPanelSlotRow& Row = Out.GearRows.AddDefaulted_GetRef();
		Row.Slot = GetEquipSlotName((EEquipSlot)S);
		Row.Content = P->EquipSlots[S].IsSet() ? XWItems::Describe(World, P->EquipSlots[S]) : XWText::Str(TEXT("CityPanel.Empty"));
		if (P->EquipSlots[S].IsSet()) { Row.Remove = Checked(XWText::Str(TEXT("PersonPanel.Unequip")), SlotCommand(ECommandVerb::Unequip, S)); }
		Row.bCanChoose = true;
	}
	// 天使（第 6 步 6e）：绑着的构筑神迹、身上的异化，只是两行字（排在装备两槽后面，没有按钮）
	if (const FWonderDef* Wonder = XWWonder::Find(P->BoundWonder))
	{
		FXWPanelSlotRow& Row = Out.GearRows.AddDefaulted_GetRef();
		Row.Slot = XWText::Str(TEXT("PersonPanel.SlotWonder"));
		const FCity* At = World.GetCities().Find(XWWonder::GetOwnerCity(World, Wonder->Id));
		Row.Content = XWText::Fmt(TEXT("PersonPanel.WonderAt"), TEXT("Wonder"), FText::FromString(Wonder->DisplayName), TEXT("City"), FText::FromString(At ? At->Name : FString()));
	}
	if (const FMutationDef* Mutation = P->Mutation.IsNone() ? nullptr : XWMutation::Find(P->Mutation))
	{
		FXWPanelSlotRow& Row = Out.GearRows.AddDefaulted_GetRef();
		Row.Slot = XWText::Str(TEXT("PersonPanel.SlotMutation"));
		Row.Content = XWMutation::Describe(*Mutation);
	}
	{
		// 送礼（补完 C3b-1）：本国的王（没有王是领头人）送给他；展开列出能送的东西与预计的好感
		const FCivilizationHandle Mine = XWYogStart::FindYogCivilization(World);
		const FPersonHandle Ruler = Mine.IsSet() ? World.GetRulerOf(Mine) : FPersonHandle();
		const FPerson* RulerP = World.GetEntities().FindPerson(Ruler);
		if (RulerP && Ruler != Handle && !P->IsMonster())
		{
			FXWPanelSlotRow& Row = Out.GearRows.AddDefaulted_GetRef();
			Row.Slot = XWText::Str(TEXT("PersonPanel.SlotGift"));
			Row.Content = XWText::Fmt(TEXT("PersonPanel.GiftFrom"), TEXT("Name"), FText::FromString(XWFamily::GetDisplayName(World, Ruler)));
			Row.bCanChoose = true;
			Row.bGift = true;
		}
	}
	{
		TArray<FItemHandle> Held;   // 带在身上的（个人持有，补完 C3b-0）：一行字，没有按钮
		XWItems::GetHeldBy(World, Handle, Held);
		if (Held.Num() > 0)
		{
			TArray<FString> Names;
			for (FItemHandle H : Held) { Names.Add(XWItems::Describe(World, H)); }
			FXWPanelSlotRow& Row = Out.GearRows.AddDefaulted_GetRef();
			Row.Slot = XWText::Str(TEXT("PersonPanel.SlotHeld"));
			Row.Content = FString::Join(Names, *XWText::Str(TEXT("Common.ListSep")));
		}
	}
	for (int32 S = 0; S < FPerson::SkillSlotCount; ++S)
	{
		FXWPanelSlotRow& Row = Out.SkillRows.AddDefaulted_GetRef();
		Row.Slot = XWText::Fmt(TEXT("PersonPanel.Slot"), TEXT("Slot"), XWText::Int(S + 1));
		const FNeutralSkillDef* Def = XWNeutralSkills::FindAny(P->SkillSlots[S]);
		Row.Content = Def ? XWText::Fmt(TEXT("PersonPanel.SkillGrade"), TEXT("Skill"), FText::FromString(Def->Name), TEXT("Grade"), FText::FromString(GetSkillGradeName(Def->Grade))) : (P->SkillSlots[S].IsNone() ? XWText::Str(TEXT("CityPanel.Empty")) : P->SkillSlots[S].ToString());
		const ESkillSlotResult Open = XWSkillSlots::CanEquip(World, Handle, S, NAME_None);   // 槽开没开、是不是神赐术式，在查术式之前就判定
		if (Open == ESkillSlotResult::SlotClosed) { Row.Note = XWText::Str(TEXT("PersonPanel.SlotClosed")); continue; }
		if (Open == ESkillSlotResult::NotMortal)
		{
			// 神赐领域（第 4 步 4e-2a）：展开着就写「展开中」
			const bool bDomain = Def && Def->Kind == ESkillKind::Domain;
			Row.Note = XWText::Str(!bDomain ? TEXT("PersonPanel.GodSkillFixed") : XWDomains::IsDeployed(World, Handle, Def->Id) ? TEXT("PersonPanel.DomainDeployed") : TEXT("PersonPanel.DomainFixed"));
			continue;
		}
		if (Def && Def->Kind == ESkillKind::Domain && XWDomains::IsDeployed(World, Handle, Def->Id)) { Row.Note = XWText::Str(TEXT("PersonPanel.ConstructDomainDeployed")); }   // 构筑领域（4f-3）
		Row.bCanChoose = true;
		if (!P->SkillSlots[S].IsNone()) { Row.Remove = Checked(XWText::Str(TEXT("PersonPanel.Unslot")), SlotCommand(ECommandVerb::UnslotSkill, S)); }
	}
	Out.ChooserKind = ChooserKind;
	Out.ChooserSlot = ChooserSlot;
	if (ChooserKind == 1 && Out.GearRows.IsValidIndex(ChooserSlot) && Out.GearRows[ChooserSlot].bGift)   // 送礼（补完 C3b-1）：王能送给他的东西，效果高的在前
	{
		Out.ChooserTitle = XWText::Str(TEXT("PersonPanel.ChooseGift"));
		const FPersonHandle Ruler = World.GetRulerOf(XWYogStart::FindYogCivilization(World));
		TArray<FGiftOption> Options;
		XWTastes::GetGiftOptions(World, Ruler, Handle, Options);
		for (const FGiftOption& O : Options)
		{
			FString Name;
			if (!O.Luxury.IsNone()) { const FResourceDefinition* Res = XWResources::Find(O.Luxury); Name = Res ? Res->DisplayName : O.Luxury.ToString(); }
			else { Name = XWItems::Describe(World, O.Item); }
			const FString Tag = O.bFillsNeed ? XWText::Str(TEXT("PersonPanel.GiftFillsNeed")) : XWText::Str(*(FString(TEXT("Enum.ETasteTier.")) + GetTasteTierId(O.Tier)));
			FXWCommand C;
			C.Verb = ECommandVerb::Gift;
			C.Issuer = Ruler;
			C.Target = Handle;
			C.Id = O.Luxury;
			C.Item = O.Item;
			Out.ChooserOptions.Add(Checked(XWText::Fmt(TEXT("PersonPanel.GiftOption"), TEXT("Name"), FText::FromString(Name), TEXT("Tag"), FText::FromString(Tag), TEXT("Affection"), XWText::Signed(O.Affection, 1)), C));
		}
		if (Out.ChooserOptions.Num() == 0) { Out.ChooserTitle += XWText::Str(TEXT("PersonPanel.NoGift")); }
	}
	else if (ChooserKind == 1 && Out.GearRows.IsValidIndex(ChooserSlot))   // 换装备：首都库里这个槽能用的，同种同品级合成一行
	{
		Out.ChooserTitle = XWText::Fmt(TEXT("PersonPanel.ChooseGear"), TEXT("Slot"), FText::FromString(Out.GearRows[ChooserSlot].Slot));
		TArray<FItemHandle> Stored;
		XWItems::GetAvailableTo(World, Handle, Stored);   // 自己身上带的在前，再是首都国库（补完 C3b-0）
		TMap<FString, int32> Seen;
		TArray<int32> Counts;
		for (FItemHandle Item : Stored)
		{
			const FItemInstance* It = World.Items.Find(Item);
			const FEquipmentDef* Def = It ? XWEquipment::Find(It->DefId) : nullptr;
			if (!Def || (int32)Def->Slot != ChooserSlot) { continue; }
			const FString Key = FString::Printf(TEXT("%s|%d"), *It->DefId.ToString(), It->Tier);
			if (const int32* Row = Seen.Find(Key)) { ++Counts[*Row]; continue; }
			Seen.Add(Key, Out.ChooserOptions.Num());
			Counts.Add(1);
			Out.ChooserOptions.Add(Checked(XWItems::Describe(World, Item), SlotCommand(ECommandVerb::Equip, ChooserSlot, NAME_None, Item)));
		}
		for (int32 I = 0; I < Out.ChooserOptions.Num(); ++I)
		{
			if (Counts[I] > 1) { Out.ChooserOptions[I].Label += FString::Printf(TEXT(" ×%d"), Counts[I]); }
		}
		if (Out.ChooserOptions.Num() == 0) { Out.ChooserTitle += XWText::Str(TEXT("PersonPanel.NoGearForSlot")); }
	}
	else if (ChooserKind == 2 && Out.SkillRows.IsValidIndex(ChooserSlot) && Out.SkillRows[ChooserSlot].bCanChoose)   // 换术式：本国解开过的
	{
		Out.ChooserTitle = XWText::Fmt(TEXT("PersonPanel.ChooseSkill"), TEXT("Slot"), FText::FromString(Out.SkillRows[ChooserSlot].Slot));
		const FCivilization* Civ = World.GetEntities().FindCivilization(P->Civilization);
		for (const FNeutralSkillDef& Def : XWNeutralSkills::GetAll())
		{
			if (!Civ || !Def.IsConverted() || !XWSkillResearch::Knows(*Civ, Def.Id) || P->SkillSlots[ChooserSlot] == Def.Id) { continue; }
			Out.ChooserOptions.Add(Checked(XWText::Fmt(TEXT("PersonPanel.SkillGrade"), TEXT("Skill"), FText::FromString(Def.Name), TEXT("Grade"), FText::FromString(GetSkillGradeName(Def.Grade))), SlotCommand(ECommandVerb::SlotSkill, ChooserSlot, Def.Id)));
		}
		Out.ChooserOptions.StableSort([](const FXWPanelAction& A, const FXWPanelAction& B) { return A.bEnabled && !B.bEnabled; });   // 能装的在前
		if (Out.ChooserOptions.Num() == 0) { Out.ChooserTitle += XWText::Str(TEXT("PersonPanel.NoOtherSkill")); }
	}
	else { Out.ChooserKind = 0; Out.ChooserSlot = INDEX_NONE; }

	// --- 动作 ---
	auto AddCheck = [&World, &Out](const FString& Label, FXWCommand Command)
	{
		FXWPanelAction& A = Out.Actions.AddDefaulted_GetRef();
		A.Label = Label;
		A.bHasCommand = true;
		A.Command = MoveTemp(Command);
		const FCommandResult Check = XWCommand::Check(World, A.Command);
		A.bEnabled = Check.bOk;
		A.Reason = Check.bOk ? FString() : Check.Text;
	};
	auto MakeCommand = [Handle](ECommandVerb Verb, FName Id = NAME_None)
	{
		FXWCommand C;
		C.Verb = Verb;
		C.Issuer = Handle;
		C.Id = Id;
		return C;
	};
	{
		bool bShow = false;   // 晋升…（E-6b）：这一阶开放才出，不在有祭坛的城时灰着写原因
		const FString Why = XWPromotePanel::CanOpen(World, Handle, bShow);
		if (bShow)
		{
			FXWPanelAction& Promote = Out.Actions.AddDefaulted_GetRef();
			Promote.Label = XWText::Str(TEXT("PersonPanel.Promote"));
			Promote.bPromote = true;
			Promote.bEnabled = Why.IsEmpty();
			Promote.Reason = Why;
		}
	}
	// 传颂（第一版落地 L3a-3）：王花传颂点数传颂这个人（王自己 = 名分 +，别人 = 本国人对他尊敬 +）；点数不够灰着写原因
	{
		const FCivilizationHandle YogCiv = XWYogStart::FindYogCivilization(World);
		if (YogCiv.IsSet() && P->Civilization == YogCiv)
		{
			FXWCommand Acclaim;
			Acclaim.Verb = ECommandVerb::Acclaim;
			Acclaim.Issuer = World.GetRulerOf(YogCiv);
			Acclaim.Target = Handle;
			Acclaim.Source = ECommandSource::Player;
			AddCheck(XWText::Fmt(TEXT("PersonPanel.Acclaim"), TEXT("Cost"), XWText::Int(FMath::CeilToInt(XWParams::Get<FAuthorityParams>().AcclaimCost))), MoveTemp(Acclaim));
		}
	}
	if (Out.bInCity)   // 城里的人（E-6a）：地图上的按钮不出，只给「出城」（照城市面板的出城走，选格）
	{
		FXWPanelAction Leave = AddCheckResult(World, XWText::Str(TEXT("PersonPanel.LeaveCity")), MakeCommand(ECommandVerb::LeaveCity));
		Leave.bHasCommand = false;
		Leave.bLeaveCity = true;
		Out.Actions.Add(MoveTemp(Leave));
		return;
	}
	{
		FXWPanelAction& Move = Out.Actions.AddDefaulted_GetRef();
		Move.Label = XWText::Str(TEXT("PersonPanel.Move"));
		Move.Hint = XWText::Str(TEXT("PersonPanel.MoveHint"));
		Move.bAimMove = true;
		Move.bEnabled = P->IsOnMap() && P->IsStanding() && P->MovementLeft > 0.0f;
		Move.Reason = !P->IsOnMap() ? XWText::Str(TEXT("PersonPanel.NotOnMap")) : !P->IsStanding() ? XWText::Str(TEXT("PersonPanel.IsDowned")) : XWText::Str(TEXT("PersonPanel.NoMoveLeft"));
		FXWPanelAction& Attack = Out.Actions.AddDefaulted_GetRef();
		Attack.Label = XWText::Str(TEXT("PersonPanel.Attack"));
		Attack.Hint = XWText::Str(TEXT("PersonPanel.AttackHint"));
		Attack.bAimAttack = true;
		Attack.bEnabled = P->IsOnMap() && P->IsStanding() && P->AttacksLeft > 0;
		Attack.Reason = !P->IsOnMap() ? XWText::Str(TEXT("PersonPanel.NotOnMap")) : !P->IsStanding() ? XWText::Str(TEXT("PersonPanel.IsDowned")) : XWText::Str(TEXT("PersonPanel.NoAttackLeft"));
	}
	// 传教（E-6c1）：传着的只给「中止传教」；否则城周围一格的别国城每座一个「传教：城名…」（暂停着的那座写「继续传教」），点了先弹确认卡
	if (P->PreachCity.IsSet() && !P->bPreachPaused) { AddCheck(XWText::Str(TEXT("PersonPanel.StopPreach")), MakeCommand(ECommandVerb::StopPreach)); }
	else if (P->IsOnMap())
	{
		TArray<FCityHandle> Cities;
		World.GetCities().GetAllCities(Cities);
		for (FCityHandle C : Cities)
		{
			const FCity* City = World.GetCities().Find(C);
			if (!City || City->Civilization == P->Civilization || World.GetGrid().GetDistance(P->TileIndex, City->CenterTile) != 1) { continue; }
			FXWCommand Preach = MakeCommand(ECommandVerb::Preach);
			Preach.City = C;
			AddCheck(XWText::Fmt(P->bPreachPaused && P->PreachCity == C ? TEXT("PersonPanel.ResumePreachTo") : TEXT("PersonPanel.PreachTo"), TEXT("City"), FText::FromString(City->Name)), MoveTemp(Preach));
			Out.Actions.Last().bPreach = true;
		}
	}
	// 探索神迹（E-6c2，第一版落地 L5d 原闯关）：脚下或周围一格本国发现了的神迹每个一个「探索：神迹名…」，亮灰取他一个人去的检查；点了打开派队弹窗
	{
		TArray<FName> Landmarks;
		XWTrialPanel::ListNear(World, Handle, Landmarks);
		for (const FName& Id : Landmarks)
		{
			const FLandmarkDef* Def = XWLandmarks::Find(Id);
			AddCheck(XWText::Fmt(TEXT("PersonPanel.TrialAt"), TEXT("Landmark"), FText::FromString(Def ? Def->DisplayName : Id.ToString())), MakeCommand(ECommandVerb::ExploreSite, Id));
			Out.Actions.Last().bTrial = true;
		}
	}
	// A-7c：原地待着，看见敌人才回到待办（空格）；交战中换成「空过」，和空格同一套
	if (XWBattleState::FindZoneOf(World, Handle) != INDEX_NONE) { AddCheck(XWText::Str(TEXT("PersonPanel.Pass")), MakeCommand(ECommandVerb::Pass)); }
	else { AddCheck(XWText::Str(TEXT("PersonPanel.Standby")), MakeCommand(ECommandVerb::Standby)); }
	// 托管（A-7d）：托管中只给「取消托管」；否则每种能托管的工作一个按钮，做不了的灰着写原因
	if (World.PersonJobs.Contains(Handle)) { AddCheck(XWText::Str(TEXT("PersonPanel.CancelDelegate")), MakeCommand(ECommandVerb::Delegate)); }
	else
	{
		for (const EPersonJobKind Kind : { EPersonJobKind::Scout, EPersonJobKind::Explore, EPersonJobKind::Preach, EPersonJobKind::Trial, EPersonJobKind::Rescue })
		{
			AddCheck(XWText::Fmt(TEXT("PersonPanel.Delegate"), TEXT("Job"), FText::FromString(GetPersonJobKindName(Kind))), MakeCommand(ECommandVerb::Delegate, FName(GetPersonJobKindId(Kind))));
		}
	}
	AddCheck(XWText::Str(TEXT("PersonPanel.EnterCity")), MakeCommand(ECommandVerb::EnterCity));

	// 建改良：研究到了的才列；地形根本不对的不列（不然一排灰按钮），其余能建亮、不能建灰着写原因
	for (const FImprovementDef& Def : XWImprovements::GetAll())
	{
		const EImproveResult R = XWImprove::CanStart(Handle, Def.Id, World);
		if (R == EImproveResult::NotUnlocked || R == EImproveResult::UnknownImprovement || R == EImproveResult::WrongTerrain) { continue; }
		AddCheck(XWText::Fmt(TEXT("PersonPanel.Improve"), TEXT("Improvement"), FText::FromString(Def.DisplayName)), MakeCommand(ECommandVerb::Improve, Def.Id));
	}
	// 地块动作（砍伐、清沼泽、收获）：同上，没研究到、脚下没有对象的不列
	for (int32 I = 0; I < (int32)EUnitAction::Num; ++I)
	{
		const EUnitAction Action = (EUnitAction)I;
		const EUnitActionResult R = XWUnitAction::CanDo(Handle, Action, World);
		if (R == EUnitActionResult::NotUnlocked || R == EUnitActionResult::WrongTileHere) { continue; }
		AddCheck(GetUnitActionName(Action), MakeCommand(ECommandVerb::TileAction, FName(GetUnitActionId(Action))));
	}
}

FString XWPersonPanel::DescribePreach(const FXWWorld& World, FPersonHandle Person, FCityHandle CityHandle)
{
	const FPerson* P = World.GetEntities().FindPerson(Person);
	const FCity* City = World.GetCities().Find(CityHandle);
	if (!P || !City) { return FString(); }
	const FCivilization* Owner = World.GetEntities().FindCivilization(City->Civilization);
	const FPreachPreview V = XWMissionary::Preview(World, Person, CityHandle);
	const bool bResume = P->bPreachPaused && P->PreachCity == CityHandle;
	FString S = XWText::Fmt(TEXT("PersonPanel.PreachCard"),
		TEXT("Name"), FText::FromString(P->Name), TEXT("City"), FText::FromString(City->Name), TEXT("Owner"), FText::FromString(Owner ? Owner->Name : FString(TEXT("?"))), TEXT("Preach"), XWText::Num(V.Preach, 1), TEXT("Turns"), XWText::Int(XWMissionary::GetMissionTurns(World, Person)),
		TEXT("Resume"), FText::FromString(bResume ? XWText::Fmt(TEXT("PersonPanel.PreachResume"), TEXT("Turns"), XWText::Int(P->PreachTurns)) : FString()));
	S += V.Unbelievers == 0 ? XWText::Str(TEXT("PersonPanel.PreachAllBelieve"))
		: XWText::Fmt(TEXT("PersonPanel.PreachEstimate"), TEXT("Converted"), XWText::Int(V.Converted), TEXT("Unbelievers"), XWText::Int(V.Unbelievers));
	if (V.NextGap >= 0.0f) { S += XWText::Fmt(TEXT("PersonPanel.PreachNextGap"), TEXT("Gap"), XWText::Num(V.NextGap, 1)); }
	else if (V.Unbelievers > 0) { S += XWText::Str(TEXT("PersonPanel.SentenceEnd")); }
	S += (TEXT("\n") + XWText::Str(TEXT("PersonPanel.PreachInterrupt")));
	S += XWModifiers::Get(World, FModifierTarget::OfCiv(P->Civilization), TEXT("PreachKeepProgress")).bFlag ? XWText::Str(TEXT("PersonPanel.PreachKeep")) : XWText::Str(TEXT("PersonPanel.PreachReset"));
	return S;
}

FString XWPersonPanel::Describe(const FXWPersonPanelData& D)
{
	if (!D.bValid) { return TEXT("no person selected"); }
	FString S = FString::Printf(TEXT("%s%s | %s%s | %s\n  divinity %.0f wounded %.0f | movement %.1f / %.1f | attacks %d | range %d\n  %s\n  %s\n  %s"),
		*D.Name, D.bProtagonist ? TEXT(" (Key of the Gate)") : D.bAdamChild ? TEXT(" (Child of Adam)") : TEXT(""), *D.Rank, D.bElite ? TEXT(" | elite (acts on its own)") : TEXT(""), D.Status.IsEmpty() ? TEXT("—") : *D.Status,
		D.Health, D.Wounded, D.MoveLeft, D.MoveMax, D.AttacksLeft, D.Range, *D.Attributes, *D.Gear, *D.Skills);
	if (!D.Personality.IsEmpty()) { S += TEXT("\n  ") + D.Personality + TEXT(" | ") + D.PersonalityTip.Replace(TEXT("\n"), TEXT(" | ")); }   // 性格一行与悬停内容（0d）
	auto Rows = [&S](const TArray<FXWPanelSlotRow>& List)   // 装备、术式槽（E-6a）
	{
		for (const FXWPanelSlotRow& R : List)
		{
			S += FString::Printf(TEXT("\n  - %s: %s%s%s%s"), *R.Slot, *R.Content, R.Note.IsEmpty() ? TEXT("") : *(TEXT(" (") + R.Note + TEXT(")")),
				R.Remove.bHasCommand ? *FString::Printf(TEXT(" [%s %s]"), *R.Remove.Label, R.Remove.bEnabled ? TEXT("on") : *(TEXT("off: ") + R.Remove.Reason)) : TEXT(""),
				R.bCanChoose ? TEXT(" [swap]") : TEXT(""));
		}
	};
	Rows(D.GearRows);
	Rows(D.SkillRows);
	if (D.ChooserKind != 0)
	{
		S += TEXT("\n  ") + D.ChooserTitle;
		for (int32 I = 0; I < D.ChooserOptions.Num(); ++I)
		{
			const FXWPanelAction& A = D.ChooserOptions[I];
			S += FString::Printf(TEXT("\n    (%d) %s%s"), I, *A.Label, A.bEnabled ? TEXT(" | on") : *(TEXT(" | off: ") + A.Reason));
		}
	}
	for (const FXWPanelAction& A : D.Actions)
	{
		S += FString::Printf(TEXT("\n  [%s] %s%s"), A.bEnabled ? TEXT("on") : TEXT("off"), *A.Label, A.bEnabled ? TEXT("") : *(TEXT(": ") + A.Reason));
	}
	if (D.bHasRelations)   // 关系页（1f-1）
	{
		S += TEXT("\n  relations: ") + D.MoraleLine + TEXT(" | ") + D.MoodLine + TEXT("\n    ") + D.TasteLine + TEXT("\n    ") + D.NeedLine;
		for (const FString& L : D.StanceLines) { S += TEXT("\n    ") + L; }
		auto List = [&S](const TCHAR* Title, const TArray<FXWRelationRow>& Rows)
		{
			if (Rows.Num() == 0) { return; }
			S += FString::Printf(TEXT("\n    %s:"), Title);
			for (const FXWRelationRow& R : Rows)
			{
				S += TEXT("\n      ") + R.Line;
				for (const FString& W : R.Why) { S += TEXT("\n        - ") + W; }
			}
		};
		List(TEXT("cared"), D.Cared);
		List(TEXT("grudges"), D.Grudges);
		if (D.Others.Num() > 0) { S += FString::Printf(TEXT("\n    others: %d"), D.Others.Num()); }
	}
	if (D.bHasFamily)   // 家族页（2f）
	{
		S += TEXT("\n  family: ") + D.FamilyLine;
		for (const FXWFamilyGroup& G : D.FamilyGroups)
		{
			S += TEXT("\n    ") + G.Title + TEXT(":");
			if (G.Rows.Num() == 0) { S += TEXT(" ") + G.Empty; }
			for (const FXWFamilyRow& R : G.Rows) { S += TEXT("\n      ") + R.Line + (R.bCanSelect ? TEXT(" [select]") : TEXT("")); }
		}
	}
	return S;
}

// ---------------------------------------------------------------------------
// 界面
// ---------------------------------------------------------------------------

namespace
{
	/** 一根细条：底色淡金，前景按比例 */
	TSharedRef<SWidget> PersonPanelBar(TFunction<float()> Ratio, const FLinearColor& Color)
	{
		const FSlateBrush* White = FXWStyle::Get().GetBrush(FXWStyle::BrushWhite);
		return SNew(SBox)
			.HeightOverride(5.0f)
			[
				SNew(SOverlay)
				+ SOverlay::Slot()
				[
					SNew(SBorder).BorderImage(White).BorderBackgroundColor(XWColors::GoldFaint)
				]
				+ SOverlay::Slot()
				.HAlign(HAlign_Left)
				[
					SNew(SBox)
					.WidthOverride_Lambda([Ratio]() { return FOptionalSize(FMath::Clamp(Ratio(), 0.0f, 1.0f) * 328.0f); })
					[
						SNew(SBorder).BorderImage(White).BorderBackgroundColor(Color)
					]
				]
			];
	}

	TSharedRef<SWidget> PersonPanelLine(TFunction<FString()> Text, EXWFontSize Size, const FLinearColor& Color)
	{
		return SNew(STextBlock)
			.Text_Lambda([Text]() { return FText::FromString(Text()); })
			.Font(FXWStyle::Font(Size))
			.ColorAndOpacity(Color)
			.AutoWrapText(true);
	}
}

void SXWPersonPanel::Construct(const FArguments& InArgs)
{
	DataGetter = InArgs._DataGetter;
	OnAction = InArgs._OnAction;
	OnSlot = InArgs._OnSlot;
	OnSelectPerson = InArgs._OnSelectPerson;
	TFunction<const FXWPersonPanelData*()> Get = DataGetter;
	auto Field = [Get](TFunction<FString(const FXWPersonPanelData&)> F) { return [Get, F]() { const FXWPersonPanelData* D = Get ? Get() : nullptr; return D && D->bValid ? F(*D) : FString(); }; };
	auto MakeTab = [this](const FText& Label, int32 Index) -> TSharedRef<SWidget>
	{
		return SNew(SXWButton)
			.Kind(EXWButtonKind::ListItem)
			.FontSize(EXWFontSize::Caption)
			.Text(Label)
			.bSelected_Lambda([this, Index]() { return Tab == Index; })
			.OnClicked_Lambda([this, Index]() { Tab = Index; });
	};

	ChildSlot
	[
		SNew(SBox)
		.WidthOverride(360.0f)
		[
			SNew(SXWPanel)
			.Padding(FMargin(16.0f, 12.0f))
			[
				SNew(SVerticalBox)
				// 头部：名字 · 序列 · 精英
				+ SVerticalBox::Slot().AutoHeight()
				[
					SNew(SHorizontalBox)
					+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Bottom)
					[
						SNew(STextBlock)
						.Text_Lambda([F = Field([](const FXWPersonPanelData& D) { return D.Name; })]() { return FText::FromString(F()); })
						.Font(FXWStyle::Font(EXWFontSize::Title, true))
						.ColorAndOpacity(XWColors::GoldHi)
					]
					+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Bottom).Padding(10.0f, 0.0f, 0.0f, 3.0f)
					[
						PersonPanelLine(Field([](const FXWPersonPanelData& D) { return D.bProtagonist ? D.Rank + TEXT(" · ") + XWText::Str(TEXT("PersonPanel.KeyOfGate")) : D.bAdamChild ? D.Rank + TEXT(" · ") + XWText::Str(TEXT("PersonPanel.AdamChild")) : D.Rank; }), EXWFontSize::Caption, XWColors::PaperDim)
					]
					+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Bottom).Padding(10.0f, 0.0f, 0.0f, 3.0f)
					[
						PersonPanelLine(Field([](const FXWPersonPanelData& D) { return D.bElite ? XWText::Str(TEXT("PersonPanel.Elite")) : FString(); }), EXWFontSize::Caption, XWColors::CinnabarHi)
					]
				]
				// 页签：概况 · 关系 · 家族（重做落地 1f-1、2f；只有本国的人有关系页、家族页）
				+ SVerticalBox::Slot().AutoHeight().Padding(0.0f, 6.0f, 0.0f, 0.0f)
				[
					SNew(SBox)
					.Visibility_Lambda([Get]() { const FXWPersonPanelData* D = Get ? Get() : nullptr; return D && D->bHasRelations ? EVisibility::Visible : EVisibility::Collapsed; })
					[
						SNew(SHorizontalBox)
						+ SHorizontalBox::Slot().AutoWidth().Padding(0.0f, 0.0f, 4.0f, 0.0f) [ MakeTab(XWText::Get(TEXT("PersonPanel.TabOverview")), 0) ]
						+ SHorizontalBox::Slot().AutoWidth().Padding(0.0f, 0.0f, 4.0f, 0.0f) [ MakeTab(XWText::Get(TEXT("PersonPanel.TabRelations")), 1) ]
						+ SHorizontalBox::Slot().AutoWidth() [ MakeTab(XWText::Get(TEXT("PersonPanel.TabFamily")), 2) ]
					]
				]
				// 家族页（2f）
				+ SVerticalBox::Slot().AutoHeight().Padding(0.0f, 8.0f, 0.0f, 0.0f)
				[
					SNew(SBox)
					.Visibility_Lambda([this, Get]() { const FXWPersonPanelData* D = Get ? Get() : nullptr; return D && D->bHasFamily && Tab == 2 ? EVisibility::Visible : EVisibility::Collapsed; })
					.MaxDesiredHeight(560.0f)
					[
						SNew(SScrollBox)
						+ SScrollBox::Slot()
						[
							SAssignNew(FamilyBox, SVerticalBox)
						]
					]
				]
				// 关系页
				+ SVerticalBox::Slot().AutoHeight().Padding(0.0f, 8.0f, 0.0f, 0.0f)
				[
					SNew(SBox)
					.Visibility_Lambda([this, Get]() { const FXWPersonPanelData* D = Get ? Get() : nullptr; return D && D->bHasRelations && Tab == 1 ? EVisibility::Visible : EVisibility::Collapsed; })
					.MaxDesiredHeight(560.0f)
					[
						SNew(SScrollBox)
						+ SScrollBox::Slot()
						[
							SAssignNew(RelationBox, SVerticalBox)
						]
					]
				]
				// 概况页（原来的全部内容）
				+ SVerticalBox::Slot().AutoHeight()
				[
					SNew(SBox)
					.Visibility_Lambda([this, Get]() { const FXWPersonPanelData* D = Get ? Get() : nullptr; return D && D->bHasRelations && (Tab == 1 || Tab == 2) ? EVisibility::Collapsed : EVisibility::Visible; })
					[
					SNew(SVerticalBox)
				// 状态一行
				+ SVerticalBox::Slot().AutoHeight().Padding(0.0f, 2.0f, 0.0f, 0.0f)
				[
					SNew(SBox)
					.Visibility_Lambda([Get]() { const FXWPersonPanelData* D = Get ? Get() : nullptr; return D && !D->Status.IsEmpty() ? EVisibility::HitTestInvisible : EVisibility::Collapsed; })
					[
						PersonPanelLine(Field([](const FXWPersonPanelData& D) { return D.Status; }), EXWFontSize::Caption, XWColors::CinnabarHi)
					]
				]
				+ SVerticalBox::Slot().AutoHeight().Padding(0.0f, 8.0f)
				[
					XWMakeDivider()
				]
				// 神性（伤兵池另算）· 移动力 · 攻击
				+ SVerticalBox::Slot().AutoHeight()
				[
					PersonPanelLine(Field([](const FXWPersonPanelData& D) { return XWText::Fmt(TEXT("PersonPanel.Health"), TEXT("Divinity"), XWText::Num(D.Health), TEXT("Wounded"), XWText::Num(D.Wounded)); }), EXWFontSize::Caption, XWColors::Paper)
				]
				+ SVerticalBox::Slot().AutoHeight().Padding(0.0f, 2.0f, 0.0f, 6.0f)
				[
					PersonPanelBar([Get]() { const FXWPersonPanelData* D = Get ? Get() : nullptr; return D && D->Health + D->Wounded > 0.0f ? D->Health / (D->Health + D->Wounded) : 0.0f; }, XWColors::Cinnabar)
				]
				+ SVerticalBox::Slot().AutoHeight()
				[
					PersonPanelLine(Field([](const FXWPersonPanelData& D) { return XWText::Fmt(TEXT("PersonPanel.Movement"), TEXT("Left"), FText::FromString(FString::SanitizeFloat(D.MoveLeft, 0)), TEXT("Max"), FText::FromString(FString::SanitizeFloat(D.MoveMax, 0)), TEXT("Attacks"), XWText::Int(D.AttacksLeft), TEXT("Range"), XWText::Int(D.Range)); }), EXWFontSize::Caption, XWColors::Paper)
				]
				+ SVerticalBox::Slot().AutoHeight().Padding(0.0f, 2.0f, 0.0f, 6.0f)
				[
					PersonPanelBar([Get]() { const FXWPersonPanelData* D = Get ? Get() : nullptr; return D && D->MoveMax > 0.0f ? D->MoveLeft / D->MoveMax : 0.0f; }, XWColors::Gold)
				]
				// 属性；装备三槽、术式四槽（各带脱 / 卸、换…，E-6a）
				+ SVerticalBox::Slot().AutoHeight()
				[
					PersonPanelLine(Field([](const FXWPersonPanelData& D) { return D.Attributes; }), EXWFontSize::Caption, XWColors::Paper)
				]
				// 性格一行，悬停看功能栈、两句描述与八维（重做落地 0d）
				+ SVerticalBox::Slot().AutoHeight().Padding(0.0f, 2.0f, 0.0f, 0.0f)
				[
					SNew(SBox)
					.Visibility_Lambda([Get]() { const FXWPersonPanelData* D = Get ? Get() : nullptr; return D && !D->Personality.IsEmpty() ? EVisibility::Visible : EVisibility::Collapsed; })
					.ToolTipText_Lambda([F = Field([](const FXWPersonPanelData& D) { return D.PersonalityTip; })]() { return FText::FromString(F()); })
					[
						PersonPanelLine(Field([](const FXWPersonPanelData& D) { return D.Personality; }), EXWFontSize::Caption, XWColors::Gold)
					]
				]
				+ SVerticalBox::Slot().AutoHeight().Padding(0.0f, 4.0f, 0.0f, 0.0f)
				[
					SAssignNew(SlotBox, SVerticalBox)
				]
				+ SVerticalBox::Slot().AutoHeight().Padding(0.0f, 8.0f)
				[
					XWMakeDivider()
				]
				// 动作按钮
				+ SVerticalBox::Slot().AutoHeight()
				[
					SAssignNew(ActionBox, SWrapBox)
					.UseAllottedSize(true)
					.InnerSlotPadding(FVector2D(6.0f, 6.0f))
				]
					]
				]
			]
		]
	];
	RebuildActions();
	RebuildSlots();
	RebuildRelations();
	RebuildFamily();
}

void SXWPersonPanel::Tick(const FGeometry& AllottedGeometry, const double InCurrentTime, const float InDeltaTime)
{
	SCompoundWidget::Tick(AllottedGeometry, InCurrentTime, InDeltaTime);
	const FXWPersonPanelData* D = DataGetter ? DataGetter() : nullptr;
	const FString Signature = D && D->bValid ? D->ActionSignature() : FString();
	if (Signature != BuiltSignature) { RebuildActions(); }
	if ((D && D->bValid ? D->SlotSignature() : FString()) != BuiltSlotSignature) { RebuildSlots(); }
	const FPersonHandle Person = D && D->bValid ? D->Person : FPersonHandle();
	if (Person != BuiltRelationPerson) { Expanded.Reset(); bOthersOpen = false; }
	if (Person != BuiltRelationPerson || (D && D->bValid ? D->RelationSignature() : FString()) != BuiltRelationSignature) { RebuildRelations(); }
	if ((D && D->bValid ? D->FamilySignature() : FString()) != BuiltFamilySignature) { RebuildFamily(); }
}

void SXWPersonPanel::RebuildFamily()
{
	if (!FamilyBox.IsValid()) { return; }
	FamilyBox->ClearChildren();
	const FXWPersonPanelData* D = DataGetter ? DataGetter() : nullptr;
	BuiltFamilySignature = D && D->bValid ? D->FamilySignature() : FString();
	if (!D || !D->bValid || !D->bHasFamily) { return; }
	auto Line = [this](const FString& Text, const FLinearColor& Color, bool bBold, float Indent)
	{
		FamilyBox->AddSlot().AutoHeight().Padding(Indent, 1.0f, 0.0f, 1.0f)
		[
			SNew(STextBlock).Text(FText::FromString(Text)).Font(FXWStyle::Font(EXWFontSize::Caption, bBold)).ColorAndOpacity(Color).AutoWrapText(true)
		];
	};
	Line(D->FamilyLine, XWColors::GoldHi, true, 0.0f);
	for (const FXWFamilyGroup& G : D->FamilyGroups)
	{
		FamilyBox->AddSlot().AutoHeight().Padding(0.0f, 6.0f) [ XWMakeDivider() ];
		Line(G.Title, XWColors::Gold, true, 0.0f);
		if (G.Rows.Num() == 0) { Line(G.Empty, XWColors::PaperDim, false, 8.0f); }
		for (const FXWFamilyRow& R : G.Rows)
		{
			if (!R.bCanSelect) { Line(R.Line, XWColors::Paper, false, 8.0f); continue; }
			const FPersonHandle Who = R.Person;
			FamilyBox->AddSlot().AutoHeight().Padding(4.0f, 1.0f, 0.0f, 1.0f).HAlign(HAlign_Left)
			[
				SNew(SXWButton).Kind(EXWButtonKind::ListItem).FontSize(EXWFontSize::Caption).Text(FText::FromString(R.Line))
				.OnClicked_Lambda([this, Who]() { OnSelectPerson.ExecuteIfBound(Who); })
			];
		}
	}
}

void SXWPersonPanel::RebuildRelations()
{
	if (!RelationBox.IsValid()) { return; }
	RelationBox->ClearChildren();
	const FXWPersonPanelData* D = DataGetter ? DataGetter() : nullptr;
	BuiltRelationPerson = D && D->bValid ? D->Person : FPersonHandle();
	BuiltRelationSignature = D && D->bValid ? D->RelationSignature() : FString();
	if (!D || !D->bValid || !D->bHasRelations) { return; }
	auto Line = [this](const FString& Text, const FLinearColor& Color, bool bBold, float Indent)
	{
		RelationBox->AddSlot().AutoHeight().Padding(Indent, 1.0f, 0.0f, 1.0f)
		[
			SNew(STextBlock).Text(FText::FromString(Text)).Font(FXWStyle::Font(EXWFontSize::Caption, bBold)).ColorAndOpacity(Color).AutoWrapText(true)
		];
	};
	auto Gap = [this]() { RelationBox->AddSlot().AutoHeight().Padding(0.0f, 6.0f) [ XWMakeDivider() ]; };
	Line(D->MoraleLine, XWColors::GoldHi, true, 0.0f);
	Line(D->MoodLine, XWColors::Paper, false, 0.0f);
	Line(D->TasteLine, XWColors::Paper, false, 0.0f);
	Line(D->NeedLine, XWColors::Paper, false, 0.0f);
	Gap();
	Line(XWText::Str(TEXT("PersonPanel.RelStances")), XWColors::Gold, true, 0.0f);
	for (const FString& S : D->StanceLines) { Line(S, XWColors::Paper, false, 8.0f); }
	auto Rows = [&](const TCHAR* TitleKey, const TArray<FXWRelationRow>& List)
	{
		if (List.Num() == 0) { return; }
		Gap();
		Line(XWText::Str(TitleKey), XWColors::Gold, true, 0.0f);
		for (const FXWRelationRow& R : List)
		{
			const FPersonHandle Who = R.Person;
			const bool bOpen = Expanded.Contains(Who);
			RelationBox->AddSlot().AutoHeight().Padding(4.0f, 1.0f, 0.0f, 1.0f).HAlign(HAlign_Left)
			[
				SNew(SXWButton).Kind(EXWButtonKind::ListItem).FontSize(EXWFontSize::Caption).Text(FText::FromString(R.Line)).bSelected(bOpen)
				.OnClicked_Lambda([this, Who]() { if (Expanded.Contains(Who)) { Expanded.Remove(Who); } else { Expanded.Add(Who); } RebuildRelations(); })
			];
			if (bOpen) { for (const FString& W : R.Why) { Line(W, XWColors::PaperDim, false, 16.0f); } }
		}
	};
	Rows(TEXT("PersonPanel.RelCared"), D->Cared);
	Rows(TEXT("PersonPanel.RelGrudges"), D->Grudges);
	if (D->Cared.Num() + D->Grudges.Num() + D->Others.Num() == 0) { Gap(); Line(XWText::Str(TEXT("PersonPanel.RelNone")), XWColors::PaperDim, false, 0.0f); }
	if (D->Others.Num() > 0)
	{
		Gap();
		RelationBox->AddSlot().AutoHeight().HAlign(HAlign_Left)
		[
			SNew(SXWButton).Kind(EXWButtonKind::ListItem).FontSize(EXWFontSize::Caption).bSelected(bOthersOpen)
			.Text(FText::FromString(XWText::Fmt(TEXT("PersonPanel.RelOthers"), TEXT("Count"), XWText::Int(D->Others.Num()))))
			.OnClicked_Lambda([this]() { bOthersOpen = !bOthersOpen; RebuildRelations(); })
		];
		if (bOthersOpen) { for (const FXWRelationRow& R : D->Others) { Line(R.Line, XWColors::PaperDim, false, 8.0f); } }
	}
}

void SXWPersonPanel::RebuildSlots()
{
	if (!SlotBox.IsValid()) { return; }
	SlotBox->ClearChildren();
	const FXWPersonPanelData* D = DataGetter ? DataGetter() : nullptr;
	BuiltSlotSignature = D && D->bValid ? D->SlotSignature() : FString();
	if (!D || !D->bValid) { return; }
	auto Small = [this](const FText& Label, bool bEnabled, const FString& Why, bool bSelected, int32 Code, int32 Index) -> TSharedRef<SWidget>
	{
		return SNew(SXWButton).Kind(EXWButtonKind::ListItem).FontSize(EXWFontSize::Caption).Text(Label).IsEnabled(bEnabled).DisabledReason(FText::FromString(Why)).bSelected(bSelected)
			.OnClicked_Lambda([this, Code, Index]() { OnSlot.ExecuteIfBound(Code, Index); });
	};
	auto Rows = [&](const TArray<FXWPanelSlotRow>& List, int32 RemoveCode, int32 ChooseCode, int32 Kind)
	{
		for (int32 I = 0; I < List.Num(); ++I)
		{
			const FXWPanelSlotRow& R = List[I];
			TSharedRef<SHorizontalBox> Row = SNew(SHorizontalBox)
				+ SHorizontalBox::Slot().FillWidth(1.0f).VAlign(VAlign_Center)
				[
					SNew(STextBlock).Text(FText::FromString(XWText::Fmt(TEXT("PersonPanel.SlotRow"), TEXT("Slot"), FText::FromString(R.Slot), TEXT("Content"), FText::FromString(R.Content), TEXT("Note"), FText::FromString(R.Note.IsEmpty() ? FString() : XWText::Fmt(TEXT("PersonPanel.SlotNote"), TEXT("Note"), FText::FromString(R.Note))))))
					.Font(FXWStyle::Font(EXWFontSize::Caption)).ColorAndOpacity(R.Note.IsEmpty() ? XWColors::Paper : XWColors::PaperDim).AutoWrapText(true)
				];
			if (R.Remove.bHasCommand) { Row->AddSlot().AutoWidth().Padding(4.0f, 0.0f, 0.0f, 0.0f) [ Small(FText::FromString(R.Remove.Label), R.Remove.bEnabled, R.Remove.Reason, false, RemoveCode, I) ]; }
			if (R.bCanChoose) { Row->AddSlot().AutoWidth().Padding(4.0f, 0.0f, 0.0f, 0.0f) [ Small(XWText::Get(TEXT("PersonPanel.Choose")), true, FString(), D->ChooserKind == Kind && D->ChooserSlot == I, ChooseCode, I) ]; }
			SlotBox->AddSlot().AutoHeight().Padding(0.0f, 1.0f) [ Row ];
		}
	};
	Rows(D->GearRows, 0, 1, 1);
	Rows(D->SkillRows, 2, 3, 2);
	if (D->ChooserKind == 0) { return; }
	TSharedRef<SVerticalBox> List = SNew(SVerticalBox)
		+ SVerticalBox::Slot().AutoHeight()
		[
			SNew(STextBlock).Text(FText::FromString(D->ChooserTitle)).Font(FXWStyle::Font(EXWFontSize::Caption, true)).ColorAndOpacity(XWColors::Gold).AutoWrapText(true)
		];
	for (int32 I = 0; I < D->ChooserOptions.Num(); ++I)
	{
		const FXWPanelAction& A = D->ChooserOptions[I];
		List->AddSlot().AutoHeight().Padding(0.0f, 2.0f, 0.0f, 0.0f).HAlign(HAlign_Left) [ Small(FText::FromString(A.Label), A.bEnabled, A.Reason, false, 4, I) ];
		if (!A.bEnabled && !A.Reason.IsEmpty())
		{
			List->AddSlot().AutoHeight().Padding(10.0f, 0.0f, 0.0f, 0.0f)
			[
				SNew(STextBlock).Text(FText::FromString(A.Reason)).Font(FXWStyle::Font(EXWFontSize::Caption)).ColorAndOpacity(XWColors::PaperDim).AutoWrapText(true)
			];
		}
	}
	SlotBox->AddSlot().AutoHeight().Padding(0.0f, 4.0f, 0.0f, 0.0f)
	[
		SNew(SBorder).BorderImage(FXWStyle::Get().GetBrush(FXWStyle::BrushPanel)).Padding(FMargin(8.0f, 6.0f)) [ List ]
	];
}

void SXWPersonPanel::RebuildActions()
{
	if (!ActionBox.IsValid()) { return; }
	ActionBox->ClearChildren();
	const FXWPersonPanelData* D = DataGetter ? DataGetter() : nullptr;
	BuiltSignature = D && D->bValid ? D->ActionSignature() : FString();
	if (!D || !D->bValid) { return; }
	for (int32 I = 0; I < D->Actions.Num(); ++I)
	{
		const FXWPanelAction& A = D->Actions[I];
		ActionBox->AddSlot()
		[
			SNew(SXWButton)
			.Kind(EXWButtonKind::Secondary)
			.FontSize(EXWFontSize::Caption)
			.Text(FText::FromString(A.Label))
			.IsEnabled(A.bEnabled)
			.DisabledReason(FText::FromString(A.Reason))
			.OnClicked_Lambda([this, I]() { OnAction.ExecuteIfBound(I); })
		];
	}
}

