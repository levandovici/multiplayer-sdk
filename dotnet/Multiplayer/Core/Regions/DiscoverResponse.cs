#nullable enable

using Michitai.Multiplayer.Errors;
using System;
using System.Collections.Generic;
using System.Linq;
using System.Text;
using System.Text.Json;
using System.Threading.Tasks;

namespace Michitai.Multiplayer.Core.Regions
{
    /// <summary>
    /// Enabled service nodes plus the server's geo suggestion.
    /// </summary>
    public class DiscoverResponse : ApiResponse<ECommonError>
    {
        /// <summary>Every enabled service node, ordered by server priority.</summary>
        public List<ServiceNode> Nodes { get; set; } = new();

        /// <summary>Server-side geo hint for the calling client; null when unknown.</summary>
        public string? Suggested_region { get; set; }
    }


    /// <summary>
    /// One typed discovery-v2 route candidate. Compatibility mode emits only
    /// the pinned home; numbered workers are never client destinations.
    /// </summary>
    public class RouteCandidate
    {
        public string Type { get; set; } = string.Empty;
        public string Region { get; set; } = string.Empty;
        public string? Server { get; set; }
        public string? Api_url { get; set; }
        public RealtimeEndpoint? Realtime { get; set; }
        public bool Eligible { get; set; }
        public string Reason { get; set; } = string.Empty;
    }

    /// <summary>Additive typed discovery-v2 routing decision.</summary>
    public class RoutingDecision
    {
        public int Version { get; set; }
        public int Project_id { get; set; }
        public long? Allocation_revision { get; set; }
        public string Expires_at { get; set; } = string.Empty;
        public string Mode { get; set; } = string.Empty;
        public RouteCandidate? Primary { get; set; }
        public List<RouteCandidate> Candidates { get; set; } = new();
        public List<string> Capabilities { get; set; } = new();
    }

    /// <summary>
    /// Result of POST core/discover.php with X-Api-Token — the node a game is pinned to.
    /// </summary>
    public class GameNodeResponse : ApiResponse<ECommonError>
    {
        /// <summary>Region code the game is pinned to.</summary>
        public string? Region { get; set; }

        /// <summary>The pinned node (api_url + realtime endpoint); null when unavailable.</summary>
        public ServiceNode? Node { get; set; }

        /// <summary>Additive discovery-v2 routing decision; null on legacy/regional responses.</summary>
        public RoutingDecision? Routing { get; set; }

        /// <summary>Normalized server-echoed declarative route capabilities.</summary>
        public List<string> Capabilities => Routing != null
            ? DiscoveryCapabilities.Normalize(Routing.Capabilities)
            : new List<string>();

        /// <summary>Whether the central authority enabled a route capability.</summary>
        public bool SupportsRouteCapability(string capability)
            => !string.IsNullOrWhiteSpace(capability) && Capabilities.Contains(capability.Trim().ToLowerInvariant());
    }


    /// <summary>Result of the central compatibility route refresh endpoint.</summary>
    public class RouteRefreshResponse : ApiResponse<ECommonError>
    {
        /// <summary>Raw typed routing object; null when unavailable.</summary>
        public JsonElement? Routing { get; set; }

        /// <summary>Refresh status for the presented allocation generation.</summary>
        public JsonElement? Refresh { get; set; }

        /// <summary>Server-echoed declarative route capabilities.</summary>
        public List<string> Capabilities => Routing is JsonElement r && r.TryGetProperty("capabilities", out var caps) && caps.ValueKind == JsonValueKind.Array
            ? caps.EnumerateArray().Where(c => c.ValueKind == JsonValueKind.String).Select(c => c.GetString() ?? "").Where(c => c != "").ToList()
            : new List<string>();

        /// <summary>Whether the central authority enabled a route capability.</summary>
        public bool SupportsRouteCapability(string capability) => Capabilities.Contains((capability ?? "").Trim().ToLowerInvariant());
    }
}
