using System;
using System.Collections.Generic;
using System.IO;
using System.Linq;
using System.Security.Cryptography;

namespace Michitai.Multiplayer.Module.Dvs
{
    public static class DvsProtocol
    {
        public const int Version = 1;
        internal const int MaxIdBytes = 256;
        internal const int MaxFieldBytes = 1024 * 1024;
        internal const int MaxTranscriptBytes = 16 * 1024 * 1024;
        internal const int MaxCommands = 100000;
        internal const int HashBytes = 32;

        internal static string Identifier(string value)
        {
            if (string.IsNullOrEmpty(value) || CanonicalWriter.Utf8.GetByteCount(value) > MaxIdBytes)
                throw new ArgumentException("Invalid DVS identifier.");
            return value;
        }

        internal static byte[] CopyField(byte[] data)
        {
            if (data == null || data.Length > MaxFieldBytes) throw new ArgumentException("Invalid DVS field.");
            return (byte[])data.Clone();
        }

        internal static int CheckSchedule(int version, int ticks, int interval)
        {
            if (version < 1 || ticks < 0 || ticks > 1000000 || interval < 1)
                throw new InvalidDataException("Invalid simulation version or tick schedule.");
            int count = ticks == 0 ? 1 : 1 + (ticks - 1) / interval;
            if (count > 10000) throw new InvalidDataException("Checkpoint budget exceeded.");
            return count;
        }

        internal static void CheckSimulation(IDVSSimulation simulation, string id, int version)
        {
            if (simulation == null) throw new ArgumentNullException(nameof(simulation));
            if (simulation.SimulationId != id || simulation.SimulationVersion != version)
                throw new InvalidDataException("Incompatible DVS simulation.");
        }

        public static byte[] Hash(byte[] bytes)
        {
            using (var sha = SHA256.Create()) return sha.ComputeHash(bytes);
        }

        internal static string Hex(byte[] bytes) { return BitConverter.ToString(bytes).Replace("-", "").ToLowerInvariant(); }
    }

    public sealed class DvsCheckpoint
    {
        public int CompletedTicks { get; }
        public string StateHash { get { return DvsProtocol.Hex(Digest); } }
        internal byte[] Digest { get; }

        internal DvsCheckpoint(int completedTicks, byte[] digest)
        {
            CompletedTicks = completedTicks;
            Digest = digest;
        }
    }

    public sealed class DvsReplayResult
    {
        public IReadOnlyList<DvsCheckpoint> Checkpoints { get; }
        public string FinalStateHash { get { return Checkpoints[Checkpoints.Count - 1].StateHash; } }
        public string ResultHash { get { return DvsProtocol.Hex(DvsProtocol.Hash(result)); } }
        private readonly byte[] result;

        internal DvsReplayResult(List<DvsCheckpoint> checkpoints, byte[] result)
        {
            Checkpoints = checkpoints.AsReadOnly();
            this.result = result;
        }

        public byte[] GetCanonicalResult() { return (byte[])result.Clone(); }
        internal int ResultLength { get { return result.Length; } }

        internal void Write(CanonicalWriter writer)
        {
            writer.WriteInt32(Checkpoints.Count);
            foreach (var checkpoint in Checkpoints)
            {
                writer.WriteInt32(checkpoint.CompletedTicks);
                writer.WriteBytes(checkpoint.Digest);
            }
            writer.WriteBytes(result);
        }
    }

    public static class DvsReplay
    {
        /// <summary>Replay a local transcript and compare every claim. Throws on malformed data or divergence.</summary>
        public static DvsReplayResult Verify(byte[] transcript, IDVSSimulation simulation)
        {
            var actual = Compare(transcript, simulation, out var mismatch, out bool resultMatches);
            if (mismatch != null)
                throw new InvalidDataException("State mismatch after " + mismatch.CompletedTicks + " ticks.");
            if (!resultMatches) throw new InvalidDataException("Result mismatch.");
            return actual;
        }

        /// <summary>Compute local evidence, including the first mismatching checkpoint, for a peer attestation.</summary>
        public static DvsReplayResult Compare(byte[] transcript, IDVSSimulation simulation,
            out DvsCheckpoint firstMismatch, out bool resultMatches)
        {
            if (transcript == null || transcript.Length > DvsProtocol.MaxTranscriptBytes)
                throw new InvalidDataException("Invalid transcript size.");
            var reader = new CanonicalReader(transcript);
            if (reader.ReadInt32() != DvsProtocol.Version) throw new InvalidDataException("Unsupported DVS protocol.");
            DvsProtocol.Identifier(reader.ReadString(DvsProtocol.MaxIdBytes)); // Game ID
            DvsProtocol.Identifier(reader.ReadString(DvsProtocol.MaxIdBytes)); // Match ID
            string id = DvsProtocol.Identifier(reader.ReadString(DvsProtocol.MaxIdBytes));
            int version = reader.ReadInt32();
            DvsProtocol.CheckSimulation(simulation, id, version);
            byte[] initialState = reader.ReadBytes(DvsProtocol.MaxFieldBytes);
            ulong seed = reader.ReadUInt64();
            int ticks = reader.ReadInt32();
            int interval = reader.ReadInt32();
            int checkpointCount = DvsProtocol.CheckSchedule(version, ticks, interval);

            int count = reader.ReadInt32();
            if (count < 0 || count > DvsProtocol.MaxCommands) throw new InvalidDataException("Invalid command count.");
            var commands = new List<DvsCommand>();
            for (int i = 0; i < count; i++)
            {
                var command = DvsCommand.Read(reader);
                if (command.Tick >= ticks || (i > 0 && DvsCommand.Compare(commands[i - 1], command) >= 0))
                    throw new InvalidDataException("Command outside canonical tick order.");
                commands.Add(command);
            }
            if (reader.ReadInt32() != checkpointCount) throw new InvalidDataException("Invalid checkpoint count.");
            var hashes = new List<byte[]>(checkpointCount);
            for (int i = 0; i < checkpointCount; i++)
            {
                int completed = i == checkpointCount - 1 ? ticks : (i + 1) * interval;
                if (reader.ReadInt32() != completed) throw new InvalidDataException("Invalid checkpoint tick.");
                byte[] hash = reader.ReadBytes(DvsProtocol.HashBytes);
                if (hash.Length != DvsProtocol.HashBytes) throw new InvalidDataException("Invalid SHA-256 length.");
                hashes.Add(hash);
            }
            byte[] claim = reader.ReadBytes(DvsProtocol.MaxFieldBytes);
            reader.RequireEnd();

            var actual = Run(simulation, initialState, seed, ticks, interval, commands);
            firstMismatch = null;
            for (int i = 0; i < checkpointCount; i++)
            {
                var checkpoint = actual.Checkpoints[i];
                if (!checkpoint.Digest.SequenceEqual(hashes[i]))
                {
                    firstMismatch = checkpoint;
                    break;
                }
            }
            resultMatches = actual.GetCanonicalResult().SequenceEqual(claim);
            return actual;
        }

        internal static DvsReplayResult Run(IDVSSimulation simulation, byte[] initial, ulong seed, int ticks,
            int interval, IEnumerable<DvsCommand> commands)
        {
            var initialReader = new CanonicalReader(initial);
            simulation.Initialize(initialReader, seed);
            initialReader.RequireEnd();
            var checkpoints = new List<DvsCheckpoint>();
            using (var iterator = commands.GetEnumerator())
            {
                bool hasCommand = iterator.MoveNext();
                for (int tick = 0; tick < ticks; tick++)
                {
                    while (hasCommand && iterator.Current.Tick == tick)
                    {
                        var payload = iterator.Current.OpenPayload();
                        simulation.ApplyCommand(iterator.Current, payload);
                        payload.RequireEnd();
                        hasCommand = iterator.MoveNext();
                    }
                    simulation.Tick();
                    int completed = tick + 1;
                    if (completed % interval == 0 && completed < ticks)
                        checkpoints.Add(StateCheckpoint(simulation, completed));
                }
            }
            checkpoints.Add(StateCheckpoint(simulation, ticks));
            var result = new CanonicalWriter();
            simulation.WriteResult(result);
            if (result.Length > DvsProtocol.MaxFieldBytes) throw new InvalidDataException("Result budget exceeded.");
            return new DvsReplayResult(checkpoints, result.ToArray());
        }

        private static DvsCheckpoint StateCheckpoint(IDVSSimulation simulation, int completed)
        {
            var state = new CanonicalWriter();
            simulation.WriteState(state);
            if (state.Length > DvsProtocol.MaxFieldBytes) throw new InvalidDataException("State budget exceeded.");
            return new DvsCheckpoint(completed, DvsProtocol.Hash(state.ToArray()));
        }
    }
}
