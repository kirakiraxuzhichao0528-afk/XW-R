// Copyright Epic Games, Inc. All Rights Reserved.

// 人物面板（规格-12）。数据现拼（不 include 旧面板文件，用得着的拼法搬过来），样子全从 XWTheme / XWC3Widgets 取。

#include "UI/C3/XWC3Person.h"

#include "UI/C3/SXWTalkWindow.h"
#include "UI/C3/SXWCourtShell.h"

#include "UI/C3/SXWLayerHost.h"
#include "UI/C3/SXWOraclePage.h"
#include "UI/C3/XWC3Court.h"
#include "UI/C3/XWC3Fold.h"
#include "UI/C3/XWC3Widgets.h"
#include "UI/C3/XWTheme.h"

#include "Core/XWParams.h"
#include "World/AgingParams.h"
#include "Core/XWText.h"
#include "HAL/IConsoleManager.h"
#include "Entity/CityRegistry.h"
#include "Entity/CityTypes.h"
#include "Entity/CivilizationTypes.h"
#include "Entity/EntityRegistry.h"
#include "Entity/GodRegistry.h"
#include "Entity/GodTypes.h"
#include "Entity/LifeStage.h"
#include "Entity/Personality.h"
#include "Entity/PersonTypes.h"
#include "Entity/SequenceTable.h"
#include "Styling/CoreStyle.h"
#include "Brushes/SlateRoundedBoxBrush.h"
#include "Widgets/Images/SImage.h"
#include "Widgets/Layout/SBorder.h"
#include "Widgets/Layout/SBox.h"
#include "Widgets/Layout/SScrollBox.h"
#include "Widgets/Layout/SWrapBox.h"
#include "Widgets/SBoxPanel.h"
#include "Widgets/SOverlay.h"
#include "Widgets/Text/STextBlock.h"
#include "World/AppeasementTypes.h"
#include "World/Aging.h"
#include "World/Aptitude.h"
#include "World/Authority.h"
#include "World/Bonds.h"
#include "World/Chronicle.h"
#include "World/Commands.h"
#include "World/CourtDay.h"
#include "World/Dossier.h"
#include "World/Edicts.h"
#include "World/EquipmentTypes.h"
#include "World/Entry.h"
#include "World/Errands.h"
#include "World/Experience.h"
#include "World/Factions.h"
#include "World/Family.h"
#include "World/Holdings.h"
#include "World/Interests.h"
#include "World/Items.h"
#include "World/Kin.h"
#include "World/Modifiers.h"
#include "World/Network.h"
#include "World/Offices.h"
#include "World/Oracles.h"
#include "World/PersonaTags.h"
#include "World/Sequence.h"
#include "World/Serenity.h"
#include "World/Tastes.h"
#include "World/Ultimates.h"
#include "World/XWWorld.h"
#include "World/YogAbilities.h"
#include "Framework/Application/SlateApplication.h"
#include "Game/XWGameLog.h"

namespace XWC3PersonImpl
{
	using namespace XWTheme;
	using namespace XWC3;

	// ------------------------------------------------------------------ 小工具

	const FXWWorld* W() { return XWC3Court::World(); }
	FText T(const TCHAR* Key) { return XWText::Get(Key); }
	FText S(const FString& Str) { return FText::FromString(Str); }
	FText Join(const TArray<FText>& Parts, const TCHAR* Sep = TEXT(" · "))
	{
		FString Out;
		for (int32 I = 0; I < Parts.Num(); ++I) { if (I > 0) { Out += Sep; } Out += Parts[I].ToString(); }
		return S(Out);
	}
	FText RankName(ESequenceRank R) { return S(GetSequenceRankName(R)); }
	FText CivName(FCivilizationHandle C)
	{
		const FXWWorld* Wd = W();
		const FCivilization* Civ = Wd ? Wd->GetEntities().FindCivilization(C) : nullptr;
		return Civ ? S(Civ->Name) : T(TEXT("UI.Person.Unknown"));
	}
	FText CityName(FCityHandle C)
	{
		const FXWWorld* Wd = W();
		const FCity* City = Wd ? Wd->GetCities().Find(C) : nullptr;
		return City ? S(City->Name) : FText::GetEmpty();
	}
	FText GodName(FGodHandle G)
	{
		const FXWWorld* Wd = W();
		const FGod* Gd = Wd ? Wd->GetGods().Find(G) : nullptr;
		return Gd ? S(Gd->Name) : FText::GetEmpty();
	}
	FText KindName(FName Kind)
	{
		const FRelationKindDef* D = XWNetwork::FindKind(Kind);
		return D && !D->Name.IsEmpty() ? S(D->Name) : S(Kind.ToString());
	}
	FText KeyOr(const FString& Key, const TCHAR* Fallback)
	{
		return XWText::Has(*Key) ? XWText::Get(*Key) : XWText::Get(Fallback);
	}
	FText SkillName(FName Id)
	{
		for (const TCHAR* Table : { TEXT("SignatureSkills."), TEXT("NeutralSkills.") })
		{
			const FString Key = FString(Table) + Id.ToString() + TEXT(".Name");
			if (XWText::Has(*Key)) { return XWText::Get(*Key); }
		}
		return S(Id.ToString());
	}
	/** 0 ~ 100 的数写成一词：无 · 微 · 一般 · 强（心境、情感都用） */
	FText Degree(float V)
	{
		return T(V < 5.f ? TEXT("UI.Person.Deg0") : V < 25.f ? TEXT("UI.Person.Deg1") : V < 60.f ? TEXT("UI.Person.Deg2") : TEXT("UI.Person.Deg3"));
	}
	/** 页面里的城名链接：左键镜头移过去（第 13 步城市面板之前） */
	TSharedRef<SWidget> CityLink(FCityHandle C, const FSlateFontInfo& Font)
	{
		const FXWWorld* Wd = W();
		const FCity* City = Wd ? Wd->GetCities().Find(C) : nullptr;
		if (!City) { return SNullWidget::NullWidget; }
		const int32 Tile = City->CenterTile;
		return SNew(SLink).Text(S(City->Name)).Font(Font).OnClicked_Lambda([Tile]() { XWC3Court::FocusTile(Tile); });
	}
	TSharedRef<SWidget> Row(std::initializer_list<TSharedRef<SWidget>> Parts, float Spacing = 8.f)
	{
		TSharedRef<SHorizontalBox> H = SNew(SHorizontalBox);
		int32 I = 0;
		for (const TSharedRef<SWidget>& P : Parts) { H->AddSlot().AutoWidth().VAlign(VAlign_Center).Padding(I++ > 0 ? Spacing : 0.f, 0.f, 0.f, 0.f)[P]; }
		return H;
	}
	TSharedRef<SWidget> Txt(const FText& X, ESize Size = ESize::M, const FLinearColor& Col = XWTheme::Text, bool bBold = false)
	{
		return Label(X, Sans(Size, bBold), Col);
	}
	TSharedRef<SWidget> Term(const FText& Word, const FText& Explain)
	{
		return SNew(STerm).Text(Word).Tip([Word, Explain](int32) { FTipContent C; C.Title = Word; C.Rows.Add(Label(Explain, Sans(ESize::M), XWTheme::Text, true, 300.f)); return C; });
	}
	TSharedRef<SWidget> TermKey(const TCHAR* Name)
	{
		const FString Base = FString(TEXT("UI.Person.Term.")) + Name;
		return Term(XWText::Get(*Base), XWText::Get(*(Base + TEXT(".Tip"))));
	}
	TSharedRef<SWidget> TipLines(const TSharedRef<SWidget>& Content, const FText& Title, const TArray<FText>& Lines, const FText& Flavor = FText::GetEmpty())
	{
		return WithTip(Content, [Title, Lines, Flavor](int32)
		{
			FTipContent C;
			C.Title = Title;
			for (const FText& L : Lines) { C.Rows.Add(Label(L, Sans(ESize::M), XWTheme::Text, true, 300.f)); }
			C.Flavor = Flavor;
			return C;
		});
	}

	// ------------------------------------------------------------------ 面板的状态（界面自己记，不进存档）

	struct FPanelState
	{
		int32 Tab = 0;
		TMap<FName, TSharedRef<bool>> Open;   // 堆上的 bool：折叠块拿它的地址，表扩容也不搬
		TSet<int32> OpenTies;
	};
	/** 一人一份（堆上，地址不变） */
	FPanelState& State(FPersonHandle P)
	{
		static TMap<FPersonHandle, TSharedRef<FPanelState>> M;
		if (TSharedRef<FPanelState>* F = M.Find(P)) { return F->Get(); }
		return M.Add(P, MakeShared<FPanelState>()).Get();
	}
	bool* Flag(FPanelState& St, FName Id, bool bDefault)
	{
		if (TSharedRef<bool>* F = St.Open.Find(Id)) { return &F->Get(); }
		return &St.Open.Add(Id, MakeShared<bool>(bDefault)).Get();
	}

	/** 身份栏的一块：标题（文楷金）+ 右上一个跳转 + 内容 */
	TSharedRef<SWidget> SideBlock(const FText& Title, const TSharedRef<SWidget>& Body, TSharedPtr<SWidget> Jump = nullptr)
	{
		FSlateFontInfo F = Kai(ESize::M, true);
		F.LetterSpacing = 125;
		TSharedRef<SHorizontalBox> H = SNew(SHorizontalBox) + SHorizontalBox::Slot().FillWidth(1.f).VAlign(VAlign_Center)[Label(Title, F, Gold)];
		if (Jump.IsValid()) { H->AddSlot().AutoWidth().VAlign(VAlign_Center)[Jump.ToSharedRef()]; }
		return SNew(SBorder).BorderImage(FCoreStyle::Get().GetBrush("WhiteBrush")).BorderBackgroundColor(Ink2).Padding(FMargin(12.f, 8.f, 12.f, 10.f))
			[
				SNew(SVerticalBox)
				+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 0.f, 0.f, 6.f)[H]
				+ SVerticalBox::Slot().AutoHeight()[Body]
			];
	}

	/** 「教廷 ›」这一类跳转：小金字 */
	TSharedRef<SWidget> JumpLink(const FText& Word, TFunction<void()> Do)
	{
		return SNew(SLink).Text(Word).Font(Sans(ESize::S)).OnClicked_Lambda([Do]() { if (Do) { Do(); } });
	}

	// ------------------------------------------------------------------ 这个人

	struct FWho
	{
		FPersonHandle H;
		const FPerson* P = nullptr;              // 活着
		const FDeceasedRecord* Dead = nullptr;   // 故人
		bool bProtag = false, bForeign = false, bChild = false, bRevealed = false;
		FCivilizationHandle Yog;
		FPersonHandle King;
		ESequenceRank Rank = ESequenceRank::Mortal;
		FCivilizationHandle Civ;
	};

	bool Resolve(const FXWWorld& Wd, FPersonHandle H, FWho& Out)
	{
		Out = FWho();
		Out.H = H;
		Out.P = Wd.GetEntities().FindPerson(H);
		Out.Dead = Out.P ? nullptr : XWExperience::FindDeceased(Wd, H);
		if (!Out.P && !Out.Dead) { return false; }
		Out.Yog = XWC3Court::YogCiv();
		Out.King = Wd.GetRulerOf(Out.Yog);
		Out.Rank = Out.P ? Out.P->Rank : static_cast<ESequenceRank>(Out.Dead->Rank);
		Out.Civ = Out.P ? Out.P->Civilization : Out.Dead->Civ;
		Out.bProtag = Out.P && H == Wd.GetProtagonist();
		Out.bForeign = Out.Civ != Out.Yog;
		Out.bChild = Out.P && !XWLifeStage::IsAdult(*Out.P);
		Out.bRevealed = Out.P && XWYogAbilities::IsRevealed(Wd, H);
		return true;
	}

	FText DisplayName(const FXWWorld& Wd, FPersonHandle H)
	{
		if (Wd.GetEntities().FindPerson(H)) { return S(XWFamily::GetDisplayName(Wd, H)); }
		if (const FDeceasedRecord* D = XWExperience::FindDeceased(Wd, H)) { return S(D->Name); }
		return T(TEXT("UI.Person.Unknown"));
	}

	FString PathwayName(const FXWWorld& Wd, FPersonHandle H)
	{
		const FPathwayDef* Def = XWPantheonContent::FindPathway(XWSequence::GetPathwayOf(Wd, H));
		return Def ? Def->DisplayName : FString();
	}

	/** 位阶：最高的那个官的品（00b：「N 阶 / 准 N 阶」）；没有官写「无位阶」 */
	FText Grade(const FXWWorld& Wd, FPersonHandle H)
	{
		TArray<const FOfficeDef*> Offices;
		XWOffices::GetOffices(Wd, H, Offices);
		const FOfficeDef* Best = nullptr;
		for (const FOfficeDef* O : Offices) { if (O && (!Best || O->Grade < Best->Grade || (O->Grade == Best->Grade && Best->bJunior && !O->bJunior))) { Best = O; } }
		if (!Best) { return T(TEXT("UI.Person.NoGrade")); }
		return Fmt(Best->bJunior ? TEXT("UI.Person.GradeJunior") : TEXT("UI.Person.Grade"), TEXT("N"), XWText::Int(Best->Grade));
	}

	/** 页头氛围句（12-10 甲）：最显著的角色词条有味道句用它，没有就按序列取一句 */
	FText Flavor(const FXWWorld& Wd, const FWho& Who)
	{
		if (Who.P)
		{
			TArray<XWPersonaTags::FDisplayedTag> Tags;
			XWPersonaTags::GetDisplayed(Wd, Who.H, Who.bRevealed, Tags);
			for (const XWPersonaTags::FDisplayedTag& G : Tags)
			{
				const FString Key = TEXT("PersonaTags.") + G.Id.ToString() + TEXT(".Flavor");
				if (XWText::Has(*Key)) { return XWText::Get(*Key); }
			}
		}
		if (Who.bProtag) { return T(TEXT("UI.Person.Flavor.Protagonist")); }
		if (Who.Dead) { return T(TEXT("UI.Person.Flavor.Dead")); }
		return KeyOr(FString(TEXT("UI.Person.Flavor.")) + GetSequenceRankId(Who.Rank), TEXT("UI.Person.Flavor.Mortal"));
	}

	// ------------------------------------------------------------------ R3 ~ R7 身份栏

	FLinearColor RankColor(ESequenceRank R)
	{
		switch (R)
		{
		case ESequenceRank::Believer: return XWTheme::Text;
		case ESequenceRank::Priest: return Gold;
		case ESequenceRank::Bishop: return GoldLight;
		case ESequenceRank::Angel: case ESequenceRank::QuasiGod: case ESequenceRank::God: return GodLight;
		default: return Dim;
		}
	}

	/** 身份卡的头像（12-8 甲）：成年活人套三张预渲立绘之一（按序列与最好的擅长挑）；故人、孩子仍是剪影 */
	TSharedRef<SWidget> Face96(const FXWWorld& Wd, const FWho& Who, const FString& Frame)
	{
		if (!Who.P || Who.bChild) { return Portrait(Frame, Who.Dead ? Dim : RankColor(Who.Rank), 96.f); }
		const TCHAR* Art = TEXT("Warrior");
		if (Who.bProtag) { Art = TEXT("Wizard"); }
		else
		{
			EGearClass Best = EGearClass::Melee;
			EAptitudeGrade BestG = EAptitudeGrade::Num;
			for (int32 C = 0; C < static_cast<int32>(EGearClass::Num); ++C)
			{
				const EAptitudeGrade G = XWAptitude::GetGrade(Wd, Who.H, static_cast<EGearClass>(C));
				if (G < BestG) { BestG = G; Best = static_cast<EGearClass>(C); }
			}
			if (Best == EGearClass::Focus) { Art = TEXT("Wizard"); }
			else if (Who.Rank == ESequenceRank::Priest || Who.Rank == ESequenceRank::Bishop) { Art = TEXT("Cleric"); }
		}
		// 立绘是全身像：取上部头肩一块（样张 object-position 50% 12%）
		static TMap<FString, TSharedRef<FSlateBrush>> Crops;
		const FString Key(Art);
		const TSharedRef<FSlateBrush>* Found = Crops.Find(Key);
		if (!Found)
		{
			const FSlateBrush* Src = Image(TEXT("portrait/") + Key);
			if (!Src) { return Portrait(Frame, RankColor(Who.Rank), 96.f); }
			TSharedRef<FSlateBrush> NewBrush = MakeShared<FSlateBrush>(*Src);
			NewBrush->SetUVRegion(FBox2f(FVector2f(0.15f, 0.06f), FVector2f(0.85f, 0.50f)));
			Found = &Crops.Add(Key, NewBrush);
		}
		const FSlateBrush* Crop = &Found->Get();
		return SNew(SBox).WidthOverride(96.f).HeightOverride(96.f)
		[
			SNew(SOverlay)
			+ SOverlay::Slot()[SNew(SImage).Image(Image(TEXT("frame/") + Frame))]
			+ SOverlay::Slot().Padding(96.f * 0.12f)[SNew(SImage).Image(Crop)]
		];
	}

	TSharedRef<SWidget> IdentityCard(const FXWWorld& Wd, const FWho& Who)
	{
		const FString Frame = Who.Dead ? TEXT("pframedim") : Who.bProtag ? TEXT("pframebig") : TEXT("pframe");
		TSharedRef<SVerticalBox> Lines = SNew(SVerticalBox);
		// 序列 · 途径
		const FString Path = Who.P ? PathwayName(Wd, Who.H) : FString();
		TArray<FText> L1 = { RankName(Who.Rank) };
		if (Who.bProtag) { L1.Add(T(TEXT("UI.Person.YogAvatar"))); }   // 样张第十一屏：准神 · 犹格的化身 / 君王（终身）
		else if (!Path.IsEmpty()) { L1.Add(Fmt(TEXT("UI.Person.Pathway"), TEXT("Path"), S(Path))); }
		// 字长的允许折行（巡检 G-11：「准神 · 犹格 · 索托斯途径」被裁）
		Lines->AddSlot().AutoHeight()[Label(Join(L1), Sans(ESize::M), RankColor(Who.Rank), true)];
		if (Who.P)
		{
			if (Who.bProtag) { Lines->AddSlot().AutoHeight().Padding(0.f, 3.f)[Label(T(TEXT("UI.Person.KingForLife")), Sans(ESize::S), Dim, true)]; }
			else { Lines->AddSlot().AutoHeight().Padding(0.f, 3.f)[Label(Join({ Fmt(TEXT("UI.Person.AgeN"), TEXT("N"), XWText::Int(Who.P->Age)), S(GetGenderName(Who.P->Gender)) }), Sans(ESize::S), Dim, true)]; }
			// 国 · 所在
			const FCityHandle In = Wd.GetCities().GetCityOf(Who.H);
			TSharedRef<SHorizontalBox> L3 = SNew(SHorizontalBox)
				+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)[Txt(Who.bForeign ? CivName(Who.Civ) : T(TEXT("UI.Person.OwnCiv")), ESize::S, Dim)]
				+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)[Txt(T(TEXT("UI.Person.Where")), ESize::S, Dim)];
			if (In.IsSet()) { L3->AddSlot().AutoWidth().VAlign(VAlign_Center)[CityLink(In, Sans(ESize::S))]; }
			else
			{
				// 在地图上：找最近的城写「某城外」（界面拼）
				FCityHandle Near;
				int32 Best = MAX_int32;
				const int32 Tile = Who.P->TileIndex;
				if (Tile != INDEX_NONE)
				{
					Wd.GetCities().ForEachCity([&Near, &Best, Tile](FCityHandle CH, const FCity& C)
					{
						const int32 D = FMath::Abs(C.CenterTile - Tile);   // 只为挑一座近的城当地名，粗略即可
						if (D < Best) { Best = D; Near = CH; }
					});
				}
				L3->AddSlot().AutoWidth().VAlign(VAlign_Center)[Near.IsSet() ? Txt(Fmt(TEXT("UI.Person.Outside"), TEXT("City"), CityName(Near)), ESize::S, Dim) : Txt(T(TEXT("UI.Person.OnMap")), ESize::S, Dim)];
			}
			Lines->AddSlot().AutoHeight()[L3];
			if (XWKin::IsAdamChild(Wd, Who.H)) { Lines->AddSlot().AutoHeight().Padding(0.f, 3.f)[Txt(T(TEXT("UI.Person.AdamChild")), ESize::S, GodLight)]; }
		}
		else if (Who.Dead)
		{
			Lines->AddSlot().AutoHeight().Padding(0.f, 3.f)[Txt(Join({ T(TEXT("UI.Person.Late")), CivName(Who.Civ) }), ESize::S, Dim)];
		}
		// 12 岁以前：父 · 母
		if (Who.bChild)
		{
			const FPersonHandle F = XWKin::GetFather(Wd, Who.H), M = XWKin::GetMother(Wd, Who.H);
			TSharedRef<SHorizontalBox> PR = SNew(SHorizontalBox);
			if (F.IsSet()) { PR->AddSlot().AutoWidth()[Txt(T(TEXT("UI.Person.Father")), ESize::S, Dim)]; PR->AddSlot().AutoWidth().Padding(4.f, 0.f, 10.f, 0.f)[XWC3Person::NameLink(F, Sans(ESize::S))]; }
			if (M.IsSet()) { PR->AddSlot().AutoWidth()[Txt(T(TEXT("UI.Person.Mother")), ESize::S, Dim)]; PR->AddSlot().AutoWidth().Padding(4.f, 0.f, 0.f, 0.f)[XWC3Person::NameLink(M, Sans(ESize::S))]; }
			Lines->AddSlot().AutoHeight().Padding(0.f, 4.f, 0.f, 0.f)[PR];
		}
		const FPersonHandle H = Who.H;
		TSharedRef<SWidget> Face = SNew(SBorder).BorderImage(FCoreStyle::Get().GetBrush("NoBrush")).Padding(0.f)
			.OnMouseButtonDown_Lambda([H](const FGeometry&, const FPointerEvent& E)
			{
				if (E.GetEffectingButton() != EKeys::RightMouseButton) { return FReply::Unhandled(); }
				XWC3Person::ShowMenu(H, E.GetScreenSpacePosition());
				return FReply::Handled();
			})
			[Face96(Wd, Who, Frame)];
		return SNew(SBorder).BorderImage(FCoreStyle::Get().GetBrush("WhiteBrush")).BorderBackgroundColor(Ink2).Padding(FMargin(12.f, 10.f))
			[
				SNew(SHorizontalBox)
				+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)[Face]
				+ SHorizontalBox::Slot().FillWidth(1.f).VAlign(VAlign_Center).Padding(12.f, 0.f, 0.f, 0.f)[Lines]
			];
	}

	/** R4 角色词条：一格一个（圆章 + 角标出 / 随 / 后 + 名字），悬停出效果、性质、来由、味道句 */
	TSharedRef<SWidget> TagCells(const FXWWorld& Wd, const FWho& Who)
	{
		if (Who.bChild)
		{
			const int32 Left = FMath::Max(0, XWLifeStage::GetAdultAge() - Who.P->Age);
			return Txt(Fmt(TEXT("UI.Person.TagsLater"), TEXT("N"), XWText::Int(Left)), ESize::S, Dim);
		}
		TArray<XWPersonaTags::FDisplayedTag> Tags;
		if (Who.P) { XWPersonaTags::GetDisplayed(Wd, Who.H, Who.bRevealed || Who.bProtag, Tags); }
		if (Tags.Num() == 0) { return Txt(T(TEXT("UI.Person.Empty")), ESize::S, Dim); }
		TSharedRef<SWrapBox> Box = SNew(SWrapBox).UseAllottedSize(true).InnerSlotPadding(FVector2D(2.0, 8.0));
		for (const XWPersonaTags::FDisplayedTag& G : Tags)
		{
			const FPersonaTagDef* Def = XWPersonaTags::Find(G.Id);
			const EPersonaTagKind Kind = Def ? Def->Kind : EPersonaTagKind::Acquired;
			const FLinearColor Col = G.Polarity == FName(TEXT("Good")) ? Good : G.Polarity == FName(TEXT("Bad")) ? Bad : Gold;
			const FString KindId = XWPersonaTags::GetKindId(Kind);
			const FText Corner = KeyOr(TEXT("UI.Person.TagCorner.") + KindId, TEXT("UI.Person.TagCorner.Acquired"));
			TArray<FText> Lines;
			if (Def && Def->Effects.Num() > 0) { Lines.Add(Fmt(TEXT("UI.Person.TagEffect"), TEXT("X"), S(XWModifiers::DescribeEntries(Def->Effects, XWText::Str(TEXT("Common.ListSep")))))); }
			Lines.Add(Fmt(TEXT("UI.Person.TagPolarity"), TEXT("X"), KeyOr(TEXT("UI.Person.Polarity.") + G.Polarity.ToString(), TEXT("UI.Person.Polarity.Mixed"))));
			Lines.Add(Fmt(TEXT("UI.Person.TagSourceLine"), TEXT("X"), KeyOr(TEXT("UI.Person.TagSource.") + KindId, TEXT("UI.Person.TagSource.Acquired"))));
			const FString FlavorKey = TEXT("PersonaTags.") + G.Id.ToString() + TEXT(".Flavor");
			const FText Title = Fmt(TEXT("UI.Person.TagTitle"), TEXT("Name"), S(G.Name), TEXT("Kind"), KeyOr(TEXT("UI.Person.TagKind.") + KindId, TEXT("UI.Person.TagKind.Acquired")));
			// 格宽 64、名字可折两行居中；角标是贴在圆章右上的小圆（样张 .tg .kd；巡检 G-11）
			static const FSlateRoundedBoxBrush KdBrush(Ink, 7.5f, Dim, 1.f);
			FSlateFontInfo KdFont = Sans(ESize::ExtraSmall);
			KdFont.Size = 10.f;
			TSharedRef<SWidget> Cell = SNew(SBox).WidthOverride(64.f)
				[
					SNew(SVerticalBox)
					+ SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Center)
					[
						SNew(SBox).WidthOverride(40.f).HeightOverride(40.f)
						[
							SNew(SOverlay)
							+ SOverlay::Slot()[SNew(SImage).Image(Image(TEXT("seal/medring"))).ColorAndOpacity(FSlateColor(Col))]
							+ SOverlay::Slot().HAlign(HAlign_Center).VAlign(VAlign_Center)[Label(S(G.Name.Left(1)), Kai(ESize::M, true), Col)]
							+ SOverlay::Slot().HAlign(HAlign_Right).VAlign(VAlign_Top).Padding(0.f, -3.f, -5.f, 0.f)
							[
								SNew(SBox).WidthOverride(15.f).HeightOverride(15.f)
								[SNew(SBorder).BorderImage(&KdBrush).Padding(0.f).HAlign(HAlign_Center).VAlign(VAlign_Center)[Label(Corner, KdFont, Dim)]]
							]
						]
					]
					+ SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Center).Padding(0.f, 3.f, 0.f, 0.f)
					[SNew(STextBlock).Text(S(G.Name)).Font(Sans(ESize::ExtraSmall)).ColorAndOpacity(FSlateColor(XWTheme::Text)).WrapTextAt(62.f).Justification(ETextJustify::Center)]
				];
			Box->AddSlot()[TipLines(Cell, Title, Lines, XWText::Has(*FlavorKey) ? XWText::Get(*FlavorKey) : FText::GetEmpty())];
		}
		return Box;
	}

	/** R5 官与爵 */
	TSharedRef<SWidget> Offices(const FXWWorld& Wd, const FWho& Who)
	{
		TSharedRef<SVerticalBox> V = SNew(SVerticalBox);
		auto Add = [&V](const TSharedRef<SWidget>& W) { V->AddSlot().AutoHeight().Padding(0.f, 2.f)[W]; };
		if (Who.P)
		{
			TArray<const FOfficeDef*> Offs;
			XWOffices::GetOffices(Wd, Who.H, Offs);
			for (const FOfficeDef* O : Offs)
			{
				if (!O) { continue; }
				const FString InstKey = TEXT("Institutions.") + O->Institution.ToString() + TEXT(".Name");
				Add(Txt(O->Institution.IsNone() || !XWText::Has(*InstKey) ? S(O->DisplayName) : Join({ S(O->DisplayName), XWText::Get(*InstKey) })));
			}
			const int32 Peer = XWOffices::GetPeerRank(Wd, Who.H);
			if (Peer > 0)
			{
				TArray<FCityHandle> Fiefs;
				XWOffices::GetFiefsOf(Wd, Who.H, Fiefs);
				const FPeerageDef* Def = XWOffices::FindPeerage(Peer);
				TSharedRef<SHorizontalBox> H = SNew(SHorizontalBox) + SHorizontalBox::Slot().AutoWidth()[Txt(KeyOr(FString::Printf(TEXT("UI.Person.Peer%d"), Peer), TEXT("UI.Person.PeerAny")))];
				for (FCityHandle C : Fiefs)
				{
					H->AddSlot().AutoWidth().Padding(8.f, 0.f, 0.f, 0.f)[Txt(T(TEXT("UI.Person.Fief")), ESize::M, Dim)];
					H->AddSlot().AutoWidth().Padding(4.f, 0.f, 0.f, 0.f)[CityLink(C, Sans(ESize::M))];
					if (Def) { H->AddSlot().AutoWidth().Padding(4.f, 0.f, 0.f, 0.f)[Txt(Fmt(TEXT("UI.Person.Share"), TEXT("N"), XWText::Int(FMath::RoundToInt(Def->SharePct))), ESize::M, Dim)]; }
				}
				Add(H);
			}
			const int32 Org = XWFactions::FindFactionOf(Wd, Who.H);
			if (Org != INDEX_NONE)
			{
				const FNetOrganization* O = XWNetwork::FindOrganization(Wd, FNetNode::OfOrganization(Org));
				const FPersonHandle Head = XWFactions::GetHead(Wd, Org);
				Add(Row({ Txt(O ? S(O->Name) : T(TEXT("UI.Person.Faction"))), Txt(T(Head == Who.H ? TEXT("UI.Person.FactionHead") : TEXT("UI.Person.FactionMember")), ESize::M, Dim) }));
			}
		}
		if (V->NumSlots() == 0) { Add(Txt(T(TEXT("UI.Person.NoOffice")), ESize::M, Dim)); }
		return V;
	}

	/** R6 今年：在办的差事（一桩一行，悬停出进度一词、还剩几年、承办与协办）；没有差事写他在做什么 */
	TSharedRef<SWidget> ThisYear(const FXWWorld& Wd, const FWho& Who)
	{
		TSharedRef<SVerticalBox> V = SNew(SVerticalBox);
		if (!Who.P) { V->AddSlot().AutoHeight()[Txt(T(TEXT("UI.Person.Empty")), ESize::M, Dim)]; return V; }
		TArray<const FErrand*> List;
		XWErrands::GetActiveOf(Wd, Who.H, List);
		const int32 Now = Wd.GetCurrentTurn();
		for (const FErrand* E : List)
		{
			const FErrandKindDef* K = XWErrands::FindKind(E->Kind);
			const FString NameKey = TEXT("ErrandKinds.") + E->Kind.ToString() + TEXT(".Name");
			const FText Name = XWText::Has(*NameKey) ? XWText::Get(*NameKey) : K ? S(K->DisplayName) : S(E->Kind.ToString());
			const FText Prog = T(E->Progress < 25.f ? TEXT("UI.Person.Prog0") : E->Progress < 50.f ? TEXT("UI.Person.Prog1") : E->Progress < 80.f ? TEXT("UI.Person.Prog2") : TEXT("UI.Person.Prog3"));
			TArray<FText> Lines = {
				Fmt(TEXT("UI.Person.ErrandProg"), TEXT("X"), Prog),
				Fmt(TEXT("UI.Person.ErrandLeft"), TEXT("N"), XWText::Int(FMath::Max(0, E->Deadline - Now))),
				Fmt(TEXT("UI.Person.ErrandCrew"), TEXT("Leader"), DisplayName(Wd, E->Leader), TEXT("N"), XWText::Int(E->Members.Num())) };
			V->AddSlot().AutoHeight().Padding(0.f, 2.f)[TipLines(Row({ Txt(Name, ESize::M, Cream), Txt(Prog, ESize::S, Dim) }), Name, Lines)];
		}
		if (List.Num() == 0)
		{
			FText Doing;
			if (const FPersonJob* J = Wd.Errands.Walks.Find(Who.H)) { Doing = Fmt(TEXT("UI.Person.Doing"), TEXT("X"), S(GetPersonJobKindName(J->Kind))); }
			else if (Who.P->State == EPersonState::InCity) { Doing = Fmt(TEXT("UI.Person.InCity"), TEXT("City"), CityName(Wd.GetCities().GetCityOf(Who.H))); }
			else { Doing = T(TEXT("UI.Person.OnTheRoad")); }
			V->AddSlot().AutoHeight()[Txt(Doing, ESize::M, Dim)];
		}
		return V;
	}

	TSharedRef<SWidget> SideColumn(const FXWWorld& Wd, const FWho& Who)
	{
		TSharedRef<SVerticalBox> V = SNew(SVerticalBox)
			+ SVerticalBox::Slot().AutoHeight()[IdentityCard(Wd, Who)]
			+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 10.f, 0.f, 0.f)[SideBlock(T(TEXT("UI.Person.Tags")), TagCells(Wd, Who))];
		if (!Who.bChild && !Who.bProtag)
		{
			V->AddSlot().AutoHeight().Padding(0.f, 10.f, 0.f, 0.f)[SideBlock(T(TEXT("UI.Person.Offices")), Offices(Wd, Who), JumpLink(T(TEXT("UI.Person.ToCourt")), nullptr))];
		}
		else if (Who.bProtag)   // 主角的官与爵：君王 · 不老（样张第十一屏、R24）
		{
			V->AddSlot().AutoHeight().Padding(0.f, 10.f, 0.f, 0.f)[SideBlock(T(TEXT("UI.Person.Offices")), Txt(T(TEXT("UI.Person.ProtagOffice"))), JumpLink(T(TEXT("UI.Person.ToCourt")), nullptr))];
		}
		if (!Who.Dead)
		{
			V->AddSlot().AutoHeight().Padding(0.f, 10.f, 0.f, 0.f)[SideBlock(T(TEXT("UI.Person.ThisYear")), ThisYear(Wd, Who), JumpLink(T(TEXT("UI.Person.ToErrands")), nullptr))];
		}
		return SNew(SBox).WidthOverride(300.f)[SNew(SScrollBox) + SScrollBox::Slot()[V]];
	}

	// ------------------------------------------------------------------ 才干页

	FText GrowthWord(float G) { return T(G >= 1.15f ? TEXT("UI.Person.GrowFast") : G >= 0.9f ? TEXT("UI.Person.GrowMid") : TEXT("UI.Person.GrowSlow")); }
	int32 GrowthMarks(float G) { return G >= 1.15f ? 3 : G >= 0.9f ? 2 : 1; }

	TSharedRef<SWidget> AttrCell(const FPerson& P, EAttribute A, bool bHigh, bool bLow, bool bUnset)
	{
		const float V = P.GetEffectiveAttribute(A), G = P.Attributes.GetGrowth(A);
		FString Marks;
		for (int32 I = 0; I < GrowthMarks(G); ++I) { Marks += TEXT("▲"); }
		TSharedRef<SWidget> Body = SNew(SVerticalBox)
			+ SVerticalBox::Slot().AutoHeight()[Label(S(GetAttributeName(A)), Kai(ESize::M, true), bHigh ? GoldLight : Dim)]
			+ SVerticalBox::Slot().AutoHeight()[Label(bUnset ? T(TEXT("UI.Person.Unformed")) : XWText::Int(FMath::RoundToInt(V)), Sans(ESize::Heading3, true), bLow ? Dim : bHigh ? GoldLight : Cream)]
			+ SVerticalBox::Slot().AutoHeight()[bUnset ? SNullWidget::NullWidget : Label(Fmt(TEXT("UI.Person.Growth"), TEXT("X"), GrowthWord(G), TEXT("M"), S(Marks)), Sans(ESize::ExtraSmall), Dim)];
		const TSharedRef<SWidget> Framed = SNew(SBorder).BorderImage(FCoreStyle::Get().GetBrush("WhiteBrush")).BorderBackgroundColor(bHigh ? RedTab : Ink2).Padding(FMargin(12.f, 8.f))[Body];
		return TipLines(Framed, S(GetAttributeName(A)), { Fmt(TEXT("UI.Person.AttrTip"), TEXT("V"), XWText::Num(V, 1), TEXT("G"), XWText::Num(G, 2)) });
	}

	TSharedRef<SWidget> AttrsBlock(const FXWWorld& Wd, const FWho& Who, FPanelState& St, bool bProtagForm)
	{
		const FPerson& P = *Who.P;
		int32 Hi = 0, Lo = 0;
		for (int32 A = 1; A < static_cast<int32>(EAttribute::Num); ++A)
		{
			if (P.GetEffectiveAttribute(static_cast<EAttribute>(A)) > P.GetEffectiveAttribute(static_cast<EAttribute>(Hi))) { Hi = A; }
			if (P.GetEffectiveAttribute(static_cast<EAttribute>(A)) < P.GetEffectiveAttribute(static_cast<EAttribute>(Lo))) { Lo = A; }
		}
		TSharedRef<SHorizontalBox> Cells = SNew(SHorizontalBox);
		for (int32 A = 0; A < static_cast<int32>(EAttribute::Num); ++A)
		{
			Cells->AddSlot().FillWidth(1.f).Padding(A > 0 ? 8.f : 0.f, 0.f, 0.f, 0.f)[AttrCell(P, static_cast<EAttribute>(A), A == Hi, A == Lo && Lo != Hi, Who.bChild)];
		}
		TSharedRef<SVerticalBox> V = SNew(SVerticalBox) + SVerticalBox::Slot().AutoHeight()[Cells];
		// 擅长：四类与档（倍数在悬停）
		FText BestApt;
		if (!Who.bChild)
		{
			TSharedRef<SHorizontalBox> Apt = SNew(SHorizontalBox) + SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)[Txt(T(TEXT("UI.Person.Aptitude")), ESize::S, Dim)];
			EAptitudeGrade BestG = EAptitudeGrade::Num;
			for (int32 C = 0; C < static_cast<int32>(EGearClass::Num); ++C)
			{
				const EAptitudeGrade G = XWAptitude::GetGrade(Wd, Who.H, static_cast<EGearClass>(C));
				const FText Item = Fmt(TEXT("UI.Person.AptItem"), TEXT("Class"), S(GetGearClassName(static_cast<EGearClass>(C))), TEXT("G"), S(GetAptitudeGradeId(G)));
				if (G < BestG) { BestG = G; BestApt = Item; }
				Apt->AddSlot().AutoWidth().VAlign(VAlign_Center).Padding(12.f, 0.f, 0.f, 0.f)
				[TipLines(Txt(Item, ESize::M, G <= EAptitudeGrade::A ? GoldLight : XWTheme::Text), Item, { Fmt(TEXT("UI.Person.AptTip"), TEXT("N"), XWText::Num(XWAptitude::GetScore(Wd, Who.H, static_cast<EGearClass>(C)), 0)) })];
			}
			V->AddSlot().AutoHeight().Padding(0.f, 10.f, 0.f, 0.f)[Apt];
		}
		// 性格：型与主导，悬停出功能栈与平时 / 压力下；12 岁定型以前不显示
		FText TypeLine;
		if (!Who.bChild)
		{
			TypeLine = Fmt(TEXT("UI.Person.Personality"), TEXT("Type"), S(P.Personality.Type.ToString()));
			V->AddSlot().AutoHeight().Padding(0.f, 8.f, 0.f, 0.f)
			[TipLines(Row({ Txt(TypeLine, ESize::M), Txt(S(XWPersonality::DescribeDominant(P.Personality, false)), ESize::S, Dim) }), TypeLine,
				{ S(XWPersonality::DescribeStack(P.Personality)), Fmt(TEXT("UI.Person.Stress"), TEXT("X"), S(XWPersonality::DescribeDominant(P.Personality, true))) })];
		}
		// 熟手
		TArray<FText> Adept;
		for (const FInterestDef& D : XWInterests::GetAll())
		{
			if (XWInterests::IsAdept(Wd, Who.H, D.Id)) { Adept.Add(S(D.Name)); }
		}
		if (Adept.Num() > 0)
		{
			const FPersonHandle Mentor = XWEntry::GetMentor(Wd, Who.H);
			TArray<FText> Tip;
			if (Mentor.IsSet()) { Tip.Add(Fmt(TEXT("UI.Person.Mentor"), TEXT("Name"), DisplayName(Wd, Mentor))); }
			V->AddSlot().AutoHeight().Padding(0.f, 6.f, 0.f, 0.f)[TipLines(Txt(Fmt(TEXT("UI.Person.Adept"), TEXT("X"), Join(Adept, *XWText::Str(TEXT("Common.ListSep"))))), T(TEXT("UI.Person.AdeptTitle")), Tip)];
		}
		const FText Concl = Who.bChild
			? Fmt(TEXT("UI.Person.AttrsChild"), TEXT("N"), XWText::Int(FMath::Max(0, XWLifeStage::GetAdultAge() - P.Age)))
			: Hi == Lo ? T(TEXT("UI.Person.AttrsEven"))   // 四维一样高时不写「长于某，短于某」
			: Fmt(TEXT("UI.Person.AttrsConcl"), TEXT("Hi"), S(GetAttributeName(static_cast<EAttribute>(Hi))), TEXT("Lo"), S(GetAttributeName(static_cast<EAttribute>(Lo))));
		return SNew(SConclusionFold).Icon(TEXT("icon/ic-person")).Title(T(bProtagForm ? TEXT("UI.Person.AttrsProtag") : TEXT("UI.Person.Attrs"))).Conclusion(Concl)
			.Summary(Who.bChild ? FText::GetEmpty() : Join({ TypeLine, BestApt })).OpenFlag(Flag(St, TEXT("Attrs"), !bProtagForm))[V];   // 主角第一次只展开「神性与权能」
	}

	/** R9 晋升：下一阶要查的一项一行（满足打勾、不满足写「需要：……」），不写门槛与算式 */
	TSharedRef<SWidget> PromotionBlock(const FXWWorld& Wd, const FWho& Who, FPanelState& St)
	{
		TArray<XWSequence::FPromotionGate> Gates;
		const ESequenceRank Next = XWSequence::GetPromotionGates(Wd, Who.H, Gates);
		const FText Title = Next == ESequenceRank::Num ? T(TEXT("UI.Person.Promotion")) : Fmt(TEXT("UI.Person.PromotionTo"), TEXT("From"), RankName(Who.Rank), TEXT("To"), RankName(Next));
		TSharedRef<SVerticalBox> V = SNew(SVerticalBox);
		TArray<FText> Missing;
		// 三个词：神性 · 理性容量 · 恩赐
		const float Cap = Who.P->ReasonCapacity;
		const FText CapWord = T(Cap >= 2100.f ? TEXT("UI.Person.CapHigh") : Cap >= 800.f ? TEXT("UI.Person.CapMid") : TEXT("UI.Person.CapLow"));
		V->AddSlot().AutoHeight().Padding(0.f, 0.f, 0.f, 8.f)
		[Row({ TermKey(TEXT("Divinity")), Txt(T(Who.P->GetHeldDivinity() >= Who.P->GetDivinityCeiling() ? TEXT("UI.Person.Full") : TEXT("UI.Person.NotFull"))),
			TermKey(TEXT("Reason")), TipLines(Txt(CapWord), T(TEXT("UI.Person.Term.Reason")), { XWText::Num(Cap, 0) }),
			TermKey(TEXT("Boon")), Txt(T(Who.P->Boons.Num() > 0 ? TEXT("UI.Person.Have") : TEXT("UI.Person.HaveNot"))) }, 10.f)];
		for (const XWSequence::FPromotionGate& G : Gates)
		{
			FText Ln;
			FText Need;
			const FString Id = G.Id.ToString();
			if (G.Id == FName(TEXT("Fruit"))) { Ln = Fmt(TEXT("UI.Person.GateFruit"), TEXT("Rank"), RankName(Next)); }
			else if (G.Id == FName(TEXT("Gazed"))) { Ln = Fmt(TEXT("UI.Person.GateGazed"), TEXT("God"), GodName(G.God)); }
			else { Ln = KeyOr(TEXT("UI.Person.Gate") + Id, TEXT("UI.Person.GateOther")); }
			if (!G.bMet)
			{
				if (G.Id == FName(TEXT("Divinity")) && G.Years > 0.f) { Need = Fmt(TEXT("UI.Person.NeedYears"), TEXT("N"), XWText::Int(FMath::CeilToInt(G.Years))); }
				else if (G.Id == FName(TEXT("Serve"))) { Need = Fmt(TEXT("UI.Person.NeedServe"), TEXT("N"), XWText::Int(G.Missing)); }
				else { Need = KeyOr(TEXT("UI.Person.Need") + Id, TEXT("UI.Person.NeedOther")); }
				Missing.Add(Ln);
			}
			TSharedRef<SWidget> L = Row({ Label(S(G.bMet ? TEXT("✓") : TEXT("·")), Sans(ESize::M, true), G.bMet ? Good : Dim), Txt(Ln, ESize::M, G.bMet ? XWTheme::Text : Cream) });
			if (!G.bMet) { L = Row({ L, Txt(Need, ESize::S, Bad) }, 14.f); }
			if (G.Id == FName(TEXT("Divinity")) && !G.bMet && G.Years > 0.f) { L = TipLines(L, Ln, { T(TEXT("UI.Person.Estimate")) }); }
			V->AddSlot().AutoHeight().Padding(0.f, 3.f)[L];
		}
		// 理性之叶：还差几件（人身上的需求，读爱好与需求，同 XWTastes::GetNeeds）
		if (Next != ESequenceRank::Num)
		{
			FPersonNeeds Needs;
			XWTastes::GetNeeds(Wd, Who.H, Needs);
			const bool bMet = Needs.Promotion.Missing <= 0;
			const FText Ln = T(TEXT("UI.Person.GateLeaves"));
			TSharedRef<SWidget> L = Row({ Label(S(bMet ? TEXT("✓") : TEXT("·")), Sans(ESize::M, true), bMet ? Good : Dim), Txt(Ln, ESize::M, bMet ? XWTheme::Text : Cream) });
			if (!bMet)
			{
				L = Row({ L, Txt(Fmt(TEXT("UI.Person.NeedLeaves"), TEXT("N"), XWText::Int(Needs.Promotion.Missing), TEXT("Tier"), S(GetAppeasementTierName(Needs.Promotion.MinTier))), ESize::S, Bad) }, 14.f);
				Missing.Add(Ln);
			}
			V->AddSlot().AutoHeight().Padding(0.f, 3.f)[L];
		}
		if (Next == ESequenceRank::Num) { V->AddSlot().AutoHeight()[Txt(T(TEXT("UI.Person.PromotionNone")), ESize::M, Dim)]; }
		const FText Concl = Missing.Num() == 0 && Next != ESequenceRank::Num ? T(TEXT("UI.Person.PromotionReady")) : Missing.Num() > 0 ? Fmt(TEXT("UI.Person.PromotionNeed"), TEXT("X"), Join(Missing, *XWText::Str(TEXT("Common.ListSep")))) : FText::GetEmpty();
		return SNew(SConclusionFold).Icon(TEXT("alert/promote")).Title(Title).Conclusion(Concl).OpenFlag(Flag(St, TEXT("Promotion"), false))
			.Jump(JumpLink(T(TEXT("UI.Person.ToStars")), []() { XWC3Court::OpenStarChart(); }))[V];
	}

	/** R10 装备与术式 */
	TSharedRef<SWidget> GearBlock(const FXWWorld& Wd, const FWho& Who, FPanelState& St)
	{
		const FPerson& P = *Who.P;
		TSharedRef<SVerticalBox> V = SNew(SVerticalBox);
		TArray<FText> GearNames;
		for (int32 I = 0; I < FPerson::EquipSlotCount; ++I)
		{
			const FItemHandle It = P.EquipSlots[I];
			const FText GearLine = It.IsSet() ? S(XWItems::Describe(Wd, It)) : T(TEXT("UI.Person.EmptySlot"));
			if (It.IsSet()) { GearNames.Add(GearLine); }
			V->AddSlot().AutoHeight().Padding(0.f, 2.f)[Txt(GearLine, ESize::M, It.IsSet() ? XWTheme::Text : Dim)];
		}
		// 术式：各槽名、空槽
		TArray<FText> Skills;
		int32 Empty = 0;
		for (int32 I = 0; I < FPerson::SkillSlotCount; ++I)
		{
			if (P.SkillSlots[I].IsNone()) { ++Empty; Skills.Add(T(TEXT("UI.Person.EmptySlot"))); }
			else { Skills.Add(SkillName(P.SkillSlots[I])); }
		}
		V->AddSlot().AutoHeight().Padding(0.f, 6.f, 0.f, 0.f)[Row({ Txt(T(TEXT("UI.Person.Skills")), ESize::S, Dim), Txt(Join(Skills)) })];
		if (P.bSkillsSealed) { V->AddSlot().AutoHeight()[Txt(T(TEXT("UI.Person.Sealed")), ESize::S, Bad)]; }
		// 私囊：身上的理性之叶与金币
		TArray<FItemHandle> Held;
		XWItems::GetHeldBy(Wd, Who.H, Held);
		const float Coins = XWHoldings::Get(Wd, XWYogAbilities::PurseOf(Wd, Who.H), EYieldType::Gold);
		V->AddSlot().AutoHeight().Padding(0.f, 6.f, 0.f, 0.f)[Row({ TermKey(TEXT("Purse")), Txt(Fmt(TEXT("UI.Person.PurseLine"), TEXT("N"), XWText::Int(Held.Num()), TEXT("Gold"), XWText::Int(FMath::RoundToInt(Coins)))) })];
		// 天使：绑的神迹与异化
		if (!P.BoundWonder.IsNone())
		{
			V->AddSlot().AutoHeight().Padding(0.f, 4.f, 0.f, 0.f)[Txt(Fmt(TEXT("UI.Person.Wonder"), TEXT("X"), KeyOr(TEXT("Wonders.") + P.BoundWonder.ToString() + TEXT(".Name"), TEXT("UI.Person.Unknown"))))];
		}
		if (!P.Mutation.IsNone())
		{
			V->AddSlot().AutoHeight()[Txt(Fmt(TEXT("UI.Person.Mutation"), TEXT("X"), KeyOr(TEXT("Mutations.") + P.Mutation.ToString() + TEXT(".Name"), TEXT("UI.Person.Unknown"))))];
		}
		const FText Concl = Empty > 0 ? Fmt(TEXT("UI.Person.SkillsEmpty"), TEXT("N"), XWText::Int(Empty)) : T(TEXT("UI.Person.SkillsFull"));
		return SNew(SConclusionFold).Icon(TEXT("city/line-Smithing")).Title(T(TEXT("UI.Person.Gear"))).Conclusion(Concl).Summary(Join(GearNames)).OpenFlag(Flag(St, TEXT("Gear"), false))[V];
	}

	/** R11 身体 */
	TSharedRef<SWidget> BodyBlock(const FXWWorld& Wd, const FWho& Who, FPanelState& St)
	{
		const FPerson& P = *Who.P;
		const float Life = XWAging::GetLifespan(Wd, Who.H, P);
		const bool bOld = Life > 0.f && P.Age >= Life * 0.75f;
		const FText Wound = T(P.WoundedTroops > 0.f || P.bIncapacitated ? TEXT("UI.Person.Wounded") : TEXT("UI.Person.Unhurt"));
		const FText Age = T(Life < 0.f ? TEXT("UI.Person.Ageless") : bOld ? TEXT("UI.Person.Old") : TEXT("UI.Person.Prime"));
		const FText Lost = P.LifespanLost > 0.f ? Fmt(TEXT("UI.Person.LifeLost"), TEXT("N"), XWText::Int(FMath::RoundToInt(P.LifespanLost))) : T(TEXT("UI.Person.LifeNotLost"));
		TSharedRef<SVerticalBox> V = SNew(SVerticalBox)
			+ SVerticalBox::Slot().AutoHeight()[Txt(Join({ Wound, Age, Lost }))];
		return SNew(SConclusionFold).Icon(TEXT("icon/ic-shield")).Title(T(TEXT("UI.Person.Body"))).Conclusion(Join({ Wound, Age })).Summary(Lost).OpenFlag(Flag(St, TEXT("Body"), false))[V];
	}

	/** R13 主角的「神性与权能」（样张第十一屏 .chk）：国库一行；三种权能与术式一行一个，左边状态小图、右边说明；末行犹格的不满 +「神谕 ›」 */
	TSharedRef<SWidget> PowersBlock(const FXWWorld& Wd, const FWho& Who, FPanelState& St)
	{
		TArray<TPair<FName, float>> By;
		const float Div = XWHoldings::Get(Wd, FHolder::Treasury(Who.Yog), EYieldType::Divinity);
		const float Year = XWHoldings::GetYearFlow(Wd, FHolder::Treasury(Who.Yog), EYieldType::Divinity, (Wd.GetCurrentTurn() - 1) / FMath::Max(1, XWParams::Get<FAgingParams>().TurnsPerYear), By);   // 上一个结完的年：和顶栏、年报同一个数
		// 名词只出一次：虚线套在「神性（国库）」上，不写成「神性 神性（国库）300」
		TSharedRef<SVerticalBox> V = SNew(SVerticalBox)
			+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 0.f, 0.f, 4.f)
			[
				SNew(SHorizontalBox)
				+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)[Term(T(TEXT("UI.Person.TreasuryLabel")), T(TEXT("UI.Person.Term.Treasury.Tip")))]
				+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(10.f, 0.f, 0.f, 0.f)[Label(XWText::Int(FMath::RoundToInt(Div)), Sans(ESize::L, true), GodLight)]
				+ SHorizontalBox::Slot().FillWidth(1.f)[SNullWidget::NullWidget]
				+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)[Txt(Fmt(TEXT("UI.Person.ThisYearFlow"), TEXT("Y"), XWText::Signed(Year)), ESize::S, Dim)]
			];
		auto Chk = [&V](ECheck K, const FText& Name, const FText& Note, bool bNoteBad)
		{
			V->AddSlot().AutoHeight()
			[
				SNew(SBox).MinDesiredHeight(34.f).VAlign(VAlign_Center)
				[
					SNew(SHorizontalBox)
					+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(0.f, 0.f, 10.f, 0.f)[CheckMark(K, 20.f)]
					+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)[Txt(Name, ESize::M, K == ECheck::Ok ? GodLight : XWTheme::Text)]
					+ SHorizontalBox::Slot().FillWidth(1.f).HAlign(HAlign_Right).VAlign(VAlign_Center).Padding(14.f, 0.f, 0.f, 0.f)[Label(Note, Sans(ESize::S), bNoteBad ? Bad : Dim, true)]
				]
			];
			V->AddSlot().AutoHeight()[SNew(SBox).HeightOverride(1.f)[SNew(SImage).Image(FCoreStyle::Get().GetBrush("WhiteBrush")).ColorAndOpacity(FSlateColor(Line2))]];
		};
		// 无所不知：看地方不花，一年一处（同权能栏）
		{
			const bool bOk = XWYogAbilities::IsUnlocked(Wd, EYogAbility::Omniscience);
			const bool bSeen = Wd.YogAbilities.PresenceTile != INDEX_NONE;
			Chk(bOk ? ECheck::Ok : ECheck::No, S(GetYogAbilityName(EYogAbility::Omniscience)),
				bOk ? XWText::Get(bSeen ? TEXT("UI.Menu.SeenThisYear") : TEXT("UI.Powers.PlaceFree")) : T(TEXT("UI.Person.PowerLocked")), !bOk);
		}
		// 无处不在：本年首次免费 / 神性 N
		{
			const bool bOk = XWYogAbilities::IsUnlocked(Wd, EYogAbility::Omnipresence);
			const float Cost = XWYogAbilities::GetCost(Wd, EYogAbility::Omnipresence);
			Chk(bOk ? ECheck::Ok : ECheck::No, S(GetYogAbilityName(EYogAbility::Omnipresence)),
				!bOk ? T(TEXT("UI.Person.PowerLocked")) : Cost <= 0.f ? XWText::Get(TEXT("UI.Menu.FirstFree")) : Fmt(TEXT("UI.Menu.Divinity"), TEXT("N"), XWText::Int(FMath::RoundToInt(Cost))), !bOk);
		}
		// 万门归一：禁制、国库（同权能栏的写法）
		FText GatesNote;
		bool bGatesOk = false;
		{
			const FUltimateDef* U = XWUltimates::FindForPath(XWSequence::GetPathwayOf(Wd, Who.H));
			const EUltimateResult R = XWUltimates::CheckReady(Wd, Who.H);
			const int32 UCost = U ? FMath::RoundToInt(U->Cost) : 0;
			const FText CostLine = Fmt(TEXT("UI.Person.PowerCost"), TEXT("N"), XWText::Int(UCost));
			bGatesOk = R == EUltimateResult::Ok;
			GatesNote = bGatesOk ? CostLine
				: R == EUltimateResult::Sealed ? Join({ XWText::Get(TEXT("UI.Powers.NeedUnsealed")), CostLine })
				: R == EUltimateResult::NoDivinity ? Fmt(TEXT("UI.Powers.NeedDivinity"), TEXT("N"), XWText::Int(UCost))
				: KeyOr(TEXT("UI.AllGates.Why.") + FString(GetUltimateResultId(R)), TEXT("UI.Person.PowerLocked"));
			const FText UName = U ? XWText::Get(*FString::Printf(TEXT("Ultimates.%s.Name"), *U->Id.ToString())) : S(GetYogAbilityName(EYogAbility::AllGates));   // 大招表里的名字
			Chk(bGatesOk ? ECheck::Ok : ECheck::No, UName, GatesNote, !bGatesOk);
		}
		// 术式：被封写原因
		Chk(Who.P->bSkillsSealed ? ECheck::No : ECheck::Ok, T(TEXT("UI.Person.Skills")), Who.P->bSkillsSealed ? T(TEXT("UI.Person.SealedNote")) : FText::GetEmpty(), Who.P->bSkillsSealed);
		const float Dis = XWOracles::GetDispleasure(Wd), Full = FMath::Max(1.f, XWOracles::GetDispleasureFull());
		const FText DisWord = T(Dis < Full * 0.25f ? TEXT("UI.Person.Displeasure0") : Dis < Full * 0.5f ? TEXT("UI.Person.Displeasure1") : Dis < Full * 0.75f ? TEXT("UI.Person.Displeasure2") : TEXT("UI.Person.Displeasure3"));
		V->AddSlot().AutoHeight().Padding(0.f, 6.f, 0.f, 0.f)
		[
			SNew(SHorizontalBox)
			+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)[Txt(T(TEXT("UI.Person.Displeasure")), ESize::M, Dim)]
			+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(10.f, 0.f, 0.f, 0.f)[Txt(DisWord, ESize::M, Dis >= Full * 0.5f ? Bad : Cream, true)]
			+ SHorizontalBox::Slot().FillWidth(1.f)[SNullWidget::NullWidget]
			+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)[JumpLink(T(TEXT("UI.Person.ToOracle")), []() { XWC3Oracle::ShowOverlay(); })]
		];
		TArray<FText> Sum;
		if (!bGatesOk) { Sum.Add(Join({ S(GetYogAbilityName(EYogAbility::AllGates)), GatesNote }, TEXT(" "))); }
		Sum.Add(Join({ T(TEXT("UI.Person.Displeasure")), DisWord }, TEXT(" ")));
		return SNew(SConclusionFold).Icon(TEXT("city/y-div")).Title(T(TEXT("UI.Person.Powers"))).Conclusion(Fmt(TEXT("UI.Person.TreasuryShort"), TEXT("N"), XWText::Int(FMath::RoundToInt(Div))))
			.Summary(Join(Sum)).OpenFlag(Flag(St, TEXT("Powers"), true))[V];
	}

	TSharedRef<SWidget> TalentPage(const FXWWorld& Wd, const FWho& Who, FPanelState& St)
	{
		TSharedRef<SVerticalBox> V = SNew(SVerticalBox);
		auto Add = [&V](const TSharedRef<SWidget>& W) { V->AddSlot().AutoHeight().Padding(0.f, 0.f, 0.f, 8.f)[W]; };
		if (Who.Dead)
		{
			Add(Txt(Fmt(TEXT("UI.Person.DeadTalent"), TEXT("Rank"), RankName(Who.Rank)), ESize::M, Dim));
			return V;
		}
		if (Who.bProtag) { Add(PowersBlock(Wd, Who, St)); Add(AttrsBlock(Wd, Who, St, true)); return V; }
		Add(AttrsBlock(Wd, Who, St, false));
		if (!Who.bChild) { Add(PromotionBlock(Wd, Who, St)); Add(GearBlock(Wd, Who, St)); Add(BodyBlock(Wd, Who, St)); }
		return V;
	}

	// ------------------------------------------------------------------ 人心页

	/** 心声里会说出来的显眼经历（`Voice.Exp.<经历 Id>`），同样近的取靠前的 */
	const TCHAR* const VoiceExperiences[] = { TEXT("LostSoulmate"), TEXT("LostHome"), TEXT("Jailed"), TEXT("Stripped"), TEXT("Rescued"), TEXT("Rescuer"),
		TEXT("SlewMonster"), TEXT("Crowned"), TEXT("InheritedFief"), TEXT("HadChild") };

	/** 近 `InnerVoiceExpYears` 年里最近的一段显眼经历那一句；没有就空 */
	FText ExperienceVoice(const FXWWorld& Wd, const FPerson& P)
	{
		const int32 Now = Wd.GetCurrentTurn();
		const int32 Years = XWParams::Get<FYogAbilityParams>().InnerVoiceExpYears;
		const FExperienceSegment* Best = nullptr;
		const TCHAR* BestId = nullptr;
		for (const TCHAR* Id : VoiceExperiences)
		{
			const FExperienceSegment* S = P.Experiences.FindLast(FName(Id));
			if (S && Now - S->LastTurn <= Years && (!Best || S->LastTurn > Best->LastTurn)) { Best = S; BestId = Id; }
		}
		if (!Best) { return FText::GetEmpty(); }
		const FString Key = FString(TEXT("Voice.Exp.")) + BestId;
		if (!XWText::Has(*Key)) { return FText::GetEmpty(); }
		return Best->Other.IsSet() ? Fmt(*Key, TEXT("Name"), DisplayName(Wd, Best->Other)) : T(*Key);
	}

	/** 心声一句：恩怨、爱慕、较劲、欲望里到线的最强一项；都没有就说近几年的显眼经历；再没有就照他的十六型吐槽一句（两句按年轮换） */
	FText VoiceLine(const FXWWorld& Wd, FPersonHandle H, const FInnerView& V)
	{
		const float Threshold = XWParams::Get<FYogAbilityParams>().InnerVoiceLine;
		float Best = 0.f;
		FText Ln;
		auto Try = [&](float X, const TCHAR* Key, FPersonHandle Who)
		{
			if (X >= Threshold && X > Best && Who.IsSet() && XWText::Has(Key)) { Best = X; Ln = Fmt(Key, TEXT("Name"), DisplayName(Wd, Who)); }
		};
		Try(V.GrudgeValue, TEXT("Voice.Grudge"), V.Grudge);
		Try(V.LoveValue, TEXT("Voice.Love"), V.Love);
		Try(V.EnvyValue, TEXT("Voice.Envy"), V.Envy);
		Try(V.LustValue, TEXT("Voice.Lust"), V.Lust);
		if (!Ln.IsEmpty()) { return Ln; }
		if (const FPerson* P = Wd.GetEntities().FindPerson(H))
		{
			Ln = ExperienceVoice(Wd, *P);
			if (!Ln.IsEmpty()) { return Ln; }
			const FString Key = FString::Printf(TEXT("Voice.Type.%s.%d"), *P->Personality.Type.ToString(), Wd.GetCurrentTurn() % 2 + 1);
			if (!P->Personality.Type.IsNone() && XWText::Has(*Key)) { return T(*Key); }
		}
		return T(V.KingAffection >= 0.f ? TEXT("UI.Person.VoiceCalm") : TEXT("UI.Person.VoiceSour"));
	}

	TSharedRef<SWidget> VoiceBlock(const FXWWorld& Wd, const FWho& Who, FPanelState& St)
	{
		if (!Who.bRevealed)
		{
			// R15：正中一个紫燕尾钮「听心声」；不能听时灰着写原因
			FXWCommand C;
			C.Verb = ECommandVerb::YogLook;
			C.Target = Who.H;
			const FCommandResult Can = XWYogAbilities::Check(Wd, C);
			const FPersonHandle H = Who.H;
			TSharedRef<SWidget> Body = SNew(SVerticalBox)
				+ SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Center).Padding(0.f, 8.f)
				[
					SNew(SButtonC3).Kind(EButton::God).Text(T(TEXT("UI.Person.Listen"))).bEnabled(Can.bOk).Why(S(Can.Text))
					.OnClicked_Lambda([H]()
					{
						FXWCommand X; X.Verb = ECommandVerb::YogLook; X.Target = H;
						const FCommandResult R = XWC3Court::Issue(X);
						UE_LOG(LogXW, Log, TEXT("[XW.UI] YogLook: %s"), *R.Code);
						XWC3Person::Open(H, XWC3Person::EPage::Heart);
					})
				]
				+ SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Center)[Txt(T(TEXT("UI.Person.ListenCost")), ESize::S, Dim)];
			return SNew(SConclusionFold).Icon(TEXT("menu/listen")).Title(T(TEXT("UI.Person.Voice"))).Conclusion(T(TEXT("UI.Person.NotHeard"))).OpenFlag(Flag(St, TEXT("Voice"), true))[Body];
		}
		FInnerView View;
		XWYogAbilities::GetInnerView(Wd, Who.H, View);
		TArray<FInnerSecret> Secrets;
		XWYogAbilities::GetSecrets(Wd, Who.H, Secrets);
		const int32 Year = XWCourtDay::GetCalendarOfTurn(Wd, Wd.GetCurrentTurn()).Year;
		TSharedRef<SVerticalBox> V = SNew(SVerticalBox)
			+ SVerticalBox::Slot().AutoHeight()[Quote(VoiceLine(Wd, Who.H, View), true, 820.f)]
			+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 4.f, 0.f, 8.f)[Txt(Fmt(TEXT("UI.Person.VoiceTrue"), TEXT("N"), XWText::Int(Year)), ESize::S, Dim)];
		FText Concl = T(TEXT("UI.Person.VoiceNothing"));
		bool bDanger = false;
		for (int32 I = 0; I < Secrets.Num(); ++I)
		{
			const FInnerSecret& X = Secrets[I];
			const FString Kind = X.Kind.ToString();
			FText Ln;
			if (X.Kind == FName(TEXT("Skim"))) { Ln = Fmt(TEXT("UI.Person.SecretSkim"), TEXT("City"), CityName(X.City), TEXT("N"), XWText::Int(FMath::RoundToInt(X.Amount))); }
			else { Ln = KeyOr(TEXT("UI.Person.SecretLine.") + Kind, TEXT("UI.Person.SecretLine.Grudge")); }
			if (I == 0) { Concl = Ln.IsEmpty() ? Concl : Join({ KeyOr(TEXT("UI.Person.Secret.") + Kind, TEXT("UI.Person.Secret.Grudge")), X.Person.IsSet() ? DisplayName(Wd, X.Person) : CityName(X.City) }); bDanger = X.bDanger; }
			TSharedRef<SHorizontalBox> H = SNew(SHorizontalBox)
				+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)[SNew(SBox).WidthOverride(64.f)[Txt(KeyOr(TEXT("UI.Person.Secret.") + Kind, TEXT("UI.Person.Secret.Grudge")), ESize::M, X.bDanger ? Bad : Dim)]];
			if (X.Person.IsSet()) { H->AddSlot().AutoWidth().VAlign(VAlign_Center).Padding(0.f, 0.f, 10.f, 0.f)[XWC3Person::NameLink(X.Person, Sans(ESize::M))]; }
			H->AddSlot().FillWidth(1.f).VAlign(VAlign_Center)[Txt(Ln, ESize::M, X.bDanger ? Bad : XWTheme::Text)];
			V->AddSlot().AutoHeight().Padding(0.f, 3.f)
			[
				SNew(SBorder).BorderImage(FCoreStyle::Get().GetBrush("WhiteBrush")).BorderBackgroundColor(X.bDanger ? RedDark : XWTheme::Panel2).Padding(FMargin(10.f, 6.f))[H]
			];
		}
		return SNew(SConclusionFold).Icon(TEXT("menu/listen")).Title(T(TEXT("UI.Person.Voice"))).Conclusion(Concl).bDanger(bDanger)
			.Summary(Join({ T(TEXT("UI.Person.Heard")), Fmt(TEXT("UI.Person.SecretsN"), TEXT("N"), XWText::Int(Secrets.Num())) }))
			.OpenFlag(Flag(St, TEXT("Voice"), true))[V];
	}

	/** R16 对吾神与本国：尊敬 · 畏惧 · 恨 · 恩 留数字；听令一词、来由放悬停 */
	TSharedRef<SWidget> RegardBlock(const FXWWorld& Wd, const FWho& Who, FPanelState& St)
	{
		const FNetNode Me = FNetNode::Of(Who.H), King = FNetNode::Of(Who.King);
		const float Respect = XWNetwork::Get(Wd, Me, TEXT("Respect"), King), Fear = XWNetwork::Get(Wd, Me, TEXT("Fear"), King);
		const float Hate = XWNetwork::Get(Wd, Me, TEXT("Hatred"), King), Grace = XWNetwork::Get(Wd, Me, TEXT("Gratitude"), King);
		const float Will = XWAuthority::GetWill(Wd, Who.H, Who.Yog);
		const FText WillWord = T(Will >= 30.f ? TEXT("UI.Person.Will3") : Will >= 0.f ? TEXT("UI.Person.Will2") : Will >= -30.f ? TEXT("UI.Person.Will1") : TEXT("UI.Person.Will0"));
		const FWillParts Parts = XWAuthority::GetWillParts(Wd, Who.H, Who.Yog);
		TArray<FText> WillTip;
		auto Part = [&WillTip](const TCHAR* Key, float V) { if (FMath::Abs(V) >= 0.5f) { WillTip.Add(Fmt(Key, TEXT("V"), XWText::Signed(V))); } };
		Part(TEXT("UI.Person.WillGrace"), Parts.Grace); Part(TEXT("UI.Person.WillDread"), Parts.Dread); Part(TEXT("UI.Person.WillHate"), -Parts.Hate);
		Part(TEXT("UI.Person.WillLegit"), Parts.Legitimacy); Part(TEXT("UI.Person.WillLoyal"), Parts.Loyalty); Part(TEXT("UI.Person.WillFaith"), Parts.Faith);
		Part(TEXT("UI.Person.WillLever"), Parts.Leverage); Part(TEXT("UI.Person.WillFavor"), -Parts.Favor); Part(TEXT("UI.Person.WillArrears"), -Parts.Arrears); Part(TEXT("UI.Person.WillHostage"), Parts.Hostage);
		auto Num = [](const TCHAR* Key, float V, const FLinearColor& Col) { return Row({ Txt(XWText::Get(Key), ESize::S, Dim), Label(XWText::Int(FMath::RoundToInt(V)), Sans(ESize::L, true), Col) }, 4.f); };
		TSharedRef<SVerticalBox> V = SNew(SVerticalBox)
			+ SVerticalBox::Slot().AutoHeight()[Row({ Num(TEXT("UI.Person.Respect"), Respect, Cream), Num(TEXT("UI.Person.Fear"), Fear, Cream), Num(TEXT("UI.Person.Hate"), Hate, Hate >= 30.f ? Bad : Cream), Num(TEXT("UI.Person.Grace"), Grace, Cream) }, 22.f)]
			+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 8.f, 0.f, 0.f)[Row({ TermKey(TEXT("Will")), TipLines(Txt(WillWord, ESize::M, Cream), T(TEXT("UI.Person.Term.Will")), WillTip) })];
		// 忠诚、认同、信仰（RelationKinds 的 Stance 组）
		const float Loyal = XWNetwork::Get(Wd, Me, TEXT("Loyalty"), King);
		const FNetNode Civ = FNetNode::Of(Who.Yog);
		const float Ident = XWNetwork::Get(Wd, Me, TEXT("Identification"), Civ);
		const bool bCitizen = XWNetwork::HasLabel(Wd, Me, TEXT("Citizen"), Civ);
		V->AddSlot().AutoHeight().Padding(0.f, 6.f, 0.f, 0.f)
		[Row({ TermKey(TEXT("Loyalty")), Txt(Degree(Loyal)), TermKey(TEXT("Identity")), Txt(Degree(Ident)), bCitizen ? TermKey(TEXT("Citizen")) : SNullWidget::NullWidget }, 10.f)];
		if (Who.P && Who.P->MainGod.IsSet())
		{
			const float Faith = XWNetwork::Get(Wd, Me, TEXT("Faith"), FNetNode::Of(Who.P->MainGod));
			V->AddSlot().AutoHeight().Padding(0.f, 6.f, 0.f, 0.f)[Row({ Txt(T(TEXT("UI.Person.Faith")), ESize::M, Dim), Txt(GodName(Who.P->MainGod), ESize::M, GodLight), Txt(Degree(Faith)) })];
		}
		const FText Concl = Fmt(TEXT("UI.Person.RegardConcl"), TEXT("A"), T(Fear > Respect ? TEXT("UI.Person.FearMore") : TEXT("UI.Person.RespectMore")), TEXT("W"), WillWord);
		return SNew(SConclusionFold).Icon(TEXT("icon/ic-crown")).Title(T(TEXT("UI.Person.Regard"))).Conclusion(Concl).bDanger(Hate >= 50.f)
			.Summary(Fmt(TEXT("UI.Person.RegardSum"), TEXT("R"), XWText::Int(FMath::RoundToInt(Respect)), TEXT("F"), XWText::Int(FMath::RoundToInt(Fear)), TEXT("H"), XWText::Int(FMath::RoundToInt(Hate)), TEXT("G"), XWText::Int(FMath::RoundToInt(Grace))))
			.OpenFlag(Flag(St, TEXT("Regard"), false))[V];
	}

	/** 一笔来源写成一行：「第 N 年 · 事由 · 情感 ±N」 */
	FText SourceLine(const FXWWorld& Wd, const FRelationSource& Src)
	{
		const FRelationKindDef* D = XWNetwork::FindKind(Src.Kind);
		const FString ReasonKey = TEXT("RelationReason.") + Src.Reason.ToString();
		const FText Reason = XWText::Has(*ReasonKey) ? XWText::Get(*ReasonKey) : S(Src.Reason.ToString());
		const FText What = D && D->bLabel ? KindName(Src.Kind) : Join({ KindName(Src.Kind), XWText::Signed(Src.Delta) }, TEXT(" "));
		return Fmt(TEXT("UI.Person.TieWhy"), TEXT("N"), XWText::Int(XWCourtDay::GetCalendarOfTurn(Wd, Src.Turn).Year), TEXT("Reason"), Reason, TEXT("What"), What);
	}

	struct FScoredTie { const FRelationTie* Tie; float Care; float Grudge; };

	/** R17 的一人一行：最强两种情感写词，左键展开最近几笔来由 */
	void AddTieRow(SVerticalBox& V, const FXWWorld& Wd, const FScoredTie& X, bool bFoe, FPanelState& St)
	{
		const FRelationTie& Tie = *X.Tie;
		const FPersonHandle O = Tie.Target.AsPerson();
		TArray<FText> Labels;
		for (const FName& L : Tie.Labels) { Labels.Add(KindName(L)); }
		// 最强两种情感写词
		TArray<const FRelationValue*> Vals;
		for (const FRelationValue& RV : Tie.Values)
		{
			const FRelationKindDef* D = XWNetwork::FindKind(RV.Kind);
			if (D && D->Module == ERelationModule::Emotion && RV.Value >= 5.f) { Vals.Add(&RV); }
		}
		Vals.Sort([](const FRelationValue& A, const FRelationValue& B) { return A.Value > B.Value; });
		TArray<FText> Emo;
		for (int32 I = 0; I < FMath::Min(2, Vals.Num()); ++I) { Emo.Add(Join({ KindName(Vals[I]->Kind), Degree(Vals[I]->Value) }, TEXT(""))); }
		const int32 Key = GetTypeHash(O);
		TSharedRef<SVerticalBox> Why = SNew(SVerticalBox);
		for (int32 I = Tie.Recent.Num() - 1, N = 0; I >= 0 && N < 4; --I, ++N) { Why->AddSlot().AutoHeight().Padding(30.f, 1.f, 0.f, 1.f)[Txt(SourceLine(Wd, Tie.Recent[I]), ESize::S, Dim)]; }
		if (Tie.Recent.Num() == 0) { Why->AddSlot().AutoHeight().Padding(30.f, 1.f)[Txt(T(TEXT("UI.Person.Empty")), ESize::S, Dim)]; }
		TSet<int32>* Opened = &St.OpenTies;
		TSharedRef<SWidget> Head = SNew(SBorder).BorderImage(FCoreStyle::Get().GetBrush("WhiteBrush")).BorderBackgroundColor(bFoe ? RedDark : XWTheme::Panel2).Padding(FMargin(10.f, 5.f))
			.OnMouseButtonDown_Lambda([Opened, Key](const FGeometry&, const FPointerEvent& E)
			{
				if (E.GetEffectingButton() != EKeys::LeftMouseButton) { return FReply::Unhandled(); }
				if (Opened->Contains(Key)) { Opened->Remove(Key); } else { Opened->Add(Key); }
				return FReply::Handled();
			})
			[
				SNew(SHorizontalBox)
				+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)[Portrait(TEXT("pframe"), bFoe ? Bad : Dim, 30.f)]
				+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(10.f, 0.f)[XWC3Person::NameLink(O, Sans(ESize::M, true))]
				+ SHorizontalBox::Slot().FillWidth(1.f).VAlign(VAlign_Center)[Txt(Join(Labels), ESize::S, Dim)]
				+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)[Txt(Join(Emo), ESize::M, bFoe ? Bad : XWTheme::Text)]
			];
		V.AddSlot().AutoHeight().Padding(0.f, 2.f)
		[
			SNew(SVerticalBox)
			+ SVerticalBox::Slot().AutoHeight()[Head]
			+ SVerticalBox::Slot().AutoHeight()[SNew(SBox).Visibility_Lambda([Opened, Key]() { return Opened->Contains(Key) ? EVisibility::Visible : EVisibility::Collapsed; })[Why]]
		];
	}

	/** R17 的其余：同僚（同一机构）· 同乡（同一出生城）· 其他，只列名；返回列了几个人 */
	int32 AddRestGroups(const TSharedRef<SVerticalBox>& V, const FXWWorld& Wd, const FWho& Who, const TArray<FScoredTie>& Foes, const TArray<FScoredTie>& Friends, const TArray<FScoredTie>& Rest)
	{
		TArray<FText> Peers, Towns, Others;
		TArray<FName> MyInst;
		{
			TArray<const FOfficeDef*> Offs;
			XWOffices::GetOffices(Wd, Who.H, Offs);
			for (const FOfficeDef* O : Offs) { if (O && !O->Institution.IsNone()) { MyInst.AddUnique(O->Institution); } }
		}
		auto Bucket = [&](const FRelationTie* Tie)
		{
			const FPersonHandle O = Tie->Target.AsPerson();
			const FText Name = DisplayName(Wd, O);
			for (FName I : MyInst) { if (XWOffices::ServesIn(Wd, O, I)) { Peers.Add(Name); return; } }
			if (XWEntry::AreTownsfolk(Wd, Who.H, O)) { Towns.Add(Name); return; }
			Others.Add(Name);
		};
		for (int32 I = 5; I < Foes.Num(); ++I) { Bucket(Foes[I].Tie); }
		for (int32 I = 8; I < Friends.Num(); ++I) { Bucket(Friends[I].Tie); }
		for (const FScoredTie& X : Rest) { Bucket(X.Tie); }
		const int32 RestN = Peers.Num() + Towns.Num() + Others.Num();
		if (RestN > 0)
		{
			auto Group = [V](const TCHAR* Key, const TArray<FText>& Names)
			{
				if (Names.Num() == 0) { return; }
				TArray<FText> Cut = Names;
				if (Cut.Num() > 12) { Cut.SetNum(12); Cut.Add(Fmt(TEXT("UI.Person.AndMore"), TEXT("N"), XWText::Int(Names.Num() - 12))); }
				V->AddSlot().AutoHeight().Padding(0.f, 3.f)[Row({ Txt(XWText::Get(Key), ESize::S, Dim), Label(Join(Cut, *XWText::Str(TEXT("Common.ListSep"))), Sans(ESize::S), XWTheme::Text, true, 760.f) })];
			};
			V->AddSlot().AutoHeight().Padding(0.f, 8.f, 0.f, 2.f)[Txt(Fmt(TEXT("UI.Person.RestN"), TEXT("N"), XWText::Int(RestN)), ESize::S, Gold)];
			Group(TEXT("UI.Person.Peers"), Peers);
			Group(TEXT("UI.Person.Towns"), Towns);
			Group(TEXT("UI.Person.Others"), Others);
		}
		return RestN;
	}

	/** R17 亲近与仇怨：仇在上（U7），一人一行，左键展开来由；其余按同僚 · 同乡 · 其他分组 */
	TSharedRef<SWidget> TiesBlock(const FXWWorld& Wd, const FWho& Who, FPanelState& St)
	{
		const FRelationBook* Book = XWNetwork::FindBook(Wd, FNetNode::Of(Who.H));
		TArray<FScoredTie> Foes, Friends, Rest;
		if (Book)
		{
			for (const FRelationTie& Tie : Book->Ties)
			{
				if (Tie.Target.Kind != ENetNodeKind::Person) { continue; }
				const FPersonHandle O = Tie.Target.AsPerson();
				const float G = XWBonds::GetGrudge(Wd, Who.H, O), C = XWBonds::GetCare(Wd, Who.H, O);
				if (G >= 20.f && G >= C) { Foes.Add({ &Tie, C, G }); }
				else if (C >= 20.f) { Friends.Add({ &Tie, C, G }); }
				else { Rest.Add({ &Tie, C, G }); }
			}
		}
		Foes.StableSort([](const FScoredTie& A, const FScoredTie& B) { return A.Grudge > B.Grudge; });
		Friends.StableSort([](const FScoredTie& A, const FScoredTie& B) { return A.Care > B.Care; });
		TSharedRef<SVerticalBox> V = SNew(SVerticalBox);
		int32 Shown = 0;
		for (int32 I = 0; I < FMath::Min(5, Foes.Num()); ++I) { AddTieRow(*V, Wd, Foes[I], true, St); ++Shown; }
		for (int32 I = 0; I < FMath::Min(8, Friends.Num()); ++I) { AddTieRow(*V, Wd, Friends[I], false, St); ++Shown; }
		const int32 RestN = AddRestGroups(V, Wd, Who, Foes, Friends, Rest);
		if (Shown == 0 && RestN == 0) { V->AddSlot().AutoHeight()[Txt(T(TEXT("UI.Person.Empty")), ESize::M, Dim)]; }
		FText Concl;
		if (Foes.Num() > 0) { Concl = Fmt(TEXT("UI.Person.WorstFoe"), TEXT("Name"), DisplayName(Wd, Foes[0].Tie->Target.AsPerson())); }
		return SNew(SConclusionFold).Icon(TEXT("alert/faction")).Title(T(Who.Dead ? TEXT("UI.Person.TiesDead") : TEXT("UI.Person.Ties"))).Conclusion(Concl).bDanger(Foes.Num() > 0)
			.Summary(Foes.Num() + Friends.Num() + RestN == 0 ? T(TEXT("UI.Person.Empty"))   // 人数全 0 写「没有记录」（R17）
				: Fmt(TEXT("UI.Person.TiesSum"), TEXT("F"), XWText::Int(Foes.Num()), TEXT("C"), XWText::Int(Friends.Num()), TEXT("R"), XWText::Int(RestN)))
			.OpenFlag(Flag(St, TEXT("Ties"), Who.bProtag))[V];   // 主角人心页没有心声块：默认展开第一块
	}

	/** R18 家人：一行摘要 +「族谱 ›」 */
	TSharedRef<SWidget> FamilyBlock(const FXWWorld& Wd, const FWho& Who, FPanelState& St)
	{
		const FPersonHandle F = XWKin::GetFather(Wd, Who.H), M = XWKin::GetMother(Wd, Who.H), Sp = XWKin::GetSpouse(Wd, Who.H);
		TArray<FPersonHandle> Kids;
		XWKin::GetChildren(Wd, Who.H, Kids);
		const FNetNode Fam = XWFamily::GetFamily(Wd, Who.H);
		const FNetOrganization* Org = XWNetwork::FindOrganization(Wd, Fam);
		TArray<FText> Parts;
		if (Who.P && Who.P->BirthCity.IsSet()) { Parts.Add(Fmt(TEXT("UI.Person.BornIn"), TEXT("City"), CityName(Who.P->BirthCity))); }
		if (F.IsSet()) { Parts.Add(Fmt(TEXT("UI.Person.FatherIs"), TEXT("Name"), DisplayName(Wd, F))); }
		if (M.IsSet()) { Parts.Add(Fmt(TEXT("UI.Person.MotherIs"), TEXT("Name"), DisplayName(Wd, M))); }
		if (Sp.IsSet()) { Parts.Add(Fmt(TEXT("UI.Person.SpouseIs"), TEXT("Name"), DisplayName(Wd, Sp))); }
		if (Kids.Num() > 0) { Parts.Add(Fmt(TEXT("UI.Person.KidsN"), TEXT("N"), XWText::Int(Kids.Num()))); }
		if (Org) { Parts.Add(Fmt(XWFamily::GetFamilyHead(Wd, Fam) == Who.H ? TEXT("UI.Person.FamilyHead") : TEXT("UI.Person.FamilyOf"), TEXT("Name"), S(Org->Name))); }
		if (XWKin::IsAdamChild(Wd, Who.H)) { Parts.Add(T(TEXT("UI.Person.AdamChild"))); }
		const FPersonHandle H = Who.H;
		TSharedRef<SVerticalBox> V = SNew(SVerticalBox);
		auto LinkRow = [&V](const TCHAR* Key, const TArray<FPersonHandle>& People)
		{
			if (People.Num() == 0) { return; }
			TSharedRef<SWrapBox> Box = SNew(SWrapBox).UseAllottedSize(true).InnerSlotPadding(FVector2D(10.0, 4.0));
			Box->AddSlot()[Txt(XWText::Get(Key), ESize::S, Dim)];
			for (FPersonHandle P : People) { Box->AddSlot()[XWC3Person::NameLink(P, Sans(ESize::M))]; }
			V->AddSlot().AutoHeight().Padding(0.f, 2.f)[Box];
		};
		TArray<FPersonHandle> Parents;
		if (F.IsSet()) { Parents.Add(F); }
		if (M.IsSet()) { Parents.Add(M); }
		LinkRow(TEXT("UI.Person.Parents"), Parents);
		if (Sp.IsSet()) { LinkRow(TEXT("UI.Person.Spouse"), { Sp }); }
		LinkRow(TEXT("UI.Person.Children"), Kids);
		if (V->NumSlots() == 0) { V->AddSlot().AutoHeight()[Txt(T(TEXT("UI.Person.Empty")), ESize::M, Dim)]; }
		return SNew(SConclusionFold).Icon(TEXT("city/i-pop")).Title(T(TEXT("UI.Person.Family"))).Summary(Join(Parts)).OpenFlag(Flag(St, TEXT("Family"), false))
			.Jump(JumpLink(T(TEXT("UI.Person.ToFamily")), [H]() { XWC3Person::OpenFamily(H); }))[V];
	}

	/** R19 心境与所求 */
	TSharedRef<SWidget> MoodBlock(const FXWWorld& Wd, const FWho& Who, FPanelState& St)
	{
		const FNetNode Me = FNetNode::Of(Who.H), Self = FNetNode::MakeSelf();
		const float Morale = XWSerenity::GetPersonMorale(Wd, Who.H);
		const FText MoraleWord = S(GetSerenityLevelName(XWSerenity::GetMoraleLevel(Morale)));
		TSharedRef<SHorizontalBox> Moods = SNew(SHorizontalBox);
		FName StrongKind;
		float Strong = 0.f;
		for (const TCHAR* K : { TEXT("Grief"), TEXT("Anger"), TEXT("Terror"), TEXT("Joy"), TEXT("Despair") })
		{
			const float V = XWNetwork::Get(Wd, Me, K, Self);
			if (V > Strong) { Strong = V; StrongKind = K; }
			Moods->AddSlot().FillWidth(1.f).Padding(0.f, 0.f, 8.f, 0.f)
			[
				SNew(SBorder).BorderImage(FCoreStyle::Get().GetBrush("WhiteBrush")).BorderBackgroundColor(XWTheme::Panel2).Padding(FMargin(10.f, 6.f)).HAlign(HAlign_Center)
				[Row({ Txt(KindName(K), ESize::S, Dim), Txt(Degree(V), ESize::M, V >= 25.f ? Cream : Dim) }, 6.f)]
			];
		}
		// 所求：关系网络 Aim 组；想要：需求；偏好、厌恶：爱好
		FText Aim = T(TEXT("UI.Person.AimNone"));
		if (const FRelationBook* Book = XWNetwork::FindBook(Wd, Me))
		{
			for (const FRelationTie& Tie : Book->Ties)
			{
				for (const FName& L : Tie.Labels)
				{
					const FRelationKindDef* D = XWNetwork::FindKind(L);
					if (D && D->Module == ERelationModule::Self && D->Group == FName(TEXT("Aim"))) { Aim = KindName(L); }
				}
			}
		}
		FPersonNeeds Needs;
		XWTastes::GetNeeds(Wd, Who.H, Needs);
		TArray<FText> Want;
		for (FName Id : Needs.Luxuries) { if (const FInterestDef* D = XWInterests::Get(XWInterests::Find(Id))) { Want.Add(S(D->Name)); } }
		if (Needs.Promotion.Missing > 0) { Want.Add(T(TEXT("UI.Person.WantLeaves"))); }
		if (Needs.bWantsGaze) { Want.Add(T(TEXT("UI.Person.WantGaze"))); }
		TArray<TPair<int32, float>> Tastes;
		XWInterests::GetTastes(Wd, Who.H, Tastes);
		TArray<FText> Likes, Hates;
		for (const TPair<int32, float>& X : Tastes)
		{
			const FInterestDef* D = XWInterests::Get(X.Key);
			if (!ensureMsgf(D, TEXT("[XW.UI.Person] unknown interest index %d"), X.Key)) { continue; }
			const ETasteTier Tier = XWInterests::GetTasteTier(X.Value);
			if (Tier >= ETasteTier::Like) { Likes.Add(S(D->Name)); }
			else if (Tier <= ETasteTier::Dislike) { Hates.Add(S(D->Name)); }
		}
		auto Pair = [](const TCHAR* Key, const TArray<FText>& L) { return Row({ Txt(XWText::Get(Key), ESize::S, Dim), Txt(L.Num() > 0 ? Join(L, *XWText::Str(TEXT("Common.ListSep"))) : XWText::Get(TEXT("UI.Person.Deg0"))) }, 6.f); };
		TSharedRef<SVerticalBox> V = SNew(SVerticalBox)
			+ SVerticalBox::Slot().AutoHeight()[Row({ TermKey(TEXT("Morale")), Bar(FMath::Clamp(Morale / 100.f, 0.f, 1.f), Morale >= 50.f ? Gold : Red, 220.f), Txt(MoraleWord) }, 10.f)]
			+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 8.f)[Moods]
			+ SVerticalBox::Slot().AutoHeight()[Row({ Pair(TEXT("UI.Person.Aim"), { Aim }), Pair(TEXT("UI.Person.Want"), Want), Pair(TEXT("UI.Person.Likes"), Likes), Pair(TEXT("UI.Person.Hates"), Hates) }, 22.f)];
		const FText Concl = Strong >= 25.f ? Join({ KindName(StrongKind), Degree(Strong) }, TEXT("")) : T(TEXT("UI.Person.MoodCalm"));
		return SNew(SConclusionFold).Icon(TEXT("city/i-mood")).Title(T(TEXT("UI.Person.Mood"))).Conclusion(Concl)
			.Summary(Join({ Fmt(TEXT("UI.Person.MoraleIs"), TEXT("X"), MoraleWord), Aim })).OpenFlag(Flag(St, TEXT("Mood"), false))[V];
	}

	/** R20 生平：经历与写到他的编年史，按年分组（最近一年在前） */
	TSharedRef<SWidget> LifeBlock(const FXWWorld& Wd, const FWho& Who, FPanelState& St)
	{
		TArray<TPair<int32, FText>> Items;
		const FExperienceLog* Log = Who.P ? &Who.P->Experiences : Who.Dead ? &Who.Dead->Life : nullptr;
		if (Log) { for (const FDossierEntry& E : Log->Notes) { Items.Add({ E.Turn, S(XWDossier::Describe(E, XWDossier::EUse::Life)) }); } }
		TArray<const FChronicleEntry*> Chron;
		XWChronicle::GetAbout(Wd, Who.H, Who.Yog, Chron);
		for (const FChronicleEntry* E : Chron) { Items.Add({ E->Turn, S(XWChronicle::Describe(*E)) }); }
		Items.StableSort([](const TPair<int32, FText>& A, const TPair<int32, FText>& B) { return A.Key > B.Key; });
		TSharedRef<SVerticalBox> V = SNew(SVerticalBox);
		int32 LastYear = MIN_int32;
		for (int32 I = 0; I < FMath::Min(40, Items.Num()); ++I)
		{
			const int32 Y = XWCourtDay::GetCalendarOfTurn(Wd, Items[I].Key).Year;
			if (Y != LastYear) { LastYear = Y; V->AddSlot().AutoHeight().Padding(0.f, I > 0 ? 8.f : 0.f, 0.f, 2.f)[Label(Fmt(TEXT("UI.Person.YearN"), TEXT("N"), XWText::Int(Y)), Kai(ESize::M, true), Gold)]; }
			V->AddSlot().AutoHeight().Padding(12.f, 1.f)[Label(Items[I].Value, Kai(ESize::M), XWTheme::Text, true, 820.f)];
		}
		if (Items.Num() == 0) { V->AddSlot().AutoHeight()[Txt(T(TEXT("UI.Person.Empty")), ESize::M, Dim)]; }
		return SNew(SConclusionFold).Icon(TEXT("nav/chronicle")).Title(T(TEXT("UI.Person.Life"))).Conclusion(Fmt(TEXT("UI.Person.LifeN"), TEXT("N"), XWText::Int(Items.Num())))
			.Summary(Items.Num() > 0 ? Items[0].Value : FText::GetEmpty()).OpenFlag(Flag(St, TEXT("Life"), false))[V];
	}

	TSharedRef<SWidget> HeartPage(const FXWWorld& Wd, const FWho& Who, FPanelState& St)
	{
		TSharedRef<SVerticalBox> V = SNew(SVerticalBox);
		auto Add = [&V](const TSharedRef<SWidget>& W) { V->AddSlot().AutoHeight().Padding(0.f, 0.f, 0.f, 8.f)[W]; };
		if (Who.Dead) { Add(TiesBlock(Wd, Who, St)); Add(FamilyBlock(Wd, Who, St)); Add(LifeBlock(Wd, Who, St)); return V; }
		if (!Who.bProtag)
		{
			if (Who.bRevealed) { Add(VoiceBlock(Wd, Who, St)); Add(RegardBlock(Wd, Who, St)); }
			else { Add(RegardBlock(Wd, Who, St)); Add(VoiceBlock(Wd, Who, St)); }   // 本年没听时「对吾神与本国」排第一
		}
		Add(TiesBlock(Wd, Who, St));
		Add(FamilyBlock(Wd, Who, St));
		Add(MoodBlock(Wd, Who, St));
		Add(LifeBlock(Wd, Who, St));
		return V;
	}

	// ------------------------------------------------------------------ 整页

	class SPersonPage : public SCompoundWidget
	{
	public:
		SLATE_BEGIN_ARGS(SPersonPage) {}
			SLATE_ARGUMENT(FPersonHandle, Person)
		SLATE_END_ARGS()
		void Construct(const FArguments& A)
		{
			Person = A._Person;
			ChildSlot[SAssignNew(Root, SBox)];
			Rebuild();
		}
		FPersonHandle GetPerson() const { return Person; }
		void SetTab(int32 Tab) { State(Person).Tab = Tab; Rebuild(); }
		void Rebuild()
		{
			const FXWWorld* Wd = W();
			FWho Who;
			if (!Wd || !Resolve(*Wd, Person, Who)) { Root->SetContent(SNullWidget::NullWidget); return; }
			FPanelState& St = State(Person);
			FReadPaneArgs P;
			P.Title = DisplayName(*Wd, Person);
			P.Ribbon = Who.Dead ? EPaneRibbon::Dead : Who.bProtag ? EPaneRibbon::God : EPaneRibbon::Red;
			P.Sub = Flavor(*Wd, Who);
			// 页头读数
			// 读数格：圆章图标 + 名词虚线（悬停出说明；巡检 G-7）
			auto Read = [](const TCHAR* Icon, const TCHAR* LabelKey, const FText& Value, const TCHAR* TipKey, const FLinearColor& Col = FLinearColor(0.f, 0.f, 0.f, 0.f))
			{
				FIconCell C;
				C.Icon = Icon;
				C.Label = T(LabelKey);
				C.Value = Value;
				C.ValueColor = Col;
				if (TipKey)
				{
					const FText Word = C.Label, Explain = T(TipKey);
					C.Tip = [Word, Explain](int32) { FTipContent Tc; Tc.Title = Word; Tc.Rows.Add(Label(Explain, Sans(ESize::M), XWTheme::Text, true, 300.f)); return Tc; };
				}
				return IconCell(C);
			};
			if (Who.Dead)
			{
				P.Reads.Add(Read(TEXT("icon/ic-grave"), TEXT("UI.Person.Lifespan"), XWText::Int(FMath::Max(0, Who.Dead->DiedTurn - Who.Dead->BornTurn)), nullptr));
				P.Reads.Add(Read(TEXT("nav/chronicle"), TEXT("UI.Person.Died"), Fmt(TEXT("UI.Person.YearN"), TEXT("N"), XWText::Int(XWCourtDay::GetCalendarOfTurn(*Wd, Who.Dead->DiedTurn).Year)), nullptr));
				P.Reads.Add(Read(TEXT("icon/ic-grave"), TEXT("UI.Person.Cause"), KeyOr(TEXT("UI.Person.Cause.") + Who.Dead->Cause.ToString(), TEXT("UI.Person.Cause.Other")), nullptr));
			}
			else
			{
				P.Reads.Add(Read(TEXT("alert/promote"), TEXT("UI.Person.Rank"), RankName(Who.Rank), TEXT("UI.Person.Term.Rank.Tip"), Who.Rank >= ESequenceRank::Angel ? GodLight : FLinearColor(0.f, 0.f, 0.f, 0.f)));
				if (Who.bProtag) { P.Reads.Add(Read(TEXT("icon/ic-person"), TEXT("UI.Person.Age"), T(TEXT("UI.Person.Ageless")), TEXT("UI.Person.Term.Age.Tip"))); }
				else if (Who.bForeign) { P.Reads.Add(Read(TEXT("nav/diplomacy"), TEXT("UI.Person.Civ"), CivName(Who.Civ), TEXT("UI.Person.Term.Civ.Tip"))); }
				else
				{
					if (!Who.bChild) { P.Reads.Add(Read(TEXT("icon/ic-crown"), TEXT("UI.Person.GradeLabel"), Grade(*Wd, Person), TEXT("UI.Person.Term.Grade.Tip"))); }
					P.Reads.Add(Read(TEXT("icon/ic-person"), TEXT("UI.Person.Age"), XWText::Int(Who.P->Age), TEXT("UI.Person.Term.Age.Tip")));
				}
			}
			// 页签：才干（主角是「神性与权能」）· 人心；12 岁以前人心锁着
			P.Tabs = { T(Who.bProtag ? TEXT("UI.Person.TabPowers") : TEXT("UI.Person.TabTalent")), T(TEXT("UI.Person.TabHeart")) };
			bool bDot = false;
			if (Who.bRevealed && !Who.bProtag)
			{
				TArray<FInnerSecret> Sec;
				XWYogAbilities::GetSecrets(*Wd, Person, Sec);
				bDot = Sec.Num() > 0 && Sec[0].bDanger;
			}
			P.TabDots = { false, bDot };
			P.TabIcons = { FString(Who.bProtag ? TEXT("city/y-div") : TEXT("icon/ic-person")), FString(TEXT("city/i-mood")) };
			P.TabLocked = { FText::GetEmpty(), Who.bChild ? T(TEXT("UI.Person.HeartLocked")) : FText::GetEmpty() };
			if (Who.bChild) { St.Tab = 0; }
			const FPersonHandle H = Person;
			P.Tab = St.Tab;
			TWeakPtr<SPersonPage> Self = StaticCastSharedRef<SPersonPage>(AsShared());
			P.OnTab = [Self](int32 I) { if (TSharedPtr<SPersonPage> Pg = Self.Pin()) { Pg->SetTab(I); } };
			P.OnClose = FSimpleDelegate::CreateLambda([]() { if (TSharedPtr<SXWLayerHost> Host = SXWLayerHost::Get(false)) { Host->Pop(SXWLayerHost::ELayer::Panel); } });
			const TSharedRef<SWidget> Page = St.Tab == 0 ? TalentPage(*Wd, Who, St) : HeartPage(*Wd, Who, St);
			P.Body = SNew(SHorizontalBox)
				+ SHorizontalBox::Slot().AutoWidth()[SideColumn(*Wd, Who)]
				+ SHorizontalBox::Slot().FillWidth(1.f).Padding(16.f, 0.f, 0.f, 0.f)[SNew(SScrollBox) + SScrollBox::Slot()[Page]];
			// 键位行在框外左下（只读面板框统一）
			P.KeyRow = { { T(TEXT("UI.Person.KeyLeft")), T(TEXT("UI.Person.KeyFold")) }, { T(TEXT("UI.Person.KeyLeft")), T(TEXT("UI.Person.KeyName")) },
				{ T(TEXT("UI.Person.KeyRight")), T(TEXT("UI.Person.KeyMenu")) }, { T(TEXT("UI.Person.KeyHover")), T(TEXT("UI.Person.KeyHoverWhat")) }, { T(TEXT("UI.Person.KeyEsc")), T(TEXT("UI.Person.KeyClose")) } };
			(void)H;
			Root->SetContent(ReadPane(P));
		}
	private:
		FPersonHandle Person;
		TSharedPtr<SBox> Root;
	};

	/** 面板层最上面是不是这个人的面板 */
	TWeakPtr<SPersonPage>& Top() { static TWeakPtr<SPersonPage> P; return P; }

	// ------------------------------------------------------------------ 族谱弹层（R21）

	TSharedRef<SWidget> TreePerson(const FXWWorld& Wd, FPersonHandle P, bool bSelf, bool bFaded)
	{
		const FPerson* X = Wd.GetEntities().FindPerson(P);
		const bool bDead = !X;
		FText Sub;
		if (X) { Sub = X->Age < XWLifeStage::GetAdultAge() ? Fmt(TEXT("UI.Person.AgeN"), TEXT("N"), XWText::Int(X->Age)) : RankName(X->Rank); }
		else { Sub = T(TEXT("UI.Person.Late")); }
		return SNew(SBorder).BorderImage(FCoreStyle::Get().GetBrush("WhiteBrush")).BorderBackgroundColor(bSelf ? RedTab : XWTheme::Panel2).Padding(FMargin(8.f, 6.f))
			[
				SNew(SBox).WidthOverride(120.f).RenderOpacity(bFaded || bDead ? 0.55f : 1.f)
				[
					SNew(SVerticalBox)
					+ SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Center)[Portrait(bSelf ? TEXT("pframered") : bDead ? TEXT("pframedim") : TEXT("pframe"), bDead ? Dim : XWTheme::Text, 40.f)]
					+ SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Center).Padding(0.f, 3.f)[XWC3Person::NameLink(P, Kai(ESize::M, true))]
					+ SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Center)[Txt(Sub, ESize::ExtraSmall, Dim)]
				]
			];
	}

	void ShowFamilyCard(FPersonHandle H)
	{
		const FXWWorld* Wd = W();
		TSharedPtr<SXWLayerHost> Host = SXWLayerHost::Get(true);
		if (!Wd || !Host.IsValid()) { return; }
		TArray<FPersonHandle> Gen[4];
		XWKin::GetGrandparents(*Wd, H, Gen[0]);   // 父母一行放祖父母？样张四行：父母 · 这一辈 · 子女 · 孙辈
		Gen[0].Reset();
		if (XWKin::GetFather(*Wd, H).IsSet()) { Gen[0].Add(XWKin::GetFather(*Wd, H)); }
		if (XWKin::GetMother(*Wd, H).IsSet()) { Gen[0].Add(XWKin::GetMother(*Wd, H)); }
		XWKin::GetSiblings(*Wd, H, Gen[1]);
		Gen[1].Insert(H, 0);
		const FPersonHandle Sp = XWKin::GetSpouse(*Wd, H);
		if (Sp.IsSet()) { Gen[1].Insert(Sp, 1); }
		TArray<FPersonHandle> Ex;
		XWKin::GetExSpouses(*Wd, H, Ex);
		XWKin::GetChildren(*Wd, H, Gen[2]);
		XWKin::GetGrandchildren(*Wd, H, Gen[3]);
		const FNetNode Fam = XWFamily::GetFamily(*Wd, H);
		const FNetOrganization* Org = XWNetwork::FindOrganization(*Wd, Fam);
		const FPersonHandle Head = XWFamily::GetFamilyHead(*Wd, Fam);
		int32 Count = 0;
		for (const TArray<FPersonHandle>& G : Gen) { Count += G.Num(); }
		TArray<FText> Hd = { T(TEXT("UI.Person.Tree")) };
		if (Org) { Hd.Add(S(Org->Name)); }
		if (Head.IsSet()) { Hd.Add(Fmt(TEXT("UI.Person.TreeHead"), TEXT("Name"), DisplayName(*Wd, Head))); }
		Hd.Add(Fmt(TEXT("UI.Person.TreeCount"), TEXT("N"), XWText::Int(Count)));
		TSharedRef<SVerticalBox> Rows = SNew(SVerticalBox);
		const TCHAR* RowKeys[] = { TEXT("UI.Person.TreeParents"), TEXT("UI.Person.TreeSelf"), TEXT("UI.Person.TreeChildren"), TEXT("UI.Person.TreeGrand") };
		for (int32 I = 0; I < 4; ++I)
		{
			TSharedRef<SWrapBox> Box = SNew(SWrapBox).UseAllottedSize(true).InnerSlotPadding(FVector2D(10.0, 8.0));
			for (FPersonHandle P : Gen[I]) { Box->AddSlot()[TreePerson(*Wd, P, P == H, false)]; }
			if (I == 1) { for (FPersonHandle P : Ex) { Box->AddSlot()[TreePerson(*Wd, P, false, true)]; } }
			if (Gen[I].Num() == 0 && !(I == 1 && Ex.Num() > 0)) { Box->AddSlot()[Txt(T(TEXT("UI.Person.Empty")), ESize::S, Dim)]; }
			Rows->AddSlot().AutoHeight().Padding(0.f, 6.f)
			[
				SNew(SHorizontalBox)
				+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)[SNew(SBox).WidthOverride(80.f)[Label(XWText::Get(RowKeys[I]), Kai(ESize::M, true), Gold)]]
				+ SHorizontalBox::Slot().FillWidth(1.f)[Box]
			];
		}
		Rows->AddSlot().AutoHeight().Padding(0.f, 10.f, 0.f, 0.f)[Txt(T(TEXT("UI.Person.TreeLegend")), ESize::S, Dim)];
		auto Close = []() { if (TSharedPtr<SXWLayerHost> Hs = SXWLayerHost::Get(false)) { Hs->Pop(SXWLayerHost::ELayer::Card); } };
		Host->Push(SXWLayerHost::ELayer::Card,
			SNew(SBox).HAlign(HAlign_Center).VAlign(VAlign_Center).Padding(FMargin(112.f, 134.f, 0.f, 26.f))
			[
				SNew(SBox).WidthOverride(940.f).HeightOverride(600.f)
				[
					SNew(SPanelC3).bDash(true).Padding(FMargin(24.f, 16.f, 24.f, 16.f))
					[
						SNew(SVerticalBox)
						+ SVerticalBox::Slot().AutoHeight()
						[
							SNew(SHorizontalBox)
							+ SHorizontalBox::Slot().FillWidth(1.f).VAlign(VAlign_Center)[Label(Join(Hd), Kai(ESize::L, true), Cream)]
							+ SHorizontalBox::Slot().AutoWidth()[CloseButton(FSimpleDelegate::CreateLambda(Close))]
						]
						+ SVerticalBox::Slot().FillHeight(1.f).Padding(0.f, 10.f, 0.f, 0.f)[SNew(SScrollBox) + SScrollBox::Slot()[Rows]]
					]
				]
			]);
	}
}

// ---------------------------------------------------------------------- 对外

namespace XWC3Person
{
	using namespace XWC3PersonImpl;

	FText NameOf(FPersonHandle Person)
	{
		const FXWWorld* Wd = W();
		return Wd ? DisplayName(*Wd, Person) : FText::GetEmpty();
	}

	void Open(FPersonHandle Person, EPage Page)
	{
		TSharedPtr<SXWLayerHost> Host = SXWLayerHost::Get(true);
		const FXWWorld* Wd = W();
		FWho Who;
		if (!Host.IsValid() || !Wd || !Resolve(*Wd, Person, Who)) { return; }
		State(Person).Tab = Page == EPage::Heart && !Who.bChild ? 1 : 0;
		if (TSharedPtr<SPersonPage> Cur = Top().Pin())
		{
			if (Cur->GetPerson() == Person && Host->HasAny(SXWLayerHost::ELayer::Panel)) { Cur->Rebuild(); return; }
		}
		Host->Pop(SXWLayerHost::ELayer::Card);   // 族谱里点人：先收起族谱，再叠他的面板
		TSharedRef<SPersonPage> Pg = SNew(SPersonPage).Person(Person);
		Top() = Pg;
		Host->Push(SXWLayerHost::ELayer::Panel, Pg);
	}

	void OpenFamily(FPersonHandle Person)
	{
		if (TSharedPtr<SPersonPage> Cur = Top().Pin()) { if (Cur->GetPerson() != Person) { Open(Person); } }
		else { Open(Person); }
		ShowFamilyCard(Person);
	}

	TSharedRef<SWidget> MakeMenu(FPersonHandle P)
	{
		const FXWWorld* Wd = W();
		FWho Who;
		if (!Wd || !Resolve(*Wd, P, Who)) { return SNullWidget::NullWidget; }
		TArray<FMenuItem> Items;
		auto Add = [&Items](const TCHAR* Icon, const FText& InText, const FText& Note, bool bPower, bool bEnabled, bool bSep, FSimpleDelegate Click)
		{
			FMenuItem M;
			M.Icon = Icon; M.Text = InText; M.Note = Note; M.bPower = bPower; M.bEnabled = bEnabled; M.bSeparatorBefore = bSep; M.OnClicked = Click;
			Items.Add(M);
		};
		Add(TEXT("person"), T(TEXT("UI.Person.Menu.View")), FText::GetEmpty(), false, true, false, FSimpleDelegate::CreateLambda([P]() { Open(P); }));
		if (!Who.Dead && !Who.bProtag)
		{
			// 听心声：本年第一次免费，之后神性 N；本年已听灰着
			FXWCommand Look; Look.Verb = ECommandVerb::YogLook; Look.Target = P;
			const FCommandResult CanLook = XWYogAbilities::Check(*Wd, Look);
			const float Cost = XWYogAbilities::GetCost(*Wd, EYogAbility::LookPerson);
			const FText LookNote = Who.bRevealed ? T(TEXT("UI.Person.Menu.Heard")) : !CanLook.bOk ? S(CanLook.Text) : Cost <= 0.f ? XWText::Get(TEXT("UI.Menu.FirstFree")) : Fmt(TEXT("UI.Person.Menu.Cost"), TEXT("N"), XWText::Int(FMath::RoundToInt(Cost)));
			Add(TEXT("listen"), T(TEXT("UI.Person.Menu.Listen")), LookNote, true, CanLook.bOk && !Who.bRevealed, true, FSimpleDelegate::CreateLambda([P]()
			{
				FXWCommand C; C.Verb = ECommandVerb::YogLook; C.Target = P;
				const FCommandResult R = XWC3Court::Issue(C);
				UE_LOG(LogXW, Log, TEXT("[XW.UI] YogLook: %s"), *R.Code);
				if (TSharedPtr<SPersonPage> Cur = Top().Pin()) { if (Cur->GetPerson() == P) { Cur->Rebuild(); } }
			}));
			// 召见：临世里去召见段；年里召见和突发案有关的人（规则判名额与有没有关系，不行写原因）；别国的人灰着
			const bool bOwn = !Who.bForeign;
			const FCourtSession& Court = Wd->Court;
			const FEdictParams& EP = XWParams::Get<FEdictParams>();
			const bool bInCourt = XWCourtDay::GetCurrentSegment(*Wd) != nullptr;
			FText YearWhy;
			const bool bYear = !bInCourt && bOwn && XWC3Talk::CanSummonInYear(P, YearWhy);
			const int32 Left = bInCourt ? EP.SummonsPerCourt - Court.SummonsUsed : EP.SummonsPerYear - Court.SummonsThisYear;
			const bool bCan = bOwn && (bInCourt ? Left > 0 : bYear);
			const FText SumNote = !bOwn ? T(TEXT("UI.Person.Menu.SummonOwn")) : !bCan ? (bInCourt ? T(TEXT("UI.Person.Menu.SummonUsed")) : YearWhy)
				: Fmt(bInCourt ? TEXT("UI.Person.Menu.SummonLeft") : TEXT("UI.Person.Menu.SummonYear"), TEXT("N"), XWText::Int(Left));
			Add(TEXT("summon"), T(TEXT("UI.Person.Menu.Summon")), SumNote, false, bCan, false, FSimpleDelegate::CreateLambda([P, bInCourt]()
			{
				if (!bInCourt) { XWC3Talk::SummonInYear(P); return; }   // 年里：开一扇召见窗，不进临世
				if (TSharedPtr<SXWCourtShell> S = SXWCourtShell::Current().Pin()) { S->EnterSegment(TEXT("Seg.Summons")); }
			}));
			// 无处不在：与听心声共用计数
			FXWCommand Go; Go.Verb = ECommandVerb::YogOmnipresence; Go.Tile = Who.P ? Who.P->TileIndex : INDEX_NONE;
			if (Go.Tile == INDEX_NONE && Who.P)
			{
				const FCity* C = Wd->GetCities().Find(Wd->GetCities().GetCityOf(P));
				Go.Tile = C ? C->CenterTile : INDEX_NONE;
			}
			const FCommandResult CanGo = XWYogAbilities::Check(*Wd, Go);
			const float GoCost = XWYogAbilities::GetCost(*Wd, EYogAbility::Omnipresence);
			const FText GoNote = !CanGo.bOk ? S(CanGo.Text) : GoCost <= 0.f ? XWText::Get(TEXT("UI.Menu.FirstFree")) : Fmt(TEXT("UI.Person.Menu.Cost"), TEXT("N"), XWText::Int(FMath::RoundToInt(GoCost)));
			const int32 Tile = Go.Tile;
			Add(TEXT("presence"), T(TEXT("UI.Person.Menu.Presence")), GoNote, true, CanGo.bOk, false, FSimpleDelegate::CreateLambda([Tile]()
			{
				FXWCommand C; C.Verb = ECommandVerb::YogOmnipresence; C.Tile = Tile;
				const FCommandResult R = XWC3Court::Issue(C);
				UE_LOG(LogXW, Log, TEXT("[XW.UI] YogOmnipresence: %s"), *R.Code);
			}));
		}
		// 在地图上显示：关面板，镜头移过去
		int32 Where = INDEX_NONE;
		if (Who.P)
		{
			const FCity* C = Wd->GetCities().Find(Wd->GetCities().GetCityOf(P));
			Where = Who.P->TileIndex != INDEX_NONE ? Who.P->TileIndex : C ? C->CenterTile : INDEX_NONE;
		}
		Add(TEXT("locate"), T(TEXT("UI.Person.Menu.Locate")), Where == INDEX_NONE ? T(TEXT("UI.Person.Menu.NotOnMap")) : FText::GetEmpty(), false, Where != INDEX_NONE, true, FSimpleDelegate::CreateLambda([Where]()
		{
			if (TSharedPtr<SXWLayerHost> Host = SXWLayerHost::Get(false)) { Host->Pop(SXWLayerHost::ELayer::Card); Host->Pop(SXWLayerHost::ELayer::Panel); }
			XWC3Court::FocusTile(Where);
		}));
		// 头一行：名字 · 国 · 序列或圣职
		TArray<FText> Head = { DisplayName(*Wd, P), Who.bForeign ? CivName(Who.Civ) : T(TEXT("UI.Person.OwnCiv")) };
		const FOfficeDef* Off = Who.P ? XWOffices::GetOffice(*Wd, P) : nullptr;
		Head.Add(Off ? S(Off->DisplayName) : RankName(Who.Rank));
		return ContextMenu(Label(Join(Head), Sans(ESize::S), Cream, true, 272.f), Items, 300.f);   // 名字 · 途径 · 阶位长时折行，不出菜单右框
	}

	void ShowMenu(FPersonHandle Person, const FVector2D& ScreenPos)
	{
		if (TSharedPtr<SXWLayerHost> Host = SXWLayerHost::Get(true)) { Host->ShowMenu(MakeMenu(Person), ScreenPos); }
	}

	TSharedRef<SWidget> NameLink(FPersonHandle Person, const FSlateFontInfo& Font)
	{
		return SNew(SLink).Text(NameOf(Person)).Font(Font)
			.OnClicked_Lambda([Person]() { Open(Person); })
			.Menu([Person]() { return MakeMenu(Person); });
	}

	bool DevShow(const TArray<FString>& Args)
	{
		if (Args.Num() == 0) { return false; }
		const bool bPerson = Args[0].Equals(TEXT("Person"), ESearchCase::IgnoreCase), bFamily = Args[0].Equals(TEXT("Family"), ESearchCase::IgnoreCase);
		if (!bPerson && !bFamily) { return false; }
		const FXWWorld* Wd = W();
		if (!Wd) { UE_LOG(LogXW, Warning, TEXT("[XW.UI] no world")); return true; }
		FPersonHandle H = Wd->GetProtagonist();
		bool bHeart = false;
		for (int32 I = 1; I < Args.Num(); ++I)
		{
			const FString& A = Args[I];
			if (A.Equals(TEXT("Heart"), ESearchCase::IgnoreCase)) { bHeart = true; continue; }
			TArray<FPersonHandle> People;
			Wd->GetEntities().GetAllPeople(People);
			if (A.StartsWith(TEXT("#")))
			{
				const int32 Index = FCString::Atoi(*A.Mid(1));
				if (People.IsValidIndex(Index)) { H = People[Index]; continue; }
			}
			bool bFound = false;
			for (FPersonHandle P : People) { const FPerson* X = Wd->GetEntities().FindPerson(P); if (X && X->Name == A) { H = P; bFound = true; break; } }
			if (!bFound) { for (const TPair<FPersonHandle, FDeceasedRecord>& D : Wd->Deceased) { if (D.Value.Name == A) { H = D.Key; bFound = true; break; } } }   // 故人按名字
			if (!bFound) { UE_LOG(LogXW, Display, TEXT("[XW.UI] person not found: %s"), *A); }
		}
		if (bFamily) { OpenFamily(H); }
		else { Open(H, bHeart ? EPage::Heart : EPage::Talent); }
		return true;
	}
}
