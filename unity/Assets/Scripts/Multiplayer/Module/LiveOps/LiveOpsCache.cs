using System;
using System.Collections.Generic;
using System.Threading;
using System.Threading.Tasks;
using UnityEngine;

namespace Michitai.Multiplayer.Module.LiveOps
{
    /// <summary>
    /// Per-client validator cache for published LiveOps config/event reads.
    /// ExportCacheJson() is plain JSON suitable for PlayerPrefs or a save file
    /// and can be restored with ImportCacheJson() for offline startup.
    /// </summary>
    public sealed class LiveOpsCache
    {
        [Serializable]
        private class Entry
        {
            public string resource;
            public string environment;
            public string response_json;
            public string etag;
            public long cached_at_ms;
        }

        [Serializable]
        private class Snapshot
        {
            public int schema = 1;
            public List<Entry> entries = new List<Entry>();
        }

        private readonly Client _client;
        private readonly object _gate = new object();
        private readonly Dictionary<string, Entry> _entries = new Dictionary<string, Entry>();

        public LiveOpsCache(Client client)
        {
            _client = client ?? throw new ArgumentNullException(nameof(client));
        }

        private static string Key(string resource, string environment) => resource + ":" + environment;

        private void Store(string resource, string environment, ApiResponse response)
        {
            if (string.IsNullOrEmpty(response.raw_json)) return;
            var entry = new Entry
            {
                resource = resource,
                environment = environment,
                response_json = response.raw_json,
                etag = response.etag,
                cached_at_ms = DateTimeOffset.UtcNow.ToUnixTimeMilliseconds(),
            };
            lock (_gate) _entries[Key(resource, environment)] = entry;
        }

        private Entry GetEntry(string resource, string environment)
        {
            lock (_gate) return _entries.TryGetValue(Key(resource, environment), out var entry) ? entry : null;
        }

        private static int? RevisionOf(string responseJson)
        {
            var text = LiveOpsJsonUtil.ExtractValue(responseJson, "revision");
            return int.TryParse(text, out var revision) ? revision : (int?)null;
        }

        private static T Restore<T>(Entry entry, bool offline, string error, int httpStatus) where T : ApiResponse, new()
        {
            var cached = JsonUtility.FromJson<T>(entry.response_json) ?? new T();
            cached.success = true;
            cached.raw_json = entry.response_json;
            cached.etag = entry.etag;
            cached.HttpStatusCode = httpStatus;
            if (cached is LiveOpsConfigResponse config)
            {
                config.cache_hit = true;
                config.offline_fallback = offline;
                config.cache_error = error;
            }
            else if (cached is LiveOpsEventsResponse events)
            {
                events.cache_hit = true;
                events.offline_fallback = offline;
                events.cache_error = error;
            }
            return cached;
        }

        private async Task<T> CachedGet<T>(string resource, string environment, bool useCache, CancellationToken ct) where T : ApiResponse, new()
        {
            var entry = useCache ? GetEntry(resource, environment) : null;
            var revision = entry != null ? RevisionOf(entry.response_json) : null;
            T response;
            try
            {
                if (typeof(T) == typeof(LiveOpsConfigResponse))
                {
                    response = (T)(object)await LiveOps.FetchConfigAsync(_client, environment, revision, entry?.etag, ct);
                }
                else
                {
                    response = (T)(object)await LiveOps.FetchEventsAsync(_client, environment, revision, entry?.etag, ct);
                }
            }
            catch (Exception ex) when (!(ex is OperationCanceledException))
            {
                if (entry != null) return Restore<T>(entry, true, ex.Message, 0);
                throw;
            }

            if (response.HttpStatusCode == 304 && entry != null)
            {
                return Restore<T>(entry, false, null, 304);
            }
            if (response.success)
            {
                Store(resource, environment, response);
                return response;
            }
            if (entry != null)
            {
                return Restore<T>(entry, true, response.error ?? "LiveOps read failed", response.HttpStatusCode);
            }
            return response;
        }

        /// <summary>Cache-aware config read with last-good offline fallback.</summary>
        public Task<LiveOpsConfigResponse> GetConfigAsync(string environment = "production", bool useCache = true, CancellationToken ct = default)
            => CachedGet<LiveOpsConfigResponse>("config", string.IsNullOrEmpty(environment) ? "production" : environment, useCache, ct);

        /// <summary>Cache-aware event read with last-good offline fallback.</summary>
        public Task<LiveOpsEventsResponse> GetEventsAsync(string environment = "production", bool useCache = true, CancellationToken ct = default)
            => CachedGet<LiveOpsEventsResponse>("events", string.IsNullOrEmpty(environment) ? "production" : environment, useCache, ct);

        /// <summary>Export the in-memory cache as JSON for platform persistence.</summary>
        public string ExportCacheJson()
        {
            lock (_gate)
            {
                return JsonUtility.ToJson(new Snapshot { entries = new List<Entry>(_entries.Values) });
            }
        }

        /// <summary>Replace the in-memory cache from ExportCacheJson(). Returns imported entries.</summary>
        public int ImportCacheJson(string json)
        {
            var snapshot = JsonUtility.FromJson<Snapshot>(json) ?? new Snapshot();
            var next = new Dictionary<string, Entry>();
            foreach (var entry in snapshot.entries ?? new List<Entry>())
            {
                if ((entry.resource != "config" && entry.resource != "events") || string.IsNullOrEmpty(entry.response_json)) continue;
                if (!RevisionOf(entry.response_json).HasValue) continue;
                entry.environment = string.IsNullOrEmpty(entry.environment) ? "production" : entry.environment;
                next[Key(entry.resource, entry.environment)] = entry;
            }
            lock (_gate)
            {
                _entries.Clear();
                foreach (var pair in next) _entries[pair.Key] = pair.Value;
            }
            return next.Count;
        }

        /// <summary>Invalidate one resource/environment or the whole cache when resource is null.</summary>
        public void Invalidate(string resource = null, string environment = "production")
        {
            lock (_gate)
            {
                if (resource == null) _entries.Clear();
                else _entries.Remove(Key(resource, string.IsNullOrEmpty(environment) ? "production" : environment));
            }
        }
    }
}
