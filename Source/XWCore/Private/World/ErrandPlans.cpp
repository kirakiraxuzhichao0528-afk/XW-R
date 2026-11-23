// Copyright Epic Games, Inc. All Rights Reserved.

// 办敕令的规划网：读表（规则见 ErrandPlans.h）

#include "World/ErrandPlans.h"

#include "Core/XWData.h"
#include "Dom/JsonObject.h"

namespace
{
	TArray<FErrandPlanDef>& PlanStorage() { static TArray<FErrandPlanDef> P; return P; }
	bool& PlansLoaded() { static bool b = false; return b; }

	void LoadPlans(TArray<FString>& OutErrors)
	{
		TArray<FErrandPlanDef> Out;
		TSharedPtr<FJsonObject> Root;
		const TCHAR* File = TEXT("ErrandPlans.json");
		if (XWData::LoadJson(File, Root, OutErrors) && Root.IsValid())
		{
			const TArray<TSharedPtr<FJsonValue>>* Plans = nullptr;
			if (!Root->TryGetArrayField(TEXT("Plans"), Plans)) { OutErrors.Add(FString::Printf(TEXT("%s: no Plans"), File)); }
			for (const TSharedPtr<FJsonValue>& PV : Plans ? *Plans : TArray<TSharedPtr<FJsonValue>>())
			{
				const TSharedPtr<FJsonObject> P = PV->AsObject();
				FErrandPlanDef& Plan = Out.AddDefaulted_GetRef();
				Plan.Errand = FName(P->GetStringField(TEXT("Errand")));
				const TArray<TSharedPtr<FJsonValue>>* Nodes = nullptr;
				P->TryGetArrayField(TEXT("Nodes"), Nodes);
				for (const TSharedPtr<FJsonValue>& NV : Nodes ? *Nodes : TArray<TSharedPtr<FJsonValue>>())
				{
					const TSharedPtr<FJsonObject> N = NV->AsObject();
					FErrandNodeDef& Node = Plan.Nodes.AddDefaulted_GetRef();
					Node.Id = FName(N->GetStringField(TEXT("Id")));
					const TArray<TSharedPtr<FJsonValue>>* Methods = nullptr;
					N->TryGetArrayField(TEXT("Methods"), Methods);
					for (const TSharedPtr<FJsonValue>& MV : Methods ? *Methods : TArray<TSharedPtr<FJsonValue>>())
					{
						const TSharedPtr<FJsonObject> M = MV->AsObject();
						FErrandMethodDef& D = Node.Methods.AddDefaulted_GetRef();
						D.Id = FName(M->GetStringField(TEXT("Id")));
						FString Attrs, Next;
						if (M->TryGetStringField(TEXT("Attributes"), Attrs))
						{
							TArray<FString> Items;
							XWData::SplitList(Attrs, Items);
							for (const FString& A : Items)
							{
								EAttribute Attr;
								if (XWData::FindEnumByName(A, &GetAttributeId, Attr)) { D.Attributes.Add(Attr); }
								else { OutErrors.Add(FString::Printf(TEXT("%s: %s.%s.%s unknown attribute %s"), File, *Plan.Errand.ToString(), *Node.Id.ToString(), *D.Id.ToString(), *A)); }
							}
						}
						double V = 0.0;
						if (M->TryGetNumberField(TEXT("ProgressPct"), V)) { D.ProgressPct = static_cast<float>(V); }
						if (M->TryGetNumberField(TEXT("Secrecy"), V)) { D.Secrecy = static_cast<float>(V); }
						if (M->TryGetNumberField(TEXT("Gold"), V)) { D.Gold = static_cast<float>(V); }
						if (M->TryGetNumberField(TEXT("Bold"), V)) { D.Bold = FMath::Clamp(static_cast<float>(V), -1.0f, 1.0f); }
						if (M->TryGetStringField(TEXT("Next"), Next)) { D.Next = FName(Next); }
						D.DisplayName = XWData::Text(TEXT("ErrandPlans"), Plan.Errand.ToString() + TEXT(".") + D.Id.ToString(), TEXT("Name"), &OutErrors);
					}
					if (Node.Methods.Num() == 0) { OutErrors.Add(FString::Printf(TEXT("%s: %s.%s has no methods"), File, *Plan.Errand.ToString(), *Node.Id.ToString())); }
				}
				for (const FErrandNodeDef& Node : Plan.Nodes)   // Next 要指向这张网里的子目标
				{
					for (const FErrandMethodDef& M : Node.Methods)
					{
						if (!M.Next.IsNone() && !Plan.Nodes.ContainsByPredicate([&M](const FErrandNodeDef& X) { return X.Id == M.Next; }))
						{
							OutErrors.Add(FString::Printf(TEXT("%s: %s.%s.%s Next %s not in this plan"), File, *Plan.Errand.ToString(), *Node.Id.ToString(), *M.Id.ToString(), *M.Next.ToString()));
						}
					}
				}
			}
		}
		PlanStorage() = MoveTemp(Out);
		PlansLoaded() = true;
	}

	FXWDataTableRegistrar GErrandPlansTable(TEXT("ErrandPlans"), [](TArray<FString>& OutErrors) { LoadPlans(OutErrors); });

	const TArray<FErrandPlanDef>& GetPlans()   // 名字避开别的 cpp 匿名命名空间里的 Get（合并编译撞名）
	{
		if (!PlansLoaded()) { TArray<FString> Errors; LoadPlans(Errors); XWData::LogErrors(TEXT("ErrandPlans"), Errors); }
		return PlanStorage();
	}
}

namespace XWErrandPlans
{

const FErrandPlanDef* Find(FName ErrandKind) { return GetPlans().FindByPredicate([ErrandKind](const FErrandPlanDef& P) { return P.Errand == ErrandKind; }); }

const FErrandNodeDef* FindNode(const FErrandPlanDef& Plan, FName Node) { return Plan.Nodes.FindByPredicate([Node](const FErrandNodeDef& N) { return N.Id == Node; }); }

const FErrandMethodDef* FindMethod(FName ErrandKind, FName Node, FName Method)
{
	const FErrandPlanDef* Plan = Find(ErrandKind);
	const FErrandNodeDef* N = Plan ? FindNode(*Plan, Node) : nullptr;
	return N ? N->Methods.FindByPredicate([Method](const FErrandMethodDef& M) { return M.Id == Method; }) : nullptr;
}

FName GetNext(const FErrandPlanDef& Plan, FName Node, FName Method)
{
	const int32 I = Plan.Nodes.IndexOfByPredicate([Node](const FErrandNodeDef& N) { return N.Id == Node; });
	if (I == INDEX_NONE) { return NAME_None; }
	const FErrandMethodDef* M = Plan.Nodes[I].Methods.FindByPredicate([Method](const FErrandMethodDef& X) { return X.Id == Method; });
	if (M && !M->Next.IsNone()) { return M->Next; }
	for (int32 J = I + 1; J < Plan.Nodes.Num(); ++J)   // 按先后：跳过只给分叉用的（别的做法 Next 指过去的）
	{
		const FName Id = Plan.Nodes[J].Id;
		const bool bBranchOnly = Plan.Nodes.ContainsByPredicate([Id](const FErrandNodeDef& N) { return N.Methods.ContainsByPredicate([Id](const FErrandMethodDef& X) { return X.Next == Id; }); });
		if (!bBranchOnly) { return Id; }
	}
	return NAME_None;
}

} // namespace XWErrandPlans
