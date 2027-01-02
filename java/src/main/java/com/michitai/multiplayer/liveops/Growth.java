package com.michitai.multiplayer.liveops;

import com.michitai.multiplayer.Client;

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
}
