// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

// 呈报的几份 .cpp（Memorials.cpp 查询与朱批、MemorialsShared.cpp 递一本、MemorialsInspect.cpp 巡察与天灾、
// MemorialsBatches.cpp 两批新事由、MemorialsEvents.cpp 听事件与外交来书）共用的东西。

#include "CoreMinimal.h"
#include "Core/XWParams.h"
#include "World/Documents.h"
#include "World/Memorials.h"

class FXWWorld;
struct FWorldEvent;
struct FPerson;

namespace XWMemorials
{
namespace Shared
{
	inline const FMemorialParams& Params() { return XWParams::Get<FMemorialParams>(); }

	/** 一本新奏章要的东西 */
	struct FDraft
	{
		FName Cause;
		FPersonHandle Author;
		FPersonHandle Subject;
		/** 那一条事实的真值（坏消息的大小、人口变化、进度……） */
		float Amount = 0.0f;
		/** 措辞的参数 */
		TArray<FDocArg> Args;
		FMemorialProposal Proposal;
		FMemorialProposal OnReject;
		/** 瞒不瞒：bForceLie = 一定瞒，说出口的值是 Stated（贪了的城主报年账）；bNoLie = 没什么可瞒 */
		bool bForceLie = false;
		bool bNoLie = false;
		float Stated = 0.0f;
		/** 第二条事实「贪」：真值是他贪了多少、说出口的是 0（巡查查出来能追缴） */
		float Hidden = 0.0f;
		/** 王自己递也收（外交来书：没有首辅时直接到主角手上） */
		bool bDirect = false;
		/** 谋划的献策：哪一桩谋划、献的那一组敕令 */
		int32 Scheme = INDEX_NONE;
		TArray<FString> Bundle;
		/** 案的主题是差事时差事的 Id */
		int32 Ref = INDEX_NONE;
		/** 直接递进这一卷（令拟案拟回来的） */
		int32 Case = INDEX_NONE;
	};

	inline FDocArg NodeArg(const TCHAR* Name, FNetNode Node) { FDocArg A; A.Name = Name; A.Kind = FDocArg::EKind::Node; A.Node = Node; return A; }
	inline FDocArg NumArg(const TCHAR* Name, float V) { FDocArg A; A.Name = Name; A.Kind = FDocArg::EKind::Number; A.Number = V; return A; }
	inline FDocArg RawArg(const TCHAR* Name, const FString& S) { FDocArg A; A.Name = Name; A.Kind = FDocArg::EKind::Raw; A.Raw = S; return A; }

	// --- 人（MemorialsShared.cpp） ---
	FCivilizationHandle PlayerCiv(const FXWWorld& World);
	const FPerson* Alive(const FXWWorld& World, FPersonHandle H);
	FPersonHandle Minister(const FXWWorld& World, FCivilizationHandle Civ);
	FPersonHandle GovernorOf(const FXWWorld& World, FCityHandle City);
	FMemorial* FindMutable(FXWWorld& World, int32 Id);

	// --- 递一本（MemorialsShared.cpp） ---
	void ForeignCourier(const FXWWorld& World, FCivilizationHandle Civ, FDraft& D);
	int32 Submit(FXWWorld& World, const FDraft& D);
	bool HasOpen(const FXWWorld& World, FName Cause, FPersonHandle Author, FPersonHandle Subject);
	bool CanImpeach(const FXWWorld& World, FCivilizationHandle Civ, FPersonHandle Author, FPersonHandle Subject);
	void TrySubmit(FXWWorld& World, FDraft&& D);
	int32 TrySubmitId(FXWWorld& World, FDraft&& D);
	FMemorialProposal EdictProposal(FName Edict, FPersonHandle Target);

	// --- 巡查与天灾（MemorialsInspect.cpp） ---
	void Inspect(FXWWorld& World, FCivilizationHandle Civ, FCityHandle City, FPersonHandle Inspector);
	void InspectCase(FXWWorld& World, FCivilizationHandle Civ, int32 Thread, FPersonHandle Inspector);
	void OnDisaster(FXWWorld& World, FCivilizationHandle Civ, const FWorldEvent& Event);

	// --- 两批新事由（MemorialsBatches.cpp） ---
	void FirstBatchOnEvent(FXWWorld& World, FCivilizationHandle Civ, const FWorldEvent& Event);
	void FirstBatchYear(FXWWorld& World, FCivilizationHandle Civ);
	void SecondBatchOnEvent(FXWWorld& World, FCivilizationHandle Civ, const FWorldEvent& Event);
	void SecondBatchYear(FXWWorld& World, FCivilizationHandle Civ);

	// --- 听事件与外交来书（MemorialsEvents.cpp） ---
	void OnEventFor(FXWWorld& World, FCivilizationHandle Civ, const FWorldEvent& Event);
	void Disappoint(FXWWorld& World, const FMemorial& M, float Affection, float Respect, FName Reason);
	void CollectLetters(FXWWorld& World, FCivilizationHandle Civ);
}
}
