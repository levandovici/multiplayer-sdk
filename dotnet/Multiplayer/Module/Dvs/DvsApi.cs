using System.Net.Http;
using System.Threading;
using System.Threading.Tasks;

namespace Michitai.Multiplayer.Module.Dvs
{
    /// <summary>Raw JSON helpers for the DVS coordinator and manifest administration endpoints.</summary>
    public static class DvsApi
    {
        public static Task<Client.JsonResponse> SendAsync(Client client, string json, string? playerToken = null, CancellationToken ct = default)
            => client.Send<Client.JsonResponse>(HttpMethod.Post, client.Url("/api/module/dvs"), ct: ct, playerToken: playerToken, rawJson: json);

        // Publisher tools only (requires private API token).
        public static Task<Client.JsonResponse> ManageManifestAsync(Client client, string json, CancellationToken ct = default)
            => client.Send<Client.JsonResponse>(HttpMethod.Post, client.Url("/api/module/dvs/manifest"), ct: ct, includePrivateToken: true, rawJson: json);
    }
}
