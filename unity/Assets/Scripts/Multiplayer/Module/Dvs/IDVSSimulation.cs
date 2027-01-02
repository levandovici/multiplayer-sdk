namespace Michitai.Multiplayer.Module.Dvs
{
    /// <summary>Initialize resets all state. State and result writers must be side-effect free.</summary>
    public interface IDVSSimulation
    {
        string SimulationId { get; }
        int SimulationVersion { get; }
        void Initialize(CanonicalReader initialState, ulong seed);
        void ApplyCommand(DvsCommand command, CanonicalReader payload);
        void Tick();
        void WriteState(CanonicalWriter writer);
        void WriteResult(CanonicalWriter writer);
    }
}
