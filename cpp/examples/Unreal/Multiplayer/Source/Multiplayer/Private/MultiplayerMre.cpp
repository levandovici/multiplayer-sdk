#include "MultiplayerMre.h"
#include <cstring>
#include "Interfaces/IPluginManager.h"
#include "Misc/Base64.h"
#include "Misc/Paths.h"
#include "Serialization/JsonSerializer.h"

namespace
{
struct FMreBridge
{
    int32 (*Version)() = nullptr;
    int32 (*TCPVersion)() = nullptr;
    uint64 (*Start)(const char*) = nullptr;
    int32 (*Poll)(uint64, char*, int32) = nullptr;
    int32 (*Send)(uint64, int32, uint32, uint32, const uint8*, int32) = nullptr;
    void (*Close)(uint64) = nullptr;
    bool bReady = false;

    FMreBridge()
    {
#if PLATFORM_WINDOWS && defined(_M_X64)
        const auto Plugin = IPluginManager::Get().FindPlugin(TEXT("Multiplayer"));
        if (!Plugin) return;
        const FString Path = FPaths::ConvertRelativePathToFull(Plugin->GetBaseDir() / TEXT("Binaries/Win64/michitai_mre.dll"));
        if (!FPaths::FileExists(Path)) return;
        // The Go runtime pins itself at MreVersion and cannot be unloaded.
        void* Dll = FPlatformProcess::GetDllHandle(*Path);
        if (!Dll) return;
        Version = reinterpret_cast<decltype(Version)>(FPlatformProcess::GetDllExport(Dll, TEXT("MreVersion")));
        TCPVersion = reinterpret_cast<decltype(TCPVersion)>(FPlatformProcess::GetDllExport(Dll, TEXT("MreTCPVersion")));
        Start = reinterpret_cast<decltype(Start)>(FPlatformProcess::GetDllExport(Dll, TEXT("MreStart")));
        Poll = reinterpret_cast<decltype(Poll)>(FPlatformProcess::GetDllExport(Dll, TEXT("MrePoll")));
        Send = reinterpret_cast<decltype(Send)>(FPlatformProcess::GetDllExport(Dll, TEXT("MreSend")));
        Close = reinterpret_cast<decltype(Close)>(FPlatformProcess::GetDllExport(Dll, TEXT("MreClose")));
        bReady = Version && Version() == 1 && Start && Poll && Send && Close;
#endif
    }
};

const FMreBridge& Bridge()
{
    static FMreBridge Instance;
    return Instance;
}
}

bool UMultiplayerMre::Available()
{
    return IsInGameThread() && Bridge().bReady;
}

bool UMultiplayerMre::TcpAvailable()
{
    return Available() && Bridge().TCPVersion && Bridge().TCPVersion() == 1;
}

bool UMultiplayerMre::Connect(const FMultiplayerMrePlacement& Home, const FString& Ticket)
{
    if (Home.bTcpTls && !TcpAvailable()) return false;
    if (!Available() || bShutdown || Handle || bAdmitted || bLost || !Home.Epoch ||
        Home.Address.IsEmpty() || Home.Room.IsEmpty() || Home.Server.IsEmpty()) return false;
    Placement = Home;
    return Start(Ticket);
}

bool UMultiplayerMre::Resume(const FString& FreshTicket)
{
    return Available() && !bShutdown && !Handle && bAdmitted && !bLost && Start(FreshTicket);
}

bool UMultiplayerMre::Start(const FString& Ticket)
{
    if (Ticket.IsEmpty()) return false;
    FString Config;
    auto Writer = TJsonWriterFactory<>::Create(&Config);
    Writer->WriteObjectStart();
    Writer->WriteValue(TEXT("Address"), Placement.Address);
    Writer->WriteValue(TEXT("Profile"), FString(Placement.bTcpTls ? TEXT("tcp_tls") : TEXT("quic")));
    Writer->WriteValue(TEXT("Room"), Placement.Room);
    Writer->WriteValue(TEXT("Server"), Placement.Server);
    Writer->WriteValue(TEXT("Epoch"), Placement.Epoch);
    Writer->WriteValue(TEXT("RootPEM"), Placement.RootPEM);
    Writer->WriteValue(TEXT("Cursor"), Cursor);
    Writer->WriteValue(TEXT("Ticket"), Ticket);
    Writer->WriteObjectEnd();
    if (!Writer->Close()) return false;
    Handle = Bridge().Start(TCHAR_TO_UTF8(*Config));
    if (Handle) LastStatus = TEXT("connecting");
    return Handle != 0;
}

void UMultiplayerMre::Suspend()
{
    if (!IsInGameThread()) return;
    CloseHandle();
    Notify(TEXT("suspended"));
}

void UMultiplayerMre::CloseHandle()
{
    if (!IsInGameThread()) return;
    if (Handle) Bridge().Close(Handle);
    Handle = 0;
    bConnected = false;
}

void UMultiplayerMre::ResetMatch()
{
    if (!IsInGameThread()) return;
    CloseHandle();
    History.Reset();
    Unconfirmed = {};
    bCommandPending = false;
    Evicted = -1;
    Placement = {};
    bAdmitted = bLost = false;
    Cursor = Sequence = 0;
    Notify(TEXT("idle"));
}

void UMultiplayerMre::Deinitialize()
{
    bShutdown = true;
    ResetMatch();
    OnStatus.Clear();
    OnMessage.Clear();
    Super::Deinitialize();
}

void UMultiplayerMre::Fail(const FString& Reason)
{
    CloseHandle();
    bLost = Reason == TEXT("state_lost") || Reason == TEXT("session_lost");
    Notify(Reason);
    OnStatus.Broadcast(Reason);
}

bool UMultiplayerMre::Send(bool bReliable, uint32 Frame, TConstArrayView<uint8> Data)
{
    if (!IsInGameThread() || !bConnected || Data.Num() > 1024) return false;
    if (Placement.bTcpTls && (!bReliable || bCommandPending)) return false;
    if (!Bridge().Send(Handle, bReliable ? 1 : 2, Sequence + 1, Frame, Data.GetData(), Data.Num())) return false;
    ++Sequence;
    if (Placement.bTcpTls)
    {
        Unconfirmed.Frame = Frame;
        Unconfirmed.Data.Reset();
        Unconfirmed.Data.Append(Data.GetData(), Data.Num());
        bCommandPending = true;
    }
    return true;
}

TStatId UMultiplayerMre::GetStatId() const
{
    RETURN_QUICK_DECLARE_CYCLE_STAT(UMultiplayerMre, STATGROUP_Tickables);
}

void UMultiplayerMre::Tick(float)
{
    const uint64 Current = Handle;
    for (int32 Index = 0; Current && Current == Handle && Index < 64; ++Index)
    {
        char Buffer[8192];
        const int32 Size = Bridge().Poll(Current, Buffer, sizeof(Buffer));
        if (!Size) return;
        if (Size < 0 || Size > 8192 || std::memchr(Buffer, 0, Size)) return Fail(TEXT("protocol"));
        const FUTF8ToTCHAR Text(Buffer, Size);
        Receive(FString(Text.Length(), Text.Get()));
    }
}

void UMultiplayerMre::Receive(const FString& Json)
{
    TSharedPtr<FJsonObject> Event;
    FString Kind;
    if (!FJsonSerializer::Deserialize(TJsonReaderFactory<>::Create(Json), Event,
        FJsonSerializer::EFlags::StoreNumbersAsStrings) || !Event ||
        !Event->TryGetStringField(TEXT("Kind"), Kind)) return Fail(TEXT("protocol"));

    if (Kind == TEXT("closed"))
    {
        FString Reason;
        if (!Event->TryGetStringField(TEXT("Reason"), Reason) || Reason.IsEmpty()) Reason = TEXT("connection");
        return Fail(Reason);
    }
    if (!bConnected && Kind == TEXT("connected"))
    {
        if (bCommandPending && !Bridge().Send(Handle, 1, Sequence, Unconfirmed.Frame,
            Unconfirmed.Data.GetData(), Unconfirmed.Data.Num())) return Fail(TEXT("overflow"));
        bConnected = bAdmitted = true;
        Notify(Kind);
        OnStatus.Broadcast(Kind);
        return;
    }
    if (Kind == TEXT("command_ack"))
    {
        uint32 Id = 0;
        if (!bConnected || !bCommandPending || !Event->TryGetNumberField(TEXT("Sequence"), Id) || Id != Sequence)
            return Fail(TEXT("protocol"));
        bCommandPending = false;
        Unconfirmed = {};
        return;
    }
    FMultiplayerMreMessage Message;
    Message.bReliable = Kind == TEXT("reliable");
    if (!bConnected || (!Message.bReliable && Kind != TEXT("input"))) return Fail(TEXT("protocol"));

    // Preserve uint64 player IDs without a round-trip through double.
    auto ReadUInt = [&Event](const TCHAR* Key, auto& Value)
    {
        FString Raw;
        return Event->HasTypedField<EJson::Number>(Key) && Event->TryGetStringField(Key, Raw)
            && LexTryParseString(Value, *Raw) && LexToString(Value) == Raw;
    };
    if (!ReadUInt(TEXT("Sender"), Message.Sender) || !ReadUInt(TEXT("Sequence"), Message.Sequence)
        || !ReadUInt(TEXT("Tick"), Message.Tick)) return Fail(TEXT("protocol"));

    FString Encoded;
    if (!Event->HasTypedField<EJson::Null>(TEXT("Data")) &&
        (!Event->HasTypedField<EJson::String>(TEXT("Data")) || !Event->TryGetStringField(TEXT("Data"), Encoded)
        || Encoded.Len() > 1368 || (!Encoded.IsEmpty() && (!FBase64::Decode(Encoded, Message.Data)
        || Message.Data.Num() > 1024 || FBase64::Encode(Message.Data) != Encoded)))) return Fail(TEXT("protocol"));

    if (Message.bReliable && Message.Sequence != Cursor + 1) return Fail(TEXT("state_lost"));
    const uint64 Current = Handle;
    if (Message.bReliable) Cursor = Message.Sequence;
    if (PacketReceived.IsBound())
    {
        FMrePacket Packet;
        Packet.Sender = LexToString(Message.Sender);
        Packet.Sequence = Message.Sequence;
        Packet.Frame = Message.Tick;
        Packet.bReliable = Message.bReliable;
        Packet.Data = Message.Data;
        PacketReceived.Broadcast(Packet);
    }
    OnMessage.Broadcast(Message);
    if (Message.bReliable && Current && Current == Handle && !Bridge().Send(Current, 0, Cursor, 0, nullptr, 0))
        Fail(TEXT("overflow"));
}
