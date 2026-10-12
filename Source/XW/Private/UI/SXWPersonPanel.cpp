// Copyright Epic Games, Inc. All Rights Reserved.

#include "UI/SXWPersonPanel.h"

#include "UI/XWStyle.h"
#include "UI/XWWidgets.h"

#include "Entity/AttributeTypes.h"
#include "Entity/EntityRegistry.h"
#include "Entity/PersonTypes.h"
#include "Entity/SequenceTable.h"
#include "World/BattleZones.h"
#include "World/Combat.h"
#include "World/Creeds.h"
#include "World/EquipmentTypes.h"
#include "World/Equipping.h"
#include "World/ImprovementTypes.h"
#include "World/Improving.h"
#include "World/Items.h"
#include "World/Missionary.h"
#include "World/MoveOrders.h"
#include "World/NeutralSkillPool.h"
#include "World/ProtagonistAbilities.h"
#include "World/ProtagonistTruth.h"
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
#include "Widgets/SBoxPanel.h"
#include "Widgets/SOverlay.h"
#include "Widgets/Text/STextBlock.h"

#define LOCTEXT_NAMESPACE "XWPersonPanel"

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
	Out.Name = P->Name;
	Out.Rank = GetSequenceRankName(P->Rank);
	TSet<FPersonHandle> Elites;
	if (P->Civilization.IsSet()) { XWRules::GetElitesOfCivilization(World, P->Civilization, Elites); }
	Out.bElite = Elites.Contains(Handle);
	Out.bAdamChild = P->bAdamChild;
	Out.bProtagonist = P->bProtagonist;
	if (P->bProtagonist)   // 能力块（C-1a 骨架：主动的这一步都还没接上）
	{
		TArray<FString> Lines;
		for (const FProtagonistAbilityDef& A : XWProtagonist::GetAbilities())
		{
			TArray<FString> Cost;
			if (A.Cooldown > 0) { Cost.Add(FString::Printf(TEXT("冷却 %d"), A.Cooldown)); }
			if (A.Divinity > 0.0f) { Cost.Add(FString::Printf(TEXT("神性 %.0f"), A.Divinity)); }
			if (A.Clamor > 0.0f) { Cost.Add(FString::Printf(TEXT("响动 %.0f"), A.Clamor)); }
			FString State;
			if (!A.Step.IsEmpty()) { State = FString::Printf(TEXT("在 %s 做"), *A.Step); }
			else if (A.Kind == EAbilityKind::OnDeath) { State = FString::Printf(TEXT("已归来 %d 次，下次响动 +%.0f"), World.ProtagonistReturns, XWProtagonist::GetNextReturnClamor(World)); }
			else if (A.Kind != EAbilityKind::Active) { State = TEXT("常驻"); }
			else if (const int32 Left = XWProtagonist::GetCooldownLeft(World, A.Id)) { State = FString::Printf(TEXT("还要冷却 %d 回合"), Left); }
			else { State = TEXT("能用"); }
			Lines.Add(FString::Printf(TEXT("%s · %s%s · %s"), *A.GetFullName(), GetAbilityKindName(A.Kind), Cost.Num() > 0 ? *(TEXT(" · ") + FString::Join(Cost, TEXT("、"))) : TEXT(""), *State));
		}
		Out.Abilities = FString::Join(Lines, TEXT("\n"));
		for (const FProtagonistAbilityDef& A : XWProtagonist::GetAbilities())   // 接上了的主动能力做成按钮（C-1d）
		{
			if (A.Kind != EAbilityKind::Active || !A.Step.IsEmpty()) { continue; }
			const FString Why = XWProtagonist::GetNotReadyReason(World, A.Id);
			if (A.Id == TEXT("Ability.Truth"))   // 有问必答：一问一个按钮（C-1e）
			{
				for (const FTruthQuestionDef& Q : XWTruth::GetQuestions())
				{
					FXWPanelAction& Act = Out.Actions.AddDefaulted_GetRef();
					Act.Label = FString::Printf(TEXT("有问必答：%s"), *Q.Question);
					Act.Ability = A.Id;
					Act.Question = Q.Id;
					Act.Reason = Why;
					Act.bEnabled = Why.IsEmpty();
				}
				continue;
			}
			FXWPanelAction& Act = Out.Actions.AddDefaulted_GetRef();
			Act.Label = A.GetFullName();
			Act.Ability = A.Id;
			Act.Reason = Why;
			Act.bEnabled = Why.IsEmpty();
		}
	}

	// 状态：倒下 › 交战中 › 前往
	const int32 Turn = World.GetCurrentTurn();
	if (P->IsIncapacitated() && P->DownedTurn != INDEX_NONE)
	{
		Out.Status = FString::Printf(TEXT("倒下 · 还剩 %d 回合"), FMath::Max(0, World.CombatParams.DownedDeathTurns - (Turn - P->DownedTurn)));
	}
	else if (P->IsIncapacitated()) { Out.Status = TEXT("倒下"); }
	else if (P->IsOnMap() && (XWBattle::FindZoneOf(World, Handle) != INDEX_NONE
		|| (P->LastEngagedTurn != INDEX_NONE && Turn - P->LastEngagedTurn < World.CombatParams.DisengageTurns)))
	{
		Out.Status = TEXT("交战中");
	}
	else if (const FCity* Target = P->PreachCity.IsSet() ? World.GetCities().Find(P->PreachCity) : nullptr)   // 传教（E-6c1）
	{
		Out.Status = FString::Printf(TEXT("传教%s：对「%s」 已 %d / %d 回合%s"), P->bPreachPaused ? TEXT("暂停") : TEXT("中"), *Target->Name,
			P->PreachTurns, XWMissionary::GetMissionTurns(World, Handle), P->bPreachPaused ? TEXT(" · 站回城边点「继续传教」") : TEXT(""));
	}
	else if (P->MoveGoal != INDEX_NONE)
	{
		const FMovePlan Plan = XWMoveOrders::Plan(World, Handle, P->MoveGoal);
		Out.Status = Plan.bOk ? FString::Printf(TEXT("前往第 %d 格 · 还要 %d 回合"), P->MoveGoal, Plan.Turns) : FString::Printf(TEXT("前往第 %d 格 · %s"), P->MoveGoal, *Plan.WhyNot);
	}
	else if (const FPersonJob* Job = World.PersonJobs.Find(Handle)) { Out.Status = FString::Printf(TEXT("托管中：%s"), GetPersonJobKindName(Job->Kind)); }   // A-7d
	else if (P->bStandby) { Out.Status = TEXT("待命中 · 看见敌人才叫你"); }   // A-7c
	const FCityHandle InCity = P->IsOnMap() ? FCityHandle() : World.GetCities().GetCityOf(Handle);
	if (const FCity* City = World.GetCities().Find(InCity))   // 城里的人（E-6a）
	{
		Out.bInCity = true;
		FString Doing = TEXT("闲着");
		if (const int32* Work = City->WorkAssignments.Find(Handle)) { const FHexOffset O = World.GetGrid().ToOffset(*Work); Doing = FString::Printf(TEXT("耕 [%d, %d]"), O.Col, O.Row); }
		else if (World.GetDistricts().GetSpecialistDistrict(Handle).IsSet()) { Doing = TEXT("当专家"); }
		Out.Status = FString::Printf(TEXT("在「%s」里 · %s"), *City->Name, *Doing);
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
	for (int32 S = 0; S < FPerson::EquipSlotCount; ++S)
	{
		Out.Gear += FString::Printf(TEXT("%s%s %s"), Out.Gear.IsEmpty() ? TEXT("") : TEXT(" · "), GetEquipSlotName((EEquipSlot)S),
			P->EquipSlots[S].IsSet() ? *XWItems::Describe(World, P->EquipSlots[S]) : TEXT("空"));
	}
	for (int32 S = 0; S < FPerson::SkillSlotCount; ++S)
	{
		const FNeutralSkillDef* Def = XWNeutralSkills::FindAny(P->SkillSlots[S]);
		Out.Skills += FString::Printf(TEXT("%s槽 %d %s"), Out.Skills.IsEmpty() ? TEXT("") : TEXT(" · "), S + 1,
			Def ? *Def->Name : (P->SkillSlots[S].IsNone() ? TEXT("空") : *P->SkillSlots[S].ToString()));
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
		Row.Content = P->EquipSlots[S].IsSet() ? XWItems::Describe(World, P->EquipSlots[S]) : FString(TEXT("空"));
		if (P->EquipSlots[S].IsSet()) { Row.Remove = Checked(TEXT("脱"), SlotCommand(ECommandVerb::Unequip, S)); }
		Row.bCanChoose = true;
	}
	for (int32 S = 0; S < FPerson::SkillSlotCount; ++S)
	{
		FXWPanelSlotRow& Row = Out.SkillRows.AddDefaulted_GetRef();
		Row.Slot = FString::Printf(TEXT("槽 %d"), S + 1);
		const FNeutralSkillDef* Def = XWNeutralSkills::FindAny(P->SkillSlots[S]);
		Row.Content = Def ? FString::Printf(TEXT("%s（%s）"), *Def->Name, GetSkillGradeName(Def->Grade)) : (P->SkillSlots[S].IsNone() ? FString(TEXT("空")) : P->SkillSlots[S].ToString());
		const ESkillSlotResult Open = XWSkillSlots::CanEquip(World, Handle, S, NAME_None);   // 槽开没开、是不是神赐术式，在查术式之前就判定
		if (Open == ESkillSlotResult::SlotClosed) { Row.Note = TEXT("还没开放"); continue; }
		if (Open == ESkillSlotResult::NotMortal) { Row.Note = TEXT("神赐术式，不能换"); continue; }
		Row.bCanChoose = true;
		if (!P->SkillSlots[S].IsNone()) { Row.Remove = Checked(TEXT("卸"), SlotCommand(ECommandVerb::UnslotSkill, S)); }
	}
	Out.ChooserKind = ChooserKind;
	Out.ChooserSlot = ChooserSlot;
	if (ChooserKind == 1 && Out.GearRows.IsValidIndex(ChooserSlot))   // 换装备：首都库里这个槽能用的，同种同品级合成一行
	{
		Out.ChooserTitle = FString::Printf(TEXT("换%s：首都库里的装备"), *Out.GearRows[ChooserSlot].Slot);
		TArray<FItemHandle> Stored;
		XWItems::GetStoredIn(World, World.GetCities().GetCapitalOf(P->Civilization), Stored);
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
		if (Out.ChooserOptions.Num() == 0) { Out.ChooserTitle += TEXT("（没有这个槽能用的）"); }
	}
	else if (ChooserKind == 2 && Out.SkillRows.IsValidIndex(ChooserSlot) && Out.SkillRows[ChooserSlot].bCanChoose)   // 换术式：本国解开过的
	{
		Out.ChooserTitle = FString::Printf(TEXT("装进%s：本国解开过的术式"), *Out.SkillRows[ChooserSlot].Slot);
		const FCivilization* Civ = World.GetEntities().FindCivilization(P->Civilization);
		for (const FNeutralSkillDef& Def : XWNeutralSkills::GetAll())
		{
			if (!Civ || !Def.IsConverted() || !XWSkillResearch::Knows(*Civ, Def.Id) || P->SkillSlots[ChooserSlot] == Def.Id) { continue; }
			Out.ChooserOptions.Add(Checked(FString::Printf(TEXT("%s（%s）"), *Def.Name, GetSkillGradeName(Def.Grade)), SlotCommand(ECommandVerb::SlotSkill, ChooserSlot, Def.Id)));
		}
		Out.ChooserOptions.StableSort([](const FXWPanelAction& A, const FXWPanelAction& B) { return A.bEnabled && !B.bEnabled; });   // 能装的在前
		if (Out.ChooserOptions.Num() == 0) { Out.ChooserTitle += TEXT("（还没有别的能装）"); }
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
			Promote.Label = TEXT("晋升…");
			Promote.bPromote = true;
			Promote.bEnabled = Why.IsEmpty();
			Promote.Reason = Why;
		}
	}
	if (Out.bInCity)   // 城里的人（E-6a）：地图上的按钮不出，只给「出城」（照城市面板的出城走，选格）
	{
		FXWPanelAction Leave = AddCheckResult(World, TEXT("出城"), MakeCommand(ECommandVerb::LeaveCity));
		Leave.bHasCommand = false;
		Leave.bLeaveCity = true;
		Out.Actions.Add(MoveTemp(Leave));
		return;
	}
	{
		FXWPanelAction& Move = Out.Actions.AddDefaulted_GetRef();
		Move.Label = TEXT("移动");
		Move.Hint = TEXT("右键点一格：走过去，一回合到不了就记成目的地");
		Move.bEnabled = P->IsOnMap() && P->IsStanding() && P->MovementLeft > 0.0f;
		Move.Reason = !P->IsOnMap() ? TEXT("不在地图上") : !P->IsStanding() ? TEXT("倒下了") : TEXT("这回合移动力用完了");
		FXWPanelAction& Attack = Out.Actions.AddDefaulted_GetRef();
		Attack.Label = TEXT("攻击");
		Attack.Hint = TEXT("右键点朱砂范围里的敌人或敌城");
		Attack.bEnabled = P->IsOnMap() && P->IsStanding() && P->AttacksLeft > 0;
		Attack.Reason = !P->IsOnMap() ? TEXT("不在地图上") : !P->IsStanding() ? TEXT("倒下了") : TEXT("这回合攻击次数用完了");
	}
	// 传教（E-6c1）：传着的只给「中止传教」；否则城周围一格的别国城每座一个「传教：城名…」（暂停着的那座写「继续传教」），点了先弹确认卡
	if (P->PreachCity.IsSet() && !P->bPreachPaused) { AddCheck(TEXT("中止传教"), MakeCommand(ECommandVerb::StopPreach)); }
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
			AddCheck(FString::Printf(TEXT("%s：%s…"), P->bPreachPaused && P->PreachCity == C ? TEXT("继续传教") : TEXT("传教"), *City->Name), MoveTemp(Preach));
			Out.Actions.Last().bPreach = true;
		}
	}
	// 闯关（E-6c2）：脚下或周围一格的神迹每个一个「闯关：神迹名…」，亮灰取他一个人闯的检查（已通关、被别国拿走、这回合行动过……灰着写原因）；点了打开闯关弹窗
	{
		TArray<FName> Landmarks;
		XWTrialPanel::ListNear(World, Handle, Landmarks);
		for (const FName& Id : Landmarks)
		{
			const FLandmarkDef* Def = XWLandmarks::Find(Id);
			AddCheck(FString::Printf(TEXT("闯关：%s…"), Def ? *Def->DisplayName : *Id.ToString()), MakeCommand(ECommandVerb::Trial, Id));
			Out.Actions.Last().bTrial = true;
		}
	}
	AddCheck(TEXT("待命"), MakeCommand(ECommandVerb::Standby));   // A-7c：原地待着，看见敌人才回到待办（空格）
	// 托管（A-7d）：托管中只给「取消托管」；否则每种能托管的工作一个按钮，做不了的灰着写原因
	if (World.PersonJobs.Contains(Handle)) { AddCheck(TEXT("取消托管"), MakeCommand(ECommandVerb::Delegate)); }
	else
	{
		for (const EPersonJobKind Kind : { EPersonJobKind::Scout, EPersonJobKind::Explore, EPersonJobKind::Preach, EPersonJobKind::Trial, EPersonJobKind::Rescue })
		{
			AddCheck(FString::Printf(TEXT("托管：%s"), GetPersonJobKindName(Kind)), MakeCommand(ECommandVerb::Delegate, FName(GetPersonJobKindName(Kind))));
		}
	}
	AddCheck(TEXT("进城"), MakeCommand(ECommandVerb::EnterCity));

	// 建改良：研究到了的才列；地形根本不对的不列（不然一排灰按钮），其余能建亮、不能建灰着写原因
	for (const FImprovementDef& Def : XWImprovements::GetAll())
	{
		const EImproveResult R = XWImprove::CanStart(Handle, Def.Id, World);
		if (R == EImproveResult::NotUnlocked || R == EImproveResult::UnknownImprovement || R == EImproveResult::WrongTerrain) { continue; }
		AddCheck(TEXT("建") + Def.DisplayName, MakeCommand(ECommandVerb::Improve, Def.Id));
	}
	// 地块动作（砍伐、清沼泽、收获）：同上，没研究到、脚下没有对象的不列
	for (int32 I = 0; I < (int32)EUnitAction::Num; ++I)
	{
		const EUnitAction Action = (EUnitAction)I;
		const EUnitActionResult R = XWUnitAction::CanDo(Handle, Action, World);
		if (R == EUnitActionResult::NotUnlocked || R == EUnitActionResult::WrongTileHere) { continue; }
		AddCheck(GetUnitActionName(Action), MakeCommand(ECommandVerb::TileAction, FName(GetUnitActionName(Action))));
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
	FString S = FString::Printf(TEXT("「%s」对「%s」（%s）传教。\n布道 %.1f · 要 %d 回合%s，到期按那时的布道判定。\n"),
		*P->Name, *City->Name, Owner ? *Owner->Name : TEXT("?"), V.Preach, XWMissionary::GetMissionTurns(World, Person),
		bResume ? *FString::Printf(TEXT("（已传 %d 回合，接着算）"), P->PreachTurns) : TEXT(""));
	S += V.Unbelievers == 0 ? FString(TEXT("城里的人都已信你的神，转不了人。"))
		: FString::Printf(TEXT("预计转 %d 人（城里不信的共 %d 人）"), V.Converted, V.Unbelievers);
	if (V.NextGap >= 0.0f) { S += FString::Printf(TEXT("；再多转一个，布道还差 %.1f。"), V.NextGap); }
	else if (V.Unbelievers > 0) { S += TEXT("。"); }
	S += TEXT("\n开始后这一回合的行动用完。离开城边、倒下、进入战斗都会打断");
	S += XWCreeds::GetEffect(World, P->Civilization, TEXT("PreachKeepProgress")) > 0.0f ? TEXT("（进度保留，站回城边再继续）。") : TEXT("（进度清零）。");
	return S;
}

FString XWPersonPanel::Describe(const FXWPersonPanelData& D)
{
	if (!D.bValid) { return TEXT("没有选中的人"); }
	FString S = FString::Printf(TEXT("%s%s｜%s%s｜%s\n  神性 %.0f 伤兵 %.0f｜移动力 %.1f / %.1f｜攻击 %d 次｜射程 %d\n  %s\n  %s\n  %s"),
		*D.Name, D.bProtagonist ? TEXT("（门之钥）") : D.bAdamChild ? TEXT("（亚当之子）") : TEXT(""), *D.Rank, D.bElite ? TEXT("｜精英（自己行动）") : TEXT(""), D.Status.IsEmpty() ? TEXT("—") : *D.Status,
		D.Health, D.Wounded, D.MoveLeft, D.MoveMax, D.AttacksLeft, D.Range, *D.Attributes, *D.Gear, *D.Skills);
	auto Rows = [&S](const TArray<FXWPanelSlotRow>& List)   // 装备、术式槽（E-6a）
	{
		for (const FXWPanelSlotRow& R : List)
		{
			S += FString::Printf(TEXT("\n  · %s：%s%s%s%s"), *R.Slot, *R.Content, R.Note.IsEmpty() ? TEXT("") : *(TEXT("（") + R.Note + TEXT("）")),
				R.Remove.bHasCommand ? *FString::Printf(TEXT(" [%s %s]"), *R.Remove.Label, R.Remove.bEnabled ? TEXT("亮") : *(TEXT("灰：") + R.Remove.Reason)) : TEXT(""),
				R.bCanChoose ? TEXT(" [换…]") : TEXT(""));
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
			S += FString::Printf(TEXT("\n    (%d) %s%s"), I, *A.Label, A.bEnabled ? TEXT(" ｜能选") : *(TEXT(" ｜灰：") + A.Reason));
		}
	}
	for (const FXWPanelAction& A : D.Actions)
	{
		S += FString::Printf(TEXT("\n  [%s] %s%s"), A.bEnabled ? TEXT("亮") : TEXT("灰"), *A.Label, A.bEnabled ? TEXT("") : *(TEXT("：") + A.Reason));
	}
	if (!D.Abilities.IsEmpty()) { S += TEXT("\n  能力：\n    ") + D.Abilities.Replace(TEXT("\n"), TEXT("\n    ")); }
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
	TFunction<const FXWPersonPanelData*()> Get = DataGetter;
	auto Field = [Get](TFunction<FString(const FXWPersonPanelData&)> F) { return [Get, F]() { const FXWPersonPanelData* D = Get ? Get() : nullptr; return D && D->bValid ? F(*D) : FString(); }; };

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
						PersonPanelLine(Field([](const FXWPersonPanelData& D) { return D.bProtagonist ? D.Rank + TEXT(" · 门之钥") : D.bAdamChild ? D.Rank + TEXT(" · 亚当之子") : D.Rank; }), EXWFontSize::Caption, XWColors::PaperDim)
					]
					+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Bottom).Padding(10.0f, 0.0f, 0.0f, 3.0f)
					[
						PersonPanelLine(Field([](const FXWPersonPanelData& D) { return D.bElite ? FString(TEXT("精英（自己行动）")) : FString(); }), EXWFontSize::Caption, XWColors::CinnabarHi)
					]
				]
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
					PersonPanelLine(Field([](const FXWPersonPanelData& D) { return FString::Printf(TEXT("神性 %.0f · 伤兵池 %.0f"), D.Health, D.Wounded); }), EXWFontSize::Caption, XWColors::Paper)
				]
				+ SVerticalBox::Slot().AutoHeight().Padding(0.0f, 2.0f, 0.0f, 6.0f)
				[
					PersonPanelBar([Get]() { const FXWPersonPanelData* D = Get ? Get() : nullptr; return D && D->Health + D->Wounded > 0.0f ? D->Health / (D->Health + D->Wounded) : 0.0f; }, XWColors::Cinnabar)
				]
				+ SVerticalBox::Slot().AutoHeight()
				[
					PersonPanelLine(Field([](const FXWPersonPanelData& D) { return FString::Printf(TEXT("移动力 %s / %s · 攻击 %d 次 · 射程 %d"), *FString::SanitizeFloat(D.MoveLeft, 0), *FString::SanitizeFloat(D.MoveMax, 0), D.AttacksLeft, D.Range); }), EXWFontSize::Caption, XWColors::Paper)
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
				+ SVerticalBox::Slot().AutoHeight().Padding(0.0f, 4.0f, 0.0f, 0.0f)
				[
					SAssignNew(SlotBox, SVerticalBox)
				]
				// 能力（主角 · 门之钥，C-1a）
				+ SVerticalBox::Slot().AutoHeight().Padding(0.0f, 6.0f, 0.0f, 0.0f)
				[
					SNew(SBox)
					.Visibility_Lambda([Get]() { const FXWPersonPanelData* D = Get ? Get() : nullptr; return D && !D->Abilities.IsEmpty() ? EVisibility::HitTestInvisible : EVisibility::Collapsed; })
					[
						PersonPanelLine(Field([](const FXWPersonPanelData& D) { return TEXT("能力\n") + D.Abilities; }), EXWFontSize::Caption, XWColors::Gold)
					]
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
	];
	RebuildActions();
	RebuildSlots();
}

void SXWPersonPanel::Tick(const FGeometry& AllottedGeometry, const double InCurrentTime, const float InDeltaTime)
{
	SCompoundWidget::Tick(AllottedGeometry, InCurrentTime, InDeltaTime);
	const FXWPersonPanelData* D = DataGetter ? DataGetter() : nullptr;
	const FString Signature = D && D->bValid ? D->ActionSignature() : FString();
	if (Signature != BuiltSignature) { RebuildActions(); }
	if ((D && D->bValid ? D->SlotSignature() : FString()) != BuiltSlotSignature) { RebuildSlots(); }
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
					SNew(STextBlock).Text(FText::FromString(FString::Printf(TEXT("%s：%s%s"), *R.Slot, *R.Content, R.Note.IsEmpty() ? TEXT("") : *(TEXT("（") + R.Note + TEXT("）")))))
					.Font(FXWStyle::Font(EXWFontSize::Caption)).ColorAndOpacity(R.Note.IsEmpty() ? XWColors::Paper : XWColors::PaperDim).AutoWrapText(true)
				];
			if (R.Remove.bHasCommand) { Row->AddSlot().AutoWidth().Padding(4.0f, 0.0f, 0.0f, 0.0f) [ Small(FText::FromString(R.Remove.Label), R.Remove.bEnabled, R.Remove.Reason, false, RemoveCode, I) ]; }
			if (R.bCanChoose) { Row->AddSlot().AutoWidth().Padding(4.0f, 0.0f, 0.0f, 0.0f) [ Small(LOCTEXT("Choose", "换…"), true, FString(), D->ChooserKind == Kind && D->ChooserSlot == I, ChooseCode, I) ]; }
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

#undef LOCTEXT_NAMESPACE
