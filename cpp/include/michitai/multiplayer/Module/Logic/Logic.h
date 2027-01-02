#pragma once

#include <map>
#include <optional>
#include <string>
#include <nlohmann/json.hpp>
#include "../../ApiResponse.h"
#include "../../Client.h"
#include "../../OperationIds.h"

namespace michitai {
namespace multiplayer {
namespace logic {

/// Response envelope for POST /logic/{query,command,status}.
struct LogicResponse : ApiResponse {
    std::string code;
    std::string name;
    std::string operationId;
    std::string status;
    int contract = 0;
    int generation = 0;
    std::string releaseId;
    bool replayed = false;
    bool charged = false;
    int chargeUnits = 0;
    std::string chargePeriod;
    int retryAfter = 0;
    nlohmann::json raw;

    bool isStaleContract() const { return httpStatus == 409 && (code == "stale_contract" || error == "stale_contract"); }
    bool isVersionConflict() const { return httpStatus == 409 && (code == "version_conflict" || error == "version_conflict"); }
    bool isDirectAccessDisabled() const { return httpStatus == 403 && (code == "direct_access_disabled" || error == "direct_access_disabled"); }
    bool isWrongHome() const { return httpStatus == 421 || code == "wrong_home" || error == "wrong_home"; }
    bool shouldBackoff() const { return httpStatus == 429 || httpStatus == 503; }

    static LogicResponse fromJson(const nlohmann::json& j) {
        LogicResponse r;
        static_cast<ApiResponse&>(r) = ApiResponse::fromJson(j);
        r.raw = j;
        if (j.contains("code") && j["code"].is_string()) r.code = j["code"].get<std::string>();
        if (j.contains("name") && j["name"].is_string()) r.name = j["name"].get<std::string>();
        if (j.contains("operation_id") && j["operation_id"].is_string()) r.operationId = j["operation_id"].get<std::string>();
        if (j.contains("status") && j["status"].is_string()) r.status = j["status"].get<std::string>();
        if (j.contains("contract") && j["contract"].is_number_integer()) r.contract = j["contract"].get<int>();
        if (j.contains("generation") && j["generation"].is_number_integer()) r.generation = j["generation"].get<int>();
        if (j.contains("release_id") && j["release_id"].is_string()) r.releaseId = j["release_id"].get<std::string>();
        if (j.contains("replayed") && j["replayed"].is_boolean()) r.replayed = j["replayed"].get<bool>();
        if (j.contains("charged") && j["charged"].is_boolean()) r.charged = j["charged"].get<bool>();
        if (j.contains("charge_units") && j["charge_units"].is_number_integer()) r.chargeUnits = j["charge_units"].get<int>();
        if (j.contains("charge_period") && j["charge_period"].is_string()) r.chargePeriod = j["charge_period"].get<std::string>();
        if (j.contains("retry_after") && j["retry_after"].is_number_integer()) r.retryAfter = j["retry_after"].get<int>();
        return r;
    }
};

/// Minimal participant-scoped status returned by POST /api/module/dvs action=platform_status.
struct PlatformDvsStatusResponse : ApiResponse {
    std::string code;
    std::string matchId;
    std::string status;
    std::string reason;
    std::optional<long long> decidedMs;
    std::string dispatchState;
    std::string effectState;
    int protectedWrites = 0;

    static PlatformDvsStatusResponse fromJson(const nlohmann::json& j) {
        PlatformDvsStatusResponse r;
        static_cast<ApiResponse&>(r) = ApiResponse::fromJson(j);
        if (j.contains("code") && j["code"].is_string()) r.code = j["code"].get<std::string>();
        if (j.contains("match_id") && j["match_id"].is_string()) r.matchId = j["match_id"].get<std::string>();
        if (j.contains("status") && j["status"].is_string()) r.status = j["status"].get<std::string>();
        if (j.contains("reason") && j["reason"].is_string()) r.reason = j["reason"].get<std::string>();
        if (j.contains("decided_ms") && j["decided_ms"].is_number_integer()) r.decidedMs = j["decided_ms"].get<long long>();
        if (j.contains("dispatch_state") && j["dispatch_state"].is_string()) r.dispatchState = j["dispatch_state"].get<std::string>();
        if (j.contains("effect_state") && j["effect_state"].is_string()) r.effectState = j["effect_state"].get<std::string>();
        if (j.contains("protected_writes") && j["protected_writes"].is_number_integer()) r.protectedWrites = j["protected_writes"].get<int>();
        return r;
    }
};

/// Backend Logic gameplay helper (API 5.08 / 5.11).
/// Never transmits X-Api-Private-Token or runner credentials.
class Logic {
public:
    explicit Logic(Client& client) : client_(client) {}

    GameCapabilities capabilities() {
        return client_.getCapabilities();
    }

    LogicResponse query(const std::string& playerToken,
                        const std::string& name,
                        int contract,
                        const nlohmann::json& input = nlohmann::json::object()) {
        nlohmann::json body{{"name", name}, {"contract", contract}, {"input", input}};
        return client_.post<LogicResponse>(client_.url("/api/module/logic/query"), body, playerToken, false);
    }

    LogicResponse command(const std::string& playerToken,
                          const std::string& name,
                          int contract,
                          const std::optional<std::string>& operationId = std::nullopt,
                          const std::optional<std::map<std::string, int>>& expected = std::nullopt,
                          const nlohmann::json& input = nlohmann::json::object()) {
        nlohmann::json body{
            {"name", name},
            {"contract", contract},
            {"operation_id", OperationIds::resolve(operationId)},
            {"input", input},
        };
        if (expected.has_value()) {
            body["expected"] = *expected;
        }
        return client_.post<LogicResponse>(client_.url("/api/module/logic/command"), body, playerToken, false);
    }

    LogicResponse status(const std::string& playerToken, const std::string& operationId) {
        nlohmann::json body{{"operation_id", operationId}};
        return client_.post<LogicResponse>(client_.url("/api/module/logic/status"), body, playerToken, false);
    }

    PlatformDvsStatusResponse platformDvsStatus(const std::string& playerToken,
                                                const std::string& matchId,
                                                const std::string& environment = "production") {
        nlohmann::json body{
            {"action", "platform_status"},
            {"match_id", matchId},
            {"environment", environment.empty() ? "production" : environment},
        };
        return client_.post<PlatformDvsStatusResponse>(client_.url("/api/module/dvs"), body, playerToken, false);
    }

private:
    Client& client_;
};

} // namespace logic
} // namespace multiplayer
} // namespace michitai
