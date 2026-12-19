package com.michitai.multiplayer;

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
