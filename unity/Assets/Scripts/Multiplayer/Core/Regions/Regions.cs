#nullable enable

using System;
using System.Collections.Generic;
using System.Net.Http;
using System.Threading;
using System.Threading.Tasks;

namespace Michitai.Multiplayer.Core.Regions
{
    /// <summary>
    /// Region discovery and game resolution. A game is pinned to exactly one
    /// node; resolve once, then point REST and realtime traffic at that node.
    /// </summary>
    public static class Regions
    {
        /// <summary>Fetch the enabled service-node directory.</summary>
        public static Task<DiscoverResponse> Discover(Client client, CancellationToken ct = default)
            => client.Send<DiscoverResponse>(HttpMethod.Get, client.Url(Endpoints.Discover), null, ct);

        /// <summary>
        /// Resolve which node hosts a game. The game key travels only in the
        /// client-managed X-Api-Token header, never in a URL.
        /// </summary>
        public static Task<GameNodeResponse> ResolveGame(Client client, string apiKey, CancellationToken ct = default)
            // Preserve the legacy request body unless typed routing is explicit.
            => client.Send<GameNodeResponse>(HttpMethod.Post, client.Url(Endpoints.Discover), apiKey, ct);

        [System.Serializable]
        private class DiscoveryV2Request
        {
            public int route_version = 2;
            public List<string> capabilities = new();
        }

        [System.Serializable]
        private class RouteRefreshRequest
        {
            public int route_version = 2;
            public int allocation_revision;
            public List<string> capabilities = new();
        }

        /// <summary>
        /// Resolve with explicit route negotiation. Pass version 2 for additive
        /// typed routing and declarative capability detection.
        /// </summary>
        public static Task<GameNodeResponse> ResolveGame(Client client, string apiKey, int routeVersion,
            IEnumerable<string>? capabilities = null, CancellationToken ct = default)
        {
            object body = apiKey;
            if (routeVersion == 2)
            {
                body = new DiscoveryV2Request { capabilities = DiscoveryCapabilities.Normalize(capabilities) };
            }
            return client.Send<GameNodeResponse>(HttpMethod.Post, client.Url(Endpoints.Discover), body, ct);
        }

        /// <summary>Refresh a discovery-v2 compatibility route generation.</summary>
        public static Task<RouteRefreshResponse> RefreshRoute(Client client, string apiKey, int allocationRevision,
            IEnumerable<string>? capabilities = null, CancellationToken ct = default)
        {
            if (allocationRevision < 0)
            {
                throw new ArgumentOutOfRangeException(nameof(allocationRevision));
            }
            var body = new RouteRefreshRequest
            {
                allocation_revision = allocationRevision,
                capabilities = DiscoveryCapabilities.Normalize(capabilities),
            };
            return client.Send<RouteRefreshResponse>(HttpMethod.Post, client.Url(Endpoints.Route), body, ct);
        }
    }
}
