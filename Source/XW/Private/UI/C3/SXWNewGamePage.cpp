// Copyright Epic Games, Inc. All Rights Reserved.

#include "UI/C3/SXWNewGamePage.h"

#include "UI/C3/SXWLayerHost.h"
#include "UI/C3/XWC3Shell.h"
#include "UI/C3/XWC3Widgets.h"
#include "UI/C3/XWTheme.h"
#include "UI/XWWebWizard.h"

#include "Core/XWText.h"
#include "Dom/JsonObject.h"
#include "Framework/Application/SlateApplication.h"
#include "MapGen/MapGenParamTable.h"
#include "MapGen/MapGenTypes.h"
#include "Styling/CoreStyle.h"
#include "Widgets/Images/SImage.h"
#include "Widgets/Input/SButton.h"
#include "Widgets/Input/SEditableTextBox.h"
#include "Widgets/Input/SSlider.h"
#include "Widgets/Layout/SBorder.h"
#include "Widgets/Layout/SBox.h"
#include "Widgets/Layout/SScrollBox.h"
#include "Widgets/Layout/SWrapBox.h"
#include "Widgets/SBoxPanel.h"
#include "Widgets/SOverlay.h"
#include "Widgets/Text/STextBlock.h"

namespace XWC3NewGameImpl
{
	using namespace XWTheme;
	using namespace XWC3;

	FText T(const TCHAR* Key) { return XWText::Get(Key); }
	const FSlateBrush* White() { return FCoreStyle::Get().GetBrush("WhiteBrush"); }

	/** 分段选择（同第 23 步的样子） */
	TSharedRef<SWidget> Segs(const TArray<TPair<FString, FText>>& Options, TFunction<FString()> Get, TFunction<void(const FString&)> Set)
	{
		TSharedRef<SWrapBox> Row = SNew(SWrapBox).UseAllottedSize(true).InnerSlotPadding(FVector2D(4.f, 4.f));
		for (const TPair<FString, FText>& O : Options)
		{
			const FString V = O.Key;
			Row->AddSlot()
			[
				SNew(SButton).ButtonStyle(&FCoreStyle::Get().GetWidgetStyle<FButtonStyle>("NoBorder")).ContentPadding(0.f)
				.OnClicked_Lambda([Set, V]() { Set(V); return FReply::Handled(); })
				[
					SNew(SBorder).BorderImage(White()).Padding(FMargin(14.f, 6.f))
					.BorderBackgroundColor_Lambda([Get, V]() { return FSlateColor(Get() == V ? RedDark : Panel2); })
					[SNew(STextBlock).Text(O.Value).Font(Sans(ESize::M)).ColorAndOpacity_Lambda([Get, V]() { return FSlateColor(Get() == V ? Cream : XWTheme::Text); })]
				]
			];
		}
		return Row;
	}

	TSharedRef<SWidget> Row(const FText& Name, const TSharedRef<SWidget>& Control)
	{
		return SNew(SVerticalBox)
			+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 6.f)
			[
				SNew(SHorizontalBox)
				+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)[SNew(SBox).WidthOverride(110.f)[Label(Name, Sans(ESize::M), Dim)]]
				+ SHorizontalBox::Slot().FillWidth(1.f).VAlign(VAlign_Center)[Control]
			]
			+ SVerticalBox::Slot().AutoHeight()[SNew(SBox).HeightOverride(1.f)[SNew(SImage).Image(White()).ColorAndOpacity(FSlateColor(Line2))]];
	}

	class SNewGame : public SCompoundWidget
	{
	public:
		SLATE_BEGIN_ARGS(SNewGame) : _Page(0) {}
			SLATE_ARGUMENT(TSharedPtr<FXWWebWizard>, Wizard)
			SLATE_ARGUMENT(int32, Page)
		SLATE_END_ARGS()
		static TWeakPtr<SNewGame>& Live() { static TWeakPtr<SNewGame> V; return V; }

		void Construct(const FArguments& A)
		{
			Wizard = A._Wizard;
			Page = FMath::Clamp(A._Page, 0, 1);
			Pull();
			if (TSharedPtr<FXWWebWizard> W = Wizard.Pin()) { W->HandleAction(TEXT("wizard.page"), FString::FromInt(Page)); }
			ChildSlot[SAssignNew(Root, SBox)];
			Build();
		}
		virtual bool SupportsKeyboardFocus() const override { return true; }
		virtual FReply OnKeyDown(const FGeometry&, const FKeyEvent& E) override
		{
			if (E.GetKey() == EKeys::Escape) { Act(TEXT("wizard.back")); return FReply::Handled(); }
			return FReply::Unhandled();
		}
		virtual void Tick(const FGeometry& Geo, const double Now, const float Dt) override
		{
			SCompoundWidget::Tick(Geo, Now, Dt);
			if (Now - LastPull > 0.25) { LastPull = Now; Pull(); }   // 生成状态、能不能开局跟着刷新
		}
		void SetPage(int32 P)
		{
			Page = FMath::Clamp(P, 0, 1);
			Act(TEXT("wizard.page"), FString::FromInt(Page));
			Build();
		}

	private:
		TWeakPtr<FXWWebWizard> Wizard;
		TSharedPtr<FJsonObject> Topic;
		TMap<FString, double> Values;
		TSharedPtr<SBox> Root;
		int32 Page = 0;
		bool bAdvanced = false;
		double LastPull = 0.0;
		FString SeedText;

		void Act(const TCHAR* Name, const FString& Arg = FString())
		{
			if (TSharedPtr<FXWWebWizard> W = Wizard.Pin()) { W->HandleAction(Name, Arg); }
			Pull();
		}

		void Pull()
		{
			TSharedPtr<FXWWebWizard> W = Wizard.Pin();
			Topic = W.IsValid() ? W->BuildTopic() : nullptr;
			Values.Reset();
			if (!Topic.IsValid()) { return; }
			auto Grab = [this](const TArray<TSharedPtr<FJsonValue>>& Entries)
			{
				for (const TSharedPtr<FJsonValue>& V : Entries)
				{
					const TSharedPtr<FJsonObject> E = V->AsObject();
					if (E.IsValid()) { Values.Add(E->GetStringField(TEXT("key")), E->GetNumberField(TEXT("value"))); }
				}
			};
			const TArray<TSharedPtr<FJsonValue>>* Arr = nullptr;
			if (Topic->TryGetArrayField(TEXT("common"), Arr)) { Grab(*Arr); }
			for (const TCHAR* Field : { TEXT("groups"), TEXT("render") })
			{
				if (!Topic->TryGetArrayField(Field, Arr)) { continue; }
				for (const TSharedPtr<FJsonValue>& G : *Arr)
				{
					const TArray<TSharedPtr<FJsonValue>>* Entries = nullptr;
					if (G->AsObject().IsValid() && G->AsObject()->TryGetArrayField(TEXT("entries"), Entries)) { Grab(*Entries); }
				}
			}
		}

		double Value(const FString& Key) const { const double* V = Values.Find(Key); return V ? *V : 0.0; }
		void Set(const FString& Key, double V) { Act(TEXT("wizard.set"), FString::Printf(TEXT("%s %g"), *Key, V)); }
		void RSet(const FString& Key, double V) { Act(TEXT("wizard.rset"), FString::Printf(TEXT("%s %g"), *Key, V)); }

		/** 一条滑条（地图参数或美术参数），右边写数 */
		TSharedRef<SWidget> Slider(const TSharedPtr<FJsonObject>& E, bool bRender)
		{
			const FString Key = E->GetStringField(TEXT("key"));
			const float Min = (float)E->GetNumberField(TEXT("min")), Max = (float)E->GetNumberField(TEXT("max"));
			bool bInt = false;
			E->TryGetBoolField(TEXT("int"), bInt);
			FString Kind;
			if (bRender && E->TryGetStringField(TEXT("kind"), Kind)) { bInt = Kind != TEXT("float"); }
			return SNew(SHorizontalBox)
				+ SHorizontalBox::Slot().FillWidth(1.f).VAlign(VAlign_Center)
				[
					SNew(SSlider).MinValue(Min).MaxValue(Max).StepSize(bInt ? 1.f : (Max - Min) / 100.f)
					.Value_Lambda([this, Key]() { return (float)Value(Key); })
					.OnValueChanged_Lambda([this, Key, bRender](float V) { if (bRender) { RSet(Key, V); } else { Set(Key, V); } })
				]
				+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(8.f, 0.f, 0.f, 0.f)
				[
					SNew(SBox).WidthOverride(60.f)
					[SNew(STextBlock).Font(Sans(ESize::S)).ColorAndOpacity(FSlateColor(Cream)).Text_Lambda([this, Key, bInt]()
					{
						const double V = Value(Key);
						return FText::FromString(bInt ? FString::Printf(TEXT("%d"), FMath::RoundToInt(V)) : FString::Printf(TEXT("%.2f"), V));
					})]
				];
		}

		TSharedRef<SWidget> EntryRow(const TSharedPtr<FJsonObject>& E, bool bRender)
		{
			const FText Name = FText::FromString(E->GetStringField(TEXT("label")));
			FString Kind;
			if (bRender && E->TryGetStringField(TEXT("kind"), Kind) && (Kind == TEXT("bool") || Kind == TEXT("enum")))
			{
				const FString Key = E->GetStringField(TEXT("key"));
				TArray<TPair<FString, FText>> Opts;
				if (Kind == TEXT("bool")) { Opts = { { TEXT("1"), T(TEXT("UI.NewGame.On")) }, { TEXT("0"), T(TEXT("UI.NewGame.Off")) } }; }
				else
				{
					const TArray<TSharedPtr<FJsonValue>>* Arr = nullptr;
					if (E->TryGetArrayField(TEXT("options"), Arr)) { for (int32 I = 0; I < Arr->Num(); ++I) { Opts.Add({ FString::FromInt(I), FText::FromString((*Arr)[I]->AsString()) }); } }
				}
				return Row(Name, Segs(Opts, [this, Key]() { return FString::FromInt(FMath::RoundToInt(Value(Key))); }, [this, Key](const FString& V) { RSet(Key, FCString::Atoi(*V)); }));
			}
			return Row(Name, Slider(E, bRender));
		}

		/** 一组参数（P8 折叠，默认收） */
		void AddGroups(TSharedRef<SVerticalBox> Box, const TCHAR* Field, bool bRender)
		{
			const TArray<TSharedPtr<FJsonValue>>* Arr = nullptr;
			if (!Topic.IsValid() || !Topic->TryGetArrayField(Field, Arr)) { return; }
			for (const TSharedPtr<FJsonValue>& G : *Arr)
			{
				const TSharedPtr<FJsonObject> GO = G->AsObject();
				const TArray<TSharedPtr<FJsonValue>>* Entries = nullptr;
				if (!GO.IsValid() || !GO->TryGetArrayField(TEXT("entries"), Entries)) { continue; }
				TSharedRef<SVerticalBox> B = SNew(SVerticalBox);
				for (const TSharedPtr<FJsonValue>& E : *Entries) { if (E->AsObject().IsValid()) { B->AddSlot().AutoHeight()[EntryRow(E->AsObject(), bRender)]; } }
				Box->AddSlot().AutoHeight().Padding(0.f, 0.f, 0.f, 6.f)[SNew(SFold).Title(FText::FromString(GO->GetStringField(TEXT("title")))).bOpen(false)[B]];
			}
		}

		/** 三档：默认的 0.8 倍 · 默认 · 1.25 倍（24-3 甲，占位） */
		TSharedRef<SWidget> ThreeStep(const TCHAR* LowKey, const TCHAR* MidKey, const TCHAR* HighKey, TArray<FString> ParamKeys)
		{
			const FMapGenParams Def;
			TMap<FString, double> Base;
			for (const FMapGenParamGroup& G : XWMapGenParams::GetGroups()) { for (const FMapGenParamEntry& E : G.Entries) { if (ParamKeys.Contains(E.Key.ToString())) { Base.Add(E.Key.ToString(), E.Get(Def)); } } }
			const TArray<TPair<FString, FText>> Opts = { { TEXT("0.8"), T(LowKey) }, { TEXT("1"), T(MidKey) }, { TEXT("1.25"), T(HighKey) } };
			return Segs(Opts,
				[this, Base, ParamKeys]()
				{
					const FString K = ParamKeys[0];
					const double B = Base.Contains(K) ? Base[K] : 0.0;
					if (B <= 0.0) { return FString(); }
					const double R = Value(K) / B;
					return R < 0.9 ? FString(TEXT("0.8")) : R > 1.12 ? FString(TEXT("1.25")) : FString(TEXT("1"));
				},
				[this, Base, ParamKeys](const FString& V)
				{
					const double F = FCString::Atod(*V);
					for (const FString& K : ParamKeys) { if (const double* B = Base.Find(K)) { Set(K, *B * F); } }
				});
		}

		void Build()
		{
			if (!Topic.IsValid()) { Root->SetContent(SNullWidget::NullWidget); return; }
			// N2 步骤条
			auto Step = [](int32 N, const TCHAR* Key, bool bOn)
			{
				return SNew(SHorizontalBox)
					+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)
					[
						SNew(SBox).WidthOverride(26.f).HeightOverride(26.f)
						[SNew(SBorder).BorderImage(White()).BorderBackgroundColor(bOn ? Red : Panel2).HAlign(HAlign_Center).VAlign(VAlign_Center)[Label(FText::AsNumber(N), Sans(ESize::S, true), bOn ? Cream : Dim)]]
					]
					+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(6.f, 0.f)[Label(T(Key), Sans(ESize::M), bOn ? Cream : Dim)];
			};
			TSharedRef<SWidget> Steps = SNew(SHorizontalBox)
				+ SHorizontalBox::Slot().AutoWidth()[Step(1, TEXT("UI.NewGame.StepMap"), true)]
				+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(6.f, 0.f)[Label(FText::FromString(TEXT("—")), Sans(ESize::M), Dim)]
				+ SHorizontalBox::Slot().AutoWidth()[Step(2, TEXT("UI.NewGame.StepCapital"), false)]
				+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(6.f, 0.f)[Label(FText::FromString(TEXT("—")), Sans(ESize::M), Dim)]
				+ SHorizontalBox::Slot().AutoWidth()[Step(3, TEXT("UI.NewGame.StepCourt"), false)];
			TSharedRef<SHorizontalBox> Tabs = SNew(SHorizontalBox);
			Tabs->AddSlot().AutoWidth().Padding(0.f, 0.f, 4.f, 0.f)[SNew(STab).Text(T(TEXT("UI.NewGame.TabMap"))).bOn(Page == 0).OnClicked(FSimpleDelegate::CreateLambda([this]() { SetPage(0); }))];
			Tabs->AddSlot().AutoWidth()[SNew(STab).Text(T(TEXT("UI.NewGame.TabLook"))).bOn(Page == 1).OnClicked(FSimpleDelegate::CreateLambda([this]() { SetPage(1); }))];

			TSharedRef<SVerticalBox> Body = SNew(SVerticalBox);
			if (Page == 0)
			{
				// N4 常用：陆地比例、山地（24-1、24-2、24-4 甲：国家数、地图大小、气候不出）
				Body->AddSlot().AutoHeight()[Row(T(TEXT("UI.NewGame.Land")), ThreeStep(TEXT("UI.NewGame.LandLow"), TEXT("UI.NewGame.Mid"), TEXT("UI.NewGame.LandHigh"), { TEXT("LandRatio") }))];
				Body->AddSlot().AutoHeight()[Row(T(TEXT("UI.NewGame.Mountain")), ThreeStep(TEXT("UI.NewGame.Few"), TEXT("UI.NewGame.Mid"), TEXT("UI.NewGame.Many"), { TEXT("MountainRatio"), TEXT("HillRatio") }))];
				// N5 种子
				SeedText = FString::Printf(TEXT("%d"), FMath::RoundToInt(Value(TEXT("Seed"))));
				Body->AddSlot().AutoHeight()[Row(T(TEXT("UI.NewGame.Seed")),
					SNew(SHorizontalBox)
					+ SHorizontalBox::Slot().AutoWidth()[SNew(SBox).WidthOverride(160.f)[SNew(SEditableTextBox).Text(FText::FromString(SeedText)).Font(Sans(ESize::M))
						.OnTextCommitted_Lambda([this](const FText& V, ETextCommit::Type) { if (V.ToString().IsNumeric()) { Set(TEXT("Seed"), FCString::Atoi(*V.ToString())); Build(); } })]]
					+ SHorizontalBox::Slot().AutoWidth().Padding(6.f, 0.f)[SNew(SButtonC3).Kind(EButton::Second).Width(120.f).Text(T(TEXT("UI.NewGame.RandomSeed"))).OnClicked(FSimpleDelegate::CreateLambda([this]() { Act(TEXT("wizard.seed")); Build(); }))]
					+ SHorizontalBox::Slot().AutoWidth()[SNew(SButtonC3).Kind(EButton::Second).Width(120.f).Text(T(TEXT("UI.NewGame.Regen"))).OnClicked(FSimpleDelegate::CreateLambda([this]() { Act(TEXT("wizard.regen")); }))])];
				// N6 高级
				Body->AddSlot().AutoHeight().Padding(0.f, 8.f, 0.f, 4.f)
				[
					SNew(SHorizontalBox)
					+ SHorizontalBox::Slot().AutoWidth()[SNew(SLink).Text(T(bAdvanced ? TEXT("UI.NewGame.AdvancedClose") : TEXT("UI.NewGame.AdvancedOpen"))).OnClicked(FSimpleDelegate::CreateLambda([this]() { bAdvanced = !bAdvanced; Build(); }))]
					+ SHorizontalBox::Slot().AutoWidth().Padding(16.f, 0.f)[SNew(SLink).Text(T(TEXT("UI.NewGame.Defaults"))).OnClicked(FSimpleDelegate::CreateLambda([this]()
					{
						const FMapGenParams Def;   // 种子留着不变
						for (const FMapGenParamGroup& G : XWMapGenParams::GetGroups()) { for (const FMapGenParamEntry& E : G.Entries) { if (E.Key != FName(TEXT("Seed"))) { Set(E.Key.ToString(), E.Get(Def)); } } }
						Build();
					}))]
				];
				if (bAdvanced)
				{
					const TArray<TSharedPtr<FJsonValue>>* Arr = nullptr;
					if (Topic->TryGetArrayField(TEXT("common"), Arr)) { for (const TSharedPtr<FJsonValue>& E : *Arr) { if (E->AsObject().IsValid()) { Body->AddSlot().AutoHeight()[EntryRow(E->AsObject(), false)]; } } }
					AddGroups(Body, TEXT("groups"), false);
				}
			}
			else
			{
				// N9 光照与天空、美术参数
				TArray<TPair<FString, FText>> Looks;
				const TArray<TSharedPtr<FJsonValue>>* Arr = nullptr;
				if (Topic->TryGetArrayField(TEXT("looks"), Arr))
				{
					for (const TSharedPtr<FJsonValue>& V : *Arr)
					{
						const TSharedPtr<FJsonObject> L = V->AsObject();
						if (!L.IsValid()) { continue; }
						const FString Id = FString::FromInt((int32)L->GetNumberField(TEXT("v")));
						Looks.Add({ Id, FText::FromString(L->GetStringField(TEXT("label"))) });
					}
				}
				Body->AddSlot().AutoHeight()[Row(T(TEXT("UI.NewGame.Look")), Segs(Looks, [this]()
				{
					const TArray<TSharedPtr<FJsonValue>>* A2 = nullptr;
					if (Topic.IsValid() && Topic->TryGetArrayField(TEXT("looks"), A2)) { for (const TSharedPtr<FJsonValue>& V : *A2) { if (V->AsObject().IsValid() && V->AsObject()->GetBoolField(TEXT("cur"))) { return FString::FromInt((int32)V->AsObject()->GetNumberField(TEXT("v"))); } } }
					return FString();
				}, [this](const FString& V) { Act(TEXT("wizard.look"), V); }))];
				AddGroups(Body, TEXT("render"), true);
				Body->AddSlot().AutoHeight().Padding(0.f, 6.f)[SNew(SLink).Text(T(TEXT("UI.NewGame.Defaults"))).OnClicked(FSimpleDelegate::CreateLambda([this]() { Act(TEXT("wizard.rdefaults")); Build(); }))];
			}

			// N7 能不能开局（每帧读）· N8 底行
			TSharedRef<SWidget> Status = SNew(STextBlock).Font(Sans(ESize::M)).AutoWrapText(true)
				.Text_Lambda([this]()
				{
					if (!Topic.IsValid()) { return FText::GetEmpty(); }
					if (Topic->GetBoolField(TEXT("generating"))) { return T(TEXT("UI.NewGame.Generating")); }
					if (Topic->GetBoolField(TEXT("canStart"))) { return T(TEXT("UI.NewGame.CanStart")); }
					return FText::FormatNamed(T(TEXT("UI.NewGame.CannotStart")), TEXT("Why"), FText::FromString(Topic->GetStringField(TEXT("why"))));
				})
				.ColorAndOpacity_Lambda([this]()
				{
					const bool bGen = Topic.IsValid() && Topic->GetBoolField(TEXT("generating"));
					const bool bOk = Topic.IsValid() && Topic->GetBoolField(TEXT("canStart"));
					return FSlateColor(bGen ? Dim : bOk ? Up : Bad);
				});
			TSharedRef<SWidget> Next = SNew(SOverlay)   // 不能开局时灰着（按状态换着露）
				+ SOverlay::Slot()[SNew(SBox).Visibility_Lambda([this]() { return Topic.IsValid() && Topic->GetBoolField(TEXT("canStart")) && !Topic->GetBoolField(TEXT("generating")) ? EVisibility::Visible : EVisibility::Collapsed; })
					[SNew(SButtonC3).Kind(EButton::Main).Width(260.f).Text(T(TEXT("UI.NewGame.Next"))).OnClicked(FSimpleDelegate::CreateLambda([this]() { Act(TEXT("wizard.start")); }))]]
				+ SOverlay::Slot()[SNew(SBox).Visibility_Lambda([this]() { return Topic.IsValid() && Topic->GetBoolField(TEXT("canStart")) && !Topic->GetBoolField(TEXT("generating")) ? EVisibility::Collapsed : EVisibility::Visible; })
					[SNew(SButtonC3).Kind(EButton::Main).Width(260.f).Text(T(TEXT("UI.NewGame.Next"))).bEnabled(false).Why(T(TEXT("UI.NewGame.NeedReady")))]];

			TSharedRef<SWidget> PanelW = SNew(SBox).WidthOverride(560.f).HeightOverride(760.f)
				[
					SNew(SPanelC3).Title(T(TEXT("UI.NewGame.Title"))).Padding(FMargin(30.f, 60.f, 30.f, 24.f))
					[
						SNew(SVerticalBox)
						+ SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Center).Padding(0.f, 0.f, 0.f, 10.f)[Steps]
						+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 0.f, 0.f, 8.f)[Tabs]
						+ SVerticalBox::Slot().FillHeight(1.f)[SNew(SScrollBox) + SScrollBox::Slot()[Body]]
						+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 8.f)[Status]
						+ SVerticalBox::Slot().AutoHeight()
						[
							SNew(SHorizontalBox)
							+ SHorizontalBox::Slot().AutoWidth()[SNew(SButtonC3).Kind(EButton::Second).Width(150.f).Text(T(TEXT("UI.Shell.Back"))).OnClicked(FSimpleDelegate::CreateLambda([this]() { Act(TEXT("wizard.back")); }))]
							+ SHorizontalBox::Slot().FillWidth(1.f)
							+ SHorizontalBox::Slot().AutoWidth()[Next]
						]
					]
				];
			Root->SetContent(SNew(SOverlay).Visibility(EVisibility::SelfHitTestInvisible)   // 右边露出 3D 预览：鼠标穿过去给镜头
				+ SOverlay::Slot().HAlign(HAlign_Left).VAlign(VAlign_Top).Padding(FMargin(70.f, 90.f, 0.f, 0.f))[PanelW]
				+ SOverlay::Slot().HAlign(HAlign_Right).VAlign(VAlign_Bottom).Padding(FMargin(0.f, 0.f, 24.f, 18.f))
				[
					SNew(SBorder).BorderImage(White()).BorderBackgroundColor(FLinearColor(0.f, 0.f, 0.f, 0.45f)).Padding(FMargin(12.f, 6.f)).Visibility(EVisibility::HitTestInvisible)
					[SNew(STextBlock).Font(Sans(ESize::S)).ColorAndOpacity(FSlateColor(Dim)).Text_Lambda([this]()
					{
						return Topic.IsValid() && Topic->GetBoolField(TEXT("generating")) ? T(TEXT("UI.NewGame.Generating")) : T(TEXT("UI.NewGame.PreviewHint"));
					})]
				]
				+ SOverlay::Slot().HAlign(HAlign_Left).VAlign(VAlign_Bottom).Padding(FMargin(24.f, 0.f, 0.f, 14.f))[Keys({ { FText::FromString(TEXT("Esc")), T(TEXT("UI.Shell.Back")) } })]);
		}
	};
}

namespace XWC3NewGame
{
	using namespace XWC3NewGameImpl;

	TWeakPtr<FXWWebWizard>& LastWizard() { static TWeakPtr<FXWWebWizard> V; return V; }

	void Open(TSharedPtr<FXWWebWizard> Wizard, int32 Page)
	{
		LastWizard() = Wizard;
		TSharedPtr<SXWLayerHost> H = SXWLayerHost::Get(true);
		if (!H.IsValid() || !Wizard.IsValid()) { return; }
		H->ClearAll();
		TSharedRef<SNewGame> S = SNew(SNewGame).Wizard(Wizard).Page(Page);
		SNewGame::Live() = S;
		H->Push(SXWLayerHost::ELayer::Page, S);
		if (FSlateApplication::IsInitialized()) { FSlateApplication::Get().SetKeyboardFocus(S, EFocusCause::SetDirectly); }
	}

	void Close()
	{
		if (SNewGame::Live().IsValid()) { if (TSharedPtr<SXWLayerHost> H = SXWLayerHost::Get(false)) { H->Pop(SXWLayerHost::ELayer::Page); } }
		SNewGame::Live().Reset();
	}

	bool IsOpen() { return SNewGame::Live().IsValid(); }

	void Reopen(int32 Page)
	{
		if (TSharedPtr<FXWWebWizard> W = LastWizard().Pin()) { Open(W, Page); return; }
		UE_LOG(LogTemp, Display, TEXT("[XW.UI] new game: not in setup"));
	}
}

// --- 选首都 ----------------------------------------------------------------------

namespace XWC3CapitalImpl
{
	using namespace XWTheme;
	using namespace XWC3;
	using XWC3NewGameImpl::T;

	FXWC3CapitalHost& Host() { static FXWC3CapitalHost H; return H; }
	bool& Active() { static bool B = false; return B; }
	TWeakPtr<SWidget>& Banner() { static TWeakPtr<SWidget> V; return V; }
	TWeakPtr<SWidget>& Card() { static TWeakPtr<SWidget> V; return V; }
	FString& CityName() { static FString S; return S; }

	void CloseCard()
	{
		if (Card().IsValid()) { if (TSharedPtr<SXWLayerHost> H = SXWLayerHost::Get(false)) { H->Pop(SXWLayerHost::ELayer::Card); } }
		Card().Reset();
	}

	TSharedRef<SWidget> CardRow(const FText& Name, const FText& Value)
	{
		return SNew(SHorizontalBox)
			+ SHorizontalBox::Slot().AutoWidth()[SNew(SBox).WidthOverride(56.f)[Label(Name, Sans(ESize::M), Dim)]]
			+ SHorizontalBox::Slot().FillWidth(1.f)[Label(Value, Sans(ESize::M), XWTheme::Text, true, 210.f)];
	}

	void ShowCard(const FXWC3CapitalSite& S)
	{
		TSharedPtr<SXWLayerHost> H = SXWLayerHost::Get(true);
		if (!H.IsValid()) { return; }
		CloseCard();
		if (Host().Focus) { Host().Focus(S.Tile); }
		if (CityName().IsEmpty() && Host().SuggestName) { CityName() = Host().SuggestName(); }
		const int32 Tile = S.Tile;
		auto Why = [Tile]() { return Host().WhyNot ? Host().WhyNot(Tile, CityName().TrimStartAndEnd()) : FString(); };
		const FText Score = FText::FromString(FString::Printf(TEXT("%.1f"), S.Score));
		TSharedRef<SWidget> Body = SNew(SVerticalBox)
			+ SVerticalBox::Slot().AutoHeight()
			[
				SNew(SHorizontalBox)
				+ SHorizontalBox::Slot().FillWidth(1.f)[Label(FText::FormatNamed(T(TEXT("UI.Capital.Candidate")), TEXT("N"), FText::AsNumber(S.Rank)), Kai(ESize::L, true), Cream)]
				+ SHorizontalBox::Slot().AutoWidth()[WithTip(Label(FText::FormatNamed(T(TEXT("UI.Capital.RankN")), TEXT("N"), FText::AsNumber(S.Rank)), Sans(ESize::M, true), Gold),
					[Score](int32) { FTipContent C; C.Title = T(TEXT("UI.Capital.ScoreTitle")); C.Rows.Add(Label(Score, Sans(ESize::M), XWTheme::Text)); return C; })]
			]
			+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 8.f, 0.f, 2.f)[CardRow(T(TEXT("UI.Capital.Terrain")), FText::FromString(S.Terrain))]
			+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 2.f)[CardRow(T(TEXT("UI.Capital.Yields")), FText::FromString(S.Yields.IsEmpty() ? T(TEXT("UI.Capital.None")).ToString() : S.Yields))]
			+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 2.f)[CardRow(T(TEXT("UI.Capital.Resource")), FText::FromString(S.Resource.IsEmpty() ? T(TEXT("UI.Capital.None")).ToString() : S.Resource))]
			+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 2.f)[CardRow(T(TEXT("UI.Capital.Water")), FText::FromString(S.Water.IsEmpty() ? T(TEXT("UI.Capital.None")).ToString() : S.Water))]
			+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 6.f)
			[
				SNew(SHorizontalBox)
				+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)[SNew(SBox).WidthOverride(56.f)[Label(T(TEXT("UI.Capital.CityName")), Sans(ESize::M), Dim)]]
				+ SHorizontalBox::Slot().FillWidth(1.f)[SNew(SEditableTextBox).Text(FText::FromString(CityName())).Font(Sans(ESize::M)).OnTextChanged_Lambda([](const FText& V) { CityName() = V.ToString().Left(24); })]
			]
			+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 8.f, 0.f, 0.f)
			[
				SNew(SButton).ButtonStyle(&FCoreStyle::Get().GetWidgetStyle<FButtonStyle>("NoBorder")).ContentPadding(0.f)
				.IsEnabled_Lambda([Why]() { return Why().IsEmpty(); })
				.OnClicked_Lambda([Tile]()
				{
					const FString Name = CityName().TrimStartAndEnd();
					if (Host().Found && Name.Len() > 0) { CloseCard(); Host().Found(Tile, Name); }
					return FReply::Handled();
				})
				[
					SNew(SBorder).BorderImage(FCoreStyle::Get().GetBrush("WhiteBrush")).Padding(FMargin(10.f, 10.f)).HAlign(HAlign_Center)
					.BorderBackgroundColor_Lambda([Why]() { return FSlateColor(Why().IsEmpty() ? RedDeep : OffFill); })
					[
						SNew(SVerticalBox)
						+ SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Center)[SNew(STextBlock).Text(T(TEXT("UI.Capital.Found"))).Font(Kai(ESize::L, true)).ColorAndOpacity_Lambda([Why]() { return FSlateColor(Why().IsEmpty() ? Cream : OffText); })]
						+ SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Center)[SNew(STextBlock).Font(Sans(ESize::S)).ColorAndOpacity(FSlateColor(Bad)).Text_Lambda([Why]() { const FString W = Why(); return W.IsEmpty() ? FText::GetEmpty() : FText::FromString(W); })]
					]
				]
			];
		TSharedRef<SWidget> W = SNew(SBox).HAlign(HAlign_Right).VAlign(VAlign_Center).Padding(FMargin(0.f, 0.f, 120.f, 0.f))
			[SNew(SBox).WidthOverride(300.f)[TipFrame(Body, 300.f)]];
		Card() = W;
		H->Push(SXWLayerHost::ELayer::Card, W);
	}
}

namespace XWC3Capital
{
	using namespace XWC3CapitalImpl;

	void Begin(const FXWC3CapitalHost& InHost)
	{
		Host() = InHost;
		Active() = true;
		CityName().Reset();
		TSharedPtr<SXWLayerHost> H = SXWLayerHost::Get(true);
		if (!H.IsValid()) { return; }
		TArray<FXWC3CapitalSite> Sites;
		if (Host().GetSites) { Host().GetSites(Sites); }
		TSharedRef<SWidget> B = SNew(SOverlay).Visibility(EVisibility::SelfHitTestInvisible)   // 地图照常点得到
			+ SOverlay::Slot().HAlign(HAlign_Center).VAlign(VAlign_Top).Padding(FMargin(0.f, 30.f, 0.f, 0.f))
			[
				SNew(SBorder).BorderImage(FCoreStyle::Get().GetBrush("WhiteBrush")).BorderBackgroundColor(FLinearColor(0.04f, 0.03f, 0.045f, 0.75f)).Padding(FMargin(24.f, 8.f)).Visibility(EVisibility::HitTestInvisible)
				[Label(FText::FormatNamed(T(TEXT("UI.Capital.Banner")), TEXT("N"), FText::AsNumber(Sites.Num())), Kai(ESize::L), Cream)]
			]
			+ SOverlay::Slot().HAlign(HAlign_Left).VAlign(VAlign_Bottom).Padding(FMargin(24.f, 0.f, 0.f, 14.f))
			[Keys({ { T(TEXT("UI.Capital.KeyLeft")), T(TEXT("UI.Capital.KeyLeftDo")) }, { FText::FromString(TEXT("1 ~ 5")), T(TEXT("UI.Capital.KeySwitch")) }, { FText::FromString(TEXT("Esc")), T(TEXT("UI.Capital.KeyBack")) } })];
		Banner() = B;
		H->Push(SXWLayerHost::ELayer::Page, B);
	}

	void End()
	{
		if (!Active()) { return; }
		Active() = false;
		CloseCard();
		if (Banner().IsValid()) { if (TSharedPtr<SXWLayerHost> H = SXWLayerHost::Get(false)) { H->Pop(SXWLayerHost::ELayer::Page); } }
		Banner().Reset();
	}

	bool IsActive() { return Active(); }

	void ShowSite(int32 Index)
	{
		if (!Active() || !Host().GetSites) { return; }
		TArray<FXWC3CapitalSite> Sites;
		Host().GetSites(Sites);
		if (Sites.IsValidIndex(Index)) { ShowCard(Sites[Index]); }
	}

	bool OnTileClicked(int32 Tile)
	{
		if (!Active() || !Host().GetSites) { return false; }
		TArray<FXWC3CapitalSite> Sites;
		Host().GetSites(Sites);
		for (const FXWC3CapitalSite& S : Sites) { if (S.Tile == Tile) { ShowCard(S); return true; } }
		return false;
	}

	bool HandleEscape()
	{
		if (!Active()) { return false; }
		if (Card().IsValid()) { CloseCard(); return true; }
		TSharedPtr<SXWLayerHost> H = SXWLayerHost::Get(true);
		if (!H.IsValid()) { return true; }
		auto Close = []() { if (TSharedPtr<SXWLayerHost> H2 = SXWLayerHost::Get(false)) { H2->Pop(SXWLayerHost::ELayer::Modal); } };
		H->ShowModal(SNew(SBox).HAlign(HAlign_Center).VAlign(VAlign_Center)
			[
				SNew(SBox).WidthOverride(520.f)
				[
					SNew(SPanelC3).Title(T(TEXT("UI.Capital.BackTitle")))
					[
						SNew(SVerticalBox)
						+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 6.f, 0.f, 18.f)[Label(T(TEXT("UI.Capital.BackBody")), Sans(ESize::L), XWTheme::Text, true, 440.f)]
						+ SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Center)
						[
							SNew(SHorizontalBox)
							+ SHorizontalBox::Slot().AutoWidth().Padding(6.f, 0.f)[SNew(SButtonC3).Kind(EButton::Main).Width(180.f).Text(T(TEXT("UI.Shell.Confirm"))).OnClicked(FSimpleDelegate::CreateLambda([Close]() { Close(); if (Host().BackToSetup) { Host().BackToSetup(); } }))]
							+ SHorizontalBox::Slot().AutoWidth().Padding(6.f, 0.f)[SNew(SButtonC3).Kind(EButton::Second).Width(160.f).Text(T(TEXT("UI.Shell.Cancel"))).OnClicked(FSimpleDelegate::CreateLambda(Close))]
						]
					]
				]
			]);
		return true;
	}
}
