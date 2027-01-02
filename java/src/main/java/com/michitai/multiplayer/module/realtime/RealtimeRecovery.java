package com.michitai.multiplayer.module.realtime;

import com.michitai.multiplayer.Client;

/**
 * Opt-in bounded realtime transport recovery configuration.
 *
 * Provide either the built-in scoped module/realtime.php/resume exchange
 * (client, player token and resume token) or a custom callback receiving
 * a {@link RealtimeRecoveryContext}. The first attempt is immediate; later
 * attempts use exponential backoff bounded by maxDelayMs. Credential,
 * conflict and malformed-response failures are terminal, while transport
 * and temporary handoff failures consume the retry budget.
 */
public class RealtimeRecovery {
    public static final int DEFAULT_MAX_ATTEMPTS = 5;
    public static final int DEFAULT_BASE_DELAY_MS = 500;
    public static final int DEFAULT_MAX_DELAY_MS = 5000;

    /**
     * Application-supplied resume exchange. Must return a successful
     * TokenResponse carrying the connect token and relay coordinates;
     * throwing or returning an error response is classified by the recovery
     * loop. Implementations may block; the loop runs on its own thread.
     */
    public interface ResumeCallback {
        TokenResponse resume(RealtimeRecoveryContext context) throws Exception;
    }

    private final Client client;
    private final ResumeCallback resumeCallback;
    private final String playerToken;
    private volatile String resumeToken;
    private final int maxAttempts;
    private final int baseDelayMs;
    private final int maxDelayMs;
    private final boolean rebindUdp;

    /**
     * Create recovery backed by the built-in scoped module/realtime.php/resume exchange.
     */
    public RealtimeRecovery(Client client, String playerToken, String resumeToken) {
        this(client, playerToken, resumeToken, DEFAULT_MAX_ATTEMPTS, DEFAULT_BASE_DELAY_MS,
            DEFAULT_MAX_DELAY_MS, true);
    }

    /**
     * Create recovery backed by the built-in scoped module/realtime.php/resume exchange.
     */
    public RealtimeRecovery(Client client, String playerToken, String resumeToken,
                            int maxAttempts, int baseDelayMs, int maxDelayMs, boolean rebindUdp) {
        validate(maxAttempts, baseDelayMs, maxDelayMs);
        if (client == null) throw new IllegalArgumentException("client is required");
        if (playerToken == null || playerToken.trim().isEmpty())
            throw new IllegalArgumentException("playerToken is required");
        if (resumeToken == null || resumeToken.trim().isEmpty())
            throw new IllegalArgumentException("resumeToken is required");
        this.client = client;
        this.resumeCallback = null;
        this.playerToken = playerToken;
        this.resumeToken = resumeToken;
        this.maxAttempts = maxAttempts;
        this.baseDelayMs = baseDelayMs;
        this.maxDelayMs = maxDelayMs;
        this.rebindUdp = rebindUdp;
    }

    /**
     * Create recovery backed by an application-supplied resume callback.
     */
    public RealtimeRecovery(ResumeCallback resumeCallback) {
        this(resumeCallback, DEFAULT_MAX_ATTEMPTS, DEFAULT_BASE_DELAY_MS, DEFAULT_MAX_DELAY_MS, true);
    }

    /**
     * Create recovery backed by an application-supplied resume callback.
     */
    public RealtimeRecovery(ResumeCallback resumeCallback,
                            int maxAttempts, int baseDelayMs, int maxDelayMs, boolean rebindUdp) {
        validate(maxAttempts, baseDelayMs, maxDelayMs);
        if (resumeCallback == null) throw new IllegalArgumentException("resumeCallback is required");
        this.client = null;
        this.resumeCallback = resumeCallback;
        this.playerToken = null;
        this.resumeToken = null;
        this.maxAttempts = maxAttempts;
        this.baseDelayMs = baseDelayMs;
        this.maxDelayMs = maxDelayMs;
        this.rebindUdp = rebindUdp;
    }

    private static void validate(int maxAttempts, int baseDelayMs, int maxDelayMs) {
        if (maxAttempts < 1 || maxAttempts > 20)
            throw new IllegalArgumentException("maxAttempts must be from 1 through 20");
        if (baseDelayMs < 0 || baseDelayMs > 10000)
            throw new IllegalArgumentException("baseDelayMs must be from 0 through 10000 milliseconds");
        if (maxDelayMs < 0 || maxDelayMs > 60000)
            throw new IllegalArgumentException("maxDelayMs must be from 0 through 60000 milliseconds");
        if (maxDelayMs < baseDelayMs)
            throw new IllegalArgumentException("maxDelayMs must be at least the base delay");
    }

    /** Player token used by the built-in scoped resume exchange, or null for callback recovery. */
    public String getPlayerToken() {
        return playerToken;
    }

    /** Current scoped realtime resume credential; refreshed by successful same-secret responses. */
    public String getResumeToken() {
        return resumeToken;
    }

    /** Maximum combined resume/connect attempts. */
    public int getMaxAttempts() {
        return maxAttempts;
    }

    /** Base exponential backoff in milliseconds. */
    public int getBaseDelayMs() {
        return baseDelayMs;
    }

    /** Maximum per-attempt backoff in milliseconds. */
    public int getMaxDelayMs() {
        return maxDelayMs;
    }

    /** Whether to try one UDP rebind after the replacement session is ready. */
    public boolean isRebindUdp() {
        return rebindUdp;
    }

    TokenResponse resume(RealtimeRecoveryContext context) throws Exception {
        if (resumeCallback != null) {
            return resumeCallback.resume(context);
        }
        return Realtime.resume(client, playerToken, resumeToken);
    }

    void adopt(TokenResponse response) {
        if (response.getResumeToken() != null && !response.getResumeToken().isEmpty()) {
            resumeToken = response.getResumeToken();
        }
    }
}
