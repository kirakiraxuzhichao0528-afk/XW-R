// Copyright Epic Games, Inc. All Rights Reserved.

#include "Render/XWModelFX.h"

#include "Core/XWData.h"
#include "Dom/JsonObject.h"
#include "Game/XWGameLog.h"

namespace
{
	TMap<FName, FXWModelFX>& ModelFXStorage() { static TMap<FName, FXWModelFX> Map; return Map; }

	FLinearColor ParseColor(const TSharedPtr<FJsonObject>& O, const TCHAR* Key, const FLinearColor& Default)
	{
		FString Hex;
		if (!O->TryGetStringField(Key, Hex) || Hex.IsEmpty()) { return Default; }
		return FLinearColor::FromSRGBColor(FColor::FromHex(Hex));
	}

	FVector ParsePos(const TSharedPtr<FJsonObject>& O, const FVector& Default)
	{
		const TArray<TSharedPtr<FJsonValue>>* Arr = nullptr;
		if (!O->TryGetArrayField(TEXT("pos"), Arr) || !Arr || Arr->Num() < 3) { return Default; }
		return FVector((*Arr)[0]->AsNumber(), (*Arr)[1]->AsNumber(), (*Arr)[2]->AsNumber());
	}

	float Num(const TSharedPtr<FJsonObject>& O, const TCHAR* Key, float Default)
	{
		double V = 0.0;
		return O->TryGetNumberField(Key, V) ? static_cast<float>(V) : Default;
	}

	int32 ParticleKind(const FString& K)
	{
		static const TCHAR* Kinds[] = { TEXT("spores"), TEXT("fireflies"), TEXT("embers"), TEXT("ash"), TEXT("snow"), TEXT("bubbles"), TEXT("leaves"), TEXT("motes"), TEXT("smoke"), TEXT("steam"), TEXT("drips") };
		for (int32 I = 0; I < UE_ARRAY_COUNT(Kinds); ++I) { if (K == Kinds[I]) { return I; } }
		return 0;
	}

	int32 SurfaceShader(const FString& S)
	{
		static const TCHAR* Shaders[] = { TEXT("eye"), TEXT("lava"), TEXT("water"), TEXT("ichor"), TEXT("vortex"), TEXT("veil"), TEXT("runes") };
		for (int32 I = 0; I < UE_ARRAY_COUNT(Shaders); ++I) { if (S == Shaders[I]) { return I; } }
		return 2;
	}

	FXWModelFXItem MakeParticles(int32 Kind, int32 Count, float Radius, float Height, const TCHAR* C1, const TCHAR* C2, float Size, float Speed, bool bBurstOnly)
	{
		FXWModelFXItem P;
		P.Type = EXWModelFXType::Particles;
		P.Kind = Kind;
		P.Count = Count;
		P.Radius = Radius;
		P.Height = Height;
		P.Color = FLinearColor::FromSRGBColor(FColor::FromHex(C1));
		P.Color2 = FLinearColor::FromSRGBColor(FColor::FromHex(C2 ? C2 : C1));
		P.Size = Size;
		P.Speed = Speed;
		P.bBurstOnly = bBurstOnly;
		return P;
	}

	/** 发射点 → 粒子（同 fx.mjs createFX 的发射点表） */
	bool EmitterParticles(const FString& Kind, FXWModelFXItem& Out)
	{
		if (Kind == TEXT("smoke"))   { Out = MakeParticles(8, 14, 1.5f, 60.0f, TEXT("9a8f9a"), TEXT("5a5060"), 9.0f, 0.6f, false); return true; }
		if (Kind == TEXT("fire"))    { Out = MakeParticles(2, 16, 2.0f, 30.0f, TEXT("ffb347"), TEXT("ff3a2a"), 3.0f, 1.2f, false); return true; }
		if (Kind == TEXT("spark"))   { Out = MakeParticles(2, 10, 3.0f, 20.0f, TEXT("ffe08a"), TEXT("ff7a1e"), 2.5f, 1.5f, false); return true; }
		if (Kind == TEXT("steam"))   { Out = MakeParticles(9, 18, 4.0f, 50.0f, TEXT("e8eef2"), TEXT("9aa8b4"), 10.0f, 0.5f, false); return true; }
		if (Kind == TEXT("bubbles")) { Out = MakeParticles(5, 16, 8.0f, 14.0f, TEXT("bff3e7"), nullptr, 3.0f, 1.0f, false); return true; }
		if (Kind == TEXT("spores"))  { Out = MakeParticles(0, 40, 30.0f, 120.0f, TEXT("4dffd2"), TEXT("a070ff"), 4.0f, 1.0f, false); return true; }
		if (Kind == TEXT("motes"))   { Out = MakeParticles(7, 20, 20.0f, 30.0f, TEXT("ffd9a0"), nullptr, 2.5f, 1.0f, false); return true; }
		if (Kind == TEXT("leaves"))  { Out = MakeParticles(6, 14, 18.0f, 40.0f, TEXT("c0263a"), TEXT("7a1a2a"), 4.0f, 0.7f, true); return true; }
		if (Kind == TEXT("bell"))    { Out = MakeParticles(1, 24, 10.0f, 6.0f, TEXT("ffd76a"), nullptr, 3.5f, 3.0f, true); return true; }
		return false;
	}

	/** fx 里的一项（灯、粒子、雾、着色面）；不认识的类型返回 false */
	bool ParseFXItem(const TSharedPtr<FJsonObject>& O, const FString& ModelKey, FXWModelFXItem& I)
	{
		FString Type;
		O->TryGetStringField(TEXT("type"), Type);
		if (Type == TEXT("light"))
		{
			I.Type = EXWModelFXType::Light;
			I.Pos = ParsePos(O, FVector(0.0, 40.0, 0.0));
			I.Color = ParseColor(O, TEXT("color"), FLinearColor::FromSRGBColor(FColor::FromHex(TEXT("ffcc88"))));
			I.Intensity = Num(O, TEXT("intensity"), 2.0f);
			I.Radius = Num(O, TEXT("radius"), 300.0f);
			I.Pulse = Num(O, TEXT("pulse"), 0.0f);
		}
		else if (Type == TEXT("particles"))
		{
			FString Kind;
			O->TryGetStringField(TEXT("kind"), Kind);
			I.Type = EXWModelFXType::Particles;
			I.Kind = ParticleKind(Kind);
			I.Pos = ParsePos(O, FVector::ZeroVector);
			I.Count = static_cast<int32>(Num(O, TEXT("count"), 60.0f));
			I.Radius = Num(O, TEXT("radius"), 40.0f);
			I.Height = Num(O, TEXT("height"), 120.0f);
			I.Color = ParseColor(O, TEXT("color"), FLinearColor::FromSRGBColor(FColor::FromHex(TEXT("7ff5d8"))));
			I.Color2 = ParseColor(O, TEXT("color2"), I.Color);
			I.Size = Num(O, TEXT("size"), 4.0f);
			I.Speed = Num(O, TEXT("speed"), 1.0f);
			bool bBurst = false;
			O->TryGetBoolField(TEXT("burstOnly"), bBurst);
			I.bBurstOnly = bBurst;
		}
		else if (Type == TEXT("mist"))
		{
			I.Type = EXWModelFXType::Mist;
			I.Pos = ParsePos(O, FVector(0.0, 4.0, 0.0));
			I.Inner = Num(O, TEXT("inner"), 20.0f);
			I.Outer = Num(O, TEXT("outer"), 110.0f);
			I.Color = ParseColor(O, TEXT("color"), FLinearColor::FromSRGBColor(FColor::FromHex(TEXT("c0f2ea"))));
			I.Opacity = Num(O, TEXT("opacity"), 0.35f);
		}
		else if (Type == TEXT("surface"))
		{
			FString Shader;
			O->TryGetStringField(TEXT("shader"), Shader);
			I.Type = EXWModelFXType::Surface;
			I.Shader = SurfaceShader(Shader);
			I.Pos = ParsePos(O, FVector(0.0, 0.5, 0.0));
			I.Radius = Num(O, TEXT("radius"), 50.0f);
			// 颜色 A / B：岩浆 hot / cool，水池 shallow / deep，符文 hot，半透明水面 shallow（同 fx.mjs 的默认值）
			const bool bHot = I.Shader == 1 || I.Shader == 6;
			I.Color = bHot ? ParseColor(O, TEXT("hot"), FLinearColor::FromSRGBColor(FColor::FromHex(TEXT("ff7a1e"))))
				: ParseColor(O, TEXT("shallow"), FLinearColor::FromSRGBColor(FColor::FromHex(TEXT("2fb7a4"))));
			I.Color2 = bHot ? ParseColor(O, TEXT("cool"), FLinearColor::FromSRGBColor(FColor::FromHex(TEXT("1a0c10"))))
				: ParseColor(O, TEXT("deep"), FLinearColor::FromSRGBColor(FColor::FromHex(TEXT("0d3b52"))));
		}
		else
		{
			ensureMsgf(false, TEXT("[XW.Render] ModelFX.json: model %s has unknown fx type '%s'"), *ModelKey, *Type);
			return false;
		}
		return true;
	}

	/** 发射点 → 粒子，追加进 OutItems */
	void ParseEmitters(const TArray<TSharedPtr<FJsonValue>>& Emitters, const FString& ModelKey, TArray<FXWModelFXItem>& OutItems)
	{
		// 冒烟点一个模型最多留 2 个（区域底座一圈街屋各有烟囱，48 处会把整格盖住）：多于 2 个的留第 0 个和正中那个
		int32 SmokeTotal = 0;
		for (const TSharedPtr<FJsonValue>& V : Emitters)
		{
			FString Kind;
			if (V->AsObject().IsValid() && V->AsObject()->TryGetStringField(TEXT("kind"), Kind) && Kind == TEXT("smoke")) { ++SmokeTotal; }
		}
		int32 SmokeIndex = 0;
		for (const TSharedPtr<FJsonValue>& V : Emitters)
		{
			const TSharedPtr<FJsonObject> O = V->AsObject();
			FString Kind;
			if (!O.IsValid() || !O->TryGetStringField(TEXT("kind"), Kind)) { continue; }
			if (Kind == TEXT("smoke"))
			{
				const int32 Index = SmokeIndex++;
				if (SmokeTotal > 2 && Index != 0 && Index != SmokeTotal / 2) { continue; }
			}
			FXWModelFXItem P;
			const bool bKnownKind = EmitterParticles(Kind, P);
			if (!ensureMsgf(bKnownKind, TEXT("[XW.Render] ModelFX.json: model %s has unknown emitter kind '%s'"), *ModelKey, *Kind)) { continue; }
			P.Pos = ParsePos(O, FVector::ZeroVector);
			OutItems.Add(P);
		}
	}

	void Load()
	{
		TSharedPtr<FJsonObject> Root;
		TArray<FString> Errors;
		if (!XWData::LoadJson(TEXT("ModelFX.json"), Root, Errors) || !Root.IsValid())
		{
			UE_LOG(LogXW, Warning, TEXT("[XW.Render] ModelFX.json not loaded (%s); models will have no lights or particles."), Errors.Num() ? *Errors[0] : TEXT("?"));
			return;
		}
		const TSharedPtr<FJsonObject>* Models = nullptr;
		if (!Root->TryGetObjectField(TEXT("models"), Models) || !Models) { return; }
		for (const TPair<FString, TSharedPtr<FJsonValue>>& Pair : (*Models)->Values)
		{
			const TSharedPtr<FJsonObject> M = Pair.Value->AsObject();
			if (!M.IsValid()) { continue; }
			FXWModelFX& FX = ModelFXStorage().Add(FName(*Pair.Key));
			M->TryGetStringField(TEXT("react"), FX.React);
			M->TryGetStringField(TEXT("whisper"), FX.Whisper);
			const TArray<TSharedPtr<FJsonValue>>* Items = nullptr;
			if (M->TryGetArrayField(TEXT("fx"), Items) && Items)
			{
				for (const TSharedPtr<FJsonValue>& V : *Items)
				{
					const TSharedPtr<FJsonObject> O = V->AsObject();
					if (!O.IsValid()) { continue; }
					FXWModelFXItem I;
					if (!ParseFXItem(O, Pair.Key, I)) { continue; }
					FX.Items.Add(I);
				}
			}
			const TArray<TSharedPtr<FJsonValue>>* Emitters = nullptr;
			if (M->TryGetArrayField(TEXT("emitters"), Emitters) && Emitters)
			{
				ParseEmitters(*Emitters, Pair.Key, FX.Items);
			}
		}
		UE_LOG(LogXW, Log, TEXT("[XW.Render] ModelFX: %d models"), ModelFXStorage().Num());
	}
}

const FXWModelFX* XWModelFX::Find(FName MeshName)
{
	static bool bLoaded = false;
	if (!bLoaded) { bLoaded = true; Load(); }
	return ModelFXStorage().Find(MeshName);
}
