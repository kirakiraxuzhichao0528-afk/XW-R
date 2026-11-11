// Copyright Epic Games, Inc. All Rights Reserved.

#include "World/Documents.h"
#include "Core/XWParams.h"
#include "Core/XWText.h"
#include "World/Aging.h"
#include "World/XWWorld.h"

const TCHAR* GetFactStatusId(EFactStatus Status)
{
	switch (Status)
	{
	case EFactStatus::True:      return TEXT("True");
	case EFactStatus::Concealed: return TEXT("Concealed");
	case EFactStatus::Deceived:  return TEXT("Deceived");
	case EFactStatus::Altered:   return TEXT("Altered");
	default:                     return TEXT("?");
	}
}

const TCHAR* GetWordingSourceId(EWordingSource Source)
{
	switch (Source)
	{
	case EWordingSource::None:       return TEXT("None");
	case EWordingSource::Prewritten: return TEXT("Prewritten");
	case EWordingSource::Template:   return TEXT("Template");
	case EWordingSource::Model:      return TEXT("Model");
	default:                         return TEXT("?");
	}
}

namespace
{
	FDocument* DocFindMutable(FXWWorld& World, int32 Id)
	{
		return World.Documents.List.FindByPredicate([Id](const FDocument& D) { return D.Id == Id; });
	}

	/** 过了留存年限、没钉住的删掉（写新文书时顺手做；按写的先后，确定性） */
	void DocPrune(FXWWorld& World)
	{
		const int32 Years = FMath::Max(1, XWParams::Get<FDocumentParams>().KeepYears);
		const int32 Cutoff = World.GetCurrentTurn() - Years * FMath::Max(1, XWParams::Get<FAgingParams>().TurnsPerYear);
		World.Documents.List.RemoveAll([Cutoff](const FDocument& D) { return !D.bPinned && D.Turn < Cutoff; });
		World.Documents.Cases.RemoveAll([Cutoff](const FDocCase& C) { return !C.IsOpen() && C.ClosedTurn != INDEX_NONE && C.ClosedTurn < Cutoff; });   // 结了的案也只留这么久（2.0 落地 C1-12）
	}

	/** 一条事实在这一层话里显示哪个值：说出口的话用说出口的；心声里瞒的、被改的用真实的，被骗的用他信的 */
	void DocAddFactArg(const FDocFact& F, bool bInner, FFormatNamedArguments& Args)
	{
		const bool bTrue = bInner && F.Status != EFactStatus::Deceived;
		const FName Id = bTrue ? F.TrueId : F.StatedId;
		if (!Id.IsNone()) { Args.Add(F.Key.ToString(), XWText::Get(*Id.ToString())); }
		else { Args.Add(F.Key.ToString(), XWText::Num(bTrue ? F.TrueValue : F.StatedValue)); }
	}

	FString DocRender(const FXWWorld& World, const FDocument& Doc, const FDocText& Text, bool bInner)
	{
		if (Text.Source == EWordingSource::Model) { return Text.ModelText; }
		if (Text.Key.IsNone()) { return FString(); }
		FFormatNamedArguments Args;
		Args.Add(TEXT("Speaker"), FText::FromString(XWNetwork::GetNodeName(World, Doc.Speaker)));
		for (const FDocFact& F : Doc.Facts) { DocAddFactArg(F, bInner, Args); }
		for (const FDocArg& A : Text.Args)
		{
			switch (A.Kind)
			{
			case FDocArg::EKind::Number:  Args.Add(A.Name.ToString(), XWText::Num(A.Number)); break;
			case FDocArg::EKind::Node:    Args.Add(A.Name.ToString(), FText::FromString(XWNetwork::GetNodeName(World, A.Node))); break;
			case FDocArg::EKind::TextKey: Args.Add(A.Name.ToString(), XWText::Get(*A.Key.ToString())); break;
			case FDocArg::EKind::Raw:     Args.Add(A.Name.ToString(), FText::FromString(A.Raw)); break;
			}
		}
		return XWText::StrF(*Text.Key.ToString(), Args);
	}
}

namespace XWDocs
{
int32 Write(FXWWorld& World, FDocument&& Draft)
{
	DocPrune(World);
	Draft.Id = World.Documents.NextId++;
	Draft.Turn = World.GetCurrentTurn();
	const int32 Id = Draft.Id;
	World.Documents.List.Add(MoveTemp(Draft));
	return Id;
}

int32 NewThread(FXWWorld& World)
{
	return World.Documents.NextThread++;
}

int32 Alter(FXWWorld& World, int32 OriginalId, FPersonHandle Editor, const TArray<FDocFact>& Changes,
	const FDocText& NewSaid, const FDocText& EditorInner)
{
	const FDocument* Original = Find(World, OriginalId);
	if (!Original) { return INDEX_NONE; }
	FDocument Copy = *Original;
	Copy.Parent = OriginalId;
	Copy.Editor = Editor;
	Copy.EditorInner = EditorInner;
	Copy.Inner = FDocText();   // 心声仍是原作者的：渲染时取原件
	Copy.SeenBy.Reset();
	Copy.bPinned = false;
	if (NewSaid.IsSet()) { Copy.Said = NewSaid; }
	for (const FDocFact& C : Changes)
	{
		FDocFact* F = Copy.Facts.FindByPredicate([&C](const FDocFact& X) { return X.Key == C.Key; });
		if (!F) { continue; }
		F->TrueValue = F->StatedValue;   // 原作者说出口的那个，才是被改之前的「原话」
		F->TrueId = F->StatedId;
		F->StatedValue = C.StatedValue;
		F->StatedId = C.StatedId;
		F->Status = EFactStatus::Altered;
		F->AlteredBy = Editor;
	}
	return Write(World, MoveTemp(Copy));
}

const FDocument* Find(const FXWWorld& World, int32 Id)
{
	return World.Documents.List.FindByPredicate([Id](const FDocument& D) { return D.Id == Id; });
}

void MarkSeen(FXWWorld& World, int32 Id, FNetNode Who)
{
	if (FDocument* D = DocFindMutable(World, Id)) { D->SeenBy.AddUnique(Who); }
}

void SetPinned(FXWWorld& World, int32 Id, bool bPinned)
{
	if (FDocument* D = DocFindMutable(World, Id)) { D->bPinned = bPinned; }
}

void SetModelText(FXWWorld& World, int32 Id, bool bInner, const FString& Text)
{
	if (FDocument* D = DocFindMutable(World, Id))
	{
		FDocText& T = bInner ? D->Inner : D->Said;
		T.Source = EWordingSource::Model;
		T.ModelText = Text;
	}
}

bool IsTruthful(const FDocument& Doc)
{
	return !Doc.Facts.ContainsByPredicate([](const FDocFact& F) { return F.Status != EFactStatus::True; });
}

FName PickTemplateKey(const FDocument& Doc, const TCHAR* BaseKey)
{
	// 最严重的那条：瞒 > 被骗 > 被改 > 真
	auto Severity = [](EFactStatus S) { return S == EFactStatus::Concealed ? 3 : S == EFactStatus::Deceived ? 2 : S == EFactStatus::Altered ? 1 : 0; };
	EFactStatus Worst = EFactStatus::True;
	for (const FDocFact& F : Doc.Facts) { if (Severity(F.Status) > Severity(Worst)) { Worst = F.Status; } }
	const FString Key = FString::Printf(TEXT("%s.%s"), BaseKey, GetFactStatusId(Worst));
	return XWText::Has(*Key) ? FName(*Key) : FName(BaseKey);
}

FString RenderSaid(const FXWWorld& World, const FDocument& Doc)
{
	return DocRender(World, Doc, Doc.Said, false);
}

FString RenderInner(const FXWWorld& World, const FDocument& Doc)
{
	if (Doc.Parent != INDEX_NONE && !Doc.Inner.IsSet())
	{
		if (const FDocument* Original = Find(World, Doc.Parent)) { return RenderInner(World, *Original); }
	}
	return DocRender(World, Doc, Doc.Inner, true);
}

int32 OpenCase(FXWWorld& World, FDocCase&& Draft)
{
	Draft.Thread = NewThread(World);
	Draft.OpenedTurn = World.GetCurrentTurn();
	Draft.Status = ECaseStatus::Open;
	const int32 Thread = Draft.Thread;
	World.Documents.Cases.Add(MoveTemp(Draft));
	return Thread;
}

const FDocCase* FindCase(const FXWWorld& World, int32 Thread)
{
	return World.Documents.Cases.FindByPredicate([Thread](const FDocCase& C) { return C.Thread == Thread; });
}

FDocCase* FindCaseMutable(FXWWorld& World, int32 Thread)
{
	return World.Documents.Cases.FindByPredicate([Thread](const FDocCase& C) { return C.Thread == Thread; });
}

void Serialize(FArchive& Ar, FXWDocuments& Docs)
{
	Ar << Docs.List << Docs.NextId << Docs.NextThread;
	Ar << Docs.Cases;   // 案（2.0 落地 C1-2，存档 195）
}
}
