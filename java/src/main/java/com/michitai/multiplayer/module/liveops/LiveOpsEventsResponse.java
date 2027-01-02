package com.michitai.multiplayer.module.liveops;

import com.fasterxml.jackson.annotation.JsonIgnore;
import com.fasterxml.jackson.annotation.JsonIgnoreProperties;
import com.fasterxml.jackson.annotation.JsonProperty;
import com.michitai.multiplayer.ApiResponse;

import java.util.ArrayList;
import java.util.List;

/** Scheduled and active LiveOps events, or a cache-served copy. */
@JsonIgnoreProperties(ignoreUnknown = true)
public class LiveOpsEventsResponse extends ApiResponse {
    public String environment;
    public int revision;
    @JsonProperty("revision_hash") public String revisionHash;
    @JsonProperty("default") public boolean isDefault;
    public List<LiveOpsEventState> events = new ArrayList<>();
    @JsonIgnore public boolean cacheHit;
    @JsonIgnore public boolean offlineFallback;
    @JsonIgnore public String cacheError;
}
