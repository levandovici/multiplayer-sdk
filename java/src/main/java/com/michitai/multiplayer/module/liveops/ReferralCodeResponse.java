package com.michitai.multiplayer.module.liveops;

import com.fasterxml.jackson.annotation.JsonIgnoreProperties;
import com.fasterxml.jackson.annotation.JsonProperty;
import com.michitai.multiplayer.ApiResponse;

@JsonIgnoreProperties(ignoreUnknown = true)
public class ReferralCodeResponse extends ApiResponse {
    public String environment;
    @JsonProperty("program_id") public String programId;
    public String code;
    @JsonProperty("created_at") public String createdAt;
    public boolean minted;
}
