// Copyright Epic Games, Inc. All Rights Reserved.

#include "Story/StoryTable.h"
#include "Entity/Personality.h"

#include "Core/XWData.h"
#include "Core/XWParams.h"
#include "Dom/JsonObject.h"
#include "Entity/AttributeTypes.h"
#include "Entity/GodTypes.h"
#include "Entity/SequenceTable.h"
#include "HAL/FileManager.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "Serialization/JsonReader.h"
#include "Serialization/JsonSerializer.h"
#include "World/Chronicle.h"
#include "World/Experience.h"
#include "Entity/CityRegistry.h"
#include "World/AppeasementTypes.h"
#include "Story/StoryEngine.h"
#include "World/Bonds.h"
#include "World/Errands.h"
#include "World/Exploration.h"
#include "World/Network.h"
#include "World/Oracles.h"
#include "World/PersonaTags.h"
#include "World/Relations.h"
#include "World/ResourceTypes.h"
#include "World/Romance.h"
#include "World/YogStart.h"
#include "Story/StoryEngine.h"
#include "World/XWWorld.h"
#include "Core/XWText.h"
#include "Core/XWLog.h"

const TCHAR* GetStoryKindName(EStoryKind Kind)
{
	switch (Kind)
	{
	case EStoryKind::Opening: return XWText::Ptr(TEXT("Enum.EStoryKind.Opening"));
	case EStoryKind::Advisor: return XWText::Ptr(TEXT("Enum.EStoryKind.Advisor"));
	case EStoryKind::Dialog:  return XWText::Ptr(TEXT("Enum.EStoryKind.Dialog"));
	case EStoryKind::Notice:  return XWText::Ptr(TEXT("Enum.EStoryKind.Notice"));
	default:                  return TEXT("?");
	}
}

const TCHAR* GetStoryOnceName(EStoryOnce Once)
{
	switch (Once)
	{
	case EStoryOnce::None:            return XWText::Ptr(TEXT("Enum.EStoryOnce.None"));
	case EStoryOnce::PerGame:         return XWText::Ptr(TEXT("Enum.EStoryOnce.PerGame"));
	default:                          return TEXT("?");
	}
}

const TCHAR* GetStoryRoleSourceName(EStoryRoleSource Source)
{
	switch (Source)
	{
	case EStoryRoleSource::Trigger:      return XWText::Ptr(TEXT("Enum.EStoryRoleSource.Trigger"));
	case EStoryRoleSource::TriggerOther: return XWText::Ptr(TEXT("Enum.EStoryRoleSource.TriggerOther"));
	case EStoryRoleSource::Pick:         return XWText::Ptr(TEXT("Enum.EStoryRoleSource.Pick"));
	case EStoryRoleSource::Story:        return XWText::Ptr(TEXT("Enum.EStoryRoleSource.Story"));
	default:                             return TEXT("?");
	}
}

const TCHAR* GetStoryIfGoneName(EStoryIfGone IfGone)
{
	switch (IfGone)
	{
	case EStoryIfGone::Skip:    return XWText::Ptr(TEXT("Enum.EStoryIfGone.Skip"));
	case EStoryIfGone::SameCiv: return XWText::Ptr(TEXT("Enum.EStoryIfGone.SameCiv"));
	case EStoryIfGone::Anyone:  return XWText::Ptr(TEXT("Enum.EStoryIfGone.Anyone"));
	default:                    return TEXT("?");
	}
}

/** 英文 Id：剧情表里认这几个；中文名只给人看 */
const TCHAR* GetStoryKindId(EStoryKind Kind)
{
	switch (Kind)
	{
	case EStoryKind::Opening: return TEXT("Opening");
	case EStoryKind::Advisor: return TEXT("Advisor");
	case EStoryKind::Dialog:  return TEXT("Dialog");
	case EStoryKind::Notice:  return TEXT("Notice");
	default:                  return TEXT("?");
	}
}

const TCHAR* GetStoryOnceId(EStoryOnce Once)
{
	switch (Once)
	{
	case EStoryOnce::None:    return TEXT("None");
	case EStoryOnce::PerGame: return TEXT("PerGame");
	default:                  return TEXT("?");
	}
}

const TCHAR* GetStoryRoleSourceId(EStoryRoleSource Source)
{
	switch (Source)
	{
	case EStoryRoleSource::Trigger:      return TEXT("Trigger");
	case EStoryRoleSource::TriggerOther: return TEXT("Trigger.Other");
	case EStoryRoleSource::Pick:         return TEXT("Pick");
	case EStoryRoleSource::Story:        return TEXT("Story");
	default:                             return TEXT("?");
	}
}

const TCHAR* GetStoryIfGoneId(EStoryIfGone IfGone)
{
	switch (IfGone)
	{
	case EStoryIfGone::Skip:    return TEXT("Skip");
	case EStoryIfGone::SameCiv: return TEXT("SameCiv");
	case EStoryIfGone::Anyone:  return TEXT("Anyone");
	default:                    return TEXT("?");
	}
}

const TCHAR* GetStoryLayerId(EStoryLayer Layer)
{
	switch (Layer)
	{
	case EStoryLayer::Fragment: return TEXT("Fragment");
	case EStoryLayer::Main:     return TEXT("Main");
	case EStoryLayer::Hint:     return TEXT("Hint");
	case EStoryLayer::Ending:   return TEXT("Ending");
	default:                    return TEXT("?");
	}
}

const TCHAR* GetStoryCompareText(EStoryCompare Compare)
{
	switch (Compare)
	{
	case EStoryCompare::Eq:       return TEXT("==");
	case EStoryCompare::Ne:       return TEXT("!=");
	case EStoryCompare::Ge:       return TEXT(">=");
	case EStoryCompare::Le:       return TEXT("<=");
	case EStoryCompare::Gt:       return TEXT(">");
	case EStoryCompare::Lt:       return TEXT("<");
	case EStoryCompare::Contains: return TEXT("contains");
	default:                      return TEXT("");
	}
}

namespace XWStory
{
namespace
{
	const TCHAR* WorldWho = TEXT("World");

	// ---- 字段 ----

	/** 求出来的值 */
	struct FValue
	{
		double Number = 0.0;
		/** 显示用（占位符、解释） */
		FString Text;
		/** 比较用的英文 Id（性别、信仰、途径）；空 = 拿 Text 比 */
		FString Key;
		FCivilizationHandle Civ;
		TArray<FString> List;
	};

	/** 一个登记的字段。Get 返回 false = 取不到（人没了） */
	struct FField
	{
		FString Name;
		/** 人的字段（否则是「世界」的） */
		bool bPerson = true;
		/** 带参数（`经历.倒下过`） */
		bool bParam = false;
		EStoryValueType Type = EStoryValueType::Number;
		/** 接了数据（没接的求值一律「不满足」，日志提醒） */
		bool bWired = true;
		FString Note;
		TFunction<bool(const FXWWorld&, const FPerson*, const FString&, FValue&)> Get;
		/** 带参数的字段：参数写得对不对（加载时查）；空 = 不查 */
		TFunction<bool(const FString&, FString&)> CheckParam;
		/** 触发的城 / 文明（从绑定里取，不走 Get）：0 不是 · 1 触发城 · 2 触发城.文明 · 3 触发文明 · 4 触发对方文明 · 5 触发的 Id · 6 触发的计数 */
		int32 TriggerSlot = 0;
		/** 要这个人的句柄才算得出的（关系网络）：设了就用它，不用 Get */
		TFunction<bool(const FXWWorld&, FPersonHandle, const FPerson*, const FString&, FValue&)> GetHandle;
		/** 两个人之间的：参数最后一段是另一个角色（`Rel.Trust.Other`、`Care.Other`），从绑定里取他 */
		bool bToward = false;
		TFunction<bool(const FXWWorld&, FPersonHandle, FPersonHandle, const FString&, FValue&)> GetToward;
	};

	/** 两人之间的字段的参数：`<种类>.<角色>` 或只有 `<角色>`；拆出种类与角色 */
	void SplitTowardParam(const FString& Param, FString& OutKind, FString& OutRole)
	{
		if (!Param.Split(TEXT("."), &OutKind, &OutRole, ESearchCase::CaseSensitive, ESearchDir::FromEnd)) { OutKind.Reset(); OutRole = Param; }
	}

	/** 他对多少人有某种在乎 / 仇恨（关系网络里他的那本账，对人的） */
	int32 CountTies(const FXWWorld& World, FPersonHandle H, TFunctionRef<bool(FPersonHandle)> Pred)
	{
		const FRelationBook* Book = XWNetwork::FindBook(World, FNetNode::Of(H));
		int32 N = 0;
		if (!Book) { return 0; }
		for (const FRelationTie& Tie : Book->Ties)
		{
			const FPersonHandle T = Tie.Target.AsPerson();
			if (T.IsSet() && T != H && World.GetEntities().FindPerson(T) && Pred(T)) { ++N; }
		}
		return N;
	}

	/** 他对谁有这个身份（恋人、挚爱、结义……） */
	bool HasAnyLabel(const FXWWorld& World, FPersonHandle H, const TCHAR* Label)
	{
		const FRelationBook* Book = XWNetwork::FindBook(World, FNetNode::Of(H));
		if (!Book) { return false; }
		for (const FRelationTie& Tie : Book->Ties) { if (Tie.Target.AsPerson().IsSet() && Tie.HasLabel(Label) && World.GetEntities().FindPerson(Tie.Target.AsPerson())) { return true; } }
		return false;
	}

	/** 剧情参数：`<Id>`（发生过没有）· `<Id>.Choice` / `<Id>.ChoiceN`（第 N 次抉择选了第几项）· `<Id>.TurnsAgo`。OutChoice：第几次抉择（1 起），0 = 不问选项 */
	void SplitStoryParam(const FString& Param, FString& OutId, FString& OutSuffix, int32& OutChoice)
	{
		OutId = Param;
		OutSuffix.Reset();
		OutChoice = 0;
		FString Head, Tail;
		if (!Param.Split(TEXT("."), &Head, &Tail, ESearchCase::CaseSensitive, ESearchDir::FromEnd)) { return; }
		if (Tail == TEXT("TurnsAgo")) { OutId = Head; OutSuffix = Tail; return; }
		if (Tail.StartsWith(TEXT("Choice")))
		{
			const FString Number = Tail.RightChop(6);
			if (Number.IsEmpty() || (Number.IsNumeric() && FCString::Atoi(*Number) >= 1))
			{
				OutId = Head;
				OutSuffix = TEXT("Choice");
				OutChoice = Number.IsEmpty() ? 1 : FCString::Atoi(*Number);
			}
		}
	}

	/** 经历参数：`<经历 Id>` 或 `<经历 Id>.Segments / First / TurnsAgo` */
	bool SplitExperienceParam(const FString& Param, const FExperienceDef*& OutDef, FString& OutSuffix)
	{
		OutSuffix.Reset();
		OutDef = XWExperience::FindById(FName(*Param));
		if (OutDef) { return true; }
		FString Name;
		if (!Param.Split(TEXT("."), &Name, &OutSuffix, ESearchCase::CaseSensitive, ESearchDir::FromEnd)) { return false; }
		OutDef = XWExperience::FindById(FName(*Name));
		return OutDef && (OutSuffix == TEXT("Segments") || OutSuffix == TEXT("First") || OutSuffix == TEXT("TurnsAgo"));
	}

	/** 条件字段：人自己的（名字、四维、序列、途径、信仰、身体、神性、性格） */
	void AddPersonFields(TArray<FField>& List)
	{
		auto Person = [&List](const TCHAR* Name, EStoryValueType Type, const TCHAR* Note, TFunction<bool(const FXWWorld&, const FPerson*, const FString&, FValue&)> Get)
		{
			FField F; F.Name = Name; F.Type = Type; F.Note = Note; F.Get = MoveTemp(Get);
			List.Add(MoveTemp(F));
		};
		Person(TEXT("Name"), EStoryValueType::Text, TEXT("name"), [](const FXWWorld&, const FPerson* P, const FString&, FValue& V) { V.Text = P->Name; return true; });
		for (int32 A = 0; A < static_cast<int32>(EAttribute::Num); ++A)
		{
			Person(GetAttributeId(static_cast<EAttribute>(A)), EStoryValueType::Number, TEXT("current attribute value"), [A](const FXWWorld&, const FPerson* P, const FString&, FValue& V) { V.Number = P->Attributes.Values[A]; return true; });
		}
		Person(TEXT("Rank"), EStoryValueType::Rank, TEXT("Mortal / Believer / Priest / Bishop / Angel / QuasiGod / God, compared by rank"), [](const FXWWorld&, const FPerson* P, const FString&, FValue& V) { V.Number = static_cast<double>(P->Rank); return true; });
		Person(TEXT("Pathway"), EStoryValueType::Text, TEXT("pathway Id (Path.Slumber ...); empty = none"), [](const FXWWorld&, const FPerson* P, const FString&, FValue& V)
		{
			const FPathwayDef* Def = P->AssignedPathway.IsNone() ? nullptr : XWPantheonContent::FindPathway(P->AssignedPathway);
			V.Text = Def ? Def->DisplayName : FString();
			V.Key = Def ? P->AssignedPathway.ToString() : FString();
			return true;
		});
		Person(TEXT("Faith"), EStoryValueType::Text, TEXT("believed god's pathway Id (Path.Slumber ...); empty = none"), [](const FXWWorld& W, const FPerson* P, const FString&, FValue& V)
		{
			const FGod* God = P->MainGod.IsSet() ? W.GetGods().Find(P->MainGod) : nullptr;
			V.Text = God ? God->Name : FString();
			V.Key = God ? God->Pathway.ToString() : FString();
			return true;
		});
		Person(TEXT("Gender"), EStoryValueType::Text, TEXT("Male / Female"), [](const FXWWorld&, const FPerson* P, const FString&, FValue& V) { V.Text = GetGenderName(P->Gender); V.Key = GetGenderId(P->Gender); return true; });
		Person(TEXT("Age"), EStoryValueType::Number, TEXT("years"), [](const FXWWorld&, const FPerson* P, const FString&, FValue& V) { V.Number = P->Age; return true; });
		Person(TEXT("Civ"), EStoryValueType::Civilization, TEXT("compare with Own (main role's civ), YogCiv, a civ name, or another role's civ"), [](const FXWWorld&, const FPerson* P, const FString&, FValue& V) { V.Civ = P->Civilization; return true; });
		Person(TEXT("InCity"), EStoryValueType::Bool, TEXT("is a citizen"), [](const FXWWorld&, const FPerson* P, const FString&, FValue& V) { V.Number = P->State == EPersonState::InCity ? 1.0 : 0.0; return true; });
		Person(TEXT("OnMap"), EStoryValueType::Bool, TEXT("standing on the map"), [](const FXWWorld&, const FPerson* P, const FString&, FValue& V) { V.Number = P->IsOnMap() ? 1.0 : 0.0; return true; });
		Person(TEXT("Downed"), EStoryValueType::Bool, TEXT("downed"), [](const FXWWorld&, const FPerson* P, const FString&, FValue& V) { V.Number = P->IsIncapacitated() ? 1.0 : 0.0; return true; });
		Person(TEXT("IsMonster"), EStoryValueType::Bool, TEXT("neutral monster"), [](const FXWWorld&, const FPerson* P, const FString&, FValue& V) { V.Number = P->IsMonster() ? 1.0 : 0.0; return true; });
		Person(TEXT("Divinity"), EStoryValueType::Number, TEXT("held divinity"), [](const FXWWorld&, const FPerson* P, const FString&, FValue& V) { V.Number = P->GetHeldDivinity(); return true; });
		Person(TEXT("DivinityCap"), EStoryValueType::Number, TEXT("divinity ceiling"), [](const FXWWorld&, const FPerson* P, const FString&, FValue& V) { V.Number = P->GetDivinityCeiling(); return true; });
		Person(TEXT("ReasonCapacity"), EStoryValueType::Number, TEXT("reason capacity"), [](const FXWWorld&, const FPerson* P, const FString&, FValue& V) { V.Number = P->ReasonCapacity; return true; });
		// 荣格八维：类型、功能栈四个位置、八个功能分。没有四根轴（+1 / −1）
		Person(TEXT("Personality.Type"), EStoryValueType::Text, TEXT("sixteen-type letters (INTJ ...); empty = none"), [](const FXWWorld&, const FPerson* P, const FString&, FValue& V) { V.Text = P->Personality.Type.IsNone() ? FString() : P->Personality.Type.ToString(); return true; });
		{
			const TCHAR* Positions[4] = { TEXT("Personality.Dominant"), TEXT("Personality.Auxiliary"), TEXT("Personality.Tertiary"), TEXT("Personality.Inferior") };
			for (int32 I = 0; I < 4; ++I)
			{
				Person(Positions[I], EStoryValueType::Text, TEXT("function Id in this stack position (Ni Ne Si Se Ti Te Fi Fe); empty = none"), [I](const FXWWorld&, const FPerson* P, const FString&, FValue& V)
				{
					const FPersonalityTypeDef* Type = XWPersonality::FindType(P->Personality.Type);
					V.Text = Type ? FString(GetCognitiveFunctionId(Type->Stack[I])) : FString();
					return true;
				});
			}
		}
		for (int32 F = 0; F < static_cast<int32>(ECognitiveFunction::Num); ++F)
		{
			Person(*(FString(TEXT("Personality.")) + GetCognitiveFunctionId(static_cast<ECognitiveFunction>(F))), EStoryValueType::Number, TEXT("function score 0 ~ 100"), [F](const FXWWorld&, const FPerson* P, const FString&, FValue& V) { V.Number = P->Personality.Functions[F]; return true; });
		}
	}

	/** 条件字段：关系网络里的（心境、认同、忠诚、在乎与怨恨、情爱、标签，两人之间的关系） */
	void AddRelationFields(TArray<FField>& List)
	{
		// ---- 关系网络（选角条件读关系网络） ----
		auto PersonH = [&List](const TCHAR* Name, EStoryValueType Type, const TCHAR* Note, TFunction<bool(const FXWWorld&, FPersonHandle, const FPerson*, const FString&, FValue&)> Get)
		{
			FField F; F.Name = Name; F.Type = Type; F.Note = Note; F.GetHandle = MoveTemp(Get);
			F.Get = [](const FXWWorld&, const FPerson*, const FString&, FValue&) { return false; };
			List.Add(MoveTemp(F));
		};
		auto Rel = [](const FXWWorld& W, FPersonHandle H, const TCHAR* Kind, FNetNode To) { return To.IsSet() ? static_cast<double>(XWNetwork::Get(W, FNetNode::Of(H), Kind, To)) : 0.0; };
		PersonH(TEXT("IsProtagonist"), EStoryValueType::Bool, TEXT("the protagonist (Yog's agent)"), [](const FXWWorld&, FPersonHandle, const FPerson* P, const FString&, FValue& V) { V.Number = P->bProtagonist ? 1.0 : 0.0; return true; });
		PersonH(TEXT("IsKing"), EStoryValueType::Bool, TEXT("the head of his civilization"), [](const FXWWorld& W, FPersonHandle H, const FPerson* P, const FString&, FValue& V) { V.Number = P->Civilization.IsSet() && W.GetRulerOf(P->Civilization) == H ? 1.0 : 0.0; return true; });
		{
			FField F; F.Name = TEXT("Mood"); F.bParam = true; F.Type = EStoryValueType::Number;
			F.Note = TEXT("Mood.<Grief / Anger / Terror / Joy / Despair> = his mood 0 ~ 100");
			F.Get = [](const FXWWorld&, const FPerson*, const FString&, FValue&) { return false; };
			F.GetHandle = [](const FXWWorld& W, FPersonHandle H, const FPerson*, const FString& Param, FValue& V) { V.Number = XWNetwork::Get(W, FNetNode::Of(H), FName(*Param), FNetNode::Of(H)); return true; };
			F.CheckParam = [](const FString& Param, FString& OutError)
			{
				const FRelationKindDef* Def = XWNetwork::FindKind(FName(*Param));
				if (Def && Def->Target == ENetNodeKind::Self) { return true; }
				OutError = FString::Printf(TEXT("\"%s\" is not a mood kind (Grief / Anger / Terror / Joy / Despair)"), *Param);
				return false;
			};
			List.Add(MoveTemp(F));
		}
		PersonH(TEXT("Identification"), EStoryValueType::Number, TEXT("identification with his own civilization 0 ~ 100"), [Rel](const FXWWorld& W, FPersonHandle H, const FPerson* P, const FString&, FValue& V) { V.Number = Rel(W, H, TEXT("Identification"), FNetNode::Of(P->Civilization)); return true; });
		PersonH(TEXT("Loyalty"), EStoryValueType::Number, TEXT("loyalty to the head of his civilization 0 ~ 100"), [Rel](const FXWWorld& W, FPersonHandle H, const FPerson* P, const FString&, FValue& V) { V.Number = Rel(W, H, TEXT("Loyalty"), FNetNode::Of(W.GetRulerOf(P->Civilization))); return true; });
		PersonH(TEXT("TrustHero"), EStoryValueType::Number, TEXT("trust in the protagonist 0 ~ 100"), [Rel](const FXWWorld& W, FPersonHandle H, const FPerson*, const FString&, FValue& V) { V.Number = Rel(W, H, TEXT("Trust"), FNetNode::Of(W.GetProtagonist())); return true; });
		PersonH(TEXT("FaithLevel"), EStoryValueType::Number, TEXT("faith in his main god 0 ~ 100 (0 = believes in none)"), [Rel](const FXWWorld& W, FPersonHandle H, const FPerson* P, const FString&, FValue& V) { V.Number = Rel(W, H, TEXT("Faith"), FNetNode::Of(P->MainGod)); return true; });
		PersonH(TEXT("CareCount"), EStoryValueType::Number, TEXT("how many living people he cares about (care >= 40)"), [](const FXWWorld& W, FPersonHandle H, const FPerson*, const FString&, FValue& V)
		{
			V.Number = CountTies(W, H, [&W, H](FPersonHandle T) { return XWBonds::GetCare(W, H, T) >= XWParams::Get<FStoryParams>().CountCareLine; });
			return true;
		});
		PersonH(TEXT("GrudgeCount"), EStoryValueType::Number, TEXT("how many living people he holds a grudge against (grudge >= 40)"), [](const FXWWorld& W, FPersonHandle H, const FPerson*, const FString&, FValue& V)
		{
			V.Number = CountTies(W, H, [&W, H](FPersonHandle T) { return XWBonds::GetGrudge(W, H, T) >= XWParams::Get<FStoryParams>().CountGrudgeLine; });
			return true;
		});
		PersonH(TEXT("Orientation"), EStoryValueType::Text, TEXT("sexual orientation Id (L6)"), [](const FXWWorld& W, FPersonHandle H, const FPerson*, const FString&, FValue& V) { V.Text = GetOrientationId(XWBonds::GetOrientation(W, H)); return true; });
		PersonH(TEXT("HasSpouse"), EStoryValueType::Bool, TEXT("married, spouse alive"), [](const FXWWorld& W, FPersonHandle H, const FPerson*, const FString&, FValue& V) { V.Number = HasAnyLabel(W, H, TEXT("Spouse")) ? 1.0 : 0.0; return true; });
		PersonH(TEXT("HasLover"), EStoryValueType::Bool, TEXT("has a living lover"), [](const FXWWorld& W, FPersonHandle H, const FPerson*, const FString&, FValue& V) { V.Number = HasAnyLabel(W, H, TEXT("Lover")) ? 1.0 : 0.0; return true; });
		PersonH(TEXT("HasSoulmate"), EStoryValueType::Bool, TEXT("has a living soulmate (L6)"), [](const FXWWorld& W, FPersonHandle H, const FPerson*, const FString&, FValue& V) { V.Number = HasAnyLabel(W, H, TEXT("Soulmate")) ? 1.0 : 0.0; return true; });
		PersonH(TEXT("HasSwornSibling"), EStoryValueType::Bool, TEXT("has a living sworn sibling (L6)"), [](const FXWWorld& W, FPersonHandle H, const FPerson*, const FString&, FValue& V) { V.Number = HasAnyLabel(W, H, TEXT("SwornSibling")) ? 1.0 : 0.0; return true; });
		PersonH(TEXT("IsAdmirer"), EStoryValueType::Bool, TEXT("admires the head of his civilization (L6)"), [](const FXWWorld& W, FPersonHandle H, const FPerson* P, const FString&, FValue& V) { V.Number = XWRomance::IsAdmirer(W, H, W.GetRulerOf(P->Civilization)) ? 1.0 : 0.0; return true; });
		PersonH(TEXT("Tags"), EStoryValueType::List, TEXT("tags stories put on him (Lean.Curious ...); use contains"), [](const FXWWorld& W, FPersonHandle H, const FPerson*, const FString&, FValue& V)
		{
			TArray<FName> Tags;
			XWStoryEngine::GetTags(W, H, Tags);
			for (FName T : Tags) { V.List.Add(T.ToString()); }
			V.Text = FString::Join(V.List, TEXT(", "));
			return true;
		});
		auto Toward = [&List](const TCHAR* Name, EStoryValueType Type, bool bKind, const TCHAR* Note, TFunction<bool(const FXWWorld&, FPersonHandle, FPersonHandle, const FString&, FValue&)> Get)
		{
			FField F; F.Name = Name; F.bParam = true; F.bToward = true; F.Type = Type; F.Note = Note; F.GetToward = MoveTemp(Get);
			F.Get = [](const FXWWorld&, const FPerson*, const FString&, FValue&) { return false; };
			F.CheckParam = [bKind](const FString& Param, FString& OutError)
			{
				FString Kind, Role;
				SplitTowardParam(Param, Kind, Role);
				if (!bKind) { if (Kind.IsEmpty()) { return true; } OutError = TEXT("write <field>.<role>"); return false; }
				const FRelationKindDef* Def = XWNetwork::FindKind(FName(*Kind));
				if (Def && Def->Target == ENetNodeKind::Person) { return true; }
				OutError = FString::Printf(TEXT("\"%s\" is not a relation kind toward a person (write <field>.<kind>.<role>)"), *Kind);
				return false;
			};
			List.Add(MoveTemp(F));
		};
		Toward(TEXT("Rel"), EStoryValueType::Number, true, TEXT("Rel.<kind>.<role> = his value of that relation toward the other role (Trust, Affection, Hatred ...)"),
			[](const FXWWorld& W, FPersonHandle H, FPersonHandle O, const FString& Kind, FValue& V) { V.Number = XWNetwork::Get(W, FNetNode::Of(H), FName(*Kind), FNetNode::Of(O)); return true; });
		Toward(TEXT("Label"), EStoryValueType::Bool, true, TEXT("Label.<kind>.<role> = he has that bond toward the other role (Lover, Spouse, SwornSibling, Soulmate ...)"),
			[](const FXWWorld& W, FPersonHandle H, FPersonHandle O, const FString& Kind, FValue& V) { V.Number = XWNetwork::HasLabel(W, FNetNode::Of(H), FName(*Kind), FNetNode::Of(O)) ? 1.0 : 0.0; return true; });
		Toward(TEXT("Care"), EStoryValueType::Number, false, TEXT("Care.<role> = how much he cares about the other role (XWBonds::GetCare)"),
			[](const FXWWorld& W, FPersonHandle H, FPersonHandle O, const FString&, FValue& V) { V.Number = XWBonds::GetCare(W, H, O); return true; });
		Toward(TEXT("Grudge"), EStoryValueType::Number, false, TEXT("Grudge.<role> = his grudge against the other role (XWBonds::GetGrudge)"),
			[](const FXWWorld& W, FPersonHandle H, FPersonHandle O, const FString&, FValue& V) { V.Number = XWBonds::GetGrudge(W, H, O); return true; });
	}

	/** 条件字段：经历、角色词条、剧情记录 */
	void AddRecordFields(TArray<FField>& List)
	{
		{
			FField F; F.Name = TEXT("Experience"); F.bParam = true; F.Type = EStoryValueType::Number;
			F.Note = TEXT("Experience.<Id> = total count; .Segments = segments; .First = turn of the first one; .TurnsAgo = turns since the last one (the last two are unavailable when it never happened). Ids are in Experiences.csv");
			F.Get = [](const FXWWorld& W, const FPerson* P, const FString& Param, FValue& V)
			{
				const FExperienceDef* Def = nullptr;
				FString Suffix;
				if (!SplitExperienceParam(Param, Def, Suffix)) { return false; }
				if (Suffix.IsEmpty()) { V.Number = P->Experiences.GetCount(Def->Id); return true; }
				if (Suffix == TEXT("Segments")) { V.Number = P->Experiences.GetSegmentCount(Def->Id); return true; }
				const FExperienceSegment* S = Suffix == TEXT("First") ? P->Experiences.FindFirst(Def->Id) : P->Experiences.FindLast(Def->Id);
				if (!S) { return false; }
				V.Number = Suffix == TEXT("First") ? S->FirstTurn : W.GetCurrentTurn() - S->LastTurn;
				return true;
			};
			F.CheckParam = [](const FString& Param, FString& OutError)
			{
				const FExperienceDef* Def = nullptr;
				FString Suffix;
				if (SplitExperienceParam(Param, Def, Suffix)) { return true; }
				OutError = FString::Printf(TEXT("\"%s\" is not an experience Id in Experiences.csv (may end with .Segments / .First / .TurnsAgo)"), *Param);
				return false;
			};
			List.Add(MoveTemp(F));
		}
		{
			FField F; F.Name = TEXT("Tag"); F.bParam = true; F.Type = EStoryValueType::Bool;
			F.Note = TEXT("Tag.<Id> = he carries that written persona tag (PersonaTags.csv: origin, random, acquired); computed ones (Adept, Mutation, Boon, Gazed) are not included");
			F.Get = [](const FXWWorld&, const FPerson* P, const FString& Param, FValue& V) { V.Number = P->PersonaTags.Contains(FName(*Param)) ? 1.0 : 0.0; return true; };
			F.CheckParam = [](const FString& Param, FString& OutError)
			{
				if (XWPersonaTags::Find(FName(*Param))) { return true; }
				OutError = FString::Printf(TEXT("\"%s\" is not a tag Id in PersonaTags.csv"), *Param);
				return false;
			};
			List.Add(MoveTemp(F));
		}
		{
			FField F; F.Name = TEXT("Story"); F.bPerson = false; F.bParam = true; F.Type = EStoryValueType::Number;
			F.Note = TEXT("Story.<Id> = happened or not (write the field alone); .Choice = option picked at the first choice, .Choice2 / .Choice3 = second, third; .TurnsAgo = turns since it happened (unavailable when it never happened)");
			F.Get = [](const FXWWorld& W, const FPerson*, const FString& Param, FValue& V)
			{
				FString Id, Suffix;
				int32 Choice = 0;
				SplitStoryParam(Param, Id, Suffix, Choice);
				const FStoryRecord* Record = XWStoryEngine::FindRecord(W, Id);
				if (Suffix.IsEmpty()) { V.Number = Record ? 1.0 : 0.0; return true; }
				if (!Record) { return false; }
				if (Suffix == TEXT("TurnsAgo")) { V.Number = W.GetCurrentTurn() - Record->Turn; return true; }
				if (!Record->Choices.IsValidIndex(Choice - 1)) { return false; }
				V.Number = Record->Choices[Choice - 1];
				return true;
			};
			List.Add(MoveTemp(F));   // 写的 Id 在不在，读完整张表以后查（CheckStoryReferences）
		}
	}

	/** 条件字段：世界上的事（触发的城与文明、犹格的城、张力、神谕、线索、回合） */
	void AddWorldFields(TArray<FField>& List)
	{
		{
			auto Trigger = [&List](const TCHAR* Name, EStoryValueType Type, int32 Slot, const TCHAR* Note)
			{
				FField F; F.Name = Name; F.bPerson = false; F.Type = Type; F.TriggerSlot = Slot; F.Note = Note;
				F.Get = [](const FXWWorld&, const FPerson*, const FString&, FValue&) { return false; };
				List.Add(MoveTemp(F));
			};
			Trigger(TEXT("TriggerCity"), EStoryValueType::Text, 1, TEXT("the city of CityAttacked / CityCaptured (name); unavailable for other triggers"));
			Trigger(TEXT("TriggerCity.Civ"), EStoryValueType::Civilization, 2, TEXT("that city's current owner"));
			Trigger(TEXT("TriggerCiv"), EStoryValueType::Civilization, 3, TEXT("CityAttacked = owner; CityCaptured = new owner; CivMet = the civ that met the other"));
			Trigger(TEXT("TriggerOtherCiv"), EStoryValueType::Civilization, 4, TEXT("CityCaptured = former owner; CivMet = the civ that was met"));
			Trigger(TEXT("TriggerId"), EStoryValueType::Text, 5, TEXT("Id of the world event / chronicle (edict, oracle template, explore template ...); Ending = the cause of death"));
			Trigger(TEXT("TriggerCount"), EStoryValueType::Number, 6, TEXT("Count of the world event / chronicle"));
		}
		{
			FField F; F.Name = TEXT("YogCities"); F.bPerson = false; F.Type = EStoryValueType::Number; F.Note = TEXT("cities of Yog's civilization");
			F.Get = [](const FXWWorld& W, const FPerson*, const FString&, FValue& V) { TArray<FCityHandle> C; W.GetCities().GetCitiesOf(XWYogStart::FindYogCivilization(W), C); V.Number = C.Num(); return true; };
			List.Add(MoveTemp(F));
		}
		{
			FField F; F.Name = TEXT("Tension"); F.bPerson = false; F.Type = EStoryValueType::Number; F.Note = TEXT("storyteller tension of Yog's civilization now (L8a)");
			F.Get = [](const FXWWorld& W, const FPerson*, const FString&, FValue& V) { V.Number = XWStoryEngine::GetTension(W, XWYogStart::FindYogCivilization(W)); return true; };
			List.Add(MoveTemp(F));
		}
		{
			FField F; F.Name = TEXT("OracleFulfilled"); F.bPerson = false; F.bParam = true; F.Type = EStoryValueType::Number;
			F.Note = TEXT("OracleFulfilled.<arcana Id> = how many oracle cards of that arcana Yog's civilization fulfilled (chronicle)");
			F.Get = [](const FXWWorld& W, const FPerson*, const FString& Param, FValue& V)
			{
				const FCivilizationHandle Yog = XWYogStart::FindYogCivilization(W);
				int32 N = 0;
				for (const FChronicleEntry& E : W.GetChronicle().GetEntries()) { if (E.Kind == EChronicleKind::OracleFulfilled && E.Civ == Yog && E.Id == FName(*Param)) { ++N; } }
				V.Number = N;
				return true;
			};
			List.Add(MoveTemp(F));
		}
		{
			FField F; F.Name = TEXT("Clue"); F.bPerson = false; F.bParam = true; F.Type = EStoryValueType::Number;
			F.Note = TEXT("Clue.<clue Id> = how many errands of Yog's civilization brought back that clue (Clue.AbyssEcho ..., L5d)");
			F.Get = [](const FXWWorld& W, const FPerson*, const FString& Param, FValue& V)
			{
				const FCivilizationHandle Yog = XWYogStart::FindYogCivilization(W);
				const FName Clue(*(TEXT("Clue.") + Param));
				int32 N = 0;
				for (const FErrand& E : W.Errands.List)
				{
					const FPerson* Leader = W.GetEntities().FindPerson(E.Leader);
					const bool bYog = E.Beneficiary.AsCivilization() == Yog || (Leader && Leader->Civilization == Yog);
					if (bYog && Yog.IsSet() && E.Clues.Contains(Clue)) { ++N; }
				}
				V.Number = N;
				return true;
			};
			List.Add(MoveTemp(F));
		}
		{
			FField F; F.Name = TEXT("Turn"); F.bPerson = false; F.Type = EStoryValueType::Number; F.Note = TEXT("current turn");
			F.Get = [](const FXWWorld& W, const FPerson*, const FString&, FValue& V) { V.Number = W.GetCurrentTurn(); return true; };
			List.Add(MoveTemp(F));
		}
	}

	TArray<FField>& Fields()
	{
		static TArray<FField> List;
		if (List.Num() > 0) { return List; }
		AddPersonFields(List);
		AddRelationFields(List);
		AddRecordFields(List);
		AddWorldFields(List);
		return List;
	}

	/** 按「字段[.参数]」找：先整串找，再拆出参数找带参数的 */
	const FField* FindField(const FString& Path, FString& OutParam)
	{
		OutParam.Reset();
		for (const FField& F : Fields()) { if (!F.bParam && F.Name == Path) { return &F; } }
		FString Head, Tail;
		if (Path.Split(TEXT("."), &Head, &Tail))
		{
			for (const FField& F : Fields()) { if (F.bParam && F.Name == Head) { OutParam = Tail; return &F; } }
		}
		for (const FField& F : Fields()) { if (F.bParam && F.Name == Path) { return &F; } }   // 少了参数：校验时报
		return nullptr;
	}

	const TCHAR* ValueTypeName(EStoryValueType Type)
	{
		switch (Type)
		{
		case EStoryValueType::Number:       return TEXT("number");
		case EStoryValueType::Rank:         return TEXT("rank");
		case EStoryValueType::Text:         return TEXT("text");
		case EStoryValueType::Bool:         return TEXT("yes/no");
		case EStoryValueType::Civilization: return TEXT("civilization");
		case EStoryValueType::List:         return TEXT("list");
		default:                            return TEXT("?");
		}
	}

	// ---- 触发点、Action、后果 ----

	TArray<FStoryTriggerDef>& Triggers()
	{
		static TArray<FStoryTriggerDef> List;
		if (List.Num() > 0) { return List; }
		auto Add = [](const TCHAR* Name, bool bWorld, bool bSubject, bool bOther, const TCHAR* Note)
		{
			FStoryTriggerDef T; T.Name = Name; T.bWorld = bWorld; T.bSubject = bSubject; T.bOther = bOther; T.Note = Note;
			List.Add(MoveTemp(T));
		};
		Add(TEXT("TurnStart"), true, false, false, TEXT("every turn start; the main role is picked from the world"));
		Add(TEXT("Born"), true, true, false, TEXT("subject = the newborn"));
		Add(TEXT("Promoted"), true, true, false, TEXT("subject = the promoted person"));
		Add(TEXT("Downed"), true, true, true, TEXT("subject = the downed person, other = who downed them"));
		Add(TEXT("Rescued"), true, true, true, TEXT("subject = the rescued person, other = the rescuer"));
		Add(TEXT("Felled"), true, true, true, TEXT("subject = the attacker, other = who was downed"));
		Add(TEXT("FirstOut"), true, true, false, TEXT("subject = who first stood on the map"));
		Add(TEXT("TrialCleared"), true, true, false, TEXT("subject = the team leader"));
		Add(TEXT("CityAttacked"), true, false, false, TEXT("city defense hit"));
		Add(TEXT("CityCaptured"), true, false, false, TEXT("city changed owner"));
		Add(TEXT("CivMet"), true, false, false, TEXT("first contact with a civ (world event CivMet; TriggerCiv met TriggerOtherCiv)"));
		Add(TEXT("Ending"), true, true, true, TEXT("the protagonist died; subject = the protagonist, other = who killed him, TriggerId = cause (L8a)"));
		Add(TEXT("GameStart"), false, false, false, TEXT("presentation: a new game, before entering the map"));
		Add(TEXT("Manual"), false, false, false, TEXT("presentation: shown by Id from code (game over, generic chronicle notice ...)"));
		for (int32 K = 0; K < static_cast<int32>(EChronicleKind::Num); ++K)
		{
			Add(*(FString(TEXT("Chronicle.")) + GetChronicleKindId(static_cast<EChronicleKind>(K))), true, true, false, TEXT("this chronicle kind; subject = the record's person (if any)"));
		}
		for (int32 K = 0; K < static_cast<int32>(EWorldEventKind::Num); ++K)   // 每种世界事件：当事人 = Person，对方 = Other
		{
			if (static_cast<EWorldEventKind>(K) == EWorldEventKind::Chronicle) { continue; }
			Add(*(FString(TEXT("Event.")) + GetWorldEventKindId(static_cast<EWorldEventKind>(K))), true, true, true, TEXT("this world event; subject = Person, other = Other"));
		}
		return List;
	}

	const TArray<FString>& Actions()
	{
		static const TArray<FString> List = { TEXT("Close"), TEXT("SkipOpening"), TEXT("OpenCharacterMaker"), TEXT("TutorialOn"), TEXT("TutorialOff") };
		return List;
	}

	/** 后果 */
	const TArray<FString>& Effects()
	{
		static const TArray<FString> List = { TEXT("AddExperience"), TEXT("ModifyAttribute"), TEXT("GiveGold"), TEXT("GiveResource"), TEXT("ModifyOpinion"), TEXT("ScheduleStory"),
			TEXT("SetTag"), TEXT("AddRelation"), TEXT("RevealSite"), TEXT("JoinErrandOf") };
		return List;
	}

	// ---- 表 ----

	struct FTable
	{
		TArray<FStoryDef> Stories;
		TMap<FString, int32> IdToIndex;
		TArray<FStorySpeaker> Speakers;
		bool bLoaded = false;
		int32 Generation = 0;
		/** 中文原文的副本：切语言时先还原成它，再盖上那种语言的覆盖层 */
		TArray<FStoryDef> Source;
		TArray<FStorySpeaker> SourceSpeakers;
		/** 盖覆盖层时文字表的修订号：变了（切语言、重读）就重盖 */
		uint32 TextRevision = 0;
	};

	FTable& Table()
	{
		static FTable T;
		return T;
	}

	void ApplyLanguage(TArray<FString>& OutErrors);   // 定义在下面

	void EnsureLoaded()
	{
		if (Table().bLoaded)
		{
			if (Table().TextRevision != XWText::GetRevision())   // 切了语言或重读了文字表：重盖覆盖层
			{
				TArray<FString> Errors;
				ApplyLanguage(Errors);
				XWData::LogErrors(TEXT("Story"), Errors);
			}
			return;
		}
		TArray<FString> Errors;
		Reload(Errors);
		XWData::LogErrors(TEXT("Story"), Errors);
	}

	constexpr int32 FormatVersion = 1;
	const TCHAR* SpeakerFile = TEXT("_Speakers.json");

	bool ReadJsonFile(const FString& Path, const FString& Name, TSharedPtr<FJsonObject>& Out, TArray<FString>& OutErrors)
	{
		FString Text;
		if (!FFileHelper::LoadFileToString(Text, *Path))
		{
			OutErrors.Add(FString::Printf(TEXT("%s cannot be read"), *Name));
			return false;
		}
		const TSharedRef<TJsonReader<>> Reader = TJsonReaderFactory<>::Create(Text);
		if (!FJsonSerializer::Deserialize(Reader, Out) || !Out.IsValid())
		{
			OutErrors.Add(FString::Printf(TEXT("%s is not valid JSON: %s"), *Name, *Reader->GetErrorMessage()));
			return false;
		}
		int32 Version = 0;
		if (!Out->TryGetNumberField(TEXT("Version"), Version) || Version != FormatVersion)
		{
			OutErrors.Add(FString::Printf(TEXT("%s Version must be %d"), *Name, FormatVersion));
			return false;
		}
		return true;
	}

	FString GetString(const TSharedPtr<FJsonObject>& Obj, const TCHAR* Key)
	{
		FString S;
		Obj->TryGetStringField(Key, S);
		return S.TrimStartAndEnd();
	}

	// ---- 条件的解析 ----

	struct FParseContext
	{
		/** 报错前缀：「文件 · 剧情 Id」 */
		FString Where;
		const FStoryDef* Story = nullptr;
		TArray<FString>* Errors = nullptr;

		void Error(const FString& Text) const { Errors->Add(FString::Printf(TEXT("%s: %s"), *Where, *Text)); }
		bool IsWho(const FString& Who) const { return Who == WorldWho || (Story && Story->FindRole(Who)); }
	};

	/** 「谁.字段[.参数]」：谁要是角色或「世界」，字段要登记过 */
	bool ParseFieldRef(const FString& Text, FStoryOperand& Out, const FField*& OutField, const FParseContext& Ctx, bool bReport)
	{
		OutField = nullptr;
		FString Who, Path;
		if (!Text.Split(TEXT("."), &Who, &Path)) { if (bReport) { Ctx.Error(FString::Printf(TEXT("\"%s\" must be written as <who>.<field>"), *Text)); } return false; }
		if (!Ctx.IsWho(Who)) { if (bReport) { Ctx.Error(FString::Printf(TEXT("\"%s\": \"%s\" is neither a role of this story nor World"), *Text, *Who)); } return false; }
		FString Param;
		const FField* Field = FindField(Path, Param);
		if (!Field) { if (bReport) { Ctx.Error(FString::Printf(TEXT("\"%s\": field \"%s\" is not registered"), *Text, *Path)); } return false; }
		if (Field->bPerson != (Who != WorldWho))
		{
			if (bReport) { Ctx.Error(FString::Printf(TEXT("\"%s\": \"%s\" is a field of %s"), *Text, *Field->Name, Field->bPerson ? TEXT("a person") : TEXT("World"))); }
			return false;
		}
		if (Field->bParam && Param.IsEmpty()) { if (bReport) { Ctx.Error(FString::Printf(TEXT("\"%s\": \"%s\" needs a parameter (%s.<kind>)"), *Text, *Field->Name, *Field->Name)); } return false; }
		if (FString ParamError; Field->CheckParam && !Field->CheckParam(Param, ParamError)) { if (bReport) { Ctx.Error(FString::Printf(TEXT("\"%s\": %s"), *Text, *ParamError)); } return false; }
		if (Field->bToward)   // 两人之间：最后一段要是这段剧情的角色
		{
			FString Kind, Role;
			SplitTowardParam(Param, Kind, Role);
			if (!Ctx.Story || !Ctx.Story->FindRole(Role)) { if (bReport) { Ctx.Error(FString::Printf(TEXT("\"%s\": \"%s\" is not a role of this story"), *Text, *Role)); } return false; }
		}
		Out.bField = true;
		Out.Who = Who;
		Out.Field = Field->Name;
		Out.Param = Param;
		OutField = Field;
		return true;
	}

	bool ParseRank(const FString& Text, double& Out)
	{
		for (int32 R = 0; R < static_cast<int32>(ESequenceRank::Num); ++R)
		{
			if (Text == GetSequenceRankId(static_cast<ESequenceRank>(R))) { Out = R; return true; }
		}
		if (Text.IsNumeric()) { Out = FCString::Atod(*Text); return true; }
		return false;
	}

	bool CompareAllowed(EStoryValueType Type, EStoryCompare Compare)
	{
		switch (Type)
		{
		case EStoryValueType::Number:
		case EStoryValueType::Rank:         return Compare != EStoryCompare::Contains && (Compare != EStoryCompare::None || Type == EStoryValueType::Number);
		case EStoryValueType::Bool:         return Compare == EStoryCompare::None || Compare == EStoryCompare::Eq || Compare == EStoryCompare::Ne;
		case EStoryValueType::Text:
		case EStoryValueType::Civilization: return Compare == EStoryCompare::Eq || Compare == EStoryCompare::Ne;
		case EStoryValueType::List:         return Compare == EStoryCompare::Contains;
		default:                            return false;
		}
	}

	/** 一行「谁.字段 比较 值」 */
	void ParseLeaf(const FString& Raw, FStoryCondition& Out, const FParseContext& Ctx)
	{
		Out.Logic = EStoryLogic::Leaf;
		Out.Text = Raw.TrimStartAndEnd();
		TArray<FString> Parts;
		Out.Text.ParseIntoArrayWS(Parts);
		if (Parts.Num() == 0) { Ctx.Error(TEXT("empty condition line")); return; }

		const FField* LeftField = nullptr;
		if (!ParseFieldRef(Parts[0], Out.Left, LeftField, Ctx, true)) { return; }
		if (Parts.Num() == 1)
		{
			Out.Compare = EStoryCompare::None;
		}
		else
		{
			static const TPair<const TCHAR*, EStoryCompare> Ops[] = {
				{ TEXT("=="), EStoryCompare::Eq }, { TEXT("!="), EStoryCompare::Ne }, { TEXT(">="), EStoryCompare::Ge }, { TEXT("<="), EStoryCompare::Le },
				{ TEXT(">"), EStoryCompare::Gt }, { TEXT("<"), EStoryCompare::Lt }, { TEXT("contains"), EStoryCompare::Contains } };
			bool bFound = false;
			for (const TPair<const TCHAR*, EStoryCompare>& Op : Ops) { if (Parts[1] == Op.Key) { Out.Compare = Op.Value; bFound = true; break; } }
			if (!bFound) { Ctx.Error(FString::Printf(TEXT("\"%s\": unknown comparison \"%s\" (== != >= <= > < contains)"), *Out.Text, *Parts[1])); return; }
			if (Parts.Num() < 3) { Ctx.Error(FString::Printf(TEXT("\"%s\": value missing after the comparison"), *Out.Text)); return; }
		}
		if (!CompareAllowed(LeftField->Type, Out.Compare))
		{
			Ctx.Error(FString::Printf(TEXT("\"%s\": \"%s\" is %s, cannot use \"%s\""), *Out.Text, *LeftField->Name, ValueTypeName(LeftField->Type),
				Out.Compare == EStoryCompare::None ? TEXT("field alone") : GetStoryCompareText(Out.Compare)));
			return;
		}
		if (Out.Compare == EStoryCompare::None) { return; }

		// 右边：别的角色的字段，或字面值（剩下的几段合起来）
		const FString RightText = FString::Join(TArrayView<const FString>(Parts).RightChop(2), TEXT(" "));
		FStoryOperand RightRef;
		const FField* RightField = nullptr;
		if (ParseFieldRef(RightText, RightRef, RightField, Ctx, false))
		{
			const bool bSameKind = RightField->Type == LeftField->Type
				|| (LeftField->Type == EStoryValueType::List && RightField->Type == EStoryValueType::Text);
			if (!bSameKind) { Ctx.Error(FString::Printf(TEXT("\"%s\": the two sides have different types (%s / %s)"), *Out.Text, ValueTypeName(LeftField->Type), ValueTypeName(RightField->Type))); return; }
			Out.Right = RightRef;
			return;
		}
		Out.Right.bField = false;
		Out.Right.Literal = RightText;
		double Number = 0.0;
		switch (LeftField->Type)
		{
		case EStoryValueType::Number:
			if (!RightText.IsNumeric()) { Ctx.Error(FString::Printf(TEXT("\"%s\": \"%s\" compares numbers, got \"%s\""), *Out.Text, *LeftField->Name, *RightText)); }
			break;
		case EStoryValueType::Rank:
			if (!ParseRank(RightText, Number)) { Ctx.Error(FString::Printf(TEXT("\"%s\": \"%s\" is not a rank Id (Mortal, Believer ... God)"), *Out.Text, *RightText)); }
			break;
		case EStoryValueType::Bool:
			if (RightText != TEXT("Yes") && RightText != TEXT("No")) { Ctx.Error(FString::Printf(TEXT("\"%s\": must be Yes or No"), *Out.Text)); }
			break;
		default:
			break;
		}
	}

	/** 条件：字符串 = 一行；数组 = 全部；对象 = 「全部」「任一」「不」之一 */
	void ParseCondition(const TSharedPtr<FJsonValue>& Value, FStoryCondition& Out, const FParseContext& Ctx)
	{
		Out = FStoryCondition();
		if (!Value.IsValid() || Value->IsNull()) { return; }
		FString Text;
		if (Value->TryGetString(Text)) { ParseLeaf(Text, Out, Ctx); return; }
		const TArray<TSharedPtr<FJsonValue>>* Array = nullptr;
		if (Value->TryGetArray(Array))
		{
			Out.Logic = EStoryLogic::All;
			for (const TSharedPtr<FJsonValue>& Child : *Array) { ParseCondition(Child, Out.Children.AddDefaulted_GetRef(), Ctx); }
			return;
		}
		const TSharedPtr<FJsonObject>* Object = nullptr;
		if (Value->TryGetObject(Object) && (*Object)->Values.Num() == 1)
		{
			const TPair<FString, TSharedPtr<FJsonValue>>& Only = *(*Object)->Values.CreateConstIterator();
			if (Only.Key == TEXT("All") || Only.Key == TEXT("Any"))
			{
				Out.Logic = Only.Key == TEXT("All") ? EStoryLogic::All : EStoryLogic::Any;
				const TArray<TSharedPtr<FJsonValue>>* Items = nullptr;
				if (!Only.Value->TryGetArray(Items)) { Ctx.Error(FString::Printf(TEXT("%s must be followed by an array"), *Only.Key)); return; }
				for (const TSharedPtr<FJsonValue>& Child : *Items) { ParseCondition(Child, Out.Children.AddDefaulted_GetRef(), Ctx); }
				if (Out.Logic == EStoryLogic::Any && Out.Children.Num() == 0) { Ctx.Error(TEXT("Any is empty")); }
				return;
			}
			if (Only.Key == TEXT("Not"))
			{
				Out.Logic = EStoryLogic::Not;
				ParseCondition(Only.Value, Out.Children.AddDefaulted_GetRef(), Ctx);
				return;
			}
		}
		Ctx.Error(TEXT("a condition must be a string, an array, or an object with one key (All / Any / Not)"));
	}

	// ---- 后果的参数 ----

	bool IsSignedNumber(const FString& Text) { return !Text.IsEmpty() && (Text.IsNumeric() || ((Text[0] == TEXT('+') || Text[0] == TEXT('-')) && Text.RightChop(1).IsNumeric())); }

	/** 后果写得对不对：谁（角色 / 世界）、参数个数和内容。「安排剧情」的 Id 在读完整张表后查 */
	void CheckEffect(const FStoryEffect& E, const FParseContext& Ctx)
	{
		auto Bad = [&E, &Ctx](const TCHAR* Why) { Ctx.Error(FString::Printf(TEXT("effect \"%s\": %s"), *E.Text, Why)); };
		const bool bWorld = E.Who == WorldWho;
		const bool bWorldEffect = E.Name == TEXT("ScheduleStory") || E.Name == TEXT("RevealSite");
		if (bWorld != bWorldEffect) { Bad(bWorldEffect ? TEXT("write it as World.<effect>") : TEXT("write it as <role>.<effect>")); return; }
		const TArray<FString>& A = E.Args;
		if (E.Name == TEXT("AddExperience"))
		{
			if (A.Num() != 1 || !XWExperience::FindById(FName(*A[0]))) { Bad(TEXT("write <role>.AddExperience <experience Id from Experiences.csv>")); }
		}
		else if (E.Name == TEXT("ModifyAttribute"))
		{
			bool bAttr = false;
			for (int32 I = 0; A.Num() == 2 && I < static_cast<int32>(EAttribute::Num); ++I) { if (A[0] == GetAttributeId(static_cast<EAttribute>(I))) { bAttr = true; } }
			if (!bAttr || !IsSignedNumber(A[1])) { Bad(TEXT("write <role>.ModifyAttribute <Strength / Endurance / Intelligence / Agility> <+-n>")); }
		}
		else if (E.Name == TEXT("GiveGold"))
		{
			if (A.Num() != 1 || !IsSignedNumber(A[0])) { Bad(TEXT("write <role>.GiveGold <n>")); }
		}
		else if (E.Name == TEXT("GiveResource"))
		{
			bool bRes = false;
			for (const FResourceDefinition& R : XWResources::GetAll()) { if (A.Num() == 2 && R.Name.ToString() == A[0]) { bRes = true; } }
			if (!bRes || !IsSignedNumber(A[1])) { Bad(TEXT("write <role>.GiveResource <resource Id> <units>")); }
		}
		else if (E.Name == TEXT("ModifyOpinion"))
		{
			if (A.Num() != 2 || !Ctx.Story || !Ctx.Story->FindRole(A[0]) || !IsSignedNumber(A[1])) { Bad(TEXT("write <role>.ModifyOpinion <other role> <+-n>")); }
		}
		else if (E.Name == TEXT("ScheduleStory"))
		{
			if (A.Num() != 2 || A[0].IsEmpty() || !A[1].IsNumeric()) { Bad(TEXT("write World.ScheduleStory <story Id> <turns later>")); }
		}
		else if (E.Name == TEXT("SetTag"))
		{
			if (A.Num() != 1 || A[0].IsEmpty()) { Bad(TEXT("write <role>.SetTag <tag>")); }
		}
		else if (E.Name == TEXT("JoinErrandOf"))
		{
			if (A.Num() != 1 || !Ctx.Story || !Ctx.Story->FindRole(A[0])) { Bad(TEXT("write <role>.JoinErrandOf <role who leads or is on the errand>")); }
		}
		else if (E.Name == TEXT("AddRelation"))
		{
			static const TArray<FString> Fixed = { TEXT("Self"), TEXT("Protagonist"), TEXT("King"), TEXT("Civ"), TEXT("God") };
			const bool bTarget = A.Num() == 3 && (Fixed.Contains(A[1]) || (Ctx.Story && Ctx.Story->FindRole(A[1])));
			if (A.Num() != 3 || !XWNetwork::FindKind(FName(*A[0])) || !bTarget || !IsSignedNumber(A[2])) { Bad(TEXT("write <role>.AddRelation <relation kind> <role / Self / Protagonist / King / Civ / God> <+-n>")); }
		}
		else if (E.Name == TEXT("RevealSite"))
		{
			EExploreSiteKind Kind;
			if (A.Num() != 1 || !XWData::FindEnumByName(A[0], &GetExploreSiteKindId, Kind)) { Bad(TEXT("write World.RevealSite <explore site kind: Wonder>")); }
		}
	}

	// ---- 一段剧情 ----

	/** 文字里的 `{谁.字段}`：谁要是角色或「世界」，字段要登记过（不带点的占位符是布告的参数，不查） */
	void CheckPlaceholders(const FString& Text, const FParseContext& Ctx)
	{
		int32 From = 0;
		while (true)
		{
			const int32 Open = Text.Find(TEXT("{"), ESearchCase::CaseSensitive, ESearchDir::FromStart, From);
			if (Open == INDEX_NONE) { return; }
			const int32 Close = Text.Find(TEXT("}"), ESearchCase::CaseSensitive, ESearchDir::FromStart, Open);
			if (Close == INDEX_NONE) { Ctx.Error(FString::Printf(TEXT("unmatched \"{\" in text: %s"), *Text.Left(40))); return; }
			const FString Inner = Text.Mid(Open + 1, Close - Open - 1);
			if (Inner.Contains(TEXT(".")))
			{
				FStoryOperand Dummy;
				const FField* Field = nullptr;
				ParseFieldRef(Inner, Dummy, Field, Ctx, true);
			}
			From = Close + 1;
		}
	}

	void CheckImage(const FString& Image, const FParseContext& Ctx)
	{
		if (Image.IsEmpty()) { return; }
		if (!FPaths::FileExists(GetStoryDir() / Image))
		{
			UE_LOG(LogXWCore, Warning, TEXT("[XW.Story] %s: image \"%s\" does not exist (shown without the image)"), *Ctx.Where, *Image);
		}
	}

	/** 角色位：先把名字都收进来（条件里可以互相引用），再解析每一位的来路、不在了怎么办与条件 */
	static void ParseRoles(const TSharedPtr<FJsonObject>& Obj, const FStoryTriggerDef* Trigger, FStoryDef& Out, FParseContext& Ctx)
	{
		const TArray<TSharedPtr<FJsonValue>>* Roles = nullptr;
		TArray<TSharedPtr<FJsonObject>> RoleObjects;
		if (Obj->TryGetArrayField(TEXT("Roles"), Roles))
		{
			for (const TSharedPtr<FJsonValue>& V : *Roles)
			{
				const TSharedPtr<FJsonObject>* RoleObj = nullptr;
				if (!V->TryGetObject(RoleObj)) { Ctx.Error(TEXT("each item in Roles must be an object")); continue; }
				FStoryRole& Role = Out.Roles.AddDefaulted_GetRef();
				Role.Name = GetString(*RoleObj, TEXT("Name"));
				RoleObjects.Add(*RoleObj);
				if (Role.Name.IsEmpty() || Role.Name == WorldWho || Role.Name.Contains(TEXT(".")) || Role.Name.Contains(TEXT(" ")))
				{
					Ctx.Error(FString::Printf(TEXT("role name \"%s\" is not allowed (not empty, not World, no dots or spaces)"), *Role.Name));
				}
				if (Out.Roles.FilterByPredicate([&Role](const FStoryRole& R) { return R.Name == Role.Name; }).Num() > 1) { Ctx.Error(FString::Printf(TEXT("duplicate role name \"%s\""), *Role.Name)); }
			}
		}
		for (int32 R = 0; R < Out.Roles.Num(); ++R)
		{
			FStoryRole& Role = Out.Roles[R];
			const FString From = GetString(RoleObjects[R], TEXT("From"));
			bool bFrom = false;
			for (int32 S = 0; S < static_cast<int32>(EStoryRoleSource::Story); ++S) { if (From == GetStoryRoleSourceId(static_cast<EStoryRoleSource>(S))) { Role.Source = static_cast<EStoryRoleSource>(S); bFrom = true; } }
			if (!bFrom && From.StartsWith(TEXT("Story.")))   // Story.<Id>.<角色>：接前面那段里演那个角色的人
			{
				FString Rest = From.RightChop(6);
				if (Rest.Split(TEXT("."), &Role.SourceStory, &Role.SourceRole, ESearchCase::CaseSensitive, ESearchDir::FromEnd) && !Role.SourceStory.IsEmpty() && !Role.SourceRole.IsEmpty())
				{
					Role.Source = EStoryRoleSource::Story;
					bFrom = true;
				}
			}
			if (!bFrom) { Ctx.Error(FString::Printf(TEXT("role %s: unknown From \"%s\" (Trigger / Trigger.Other / Pick / Story.<Id>.<role>)"), *Role.Name, *From)); }
			const FString IfGone = GetString(RoleObjects[R], TEXT("IfGone"));
			if (!IfGone.IsEmpty())
			{
				bool bIfGone = false;
				for (int32 G = 0; G < static_cast<int32>(EStoryIfGone::Num); ++G) { if (IfGone == GetStoryIfGoneId(static_cast<EStoryIfGone>(G))) { Role.IfGone = static_cast<EStoryIfGone>(G); bIfGone = true; } }
				if (!bIfGone) { Ctx.Error(FString::Printf(TEXT("role %s: unknown IfGone \"%s\" (Skip / SameCiv / Anyone)"), *Role.Name, *IfGone)); }
				if (Role.Source != EStoryRoleSource::Story) { Ctx.Error(FString::Printf(TEXT("role %s: only a carried-over role (From = Story.<Id>.<role>) takes IfGone"), *Role.Name)); }
			}
			if (Trigger && Role.Source == EStoryRoleSource::Trigger && !Trigger->bSubject) { Ctx.Error(FString::Printf(TEXT("role %s uses Trigger, but trigger %s has no subject"), *Role.Name, *Trigger->Name)); }
			if (Trigger && Role.Source == EStoryRoleSource::TriggerOther && !Trigger->bOther) { Ctx.Error(FString::Printf(TEXT("role %s uses Trigger.Other, but trigger %s has no other"), *Role.Name, *Trigger->Name)); }
			if ((Role.Source == EStoryRoleSource::Trigger || Role.Source == EStoryRoleSource::TriggerOther) && Out.Roles.FilterByPredicate([&Role](const FStoryRole& X) { return X.Source == Role.Source; }).Num() > 1)
			{
				Ctx.Error(FString::Printf(TEXT("only one role may use %s"), GetStoryRoleSourceId(Role.Source)));
			}
			ParseCondition(RoleObjects[R]->TryGetField(TEXT("Condition")), Role.Condition, Ctx);
		}
	}

	/** 一个选项：文字、条件、跳页、动作、别国走剧情时的权、后果 */
	static void ParseOption(const TSharedPtr<FJsonObject>* OptObj, FStoryPage& Page, FParseContext& Ctx)
	{
		FStoryOption& Option = Page.Options.AddDefaulted_GetRef();
		(*OptObj)->TryGetStringField(TEXT("Text"), Option.Text);
		if (Option.Text.TrimStartAndEnd().IsEmpty()) { Ctx.Error(TEXT("option has no Text")); }
		CheckPlaceholders(Option.Text, Ctx);
		ParseCondition((*OptObj)->TryGetField(TEXT("Condition")), Option.Condition, Ctx);
		Option.Goto = GetString(*OptObj, TEXT("Goto"));
		Option.Action = GetString(*OptObj, TEXT("Action"));
		if (!Option.Action.IsEmpty() && !Actions().Contains(Option.Action)) { Ctx.Error(FString::Printf(TEXT("Action \"%s\" is not registered (%s)"), *Option.Action, *FString::Join(Actions(), TEXT(" / ")))); }
		// 别国走剧情时的权（照 CK3 ai_chance；两栏都可选，写法见 StoryTypes.h FStoryOption）
		double AIWeight = 1.0;
		if ((*OptObj)->TryGetNumberField(TEXT("AIWeight"), AIWeight))
		{
			Option.bAIWeighted = true;
			Option.AIWeight = static_cast<float>(AIWeight);
			if (AIWeight < 0.0) { Ctx.Error(FString::Printf(TEXT("option \"%s\": AIWeight must not be negative"), *Option.Text)); }
		}
		const TArray<TSharedPtr<FJsonValue>>* AIConsiders = nullptr;
		if ((*OptObj)->TryGetArrayField(TEXT("AIConsiders"), AIConsiders))
		{
			Option.bAIWeighted = true;
			for (const TSharedPtr<FJsonValue>& CV : *AIConsiders)
			{
				FString ConsiderId;
				if (!CV->TryGetString(ConsiderId) || ConsiderId.TrimStartAndEnd().IsEmpty()) { Ctx.Error(TEXT("each item in AIConsiders must be a consideration Id string")); continue; }
				const FName ConsiderName(*ConsiderId.TrimStartAndEnd());
				if (XWStoryEngine::GetAIReaders().HasConsideration && !XWStoryEngine::GetAIReaders().HasConsideration(ConsiderName)) { Ctx.Error(FString::Printf(TEXT("AIConsiders \"%s\" is not in AI/Considerations.csv"), *ConsiderId)); continue; }
				Option.AIConsiders.Add(ConsiderName);
			}
		}
		const TArray<TSharedPtr<FJsonValue>>* EffectValues = nullptr;
		if ((*OptObj)->TryGetArrayField(TEXT("Effects"), EffectValues))
		{
			for (const TSharedPtr<FJsonValue>& EV : *EffectValues)
			{
				FStoryEffect& Effect = Option.Effects.AddDefaulted_GetRef();
				if (!EV->TryGetString(Effect.Text)) { Ctx.Error(TEXT("each item in Effects must be a string \"<who>.<effect> <args>\"")); continue; }
				TArray<FString> Parts;
				Effect.Text.ParseIntoArrayWS(Parts);
				FString Head = Parts.Num() > 0 ? Parts[0] : FString();
				if (!Head.Split(TEXT("."), &Effect.Who, &Effect.Name) || !Ctx.IsWho(Effect.Who))
				{
					Ctx.Error(FString::Printf(TEXT("effect \"%s\" must be \"<who>.<effect> <args>\", who = a role or World"), *Effect.Text));
					continue;
				}
				if (!Effects().Contains(Effect.Name)) { Ctx.Error(FString::Printf(TEXT("effect \"%s\" is not registered (%s)"), *Effect.Name, *FString::Join(Effects(), TEXT(" / ")))); continue; }
				Effect.Args = TArray<FString>(TArrayView<const FString>(Parts).RightChop(1));
				CheckEffect(Effect, Ctx);
			}
		}
	}

	/** 页：文字、说话人、插图、选项；页 Id 不重复、跳页要跳得到 */
	static void ParsePages(const TSharedPtr<FJsonObject>& Obj, FStoryDef& Out, FParseContext& Ctx)
	{
		const TArray<TSharedPtr<FJsonValue>>* Pages = nullptr;
		if (!Obj->TryGetArrayField(TEXT("Pages"), Pages) || Pages->Num() == 0) { Ctx.Error(TEXT("at least one page (Pages) is required")); }
		else
		{
			for (const TSharedPtr<FJsonValue>& V : *Pages)
			{
				const TSharedPtr<FJsonObject>* PageObj = nullptr;
				if (!V->TryGetObject(PageObj)) { Ctx.Error(TEXT("each item in Pages must be an object")); continue; }
				FStoryPage& Page = Out.Pages.AddDefaulted_GetRef();
				Page.Id = GetString(*PageObj, TEXT("Id"));
				Page.Speaker = GetString(*PageObj, TEXT("Speaker"));
				(*PageObj)->TryGetStringField(TEXT("Text"), Page.Text);
				Page.Image = GetString(*PageObj, TEXT("Image"));
				if (!Page.Speaker.IsEmpty() && !Out.FindRole(Page.Speaker) && !FindSpeaker(Page.Speaker)) { Ctx.Error(FString::Printf(TEXT("speaker \"%s\" is neither a role nor in %s"), *Page.Speaker, SpeakerFile)); }
				CheckPlaceholders(Page.Text, Ctx);
				CheckImage(Page.Image, Ctx);
				const TArray<TSharedPtr<FJsonValue>>* Options = nullptr;
				if ((*PageObj)->TryGetArrayField(TEXT("Options"), Options))
				{
					for (const TSharedPtr<FJsonValue>& OV : *Options)
					{
						const TSharedPtr<FJsonObject>* OptObj = nullptr;
						if (!OV->TryGetObject(OptObj)) { Ctx.Error(TEXT("each item in Options must be an object")); continue; }
						ParseOption(OptObj, Page, Ctx);
					}
				}
			}
			// 页 Id 不重复；跳页要跳得到
			for (int32 P = 0; P < Out.Pages.Num(); ++P)
			{
				const FString& PageId = Out.Pages[P].Id;
				if (!PageId.IsEmpty() && Out.Pages.IndexOfByPredicate([&PageId](const FStoryPage& X) { return X.Id == PageId; }) == P && Out.Pages.FilterByPredicate([&PageId](const FStoryPage& X) { return X.Id == PageId; }).Num() > 1) { Ctx.Error(FString::Printf(TEXT("duplicate page Id \"%s\""), *PageId)); }
				for (const FStoryOption& Option : Out.Pages[P].Options)
				{
					if (!Option.Goto.IsEmpty() && !Out.Pages.ContainsByPredicate([&Option](const FStoryPage& X) { return X.Id == Option.Goto; })) { Ctx.Error(FString::Printf(TEXT("option \"%s\" jumps to page \"%s\" which does not exist"), *Option.Text, *Option.Goto)); }
				}
			}
		}
	}

	bool ParseStory(const TSharedPtr<FJsonObject>& Obj, const FString& File, FStoryDef& Out, TArray<FString>& OutErrors)
	{
		Out = FStoryDef();
		Out.File = File;
		Out.Id = GetString(Obj, TEXT("Id"));
		FParseContext Ctx;
		Ctx.Where = FString::Printf(TEXT("%s · %s"), *File, Out.Id.IsEmpty() ? TEXT("(no Id)") : *Out.Id);
		Ctx.Story = &Out;
		Ctx.Errors = &OutErrors;
		const int32 ErrorsBefore = OutErrors.Num();
		if (Out.Id.IsEmpty()) { Ctx.Error(TEXT("missing Id")); }

		// 种类
		const FString Kind = GetString(Obj, TEXT("Kind"));
		bool bKind = false;
		for (int32 K = 0; K < static_cast<int32>(EStoryKind::Num); ++K) { if (Kind == GetStoryKindId(static_cast<EStoryKind>(K))) { Out.Kind = static_cast<EStoryKind>(K); bKind = true; } }
		if (!bKind) { Ctx.Error(FString::Printf(TEXT("unknown Kind \"%s\" (Opening / Advisor / Dialog / Notice)"), *Kind)); }

		// 触发点
		Out.Trigger = GetString(Obj, TEXT("Trigger"));
		const FStoryTriggerDef* Trigger = FindTrigger(Out.Trigger);
		if (!Trigger) { Ctx.Error(FString::Printf(TEXT("trigger \"%s\" is not registered"), *Out.Trigger)); }

		ParseRoles(Obj, Trigger, Out, Ctx);
		ParseCondition(Obj->TryGetField(TEXT("Condition")), Out.Condition, Ctx);

		// 只出一次 / 冷却 / 指引 / 布告轻重
		const FString Once = GetString(Obj, TEXT("Once"));
		if (Out.Kind == EStoryKind::Notice)
		{
			if (Once == GetStoryOnceId(EStoryOnce::PerGame)) { Out.Once = EStoryOnce::PerGame; }
			else if (!Once.IsEmpty()) { Ctx.Error(FString::Printf(TEXT("unknown notice Once \"%s\" (PerGame; empty = no limit)"), *Once)); }
		}
		else if (!Once.IsEmpty()) { Ctx.Error(TEXT("stories are unique (once per game); only notices take Once")); }
		if (Obj->HasField(TEXT("Cooldown"))) { Ctx.Error(TEXT("stories have no cooldown (they are unique); use Category for spacing between fragments of a kind")); }
		// 层、类、权重、张力：不写层时对话是碎片，别的是提示
		const FString Layer = GetString(Obj, TEXT("Layer"));
		Out.Layer = Out.Kind == EStoryKind::Dialog ? EStoryLayer::Fragment : EStoryLayer::Hint;
		if (!Layer.IsEmpty() && !XWData::FindEnumByName(Layer, &GetStoryLayerId, Out.Layer)) { Ctx.Error(FString::Printf(TEXT("unknown Layer \"%s\" (Fragment / Main / Hint / Ending)"), *Layer)); }
		Out.Category = GetString(Obj, TEXT("Category"));
		double Number = 1.0;
		if (Obj->TryGetNumberField(TEXT("Weight"), Number)) { Out.Weight = static_cast<float>(Number); }
		if (Out.Weight < 0.0f) { Ctx.Error(TEXT("Weight must not be negative")); }
		if (Obj->TryGetNumberField(TEXT("Tension"), Number)) { Out.Tension = FMath::RoundToInt(Number); }
		if (Out.Tension < -2 || Out.Tension > 2) { Ctx.Error(TEXT("Tension must be -2 ~ 2")); }
		if (Out.Layer != EStoryLayer::Fragment && (Out.Tension != 0 || !Out.Category.IsEmpty() || Obj->HasField(TEXT("Weight")))) { Ctx.Error(TEXT("only fragments take Category / Weight / Tension")); }
		if (Out.Layer == EStoryLayer::Fragment && Out.Kind != EStoryKind::Dialog) { Ctx.Error(TEXT("a fragment must be a Dialog")); }
		if ((Out.Layer == EStoryLayer::Ending) != (Out.Trigger == TEXT("Ending"))) { Ctx.Error(TEXT("endings (Layer Ending) and only endings use the trigger Ending")); }
		Out.Summary = GetString(Obj, TEXT("Summary"));
		CheckPlaceholders(Out.Summary, Ctx);
		// 前置（After）：并进整段的条件
		const TArray<TSharedPtr<FJsonValue>>* AfterList = nullptr;
		if (Obj->TryGetArrayField(TEXT("After"), AfterList))
		{
			if (Out.Condition.Logic != EStoryLogic::All)
			{
				FStoryCondition Wrapped;
				Wrapped.Children.Add(MoveTemp(Out.Condition));
				Out.Condition = MoveTemp(Wrapped);
			}
			for (const TSharedPtr<FJsonValue>& V : *AfterList)
			{
				FString Text;
				if (!V->TryGetString(Text) || Text.TrimStartAndEnd().IsEmpty()) { Ctx.Error(TEXT("each item in After must be a string: \"A\" or \"A.2\"")); continue; }
				Text = Text.TrimStartAndEnd();
				Out.After.Add(Text);
				FString Head, Tail;
				if (Text.Split(TEXT("."), &Head, &Tail, ESearchCase::CaseSensitive, ESearchDir::FromEnd) && Tail.IsNumeric())
				{
					ParseLeaf(FString::Printf(TEXT("World.Story.%s.Choice == %s"), *Head, *Tail), Out.Condition.Children.AddDefaulted_GetRef(), Ctx);
				}
				else
				{
					ParseLeaf(FString::Printf(TEXT("World.Story.%s"), *Text), Out.Condition.Children.AddDefaulted_GetRef(), Ctx);
				}
			}
		}
		Obj->TryGetBoolField(TEXT("Tutorial"), Out.bTutorial);
		Out.Level = GetString(Obj, TEXT("Level"));
		if (Out.Kind == EStoryKind::Notice)
		{
			if (Out.Level.IsEmpty()) { Out.Level = TEXT("Popup"); }
			if (Out.Level != TEXT("Popup") && Out.Level != TEXT("Line") && Out.Level != TEXT("LogOnly")) { Ctx.Error(FString::Printf(TEXT("unknown Level \"%s\" (Popup / Line / LogOnly)"), *Out.Level)); }
		}
		else if (!Out.Level.IsEmpty()) { Ctx.Error(TEXT("only notices take Level")); }
		Out.Title = GetString(Obj, TEXT("Title"));
		CheckPlaceholders(Out.Title, Ctx);

		ParsePages(Obj, Out, Ctx);
		if (Out.Kind == EStoryKind::Notice)   // 布告：一页、没有选项和角色
		{
			if (Out.Pages.Num() != 1) { Ctx.Error(TEXT("a notice can only have one page")); }
			if (Out.Roles.Num() > 0) { Ctx.Error(TEXT("a notice cannot have roles")); }
			if (Out.Pages.ContainsByPredicate([](const FStoryPage& P) { return P.Options.Num() > 0; })) { Ctx.Error(TEXT("a notice cannot have options")); }
			if (Out.Pages.Num() == 1 && Out.Pages[0].Text.TrimStartAndEnd().IsEmpty()) { Ctx.Error(TEXT("notice has no text")); }
		}
		return OutErrors.Num() == ErrorsBefore;
	}

	// ---- 求值 ----

	/** Gone = 人没了；NoValue = 人在，但这个值没有（比如从没有过这种经历，问「距今」） */
	enum class EGet : uint8 { Ok, Unbound, Gone, NoValue };

	EGet GetOperand(const FXWWorld& World, const FStoryOperand& Op, const FStoryBinding& Binding, const FField*& OutField, FValue& Out)
	{
		FString Param;
		OutField = FindField(Op.Param.IsEmpty() ? Op.Field : Op.Field + TEXT(".") + Op.Param, Param);
		if (!OutField) { return EGet::Gone; }
		if (OutField->TriggerSlot > 0)   // 触发的城 / 文明：从绑定里取
		{
			const FCity* City = World.GetCities().Find(Binding.TriggerCity);
			switch (OutField->TriggerSlot)
			{
			case 1: if (!City) { return EGet::NoValue; } Out.Text = City->Name; return EGet::Ok;
			case 2: if (!City) { return EGet::NoValue; } Out.Civ = City->Civilization; return EGet::Ok;
			case 3: if (!Binding.TriggerCiv.IsSet()) { return EGet::NoValue; } Out.Civ = Binding.TriggerCiv; return EGet::Ok;
			case 5: Out.Text = Binding.TriggerId.IsNone() ? FString() : Binding.TriggerId.ToString(); return EGet::Ok;
			case 6: Out.Number = Binding.TriggerCount; return EGet::Ok;
			default: if (!Binding.TriggerOtherCiv.IsSet()) { return EGet::NoValue; } Out.Civ = Binding.TriggerOtherCiv; return EGet::Ok;
			}
		}
		const FPerson* Person = nullptr;
		FPersonHandle Handle;
		if (OutField->bPerson)
		{
			const FPersonHandle* H = Binding.Roles.Find(Op.Who);
			if (!H || !H->IsSet()) { return EGet::Unbound; }
			Handle = *H;
			Person = World.GetEntities().FindPerson(*H);
			if (!Person) { return EGet::Gone; }
		}
		if (OutField->bToward)   // 两人之间：参数最后一段是另一个角色
		{
			FString Kind, Role;
			SplitTowardParam(Op.Param, Kind, Role);
			const FPersonHandle* O = Binding.Roles.Find(Role);
			if (!O || !O->IsSet()) { return EGet::Unbound; }
			if (!World.GetEntities().FindPerson(*O)) { return EGet::Gone; }
			return OutField->GetToward(World, Handle, *O, Kind, Out) ? EGet::Ok : EGet::NoValue;
		}
		if (OutField->GetHandle) { return OutField->GetHandle(World, Handle, Person, Op.Param, Out) ? EGet::Ok : EGet::NoValue; }
		return OutField->Get(World, Person, Op.Param, Out) ? EGet::Ok : EGet::NoValue;
	}

	FString DescribeValue(const FXWWorld& World, const FField* Field, const FValue& V)
	{
		switch (Field->Type)
		{
		case EStoryValueType::Number:       return FMath::IsNearlyEqual(V.Number, FMath::RoundToDouble(V.Number)) ? FString::Printf(TEXT("%d"), static_cast<int32>(FMath::RoundToDouble(V.Number))) : FString::Printf(TEXT("%.1f"), V.Number);
		case EStoryValueType::Rank:         return GetSequenceRankName(static_cast<ESequenceRank>(FMath::Clamp(static_cast<int32>(V.Number), 0, static_cast<int32>(ESequenceRank::Num) - 1)));
		case EStoryValueType::Bool:         return XWText::Str(V.Number != 0.0 ? TEXT("Story.Value.Yes") : TEXT("Story.Value.No"));
		case EStoryValueType::Text:         return V.Text.IsEmpty() ? XWText::Str(TEXT("Story.Value.Empty")) : V.Text;
		case EStoryValueType::Civilization:
		{
			const FCivilization* Civ = World.GetEntities().FindCivilization(V.Civ);
			return Civ ? Civ->Name : XWText::Str(V.Civ.IsSet() ? TEXT("Story.Value.FallenCiv") : TEXT("Story.Value.NoCiv"));
		}
		case EStoryValueType::List:         return FString::Join(V.List, *XWText::Str(TEXT("Common.ListSep")));
		default:                            return TEXT("?");
		}
	}

	bool CompareNumbers(double A, EStoryCompare C, double B)
	{
		switch (C)
		{
		case EStoryCompare::Eq: return FMath::IsNearlyEqual(A, B);
		case EStoryCompare::Ne: return !FMath::IsNearlyEqual(A, B);
		case EStoryCompare::Ge: return A >= B - KINDA_SMALL_NUMBER;
		case EStoryCompare::Le: return A <= B + KINDA_SMALL_NUMBER;
		case EStoryCompare::Gt: return A > B + KINDA_SMALL_NUMBER;
		case EStoryCompare::Lt: return A < B - KINDA_SMALL_NUMBER;
		default:                return false;
		}
	}

	EStoryTruth EvaluateLeaf(const FXWWorld& World, const FStoryCondition& Leaf, const FStoryBinding& Binding, FString& OutNote)
	{
		const FField* LeftField = nullptr;
		FValue L;
		const EGet LeftGet = GetOperand(World, Leaf.Left, Binding, LeftField, L);
		if (LeftGet == EGet::Unbound) { OutNote = FString::Printf(TEXT("waiting for \"%s\" to be bound"), *Leaf.Left.Who); return EStoryTruth::Unknown; }
		if (LeftGet == EGet::Gone) { OutNote = TEXT("cannot read (person gone)"); return EStoryTruth::False; }
		if (LeftGet == EGet::NoValue) { OutNote = TEXT("no such value (e.g. never had this experience), counts as false"); return EStoryTruth::False; }
		if (!LeftField->bWired)
		{
			OutNote = FString::Printf(TEXT("placeholder: \"%s\" is not wired yet, counts as false"), *LeftField->Name);
			UE_LOG(LogXWCore, Verbose, TEXT("[XW.Story] %s"), *OutNote);
			return EStoryTruth::False;
		}
		OutNote = FString::Printf(TEXT("%s.%s%s = %s"), *Leaf.Left.Who, *Leaf.Left.Field, Leaf.Left.Param.IsEmpty() ? TEXT("") : *(TEXT(".") + Leaf.Left.Param), *DescribeValue(World, LeftField, L));
		if (Leaf.Compare == EStoryCompare::None) { return L.Number != 0.0 ? EStoryTruth::True : EStoryTruth::False; }

		FValue R;
		if (Leaf.Right.bField)
		{
			const FField* RightField = nullptr;
			const EGet RightGet = GetOperand(World, Leaf.Right, Binding, RightField, R);
			if (RightGet == EGet::Unbound) { OutNote += FString::Printf(TEXT("; waiting for \"%s\" to be bound"), *Leaf.Right.Who); return EStoryTruth::Unknown; }
			if (RightGet == EGet::Gone || RightGet == EGet::NoValue) { OutNote += TEXT("; right side cannot be read"); return EStoryTruth::False; }
			if (!RightField->bWired) { OutNote += FString::Printf(TEXT("; placeholder: \"%s\" is not wired yet"), *RightField->Name); return EStoryTruth::False; }
			OutNote += FString::Printf(TEXT(", %s.%s = %s"), *Leaf.Right.Who, *Leaf.Right.Field, *DescribeValue(World, RightField, R));
		}
		else
		{
			switch (LeftField->Type)
			{
			case EStoryValueType::Number: R.Number = FCString::Atod(*Leaf.Right.Literal); break;
			case EStoryValueType::Rank:   ParseRank(Leaf.Right.Literal, R.Number); break;
			case EStoryValueType::Bool:   R.Number = Leaf.Right.Literal == TEXT("Yes") ? 1.0 : 0.0; break;
			default:                      R.Key = Leaf.Right.Literal; break;
			}
		}

		bool bResult = false;
		switch (LeftField->Type)
		{
		case EStoryValueType::Number:
		case EStoryValueType::Rank:
		case EStoryValueType::Bool:
			bResult = CompareNumbers(L.Number, Leaf.Compare, R.Number);
			break;
		case EStoryValueType::Text:
			bResult = ((L.Key.IsEmpty() ? L.Text : L.Key) == (R.Key.IsEmpty() ? R.Text : R.Key)) == (Leaf.Compare == EStoryCompare::Eq);   // 有英文 Id 的按 Id 比
			break;
		case EStoryValueType::List:
			bResult = L.List.Contains(Leaf.Right.bField ? R.Text : Leaf.Right.Literal);
			break;
		case EStoryValueType::Civilization:
		{
			bool bSame = false;
			if (Leaf.Right.bField) { bSame = L.Civ == R.Civ; }
			else if (Leaf.Right.Literal == TEXT("Own"))
			{
				const FPersonHandle* Main = Binding.Roles.Find(Binding.MainRole);
				const FPerson* MainPerson = Main && Main->IsSet() ? World.GetEntities().FindPerson(*Main) : nullptr;
				if (!MainPerson) { OutNote += FString::Printf(TEXT("; \"Own\" waits for the main role \"%s\" to be bound"), *Binding.MainRole); return EStoryTruth::Unknown; }
				bSame = L.Civ.IsSet() && L.Civ == MainPerson->Civilization;
			}
			else if (Leaf.Right.Literal == TEXT("YogCiv")) { bSame = L.Civ.IsSet() && World.IsPlayerControlled(L.Civ); }
			else
			{
				const FCivilization* Civ = World.GetEntities().FindCivilization(L.Civ);
				bSame = Civ && Civ->Name == Leaf.Right.Literal;
			}
			bResult = bSame == (Leaf.Compare == EStoryCompare::Eq);
			break;
		}
		default:
			break;
		}
		return bResult ? EStoryTruth::True : EStoryTruth::False;
	}

	EStoryTruth EvaluateNode(const FXWWorld& World, const FStoryCondition& Node, const FStoryBinding& Binding, TArray<FString>* Trace, int32 Depth)
	{
		const FString Indent = FString::ChrN(Depth * 2, TEXT(' '));
		auto Mark = [](EStoryTruth T) { return T == EStoryTruth::True ? TEXT("✓") : T == EStoryTruth::False ? TEXT("✗") : TEXT("?"); };
		if (Node.Logic == EStoryLogic::Leaf)
		{
			FString Note;
			const EStoryTruth T = EvaluateLeaf(World, Node, Binding, Note);
			if (Trace) { Trace->Add(FString::Printf(TEXT("%s%s %s (%s)"), *Indent, Mark(T), *Node.Text, *Note)); }
			return T;
		}
		if (Node.Logic == EStoryLogic::Not)
		{
			if (Trace) { Trace->Add(Indent + TEXT("not:")); }
			const EStoryTruth T = Node.Children.Num() > 0 ? EvaluateNode(World, Node.Children[0], Binding, Trace, Depth + 1) : EStoryTruth::True;
			return T == EStoryTruth::Unknown ? T : (T == EStoryTruth::True ? EStoryTruth::False : EStoryTruth::True);
		}
		const bool bAll = Node.Logic == EStoryLogic::All;
		if (Trace && (Depth > 0 || !bAll)) { Trace->Add(Indent + (bAll ? TEXT("all:") : TEXT("any:"))); }
		bool bUnknown = false;
		bool bDecided = false;
		for (const FStoryCondition& Child : Node.Children)
		{
			const EStoryTruth T = EvaluateNode(World, Child, Binding, Trace, (Depth > 0 || !bAll) ? Depth + 1 : Depth);
			if (T == EStoryTruth::Unknown) { bUnknown = true; }
			else if ((T == EStoryTruth::True) != bAll) { bDecided = true; }   // 全部里有一条不成立 / 任一里有一条成立（不提前停，好把整棵树写进解释）
		}
		if (bDecided) { return bAll ? EStoryTruth::False : EStoryTruth::True; }
		if (bUnknown) { return EStoryTruth::Unknown; }
		return bAll ? EStoryTruth::True : EStoryTruth::False;
	}

	FXWDataTableRegistrar GStoryTable(TEXT("Story"), [](TArray<FString>& OutErrors) { Reload(OutErrors); });
}

namespace
{
	void CollectStoryRefs(const FStoryCondition& Node, TArray<FString>& Out)
	{
		if (Node.Logic == EStoryLogic::Leaf)
		{
			for (const FStoryOperand* Op : { &Node.Left, &Node.Right })
			{
				if (Op->bField && Op->Field == TEXT("Story")) { FString Id, Suffix; int32 Choice = 0; SplitStoryParam(Op->Param, Id, Suffix, Choice); Out.Add(Id); }
			}
			return;
		}
		for (const FStoryCondition& Child : Node.Children) { CollectStoryRefs(Child, Out); }
	}

	/** 剧情之间的引用（条件里的「世界.剧情.<Id>」、角色的「剧情.<Id>.<角色>」）：Id、角色要存在，不能接自己 */
	void CheckStoryReferences(const TArray<FStoryDef>& Stories, TArray<FString>& OutErrors)
	{
		auto Find = [&Stories](const FString& Id) { return Stories.FindByPredicate([&Id](const FStoryDef& S) { return S.Id == Id; }); };
		for (const FStoryDef& S : Stories)
		{
			const FString Where = FString::Printf(TEXT("%s · %s"), *S.File, *S.Id);
			TArray<FString> Refs;
			CollectStoryRefs(S.Condition, Refs);
			for (const FStoryRole& R : S.Roles) { CollectStoryRefs(R.Condition, Refs); }
			for (const FStoryPage& P : S.Pages) { for (const FStoryOption& O : P.Options) { CollectStoryRefs(O.Condition, Refs); } }
			for (const FString& Id : Refs)
			{
				if (!Find(Id)) { OutErrors.Add(FString::Printf(TEXT("%s: story \"%s\" in a condition does not exist"), *Where, *Id)); }
			}
			for (const FStoryPage& P : S.Pages)
			{
				for (const FStoryOption& O : P.Options)
				{
					for (const FStoryEffect& E : O.Effects)
					{
						if (E.Name == TEXT("ScheduleStory") && E.Args.Num() > 0 && !Find(E.Args[0])) { OutErrors.Add(FString::Printf(TEXT("%s: story scheduled by effect \"%s\" does not exist"), *Where, *E.Text)); }
					}
				}
			}
			for (const FStoryRole& R : S.Roles)
			{
				if (R.Source != EStoryRoleSource::Story) { continue; }
				const FStoryDef* From = Find(R.SourceStory);
				if (R.SourceStory == S.Id) { OutErrors.Add(FString::Printf(TEXT("%s: role \"%s\" cannot carry over a person from its own story"), *Where, *R.Name)); }
				else if (!From) { OutErrors.Add(FString::Printf(TEXT("%s: role \"%s\" carries over from story \"%s\" which does not exist"), *Where, *R.Name, *R.SourceStory)); }
				else if (!From->FindRole(R.SourceRole)) { OutErrors.Add(FString::Printf(TEXT("%s: role \"%s\" carries over from \"%s\" which has no role \"%s\""), *Where, *R.Name, *R.SourceStory, *R.SourceRole)); }
			}
		}
	}
}

FString GetStoryDir()
{
	return FPaths::ConvertRelativePathToFull(FPaths::ProjectContentDir() / TEXT("XW") / TEXT("Text") / TEXT("Story"));
}

namespace
{
	/**
	 * 剧情表的语言覆盖层（规格 12「剧情表」）。
	 * 中文原文写在 `Text/Story/` 的剧情文件里；别的语言放 `Text/<语言>/Story/*.json`，只含文字，按剧情 Id、第几页、第几个选项对上：
	 * `{"Version": 1, "Stories": {"<剧情 Id>": {"Title": "…", "Summary": "…", "Pages": [{"Text": "…", "Options": ["…", "…"]}]}}, "Speakers": {"<说话人 Id>": "…"}}`。
	 * 没写或写空的显示中文。对不上的（没有这段剧情、页或选项多了、占位符和中文不一样）报错并跳过那一条
	 */
	struct FPageText { FString Text; TArray<FString> Options; };
	struct FStoryText { FString Title; FString Summary; TArray<FPageText> Pages; };
	struct FOverlay { TMap<FString, FStoryText> Stories; TMap<FString, FString> Speakers; };

	/** 文字里的占位符（`{Hero.Name}` 这类），排好序 */
	TArray<FString> Placeholders(const FString& Text)
	{
		TArray<FString> Out;
		int32 From = 0;
		while (true)
		{
			const int32 Open = Text.Find(TEXT("{"), ESearchCase::CaseSensitive, ESearchDir::FromStart, From);
			const int32 Close = Open == INDEX_NONE ? INDEX_NONE : Text.Find(TEXT("}"), ESearchCase::CaseSensitive, ESearchDir::FromStart, Open);
			if (Close == INDEX_NONE) { break; }
			Out.Add(Text.Mid(Open, Close - Open + 1));
			From = Close + 1;
		}
		Out.Sort();
		return Out;
	}

	/** 覆盖一条文字：空的不盖；占位符和中文对不上的报错、不盖 */
	void Cover(FString& Target, const FString& Source, const FString& Text, const FString& Where, TArray<FString>& OutErrors)
	{
		if (Text.IsEmpty()) { return; }
		if (Placeholders(Text) != Placeholders(Source))
		{
			OutErrors.Add(FString::Printf(TEXT("%s: placeholders differ from the source text"), *Where));
			return;
		}
		Target = Text;
	}

	/** 读一种语言的覆盖层（目录不存在 = 没有覆盖层） */
	void LoadOverlay(const FString& Culture, FOverlay& Out, TArray<FString>& OutErrors)
	{
		const FString Dir = FPaths::ConvertRelativePathToFull(FPaths::ProjectContentDir() / TEXT("XW") / TEXT("Text") / Culture / TEXT("Story"));
		TArray<FString> Files;
		IFileManager::Get().FindFiles(Files, *(Dir / TEXT("*.json")), true, false);
		Files.Sort();
		for (const FString& File : Files)
		{
			const FString Name = Culture / TEXT("Story") / File;
			TSharedPtr<FJsonObject> Root;
			if (!ReadJsonFile(Dir / File, Name, Root, OutErrors)) { continue; }
			const TSharedPtr<FJsonObject>* Stories = nullptr;
			if (Root->TryGetObjectField(TEXT("Stories"), Stories))
			{
				for (const TPair<FString, TSharedPtr<FJsonValue>>& Entry : (*Stories)->Values)
				{
					const TSharedPtr<FJsonObject>* Obj = nullptr;
					if (!Entry.Value->TryGetObject(Obj)) { OutErrors.Add(FString::Printf(TEXT("%s · %s: must be an object"), *Name, *Entry.Key)); continue; }
					if (Out.Stories.Contains(Entry.Key)) { OutErrors.Add(FString::Printf(TEXT("%s · %s: duplicate story"), *Name, *Entry.Key)); continue; }
					FStoryText T;
					T.Title = GetString(*Obj, TEXT("Title"));
					T.Summary = GetString(*Obj, TEXT("Summary"));
					const TArray<TSharedPtr<FJsonValue>>* Pages = nullptr;
					if ((*Obj)->TryGetArrayField(TEXT("Pages"), Pages))
					{
						for (const TSharedPtr<FJsonValue>& PV : *Pages)
						{
							FPageText Page;
							const TSharedPtr<FJsonObject>* PO = nullptr;
							if (PV->TryGetObject(PO))
							{
								Page.Text = GetString(*PO, TEXT("Text"));
								const TArray<TSharedPtr<FJsonValue>>* Options = nullptr;
								if ((*PO)->TryGetArrayField(TEXT("Options"), Options))
								{
									for (const TSharedPtr<FJsonValue>& OV : *Options) { FString S; OV->TryGetString(S); Page.Options.Add(S.TrimStartAndEnd()); }
								}
							}
							T.Pages.Add(MoveTemp(Page));
						}
					}
					Out.Stories.Add(Entry.Key, MoveTemp(T));
				}
			}
			const TSharedPtr<FJsonObject>* Speakers = nullptr;
			if (Root->TryGetObjectField(TEXT("Speakers"), Speakers))
			{
				for (const TPair<FString, TSharedPtr<FJsonValue>>& Entry : (*Speakers)->Values)
				{
					FString S; Entry.Value->TryGetString(S);
					Out.Speakers.Add(Entry.Key, S.TrimStartAndEnd());
				}
			}
		}
	}

	/** 把覆盖层盖到剧情表上（剧情表已经是中文原文）；对不上的报错 */
	void Overlay(const FString& Culture, TArray<FStoryDef>& Stories, TArray<FStorySpeaker>& Speakers, const TArray<FStoryDef>& Source, const TMap<FString, int32>& IdToIndex, TArray<FString>& OutErrors)
	{
		FOverlay O;
		LoadOverlay(Culture, O, OutErrors);
		for (const TPair<FString, FStoryText>& Entry : O.Stories)
		{
			const FString Where = Culture / TEXT("Story") + TEXT(" · ") + Entry.Key;
			const int32* Index = IdToIndex.Find(Entry.Key);
			if (!Index) { OutErrors.Add(FString::Printf(TEXT("%s: no such story"), *Where)); continue; }
			FStoryDef& Def = Stories[*Index];
			const FStoryDef& Src = Source[*Index];
			const FStoryText& T = Entry.Value;
			Cover(Def.Title, Src.Title, T.Title, Where + TEXT(" Title"), OutErrors);
			Cover(Def.Summary, Src.Summary, T.Summary, Where + TEXT(" Summary"), OutErrors);
			if (T.Pages.Num() > Src.Pages.Num()) { OutErrors.Add(FString::Printf(TEXT("%s: %d pages, the source has %d"), *Where, T.Pages.Num(), Src.Pages.Num())); }
			for (int32 P = 0; P < FMath::Min(T.Pages.Num(), Src.Pages.Num()); ++P)
			{
				const FString PageWhere = FString::Printf(TEXT("%s page %d"), *Where, P + 1);
				Cover(Def.Pages[P].Text, Src.Pages[P].Text, T.Pages[P].Text, PageWhere, OutErrors);
				const TArray<FString>& Options = T.Pages[P].Options;
				if (Options.Num() > Src.Pages[P].Options.Num()) { OutErrors.Add(FString::Printf(TEXT("%s: %d options, the source has %d"), *PageWhere, Options.Num(), Src.Pages[P].Options.Num())); }
				for (int32 K = 0; K < FMath::Min(Options.Num(), Src.Pages[P].Options.Num()); ++K)
				{
					Cover(Def.Pages[P].Options[K].Text, Src.Pages[P].Options[K].Text, Options[K], FString::Printf(TEXT("%s option %d"), *PageWhere, K + 1), OutErrors);
				}
			}
		}
		for (const TPair<FString, FString>& Entry : O.Speakers)
		{
			FStorySpeaker* S = Speakers.FindByPredicate([&Entry](const FStorySpeaker& X) { return X.Id == Entry.Key; });
			if (!S) { OutErrors.Add(FString::Printf(TEXT("%s/Story: no speaker \"%s\""), *Culture, *Entry.Key)); continue; }
			if (!Entry.Value.IsEmpty()) { S->Name = Entry.Value; }
		}
	}

	/** 剧情表换成当前语言：先还原中文，再盖当前语言的覆盖层。数组不重建，别处拿着的指针一直有效 */
	void ApplyLanguage(TArray<FString>& OutErrors)
	{
		FTable& T = Table();
		T.TextRevision = XWText::GetRevision();
		if (T.Source.Num() != T.Stories.Num() || T.SourceSpeakers.Num() != T.Speakers.Num()) { return; }
		for (int32 I = 0; I < T.Stories.Num(); ++I)
		{
			FStoryDef& Def = T.Stories[I];
			const FStoryDef& Src = T.Source[I];
			Def.Title = Src.Title;
			Def.Summary = Src.Summary;
			for (int32 P = 0; P < Def.Pages.Num(); ++P)
			{
				Def.Pages[P].Text = Src.Pages[P].Text;
				for (int32 K = 0; K < Def.Pages[P].Options.Num(); ++K) { Def.Pages[P].Options[K].Text = Src.Pages[P].Options[K].Text; }
			}
		}
		for (int32 I = 0; I < T.Speakers.Num(); ++I) { T.Speakers[I].Name = T.SourceSpeakers[I].Name; }
		const FString& Culture = XWText::GetLanguage();
		if (Culture != XWText::SourceLanguage) { Overlay(Culture, T.Stories, T.Speakers, T.Source, T.IdToIndex, OutErrors); }
		++T.Generation;
	}
}

bool Reload(TArray<FString>& OutErrors)
{
	const int32 ErrorsBefore = OutErrors.Num();
	const FString Dir = GetStoryDir();

	// 说话人先读：页的说话人要查它
	TArray<FStorySpeaker> Speakers;
	if (FPaths::FileExists(Dir / SpeakerFile))
	{
		TSharedPtr<FJsonObject> Root;
		if (ReadJsonFile(Dir / SpeakerFile, SpeakerFile, Root, OutErrors))
		{
			const TArray<TSharedPtr<FJsonValue>>* List = nullptr;
			if (Root->TryGetArrayField(TEXT("Speakers"), List))
			{
				for (const TSharedPtr<FJsonValue>& V : *List)
				{
					const TSharedPtr<FJsonObject>* Obj = nullptr;
					if (!V->TryGetObject(Obj)) { OutErrors.Add(FString::Printf(TEXT("%s: each item in Speakers must be an object"), SpeakerFile)); continue; }
					FStorySpeaker S;
					S.Id = GetString(*Obj, TEXT("Id"));
					S.Name = GetString(*Obj, TEXT("Name"));
					S.Portrait = GetString(*Obj, TEXT("Portrait"));
					if (S.Id.IsEmpty() || S.Name.IsEmpty()) { OutErrors.Add(FString::Printf(TEXT("%s: a speaker needs Id and Name"), SpeakerFile)); continue; }
					if (Speakers.ContainsByPredicate([&S](const FStorySpeaker& X) { return X.Id == S.Id; })) { OutErrors.Add(FString::Printf(TEXT("%s: duplicate speaker Id \"%s\""), SpeakerFile, *S.Id)); continue; }
					FParseContext Ctx; Ctx.Where = FString::Printf(TEXT("%s · %s"), SpeakerFile, *S.Id); Ctx.Errors = &OutErrors;
					CheckImage(S.Portrait, Ctx);
					Speakers.Add(MoveTemp(S));
				}
			}
		}
	}
	// 解析剧情时要查说话人：先换上新的（有错时下面再换回旧的）
	const TArray<FStorySpeaker> OldSpeakers = MoveTemp(Table().Speakers);
	Table().Speakers = Speakers;

	TArray<FString> Files;
	IFileManager::Get().FindFiles(Files, *(Dir / TEXT("*.json")), true, false);
	Files.Sort();
	TArray<FStoryDef> Stories;
	TMap<FString, int32> IdToIndex;
	for (const FString& File : Files)
	{
		if (File.StartsWith(TEXT("_"))) { continue; }   // 说话人表、说明
		TSharedPtr<FJsonObject> Root;
		if (!ReadJsonFile(Dir / File, File, Root, OutErrors)) { continue; }
		const TArray<TSharedPtr<FJsonValue>>* List = nullptr;
		if (!Root->TryGetArrayField(TEXT("Stories"), List)) { OutErrors.Add(FString::Printf(TEXT("%s has no Stories array"), *File)); continue; }
		for (const TSharedPtr<FJsonValue>& V : *List)
		{
			const TSharedPtr<FJsonObject>* Obj = nullptr;
			if (!V->TryGetObject(Obj)) { OutErrors.Add(FString::Printf(TEXT("%s: each item in Stories must be an object"), *File)); continue; }
			FStoryDef Def;
			if (!ParseStory(*Obj, File, Def, OutErrors)) { continue; }   // 有错的这段不进表（开局前的检查会拦下）
			if (const int32* Existing = IdToIndex.Find(Def.Id))
			{
				OutErrors.Add(FString::Printf(TEXT("%s · %s: Id duplicates one in %s"), *File, *Def.Id, *Stories[*Existing].File));
				continue;
			}
			IdToIndex.Add(Def.Id, Stories.Num());
			Stories.Add(MoveTemp(Def));
		}
	}

	CheckStoryReferences(Stories, OutErrors);

	if (OutErrors.Num() > ErrorsBefore && Table().bLoaded)
	{
		Table().Speakers = OldSpeakers;   // 有错：整份不换
		return false;
	}
	// 别的语言的覆盖层都查一遍（只报错，不盖）：切到那种语言之前就能看到对不上的
	{
		TArray<FString> Cultures;
		IFileManager::Get().FindFiles(Cultures, *(FPaths::ProjectContentDir() / TEXT("XW") / TEXT("Text") / TEXT("*")), false, true);
		Cultures.Sort();
		for (const FString& Culture : Cultures)
		{
			if (Culture == TEXT("Story") || Culture == XWText::SourceLanguage) { continue; }
			TArray<FStoryDef> Probe = Stories;
			TArray<FStorySpeaker> ProbeSpeakers = Speakers;
			Overlay(Culture, Probe, ProbeSpeakers, Stories, IdToIndex, OutErrors);
		}
	}

	Table().Source = Stories;
	Table().SourceSpeakers = Speakers;
	Table().Stories = MoveTemp(Stories);
	Table().IdToIndex = MoveTemp(IdToIndex);
	Table().bLoaded = true;
	ApplyLanguage(OutErrors);   // 盖当前语言（中文时只还原），Generation 在里面 +1
	UE_LOG(LogXWCore, Log, TEXT("[XW.Story] Story table: %d stories, %d speakers (%d files)"), Table().Stories.Num(), Table().Speakers.Num(), Files.Num());
	return OutErrors.Num() == ErrorsBefore;
}

int32 GetGeneration()
{
	EnsureLoaded();
	return Table().Generation;
}

const TArray<FStoryDef>& GetStories()
{
	EnsureLoaded();
	return Table().Stories;
}

const FStoryDef* FindStory(const FString& Id)
{
	EnsureLoaded();
	const int32* Index = Table().IdToIndex.Find(Id);
	return Index ? &Table().Stories[*Index] : nullptr;
}

const TArray<FStorySpeaker>& GetSpeakers()
{
	return Table().Speakers;
}

const FStorySpeaker* FindSpeaker(const FString& Id)
{
	return Table().Speakers.FindByPredicate([&Id](const FStorySpeaker& S) { return S.Id == Id; });
}

void GetStoriesByTrigger(const FString& Trigger, TArray<const FStoryDef*>& Out)
{
	Out.Reset();
	for (const FStoryDef& S : GetStories()) { if (S.Trigger == Trigger) { Out.Add(&S); } }
}

const TArray<FStoryTriggerDef>& GetTriggers()
{
	return Triggers();
}

const FStoryTriggerDef* FindTrigger(const FString& Name)
{
	return Triggers().FindByPredicate([&Name](const FStoryTriggerDef& T) { return T.Name == Name; });
}

void DescribeFields(TArray<FString>& OutLines)
{
	for (const FField& F : Fields())
	{
		OutLines.Add(FString::Printf(TEXT("%s%s (%s, %s%s): %s"), *F.Name, F.bParam ? TEXT(".<param>") : TEXT(""), F.bPerson ? TEXT("a person") : TEXT("World"),
			ValueTypeName(F.Type), F.bWired ? TEXT("") : TEXT(", placeholder"), *F.Note));
	}
}

EStoryTruth Evaluate(const FXWWorld& World, const FStoryCondition& Condition, const FStoryBinding& Binding, TArray<FString>* OutTrace)
{
	return EvaluateNode(World, Condition, Binding, OutTrace, 0);
}

EStoryTruth CanPlay(const FXWWorld& World, const FStoryDef& Story, const FStoryRole& Role, FPersonHandle Person, TArray<FString>* OutTrace)
{
	FStoryBinding Binding;
	Binding.MainRole = Story.Roles.Num() > 0 ? Story.Roles[0].Name : FString();
	Binding.Roles.Add(Role.Name, Person);
	return Evaluate(World, Role.Condition, Binding, OutTrace);
}


namespace
{
	const TCHAR* TruthName(EStoryTruth T)
	{
		return T == EStoryTruth::True ? TEXT("true") : T == EStoryTruth::False ? TEXT("false") : TEXT("unknown");
	}

	void AddTrace(TArray<FString>& OutLines, const TArray<FString>& Trace)
	{
		for (const FString& Line : Trace) { OutLines.Add(TEXT("    ") + Line); }
	}

	FString NameOf(const FXWWorld& World, FPersonHandle H)
	{
		const FPerson* P = World.GetEntities().FindPerson(H);
		return P ? P->Name : TEXT("?");
	}
}

void Explain(const FXWWorld& World, const FStoryDef& Story, FPersonHandle MainPerson, TArray<FString>& OutLines)
{
	const FStoryRecord* Happened = XWStoryEngine::FindRecord(World, Story.Id);
	OutLines.Add(FString::Printf(TEXT("%s (%s, trigger %s%s%s)"), *Story.Id, GetStoryKindName(Story.Kind), *Story.Trigger,
		Story.After.Num() > 0 ? *FString::Printf(TEXT(", after %s"), *FString::Join(Story.After, TEXT(", "))) : TEXT(""),
		Happened ? *FString::Printf(TEXT(", already happened on turn %d"), Happened->Turn) : TEXT("")));
	TArray<FPersonHandle> People;
	World.GetEntities().GetAllPeople(People);
	FStoryBinding Binding;
	Binding.MainRole = Story.Roles.Num() > 0 ? Story.Roles[0].Name : FString();
	if (Story.Roles.Num() > 0)
	{
		const FStoryRole& Main = Story.Roles[0];
		if (MainPerson.IsSet())
		{
			Binding.Roles.Add(Main.Name, MainPerson);
			TArray<FString> Trace;
			const EStoryTruth T = Evaluate(World, Main.Condition, Binding, &Trace);
			OutLines.Add(FString::Printf(TEXT("  main role %s = %s: %s"), *Main.Name, *NameOf(World, MainPerson), TruthName(T)));
			AddTrace(OutLines, Trace);
		}
		else
		{
			TArray<FString> Names;
			int32 Count = 0;
			for (FPersonHandle H : People)
			{
				if (CanPlay(World, Story, Main, H) == EStoryTruth::False) { continue; }
				if (++Count <= 5) { Names.Add(NameOf(World, H)); }
				if (!Binding.Roles.Contains(Main.Name)) { Binding.Roles.Add(Main.Name, H); }
			}
			OutLines.Add(FString::Printf(TEXT("  main role %s (%s): %d people can play it now%s"), *Main.Name, GetStoryRoleSourceName(Main.Source), Count,
				Count > 0 ? *FString::Printf(TEXT(", e.g. %s; below follows %s"), *FString::Join(Names, TEXT(", ")), *Names[0]) : TEXT("")));
			if (Count == 0 && People.Num() > 0)
			{
				FStoryBinding One = Binding;
				One.Roles.Add(Main.Name, People[0]);
				TArray<FString> Trace;
				Evaluate(World, Main.Condition, One, &Trace);
				OutLines.Add(FString::Printf(TEXT("  why %s does not qualify, for example:"), *NameOf(World, People[0])));
				AddTrace(OutLines, Trace);
			}
		}
		for (int32 R = 1; R < Story.Roles.Num(); ++R)
		{
			const FStoryRole& Role = Story.Roles[R];
			if (Role.Source == EStoryRoleSource::Story)
			{
				const FStoryRecord* Record = XWStoryEngine::FindRecord(World, Role.SourceStory);
				const FStoryRoleRecord* From = Record ? Record->FindRole(Role.SourceRole) : nullptr;
				const FPerson* P = From ? World.GetEntities().FindPerson(From->Person) : nullptr;
				OutLines.Add(FString::Printf(TEXT("  role %s (from %s of %s, if gone: %s): %s"), *Role.Name, *Role.SourceStory, *Role.SourceRole, GetStoryIfGoneName(Role.IfGone),
					!Record ? TEXT("that story has not happened") : P ? *FString::Printf(TEXT("is %s"), *P->Name) : *FString::Printf(TEXT("%s is gone"), *From->Name)));
				if (P && !Binding.Roles.FindKey(From->Person)) { Binding.Roles.Add(Role.Name, From->Person); }
				continue;
			}
			if (Role.Source != EStoryRoleSource::Pick) { OutLines.Add(FString::Printf(TEXT("  role %s (%s): given by the trigger"), *Role.Name, GetStoryRoleSourceName(Role.Source))); continue; }
			int32 Count = 0;
			FPersonHandle First;
			for (FPersonHandle H : People)
			{
				if (Binding.Roles.FindKey(H)) { continue; }   // 一个人不演两个角色
				FStoryBinding Try = Binding;
				Try.Roles.Add(Role.Name, H);
				if (Evaluate(World, Role.Condition, Try) == EStoryTruth::True && ++Count == 1) { First = H; }
			}
			OutLines.Add(FString::Printf(TEXT("  role %s (Pick): %d people can play it%s"), *Role.Name, Count, First.IsSet() ? *FString::Printf(TEXT(", taking %s first"), *NameOf(World, First)) : TEXT("")));
			if (First.IsSet()) { Binding.Roles.Add(Role.Name, First); }
		}
	}
	TArray<FString> Trace;
	const EStoryTruth T = Evaluate(World, Story.Condition, Binding, &Trace);
	OutLines.Add(FString::Printf(TEXT("  story condition: %s"), Story.Condition.IsEmpty() ? TEXT("none (met)") : TruthName(T)));
	AddTrace(OutLines, Trace);
}

FString FormatText(const FXWWorld& World, const FString& Text, const FStoryBinding& Binding)
{
	FString Out;
	int32 From = 0;
	while (From < Text.Len())
	{
		const int32 Open = Text.Find(TEXT("{"), ESearchCase::CaseSensitive, ESearchDir::FromStart, From);
		const int32 Close = Open == INDEX_NONE ? INDEX_NONE : Text.Find(TEXT("}"), ESearchCase::CaseSensitive, ESearchDir::FromStart, Open);
		if (Open == INDEX_NONE || Close == INDEX_NONE) { Out += Text.Mid(From); break; }
		Out += Text.Mid(From, Open - From);
		const FString Inner = Text.Mid(Open + 1, Close - Open - 1);
		FString Who, Path;
		if (!Inner.Split(TEXT("."), &Who, &Path)) { Out += Text.Mid(Open, Close - Open + 1); From = Close + 1; continue; }   // 布告的参数
		FString Param;
		const FField* Field = FindField(Path, Param);
		FStoryOperand Op;
		Op.bField = true; Op.Who = Who; Op.Field = Field ? Field->Name : Path; Op.Param = Param;
		FValue V;
		const FField* Got = nullptr;
		if (Field && Field->bWired && GetOperand(World, Op, Binding, Got, V) == EGet::Ok) { Out += (Got->Type == EStoryValueType::Text && V.Text.IsEmpty()) ? XWText::Str(TEXT("Story.Value.None")) : DescribeValue(World, Got, V); }
		else { Out += XWText::Str(TEXT("Common.QuestionMark")); }
		From = Close + 1;
	}
	return Out;
}

void GetVisibleOptions(const FXWWorld& World, const FStoryPage& Page, const FStoryBinding& Binding, TArray<int32>& OutIndices)
{
	OutIndices.Reset();
	for (int32 I = 0; I < Page.Options.Num(); ++I)
	{
		if (Evaluate(World, Page.Options[I].Condition, Binding) != EStoryTruth::False) { OutIndices.Add(I); }
	}
}

FString GetSpeakerName(const FXWWorld& World, const FStoryDef& Story, const FStoryPage& Page, const FStoryBinding& Binding)
{
	if (Page.Speaker.IsEmpty()) { return FString(); }
	if (Story.FindRole(Page.Speaker))
	{
		const FPersonHandle* H = Binding.Roles.Find(Page.Speaker);
		const FPerson* P = H && H->IsSet() ? World.GetEntities().FindPerson(*H) : nullptr;
		return P ? P->Name : XWText::Str(TEXT("Common.QuestionMark"));
	}
	const FStorySpeaker* Speaker = FindSpeaker(Page.Speaker);
	return Speaker ? Speaker->Name : Page.Speaker;
}

FString GetSpeakerPortrait(const FStoryPage& Page)
{
	const FStorySpeaker* Speaker = Page.Speaker.IsEmpty() ? nullptr : FindSpeaker(Page.Speaker);
	return Speaker ? Speaker->Portrait : FString();
}

int32 FindPage(const FStoryDef& Story, const FString& PageId)
{
	return PageId.IsEmpty() ? INDEX_NONE : Story.Pages.IndexOfByPredicate([&PageId](const FStoryPage& P) { return P.Id == PageId; });
}

void ListRoles(const FXWWorld& World, FPersonHandle Person, TArray<FString>& OutLines)
{
	int32 Yes = 0, Maybe = 0;
	for (const FStoryDef& Story : GetStories())
	{
		for (const FStoryRole& Role : Story.Roles)
		{
			const EStoryTruth T = CanPlay(World, Story, Role, Person);
			if (T == EStoryTruth::False) { continue; }
			T == EStoryTruth::True ? ++Yes : ++Maybe;
			OutLines.Add(FString::Printf(TEXT("  %s %s role %s (%s)"), T == EStoryTruth::True ? TEXT("can play") : TEXT("maybe (depends on other roles)"), *Story.Id, *Role.Name, GetStoryRoleSourceName(Role.Source)));
		}
	}
	OutLines.Add(FString::Printf(TEXT("%s: can play %d roles, maybe %d"), *NameOf(World, Person), Yes, Maybe));
}

} // namespace XWStory
