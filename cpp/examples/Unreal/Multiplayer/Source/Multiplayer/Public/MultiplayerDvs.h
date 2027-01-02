// DVS local replay v1 for Unreal, ported semantics-for-semantics from the
// Unity SDK (sdks/unity/Multiplayer/Dvs). Canonical little-endian binary
// encoding, SplitMix64 gameplay randomness, transcript recording and replay
// verification. The parity bar is tests/Dvs/v1.json: both engines must agree
// on valid and invalid fixtures byte for byte. Plain engine-agnostic C++ on
// purpose — deterministic verification logic must not depend on reflection,
// and replay commonly runs without a game thread or even a world.
//
// Errors are reported as values, not exceptions: every failable entry point
// fills an FMultiplayerDvsError with a stable category so callers and tests
// can distinguish rejection causes without parsing messages.

#pragma once

#include "CoreMinimal.h"

namespace MichitaiDvs
{
	inline constexpr int32 ProtocolVersion = 1;
	inline constexpr int32 MaxIdBytes = 256;
	inline constexpr int32 MaxFieldBytes = 1024 * 1024;
	inline constexpr int64 MaxTranscriptBytes = 16LL * 1024 * 1024;
	inline constexpr int32 MaxCommands = 100000;
	inline constexpr int32 MaxTicks = 1000000;
	inline constexpr int32 MaxCheckpoints = 10000;
	inline constexpr int32 HashBytes32 = 32;

	/** Stable rejection categories mirroring the .NET failure modes. */
	enum class EDvsError : uint8
	{
		None,
		UnsupportedProtocol,
		MalformedUtf8,
		InvalidFieldLength,
		IncompatibleSimulation,
		InvalidCommandCount,
		CommandOrder,
		InvalidCheckpointCount,
		InvalidCheckpointTick,
		InvalidHashLength,
		StateMismatch,
		ResultMismatch,
		TrailingBytes,
		InvalidTranscriptSize,
		InvalidSchedule,
		BudgetExceeded,
		DuplicateCommand,
		UnknownCommand,
		Overflow,
		InvalidIdentifier,
		InvalidField
	};

	struct MULTIPLAYER_API FDvsError
	{
		EDvsError Category = EDvsError::None;
		FString Message;
		int32 MismatchCompletedTicks = 0;
		bool IsError() const { return Category != EDvsError::None; }
	};
}

/** Canonical little-endian binary writer. Text is strict UTF-8 without a
 *  preamble; blobs are an i32 byte count followed by exactly that many bytes. */
class MULTIPLAYER_API FMultiplayerDvsCanonicalWriter
{
public:
	void WriteInt32(int32 Value);
	void WriteUInt64(uint64 Value);
	void WriteBytes(const TArray<uint8>& Value);
	/** Strict UTF-8. Returns false for unpaired surrogates (unencodable input). */
	bool WriteString(const FString& Value);
	void WriteRaw(const TArray<uint8>& Value);
	const TArray<uint8>& GetBytes() const { return Bytes; }
	int64 Length() const { return Bytes.Num(); }

private:
	TArray<uint8> Bytes;
};

/** Strict canonical reader. Every violation fails once and latches the error;
 *  subsequent reads return zero values without advancing. */
class MULTIPLAYER_API FMultiplayerDvsCanonicalReader
{
public:
	explicit FMultiplayerDvsCanonicalReader(const TArray<uint8>& InBytes) : Bytes(InBytes) {}

	int32 ReadInt32();
	uint64 ReadUInt64();
	TArray<uint8> ReadBytes(int32 MaxLength);
	/** Strict UTF-8 decoding: malformed sequences latch MalformedUtf8. */
	FString ReadString(int32 MaxBytes);
	bool AtEnd() const { return Position == Bytes.Num(); }
	void RequireEnd();
	bool HasError() const { return Error != MichitaiDvs::EDvsError::None; }
	MichitaiDvs::EDvsError GetError() const { return Error; }

private:
	const TArray<uint8>& Bytes;
	int64 Position = 0;
	MichitaiDvs::EDvsError Error = MichitaiDvs::EDvsError::None;
	void Fail(MichitaiDvs::EDvsError InError) { if (Error == MichitaiDvs::EDvsError::None) Error = InError; }
};

/** SplitMix64 gameplay randomness. Include State in simulation checkpoints. */
class MULTIPLAYER_API FMultiplayerDvsRandom
{
public:
	explicit FMultiplayerDvsRandom(uint64 Seed) : State(Seed) {}

	uint64 NextUInt64()
	{
		State += 0x9e3779b97f4a7c15ULL;
		uint64 z = State;
		z = (z ^ (z >> 30)) * 0xbf58476d1ce4e5b9ULL;
		z = (z ^ (z >> 27)) * 0x94d049bb133111ebULL;
		return z ^ (z >> 31);
	}

	uint64 State;
};

/** One canonical command. Positions are (Tick, Sequence), unique within a tick. */
struct MULTIPLAYER_API FMultiplayerDvsCommand
{
	int32 Tick = 0;
	int32 Sequence = 0;
	FString SenderId;
	int32 Type = 0;
	TArray<uint8> Payload;

	int64 ByteLength() const;
	void Write(FMultiplayerDvsCanonicalWriter& Writer) const;
};

/** Simulation contract games implement. Determinism rules are documented in
 *  docs/module/dvs/DVS-Local-Replay-v1.md — schema, tick rate, RNG use, overflow and
 *  rounding are part of the rules version. */
class MULTIPLAYER_API IMultiplayerDvsSimulation
{
public:
	virtual ~IMultiplayerDvsSimulation() = default;
	virtual FString GetSimulationId() const = 0;
	virtual int32 GetSimulationVersion() const = 0;
	virtual void Initialize(FMultiplayerDvsCanonicalReader& InitialState, uint64 Seed) = 0;
	/** Return false (or latch a reader error) to reject the command; verification
	 *  treats it as divergence. Checked arithmetic overflow must fail, not wrap. */
	virtual void ApplyCommand(const FMultiplayerDvsCommand& Command, FMultiplayerDvsCanonicalReader& Payload) = 0;
	virtual void Tick() = 0;
	virtual void WriteState(FMultiplayerDvsCanonicalWriter& Writer) = 0;
	virtual void WriteResult(FMultiplayerDvsCanonicalWriter& Writer) = 0;
};

namespace MichitaiDvs
{
	/** SHA-256 of the exact bytes, lowercase hex. */
	MULTIPLAYER_API FString HashHex(const TArray<uint8>& Bytes);
	MULTIPLAYER_API TArray<uint8> HashBytes(const TArray<uint8>& Bytes);
	MULTIPLAYER_API TArray<uint8> HexToBytes(const FString& Hex);

	struct MULTIPLAYER_API FDvsCheckpoint
	{
		int32 CompletedTicks = 0;
		TArray<uint8> Digest;
		FString StateHashHex() const;
	};

	struct MULTIPLAYER_API FDvsReplayResult
	{
		TArray<FDvsCheckpoint> Checkpoints;
		TArray<uint8> CanonicalResult;
		FString FinalStateHashHex() const;
		FString ResultHashHex() const;
	};

	/** Transcript recorder. Record commands in any arrival order; Finish
	 *  snapshots them in canonical order with the simulation's replay claims. */
	class MULTIPLAYER_API FDvsRecorder
	{
	public:
		FDvsRecorder(const FString& GameId, const FString& MatchId, const FString& SimulationId,
			int32 SimulationVersion, const TArray<uint8>& InitialState, uint64 Seed, int32 Ticks, int32 CheckpointInterval);

		bool Record(const FMultiplayerDvsCommand& Command, FDvsError& OutError);
		/** Runs the simulation over the recorded commands and appends claims. */
		bool Finish(IMultiplayerDvsSimulation& Simulation, TArray<uint8>& OutTranscript, FDvsError& OutError);

	private:
		TArray<uint8> Header;
		FString GameId;
		FString MatchId;
		FString SimulationId;
		int32 SimulationVersion;
		TArray<uint8> InitialState;
		uint64 Seed;
		int32 Ticks;
		int32 Interval;
		int64 EvidenceOverhead;
		int64 InputBytes;
		TArray<FMultiplayerDvsCommand> Commands;
	};

	/** Replays a transcript and compares every claim. On divergence or malformed
	 *  input returns false with the stable error category; use Compare for the
	 *  peer-pilot flow that needs the first mismatch instead of a failure. */
	MULTIPLAYER_API bool Verify(const TArray<uint8>& Transcript, IMultiplayerDvsSimulation& Simulation,
		FDvsReplayResult& OutResult, FDvsError& OutError);

	/** Computes local evidence without throwing away mismatch detail. */
	MULTIPLAYER_API bool Compare(const TArray<uint8>& Transcript, IMultiplayerDvsSimulation& Simulation,
		FDvsReplayResult& OutResult, int32& OutFirstMismatchTicks, bool& OutResultMatches, FDvsError& OutError);

	/** Shared runner: initializes and replays, collecting checkpoint claims. */
	MULTIPLAYER_API bool Run(IMultiplayerDvsSimulation& Simulation, const TArray<uint8>& InitialState, uint64 Seed,
		int32 Ticks, int32 Interval, const TArray<FMultiplayerDvsCommand>& Commands,
		FDvsReplayResult& OutResult, FDvsError& OutError);

	/** Checkpoint schedule validation shared by recorder and replay. */
	MULTIPLAYER_API bool CheckSchedule(int32 Version, int32 Ticks, int32 Interval, int32& OutCount, FDvsError& OutError);
}

/** Integer score demo matching the .NET sample exactly: commands add (type 1)
 *  or multiply (type 2) with checked i32 arithmetic, then each tick adds a
 *  bonus of 0..3 drawn from the low two SplitMix64 output bits. */
class MULTIPLAYER_API FMultiplayerDvsScoreSimulation : public IMultiplayerDvsSimulation
{
public:
	FMultiplayerDvsScoreSimulation();

	virtual FString GetSimulationId() const override { return TEXT("sample.score"); }
	virtual int32 GetSimulationVersion() const override { return 1; }
	virtual void Initialize(FMultiplayerDvsCanonicalReader& InitialState, uint64 Seed) override;
	virtual void ApplyCommand(const FMultiplayerDvsCommand& Command, FMultiplayerDvsCanonicalReader& Payload) override;
	virtual void Tick() override;
	virtual void WriteState(FMultiplayerDvsCanonicalWriter& Writer) override;
	virtual void WriteResult(FMultiplayerDvsCanonicalWriter& Writer) override;

	/** Latched when checked arithmetic overflowed or a command type was unknown. */
	bool HasFailure() const { return bFailed; }
	int32 GetScore() const { return Score; }

private:
	int32 Score = 0;
	FMultiplayerDvsRandom Random;
	bool bFailed = false;
	bool CheckedAdd(int32 Operand);
	bool CheckedMultiply(int32 Operand);
};
