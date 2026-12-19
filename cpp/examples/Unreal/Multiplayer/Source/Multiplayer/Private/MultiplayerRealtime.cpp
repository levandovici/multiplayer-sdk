#include "MultiplayerRealtime.h"

#include "Dom/JsonObject.h"
#include "Serialization/JsonReader.h"
#include "Serialization/JsonSerializer.h"
#include "Serialization/JsonWriter.h"
#include "Policies/CondensedJsonPrintPolicy.h"
#include "WebSocketsModule.h"
#include "IWebSocket.h"
#include "Sockets.h"
#include "SocketSubsystem.h"
#include "IPAddress.h"
#include "Interfaces/IPv4/IPv4Address.h"
#include "Containers/Ticker.h"
#include "Misc/DateTime.h"

namespace
{
	FString SerializeObject(const TSharedPtr<FJsonObject>& Object)
	{
		FString Out;
		const TSharedRef<TJsonWriter<TCHAR, TCondensedJsonPrintPolicy<TCHAR>>> Writer =
			TJsonWriterFactory<TCHAR, TCondensedJsonPrintPolicy<TCHAR>>::Create(&Out);
		FJsonSerializer::Serialize(Object.ToSharedRef(), Writer);
		return Out;
	}

	TSharedPtr<FJsonObject> ParseObject(const FString& Body)
	{
		TSharedPtr<FJsonObject> Object;
		const TSharedRef<TJsonReader<>> Reader = TJsonReaderFactory<>::Create(Body);
		if (!FJsonSerializer::Deserialize(Reader, Object) || !Object.IsValid())
		{
			return nullptr;
		}
		return Object;
	}

	FString OptString(const TSharedPtr<FJsonObject>& Object, const FString& Field)
	{
		if (!Object.IsValid()) return FString();
		FString Out;
		if (Object->TryGetStringField(Field, Out)) return Out;
		return FString();
	}

	int32 OptInt(const TSharedPtr<FJsonObject>& Object, const FString& Field)
	{
		if (!Object.IsValid()) return 0;
		double Value = 0.0;
		if (Object->TryGetNumberField(Field, Value)) return static_cast<int32>(Value);
		return 0;
	}

	int64 NowMs()
	{
		return FDateTime::UtcNow().GetTicks() / ETimespan::TicksPerMillisecond;
	}

	int32 HexValue(TCHAR C)
	{
		if (C >= '0' && C <= '9') return C - '0';
		if (C >= 'a' && C <= 'f') return C - 'a' + 10;
		if (C >= 'A' && C <= 'F') return C - 'A' + 10;
		return -1;
	}
}

namespace MichitaiMultiplayerRealtime
{
	bool UuidToBytes(const FString& Uuid, TArray<uint8>& OutBytes)
	{
		FString Hex;
		Hex.Reserve(32);
		for (const TCHAR C : Uuid)
		{
			if (C == '-') continue;
			if (HexValue(C) < 0) return false;
			Hex.AppendChar(C);
		}
		if (Hex.Len() != 32) return false;
		OutBytes.Reset(16);
		for (int32 i = 0; i < 32; i += 2)
		{
			OutBytes.Add(static_cast<uint8>((HexValue(Hex[i]) << 4) | HexValue(Hex[i + 1])));
		}
		return true;
	}

	TArray<uint8> UdpEncode(uint8 Type, const TArray<uint8>& ConnectionIdBytes, const FString& PayloadJson)
	{
		TArray<uint8> Out;
		if (ConnectionIdBytes.Num() != 16) return Out;
		const FTCHARToUTF8 Converted(*PayloadJson);
		Out.Reserve(Mur1HeaderBytes + Converted.Length());
		// 'MUR1' big-endian.
		Out.Add('M'); Out.Add('U'); Out.Add('R'); Out.Add('1');
		Out.Add(Type);
		Out.Append(ConnectionIdBytes);
		Out.Append(reinterpret_cast<const uint8*>(Converted.Get()), Converted.Length());
		return Out;
	}

	bool UdpDecode(const TArray<uint8>& Datagram, uint8& OutType, FString& OutConnectionId, FString& OutPayloadJson)
	{
		if (Datagram.Num() < Mur1HeaderBytes) return false;
		if (Datagram[0] != 'M' || Datagram[1] != 'U' || Datagram[2] != 'R' || Datagram[3] != '1') return false;
		OutType = Datagram[4];
		static const TCHAR* Digits = TEXT("0123456789abcdef");
		FString Hex;
		Hex.Reserve(32);
		for (int32 i = 5; i < Mur1HeaderBytes; i++)
		{
			Hex.AppendChar(Digits[(Datagram[i] >> 4) & 0xf]);
			Hex.AppendChar(Digits[Datagram[i] & 0xf]);
		}
		OutConnectionId = Hex.Left(8) + TEXT("-") + Hex.Mid(8, 4) + TEXT("-") + Hex.Mid(12, 4)
			+ TEXT("-") + Hex.Mid(16, 4) + TEXT("-") + Hex.Mid(20);
		if (Datagram.Num() > Mur1HeaderBytes)
		{
			const UTF8CHAR* Start = reinterpret_cast<const UTF8CHAR*>(Datagram.GetData() + Mur1HeaderBytes);
			const int32 Length = Datagram.Num() - Mur1HeaderBytes;
			const FUTF8ToTCHAR Converted(Start, Length);
			OutPayloadJson.Reset(Converted.Length());
			OutPayloadJson.AppendChars(Converted.Get(), Converted.Length());
		}
		else
		{
			OutPayloadJson.Reset();
		}
		return true;
	}

	FMultiplayerRealtimeTokenResult ParseTokenResponse(const FString& Body, int32 HttpStatus)
	{
		FMultiplayerRealtimeTokenResult Result;
		Result.HttpStatus = HttpStatus;
		const TSharedPtr<FJsonObject> Object = ParseObject(Body);
		if (!Object.IsValid())
		{
			Result.Error = TEXT("invalid response");
			return Result;
		}
		Object->TryGetBoolField(TEXT("success"), Result.bSuccess);
		FString Error;
		if (Object->TryGetStringField(TEXT("error"), Error)) Result.Error = Error;
		Result.Token = OptString(Object, TEXT("token"));
		Result.ResumeToken = OptString(Object, TEXT("resume_token"));

		const TSharedPtr<FJsonObject>* Server = nullptr;
		if (Object->TryGetObjectField(TEXT("realtime_server"), Server) && Server != nullptr && (*Server).IsValid())
		{
			Result.Host = OptString(*Server, TEXT("host"));
			Result.Port = OptInt(*Server, TEXT("port"));
			Result.Protocol = OptString(*Server, TEXT("protocol"));
			Result.UdpPort = OptInt(*Server, TEXT("udp_port"));
		}
		const TSharedPtr<FJsonObject>* Player = nullptr;
		if (Object->TryGetObjectField(TEXT("player_info"), Player) && Player != nullptr && (*Player).IsValid())
		{
			Result.RoomId = OptString(*Player, TEXT("room_id"));
			bool bHost = false;
			if ((*Player)->TryGetBoolField(TEXT("is_host"), bHost)) Result.bIsHost = bHost;
			Result.PlayerId = OptInt(*Player, TEXT("player_id"));
		}
		return Result;
	}

	FString SerializeTokenRequest(const FString& OperationId)
	{
		if (OperationId.IsEmpty()) return TEXT("{}");
		TSharedPtr<FJsonObject> Object = MakeShared<FJsonObject>();
		Object->SetStringField(TEXT("operation_id"), OperationId);
		return SerializeObject(Object);
	}
}

// ---------------------------------------------------------------- client

FMultiplayerRealtimeClient::FMultiplayerRealtimeClient() = default;

FMultiplayerRealtimeClient::~FMultiplayerRealtimeClient()
{
	Close();
}

void FMultiplayerRealtimeClient::Connect(const FString& Host, int32 Port, const FString& Protocol, const FString& Token)
{
	if (Socket.IsValid() || bClosed)
	{
		Close();
		bClosed = false;
	}

	UdpHost = Host;
	const FString Scheme = Protocol.IsEmpty() ? TEXT("ws") : Protocol;
	const FString Url = FString::Printf(TEXT("%s://%s:%d/?client=json"), *Scheme, *Host, Port);
	TMap<FString, FString> Headers;
	Headers.Add(TEXT("X-Realtime-Token"), Token);

	TSharedPtr<FMultiplayerRealtimeClient> Self = AsShared();
	TWeakPtr<FMultiplayerRealtimeClient> WeakSelf(Self);

	Socket = FWebSocketsModule::Get().CreateWebSocket(Url, FString(), Headers);
	Socket->OnConnected().AddLambda([WeakSelf]()
	{
		// The server `connected` envelope follows as the first message.
	});
	Socket->OnConnectionError().AddLambda([WeakSelf](const FString& Error)
	{
		if (const TSharedPtr<FMultiplayerRealtimeClient> Pinned = WeakSelf.Pin())
		{
			Pinned->OnError.ExecuteIfBound(Error);
		}
	});
	Socket->OnClosed().AddLambda([WeakSelf](int32 StatusCode, const FString& Reason, bool bWasClean)
	{
		if (const TSharedPtr<FMultiplayerRealtimeClient> Pinned = WeakSelf.Pin())
		{
			Pinned->OnClosed.ExecuteIfBound(StatusCode, Reason);
		}
	});
	Socket->OnMessage().AddLambda([WeakSelf](const FString& Message)
	{
		if (const TSharedPtr<FMultiplayerRealtimeClient> Pinned = WeakSelf.Pin())
		{
			Pinned->HandleSocketMessage(Message);
		}
	});
	Socket->Connect();

	TickerHandle = FTSTicker::GetCoreTicker().AddTicker(
		TEXT("MultiplayerRealtimeClient"), 0.0f,
		[WeakSelf](float DeltaTime)
		{
			if (const TSharedPtr<FMultiplayerRealtimeClient> Pinned = WeakSelf.Pin())
			{
				return Pinned->TickClient(DeltaTime);
			}
			return false;
		});
}

void FMultiplayerRealtimeClient::Close()
{
	if (bClosed) return;
	bClosed = true;

	if (TickerHandle.IsValid())
	{
		FTSTicker::GetCoreTicker().RemoveTicker(TickerHandle);
		TickerHandle.Reset();
	}

	// Retire the server-side binding before dropping the lane so delayed
	// datagrams cannot resurrect it.
	if (Socket.IsValid() && Socket->IsConnected() && bUdpBound && ActiveBindId > 0)
	{
		TSharedPtr<FJsonObject> Release = MakeShared<FJsonObject>();
		Release->SetStringField(TEXT("type"), TEXT("udp_release"));
		Release->SetNumberField(TEXT("bind_id"), ActiveBindId);
		Socket->Send(SerializeObject(Release));
	}
	ShutdownUdp();
	if (Socket.IsValid())
	{
		Socket->Close();
		Socket.Reset();
	}
}

bool FMultiplayerRealtimeClient::TickClient(float DeltaTime)
{
	if (bClosed) return false;

	HeartbeatElapsed += DeltaTime;
	if (HeartbeatElapsed >= 20.f)
	{
		HeartbeatElapsed = 0.f;
		if (Socket.IsValid() && Socket->IsConnected())
		{
			TSharedPtr<FJsonObject> Heartbeat = MakeShared<FJsonObject>();
			Heartbeat->SetStringField(TEXT("type"), TEXT("heartbeat"));
			Socket->Send(SerializeObject(Heartbeat));
		}
	}

	if (UdpSocket != nullptr)
	{
		PollUdp();
		PingElapsed += DeltaTime;
		if (PingElapsed >= 5.f)
		{
			PingElapsed = 0.f;
			SendUdpPing();
		}
	}
	return true;
}

void FMultiplayerRealtimeClient::HandleSocketMessage(const FString& Message)
{
	const TSharedPtr<FJsonObject> Object = ParseObject(Message);
	if (!Object.IsValid()) return;
	const FString Type = OptString(Object, TEXT("type"));

	if (Type == TEXT("connected"))
	{
		const TSharedPtr<FJsonObject>* Data = nullptr;
		if (Object->TryGetObjectField(TEXT("data"), Data) && Data != nullptr && (*Data).IsValid())
		{
			FMultiplayerRealtimeConnectedInfo Info;
			Info.ConnectionId = OptString(*Data, TEXT("connection_id"));
			Info.PlayerId = OptInt(*Data, TEXT("player_id"));
			Info.PlayerName = OptString(*Data, TEXT("player_name"));
			Info.RoomId = OptString(*Data, TEXT("room_id"));
			bool bUdp = false;
			if ((*Data)->TryGetBoolField(TEXT("udp_enabled"), bUdp)) Info.bUdpEnabled = bUdp;
			Info.UdpPort = OptInt(*Data, TEXT("udp_port"));
			bool bRelease = false;
			if ((*Data)->TryGetBoolField(TEXT("udp_release"), bRelease)) Info.bUdpRelease = bRelease;

			ConnectionId = Info.ConnectionId;
			MichitaiMultiplayerRealtime::UuidToBytes(ConnectionId, ConnectionIdBytes);
			if (Info.bUdpEnabled && Info.UdpPort > 0)
			{
				UdpPort = Info.UdpPort;
				StartUdpLane();
			}
			OnConnected.ExecuteIfBound(Info);
		}
		return;
	}
	if (Type == TEXT("receive"))
	{
		FMultiplayerRealtimeSender Sender;
		const TSharedPtr<FJsonObject>* SenderObject = nullptr;
		if (Object->TryGetObjectField(TEXT("sender"), SenderObject) && SenderObject != nullptr && (*SenderObject).IsValid())
		{
			Sender.PlayerId = OptInt(*SenderObject, TEXT("game_player_id"));
			Sender.PlayerName = OptString(*SenderObject, TEXT("player_name"));
			bool bHost = false;
			if ((*SenderObject)->TryGetBoolField(TEXT("is_host"), bHost)) Sender.bIsHost = bHost;
		}
		FString DataJson;
		const TSharedPtr<FJsonObject>* Data = nullptr;
		if (Object->TryGetObjectField(TEXT("data"), Data) && Data != nullptr && (*Data).IsValid())
		{
			DataJson = SerializeObject(*Data);
		}
		const int32 Seq = OptInt(Object, TEXT("seq"));
		OnReceive.ExecuteIfBound(OptString(Object, TEXT("command")), DataJson, Sender, Seq);
		return;
	}
	if (Type == TEXT("sent"))
	{
		OnSent.ExecuteIfBound(OptString(Object, TEXT("command")), OptInt(Object, TEXT("target_count")));
		return;
	}
	if (Type == TEXT("error"))
	{
		const TSharedPtr<FJsonObject>* Data = nullptr;
		FString MessageText;
		if (Object->TryGetObjectField(TEXT("data"), Data) && Data != nullptr && (*Data).IsValid())
		{
			MessageText = OptString(*Data, TEXT("message"));
		}
		OnError.ExecuteIfBound(MessageText.IsEmpty() ? TEXT("realtime error") : MessageText);
		return;
	}
	// heartbeat_ack and unknown types need no handling.
}

void FMultiplayerRealtimeClient::SendReliable(const FString& Command, const FString& DataJson, const FString& Target)
{
	TSharedPtr<FJsonObject> Envelope = MakeShared<FJsonObject>();
	Envelope->SetStringField(TEXT("type"), TEXT("send"));
	Envelope->SetStringField(TEXT("command"), Command);
	const TSharedPtr<FJsonObject> Data = ParseObject(DataJson);
	Envelope->SetObjectField(TEXT("data"), Data.IsValid() ? Data : MakeShared<FJsonObject>());
	Envelope->SetStringField(TEXT("target"), Target.IsEmpty() ? TEXT("all") : Target);
	SendEnvelope(Envelope, false);
}

void FMultiplayerRealtimeClient::SendUnreliable(const FString& Command, const FString& DataJson, const FString& Target, int32 Seq)
{
	TSharedPtr<FJsonObject> Envelope = MakeShared<FJsonObject>();
	Envelope->SetStringField(TEXT("type"), TEXT("send"));
	Envelope->SetStringField(TEXT("command"), Command);
	const TSharedPtr<FJsonObject> Data = ParseObject(DataJson);
	Envelope->SetObjectField(TEXT("data"), Data.IsValid() ? Data : MakeShared<FJsonObject>());
	Envelope->SetStringField(TEXT("target"), Target.IsEmpty() ? TEXT("all") : Target);
	if (Seq > 0)
	{
		Envelope->SetNumberField(TEXT("seq"), Seq);
	}
	SendEnvelope(Envelope, true);
}

void FMultiplayerRealtimeClient::SendEnvelope(const TSharedPtr<FJsonObject>& Envelope, bool bPreferUdp)
{
	const FString Text = SerializeObject(Envelope);
	if (bPreferUdp && bUdpBound)
	{
		// The 1,400 byte envelope ceiling includes the 21-byte MUR1 header —
		// oversized envelopes fall back to the reliable lane per protocol.
		const FTCHARToUTF8 Converted(*Text);
		if (Converted.Length() + MichitaiMultiplayerRealtime::Mur1HeaderBytes <= 1400)
		{
			SendUdpDatagram(MichitaiMultiplayerRealtime::Mur1Msg, Text);
			return;
		}
	}
	if (Socket.IsValid() && Socket->IsConnected())
	{
		Socket->Send(Text);
	}
}

void FMultiplayerRealtimeClient::StartUdpLane()
{
	// The lane starts after the first udp-capable connected envelope; the
	// pilot harness passes the endpoint through the token response host.
	if (UdpSocket != nullptr || UdpHost.IsEmpty() || UdpPort <= 0 || ConnectionIdBytes.Num() != 16) return;

	ISocketSubsystem* Subsystem = ISocketSubsystem::Get(PLATFORM_SOCKETSUBSYSTEM);
	if (Subsystem == nullptr) return;

	UdpSocket = Subsystem->CreateSocket(NAME_DGram, TEXT("MultiplayerRealtimeUdp"), true);
	if (UdpSocket == nullptr) return;

	TSharedRef<FInternetAddr> LocalAddr = Subsystem->CreateInternetAddr();
	LocalAddr->SetAnyAddress();
	LocalAddr->SetPort(0);
	if (!UdpSocket->Bind(*LocalAddr))
	{
		ShutdownUdp();
		return;
	}
	UdpSocket->SetNonBlocking(true);

	ActiveBindId = NextBindId++;
	TSharedPtr<FJsonObject> Bind = MakeShared<FJsonObject>();
	Bind->SetNumberField(TEXT("bind_id"), ActiveBindId);
	SendUdpDatagram(MichitaiMultiplayerRealtime::Mur1Bind, SerializeObject(Bind));
}

void FMultiplayerRealtimeClient::SendUdpDatagram(uint8 Type, const FString& PayloadJson)
{
	if (UdpSocket == nullptr || UdpHost.IsEmpty() || UdpPort <= 0) return;
	const TArray<uint8> Datagram = MichitaiMultiplayerRealtime::UdpEncode(Type, ConnectionIdBytes, PayloadJson);
	if (Datagram.Num() == 0) return;

	ISocketSubsystem* Subsystem = ISocketSubsystem::Get(PLATFORM_SOCKETSUBSYSTEM);
	TSharedPtr<FInternetAddr> Destination = Subsystem->GetAddressFromString(UdpHost);
	if (!Destination.IsValid()) return;
	Destination->SetPort(UdpPort);

	int32 BytesSent = 0;
	UdpSocket->SendTo(Datagram.GetData(), Datagram.Num(), BytesSent, *Destination);
}

void FMultiplayerRealtimeClient::PollUdp()
{
	if (UdpSocket == nullptr) return;
	uint8 Buffer[2048];
	for (int32 Budget = 0; Budget < 32; Budget++)
	{
		int32 BytesRead = 0;
		TSharedRef<FInternetAddr> Source = ISocketSubsystem::Get(PLATFORM_SOCKETSUBSYSTEM)->CreateInternetAddr();
		if (!UdpSocket->RecvFrom(Buffer, sizeof(Buffer), BytesRead, *Source) || BytesRead <= 0)
		{
			break;
		}
		TArray<uint8> Datagram(Buffer, BytesRead);
		uint8 Type = 0;
		FString DatagramConnectionId;
		FString PayloadJson;
		if (!MichitaiMultiplayerRealtime::UdpDecode(Datagram, Type, DatagramConnectionId, PayloadJson)) continue;

		if (Type == MichitaiMultiplayerRealtime::Mur1BindAck)
		{
			const TSharedPtr<FJsonObject> Payload = ParseObject(PayloadJson);
			bool bOk = false;
			if (Payload.IsValid() && Payload->TryGetBoolField(TEXT("ok"), bOk) && bOk)
			{
				bUdpBound = true;
				OnUdpReady.ExecuteIfBound(true);
			}
			else
			{
				OnUdpReady.ExecuteIfBound(false);
			}
			continue;
		}
		if (Type == MichitaiMultiplayerRealtime::Mur1Pong)
		{
			const TSharedPtr<FJsonObject> Payload = ParseObject(PayloadJson);
			if (Payload.IsValid() && LastPingSentMs >= 0)
			{
				UdpRttMs = static_cast<int32>(NowMs() - LastPingSentMs);
			}
			continue;
		}
		if (Type == MichitaiMultiplayerRealtime::Mur1Msg)
		{
			HandleSocketMessage(PayloadJson);
			continue;
		}
	}
}

void FMultiplayerRealtimeClient::SendUdpPing()
{
	if (UdpSocket == nullptr || !bUdpBound) return;
	LastPingSentMs = static_cast<int32>(NowMs() & 0x7fffffff);
	TSharedPtr<FJsonObject> Ping = MakeShared<FJsonObject>();
	Ping->SetNumberField(TEXT("t"), LastPingSentMs);
	SendUdpDatagram(MichitaiMultiplayerRealtime::Mur1Ping, SerializeObject(Ping));
}

void FMultiplayerRealtimeClient::ShutdownUdp()
{
	if (UdpSocket != nullptr)
	{
		UdpSocket->Close();
		ISocketSubsystem::Get(PLATFORM_SOCKETSUBSYSTEM)->DestroySocket(UdpSocket);
		UdpSocket = nullptr;
	}
	bUdpBound = false;
}
