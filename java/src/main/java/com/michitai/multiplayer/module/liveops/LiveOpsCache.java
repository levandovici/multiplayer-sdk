package com.michitai.multiplayer.module.liveops;

import com.fasterxml.jackson.databind.JsonNode;
import com.michitai.multiplayer.ApiResponse;
import com.michitai.multiplayer.Client;

import java.io.IOException;
import java.util.ArrayList;
import java.util.HashMap;
import java.util.List;
import java.util.Map;
import java.util.concurrent.ConcurrentHashMap;

/**
 * Per-client validator cache for published LiveOps config/event reads.
 * exportCacheJson() is plain JSON suitable for platform persistence and can be
 * restored with importCacheJson() for offline startup.
 */
public final class LiveOpsCache {
    private static class Entry {
        public String resource;
        public String environment;
        public String responseJson;
        public String etag;
        public long cachedAtMs;
    }

    private static class Snapshot {
        public int schema = 1;
        public List<Entry> entries = new ArrayList<>();
    }

    private final Client client;
    private final ConcurrentHashMap<String, Entry> entries = new ConcurrentHashMap<>();

    public LiveOpsCache(Client client) {
        if (client == null) throw new IllegalArgumentException("client is required");
        this.client = client;
    }

    private static String key(String resource, String environment) {
        return resource + ":" + environment;
    }

    private void store(String resource, String environment, ApiResponse response) throws IOException {
        Entry entry = new Entry();
        entry.resource = resource;
        entry.environment = environment;
        entry.responseJson = Client.JSON_MAPPER.writeValueAsString(response);
        entry.etag = response.getEtag();
        entry.cachedAtMs = System.currentTimeMillis();
        entries.put(key(resource, environment), entry);
    }

    @SuppressWarnings("unchecked")
    private <T extends ApiResponse> T restore(Entry entry, Class<T> type, boolean offline, String error, int httpStatus) throws IOException {
        T cached = Client.JSON_MAPPER.readValue(entry.responseJson, type);
        cached.setSuccess(true);
        cached.setHttpStatus(httpStatus);
        cached.setEtag(entry.etag);
        if (cached instanceof LiveOpsConfigResponse) {
            LiveOpsConfigResponse config = (LiveOpsConfigResponse) cached;
            config.cacheHit = true;
            config.offlineFallback = offline;
            config.cacheError = error;
        } else if (cached instanceof LiveOpsEventsResponse) {
            LiveOpsEventsResponse events = (LiveOpsEventsResponse) cached;
            events.cacheHit = true;
            events.offlineFallback = offline;
            events.cacheError = error;
        }
        return cached;
    }

    private Integer revisionOf(Entry entry) throws IOException {
        if (entry == null) return null;
        JsonNode root = Client.JSON_MAPPER.readTree(entry.responseJson);
        JsonNode revision = root.get("revision");
        return revision != null && revision.isInt() ? revision.intValue() : null;
    }

    private <T extends ApiResponse> T cachedGet(String resource, String environment, boolean useCache,
                                                Class<T> type) throws IOException {
        Entry entry = useCache ? entries.get(key(resource, environment)) : null;
        Integer revision = revisionOf(entry);
        T response;
        try {
            if (type == LiveOpsConfigResponse.class) {
                response = type.cast(LiveOps.fetchConfig(client, environment, revision, entry == null ? null : entry.etag));
            } else {
                response = type.cast(LiveOps.fetchEvents(client, environment, revision, entry == null ? null : entry.etag));
            }
        } catch (IOException ex) {
            if (entry != null) return restore(entry, type, true, ex.getMessage(), 0);
            throw ex;
        }

        if (response.getHttpStatus() == 304 && entry != null) {
            return restore(entry, type, false, null, 304);
        }
        if (response.isSuccess()) {
            store(resource, environment, response);
            return response;
        }
        if (entry != null) {
            return restore(entry, type, true, response.getError() != null ? response.getError() : "LiveOps read failed", response.getHttpStatus());
        }
        return response;
    }

    /** Cache-aware config read with last-good offline fallback. */
    public LiveOpsConfigResponse getConfig(String environment, boolean useCache) throws IOException {
        String env = environment == null || environment.isEmpty() ? "production" : environment;
        return cachedGet("config", env, useCache, LiveOpsConfigResponse.class);
    }

    /** Cache-aware event read with last-good offline fallback. */
    public LiveOpsEventsResponse getEvents(String environment, boolean useCache) throws IOException {
        String env = environment == null || environment.isEmpty() ? "production" : environment;
        return cachedGet("events", env, useCache, LiveOpsEventsResponse.class);
    }

    public LiveOpsConfigResponse getConfig(String environment) throws IOException {
        return getConfig(environment, true);
    }

    public LiveOpsEventsResponse getEvents(String environment) throws IOException {
        return getEvents(environment, true);
    }

    /** Export the in-memory cache as JSON for platform persistence. */
    public String exportCacheJson() throws IOException {
        Snapshot snapshot = new Snapshot();
        snapshot.entries.addAll(entries.values());
        return Client.JSON_MAPPER.writeValueAsString(snapshot);
    }

    /** Replace the in-memory cache from exportCacheJson(). Returns imported entries. */
    public int importCacheJson(String json) throws IOException {
        Snapshot snapshot = Client.JSON_MAPPER.readValue(json, Snapshot.class);
        Map<String, Entry> next = new HashMap<>();
        if (snapshot.entries != null) {
            for (Entry entry : snapshot.entries) {
                if (entry == null || (!"config".equals(entry.resource) && !"events".equals(entry.resource))
                    || entry.responseJson == null || entry.responseJson.isEmpty()) continue;
                if (revisionOf(entry) == null) continue;
                if (entry.environment == null || entry.environment.isEmpty()) entry.environment = "production";
                next.put(key(entry.resource, entry.environment), entry);
            }
        }
        entries.clear();
        entries.putAll(next);
        return next.size();
    }

    /** Invalidate one resource/environment or the whole cache when resource is null. */
    public void invalidate(String resource, String environment) {
        if (resource == null) {
            entries.clear();
        } else {
            entries.remove(key(resource, environment == null || environment.isEmpty() ? "production" : environment));
        }
    }
}
