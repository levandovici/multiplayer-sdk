package com.michitai.multiplayer.core.friends;

import com.fasterxml.jackson.annotation.JsonProperty;
import com.michitai.multiplayer.ApiResponse;

/**
 * Response for sending a lobby/room invite.
 */
public class FriendInviteResponse extends ApiResponse {
    @JsonProperty("invite_id")
    private String inviteId;

    @JsonProperty("status")
    private String status;

    public String getInviteId() {
        return inviteId;
    }

    public void setInviteId(String inviteId) {
        this.inviteId = inviteId;
    }
    public String getStatus() {
        return status;
    }

    public void setStatus(String status) {
        this.status = status;
    }
}
