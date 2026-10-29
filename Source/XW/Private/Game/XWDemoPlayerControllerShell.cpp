// Copyright Epic Games, Inc. All Rights Reserved.

// 外壳与弹窗的网页话题与动作（第一版落地 L9a-15）：晋升、打造、选首都、选人卡。
// 状态照旧在控制器手里（`PromoteState`、`CraftState`、`bCapitalPicking`、`bChildPickOpen`……），这里只把它们登记成本局话题、
// 把网页点了的回到原来的处理；网页层关着时这几块还是 Slate（L9a-16 再删）。

#include "Game/XWDemoPlayerController.h"

#include "Core/XWText.h"
#include "Dom/JsonObject.h"
#include "Game/XWDemoGameMode.h"
#include "UI/XWWebTopicsOpening.h"
#include "UI/XWWebTopicsPromote.h"
#include "UI/XWWebUI.h"
#include "World/XWWorld.h"
#include "World/YogStart.h"

void AXWDemoPlayerController::RegisterShellWebTopics()
{
	if (!WebUI.IsValid()) { return; }
	TWeakObjectPtr<AXWDemoPlayerController> WeakThis(this);
	WebUI->SetLocalTopic(TEXT("promote"), [WeakThis]() -> TSharedPtr<FJsonObject>   // 晋升弹窗（O4）
	{
		if (!WeakThis.IsValid()) { return nullptr; }
		if (WeakThis->bPromoteOpen) { WeakThis->RefreshPromote(); }
		return XWWebPromoteTopic::BuildPromote(WeakThis->PromoteData, WeakThis->bPromoteOpen);
	});
	WebUI->SetLocalTopic(TEXT("craft"), [WeakThis]() -> TSharedPtr<FJsonObject>   // 打造弹窗（O4）
	{
		if (!WeakThis.IsValid()) { return nullptr; }
		if (WeakThis->bCraftOpen) { WeakThis->RefreshCraft(); }
		return XWWebPromoteTopic::BuildCraft(WeakThis->CraftData, WeakThis->bCraftOpen);
	});
	WebUI->SetLocalTopic(TEXT("capital"), [WeakThis]() -> TSharedPtr<FJsonObject>   // 选首都（O3）
	{
		if (!WeakThis.IsValid()) { return nullptr; }
		AXWDemoPlayerController& Self = *WeakThis;
		const int32 Total = Self.CapitalSites.Num();
		const FString Next = FText::FormatNamed(XWText::Get(TEXT("Demo.CapitalNext")), TEXT("Index"), Total > 0 ? Self.CapitalSiteCursor % Total + 1 : 0, TEXT("Total"), Total).ToString();
		const AXWDemoGameMode* Mode = Self.GetDemoMode();
		const FString Name = Self.bCapitalConfirmOpen && Mode && Mode->GetSimWorld() ? XWYogStart::SuggestCityName(*Mode->GetSimWorld()) : FString();
		return XWWebOpeningTopic::BuildCapital(Self.bCapitalPicking, Next, Self.bCapitalConfirmOpen, Self.ConfirmInfo, Name, Self.WebCapitalAt);
	}, true);   // 犹格文明建起来之前就要推
	WebUI->SetLocalTopic(TEXT("child"), [WeakThis]() -> TSharedPtr<FJsonObject>   // 亚当之子选人卡（O3）
	{
		if (!WeakThis.IsValid()) { return nullptr; }
		return XWWebOpeningTopic::BuildChild(WeakThis->bChildPickOpen, WeakThis->bLaterChildPick, WeakThis->WebChildCandidates, WeakThis->WebChildPick);
	}, true);
}

bool AXWDemoPlayerController::HandleShellWebAction(const FString& Name, const FString& Arg)
{
	FString A, B;
	if (Name == TEXT("promote.act") || Name == TEXT("craft.act"))   // 「代码 序号」，和 Slate 弹窗同一套代码
	{
		if (!Arg.Split(TEXT(" "), &A, &B)) { A = Arg; B = TEXT("0"); }
		if (Name == TEXT("promote.act")) { if (bPromoteOpen) { OnPromoteAction(FCString::Atoi(*A), FCString::Atoi(*B)); } }
		else { OnCraftAction(FCString::Atoi(*A), FCString::Atoi(*B)); }
	}
	else if (Name == TEXT("promote.close")) { ClosePromote(); }
	else if (Name == TEXT("craft.close")) { CloseCraft(); }
	else if (Name == TEXT("capital.next")) { FocusNextCapitalSite(); }
	else if (Name == TEXT("capital.cancel")) { CloseCapitalConfirm(); }
	else if (Name == TEXT("capital.confirm"))   // 同 Slate 确认卡的「建城」
	{
		const FString CityName = Arg.TrimStartAndEnd().Left(SXWCapitalConfirm::MaxNameLength);
		if (!bCapitalConfirmOpen || CityName.IsEmpty()) { return true; }
		AXWDemoGameMode* Mode = GetDemoMode();
		const int32 At = ConfirmInfo.Tile;
		CloseCapitalConfirm();
		const EYogStartResult Result = Mode ? Mode->FoundYogCapital(At, CityName) : EYogStartResult::NoCivilization;
		if (Result != EYogStartResult::Ok) { ShowToast(FText::FromString(GetYogStartResultName(Result)), true); }
	}
	else if (Name == TEXT("child.confirm"))   // 「序号|名字」
	{
		if (!bChildPickOpen || !Arg.Split(TEXT("|"), &A, &B)) { return true; }
		const FString ChildName = B.TrimStartAndEnd().Left(SXWAdamChildPicker::MaxNameLength);
		if (!ChildName.IsEmpty()) { OnChildConfirmed(FCString::Atoi(*A), ChildName); }
	}
	else if (Name == TEXT("child.cancel")) { if (bLaterChildPick) { CloseChildPicker(); } }   // 开局那一次不能不选（C-4）
	else { return false; }
	if (WebUI.IsValid()) { WebUI->RefreshSoon(); }
	return true;
}
