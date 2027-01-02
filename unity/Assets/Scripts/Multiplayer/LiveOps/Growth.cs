using System;
using System.Net.Http;
using System.Threading;
using System.Threading.Tasks;

namespace Michitai.Multiplayer.LiveOps
{
    /// <summary>Player-safe growth referral helpers.</summary>
    public static class Growth
    {
        [Serializable] private class CodeRequest { public string environment; public string program_id; }
        [Serializable] private class ClaimRequest { public string environment; public string code; }

        private static string Env(string environment) => string.IsNullOrEmpty(environment) ? "production" : environment;

        /// <summary>Mint or return the player's stable referral code for a program.</summary>
        public static Task<ReferralCodeResponse> MintCodeAsync(Client client, string playerToken, string programId,
            string environment = "production", CancellationToken ct = default)
        {
            var body = new CodeRequest { environment = Env(environment), program_id = programId };
            return client.Send<ReferralCodeResponse>(HttpMethod.Post, client.Url("/api/module/growth/codes"), body, ct, playerToken: playerToken);
        }

        /// <summary>Record one referral attribution. Replays preserve the original attribution.</summary>
        public static Task<ReferralClaimResponse> ClaimReferralAsync(Client client, string playerToken, string code,
            string environment = "production", CancellationToken ct = default)
        {
            var body = new ClaimRequest { environment = Env(environment), code = code };
            return client.Send<ReferralClaimResponse>(HttpMethod.Post, client.Url("/api/module/growth/referrals"), body, ct, playerToken: playerToken);
        }
    }
}
