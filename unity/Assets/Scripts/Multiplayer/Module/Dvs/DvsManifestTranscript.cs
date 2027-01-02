using System;
using System.Collections.Generic;
using System.IO;
using System.Linq;

namespace Michitai.Multiplayer.Module.Dvs
{
    /// <summary>Canonical protocol-2 recorder for a locally installed pinned replay manifest.</summary>
    public sealed class DvsManifestRecorder
    {
        private readonly SortedSet<DvsCommand> commands =
            new SortedSet<DvsCommand>(Comparer<DvsCommand>.Create(DvsCommand.Compare));
        private readonly byte[] header;
        private readonly byte[] initialState;
        private readonly ulong seed;
        private readonly DvsManifest manifest;
        private readonly int evidenceOverhead;
        private long inputBytes;

        public DvsManifestRecorder(string gameId, string matchId, DvsManifest manifest, byte[] initialState, ulong seed)
        {
            this.manifest = manifest ?? throw new ArgumentNullException(nameof(manifest));
            manifest.Validate();
            DvsManifest.CheckInt32Record(initialState, manifest.initial, "initial state");
            this.initialState = DvsProtocol.CopyField(initialState);
            this.seed = seed;
            int checkpointCount = DvsProtocol.CheckSchedule(manifest.version, manifest.limits.ticks, manifest.limits.interval);
            evidenceOverhead = 2 * sizeof(int) + checkpointCount * (2 * sizeof(int) + DvsProtocol.HashBytes);

            var writer = new CanonicalWriter();
            writer.WriteInt32(manifest.protocol);
            writer.WriteString(DvsProtocol.Identifier(gameId));
            writer.WriteString(DvsProtocol.Identifier(matchId));
            writer.WriteString(DvsProtocol.Identifier(manifest.simulation));
            writer.WriteInt32(manifest.version);
            writer.WriteBytes(this.initialState);
            writer.WriteUInt64(seed);
            writer.WriteInt32(manifest.limits.ticks);
            writer.WriteInt32(manifest.limits.interval);
            header = writer.ToArray();
            inputBytes = header.Length + sizeof(int);
        }

        public void Record(DvsCommand command)
        {
            if (command == null) throw new ArgumentNullException(nameof(command));
            if (command.Tick >= manifest.limits.ticks) throw new ArgumentOutOfRangeException(nameof(command));
            var descriptor = manifest.commands.FirstOrDefault(candidate => candidate.id == command.Type);
            if (descriptor == null) throw new InvalidDataException("Unknown manifest command.");
            var payload = command.OpenPayload();
            DvsManifest.CheckInt32Payload(payload, descriptor.fields, "command payload");
            payload.RequireEnd();
            int size = command.ByteLength;
            if (commands.Count >= manifest.limits.commands ||
                inputBytes + size + evidenceOverhead > manifest.limits.bytes)
                throw new InvalidDataException("Command budget exceeded.");
            if (!commands.Add(command)) throw new InvalidDataException("Duplicate tick and sequence.");
            inputBytes += size;
        }

        /// <summary>Produce a canonical snapshot including the simulation's replay claims.</summary>
        public byte[] Finish(IDVSSimulation simulation)
        {
            DvsProtocol.CheckSimulation(simulation, manifest.simulation, manifest.version);
            var snapshot = new List<DvsCommand>(commands);
            var writer = new CanonicalWriter();
            writer.WriteRaw(header);
            writer.WriteInt32(snapshot.Count);
            foreach (var command in snapshot) command.Write(writer);
            var evidence = DvsReplay.Run(simulation, initialState, seed, manifest.limits.ticks, manifest.limits.interval, snapshot);
            DvsManifest.CheckInt32Record(evidence.GetCanonicalResult(), manifest.result, "result");
            if (writer.Length + evidenceOverhead + evidence.ResultLength > manifest.limits.bytes)
                throw new InvalidDataException("Transcript budget exceeded.");
            evidence.Write(writer);
            return writer.ToArray();
        }
    }

    public static class DvsManifestReplay
    {
        /// <summary>Replay and compare a transcript under the exact installed manifest schema.</summary>
        public static DvsReplayResult Compare(byte[] transcript, IDVSSimulation simulation, DvsManifest manifest,
            out DvsCheckpoint firstMismatch, out bool resultMatches)
        {
            if (manifest == null) throw new ArgumentNullException(nameof(manifest));
            manifest.Validate();
            if (transcript == null || transcript.Length < 1 || transcript.Length > manifest.limits.bytes)
                throw new InvalidDataException("Invalid transcript size.");
            var reader = new CanonicalReader(transcript);
            if (reader.ReadInt32() != manifest.protocol) throw new InvalidDataException("Unsupported DVS protocol.");
            DvsProtocol.Identifier(reader.ReadString(DvsProtocol.MaxIdBytes)); // Game ID
            DvsProtocol.Identifier(reader.ReadString(DvsProtocol.MaxIdBytes)); // Match ID
            string id = DvsProtocol.Identifier(reader.ReadString(DvsProtocol.MaxIdBytes));
            int version = reader.ReadInt32();
            DvsProtocol.CheckSimulation(simulation, id, version);
            if (id != manifest.simulation || version != manifest.version)
                throw new InvalidDataException("Transcript does not match the pinned manifest.");
            byte[] initialState = reader.ReadBytes(DvsProtocol.MaxFieldBytes);
            DvsManifest.CheckInt32Record(initialState, manifest.initial, "initial state");
            ulong seed = reader.ReadUInt64();
            int ticks = reader.ReadInt32();
            int interval = reader.ReadInt32();
            if (ticks != manifest.limits.ticks || interval != manifest.limits.interval)
                throw new InvalidDataException("Checkpoint schedule differs from the pinned manifest.");
            int checkpointCount = DvsProtocol.CheckSchedule(version, ticks, interval);

            int count = reader.ReadInt32();
            if (count < 0 || count > manifest.limits.commands) throw new InvalidDataException("Invalid command count.");
            var commands = new List<DvsCommand>();
            for (int i = 0; i < count; i++)
            {
                var command = DvsCommand.Read(reader);
                if (command.Tick >= ticks || (i > 0 && DvsCommand.Compare(commands[i - 1], command) >= 0))
                    throw new InvalidDataException("Command outside canonical tick order.");
                var descriptor = manifest.commands.FirstOrDefault(candidate => candidate.id == command.Type);
                if (descriptor == null) throw new InvalidDataException("Unknown manifest command.");
                var payload = command.OpenPayload();
                DvsManifest.CheckInt32Payload(payload, descriptor.fields, "command payload");
                payload.RequireEnd();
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
            DvsManifest.CheckInt32Record(claim, manifest.result, "result");

            var actual = DvsReplay.Run(simulation, initialState, seed, ticks, interval, commands);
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
    }
}
