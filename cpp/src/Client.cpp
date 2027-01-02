#include "michitai/multiplayer/Client.h"
#include "michitai/multiplayer/GameCapabilities.h"
#include <algorithm>
#include <iostream>

namespace michitai {
namespace multiplayer {

// ====================== CONSOLE LOGGER ======================

void ConsoleLogger::log(const std::string& message) {
    std::cout << "[LOG] " << message << std::endl;
}

void ConsoleLogger::error(const std::string& message) {
    std::cerr << "[ERROR] " << message << std::endl;
}

void ConsoleLogger::warn(const std::string& message) {
    std::cout << "[WARN] " << message << std::endl;
}

// ====================== CLIENT ======================

Client::Client(const std::string& apiToken,
               const std::string& apiPrivateToken,
               const std::string& baseUrl,
               std::shared_ptr<ILogger> logger)
    : apiToken_(apiToken)
    , apiPrivateToken_(apiPrivateToken)
    , baseUrl_(baseUrl)
    , logger_(logger ? logger : std::make_shared<ConsoleLogger>())
{
    // Ensure baseUrl doesn't end with a slash
    if (!baseUrl_.empty() && baseUrl_.back() == '/') {
        baseUrl_.pop_back();
    }
}

std::string Client::url(const std::string& endpoint, const std::string& extra) const {
    // Credentials are never placed in the URL — they are sent as headers
    // by the request methods. extra may start with '?' or '&'.
    std::string normalized = extra;
    if (!normalized.empty() && (normalized.front() == '?' || normalized.front() == '&')) {
        normalized.erase(0, 1);
    }
    std::string result;
    if (!endpoint.empty() && endpoint.front() == '/') {
        std::string root = baseUrl_;
        if (root.size() >= 4 && root.compare(root.size() - 4, 4, "/api") == 0) {
            root.erase(root.size() - 4);
        }
        result = root + endpoint;
    } else {
        result = baseUrl_ + "/" + endpoint;
    }
    if (!normalized.empty()) {
        result += "?" + normalized;
    }
    return result;
}


// ====================== GAME CAPABILITIES ======================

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
    return analyticsEnabled() ? (std::min)(25, maxEvents) : 0;
}

int GameCapabilities::effectiveMaxBatchBytes() const {
    return analyticsEnabled() ? (std::min)(65536, maxBatchBytes) : 0;
}

} // namespace multiplayer
} // namespace michitai
