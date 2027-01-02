package com.michitai.multiplayer.module.liveops;

import com.fasterxml.jackson.annotation.JsonIgnoreProperties;
import com.fasterxml.jackson.annotation.JsonProperty;
import com.fasterxml.jackson.databind.JsonNode;

/** Player-visible campaign payload and trigger metadata. */
@JsonIgnoreProperties(ignoreUnknown = true)
public class PlayerCampaign {
    @JsonProperty("campaign_id") public String campaignId;
    public String name;
    public JsonNode payload;
    @JsonProperty("trigger_event") public String triggerEvent;
    @JsonProperty("starts_at") public String startsAt;
    @JsonProperty("ends_at") public String endsAt;
}
