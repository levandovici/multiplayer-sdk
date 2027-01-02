package com.michitai.multiplayer.module.liveops;

import com.fasterxml.jackson.annotation.JsonIgnoreProperties;
import com.fasterxml.jackson.annotation.JsonProperty;
import com.michitai.multiplayer.ApiResponse;

@JsonIgnoreProperties(ignoreUnknown = true)
public class CampaignOptOutResponse extends ApiResponse {
    @JsonProperty("opted_out") public boolean optedOut;
}
