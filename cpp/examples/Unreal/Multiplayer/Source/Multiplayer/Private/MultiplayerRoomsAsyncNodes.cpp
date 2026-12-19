#include "MultiplayerRoomsAsyncNodes.h"

#include "Engine/GameInstance.h"
#include "MultiplayerSubsystem.h"

namespace
{
	UMultiplayerSubsystem* ResolveSubsystem(UObject* WorldContextObject)
	{
		if (!WorldContextObject) return nullptr;
		const UWorld* World = WorldContextObject->GetWorld();
		if (!World) return nullptr;
		UGameInstance* GameInstance = World->GetGameInstance();
		if (!GameInstance) return nullptr;
		return GameInstance->GetSubsystem<UMultiplayerSubsystem>();
	}
}

// ---------- create room ----------

UMultiplayerCreateRoomAction* UMultiplayerCreateRoomAction::CreateRoom(UObject* WorldContextObject, const FString& PlayerToken,
	const FString& RoomName, int32 MaxPlayers, bool bRealtime, bool bHostSwitch, const FString& OperationId)
{
	UMultiplayerCreateRoomAction* Node = NewObject<UMultiplayerCreateRoomAction>();
	Node->WorldContext = WorldContextObject;
	Node->PlayerToken = PlayerToken;
	Node->RoomName = RoomName;
	Node->MaxPlayers = MaxPlayers;
	Node->bRealtime = bRealtime;
	Node->bHostSwitch = bHostSwitch;
	Node->OperationId = OperationId;
	return Node;
}

void UMultiplayerCreateRoomAction::Activate()
{
	RegisterWithGameInstance(WorldContext.Get());
	UMultiplayerSubsystem* Subsystem = ResolveSubsystem(WorldContext.Get());
	if (!Subsystem)
	{
		FMultiplayerRoomCreateResult Result;
		Result.Error = TEXT("no game instance");
		OnComplete.Broadcast(Result);
		return;
	}
	Subsystem->CreateRoom(PlayerToken, RoomName, MaxPlayers, bRealtime, bHostSwitch, OperationId,
		[this](const FMultiplayerRoomCreateResult& Result)
		{
			OnComplete.Broadcast(Result);
		});
}

// ---------- join room ----------

UMultiplayerJoinRoomAction* UMultiplayerJoinRoomAction::JoinRoom(UObject* WorldContextObject, const FString& PlayerToken,
	const FString& RoomId, const FString& JoinToken, const FString& OperationId)
{
	UMultiplayerJoinRoomAction* Node = NewObject<UMultiplayerJoinRoomAction>();
	Node->WorldContext = WorldContextObject;
	Node->PlayerToken = PlayerToken;
	Node->RoomId = RoomId;
	Node->JoinToken = JoinToken;
	Node->OperationId = OperationId;
	return Node;
}

void UMultiplayerJoinRoomAction::Activate()
{
	RegisterWithGameInstance(WorldContext.Get());
	UMultiplayerSubsystem* Subsystem = ResolveSubsystem(WorldContext.Get());
	if (!Subsystem)
	{
		FMultiplayerRoomJoinResult Result;
		Result.Error = TEXT("no game instance");
		OnComplete.Broadcast(Result);
		return;
	}
	Subsystem->JoinRoom(PlayerToken, RoomId, JoinToken, OperationId,
		[this](const FMultiplayerRoomJoinResult& Result)
		{
			OnComplete.Broadcast(Result);
		});
}

// ---------- leave room ----------

UMultiplayerLeaveRoomAction* UMultiplayerLeaveRoomAction::LeaveRoom(UObject* WorldContextObject, const FString& PlayerToken)
{
	UMultiplayerLeaveRoomAction* Node = NewObject<UMultiplayerLeaveRoomAction>();
	Node->WorldContext = WorldContextObject;
	Node->PlayerToken = PlayerToken;
	return Node;
}

void UMultiplayerLeaveRoomAction::Activate()
{
	RegisterWithGameInstance(WorldContext.Get());
	UMultiplayerSubsystem* Subsystem = ResolveSubsystem(WorldContext.Get());
	if (!Subsystem)
	{
		FMultiplayerRoomLeaveResult Result;
		Result.Error = TEXT("no game instance");
		OnComplete.Broadcast(Result);
		return;
	}
	Subsystem->LeaveRoom(PlayerToken, [this](const FMultiplayerRoomLeaveResult& Result)
	{
		OnComplete.Broadcast(Result);
	});
}

// ---------- current room ----------

UMultiplayerCurrentRoomAction* UMultiplayerCurrentRoomAction::GetCurrentRoom(UObject* WorldContextObject, const FString& PlayerToken)
{
	UMultiplayerCurrentRoomAction* Node = NewObject<UMultiplayerCurrentRoomAction>();
	Node->WorldContext = WorldContextObject;
	Node->PlayerToken = PlayerToken;
	return Node;
}

void UMultiplayerCurrentRoomAction::Activate()
{
	RegisterWithGameInstance(WorldContext.Get());
	UMultiplayerSubsystem* Subsystem = ResolveSubsystem(WorldContext.Get());
	if (!Subsystem)
	{
		FMultiplayerCurrentRoomResult Result;
		Result.Error = TEXT("no game instance");
		OnComplete.Broadcast(Result);
		return;
	}
	Subsystem->GetCurrentRoom(PlayerToken, [this](const FMultiplayerCurrentRoomResult& Result)
	{
		OnComplete.Broadcast(Result);
	});
}

// ---------- send update ----------

UMultiplayerSendRoomUpdateAction* UMultiplayerSendRoomUpdateAction::SendRoomUpdate(UObject* WorldContextObject, const FString& PlayerToken,
	const FString& Type, const FString& DataJson, EMultiplayerRoomTarget Target, const FString& OperationId)
{
	UMultiplayerSendRoomUpdateAction* Node = NewObject<UMultiplayerSendRoomUpdateAction>();
	Node->WorldContext = WorldContextObject;
	Node->PlayerToken = PlayerToken;
	Node->Type = Type;
	Node->DataJson = DataJson;
	Node->Target = Target;
	Node->OperationId = OperationId;
	return Node;
}

void UMultiplayerSendRoomUpdateAction::Activate()
{
	RegisterWithGameInstance(WorldContext.Get());
	UMultiplayerSubsystem* Subsystem = ResolveSubsystem(WorldContext.Get());
	if (!Subsystem)
	{
		FMultiplayerRoomUpdatesResult Result;
		Result.Error = TEXT("no game instance");
		OnComplete.Broadcast(Result);
		return;
	}
	Subsystem->SendRoomUpdate(PlayerToken, Type, DataJson, Target, OperationId,
		[this](const FMultiplayerRoomUpdatesResult& Result)
		{
			OnComplete.Broadcast(Result);
		});
}

// ---------- poll updates ----------

UMultiplayerPollRoomUpdatesAction* UMultiplayerPollRoomUpdatesAction::PollRoomUpdates(UObject* WorldContextObject, const FString& PlayerToken,
	EMultiplayerRoomTarget FromPlayers, const FString& LastUpdate)
{
	UMultiplayerPollRoomUpdatesAction* Node = NewObject<UMultiplayerPollRoomUpdatesAction>();
	Node->WorldContext = WorldContextObject;
	Node->PlayerToken = PlayerToken;
	Node->FromPlayers = FromPlayers;
	Node->LastUpdate = LastUpdate;
	return Node;
}

void UMultiplayerPollRoomUpdatesAction::Activate()
{
	RegisterWithGameInstance(WorldContext.Get());
	UMultiplayerSubsystem* Subsystem = ResolveSubsystem(WorldContext.Get());
	if (!Subsystem)
	{
		FMultiplayerRoomPollResult Result;
		Result.Error = TEXT("no game instance");
		OnComplete.Broadcast(Result);
		return;
	}
	Subsystem->PollRoomUpdates(PlayerToken, FromPlayers, LastUpdate,
		[this](const FMultiplayerRoomPollResult& Result)
		{
			OnComplete.Broadcast(Result);
		});
}

// ---------- realtime token ----------

UMultiplayerMintRealtimeTokenAction* UMultiplayerMintRealtimeTokenAction::MintRealtimeToken(UObject* WorldContextObject, const FString& PlayerToken,
	const FString& OperationId)
{
	UMultiplayerMintRealtimeTokenAction* Node = NewObject<UMultiplayerMintRealtimeTokenAction>();
	Node->WorldContext = WorldContextObject;
	Node->PlayerToken = PlayerToken;
	Node->OperationId = OperationId;
	return Node;
}

void UMultiplayerMintRealtimeTokenAction::Activate()
{
	RegisterWithGameInstance(WorldContext.Get());
	UMultiplayerSubsystem* Subsystem = ResolveSubsystem(WorldContext.Get());
	if (!Subsystem)
	{
		FMultiplayerRealtimeTokenResult Result;
		Result.Error = TEXT("no game instance");
		OnComplete.Broadcast(Result);
		return;
	}
	Subsystem->MintRealtimeToken(PlayerToken, OperationId,
		[this](const FMultiplayerRealtimeTokenResult& Result)
		{
			OnComplete.Broadcast(Result);
		});
}
