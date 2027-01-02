package com.michitai.multiplayer.module.liveops;

import com.fasterxml.jackson.annotation.JsonIgnoreProperties;
import com.fasterxml.jackson.annotation.JsonProperty;
import com.michitai.multiplayer.ApiResponse;

import java.util.ArrayList;
import java.util.List;

@JsonIgnoreProperties(ignoreUnknown = true)
public class PlayerCampaignsResponse extends ApiResponse {
    public String environment;
    public List<PlayerCampaign> campaigns = new ArrayList<>();
    @JsonProperty("opted_out") public boolean optedOut;
}
