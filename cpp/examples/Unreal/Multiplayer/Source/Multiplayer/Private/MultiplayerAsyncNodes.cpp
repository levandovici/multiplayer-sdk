#include "MultiplayerAsyncNodes.h"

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

// ---------- register ----------

UMultiplayerRegisterPlayerAction* UMultiplayerRegisterPlayerAction::RegisterPlayer(UObject* WorldContextObject, const FString& PlayerName)
{
	UMultiplayerRegisterPlayerAction* Node = NewObject<UMultiplayerRegisterPlayerAction>();
	Node->WorldContext = WorldContextObject;
	Node->PlayerName = PlayerName;
	return Node;
}

void UMultiplayerRegisterPlayerAction::Activate()
{
	RegisterWithGameInstance(WorldContext.Get());
	UMultiplayerSubsystem* Subsystem = ResolveSubsystem(WorldContext.Get());
	if (!Subsystem)
	{
		FMultiplayerRegisterResult Result;
		Result.Error = TEXT("no game instance");
		OnComplete.Broadcast(Result);
		return;
	}
	Subsystem->RegisterPlayer(PlayerName, [this](const FMultiplayerRegisterResult& Result)
	{
		OnComplete.Broadcast(Result);
	});
}

// ---------- authenticate ----------

UMultiplayerAuthenticateAction* UMultiplayerAuthenticateAction::AuthenticatePlayer(UObject* WorldContextObject, const FString& PlayerToken)
{
	UMultiplayerAuthenticateAction* Node = NewObject<UMultiplayerAuthenticateAction>();
	Node->WorldContext = WorldContextObject;
	Node->PlayerToken = PlayerToken;
	return Node;
}

void UMultiplayerAuthenticateAction::Activate()
{
	RegisterWithGameInstance(WorldContext.Get());
	UMultiplayerSubsystem* Subsystem = ResolveSubsystem(WorldContext.Get());
	if (!Subsystem)
	{
		FMultiplayerAuthResult Result;
		Result.Error = TEXT("no game instance");
		OnComplete.Broadcast(Result);
		return;
	}
	Subsystem->AuthenticatePlayer(PlayerToken, [this](const FMultiplayerAuthResult& Result)
	{
		OnComplete.Broadcast(Result);
	});
}

// ---------- heartbeat ----------

UMultiplayerHeartbeatAction* UMultiplayerHeartbeatAction::Heartbeat(UObject* WorldContextObject, const FString& PlayerToken)
{
	UMultiplayerHeartbeatAction* Node = NewObject<UMultiplayerHeartbeatAction>();
	Node->WorldContext = WorldContextObject;
	Node->PlayerToken = PlayerToken;
	return Node;
}

void UMultiplayerHeartbeatAction::Activate()
{
	RegisterWithGameInstance(WorldContext.Get());
	UMultiplayerSubsystem* Subsystem = ResolveSubsystem(WorldContext.Get());
	if (!Subsystem)
	{
		FMultiplayerSimpleResult Result;
		Result.Error = TEXT("no game instance");
		OnComplete.Broadcast(Result);
		return;
	}
	Subsystem->Heartbeat(PlayerToken, [this](const FMultiplayerSimpleResult& Result)
	{
		OnComplete.Broadcast(Result);
	});
}

// ---------- server time ----------

UMultiplayerServerTimeAction* UMultiplayerServerTimeAction::GetServerTime(UObject* WorldContextObject)
{
	UMultiplayerServerTimeAction* Node = NewObject<UMultiplayerServerTimeAction>();
	Node->WorldContext = WorldContextObject;
	return Node;
}

void UMultiplayerServerTimeAction::Activate()
{
	RegisterWithGameInstance(WorldContext.Get());
	UMultiplayerSubsystem* Subsystem = ResolveSubsystem(WorldContext.Get());
	if (!Subsystem)
	{
		FMultiplayerTimeResult Result;
		Result.Error = TEXT("no game instance");
		OnComplete.Broadcast(Result);
		return;
	}
	Subsystem->GetServerTime([this](const FMultiplayerTimeResult& Result)
	{
		OnComplete.Broadcast(Result);
	});
}

// ---------- analytics batch ----------

UMultiplayerSubmitBatchAction* UMultiplayerSubmitBatchAction::SubmitAnalyticsBatch(UObject* WorldContextObject,
	const FString& PlayerToken, const TArray<FMultiplayerAnalyticsEvent>& Events, const FString& BatchId)
{
	UMultiplayerSubmitBatchAction* Node = NewObject<UMultiplayerSubmitBatchAction>();
	Node->WorldContext = WorldContextObject;
	Node->PlayerToken = PlayerToken;
	Node->Events = Events;
	Node->BatchId = BatchId;
	return Node;
}

void UMultiplayerSubmitBatchAction::Activate()
{
	RegisterWithGameInstance(WorldContext.Get());
	UMultiplayerSubsystem* Subsystem = ResolveSubsystem(WorldContext.Get());
	if (!Subsystem)
	{
		FMultiplayerBatchReceipt Result;
		Result.Error = TEXT("no game instance");
		OnComplete.Broadcast(Result);
		return;
	}
	Subsystem->SubmitAnalyticsBatch(PlayerToken, Events, BatchId, [this](const FMultiplayerBatchReceipt& Result)
	{
		OnComplete.Broadcast(Result);
	});
}

UMultiplayerDvsStatusAction* UMultiplayerDvsStatusAction::GetDvsStatus(UObject* WorldContextObject, FString PlayerToken, FString MatchId)
{
    auto* Action = NewObject<UMultiplayerDvsStatusAction>();
    Action->Context = WorldContextObject;
    Action->Token = MoveTemp(PlayerToken);
    Action->Match = MoveTemp(MatchId);
    return Action;
}

void UMultiplayerDvsStatusAction::Activate()
{
    auto* Client = ResolveSubsystem(Context.Get());
    if (!Client)
    {
        OnComplete.Broadcast(FMultiplayerDvsStatus{});
        SetReadyToDestroy();
        return;
    }
    RegisterWithGameInstance(Context.Get());
    Client->GetDvsStatus(Token, Match, [Weak = MakeWeakObjectPtr(this)](const FMultiplayerDvsStatus& Result)
    {
        if (auto* Node = Weak.Get())
        {
            if (Node->Context.IsValid()) Node->OnComplete.Broadcast(Result);
            Node->SetReadyToDestroy();
        }
    });
    Token.Reset();
}
