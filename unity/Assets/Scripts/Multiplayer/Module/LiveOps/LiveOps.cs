using System;
using System.Collections.Generic;
using System.Net.Http;
using System.Threading;
using System.Threading.Tasks;

namespace Michitai.Multiplayer.Module.LiveOps
{
    /// <summary>
    /// Player-safe LiveOps API helpers. Owner/private-key automation is available
    /// in the JavaScript and Python server-side SDKs; shipped game clients should
    /// never contain the private key.
    /// </summary>
    public static class LiveOps
    {
        [Serializable] private class TriggerRequest { public string environment; public string campaign_id; }
        [Serializable] private class OptOutRequest { public bool opt_out; }
        [Serializable] private class EnvironmentRequest { public string environment; }

        private static string Env(string environment) => string.IsNullOrEmpty(environment) ? "production" : environment;
        private static string Q(string value) => Uri.EscapeDataString(value);

        /// <summary>Raw published config read. etag is sent as If-None-Match.</summary>
        public static Task<LiveOpsConfigResponse> FetchConfigAsync(Client client, string environment = "production",
            int? revision = null, string etag = null, CancellationToken ct = default)
        {
            var query = "&environment=" + Q(Env(environment));
            if (revision.HasValue) query += "&revision=" + revision.Value;
            var headers = etag != null ? new Dictionary<string, string> { ["If-None-Match"] = etag } : null;
            return client.Send<LiveOpsConfigResponse>(HttpMethod.Get, client.Url("/api/module/liveops/config", query), null, ct, extraHeaders: headers);
        }

        /// <summary>Raw event schedule read. Event ETags cover schedule state.</summary>
        public static Task<LiveOpsEventsResponse> FetchEventsAsync(Client client, string environment = "production",
            int? revision = null, string etag = null, CancellationToken ct = default)
        {
            var query = "&environment=" + Q(Env(environment));
            if (revision.HasValue) query += "&revision=" + revision.Value;
            var headers = etag != null ? new Dictionary<string, string> { ["If-None-Match"] = etag } : null;
            return client.Send<LiveOpsEventsResponse>(HttpMethod.Get, client.Url("/liveops/events", query), null, ct, extraHeaders: headers);
        }

        /// <summary>Fetch eligible active campaigns. Fetching records exposure, so cache the result in game code.</summary>
        public static Task<PlayerCampaignsResponse> PlayerCampaignsAsync(Client client, string playerToken,
            string environment = "production", CancellationToken ct = default)
        {
            return client.Send<PlayerCampaignsResponse>(HttpMethod.Get,
                client.Url("/api/module/liveops/player/campaigns", "&environment=" + Q(Env(environment))), null, ct, playerToken: playerToken);
        }

        /// <summary>Report a campaign trigger; replays are deduplicated server-side.</summary>
        public static Task<CampaignTriggerResponse> TriggerCampaignAsync(Client client, string playerToken, string campaignId,
            string environment = "production", CancellationToken ct = default)
        {
            var body = new TriggerRequest { environment = Env(environment), campaign_id = campaignId };
            return client.Send<CampaignTriggerResponse>(HttpMethod.Post, client.Url("/api/module/liveops/player/campaigns/trigger"), body, ct, playerToken: playerToken);
        }

        /// <summary>Set or clear the player's all-campaign opt-out.</summary>
        public static Task<CampaignOptOutResponse> SetCampaignOptOutAsync(Client client, string playerToken, bool optOut, CancellationToken ct = default)
        {
            return client.Send<CampaignOptOutResponse>(HttpMethod.Post, client.Url("/api/module/liveops/player/campaigns/optout"), new OptOutRequest { opt_out = optOut }, ct, playerToken: playerToken);
        }

        /// <summary>Claim a reward; same-period replay never grants twice.</summary>
        public static Task<RewardClaimResponse> ClaimRewardAsync(Client client, string playerToken, string rewardId,
            string environment = "production", CancellationToken ct = default)
        {
            return client.Send<RewardClaimResponse>(HttpMethod.Post,
                client.Url("/api/module/liveops/rewards/" + Q(rewardId) + "/claim"), new EnvironmentRequest { environment = Env(environment) }, ct, playerToken: playerToken);
        }

        // Publisher tools only (requires private API token).
        public static Task<Client.JsonResponse> CreateCampaignAsync(Client client, string json, CancellationToken ct = default)
            => client.Send<Client.JsonResponse>(HttpMethod.Post, client.Url("/api/module/liveops/campaigns"), ct: ct, includePrivateToken: true, rawJson: json);

        public static Task<Client.JsonResponse> ListCampaignsAsync(Client client, string json, CancellationToken ct = default)
            => client.Send<Client.JsonResponse>(HttpMethod.Post, client.Url("/api/module/liveops/campaigns/list"), ct: ct, includePrivateToken: true, rawJson: json);

        public static Task<Client.JsonResponse> CompareCampaignOutcomesAsync(Client client, string json, CancellationToken ct = default)
            => client.Send<Client.JsonResponse>(HttpMethod.Post, client.Url("/api/module/liveops/campaigns/outcomes"), ct: ct, includePrivateToken: true, rawJson: json);

        public static Task<Client.JsonResponse> TransitionCampaignAsync(Client client, string json, CancellationToken ct = default)
            => client.Send<Client.JsonResponse>(HttpMethod.Post, client.Url("/api/module/liveops/campaigns/transition"), ct: ct, includePrivateToken: true, rawJson: json);

        public static Task<Client.JsonResponse> UpdateCampaignAsync(Client client, string json, CancellationToken ct = default)
            => client.Send<Client.JsonResponse>(HttpMethod.Post, client.Url("/api/module/liveops/campaigns/update"), ct: ct, includePrivateToken: true, rawJson: json);

        public static Task<Client.JsonResponse> CreateDraftAsync(Client client, string json, CancellationToken ct = default)
            => client.Send<Client.JsonResponse>(HttpMethod.Post, client.Url("/api/module/liveops/config/draft"), ct: ct, includePrivateToken: true, rawJson: json);

        public static Task<Client.JsonResponse> PreviewConfigAsync(Client client, string json, CancellationToken ct = default)
            => client.Send<Client.JsonResponse>(HttpMethod.Post, client.Url("/api/module/liveops/config/preview"), ct: ct, includePrivateToken: true, rawJson: json);

        public static Task<Client.JsonResponse> PublishConfigAsync(Client client, string json, CancellationToken ct = default)
            => client.Send<Client.JsonResponse>(HttpMethod.Post, client.Url("/api/module/liveops/config/publish"), ct: ct, includePrivateToken: true, rawJson: json);

        public static Task<Client.JsonResponse> ListRevisionsAsync(Client client, string json, CancellationToken ct = default)
            => client.Send<Client.JsonResponse>(HttpMethod.Post, client.Url("/api/module/liveops/config/revisions"), ct: ct, includePrivateToken: true, rawJson: json);

        public static Task<Client.JsonResponse> RollbackConfigAsync(Client client, string json, CancellationToken ct = default)
            => client.Send<Client.JsonResponse>(HttpMethod.Post, client.Url("/api/module/liveops/config/rollback"), ct: ct, includePrivateToken: true, rawJson: json);

        public static Task<Client.JsonResponse> CreateRewardAsync(Client client, string json, CancellationToken ct = default)
            => client.Send<Client.JsonResponse>(HttpMethod.Post, client.Url("/api/module/liveops/rewards"), ct: ct, includePrivateToken: true, rawJson: json);

        public static Task<Client.JsonResponse> ListRewardsAsync(Client client, string json, CancellationToken ct = default)
            => client.Send<Client.JsonResponse>(HttpMethod.Post, client.Url("/api/module/liveops/rewards/list"), ct: ct, includePrivateToken: true, rawJson: json);
    }
}
