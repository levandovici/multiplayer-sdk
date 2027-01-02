#include "MultiplayerSubsystem.h"
#include "MultiplayerMre.h"
#include "Serialization/JsonSerializer.h"

namespace
{
bool SupportsMre(const FString& Body, const FString& Region)
{
    TSharedPtr<FJsonObject> Root;
    const TSharedPtr<FJsonObject>* Features = nullptr;
    const TSharedPtr<FJsonObject>* Mre = nullptr;
    const TArray<TSharedPtr<FJsonValue>>* Protocols = nullptr;
    TArray<FString> Regions, Modes;
    bool bSuccess = false;
    double Schema = 0;
    if (!FJsonSerializer::Deserialize(TJsonReaderFactory<>::Create(Body), Root) || !Root ||
        !Root->TryGetBoolField(TEXT("success"), bSuccess) || !bSuccess ||
        !Root->TryGetNumberField(TEXT("schema"), Schema) || Schema != 1 ||
        !Root->TryGetObjectField(TEXT("features"), Features) || !(*Features)->TryGetObjectField(TEXT("mre"), Mre) ||
        !(*Mre)->TryGetNumberField(TEXT("schema"), Schema) || Schema != 1 ||
        !(*Mre)->TryGetStringArrayField(TEXT("regions"), Regions) || !Regions.Contains(Region) ||
        !(*Mre)->TryGetStringArrayField(TEXT("modes"), Modes) || !Modes.Contains(TEXT("private")) ||
        !(*Mre)->TryGetArrayField(TEXT("protocols"), Protocols)) return false;
    return Protocols->ContainsByPredicate([](const TSharedPtr<FJsonValue>& V)
    {
        return V && V->Type == EJson::Number && V->AsNumber() == 1;
    });
}
}

void UMultiplayerSubsystem::EnterMre(const FString& Player, const FString& Region, const FString& Operation,
    const FString& RoomId, bool bTcpTls, FMultiplayerResponseCallback Complete)
{
    if (!Complete) return;
    if (Player.IsEmpty() || Operation.IsEmpty() || Region.IsEmpty() || !UMultiplayerMre::Available() ||
        (bTcpTls && !UMultiplayerMre::TcpAvailable()))
    {
        FMultiplayerResponse Failure;
        Failure.TransportError = TEXT("unsupported_profile");
        Failure.bTransportError = true;
        Complete(Failure);
        return;
    }
    const TWeakObjectPtr<UMultiplayerSubsystem> Weak(this);
    const FString HomeUrl = BaseUrl, GameKey = ApiToken;
    Send(TEXT("GET"), TEXT("core/capabilities.php"), {}, {},
        [Weak, Player, Region, Operation, RoomId, bTcpTls, HomeUrl, GameKey, Complete = MoveTemp(Complete)](const FMultiplayerResponse& Caps) mutable
    {
        if (!Weak.IsValid()) return;
        if (Caps.bTransportError || Caps.HttpStatus != 200) { Complete(Caps); return; }
        if (Weak->BaseUrl != HomeUrl || Weak->ApiToken != GameKey || !SupportsMre(Caps.Body, Region))
        {
            FMultiplayerResponse Failure;
            Failure.bTransportError = true;
            Failure.TransportError = TEXT("mre_unavailable");
            Complete(Failure);
            return;
        }
        FString Body;
        auto Writer = TJsonWriterFactory<>::Create(&Body);
        Writer->WriteObjectStart();
        Writer->WriteValue(TEXT("protocol"), 1);
        Writer->WriteValue(TEXT("operation_id"), Operation);
        Writer->WriteValue(TEXT("profile"), FString(bTcpTls ? TEXT("tcp_tls") : TEXT("quic")));
        if (!RoomId.IsEmpty()) Writer->WriteValue(TEXT("room_id"), RoomId);
        Writer->WriteObjectEnd();
        Writer->Close();
        Weak->Send(TEXT("POST"), RoomId.IsEmpty() ? TEXT("module/net.php/create") : TEXT("module/net.php/join"), Body, Player, MoveTemp(Complete));
    });
}

void UMultiplayerSubsystem::TicketMre(const FString& Player, const FString& RoomId, uint32 Epoch, FMultiplayerResponseCallback Complete)
{
    FString Body;
    auto Writer = TJsonWriterFactory<>::Create(&Body);
    Writer->WriteObjectStart();
    Writer->WriteValue(TEXT("protocol"), 1);
    Writer->WriteValue(TEXT("room_id"), RoomId);
    Writer->WriteValue(TEXT("epoch"), Epoch);
    Writer->WriteObjectEnd();
    Writer->Close();
    Send(TEXT("POST"), TEXT("module/net.php/ticket"), Body, Player, MoveTemp(Complete));
}

TOptional<bool> UMultiplayerMre::SelectTcp(FMultiplayerMrePaths Allowed, TConstArrayView<FMultiplayerMrePaths> Party,
    bool bNeedsDatagrams, bool bPreferTcp)
{
    if (Party.IsEmpty() || !Available()) return {};
    for (const auto& Peer : Party)
    {
        Allowed.bQuicDatagram &= Peer.bQuicDatagram;
        Allowed.bTcpTls &= Peer.bTcpTls;
    }
    const bool bTcp = Allowed.bTcpTls && !bNeedsDatagrams && TcpAvailable();
    if (bTcp && bPreferTcp) return true;
    if (Allowed.bQuicDatagram) return false;
    if (bTcp) return true;
    return {};
}

bool UMultiplayerMre::ConnectGrant(const FString& Json, const FString& Room, uint32 Epoch, bool bTcpTls, const FString& RootPEM)
{
    TSharedPtr<FJsonObject> Root;
    const TSharedPtr<FJsonObject>* Endpoint = nullptr;
    FString Ticket, Server, Host, Protocol, AssignedRoom;
    double AssignedEpoch = 0, Port = 0;
    bool bSuccess = false;
    if (!IsInGameThread() || !FJsonSerializer::Deserialize(TJsonReaderFactory<>::Create(Json), Root) || !Root ||
        !Root->TryGetBoolField(TEXT("success"), bSuccess) || !bSuccess ||
        !Root->TryGetStringField(TEXT("ticket"), Ticket) || Ticket.Len() != 64 ||
        !Root->TryGetStringField(TEXT("server_id"), Server) || Server.IsEmpty() ||
        !Root->TryGetStringField(TEXT("room_id"), AssignedRoom) || AssignedRoom != Room ||
        !Root->TryGetNumberField(TEXT("epoch"), AssignedEpoch) || AssignedEpoch != Epoch ||
        !Root->TryGetObjectField(TEXT("endpoint"), Endpoint) ||
        !(*Endpoint)->TryGetStringField(TEXT("protocol"), Protocol) ||
        Protocol != (bTcpTls ? TEXT("mre-tcp/1") : TEXT("mre/1")) ||
        !(*Endpoint)->TryGetStringField(TEXT("host"), Host) || Host.IsEmpty() ||
        !(*Endpoint)->TryGetNumberField(TEXT("port"), Port) || Port < 1 || Port > 65535 || Port != int32(Port)) return false;
    if (Host.Contains(TEXT(":"))) Host = TEXT("[") + Host + TEXT("]");
    const FString Address = FString::Printf(TEXT("%s:%d"), *Host, int32(Port));
    if (!bAdmitted) return Connect({Address, Room, Server, RootPEM, Epoch, bTcpTls}, Ticket);
    return Placement.Room == Room && Placement.Epoch == Epoch && Placement.bTcpTls == bTcpTls &&
        Placement.Address == Address && Placement.Server == Server && Resume(Ticket);
}
