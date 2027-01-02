package com.michitai.multiplayer.module.analytics;

import com.michitai.multiplayer.ApiResponse;
import com.michitai.multiplayer.Client;
import com.michitai.multiplayer.GameCapabilities;
import com.michitai.multiplayer.TokenBudget;

/** Status of one deliberate flush attempt. RetryAfter is in seconds. */
public final class AnalyticsFlushResult {
    private final FlushStatus status;
    private final int httpStatus;
    private final String code;
    private final String requestId;
    private final int retryAfter;
    private final int accepted;
    private final int duplicates;

    AnalyticsFlushResult(FlushStatus status, AnalyticsReceipt receipt) {
        this.status = status;
        this.httpStatus = receipt != null ? receipt.getHttpStatus() : 0;
        this.code = receipt != null && receipt.code != null ? receipt.code : "";
        this.requestId = receipt != null && receipt.requestId != null ? receipt.requestId : "";
        this.retryAfter = receipt != null ? Math.max(0, receipt.retryAfter) : 0;
        this.accepted = status == FlushStatus.ACCEPTED && receipt != null ? receipt.accepted : 0;
        this.duplicates = status == FlushStatus.ACCEPTED && receipt != null ? receipt.duplicates : 0;
    }

    AnalyticsFlushResult(FlushStatus status) {
        this(status, null);
    }

    public FlushStatus getStatus() { return status; }
    public int getHttpStatus() { return httpStatus; }
    public String getCode() { return code; }
    public String getRequestId() { return requestId; }
    public int getRetryAfter() { return retryAfter; }
    public int getAccepted() { return accepted; }
    public int getDuplicates() { return duplicates; }
}
