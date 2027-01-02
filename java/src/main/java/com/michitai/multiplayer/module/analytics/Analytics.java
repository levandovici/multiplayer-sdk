package com.michitai.multiplayer.module.analytics;

import com.michitai.multiplayer.ApiResponse;
import com.michitai.multiplayer.Client;
import com.michitai.multiplayer.GameCapabilities;
import com.michitai.multiplayer.TokenBudget;

import java.io.IOException;
import java.time.Instant;
import java.time.ZoneOffset;
import java.time.format.DateTimeFormatter;
import java.util.ArrayDeque;
import java.util.ArrayList;
import java.util.Arrays;
import java.util.Collections;
import java.util.LinkedHashMap;
import java.util.LinkedHashSet;
import java.util.List;
import java.util.Map;
import java.util.Set;
import java.util.UUID;
import java.util.function.Supplier;
import java.util.regex.Pattern;

/**
 * Explicit memory-only schema-1 analytics queue for one signed-in player.
 * There is no disk persistence, background worker or automatic retry. After an
 * ambiguous flush failure the exact batch and event identifiers are retained so
 * the game can deliberately replay the same payload.
 */
public final class Analytics {
    public static final int ANALYTICS_BATCH_MAX_BYTES = 65536;
    public static final int ANALYTICS_BATCH_MAX_EVENTS = 25;
    public static final Set<String> CLIENT_EVENTS = Collections.unmodifiableSet(new LinkedHashSet<>(Arrays.asList(
        "session_started", "session_ended", "tutorial_started", "tutorial_completed",
        "level_started", "level_completed", "room_joined", "room_left",
        "match_started", "match_ended"
    )));

    private static final String EVENTS_BATCH = "/api/module/analytics/batch";
    private static final String DUMMY_BATCH_ID = "00000000-0000-4000-8000-000000000000";
    private static final Pattern REQUEST_ID = Pattern.compile("[0-9a-f]{32}");
    private static final DateTimeFormatter UTC_SECONDS = DateTimeFormatter
        .ofPattern("yyyy-MM-dd'T'HH:mm:ss'Z'").withZone(ZoneOffset.UTC);

    private static final class QueuedEvent {
        final Map<String, Object> wire;
        final long timestamp;

        QueuedEvent(Map<String, Object> wire, long timestamp) {
            this.wire = wire;
            this.timestamp = timestamp;
        }
    }

    private static final class PendingBatch {
        final Map<String, Object> wire;
        final List<QueuedEvent> events;

        PendingBatch(Map<String, Object> wire, List<QueuedEvent> events) {
            this.wire = wire;
            this.events = events;
        }
    }

    private final Client client;
    private final Supplier<UUID> idFactory;
    private final Supplier<Instant> clock;
    private final Object sync = new Object();
    private final ArrayDeque<QueuedEvent> events = new ArrayDeque<>();
    private PendingBatch pending;
    private String playerToken;
    private int capacity;
    private int maxBytes;
    private boolean paused;
    private boolean active;
    private int generation;

    public Analytics(Client client) {
        this(client, UUID::randomUUID, Instant::now);
    }

    public Analytics(Client client, Supplier<UUID> idFactory, Supplier<Instant> clock) {
        this.client = client;
        this.idFactory = idFactory;
        this.clock = clock;
    }

    public boolean isEnabled() {
        synchronized (sync) {
            return playerToken != null;
        }
    }

    public int getCount() {
        synchronized (sync) {
            return events.size();
        }
    }

    /** Probe optional home features. A missing older route is simply unsuccessful. */
    public GameCapabilities probeCapabilities() throws IOException {
        return client.getCapabilities();
    }

    /** Enable collection only after explicit permission and a schema-1 capability. */
    public boolean initialize(String token, boolean permission) {
        int resetGeneration = resetState();
        if (!permission || token == null || token.trim().isEmpty()) return false;
        GameCapabilities capabilities;
        try {
            capabilities = probeCapabilities();
        } catch (IOException e) {
            return false;
        }
        if (!capabilities.analyticsEnabled()) return false;
        synchronized (sync) {
            if (resetGeneration != generation) return false;
            capacity = capabilities.maxEvents();
            maxBytes = capabilities.maxBatchBytes();
            playerToken = token;
        }
        return true;
    }

    private static boolean validUuidV4(UUID value) {
        return value != null && value.version() == 4 && value.variant() == 2;
    }

    private static Map<String, Object> batchWire(String batchId, List<Map<String, Object>> eventWires) {
        Map<String, Object> wire = new LinkedHashMap<>();
        wire.put("schema", 1);
        wire.put("batch_id", batchId);
        wire.put("events", eventWires);
        return wire;
    }

    private int serializedEventsSize() {
        List<Map<String, Object>> wires = new ArrayList<>();
        for (QueuedEvent item : events) {
            wires.add(item.wire);
        }
        try {
            return Client.JSON_MAPPER.writeValueAsBytes(batchWire(DUMMY_BATCH_ID, wires)).length;
        } catch (IOException e) {
            return Integer.MAX_VALUE;
        }
    }

    /** Queue one allowlisted gameplay event with the fixed schema-1 desktop properties. */
    public TrackResult track(String name, UUID sessionId, Instant occurredAt) {
        synchronized (sync) {
            if (!isEnabled()) return TrackResult.DISABLED;
            if (paused) return TrackResult.PAUSED;
            if (events.size() >= capacity) return TrackResult.FULL;
            if (!CLIENT_EVENTS.contains(name)) return TrackResult.INVALID_EVENT;

            UUID session = sessionId != null ? sessionId : idFactory.get();
            if (!validUuidV4(session)) return TrackResult.INVALID_SESSION;
            UUID eventId = idFactory.get();
            if (!validUuidV4(eventId)) return TrackResult.INVALID_EVENT;

            Instant moment = occurredAt != null ? occurredAt : clock.get();
            if (moment == null) return TrackResult.INVALID_TIME;
            long timestamp = moment.getEpochSecond();
            Map<String, Object> wire = new LinkedHashMap<>();
            wire.put("event_id", eventId.toString());
            wire.put("session_id", session.toString());
            wire.put("name", name);
            wire.put("occurred_at", UTC_SECONDS.format(Instant.ofEpochSecond(timestamp)));
            wire.put("properties", Collections.singletonMap("platform", "desktop"));
            events.add(new QueuedEvent(wire, timestamp));
            if (serializedEventsSize() <= maxBytes) return TrackResult.QUEUED;
            events.removeLast();
            return TrackResult.TOO_LARGE;
        }
    }

    public TrackResult track(String name) {
        return track(name, null, null);
    }

    public TrackResult trackSessionStarted() { return trackSessionStarted(null, null); }
    public TrackResult trackSessionStarted(UUID sessionId, Instant occurredAt) { return track("session_started", sessionId, occurredAt); }
    public TrackResult trackSessionEnded() { return trackSessionEnded(null, null); }
    public TrackResult trackSessionEnded(UUID sessionId, Instant occurredAt) { return track("session_ended", sessionId, occurredAt); }
    public TrackResult trackTutorialStarted() { return trackTutorialStarted(null, null); }
    public TrackResult trackTutorialStarted(UUID sessionId, Instant occurredAt) { return track("tutorial_started", sessionId, occurredAt); }
    public TrackResult trackTutorialCompleted() { return trackTutorialCompleted(null, null); }
    public TrackResult trackTutorialCompleted(UUID sessionId, Instant occurredAt) { return track("tutorial_completed", sessionId, occurredAt); }
    public TrackResult trackLevelStarted() { return trackLevelStarted(null, null); }
    public TrackResult trackLevelStarted(UUID sessionId, Instant occurredAt) { return track("level_started", sessionId, occurredAt); }
    public TrackResult trackLevelCompleted() { return trackLevelCompleted(null, null); }
    public TrackResult trackLevelCompleted(UUID sessionId, Instant occurredAt) { return track("level_completed", sessionId, occurredAt); }
    public TrackResult trackRoomJoined() { return trackRoomJoined(null, null); }
    public TrackResult trackRoomJoined(UUID sessionId, Instant occurredAt) { return track("room_joined", sessionId, occurredAt); }
    public TrackResult trackRoomLeft() { return trackRoomLeft(null, null); }
    public TrackResult trackRoomLeft(UUID sessionId, Instant occurredAt) { return track("room_left", sessionId, occurredAt); }
    public TrackResult trackMatchStarted() { return trackMatchStarted(null, null); }
    public TrackResult trackMatchStarted(UUID sessionId, Instant occurredAt) { return track("match_started", sessionId, occurredAt); }
    public TrackResult trackMatchEnded() { return trackMatchEnded(null, null); }
    public TrackResult trackMatchEnded(UUID sessionId, Instant occurredAt) { return track("match_ended", sessionId, occurredAt); }

    private void removeBatchLocked(PendingBatch batch) {
        if (pending != batch) return;
        for (int i = 0; i < batch.events.size() && !events.isEmpty(); i++) {
            events.removeFirst();
        }
        pending = null;
    }

    private static boolean expired(QueuedEvent item, long now) {
        return item.timestamp < now - 86400 || item.timestamp > now + 300;
    }

    /** Attempt one batch. Ambiguous failures retain identical contents and IDs. */
    public AnalyticsFlushResult flush() {
        PendingBatch batch;
        String token;
        int flushGeneration;
        synchronized (sync) {
            if (!isEnabled()) return new AnalyticsFlushResult(FlushStatus.DISABLED);
            if (paused) return new AnalyticsFlushResult(FlushStatus.PAUSED);
            if (active) return new AnalyticsFlushResult(FlushStatus.BUSY);
            if (events.isEmpty()) return new AnalyticsFlushResult(FlushStatus.EMPTY);

            long now = clock.get().getEpochSecond();
            if (pending != null) {
                for (QueuedEvent item : pending.events) {
                    if (expired(item, now)) {
                        removeBatchLocked(pending);
                        return new AnalyticsFlushResult(FlushStatus.EXPIRED);
                    }
                }
            } else {
                boolean removed = events.removeIf(item -> expired(item, now));
                if (removed) return new AnalyticsFlushResult(FlushStatus.EXPIRED);
                if (events.isEmpty()) return new AnalyticsFlushResult(FlushStatus.EMPTY);
                UUID batchId = idFactory.get();
                if (!validUuidV4(batchId)) return new AnalyticsFlushResult(FlushStatus.UNAVAILABLE);
                List<QueuedEvent> batchEvents = new ArrayList<>(events);
                List<Map<String, Object>> wires = new ArrayList<>();
                for (QueuedEvent item : batchEvents) {
                    wires.add(item.wire);
                }
                pending = new PendingBatch(batchWire(batchId.toString(), wires), batchEvents);
            }

            batch = pending;
            token = playerToken;
            flushGeneration = generation;
            active = true;
        }

        try {
            AnalyticsReceipt response;
            try {
                response = client.send("POST", client.url(EVENTS_BATCH), batch.wire,
                    AnalyticsReceipt.class, token, false);
            } catch (IOException e) {
                return new AnalyticsFlushResult(FlushStatus.UNAVAILABLE);
            }

            synchronized (sync) {
                if (flushGeneration != generation || pending != batch) {
                    return new AnalyticsFlushResult(FlushStatus.UNAVAILABLE, response);
                }
                return handleLocked(response, batch);
            }
        } finally {
            synchronized (sync) {
                active = false;
            }
        }
    }

    private AnalyticsFlushResult handleLocked(AnalyticsReceipt response, PendingBatch batch) {
        FlushStatus status = FlushStatus.UNAVAILABLE;
        switch (response.getHttpStatus()) {
            case 202:
                if (response.isSuccess() && response.accepted >= 0 && response.duplicates >= 0
                    && (long) response.accepted + response.duplicates == batch.events.size()
                    && response.requestId != null && REQUEST_ID.matcher(response.requestId).matches()) {
                    removeBatchLocked(batch);
                    status = FlushStatus.ACCEPTED;
                }
                break;
            case 429:
                status = "player_token_cap".equals(response.code) ? FlushStatus.PLAYER_CAP
                    : "token_quota_exceeded".equals(response.code) ? FlushStatus.OWNER_QUOTA : FlushStatus.THROTTLED;
                break;
            case 401:
            case 421:
            case 403:
            case 404:
                status = response.getHttpStatus() == 401 || response.getHttpStatus() == 421
                    ? FlushStatus.REFRESH_HOME : FlushStatus.DISABLED;
                shutdown();
                break;
            case 400:
            case 413:
            case 422:
                removeBatchLocked(batch);
                status = FlushStatus.REJECTED;
                break;
            case 409:
                if ("batch_conflict".equals(response.code) || "event_conflict".equals(response.code)) {
                    removeBatchLocked(batch);
                    status = FlushStatus.REJECTED;
                }
                break;
            default:
                break;
        }
        return new AnalyticsFlushResult(status, response);
    }

    /** Pause local collection and flushing. An already active network call still settles. */
    public void pause() {
        synchronized (sync) {
            paused = true;
        }
    }

    public void resume() {
        synchronized (sync) {
            paused = false;
        }
    }

    private int resetState() {
        synchronized (sync) {
            events.clear();
            pending = null;
            playerToken = null;
            paused = false;
            return ++generation;
        }
    }

    /** Forget the identity and queued data immediately. */
    public void shutdown() {
        resetState();
    }
}
