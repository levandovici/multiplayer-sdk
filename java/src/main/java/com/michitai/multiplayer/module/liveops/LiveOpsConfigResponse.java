package com.michitai.multiplayer.module.liveops;

import com.fasterxml.jackson.annotation.JsonIgnore;
import com.fasterxml.jackson.annotation.JsonIgnoreProperties;
import com.fasterxml.jackson.annotation.JsonProperty;
import com.fasterxml.jackson.databind.JsonNode;
import com.michitai.multiplayer.ApiResponse;

/** Published remote-config document, or a cache-served copy. */
@JsonIgnoreProperties(ignoreUnknown = true)
public class LiveOpsConfigResponse extends ApiResponse {
    public String environment;
    public int revision;
    @JsonProperty("revision_hash") public String revisionHash;
    @JsonProperty("default") public boolean isDefault;
    @JsonProperty("client_revision") public Integer clientRevision;
    public boolean stale;
    public JsonNode config;
    @JsonIgnore public boolean cacheHit;
    @JsonIgnore public boolean offlineFallback;
    @JsonIgnore public String cacheError;
}
