#include "michitai/multiplayer/Analytics/Analytics.h"
#include "michitai/multiplayer/Client.h"

#include <algorithm>
#include <array>
#include <ctime>
#include <iomanip>
#include <random>
#include <regex>
#include <sstream>

namespace michitai {
namespace multiplayer {

namespace {
const char* EVENTS_BATCH = "/api/module/analytics/batch";
const char* DUMMY_BATCH_ID = "00000000-0000-4000-8000-000000000000";
const std::regex UUID_V4_PATTERN(
    "[0-9a-f]{8}-[0-9a-f]{4}-4[0-9a-f]{3}-[89ab][0-9a-f]{3}-[0-9a-f]{12}");
const std::regex REQUEST_ID_PATTERN("[0-9a-f]{32}");

nlohmann::json batchWire(const std::string& batchId, const std::vector<nlohmann::json>& events) {
    return {
        {"schema", 1},
        {"batch_id", batchId},
        {"events", events}
    };
}

std::string whitespaceTrimmed(const std::string& value) {
    const auto first = value.find_first_not_of(" \t\r\n");
    if (first == std::string::npos) return "";
    const auto last = value.find_last_not_of(" \t\r\n");
    return value.substr(first, last - first + 1);
}
} // namespace

GameCapabilities GameCapabilities::fromJson(const nlohmann::json& j) {
    GameCapabilities response;
    response.success = j.value("success", false);
    response.error = j.value("error", "");
    response.schema = j.value("schema", 0);
    if (j.contains("features") && j["features"].is_object()) {
        const auto& features = j["features"];
        if (features.contains("analytics_batch") && features["analytics_batch"].is_object()) {
            const auto& analytics = features["analytics_batch"];
            response.analyticsPresent = true;
            response.analyticsSchema = analytics.value("schema", 0);
            if (analytics.contains("limits") && analytics["limits"].is_object()) {
                const auto& limits = analytics["limits"];
                response.maxEvents = limits.value("max_events", 0);
                response.maxBatchBytes = limits.value("max_batch_bytes", 0);
            }
        }
        if (features.contains("logic") && features["logic"].is_object()) {
            const auto& logic = features["logic"];
            response.logicPresent = true;
            response.logicSchema = logic.value("schema", 0);
            response.logicAvailable = logic.value("available", false);
            response.logicContract = logic.value("contract", 0);
            if (logic.contains("access_mode") && logic["access_mode"].is_string()) {
                response.logicAccessMode = logic["access_mode"].get<std::string>();
            }
        }
    }
    return response;
}

bool GameCapabilities::logicEnabled() const {
    return success && httpStatus == 200 && schema == 1 && logicPresent && logicSchema == 1
        && logicAvailable && logicContract > 0;
}

bool GameCapabilities::analyticsEnabled() const {
    return success && httpStatus == 200 && schema == 1 && analyticsPresent && analyticsSchema == 1
        && maxEvents > 0 && maxBatchBytes > 0;
}

int GameCapabilities::effectiveMaxEvents() const {
    return analyticsEnabled() ? (std::min)(Analytics::ANALYTICS_BATCH_MAX_EVENTS, maxEvents) : 0;
}

int GameCapabilities::effectiveMaxBatchBytes() const {
    return analyticsEnabled() ? (std::min)(Analytics::ANALYTICS_BATCH_MAX_BYTES, maxBatchBytes) : 0;
}

AnalyticsReceipt AnalyticsReceipt::fromJson(const nlohmann::json& j) {
    AnalyticsReceipt response;
    response.success = j.value("success", false);
    response.error = j.value("error", "");
    if (j.contains("accepted") && j.contains("duplicates")
        && j["accepted"].is_number_integer() && j["duplicates"].is_number_integer()) {
        response.accepted = j["accepted"].get<long long>();
        response.duplicates = j["duplicates"].get<long long>();
        response.countsValid = true;
    }
    response.requestId = j.value("request_id", "");
    response.code = j.value("code", "");
    if (j.contains("retry_after") && j["retry_after"].is_number_integer()) {
        response.retryAfter = j["retry_after"].get<long long>();
    }
    return response;
}

AnalyticsFlushResult::AnalyticsFlushResult(FlushStatus status, const AnalyticsReceipt& receipt)
    : status(status)
    , httpStatus(receipt.httpStatus)
    , code(receipt.code)
    , requestId(receipt.requestId)
    , retryAfter((std::max)(0LL, receipt.retryAfter))
{
    if (status == FlushStatus::Accepted) {
        accepted = receipt.accepted;
        duplicates = receipt.duplicates;
    }
}

const std::vector<std::string>& Analytics::clientEvents() {
    static const std::vector<std::string> events = {
        "session_started", "session_ended", "tutorial_started", "tutorial_completed",
        "level_started", "level_completed", "room_joined", "room_left",
        "match_started", "match_ended"
    };
    return events;
}

std::string Analytics::randomUuidV4() {
    try {
        std::random_device random;
        std::array<unsigned char, 16> bytes{};
        for (std::size_t offset = 0; offset < bytes.size(); offset += 4) {
            const auto value = random();
            for (std::size_t index = 0; index < 4; ++index) {
                bytes[offset + index] = static_cast<unsigned char>((value >> (index * 8)) & 0xff);
            }
        }
        bytes[6] = static_cast<unsigned char>((bytes[6] & 0x0f) | 0x40);
        bytes[8] = static_cast<unsigned char>((bytes[8] & 0x3f) | 0x80);
        std::ostringstream out;
        out << std::hex << std::setfill('0') << std::nouppercase;
        for (std::size_t index = 0; index < bytes.size(); ++index) {
            if (index == 4 || index == 6 || index == 8 || index == 10) out << '-';
            out << std::setw(2) << static_cast<int>(bytes[index]);
        }
        return out.str();
    } catch (const std::exception&) {
        return "";
    }
}

bool Analytics::validUuidV4(const std::string& value) {
    return std::regex_match(value, UUID_V4_PATTERN);
}

Analytics::Analytics(Client& client)
    : Analytics(client, &Analytics::randomUuidV4, []() { return std::chrono::system_clock::now(); })
{
}

Analytics::Analytics(Client& client, AnalyticsIdFactory idFactory, AnalyticsClock clock)
    : client_(client)
    , idFactory_(std::move(idFactory))
    , clock_(std::move(clock))
{
}

bool Analytics::isEnabled() {
    std::lock_guard<std::mutex> lock(mutex_);
    return !playerToken_.empty();
}

std::size_t Analytics::count() {
    std::lock_guard<std::mutex> lock(mutex_);
    return events_.size();
}

GameCapabilities Analytics::probeCapabilities() {
    return client_.getCapabilities();
}

bool Analytics::initialize(const std::string& playerToken, bool permission) {
    const std::uint64_t resetGeneration = resetState();
    if (!permission || whitespaceTrimmed(playerToken).empty()) return false;
    GameCapabilities capabilities;
    try {
        capabilities = probeCapabilities();
    } catch (const std::exception&) {
        return false;
    }
    if (!capabilities.analyticsEnabled()) return false;
    std::lock_guard<std::mutex> lock(mutex_);
    if (resetGeneration != generation_) return false;
    capacity_ = capabilities.effectiveMaxEvents();
    maxBytes_ = capabilities.effectiveMaxBatchBytes();
    playerToken_ = playerToken;
    return true;
}

std::size_t Analytics::serializedEventsSizeLocked() const {
    std::vector<nlohmann::json> wires;
    wires.reserve(events_.size());
    for (const auto& item : events_) wires.push_back(item.wire);
    return batchWire(DUMMY_BATCH_ID, wires).dump().size();
}

TrackResult Analytics::track(const std::string& name,
                             const std::optional<std::string>& sessionId,
                             const OptionalTime& occurredAt) {
    std::lock_guard<std::mutex> lock(mutex_);
    if (playerToken_.empty()) return TrackResult::Disabled;
    if (paused_) return TrackResult::Paused;
    if (static_cast<int>(events_.size()) >= capacity_) return TrackResult::Full;
    const auto& allowlist = clientEvents();
    if (std::find(allowlist.begin(), allowlist.end(), name) == allowlist.end()) return TrackResult::InvalidEvent;

    const std::string session = sessionId.has_value() ? *sessionId : idFactory_();
    if (!validUuidV4(session)) return TrackResult::InvalidSession;
    const std::string eventId = idFactory_();
    if (!validUuidV4(eventId)) return TrackResult::InvalidEvent;

    const TimePoint moment = occurredAt.has_value() ? *occurredAt : clock_();
    const long long timestamp = epochSeconds(moment);
    const std::string occurred = formatUtcSeconds(timestamp);
    if (occurred.empty()) return TrackResult::InvalidTime;
    nlohmann::json wire = {
        {"event_id", eventId},
        {"session_id", session},
        {"name", name},
        {"occurred_at", occurred},
        {"properties", {{"platform", "desktop"}}}
    };
    events_.push_back({wire, timestamp});
    if (serializedEventsSizeLocked() <= static_cast<std::size_t>(maxBytes_)) return TrackResult::Queued;
    events_.pop_back();
    return TrackResult::TooLarge;
}

long long Analytics::epochSeconds(TimePoint value) {
    return std::chrono::duration_cast<std::chrono::seconds>(value.time_since_epoch()).count();
}

std::string Analytics::formatUtcSeconds(long long timestamp) {
    const std::time_t value = static_cast<std::time_t>(timestamp);
    std::tm utc{};
#ifdef _WIN32
    if (gmtime_s(&utc, &value) != 0) return "";
#else
    if (gmtime_r(&value, &utc) == nullptr) return "";
#endif
    char output[32]{};
    if (std::strftime(output, sizeof(output), "%Y-%m-%dT%H:%M:%SZ", &utc) == 0) return "";
    return output;
}

bool Analytics::expired(const QueuedEvent& item, long long now) {
    return item.timestamp < now - 86400 || item.timestamp > now + 300;
}

void Analytics::removeBatchLocked(const PendingBatch* batch) {
    if (!pending_.has_value() || &*pending_ != batch) return;
    const std::size_t amount = (std::min)(batch->events.size(), events_.size());
    events_.erase(events_.begin(), events_.begin() + static_cast<std::ptrdiff_t>(amount));
    pending_.reset();
}

AnalyticsFlushResult Analytics::flush() {
    const PendingBatch* batch = nullptr;
    nlohmann::json body;
    std::string token;
    std::uint64_t flushGeneration = 0;
    {
        std::lock_guard<std::mutex> lock(mutex_);
        if (playerToken_.empty()) return AnalyticsFlushResult(FlushStatus::Disabled);
        if (paused_) return AnalyticsFlushResult(FlushStatus::Paused);
        if (active_) return AnalyticsFlushResult(FlushStatus::Busy);
        if (events_.empty()) return AnalyticsFlushResult(FlushStatus::Empty);

        const long long now = epochSeconds(clock_());
        if (pending_.has_value()) {
            for (const auto& item : pending_->events) {
                if (expired(item, now)) {
                    removeBatchLocked(&*pending_);
                    return AnalyticsFlushResult(FlushStatus::Expired);
                }
            }
        } else {
            const std::size_t before = events_.size();
            events_.erase(std::remove_if(events_.begin(), events_.end(), [now](const QueuedEvent& item) {
                return expired(item, now);
            }), events_.end());
            if (events_.size() != before) return AnalyticsFlushResult(FlushStatus::Expired);
            if (events_.empty()) return AnalyticsFlushResult(FlushStatus::Empty);
            const std::string batchId = idFactory_();
            if (!validUuidV4(batchId)) return AnalyticsFlushResult(FlushStatus::Unavailable);
            PendingBatch created;
            for (const auto& item : events_) created.events.push_back(item);
            std::vector<nlohmann::json> wires;
            wires.reserve(created.events.size());
            for (const auto& item : created.events) wires.push_back(item.wire);
            created.wire = batchWire(batchId, wires);
            pending_ = std::move(created);
        }

        batch = &*pending_;
        body = pending_->wire;
        token = playerToken_;
        flushGeneration = generation_;
        active_ = true;
    }

    AnalyticsReceipt response;
    try {
        response = client_.post<AnalyticsReceipt>(client_.url(EVENTS_BATCH), body, token, false);
    } catch (const std::exception&) {
        {
            std::lock_guard<std::mutex> lock(mutex_);
            active_ = false;
        }
        return AnalyticsFlushResult(FlushStatus::Unavailable);
    }

    AnalyticsFlushResult result;
    {
        std::lock_guard<std::mutex> lock(mutex_);
        if (flushGeneration != generation_ || !pending_.has_value() || &*pending_ != batch) {
            result = AnalyticsFlushResult(FlushStatus::Unavailable, response);
        } else {
            result = handleLocked(response, batch);
        }
        active_ = false;
    }
    return result;
}

AnalyticsFlushResult Analytics::handleLocked(const AnalyticsReceipt& response, const PendingBatch* batch) {
    FlushStatus status = FlushStatus::Unavailable;
    switch (response.httpStatus) {
        case 202: {
            const long long eventCount = static_cast<long long>(batch->events.size());
            if (response.success && response.countsValid && response.accepted >= 0 && response.duplicates >= 0
                && response.accepted <= eventCount && response.duplicates <= eventCount
                && response.accepted + response.duplicates == eventCount
                && std::regex_match(response.requestId, REQUEST_ID_PATTERN)) {
                removeBatchLocked(batch);
                status = FlushStatus::Accepted;
            }
            break;
        }
        case 429:
            status = response.code == "player_token_cap" ? FlushStatus::PlayerCap
                : response.code == "token_quota_exceeded" ? FlushStatus::OwnerQuota : FlushStatus::Throttled;
            break;
        case 401:
        case 421:
        case 403:
        case 404:
            status = response.httpStatus == 401 || response.httpStatus == 421
                ? FlushStatus::RefreshHome : FlushStatus::Disabled;
            resetLocked();
            break;
        case 400:
        case 413:
        case 422:
            removeBatchLocked(batch);
            status = FlushStatus::Rejected;
            break;
        case 409:
            if (response.code == "batch_conflict" || response.code == "event_conflict") {
                removeBatchLocked(batch);
                status = FlushStatus::Rejected;
            }
            break;
        default:
            break;
    }
    return AnalyticsFlushResult(status, response);
}

void Analytics::pause() {
    std::lock_guard<std::mutex> lock(mutex_);
    paused_ = true;
}

void Analytics::resume() {
    std::lock_guard<std::mutex> lock(mutex_);
    paused_ = false;
}

std::uint64_t Analytics::resetLocked() {
    events_.clear();
    pending_.reset();
    playerToken_.clear();
    paused_ = false;
    return ++generation_;
}

std::uint64_t Analytics::resetState() {
    std::lock_guard<std::mutex> lock(mutex_);
    return resetLocked();
}

void Analytics::shutdown() {
    resetState();
}

} // namespace multiplayer
} // namespace michitai
