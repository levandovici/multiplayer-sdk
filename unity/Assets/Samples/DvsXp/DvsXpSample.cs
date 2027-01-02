using System;
using System.IO;
using System.Threading;
using System.Threading.Tasks;
using Michitai.Multiplayer;
using Michitai.Multiplayer.Module.Dvs;
using Michitai.Multiplayer.Core.Players;
using UnityEngine;

namespace Michitai.Samples
{
    public sealed class DvsXpSample : MonoBehaviour
    {
        public string homeApi = "http://127.0.0.1:8080/api";
        public string publicGameKey;
        string playerToken = "", matchText = "", message = "";
        bool busy;
        DvsClient client;
        DvsProgress progress;
        Guid submissionId, commandId;
        long submissionRevision;
        readonly CancellationTokenSource lifetime = new CancellationTokenSource();

        void OnDestroy() { lifetime.Cancel(); }

        void OnGUI()
        {
            GUILayout.BeginArea(new Rect(12, 12, Mathf.Min(560, Screen.width - 24), Screen.height - 24), GUI.skin.box);
            GUILayout.Label("Protected XP");
            GUI.enabled = !busy;
            if (client == null)
            {
                GUILayout.Label("Player token");
                playerToken = GUILayout.PasswordField(playerToken, '*');
                if (GUILayout.Button("Connect")) Run(Connect);
            }
            else
            {
                if (progress != null)
                    GUILayout.Label("XP " + progress.xp + " (" + progress.provenance + ")   Verified XP " + progress.verified_xp +
                                    "   Revision " + progress.revision);
                if (GUILayout.Button("Refresh progress")) Run(Refresh);
                if (progress != null && progress.provenance == "verified")
                {
                    if (GUILayout.Button("Record and submit score")) Run(Submit);
                    GUILayout.Label("Match ID for status or reconnect");
                    matchText = GUILayout.TextField(matchText);
                    if (GUILayout.Button("Watch match")) Run(Watch);
                }
                else if (progress != null && GUILayout.Button("Save 25 more unverified XP")) Run(Save);
                if (GUILayout.Button("Serve as reviewer (Windows)")) Run(Review);
            }
            GUI.enabled = true;
            GUILayout.Label(message);
            GUILayout.EndArea();
        }

        async void Run(Func<Task> work)
        {
            if (busy) return;
            busy = true;
            try { await work(); }
            catch (OperationCanceledException) { }
            catch (Exception e) { message = e.Message; }
            finally { busy = false; }
        }

        async Task Connect()
        {
            var api = new Client(publicGameKey, baseUrl: homeApi);
            var session = await DvsClient.ConnectAsync(api, playerToken, lifetime.Token);
            progress = await session.GetProgressAsync(lifetime.Token);
            client = session;
            client.StatusChanged += (id, value) => message = value.verification_delayed ? "Verification delayed" : value.status;
            _ = Heartbeat(api, playerToken);
            playerToken = "";
        }

        async Task Heartbeat(Client api, string token)
        {
            try
            {
                while (true)
                {
                    await Task.Delay(20000, lifetime.Token);
                    var beat = await Players.SendPlayerHeartbeatAsync(api, token, lifetime.Token);
                    if (!beat.success) throw new InvalidOperationException(beat.error);
                }
            }
            catch (OperationCanceledException) when (lifetime.IsCancellationRequested) { }
            catch (Exception e) { message = "Heartbeat failed: " + e.Message; }
        }
        async Task Refresh() { progress = await client.GetProgressAsync(lifetime.Token); }
        async Task Save() { progress = await client.SaveUnverifiedAsync(progress, progress.xp + 25, lifetime.Token); }

        // Shared with the end-to-end acceptance test. Stable IDs make an interrupted upload retryable.
        public static async Task<DvsStatus> SubmitScoreAsync(DvsClient session, int participant, long revision,
            Guid matchId, Guid inputId, CancellationToken ct)
        {
            var match = await session.CreateAsync(matchId, new[] { participant }, revision, ct);
            await match.StartAsync(ct);
            await match.RecordAsync(inputId, 0, ScoreCommand.Add, 3, ct);
            return await match.SubmitAsync(ct);
        }

        async Task Submit()
        {
            if (submissionId == Guid.Empty || submissionRevision != progress.revision)
            {
                submissionId = Guid.NewGuid();
                commandId = Guid.NewGuid();
                submissionRevision = progress.revision;
            }
            matchText = submissionId.ToString("D");
            var result = await SubmitScoreAsync(client, client.PlayerId, submissionRevision, submissionId, commandId, lifetime.Token);
            message = result.status;
            submissionId = Guid.Empty;
        }

        async Task Watch()
        {
            await client.WatchAsync(Guid.Parse(matchText), lifetime.Token);
            await Refresh();
        }

        async Task Review()
        {
            string scope = homeApi + "|" + publicGameKey + "|" + client.GameId + "|" + client.PlayerId;
            using (var key = DvsSigningKey.OpenWindows(Path.Combine(Application.persistentDataPath, "DvsKeys"), scope))
            {
                var worker = new DvsVerifier(client, key);
                worker.JobReceived += id => message = "Replaying " + id;
                worker.RetryScheduled += detail => message = "Retrying verification: " + detail;
                message = "Waiting for assignments. Leave Play mode to stop.";
                await worker.RunAsync(lifetime.Token);
            }
        }
    }
}
