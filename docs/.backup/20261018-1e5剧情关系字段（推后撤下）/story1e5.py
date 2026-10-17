import re
import sys
sys.stdout.reconfigure(encoding='utf-8')
R = 'E:/epic/XW/'


def rd(p):
    return open(R + p, 'rb').read().decode('utf-8')


def wr(p, s):
    open(R + p, 'wb').write(s.encode('utf-8'))


def edit(p, pairs):
    s = rd(p)
    crlf = '\r\n' in s
    for a, b in pairs:
        if crlf:
            a = a.replace('\n', '\r\n')
            b = b.replace('\n', '\r\n')
        assert s.count(a) == 1, (p, a[:70], s.count(a))
        s = s.replace(a, b)
    wr(p, s)


def add_after(p, pat, line):
    s = rd(p)
    nl = '\r\n' if '\r\n' in s else '\n'
    m = re.search(pat, s, re.M)
    assert m, (p, pat)
    wr(p, s[:m.end()] + line + nl + s[m.end():])


# ---------- 人际：通用的线 ----------
edit('Source/XWCore/Public/World/Bonds.h', [
    ('''	/** …宿敌 / 血仇加这么多；× 记仇 */
	float GrudgeFeudBonus = 40.0f;''', '''	/** …宿敌 / 血仇加这么多；× 记仇 */
	float GrudgeFeudBonus = 40.0f;
	/** 在乎度到这个就算「在乎的人」（剧情的在乎人数、编年史的重要人物，1e-5） */
	float CareLine = 40.0f;
	/** 仇恨度到这个就算「仇人」（剧情的仇人数，1e-5） */
	float GrudgeLine = 30.0f;'''),
    ('''	XWCORE_API float GetGrudge(const FXWWorld& World, FPersonHandle Subject, FPersonHandle Target);''', '''	XWCORE_API float GetGrudge(const FXWWorld& World, FPersonHandle Subject, FPersonHandle Target);

	/** 在乎他的人有几个（对他的在乎度 ≥ CareLine；1e-5：编年史重要人物、剧情） */
	XWCORE_API int32 CountCarers(const FXWWorld& World, FPersonHandle Target);'''),
])
s = rd('Source/XWCore/Private/World/Bonds.cpp')
nl = '\r\n' if '\r\n' in s else '\n'
m = re.search(r'(?m)^float GetEffective\(const FXWWorld& World', s)
s = s[:m.start()] + nl.join([
    'int32 CountCarers(const FXWWorld& World, FPersonHandle Target)',
    '{',
    '\tTArray<FNetNode> Subjects;',
    '\tXWNetwork::FindSubjectsToward(World, FNetNode::Of(Target), TEXT("Affection"), Subjects);   // 在乎的人一定有好感（身份只是加成）',
    '\tconst float Line = XWParams::Get<FBondsParams>().CareLine;',
    '\tint32 Count = 0;',
    '\tfor (const FNetNode& S : Subjects) { if (S.AsPerson().IsSet() && GetCare(World, S.AsPerson(), Target) >= Line) { ++Count; } }',
    '\treturn Count;',
    '}',
    '', '']) + s[m.start():]
wr('Source/XWCore/Private/World/Bonds.cpp', s)
edit('Source/XWCore/Private/Core/XWParams.cpp', [('''		V.Field(TEXT("GrudgeFeudBonus"), P.GrudgeFeudBonus);
''', '''		V.Field(TEXT("GrudgeFeudBonus"), P.GrudgeFeudBonus);
		V.Field(TEXT("CareLine"), P.CareLine);
		V.Field(TEXT("GrudgeLine"), P.GrudgeLine);
''')])
add_after('Content/XW/Data/Params.csv', r'^Bonds,GrudgeFeudBonus,[^\r\n]*\r?\n', 'Bonds,CareLine,40,在乎度到这个算「在乎的人」（剧情 CaresCount、编年史重要人物「在乎他的人」，1e-5）')
add_after('Content/XW/Data/Params.csv', r'^Bonds,CareLine,[^\r\n]*\r?\n', 'Bonds,GrudgeLine,30,仇恨度到这个算「仇人」（剧情 FoesCount，1e-5）')

# ---------- 剧情字段 ----------
S = 'Source/XWCore/Private/Story/StoryTable.cpp'
edit(S, [
    ('#include "World/Experience.h"\n', '#include "World/Experience.h"\n#include "World/Bonds.h"\n#include "World/Network.h"\n#include "World/Serenity.h"\n'),
    ('''		/** 带参数的字段：参数写得对不对（加载时查）；空 = 不查 */
		TFunction<bool(const FString&, FString&)> CheckParam;''', '''		/** 带参数的字段：参数写得对不对（加载时查）；空 = 不查 */
		TFunction<bool(const FString&, FString&)> CheckParam;
		/** 关系类字段（重做落地 1e-5）：要这个人的句柄与别的角色，给了就不走 Get */
		TFunction<bool(const FXWWorld&, FPersonHandle, const FString&, const FStoryBinding&, FValue&)> GetNet;'''),
    ('''		{
			FField F; F.Name = TEXT("Experience"); F.bParam = true; F.Type = EStoryValueType::Number;''', '''		// 关系（重做落地 1e-5）：都从关系网络读。角色之间的字段对的那个角色要排在前面、已经选出来，否则算取不到
		{
			auto Net = [](const TCHAR* Name, EStoryValueType Type, bool bParam, const TCHAR* Note, TFunction<bool(const FXWWorld&, FPersonHandle, const FString&, const FStoryBinding&, FValue&)> Get,
				TFunction<bool(const FString&, FString&)> Check = nullptr)
			{
				FField F; F.Name = Name; F.Type = Type; F.bParam = bParam; F.Note = Note; F.GetNet = MoveTemp(Get); F.CheckParam = MoveTemp(Check);
				List.Add(MoveTemp(F));
			};
			auto Me = [](FPersonHandle H) { return FNetNode::Of(H); };
			auto Role = [](const FStoryBinding& B, const FString& Name) { const FPersonHandle* H = B.Roles.Find(Name); return H ? *H : FPersonHandle(); };
			Net(TEXT("Mood"), EStoryValueType::Number, true, TEXT("Mood.<Grief / Anger / Terror / Joy / Despair> = mood 0 ~ 100"),
				[Me](const FXWWorld& W, FPersonHandle H, const FString& Param, const FStoryBinding&, FValue& V) { V.Number = XWNetwork::Get(W, Me(H), FName(*Param), FNetNode::MakeSelf()); return true; },
				[](const FString& Param, FString& OutError)
				{
					static const TCHAR* Moods[] = { TEXT("Grief"), TEXT("Anger"), TEXT("Terror"), TEXT("Joy"), TEXT("Despair") };
					for (const TCHAR* M : Moods) { if (Param == M) { return true; } }
					OutError = FString::Printf(TEXT("\\"%s\\" is not a mood (Grief / Anger / Terror / Joy / Despair)"), *Param);
					return false;
				});
			Net(TEXT("Identity"), EStoryValueType::Number, false, TEXT("identification with own civ 0 ~ 100"),
				[Me](const FXWWorld& W, FPersonHandle H, const FString&, const FStoryBinding&, FValue& V) { const FPerson* P = W.GetEntities().FindPerson(H); V.Number = P && P->Civilization.IsSet() ? XWNetwork::Get(W, Me(H), TEXT("Identification"), FNetNode::Of(P->Civilization)) : 0.0; return true; });
			Net(TEXT("RulerLoyalty"), EStoryValueType::Number, false, TEXT("loyalty to the civ's ruler (king, or leader before laws) 0 ~ 100"),
				[Me](const FXWWorld& W, FPersonHandle H, const FString&, const FStoryBinding&, FValue& V) { const FPerson* P = W.GetEntities().FindPerson(H); const FPersonHandle Ruler = P ? W.GetRulerOf(P->Civilization) : FPersonHandle(); V.Number = Ruler.IsSet() ? XWNetwork::Get(W, Me(H), TEXT("Loyalty"), FNetNode::Of(Ruler)) : 0.0; return true; });
			Net(TEXT("ProtagonistTrust"), EStoryValueType::Number, false, TEXT("trust in the protagonist 0 ~ 100"),
				[Me](const FXWWorld& W, FPersonHandle H, const FString&, const FStoryBinding&, FValue& V) { const FPersonHandle Pr = W.GetProtagonist(); V.Number = Pr.IsSet() ? XWNetwork::Get(W, Me(H), TEXT("Trust"), FNetNode::Of(Pr)) : 0.0; return true; });
			Net(TEXT("FaithLevel"), EStoryValueType::Number, false, TEXT("faith in the believed god 0 ~ 100"),
				[Me](const FXWWorld& W, FPersonHandle H, const FString&, const FStoryBinding&, FValue& V) { const FPerson* P = W.GetEntities().FindPerson(H); V.Number = P && P->MainGod.IsSet() ? XWNetwork::Get(W, Me(H), TEXT("Faith"), FNetNode::Of(P->MainGod)) : 0.0; return true; });
			Net(TEXT("Morale"), EStoryValueType::Number, false, TEXT("personal morale 0 ~ 100"),
				[](const FXWWorld& W, FPersonHandle H, const FString&, const FStoryBinding&, FValue& V) { V.Number = XWSerenity::GetPersonMorale(W, H); return true; });
			Net(TEXT("CaresCount"), EStoryValueType::Number, false, TEXT("how many people this person cares about (care >= Bonds.CareLine)"),
				[Me](const FXWWorld& W, FPersonHandle H, const FString&, const FStoryBinding&, FValue& V)
				{
					int32 N = 0;
					if (const FRelationBook* Book = XWNetwork::FindBook(W, Me(H))) { for (const FRelationTie& T : Book->Ties) { if (T.Target.AsPerson().IsSet() && XWBonds::GetCare(W, H, T.Target.AsPerson()) >= XWParams::Get<FBondsParams>().CareLine) { ++N; } } }
					V.Number = N;
					return true;
				});
			Net(TEXT("FoesCount"), EStoryValueType::Number, false, TEXT("how many people this person hates (grudge >= Bonds.GrudgeLine)"),
				[Me](const FXWWorld& W, FPersonHandle H, const FString&, const FStoryBinding&, FValue& V)
				{
					int32 N = 0;
					if (const FRelationBook* Book = XWNetwork::FindBook(W, Me(H))) { for (const FRelationTie& T : Book->Ties) { if (T.Target.AsPerson().IsSet() && XWBonds::GetGrudge(W, H, T.Target.AsPerson()) >= XWParams::Get<FBondsParams>().GrudgeLine) { ++N; } } }
					V.Number = N;
					return true;
				});
			Net(TEXT("CarersCount"), EStoryValueType::Number, false, TEXT("how many people care about this person"),
				[](const FXWWorld& W, FPersonHandle H, const FString&, const FStoryBinding&, FValue& V) { V.Number = XWBonds::CountCarers(W, H); return true; });
			// 角色之间：<种类 / 身份>.<角色>
			auto SplitKindRole = [](const FString& Param, FString& OutKind, FString& OutRole) { return Param.Split(TEXT("."), &OutKind, &OutRole, ESearchCase::CaseSensitive, ESearchDir::FromEnd) && !OutRole.IsEmpty(); };
			Net(TEXT("Relation"), EStoryValueType::Number, true, TEXT("Relation.<number kind>.<role> = this person's value toward that role (e.g. Relation.Affection.Other)"),
				[Me, Role, SplitKindRole](const FXWWorld& W, FPersonHandle H, const FString& Param, const FStoryBinding& B, FValue& V)
				{
					FString Kind, R;
					const FPersonHandle T = SplitKindRole(Param, Kind, R) ? Role(B, R) : FPersonHandle();
					if (!T.IsSet()) { return false; }
					V.Number = XWNetwork::Get(W, Me(H), FName(*Kind), FNetNode::Of(T));
					return true;
				},
				[SplitKindRole](const FString& Param, FString& OutError)
				{
					FString Kind, R;
					const FRelationKindDef* Def = SplitKindRole(Param, Kind, R) ? XWNetwork::FindKind(FName(*Kind)) : nullptr;
					if (Def && !Def->bLabel && Def->Target == ENetNodeKind::Person) { return true; }
					OutError = FString::Printf(TEXT("\\"%s\\" must be <number relation kind toward a person>.<role>"), *Param);
					return false;
				});
			Net(TEXT("Bond"), EStoryValueType::Bool, true, TEXT("Bond.<bond label>.<role> = this person has that bond toward that role (e.g. Bond.Lover.Other)"),
				[Me, Role, SplitKindRole](const FXWWorld& W, FPersonHandle H, const FString& Param, const FStoryBinding& B, FValue& V)
				{
					FString Kind, R;
					const FPersonHandle T = SplitKindRole(Param, Kind, R) ? Role(B, R) : FPersonHandle();
					if (!T.IsSet()) { return false; }
					V.Number = XWNetwork::HasLabel(W, Me(H), FName(*Kind), FNetNode::Of(T)) ? 1.0 : 0.0;
					return true;
				},
				[SplitKindRole](const FString& Param, FString& OutError)
				{
					FString Kind, R;
					const FRelationKindDef* Def = SplitKindRole(Param, Kind, R) ? XWNetwork::FindKind(FName(*Kind)) : nullptr;
					if (Def && Def->bLabel && Def->Target == ENetNodeKind::Person) { return true; }
					OutError = FString::Printf(TEXT("\\"%s\\" must be <bond label toward a person>.<role>"), *Param);
					return false;
				});
			Net(TEXT("Care"), EStoryValueType::Number, true, TEXT("Care.<role> = how much this person cares about that role"),
				[Role](const FXWWorld& W, FPersonHandle H, const FString& Param, const FStoryBinding& B, FValue& V) { const FPersonHandle T = Role(B, Param); if (!T.IsSet()) { return false; } V.Number = XWBonds::GetCare(W, H, T); return true; });
			Net(TEXT("Grudge"), EStoryValueType::Number, true, TEXT("Grudge.<role> = how much this person hates that role"),
				[Role](const FXWWorld& W, FPersonHandle H, const FString& Param, const FStoryBinding& B, FValue& V) { const FPersonHandle T = Role(B, Param); if (!T.IsSet()) { return false; } V.Number = XWBonds::GetGrudge(W, H, T); return true; });
		}
		{
			FField F; F.Name = TEXT("Experience"); F.bParam = true; F.Type = EStoryValueType::Number;'''),
    ('''		const FPerson* Person = nullptr;
		if (OutField->bPerson)
		{
			const FPersonHandle* H = Binding.Roles.Find(Op.Who);
			if (!H || !H->IsSet()) { return EGet::Unbound; }
			Person = World.GetEntities().FindPerson(*H);
			if (!Person) { return EGet::Gone; }
		}''', '''		const FPerson* Person = nullptr;
		if (OutField->bPerson)
		{
			const FPersonHandle* H = Binding.Roles.Find(Op.Who);
			if (!H || !H->IsSet()) { return EGet::Unbound; }
			Person = World.GetEntities().FindPerson(*H);
			if (!Person) { return EGet::Gone; }
			if (OutField->GetNet) { return OutField->GetNet(World, *H, Op.Param, Binding, Out) ? EGet::Ok : EGet::NoValue; }   // 关系类字段（1e-5）
		}'''),
])
s = rd(S)
assert '#include "Core/XWParams.h"' in s or True
if '#include "Core/XWParams.h"' not in s:
    nl = '\r\n' if '\r\n' in s else '\n'
    s = s.replace('#include "Core/XWData.h"' + nl, '#include "Core/XWData.h"' + nl + '#include "Core/XWParams.h"' + nl, 1)
    wr(S, s)
print('ok')
