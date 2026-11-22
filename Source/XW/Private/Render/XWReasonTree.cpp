// 理性之树与天空屏障（第一版落地 L9d）。说明见头文件。
#include "Render/XWReasonTree.h"

#include "Camera/PlayerCameraManager.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Core/XWData.h"
#include "Dom/JsonObject.h"
#include "Dom/JsonValue.h"
#include "Engine/StaticMesh.h"
#include "EngineUtils.h"
#include "Entity/GodRegistry.h"
#include "GameFramework/PlayerController.h"
#include "HAL/IConsoleManager.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Materials/MaterialInterface.h"
#include "Misc/Crc.h"
#include "ProceduralMeshComponent.h"
#include "Render/XWMapRenderer.h"
#include "World/OuterGods.h"
#include "World/XWWorld.h"
#include "World/ReasonPool.h"
#include "Core/XWParams.h"
#include "Game/XWGameLog.h"

namespace
{
	const TCHAR* MeshDir = TEXT("/Game/XW/Reason/Meshes/");
	const TCHAR* MatDir = TEXT("/Game/XW/Reason/Materials/");
	constexpr float TreeBaseDrop = 100.0f;      // 树底座 = 正中那格顶面 − 1 米（样张）
	constexpr float TrunkRadius = 4850.0f;      // 树干在地面处的外径（半径，厘米；七股绕 38 米 + 股粗 10.5 米）
	constexpr float OccludeMargin = 1000.0f;
	constexpr float OccludePitch = -25.6f;      // 样张 t < 0.3
	constexpr float StarDistance = 290000.0f;   // 外神的星在天穹（2800 米）外一点
	constexpr float StarScale = 700.0f;         // 1 米的面片放大到 700 米（样张两层高斯的外圈约 0.12 弧度）
	constexpr int32 RootRadial = 5;

	template <typename TFunc>
	void ForEachReasonTree(UWorld* World, TFunc&& Func)
	{
		if (!World) { return; }
		for (TActorIterator<AXWMapRenderer> It(World); It; ++It)
		{
			if (UXWReasonTreeComponent* Tree = It->FindComponentByClass<UXWReasonTreeComponent>()) { Func(*Tree); }
		}
	}

	void ReasonParam(FName Param, const TArray<FString>& Args, UWorld* World)
	{
		if (Args.Num() < 1)
		{
			UE_LOG(LogXW, Display, TEXT("Usage: XW.Reason.%s <0..1> (negative = back to the rules)"), *Param.ToString());
			return;
		}
		const float Value = FCString::Atof(*Args[0]);
		ForEachReasonTree(World, [Param, Value](UXWReasonTreeComponent& Tree) { Tree.SetOverride(Param, Value); });
		UE_LOG(LogXW, Display, TEXT("[XW.Reason] %s = %.2f"), *Param.ToString(), Value);
	}

	FAutoConsoleCommandWithWorldAndArgs GXWReasonCoverCmd(TEXT("XW.Reason.Cover"),
		TEXT("Barrier cover override: XW.Reason.Cover <0..1> (negative = default)"),
		FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& Args, UWorld* World) { ReasonParam(TEXT("Cover"), Args, World); }));
	FAutoConsoleCommandWithWorldAndArgs GXWReasonStrengthCmd(TEXT("XW.Reason.Strength"),
		TEXT("Barrier strength override: XW.Reason.Strength <0..1> (negative = read the rules)"),
		FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& Args, UWorld* World) { ReasonParam(TEXT("Strength"), Args, World); }));
	FAutoConsoleCommandWithWorldAndArgs GXWReasonSanityCmd(TEXT("XW.Reason.Sanity"),
		TEXT("Yog lucidity override for the tree and barrier: XW.Reason.Sanity <0..1> (negative = read the rules)"),
		FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& Args, UWorld* World) { ReasonParam(TEXT("Sanity"), Args, World); }));
	FAutoConsoleCommandWithWorldAndArgs GXWReasonShowCmd(TEXT("XW.Reason.Show"),
		TEXT("Shows or hides the Tree of Reason and the sky barrier: XW.Reason.Show <0|1>"),
		FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& Args, UWorld* World)
		{
			const bool bShow = Args.Num() < 1 || FCString::Atoi(*Args[0]) != 0;
			ForEachReasonTree(World, [bShow](UXWReasonTreeComponent& Tree) { Tree.SetShown(bShow); });
		}));
}

UXWReasonTreeComponent::UXWReasonTreeComponent()
{
	PrimaryComponentTick.bCanEverTick = true;
	PrimaryComponentTick.bStartWithTickEnabled = false;   // 建图后才开
}

UStaticMeshComponent* UXWReasonTreeComponent::MakeMesh(const TCHAR* Mesh, const TCHAR* Material, TObjectPtr<UMaterialInstanceDynamic>& OutMID)
{
	UStaticMesh* Asset = LoadObject<UStaticMesh>(nullptr, *FString::Printf(TEXT("%s%s.%s"), MeshDir, Mesh, Mesh));
	UMaterialInterface* Mat = LoadObject<UMaterialInterface>(nullptr, *FString::Printf(TEXT("%s%s.%s"), MatDir, Material, Material));
	if (!Asset || !Mat)
	{
		UE_LOG(LogXW, Warning, TEXT("[XW.Reason] Missing %s or %s (run Scripts/import_reason_tree.py)"), Mesh, Material);
		return nullptr;
	}
	UStaticMeshComponent* Comp = NewObject<UStaticMeshComponent>(GetOwner(), FName(Mesh));
	Comp->SetupAttachment(this);
	Comp->SetStaticMesh(Asset);
	Comp->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	Comp->SetCastShadow(false);
	Comp->SetCanEverAffectNavigation(false);
	OutMID = UMaterialInstanceDynamic::Create(Mat, this);
	Comp->SetMaterial(0, OutMID);
	Comp->RegisterComponent();
	return Comp;
}

void UXWReasonTreeComponent::Build(const FVector& Center, TFunctionRef<float(float, float)> GroundAt)
{
	if (!TreeMesh)
	{
		TreeMesh = MakeMesh(TEXT("Reason_Tree"), TEXT("M_XWReasonTree"), TreeMID);
		LeafMesh = MakeMesh(TEXT("Reason_Leaves"), TEXT("M_XWReasonLeaf"), LeafMID);
		FallMesh = MakeMesh(TEXT("Reason_Fall"), TEXT("M_XWReasonFall"), FallMID);
		RayMesh = MakeMesh(TEXT("Reason_Rays"), TEXT("M_XWReasonRay"), RayMID);
		MistMesh = MakeMesh(TEXT("Reason_Mist"), TEXT("M_XWReasonMist"), MistMID);
		SkyMesh = MakeMesh(TEXT("Reason_Sky"), TEXT("M_XWBarrier"), SkyMID);
		if (!TreeMesh || !LeafMesh || !FallMesh || !RayMesh || !MistMesh || !SkyMesh) { return; }
		// 迷雾后处理遇到自定义深度在前的像素就跳过（同云海）：没探索过也看得到树
		TreeMesh->SetRenderCustomDepth(true);

		UStaticMesh* Star = LoadObject<UStaticMesh>(nullptr, TEXT("/Game/XW/Reason/Meshes/Reason_Star.Reason_Star"));
		UMaterialInterface* StarMat = LoadObject<UMaterialInterface>(nullptr, TEXT("/Game/XW/Reason/Materials/M_XWOuterStar.M_XWOuterStar"));
		if (Star && StarMat)
		{
			StarLayer = NewObject<UInstancedStaticMeshComponent>(GetOwner(), TEXT("ReasonStars"));
			StarLayer->SetupAttachment(this);
			StarLayer->SetStaticMesh(Star);
			StarLayer->SetCollisionEnabled(ECollisionEnabled::NoCollision);
			StarLayer->SetCastShadow(false);
			StarLayer->NumCustomDataFloats = 2;   // 0 = 颜色（0 暗红 · 1 紫），1 = 相位
			StarMID = UMaterialInstanceDynamic::Create(StarMat, this);
			StarLayer->SetMaterial(0, StarMID);
			StarLayer->RegisterComponent();
		}

		RootMesh = NewObject<UProceduralMeshComponent>(GetOwner(), TEXT("ReasonRoots"));
		RootMesh->SetupAttachment(this);
		RootMesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		RootMesh->SetCastShadow(false);
		RootMesh->bUseAsyncCooking = false;
		RootMesh->SetRenderCustomDepth(true);
		RootMesh->RegisterComponent();
	}

	TreeBase = FVector(Center.X, Center.Y, Center.Z - TreeBaseDrop);
	SetRelativeLocation(TreeBase);
	const FVector Thick(TreeThickness, TreeThickness, 1.0f);
	for (UStaticMeshComponent* Comp : { TreeMesh.Get(), LeafMesh.Get(), FallMesh.Get(), RayMesh.Get() })
	{
		if (Comp) { Comp->SetRelativeScale3D(Thick); }
	}
	BuildRoots(Center, GroundAt);
	bBuilt = true;
	SetShown(bShowReasonTree);
	ApplyParams();
	SetComponentTickEnabled(true);
	UE_LOG(LogXW, Log, TEXT("[XW.Reason] Tree at %s"), *TreeBase.ToString());
}

void UXWReasonTreeComponent::BuildRoots(const FVector& Center, TFunctionRef<float(float, float)> GroundAt)
{
	if (!RootMesh) { return; }
	RootMesh->ClearAllMeshSections();
	TSharedPtr<FJsonObject> Root;
	TArray<FString> Errors;
	const TArray<TSharedPtr<FJsonValue>>* Roots = nullptr;
	if (!XWData::LoadJson(TEXT("ReasonRoots.json"), Root, Errors) || !Root.IsValid() || !Root->TryGetArrayField(TEXT("roots"), Roots) || !Roots)
	{
		UE_LOG(LogXW, Warning, TEXT("[XW.Reason] ReasonRoots.json not loaded (%s); the tree has no roots."), Errors.Num() ? *Errors[0] : TEXT("?"));
		return;
	}

	TArray<FVector> Verts, Normals;
	TArray<int32> Tris;
	TArray<FVector2D> UV0, UV1, Empty;
	TArray<FLinearColor> Colors;
	TArray<FProcMeshTangent> Tangents;
	for (const TSharedPtr<FJsonValue>& RootValue : *Roots)
	{
		const TSharedPtr<FJsonObject> R = RootValue->AsObject();
		const TArray<TSharedPtr<FJsonValue>>* Points = nullptr;
		if (!R.IsValid() || !R->TryGetArrayField(TEXT("points"), Points) || !Points || Points->Num() < 2) { continue; }
		const float Seed = R->GetNumberField(TEXT("seed"));

		// 中线：XY 按粗细倍数放开，Z = 根盖住的那一圈里最高的地块顶面 + 离地高度（样张：根部抬 5 米、其余 −0.1 米），再沿根抹平两遍
		TArray<FVector> P;
		TArray<float> Rad;
		for (const TSharedPtr<FJsonValue>& V : *Points)
		{
			const TArray<TSharedPtr<FJsonValue>>& A = V->AsArray();
			if (A.Num() < 4) { continue; }
			const float X = Center.X + A[0]->AsNumber() * TreeThickness;
			const float Y = Center.Y + A[1]->AsNumber() * TreeThickness;
			const float Radius = A[3]->AsNumber() * TreeThickness;
			float G = GroundAt(X, Y);
			for (int32 K = 0; K < 6; ++K)
			{
				const float Ang = K * PI / 3.0f;
				G = FMath::Max(G, GroundAt(X + Radius * FMath::Cos(Ang), Y + Radius * FMath::Sin(Ang)));
			}
			P.Add(FVector(X, Y, G + A[2]->AsNumber()) - TreeBase);
			Rad.Add(Radius);
		}
		for (int32 Pass = 0; Pass < 2; ++Pass)
		{
			TArray<FVector> S = P;
			for (int32 K = 1; K + 1 < P.Num(); ++K) { S[K].Z = (P[K - 1].Z + 2.0f * P[K].Z + P[K + 1].Z) * 0.25f; }
			P = MoveTemp(S);
		}

		// 渐细的管子（同样张 Tubes.add：平行移动的标架）；UV0 = 沿根长度（米）· 绕根角度，UV1.x = 种子
		const int32 N = P.Num();
		const int32 Base = Verts.Num();
		FVector Nrm = FVector(1.0f, 0.0f, 0.0f);
		float Along = 0.0f;
		for (int32 K = 0; K < N; ++K)
		{
			const FVector T = (P[FMath::Min(K + 1, N - 1)] - P[FMath::Max(K - 1, 0)]).GetSafeNormal();
			if (K == 0 && FMath::Abs(T.X) > 0.9f) { Nrm = FVector(0.0f, 1.0f, 0.0f); }
			if (K > 0) { Along += FVector::Dist(P[K], P[K - 1]) / 100.0f; }
			Nrm = (Nrm - T * FVector::DotProduct(Nrm, T)).GetSafeNormal();
			const FVector B = FVector::CrossProduct(T, Nrm);
			for (int32 J = 0; J <= RootRadial; ++J)
			{
				const float Ang = 2.0f * PI * J / RootRadial;
				const FVector D = Nrm * FMath::Cos(Ang) + B * FMath::Sin(Ang);
				Verts.Add(P[K] + D * Rad[K]);
				Normals.Add(D);
				UV0.Add(FVector2D(Along, (float)J / RootRadial));
				UV1.Add(FVector2D(Seed, 0.0f));
			}
		}
		// 绕序：UE 正面是「(v1 − v0) × (v2 − v0) 背着法线」（同地块顶面），这样排出来朝外
		for (int32 K = 0; K + 1 < N; ++K)
		{
			for (int32 J = 0; J < RootRadial; ++J)
			{
				const int32 A = Base + K * (RootRadial + 1) + J;
				const int32 Bv = A + RootRadial + 1;
				Tris.Append({ A, Bv, A + 1, Bv, Bv + 1, A + 1 });
			}
		}
	}
	RootMesh->CreateMeshSection_LinearColor(0, Verts, Tris, Normals, UV0, UV1, Empty, Empty, Colors, Tangents, false);
	if (TreeMID) { RootMesh->SetMaterial(0, TreeMID); }
}

void UXWReasonTreeComponent::RefreshState(const FXWWorld& World)
{
	if (!bBuilt) { return; }
	BarrierStrength = XWOuterGods::IsBarrierUp(World) ? 1.0f : 0.0f;

	// 犹格离失智线多远：(理性池余额 − 理智线) ÷ (总量 − 理智线)，满池 1、到线 0（2026-11-07 起，原读清醒度）；屏障外的外神一位一颗星
	static const FName YogPathway(TEXT("Path.Yog"));
	TArray<FName> Stars;
	World.GetGods().ForEachGod([this, &Stars](FGodHandle, const FGod& God)
	{
		if (God.Pathway == YogPathway)
		{
			const FReasonPoolParams& RP = XWParams::Get<FReasonPoolParams>();
			Sanity = FMath::Clamp((God.Reason - RP.SanityLine) / FMath::Max(1.0f, RP.Total - RP.SanityLine), 0.0f, 1.0f);
		}
		else if (God.Presence == EGodPresence::Star) { Stars.Add(God.Pathway); }
	});
	if (StarLayer)
	{
		StarLayer->ClearInstances();
		Stars.Sort(FNameLexicalLess());
		for (int32 I = 0; I < Stars.Num(); ++I)
		{
			const uint32 H = FCrc::StrCrc32(*Stars[I].ToString());
			const float Az = FMath::DegreesToRadians((H % 3600u) / 10.0f);
			const float El = FMath::DegreesToRadians(20.0f + ((H / 3600u) % 500u) / 10.0f);
			const FVector Dir(FMath::Cos(El) * FMath::Cos(Az), FMath::Cos(El) * FMath::Sin(Az), FMath::Sin(El));
			// 面片法线是 X 轴：转到朝向天穹中心
			const int32 Id = StarLayer->AddInstance(FTransform(FRotationMatrix::MakeFromX(-Dir).Rotator(), Dir * StarDistance, FVector(StarScale)));
			StarLayer->SetCustomDataValue(Id, 0, (float)(I % 2));
			StarLayer->SetCustomDataValue(Id, 1, I * 1.7f, true);
		}
	}
	ApplyParams();
}

void UXWReasonTreeComponent::SetOverride(FName Param, float Value)
{
	if (Param == TEXT("Cover")) { CoverOverride = Value; }
	else if (Param == TEXT("Strength")) { StrengthOverride = Value; }
	else if (Param == TEXT("Sanity")) { SanityOverride = Value; }
	ApplyParams();
}

void UXWReasonTreeComponent::SetShown(bool bShow)
{
	bShowReasonTree = bShow;
	SetVisibility(bShow && bBuilt, /*bPropagateToChildren*/ true);
	for (USceneComponent* Child : GetAttachChildren())
	{
		if (Child) { Child->SetVisibility(bShow && bBuilt, true); }
	}
}

void UXWReasonTreeComponent::ApplyParams()
{
	const float Cover = CoverOverride >= 0.0f ? CoverOverride : BarrierCover;
	const float Strength = StrengthOverride >= 0.0f ? StrengthOverride : BarrierStrength;
	const float Sane = SanityOverride >= 0.0f ? SanityOverride : Sanity;
	auto Set = [](UMaterialInstanceDynamic* M, const TCHAR* Name, float V) { if (M) { M->SetScalarParameterValue(Name, V); } };
	Set(TreeMID, TEXT("Glow"), TreeGlow);
	Set(TreeMID, TEXT("Sanity"), Sane);
	Set(TreeMID, TEXT("Day"), Day);
	Set(TreeMID, TEXT("TreeOpacity"), TreeOpacity);
	Set(LeafMID, TEXT("Glow"), LeafGlow);
	Set(LeafMID, TEXT("TreeOpacity"), TreeOpacity);
	Set(FallMID, TEXT("Glow"), LeafGlow);
	Set(RayMID, TEXT("Glow"), RayGlow);
	Set(RayMID, TEXT("RayAmount"), RayAmount);
	Set(MistMID, TEXT("Glow"), RayGlow);
	Set(MistMID, TEXT("MistAmount"), MistAmount);
	Set(SkyMID, TEXT("Glow"), BarrierGlow);
	Set(SkyMID, TEXT("BarrierCover"), Cover);
	Set(SkyMID, TEXT("BarrierStrength"), Strength);
	Set(SkyMID, TEXT("Sanity"), Sane);
	Set(SkyMID, TEXT("Day"), Day);
	Set(StarMID, TEXT("Glow"), StarGlow);
	Set(StarMID, TEXT("Day"), Day);
}

void UXWReasonTreeComponent::TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction)
{
	Super::TickComponent(DeltaTime, TickType, ThisTickFunction);
	UWorld* World = GetWorld();
	APlayerController* PC = World ? World->GetFirstPlayerController() : nullptr;
	if (!bBuilt || !PC || !PC->PlayerCameraManager) { return; }

	const FVector Cam = PC->PlayerCameraManager->GetCameraLocation();
	const float Pitch = FRotator::NormalizeAxis(PC->PlayerCameraManager->GetCameraRotation().Pitch);
	const FVector Focus = PC->GetPawn() ? PC->GetPawn()->GetActorLocation() : Cam;

	// 树挡着镜头对着的地方（俯视时，镜头到焦点那条线的水平投影穿过树干）→ 淡到 1 成
	const FVector Axis = GetComponentLocation();
	const float Dist = FMath::PointDistToSegment(FVector(Axis.X, Axis.Y, 0.0f), FVector(Cam.X, Cam.Y, 0.0f), FVector(Focus.X, Focus.Y, 0.0f));
	const bool bOccluding = Pitch < OccludePitch && Dist < TrunkRadius * TreeThickness + OccludeMargin;
	const float K = 1.0f - FMath::Exp(-DeltaTime * 3.2f);
	const float NewOpacity = TreeOpacity + ((bOccluding ? 0.1f : 1.0f) - TreeOpacity) * K;
	const float NewRay = FMath::SmoothStep(-33.0f, -9.4f, Pitch);
	const float NewMist = FMath::SmoothStep(-25.6f, -8.0f, Pitch);
	if (FMath::Abs(NewOpacity - TreeOpacity) > 1e-3f || FMath::Abs(NewRay - RayAmount) > 1e-3f || FMath::Abs(NewMist - MistAmount) > 1e-3f)
	{
		TreeOpacity = NewOpacity;
		RayAmount = NewRay;
		MistAmount = NewMist;
		if (TreeMID) { TreeMID->SetScalarParameterValue(TEXT("TreeOpacity"), TreeOpacity); }
		if (LeafMID) { LeafMID->SetScalarParameterValue(TEXT("TreeOpacity"), TreeOpacity); }
		if (RayMID) { RayMID->SetScalarParameterValue(TEXT("RayAmount"), RayAmount); }
		if (MistMID) { MistMID->SetScalarParameterValue(TEXT("MistAmount"), MistAmount); }
	}
}
