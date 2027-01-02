package com.michitai.multiplayer.module.liveops;

import com.fasterxml.jackson.annotation.JsonIgnoreProperties;
import com.fasterxml.jackson.annotation.JsonProperty;
import com.michitai.multiplayer.ApiResponse;

@JsonIgnoreProperties(ignoreUnknown = true)
public class CampaignTriggerResponse extends ApiResponse {
    public String environment;
    @JsonProperty("campaign_id") public String campaignId;
    @JsonProperty("trigger_event") public String triggerEvent;
    public boolean recorded;
    @JsonProperty("first_triggered_at") public String firstTriggeredAt;
}
