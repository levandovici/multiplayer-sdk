namespace Michitai.Multiplayer.Module.Dvs
{
    /// <summary>SplitMix64 for gameplay. Include State in simulation checkpoints.</summary>
    public sealed class DvsRandom
    {
        public ulong State { get; private set; }

        public DvsRandom(ulong seed) { State = seed; }

        public ulong NextUInt64()
        {
            unchecked
            {
                State += 0x9e3779b97f4a7c15UL;
                ulong z = State;
                z = (z ^ (z >> 30)) * 0xbf58476d1ce4e5b9UL;
                z = (z ^ (z >> 27)) * 0x94d049bb133111ebUL;
                return z ^ (z >> 31);
            }
        }
    }
}
