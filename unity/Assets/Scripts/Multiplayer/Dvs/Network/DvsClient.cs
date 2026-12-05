using System;
using System.Globalization;
using System.IO;
using System.Net.Http;
using System.Threading;
using System.Threading.Tasks;
using Michitai.Multiplayer.Dvs.Samples;

namespace Michitai.Multiplayer.Dvs
{
    [Serializable]
    public sealed class DvsProgress : ApiResponse
    {
        public string provenance;
        public long revision, xp, version, verified_xp;
    }

    [Serializable]
    public sealed class DvsStatus : ApiResponse
    {
        public string status, commitment;
        public long deadline, settlement_deadline;
        public bool verification_delayed, dry_run;
        public bool IsTerminal => status == "COMMITTED" || status == "CANCELLED" || status == "EXPIRED" || status == "REJECTED" ||
            (dry_run && (status == "VERIFIED" || status == "DISPUTED"));
    }

    [Serializable] public sealed class DvsRank { public int player_id; public long xp; }
    [Serializable] internal sealed class Ranking : ApiResponse { public DvsRank[] players; }
    [Serializable] internal class ActionRequest { public string action, match; }
    [Serializable] internal sealed class CreateRequest : ActionRequest { public int[] roster; public long revision; }
    [Serializable] internal sealed class PilotCreateRequest : ActionRequest { public int[] roster; public bool timed_trial; }
    [Serializable] internal sealed class InputRequest : ActionRequest { public string id, payload; public int tick, type; }
    [Serializable] internal sealed class SubmitRequest : ActionRequest { public string transcript; }
    [Serializable] internal sealed class SaveRequest : ActionRequest { public long revision, version, xp; }
    [Serializable] internal sealed class Receipt { public string id, payload; public int sender, sequence, tick, type; }
    [Serializable] internal sealed class Capture : ApiResponse { public string seed; public Profile profile; public Receipt[] inputs; }
    [Serializable] internal sealed class Ack : ApiResponse { }

    [Serializable]
    internal sealed class Profile
    {
        internal const string Build = "8c4539042a741d9933ae6f5d4f8ff570036bc3c0ffce3d6a3e22fd46dc8061f0";
        internal const string Policy = "score-xp-roster-v1-8-of-10";
        internal const string LinkedPilot = "pilot-linked-v1-8-of-10";
        internal const string TimedPilot = "pilot-linked-timed-v1-8-of-10";
        internal static bool IsLinkedPilot(string policy) => policy == LinkedPilot || policy == TimedPilot;
        public string simulation, build, initial, policy;
        public int protocol, version, ticks, interval;
        public long revision;

        internal void Check(long expected)
        {
            if (simulation != "sample.score" || build != Build || initial != "BwAAAA==" || (expected == 0 ? !IsLinkedPilot(policy) : policy != Policy) ||
                protocol != 1 || version != 1 || ticks != 5 || interval != 2 || revision != expected || revision < 0)
                throw new InvalidDataException("Unsupported score profile or stale verification revision.");
        }
    }

    public sealed class DvsRequestException : Exception
    {
        public int StatusCode { get; }
        internal DvsRequestException(int code, string message) : base(message) { StatusCode = code; }
    }

    public enum ScoreCommand { Add = 1, Multiply = 2 }

    /// <summary>Authenticated protected XP for the node-local game and player IDs.</summary>
    public sealed class DvsClient
    {
        readonly Client client;
        readonly string token;
        public int GameId { get; }
        public int PlayerId { get; }
        public event Action<string, DvsStatus> StatusChanged;

        public DvsClient(Client client, int gameId, int playerId, string playerToken)
        {
            this.client = client ?? throw new ArgumentNullException(nameof(client));
            if (gameId <= 0 || playerId <= 0) throw new ArgumentOutOfRangeException("Expected positive game and player IDs.");
            GameId = gameId;
            PlayerId = playerId;
            token = !string.IsNullOrEmpty(playerToken) ? playerToken : throw new ArgumentException("Missing player token.");
        }

        public static async Task<DvsClient> ConnectAsync(Client client, string playerToken, CancellationToken ct = default)
        {
            var login = await Players.Players.AuthenticatePlayer<object>(client, playerToken, ct);
            if (!login.success || login.player == null) throw new DvsRequestException(login.HttpStatusCode, login.error ?? "Player login failed.");
            return new DvsClient(client, login.player.game_id, login.player.id, playerToken);
        }

        internal async Task<T> Post<T>(object request, CancellationToken ct) where T : ApiResponse, new()
        {
            var response = await client.Send<T>(HttpMethod.Post, client.Url("dvs.php"), request, ct, playerToken: token);
            if (!response.success) throw new DvsRequestException(response.HttpStatusCode, response.error ?? "DVS request failed.");
            return response;
        }

        public Task<DvsProgress> GetProgressAsync(CancellationToken ct = default) =>
            Post<DvsProgress>(new ActionRequest { action = "progress" }, ct);

        public Task<DvsProgress> SaveUnverifiedAsync(DvsProgress previous, long xp, CancellationToken ct = default)
        {
            if (previous == null) throw new ArgumentNullException(nameof(previous));
            return Post<DvsProgress>(new SaveRequest { action = "save_unverified", revision = previous.revision,
                version = previous.version, xp = xp }, ct);
        }

        public async Task<DvsRank[]> GetLeaderboardAsync(CancellationToken ct = default) =>
            (await Post<Ranking>(new ActionRequest { action = "verified_leaderboard" }, ct)).players ?? Array.Empty<DvsRank>();

        public async Task<DvsMatch> CreateAsync(Guid matchId, int[] roster, long revision, CancellationToken ct = default)
        {
            var id = matchId.ToString("D");
            var capture = await Post<Capture>(new CreateRequest { action = "create", match = id, roster = roster, revision = revision }, ct);
            return Open(id, capture, revision);
        }

        public async Task<DvsMatch> JoinAsync(Guid matchId, long revision, CancellationToken ct = default)
        {
            var id = matchId.ToString("D");
            var capture = await Post<Capture>(new ActionRequest { action = "join", match = id }, ct);
            return Open(id, capture, revision);
        }

        public Task<DvsMatch> CreateLinkedPilotAsync(Guid matchId, int[] roster, CancellationToken ct = default) =>
            CreatePilotAsync(matchId, roster, false, ct);

        public Task<DvsMatch> CreateTimedPilotAsync(Guid matchId, int[] roster, CancellationToken ct = default) =>
            CreatePilotAsync(matchId, roster, true, ct);

        async Task<DvsMatch> CreatePilotAsync(Guid matchId, int[] roster, bool timed, CancellationToken ct)
        {
            string id = matchId.ToString("D");
            var capture = await Post<Capture>(new PilotCreateRequest { action = "create", match = id, roster = roster, timed_trial = timed }, ct);
            if (capture.profile?.policy != (timed ? Profile.TimedPilot : Profile.LinkedPilot))
                throw new InvalidDataException("Coordinator did not select the requested pilot policy.");
            return Open(id, capture, 0);
        }

        DvsMatch Open(string id, Capture capture, long revision)
        {
            if (capture.profile == null) throw new InvalidDataException("Missing score profile.");
            capture.profile.Check(revision);
            if (!ulong.TryParse(capture.seed, NumberStyles.AllowHexSpecifier, CultureInfo.InvariantCulture, out ulong seed) ||
                capture.seed != seed.ToString("x16", CultureInfo.InvariantCulture))
                throw new InvalidDataException("Invalid coordinator seed.");
            return new DvsMatch(this, id, revision, seed);
        }

        public Task<DvsStatus> GetStatusAsync(Guid matchId, CancellationToken ct = default) =>
            Post<DvsStatus>(new ActionRequest { action = "status", match = matchId.ToString("D") }, ct);

        public async Task<DvsStatus> WatchAsync(Guid matchId, CancellationToken ct, int pollMilliseconds = 3000)
        {
            if (pollMilliseconds < 1000) throw new ArgumentOutOfRangeException(nameof(pollMilliseconds));
            DvsStatus last = null;
            while (true)
            {
                var next = await GetStatusAsync(matchId, ct);
                if (last == null || last.status != next.status || last.verification_delayed != next.verification_delayed)
                    StatusChanged?.Invoke(matchId.ToString("D"), next);
                if (next.IsTerminal) return next;
                last = next;
                await Task.Delay(pollMilliseconds, ct);
            }
        }
    }

    public sealed class DvsMatch
    {
        readonly DvsClient client;
        public string Id { get; }
        public long Revision { get; }
        public ulong Seed { get; }
        internal DvsMatch(DvsClient client, string id, long revision, ulong seed)
        {
            this.client = client;
            Id = id;
            Revision = revision;
            Seed = seed;
        }

        public Task StartAsync(CancellationToken ct = default) =>
            client.Post<DvsStatus>(new ActionRequest { action = "start", match = Id }, ct);

        public Task RecordAsync(Guid inputId, int tick, ScoreCommand command, int value, CancellationToken ct = default)
        {
            var payload = new CanonicalWriter();
            payload.WriteInt32(value);
            return client.Post<Ack>(new InputRequest { action = "input", match = Id, id = inputId.ToString("D"), tick = tick,
                type = (int)command, payload = Convert.ToBase64String(payload.ToArray()) }, ct);
        }

        public async Task<DvsStatus> SubmitAsync(CancellationToken ct = default)
        {
            var capture = await client.Post<Capture>(new ActionRequest { action = "inputs", match = Id }, ct);
            if (capture.profile == null || capture.inputs == null) throw new InvalidDataException("Missing score capture.");
            capture.profile.Check(Revision);
            if (capture.seed != Seed.ToString("x16", CultureInfo.InvariantCulture))
                throw new InvalidDataException("Coordinator returned a different match seed.");
            var profile = capture.profile;
            var recorder = new DvsRecorder(client.GameId.ToString(CultureInfo.InvariantCulture), Id, profile.simulation,
                profile.version, Convert.FromBase64String(profile.initial), Seed, profile.ticks, profile.interval);
            foreach (var input in capture.inputs)
                recorder.Record(new DvsCommand(input.tick, input.sequence, input.sender.ToString(CultureInfo.InvariantCulture),
                    input.type, Convert.FromBase64String(input.payload)));
            var bytes = recorder.Finish(new ScoreSimulation());
            var result = await client.Post<DvsStatus>(new SubmitRequest { action = "submit", match = Id,
                transcript = Convert.ToBase64String(bytes) }, ct);
            if (result.commitment != DvsProtocol.Hex(DvsProtocol.Hash(bytes)))
                throw new InvalidDataException("Coordinator returned a different transcript commitment.");
            return result;
        }
    }
}
