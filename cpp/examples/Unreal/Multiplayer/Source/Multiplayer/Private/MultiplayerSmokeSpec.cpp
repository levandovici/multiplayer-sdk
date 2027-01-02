// In-editor wire-contract smoke tests. In-process serialization and parsing
// tests always run; when the editor is launched with
// -MULTIPLAYERSTUB=http://host:port/api the transport test additionally
// round-trips through FHttpModule against the loopback stub, proving the
// real engine HTTP path end to end. Compiled out of shipping builds.

#if WITH_DEV_AUTOMATION_TESTS

#include "Misc/AutomationTest.h"
#include "Engine/Engine.h"
#include "Engine/GameInstance.h"
#include "UObject/StrongObjectPtr.h"
#include "UObject/Package.h"
#include "MultiplayerJson.h"
#include "MultiplayerLiveOpsJson.h"
#include "MultiplayerSubsystem.h"
#include "MultiplayerTransport.h"
#include "Dom/JsonObject.h"
#include "Serialization/JsonReader.h"
#include "Serialization/JsonSerializer.h"

BEGIN_DEFINE_SPEC(FMultiplayerWireSpec, "Michitai.Multiplayer.Wire",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
END_DEFINE_SPEC(FMultiplayerWireSpec)

void FMultiplayerWireSpec::Define()
{
	It("generates v4-shaped lowercase GUIDs", [this]()
	{
		for (int32 i = 0; i < 32; ++i)
		{
			TestTrue("guid matches server v4 shape", MichitaiMultiplayer::IsValidV4Guid(MichitaiMultiplayer::NewV4Guid()));
		}
		TestFalse("rejects upper case", MichitaiMultiplayer::IsValidV4Guid(TEXT("A80B62A2-9FC6-4D41-B0B5-3E70D55AF342")));
		TestFalse("rejects wrong version", MichitaiMultiplayer::IsValidV4Guid(TEXT("a80b62a2-9fc6-1d41-b0b5-3e70d55af342")));
		TestFalse("rejects wrong length", MichitaiMultiplayer::IsValidV4Guid(TEXT("a80b62a2-9fc6-4d41-b0b5-3e70d55af34")));
	});

	It("serializes the analytics batch wire shape exactly", [this]()
	{
		const FString BatchId = TEXT("a80b62a2-9fc6-4d41-b0b5-3e70d55af342");
		FMultiplayerAnalyticsEvent Event;
		Event.Name = EMultiplayerEventName::MatchStarted;
		Event.SessionId = TEXT("bb0b62a2-9fc6-4d41-b0b5-3e70d55af342");
		Event.EventId = TEXT("cc0b62a2-9fc6-4d41-b0b5-3e70d55af342");
		Event.OccurredAt = FDateTime(2026, 12, 18, 7, 30, 0);

		const FString Body = MichitaiMultiplayerJson::SerializeAnalyticsBatch({ Event }, BatchId);
		TestFalse("batch body present", Body.IsEmpty());

		TSharedPtr<FJsonObject> Root;
		TestTrue("batch parses", FJsonSerializer::Deserialize(TJsonReaderFactory<>::Create(Body), Root) && Root.IsValid());
		if (!Root.IsValid()) return;

		int32 Schema = 0;
		TestTrue("schema 1", Root->TryGetNumberField(TEXT("schema"), Schema) && Schema == 1);
		FString Id;
		TestTrue("batch id echoed", Root->TryGetStringField(TEXT("batch_id"), Id) && Id == BatchId);

		const TArray<TSharedPtr<FJsonValue>>* Events = nullptr;
		TestTrue("events array", Root->TryGetArrayField(TEXT("events"), Events) && Events && Events->Num() == 1);
		if (!Events || Events->Num() != 1) return;

		const TSharedPtr<FJsonObject> Item = (*Events)[0]->AsObject();
		TestTrue("event id", Item->GetStringField(TEXT("event_id")) == Event.EventId);
		TestTrue("session id", Item->GetStringField(TEXT("session_id")) == Event.SessionId);
		TestTrue("wire name", Item->GetStringField(TEXT("name")) == TEXT("match_started"));
		TestTrue("second-precision zulu timestamp",
			Item->GetStringField(TEXT("occurred_at")) == TEXT("2026-12-18T07:30:00Z"));
		TestTrue("desktop platform", Item->GetObjectField(TEXT("properties"))->GetStringField(TEXT("platform")) == TEXT("desktop"));
	});

	It("rejects invalid batches without a request", [this]()
	{
		TestTrue("empty batch", MichitaiMultiplayerJson::SerializeAnalyticsBatch({}, MichitaiMultiplayer::NewV4Guid()).IsEmpty());
		TArray<FMultiplayerAnalyticsEvent> TooMany;
		for (int32 i = 0; i < 26; ++i)
		{
			FMultiplayerAnalyticsEvent Event;
			Event.SessionId = MichitaiMultiplayer::NewV4Guid();
			Event.EventId = MichitaiMultiplayer::NewV4Guid();
			TooMany.Add(Event);
		}
		TestTrue("over-cap batch", MichitaiMultiplayerJson::SerializeAnalyticsBatch(TooMany, MichitaiMultiplayer::NewV4Guid()).IsEmpty());

		FMultiplayerAnalyticsEvent Bad;
		Bad.SessionId = TEXT("not-a-guid");
		Bad.EventId = MichitaiMultiplayer::NewV4Guid();
		TestTrue("malformed session id", MichitaiMultiplayerJson::SerializeAnalyticsBatch({ Bad }, MichitaiMultiplayer::NewV4Guid()).IsEmpty());
	});

	It("serializes the guest register body", [this]()
	{
		TSharedPtr<FJsonObject> Root;
		TestTrue("register parses",
			FJsonSerializer::Deserialize(TJsonReaderFactory<>::Create(MichitaiMultiplayerJson::SerializeRegisterRequest(TEXT("Tester"))), Root)
			&& Root.IsValid() && Root->GetStringField(TEXT("player_name")) == TEXT("Tester"));
	});

	It("parses register responses with null tolerance", [this]()
	{
		const FMultiplayerRegisterResult Result = MichitaiMultiplayerJson::ParseRegisterResponse(
			TEXT("{\"success\":true,\"player_id\":7,\"private_key\":\"tok\",\"player_name\":\"Tester\",\"player_tag\":\"#ABCD1234\",\"account\":\"created\",\"auth\":\"guest\",\"steam_id\":null}"),
			200);
		TestTrue("success", Result.bSuccess);
		TestTrue("token", Result.PlayerToken == TEXT("tok"));
		TestTrue("player id", Result.PlayerId == 7);
		TestTrue("tag", Result.PlayerTag == TEXT("#ABCD1234"));
		TestTrue("http status", Result.HttpStatus == 200);

		const FMultiplayerRegisterResult Failure = MichitaiMultiplayerJson::ParseRegisterResponse(
			TEXT("{\"success\":false,\"error\":\"Player name unavailable\"}"), 409);
		TestFalse("failure not success", Failure.bSuccess);
		TestTrue("error surfaced", Failure.Error == TEXT("Player name unavailable"));

		const FMultiplayerRegisterResult Garbage = MichitaiMultiplayerJson::ParseRegisterResponse(TEXT("<html>"), 502);
		TestFalse("html not success", Garbage.bSuccess);
		TestFalse("garbage has an error string", Garbage.Error.IsEmpty());
	});

	It("parses auth, time and receipt responses", [this]()
	{
		const FMultiplayerAuthResult Auth = MichitaiMultiplayerJson::ParseAuthResponse(
			TEXT("{\"success\":true,\"player\":{\"id\":7,\"game_id\":3,\"player_name\":\"Tester\",\"player_tag\":\"#ABCD1234\",\"is_online\":true,\"player_data\":{\"level\":3},\"last_login\":null}}"),
			200);
		TestTrue("auth success", Auth.bSuccess);
		TestTrue("player id", Auth.Player.PlayerId == 7);
		TestTrue("player data preserved", Auth.Player.PlayerDataJson.Contains(TEXT("\"level\":3")));
		TestTrue("null last_login tolerated", Auth.Player.LastLogin.IsEmpty());

		const FMultiplayerTimeResult Time = MichitaiMultiplayerJson::ParseTimeResponse(
			TEXT("{\"success\":true,\"utc\":\"2026-12-18 07:30:00\",\"timestamp\":1797579000,\"readable\":\"Dec 18\"}"), 200);
		TestTrue("time success", Time.bSuccess && Time.Timestamp == 1797579000);

		const FMultiplayerBatchReceipt Receipt = MichitaiMultiplayerJson::ParseBatchReceipt(
			TEXT("{\"success\":true,\"accepted\":1,\"duplicates\":0,\"request_id\":\"0123456789abcdef0123456789abcdef\"}"), 202);
		TestTrue("receipt success", Receipt.bSuccess && Receipt.Accepted == 1 && Receipt.RequestId.Len() == 32);
	});

	It("serializes LiveOps and growth bodies exactly", [this]()
	{
		TSharedPtr<FJsonObject> Root;
		TestTrue("trigger parses", FJsonSerializer::Deserialize(
			TJsonReaderFactory<>::Create(MichitaiMultiplayerLiveOpsJson::SerializeCampaignTrigger(TEXT("cmp_welcome"), TEXT("production"))), Root) && Root.IsValid());
		if (Root.IsValid())
		{
			TestTrue("trigger campaign id", Root->GetStringField(TEXT("campaign_id")) == TEXT("cmp_welcome"));
			TestTrue("trigger environment", Root->GetStringField(TEXT("environment")) == TEXT("production"));
			TestTrue("trigger field count", Root->Values.Num() == 2);
		}

		Root.Reset();
		TestTrue("optout parses", FJsonSerializer::Deserialize(
			TJsonReaderFactory<>::Create(MichitaiMultiplayerLiveOpsJson::SerializeCampaignOptOut(true)), Root) && Root.IsValid());
		if (Root.IsValid())
		{
			TestTrue("optout flag", Root->GetBoolField(TEXT("opt_out")) == true);
			TestTrue("optout field count", Root->Values.Num() == 1);
		}

		Root.Reset();
		TestTrue("mint parses", FJsonSerializer::Deserialize(
			TJsonReaderFactory<>::Create(MichitaiMultiplayerLiveOpsJson::SerializeReferralCodeMint(TEXT("prg_launch"), TEXT(""))), Root) && Root.IsValid());
		if (Root.IsValid())
		{
			TestTrue("mint program id", Root->GetStringField(TEXT("program_id")) == TEXT("prg_launch"));
			TestTrue("empty environment defaults to production", Root->GetStringField(TEXT("environment")) == TEXT("production"));
		}

		Root.Reset();
		TestTrue("referral parses", FJsonSerializer::Deserialize(
			TJsonReaderFactory<>::Create(MichitaiMultiplayerLiveOpsJson::SerializeReferralClaim(TEXT("INVITE-7X"), TEXT("production"))), Root) && Root.IsValid());
		if (Root.IsValid())
		{
			TestTrue("referral code", Root->GetStringField(TEXT("code")) == TEXT("INVITE-7X"));
			TestTrue("referral field count", Root->Values.Num() == 2);
		}
	});

	It("parses LiveOps responses preserving nested documents", [this]()
	{
		const FMultiplayerLiveOpsConfigResult Config = MichitaiMultiplayerLiveOpsJson::ParseConfigResponse(
			TEXT("{\"success\":true,\"environment\":\"production\",\"revision\":3,\"revision_hash\":\"abc\",\"default\":false,\"stale\":false,\"config\":{\"feature_x\":true,\"level\":{\"cap\":50}}}"),
			200, TEXT("\"cfg-etag-1\""));
		TestTrue("config success", Config.bSuccess);
		TestTrue("config revision", Config.Revision == 3);
		TestTrue("config etag", Config.Etag == TEXT("\"cfg-etag-1\""));
		TestTrue("config document preserved", Config.ConfigJson.Contains(TEXT("feature_x")) && Config.ConfigJson.Contains(TEXT("\"cap\":50")));

		const FMultiplayerLiveOpsEventsResult Events = MichitaiMultiplayerLiveOpsJson::ParseEventsResponse(
			TEXT("{\"success\":true,\"environment\":\"production\",\"revision\":5,\"events\":[{\"id\":\"evt_winter\",\"name\":\"Winterfest\",\"starts_at\":\"2026-12-01 00:00:00\",\"ends_at\":\"2027-01-01 00:00:00\",\"starts_ms\":1790294400000,\"ends_ms\":1792972800000,\"state\":\"active\",\"payload\":{\"bonus\":2}}]}"),
			200, TEXT(""));
		TestTrue("events success", Events.bSuccess);
		TestTrue("one event", Events.Events.Num() == 1);
		if (Events.Events.Num() == 1)
		{
			TestTrue("event id", Events.Events[0].Id == TEXT("evt_winter"));
			TestTrue("event ms precision", Events.Events[0].StartsMs == 1790294400000LL);
			TestTrue("event payload preserved", Events.Events[0].PayloadJson.Contains(TEXT("\"bonus\":2")));
		}

		const FMultiplayerRewardClaimResult Claim = MichitaiMultiplayerLiveOpsJson::ParseRewardClaimResponse(
			TEXT("{\"success\":true,\"environment\":\"production\",\"reward_id\":\"rwd_daily\",\"period_index\":3,\"items\":{\"coins\":100},\"already_claimed\":false,\"claimed_at\":\"2026-12-18 08:00:00\"}"),
			200);
		TestTrue("claim success", Claim.bSuccess);
		TestTrue("period index", Claim.PeriodIndex == 3);
		TestTrue("items document preserved", Claim.ItemsJson.Contains(TEXT("\"coins\":100")));

		// empty 304 bodies must never surface as parse errors in the cache path
		const FMultiplayerLiveOpsConfigResult Empty = MichitaiMultiplayerLiveOpsJson::ParseConfigResponse(TEXT(""), 304, TEXT("x"));
		TestFalse("empty body is not success", Empty.bSuccess);

		const FMultiplayerReferralClaimResult Referral = MichitaiMultiplayerLiveOpsJson::ParseReferralClaimResponse(
			TEXT("{\"success\":true,\"environment\":\"production\",\"program_id\":\"prg_launch\",\"state\":\"attributed\",\"qualified\":false,\"inviter_player_id\":7,\"milestone_achievement\":null,\"attributed_at\":\"2026-12-18 08:00:00\",\"qualified_at\":null}"),
			200);
		TestTrue("referral success", Referral.bSuccess);
		TestTrue("referral inviter", Referral.InviterPlayerId == 7);
		TestTrue("null milestone tolerated", Referral.MilestoneAchievement.IsEmpty());
	});

	FString StubBase;
	if (FParse::Value(FCommandLine::Get(), TEXT("-MULTIPLAYERSTUB="), StubBase))
	{
		LatentIt("round-trips register, login, time and batch through the engine HTTP transport", FTimespan::FromSeconds(180), // generous: headless editor on minimal hardware
			[this, StubBase](const FDoneDelegate& Done)
			{
				struct FState
				{
					int32 Step = 0;
					FString PlayerToken;
					bool bFailed = false;
					FString Failure;
				};
				TSharedPtr<FState> State = MakeShared<FState>();
				TSharedPtr<IMultiplayerTransport> Transport = CreateMultiplayerHttpTransport();

				auto Send = [Transport, StubBase](const FString& Verb, const FString& Endpoint, const FString& Body,
					const FString& PlayerToken, TFunction<void(const FMultiplayerResponse&)> OnComplete)
				{
					FMultiplayerRequest Request;
					Request.Verb = Verb;
					FString RootUrl = StubBase;
					if (Endpoint.StartsWith(TEXT("/")))
					{
						if (RootUrl.EndsWith(TEXT("/api")))
						{
							RootUrl.LeftChopInline(4);
						}
						Request.Url = RootUrl + Endpoint;
					}
					else
					{
						Request.Url = StubBase + TEXT("/") + Endpoint;
					}
					Request.BodyJson = Body;
					Request.ApiToken = TEXT("TEST-GAME-KEY");
					Request.PlayerToken = PlayerToken;
					Transport->Send(Request, MoveTemp(OnComplete));
				};

				auto Fail = [this, State, Done](const FString& Why)
				{
					State->bFailed = true;
					State->Failure = Why;
					AddError(Why);
					Done.Execute();
				};

				// step 1: server time
				Send(TEXT("GET"), TEXT("core/time.php"), FString(), FString(),
					[State, Send, Fail, Done, StubBase](const FMultiplayerResponse& TimeResponse) mutable
					{
						UE_LOG(LogTemp, Display, TEXT("MPSPEC step1 time: status=%d err=%d len=%d"), TimeResponse.HttpStatus, TimeResponse.bTransportError ? 1 : 0, TimeResponse.Body.Len());
						if (TimeResponse.bTransportError || TimeResponse.HttpStatus != 200
							|| !MichitaiMultiplayerJson::ParseTimeResponse(TimeResponse.Body, TimeResponse.HttpStatus).bSuccess)
						{
							Fail(TEXT("time read failed"));
							return;
						}

						// step 2: guest registration
						Send(TEXT("POST"), TEXT("core/game_players.php/register"),
							MichitaiMultiplayerJson::SerializeRegisterRequest(TEXT("UeTester")), FString(),
							[State, Send, Fail, Done, StubBase](const FMultiplayerResponse& RegisterResponse) mutable
							{
								UE_LOG(LogTemp, Display, TEXT("MPSPEC step2 register: status=%d len=%d"), RegisterResponse.HttpStatus, RegisterResponse.Body.Len());
								const FMultiplayerRegisterResult Registered =
									MichitaiMultiplayerJson::ParseRegisterResponse(RegisterResponse.Body, RegisterResponse.HttpStatus);
								if (!Registered.bSuccess || Registered.PlayerToken.IsEmpty())
								{
									Fail(TEXT("register failed"));
									return;
								}
								State->PlayerToken = Registered.PlayerToken;

								// step 3: authenticate the token
								Send(TEXT("PUT"), TEXT("core/game_players.php/login"), FString(), State->PlayerToken,
									[State, Send, Fail, Done, StubBase](const FMultiplayerResponse& LoginResponse) mutable
									{
										UE_LOG(LogTemp, Display, TEXT("MPSPEC step3 login: status=%d len=%d"), LoginResponse.HttpStatus, LoginResponse.Body.Len());
										const FMultiplayerAuthResult Auth =
											MichitaiMultiplayerJson::ParseAuthResponse(LoginResponse.Body, LoginResponse.HttpStatus);
										if (!Auth.bSuccess || Auth.Player.PlayerId != 7)
										{
											Fail(TEXT("login failed"));
											return;
										}

										// step 4: durable analytics batch
										FMultiplayerAnalyticsEvent Event;
										Event.Name = EMultiplayerEventName::SessionStarted;
										Event.SessionId = MichitaiMultiplayer::NewV4Guid();
										Event.EventId = MichitaiMultiplayer::NewV4Guid();
										Event.OccurredAt = FDateTime::UtcNow();
										Send(TEXT("POST"), TEXT("/api/module/analytics/batch"),
											MichitaiMultiplayerJson::SerializeAnalyticsBatch({ Event }, MichitaiMultiplayer::NewV4Guid()),
											State->PlayerToken,
											[State, Send, Fail, Done](const FMultiplayerResponse& BatchResponse) mutable
											{
												UE_LOG(LogTemp, Display, TEXT("MPSPEC step4 batch: status=%d err=%d len=%d"), BatchResponse.HttpStatus, BatchResponse.bTransportError ? 1 : 0, BatchResponse.Body.Len());
												const FMultiplayerBatchReceipt Receipt =
													MichitaiMultiplayerJson::ParseBatchReceipt(BatchResponse.Body, BatchResponse.HttpStatus);
												if (!Receipt.bSuccess || Receipt.HttpStatus != 202 || Receipt.RequestId.Len() != 32)
												{
													Fail(TEXT("batch receipt failed"));
													return;
												}
												Done.Execute();
											});
									});
							});
					});
			});
		LatentIt("round-trips the LiveOps and growth surface through the subsystem", FTimespan::FromSeconds(180),
			[this, StubBase](const FDoneDelegate& Done)
			{
				struct FLiveOpsState
				{
					TStrongObjectPtr<UMultiplayerSubsystem> Sys;
					FString PlayerToken;
				};
				TSharedPtr<FLiveOpsState> State = MakeShared<FLiveOpsState>();
				// The subsystem normally comes alive through the game instance; in
				// automation there is none, so the transport is injected explicitly.
				// UGameInstanceSubsystem carries Within=GameInstance, so object
				// construction needs a game-instance outer even in automation.
				// The instance is never initialized; the outer chain alone
				// satisfies construction, and the subsystem's strong reference
				// keeps it alive through the outer chain.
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
					[State, Fail, Done, StubBase](const FMultiplayerRegisterResult& Registered) mutable
					{
						if (!Registered.bSuccess || Registered.PlayerToken.IsEmpty())
						{
							Fail(TEXT("liveops register failed"));
							return;
						}
						State->PlayerToken = Registered.PlayerToken;
						UMultiplayerSubsystem* Sys = State->Sys.Get();

						// step 2: first config read populates the validator cache
						Sys->GetLiveOpsConfig(TEXT("production"), true,
							[State, Fail, Done, StubBase](const FMultiplayerLiveOpsConfigResult& Config) mutable
							{
								if (!Config.bSuccess || Config.Revision != 3 || Config.bCacheHit
									|| !Config.ConfigJson.Contains(TEXT("feature_x")) || Config.Etag.IsEmpty())
								{
									Fail(TEXT("liveops config read failed"));
									return;
								}
								UMultiplayerSubsystem* Sys = State->Sys.Get();

								// step 3: the conditional re-read must answer 304 and serve the
								// cache — proving validator propagation and empty-body tolerance.
								Sys->GetLiveOpsConfig(TEXT("production"), true,
									[State, Fail, Done, StubBase](const FMultiplayerLiveOpsConfigResult& Cached) mutable
									{
										if (!Cached.bSuccess || !Cached.bCacheHit || Cached.bOfflineFallback
											|| Cached.HttpStatus != 304 || Cached.Revision != 3
											|| !Cached.ConfigJson.Contains(TEXT("feature_x")))
										{
											Fail(TEXT("liveops config cache hit failed"));
											return;
										}
										UMultiplayerSubsystem* Sys = State->Sys.Get();

										// step 4: snapshot export/import round-trips the cache
										const FString Snapshot = Sys->ExportLiveOpsCache();
										if (!Snapshot.Contains(TEXT("\"schema\":1")) || !Snapshot.Contains(TEXT("\"resource\":\"config\"")))
										{
											Fail(TEXT("liveops cache export malformed"));
											return;
										}
										Sys->InvalidateLiveOpsCache(TEXT(""), TEXT(""));
										if (Sys->ImportLiveOpsCache(Snapshot) != 1)
										{
											Fail(TEXT("liveops cache import failed"));
											return;
										}

										// step 5: a dead endpoint must fall back to the last good copy
										Sys->Configure(TEXT("TEST-GAME-KEY"), TEXT("http://127.0.0.1:1/api"));
										Sys->GetLiveOpsConfig(TEXT("production"), true,
											[State, Fail, Done, StubBase](const FMultiplayerLiveOpsConfigResult& Offline) mutable
											{
												if (!Offline.bSuccess || !Offline.bOfflineFallback || !Offline.bCacheHit
													|| Offline.Revision != 3 || Offline.CacheError.IsEmpty())
												{
													Fail(TEXT("liveops offline fallback failed"));
													return;
												}
												UMultiplayerSubsystem* Sys = State->Sys.Get();
												Sys->Configure(TEXT("TEST-GAME-KEY"), StubBase);

												// step 6: event schedule read
												Sys->GetLiveOpsEvents(TEXT("production"), false,
													[State, Fail, Done](const FMultiplayerLiveOpsEventsResult& Events) mutable
													{
														if (!Events.bSuccess || Events.Events.Num() != 1
															|| Events.Events[0].Id != TEXT("evt_winter")
															|| !Events.Events[0].PayloadJson.Contains(TEXT("bonus")))
														{
															Fail(TEXT("liveops events read failed"));
															return;
														}
														UMultiplayerSubsystem* Sys = State->Sys.Get();

														// step 7: eligible campaigns (records exposure server-side)
														Sys->GetPlayerCampaigns(State->PlayerToken, TEXT("production"),
															[State, Fail, Done](const FMultiplayerCampaignsResult& Campaigns) mutable
															{
																if (!Campaigns.bSuccess || Campaigns.Campaigns.Num() != 1
																	|| Campaigns.Campaigns[0].CampaignId != TEXT("cmp_welcome")
																	|| Campaigns.Campaigns[0].TriggerEvent != TEXT("first_login"))
																{
																	Fail(TEXT("liveops campaigns read failed"));
																	return;
																}
																UMultiplayerSubsystem* Sys = State->Sys.Get();

																// step 8: trigger report
																Sys->TriggerCampaign(State->PlayerToken, TEXT("cmp_welcome"), TEXT("production"),
																	[State, Fail, Done](const FMultiplayerCampaignTriggerResult& Trigger) mutable
																	{
																		if (!Trigger.bSuccess || !Trigger.bRecorded
																			|| Trigger.CampaignId != TEXT("cmp_welcome"))
																		{
																			Fail(TEXT("liveops campaign trigger failed"));
																			return;
																		}
																		UMultiplayerSubsystem* Sys = State->Sys.Get();

																		// step 9: opt-out
																		Sys->SetCampaignOptOut(State->PlayerToken, true,
																			[State, Fail, Done](const FMultiplayerOptOutResult& OptOut) mutable
																			{
																				if (!OptOut.bSuccess || !OptOut.bOptedOut)
																				{
																					Fail(TEXT("liveops opt-out failed"));
																					return;
																				}
																				UMultiplayerSubsystem* Sys = State->Sys.Get();

																				// step 10: reward claim
																				Sys->ClaimReward(State->PlayerToken, TEXT("rwd_daily"), TEXT("production"),
																					[State, Fail, Done](const FMultiplayerRewardClaimResult& Claim) mutable
																					{
																						if (!Claim.bSuccess || Claim.RewardId != TEXT("rwd_daily")
																							|| Claim.PeriodIndex != 3 || Claim.bAlreadyClaimed
																							|| !Claim.ItemsJson.Contains(TEXT("coins")))
																						{
																							Fail(TEXT("liveops reward claim failed"));
																							return;
																						}
																						UMultiplayerSubsystem* Sys = State->Sys.Get();

																						// step 11: mint the referral code
																						Sys->MintReferralCode(State->PlayerToken, TEXT("prg_launch"), TEXT("production"),
																							[State, Fail, Done](const FMultiplayerReferralCodeResult& Minted) mutable
																							{
																								if (!Minted.bSuccess || Minted.Code != TEXT("INVITE-7X")
																									|| Minted.ProgramId != TEXT("prg_launch"))
																								{
																									Fail(TEXT("growth code mint failed"));
																									return;
																								}
																								UMultiplayerSubsystem* Sys = State->Sys.Get();

																								// step 12: record the attribution
																								Sys->ClaimReferral(State->PlayerToken, TEXT("INVITE-7X"), TEXT("production"),
																									[Fail, Done](const FMultiplayerReferralClaimResult& Referral) mutable
																									{
																										if (!Referral.bSuccess || Referral.State != TEXT("attributed")
																											|| Referral.InviterPlayerId != 7)
																										{
																											Fail(TEXT("growth referral claim failed"));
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
							});
					});
			});
	}
}

#endif // WITH_DEV_AUTOMATION_TESTS
