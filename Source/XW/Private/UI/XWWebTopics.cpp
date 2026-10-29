// Copyright Epic Games, Inc. All Rights Reserved.

/**
 * 网页界面的话题（第一版落地 L9a-1 起；数据桥见 `UI/XWWebUI.h`）。一个话题一个函数：只读世界，拼成网页要的 JSON。
 * 以后每做一块面板（L9a-2 ~ L9a-15）就在这里加它的话题；字段名用英文，给玩家看的字一律是渲染好的文字（照当前语言）。
 *
 * | 话题 | 内容 | 谁用 |
 * | --- | --- | --- |
 * | meta | 回合、语言、心声开关 | 所有面板 |
 * | memorials | 王手里没批完的奏章（照政令面板奏章页的口径）；L9a-3 加批法能不能下、形态、期限、精力、层层上递的一串、实不实 | L9a-1 试样面板；L9a-3 奏章全屏页 |
 */

#include "UI/XWWebUI.h"

#include "Core/XWText.h"
#include "World/Commands.h"
#include "World/Authority.h"
#include "World/Documents.h"
#include "World/Family.h"
#include "World/Memorials.h"
#include "World/XWWorld.h"
#include "World/YogAbilities.h"

namespace
{
	TSharedPtr<FJsonObject> BuildWebMeta(const FXWWorld& World, FCivilizationHandle Civ)
	{
		const TSharedRef<FJsonObject> O = MakeShared<FJsonObject>();
		O->SetNumberField(TEXT("turn"), World.GetCurrentTurn());
		O->SetStringField(TEXT("lang"), XWText::GetLanguage());
		O->SetBoolField(TEXT("voice"), XWYogAbilities::IsInnerVoiceOn(World));
		return O;
	}

	TSharedPtr<FJsonObject> BuildWebMemorials(const FXWWorld& World, FCivilizationHandle Civ)
	{
		const bool bVoice = XWYogAbilities::IsInnerVoiceOn(World);
		TArray<const FMemorial*> Pending;
		XWMemorials::GetPending(World, Civ, Pending);
		TArray<TSharedPtr<FJsonValue>> List;
		for (const FMemorial* M : Pending)
		{
			const TSharedRef<FJsonObject> V = MakeShared<FJsonObject>();
			const FPerson* Author = World.GetEntities().FindPerson(M->Author);
			const FPerson* Delegate = World.GetEntities().FindPerson(XWMemorials::GetDelegateFor(World, *M));
			const FMemorialCauseDef* Cause = XWMemorials::FindCause(M->Cause);
			const bool bReadOnly = Cause && Cause->bReadOnly;
			V->SetNumberField(TEXT("id"), M->Id);
			V->SetStringField(TEXT("form"), GetMemorialFormName(M->Form));
			V->SetStringField(TEXT("author"), Author ? Author->Name : FString());
			V->SetBoolField(TEXT("urgent"), M->bUrgent);
			V->SetBoolField(TEXT("secret"), M->bSecret);
			V->SetBoolField(TEXT("held"), M->Status == EMemorialStatus::Held);
			V->SetStringField(TEXT("delegate"), Delegate ? Delegate->Name : FString());
			V->SetStringField(TEXT("said"), XWMemorials::RenderSaid(World, *M));
			V->SetBoolField(TEXT("innerRead"), M->bInnerRead);
			// 心声：开着、读过才给（读一本心声走指令 ReadInner）
			V->SetStringField(TEXT("inner"), bVoice && M->bInnerRead ? XWMemorials::RenderInner(World, *M) : FString());
			V->SetBoolField(TEXT("readOnly"), bReadOnly);
			// 每种批法现在能不能下（不能的写原因）：准 / 阅、驳、留中
			auto CheckVerdict = [&](const TCHAR* Verdict, const TCHAR* OkField, const TCHAR* WhyField)
			{
				FXWCommand C;
				C.Verb = ECommandVerb::Rescript;
				C.Issuer = World.GetRulerOf(Civ);
				C.Source = ECommandSource::Player;
				C.Slot = M->Id;
				C.Id = FName(Verdict);
				const FCommandResult R = XWCommand::Check(World, C);
				V->SetBoolField(OkField, R.bOk);
				V->SetStringField(WhyField, R.bOk ? FString() : R.Text);
			};
			CheckVerdict(bReadOnly ? TEXT("Read") : TEXT("Approve"), TEXT("canApprove"), TEXT("why"));
			CheckVerdict(TEXT("Reject"), TEXT("canReject"), TEXT("whyReject"));
			CheckVerdict(TEXT("Hold"), TEXT("canHold"), TEXT("whyHold"));
			// 全屏奏章页（L9a-3）：形态 Id（选图标）、回合与期限、读批花哪类精力、层层上递的那一串（最初写的人 → 改过它的人）
			V->SetStringField(TEXT("formId"), GetMemorialFormId(M->Form));
			V->SetNumberField(TEXT("turn"), M->Turn);
			V->SetNumberField(TEXT("deadline"), M->Deadline);
			V->SetStringField(TEXT("energy"), GetEnergyKindName(XWMemorials::GetEnergyKind(World, M->Id)));
			TArray<TSharedPtr<FJsonValue>> Chain;
			{
				TArray<FString> Names;
				const FDocument* D = XWDocs::Find(World, M->Document);
				for (int32 Guard = 0; D && Guard < 8; ++Guard)
				{
					if (D->Parent == INDEX_NONE) { Names.Insert(XWFamily::GetDisplayName(World, D->Speaker.AsPerson()), 0); break; }
					Names.Insert(XWFamily::GetDisplayName(World, D->Editor), 0);
					D = XWDocs::Find(World, D->Parent);
				}
				for (const FString& N : Names) { if (!N.IsEmpty()) { Chain.Add(MakeShared<FJsonValueString>(N)); } }
			}
			V->SetArrayField(TEXT("chain"), Chain);
			// 心声开着、读过了才说实不实
			V->SetStringField(TEXT("truth"), bVoice && M->bInnerRead ? (XWMemorials::IsTruthful(World, *M) ? TEXT("true") : TEXT("false")) : TEXT(""));
			List.Add(MakeShared<FJsonValueObject>(V));
		}
		const TSharedRef<FJsonObject> O = MakeShared<FJsonObject>();
		O->SetArrayField(TEXT("list"), List);
		return O;
	}

	FXWWebTopicRegistrar GMetaTopic(TEXT("meta"), &BuildWebMeta);
	FXWWebTopicRegistrar GMemorialsTopic(TEXT("memorials"), &BuildWebMemorials);
}
