package com.michitai.multiplayer;

import com.fasterxml.jackson.annotation.JsonProperty;

/**
 * Wire body for receipted mutations whose legacy contract is otherwise
 * bodyless (matchmaking start, realtime session claims).
 */
public class OperationIdRequest {
    @JsonProperty("operation_id")
    private String operationId;

    /**
     * Initializes a new OperationIdRequest.
     *
     * @param operationId Exactly-once operation key — a fresh random
     *                    ID is generated when null.
     */
    public OperationIdRequest(String operationId) {
        this.operationId = OperationIds.resolve(operationId);
    }

    /**
     * Initializes a new OperationIdRequest with a fresh random operation ID.
     */
    public OperationIdRequest() {
        this(null);
    }

    public String getOperationId() {
        return operationId;
    }

    public void setOperationId(String operationId) {
        this.operationId = operationId;
    }
}
