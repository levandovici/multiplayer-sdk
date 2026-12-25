// Blueprint async action nodes wrapping UMultiplayerSubsystem. Each node
// completes exactly once on the game thread; if the game instance shuts down
// first the request is cancelled and the node never fires. Configure the
// subsystem (MultiplayerSubsystem::Configure) before activating nodes.

#pragma once

#include "CoreMinimal.h"
#include "Kismet/BlueprintAsyncActionBase.h"
#include "MultiplayerTypes.h"
#include "MultiplayerAsyncNodes.generated.h"

DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FMultiplayerRegisterPin, const FMultiplayerRegisterResult&, Result);
DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FMultiplayerAuthPin, const FMultiplayerAuthResult&, Result);
DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FMultiplayerSimplePin, const FMultiplayerSimpleResult&, Result);
DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FMultiplayerTimePin, const FMultiplayerTimeResult&, Result);
DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FMultiplayerBatchPin, const FMultiplayerBatchReceipt&, Result);

/** Guest-registers a player by name and returns the player token. */
UCLASS()
class MULTIPLAYER_API UMultiplayerRegisterPlayerAction : public UBlueprintAsyncActionBase
{
	GENERATED_BODY()
public:
	UFUNCTION(BlueprintCallable, meta = (BlueprintInternalUseOnly = "true", WorldContext = "WorldContextObject", DisplayName = "Multiplayer Register Player"))
	static UMultiplayerRegisterPlayerAction* RegisterPlayer(UObject* WorldContextObject, const FString& PlayerName);

	UPROPERTY(BlueprintAssignable) FMultiplayerRegisterPin OnComplete;
	virtual void Activate() override;
private:
	TWeakObjectPtr<UObject> WorldContext;
	FString PlayerName;
};

/** Authenticates a stored player token and returns the player record. */
UCLASS()
class MULTIPLAYER_API UMultiplayerAuthenticateAction : public UBlueprintAsyncActionBase
{
	GENERATED_BODY()
public:
	UFUNCTION(BlueprintCallable, meta = (BlueprintInternalUseOnly = "true", WorldContext = "WorldContextObject", DisplayName = "Multiplayer Authenticate Player"))
	static UMultiplayerAuthenticateAction* AuthenticatePlayer(UObject* WorldContextObject, const FString& PlayerToken);

	UPROPERTY(BlueprintAssignable) FMultiplayerAuthPin OnComplete;
	virtual void Activate() override;
private:
	TWeakObjectPtr<UObject> WorldContext;
	FString PlayerToken;
};

/** Sends one player heartbeat. */
UCLASS()
class MULTIPLAYER_API UMultiplayerHeartbeatAction : public UBlueprintAsyncActionBase
{
	GENERATED_BODY()
public:
	UFUNCTION(BlueprintCallable, meta = (BlueprintInternalUseOnly = "true", WorldContext = "WorldContextObject", DisplayName = "Multiplayer Heartbeat"))
	static UMultiplayerHeartbeatAction* Heartbeat(UObject* WorldContextObject, const FString& PlayerToken);

	UPROPERTY(BlueprintAssignable) FMultiplayerSimplePin OnComplete;
	virtual void Activate() override;
private:
	TWeakObjectPtr<UObject> WorldContext;
	FString PlayerToken;
};

/** Reads the server's UTC time. */
UCLASS()
class MULTIPLAYER_API UMultiplayerServerTimeAction : public UBlueprintAsyncActionBase
{
	GENERATED_BODY()
public:
	UFUNCTION(BlueprintCallable, meta = (BlueprintInternalUseOnly = "true", WorldContext = "WorldContextObject", DisplayName = "Multiplayer Server Time"))
	static UMultiplayerServerTimeAction* GetServerTime(UObject* WorldContextObject);

	UPROPERTY(BlueprintAssignable) FMultiplayerTimePin OnComplete;
	virtual void Activate() override;
private:
	TWeakObjectPtr<UObject> WorldContext;
};

/** Submits one durable analytics batch (max 25 events). Retry the identical
 *  payload on transport failure — the server deduplicates by id. */
UCLASS()
class MULTIPLAYER_API UMultiplayerSubmitBatchAction : public UBlueprintAsyncActionBase
{
	GENERATED_BODY()
public:
	UFUNCTION(BlueprintCallable, meta = (BlueprintInternalUseOnly = "true", WorldContext = "WorldContextObject", DisplayName = "Multiplayer Submit Analytics Batch"))
	static UMultiplayerSubmitBatchAction* SubmitAnalyticsBatch(UObject* WorldContextObject, const FString& PlayerToken,
		const TArray<FMultiplayerAnalyticsEvent>& Events, const FString& BatchId);

	UPROPERTY(BlueprintAssignable) FMultiplayerBatchPin OnComplete;
	virtual void Activate() override;
private:
	TWeakObjectPtr<UObject> WorldContext;
	FString PlayerToken;
	TArray<FMultiplayerAnalyticsEvent> Events;
	FString BatchId;
};

DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FMultiplayerDvsPin, const FMultiplayerDvsStatus&, Result);

UCLASS()
class MULTIPLAYER_API UMultiplayerDvsStatusAction : public UBlueprintAsyncActionBase
{
    GENERATED_BODY()
public:
    UPROPERTY(BlueprintAssignable)
    FMultiplayerDvsPin OnComplete;

    UFUNCTION(BlueprintCallable, Category="Multiplayer|DVS", meta=(WorldContext="WorldContextObject", BlueprintInternalUseOnly="true"))
    static UMultiplayerDvsStatusAction* GetDvsStatus(UObject* WorldContextObject, FString PlayerToken, FString MatchId);
    virtual void Activate() override;
private:
    TWeakObjectPtr<UObject> Context;
    FString Token, Match;
};
