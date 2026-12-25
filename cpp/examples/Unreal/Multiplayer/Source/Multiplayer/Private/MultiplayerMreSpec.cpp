#include "MultiplayerMre.h"
#if WITH_DEV_AUTOMATION_TESTS
#include "Engine/World.h"
#include "Misc/AutomationTest.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FMreRuntimeTest, "Michitai.Multiplayer.MreRuntime",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FMreRuntimeTest::RunTest(const FString&)
{
    UWorld* World = UWorld::CreateWorld(EWorldType::Game, false);
    UMultiplayerMre* Client = World->GetSubsystem<UMultiplayerMre>();
    if (!TestNotNull(TEXT("world subsystem"), Client))
    {
        World->DestroyWorld(false);
        return false;
    }
    int32 Count = 0;
    FString Status;
    Client->OnStatus.AddLambda([&](const FString& Value) { Status = Value; });
    Client->OnMessage.AddLambda([&](const FMultiplayerMreMessage& Msg)
    {
        ++Count;
        TestTrue(TEXT("game thread"), IsInGameThread());
        TestTrue(TEXT("exact sender"), Msg.Sender == 9007199254740993ULL);
        TestTrue(TEXT("binary"), Msg.Data == TArray<uint8>({0, 255}));
    });
    const FString Connected = TEXT(R"({"Kind":"connected"})");
    const FString Packet = TEXT(R"({"Kind":"reliable","Sender":9007199254740993,"Sequence":1,"Tick":2,"Data":"AP8="})");
    Client->Receive(Connected);
    Client->Receive(Packet);
    TestEqual(TEXT("delivered"), Count, 1);
    Client->Receive(Packet);
    TestEqual(TEXT("stale cursor"), Status, FString(TEXT("state_lost")));
    TestFalse(TEXT("terminal"), Client->Resume(TEXT("test")));
    Client->ResetMatch();
    for (const FString& Bad : TArray<FString>{TEXT("{"), Packet.Replace(TEXT("AP8="), TEXT("!!!!")),
        Packet.Replace(TEXT(":1,"), TEXT(":4294967296,")), Connected})
    {
        Status.Reset();
        Client->Receive(Connected);
        Client->Receive(Bad);
        TestEqual(TEXT("malformed"), Status, FString(TEXT("protocol")));
        Client->ResetMatch();
    }
    TestEqual(TEXT("no malformed dispatch"), Count, 1);
    // tests/Net/arena.json tick 2, encoded with the ArenaWire big-endian layout.
    Client->OnMessage.Clear();
    TArray<uint8> Frame;
    Client->OnMessage.AddLambda([&](const FMultiplayerMreMessage& Msg)
    {
        if (!Msg.bReliable && Msg.Tick == 2) Frame = Msg.Data;
    });
    Client->Receive(Connected);
    Client->Receive(TEXT(R"({"Kind":"input","Sender":1,"Sequence":3,"Tick":2,"Data":"AgAAAAABAAAAAwAAAAIABP////8="})"));
    TestTrue(TEXT("signed arena input"), Frame == TArray<uint8>({2,0,0,0,0,1,0,0,0,3,0,0,0,2,0,4,255,255,255,255}));
    Client->ResetMatch();

    TestFalse(TEXT("no disconnected replay"), Client->ReplayInputs(-1));
    TestTrue(TEXT("invalid DVS transcript"), Client->ReviewScore({0}) == EMreReview::Invalid);
    TestTrue(TEXT("Blueprint connect factory"), UMultiplayerMreAction::StaticClass()->FindFunctionByName(
        GET_FUNCTION_NAME_CHECKED(UMultiplayerMreAction, ConnectMatch))->HasAnyFunctionFlags(FUNC_BlueprintCallable));
    TestTrue(TEXT("Blueprint resume factory"), UMultiplayerMreAction::StaticClass()->FindFunctionByName(
        GET_FUNCTION_NAME_CHECKED(UMultiplayerMreAction, ResumeMatch))->HasAnyFunctionFlags(FUNC_BlueprintCallable));
    Client->Receive(Connected);
    TestFalse(TEXT("negative frame"), Client->SendFrame(false, -1, {}));
    TestFalse(TEXT("frame overflow"), Client->SendFrame(false, int64(MAX_uint32)+1, {}));
    Client->Evicted = 5;
    TestFalse(TEXT("history gap"), Client->ReplayInputs(4));
    TestTrue(TEXT("already acknowledged"), Client->ReplayInputs(5));
    Client->ResetMatch();
    TestTrue(TEXT("match boundary"), Client->Evicted == -1 && Client->History.IsEmpty());

    if (UMultiplayerMre::Available())
    {
        FMultiplayerMrePlacement Home{TEXT("127.0.0.1:1"), TEXT("room"), TEXT("server"), TEXT("invalid"), 1};
        FMreDestination Destination;
        Destination.Address = Home.Address;
        Destination.Room = Home.Room;
        Destination.Server = Home.Server;
        Destination.Epoch = 1;
        auto* Attempt = UMultiplayerMreAction::ConnectMatch(Client, Destination, TEXT("test"));
        Attempt->Activate();
        TestTrue(TEXT("pending"), Client->Pending == Attempt);
        UMultiplayerMreAction::ConnectMatch(Client, Destination, TEXT("test"))->Activate();
        TestTrue(TEXT("busy keeps first action"), Client->Pending == Attempt);
        Client->Suspend();
        TestTrue(TEXT("cancelled"), !Client->Handle && !Client->Pending);
        TestTrue(TEXT("retry"), Client->Connect(Home, TEXT("test")));
        Client->Receive(Connected);
        Client->Suspend();
        TestTrue(TEXT("resume"), Client->Resume(TEXT("fresh")));
        UE_LOG(LogTemp, Display, TEXT("MRE ABI 1 loaded"));
    }
    World->DestroyWorld(false);
    TestTrue(TEXT("teardown"), Client->bShutdown && !Client->Handle && !Client->Pending);
    return true;
}
#endif
