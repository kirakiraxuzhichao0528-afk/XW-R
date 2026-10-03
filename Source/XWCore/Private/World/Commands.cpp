// Copyright Epic Games, Inc. All Rights Reserved.

#include "World/Commands.h"

#include "Core/XWData.h"
#include "Dom/JsonObject.h"
#include "Entity/CityRegistry.h"
#include "Entity/EntityRegistry.h"
#include "Entity/PersonTypes.h"
#include "Serialization/JsonReader.h"
#include "Serialization/JsonSerializer.h"
#include "Serialization/JsonWriter.h"
#include "Policies/CondensedJsonPrintPolicy.h"
#include "World/Diplomacy.h"
#include "World/XWWorld.h"

const TCHAR* GetCommandRoleName(ECommandRole Role)
{
	switch (Role)
	{
	case ECommandRole::Person:       return TEXT("个人");
	case ECommandRole::City:         return TEXT("城");
	case ECommandRole::Civilization: return TEXT("文明");
	default:                         return TEXT("?");
	}
}

const TCHAR* GetCommandSourceName(ECommandSource Source)
{
	switch (Source)
	{
	case ECommandSource::Rule:     return TEXT("规则");
	case ECommandSource::Model:    return TEXT("大模型");
	case ECommandSource::Player:   return TEXT("玩家");
	case ECommandSource::Scenario: return TEXT("场景");
	case ECommandSource::Dev:      return TEXT("开发命令");
	default:                       return TEXT("?");
	}
}

const TCHAR* GetCommandVerbName(ECommandVerb Verb)
{
	switch (Verb)
	{
	case ECommandVerb::Move:                return TEXT("移动");
	case ECommandVerb::LeaveCity:           return TEXT("出城");
	case ECommandVerb::EnterCity:           return TEXT("进城");
	case ECommandVerb::Attack:              return TEXT("攻击");
	case ECommandVerb::Pass:                return TEXT("空过");
	case ECommandVerb::ExecuteFallen:       return TEXT("处决");
	case ECommandVerb::RescueFallen:        return TEXT("救助");
	case ECommandVerb::Improve:             return TEXT("建改良");
	case ECommandVerb::TileAction:          return TEXT("地块动作");
	case ECommandVerb::Explore:             return TEXT("探查藏宝点");
	case ECommandVerb::Trial:               return TEXT("神迹闯关");
	case ECommandVerb::Specialist:          return TEXT("当专家");
	case ECommandVerb::Preach:              return TEXT("传教");
	case ECommandVerb::StopPreach:          return TEXT("中止传教");
	case ECommandVerb::Promote:             return TEXT("晋升");
	case ECommandVerb::Equip:               return TEXT("穿装备");
	case ECommandVerb::Unequip:             return TEXT("脱装备");
	case ECommandVerb::SlotSkill:           return TEXT("装术式");
	case ECommandVerb::UnslotSkill:         return TEXT("卸术式");
	case ECommandVerb::FoundCity:           return TEXT("建城");
	case ECommandVerb::EnqueueDistrict:     return TEXT("排区域");
	case ECommandVerb::EnqueueBuilding:     return TEXT("排建筑");
	case ECommandVerb::EnqueueWonder:       return TEXT("排构筑神迹");
	case ECommandVerb::EnqueueRepair:       return TEXT("排修复");
	case ECommandVerb::Purchase:            return TEXT("购买");
	case ECommandVerb::StartProject:        return TEXT("挂项目");
	case ECommandVerb::StopProject:         return TEXT("停项目");
	case ECommandVerb::BuyTile:             return TEXT("买地");
	case ECommandVerb::CityAttack:          return TEXT("城出手");
	case ECommandVerb::Raze:                return TEXT("摧毁城");
	case ECommandVerb::Purge:               return TEXT("杀光");
	case ECommandVerb::Migrate:             return TEXT("迁徙");
	case ECommandVerb::OpenTradeRoute:      return TEXT("开商路");
	case ECommandVerb::SetResearch:         return TEXT("选研究");
	case ECommandVerb::SlotPolicy:          return TEXT("插政令");
	case ECommandVerb::ChooseCreed:         return TEXT("选信条");
	case ECommandVerb::PrioritizeBlueprint: return TEXT("图纸提前");
	case ECommandVerb::Guard:               return TEXT("宣布戒备");
	case ECommandVerb::LiftGuard:           return TEXT("解除戒备");
	case ECommandVerb::FormalWar:           return TEXT("正式宣战");
	case ECommandVerb::SurpriseWar:         return TEXT("突袭宣战");
	case ECommandVerb::HolyWar:             return TEXT("圣战");
	case ECommandVerb::ProposePeace:        return TEXT("提议议和");
	case ECommandVerb::AcceptPeace:         return TEXT("同意议和");
	case ECommandVerb::RejectPeace:         return TEXT("拒绝议和");
	case ECommandVerb::SendDelegation:      return TEXT("派代表团");
	case ECommandVerb::ProposeDeal:         return TEXT("提交易");
	case ECommandVerb::AnswerDeal:          return TEXT("答复交易");
	default:                                return TEXT("?");
	}
}

ECommandRole GetCommandVerbRole(ECommandVerb Verb)
{
	if (Verb <= ECommandVerb::FoundCity) { return ECommandRole::Person; }
	if (Verb <= ECommandVerb::OpenTradeRoute) { return ECommandRole::City; }
	return ECommandRole::Civilization;
}

namespace XWCommand
{

namespace
{
	FCommandResult Make(bool bOk, const TCHAR* Code, const FString& Text)
	{
		FCommandResult R;
		R.bOk = bOk;
		R.Code = Code;
		R.Text = Text;
		return R;
	}

	FCommandResult Fail(const TCHAR* Code, const FString& Text) { return Make(false, Code, Text); }
	FCommandResult Ok() { return Make(true, TEXT("Ok"), TEXT("可以")); }

	FPersonHandle ActorOf(const FXWCommand& C) { return C.Actor.IsSet() ? C.Actor : C.Issuer; }

	/** 权限：个人的只有本人；城的归城主，城主空缺时王代下；文明的归王 */
	FCommandResult CheckPermission(const FXWWorld& World, const FXWCommand& C)
	{
		const FPerson* Issuer = World.GetEntities().FindPerson(C.Issuer);
		if (!Issuer) { return Fail(TEXT("NoIssuer"), TEXT("下令的人不在了")); }
		switch (GetCommandVerbRole(C.Verb))
		{
		case ECommandRole::Person:
			if (ActorOf(C) != C.Issuer) { return Fail(TEXT("NotYours"), TEXT("个人的指令只有本人能下")); }
			return Ok();
		case ECommandRole::City:
		{
			const FCity* City = World.GetCities().Find(C.City);
			if (!City) { return Fail(TEXT("NoCity"), TEXT("没有这座城")); }
			if (City->Governor == C.Issuer) { return Ok(); }
			const bool bVacant = !City->Governor.IsSet() || !World.GetEntities().FindPerson(City->Governor);
			if (bVacant && City->Civilization.IsSet() && XWDiplomacy::GetKing(World, City->Civilization) == C.Issuer) { return Ok(); }   // 城主空缺：王代下
			return Fail(TEXT("NotYours"), TEXT("城的指令归城主，城主空缺时归王"));
		}
		case ECommandRole::Civilization:
		{
			const FPersonHandle King = XWDiplomacy::GetKing(World, Issuer->Civilization);
			if (!King.IsSet() || !World.GetEntities().FindPerson(King)) { return Fail(TEXT("NoKing"), TEXT("王空缺，这回合下不了文明的指令")); }
			if (King != C.Issuer) { return Fail(TEXT("NotYours"), TEXT("文明的指令归王")); }
			return Ok();
		}
		default:
			return Fail(TEXT("BadVerb"), TEXT("不认识的动词"));
		}
	}

	// --- 移动 ---

	FCommandResult CheckMove(const FXWWorld& World, FPersonHandle Actor, int32 Tile)
	{
		const FPerson* P = World.GetEntities().FindPerson(Actor);
		if (!World.GetGrid().IsValidIndex(Tile)) { return Fail(TEXT("BadTile"), TEXT("没有这一格")); }
		if (!P->IsOnMap()) { return Fail(TEXT("NotOnMap"), TEXT("不在地图上（在城里要先出城）")); }
		if (P->IsIncapacitated()) { return Fail(TEXT("Incapacitated"), TEXT("倒下了")); }
		if (P->TileIndex == Tile) { return Fail(TEXT("SameTile"), TEXT("已经站在那一格")); }
		if (!World.CanStandAt(Actor, Tile)) { return Fail(TEXT("Blocked"), TEXT("那一格站不了（被占、别国领土不让进或地形不行）")); }
		const FPathResult Path = World.PlanPath(Actor, Tile, /*bRespectMovementBudget*/ true);
		if (Path.bSuccess && Path.GetStepCount() > 0) { return Ok(); }
		TArray<int32> Neighbors;   // 挨着的一格、还有移动力：`MovePersonTo` 允许硬走一步
		World.GetGrid().GetNeighbors(P->TileIndex, Neighbors);
		if (P->MovementLeft > 0.0f && Neighbors.Contains(Tile)) { return Ok(); }
		return Fail(TEXT("Unreachable"), TEXT("这回合走不到"));
	}

	/** 动词本身的检查（权限已过） */
	FCommandResult CheckVerb(const FXWWorld& World, const FXWCommand& C)
	{
		switch (C.Verb)
		{
		case ECommandVerb::Move: return CheckMove(World, ActorOf(C), C.Tile);
		default:                 return Fail(TEXT("NotImplemented"), FString::Printf(TEXT("「%s」还没接进指令层"), GetCommandVerbName(C.Verb)));
		}
	}

	FCommandResult Execute(FXWWorld& World, const FXWCommand& C)
	{
		switch (C.Verb)
		{
		case ECommandVerb::Move:
			return World.MovePersonTo(ActorOf(C), C.Tile) ? Ok() : Fail(TEXT("Unreachable"), TEXT("这回合走不到"));
		default:
			return Fail(TEXT("NotImplemented"), TEXT("还没接"));
		}
	}

	// --- JSON ---

	FString HandleText(int32 Index, int32 Generation) { return FString::Printf(TEXT("%d.%d"), Index, Generation); }

	template <typename THandle>
	FString HandleText(THandle H) { return HandleText(H.Index, H.Generation); }

	/** "下标.代数" → 句柄 */
	template <typename THandle>
	bool ParseHandleText(const FString& Text, THandle& Out)
	{
		FString A, B;
		if (!Text.Split(TEXT("."), &A, &B) || !A.IsNumeric() || !B.IsNumeric()) { return false; }
		Out = THandle(FCString::Atoi(*A), FCString::Atoi(*B));
		return true;
	}

	bool ParsePerson(const FXWWorld& World, const FString& Text, FPersonHandle& Out)
	{
		if (ParseHandleText(Text, Out)) { return true; }
		TArray<FPersonHandle> People;
		World.GetEntities().GetAllPeople(People);
		for (FPersonHandle H : People)
		{
			const FPerson* P = World.GetEntities().FindPerson(H);
			if (P && P->Name == Text) { Out = H; return true; }
		}
		return false;
	}

	bool ParseCity(const FXWWorld& World, const FString& Text, FCityHandle& Out)
	{
		if (ParseHandleText(Text, Out)) { return true; }
		TArray<FCityHandle> Cities;
		World.GetCities().GetAllCities(Cities);
		for (FCityHandle H : Cities)
		{
			const FCity* C = World.GetCities().Find(H);
			if (C && C->Name == Text) { Out = H; return true; }
		}
		return false;
	}

	bool ParseCiv(const FXWWorld& World, const FString& Text, FCivilizationHandle& Out)
	{
		if (ParseHandleText(Text, Out)) { return true; }
		TArray<FCivilizationHandle> Civs;
		World.GetEntities().GetAllCivilizations(Civs);
		for (FCivilizationHandle H : Civs)
		{
			const FCivilization* C = World.GetEntities().FindCivilization(H);
			if (C && C->Name == Text) { Out = H; return true; }
		}
		return false;
	}

	TSharedRef<FJsonValue> TileValue(const FXWWorld& World, int32 Tile)
	{
		const FHexOffset O = World.GetGrid().ToOffset(Tile);
		TArray<TSharedPtr<FJsonValue>> A;
		A.Add(MakeShared<FJsonValueNumber>(O.Col));
		A.Add(MakeShared<FJsonValueNumber>(O.Row));
		return MakeShared<FJsonValueArray>(A);
	}

	bool ParseTile(const FXWWorld& World, const TSharedPtr<FJsonValue>& V, int32& Out)
	{
		const TArray<TSharedPtr<FJsonValue>>* A = nullptr;
		if (!V.IsValid() || !V->TryGetArray(A) || A->Num() != 2) { return false; }
		Out = World.GetGrid().ToIndex(FHexOffset((int32)(*A)[0]->AsNumber(), (int32)(*A)[1]->AsNumber()));
		return World.GetGrid().IsValidIndex(Out);
	}

	TSharedRef<FJsonObject> DealItemToJson(const FDealItem& D)
	{
		TSharedRef<FJsonObject> O = MakeShared<FJsonObject>();
		O->SetStringField(TEXT("Kind"), GetDealItemKindName((EDealItemKind)D.Kind));
		if (D.Amount != 0.0f) { O->SetNumberField(TEXT("Amount"), D.Amount); }
		if (!D.Id.IsNone()) { O->SetStringField(TEXT("Id"), D.Id.ToString()); }
		if (D.Item.IsSet()) { O->SetStringField(TEXT("Item"), HandleText(D.Item)); }
		if (D.City.IsSet()) { O->SetStringField(TEXT("City"), HandleText(D.City)); }
		if (D.Stay.Num() > 0)
		{
			TArray<TSharedPtr<FJsonValue>> A;
			for (FPersonHandle P : D.Stay) { A.Add(MakeShared<FJsonValueString>(HandleText(P))); }
			O->SetArrayField(TEXT("Stay"), A);
		}
		return O;
	}

	bool DealItemFromJson(const FXWWorld& World, const FJsonObject& O, FDealItem& D, FString& Error)
	{
		EDealItemKind Kind = EDealItemKind::Num;
		if (!XWData::FindEnumByName(O.GetStringField(TEXT("Kind")), &GetDealItemKindName, Kind)) { Error = TEXT("交易项的 Kind 不认识"); return false; }
		D.Kind = (uint8)Kind;
		double Amount = 0.0;
		O.TryGetNumberField(TEXT("Amount"), Amount);
		D.Amount = (float)Amount;
		FString Text;
		if (O.TryGetStringField(TEXT("Id"), Text)) { D.Id = FName(*Text); }
		if (O.TryGetStringField(TEXT("Item"), Text) && !ParseHandleText(Text, D.Item)) { Error = TEXT("交易项的 Item 要写成 下标.代数"); return false; }
		if (O.TryGetStringField(TEXT("City"), Text) && !ParseCity(World, Text, D.City)) { Error = TEXT("交易项的城不认识：") + Text; return false; }
		const TArray<TSharedPtr<FJsonValue>>* Stay = nullptr;
		if (O.TryGetArrayField(TEXT("Stay"), Stay))
		{
			for (const TSharedPtr<FJsonValue>& V : *Stay)
			{
				FPersonHandle P;
				if (!ParsePerson(World, V->AsString(), P)) { Error = TEXT("交易项的人不认识：") + V->AsString(); return false; }
				D.Stay.Add(P);
			}
		}
		return true;
	}

	FString Serialize(const TSharedRef<FJsonObject>& O)
	{
		FString Out;
		const TSharedRef<TJsonWriter<TCHAR, TCondensedJsonPrintPolicy<TCHAR>>> Writer = TJsonWriterFactory<TCHAR, TCondensedJsonPrintPolicy<TCHAR>>::Create(&Out);
		FJsonSerializer::Serialize(O, Writer);
		return Out;
	}
}

FCommandResult Check(const FXWWorld& World, const FXWCommand& Command)
{
	if (Command.Verb >= ECommandVerb::Num) { return Fail(TEXT("BadVerb"), TEXT("不认识的动词")); }
	const FCommandResult Permission = CheckPermission(World, Command);
	if (!Permission.bOk) { return Permission; }
	return CheckVerb(World, Command);
}

FCommandResult Issue(FXWWorld& World, const FXWCommand& Command)
{
	FCommandResult Result = Check(World, Command);
	if (Result.bOk) { Result = Execute(World, Command); }

	FCommandLogEntry Entry;
	Entry.Turn = World.GetCurrentTurn();
	Entry.Seq = World.NextCommandSeq++;
	Entry.Issuer = Command.Issuer;
	const FPerson* Issuer = World.GetEntities().FindPerson(Command.Issuer);
	Entry.IssuerName = Issuer ? Issuer->Name : FString();
	Entry.Role = Command.Verb < ECommandVerb::Num ? GetCommandVerbRole(Command.Verb) : ECommandRole::Person;
	Entry.Source = Command.Source;
	Entry.Verb = Command.Verb;
	Entry.Command = ToJson(World, Command);
	Entry.Result = Result;
	World.CommandLog.Add(MoveTemp(Entry));
	return Result;
}

FString ToJson(const FXWWorld& World, const FXWCommand& C)
{
	TSharedRef<FJsonObject> O = MakeShared<FJsonObject>();
	O->SetStringField(TEXT("Verb"), GetCommandVerbName(C.Verb));
	O->SetStringField(TEXT("Issuer"), HandleText(C.Issuer));
	if (C.Actor.IsSet()) { O->SetStringField(TEXT("Actor"), HandleText(C.Actor)); }
	O->SetStringField(TEXT("Source"), GetCommandSourceName(C.Source));
	if (World.GetGrid().IsValidIndex(C.Tile)) { O->SetField(TEXT("Tile"), TileValue(World, C.Tile)); }
	if (C.Tiles.Num() > 0)
	{
		TArray<TSharedPtr<FJsonValue>> A;
		for (int32 T : C.Tiles) { A.Add(TileValue(World, T)); }
		O->SetArrayField(TEXT("Tiles"), A);
	}
	if (C.Target.IsSet()) { O->SetStringField(TEXT("Target"), HandleText(C.Target)); }
	if (C.People.Num() > 0)
	{
		TArray<TSharedPtr<FJsonValue>> A;
		for (FPersonHandle P : C.People) { A.Add(MakeShared<FJsonValueString>(HandleText(P))); }
		O->SetArrayField(TEXT("People"), A);
	}
	if (C.City.IsSet()) { O->SetStringField(TEXT("City"), HandleText(C.City)); }
	if (C.TargetCity.IsSet()) { O->SetStringField(TEXT("TargetCity"), HandleText(C.TargetCity)); }
	if (C.TargetCiv.IsSet()) { O->SetStringField(TEXT("TargetCiv"), HandleText(C.TargetCiv)); }
	if (C.Item.IsSet()) { O->SetStringField(TEXT("Item"), HandleText(C.Item)); }
	if (C.Items.Num() > 0)
	{
		TArray<TSharedPtr<FJsonValue>> A;
		for (FItemHandle I : C.Items) { A.Add(MakeShared<FJsonValueString>(HandleText(I))); }
		O->SetArrayField(TEXT("Items"), A);
	}
	if (!C.Id.IsNone()) { O->SetStringField(TEXT("Id"), C.Id.ToString()); }
	if (C.Slot != INDEX_NONE) { O->SetNumberField(TEXT("Slot"), C.Slot); }
	if (C.Amount != 0.0f) { O->SetNumberField(TEXT("Amount"), C.Amount); }
	if (C.bFlag) { O->SetBoolField(TEXT("Flag"), true); }
	for (const TPair<const TCHAR*, const TArray<FDealItem>*>& Side : { TPair<const TCHAR*, const TArray<FDealItem>*>(TEXT("Gives"), &C.Gives), TPair<const TCHAR*, const TArray<FDealItem>*>(TEXT("Wants"), &C.Wants) })
	{
		if (Side.Value->Num() == 0) { continue; }
		TArray<TSharedPtr<FJsonValue>> A;
		for (const FDealItem& D : *Side.Value) { A.Add(MakeShared<FJsonValueObject>(DealItemToJson(D))); }
		O->SetArrayField(Side.Key, A);
	}
	return Serialize(O);
}

bool FromJson(const FXWWorld& World, const FString& Json, FXWCommand& Out, FString& OutError)
{
	TSharedPtr<FJsonObject> O;
	const TSharedRef<TJsonReader<TCHAR>> Reader = TJsonReaderFactory<TCHAR>::Create(Json);
	if (!FJsonSerializer::Deserialize(Reader, O) || !O.IsValid()) { OutError = TEXT("不是合法的 JSON"); return false; }

	Out = FXWCommand();
	FString Text;
	if (!O->TryGetStringField(TEXT("Verb"), Text) || !XWData::FindEnumByName(Text, &GetCommandVerbName, Out.Verb)) { OutError = TEXT("Verb 不认识：") + Text; return false; }
	if (!O->TryGetStringField(TEXT("Issuer"), Text) || !ParsePerson(World, Text, Out.Issuer)) { OutError = TEXT("Issuer 不认识：") + Text; return false; }
	if (O->TryGetStringField(TEXT("Actor"), Text) && !ParsePerson(World, Text, Out.Actor)) { OutError = TEXT("Actor 不认识：") + Text; return false; }
	if (O->TryGetStringField(TEXT("Source"), Text) && !XWData::FindEnumByName(Text, &GetCommandSourceName, Out.Source)) { OutError = TEXT("Source 不认识：") + Text; return false; }
	if (O->HasField(TEXT("Tile")) && !ParseTile(World, O->TryGetField(TEXT("Tile")), Out.Tile)) { OutError = TEXT("Tile 要写成 [列, 行]"); return false; }
	const TArray<TSharedPtr<FJsonValue>>* A = nullptr;
	if (O->TryGetArrayField(TEXT("Tiles"), A))
	{
		for (const TSharedPtr<FJsonValue>& V : *A)
		{
			int32 T = INDEX_NONE;
			if (!ParseTile(World, V, T)) { OutError = TEXT("Tiles 每项要写成 [列, 行]"); return false; }
			Out.Tiles.Add(T);
		}
	}
	if (O->TryGetStringField(TEXT("Target"), Text) && !ParsePerson(World, Text, Out.Target)) { OutError = TEXT("Target 不认识：") + Text; return false; }
	if (O->TryGetArrayField(TEXT("People"), A))
	{
		for (const TSharedPtr<FJsonValue>& V : *A)
		{
			FPersonHandle P;
			if (!ParsePerson(World, V->AsString(), P)) { OutError = TEXT("People 里的人不认识：") + V->AsString(); return false; }
			Out.People.Add(P);
		}
	}
	if (O->TryGetStringField(TEXT("City"), Text) && !ParseCity(World, Text, Out.City)) { OutError = TEXT("City 不认识：") + Text; return false; }
	if (O->TryGetStringField(TEXT("TargetCity"), Text) && !ParseCity(World, Text, Out.TargetCity)) { OutError = TEXT("TargetCity 不认识：") + Text; return false; }
	if (O->TryGetStringField(TEXT("TargetCiv"), Text) && !ParseCiv(World, Text, Out.TargetCiv)) { OutError = TEXT("TargetCiv 不认识：") + Text; return false; }
	if (O->TryGetStringField(TEXT("Item"), Text) && !ParseHandleText(Text, Out.Item)) { OutError = TEXT("Item 要写成 下标.代数"); return false; }
	if (O->TryGetArrayField(TEXT("Items"), A))
	{
		for (const TSharedPtr<FJsonValue>& V : *A)
		{
			FItemHandle I;
			if (!ParseHandleText(V->AsString(), I)) { OutError = TEXT("Items 每项要写成 下标.代数"); return false; }
			Out.Items.Add(I);
		}
	}
	if (O->TryGetStringField(TEXT("Id"), Text)) { Out.Id = FName(*Text); }
	double Number = 0.0;
	if (O->TryGetNumberField(TEXT("Slot"), Number)) { Out.Slot = (int32)Number; }
	if (O->TryGetNumberField(TEXT("Amount"), Number)) { Out.Amount = (float)Number; }
	O->TryGetBoolField(TEXT("Flag"), Out.bFlag);
	for (const TPair<const TCHAR*, TArray<FDealItem>*>& Side : { TPair<const TCHAR*, TArray<FDealItem>*>(TEXT("Gives"), &Out.Gives), TPair<const TCHAR*, TArray<FDealItem>*>(TEXT("Wants"), &Out.Wants) })
	{
		if (!O->TryGetArrayField(Side.Key, A)) { continue; }
		for (const TSharedPtr<FJsonValue>& V : *A)
		{
			FDealItem D;
			if (!V->AsObject().IsValid() || !DealItemFromJson(World, *V->AsObject(), D, OutError)) { if (OutError.IsEmpty()) { OutError = TEXT("交易项要是对象"); } return false; }
			Side.Value->Add(MoveTemp(D));
		}
	}
	return true;
}

FString LogEntryToJson(const FCommandLogEntry& E)
{
	TSharedRef<FJsonObject> O = MakeShared<FJsonObject>();
	O->SetNumberField(TEXT("Turn"), E.Turn);
	O->SetNumberField(TEXT("Seq"), E.Seq);
	O->SetStringField(TEXT("Issuer"), HandleText(E.Issuer));
	O->SetStringField(TEXT("IssuerName"), E.IssuerName);
	O->SetStringField(TEXT("Role"), GetCommandRoleName(E.Role));
	O->SetStringField(TEXT("Source"), GetCommandSourceName(E.Source));
	O->SetStringField(TEXT("Verb"), GetCommandVerbName(E.Verb));
	TSharedPtr<FJsonObject> Command;
	const TSharedRef<TJsonReader<TCHAR>> Reader = TJsonReaderFactory<TCHAR>::Create(E.Command);
	if (FJsonSerializer::Deserialize(Reader, Command) && Command.IsValid()) { O->SetObjectField(TEXT("Command"), Command); }
	O->SetBoolField(TEXT("Ok"), E.Result.bOk);
	O->SetStringField(TEXT("Code"), E.Result.Code);
	O->SetStringField(TEXT("Text"), E.Result.Text);
	return Serialize(O);
}

} // namespace XWCommand
