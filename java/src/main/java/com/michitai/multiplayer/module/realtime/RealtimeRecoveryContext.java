package com.michitai.multiplayer.module.realtime;

/**
 * Evidence handed to a custom recovery resume callback for one bounded
 * attempt. Carries the one-based attempt number, the configured credential
 * evidence and the integer close code/reason when the transport supplied
 * them. Close metadata is diagnostic only — recovery never depends on a
 * specific close code because runtimes may not surface it.
 */
public class RealtimeRecoveryContext {
    private final int attempt;
    private final String playerToken;
    private final String resumeToken;
    private final Integer closeCode;
    private final String closeReason;

    public RealtimeRecoveryContext(int attempt, String playerToken, String resumeToken,
                                   Integer closeCode, String closeReason) {
        this.attempt = attempt;
        this.playerToken = playerToken;
        this.resumeToken = resumeToken;
        this.closeCode = closeCode;
        this.closeReason = closeReason;
    }

    /** One-based bounded attempt number. */
    public int getAttempt() {
        return attempt;
    }

    /** Player token configured on the built-in exchange, or null for custom-only recovery. */
    public String getPlayerToken() {
        return playerToken;
    }

    /** Current scoped resume credential, refreshed by successful same-secret responses. */
    public String getResumeToken() {
        return resumeToken;
    }

    /** Integer WebSocket close code when the runtime supplied one, or null. */
    public Integer getCloseCode() {
        return closeCode;
    }

    /** WebSocket close reason when the runtime supplied one, or null. */
    public String getCloseReason() {
        return closeReason;
    }
}
