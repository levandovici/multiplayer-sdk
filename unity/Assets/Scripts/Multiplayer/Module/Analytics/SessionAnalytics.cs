using System;
using System.Collections.Generic;
using System.Globalization;
using System.Net.Http;
using System.Text;
using System.Text.RegularExpressions;
using System.Threading;
using System.Threading.Tasks;
using UnityEngine;

namespace Michitai.Multiplayer.Module.Analytics
{
    public enum TrackResult
    {
        Disabled, Paused, InvalidEvent, InvalidSession, InvalidTime, Full, TooLarge, Queued
    }

    public enum FlushStatus
    {
        Disabled, Paused, Busy, Empty, Expired, Accepted, PlayerCap, OwnerQuota, Throttled,
        Rejected, Unavailable, RefreshHome
    }

    /// <summary>Status of one deliberate flush attempt. RetryAfter is in seconds.</summary>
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
            Code = receipt?.code ?? string.Empty;
            RetryAfter = Math.Max(0, receipt?.retry_after ?? 0);
            RequestId = receipt?.request_id ?? string.Empty;
            if (status == FlushStatus.Accepted && receipt != null)
            {
                Accepted = receipt.accepted;
                Duplicates = receipt.duplicates;
            }
        }
    }

    /// <summary>
    /// Explicit memory-only schema-1 analytics queue for one signed-in player.
    /// There is no disk persistence, background worker or automatic retry. After an
    /// ambiguous flush failure the exact batch and event identifiers are retained so
    /// the game can deliberately replay the same payload.
    /// </summary>
    public sealed class SessionAnalytics
    {
        public const int BatchMaxBytes = 65536;
        public const int BatchMaxEvents = 25;
        private static readonly string[] EventNames =
        {
            "session_started", "session_ended", "tutorial_started", "tutorial_completed",
            "level_started", "level_completed", "room_joined", "room_left",
            "match_started", "match_ended"
        };
        private static readonly HashSet<string> EventNameSet = new HashSet<string>(EventNames, StringComparer.Ordinal);

        public static IReadOnlyCollection<string> ClientEvents { get; } = Array.AsReadOnly(EventNames);

        [Serializable] internal sealed class Properties { public string platform = "desktop"; }
        [Serializable] internal sealed class WireEvent
        {
            public string event_id, session_id;
            public string name;
            public string occurred_at;
            public Properties properties = new Properties();
            [NonSerialized] public long timestamp;
        }
        [Serializable] internal sealed class Batch
        {
            public int schema = 1;
            public string batch_id;
            public WireEvent[] events;
        }
        [Serializable] internal sealed class Receipt : ApiResponse
        {
            public string code, request_id;
            public int retry_after, accepted, duplicates;
        }

        private readonly Client client;
        private readonly Func<Guid> nextId;
        private readonly Func<DateTimeOffset> clock;
        private readonly object sync = new object();
        private readonly List<WireEvent> events = new List<WireEvent>();
        private int capacity, bytes;
        private string player;
        private Batch pending;
        private CancellationTokenSource activeRequest;
        private bool paused;
        private bool active;
        private int generation;

        public SessionAnalytics(Client client)
            : this(client, Guid.NewGuid, () => DateTimeOffset.UtcNow)
        {
        }

        internal SessionAnalytics(Client client, Func<Guid> nextId, Func<DateTimeOffset> clock)
        {
            this.client = client;
            this.nextId = nextId;
            this.clock = clock;
        }

        public bool Enabled
        {
            get { lock (sync) return player != null; }
        }

        public int Count
        {
            get { lock (sync) return events.Count; }
        }

        /// <summary>Probe optional home features. A missing older route is simply unsuccessful.</summary>
        public Task<GameCapabilities> ProbeCapabilitiesAsync(CancellationToken ct = default)
            => client.GetCapabilitiesAsync(ct);

        /// <summary>
        /// Enable collection only after explicit permission and a schema-1 capability.
        /// Missing permission, missing features and offline probes leave collection disabled.
        /// </summary>
        public async Task<bool> InitializeAsync(string playerToken, bool permission, CancellationToken ct = default)
        {
            var resetGeneration = ResetState();
            ct.ThrowIfCancellationRequested();
            if (!permission || string.IsNullOrWhiteSpace(playerToken)) return false;
            GameCapabilities caps;
            try
            {
                caps = await ProbeCapabilitiesAsync(ct);
            }
            catch (HttpRequestException) { return false; }
            catch (OperationCanceledException) when (!ct.IsCancellationRequested) { return false; }
            if (!caps.AnalyticsEnabled) return false;
            lock (sync)
            {
                if (resetGeneration != generation) return false;
                capacity = caps.MaxEvents;
                bytes = caps.MaxBatchBytes;
                player = playerToken;
            }
            return true;
        }

        private static bool ValidUuidV4(Guid value)
        {
            var id = value.ToString("D");
            return id.Length == 36 && id[14] == '4' && "89ab".IndexOf(id[19]) >= 0;
        }

        private int SerializedEventsSize()
        {
            var probe = new Batch { batch_id = Guid.Empty.ToString("D"), events = events.ToArray() };
            return Encoding.UTF8.GetByteCount(JsonUtility.ToJson(probe));
        }

        /// <summary>Queue one allowlisted gameplay event with the fixed schema-1 desktop properties.</summary>
        public TrackResult Track(string name, Guid? sessionId = null, DateTimeOffset? occurredAt = null)
        {
            lock (sync)
            {
                if (player == null) return TrackResult.Disabled;
                if (paused) return TrackResult.Paused;
                if (events.Count >= capacity) return TrackResult.Full;
                if (name == null || !EventNameSet.Contains(name)) return TrackResult.InvalidEvent;

                var session = sessionId ?? nextId();
                if (!ValidUuidV4(session)) return TrackResult.InvalidSession;
                var eventId = nextId();
                if (!ValidUuidV4(eventId)) return TrackResult.InvalidEvent;

                var moment = occurredAt ?? clock();
                string occurred;
                long timestamp;
                try
                {
                    occurred = moment.UtcDateTime.ToString("yyyy-MM-dd'T'HH:mm:ss'Z'", CultureInfo.InvariantCulture);
                    timestamp = moment.ToUnixTimeSeconds();
                }
                catch (ArgumentOutOfRangeException)
                {
                    return TrackResult.InvalidTime;
                }
                var wire = new WireEvent {
                    event_id = eventId.ToString("D"), session_id = session.ToString("D"), name = name,
                    occurred_at = occurred, timestamp = timestamp
                };
                events.Add(wire);
                if (SerializedEventsSize() <= bytes) return TrackResult.Queued;
                events.RemoveAt(events.Count - 1);
                return TrackResult.TooLarge;
            }
        }

        /// <summary>Legacy alias for TrackSessionStarted.</summary>
        public TrackResult TrackSessionStart(Guid? sessionId = null, DateTimeOffset? occurredAt = null)
            => TrackSessionStarted(sessionId, occurredAt);

        public TrackResult TrackSessionStarted(Guid? sessionId = null, DateTimeOffset? occurredAt = null)
            => Track("session_started", sessionId, occurredAt);
        public TrackResult TrackSessionEnded(Guid? sessionId = null, DateTimeOffset? occurredAt = null)
            => Track("session_ended", sessionId, occurredAt);
        public TrackResult TrackTutorialStarted(Guid? sessionId = null, DateTimeOffset? occurredAt = null)
            => Track("tutorial_started", sessionId, occurredAt);
        public TrackResult TrackTutorialCompleted(Guid? sessionId = null, DateTimeOffset? occurredAt = null)
            => Track("tutorial_completed", sessionId, occurredAt);
        public TrackResult TrackLevelStarted(Guid? sessionId = null, DateTimeOffset? occurredAt = null)
            => Track("level_started", sessionId, occurredAt);
        public TrackResult TrackLevelCompleted(Guid? sessionId = null, DateTimeOffset? occurredAt = null)
            => Track("level_completed", sessionId, occurredAt);
        public TrackResult TrackRoomJoined(Guid? sessionId = null, DateTimeOffset? occurredAt = null)
            => Track("room_joined", sessionId, occurredAt);
        public TrackResult TrackRoomLeft(Guid? sessionId = null, DateTimeOffset? occurredAt = null)
            => Track("room_left", sessionId, occurredAt);
        public TrackResult TrackMatchStarted(Guid? sessionId = null, DateTimeOffset? occurredAt = null)
            => Track("match_started", sessionId, occurredAt);
        public TrackResult TrackMatchEnded(Guid? sessionId = null, DateTimeOffset? occurredAt = null)
            => Track("match_ended", sessionId, occurredAt);

        private void RemoveBatchLocked(Batch batch)
        {
            if (!ReferenceEquals(pending, batch)) return;
            events.RemoveRange(0, batch.events.Length);
            pending = null;
        }

        private static bool Expired(WireEvent item, long now)
            => item.timestamp < now - 86400 || item.timestamp > now + 300;

        /// <summary>
        /// Attempt one batch. Ambiguous failures retain its exact contents and IDs.
        /// A validated replay can spend tokens. Honor RetryAfter before another attempt.
        /// </summary>
        public async Task<AnalyticsFlushResult> FlushAsync(CancellationToken ct = default)
        {
            ct.ThrowIfCancellationRequested();
            Batch batch;
            string playerToken;
            int flushGeneration;
            CancellationTokenSource request;
            lock (sync)
            {
                if (player == null) return new AnalyticsFlushResult(FlushStatus.Disabled);
                if (paused) return new AnalyticsFlushResult(FlushStatus.Paused);
                if (active) return new AnalyticsFlushResult(FlushStatus.Busy);
                if (events.Count == 0) return new AnalyticsFlushResult(FlushStatus.Empty);

                var now = clock().ToUnixTimeSeconds();
                if (pending != null)
                {
                    if (Array.Exists(pending.events, item => Expired(item, now)))
                    {
                        RemoveBatchLocked(pending);
                        return new AnalyticsFlushResult(FlushStatus.Expired);
                    }
                }
                else
                {
                    if (events.RemoveAll(item => Expired(item, now)) > 0)
                    {
                        return new AnalyticsFlushResult(FlushStatus.Expired);
                    }
                    if (events.Count == 0) return new AnalyticsFlushResult(FlushStatus.Empty);
                    var batchId = nextId();
                    if (!ValidUuidV4(batchId)) return new AnalyticsFlushResult(FlushStatus.Unavailable);
                    pending = new Batch { batch_id = batchId.ToString("D"), events = events.ToArray() };
                }

                batch = pending;
                playerToken = player;
                flushGeneration = generation;
                request = CancellationTokenSource.CreateLinkedTokenSource(ct);
                activeRequest = request;
                active = true;
            }

            Receipt response;
            var responseReceived = false;
            try
            {
                response = await client.Send<Receipt>(HttpMethod.Post, client.Url("/api/module/analytics/batch"),
                    batch, request.Token, playerToken: playerToken);
                request.Token.ThrowIfCancellationRequested();
                responseReceived = true;
            }
            catch (HttpRequestException)
            {
                return new AnalyticsFlushResult(FlushStatus.Unavailable);
            }
            catch (OperationCanceledException) when (!ct.IsCancellationRequested)
            {
                return new AnalyticsFlushResult(FlushStatus.Unavailable);
            }
            finally
            {
                if (!responseReceived)
                {
                    ClearActive(request);
                    request.Dispose();
                }
            }

            AnalyticsFlushResult outcome;
            lock (sync)
            {
                if (flushGeneration != generation || !ReferenceEquals(pending, batch))
                {
                    outcome = new AnalyticsFlushResult(FlushStatus.Unavailable, response);
                }
                else
                {
                    outcome = HandleLocked(response, batch);
                }
                if (ReferenceEquals(activeRequest, request)) activeRequest = null;
                active = false;
            }
            request.Dispose();
            return outcome;
        }

        private void ClearActive(CancellationTokenSource request)
        {
            lock (sync)
            {
                if (ReferenceEquals(activeRequest, request)) activeRequest = null;
                active = false;
            }
        }

        private static bool ValidRequestId(string value)
        {
            if (value == null || value.Length != 32) return false;
            foreach (var c in value)
                if (!(c >= '0' && c <= '9') && !(c >= 'a' && c <= 'f')) return false;
            return true;
        }

        private static bool HasJsonInteger(string json, string field)
        {
            if (string.IsNullOrEmpty(json)) return false;
            var pattern = "\\\"" + Regex.Escape(field) + "\\\"\\s*:\\s*-?(0|[1-9][0-9]*)(?![0-9.eE+-])";
            return Regex.IsMatch(json, pattern);
        }

        private static bool ValidCounts(Receipt response)
            => HasJsonInteger(response.raw_json, "accepted") && HasJsonInteger(response.raw_json, "duplicates");

        private AnalyticsFlushResult HandleLocked(Receipt response, Batch batch)
        {
            var status = FlushStatus.Unavailable;
            switch (response.HttpStatusCode)
            {
                case 202:
                    if (response.success && ValidCounts(response) && response.accepted >= 0 && response.duplicates >= 0
                        && (long)response.accepted + response.duplicates == batch.events.Length
                        && ValidRequestId(response.request_id))
                    {
                        RemoveBatchLocked(batch);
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
                    ResetState(false);
                    break;
                case 400:
                case 413:
                case 422:
                    RemoveBatchLocked(batch);
                    status = FlushStatus.Rejected;
                    break;
                case 409 when response.code == "batch_conflict" || response.code == "event_conflict":
                    RemoveBatchLocked(batch);
                    status = FlushStatus.Rejected;
                    break;
            }
            return new AnalyticsFlushResult(status, response);
        }

        private int ResetState(bool cancelActive = true)
        {
            CancellationTokenSource request;
            int result;
            lock (sync)
            {
                events.Clear();
                pending = null;
                player = null;
                paused = false;
                request = activeRequest;
                activeRequest = null;
                result = ++generation;
            }
            if (cancelActive) request?.Cancel();
            return result;
        }

        /// <summary>Pause local collection and flushing. An already active network call still settles.</summary>
        public void Pause()
        {
            lock (sync) paused = true;
        }

        public void Resume()
        {
            lock (sync) paused = false;
        }

        /// <summary>Forget the identity and queued data immediately, without waiting for a network reply.</summary>
        public void Shutdown()
        {
            ResetState();
        }
    }
}
