#pragma once

#include "CoreMinimal.h"
#include "Subsystems/WorldSubsystem.h"
#include "MultiplayerMreBlueprint.h"
#include "MultiplayerMre.generated.h"

struct FMultiplayerMrePlacement
{
    FString Address, Room, Server, RootPEM;
    uint32 Epoch = 0;
};

struct FMultiplayerMreMessage
{
    uint64 Sender = 0;
    uint32 Sequence = 0, Tick = 0;
    bool bReliable = false;
    TArray<uint8> Data;
};

// One optional private match per world. All calls and delegates run on the game thread.
UCLASS(BlueprintType)
class MULTIPLAYER_API UMultiplayerMre : public UTickableWorldSubsystem
{
    GENERATED_BODY()
public:
    DECLARE_MULTICAST_DELEGATE_OneParam(FStatus, const FString&);
    DECLARE_MULTICAST_DELEGATE_OneParam(FMessage, const FMultiplayerMreMessage&);
    FStatus OnStatus;
    FMessage OnMessage;

    UPROPERTY(BlueprintAssignable, Category="Multiplayer|MRE")
    FMreResult StatusChanged;
    UPROPERTY(BlueprintAssignable, Category="Multiplayer|MRE")
    FMreDelivery PacketReceived;

    UFUNCTION(BlueprintPure, Category="Multiplayer|MRE")
    FMreDiagnostics Diagnostics() const;
    UFUNCTION(BlueprintCallable, Category="Multiplayer|MRE")
    bool SendFrame(bool bReliable, int64 Frame, const TArray<uint8>& Data);
    // Replay only inputs newer than the authoritative frame, in original order.
    UFUNCTION(BlueprintCallable, Category="Multiplayer|MRE")
    bool ReplayInputs(int64 ThroughFrame);
    UFUNCTION(BlueprintCallable, Category="Multiplayer|MRE")
    static EMreReview ReviewScore(const TArray<uint8>& Transcript);

    UFUNCTION(BlueprintPure, Category="Multiplayer|MRE")
    static bool Available();
    bool Connect(const FMultiplayerMrePlacement& Home, const FString& Ticket);
    bool Resume(const FString& FreshTicket);
    UFUNCTION(BlueprintCallable, Category="Multiplayer|MRE")
    void Suspend();
    UFUNCTION(BlueprintCallable, Category="Multiplayer|MRE")
    void ResetMatch();
    bool Send(bool bReliable, uint32 Frame, TConstArrayView<uint8> Data);
    virtual void Deinitialize() override;
    virtual void Tick(float DeltaTime) override;
    virtual TStatId GetStatId() const override;

private:
    friend class FMreRuntimeTest;
    friend class UMultiplayerMreAction;
    UPROPERTY(Transient)
    TObjectPtr<UMultiplayerMreAction> Pending;
    FString LastStatus = TEXT("idle");
    struct FInput { uint32 Frame; TArray<uint8> Data; };
    TArray<FInput> History;
    int64 Evicted = -1;
    void Notify(const FString& Status);
    void CloseHandle();
    bool Start(const FString& Ticket);
    void Fail(const FString& Reason);
    void Receive(const FString& Json);
    FMultiplayerMrePlacement Placement;
    uint64 Handle = 0;
    uint32 Cursor = 0, Sequence = 0;
    bool bConnected = false, bAdmitted = false, bLost = false, bShutdown = false;
};
