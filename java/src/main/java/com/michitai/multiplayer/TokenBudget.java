package com.michitai.multiplayer;

import java.net.http.HttpHeaders;

/**
 * Best-effort local mirror of token-budget response headers. The server
 * remains authoritative; use this for live UI/telemetry only.
 */
public final class TokenBudget {
    private Long remaining;
    private Long reset;
    private Long playerDailyRemaining;
    private Long playerMonthlyRemaining;
    private Long playerReset;

    public Long getRemaining() { return remaining; }
    public Long getReset() { return reset; }
    public Long getPlayerDailyRemaining() { return playerDailyRemaining; }
    public Long getPlayerMonthlyRemaining() { return playerMonthlyRemaining; }
    public Long getPlayerReset() { return playerReset; }

    private static Long parseHeader(HttpHeaders headers, String name) {
        if (headers == null) {
            return null;
        }
        return headers.firstValue(name).map(value -> {
            try {
                return Long.parseLong(value);
            } catch (NumberFormatException ignored) {
                return null;
            }
        }).orElse(null);
    }

    public static TokenBudget fromHeaders(HttpHeaders headers) {
        return new TokenBudget().updateFromHeaders(headers);
    }

    public TokenBudget updateFromHeaders(HttpHeaders headers) {
        Long value = parseHeader(headers, "X-Token-Remaining");
        if (value != null) remaining = value;
        value = parseHeader(headers, "X-Token-Reset");
        if (value != null) reset = value;
        value = parseHeader(headers, "X-Player-Token-Daily-Remaining");
        if (value != null) playerDailyRemaining = value;
        value = parseHeader(headers, "X-Player-Token-Monthly-Remaining");
        if (value != null) playerMonthlyRemaining = value;
        value = parseHeader(headers, "X-Player-Token-Reset");
        if (value != null) playerReset = value;
        return this;
    }

    /** Optimistically records local cost; the next server response overwrites it. */
    public TokenBudget record(long cost) {
        long amount = Math.max(0, cost);
        if (remaining != null) remaining = Math.max(0, remaining - amount);
        if (playerDailyRemaining != null) playerDailyRemaining = Math.max(0, playerDailyRemaining - amount);
        if (playerMonthlyRemaining != null) playerMonthlyRemaining = Math.max(0, playerMonthlyRemaining - amount);
        return this;
    }

    public TokenBudget copy() {
        TokenBudget copy = new TokenBudget();
        copy.remaining = remaining;
        copy.reset = reset;
        copy.playerDailyRemaining = playerDailyRemaining;
        copy.playerMonthlyRemaining = playerMonthlyRemaining;
        copy.playerReset = playerReset;
        return copy;
    }
}
