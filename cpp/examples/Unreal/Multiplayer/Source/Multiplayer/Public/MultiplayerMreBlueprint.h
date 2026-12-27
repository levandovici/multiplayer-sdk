#pragma once

#include "CoreMinimal.h"
#include "Kismet/BlueprintAsyncActionBase.h"
#include "MultiplayerMreBlueprint.generated.h"

class UMultiplayerMre;

USTRUCT(BlueprintType)
struct MULTIPLAYER_API FMreDestination
{
    GENERATED_BODY()
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="MRE")
    FString Address;
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="MRE")
    FString Room;
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="MRE")
    FString Server;
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="MRE")
    FString RootPEM;
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="MRE")
    int64 Epoch = 0;
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="MRE")
    bool bTcpTls = false;
};

USTRUCT(BlueprintType)
struct MULTIPLAYER_API FMrePacket
{
    GENERATED_BODY()
    UPROPERTY(BlueprintReadOnly, Category="MRE")
    FString Sender;
    UPROPERTY(BlueprintReadOnly, Category="MRE")
    int64 Sequence = 0;
    UPROPERTY(BlueprintReadOnly, Category="MRE")
    int64 Frame = 0;
    UPROPERTY(BlueprintReadOnly, Category="MRE")
    bool bReliable = false;
    UPROPERTY(BlueprintReadOnly, Category="MRE")
    TArray<uint8> Data;
};

USTRUCT(BlueprintType)
struct MULTIPLAYER_API FMreDiagnostics
{
    GENERATED_BODY()
    UPROPERTY(BlueprintReadOnly, Category="MRE")
    bool bConnected = false;
    UPROPERTY(BlueprintReadOnly, Category="MRE")
    bool bCanResume = false;
    UPROPERTY(BlueprintReadOnly, Category="MRE")
    int64 Cursor = 0;
    UPROPERTY(BlueprintReadOnly, Category="MRE")
    int64 LastSequence = 0;
    UPROPERTY(BlueprintReadOnly, Category="MRE")
    FString Status;
};

UENUM(BlueprintType)
enum class EMreReview : uint8 { Unchecked, LocalMatch, Mismatch, Invalid };

DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FMreResult, FMreDiagnostics, State);
DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FMreDelivery, const FMrePacket&, Packet);

UCLASS()
class MULTIPLAYER_API UMultiplayerMreAction : public UBlueprintAsyncActionBase
{
    GENERATED_BODY()
public:
    UPROPERTY(BlueprintAssignable)
    FMreResult Connected;
    UPROPERTY(BlueprintAssignable)
    FMreResult Failed;

    UFUNCTION(BlueprintCallable, Category="Multiplayer|MRE", meta=(BlueprintInternalUseOnly="true"))
    static UMultiplayerMreAction* ConnectMatch(UMultiplayerMre* Client, FMreDestination Destination, FString Ticket);

    UFUNCTION(BlueprintCallable, Category="Multiplayer|MRE", meta=(BlueprintInternalUseOnly="true"))
    static UMultiplayerMreAction* ResumeMatch(UMultiplayerMre* Client, FString FreshTicket);

    virtual void Activate() override;
private:
    friend class UMultiplayerMre;
    void Complete(FMreDiagnostics State);
    TWeakObjectPtr<UMultiplayerMre> Target;
    FMreDestination Home;
    FString Secret;
    bool bResume = false;
    bool bActivated = false;
};
