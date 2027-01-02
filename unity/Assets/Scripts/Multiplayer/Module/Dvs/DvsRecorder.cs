using System;
using System.Collections.Generic;
using System.IO;

namespace Michitai.Multiplayer.Module.Dvs
{
    public sealed class DvsCommand
    {
        public int Tick { get; }
        public int Sequence { get; }
        public string SenderId { get; }
        public int Type { get; }
        private readonly byte[] payload;
        internal CanonicalReader OpenPayload() { return new CanonicalReader(payload); }
        internal int ByteLength { get { return 5 * sizeof(int) + CanonicalWriter.Utf8.GetByteCount(SenderId) + payload.Length; } }

        public DvsCommand(int tick, int sequence, string senderId, int type, byte[] payload)
        {
            if (tick < 0 || sequence < 0 || type < 0) throw new ArgumentOutOfRangeException();
            Tick = tick;
            Sequence = sequence;
            SenderId = DvsProtocol.Identifier(senderId);
            Type = type;
            this.payload = DvsProtocol.CopyField(payload);
        }

        internal static int Compare(DvsCommand a, DvsCommand b)
        {
            int byTick = a.Tick.CompareTo(b.Tick);
            return byTick == 0 ? a.Sequence.CompareTo(b.Sequence) : byTick;
        }

        internal void Write(CanonicalWriter writer)
        {
            writer.WriteInt32(Tick);
            writer.WriteInt32(Sequence);
            writer.WriteString(SenderId);
            writer.WriteInt32(Type);
            writer.WriteBytes(payload);
        }

        internal static DvsCommand Read(CanonicalReader reader)
        {
            return new DvsCommand(reader.ReadInt32(), reader.ReadInt32(),
                reader.ReadString(DvsProtocol.MaxIdBytes), reader.ReadInt32(), reader.ReadBytes(DvsProtocol.MaxFieldBytes));
        }
    }

    public sealed class DvsRecorder
    {
        private readonly SortedSet<DvsCommand> commands =
            new SortedSet<DvsCommand>(Comparer<DvsCommand>.Create(DvsCommand.Compare));
        private readonly byte[] header;
        private readonly string simulationId;
        private readonly int simulationVersion;
        private readonly byte[] initialState;
        private readonly ulong seed;
        private readonly int ticks;
        private readonly int interval;
        private readonly int evidenceOverhead;
        private long inputBytes;

        public DvsRecorder(string gameId, string matchId, string simulationId, int simulationVersion,
            byte[] initialState, ulong seed, int ticks, int checkpointInterval)
        {
            this.simulationId = DvsProtocol.Identifier(simulationId);
            this.simulationVersion = simulationVersion;
            this.initialState = DvsProtocol.CopyField(initialState);
            this.seed = seed;
            this.ticks = ticks;
            interval = checkpointInterval;
            int checkpointCount = DvsProtocol.CheckSchedule(simulationVersion, ticks, interval);
            // A count and result length, plus a tick and a length-prefixed digest per checkpoint.
            evidenceOverhead = 2 * sizeof(int) + checkpointCount * (2 * sizeof(int) + DvsProtocol.HashBytes);

            var writer = new CanonicalWriter();
            writer.WriteInt32(DvsProtocol.Version);
            writer.WriteString(DvsProtocol.Identifier(gameId));
            writer.WriteString(DvsProtocol.Identifier(matchId));
            writer.WriteString(this.simulationId);
            writer.WriteInt32(simulationVersion);
            writer.WriteBytes(this.initialState);
            writer.WriteUInt64(seed);
            writer.WriteInt32(ticks);
            writer.WriteInt32(interval);
            header = writer.ToArray();
            inputBytes = header.Length + sizeof(int); // Includes the command count.
        }

        public void Record(DvsCommand command)
        {
            if (command == null) throw new ArgumentNullException(nameof(command));
            if (command.Tick >= ticks) throw new ArgumentOutOfRangeException(nameof(command));
            int size = command.ByteLength;
            if (commands.Count >= DvsProtocol.MaxCommands ||
                inputBytes + size + evidenceOverhead > DvsProtocol.MaxTranscriptBytes)
                throw new InvalidDataException("Command budget exceeded.");
            if (!commands.Add(command)) throw new InvalidDataException("Duplicate tick and sequence.");
            inputBytes += size;
        }

        /// <summary>Produce a canonical snapshot including the simulation's replay claims.</summary>
        public byte[] Finish(IDVSSimulation simulation)
        {
            DvsProtocol.CheckSimulation(simulation, simulationId, simulationVersion);
            var snapshot = new List<DvsCommand>(commands);
            var writer = new CanonicalWriter();
            writer.WriteRaw(header);
            writer.WriteInt32(snapshot.Count);
            foreach (var command in snapshot) command.Write(writer);
            var evidence = DvsReplay.Run(simulation, initialState, seed, ticks, interval, snapshot);
            if (writer.Length + evidenceOverhead + evidence.ResultLength > DvsProtocol.MaxTranscriptBytes)
                throw new InvalidDataException("Transcript budget exceeded.");
            evidence.Write(writer);
            return writer.ToArray();
        }
    }
}
