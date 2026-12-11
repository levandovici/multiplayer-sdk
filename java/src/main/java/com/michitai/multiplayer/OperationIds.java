package com.michitai.multiplayer;

import java.security.SecureRandom;

/**
 * Operation IDs — scoped exactly-once mutation keys.
 * <p>
 * Receipted mutations (registration, room create/join, matchmaking lifecycle,
 * join requests, room actions/updates, realtime session claims) carry an
 * operation_id the server binds to the canonical request contents. Retrying
 * the same logical operation with the same ID replays the committed outcome
 * instead of duplicating the mutation.
 * <p>
 * The SDK generates a fresh cryptographically random ID per call. To retry a
 * logical operation across separate calls (after a timeout, process restart
 * or user retry), pass your own stable operationId — reuse means replay,
 * a new ID means a new logical operation.
 * <p>
 * Server rules: 8-64 chars from [A-Za-z0-9_-] for player-scoped operations,
 * 32-64 for registration. Generated IDs are 48 chars, valid for both. Treat
 * registration operation IDs as replay capabilities: keep them out of logs.
 */
public final class OperationIds {
    private static final String ALPHABET = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789-_";

    /**
     * Length of generated operation IDs (48 chars — valid for both
     * player-scoped operations and registration).
     */
    public static final int OPERATION_ID_LENGTH = 48;

    private static final SecureRandom RANDOM = new SecureRandom();

    private OperationIds() {
    }

    /**
     * Generates a cryptographically random operation ID (48 chars, [A-Za-z0-9_-]).
     *
     * @return A fresh random operation ID.
     */
    public static String generate() {
        StringBuilder sb = new StringBuilder(OPERATION_ID_LENGTH);
        for (int i = 0; i < OPERATION_ID_LENGTH; i++) {
            sb.append(ALPHABET.charAt(RANDOM.nextInt(ALPHABET.length())));
        }
        return sb.toString();
    }

    /**
     * Resolves the operation ID for a mutation call: explicit value or a fresh one.
     *
     * @param operationId Explicit operation ID, or null to generate a fresh one.
     * @return The explicit ID when non-null, otherwise a fresh random ID.
     */
    public static String resolve(String operationId) {
        return operationId != null ? operationId : generate();
    }
}
