// Copyright Epic Games, Inc. All Rights Reserved.

// 晋升弹窗与打造弹窗的话题 `promote` / `craft`（第一版落地 L9a-15 O4），说明见头文件

#include "UI/XWWebTopicsPromote.h"

#include "UI/SXWCraftPanel.h"
#include "UI/SXWPromotePanel.h"

TSharedPtr<FJsonObject> XWWebPromoteTopic::BuildPromote(const FXWPromoteData& Data, bool bOpen)
{
	const TSharedRef<FJsonObject> O = MakeShared<FJsonObject>();
	O->SetBoolField(TEXT("valid"), bOpen && Data.bValid);
	if (!bOpen || !Data.bValid) { return O; }
	O->SetStringField(TEXT("title"), Data.Title);
	TArray<TSharedPtr<FJsonValue>> Gates;
	for (int32 I = 0; I < Data.Gates.Num(); ++I)
	{
		const TSharedRef<FJsonObject> G = MakeShared<FJsonObject>();
		G->SetStringField(TEXT("text"), Data.Gates[I]);
		G->SetBoolField(TEXT("ok"), Data.GateOk.IsValidIndex(I) && Data.GateOk[I]);
		Gates.Add(MakeShared<FJsonValueObject>(G));
	}
	O->SetArrayField(TEXT("gates"), Gates);
	O->SetStringField(TEXT("need"), Data.Need);
	O->SetStringField(TEXT("stock"), Data.Stock);
	O->SetStringField(TEXT("market"), Data.Market);
	// current：「换…」列表里那一项就是这一件现在挑着的
	const FItemHandle Cur = Data.Picks.IsValidIndex(Data.OpenSlot) ? Data.Picks[Data.OpenSlot].Item : FItemHandle();
	auto Rows = [&Cur](const TArray<FXWPromoteItemRow>& In)
	{
		TArray<TSharedPtr<FJsonValue>> Out;
		for (const FXWPromoteItemRow& R : In)
		{
			const TSharedRef<FJsonObject> E = MakeShared<FJsonObject>();
			E->SetStringField(TEXT("label"), R.Label);
			E->SetBoolField(TEXT("filled"), R.Item.IsSet());
			E->SetBoolField(TEXT("current"), Cur.IsSet() && R.Item == Cur);
			E->SetBoolField(TEXT("overtier"), R.bOvertier);
			E->SetStringField(TEXT("note"), R.Source);
			Out.Add(MakeShared<FJsonValueObject>(E));
		}
		return Out;
	};
	O->SetArrayField(TEXT("picks"), Rows(Data.Picks));
	O->SetNumberField(TEXT("openSlot"), Data.OpenSlot);
	O->SetArrayField(TEXT("options"), Rows(Data.Options));
	TArray<TSharedPtr<FJsonValue>> Skills;
	for (const FXWPromoteSkillCard& C : Data.Skills)
	{
		const TSharedRef<FJsonObject> E = MakeShared<FJsonObject>();
		E->SetStringField(TEXT("group"), C.Group);
		E->SetStringField(TEXT("title"), C.Title);
		E->SetStringField(TEXT("detail"), C.Detail);
		E->SetBoolField(TEXT("selected"), C.bSelected);
		E->SetBoolField(TEXT("taken"), C.bTaken);
		E->SetStringField(TEXT("holder"), C.Holder);
		Skills.Add(MakeShared<FJsonValueObject>(E));
	}
	O->SetArrayField(TEXT("skills"), Skills);
	O->SetNumberField(TEXT("chance"), Data.Chance);
	O->SetStringField(TEXT("preview"), Data.Preview);
	O->SetBoolField(TEXT("canPromote"), Data.bCanPromote);
	O->SetStringField(TEXT("why"), Data.Why);
	return O;
}

TSharedPtr<FJsonObject> XWWebPromoteTopic::BuildCraft(const FXWCraftData& Data, bool bOpen)
{
	const TSharedRef<FJsonObject> O = MakeShared<FJsonObject>();
	O->SetBoolField(TEXT("valid"), bOpen && Data.bValid);
	if (!bOpen || !Data.bValid) { return O; }
	O->SetStringField(TEXT("title"), Data.Title);
	TArray<TSharedPtr<FJsonValue>> Cards;
	for (const FXWCraftCard& C : Data.Cards)
	{
		const TSharedRef<FJsonObject> E = MakeShared<FJsonObject>();
		E->SetStringField(TEXT("title"), C.Title);
		E->SetStringField(TEXT("detail"), C.Detail);
		E->SetBoolField(TEXT("selected"), C.bSelected);
		E->SetBoolField(TEXT("ready"), C.bReady);
		E->SetStringField(TEXT("why"), C.Why);
		E->SetStringField(TEXT("fit"), C.Fit);
		E->SetBoolField(TEXT("unfit"), C.bUnfit);
		Cards.Add(MakeShared<FJsonValueObject>(E));
	}
	O->SetArrayField(TEXT("cards"), Cards);
	O->SetStringField(TEXT("need"), Data.Need);
	// current：「换…」列表里那一项就是这一件现在挑着的
	const FItemHandle Cur = Data.Picks.IsValidIndex(Data.OpenSlot) ? Data.Picks[Data.OpenSlot].Item : FItemHandle();
	auto Rows = [&Cur](const TArray<FXWCraftItemRow>& In)
	{
		TArray<TSharedPtr<FJsonValue>> Out;
		for (const FXWCraftItemRow& R : In)
		{
			const TSharedRef<FJsonObject> E = MakeShared<FJsonObject>();
			E->SetStringField(TEXT("label"), R.Label);
			E->SetBoolField(TEXT("filled"), R.Item.IsSet());
			E->SetBoolField(TEXT("current"), Cur.IsSet() && R.Item == Cur);
			E->SetStringField(TEXT("note"), R.Reserved);
			E->SetBoolField(TEXT("off"), !R.Reserved.IsEmpty());
			Out.Add(MakeShared<FJsonValueObject>(E));
		}
		return Out;
	};
	O->SetArrayField(TEXT("picks"), Rows(Data.Picks));
	O->SetNumberField(TEXT("openSlot"), Data.OpenSlot);
	O->SetArrayField(TEXT("options"), Rows(Data.Options));
	TArray<TSharedPtr<FJsonValue>> Lux;
	for (const FXWCraftLuxury& L : Data.Luxuries)
	{
		const TSharedRef<FJsonObject> E = MakeShared<FJsonObject>();
		E->SetStringField(TEXT("label"), L.Label);
		E->SetBoolField(TEXT("selected"), L.bSelected);
		Lux.Add(MakeShared<FJsonValueObject>(E));
	}
	O->SetArrayField(TEXT("luxuries"), Lux);
	TArray<TSharedPtr<FJsonValue>> Patrons;
	for (const FXWCraftPatron& Pa : Data.Patrons)
	{
		const TSharedRef<FJsonObject> E = MakeShared<FJsonObject>();
		E->SetStringField(TEXT("label"), Pa.Label);
		E->SetBoolField(TEXT("selected"), Pa.bSelected);
		Patrons.Add(MakeShared<FJsonValueObject>(E));
	}
	O->SetArrayField(TEXT("patrons"), Patrons);
	O->SetStringField(TEXT("patronCost"), Data.PatronCost);
	O->SetStringField(TEXT("strategic"), Data.Strategic);
	O->SetStringField(TEXT("preview"), Data.Preview);
	O->SetBoolField(TEXT("canStart"), Data.bCanStart);
	O->SetStringField(TEXT("why"), Data.Why);
	return O;
}
