#include "Sprint.h"
#include "Engine/Canvas.h"
#include "Engine/World.h"
#include "GameFramework/PlayerController.h"
#include "InputCoreTypes.h"
#include "Misc/FileHelper.h"
#include "MultiplayerAsyncNodes.h"
#include "MultiplayerDvs.h"
#include "MultiplayerSubsystem.h"

namespace
{
FString Setting(const TCHAR* Name) { return FPlatformMisc::GetEnvironmentVariable(Name); }

bool CheckScores()
{
    MichitaiDvs::FDvsRecorder Recorder(TEXT("1"), TEXT("11111111-1111-4111-8111-111111111111"),
        TEXT("sample.score"), 1, {7,0,0,0}, 42, 5, 2);
    MichitaiDvs::FDvsError Error;
    for (int32 Tick = 0; Tick < 2; ++Tick)
    {
        FMultiplayerDvsCommand Cmd;
        Cmd.Tick = Tick;
        Cmd.SenderId = TEXT("1");
        Cmd.Type = 1;
        Cmd.Payload = {uint8(4 + Tick),0,0,0};
        if (!Recorder.Record(Cmd, Error)) return false;
    }
    FMultiplayerDvsScoreSimulation Simulation;
    TArray<uint8> Tape;
    if (!Recorder.Finish(Simulation, Tape, Error) ||
        UMultiplayerMre::ReviewScore(Tape) != EMreReview::LocalMatch) return false;
    Tape.Last() ^= 1;
    return UMultiplayerMre::ReviewScore(Tape) == EMreReview::Mismatch;
}
}

ASprint::ASprint()
{
    PrimaryActorTick.bCanEverTick = true;
}

void ASprint::BeginPlay()
{
    Super::BeginPlay();
    Client = GetWorld()->GetSubsystem<UMultiplayerMre>();
    if (auto* PC = GetWorld()->GetFirstPlayerController())
    {
        PC->ClientSetHUD(ASprintHUD::StaticClass());
        if (auto* Display = Cast<ASprintHUD>(PC->GetHUD())) Display->Race = this;
    }
    Role = Setting(TEXT("SPRINT_ROLE"));
    Signals = Setting(TEXT("SPRINT_SIGNALS"));
    bAuto = FParse::Param(FCommandLine::Get(), TEXT("SprintAuto"));
    Phase = TEXT("Race");
    FString Stub;
    if (FParse::Value(FCommandLine::Get(), TEXT("MULTIPLAYERSTUB="), Stub) && Stub.StartsWith(TEXT("http://127.0.0.1:")))
    {
        GetGameInstance()->GetSubsystem<UMultiplayerSubsystem>()->Configure(TEXT("TEST-GAME-KEY"), Stub);
        auto* Request = UMultiplayerDvsStatusAction::GetDvsStatus(this, TEXT("UE-PLAYER-TOKEN"),
            TEXT("11111111-1111-4111-8111-111111111111"));
        Request->OnComplete.AddDynamic(this, &ASprint::Status);
        Request->Activate();
    }
    if (Role.IsEmpty()) return;
    if ((Role != TEXT("host") && Role != TEXT("guest")) || Signals.IsEmpty())
    {
        Phase = TEXT("Invalid setup");
        return;
    }
    Phase = TEXT("Connecting");
    Client->PacketReceived.AddDynamic(this, &ASprint::Receive);
    FMreDestination Home;
    Home.Address = Setting(TEXT("SPRINT_ADDRESS"));
    Home.RootPEM = Setting(TEXT("SPRINT_ROOT"));
    Home.Server = TEXT("test-worker-01");
    Home.Room = FString::ChrN(32, '1');
    Home.Epoch = 1;
    Start(UMultiplayerMreAction::ConnectMatch(Client, Home, Setting(TEXT("SPRINT_TICKET"))));
}

void ASprint::Status(const FMultiplayerDvsStatus& Result)
{
    Coordinator = Result.bSuccess ? Result.Status : TEXT("Unavailable");
    if (Result.bVerificationDelayed) Coordinator += TEXT(" (delayed)");
}

void ASprint::Start(UMultiplayerMreAction* Action)
{
    Action->Connected.AddDynamic(this, &ASprint::Joined);
    Action->Failed.AddDynamic(this, &ASprint::Failed);
    Action->Activate();
}

void ASprint::Failed(FMreDiagnostics State)
{
    Phase = State.Status;
    UE_LOG(LogTemp, Error, TEXT("Sprint admission failed: %s"), *Phase);
}

void ASprint::Joined(FMreDiagnostics State)
{
    if (Mine == 0)
    {
        Phase = TEXT("Waiting");
        FFileHelper::SaveStringToFile(TEXT("ready"), *(Signals / Role));
    }
    else
    {
        // The test peer has acknowledged movement through frame two.
        Phase = Client->ReplayInputs(2) ? TEXT("Replaying") : TEXT("Replay failed");
    }
}

void ASprint::Step()
{
    if (Phase != TEXT("Race") || Mine >= 3) return;
    const uint8 Next = uint8(Mine + 1);
    if (!Role.IsEmpty() && !Client->SendFrame(false, Next, {Next})) return;
    Mine = Next;
    if (Role.IsEmpty())
    {
        Rival = Mine;
        if (Mine == 3) Finish();
    }
}

void ASprint::Receive(const FMrePacket& Packet)
{
    if (Packet.Data.Num() != 1) return;
    if (Packet.bReliable)
    {
        if (Packet.Sender == TEXT("1001") && Packet.Sequence == 1 && Packet.Frame == 4 &&
            Packet.Data[0] == 3 && Mine == 3 && Rival == 3) Finish();
        return;
    }
    if (Packet.Sender != (Role == TEXT("host") ? TEXT("1002") : TEXT("1001")) ||
        Packet.Frame != Packet.Data[0] || Packet.Frame < 1 || Packet.Frame > 3) return;
    if (Role == TEXT("host") && Rival == 3 && Packet.Frame == 3)
        UE_LOG(LogTemp, Display, TEXT("Sprint replay received frame=3"));
    Rival = FMath::Max(Rival, int32(Packet.Frame));
}

void ASprint::Finish()
{
    Review = CheckScores() ? TEXT("Local match / altered result rejected") : TEXT("Review failed");
    Phase = TEXT("Finished");
    UE_LOG(LogTemp, Display, TEXT("Sprint %s mine=%d rival=%d cursor=%lld %s"),
        *Role, Mine, Rival, Client->Diagnostics().Cursor, *Review);
}

void ASprint::Tick(float DeltaSeconds)
{
    Super::Tick(DeltaSeconds);
    Elapsed += DeltaSeconds;
    auto* PC = GetWorld()->GetFirstPlayerController();
    if (Phase == TEXT("Race") && ((bAuto && Elapsed >= 0.15f) || (PC && PC->WasInputKeyJustPressed(EKeys::SpaceBar))))
    {
        Elapsed = 0;
        Step();
    }
    if (Role.IsEmpty() || Signals.IsEmpty()) return;
    if (Phase == TEXT("Waiting") && FPaths::FileExists(Signals / TEXT("start"))) Phase = TEXT("Race");
    if (Phase == TEXT("Race") && Mine == 3 && Rival == 3)
    {
        Phase = TEXT("Await finish");
        if (Role == TEXT("guest")) Client->Suspend();
    }
    if (Phase == TEXT("Await finish"))
    {
        if (Role == TEXT("host") && FPaths::FileExists(Signals / TEXT("score")))
            Phase = Client->SendFrame(true, 4, {3}) ? TEXT("Scoring") : TEXT("Send failed");
        if (Role == TEXT("guest") && FPaths::FileExists(Signals / TEXT("resume")))
        {
            Phase = TEXT("Resuming");
            Start(UMultiplayerMreAction::ResumeMatch(Client, Setting(TEXT("SPRINT_FRESH"))));
        }
    }
    if (bAuto && Phase == TEXT("Finished") && FPaths::FileExists(Signals / TEXT("stop")))
        FPlatformMisc::RequestExit(false);
}

void ASprintHUD::DrawHUD()
{
    Super::DrawHUD();
    if (!Race.IsValid() || !Canvas) return;
    const float X = FMath::Max(12.f, Canvas->SizeX * .5f - 260.f);
    const float Y = FMath::Max(12.f, Canvas->SizeY * .5f - 150.f);
    const FLinearColor Mint(.15f,.95f,.66f), Gold(1.f,.61f,.18f);
    DrawRect(FLinearColor(.01f,.02f,.05f,.97f), X, Y, 520, 300);
    DrawText(TEXT("SPRINT    /    ") + Race->Phase, FLinearColor::White, X+24, Y+18, nullptr, 1.6f);
    for (int32 Lane = 0; Lane < 2; ++Lane)
    {
        const float Top = Y+70+Lane*54;
        DrawRect(FLinearColor(.055f,.09f,.15f), X+24, Top, 472, 42);
        DrawRect(Lane ? Gold : Mint, X+28+128*(Lane ? Race->Rival : Race->Mine), Top+4, 80, 34);
        DrawText(Lane ? TEXT("RIVAL") : TEXT("YOU"), FLinearColor::Black, X+43+128*(Lane ? Race->Rival : Race->Mine), Top+10, nullptr, 1.2f);
    }
    DrawText(Race->Review.IsEmpty() ? FString(TEXT("SPACE   Take a step")) : Race->Review, Mint, X+24, Y+188, nullptr, 1.2f);
    DrawText(Race->Coordinator, Gold, X+24, Y+220);
    auto State = GetWorld()->GetSubsystem<UMultiplayerMre>()->Diagnostics();
    DrawText(FString::Printf(TEXT("MRE   %s     Cursor %lld     Sequence %lld"), *State.Status, State.Cursor, State.LastSequence),
        FLinearColor::White, X+24, Y+254);
}
