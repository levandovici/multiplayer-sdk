package com.michitai.multiplayer.module.growth;

import com.michitai.multiplayer.Client;
import com.michitai.multiplayer.module.liveops.ReferralClaimResponse;
import com.michitai.multiplayer.module.liveops.ReferralCodeResponse;

import java.io.IOException;
import java.util.HashMap;
import java.util.Map;

/** Player-safe growth referral helpers. */
public final class Growth {
    private Growth() {}

    private static String env(String environment) {
        return environment == null || environment.isEmpty() ? "production" : environment;
    }

    /** Mint or return the player's stable referral code for a program. */
    public static ReferralCodeResponse mintCode(Client client, String playerToken, String programId, String environment) throws IOException {
        Map<String, Object> body = new HashMap<>();
        body.put("environment", env(environment));
        body.put("program_id", programId);
        return client.send("POST", client.url("/api/module/growth/codes"), body, ReferralCodeResponse.class, playerToken, false);
    }

    /** Record one referral attribution. Replays preserve the original attribution. */
    public static ReferralClaimResponse claimReferral(Client client, String playerToken, String code, String environment) throws IOException {
        Map<String, Object> body = new HashMap<>();
        body.put("environment", env(environment));
        body.put("code", code);
        return client.send("POST", client.url("/api/module/growth/referrals"), body, ReferralClaimResponse.class, playerToken, false);
    }

    // Publisher tools only (requires private API token).
    public static Client.JsonResponse createProgram(Client client, Object body) throws IOException {
        return client.send("POST", client.url("/api/module/growth/programs"), body, Client.JsonResponse.class, null, true);
    }

    public static Client.JsonResponse listPrograms(Client client, Object body) throws IOException {
        return client.send("POST", client.url("/api/module/growth/programs/list"), body, Client.JsonResponse.class, null, true);
    }
}
