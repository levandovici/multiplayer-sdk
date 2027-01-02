package com.michitai.multiplayer.module.analytics;

import com.michitai.multiplayer.ApiResponse;
import com.michitai.multiplayer.Client;
import com.michitai.multiplayer.GameCapabilities;
import com.michitai.multiplayer.TokenBudget;

import com.fasterxml.jackson.annotation.JsonIgnoreProperties;
import com.fasterxml.jackson.annotation.JsonProperty;

@JsonIgnoreProperties(ignoreUnknown = true)
public class AnalyticsReceipt extends ApiResponse {
    public int accepted;
    public int duplicates;
    @JsonProperty("request_id") public String requestId;
    public String code;
    @JsonProperty("retry_after") public int retryAfter;
}
