// Copyright Epic Games, Inc. All Rights Reserved.

// 开局向导的网页话题 `wizard`（第一版落地 L9a-15 O1），说明见头文件。生成与 3D 预览的时机照 Slate 向导（SXWMapGenPage、SXWNewGameWizard）

#include "UI/XWWebWizard.h"

#include "Async/Async.h"
#include "Core/XWText.h"
#include "Game/XWSessionSubsystem.h"
#include "HAL/IConsoleManager.h"
#include "HAL/PlatformTime.h"
#include "ImageUtils.h"
#include "Look/XWLookSubsystem.h"
#include "MapGen/MapGenContext.h"
#include "MapGen/MapGenParamTable.h"
#include "MapGen/MapGenerator.h"
#include "MapGen/WorldMapBuilder.h"
#include "Misc/Base64.h"
#include "Render/XWRenderParamTable.h"

namespace XWWebWizardImpl
{
	constexpr double WizardRegenDelay = 0.25;    // 同 Slate 第一页：参数停 0.25 秒才发起生成
	constexpr double WizardPreviewDelay = 0.4;   // 同 Slate 向导：美术参数停 0.4 秒才重建 3D 预览

	TAutoConsoleVariable<int32> CVarWizardAllParams(TEXT("xw.WizardAllParams"), 0,
		TEXT("New game wizard (web, L9a-15): 1 = also list the hidden parameters (developer tuning, obsolete ones)"));

	/** 放在最上面的常用几项（用户定 2 甲）；其余在「细调」 */
	const TCHAR* const CommonKeys[] = { TEXT("Seed"), TEXT("HexWidth"), TEXT("HexHeight"), TEXT("LandRatio"), TEXT("MountainRatio"), TEXT("HillRatio"),
		TEXT("RiverPercentile"), TEXT("BonusDensity"), TEXT("LuxuryDensity"), TEXT("VesselDensity") };

	/** 过期：生成器已经不读（PolarCap、CoastDist）、只有批量统计读（LandmarkCount、LandmarkPerCont）、放出来的起始点真开局不用（StartDist 与细调组 StartFine） */
	const TCHAR* const ObsoleteMapKeys[] = { TEXT("PolarCap"), TEXT("CoastDist"), TEXT("LandmarkCount"), TEXT("LandmarkPerCont"), TEXT("StartDist") };
	/** 开发调的：生成精度（只影响速度与细节）——其余开发参数是默认折叠的那几组（板块、噪声、风、雨、群系、海岸、神迹、起始点的细调） */
	const TCHAR* const DevMapKeys[] = { TEXT("Resolution") };
	/** 美术：过期（FoliageMin 渲染器不读）、开发调的（世界环绕的副本、海床深度、水面高度——水体预设会覆盖后两项） */
	const TCHAR* const HiddenRenderKeys[] = { TEXT("FoliageMin"), TEXT("WrapCopies"), TEXT("SeaBedDepth"), TEXT("WaterSurface") };

	bool InList(FName Key, TConstArrayView<const TCHAR*> List)
	{
		for (const TCHAR* K : List) { if (Key == FName(K)) { return true; } }
		return false;
	}

	TSharedRef<FJsonObject> MapEntryJson(const FMapGenParamEntry& E, const FMapGenParams& P, bool bHidden)
	{
		const TSharedRef<FJsonObject> O = MakeShared<FJsonObject>();
		O->SetStringField(TEXT("key"), E.Key.ToString());
		O->SetStringField(TEXT("label"), E.Label.ToString());
		O->SetNumberField(TEXT("value"), E.Get(P));
		O->SetNumberField(TEXT("min"), E.Min);
		O->SetNumberField(TEXT("max"), E.Max);
		O->SetBoolField(TEXT("int"), E.bIsInteger);
		if (bHidden) { O->SetBoolField(TEXT("hidden"), true); }
		return O;
	}
}

bool FXWWebWizard::IsHiddenMapParam(FName Key, bool bGroupExpandedByDefault)
{
	using namespace XWWebWizardImpl;
	return !bGroupExpandedByDefault || InList(Key, ObsoleteMapKeys) || InList(Key, DevMapKeys);
}

bool FXWWebWizard::IsHiddenRenderParam(FName Key)
{
	return XWWebWizardImpl::InList(Key, XWWebWizardImpl::HiddenRenderKeys);
}

TSharedPtr<FJsonObject> FXWWebWizard::BuildTopic() const
{
	using namespace XWWebWizardImpl;
	const TSharedRef<FJsonObject> O = MakeShared<FJsonObject>();
	O->SetBoolField(TEXT("valid"), Config != nullptr);
	if (!Config) { return O; }
	const bool bAll = CVarWizardAllParams.GetValueOnGameThread() != 0;
	O->SetNumberField(TEXT("page"), Page);
	O->SetBoolField(TEXT("allParams"), bAll);
	// 地图参数：常用的按 CommonKeys 的顺序在上，其余按组
	TArray<TSharedPtr<FJsonValue>> Common, Groups;
	TMap<FName, TSharedPtr<FJsonObject>> CommonByKey;
	for (const FMapGenParamGroup& G : XWMapGenParams::GetGroups())
	{
		TArray<TSharedPtr<FJsonValue>> Entries;
		for (const FMapGenParamEntry& E : G.Entries)
		{
			if (InList(E.Key, CommonKeys)) { CommonByKey.Add(E.Key, MapEntryJson(E, Config->MapGen, false)); continue; }
			const bool bHidden = IsHiddenMapParam(E.Key, G.bExpandedByDefault);
			if (bHidden && !bAll) { continue; }
			Entries.Add(MakeShared<FJsonValueObject>(MapEntryJson(E, Config->MapGen, bHidden)));
		}
		if (Entries.Num() == 0) { continue; }
		const TSharedRef<FJsonObject> GO = MakeShared<FJsonObject>();
		GO->SetStringField(TEXT("title"), G.Title.ToString());
		GO->SetArrayField(TEXT("entries"), Entries);
		Groups.Add(MakeShared<FJsonValueObject>(GO));
	}
	for (const TCHAR* K : CommonKeys) { if (const TSharedPtr<FJsonObject>* E = CommonByKey.Find(FName(K))) { Common.Add(MakeShared<FJsonValueObject>(*E)); } }
	O->SetArrayField(TEXT("common"), Common);
	O->SetArrayField(TEXT("groups"), Groups);
	// 预览与能不能开局
	O->SetStringField(TEXT("view"), XWMapGenDebug::GetViewDisplayName(View).ToString());
	O->SetStringField(TEXT("preview"), PreviewPng);
	O->SetBoolField(TEXT("generating"), bGenerating || Revision != LaunchedRevision);
	O->SetStringField(TEXT("stats"), bHasResult ? Latest.Stats : FString());
	O->SetBoolField(TEXT("canStart"), IsValidForStart());
	O->SetStringField(TEXT("why"), BlockReason());
	// 美术页
	TArray<TSharedPtr<FJsonValue>> Looks;
	for (const FXWLookInfo& L : XWLooks::GetAll())
	{
		const TSharedRef<FJsonObject> E = MakeShared<FJsonObject>();
		E->SetNumberField(TEXT("v"), (int32)L.Look);
		E->SetStringField(TEXT("label"), L.DisplayName.ToString());
		E->SetBoolField(TEXT("cur"), L.Look == Config->Look);
		Looks.Add(MakeShared<FJsonValueObject>(E));
	}
	O->SetArrayField(TEXT("looks"), Looks);
	TArray<TSharedPtr<FJsonValue>> Render;
	for (const FXWRenderParamGroup& G : XWRenderParams::GetGroups())
	{
		TArray<TSharedPtr<FJsonValue>> Entries;
		for (const FXWRenderParamEntry& E : G.Entries)
		{
			const bool bHidden = IsHiddenRenderParam(E.Key);
			if (bHidden && !bAll) { continue; }
			const TSharedRef<FJsonObject> EO = MakeShared<FJsonObject>();
			EO->SetStringField(TEXT("key"), E.Key.ToString());
			EO->SetStringField(TEXT("label"), E.Label.ToString());
			EO->SetStringField(TEXT("kind"), E.Kind == EXWRenderParamKind::Bool ? TEXT("bool") : E.Kind == EXWRenderParamKind::Enum ? TEXT("enum") : E.Kind == EXWRenderParamKind::Int ? TEXT("int") : TEXT("float"));
			EO->SetNumberField(TEXT("value"), E.Get(Config->Render));
			EO->SetNumberField(TEXT("min"), E.Min);
			EO->SetNumberField(TEXT("max"), E.Max);
			TArray<TSharedPtr<FJsonValue>> Opts;
			for (const FText& T : E.Options) { Opts.Add(MakeShared<FJsonValueString>(T.ToString())); }
			EO->SetArrayField(TEXT("options"), Opts);
			if (bHidden) { EO->SetBoolField(TEXT("hidden"), true); }
			Entries.Add(MakeShared<FJsonValueObject>(EO));
		}
		if (Entries.Num() == 0) { continue; }
		const TSharedRef<FJsonObject> GO = MakeShared<FJsonObject>();
		GO->SetStringField(TEXT("title"), G.Title.ToString());
		GO->SetArrayField(TEXT("entries"), Entries);
		Render.Add(MakeShared<FJsonValueObject>(GO));
	}
	O->SetArrayField(TEXT("render"), Render);
	O->SetStringField(TEXT("previewStatus"), bRebuildPending ? XWText::Str(TEXT("NewGameWizard.Rebuilding"))
		: !IsValidForStart() ? BlockReason() : XWText::Str(TEXT("NewGameWizard.PreviewHint")));
	return O;
}

bool FXWWebWizard::HandleAction(const FString& Name, const FString& Arg)
{
	if (!Name.StartsWith(TEXT("wizard.")) || !Config) { return false; }
	const FString Op = Name.Mid(7);
	FString A, B;
	if (Op == TEXT("set") && Arg.Split(TEXT(" "), &A, &B))   // 「键 值」：地图参数，夹进参数表的范围
	{
		for (const FMapGenParamGroup& G : XWMapGenParams::GetGroups())
		{
			for (const FMapGenParamEntry& E : G.Entries)
			{
				if (E.Key != FName(*A)) { continue; }
				float V = FMath::Clamp(FCString::Atof(*B), E.Min, E.Max);
				if (E.bIsInteger) { V = (float)FMath::RoundToInt(V); }
				if (!FMath::IsNearlyEqual(E.Get(Config->MapGen), V)) { E.Set(Config->MapGen, V); MarkDirty(); }
			}
		}
	}
	else if (Op == TEXT("rset") && Arg.Split(TEXT(" "), &A, &B))   // 美术参数
	{
		for (const FXWRenderParamGroup& G : XWRenderParams::GetGroups())
		{
			for (const FXWRenderParamEntry& E : G.Entries)
			{
				if (E.Key != FName(*A)) { continue; }
				float V = FMath::Clamp(FCString::Atof(*B), E.Min, E.Max);
				if (E.Kind != EXWRenderParamKind::Float) { V = (float)FMath::RoundToInt(V); }
				if (!FMath::IsNearlyEqual(E.Get(Config->Render), V)) { E.Set(Config->Render, V); ++RenderRevision; LastRenderChange = FPlatformTime::Seconds(); }
			}
		}
	}
	else if (Op == TEXT("seed")) { Config->MapGen.Seed = FMath::RandRange(0, 100000); MarkDirty(); }   // 换个种子（同 Slate 第一页）
	else if (Op == TEXT("regen")) { MarkDirty(); }
	else if (Op == TEXT("view"))
	{
		const int32 Count = (int32)XWMapGenDebug::EMapGenDebugView::Num;
		View = (XWMapGenDebug::EMapGenDebugView)(((int32)View + FCString::Atoi(*Arg) + Count) % Count);
		RefreshPreview();
	}
	else if (Op == TEXT("page"))
	{
		Page = FMath::Clamp(FCString::Atoi(*Arg), PageMap, PageLook);
		if (Page == PageLook) { LastRenderChange = 0.0; }   // 进美术页：该重建就立刻重建
		if (Host.PageChanged) { Host.PageChanged(Page); }
	}
	else if (Op == TEXT("look"))
	{
		const int32 L = FCString::Atoi(*Arg);
		if (L >= 0 && L < (int32)EXWLook::Num) { Config->Look = (EXWLook)L; if (Host.SelectLook) { Host.SelectLook(L); } }
	}
	else if (Op == TEXT("rdefaults"))   // 美术页「恢复默认」（同 Slate 美术页：连光照与天空一起）
	{
		Config->Render = FXWRenderSettings();
		Config->Look = XWLooks::Default;
		if (Host.SelectLook) { Host.SelectLook((int32)Config->Look); }
		++RenderRevision;
		LastRenderChange = FPlatformTime::Seconds();
	}
	else if (Op == TEXT("start")) { if (IsValidForStart() && Host.Start) { Host.Start(Latest.Context); } }
	else if (Op == TEXT("back")) { if (Host.Back) { Host.Back(); } }
	else { return false; }
	return true;
}

void FXWWebWizard::MarkDirty()
{
	++Revision;
	LastChange = FPlatformTime::Seconds();
}

void FXWWebWizard::Tick()
{
	using namespace XWWebWizardImpl;
	if (!Config) { return; }
	// 第一次进来先生成一张；参数停 0.25 秒、上一轮回来了才发起
	if (!bHasResult && LaunchedRevision < 0) { Launch(); }
	else if (!bGenerating && Revision != LaunchedRevision && FPlatformTime::Seconds() - LastChange >= WizardRegenDelay) { Launch(); }

	// 美术页：地图好了、参数停 0.4 秒后重建 3D 预览；先让「重建中……」推出去一轮，下一轮再真正重建（重建是同步的，会卡住这一帧）
	if (Page != PageLook || !IsValidForStart()) { bRebuildPending = false; return; }
	if (Latest.Revision == BuiltMapRevision && RenderRevision == BuiltRenderRevision) { return; }
	if (FPlatformTime::Seconds() - LastRenderChange < WizardPreviewDelay) { return; }
	if (!bRebuildPending) { bRebuildPending = true; LastRenderChange = FPlatformTime::Seconds() - WizardPreviewDelay + 0.15; return; }
	bRebuildPending = false;
	BuiltMapRevision = Latest.Revision;
	BuiltRenderRevision = RenderRevision;
	if (Host.RebuildPreview) { Host.RebuildPreview(Latest.Context, Config->Render); }
}

void FXWWebWizard::Launch()
{
	bGenerating = true;
	LaunchedRevision = Revision;
	const FMapGenParams Snapshot = Config->MapGen;
	const int32 ThisRevision = Revision;
	TWeakPtr<FXWWebWizard> WeakSelf = AsShared();
	Async(EAsyncExecution::ThreadPool, [Snapshot, ThisRevision, WeakSelf]()
	{
		// 生成器与建图器都是纯 XWCore、无可变静态量，可以放后台线程
		FResult Result;
		Result.Revision = ThisRevision;
		Result.Context = MakeShared<FMapGenContext>();
		const double Start = FPlatformTime::Seconds();
		const FMapGenerator Generator;
		Generator.Generate(Snapshot, *Result.Context);
		const double Ms = (FPlatformTime::Seconds() - Start) * 1000.0;
		FWorldGenResult World;
		XWWorldMapBuilder::Build(*Result.Context, World);
		const FWorldGenValidation Check = World.ValidateForNewGame();   // 真开局的约束：地图成形 + 有地方让亚当降生，不查起始点
		Result.bValid = Check.bOk;
		Result.Reason = Check.Reason;
		Result.Stats = XWMapGenParams::BuildStatsSummary(*Result.Context, Ms);
		AsyncTask(ENamedThreads::GameThread, [WeakSelf, Result]() { if (TSharedPtr<FXWWebWizard> Self = WeakSelf.Pin()) { Self->OnFinished(Result); } });
	});
}

void FXWWebWizard::OnFinished(const FResult& Result)
{
	bGenerating = false;
	if (Result.Revision != Revision) { return; }   // 过期结果丢掉：生成期间参数又改过，Tick 会再发起一轮
	Latest = Result;
	bHasResult = true;
	RefreshPreview();
}

void FXWWebWizard::RefreshPreview()
{
	if (!bHasResult || !Latest.Context.IsValid()) { return; }
	TArray<XWMapGenDebug::FDebugColor> Pixels;
	int32 Width = 0, Height = 0;
	if (!XWMapGenDebug::BuildViewPixels(*Latest.Context, View, Pixels, Width, Height) || Width <= 0 || Height <= 0) { PreviewPng.Reset(); return; }
	TArray<FColor> Colors;
	Colors.SetNumUninitialized(Width * Height);
	for (int32 I = 0; I < Width * Height; ++I) { Colors[I] = FColor(Pixels[I].R, Pixels[I].G, Pixels[I].B, 255); }
	TArray64<uint8> Png;
	FImageUtils::PNGCompressImageArray(Width, Height, TArrayView64<const FColor>(Colors.GetData(), Colors.Num()), Png);
	PreviewPng = TEXT("data:image/png;base64,") + FBase64::Encode(Png.GetData(), (uint32)Png.Num());
}

bool FXWWebWizard::IsValidForStart() const
{
	return bHasResult && !bGenerating && Revision == Latest.Revision && Latest.bValid;
}

FString FXWWebWizard::BlockReason() const
{
	if (!bHasResult || bGenerating || Revision != Latest.Revision) { return XWText::Str(TEXT("MapGenPage.BlockGenerating")); }
	if (!Latest.bValid) { return FText::FormatNamed(XWText::Get(TEXT("MapGenPage.BlockInvalid")), TEXT("Reason"), FText::FromString(Latest.Reason)).ToString(); }
	return FString();
}
