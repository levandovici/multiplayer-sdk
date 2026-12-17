using System;
using System.Collections.Generic;
using System.Globalization;
using System.Net.Http;
using System.Text;
using System.Threading;
using System.Threading.Tasks;
using UnityEngine;

namespace Michitai.Multiplayer
{
    public enum TrackResult { Disabled, Paused, InvalidSession, Full, TooLarge, Queued }
    public enum FlushStatus
    {
        Disabled, Paused, Busy, Empty, Expired, Accepted, PlayerCap, OwnerQuota, Throttled,
        Rejected, Unavailable, RefreshHome
    }

    /// <summary>Status of one attempt. RetryAfter is in seconds. No automatic retries.</summary>
    public sealed class AnalyticsFlushResult
    {
        public FlushStatus Status { get; }
        public int HttpStatusCode { get; }
        public string Code { get; }
        public string RequestId { get; }
        public int RetryAfter { get; }
        public int Accepted { get; }
        public int Duplicates { get; }

        internal AnalyticsFlushResult(FlushStatus status, SessionAnalytics.Receipt receipt = null)
        {
            Status = status;
            HttpStatusCode = receipt?.HttpStatusCode ?? 0;
            Code = receipt?.code;
            RetryAfter = Math.Max(0, receipt?.retry_after ?? 0);
            RequestId = receipt?.request_id;
            if (status == FlushStatus.Accepted)
            {
                Accepted = receipt.accepted;
                Duplicates = receipt.duplicates;
            }
        }
    }

    /// <summary>
    /// Synthetic desktop session starts for a single signed-in player. Call from the Unity
    /// main thread. Shutdown before switching identity, changing home or withdrawing permission.
    /// No background work, disk storage, automatic tracking or retry.
    /// </summary>
    public sealed class SessionAnalytics
    {
        [Serializable] internal sealed class Properties { public string platform = "desktop"; }
        [Serializable] internal sealed class Started
        {
            public string event_id, session_id;
            public string name = "session_started";
            public string occurred_at;
            public Properties properties = new Properties();
            [NonSerialized] public long timestamp;
        }
        [Serializable] internal sealed class Batch
        {
            public int schema = 1;
            public string batch_id;
            public Started[] events;
        }
        [Serializable] internal sealed class Receipt : ApiResponse
        {
            public string code, request_id;
            public int retry_after, accepted, duplicates;
        }

        private readonly Client client;
        private readonly Func<Guid> nextId;
        private readonly Func<DateTimeOffset> clock;
        private readonly List<Started> events = new List<Started>();
        private int capacity, bytes;
        private string player;
        private Batch pending;
        private CancellationTokenSource active;
        private bool paused;

        internal SessionAnalytics(Client client, Func<Guid> nextId, Func<DateTimeOffset> clock)
        {
            this.client = client;
            this.nextId = nextId;
            this.clock = clock;
        }

        public bool Enabled => player != null;
        public int Count => events.Count;

        /// <summary>
        /// After successful sign-in, reset the previous identity and check the home capability.
        /// Missing permission, missing features and offline probes leave collection disabled.
        /// </summary>
        public async Task<bool> InitializeAsync(string playerToken, bool permission, CancellationToken ct = default)
        {
            Shutdown();
            ct.ThrowIfCancellationRequested();
            if (!permission || string.IsNullOrWhiteSpace(playerToken)) return false;
            using var request = CancellationTokenSource.CreateLinkedTokenSource(ct);
            active = request;
            try
            {
                var caps = await client.GetCapabilitiesAsync(request.Token);
                request.Token.ThrowIfCancellationRequested();
                if (!caps.AnalyticsEnabled) return false;
                capacity = caps.MaxEvents;
                bytes = caps.MaxBatchBytes;
                player = playerToken;
                return true;
            }
            catch (HttpRequestException) { return false; }
            catch (OperationCanceledException) when (!request.IsCancellationRequested) { return false; }
            finally { if (active == request) active = null; }
        }

        /// <summary>Record one session start locally. Supply a UUIDv4 or omit it to generate one.</summary>
        public TrackResult TrackSessionStart(Guid? sessionId = null)
        {
            if (!Enabled) return TrackResult.Disabled;
            if (paused) return TrackResult.Paused;
            if (Count >= capacity) return TrackResult.Full;
            var id = (sessionId ?? nextId()).ToString("D");
            if (id[14] != '4' || "89ab".IndexOf(id[19]) < 0) return TrackResult.InvalidSession;
            var now = clock();
            events.Add(new Started {
                event_id = nextId().ToString("D"), session_id = id,
                occurred_at = now.UtcDateTime.ToString("yyyy-MM-dd'T'HH:mm:ss'Z'", CultureInfo.InvariantCulture),
                timestamp = now.ToUnixTimeSeconds()
            });
            var probe = new Batch { batch_id = Guid.Empty.ToString("D"), events = events.ToArray() };
            if (Encoding.UTF8.GetByteCount(JsonUtility.ToJson(probe)) <= bytes) return TrackResult.Queued;
            events.RemoveAt(Count - 1);
            return TrackResult.TooLarge;
        }

        private void RemoveBatch()
        {
            events.RemoveRange(0, pending.events.Length);
            pending = null;
        }

        /// <summary>
        /// Attempt one batch. Ambiguous failures retain its exact contents and IDs.
        /// A validated replay can spend tokens. Honor RetryAfter before another attempt.
        /// </summary>
        public async Task<AnalyticsFlushResult> FlushAsync(CancellationToken ct = default)
        {
            ct.ThrowIfCancellationRequested();
            if (!Enabled) return new AnalyticsFlushResult(FlushStatus.Disabled);
            if (paused) return new AnalyticsFlushResult(FlushStatus.Paused);
            if (active != null) return new AnalyticsFlushResult(FlushStatus.Busy);
            if (Count == 0) return new AnalyticsFlushResult(FlushStatus.Empty);

            var now = clock().ToUnixTimeSeconds();
            bool Expired(Started item) => item.timestamp < now - 86400 || item.timestamp > now + 300;
            // Never split an ambiguous batch. A changed body would conflict with its receipt.
            if (pending != null && Array.Exists(pending.events, Expired))
            {
                RemoveBatch();
                return new AnalyticsFlushResult(FlushStatus.Expired);
            }
            if (pending == null)
            {
                if (events.RemoveAll(Expired) > 0) return new AnalyticsFlushResult(FlushStatus.Expired);
                pending = new Batch { batch_id = nextId().ToString("D"), events = events.ToArray() };
            }

            using var request = CancellationTokenSource.CreateLinkedTokenSource(ct);
            active = request;
            try
            {
                var response = await client.Send<Receipt>(HttpMethod.Post, client.Url("events.php/batch"),
                    pending, request.Token, playerToken: player);
                request.Token.ThrowIfCancellationRequested();
                return Handle(response);
            }
            catch (HttpRequestException) { return new AnalyticsFlushResult(FlushStatus.Unavailable); }
            catch (OperationCanceledException) when (!request.IsCancellationRequested)
            {
                return new AnalyticsFlushResult(FlushStatus.Unavailable);
            }
            finally { if (active == request) active = null; }
        }

        private static bool ValidRequestId(string value)
        {
            if (value == null || value.Length != 32) return false;
            foreach (var c in value)
                if (!(c >= '0' && c <= '9') && !(c >= 'a' && c <= 'f')) return false;
            return true;
        }

        private AnalyticsFlushResult Handle(Receipt response)
        {
            var status = FlushStatus.Unavailable;
            switch (response.HttpStatusCode)
            {
                case 202:
                    if (response.success && response.accepted >= 0 && response.duplicates >= 0
                        && (long)response.accepted + response.duplicates == pending.events.Length
                        && ValidRequestId(response.request_id))
                    {
                        RemoveBatch();
                        status = FlushStatus.Accepted;
                    }
                    break;
                case 429:
                    status = response.code == "player_token_cap" ? FlushStatus.PlayerCap
                        : response.code == "token_quota_exceeded" ? FlushStatus.OwnerQuota : FlushStatus.Throttled;
                    break;
                case 401:
                case 421:
                case 403:
                case 404:
                    status = response.HttpStatusCode == 401 || response.HttpStatusCode == 421
                        ? FlushStatus.RefreshHome : FlushStatus.Disabled;
                    Shutdown();
                    break;
                case 400:
                case 413:
                case 422:
                case 409 when response.code == "batch_conflict" || response.code == "event_conflict":
                    RemoveBatch();
                    status = FlushStatus.Rejected;
                    break;
            }
            return new AnalyticsFlushResult(status, response);
        }

        private void CancelRequest()
        {
            var request = active;
            active = null;
            request?.Cancel();
        }

        /// <summary>Cancel in-flight work while preserving the queue for this identity.</summary>
        public void Pause()
        {
            paused = true;
            CancelRequest();
        }

        public void Resume() => paused = false;

        /// <summary>Forget the identity and queued data immediately, without waiting for a network reply.</summary>
        public void Shutdown()
        {
            events.Clear();
            pending = null;
            player = null;
            paused = false;
            CancelRequest();
        }
    }
}
