// FHttpModule-backed transport. Completion delegates can fire off the game
// thread (HTTP worker), so every callback is marshalled with an explicit
// game-thread task. Shutdown cancels in-flight requests and drops every
// pending callback, which is what subsystem teardown relies on.

#include "MultiplayerTransport.h"

#include "Async/Async.h"

#include <atomic>
#include "HttpModule.h"
#include "Interfaces/IHttpRequest.h"
#include "Interfaces/IHttpResponse.h"

namespace
{
	class FMultiplayerHttpTransport : public IMultiplayerTransport, public TSharedFromThis<FMultiplayerHttpTransport>
	{
	public:
		void Send(const FMultiplayerRequest& Request, FMultiplayerResponseCallback OnComplete) override
		{
			if (bShutdown.load()) return;

			TSharedPtr<IHttpRequest, ESPMode::ThreadSafe> HttpRequest = FHttpModule::Get().CreateRequest();
			HttpRequest->SetVerb(Request.Verb);
			HttpRequest->SetURL(Request.Url);
			HttpRequest->SetTimeout(30.0f);
			HttpRequest->SetHeader(TEXT("Accept"), TEXT("application/json"));
			if (!Request.ApiToken.IsEmpty())
			{
				HttpRequest->SetHeader(TEXT("X-Api-Token"), Request.ApiToken);
			}
			if (!Request.PlayerToken.IsEmpty())
			{
				HttpRequest->SetHeader(TEXT("X-Game-Player-Token"), Request.PlayerToken);
			}
			if (!Request.BodyJson.IsEmpty())
			{
				HttpRequest->SetHeader(TEXT("Content-Type"), TEXT("application/json"));
				HttpRequest->SetContentAsString(Request.BodyJson);
			}
			for (const TPair<FString, FString>& Header : Request.Headers)
			{
				HttpRequest->SetHeader(Header.Key, Header.Value);
			}

			TWeakPtr<FMultiplayerHttpTransport> WeakSelf = AsShared();
			{
				FScopeLock Lock(&ActiveMutex);
				ActiveRequests.Add(HttpRequest);
			}

			HttpRequest->OnProcessRequestComplete().BindLambda(
				[WeakSelf, OnComplete](TSharedPtr<IHttpRequest, ESPMode::ThreadSafe> CompletedRequest,
					TSharedPtr<IHttpResponse, ESPMode::ThreadSafe> HttpResponse, bool bConnectedSuccessfully)
				{
					FMultiplayerResponse Result;
					if (bConnectedSuccessfully && HttpResponse.IsValid())
					{
						Result.HttpStatus = HttpResponse->GetResponseCode();
						Result.Body = HttpResponse->GetContentAsString();
						for (const FString& Line : HttpResponse->GetAllHeaders())
						{
							FString Name, Value;
							if (Line.Split(TEXT(":"), &Name, &Value))
							{
								Result.Headers.Add(Name.TrimStartAndEnd().ToLower(), Value.TrimStartAndEnd());
							}
						}
					}
					else
					{
						Result.bTransportError = true;
						Result.TransportError = TEXT("connection failed");
					}

					// Marshal onto the game thread; completion may arrive on the
					// HTTP worker thread depending on the platform backend.
					AsyncTask(ENamedThreads::GameThread, [WeakSelf, CompletedRequest, Result, OnComplete]()
					{
						TSharedPtr<FMultiplayerHttpTransport> Pinned = WeakSelf.Pin();
						if (!Pinned.IsValid()) return;
						{
							FScopeLock Lock(&Pinned->ActiveMutex);
							Pinned->ActiveRequests.Remove(CompletedRequest);
						}
						if (Pinned->bShutdown.load()) return;
						if (OnComplete) OnComplete(Result);
					});
				});

			if (!HttpRequest->ProcessRequest())
			{
				FScopeLock Lock(&ActiveMutex);
				ActiveRequests.Remove(HttpRequest);
				FMultiplayerResponse Result;
				Result.bTransportError = true;
				Result.TransportError = TEXT("request failed to start");
				if (OnComplete) OnComplete(Result);
			}
		}

		void Shutdown() override
		{
			bShutdown.store(true);
			FScopeLock Lock(&ActiveMutex);
			for (const TSharedPtr<IHttpRequest, ESPMode::ThreadSafe>& Request : ActiveRequests)
			{
				if (Request.IsValid())
				{
					Request->CancelRequest();
				}
			}
			ActiveRequests.Reset();
		}

	private:
		std::atomic<bool> bShutdown{ false };
		FCriticalSection ActiveMutex;
		TArray<TSharedPtr<IHttpRequest, ESPMode::ThreadSafe>> ActiveRequests;
	};
}

TSharedPtr<IMultiplayerTransport> CreateMultiplayerHttpTransport()
{
	return MakeShared<FMultiplayerHttpTransport>();
}
