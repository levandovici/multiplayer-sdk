using Michitai.Multiplayer.Module.LiveOps;
using System.Collections.Generic;
using System.Net.Http;
using System.Threading;
using System.Threading.Tasks;

namespace Michitai.Multiplayer.Module.Growth
{
    /// <summary>Player-safe growth referral helpers.</summary>
    public static class Growth
    {
        private const string Endpoint = "/api/module/growth";
        private static string Env(string? environment) => string.IsNullOrEmpty(environment) ? "production" : environment!;

        /// <summary>Mint or return the player's stable referral code for a program.</summary>
        public static Task<ReferralCodeResponse> MintCodeAsync(Client client, string playerToken, string programId,
            string environment = "production", CancellationToken ct = default)
        {
            var body = new Dictionary<string, object?> { ["environment"] = Env(environment), ["program_id"] = programId };
            return client.Send<ReferralCodeResponse>(HttpMethod.Post, client.Url(Endpoint + "/codes"), body, ct, playerToken: playerToken);
        }

        /// <summary>Record one referral attribution. Replays preserve the original attribution.</summary>
        public static Task<ReferralClaimResponse> ClaimReferralAsync(Client client, string playerToken, string code,
            string environment = "production", CancellationToken ct = default)
        {
            var body = new Dictionary<string, object?> { ["environment"] = Env(environment), ["code"] = code };
            return client.Send<ReferralClaimResponse>(HttpMethod.Post, client.Url(Endpoint + "/referrals"), body, ct, playerToken: playerToken);
        }

        // Publisher tools only (requires private API token).
        public static Task<Client.JsonResponse> CreateProgramAsync(Client client, string json, CancellationToken ct = default)
            => client.Send<Client.JsonResponse>(HttpMethod.Post, client.Url(Endpoint + "/programs"), ct: ct, includePrivateToken: true, rawJson: json);

        public static Task<Client.JsonResponse> ListProgramsAsync(Client client, string json, CancellationToken ct = default)
            => client.Send<Client.JsonResponse>(HttpMethod.Post, client.Url(Endpoint + "/programs/list"), ct: ct, includePrivateToken: true, rawJson: json);
    }
}
