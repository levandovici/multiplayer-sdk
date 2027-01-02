#pragma once

#include <string>
#include <map>
#include <memory>
#include <stdexcept>
#include <utility>
#include <cpr/cpr.h>
#include <nlohmann/json.hpp>
#include "ApiResponse.h"
#include "Types.h"
#include "Analytics/Analytics.h"

namespace michitai {
namespace multiplayer {

/// Logger interface for debugging and error tracking
class ILogger {
public:
    virtual ~ILogger() = default;
    virtual void log(const std::string& message) = 0;
    virtual void error(const std::string& message) = 0;
    virtual void warn(const std::string& message) = 0;
};

/// Simple console logger implementation
class ConsoleLogger : public ILogger {
public:
    void log(const std::string& message) override;
    void error(const std::string& message) override;
    void warn(const std::string& message) override;
};

/// Main HTTP client for communicating with the Michitai Multiplayer API
class Client {
public:
    struct JsonResponse : ApiResponse {
        std::string rawJson;
        void setRawJson(const std::string& text) { rawJson = text; }
        static JsonResponse fromJson(const nlohmann::json& json) {
            JsonResponse result;
            static_cast<ApiResponse&>(result) = ApiResponse::fromJson(json);
            return result;
        }
    };

    // Game home. Omit the player token only for lookup_manifest.
    JsonResponse dvs(const nlohmann::json& body, const std::string& playerToken = "") {
        return post<JsonResponse>(url("/api/module/dvs"), body, playerToken);
    }

    JsonResponse getRoomStateCheckpoint(const std::string& playerToken) {
        return get<JsonResponse>(url("core/game_room.php/state/checkpoint"), playerToken);
    }

    JsonResponse saveRoomStateCheckpoint(const std::string& playerToken, const nlohmann::json& body) {
        return post<JsonResponse>(url("core/game_room.php/state/checkpoint"), body, playerToken);
    }

    JsonResponse createMreRoom(const std::string& playerToken, const nlohmann::json& body) {
        return post<JsonResponse>(url("module/net.php/create"), body, playerToken);
    }

    JsonResponse joinMreRoom(const std::string& playerToken, const nlohmann::json& body) {
        return post<JsonResponse>(url("module/net.php/join"), body, playerToken);
    }

    JsonResponse issueMreConnectTicket(const std::string& playerToken, const nlohmann::json& body) {
        return post<JsonResponse>(url("module/net.php/ticket"), body, playerToken);
    }

    // Publisher tools only. Use central for manifests and the game home for LiveOps and growth.
    JsonResponse manageDvsManifest(const nlohmann::json& body) {
        return post<JsonResponse>(url("/api/module/dvs/manifest"), body, "", true);
    }

    JsonResponse createGrowthProgram(const nlohmann::json& body) {
        return post<JsonResponse>(url("/api/module/growth/programs"), body, "", true);
    }

    JsonResponse listGrowthPrograms(const nlohmann::json& body) {
        return post<JsonResponse>(url("/api/module/growth/programs/list"), body, "", true);
    }

    JsonResponse createLiveOpsCampaign(const nlohmann::json& body) {
        return post<JsonResponse>(url("/api/module/liveops/campaigns"), body, "", true);
    }

    JsonResponse listLiveOpsCampaigns(const nlohmann::json& body) {
        return post<JsonResponse>(url("/api/module/liveops/campaigns/list"), body, "", true);
    }

    JsonResponse compareLiveOpsCampaignOutcomes(const nlohmann::json& body) {
        return post<JsonResponse>(url("/api/module/liveops/campaigns/outcomes"), body, "", true);
    }

    JsonResponse transitionLiveOpsCampaign(const nlohmann::json& body) {
        return post<JsonResponse>(url("/api/module/liveops/campaigns/transition"), body, "", true);
    }

    JsonResponse updateLiveOpsCampaign(const nlohmann::json& body) {
        return post<JsonResponse>(url("/api/module/liveops/campaigns/update"), body, "", true);
    }

    JsonResponse createLiveOpsDraft(const nlohmann::json& body) {
        return post<JsonResponse>(url("/api/module/liveops/config/draft"), body, "", true);
    }

    JsonResponse previewLiveOpsConfig(const nlohmann::json& body) {
        return post<JsonResponse>(url("/api/module/liveops/config/preview"), body, "", true);
    }

    JsonResponse publishLiveOpsConfig(const nlohmann::json& body) {
        return post<JsonResponse>(url("/api/module/liveops/config/publish"), body, "", true);
    }

    JsonResponse listLiveOpsRevisions(const nlohmann::json& body) {
        return post<JsonResponse>(url("/api/module/liveops/config/revisions"), body, "", true);
    }

    JsonResponse rollbackLiveOpsConfig(const nlohmann::json& body) {
        return post<JsonResponse>(url("/api/module/liveops/config/rollback"), body, "", true);
    }

    JsonResponse createLiveOpsReward(const nlohmann::json& body) {
        return post<JsonResponse>(url("/api/module/liveops/rewards"), body, "", true);
    }

    JsonResponse listLiveOpsRewards(const nlohmann::json& body) {
        return post<JsonResponse>(url("/api/module/liveops/rewards/list"), body, "", true);
    }

    /// Initialize a new client
    /// @param apiToken Public API token for game identification
    /// @param apiPrivateToken Private API token for admin operations (may be
    ///        empty — omit it in shipped/game clients; admin endpoints then throw)
    /// @param baseUrl Base URL for the API (default: https://api.michitai.com/api)
    /// @param logger Optional logger for debugging and error tracking
    Client(const std::string& apiToken,
           const std::string& apiPrivateToken = "",
           const std::string& baseUrl = "https://api.michitai.com/api",
           std::shared_ptr<ILogger> logger = nullptr);
    
    /// Destructor
    ~Client() = default;
    
    // Delete copy constructor and assignment operator
    Client(const Client&) = delete;
    Client& operator=(const Client&) = delete;
    
    /// Get the API token
    const std::string& getApiToken() const { return apiToken_; }
    
    /// Get the API private token
    const std::string& getApiPrivateToken() const { return apiPrivateToken_; }
    
    /// Get the base URL
    const std::string& getBaseUrl() const { return baseUrl_; }
    
    /// Get the logger
    std::shared_ptr<ILogger> getLogger() const { return logger_; }

    /// Best-effort local token budget mirror updated from every response.
    TokenBudget& getTokenBudget() { return tokenBudget_; }
    const TokenBudget& getTokenBudget() const { return tokenBudget_; }

    /// Optional memory-only schema-one analytics queue. Disabled until explicitly initialized.
    Analytics& getAnalytics() { return analytics_; }

    /// Probe optional features advertised by the authenticated game home. Older homes may return 404.
    GameCapabilities getCapabilities() { return get<GameCapabilities>(url("core/capabilities.php")); }

    /// Enable verbose request/response body logging. Default off — response
    /// bodies can contain credentials; keep disabled in production builds.
    void setDebugLogging(bool enabled) { debugLogging_ = enabled; }
    
    /// Generate a URL for an API endpoint. Credentials are never placed in
    /// the URL — they are sent as headers by the request methods.
    /// @param endpoint The API endpoint path
    /// @param extra Additional query parameters, with or without a leading '?' or '&'
    /// @return Complete URL without credentials
    std::string url(const std::string& endpoint, const std::string& extra = "") const;

    /// Send an HTTP GET request to the API and deserialize the response
    /// @tparam T The response type, must be constructible from JSON
    /// @param url The complete URL to send the request to
    /// @param playerToken Optional player token (sent as X-Game-Player-Token)
    /// @param includePrivateToken Send the admin X-Api-Private-Token header
    /// @return Deserialized API response of type T
    template<typename T>
    T get(const std::string& url, const std::string& playerToken = "", bool includePrivateToken = false,
          const std::map<std::string, std::string>& extraHeaders = {}) {
        auto headers = authHeaders(playerToken, includePrivateToken);
        headers.emplace("Content-Type", "application/json");
        for (const auto& kv : extraHeaders) {
            headers[kv.first] = kv.second;
        }
        cpr::Response response = cpr::Get(
            cpr::Url{url},
            headers,
            cpr::Timeout{30000}
        );

        if (debugLogging_) {
            logger_->log("API URL: " + url);
            logger_->log("API Response Status: " + std::to_string(response.status_code));
            logger_->log("API Response: " + response.text);
        }
        
        if (response.status_code == 0) {
            logger_->error("HTTP Request Failed: " + response.error.message);
            T result;
            result.success = false;
            result.error = "HTTP Request Failed: " + response.error.message;
            return result;
        }
        
        try {
            nlohmann::json jsonResponse = response.text.empty() ? nlohmann::json::object() : nlohmann::json::parse(response.text);
            T result = T::fromJson(jsonResponse);
            attachRawJson(result, response.text, 0);
            result.httpStatus = response.status_code;
            tokenBudget_.updateFromHeaders(response.header);
            result.tokenBudget = tokenBudget_;
            result.etag = etagFromHeaders(response.header);
            
            if (!result.success && !response.text.empty()) {
                logger_->error("API Error: " + result.error);
            }
            
            return result;
        } catch (const nlohmann::json::exception& ex) {
            logger_->warn(debugLogging_ ? "JSON Deserialization Error. Raw: " + response.text + ". Exception: " + ex.what()
                                    : std::string("JSON Deserialization Error. Exception: ") + ex.what());
            
            T result;
            result.success = false;
            result.error = "Failed to deserialize response";
            result.httpStatus = response.status_code;
            tokenBudget_.updateFromHeaders(response.header);
            result.tokenBudget = tokenBudget_;
            result.etag = etagFromHeaders(response.header);
            return result;
        }
    }

    /// Send an HTTP POST request to the API and deserialize the response
    /// @tparam T The response type, must be constructible from JSON
    /// @param url The complete URL to send the request to
    /// @param body Request body to serialize as JSON
    /// @param playerToken Optional player token (sent as X-Game-Player-Token)
    /// @param includePrivateToken Send the admin X-Api-Private-Token header
    /// @return Deserialized API response of type T
    template<typename T>
    T post(const std::string& url, const nlohmann::json& body,
           const std::string& playerToken = "", bool includePrivateToken = false,
           const std::map<std::string, std::string>& extraHeaders = {}) {
        std::string bodyStr = body.dump();
        auto headers = authHeaders(playerToken, includePrivateToken);
        headers.emplace("Content-Type", "application/json");
        for (const auto& kv : extraHeaders) {
            headers[kv.first] = kv.second;
        }
        cpr::Response response = cpr::Post(
            cpr::Url{url},
            headers,
            cpr::Body{bodyStr},
            cpr::Timeout{30000}
        );

        if (debugLogging_) {
            logger_->log("API URL: " + url);
            logger_->log("API Response Status: " + std::to_string(response.status_code));
            logger_->log("API Response: " + response.text);
        }
        
        if (response.status_code == 0) {
            logger_->error("HTTP Request Failed: " + response.error.message);
            T result;
            result.success = false;
            result.error = "HTTP Request Failed: " + response.error.message;
            return result;
        }
        
        try {
            nlohmann::json jsonResponse = response.text.empty() ? nlohmann::json::object() : nlohmann::json::parse(response.text);
            T result = T::fromJson(jsonResponse);
            attachRawJson(result, response.text, 0);
            result.httpStatus = response.status_code;
            tokenBudget_.updateFromHeaders(response.header);
            result.tokenBudget = tokenBudget_;
            result.etag = etagFromHeaders(response.header);
            
            if (!result.success && !response.text.empty()) {
                logger_->error("API Error: " + result.error);
            }
            
            return result;
        } catch (const nlohmann::json::exception& ex) {
            logger_->warn(debugLogging_ ? "JSON Deserialization Error. Raw: " + response.text + ". Exception: " + ex.what()
                                    : std::string("JSON Deserialization Error. Exception: ") + ex.what());
            
            T result;
            result.success = false;
            result.error = "Failed to deserialize response";
            result.httpStatus = response.status_code;
            tokenBudget_.updateFromHeaders(response.header);
            result.tokenBudget = tokenBudget_;
            result.etag = etagFromHeaders(response.header);
            return result;
        }
    }

    /// Send an HTTP PUT request to the API and deserialize the response
    /// @tparam T The response type, must be constructible from JSON
    /// @param url The complete URL to send the request to
    /// @param body Request body to serialize as JSON
    /// @param playerToken Optional player token (sent as X-Game-Player-Token)
    /// @param includePrivateToken Send the admin X-Api-Private-Token header
    /// @param extraHeaders Optional endpoint-specific headers
    /// @return Deserialized API response of type T
    template<typename T>
    T put(const std::string& url, const nlohmann::json& body,
          const std::string& playerToken = "", bool includePrivateToken = false,
          const std::map<std::string, std::string>& extraHeaders = {}) {
        return putRaw<T>(url, body.dump(), playerToken, includePrivateToken, extraHeaders);
    }

    /// Send an HTTP PUT request whose exact JSON bytes must be preserved.
    /// Player saves use this because reserialization can lose large integers.
    template<typename T>
    T putRaw(const std::string& url, const std::string& bodyStr,
             const std::string& playerToken = "", bool includePrivateToken = false,
             const std::map<std::string, std::string>& extraHeaders = {}) {
        auto headers = authHeaders(playerToken, includePrivateToken);
        headers.emplace("Content-Type", "application/json");
        for (const auto& kv : extraHeaders) {
            headers[kv.first] = kv.second;
        }
        cpr::Response response = cpr::Put(
            cpr::Url{url},
            headers,
            cpr::Body{bodyStr},
            cpr::Timeout{30000}
        );

        if (debugLogging_) {
            logger_->log("API URL: " + url);
            logger_->log("API Response Status: " + std::to_string(response.status_code));
            logger_->log("API Response: " + response.text);
        }

        if (response.status_code == 0) {
            logger_->error("HTTP Request Failed: " + response.error.message);
            T result;
            result.success = false;
            result.error = "HTTP Request Failed: " + response.error.message;
            return result;
        }

        try {
            nlohmann::json jsonResponse = response.text.empty() ? nlohmann::json::object() : nlohmann::json::parse(response.text);
            T result = T::fromJson(jsonResponse);
            attachRawJson(result, response.text, 0);
            result.httpStatus = response.status_code;
            tokenBudget_.updateFromHeaders(response.header);
            result.tokenBudget = tokenBudget_;
            result.etag = etagFromHeaders(response.header);

            if (!result.success && !response.text.empty()) {
                logger_->error("API Error: " + result.error);
            }

            return result;
        } catch (const nlohmann::json::exception& ex) {
            logger_->warn(debugLogging_ ? "JSON Deserialization Error. Raw: " + response.text + ". Exception: " + ex.what()
                                    : std::string("JSON Deserialization Error. Exception: ") + ex.what());

            T result;
            result.success = false;
            result.error = "Failed to deserialize response";
            result.httpStatus = response.status_code;
            tokenBudget_.updateFromHeaders(response.header);
            result.tokenBudget = tokenBudget_;
            result.etag = etagFromHeaders(response.header);
            return result;
        }
    }

    /// Send an HTTP DELETE request to the API and deserialize the response
    /// @tparam T The response type, must be constructible from JSON
    /// @param url The complete URL to send the request to
    /// @param playerToken Optional player token (sent as X-Game-Player-Token)
    /// @param includePrivateToken Send the admin X-Api-Private-Token header
    /// @return Deserialized API response of type T
    template<typename T>
    T del(const std::string& url, const std::string& playerToken = "", bool includePrivateToken = false) {
        auto headers = authHeaders(playerToken, includePrivateToken);
        headers.emplace("Content-Type", "application/json");
        cpr::Response response = cpr::Delete(
            cpr::Url{url},
            headers,
            cpr::Timeout{30000}
        );

        if (debugLogging_) {
            logger_->log("API URL: " + url);
            logger_->log("API Response Status: " + std::to_string(response.status_code));
            logger_->log("API Response: " + response.text);
        }
        
        if (response.status_code == 0) {
            logger_->error("HTTP Request Failed: " + response.error.message);
            T result;
            result.success = false;
            result.error = "HTTP Request Failed: " + response.error.message;
            return result;
        }
        
        try {
            nlohmann::json jsonResponse = response.text.empty() ? nlohmann::json::object() : nlohmann::json::parse(response.text);
            T result = T::fromJson(jsonResponse);
            attachRawJson(result, response.text, 0);
            result.httpStatus = response.status_code;
            tokenBudget_.updateFromHeaders(response.header);
            result.tokenBudget = tokenBudget_;
            result.etag = etagFromHeaders(response.header);
            
            if (!result.success && !response.text.empty()) {
                logger_->error("API Error: " + result.error);
            }
            
            return result;
        } catch (const nlohmann::json::exception& ex) {
            logger_->warn(debugLogging_ ? "JSON Deserialization Error. Raw: " + response.text + ". Exception: " + ex.what()
                                    : std::string("JSON Deserialization Error. Exception: ") + ex.what());
            
            T result;
            result.success = false;
            result.error = "Failed to deserialize response";
            result.httpStatus = response.status_code;
            tokenBudget_.updateFromHeaders(response.header);
            result.tokenBudget = tokenBudget_;
            result.etag = etagFromHeaders(response.header);
            return result;
        }
    }

private:
    template<typename U>
    static auto attachRawJson(U& result, const std::string& raw, int) -> decltype(result.setRawJson(raw), void()) {
        result.setRawJson(raw);
    }

    template<typename U>
    static void attachRawJson(U&, const std::string&, long) {}

    std::string apiToken_;
    std::string apiPrivateToken_;
    std::string baseUrl_;
    std::shared_ptr<ILogger> logger_;
    bool debugLogging_ = false;
    TokenBudget tokenBudget_;
    Analytics analytics_;

    /// Build the auth headers for a request: API token always, player/admin
    /// tokens only when the endpoint requires them.
    cpr::Header authHeaders(const std::string& playerToken, bool includePrivateToken) const {
        cpr::Header headers;
        headers.emplace("X-Api-Token", apiToken_);
        if (!playerToken.empty()) {
            headers.emplace("X-Game-Player-Token", playerToken);
        }
        if (includePrivateToken) {
            if (apiPrivateToken_.empty()) {
                throw std::logic_error(
                    "Admin operations require apiPrivateToken — construct Client with the private key (server-side tooling only)");
            }
            headers.emplace("X-Api-Private-Token", apiPrivateToken_);
        }
        return headers;
    }
};

} // namespace multiplayer
} // namespace michitai
