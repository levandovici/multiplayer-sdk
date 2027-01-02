#pragma once

#include <chrono>
#include <cstddef>
#include <cstdint>
#include <deque>
#include <functional>
#include <mutex>
#include <optional>
#include <string>
#include <vector>
#include <nlohmann/json.hpp>
#include "../ApiResponse.h"

namespace michitai {
namespace multiplayer {

class Client;

using AnalyticsClock = std::function<std::chrono::system_clock::time_point()>;
using AnalyticsIdFactory = std::function<std::string()>;

/// Optional features explicitly advertised by the authenticated game home.
struct GameCapabilities : public ApiResponse {
    int schema = 0;
    bool analyticsPresent = false;
    int analyticsSchema = 0;
    int maxEvents = 0;
    int maxBatchBytes = 0;
    bool logicPresent = false;
    int logicSchema = 0;
    bool logicAvailable = false;
    int logicContract = 0;
    std::string logicAccessMode = "direct";

    static GameCapabilities fromJson(const nlohmann::json& j);
    bool analyticsEnabled() const;
    bool logicEnabled() const;
    int effectiveMaxEvents() const;
    int effectiveMaxBatchBytes() const;
};

/// Wire receipt for POST /api/module/analytics/batch. Invalid integer/count shapes
/// stay invalid instead of being silently coerced.
struct AnalyticsReceipt : public ApiResponse {
    long long accepted = -1;
    long long duplicates = -1;
    bool countsValid = false;
    std::string requestId;
    std::string code;
    long long retryAfter = 0;

    static AnalyticsReceipt fromJson(const nlohmann::json& j);
};

enum class TrackResult {
    Disabled,
    Paused,
    InvalidEvent,
    InvalidSession,
    InvalidTime,
    Full,
    TooLarge,
    Queued
};

enum class FlushStatus {
    Disabled,
    Paused,
    Busy,
    Empty,
    Expired,
    Accepted,
    PlayerCap,
    OwnerQuota,
    Throttled,
    Rejected,
    Unavailable,
    RefreshHome
};

/// Status of one deliberate flush attempt. retryAfter is in seconds.
struct AnalyticsFlushResult {
    FlushStatus status = FlushStatus::Unavailable;
    long httpStatus = 0;
    std::string code;
    std::string requestId;
    long long retryAfter = 0;
    long long accepted = 0;
    long long duplicates = 0;

    AnalyticsFlushResult() = default;
    explicit AnalyticsFlushResult(FlushStatus status) : status(status) {}
    AnalyticsFlushResult(FlushStatus status, const AnalyticsReceipt& receipt);
};

/**
 * Explicit memory-only schema-1 analytics queue for one signed-in player.
 * There is no disk persistence, background worker or automatic retry. After an
 * ambiguous flush failure the exact batch and event identifiers are retained so
 * the game can deliberately replay the same payload.
 */
class Analytics {
public:
    static constexpr int ANALYTICS_BATCH_MAX_BYTES = 65536;
    static constexpr int ANALYTICS_BATCH_MAX_EVENTS = 25;
    using TimePoint = std::chrono::system_clock::time_point;
    using OptionalTime = std::optional<TimePoint>;

    static const std::vector<std::string>& clientEvents();
    static std::string randomUuidV4();
    static bool validUuidV4(const std::string& value);

    explicit Analytics(Client& client);
    Analytics(Client& client, AnalyticsIdFactory idFactory, AnalyticsClock clock);
    Analytics(const Analytics&) = delete;
    Analytics& operator=(const Analytics&) = delete;

    bool isEnabled();
    std::size_t count();

    /// Probe optional home features. A missing older route is simply unsuccessful.
    GameCapabilities probeCapabilities();

    /// Enable collection only after explicit permission and a schema-1 capability.
    bool initialize(const std::string& playerToken, bool permission);

    /// Queue one allowlisted gameplay event with fixed schema-1 desktop properties.
    TrackResult track(const std::string& name,
                      const std::optional<std::string>& sessionId = std::nullopt,
                      const OptionalTime& occurredAt = std::nullopt);

    TrackResult trackSessionStarted() { return trackSessionStarted(std::nullopt, std::nullopt); }
    TrackResult trackSessionStarted(const std::optional<std::string>& sessionId, const OptionalTime& occurredAt = std::nullopt) { return track("session_started", sessionId, occurredAt); }
    TrackResult trackSessionEnded() { return trackSessionEnded(std::nullopt, std::nullopt); }
    TrackResult trackSessionEnded(const std::optional<std::string>& sessionId, const OptionalTime& occurredAt = std::nullopt) { return track("session_ended", sessionId, occurredAt); }
    TrackResult trackTutorialStarted() { return trackTutorialStarted(std::nullopt, std::nullopt); }
    TrackResult trackTutorialStarted(const std::optional<std::string>& sessionId, const OptionalTime& occurredAt = std::nullopt) { return track("tutorial_started", sessionId, occurredAt); }
    TrackResult trackTutorialCompleted() { return trackTutorialCompleted(std::nullopt, std::nullopt); }
    TrackResult trackTutorialCompleted(const std::optional<std::string>& sessionId, const OptionalTime& occurredAt = std::nullopt) { return track("tutorial_completed", sessionId, occurredAt); }
    TrackResult trackLevelStarted() { return trackLevelStarted(std::nullopt, std::nullopt); }
    TrackResult trackLevelStarted(const std::optional<std::string>& sessionId, const OptionalTime& occurredAt = std::nullopt) { return track("level_started", sessionId, occurredAt); }
    TrackResult trackLevelCompleted() { return trackLevelCompleted(std::nullopt, std::nullopt); }
    TrackResult trackLevelCompleted(const std::optional<std::string>& sessionId, const OptionalTime& occurredAt = std::nullopt) { return track("level_completed", sessionId, occurredAt); }
    TrackResult trackRoomJoined() { return trackRoomJoined(std::nullopt, std::nullopt); }
    TrackResult trackRoomJoined(const std::optional<std::string>& sessionId, const OptionalTime& occurredAt = std::nullopt) { return track("room_joined", sessionId, occurredAt); }
    TrackResult trackRoomLeft() { return trackRoomLeft(std::nullopt, std::nullopt); }
    TrackResult trackRoomLeft(const std::optional<std::string>& sessionId, const OptionalTime& occurredAt = std::nullopt) { return track("room_left", sessionId, occurredAt); }
    TrackResult trackMatchStarted() { return trackMatchStarted(std::nullopt, std::nullopt); }
    TrackResult trackMatchStarted(const std::optional<std::string>& sessionId, const OptionalTime& occurredAt = std::nullopt) { return track("match_started", sessionId, occurredAt); }
    TrackResult trackMatchEnded() { return trackMatchEnded(std::nullopt, std::nullopt); }
    TrackResult trackMatchEnded(const std::optional<std::string>& sessionId, const OptionalTime& occurredAt = std::nullopt) { return track("match_ended", sessionId, occurredAt); }

    /// Attempt one batch. Ambiguous failures retain identical contents and IDs.
    AnalyticsFlushResult flush();

    /// Pause local collection and flushing. An already active network call still settles.
    void pause();
    void resume();

    /// Forget the identity and queued data immediately.
    void shutdown();

private:
    struct QueuedEvent {
        nlohmann::json wire;
        long long timestamp = 0;
    };
    struct PendingBatch {
        nlohmann::json wire;
        std::vector<QueuedEvent> events;
    };

    Client& client_;
    AnalyticsIdFactory idFactory_;
    AnalyticsClock clock_;
    std::mutex mutex_;
    std::deque<QueuedEvent> events_;
    std::optional<PendingBatch> pending_;
    std::string playerToken_;
    int capacity_ = 0;
    int maxBytes_ = 0;
    bool paused_ = false;
    bool active_ = false;
    std::uint64_t generation_ = 0;

    std::uint64_t resetLocked();
    std::uint64_t resetState();
    void removeBatchLocked(const PendingBatch* batch);
    AnalyticsFlushResult handleLocked(const AnalyticsReceipt& receipt, const PendingBatch* batch);
    static bool expired(const QueuedEvent& item, long long now);
    static long long epochSeconds(TimePoint value);
    static std::string formatUtcSeconds(long long timestamp);
    std::size_t serializedEventsSizeLocked() const;
};

} // namespace multiplayer
} // namespace michitai
