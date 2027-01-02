package com.michitai.multiplayer.core.regions;

import com.fasterxml.jackson.annotation.JsonProperty;

/**
 * One typed discovery-v2 route candidate. Compatibility mode emits only the
 * pinned home; numbered workers are never client destinations.
 */
public class RouteCandidate {
    @JsonProperty("type")
    private String type;

    @JsonProperty("region")
    private String region;

    @JsonProperty("server")
    private String server;

    @JsonProperty("api_url")
    private String apiUrl;

    @JsonProperty("realtime")
    private RealtimeEndpoint realtime;

    @JsonProperty("eligible")
    private boolean eligible;

    @JsonProperty("reason")
    private String reason;

    public String getType() {
        return type;
    }

    public void setType(String type) {
        this.type = type;
    }

    public String getRegion() {
        return region;
    }

    public void setRegion(String region) {
        this.region = region;
    }

    /** Numbered-server identity when a future non-compatibility route exposes one. */
    public String getServer() {
        return server;
    }

    public void setServer(String server) {
        this.server = server;
    }

    public String getApiUrl() {
        return apiUrl;
    }

    public void setApiUrl(String apiUrl) {
        this.apiUrl = apiUrl;
    }

    public RealtimeEndpoint getRealtime() {
        return realtime;
    }

    public void setRealtime(RealtimeEndpoint realtime) {
        this.realtime = realtime;
    }

    public boolean isEligible() {
        return eligible;
    }

    public void setEligible(boolean eligible) {
        this.eligible = eligible;
    }

    /** Coarse machine-readable eligibility reason; never raw utilization. */
    public String getReason() {
        return reason;
    }

    public void setReason(String reason) {
        this.reason = reason;
    }
}
