package com.michitai.multiplayer.core.regions;

import com.fasterxml.jackson.annotation.JsonProperty;
import com.fasterxml.jackson.databind.JsonNode;
import com.michitai.multiplayer.ApiResponse;

import java.util.ArrayList;
import java.util.List;
import java.util.Locale;

/** Result of the central discovery-v2 compatibility route refresh endpoint. */
public class RouteRefreshResponse extends ApiResponse {
    @JsonProperty("routing")
    private JsonNode routing;

    @JsonProperty("refresh")
    private JsonNode refresh;

    private List<String> capabilities = new ArrayList<>();

    public JsonNode getRouting() {
        return routing;
    }

    public void setRouting(JsonNode routing) {
        this.routing = routing;
        capabilities = new ArrayList<>();
        if (routing != null && routing.path("capabilities").isArray()) {
            for (JsonNode capability : routing.path("capabilities")) {
                if (capability.isTextual()) {
                    capabilities.add(capability.asText());
                }
            }
        }
    }

    public JsonNode getRefresh() {
        return refresh;
    }

    public void setRefresh(JsonNode refresh) {
        this.refresh = refresh;
    }

    public List<String> getCapabilities() {
        return capabilities;
    }

    public boolean supportsRouteCapability(String capability) {
        return capability != null && capabilities.contains(capability.trim().toLowerCase(Locale.ROOT));
    }
}
