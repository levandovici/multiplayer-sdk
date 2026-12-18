package com.michitai.multiplayer;

import com.fasterxml.jackson.annotation.JsonIgnore;
import com.fasterxml.jackson.annotation.JsonProperty;

/**
 * Base class for all API responses.
 * Provides success status and error information.
 */
public abstract class ApiResponse {
    @JsonProperty("success")
    private boolean success;

    @JsonProperty("error")
    private String error;

    @JsonProperty("deletion_pending")
    private boolean deletionPending;

    @JsonProperty("purge_after")
    private String purgeAfter;

    @JsonIgnore
    private int httpStatus;

    @JsonIgnore
    private TokenBudget tokenBudget;

    @JsonIgnore
    private String etag;

    public boolean isSuccess() {
        return success;
    }

    public void setSuccess(boolean success) {
        this.success = success;
    }

    public String getError() {
        return error;
    }

    public void setError(String error) {
        this.error = error;
    }

    /**
     * True when the authenticated player's account is inside the deletion
     * grace window — every player-scoped endpoint then fails with this flag
     * set. Restore via Players.restoreAccount before getPurgeAfter.
     */
    public boolean isDeletionPending() {
        return deletionPending;
    }

    public void setDeletionPending(boolean deletionPending) {
        this.deletionPending = deletionPending;
    }

    /**
     * UTC timestamp (ISO 8601) after which an account pending deletion is
     * permanently purged unless restored. Null/empty when not pending.
     */
    public String getPurgeAfter() {
        return purgeAfter;
    }

    public void setPurgeAfter(String purgeAfter) {
        this.purgeAfter = purgeAfter;
    }

    /**
     * HTTP status evidence for the response, populated by the SDK transport
     * rather than the response body. Zero when no HTTP exchange completed.
     */
    public int getHttpStatus() {
        return httpStatus;
    }

    public void setHttpStatus(int httpStatus) {
        this.httpStatus = httpStatus;
    }

    /**
     * Transport-populated local mirror of X-Token-* response headers. Null when
     * no HTTP exchange completed or the server supplied no budget headers.
     */
    /**
     * Transport-populated strong validator when an endpoint supplies ETag.
     */
    public String getEtag() {
        return etag;
    }

    public void setEtag(String etag) {
        this.etag = etag;
    }

    public TokenBudget getTokenBudget() {
        return tokenBudget;
    }

    public void setTokenBudget(TokenBudget tokenBudget) {
        this.tokenBudget = tokenBudget;
    }
}
