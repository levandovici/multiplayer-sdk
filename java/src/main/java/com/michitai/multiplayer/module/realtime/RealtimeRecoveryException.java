package com.michitai.multiplayer.module.realtime;

/**
 * Classified realtime recovery failure. Credential, conflict and
 * malformed-response failures are terminal and stop the bounded loop
 * immediately; transport and temporary handoff failures consume the retry
 * budget. {@link #getRetryAfter()} carries server pacing evidence in seconds.
 */
public class RealtimeRecoveryException extends Exception {
    private final String code;
    private final int httpStatus;
    private final double retryAfter;
    private final boolean terminal;

    public RealtimeRecoveryException(String message) {
        this(message, null, 0, 0, false, null);
    }

    public RealtimeRecoveryException(String message, Throwable cause) {
        this(message, null, 0, 0, false, cause);
    }

    public RealtimeRecoveryException(String message, String code, int httpStatus,
                                     double retryAfter, boolean terminal) {
        this(message, code, httpStatus, retryAfter, terminal, null);
    }

    public RealtimeRecoveryException(String message, String code, int httpStatus,
                                     double retryAfter, boolean terminal, Throwable cause) {
        super(message, cause);
        this.code = code;
        this.httpStatus = httpStatus;
        this.retryAfter = retryAfter;
        this.terminal = terminal;
    }

    /** Typed failure code (e.g. invalid_resume_token), or null for transport failures. */
    public String getCode() {
        return code;
    }

    /** HTTP status evidence from the resume exchange, zero when no exchange completed. */
    public int getHttpStatus() {
        return httpStatus;
    }

    /** Server retry pacing evidence in seconds, zero when absent. */
    public double getRetryAfter() {
        return retryAfter;
    }

    /** True when retrying cannot succeed and the bounded loop must stop immediately. */
    public boolean isTerminal() {
        return terminal;
    }
}
