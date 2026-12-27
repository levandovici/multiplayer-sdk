#include "MultiplayerMreBlueprint.h"
#include "MultiplayerMre.h"
#include "MultiplayerDvs.h"

UMultiplayerMreAction* UMultiplayerMreAction::ConnectMatch(UMultiplayerMre* Client, FMreDestination Destination, FString Ticket)
{
    auto* Action = NewObject<UMultiplayerMreAction>();
    Action->Target = Client;
    Action->Home = MoveTemp(Destination);
    Action->Secret = MoveTemp(Ticket);
    return Action;
}

UMultiplayerMreAction* UMultiplayerMreAction::ResumeMatch(UMultiplayerMre* Client, FString FreshTicket)
{
    auto* Action = ConnectMatch(Client, {}, MoveTemp(FreshTicket));
    Action->bResume = true;
    return Action;
}

void UMultiplayerMreAction::Activate()
{
    if (bActivated) return;
    bActivated = true;
    auto* Client = Target.Get();
    FString Ticket = MoveTemp(Secret);
    if (Client && !Client->Pending && (bResume ? Client->Resume(Ticket) :
        (Home.Epoch > 0 && Home.Epoch <= MAX_uint32 && Client->Connect(
            {Home.Address, Home.Room, Home.Server, Home.RootPEM, uint32(Home.Epoch), Home.bTcpTls}, Ticket))))
    {
        Client->Pending = this;
        return;
    }
    FMreDiagnostics State;
    State.Status = UMultiplayerMre::Available() ? TEXT("start_rejected") : TEXT("unavailable");
    Complete(State);
}

void UMultiplayerMreAction::Complete(FMreDiagnostics State)
{
    if (State.bConnected) Connected.Broadcast(State);
    else Failed.Broadcast(State);
    SetReadyToDestroy();
}

FMreDiagnostics UMultiplayerMre::Diagnostics() const
{
    FMreDiagnostics State;
    State.Status = LastStatus;
    State.bConnected = bConnected;
    State.bCanResume = bAdmitted && !Handle && !bLost && !bShutdown;
    State.Cursor = Cursor;
    State.LastSequence = Sequence;
    return State;
}

void UMultiplayerMre::Notify(const FString& Status)
{
    LastStatus = Status;
    const FMreDiagnostics State = Diagnostics();
    auto* Action = Pending.Get();
    Pending = nullptr;
    if (Action) Action->Complete(State);
    if (!bShutdown && LastStatus == Status) StatusChanged.Broadcast(State);
}

bool UMultiplayerMre::SendFrame(bool bReliable, int64 Frame, const TArray<uint8>& Data)
{
    if (Frame < 0 || Frame > MAX_uint32 || !Send(bReliable, uint32(Frame), Data)) return false;
    if (!bReliable)
    {
        if (History.Num() == 128)
        {
            Evicted = FMath::Max(Evicted, int64(History[0].Frame));
            History.RemoveAt(0, 1, EAllowShrinking::No);
        }
        History.Add(FInput{uint32(Frame), Data});
    }
    return true;
}

bool UMultiplayerMre::ReplayInputs(int64 ThroughFrame)
{
    if (!bConnected || ThroughFrame < Evicted || ThroughFrame > MAX_uint32) return false;
    for (const auto& Input : History)
        if (Input.Frame > ThroughFrame && !Send(false, Input.Frame, Input.Data)) return false;
    return true;
}

EMreReview UMultiplayerMre::ReviewScore(const TArray<uint8>& Transcript)
{
    FMultiplayerDvsScoreSimulation Simulation;
    MichitaiDvs::FDvsReplayResult Result;
    MichitaiDvs::FDvsError Error;
    int32 Mismatch = -1;
    bool bMatches = false;
    if (!MichitaiDvs::Compare(Transcript, Simulation, Result, Mismatch, bMatches, Error))
        return EMreReview::Invalid;
    return Mismatch < 0 && bMatches ? EMreReview::LocalMatch : EMreReview::Mismatch;
}
