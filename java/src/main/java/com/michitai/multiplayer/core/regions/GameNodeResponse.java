package com.michitai.multiplayer.core.regions;

import com.fasterxml.jackson.annotation.JsonProperty;
import com.michitai.multiplayer.ApiResponse;

import java.util.ArrayList;
import java.util.List;
import java.util.Locale;

/**
 * Result of POST core/discover.php with X-Api-Token — the node a game is pinned to.
 */
public class GameNodeResponse extends ApiResponse {
    @JsonProperty("region")
    private String region;

    @JsonProperty("node")
    private ServiceNode node;

    @JsonProperty("routing")
    private RoutingDecision routing;

    private List<String> capabilities = new ArrayList<>();

    /** Region code the game is pinned to. */
    public String getRegion() {
        return region;
    }

    public void setRegion(String region) {
        this.region = region;
    }

    /** The pinned node (api_url + realtime endpoint); null when unavailable. */
    public ServiceNode getNode() {
        return node;
    }

    public void setNode(ServiceNode node) {
        this.node = node;
    }

    /** Additive discovery-v2 routing decision; null on legacy/regional responses. */
    public RoutingDecision getRouting() {
        return routing;
    }

    public void setRouting(RoutingDecision routing) {
        this.routing = routing;
        capabilities = routing != null ? DiscoveryCapabilities.normalize(routing.getCapabilities()) : new ArrayList<>();
    }

    /** Normalized server-echoed routing capabilities. */
    public List<String> getCapabilities() {
        return capabilities;
    }

    /** Whether the central authority enabled a routing capability. */
    public boolean supportsRouteCapability(String capability) {
        return capability != null && capabilities.contains(capability.trim().toLowerCase(Locale.ROOT));
    }
}
