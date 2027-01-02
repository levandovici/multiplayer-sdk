package com.michitai.multiplayer.liveops;

import com.michitai.multiplayer.Client;

import java.io.IOException;
import java.net.URLEncoder;
import java.nio.charset.StandardCharsets;
import java.util.HashMap;
import java.util.Map;

/**
 * Player-safe LiveOps API helpers. Owner/private-key automation is available
 * in the JavaScript and Python server-side SDKs; shipped game clients should
 * never contain the private key.
 */
public final class LiveOps {
    private LiveOps() {}

    private static String env(String environment) {
        return environment == null || environment.isEmpty() ? "production" : environment;
    }

    private static String q(String value) {
        return URLEncoder.encode(value, StandardCharsets.UTF_8).replace("+", "%20");
    }

    private static Map<String, String> etagHeader(String etag) {
        if (etag == null) return null;
        Map<String, String> headers = new HashMap<>();
        headers.put("If-None-Match", etag);
        return headers;
    }

    /** Raw published config read. etag is sent as If-None-Match. */
    public static LiveOpsConfigResponse fetchConfig(Client client, String environment, Integer revision, String etag) throws IOException {
        String query = "&environment=" + q(env(environment));
        if (revision != null) query += "&revision=" + revision;
        return client.send("GET", client.url("/api/module/liveops/config", query), null, LiveOpsConfigResponse.class,
            null, false, etagHeader(etag));
    }

    /** Raw event schedule read. Event ETags cover schedule state. */
    public static LiveOpsEventsResponse fetchEvents(Client client, String environment, Integer revision, String etag) throws IOException {
        String query = "&environment=" + q(env(environment));
        if (revision != null) query += "&revision=" + revision;
        return client.send("GET", client.url("/liveops/events", query), null, LiveOpsEventsResponse.class,
            null, false, etagHeader(etag));
    }

    /** Fetch eligible active campaigns. Fetching records exposure, so cache the result in game code. */
    public static PlayerCampaignsResponse playerCampaigns(Client client, String playerToken, String environment) throws IOException {
        return client.send("GET", client.url("/api/module/liveops/player/campaigns", "&environment=" + q(env(environment))),
            null, PlayerCampaignsResponse.class, playerToken, false);
    }

    /** Report a campaign trigger; replays are deduplicated server-side. */
    public static CampaignTriggerResponse triggerCampaign(Client client, String playerToken, String campaignId, String environment) throws IOException {
        Map<String, Object> body = new HashMap<>();
        body.put("environment", env(environment));
        body.put("campaign_id", campaignId);
        return client.send("POST", client.url("/api/module/liveops/player/campaigns/trigger"), body, CampaignTriggerResponse.class, playerToken, false);
    }

    /** Set or clear the player's all-campaign opt-out. */
    public static CampaignOptOutResponse setCampaignOptOut(Client client, String playerToken, boolean optOut) throws IOException {
        Map<String, Object> body = new HashMap<>();
        body.put("opt_out", optOut);
        return client.send("POST", client.url("/api/module/liveops/player/campaigns/optout"), body, CampaignOptOutResponse.class, playerToken, false);
    }

    /** Claim a reward; same-period replay never grants twice. */
    public static RewardClaimResponse claimReward(Client client, String playerToken, String rewardId, String environment) throws IOException {
        Map<String, Object> body = new HashMap<>();
        body.put("environment", env(environment));
        return client.send("POST", client.url("/api/module/liveops/rewards/" + q(rewardId) + "/claim"), body, RewardClaimResponse.class, playerToken, false);
    }
}
