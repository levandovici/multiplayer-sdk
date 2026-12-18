#pragma once

#include <string>
#include <optional>
#include <algorithm>
#include <cctype>
#include "Types.h"

namespace michitai {
namespace multiplayer {


/// Best-effort local mirror of token-budget response headers. The server
/// remains authoritative; use this for live UI/telemetry only.
struct TokenBudget {
    std::optional<long long> remaining;
    std::optional<long long> reset;
    std::optional<long long> playerDailyRemaining;
    std::optional<long long> playerMonthlyRemaining;
    std::optional<long long> playerReset;

    template<typename Headers>
    void updateFromHeaders(const Headers& headers) {
        for (const auto& kv : headers) {
            std::string name = kv.first;
            std::transform(name.begin(), name.end(), name.begin(), [](unsigned char c) {
                return static_cast<char>(std::tolower(c));
            });
            try {
                long long value = std::stoll(kv.second);
                if (name == "x-token-remaining") remaining = value;
                else if (name == "x-token-reset") reset = value;
                else if (name == "x-player-token-daily-remaining") playerDailyRemaining = value;
                else if (name == "x-player-token-monthly-remaining") playerMonthlyRemaining = value;
                else if (name == "x-player-token-reset") playerReset = value;
            } catch (const std::exception&) {
                // Ignore malformed budget headers; the server response body is authoritative.
            }
        }
    }

    /// Optimistically records local cost; the next server response overwrites it.
    void record(long long cost = 1) {
        long long amount = cost < 0 ? 0 : cost;
        auto decrement = [amount](std::optional<long long>& value) {
            if (value) value = (std::max)(0LL, *value - amount);
        };
        decrement(remaining);
        decrement(playerDailyRemaining);
        decrement(playerMonthlyRemaining);
    }
};


template<typename Headers>
inline std::optional<std::string> etagFromHeaders(const Headers& headers) {
    for (const auto& kv : headers) {
        std::string name = kv.first;
        std::transform(name.begin(), name.end(), name.begin(), [](unsigned char c) {
            return static_cast<char>(std::tolower(c));
        });
        if (name == "etag") return kv.second;
    }
    return std::nullopt;
}

/// Base class for all API responses
struct ApiResponse {
    /// Indicates whether the API request was successful
    bool success = false;
    
    /// Error message if the request failed, empty otherwise
    std::string error;

    /// HTTP status evidence for the response, populated by the SDK transport
    /// rather than the response body. Zero when no HTTP exchange completed.
    long httpStatus = 0;

    /// Transport-populated strong validator when an endpoint supplies ETag.
    std::optional<std::string> etag;

    /// Transport-populated local mirror of X-Token-* response headers.
    TokenBudget tokenBudget;
    
    /// Default constructor
    ApiResponse() = default;
    
    /// Construct with success status
    ApiResponse(bool success) : success(success) {}
    
    /// Construct with success and error
    ApiResponse(bool success, const std::string& error) 
        : success(success), error(error) {}
    
    /// Parse from JSON
    static ApiResponse fromJson(const nlohmann::json& j) {
        ApiResponse response;
        if (j.contains("success")) {
            response.success = j["success"].get<bool>();
        }
        if (j.contains("error")) {
            response.error = j["error"].get<std::string>();
        }
        return response;
    }
};

/// Simple success response
struct SuccessResponse : public ApiResponse {
    /// Default constructor
    SuccessResponse() = default;
    
    /// Parse from JSON
    static SuccessResponse fromJson(const nlohmann::json& j) {
        SuccessResponse response;
        response.success = j.value("success", false);
        response.error = j.value("error", "");
        return response;
    }
};

} // namespace multiplayer
} // namespace michitai
