#pragma once

#include "CoreMinimal.h"
#include "GameFramework/HUD.h"
#include "MultiplayerMre.h"
#include "MultiplayerTypes.h"
#include "Sprint.generated.h"

UCLASS()
class ASprint : public AActor
{
    GENERATED_BODY()
public:
    ASprint();
    virtual void BeginPlay() override;
    virtual void Tick(float DeltaSeconds) override;
    UFUNCTION(BlueprintCallable, Category="Sprint")
    void Step();
    UPROPERTY(BlueprintReadOnly, Category="Sprint")
    int32 Mine = 0;
    UPROPERTY(BlueprintReadOnly, Category="Sprint")
    int32 Rival = 0;
    UPROPERTY(BlueprintReadOnly, Category="Sprint")
    FString Phase;
    UPROPERTY(BlueprintReadOnly, Category="Sprint")
    FString Review;
    UPROPERTY(BlueprintReadOnly, Category="Sprint")
    FString Coordinator;
private:
    UPROPERTY()
    TObjectPtr<UMultiplayerMre> Client;
    UFUNCTION()
    void Joined(FMreDiagnostics State);
    UFUNCTION()
    void Failed(FMreDiagnostics State);
    UFUNCTION()
    void Receive(const FMrePacket& Packet);
    UFUNCTION()
    void Status(const FMultiplayerDvsStatus& Result);
    void Start(UMultiplayerMreAction* Action);
    void Finish();
    FString Role, Signals;
    float Elapsed = 0;
    bool bAuto = false;
};

UCLASS()
class ASprintHUD : public AHUD
{
    GENERATED_BODY()
public:
    virtual void DrawHUD() override;
    TWeakObjectPtr<ASprint> Race;
};
