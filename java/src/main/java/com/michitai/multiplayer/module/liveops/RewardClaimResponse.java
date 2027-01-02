package com.michitai.multiplayer.module.liveops;

import com.fasterxml.jackson.annotation.JsonIgnoreProperties;
import com.fasterxml.jackson.annotation.JsonProperty;
import com.fasterxml.jackson.databind.JsonNode;
import com.michitai.multiplayer.ApiResponse;

@JsonIgnoreProperties(ignoreUnknown = true)
public class RewardClaimResponse extends ApiResponse {
    public String environment;
    @JsonProperty("reward_id") public String rewardId;
    @JsonProperty("period_index") public long periodIndex;
    public JsonNode items;
    @JsonProperty("already_claimed") public boolean alreadyClaimed;
    @JsonProperty("claimed_at") public String claimedAt;
}
