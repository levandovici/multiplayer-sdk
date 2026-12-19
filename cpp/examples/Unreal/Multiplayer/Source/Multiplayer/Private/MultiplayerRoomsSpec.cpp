// Rooms and realtime verification. The in-process tests pin the MUR1 codec
// byte-exactly and the REST serializers/parsers against the documented wire
// shapes; the latent chain drives create/join/update/poll/current/leave plus
// the realtime token mint through the subsystem against the validating
// loopback stub, proving the engine HTTP transport path end to end.
// The actual realtime socket lane is exercised by the two-engine pilot
// harness, not here — a loopback UDP/WS relay inside the editor test would
// verify nothing the pilot does not cover more honestly.

#if WITH_DEV_AUTOMATION_TESTS

#include "Misc/AutomationTest.h"
#include "Engine/Engine.h"
#include "Engine/GameInstance.h"
#include "UObject/StrongObjectPtr.h"
#include "MultiplayerRooms.h"
#include "MultiplayerRealtime.h"
#include "MultiplayerSubsystem.h"
#include "MultiplayerTransport.h"

BEGIN_DEFINE_SPEC(FMultiplayerRoomsSpec, "Michitai.Multiplayer.Rooms",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
END_DEFINE_SPEC(FMultiplayerRoomsSpec)

void FMultiplayerRoomsSpec::Define()
{
	Describe("MUR1 datagram codec", [this]()
	{
		It("hex-decodes hyphenated UUIDs into 16 raw bytes", [this]()
		{
			TArray<uint8> Bytes;
			TestTrue("uuid decodes", MichitaiMultiplayerRealtime::UuidToBytes(
				TEXT("01234567-89ab-cdef-0123-456789abcdef"), Bytes));
			TestEqual("16 bytes", Bytes.Num(), 16);
			TestEqual("first byte", Bytes[0], (uint8)0x01);
			TestEqual("byte 4 starts second group", Bytes[4], (uint8)0x89);
			TestEqual("last byte", Bytes[15], (uint8)0xef);
			TArray<uint8> Bad;
			TestFalse("non-hex rejected", MichitaiMultiplayerRealtime::UuidToBytes(TEXT("not-a-uuid"), Bad));
			TestFalse("short hex rejected", MichitaiMultiplayerRealtime::UuidToBytes(TEXT("01234567-89ab-cdef-0123-456789ab"), Bad));
		});

		It("round-trips datagrams byte-exactly", [this]()
		{
			TArray<uint8> Id;
			MichitaiMultiplayerRealtime::UuidToBytes(TEXT("01234567-89ab-cdef-0123-456789abcdef"), Id);
			const FString Payload = TEXT("{\"bind_id\":1}");
			const TArray<uint8> Datagram = MichitaiMultiplayerRealtime::UdpEncode(
				MichitaiMultiplayerRealtime::Mur1Bind, Id, Payload);

			// Header layout: magic, type, then the raw uuid bytes.
			TestEqual("header plus payload size", Datagram.Num(), 21 + 13);
			TestEqual("magic M", Datagram[0], (uint8)'M');
			TestEqual("magic U", Datagram[1], (uint8)'U');
			TestEqual("magic R", Datagram[2], (uint8)'R');
			TestEqual("magic 1", Datagram[3], (uint8)'1');
			TestEqual("type byte", Datagram[4], (uint8)1);
			TestEqual("uuid first byte", Datagram[5], (uint8)0x01);
			TestEqual("uuid last byte", Datagram[20], (uint8)0xef);
			TestEqual("payload opens", Datagram[21], (uint8)'{');

			uint8 Type = 0;
			FString ConnectionId;
			FString DecodedPayload;
			TestTrue("decodes", MichitaiMultiplayerRealtime::UdpDecode(Datagram, Type, ConnectionId, DecodedPayload));
			TestEqual("type", Type, (uint8)1);
			TestEqual("canonical connection id", ConnectionId, TEXT("01234567-89ab-cdef-0123-456789abcdef"));
			TestEqual("payload survives", DecodedPayload, Payload);
		});

		It("rejects malformed datagrams", [this]()
		{
			uint8 Type = 0;
			FString Id, Payload;
			TArray<uint8> Short;
			Short.AddZeroed(10);
			TestFalse("short datagram", MichitaiMultiplayerRealtime::UdpDecode(Short, Type, Id, Payload));
			TArray<uint8> BadMagic;
			BadMagic.AddZeroed(21);
			BadMagic[0] = 'X';
			TestFalse("bad magic", MichitaiMultiplayerRealtime::UdpDecode(BadMagic, Type, Id, Payload));
		});

		It("round-trips non-ascii payloads through utf-8", [this]()
		{
			TArray<uint8> Id;
			MichitaiMultiplayerRealtime::UuidToBytes(TEXT("01234567-89ab-cdef-0123-456789abcdef"), Id);
			const FString Payload = TEXT("{\"n\":\"héllo\"}");
			const TArray<uint8> Datagram = MichitaiMultiplayerRealtime::UdpEncode(
				MichitaiMultiplayerRealtime::Mur1Msg, Id, Payload);
			uint8 Type = 0;
			FString ConnectionId, Decoded;
			TestTrue("decodes", MichitaiMultiplayerRealtime::UdpDecode(Datagram, Type, ConnectionId, Decoded));
			TestEqual("utf-8 payload survives", Decoded, Payload);
		});
	});

	Describe("rooms wire shapes", [this]()
	{
		It("serializes the create body with exact field names", [this]()
		{
			const FString Body = MichitaiMultiplayerRooms::SerializeRoomCreate(TEXT("PilotRoom"), 4, true, false, TEXT("op-1"));
			TestTrue("room_name", Body.Contains(TEXT("\"room_name\":\"PilotRoom\"")));
			TestTrue("max_players", Body.Contains(TEXT("\"max_players\":4")));
			TestTrue("realtime", Body.Contains(TEXT("\"realtime\":true")));
			TestTrue("host_switch", Body.Contains(TEXT("\"host_switch\":false")));
			TestTrue("operation_id", Body.Contains(TEXT("\"operation_id\":\"op-1\"")));
		});

		It("serializes updates with data as a nested object", [this]()
		{
			const FString Body = MichitaiMultiplayerRooms::SerializeUpdateSend(
				TEXT("position"), TEXT("{\"x\":1.5,\"y\":2}"), TEXT("all"), TEXT("op-2"));
			TestTrue("type", Body.Contains(TEXT("\"type\":\"position\"")));
			TestTrue("data nested, not string-encoded", Body.Contains(TEXT("\"data\":{\"x\":1.5,\"y\":2}")));
			TestTrue("target", Body.Contains(TEXT("\"target_players\":\"all\"")));
			TestTrue("malformed data rejected",
				MichitaiMultiplayerRooms::SerializeUpdateSend(TEXT("position"), TEXT("{oops"), TEXT("all"), TEXT("")).IsEmpty());
		});

		It("parses the token response with server and player blocks", [this]()
		{
			const FString Body = TEXT("{\"success\":true,\"token\":\"RT-TOKEN-42\",")
				TEXT("\"player_info\":{\"is_host\":true,\"player_id\":7,\"player_name\":\"UeTester\",\"room_id\":\"ROOM-42\"},")
				TEXT("\"realtime_server\":{\"host\":\"127.0.0.1\",\"port\":18933,\"protocol\":\"ws\",\"udp_port\":18934},")
				TEXT("\"resume_token\":\"RESUME-42\",\"resume_expires_in\":300}");
			const FMultiplayerRealtimeTokenResult Parsed = MichitaiMultiplayerRealtime::ParseTokenResponse(Body, 200);
			TestTrue("success", Parsed.bSuccess);
			TestEqual("token", Parsed.Token, TEXT("RT-TOKEN-42"));
			TestEqual("host", Parsed.Host, TEXT("127.0.0.1"));
			TestEqual("port", Parsed.Port, 18933);
			TestEqual("udp port", Parsed.UdpPort, 18934);
			TestEqual("protocol", Parsed.Protocol, TEXT("ws"));
			TestEqual("room", Parsed.RoomId, TEXT("ROOM-42"));
			TestTrue("host flag", Parsed.bIsHost);
			TestEqual("player id", Parsed.PlayerId, 7);
			TestEqual("resume token", Parsed.ResumeToken, TEXT("RESUME-42"));
		});

		It("parses poll responses re-serializing update data losslessly", [this]()
		{
			const FString Body = TEXT("{\"success\":true,\"last_update\":\"upd-9\",\"updates\":[{")
				TEXT("\"update_id\":\"upd-9\",\"from_player_id\":8,\"type\":\"position\",")
				TEXT("\"data\":{\"x\":3.0,\"y\":4},\"created_at\":\"2026-12-18T08:00:00Z\"}]}");
			const FMultiplayerRoomPollResult Parsed = MichitaiMultiplayerRooms::ParseRoomPollResponse(Body, 200);
			TestTrue("success", Parsed.bSuccess);
			TestEqual("cursor", Parsed.LastUpdate, TEXT("upd-9"));
			TestEqual("one update", Parsed.Updates.Num(), 1);
			if (Parsed.Updates.Num() == 1)
			{
				TestEqual("update id", Parsed.Updates[0].UpdateId, TEXT("upd-9"));
				TestEqual("sender", Parsed.Updates[0].FromPlayerId, 8);
				TestTrue("data re-serialized", Parsed.Updates[0].DataJson.Contains(TEXT("\"x\":3.0"))
					|| Parsed.Updates[0].DataJson.Contains(TEXT("\"x\":3")));
			}
		});
	});

	FString StubBase;
	if (FParse::Value(FCommandLine::Get(), TEXT("-MULTIPLAYERSTUB="), StubBase))
	{
		LatentIt("round-trips the rooms and realtime-token surface through the subsystem", FTimespan::FromSeconds(180),
			[this, StubBase](const FDoneDelegate& Done)
			{
				struct FRoomState
				{
					TStrongObjectPtr<UMultiplayerSubsystem> Sys;
					FString PlayerToken;
					FString RoomId;
					FString JoinToken;
				};
				TSharedPtr<FRoomState> State = MakeShared<FRoomState>();
				UGameInstance* GameInstance = NewObject<UGameInstance>(GEngine);
				State->Sys.Reset(NewObject<UMultiplayerSubsystem>(GameInstance));
				State->Sys->SetTransportForTesting(CreateMultiplayerHttpTransport());
				State->Sys->Configure(TEXT("TEST-GAME-KEY"), StubBase);

				auto Fail = [this, Done](const FString& Why)
				{
					AddError(Why);
					Done.Execute();
				};

				UMultiplayerSubsystem* Sys = State->Sys.Get();

				// step 1: register for a player token
				Sys->RegisterPlayer(TEXT("UeTester"),
					[State, Fail, Done](const FMultiplayerRegisterResult& Registered) mutable
					{
						if (!Registered.bSuccess || Registered.PlayerToken.IsEmpty())
						{
							Fail(TEXT("rooms register failed"));
							return;
						}
						State->PlayerToken = Registered.PlayerToken;
						UMultiplayerSubsystem* Sys = State->Sys.Get();

						// step 2: create the realtime-enabled room
						Sys->CreateRoom(State->PlayerToken, TEXT("PilotRoom"), 4, true, false, TEXT("op-create-1"),
							[State, Fail, Done](const FMultiplayerRoomCreateResult& Created) mutable
							{
								if (!Created.bSuccess || Created.RoomId != TEXT("ROOM-42")
									|| !Created.bIsHost || !Created.bRealtime || Created.JoinToken.IsEmpty())
								{
									Fail(TEXT("room create failed"));
									return;
								}
								State->RoomId = Created.RoomId;
								State->JoinToken = Created.JoinToken;
								UMultiplayerSubsystem* Sys = State->Sys.Get();

								// step 3: join by token
								Sys->JoinRoom(State->PlayerToken, State->RoomId, State->JoinToken, TEXT("op-join-1"),
									[State, Fail, Done](const FMultiplayerRoomJoinResult& Joined) mutable
									{
										if (!Joined.bSuccess || Joined.RoomId != TEXT("ROOM-42"))
										{
											Fail(TEXT("room join failed"));
											return;
										}
										UMultiplayerSubsystem* Sys = State->Sys.Get();

										// step 4: send a position update
										Sys->SendRoomUpdate(State->PlayerToken, TEXT("position"),
											TEXT("{\"x\":1.5,\"y\":2}"), EMultiplayerRoomTarget::All, TEXT("op-upd-1"),
											[State, Fail, Done](const FMultiplayerRoomUpdatesResult& Sent) mutable
											{
												if (!Sent.bSuccess || Sent.UpdatesSent != 1 || Sent.UpdateIds.Num() != 1)
												{
													Fail(TEXT("room update send failed"));
													return;
												}
												UMultiplayerSubsystem* Sys = State->Sys.Get();

												// step 5: poll for updates
												Sys->PollRoomUpdates(State->PlayerToken, EMultiplayerRoomTarget::All, FString(),
													[State, Fail, Done](const FMultiplayerRoomPollResult& Polled) mutable
													{
														if (!Polled.bSuccess || Polled.Updates.Num() != 1
															|| Polled.LastUpdate != TEXT("upd-9")
															|| Polled.Updates[0].FromPlayerId != 8)
														{
															Fail(TEXT("room updates poll failed"));
															return;
														}
														UMultiplayerSubsystem* Sys = State->Sys.Get();

														// step 6: current room state
														Sys->GetCurrentRoom(State->PlayerToken,
															[State, Fail, Done](const FMultiplayerCurrentRoomResult& Current) mutable
															{
																if (!Current.bSuccess || !Current.bInRoom
																	|| Current.RoomId != TEXT("ROOM-42")
																	|| !Current.RoomJson.Contains(TEXT("PilotRoom")))
																{
																	Fail(TEXT("current room read failed"));
																	return;
																}
																UMultiplayerSubsystem* Sys = State->Sys.Get();

																// step 7: mint the realtime token
																Sys->MintRealtimeToken(State->PlayerToken, TEXT("op-rt-1"),
																	[State, Fail, Done](const FMultiplayerRealtimeTokenResult& Token) mutable
																	{
																		if (!Token.bSuccess || Token.Token != TEXT("RT-TOKEN-42")
																			|| Token.Port != 18933 || Token.UdpPort != 18934
																			|| Token.RoomId != TEXT("ROOM-42"))
																		{
																			Fail(TEXT("realtime token mint failed"));
																			return;
																		}
																		UMultiplayerSubsystem* Sys = State->Sys.Get();

																		// step 8: leave the room
																		Sys->LeaveRoom(State->PlayerToken,
																			[Fail, Done](const FMultiplayerRoomLeaveResult& Left) mutable
																			{
																				if (!Left.bSuccess)
																				{
																					Fail(TEXT("room leave failed"));
																					return;
																				}
																				Done.Execute();
																			});
																	});
															});
													});
											});
									});
							});
					});
			});
	}
}

#endif // WITH_DEV_AUTOMATION_TESTS
