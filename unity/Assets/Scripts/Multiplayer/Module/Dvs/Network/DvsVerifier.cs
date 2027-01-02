using System;
using System.Globalization;
using System.IO;
using System.Linq;
using System.Net.Http;
using System.Text;
using System.Threading;
using System.Threading.Tasks;
using Michitai.Multiplayer.Module.Dvs.Samples;

namespace Michitai.Multiplayer.Module.Dvs
{
    /// <summary>Adapters for a platform keystore expose only the Ed25519 public key and signing operation.</summary>
    public interface IDvsSigner
    {
        byte[] GetPublicKey();
        byte[] Sign(byte[] payload);
    }

    [Serializable] internal sealed class Enrollment : ActionRequest { public string build, publicKey; public bool timed_trial; }
    [Serializable] internal sealed class ManifestEnrollment : ActionRequest { public string digest, publicKey; }
    [Serializable] internal sealed class Job { public string match, transcript; public int[] roster; public string[] challenge; }
    [Serializable] internal sealed class Assignment : ApiResponse { public Job job; }
    [Serializable] internal sealed class Ballot : ActionRequest { public string outcome, finalHash, resultHash, summary, signature; }

    public sealed class DvsVerifier
    {
        readonly DvsClient client;
        readonly IDvsSigner signer;
        readonly bool allowLinkedPilot;
        readonly DvsManifestBinding manifestBinding;
        Ballot pending;
        int polling;

        public event Action<string> JobReceived;
        public event Action<string> RetryScheduled;

        public DvsVerifier(DvsClient client, IDvsSigner signer)
            : this(client, signer, false, null) { }

        public DvsVerifier(DvsClient client, IDvsSigner signer, bool allowLinkedPilot)
            : this(client, signer, allowLinkedPilot, null) { }

        /// <summary>Create a verifier for one exact manifest digest using replay code already installed in this build.</summary>
        public DvsVerifier(DvsClient client, IDvsSigner signer, DvsManifestBinding manifestBinding)
            : this(client, signer, false, manifestBinding) { }

        DvsVerifier(DvsClient client, IDvsSigner signer, bool allowLinkedPilot, DvsManifestBinding manifestBinding)
        {
            this.allowLinkedPilot = allowLinkedPilot;
            this.manifestBinding = manifestBinding;
            this.client = client ?? throw new ArgumentNullException(nameof(client));
            this.signer = signer ?? throw new ArgumentNullException(nameof(signer));
        }

        public Task EnrollAsync(CancellationToken ct = default)
        {
            byte[] key = signer.GetPublicKey();
            if (key == null || key.Length != 32) throw new ArgumentException("Expected a raw Ed25519 public key.");
            byte[] prefix = { 0x30, 0x2a, 0x30, 0x05, 0x06, 0x03, 0x2b, 0x65, 0x70, 0x03, 0x21, 0x00 };
            string publicKey = Convert.ToBase64String(prefix.Concat(key).ToArray());
            if (manifestBinding != null)
                return client.Post<Ack>(new ManifestEnrollment { action = "enroll", digest = manifestBinding.Info.Digest, publicKey = publicKey }, ct);
            return client.Post<Ack>(new Enrollment { action = "enroll", build = Profile.Build,
                publicKey = publicKey, timed_trial = allowLinkedPilot }, ct);
        }

        public async Task<bool> PollOnceAsync(CancellationToken ct = default)
        {
            if (Interlocked.Exchange(ref polling, 1) != 0) throw new InvalidOperationException("A verifier poll is already running.");
            try
            {
                if (pending == null)
                {
                    var job = (await client.Post<Assignment>(new ActionRequest { action = "poll" }, ct)).job;
                    if (job == null || string.IsNullOrEmpty(job.match)) return false;
                    byte[] bytes;
                    if (job.challenge?.Length == 17 && job.challenge[0] == "michitai.dvs.attestation.v2")
                    {
                        if (manifestBinding == null) throw new InvalidDataException("Received a manifest job without a manifest binding.");
                        bytes = ValidateManifest(job);
                    }
                    else
                    {
                        var progress = await client.GetProgressAsync(ct);
                        bool pilot = allowLinkedPilot && progress.provenance == "unverified" &&
                            job.challenge?.Length == 14 && Profile.IsLinkedPilot(job.challenge[7]);
                        if (progress.provenance == "unverified" && !pilot) return false;
                        if (!pilot && job.challenge?.Length == 14 && long.TryParse(job.challenge[8], NumberStyles.None,
                            CultureInfo.InvariantCulture, out long revision) && revision < progress.revision) return false;
                        bytes = Validate(job, progress, pilot);
                    }
                    JobReceived?.Invoke(job.match);
                    ct.ThrowIfCancellationRequested();
                    pending = Replay(job, bytes);
                }
                try
                {
                    await client.Post<Ack>(pending, ct);
                }
                catch (DvsRequestException ex) when (ex.StatusCode == 409 || ex.StatusCode == 404)
                {
                    pending = null;
                    return false;
                }
                pending = null;
                return true;
            }
            finally { Volatile.Write(ref polling, 0); }
        }

        public async Task RunAsync(CancellationToken ct, int pollMilliseconds = 5000)
        {
            if (pollMilliseconds < 1000) throw new ArgumentOutOfRangeException(nameof(pollMilliseconds));
            bool enrolled = false;
            while (true)
            {
                ct.ThrowIfCancellationRequested();
                try
                {
                    if (!enrolled)
                    {
                        await EnrollAsync(ct);
                        enrolled = true;
                    }
                    await PollOnceAsync(ct);
                }
                catch (HttpRequestException ex) { RetryScheduled?.Invoke(ex.Message); }
                catch (OperationCanceledException) when (!ct.IsCancellationRequested) { RetryScheduled?.Invoke("Request timed out."); }
                catch (DvsRequestException ex) when (enrolled && ex.StatusCode == 403 && ex.Message == "Enrollment required")
                {
                    enrolled = false;
                    RetryScheduled?.Invoke(ex.Message);
                }
                catch (DvsRequestException ex) when (ex.StatusCode >= 500 || ex.StatusCode == 429 || (enrolled && ex.StatusCode == 409))
                { RetryScheduled?.Invoke(ex.Message); }
                await Task.Delay(pollMilliseconds, ct);
            }
        }

        static string Number(long value) => value.ToString(CultureInfo.InvariantCulture);
        static string Digest(byte[] data) => DvsProtocol.Hex(DvsProtocol.Hash(data));
        static bool Uuid(string text) => Guid.TryParseExact(text, "D", out var id) && id.ToString("D") == text &&
            text[14] == '4' && "89ab".Contains(text[19].ToString());

        byte[] ValidateManifest(Job job)
        {
            var binding = manifestBinding;
            var manifest = binding.Info.Manifest;
            var c = job.challenge;
            var roster = job.roster;
            if (c == null || c.Length != 17 || roster == null || roster.Length < 1 || roster.Length > 100 ||
                roster.Any(p => p <= 0 || p == client.PlayerId) || !roster.SequenceEqual(roster.Distinct().OrderBy(p => p)) ||
                !Uuid(job.match) || job.transcript == null)
                throw new InvalidDataException("Invalid manifest reviewer assignment.");
            byte[] bytes = Convert.FromBase64String(job.transcript);
            var rosterJson = "[" + string.Join(",", roster.Select(p => Number(p))) + "]";
            if (bytes.Length < 1 || bytes.Length > manifest.limits.bytes || c[0] != "michitai.dvs.attestation.v2" ||
                c[1] != Number(client.GameId) || c[2] != job.match || c[3] != manifest.simulation ||
                c[4] != Number(manifest.version) || c[5] != Number(manifest.protocol) || c[6] != manifest.build ||
                c[7] != manifest.policy || c[8] != Number(binding.Info.Revision) || c[9] != Digest(bytes) ||
                c[10] != Number(client.PlayerId) || !Uuid(c[11]) || !long.TryParse(c[12], NumberStyles.None,
                    CultureInfo.InvariantCulture, out long deadline) || deadline <= 0 || c[12] != Number(deadline) ||
                c[13] != Digest(Encoding.ASCII.GetBytes(rosterJson)) || c[14] != binding.Info.Digest ||
                (c[15] ?? "") != (binding.Info.Target ?? "") || c[16] != Number(binding.Info.Target == null ? 0 : binding.Info.Generation))
                throw new InvalidDataException("Manifest reviewer challenge differs from the installed pinned implementation.");
            return bytes;
        }

        byte[] Validate(Job job, DvsProgress progress, bool pilot)
        {
            var c = job.challenge;
            var roster = job.roster;
            if ((!pilot && (progress.provenance != "verified" || progress.revision <= 0)) || c == null || c.Length != 14 ||
                roster == null || roster.Length < 1 || roster.Length > 100 || roster.Any(p => p <= 0 || p == client.PlayerId) ||
                !roster.SequenceEqual(roster.Distinct().OrderBy(p => p)) || !Uuid(job.match) ||
                job.transcript == null || job.transcript.Length > 43692)
                throw new InvalidDataException("Invalid reviewer assignment or inactive progress revision.");
            var bytes = Convert.FromBase64String(job.transcript);
            var rosterJson = "[" + string.Join(",", roster.Select(p => Number(p))) + "]";
            if (bytes.Length > 32768 || c[0] != "michitai.dvs.attestation.v1" || c[1] != Number(client.GameId) ||
                c[2] != job.match || c[3] != "sample.score" || c[4] != "1" || c[5] != "1" || c[6] != Profile.Build ||
                (pilot ? !Profile.IsLinkedPilot(c[7]) : c[7] != Profile.Policy) || c[8] != Number(pilot ? 0 : progress.revision) || c[9] != Digest(bytes) ||
                c[10] != Number(client.PlayerId) || !Uuid(c[11]) || !long.TryParse(c[12], NumberStyles.None,
                    CultureInfo.InvariantCulture, out long deadline) || deadline <= 0 || c[12] != Number(deadline) ||
                c[13] != Digest(Encoding.ASCII.GetBytes(rosterJson)))
                throw new InvalidDataException("Reviewer challenge differs from the authenticated assignment.");

            var reader = new CanonicalReader(bytes);
            if (reader.ReadInt32() != 1 || reader.ReadString(32) != c[1] || reader.ReadString(36) != job.match ||
                reader.ReadString(32) != c[3] || reader.ReadInt32() != 1 || Convert.ToBase64String(reader.ReadBytes(4)) != "BwAAAA==")
                throw new InvalidDataException("Incompatible score transcript.");
            reader.ReadUInt64();
            if (reader.ReadInt32() != 5 || reader.ReadInt32() != 2) throw new InvalidDataException("Incompatible checkpoint schedule.");
            int count = reader.ReadInt32();
            if (count < 0 || count > 256) throw new InvalidDataException("Command budget exceeded.");
            for (int i = 0; i < count; i++)
            {
                int tick = reader.ReadInt32(), sequence = reader.ReadInt32();
                string sender = reader.ReadString(16);
                int type = reader.ReadInt32();
                if (tick < 0 || tick >= 5 || sequence < 0 || !roster.Any(p => Number(p) == sender) ||
                    (type != 1 && type != 2) || reader.ReadBytes(4).Length != 4)
                    throw new InvalidDataException("Invalid score command.");
            }
            return bytes;
        }

        Ballot Replay(Job job, byte[] bytes)
        {
            var vote = new Ballot { action = "attest", match = job.match };
            try
            {
                DvsCheckpoint mismatch;
                bool matches;
                DvsReplayResult replay;
                if (manifestBinding == null)
                {
                    replay = DvsReplay.Compare(bytes, new ScoreSimulation(), out mismatch, out matches);
                }
                else
                {
                    replay = DvsManifestReplay.Compare(bytes, manifestBinding.CreateSimulation(), manifestBinding.Info.Manifest,
                        out mismatch, out matches);
                }
                vote.outcome = mismatch == null && matches ? "VALID" : "INVALID";
                vote.finalHash = replay.FinalStateHash;
                vote.resultHash = replay.ResultHash;
                vote.summary = mismatch != null ? "checkpoint-" + Number(mismatch.CompletedTicks) + ":" + mismatch.StateHash
                    : matches ? "all-checkpoints" : "result-mismatch";
            }
            catch (Exception ex) when (ex is IOException || ex is InvalidDataException || ex is OverflowException || ex is ArgumentException)
            {
                vote.outcome = "UNABLE_TO_VERIFY";
                vote.finalHash = vote.resultHash = "";
                vote.summary = "replay-unavailable";
            }
            // Every challenge field has already been matched against canonical ASCII values.
            var fields = job.challenge.Concat(new[] { vote.outcome, vote.finalHash, vote.resultHash, vote.summary });
            var payload = Encoding.ASCII.GetBytes("[\"" + string.Join("\",\"", fields) + "\"]");
            vote.signature = Convert.ToBase64String(signer.Sign(payload));
            return vote;
        }
    }
}
