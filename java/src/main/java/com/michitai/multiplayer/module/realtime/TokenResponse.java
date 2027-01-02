package com.michitai.multiplayer.module.realtime;

import com.fasterxml.jackson.annotation.JsonProperty;
import com.michitai.multiplayer.ApiResponse;

/**
 * Response containing the WebSocket token for realtime communication.
 * Includes player and server connection information.
 */
public class TokenResponse extends ApiResponse {
    @JsonProperty("token")
    private String token;

    @JsonProperty("player_info")
    private PlayerInfo playerInfo;

    @JsonProperty("realtime_server")
    private RealtimeServerInfo realtimeServer;

    @JsonProperty("resume_token")
    private String resumeToken;

    @JsonProperty("resume_expires_at")
    private String resumeExpiresAt;

    @JsonProperty("resume_expires_in")
    private long resumeExpiresIn;

    @JsonProperty("code")
    private String code;

    @JsonProperty("retry_after")
    private double retryAfter;

    public String getToken() {
        return token;
    }

    public void setToken(String token) {
        this.token = token;
    }

    public PlayerInfo getPlayerInfo() {
        return playerInfo;
    }

    public void setPlayerInfo(PlayerInfo playerInfo) {
        this.playerInfo = playerInfo;
    }

    public RealtimeServerInfo getRealtimeServer() {
        return realtimeServer;
    }

    public void setRealtimeServer(RealtimeServerInfo realtimeServer) {
        this.realtimeServer = realtimeServer;
    }

    /** Scoped realtime recovery credential, or null when the server does not issue one. */
    public String getResumeToken() {
        return resumeToken;
    }

    public void setResumeToken(String resumeToken) {
        this.resumeToken = resumeToken;
    }

    public String getResumeExpiresAt() {
        return resumeExpiresAt;
    }

    public void setResumeExpiresAt(String resumeExpiresAt) {
        this.resumeExpiresAt = resumeExpiresAt;
    }

    public long getResumeExpiresIn() {
        return resumeExpiresIn;
    }

    public void setResumeExpiresIn(long resumeExpiresIn) {
        this.resumeExpiresIn = resumeExpiresIn;
    }

    /** Typed failure code for error responses (e.g. invalid_resume_token), or null. */
    public String getCode() {
        return code;
    }

    public void setCode(String code) {
        this.code = code;
    }

    /** Server retry pacing evidence in seconds, zero when absent. */
    public double getRetryAfter() {
        return retryAfter;
    }

    public void setRetryAfter(double retryAfter) {
        this.retryAfter = retryAfter;
    }
}
