package com.michitai.multiplayer.module.realtime;

import com.michitai.multiplayer.Client;
import java.io.IOException;

/** Raw JSON helpers for MRE room admission and connect tickets. */
public final class MreApi {
    private MreApi() {}

    public static Client.JsonResponse createRoom(Client client, String playerToken, Object body) throws IOException {
        return client.send("POST", client.url("module/net.php/create"), body, Client.JsonResponse.class, playerToken, false);
    }

    public static Client.JsonResponse joinRoom(Client client, String playerToken, Object body) throws IOException {
        return client.send("POST", client.url("module/net.php/join"), body, Client.JsonResponse.class, playerToken, false);
    }

    public static Client.JsonResponse issueConnectTicket(Client client, String playerToken, Object body) throws IOException {
        return client.send("POST", client.url("module/net.php/ticket"), body, Client.JsonResponse.class, playerToken, false);
    }
}
