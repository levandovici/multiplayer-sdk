#pragma once

#include "../../Client.h"
#include "../../ApiResponse.h"
#include <string>
#include <vector>
#include <optional>
#include <chrono>
#include <algorithm>
#include <cctype>
#include <cstdint>
#include <stdexcept>

namespace michitai {
namespace multiplayer {
namespace regions {

// ====================== ENDPOINTS ======================

namespace Endpoints {
    constexpr const char* Discover = "core/discover.php";
    constexpr const char* Route = "core/route.php";
}

namespace detail {
    inline std::string trimCapability(const std::string& value) {
        const auto first = std::find_if_not(value.begin(), value.end(), [](unsigned char ch) {
            return std::isspace(ch) != 0;
        });
        const auto last = std::find_if_not(value.rbegin(), value.rend(), [](unsigned char ch) {
            return std::isspace(ch) != 0;
        }).base();
        if (first >= last) {
            return "";
        }
        return std::string(first, last);
    }

    inline std::string normalizeCapabilityName(const std::string& value) {
        std::string normalized = trimCapability(value);
        std::transform(normalized.begin(), normalized.end(), normalized.begin(), [](unsigned char ch) {
            return static_cast<char>(std::tolower(ch));
        });
        return normalized;
    }

    inline bool validCapabilityName(const std::string& value) {
        return !value.empty() && value.length() <= 40 && std::all_of(value.begin(), value.end(), [](unsigned char ch) {
            return (ch >= 'a' && ch <= 'z') || (ch >= '0' && ch <= '9') || ch == '_';
        });
    }

    inline const std::vector<std::string>& defaultCapabilities() {
        static const std::vector<std::string> capabilities{"discovery_v2", "route_refresh"};
        return capabilities;
    }

    /// Bounded declarative capability normalization: scans at most the first
    /// 16 input entries, then trims, lowercases, validates and dedupes.
    inline std::vector<std::string> normalizeCapabilities(const std::vector<std::string>& capabilities) {
        std::vector<std::string> normalized;
        std::size_t examined = 0;
        for (const auto& raw : capabilities) {
            if (examined++ >= 16) {
                break;
            }
            std::string name = normalizeCapabilityName(raw);
            if (!validCapabilityName(name) ||
                std::find(normalized.begin(), normalized.end(), name) != normalized.end()) {
                continue;
            }
            normalized.push_back(name);
        }
        return normalized;
    }
}

// ====================== RESPONSE TYPES ======================

/// Realtime (WS/UDP) endpoint advertised by a service node
struct RealtimeEndpoint {
    std::string host;
    int port = 443;
    std::string protocol = "wss";
    std::optional<int> udp_port;

    static RealtimeEndpoint fromJson(const nlohmann::json& j) {
        RealtimeEndpoint rt;
        rt.host = j.value("host", "");
        rt.port = j.value("port", 443);
        rt.protocol = j.value("protocol", "wss");
        if (j.contains("udp_port") && !j["udp_port"].is_null()) {
            rt.udp_port = j["udp_port"].get<int>();
        }
        return rt;
    }
};

/// One enabled API region from the discovery directory
struct ServiceNode {
    std::string region;
    std::string label;
    std::string api_url;
    std::optional<RealtimeEndpoint> realtime;

    static ServiceNode fromJson(const nlohmann::json& j) {
        ServiceNode node;
        node.region = j.value("region", "");
        node.label = j.value("label", "");
        node.api_url = j.value("api_url", "");
        if (j.contains("realtime") && j["realtime"].is_object()) {
            node.realtime = RealtimeEndpoint::fromJson(j["realtime"]);
        }
        return node;
    }
};

/// Enabled service nodes plus the server's geo suggestion
struct DiscoverResponse : public ApiResponse {
    std::vector<ServiceNode> nodes;
    std::optional<std::string> suggested_region;

    static DiscoverResponse fromJson(const nlohmann::json& j) {
        DiscoverResponse response;
        response.success = j.value("success", false);
        response.error = j.value("error", "");
        if (j.contains("nodes") && j["nodes"].is_array()) {
            for (const auto& n : j["nodes"]) {
                response.nodes.push_back(ServiceNode::fromJson(n));
            }
        }
        if (j.contains("suggested_region") && j["suggested_region"].is_string()) {
            response.suggested_region = j["suggested_region"].get<std::string>();
        }
        return response;
    }
};

/// One typed discovery-v2 route candidate. Compatibility mode emits only
/// the pinned home; numbered workers are never client destinations.
struct RouteCandidate {
    std::string type;
    std::string region;
    std::optional<std::string> server;
    std::optional<std::string> api_url;
    std::optional<RealtimeEndpoint> realtime;
    bool eligible = false;
    std::string reason;

    static RouteCandidate fromJson(const nlohmann::json& j) {
        RouteCandidate candidate;
        candidate.type = j.value("type", "");
        candidate.region = j.value("region", "");
        if (j.contains("server") && j["server"].is_string()) {
            candidate.server = j["server"].get<std::string>();
        }
        if (j.contains("api_url") && j["api_url"].is_string()) {
            candidate.api_url = j["api_url"].get<std::string>();
        }
        if (j.contains("realtime") && j["realtime"].is_object()) {
            candidate.realtime = RealtimeEndpoint::fromJson(j["realtime"]);
        }
        candidate.eligible = j.value("eligible", false);
        candidate.reason = j.value("reason", "");
        return candidate;
    }
};

/// Additive typed discovery-v2 routing decision.
struct RoutingDecision {
    int version = 0;
    int project_id = 0;
    std::optional<std::int64_t> allocation_revision;
    std::string expires_at;
    std::string mode;
    std::optional<RouteCandidate> primary;
    std::vector<RouteCandidate> candidates;
    std::vector<std::string> capabilities;

    static RoutingDecision fromJson(const nlohmann::json& j) {
        RoutingDecision routing;
        routing.version = j.value("version", 0);
        routing.project_id = j.value("project_id", 0);
        if (j.contains("allocation_revision") &&
            (j["allocation_revision"].is_number_integer() || j["allocation_revision"].is_number_unsigned())) {
            routing.allocation_revision = j["allocation_revision"].get<std::int64_t>();
        }
        routing.expires_at = j.value("expires_at", "");
        routing.mode = j.value("mode", "");
        if (j.contains("primary") && j["primary"].is_object()) {
            routing.primary = RouteCandidate::fromJson(j["primary"]);
        }
        if (j.contains("candidates") && j["candidates"].is_array()) {
            for (const auto& candidate : j["candidates"]) {
                if (candidate.is_object()) {
                    routing.candidates.push_back(RouteCandidate::fromJson(candidate));
                }
            }
        }
        if (j.contains("capabilities") && j["capabilities"].is_array()) {
            for (const auto& capability : j["capabilities"]) {
                if (capability.is_string()) {
                    routing.capabilities.push_back(capability.get<std::string>());
                }
            }
        }
        return routing;
    }
};

/// Result of core/discover.php key resolution — the node a game is pinned to,
/// plus the additive typed routing decision when discovery-v2 is negotiated.
struct GameNodeResponse : public ApiResponse {
    std::string region;
    std::optional<ServiceNode> node;
    std::optional<RoutingDecision> routing;
    std::vector<std::string> capabilities;

    static GameNodeResponse fromJson(const nlohmann::json& j) {
        GameNodeResponse response;
        response.success = j.value("success", false);
        response.error = j.value("error", "");
        response.region = j.value("region", "");
        if (j.contains("node") && j["node"].is_object()) {
            response.node = ServiceNode::fromJson(j["node"]);
        }
        if (j.contains("routing") && j["routing"].is_object()) {
            response.routing = RoutingDecision::fromJson(j["routing"]);
            response.capabilities = detail::normalizeCapabilities(response.routing->capabilities);
        }
        return response;
    }

    /// Whether the central authority enabled a route capability.
    bool supportsRouteCapability(const std::string& capability) const {
        const std::string normalized = detail::normalizeCapabilityName(capability);
        return !normalized.empty() &&
            std::find(capabilities.begin(), capabilities.end(), normalized) != capabilities.end();
    }
};

/// Server acknowledgement for a presented allocation generation.
struct RouteRefresh {
    std::int64_t presented_allocation_revision = 0;
    std::string status;

    static RouteRefresh fromJson(const nlohmann::json& j) {
        RouteRefresh refresh;
        if (j.contains("presented_allocation_revision") &&
            (j["presented_allocation_revision"].is_number_integer() || j["presented_allocation_revision"].is_number_unsigned())) {
            refresh.presented_allocation_revision = j["presented_allocation_revision"].get<std::int64_t>();
        }
        refresh.status = j.value("status", "");
        return refresh;
    }
};

/// Result of the central compatibility route refresh endpoint.
struct RouteRefreshResponse : public ApiResponse {
    std::optional<RoutingDecision> routing;
    std::optional<RouteRefresh> refresh;
    std::vector<std::string> capabilities;

    static RouteRefreshResponse fromJson(const nlohmann::json& j) {
        RouteRefreshResponse response;
        response.success = j.value("success", false);
        response.error = j.value("error", "");
        if (j.contains("routing") && j["routing"].is_object()) {
            response.routing = RoutingDecision::fromJson(j["routing"]);
            response.capabilities = detail::normalizeCapabilities(response.routing->capabilities);
        }
        if (j.contains("refresh") && j["refresh"].is_object()) {
            response.refresh = RouteRefresh::fromJson(j["refresh"]);
        }
        return response;
    }

    /// Whether the central authority enabled a route capability.
    bool supportsRouteCapability(const std::string& capability) const {
        const std::string normalized = detail::normalizeCapabilityName(capability);
        return !normalized.empty() &&
            std::find(capabilities.begin(), capabilities.end(), normalized) != capabilities.end();
    }
};

/// Normalized server-echoed route capabilities for declarative detection.
inline std::vector<std::string> resolutionCapabilities(const GameNodeResponse& response) {
    return response.capabilities;
}

/// Whether the central authority enabled a route capability.
inline bool supportsRouteCapability(const GameNodeResponse& response, const std::string& capability) {
    return response.supportsRouteCapability(capability);
}

// ====================== API METHODS ======================

/// Region discovery & game resolution.
///
/// discover() returns every enabled service node plus the server's geo
/// guess. A game is pinned to exactly one node — chosen when the API key
/// is created; resolveGame() asks the directory which node hosts it.
/// Player accounts live on that node only and never roam — pin the
/// client's base URL to it.
class Regions {
public:
    /// Fetch the enabled service-node directory.
    /// @param client The API client instance
    /// @return Node list plus the server's suggested_region hint
    static DiscoverResponse discover(Client& client) {
        return client.get<DiscoverResponse>(client.url(Endpoints::Discover));
    }

    /// Resolve which node hosts a game.
    ///
    /// Point every subsequent REST and realtime call at the returned
    /// node's api_url: the game's players, rooms and leaderboards exist
    /// only there, and other nodes answer 421 with a home_api_url hint
    /// for the same resolution.
    /// @param client The API client instance (queries the directory — use
    ///        the central base URL)
    /// @param apiKey The game's public api_key
    /// @return Region code plus the pinned node
    static GameNodeResponse resolveGame(Client& client, const std::string& apiKey) {
        // Preserve the legacy scalar request body unless typed routing is
        // explicit; the key travels in X-Api-Token, never in a URL.
        return client.post<GameNodeResponse>(client.url(Endpoints::Discover), nlohmann::json(apiKey));
    }

    /// Resolve with explicit route negotiation. Pass version 2 for additive
    /// typed routing and declarative capability detection.
    /// @param client The API client instance (queries the directory — use
    ///        the central base URL)
    /// @param apiKey The game's public api_key
    /// @param routeVersion Route protocol version; 2 enables discovery-v2
    /// @param capabilities Optional declarative capabilities (default discovery_v2 + route_refresh)
    /// @return Region code plus the pinned node and any typed routing decision
    static GameNodeResponse resolveGame(Client& client, const std::string& apiKey, int routeVersion,
        const std::optional<std::vector<std::string>>& capabilities = std::nullopt) {
        nlohmann::json body(apiKey);
        if (routeVersion == 2) {
            body = nlohmann::json{
                {"route_version", 2},
                {"capabilities", detail::normalizeCapabilities(
                    capabilities.value_or(detail::defaultCapabilities()))},
            };
        }
        return client.post<GameNodeResponse>(client.url(Endpoints::Discover), body);
    }

    /// Refresh a discovery-v2 compatibility route generation.
    /// @param client The API client instance (queries the central authority)
    /// @param apiKey The game's public api_key
    /// @param allocationRevision Route generation presented by the client
    /// @param capabilities Optional declarative capabilities (default discovery_v2 + route_refresh)
    /// @return Current compatibility routing plus refresh status
    static RouteRefreshResponse refreshRoute(Client& client, const std::string& apiKey, std::int64_t allocationRevision,
        const std::optional<std::vector<std::string>>& capabilities = std::nullopt) {
        if (apiKey.empty()) {
            throw std::invalid_argument("apiKey is required");
        }
        if (allocationRevision < 0) {
            throw std::invalid_argument("allocationRevision must be non-negative");
        }
        nlohmann::json body{
            {"route_version", 2},
            {"allocation_revision", allocationRevision},
            {"capabilities", detail::normalizeCapabilities(capabilities.value_or(detail::defaultCapabilities()))},
        };
        return client.post<RouteRefreshResponse>(client.url(Endpoints::Route), body);
    }
};

} // namespace regions
} // namespace multiplayer
} // namespace michitai
