package com.michitai.multiplayer.module.liveops;

import com.fasterxml.jackson.annotation.JsonIgnoreProperties;
import com.fasterxml.jackson.annotation.JsonProperty;
import com.fasterxml.jackson.databind.JsonNode;

/** Typed schedule state for one LiveOps event. */
@JsonIgnoreProperties(ignoreUnknown = true)
public class LiveOpsEventState {
    public String id;
    public String name;
    @JsonProperty("starts_at") public String startsAt;
    @JsonProperty("ends_at") public String endsAt;
    @JsonProperty("starts_ms") public long startsMs;
    @JsonProperty("ends_ms") public long endsMs;
    public String state;
    public JsonNode payload;
}
