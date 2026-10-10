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
#include "World/EquipmentTypes.h"
#include "World/Equipping.h"
#include "World/ImprovementTypes.h"
#include "World/Improving.h"
#include "World/Items.h"
#include "World/MoveOrders.h"
#include "World/NeutralSkillPool.h"
#include "World/ProtagonistAbilities.h"
#include "World/ProtagonistTruth.h"
#include "World/Rules.h"
#include "World/UnitActions.h"
#include "World/XWWorld.h"

#include "Widgets/Layout/SBorder.h"
#include "Widgets/Layout/SBox.h"
#include "Widgets/Layout/SWrapBox.h"
#include "Widgets/SBoxPanel.h"
#include "Widgets/SOverlay.h"
#include "Widgets/Text/STextBlock.h"

#define LOCTEXT_NAMESPACE "XWPersonPanel"

FString FXWPersonPanelData::ActionSignature() const
{
	FString S = Person.ToString();
	for (const FXWPanelAction& A : Actions) { S += FString::Printf(TEXT("|%s:%d:%s"), *A.Label, A.bEnabled ? 1 : 0, *A.Reason); }
	return S;
}

// ---------------------------------------------------------------------------
// 现算面板
// ---------------------------------------------------------------------------

void XWPersonPanel::Build(const FXWWorld& World, FPersonHandle Handle, FXWPersonPanelData& Out)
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
	else if (P->MoveGoal != INDEX_NONE)
	{
		const FMovePlan Plan = XWMoveOrders::Plan(World, Handle, P->MoveGoal);
		Out.Status = Plan.bOk ? FString::Printf(TEXT("前往第 %d 格 · 还要 %d 回合"), P->MoveGoal, Plan.Turns) : FString::Printf(TEXT("前往第 %d 格 · %s"), P->MoveGoal, *Plan.WhyNot);
	}
	else if (const FPersonJob* Job = World.PersonJobs.Find(Handle)) { Out.Status = FString::Printf(TEXT("托管中：%s"), GetPersonJobKindName(Job->Kind)); }   // A-7d
	else if (P->bStandby) { Out.Status = TEXT("待命中 · 看见敌人才叫你"); }   // A-7c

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

FString XWPersonPanel::Describe(const FXWPersonPanelData& D)
{
	if (!D.bValid) { return TEXT("没有选中的人"); }
	FString S = FString::Printf(TEXT("%s%s｜%s%s｜%s\n  神性 %.0f 伤兵 %.0f｜移动力 %.1f / %.1f｜攻击 %d 次｜射程 %d\n  %s\n  %s\n  %s"),
		*D.Name, D.bProtagonist ? TEXT("（门之钥）") : D.bAdamChild ? TEXT("（亚当之子）") : TEXT(""), *D.Rank, D.bElite ? TEXT("｜精英（自己行动）") : TEXT(""), D.Status.IsEmpty() ? TEXT("—") : *D.Status,
		D.Health, D.Wounded, D.MoveLeft, D.MoveMax, D.AttacksLeft, D.Range, *D.Attributes, *D.Gear, *D.Skills);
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
				// 属性、装备、术式
				+ SVerticalBox::Slot().AutoHeight()
				[
					PersonPanelLine(Field([](const FXWPersonPanelData& D) { return D.Attributes; }), EXWFontSize::Caption, XWColors::Paper)
				]
				+ SVerticalBox::Slot().AutoHeight().Padding(0.0f, 2.0f, 0.0f, 0.0f)
				[
					PersonPanelLine(Field([](const FXWPersonPanelData& D) { return D.Gear; }), EXWFontSize::Caption, XWColors::PaperDim)
				]
				+ SVerticalBox::Slot().AutoHeight().Padding(0.0f, 2.0f, 0.0f, 0.0f)
				[
					PersonPanelLine(Field([](const FXWPersonPanelData& D) { return D.Skills; }), EXWFontSize::Caption, XWColors::PaperDim)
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
}

void SXWPersonPanel::Tick(const FGeometry& AllottedGeometry, const double InCurrentTime, const float InDeltaTime)
{
	SCompoundWidget::Tick(AllottedGeometry, InCurrentTime, InDeltaTime);
	const FXWPersonPanelData* D = DataGetter ? DataGetter() : nullptr;
	const FString Signature = D && D->bValid ? D->ActionSignature() : FString();
	if (Signature != BuiltSignature) { RebuildActions(); }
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
