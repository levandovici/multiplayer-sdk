// Realtime lane: WebSocket control channel plus MUR1 UDP unreliable channel.
// The wire protocol mirrors the JavaScript SDK exactly — flat top-level JSON
// envelopes over the engine WebSockets module, and 21-byte-header datagrams
// for the UDP lane. Token minting goes through REST; room membership is a
// REST concern and never a socket message. This is a preview implementation:
// reconnection is caller-driven (Close + Connect with a fresh token) rather
// than the bounded resume machinery the JavaScript client carries.

#pragma once

#include "CoreMinimal.h"
#include "MultiplayerRealtime.generated.h"

/** Result of POST /api/module/realtime.php/token. */
USTRUCT(BlueprintType)
struct MULTIPLAYER_API FMultiplayerRealtimeTokenResult
{
	GENERATED_BODY()

	UPROPERTY(BlueprintReadOnly, Category = "Multiplayer") bool bSuccess = false;
	UPROPERTY(BlueprintReadOnly, Category = "Multiplayer") FString Error;
	UPROPERTY(BlueprintReadOnly, Category = "Multiplayer") int32 HttpStatus = 0;
	UPROPERTY(BlueprintReadOnly, Category = "Multiplayer") FString Token;
	UPROPERTY(BlueprintReadOnly, Category = "Multiplayer") FString Host;
	UPROPERTY(BlueprintReadOnly, Category = "Multiplayer") int32 Port = 0;
	/** "ws" or "wss". */
	UPROPERTY(BlueprintReadOnly, Category = "Multiplayer") FString Protocol;
	UPROPERTY(BlueprintReadOnly, Category = "Multiplayer") int32 UdpPort = 0;
	/** Scoped recovery credential — persist it beside the player token. */
	UPROPERTY(BlueprintReadOnly, Category = "Multiplayer") FString ResumeToken;
	UPROPERTY(BlueprintReadOnly, Category = "Multiplayer") FString RoomId;
	UPROPERTY(BlueprintReadOnly, Category = "Multiplayer") bool bIsHost = false;
	UPROPERTY(BlueprintReadOnly, Category = "Multiplayer") int32 PlayerId = 0;
};

namespace MichitaiMultiplayerRealtime
{
	MULTIPLAYER_API FMultiplayerRealtimeTokenResult ParseTokenResponse(const FString& Body, int32 HttpStatus);
	MULTIPLAYER_API FString SerializeTokenRequest(const FString& OperationId);
}

/** Sender identity attached to a received realtime message. */
struct MULTIPLAYER_API FMultiplayerRealtimeSender
{
	int32 PlayerId = 0;
	FString PlayerName;
	bool bIsHost = false;
};

/** Summary of the server `connected` envelope. */
struct MULTIPLAYER_API FMultiplayerRealtimeConnectedInfo
{
	FString ConnectionId;
	int32 PlayerId = 0;
	FString PlayerName;
	FString RoomId;
	bool bUdpEnabled = false;
	int32 UdpPort = 0;
	bool bUdpRelease = false;
};

class IWebSocket;
class FSocket;

/**
 * One room realtime connection. Not a UObject — hold it in a TSharedPtr and
 * call Close when done; all events arrive on the game thread. Create through
 * UMultiplayerSubsystem::ConnectRealtime or directly with MakeShared.
 *
 * UDP lane lifecycle: after the server `connected` envelope advertises
 * udp_enabled, the client creates a datagram socket, sends BIND with the
 * connection id and starts answering traffic once BIND_ACK arrives. MSG
 * datagrams carry the same envelope shapes as the socket. PING/PONG runs as
 * NAT keepalive. The implementation polls the socket from the engine ticker,
 * which adds at most one frame of latency — honest preview tradeoff documented
 * in the README; a dedicated receive thread is future work.
 */
class MULTIPLAYER_API FMultiplayerRealtimeClient : public TSharedFromThis<FMultiplayerRealtimeClient>
{
public:
	FMultiplayerRealtimeClient();
	~FMultiplayerRealtimeClient();

	DECLARE_DELEGATE_OneParam(FOnRealtimeConnected, const FMultiplayerRealtimeConnectedInfo&);
	DECLARE_DELEGATE_FourParams(FOnRealtimeReceive, const FString& /*Command*/, const FString& /*DataJson*/, const FMultiplayerRealtimeSender& /*Sender*/, int32 /*Seq*/);
	DECLARE_DELEGATE_TwoParams(FOnRealtimeSent, const FString& /*Command*/, int32 /*TargetCount*/);
	DECLARE_DELEGATE_OneParam(FOnRealtimeError, const FString& /*Error*/);
	DECLARE_DELEGATE_TwoParams(FOnRealtimeClosed, int32 /*Code*/, const FString& /*Reason*/);
	DECLARE_DELEGATE_OneParam(FOnRealtimeUdpReady, bool /*bBound*/);

	FOnRealtimeConnected OnConnected;
	FOnRealtimeReceive OnReceive;
	FOnRealtimeSent OnSent;
	FOnRealtimeError OnError;
	FOnRealtimeClosed OnClosed;
	FOnRealtimeUdpReady OnUdpReady;

	/** Connects the WebSocket lane. Protocol is "ws" or "wss". */
	void Connect(const FString& Host, int32 Port, const FString& Protocol, const FString& Token);

	/** Reliable send over the WebSocket lane. Target is all|host|others|specific. */
	void SendReliable(const FString& Command, const FString& DataJson, const FString& Target);

	/** Unreliable send: UDP when bound, WebSocket fallback otherwise. Seq is the
	 *  latest-wins sequence stamp receivers use to drop stale traffic. */
	void SendUnreliable(const FString& Command, const FString& DataJson, const FString& Target, int32 Seq);

	/** True after BIND_ACK — unreliable traffic actually flows over UDP. */
	bool IsUdpBound() const { return bUdpBound; }

	/** Latest measured UDP round-trip in milliseconds; -1 before the first pong. */
	int32 GetUdpRttMs() const { return UdpRttMs; }

	void Close();

private:
	void HandleSocketMessage(const FString& Message);
	void SendEnvelope(const TSharedPtr<class FJsonObject>& Envelope, bool bPreferUdp);
	void SendUdpDatagram(uint8 Type, const FString& PayloadJson);
	void StartUdpLane();
	void PollUdp();
	void SendUdpPing();
	bool TickClient(float DeltaTime);
	void ShutdownUdp();

	TSharedPtr<IWebSocket> Socket;
	FSocket* UdpSocket = nullptr;
	FTSTicker::FDelegateHandle TickerHandle;
	FString ConnectionId;
	TArray<uint8> ConnectionIdBytes;
	FString UdpHost;
	int32 UdpPort = 0;
	bool bUdpBound = false;
	bool bClosed = false;
	float HeartbeatElapsed = 0.f;
	float PingElapsed = 0.f;
	int32 LastPingSentMs = -1;
	int32 UdpRttMs = -1;
	int32 NextBindId = 1;
	int32 ActiveBindId = 0;
};

/** MUR1 codec exposed for the automation spec. */
namespace MichitaiMultiplayerRealtime
{
	inline constexpr int32 Mur1HeaderBytes = 21;
	inline constexpr uint8 Mur1Bind = 1;
	inline constexpr uint8 Mur1BindAck = 2;
	inline constexpr uint8 Mur1Msg = 3;
	inline constexpr uint8 Mur1Ping = 4;
	inline constexpr uint8 Mur1Pong = 5;

	/** Hex-decodes a hyphenated UUID into its 16 raw bytes; false when malformed. */
	MULTIPLAYER_API bool UuidToBytes(const FString& Uuid, TArray<uint8>& OutBytes);
	/** Encodes one datagram: magic, type, connection id, UTF-8 JSON payload. */
	MULTIPLAYER_API TArray<uint8> UdpEncode(uint8 Type, const TArray<uint8>& ConnectionIdBytes, const FString& PayloadJson);
	/** Decodes one datagram. Payload stays raw UTF-8 text; false when malformed. */
	MULTIPLAYER_API bool UdpDecode(const TArray<uint8>& Datagram, uint8& OutType, FString& OutConnectionId, FString& OutPayloadJson);
}
