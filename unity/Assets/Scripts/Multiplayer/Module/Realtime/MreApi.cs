using System.Net.Http;
using System.Threading;
using System.Threading.Tasks;

namespace Michitai.Multiplayer.Module.Realtime
{
    /// <summary>Raw JSON helpers for MRE room admission and connect tickets.</summary>
    public static class MreApi
    {
        public static Task<Client.JsonResponse> CreateRoomAsync(Client client, string playerToken, string json, CancellationToken ct = default)
            => client.Send<Client.JsonResponse>(HttpMethod.Post, client.Url("module/net.php/create"), ct: ct, playerToken: playerToken, rawJson: json);

        public static Task<Client.JsonResponse> JoinRoomAsync(Client client, string playerToken, string json, CancellationToken ct = default)
            => client.Send<Client.JsonResponse>(HttpMethod.Post, client.Url("module/net.php/join"), ct: ct, playerToken: playerToken, rawJson: json);

        public static Task<Client.JsonResponse> IssueConnectTicketAsync(Client client, string playerToken, string json, CancellationToken ct = default)
            => client.Send<Client.JsonResponse>(HttpMethod.Post, client.Url("module/net.php/ticket"), ct: ct, playerToken: playerToken, rawJson: json);
    }
}
