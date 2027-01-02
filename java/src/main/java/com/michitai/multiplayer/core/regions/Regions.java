package com.michitai.multiplayer.core.regions;

import com.michitai.multiplayer.Client;

import java.io.IOException;
import java.util.LinkedHashMap;
import java.util.List;
import java.util.Map;

/** Region discovery and game resolution. */
public class Regions {
    private Regions() {
    }

    /** Fetch the enabled service-node directory. */
    public static DiscoverResponse discover(Client client) throws IOException {
        return client.get(client.url(Endpoints.DISCOVER), DiscoverResponse.class);
    }

    /**
     * Resolve which node hosts a game. The game key travels only in the
     * client-managed X-Api-Token header, never in a URL.
     */
    public static GameNodeResponse resolveGame(Client client, String apiKey) throws IOException {
        // Preserve the legacy scalar request body unless typed routing is explicit.
        return client.post(client.url(Endpoints.DISCOVER), apiKey, GameNodeResponse.class);
    }

    /**
     * Resolve with explicit route negotiation. Pass version 2 for additive
     * typed routing and declarative capability detection.
     */
    public static GameNodeResponse resolveGame(Client client, String apiKey, int routeVersion,
                                               List<String> capabilities) throws IOException {
        Object body = apiKey;
        if (routeVersion == 2) {
            Map<String, Object> request = new LinkedHashMap<>();
            request.put("route_version", 2);
            request.put("capabilities", DiscoveryCapabilities.normalize(capabilities));
            body = request;
        }
        return client.post(client.url(Endpoints.DISCOVER), body, GameNodeResponse.class);
    }

    /** Resolve with explicit route negotiation using default capabilities. */
    public static GameNodeResponse resolveGame(Client client, String apiKey, int routeVersion) throws IOException {
        return resolveGame(client, apiKey, routeVersion, null);
    }

    /** Refresh a discovery-v2 compatibility route generation. */
    public static RouteRefreshResponse refreshRoute(Client client, String apiKey, int allocationRevision,
                                                    List<String> capabilities) throws IOException {
        if (allocationRevision < 0) {
            throw new IllegalArgumentException("allocationRevision must be non-negative");
        }
        Map<String, Object> body = new LinkedHashMap<>();
        body.put("route_version", 2);
        body.put("allocation_revision", allocationRevision);
        body.put("capabilities", DiscoveryCapabilities.normalize(capabilities));
        return client.post(client.url(Endpoints.ROUTE), body, RouteRefreshResponse.class);
    }

    /** Refresh with the default declarative capability set. */
    public static RouteRefreshResponse refreshRoute(Client client, String apiKey, int allocationRevision) throws IOException {
        return refreshRoute(client, apiKey, allocationRevision, null);
    }
}
