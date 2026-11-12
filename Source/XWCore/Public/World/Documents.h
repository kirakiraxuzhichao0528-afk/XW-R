// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Entity/EntityHandles.h"
#include "World/Network.h"

class FXWWorld;

/** 文书的数值（`Params.csv` 的 Documents 段；第一版落地 L1c，2026-10-24 用户定，占位） */
struct FDocumentParams
{
	/** 留几年；更早的删掉，钉住的（挂在进行中的事上的）留着 */
	int32 KeepYears = 5;
};

/** 一条事实的状态：真、瞒（他知道真相、说了假的）、被骗（他自己信了假的）、被改（中途被人改了） */
enum class EFactStatus : uint8
{
	True = 0,
	Concealed,
	Deceived,
	Altered,
	Num
};

XWCORE_API const TCHAR* GetFactStatusId(EFactStatus Status);

/** 措辞从哪来 */
enum class EWordingSource : uint8
{
	None = 0,
	/** 预先写好的（剧情、神谕）：文字表的键 */
	Prewritten,
	/** 规则模板（不开大模型时）：文字表的键，按事实的状态挑 */
	Template,
	/** 大模型写的：原文 */
	Model,
	Num
};

XWCORE_API const TCHAR* GetWordingSourceId(EWordingSource Source);

/**
 * 一条事实（规则定的）：说的是谁、哪一项、真实的值、说出口的值。不是数的事实用 Id（文字表的键）。
 * 说出口的话里用说出口的值；心声里瞒的用真实的值、被骗的用他信的（说出口的）值。
 */
struct FDocFact
{
	FName Key;
	FNetNode About;
	float TrueValue = 0.0f;
	float StatedValue = 0.0f;
	FName TrueId;
	FName StatedId;
	EFactStatus Status = EFactStatus::True;
	/** 被改：是谁改的 */
	FPersonHandle AlteredBy;

	friend FArchive& operator<<(FArchive& Ar, FDocFact& F)
	{
		uint8 Status = (uint8)F.Status;
		Ar << F.Key << F.About << F.TrueValue << F.StatedValue << F.TrueId << F.StatedId << Status << F.AlteredBy;
		F.Status = (EFactStatus)Status;
		return Ar;
	}
};

/** 措辞的一个参数：显示时按当前语言渲染（人名、文字表的键都不提前写死） */
struct FDocArg
{
	enum class EKind : uint8 { Number = 0, Node, TextKey, Raw };
	FName Name;
	EKind Kind = EKind::Number;
	float Number = 0.0f;
	FNetNode Node;
	FName Key;
	FString Raw;

	friend FArchive& operator<<(FArchive& Ar, FDocArg& A)
	{
		uint8 Kind = (uint8)A.Kind;
		Ar << A.Name << Kind << A.Number << A.Node << A.Key << A.Raw;
		A.Kind = (EKind)Kind;
		return Ar;
	}
};

/** 一层话（说出口的话或心声） */
struct FDocText
{
	EWordingSource Source = EWordingSource::None;
	/** 预先写好 / 模板：文字表的键 */
	FName Key;
	TArray<FDocArg> Args;
	/** 大模型写的原文 */
	FString ModelText;

	bool IsSet() const { return Source != EWordingSource::None; }

	friend FArchive& operator<<(FArchive& Ar, FDocText& T)
	{
		uint8 Source = (uint8)T.Source;
		Ar << Source << T.Key << T.Args << T.ModelText;
		T.Source = (EWordingSource)Source;
		return Ar;
	}
};

/** 一份文书：一个人说出口的话，和他心里的那一半（骨架「文书」） */
struct FDocument
{
	int32 Id = INDEX_NONE;
	/** 种类（奏章、神谕、对话里的一句、剧情台词……；使用方的 Id） */
	FName Kind;
	FNetNode Speaker;
	TArray<FNetNode> Audience;
	int32 Turn = 0;
	/** 所属的线（一场对话、一本奏章层层上递的那一串）；没有为 INDEX_NONE */
	int32 Thread = INDEX_NONE;
	/** 被改：改自哪一份 */
	int32 Parent = INDEX_NONE;
	TArray<FDocFact> Facts;
	FDocText Said;
	FDocText Inner;
	/** 被改：改的人是谁、他心里怎么想 */
	FPersonHandle Editor;
	FDocText EditorInner;
	/** 谁读过（王、代批的人、截下来的人） */
	TArray<FNetNode> SeenBy;
	/** 钉住：挂在进行中的事上，到期也不删 */
	bool bPinned = false;

	friend FArchive& operator<<(FArchive& Ar, FDocument& D)
	{
		Ar << D.Id << D.Kind << D.Speaker << D.Audience << D.Turn << D.Thread << D.Parent << D.Facts;
		Ar << D.Said << D.Inner << D.Editor << D.EditorInner << D.SeenBy << D.bPinned;
		return Ar;
	}
};

/** 案的状态：开着（等临世或当场处理）、处理了、按默认走向结了 */
enum class ECaseStatus : uint8 { Open = 0, Decided, Defaulted, Num };

/**
 * 一卷案（2.0 落地 C1-2，骨架「文书与案」：一卷案是文书的一条线）：一件事从递上来到处理完的整条线。
 * 案类、诉求、负责人由使用方（呈报 `XWCases`）填；这里只存，不回头查别的系统。
 */
struct FDocCase
{
	/** 线号（= 这卷案的 Id，文书的 Thread） */
	int32 Thread = INDEX_NONE;
	FCivilizationHandle Civ;
	/** 案类（`CaseKinds.csv`） */
	FName Kind;
	/** 主题：说的是谁、哪座城、哪一国、哪个组织；Ref 是不在关系网络里的主题（差事、谋划的 Id），Key 是机构 Id */
	FNetNode Subject;
	int32 SubjectRef = INDEX_NONE;
	FName SubjectKey;
	/** 诉求（`CaseAsks.csv`），并卷时合起来 */
	TArray<FName> Asks;
	/** 负责人（开案时定，临世呈册前再定一次）；空 = 无人负责 */
	FPersonHandle Owner;
	/** 递进来的奏章（呈报的 Id），按先后 */
	TArray<int32> Memorials;
	/** 突发：两次临世之间就能处理，处理完才能结束这一年（用户 11-08） */
	bool bSudden = false;
	/** 开案那年在第几朝（并卷看它） */
	int32 Court = 0;
	int32 OpenedTurn = 0;
	ECaseStatus Status = ECaseStatus::Open;
	/** 处理了：走向（`CaseActions.csv` 或诉求的默认走向）、哪回合 */
	FName Outcome;
	int32 ClosedTurn = INDEX_NONE;
	/** 呈册（C1-4）：负责人建议的去向、宫务大臣写的那一段（文书 Id）、宫务大臣压下了没进册 */
	FName Suggest;
	int32 Brief = INDEX_NONE;
	bool bWithheld = false;
	/** 巡察一事（内容审核第 1 批）：查过的回合（一卷案只查一次）、查出有不实的文书（下一朝交定罪） */
	int32 InspectedTurn = INDEX_NONE;
	bool bFoundFalse = false;
	/** 令拟案（内容审核第 2 批）：谁拟的、哪回合拟的（一卷只拟一次） */
	FPersonHandle Drafter;
	int32 DraftTurn = INDEX_NONE;
	/** 戏码（内容审核第 2 批，`CaseDramas.csv`）：呈册时判，标上的改变在场的人的立场 */
	TArray<FName> Dramas;

	bool IsOpen() const { return Status == ECaseStatus::Open; }

	friend FArchive& operator<<(FArchive& Ar, FDocCase& C)
	{
		uint8 Status = (uint8)C.Status;
		Ar << C.Thread << C.Civ << C.Kind << C.Subject << C.SubjectRef << C.SubjectKey << C.Asks << C.Owner << C.Memorials;
		Ar << C.bSudden << C.Court << C.OpenedTurn << Status << C.Outcome << C.ClosedTurn;
		Ar << C.Suggest << C.Brief << C.bWithheld;
		Ar << C.InspectedTurn << C.bFoundFalse;   // 内容审核第 1 批
		Ar << C.Drafter << C.DraftTurn;   // 存档 201（内容审核第 2 批）
		Ar << C.Dramas;   // 存档 201
		C.Status = (ECaseStatus)Status;
		return Ar;
	}
};

/** 全部文书（进存档） */
struct FXWDocuments
{
	TArray<FDocument> List;
	int32 NextId = 0;
	int32 NextThread = 0;
	/** 案（2.0 落地 C1-2） */
	TArray<FDocCase> Cases;
};

/**
 * 文书（第一版落地 L1c，骨架「文书」）：奏章、神谕、对话、心声、剧情台词共用。
 * 规则定事实（真、瞒、被骗、被改），措辞由预先写好的文字、规则模板或大模型给；
 * 预先写好和模板只存文字表的键与参数，显示时按当前语言渲染。文字不影响规则，规则只看事实（`C0-04`）。
 */
namespace XWDocs
{
	/** 写一份（填好 Kind、Speaker、Audience、Facts、Said、Inner；Id 与回合由这里给）。返回 Id */
	XWCORE_API int32 Write(FXWWorld& World, FDocument&& Draft);
	/** 开一条新的线（一场对话、一串上递） */
	// 保留：L3c 起用（奏章层层上递的那一串），L8b 对话
	XWCORE_API int32 NewThread(FXWWorld& World);
	/**
	 * 改写：另起一份链回原件。Changes 里每条按 Key 找原件的事实：说出口的值换成新的，真实的值记原件说出口的值，状态「被改」。
	 * 说出口的话换成 NewSaid（空 = 照原件）；心声仍是原作者的（渲染时取原件）；改的人的心声记在 EditorInner。返回新 Id
	 */
	XWCORE_API int32 Alter(FXWWorld& World, int32 OriginalId, FPersonHandle Editor, const TArray<FDocFact>& Changes,
		const FDocText& NewSaid, const FDocText& EditorInner);
	XWCORE_API const FDocument* Find(const FXWWorld& World, int32 Id);
	// 保留：L3c 起用（王、代批的人读奏章）
	XWCORE_API void MarkSeen(FXWWorld& World, int32 Id, FNetNode Who);
	// 保留：L3c 起用（挂在进行中的奏章、对话上）
	XWCORE_API void SetPinned(FXWWorld& World, int32 Id, bool bPinned);
	// 保留：L8b 起用（大模型的回答到了，填进说出口的话或心声）
	XWCORE_API void SetModelText(FXWWorld& World, int32 Id, bool bInner, const FString& Text);

	/** 开一卷案：线号由这里给（新开一条线），Civ、案类、主题、诉求、负责人、开案那年第几朝由使用方填。返回线号 */
	XWCORE_API int32 OpenCase(FXWWorld& World, FDocCase&& Draft);
	XWCORE_API const FDocCase* FindCase(const FXWWorld& World, int32 Thread);
	XWCORE_API FDocCase* FindCaseMutable(FXWWorld& World, int32 Thread);
	/** 有没有不实（任一条事实不是「真」） */
	XWCORE_API bool IsTruthful(const FDocument& Doc);
	/** 规则模板的键：BaseKey 加最严重那条事实的状态（True / Concealed / Deceived / Altered），没有这个键就用 BaseKey */
	XWCORE_API FName PickTemplateKey(const FDocument& Doc, const TCHAR* BaseKey);

	/** 按当前语言渲染说出口的话、心声（被改的心声取原件的） */
	XWCORE_API FString RenderSaid(const FXWWorld& World, const FDocument& Doc);
	XWCORE_API FString RenderInner(const FXWWorld& World, const FDocument& Doc);

	XWCORE_API void Serialize(FArchive& Ar, FXWDocuments& Docs);
}
