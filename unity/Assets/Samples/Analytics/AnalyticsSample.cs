using System;
using System.Net.Http;
using System.Threading;
using System.Threading.Tasks;
using Michitai.Multiplayer;
using Michitai.Multiplayer.Core.Players;
using Michitai.Multiplayer.Module.Analytics;
using UnityEngine;

namespace Michitai.Samples
{
    public sealed class AnalyticsSample : MonoBehaviour
    {
        public string homeApi = "http://127.0.0.1:8080/api";
        [Serializable] private sealed class PlayerData { }

        private string gameKey = "", playerToken = "", message = "";
        private bool permitted, busy;
        private Client client;
        private SessionAnalytics analytics;
        private readonly HttpClient http = new HttpClient(new HttpClientHandler { AllowAutoRedirect = false })
            { Timeout = TimeSpan.FromSeconds(15) };
        private readonly CancellationTokenSource lifetime = new CancellationTokenSource();

        public static bool ValidHome(string url)
        {
            return Uri.TryCreate(url, UriKind.Absolute, out var uri)
                && (uri.Scheme == Uri.UriSchemeHttps || (uri.Scheme == Uri.UriSchemeHttp && uri.IsLoopback))
                && uri.UserInfo.Length == 0 && uri.Query.Length == 0 && uri.Fragment.Length == 0
                && uri.AbsolutePath.TrimEnd('/').EndsWith("/api", StringComparison.Ordinal);
        }

        // Explicit action for a synthetic test account. Never serialize credentials into a scene.
        public async Task<AnalyticsFlushResult> SendAsync(string key, string token, bool permission)
        {
            if (busy) throw new InvalidOperationException("A sample request is already running.");
            analytics?.Shutdown();
            if (!ValidHome(homeApi) || string.IsNullOrWhiteSpace(key) || string.IsNullOrWhiteSpace(token))
                throw new ArgumentException("Enter a trusted game home, public game key and test player token.");
            if (!permission) throw new InvalidOperationException("Gameplay permission is required.");
            busy = true;
            try
            {
                client = new Client(key, baseUrl: homeApi, httpClient: http);
                analytics = new SessionAnalytics(client);
                var ct = lifetime.Token;
                var login = await Players.AuthenticatePlayer<PlayerData>(client, token, ct);
                if (!login.success) throw new InvalidOperationException("Test player sign-in failed.");
                if (!await analytics.InitializeAsync(token, permission, ct))
                    throw new InvalidOperationException("Analytics is unavailable on this home.");
                if (analytics.TrackSessionStart() != TrackResult.Queued)
                    throw new InvalidOperationException("Could not queue the synthetic session.");
                return await analytics.FlushAsync(ct);
            }
            finally { busy = false; }
        }

        private async void Send()
        {
            message = "Sending…";
            try
            {
                var result = await SendAsync(gameKey, playerToken, permitted);
                message = result.Status == FlushStatus.Accepted
                    ? $"Accepted {result.Accepted}, duplicates {result.Duplicates}."
                    : $"Result {result.Status}. Check the home before starting another session.";
            }
            catch (OperationCanceledException) { message = "Cancelled."; }
            catch (Exception) { message = "Check the test player, home and analytics settings."; }
            finally
            {
                playerToken = "";
                permitted = false;
                analytics?.Shutdown();
            }
        }

        private void OnApplicationPause(bool paused)
        {
            if (paused) analytics?.Pause();
            else analytics?.Resume();
        }

        private void OnDestroy()
        {
            lifetime.Cancel();
            analytics?.Shutdown();
            http.Dispose();
            lifetime.Dispose();
        }

        private void OnGUI()
        {
            GUILayout.BeginArea(new Rect(16, 16, Mathf.Min(520, Screen.width - 32), Screen.height - 32), GUI.skin.box);
            GUILayout.Label("Synthetic desktop session");
            GUILayout.Label(homeApi);
            var enabled = GUI.enabled;
            GUI.enabled = enabled && !busy;
            GUILayout.Label("Public game key");
            gameKey = GUILayout.PasswordField(gameKey, '*', 256);
            GUILayout.Label("Test player token");
            playerToken = GUILayout.PasswordField(playerToken, '*', 256);
            permitted = GUILayout.Toggle(permitted, "I have permission to send synthetic gameplay data.");
            GUI.enabled = GUI.enabled && permitted && ValidHome(homeApi) && gameKey.Length > 0 && playerToken.Length > 0;
            if (GUILayout.Button("Send one session start")) Send();
            GUI.enabled = enabled;
            GUILayout.Label(message);
            GUILayout.EndArea();
        }
    }
}
