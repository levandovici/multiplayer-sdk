package com.michitai.multiplayer.module.liveops;

import com.fasterxml.jackson.annotation.JsonIgnoreProperties;
import com.fasterxml.jackson.annotation.JsonProperty;
import com.michitai.multiplayer.ApiResponse;

@JsonIgnoreProperties(ignoreUnknown = true)
public class ReferralClaimResponse extends ApiResponse {
    public String environment;
    @JsonProperty("program_id") public String programId;
    public String state;
    public boolean qualified;
    @JsonProperty("inviter_player_id") public int inviterPlayerId;
    @JsonProperty("milestone_achievement") public String milestoneAchievement;
    @JsonProperty("attributed_at") public String attributedAt;
    @JsonProperty("qualified_at") public String qualifiedAt;
}
