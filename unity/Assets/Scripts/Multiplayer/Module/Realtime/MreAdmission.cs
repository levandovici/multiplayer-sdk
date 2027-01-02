using System;
using System.Threading;
using System.Threading.Tasks;
using UnityEngine;

namespace Michitai.Multiplayer.Module.Realtime
{
    [Flags]
    public enum MrePaths { None = 0, QuicDatagram = 1, TcpTls = 2 }

    /// <summary>Private room on a configured game home. Keep the same operation ID and party on ambiguous retries.</summary>
    public sealed class MreAdmission
    {
        [Serializable] private class Create { public string operation_id, profile; public int protocol = 1; }
        [Serializable] private sealed class Join : Create { public string room_id; }
        [Serializable] private sealed class Room { public string room_id; public uint epoch; public int protocol = 1; }
        [Serializable] private sealed class Endpoint { public string host, protocol; public int port; }
        [Serializable] private sealed class Grant { public string room_id, server_id, ticket; public uint epoch; public Endpoint endpoint; }

        public string RoomId { get; }
        public uint Epoch { get; }
        public MreProfile Profile { get; }
        private readonly Client home;
        private string address, server;
        private MreTransport transport;

        private MreAdmission(Client client, Room room, MreProfile profile)
        {
            home = client;
            RoomId = room.room_id;
            Epoch = room.epoch;
            Profile = profile;
        }

        // Call only before create. Reachability comes from trusted game policy and every peer.
        public static MreProfile Select(MrePaths allowed, MrePaths[] party, bool needsDatagrams, bool preferTcp)
        {
            if (party == null || party.Length == 0) throw new ArgumentException(nameof(party));
            foreach (var peer in party) allowed &= peer;
            bool tcp = !needsDatagrams && (allowed & MrePaths.TcpTls) != 0 && MreTransport.TcpAvailable;
            if (preferTcp && tcp) return MreProfile.TcpTls;
            if ((allowed & MrePaths.QuicDatagram) != 0 && MreTransport.Available) return MreProfile.Quic;
            if (tcp) return MreProfile.TcpTls;
            throw new TransportException(TransportError.Unsupported);
        }

        private static T Parse<T>(Client.JsonResponse response) where T : class
        {
            if (!response.success || response.HttpStatusCode != 200) throw new MreAdmissionException(response);
            return JsonUtility.FromJson<T>(response.raw_json) ?? throw new TransportException(TransportError.Protocol);
        }

        /// <summary>Pass null for roomId to create. Join using the host's selected profile.</summary>
        public static async Task<MreAdmission> EnterAsync(Client home, string player, string region,
            string operationId, MreProfile profile, string roomId = null, CancellationToken ct = default)
        {
            if (string.IsNullOrWhiteSpace(player) || string.IsNullOrWhiteSpace(operationId) || roomId == "")
                throw new ArgumentException("Missing admission identity");
            if (profile != MreProfile.Quic && profile != MreProfile.TcpTls) throw new ArgumentOutOfRangeException(nameof(profile));
            var caps = await home.GetCapabilitiesAsync(ct);
            if (!MreTransport.UseForNewMatch(true, caps, region) || (profile == MreProfile.TcpTls && !MreTransport.TcpAvailable))
                throw new TransportException(TransportError.Unsupported);
            string name = profile == MreProfile.TcpTls ? "tcp_tls" : "quic";
            var response = roomId == null
                ? await MreApi.CreateRoomAsync(home, player, JsonUtility.ToJson(new Create { operation_id = operationId, profile = name }), ct)
                : await MreApi.JoinRoomAsync(home, player, JsonUtility.ToJson(new Join { operation_id = operationId, profile = name, room_id = roomId }), ct);
            var room = Parse<Room>(response);
            if (room.room_id?.Length != 32 || room.epoch == 0 || (roomId != null && room.room_id != roomId))
                throw new TransportException(TransportError.Protocol);
            return new MreAdmission(home, room, profile);
        }

        public MreTransport Transport => transport;

        /// <summary>Pump Transport on the main thread while awaiting. Suspend before requesting a fresh resume ticket.</summary>
        public async Task ConnectAsync(string player, string trustedRootPem = null, CancellationToken ct = default)
        {
            if (string.IsNullOrWhiteSpace(player)) throw new ArgumentException(nameof(player));
            var request = new Room { room_id = RoomId, epoch = Epoch };
            var grant = Parse<Grant>(await MreApi.IssueConnectTicketAsync(home, player, JsonUtility.ToJson(request), ct));
            var ep = grant.endpoint;
            if (grant.room_id != RoomId || grant.epoch != Epoch || grant.ticket?.Length != 64 ||
                string.IsNullOrWhiteSpace(grant.server_id) || ep == null || string.IsNullOrWhiteSpace(ep.host) ||
                ep.port < 1 || ep.port > 65535 || ep.protocol != (Profile == MreProfile.TcpTls ? "mre-tcp/1" : "mre/1"))
                throw new TransportException(TransportError.Protocol);
            var target = (ep.host.Contains(":") ? "[" + ep.host + "]" : ep.host) + ":" + ep.port;
            if (transport == null)
            {
                server = grant.server_id;
                address = target;
                transport = new MreTransport(address, RoomId, server, Epoch, Profile, trustedRootPem);
            }
            if (address != target || server != grant.server_id) throw new TransportException(TransportError.StateLost);
            if (transport.Admitted) await transport.ResumeAsync(grant.ticket, ct);
            else await transport.ConnectAsync(grant.ticket, ct);
        }
    }

    public sealed class MreAdmissionException : Exception
    {
        public Client.JsonResponse Response { get; }
        internal MreAdmissionException(Client.JsonResponse response) : base("MRE admission failed (HTTP " + response.HttpStatusCode + ")")
        { Response = response; }
    }
}
