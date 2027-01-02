package com.michitai.multiplayer.module.dvs;

import com.michitai.multiplayer.Client;
import java.io.IOException;

/** Raw JSON helpers for the DVS coordinator and manifest administration endpoints. */
public final class Dvs {
    private Dvs() {}

    public static Client.JsonResponse send(Client client, Object body) throws IOException {
        return send(client, body, null);
    }

    public static Client.JsonResponse send(Client client, Object body, String playerToken) throws IOException {
        return client.send("POST", client.url("/api/module/dvs"), body, Client.JsonResponse.class, playerToken, false);
    }

    // Publisher tools only (requires private API token).
    public static Client.JsonResponse manageManifest(Client client, Object body) throws IOException {
        return client.send("POST", client.url("/api/module/dvs/manifest"), body, Client.JsonResponse.class, null, true);
    }
}
