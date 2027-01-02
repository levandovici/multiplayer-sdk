using System;
using System.Globalization;
using System.IO;
using System.Net.Http;
using System.Threading;
using System.Threading.Tasks;
using Michitai.Multiplayer.Module.Dvs.Samples;

namespace Michitai.Multiplayer.Module.Dvs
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
    [Serializable] internal sealed class ManifestCreateRequest : ActionRequest { public int[] roster; public long revision; public string digest, initial; }
    [Serializable] internal sealed class ManifestTargetCreateRequest : ActionRequest { public int[] roster; public long revision, generation; public string digest, initial, target; }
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
        public string simulation, build, initial, policy, digest, target;
        public int protocol, version, ticks, interval;
        public long revision, generation;

        internal void Check(long expected)
        {
            if (simulation != "sample.score" || build != Build || initial != "BwAAAA==" || (expected == 0 ? !IsLinkedPilot(policy) : policy != Policy) ||
                protocol != 1 || version != 1 || ticks != 5 || interval != 2 || revision != expected || revision < 0)
                throw new InvalidDataException("Unsupported score profile or stale verification revision.");
        }

        internal void CheckManifest(DvsManifestBinding binding)
        {
            var manifest = binding.Info.Manifest;
            if (simulation != manifest.simulation || version != manifest.version || build != manifest.build || protocol != manifest.protocol ||
                policy != manifest.policy || digest != binding.Info.Digest || revision != binding.Info.Revision || ticks != manifest.limits.ticks ||
                interval != manifest.limits.interval || (target ?? "") != (binding.Info.Target ?? "") ||
                (target == null ? 0 : generation) != (binding.Info.Target == null ? 0 : binding.Info.Generation))
                throw new InvalidDataException("Coordinator returned a different manifest profile.");
            DvsManifest.CheckInt32Record(Convert.FromBase64String(initial ?? ""), manifest.initial, "initial state");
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
        public DvsManifestBinding ManifestBinding { get; }
        public event Action<string, DvsStatus> StatusChanged;

        public DvsClient(Client client, int gameId, int playerId, string playerToken)
            : this(client, gameId, playerId, playerToken, null) { }

        public DvsClient(Client client, int gameId, int playerId, string playerToken, DvsManifestBinding manifestBinding)
        {
            this.client = client ?? throw new ArgumentNullException(nameof(client));
            if (gameId <= 0 || playerId <= 0) throw new ArgumentOutOfRangeException("Expected positive game and player IDs.");
            GameId = gameId;
            PlayerId = playerId;
            ManifestBinding = manifestBinding;
            token = !string.IsNullOrEmpty(playerToken) ? playerToken : throw new ArgumentException("Missing player token.");
        }

        public static async Task<DvsClient> ConnectAsync(Client client, string playerToken, CancellationToken ct = default) =>
            await ConnectAsync(client, playerToken, null, ct);

        public static async Task<DvsClient> ConnectAsync(Client client, string playerToken, DvsManifestBinding manifestBinding, CancellationToken ct = default)
        {
            var login = await Michitai.Multiplayer.Core.Players.Players.AuthenticatePlayer<object>(client, playerToken, ct);
            if (!login.success || login.player == null) throw new DvsRequestException(login.HttpStatusCode, login.error ?? "Player login failed.");
            return new DvsClient(client, login.player.game_id, login.player.id, playerToken, manifestBinding);
        }

        internal async Task<T> Post<T>(object request, CancellationToken ct) where T : ApiResponse, new()
        {
            var response = await client.Send<T>(HttpMethod.Post, client.Url("/api/module/dvs"), request, ct, playerToken: token);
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

        DvsManifestBinding RequireBinding()
        {
            if (ManifestBinding == null) throw new InvalidOperationException("This DVS client has no manifest binding.");
            return ManifestBinding;
        }

        /// <summary>Create an outcome-only match pinned to this client's installed manifest binding.</summary>
        public async Task<DvsMatch> CreateManifestAsync(Guid matchId, int[] roster, int[] initialValues, CancellationToken ct = default)
        {
            var binding = RequireBinding();
            var manifest = binding.Info.Manifest;
            byte[] initialState = DvsManifest.EncodeInt32Record(manifest.initial, initialValues);
            string id = matchId.ToString("D"), initial = Convert.ToBase64String(initialState);
            object request = binding.Info.Target == null
                ? (object)new ManifestCreateRequest { action = "create", match = id, roster = roster, revision = binding.Info.Revision,
                    digest = binding.Info.Digest, initial = initial }
                : new ManifestTargetCreateRequest { action = "create", match = id, roster = roster, revision = binding.Info.Revision,
                    digest = binding.Info.Digest, initial = initial, target = binding.Info.Target, generation = binding.Info.Generation };
            var capture = await Post<Capture>(request, ct);
            return OpenManifest(id, capture, binding);
        }

        /// <summary>Join a manifest-pinned match and validate the frozen server profile against the installed implementation.</summary>
        public async Task<DvsMatch> JoinManifestAsync(Guid matchId, CancellationToken ct = default)
        {
            var binding = RequireBinding();
            string id = matchId.ToString("D");
            var capture = await Post<Capture>(new ActionRequest { action = "join", match = id }, ct);
            return OpenManifest(id, capture, binding);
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

        DvsMatch OpenManifest(string id, Capture capture, DvsManifestBinding binding)
        {
            if (capture.profile == null) throw new InvalidDataException("Missing manifest profile.");
            capture.profile.CheckManifest(binding);
            if (!ulong.TryParse(capture.seed, NumberStyles.AllowHexSpecifier, CultureInfo.InvariantCulture, out ulong seed) ||
                capture.seed != seed.ToString("x16", CultureInfo.InvariantCulture))
                throw new InvalidDataException("Invalid coordinator seed.");
            return new DvsMatch(this, id, binding, seed);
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
        public DvsManifestBinding ManifestBinding { get; }
        internal DvsMatch(DvsClient client, string id, long revision, ulong seed)
        {
            this.client = client;
            Id = id;
            Revision = revision;
            Seed = seed;
        }
        internal DvsMatch(DvsClient client, string id, DvsManifestBinding binding, ulong seed)
        {
            this.client = client;
            Id = id;
            ManifestBinding = binding ?? throw new ArgumentNullException(nameof(binding));
            Revision = binding.Info.Revision;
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

        /// <summary>Record one manifest command; values exactly follow the declared ordered i32 schema.</summary>
        public Task RecordManifestAsync(Guid inputId, int tick, int commandId, int[] values, CancellationToken ct = default)
        {
            if (ManifestBinding == null) throw new InvalidOperationException("This match has no manifest binding.");
            var command = Array.Find(ManifestBinding.Info.Manifest.commands, candidate => candidate.id == commandId);
            if (command == null) throw new ArgumentException("Unknown manifest command.", nameof(commandId));
            byte[] payload = DvsManifest.EncodeInt32Record(command.fields, values);
            return client.Post<Ack>(new InputRequest { action = "input", match = Id, id = inputId.ToString("D"), tick = tick,
                type = commandId, payload = Convert.ToBase64String(payload) }, ct);
        }

        public async Task<DvsStatus> SubmitAsync(CancellationToken ct = default)
        {
            var capture = await client.Post<Capture>(new ActionRequest { action = "inputs", match = Id }, ct);
            if (capture.profile == null || capture.inputs == null) throw new InvalidDataException("Missing score capture.");
            if (ManifestBinding == null) capture.profile.Check(Revision);
            else capture.profile.CheckManifest(ManifestBinding);
            if (capture.seed != Seed.ToString("x16", CultureInfo.InvariantCulture))
                throw new InvalidDataException("Coordinator returned a different match seed.");
            var profile = capture.profile;
            byte[] initial = Convert.FromBase64String(profile.initial);
            string game = client.GameId.ToString(CultureInfo.InvariantCulture);
            byte[] bytes;
            if (ManifestBinding == null)
            {
                var recorder = new DvsRecorder(game, Id, profile.simulation, profile.version, initial, Seed, profile.ticks, profile.interval);
                foreach (var input in capture.inputs)
                    recorder.Record(new DvsCommand(input.tick, input.sequence, input.sender.ToString(CultureInfo.InvariantCulture),
                        input.type, Convert.FromBase64String(input.payload)));
                bytes = recorder.Finish(new ScoreSimulation());
            }
            else
            {
                var recorder = new DvsManifestRecorder(game, Id, ManifestBinding.Info.Manifest, initial, Seed);
                foreach (var input in capture.inputs)
                    recorder.Record(new DvsCommand(input.tick, input.sequence, input.sender.ToString(CultureInfo.InvariantCulture),
                        input.type, Convert.FromBase64String(input.payload)));
                bytes = recorder.Finish(ManifestBinding.CreateSimulation());
            }
            var result = await client.Post<DvsStatus>(new SubmitRequest { action = "submit", match = Id,
                transcript = Convert.ToBase64String(bytes) }, ct);
            if (result.commitment != DvsProtocol.Hex(DvsProtocol.Hash(bytes)))
                throw new InvalidDataException("Coordinator returned a different transcript commitment.");
            return result;
        }
    }
}
