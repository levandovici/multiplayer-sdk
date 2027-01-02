package com.michitai.multiplayer.module.saves;

import com.fasterxml.jackson.databind.JsonNode;
import com.michitai.multiplayer.Client;

import java.io.IOException;
import java.util.HashMap;
import java.util.Map;

/**
 * Conditional per-player cloud-save helpers. Writes are deliberately split
 * into create and update so one device cannot overwrite another silently.
 */
public final class Saves {
    private Saves() {}

    private static final String ENDPOINT = "/api/module/saves";

    private static int slot(int slot) {
        if (slot < 0 || slot > 7) {
            throw new IllegalArgumentException("save slot must be an integer from 0 through 7");
        }
        return slot;
    }

    private static String document(Object payload) {
        if (payload == null) {
            throw new IllegalArgumentException("save payload must be one valid JSON object");
        }
        String json;
        try {
            json = payload instanceof String ? (String) payload : Client.JSON_MAPPER.writeValueAsString(payload);
            JsonNode parsed = Client.JSON_MAPPER.readTree(json);
            if (parsed == null || !parsed.isObject()) {
                throw new IllegalArgumentException("save payload must be one valid JSON object");
            }
        } catch (IOException ex) {
            throw new IllegalArgumentException("save payload must be one valid JSON object", ex);
        }
        return json;
    }

    private static String etag(String etag) {
        if (etag == null || etag.length() < 2 || !etag.startsWith("\"") || !etag.endsWith("\"")) {
            throw new IllegalArgumentException("update requires the complete quoted ETag returned by the server");
        }
        return etag;
    }

    /** Read one slot. An absent save is HTTP 404, while transport/JSON failures still throw IOException. */
    public static PlayerSaveResponse get(Client client, String playerToken, int slot) throws IOException {
        return client.send("GET", client.url(ENDPOINT + "/" + slot(slot)), null, PlayerSaveResponse.class, playerToken, false);
    }

    /**
     * Create a slot only while it is absent (If-None-Match: *). Pass an exact
     * JSON object string for the lossless large-integer path; other objects are
     * serialized by Jackson.
     */
    public static PlayerSaveResponse create(Client client, String playerToken, int slot, Object payload) throws IOException {
        Map<String, String> headers = new HashMap<>();
        headers.put("If-None-Match", "*");
        return write(client, playerToken, slot, payload, headers);
    }

    /**
     * Replace a slot only when the complete quoted ETag is still current.
     * HTTP 412 sets isVersionConflict; read and reconcile before retrying.
     */
    public static PlayerSaveResponse update(Client client, String playerToken, int slot, Object payload, String etag) throws IOException {
        Map<String, String> headers = new HashMap<>();
        headers.put("If-Match", etag(etag));
        return write(client, playerToken, slot, payload, headers);
    }

    private static PlayerSaveResponse write(Client client, String playerToken, int slot, Object payload,
                                            Map<String, String> precondition) throws IOException {
        return client.send("PUT", client.url(ENDPOINT + "/" + slot(slot)), null, PlayerSaveResponse.class,
            playerToken, false, precondition, document(payload));
    }
}
