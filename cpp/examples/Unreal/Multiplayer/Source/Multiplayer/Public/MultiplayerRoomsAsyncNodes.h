// Blueprint async nodes for the rooms REST surface and realtime token mint.
// The realtime client itself is C++-only in this preview — its events are
// non-dynamic delegates, so Blueprint games drive the REST surface here and
// use C++ (or the sample) for the realtime lane.

#pragma once

#include "CoreMinimal.h"
#include "Kismet/BlueprintAsyncActionBase.h"
#include "MultiplayerRooms.h"
#include "MultiplayerRealtime.h"
#include "MultiplayerRoomsAsyncNodes.generated.h"

DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FMultiplayerRoomCreatePin, const FMultiplayerRoomCreateResult&, Result);
DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FMultiplayerRoomJoinPin, const FMultiplayerRoomJoinResult&, Result);
DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FMultiplayerRoomLeavePin, const FMultiplayerRoomLeaveResult&, Result);
DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FMultiplayerCurrentRoomPin, const FMultiplayerCurrentRoomResult&, Result);
DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FMultiplayerRoomUpdatesPin, const FMultiplayerRoomUpdatesResult&, Result);
DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FMultiplayerRoomPollPin, const FMultiplayerRoomPollResult&, Result);
DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FMultiplayerRealtimeTokenPin, const FMultiplayerRealtimeTokenResult&, Result);

UCLASS()
class MULTIPLAYER_API UMultiplayerCreateRoomAction : public UBlueprintAsyncActionBase
{
	GENERATED_BODY()
public:
	UFUNCTION(BlueprintCallable, meta = (BlueprintInternalUseOnly = "true", WorldContext = "WorldContextObject", DisplayName = "Multiplayer Create Room"))
	static UMultiplayerCreateRoomAction* CreateRoom(UObject* WorldContextObject, const FString& PlayerToken,
		const FString& RoomName, int32 MaxPlayers, bool bRealtime, bool bHostSwitch, const FString& OperationId);

	virtual void Activate() override;

	UPROPERTY(BlueprintAssignable) FMultiplayerRoomCreatePin OnComplete;

private:
	TWeakObjectPtr<UObject> WorldContext;
	FString PlayerToken;
	FString RoomName;
	int32 MaxPlayers = 6;
	bool bRealtime = false;
	bool bHostSwitch = false;
	FString OperationId;
};

UCLASS()
class MULTIPLAYER_API UMultiplayerJoinRoomAction : public UBlueprintAsyncActionBase
{
	GENERATED_BODY()
public:
	UFUNCTION(BlueprintCallable, meta = (BlueprintInternalUseOnly = "true", WorldContext = "WorldContextObject", DisplayName = "Multiplayer Join Room"))
	static UMultiplayerJoinRoomAction* JoinRoom(UObject* WorldContextObject, const FString& PlayerToken,
		const FString& RoomId, const FString& JoinToken, const FString& OperationId);

	virtual void Activate() override;

	UPROPERTY(BlueprintAssignable) FMultiplayerRoomJoinPin OnComplete;

private:
	TWeakObjectPtr<UObject> WorldContext;
	FString PlayerToken;
	FString RoomId;
	FString JoinToken;
	FString OperationId;
};

UCLASS()
class MULTIPLAYER_API UMultiplayerLeaveRoomAction : public UBlueprintAsyncActionBase
{
	GENERATED_BODY()
public:
	UFUNCTION(BlueprintCallable, meta = (BlueprintInternalUseOnly = "true", WorldContext = "WorldContextObject", DisplayName = "Multiplayer Leave Room"))
	static UMultiplayerLeaveRoomAction* LeaveRoom(UObject* WorldContextObject, const FString& PlayerToken);

	virtual void Activate() override;

	UPROPERTY(BlueprintAssignable) FMultiplayerRoomLeavePin OnComplete;

private:
	TWeakObjectPtr<UObject> WorldContext;
	FString PlayerToken;
};

UCLASS()
class MULTIPLAYER_API UMultiplayerCurrentRoomAction : public UBlueprintAsyncActionBase
{
	GENERATED_BODY()
public:
	UFUNCTION(BlueprintCallable, meta = (BlueprintInternalUseOnly = "true", WorldContext = "WorldContextObject", DisplayName = "Multiplayer Get Current Room"))
	static UMultiplayerCurrentRoomAction* GetCurrentRoom(UObject* WorldContextObject, const FString& PlayerToken);

	virtual void Activate() override;

	UPROPERTY(BlueprintAssignable) FMultiplayerCurrentRoomPin OnComplete;

private:
	TWeakObjectPtr<UObject> WorldContext;
	FString PlayerToken;
};

UCLASS()
class MULTIPLAYER_API UMultiplayerSendRoomUpdateAction : public UBlueprintAsyncActionBase
{
	GENERATED_BODY()
public:
	UFUNCTION(BlueprintCallable, meta = (BlueprintInternalUseOnly = "true", WorldContext = "WorldContextObject", DisplayName = "Multiplayer Send Room Update"))
	static UMultiplayerSendRoomUpdateAction* SendRoomUpdate(UObject* WorldContextObject, const FString& PlayerToken,
		const FString& Type, const FString& DataJson, EMultiplayerRoomTarget Target, const FString& OperationId);

	virtual void Activate() override;

	UPROPERTY(BlueprintAssignable) FMultiplayerRoomUpdatesPin OnComplete;

private:
	TWeakObjectPtr<UObject> WorldContext;
	FString PlayerToken;
	FString Type;
	FString DataJson;
	EMultiplayerRoomTarget Target = EMultiplayerRoomTarget::All;
	FString OperationId;
};

UCLASS()
class MULTIPLAYER_API UMultiplayerPollRoomUpdatesAction : public UBlueprintAsyncActionBase
{
	GENERATED_BODY()
public:
	UFUNCTION(BlueprintCallable, meta = (BlueprintInternalUseOnly = "true", WorldContext = "WorldContextObject", DisplayName = "Multiplayer Poll Room Updates"))
	static UMultiplayerPollRoomUpdatesAction* PollRoomUpdates(UObject* WorldContextObject, const FString& PlayerToken,
		EMultiplayerRoomTarget FromPlayers, const FString& LastUpdate);

	virtual void Activate() override;

	UPROPERTY(BlueprintAssignable) FMultiplayerRoomPollPin OnComplete;

private:
	TWeakObjectPtr<UObject> WorldContext;
	FString PlayerToken;
	EMultiplayerRoomTarget FromPlayers = EMultiplayerRoomTarget::All;
	FString LastUpdate;
};

UCLASS()
class MULTIPLAYER_API UMultiplayerMintRealtimeTokenAction : public UBlueprintAsyncActionBase
{
	GENERATED_BODY()
public:
	UFUNCTION(BlueprintCallable, meta = (BlueprintInternalUseOnly = "true", WorldContext = "WorldContextObject", DisplayName = "Multiplayer Mint Realtime Token"))
	static UMultiplayerMintRealtimeTokenAction* MintRealtimeToken(UObject* WorldContextObject, const FString& PlayerToken,
		const FString& OperationId);

	virtual void Activate() override;

	UPROPERTY(BlueprintAssignable) FMultiplayerRealtimeTokenPin OnComplete;

private:
	TWeakObjectPtr<UObject> WorldContext;
	FString PlayerToken;
	FString OperationId;
};
