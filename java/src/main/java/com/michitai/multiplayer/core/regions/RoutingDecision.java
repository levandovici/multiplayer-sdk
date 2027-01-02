package com.michitai.multiplayer.core.regions;

import com.fasterxml.jackson.annotation.JsonProperty;

import java.util.ArrayList;
import java.util.List;

/** Additive typed discovery-v2 routing decision. */
public class RoutingDecision {
    @JsonProperty("version")
    private int version;

    @JsonProperty("project_id")
    private int projectId;

    @JsonProperty("allocation_revision")
    private Integer allocationRevision;

    @JsonProperty("expires_at")
    private String expiresAt;

    @JsonProperty("mode")
    private String mode;

    @JsonProperty("primary")
    private RouteCandidate primary;

    @JsonProperty("candidates")
    private List<RouteCandidate> candidates = new ArrayList<>();

    @JsonProperty("capabilities")
    private List<String> capabilities = new ArrayList<>();

    public int getVersion() {
        return version;
    }

    public void setVersion(int version) {
        this.version = version;
    }

    /** Stable authoritative central project ID. */
    public int getProjectId() {
        return projectId;
    }

    public void setProjectId(int projectId) {
        this.projectId = projectId;
    }

    /** Highest recorded fleet allocation revision; null before the first allocation. */
    public Integer getAllocationRevision() {
        return allocationRevision;
    }

    public void setAllocationRevision(Integer allocationRevision) {
        this.allocationRevision = allocationRevision;
    }

    /** UTC expiry for this route decision; clients re-resolve afterwards. */
    public String getExpiresAt() {
        return expiresAt;
    }

    public void setExpiresAt(String expiresAt) {
        this.expiresAt = expiresAt;
    }

    public String getMode() {
        return mode;
    }

    public void setMode(String mode) {
        this.mode = mode;
    }

    public RouteCandidate getPrimary() {
        return primary;
    }

    public void setPrimary(RouteCandidate primary) {
        this.primary = primary;
    }

    public List<RouteCandidate> getCandidates() {
        return candidates;
    }

    public void setCandidates(List<RouteCandidate> candidates) {
        this.candidates = candidates != null ? candidates : new ArrayList<>();
    }

    public List<String> getCapabilities() {
        return capabilities;
    }

    public void setCapabilities(List<String> capabilities) {
        this.capabilities = capabilities != null ? capabilities : new ArrayList<>();
    }
}
