#nullable enable

using Michitai.Multiplayer.Errors;
using System;
using System.Collections.Generic;
using System.Linq;
using System.Text;
using System.Threading.Tasks;

namespace Michitai.Multiplayer.Core.Regions
{
    /// <summary>
    /// Enabled service nodes plus the server's geo suggestion.
    /// </summary>
    [System.Serializable]
    public class DiscoverResponse : ApiResponse<ECommonError>
    {
        /// <summary>Every enabled service node, ordered by server priority.</summary>
        public List<ServiceNode> nodes = new();

        /// <summary>Server-side geo hint for the calling client; null/empty when unknown.</summary>
        public string? suggested_region;
    }


    /// <summary>Internal bounded declarative capability normalization.</summary>
    internal static class DiscoveryCapabilities
    {
        public static List<string> Normalize(IEnumerable<string>? capabilities)
        {
            var source = capabilities ?? new[] { "discovery_v2", "route_refresh" };
            var normalized = new List<string>();
            var seen = new HashSet<string>(StringComparer.Ordinal);
            var examined = 0;
            foreach (var raw in source)
            {
                if (examined++ >= 16) break;
                if (string.IsNullOrWhiteSpace(raw)) continue;
                var capability = raw.Trim().ToLowerInvariant();
                if (capability.Length > 40 || !capability.All(IsValidCapabilityChar) || !seen.Add(capability)) continue;
                normalized.Add(capability);
            }
            return normalized;
        }

        private static bool IsValidCapabilityChar(char ch)
            => (ch >= 'a' && ch <= 'z') || (ch >= '0' && ch <= '9') || ch == '_';
    }

    /// <summary>
    /// One typed discovery-v2 route candidate. Compatibility mode emits only
    /// the pinned home; numbered workers are never client destinations.
    /// </summary>
    [System.Serializable]
    public class RouteCandidate
    {
        public string type = string.Empty;
        public string region = string.Empty;
        public string server = string.Empty;
        public string api_url = string.Empty;
        public RealtimeEndpoint? realtime;
        public bool eligible;
        public string reason = string.Empty;
    }

    /// <summary>
    /// Additive discovery-v2 routing decision. JsonUtility cannot distinguish
    /// JSON null for nullable numbers, so allocation_revision is deliberately
    /// omitted rather than exposing a misleading zero.
    /// </summary>
    [System.Serializable]
    public class RoutingDecision
    {
        public int version;
        public int project_id;
        public string expires_at = string.Empty;
        public string mode = string.Empty;
        public RouteCandidate? primary;
        public List<RouteCandidate> candidates = new();
        public List<string> capabilities = new();
    }

    /// <summary>
    /// Result of POST core/discover.php with X-Api-Token — the node a game is pinned to.
    /// Field names mirror the JSON wire format for JsonUtility.
    /// </summary>
    [System.Serializable]
    public class GameNodeResponse : ApiResponse<ECommonError>
    {
        /// <summary>Region code the game is pinned to.</summary>
        public string? region;

        /// <summary>The pinned node (api_url + realtime endpoint); null when unavailable.</summary>
        public ServiceNode? node;

        /// <summary>Additive typed routing; legacy/regional responses omit it. JsonUtility may materialize omitted objects as an empty version=0 shell.</summary>
        public RoutingDecision? routing;

        /// <summary>Normalized server-echoed declarative route capabilities.</summary>
        public List<string> Capabilities => routing != null
            ? DiscoveryCapabilities.Normalize(routing.capabilities)
            : new List<string>();

        /// <summary>Whether the central authority enabled a route capability.</summary>
        public bool SupportsRouteCapability(string capability)
            => !string.IsNullOrWhiteSpace(capability) && Capabilities.Contains(capability.Trim().ToLowerInvariant());
    }


    /// <summary>Server acknowledgement for a presented allocation generation.</summary>
    [System.Serializable]
    public class RouteRefresh
    {
        public int presented_allocation_revision;
        public string status = string.Empty;
    }

    /// <summary>Result of the central compatibility route refresh endpoint.</summary>
    [System.Serializable]
    public class RouteRefreshResponse : ApiResponse<ECommonError>
    {
        public RoutingDecision? routing;
        public RouteRefresh? refresh;

        /// <summary>Server-echoed declarative route capabilities.</summary>
        public List<string> Capabilities => routing?.capabilities ?? new List<string>();

        /// <summary>Whether the central authority enabled a route capability.</summary>
        public bool SupportsRouteCapability(string capability)
            => !string.IsNullOrWhiteSpace(capability) && Capabilities.Contains(capability.Trim().ToLowerInvariant());
    }
}
