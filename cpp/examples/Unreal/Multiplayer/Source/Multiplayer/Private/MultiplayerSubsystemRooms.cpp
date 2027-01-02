// Rooms REST + realtime token subsystem methods. Kept in a separate
// translation unit like the LiveOps surface; all calls route through the
// shared Send helper so transport semantics (auth headers, game-thread
// marshal, teardown cancellation) stay uniform.

#include "MultiplayerSubsystem.h"

using namespace MichitaiMultiplayerRooms;
using namespace MichitaiMultiplayerRealtime;

void UMultiplayerSubsystem::CreateRoom(const FString& PlayerToken, const FString& RoomName, int32 MaxPlayers,
	bool bRealtime, bool bHostSwitch, const FString& OperationId,
	TFunction<void(const FMultiplayerRoomCreateResult&)> OnComplete)
{
	const FString Body = SerializeRoomCreate(RoomName, MaxPlayers, bRealtime, bHostSwitch, OperationId);
	Send(TEXT("POST"), TEXT("core/game_room.php/create"), Body, PlayerToken,
		[OnComplete = MoveTemp(OnComplete)](const FMultiplayerResponse& Response)
		{
			if (OnComplete) OnComplete(ParseRoomCreateResponse(Response.Body, Response.HttpStatus));
		});
}

void UMultiplayerSubsystem::JoinRoom(const FString& PlayerToken, const FString& RoomId, const FString& JoinToken,
	const FString& OperationId, TFunction<void(const FMultiplayerRoomJoinResult&)> OnComplete)
{
	const FString Body = SerializeRoomJoin(JoinToken, OperationId);
	Send(TEXT("POST"), FString::Printf(TEXT("core/game_room.php/%s/join"), *RoomId), Body, PlayerToken,
		[OnComplete = MoveTemp(OnComplete)](const FMultiplayerResponse& Response)
		{
			if (OnComplete) OnComplete(ParseRoomJoinResponse(Response.Body, Response.HttpStatus));
		});
}

void UMultiplayerSubsystem::LeaveRoom(const FString& PlayerToken, TFunction<void(const FMultiplayerRoomLeaveResult&)> OnComplete)
{
	Send(TEXT("POST"), TEXT("core/game_room.php/leave"), TEXT("{}"), PlayerToken,
		[OnComplete = MoveTemp(OnComplete)](const FMultiplayerResponse& Response)
		{
			if (OnComplete) OnComplete(ParseRoomLeaveResponse(Response.Body, Response.HttpStatus));
		});
}

void UMultiplayerSubsystem::GetCurrentRoom(const FString& PlayerToken, TFunction<void(const FMultiplayerCurrentRoomResult&)> OnComplete)
{
	Send(TEXT("GET"), TEXT("core/game_room.php/current"), FString(), PlayerToken,
		[OnComplete = MoveTemp(OnComplete)](const FMultiplayerResponse& Response)
		{
			if (OnComplete) OnComplete(ParseCurrentRoomResponse(Response.Body, Response.HttpStatus));
		});
}

void UMultiplayerSubsystem::SendRoomUpdate(const FString& PlayerToken, const FString& Type, const FString& DataJson,
	EMultiplayerRoomTarget Target, const FString& OperationId,
	TFunction<void(const FMultiplayerRoomUpdatesResult&)> OnComplete)
{
	const FString Body = SerializeUpdateSend(Type, DataJson, TargetToString(Target), OperationId);
	if (Body.IsEmpty())
	{
		FMultiplayerRoomUpdatesResult Failure;
		Failure.Error = TEXT("data is not a valid JSON object");
		if (OnComplete) OnComplete(Failure);
		return;
	}
	Send(TEXT("POST"), TEXT("core/game_room.php/updates"), Body, PlayerToken,
		[OnComplete = MoveTemp(OnComplete)](const FMultiplayerResponse& Response)
		{
			if (OnComplete) OnComplete(ParseUpdatesSendResponse(Response.Body, Response.HttpStatus));
		});
}

void UMultiplayerSubsystem::PollRoomUpdates(const FString& PlayerToken, EMultiplayerRoomTarget FromPlayers,
	const FString& LastUpdate, TFunction<void(const FMultiplayerRoomPollResult&)> OnComplete)
{
	const FString Body = SerializeUpdatePoll(TargetToString(FromPlayers), LastUpdate);
	Send(TEXT("POST"), TEXT("core/game_room.php/updates/poll"), Body, PlayerToken,
		[OnComplete = MoveTemp(OnComplete)](const FMultiplayerResponse& Response)
		{
			if (OnComplete) OnComplete(ParseRoomPollResponse(Response.Body, Response.HttpStatus));
		});
}

void UMultiplayerSubsystem::MintRealtimeToken(const FString& PlayerToken, const FString& OperationId,
	TFunction<void(const FMultiplayerRealtimeTokenResult&)> OnComplete)
{
	const FString Body = SerializeTokenRequest(OperationId);
	Send(TEXT("POST"), TEXT("module/realtime.php/token"), Body, PlayerToken,
		[OnComplete = MoveTemp(OnComplete)](const FMultiplayerResponse& Response)
		{
			if (OnComplete) OnComplete(ParseTokenResponse(Response.Body, Response.HttpStatus));
		});
}

TSharedPtr<FMultiplayerRealtimeClient> UMultiplayerSubsystem::ConnectRealtime(const FMultiplayerRealtimeTokenResult& TokenResult)
{
	TSharedPtr<FMultiplayerRealtimeClient> Client = MakeShared<FMultiplayerRealtimeClient>();
	Client->Connect(TokenResult.Host, TokenResult.Port, TokenResult.Protocol, TokenResult.Token);
	return Client;
}
