package com.michitai.multiplayer.module.saves;

import com.fasterxml.jackson.annotation.JsonIgnore;
import com.fasterxml.jackson.annotation.JsonIgnoreProperties;
import com.fasterxml.jackson.annotation.JsonProperty;
import com.fasterxml.jackson.databind.JsonNode;
import com.michitai.multiplayer.ApiResponse;

/** One conditional player-save read or write result. */
@JsonIgnoreProperties(ignoreUnknown = true)
public class PlayerSaveResponse extends ApiResponse {
    public int version;

    /** Save document on reads. Jackson preserves oversized integers as BigInteger nodes. */
    public JsonNode payload;

    public String code;

    @JsonProperty("request_id")
    public String requestId;

    /** True when HTTP 412 rejected the create/update precondition. */
    @JsonIgnore
    public boolean isVersionConflict() {
        return getHttpStatus() == 412 || "save_version_conflict".equals(getError());
    }
}
