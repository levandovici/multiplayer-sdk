using System.IO;

namespace Michitai.Multiplayer.Module.Dvs.Samples
{
    /// <summary>Integer score demo. Commands add or multiply, then each tick draws a bonus of 0..3.</summary>
    public sealed class ScoreSimulation : IDVSSimulation
    {
        public string SimulationId { get { return "sample.score"; } }
        public int SimulationVersion { get { return 1; } }
        private int score;
        private DvsRandom random;

        public void Initialize(CanonicalReader initialState, ulong seed)
        {
            score = initialState.ReadInt32();
            random = new DvsRandom(seed);
        }

        public void ApplyCommand(DvsCommand command, CanonicalReader payload)
        {
            int operand = payload.ReadInt32();
            switch (command.Type)
            {
                case 1: score = checked(score + operand); break;
                case 2: score = checked(score * operand); break;
                default: throw new InvalidDataException("Unknown score command.");
            }
        }

        public void Tick() { score = checked(score + (int)(random.NextUInt64() & 3)); }

        public void WriteState(CanonicalWriter writer)
        {
            writer.WriteInt32(score);
            writer.WriteUInt64(random.State);
        }

        public void WriteResult(CanonicalWriter writer) { writer.WriteInt32(score); }
    }
}
