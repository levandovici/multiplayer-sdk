using System;
using System.Collections.Generic;
using System.Net.Http;
using System.Threading;
using System.Threading.Tasks;

namespace Michitai.Multiplayer.LiveOps
{
    /// <summary>
    /// Player-safe LiveOps API helpers. Owner/private-key automation is available
    /// in the JavaScript and Python server-side SDKs; shipped game clients should
    /// never contain the private key.
    /// </summary>
    public static class LiveOps
    {
        private const string Endpoint = "/api/module/liveops";

        private static string Env(string? environment) => string.IsNullOrEmpty(environment) ? "production" : environment!;
        private static string Q(string value) => Uri.EscapeDataString(value);

        /// <summary>Raw published config read. <paramref name="etag"/> is sent as If-None-Match.</summary>
        public static Task<LiveOpsConfigResponse> FetchConfigAsync(Client client, string environment = "production",
            int? revision = null, string? etag = null, CancellationToken ct = default)
        {
            string query = "&environment=" + Q(Env(environment));
            if (revision.HasValue) query += "&revision=" + revision.Value;
            var headers = etag != null ? new Dictionary<string, string> { ["If-None-Match"] = etag } : null;
            return client.Send<LiveOpsConfigResponse>(HttpMethod.Get, client.Url(Endpoint + "/config", query), null, ct, extraHeaders: headers);
        }

        /// <summary>Raw event schedule read. Event ETags cover schedule state.</summary>
        public static Task<LiveOpsEventsResponse> FetchEventsAsync(Client client, string environment = "production",
            int? revision = null, string? etag = null, CancellationToken ct = default)
        {
            string query = "&environment=" + Q(Env(environment));
            if (revision.HasValue) query += "&revision=" + revision.Value;
            var headers = etag != null ? new Dictionary<string, string> { ["If-None-Match"] = etag } : null;
            return client.Send<LiveOpsEventsResponse>(HttpMethod.Get, client.Url(Endpoint + "/events", query), null, ct, extraHeaders: headers);
        }

        /// <summary>Fetch eligible active campaigns. Fetching records exposure, so cache the result in game code.</summary>
        public static Task<PlayerCampaignsResponse> PlayerCampaignsAsync(Client client, string playerToken,
            string environment = "production", CancellationToken ct = default)
        {
            return client.Send<PlayerCampaignsResponse>(HttpMethod.Get,
                client.Url(Endpoint + "/player/campaigns", "&environment=" + Q(Env(environment))), null, ct, playerToken: playerToken);
        }

        /// <summary>Report a campaign trigger; replays are deduplicated server-side.</summary>
        public static Task<CampaignTriggerResponse> TriggerCampaignAsync(Client client, string playerToken, string campaignId,
            string environment = "production", CancellationToken ct = default)
        {
            var body = new Dictionary<string, object?> { ["environment"] = Env(environment), ["campaign_id"] = campaignId };
            return client.Send<CampaignTriggerResponse>(HttpMethod.Post, client.Url(Endpoint + "/player/campaigns/trigger"), body, ct, playerToken: playerToken);
        }

        /// <summary>Set or clear the player's all-campaign opt-out.</summary>
        public static Task<CampaignOptOutResponse> SetCampaignOptOutAsync(Client client, string playerToken, bool optOut, CancellationToken ct = default)
        {
            var body = new Dictionary<string, object?> { ["opt_out"] = optOut };
            return client.Send<CampaignOptOutResponse>(HttpMethod.Post, client.Url(Endpoint + "/player/campaigns/optout"), body, ct, playerToken: playerToken);
        }

        /// <summary>Claim a reward; same-period replay never grants twice.</summary>
        public static Task<RewardClaimResponse> ClaimRewardAsync(Client client, string playerToken, string rewardId,
            string environment = "production", CancellationToken ct = default)
        {
            var body = new Dictionary<string, object?> { ["environment"] = Env(environment) };
            return client.Send<RewardClaimResponse>(HttpMethod.Post,
                client.Url(Endpoint + "/rewards/" + Q(rewardId) + "/claim"), body, ct, playerToken: playerToken);
        }
    }
}
