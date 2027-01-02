package com.michitai.multiplayer.module.logic;

import com.fasterxml.jackson.annotation.JsonIgnore;
import com.fasterxml.jackson.annotation.JsonIgnoreProperties;
import com.fasterxml.jackson.annotation.JsonProperty;
import com.michitai.multiplayer.ApiResponse;
import com.michitai.multiplayer.Client;
import com.michitai.multiplayer.GameCapabilities;
import com.michitai.multiplayer.OperationIds;

import java.io.IOException;
import java.util.LinkedHashMap;
import java.util.Map;

/**
 * Backend Logic gameplay client (API 5.08 / 5.11).
 * Never transmits X-Api-Private-Token or runner credentials.
 */
public final class LogicClient {
    private LogicClient() {}

    @JsonIgnoreProperties(ignoreUnknown = true)
    public static class LogicResponse extends ApiResponse {
        public String code;
        public String name;
        @JsonProperty("operation_id") public String operationId;
        public String status;
        public int contract;
        public int generation;
        @JsonProperty("release_id") public String releaseId;
        public Map<String, Integer> versions;
        public Map<String, Object> data;
        public boolean replayed;
        public boolean charged;
        @JsonProperty("charge_units") public int chargeUnits;
        @JsonProperty("charge_period") public String chargePeriod;
        @JsonProperty("retry_after") public int retryAfter;

        @JsonIgnore
        public boolean isStaleContract() {
            return getHttpStatus() == 409 && ("stale_contract".equals(code) || "stale_contract".equals(getError()));
        }

        @JsonIgnore
        public boolean isVersionConflict() {
            return getHttpStatus() == 409 && ("version_conflict".equals(code) || "version_conflict".equals(getError()));
        }

        @JsonIgnore
        public boolean isDirectAccessDisabled() {
            return getHttpStatus() == 403 && ("direct_access_disabled".equals(code) || "direct_access_disabled".equals(getError()));
        }

        @JsonIgnore
        public boolean isWrongHome() {
            return getHttpStatus() == 421 || "wrong_home".equals(code) || "wrong_home".equals(getError());
        }

        @JsonIgnore
        public boolean shouldBackoff() {
            return getHttpStatus() == 429 || getHttpStatus() == 503;
        }
    }

    @JsonIgnoreProperties(ignoreUnknown = true)
    public static class PlatformDvsStatusResponse extends ApiResponse {
        public String code;
        @JsonProperty("match_id") public String matchId;
        public String status;
        public String reason;
        @JsonProperty("decided_ms") public Long decidedMs;
        @JsonProperty("dispatch_state") public String dispatchState;
        @JsonProperty("effect_state") public String effectState;
        @JsonProperty("protected_writes") public int protectedWrites;
    }

    public static GameCapabilities getCapabilities(Client client) throws IOException {
        return client.getCapabilities();
    }

    public static LogicResponse query(Client client, String playerToken, String name, int contract,
                                      Map<String, Object> input) throws IOException {
        Map<String, Object> body = new LinkedHashMap<>();
        body.put("name", name);
        body.put("contract", contract);
        body.put("input", input != null ? input : Map.of());
        return client.send("POST", client.url("/api/module/logic/query"), body, LogicResponse.class, playerToken, false);
    }

    public static LogicResponse command(Client client, String playerToken, String name, int contract,
                                        String operationId, Map<String, Integer> expected,
                                        Map<String, Object> input) throws IOException {
        Map<String, Object> body = new LinkedHashMap<>();
        body.put("name", name);
        body.put("contract", contract);
        body.put("operation_id", OperationIds.resolve(operationId));
        if (expected != null) {
            body.put("expected", expected);
        }
        body.put("input", input != null ? input : Map.of());
        return client.send("POST", client.url("/api/module/logic/command"), body, LogicResponse.class, playerToken, false);
    }

    public static LogicResponse status(Client client, String playerToken, String operationId) throws IOException {
        Map<String, Object> body = new LinkedHashMap<>();
        body.put("operation_id", operationId);
        return client.send("POST", client.url("/api/module/logic/status"), body, LogicResponse.class, playerToken, false);
    }

    public static PlatformDvsStatusResponse platformDvsStatus(Client client, String playerToken,
                                                              String matchId, String environment) throws IOException {
        Map<String, Object> body = new LinkedHashMap<>();
        body.put("action", "platform_status");
        body.put("match_id", matchId);
        body.put("environment", (environment == null || environment.isEmpty()) ? "production" : environment);
        return client.send("POST", client.url("/api/module/dvs"), body, PlatformDvsStatusResponse.class, playerToken, false);
    }
}
