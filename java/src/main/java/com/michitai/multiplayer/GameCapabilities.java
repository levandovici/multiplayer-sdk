package com.michitai.multiplayer;

import com.fasterxml.jackson.annotation.JsonIgnore;
import com.fasterxml.jackson.annotation.JsonIgnoreProperties;
import com.fasterxml.jackson.annotation.JsonProperty;

/** Optional features explicitly advertised by the authenticated game home. */
@JsonIgnoreProperties(ignoreUnknown = true)
public class GameCapabilities extends ApiResponse {
    public int schema;
    public Features features;

    @JsonIgnoreProperties(ignoreUnknown = true)
    public static class Features {
        @JsonProperty("analytics_batch") public AnalyticsFeature analyticsBatch;
    }

    @JsonIgnoreProperties(ignoreUnknown = true)
    public static class AnalyticsFeature {
        public int schema;
        public AnalyticsLimits limits;
    }

    @JsonIgnoreProperties(ignoreUnknown = true)
    public static class AnalyticsLimits {
        @JsonProperty("max_events") public int maxEvents;
        @JsonProperty("max_batch_bytes") public int maxBatchBytes;
    }

    @JsonIgnore
    public boolean analyticsEnabled() {
        return isSuccess() && getHttpStatus() == 200 && schema == 1
            && features != null && features.analyticsBatch != null
            && features.analyticsBatch.schema == 1 && features.analyticsBatch.limits != null
            && features.analyticsBatch.limits.maxEvents > 0 && features.analyticsBatch.limits.maxBatchBytes > 0;
    }

    @JsonIgnore
    public int maxEvents() {
        return analyticsEnabled() ? Math.min(Analytics.ANALYTICS_BATCH_MAX_EVENTS, features.analyticsBatch.limits.maxEvents) : 0;
    }

    @JsonIgnore
    public int maxBatchBytes() {
        return analyticsEnabled() ? Math.min(Analytics.ANALYTICS_BATCH_MAX_BYTES, features.analyticsBatch.limits.maxBatchBytes) : 0;
    }
}
